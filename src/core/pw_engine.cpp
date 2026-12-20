// SPDX-License-Identifier: GPL-3.0-or-later
#include "pw_engine.h"

#include <pipewire/extensions/metadata.h>
#include <pipewire/filter.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/param.h>
#include <spa/pod/builder.h>
#include <spa/utils/result.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <utility>

#include "default_device.h"
#include "dsp/common.h"
#include "mixer.h"
#include "session.h"
#include "triple_buffer.h"

namespace bm {

namespace {

const char* dictGet(const spa_dict* props, const char* key) {
  return props ? spa_dict_lookup(props, key) : nullptr;
}
std::string str(const char* s) { return s ? std::string(s) : std::string(); }

/// Extracts "name" from metadata JSON values like {"name":"alsa_output.pci..."}.
std::string parseNameJson(const char* v) {
  if (!v) return {};
  const char* k = std::strstr(v, "\"name\"");
  if (!k) return {};
  const char* q1 = std::strchr(k + 6, '"');
  if (!q1) return {};
  const char* q2 = std::strchr(q1 + 1, '"');
  if (!q2) return {};
  return std::string(q1 + 1, q2);
}

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

std::once_flag gPwInit;

struct NodeRec {
  uint32_t id = 0;
  uint64_t serial = 0;
  std::string name, desc, mediaClass, appName, mediaName;
  int priority = 0;  // priority.session
  bool ours = false;
};

struct PortRec {
  uint32_t id = 0;
  uint32_t node = 0;
  bool out = false;
  bool audio = true;
  bool monitor = false;
  std::string name, channel;
};

struct LinkRec {
  uint32_t id = 0, outNode = 0, outPort = 0, inNode = 0, inPort = 0;
};

using PortPair = std::pair<uint32_t, uint32_t>;  // (output port, input port)

}  // namespace

struct PwEngine::Impl {
  PwEngine* owner = nullptr;
  EngineConfig cfg;

  // --- PipeWire objects (owned by the thread loop) ---
  pw_thread_loop* tloop = nullptr;
  pw_context* context = nullptr;
  pw_core* core = nullptr;
  spa_hook coreListener{};
  pw_registry* registry = nullptr;
  spa_hook registryListener{};
  pw_metadata* metadata = nullptr;
  spa_hook metadataListener{};
  uint32_t metadataId = SPA_ID_INVALID;
  pw_filter* filter = nullptr;
  spa_hook filterListener{};
  spa_source* timer = nullptr;
  std::vector<void*> inPorts, outPorts;

  struct OwnedNode {
    pw_proxy* proxy = nullptr;
    spa_hook listener{};
    std::string name;
    bool portsReady = false;  // has audio ports (configured by us or the session manager)
  };
  std::vector<std::unique_ptr<OwnedNode>> ownedNodes;

  // Who configures the virtual devices' ports (see configureOwnedPorts()).
  int initialSyncSeq = -1;
  bool initialSyncDone = false;
  bool sessionManager = false;  // a "default" metadata object exists (WirePlumber)
  std::chrono::steady_clock::time_point startedAt{};

  struct ManagedLink {
    Impl* impl = nullptr;
    pw_proxy* proxy = nullptr;
    spa_hook listener{};
    PortPair key{};
    bool dead = false;
  };
  std::map<PortPair, std::unique_ptr<ManagedLink>> links;

  // --- graph mirror (PipeWire thread only, read by UI under the loop lock) ---
  std::map<uint32_t, NodeRec> nodes;
  std::map<uint32_t, PortRec> ports;
  std::map<uint32_t, LinkRec> graphLinks;
  std::string defaultSink, defaultSource;
  std::string configuredSource;  // default.configured.audio.source (what WirePlumber saves)
  bool sourceClaimed = false;    // defaultSourceNode written since the metadata appeared
  bool tearingDown = false;
  // Last real (non-SweetCandy) defaults: where "System default" keeps pointing
  // after the user makes a SweetCandy device the session default.
  std::string lastRealSink, lastRealSource;
  std::vector<std::string> stripTargets, busTargets;
  uint32_t engineNode = SPA_ID_INVALID;
  bool needReconcile = false;

  // --- state ---
  std::atomic<EngineState> state{EngineState::Stopped};
  mutable std::mutex errMutex;
  std::string lastError;

  // --- real-time side ---
  TripleBuffer<MixerParams> params;
  std::atomic<Mixer*> active{nullptr};
  std::vector<std::pair<Mixer*, unsigned long long>> retired;  // (mixer, cycle at swap)
  std::atomic<int> wantedRate{0};
  EngineMeters meters;
  const float* inBuf[kMaxStrips * 2] = {};
  float* outBuf[kMaxBuses * 2] = {};
  float loadSmooth = 0.0f;

  void setError(const std::string& e) {
    std::lock_guard<std::mutex> g(errMutex);
    lastError = e;
  }

  // ======================= real-time process =======================
  static void onProcess(void* data, spa_io_position* pos) {
    auto* d = static_cast<Impl*>(data);
    dsp::ScopedNoDenormals noDenormals;
    const auto t0 = std::chrono::steady_clock::now();
    const uint32_t n = pos->clock.duration;
    const int rate = static_cast<int>(pos->clock.rate.denom);
    const Layout& l = d->cfg.layout;

    for (int i = 0; i < l.strips() * 2; ++i)
      d->inBuf[i] = static_cast<const float*>(pw_filter_get_dsp_buffer(d->inPorts[i], n));
    for (int i = 0; i < l.buses() * 2; ++i)
      d->outBuf[i] = static_cast<float*>(pw_filter_get_dsp_buffer(d->outPorts[i], n));

    Mixer* m = d->active.load(std::memory_order_acquire);
    if (m && static_cast<int>(m->sampleRate()) == rate) {
      bool changed = false;
      const MixerParams& p = d->params.read(&changed);
      m->process(p, changed, d->inBuf, d->outBuf, static_cast<int>(n), &d->meters);
    } else {
      // Rate changed under us (or no mixer yet): output silence and ask the
      // control thread to build a mixer for the new rate. Never allocate here.
      for (int i = 0; i < l.buses() * 2; ++i)
        if (d->outBuf[i]) std::memset(d->outBuf[i], 0, sizeof(float) * n);
      d->wantedRate.store(rate, std::memory_order_relaxed);
    }

    const double budget = rate > 0 ? double(n) / rate : 0.0;
    const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (budget > 0) {
      const float load = static_cast<float>(used / budget);
      d->loadSmooth = d->loadSmooth * 0.95f + load * 0.05f;
      d->meters.dspLoad.store(d->loadSmooth, std::memory_order_relaxed);
      d->meters.peakLoad.raise(load);
      if (load > 1.0f) d->meters.overruns.fetch_add(1, std::memory_order_relaxed);
    }
    d->meters.sampleRate.store(rate, std::memory_order_relaxed);
    d->meters.quantum.store(static_cast<int>(n), std::memory_order_relaxed);
    d->meters.cycles.fetch_add(1, std::memory_order_release);
  }

  // ======================= control-thread housekeeping =======================
  static void onTimer(void* data, uint64_t) {
    auto* d = static_cast<Impl*>(data);
    const unsigned long long cycles = d->meters.cycles.load(std::memory_order_acquire);
    // Free mixers the audio thread can no longer be using.
    d->retired.erase(std::remove_if(d->retired.begin(), d->retired.end(),
                                    [&](auto& r) {
                                      if (cycles > r.second + 2) {
                                        delete r.first;
                                        return true;
                                      }
                                      return false;
                                    }),
                     d->retired.end());
    const int want = d->wantedRate.exchange(0, std::memory_order_relaxed);
    Mixer* cur = d->active.load(std::memory_order_acquire);
    if (want > 0 && (!cur || static_cast<int>(cur->sampleRate()) != want)) {
      pw_log_info("bunnymix: graph rate is %d Hz, rebuilding DSP", want);
      auto* fresh = new Mixer(d->cfg.layout, static_cast<float>(want));
      Mixer* old = d->active.exchange(fresh, std::memory_order_acq_rel);
      if (old) d->retired.emplace_back(old, cycles);
    }
    if (d->needReconcile) d->reconcile();
    if (d->initialSyncDone && d->sessionManager) {
      const auto waited = std::chrono::steady_clock::now() - d->startedAt;
      d->configureOwnedPorts(waited > std::chrono::milliseconds(kPortConfigGraceMs));
    }
  }

  // ======================= graph mirror =======================
  const NodeRec* nodeByName(const std::string& name) const {
    if (name.empty()) return nullptr;
    for (const auto& [id, n] : nodes)
      if (n.name == name) return &n;
    return nullptr;
  }

  std::vector<const PortRec*> audioPorts(uint32_t node, bool out) const {
    std::vector<const PortRec*> v;
    for (const auto& [id, p] : ports)
      if (p.node == node && p.out == out && p.audio) v.push_back(&p);
    return v;  // std::map keeps them ordered by id
  }

  /// Picks (left, right) ports: FL/FR, else a MONO port for both, else the first two.
  static std::pair<const PortRec*, const PortRec*> stereoPair(const std::vector<const PortRec*>& v) {
    const PortRec *fl = nullptr, *fr = nullptr, *mono = nullptr;
    for (auto* p : v) {
      if (p->channel == "FL") fl = p;
      else if (p->channel == "FR") fr = p;
      else if (p->channel == "MONO") mono = p;
    }
    if (fl && fr) return {fl, fr};
    if (mono) return {mono, mono};
    if (v.size() == 1) return {v[0], v[0]};
    if (v.size() >= 2) return {v[0], v[1]};
    return {nullptr, nullptr};
  }

  /// "@default" resolves through the session manager's default — but never to
  /// one of our own nodes (that would be a feedback loop). See default_device.h.
  std::string resolve(const std::string& target, bool source) const {
    if (target.empty()) return {};
    if (target != "@default") {
      const NodeRec* n = nodeByName(target);
      return (n && n->ours) ? std::string() : target;
    }
    std::vector<DefaultCandidate> cands;
    cands.reserve(nodes.size());
    for (const auto& [id, n] : nodes)
      if (startsWith(n.mediaClass, "Audio/")) cands.push_back({id, n.name, n.mediaClass, n.priority});
    return pickDefaultDevice(cands, source ? defaultSource : defaultSink, source ? lastRealSource : lastRealSink,
                             source);
  }

  void setDefault(bool source, const std::string& name) {
    (source ? defaultSource : defaultSink) = name;
    if (!name.empty() && !isBunnyMixNodeName(name)) (source ? lastRealSource : lastRealSink) = name;
  }

  /// The user's choice of default input, as wpctl set-default writes it.
  /// WirePlumber saves it and selects the device whenever it exists, so the
  /// choice survives reboots, and apps fall back to a real mic while SweetCandy
  /// is not running.
  void writeConfiguredSource(const std::string& name) {
    if (!metadata) return;
    if (name.empty()) {
      pw_metadata_set_property(metadata, PW_ID_CORE, "default.configured.audio.source", nullptr, nullptr);
    } else {
      const std::string v = "{\"name\":\"" + name + "\"}";
      pw_metadata_set_property(metadata, PW_ID_CORE, "default.configured.audio.source", "Spa:String:JSON", v.c_str());
    }
  }
  void claimDefaultSource() {
    if (sourceClaimed || !metadata || cfg.defaultSourceNode.empty()) return;
    sourceClaimed = true;
    if (configuredSource != cfg.defaultSourceNode) writeConfiguredSource(cfg.defaultSourceNode);
  }

  uint32_t enginePort(const std::string& portName) const {
    if (engineNode == SPA_ID_INVALID) return SPA_ID_INVALID;
    for (const auto& [id, p] : ports)
      if (p.node == engineNode && p.name == portName) return id;
    return SPA_ID_INVALID;
  }

  static std::string stripPortName(const Layout& l, int s, int ch) {
    const char* c = ch ? "FR" : "FL";
    if (s < l.hwInputs) return "in_hw" + std::to_string(s + 1) + "_" + c;
    return "in_v" + std::to_string(s - l.hwInputs + 1) + "_" + c;
  }
  static std::string busPortName(const Layout& l, int b, int ch) {
    const char* c = ch ? "FR" : "FL";
    if (b < l.aBuses) return "out_A" + std::to_string(b + 1) + "_" + c;
    return "out_B" + std::to_string(b - l.aBuses + 1) + "_" + c;
  }

  // ======================= link manager =======================
  void reconcile() {
    needReconcile = false;
    if (!core) return;
    // Purge links that died (removed by PipeWire or by the user).
    for (auto it = links.begin(); it != links.end();) {
      if (it->second->dead) {
        destroyLink(*it->second);
        it = links.erase(it);
      } else {
        ++it;
      }
    }
    if (engineNode == SPA_ID_INVALID) return;

    const Layout& l = cfg.layout;
    std::set<PortPair> want;
    auto addPair = [&](const PortRec* src, uint32_t dst) {
      if (src && dst != SPA_ID_INVALID) want.insert({src->id, dst});
    };
    auto addPairOut = [&](uint32_t src, const PortRec* dst) {
      if (dst && src != SPA_ID_INVALID) want.insert({src, dst->id});
    };

    for (int s = 0; s < l.strips(); ++s) {
      const NodeRec* src = nullptr;
      if (s < l.hwInputs) {
        const std::string name = resolve(stripTargets[s], true);
        src = nodeByName(name);
        if (src && src->ours) src = nullptr;
      } else {
        src = nodeByName(virtualInputNodeName(s - l.hwInputs));
      }
      if (!src) continue;
      auto [pl, pr] = stereoPair(audioPorts(src->id, true));
      addPair(pl, enginePort(stripPortName(l, s, 0)));
      addPair(pr, enginePort(stripPortName(l, s, 1)));
    }
    for (int b = 0; b < l.buses(); ++b) {
      const NodeRec* dst = nullptr;
      if (b < l.aBuses) {
        dst = nodeByName(resolve(busTargets[b], false));
        if (dst && dst->ours) dst = nullptr;
      } else {
        dst = nodeByName(virtualMicNodeName(b - l.aBuses));
      }
      if (!dst) continue;
      auto [pl, pr] = stereoPair(audioPorts(dst->id, false));
      addPairOut(enginePort(busPortName(l, b, 0)), pl);
      addPairOut(enginePort(busPortName(l, b, 1)), pr);
    }

    // Remove managed links that are no longer wanted.
    for (auto it = links.begin(); it != links.end();) {
      if (!want.count(it->first)) {
        destroyLink(*it->second);
        it = links.erase(it);
      } else {
        ++it;
      }
    }
    // Create missing ones (unless an identical link already exists in the graph).
    for (const auto& pp : want) {
      if (links.count(pp)) continue;
      bool exists = false;
      for (const auto& [id, lr] : graphLinks)
        if (lr.outPort == pp.first && lr.inPort == pp.second) exists = true;
      if (!exists) createLink(pp);
    }
  }

  void createLink(const PortPair& pp) {
    auto op = ports.find(pp.first), ip = ports.find(pp.second);
    if (op == ports.end() || ip == ports.end()) return;
    pw_properties* props = pw_properties_new(nullptr, nullptr);
    pw_properties_setf(props, PW_KEY_LINK_OUTPUT_NODE, "%u", op->second.node);
    pw_properties_setf(props, PW_KEY_LINK_OUTPUT_PORT, "%u", pp.first);
    pw_properties_setf(props, PW_KEY_LINK_INPUT_NODE, "%u", ip->second.node);
    pw_properties_setf(props, PW_KEY_LINK_INPUT_PORT, "%u", pp.second);
    pw_properties_set(props, PW_KEY_OBJECT_LINGER, "false");
    auto* proxy = static_cast<pw_proxy*>(
        pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &props->dict, 0));
    pw_properties_free(props);
    if (!proxy) return;
    auto ml = std::make_unique<ManagedLink>();
    ml->impl = this;
    ml->proxy = proxy;
    ml->key = pp;
    static const pw_proxy_events ev = [] {
      pw_proxy_events e{};
      e.version = PW_VERSION_PROXY_EVENTS;
      e.removed = [](void* data) {
        auto* m = static_cast<ManagedLink*>(data);
        m->dead = true;
        m->impl->needReconcile = true;
      };
      e.error = [](void* data, int, int res, const char* message) {
        auto* m = static_cast<ManagedLink*>(data);
        pw_log_warn("bunnymix: link %u->%u failed: %s (%s)", m->key.first, m->key.second, message,
                    spa_strerror(res));
        m->dead = true;
      };
      return e;
    }();
    pw_proxy_add_listener(proxy, &ml->listener, &ev, ml.get());
    links.emplace(pp, std::move(ml));
  }

  static void destroyLink(ManagedLink& ml) {
    spa_hook_remove(&ml.listener);
    if (ml.proxy) pw_proxy_destroy(ml.proxy);
    ml.proxy = nullptr;
  }

  // ======================= registry =======================
  static void onGlobal(void* data, uint32_t id, uint32_t, const char* type, uint32_t, const spa_dict* props) {
    auto* d = static_cast<Impl*>(data);
    if (std::strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
      NodeRec n;
      n.id = id;
      n.name = str(dictGet(props, PW_KEY_NODE_NAME));
      n.desc = str(dictGet(props, PW_KEY_NODE_DESCRIPTION));
      if (n.desc.empty()) n.desc = str(dictGet(props, PW_KEY_NODE_NICK));
      if (n.desc.empty()) n.desc = str(dictGet(props, PW_KEY_APP_NAME));
      if (n.desc.empty()) n.desc = n.name;
      n.mediaClass = str(dictGet(props, PW_KEY_MEDIA_CLASS));
      n.appName = str(dictGet(props, PW_KEY_APP_NAME));
      n.mediaName = str(dictGet(props, PW_KEY_MEDIA_NAME));
      if (const char* s = dictGet(props, PW_KEY_OBJECT_SERIAL)) n.serial = std::strtoull(s, nullptr, 10);
      if (const char* s = dictGet(props, PW_KEY_PRIORITY_SESSION)) n.priority = std::atoi(s);
      n.ours = isBunnyMixNodeName(n.name);
      if (n.name == "bunnymix.engine") d->engineNode = id;
      d->nodes[id] = n;
    } else if (std::strcmp(type, PW_TYPE_INTERFACE_Port) == 0) {
      PortRec p;
      p.id = id;
      const char* nid = dictGet(props, PW_KEY_NODE_ID);
      if (!nid) return;
      p.node = static_cast<uint32_t>(std::strtoul(nid, nullptr, 10));
      p.out = str(dictGet(props, PW_KEY_PORT_DIRECTION)) == "out";
      p.name = str(dictGet(props, PW_KEY_PORT_NAME));
      p.channel = str(dictGet(props, PW_KEY_AUDIO_CHANNEL));
      p.monitor = str(dictGet(props, PW_KEY_PORT_MONITOR)) == "true";
      const std::string fmt = str(dictGet(props, PW_KEY_FORMAT_DSP));
      p.audio = fmt.empty() || fmt.find("audio") != std::string::npos;
      d->ports[id] = p;
    } else if (std::strcmp(type, PW_TYPE_INTERFACE_Link) == 0) {
      LinkRec lr;
      lr.id = id;
      auto u = [&](const char* k) {
        const char* v = dictGet(props, k);
        return v ? static_cast<uint32_t>(std::strtoul(v, nullptr, 10)) : SPA_ID_INVALID;
      };
      lr.outNode = u(PW_KEY_LINK_OUTPUT_NODE);
      lr.outPort = u(PW_KEY_LINK_OUTPUT_PORT);
      lr.inNode = u(PW_KEY_LINK_INPUT_NODE);
      lr.inPort = u(PW_KEY_LINK_INPUT_PORT);
      d->graphLinks[id] = lr;
    } else if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0) {
      if (d->metadata || str(dictGet(props, PW_KEY_METADATA_NAME)) != "default") return;
      d->metadata = static_cast<pw_metadata*>(
          pw_registry_bind(d->registry, id, PW_TYPE_INTERFACE_Metadata, PW_VERSION_METADATA, 0));
      d->metadataId = id;
      static const pw_metadata_events mev = [] {
        pw_metadata_events e{};
        e.version = PW_VERSION_METADATA_EVENTS;
        e.property = [](void* data, uint32_t subject, const char* key, const char*, const char* value) -> int {
          auto* d = static_cast<Impl*>(data);
          if (subject != PW_ID_CORE) return 0;
          if (!key) {
            d->defaultSink.clear();
            d->defaultSource.clear();
          } else if (std::strcmp(key, "default.audio.sink") == 0) {
            d->setDefault(false, parseNameJson(value));
          } else if (std::strcmp(key, "default.audio.source") == 0) {
            d->setDefault(true, parseNameJson(value));
          } else if (std::strcmp(key, "default.configured.audio.source") == 0) {
            d->configuredSource = parseNameJson(value);
            return 0;
          } else {
            return 0;
          }
          d->reconcile();
          d->notify();
          return 0;
        };
        return e;
      }();
      pw_metadata_add_listener(d->metadata, &d->metadataListener, &mev, d);
      // Properties arrive first (listeners get the current ones on add), so
      // the claim can compare against what is configured. A restarted
      // WirePlumber publishes a new metadata object: claim again then.
      d->sourceClaimed = false;
      d->claimDefaultSource();
      return;
    } else {
      return;
    }
    d->reconcile();
    d->notify();
  }

  static void onGlobalRemove(void* data, uint32_t id) {
    auto* d = static_cast<Impl*>(data);
    if (!d->tearingDown) {
      auto n = d->nodes.find(id);
      const bool mine = id == d->engineNode ||
                        (n != d->nodes.end() && std::any_of(d->ownedNodes.begin(), d->ownedNodes.end(),
                                                            [&](const auto& on) { return on->name == n->second.name; }));
      if (mine) {
        // Someone removed a SweetCandy device: the app restarts the engine.
        d->setError("a SweetCandy device was removed");
        d->state = EngineState::Error;
      }
    }
    bool changed = d->nodes.erase(id) + d->ports.erase(id) + d->graphLinks.erase(id) > 0;
    if (id == d->engineNode) d->engineNode = SPA_ID_INVALID;
    if (id == d->metadataId && d->metadata) {
      spa_hook_remove(&d->metadataListener);
      pw_proxy_destroy(reinterpret_cast<pw_proxy*>(d->metadata));
      d->metadata = nullptr;
      d->metadataId = SPA_ID_INVALID;
    }
    if (changed) {
      d->reconcile();
      d->notify();
    }
  }

  void notify() {
    if (owner && owner->onGraphChanged) owner->onGraphChanged();
  }

  // ======================= setup / teardown =======================
  bool createVirtualNode(const std::string& name, const std::string& desc, const char* mediaClass) {
    pw_properties* props = pw_properties_new(
        "factory.name", "support.null-audio-sink", PW_KEY_NODE_NAME, name.c_str(), PW_KEY_NODE_DESCRIPTION,
        desc.c_str(), PW_KEY_MEDIA_CLASS, mediaClass, "audio.position", "FL,FR", "monitor.channel-volumes", "true",
        PW_KEY_OBJECT_LINGER, "false", "priority.session", "200", "device.icon-name", "audio-card", nullptr);
    pw_properties_setf(props, PW_KEY_NODE_LATENCY, "%d/48000", cfg.quantum);
    auto* proxy = static_cast<pw_proxy*>(
        pw_core_create_object(core, "adapter", PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, &props->dict, 0));
    pw_properties_free(props);
    if (!proxy) return false;
    // Ports are configured later, by the session manager or by us: see
    // configureOwnedPorts().
    auto on = std::make_unique<OwnedNode>();
    on->proxy = proxy;
    on->name = name;
    ownedNodes.push_back(std::move(on));
    return true;
  }

  /// An adapter node only grows ports once its PortConfig is set, which is
  /// normally the session manager's job.
  ///
  /// With WirePlumber running we must leave it to WirePlumber: if we set the
  /// PortConfig first, WirePlumber's own (identical) PortConfig changes nothing,
  /// the change notification it waits for never arrives, and its setup of our
  /// device never completes. WirePlumber 0.4 then holds back *all* new links
  /// while the device is pending, so apps started later get no audio at all
  /// (found by tests/e2e/run_e2e_wp.py).
  ///
  /// So: after the first registry round-trip we know whether a session manager
  /// is present (it publishes the "default" metadata). Without one we configure
  /// every device at once; with one we only step in for a device that still has
  /// no ports after kPortConfigGraceMs.
  static constexpr int kPortConfigGraceMs = 3000;

  bool hasAudioPorts(const std::string& nodeName) const {
    const NodeRec* n = nodeByName(nodeName);
    return n && !audioPorts(n->id, true).empty() && !audioPorts(n->id, false).empty();
  }

  void configureOwnedPorts(bool force) {
    for (auto& on : ownedNodes) {
      if (on->portsReady || !on->proxy) continue;
      if (hasAudioPorts(on->name)) {
        on->portsReady = true;
        continue;
      }
      if (!force) continue;
      if (sessionManager)
        pw_log_warn("bunnymix: session manager did not configure %s, configuring it ourselves", on->name.c_str());
      configurePorts(reinterpret_cast<pw_node*>(on->proxy));
      on->portsReady = true;
    }
  }

  void onInitialSync() {
    initialSyncDone = true;
    sessionManager = metadata != nullptr;
    pw_log_info("bunnymix: session manager %s", sessionManager ? "present, it configures our devices" : "absent");
    if (!sessionManager) configureOwnedPorts(true);
  }

  /// DSP mode (one float port per channel) plus monitor ports — the same
  /// PortConfig WirePlumber uses.
  static void configurePorts(pw_node* node) {
    uint8_t fmtBuf[512], buf[1024];
    spa_pod_builder fb = SPA_POD_BUILDER_INIT(fmtBuf, sizeof(fmtBuf));
    spa_audio_info_raw info{};
    info.format = SPA_AUDIO_FORMAT_F32P;
    info.rate = 48000;
    info.channels = 2;
    info.position[0] = SPA_AUDIO_CHANNEL_FL;
    info.position[1] = SPA_AUDIO_CHANNEL_FR;
    spa_pod* format = spa_format_audio_raw_build(&fb, SPA_PARAM_Format, &info);
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    auto* param = static_cast<spa_pod*>(spa_pod_builder_add_object(
        &b, SPA_TYPE_OBJECT_ParamPortConfig, SPA_PARAM_PortConfig, SPA_PARAM_PORT_CONFIG_direction,
        SPA_POD_Id(SPA_DIRECTION_INPUT), SPA_PARAM_PORT_CONFIG_mode, SPA_POD_Id(SPA_PARAM_PORT_CONFIG_MODE_dsp),
        SPA_PARAM_PORT_CONFIG_monitor, SPA_POD_Bool(true), SPA_PARAM_PORT_CONFIG_format, SPA_POD_Pod(format)));
    pw_node_set_param(node, SPA_PARAM_PortConfig, 0, param);
  }

  bool createFilter() {
    pw_properties* props = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Filter", PW_KEY_MEDIA_ROLE, "DSP", PW_KEY_NODE_NAME,
        "bunnymix.engine", PW_KEY_NODE_DESCRIPTION, "SweetCandy Engine", PW_KEY_NODE_ALWAYS_PROCESS, "true",
        PW_KEY_NODE_WANT_DRIVER, "true", PW_KEY_NODE_RATE, "1/48000", PW_KEY_APP_NAME, "SweetCandy",
        PW_KEY_APP_ICON_NAME, "bunnymix", nullptr);
    pw_properties_setf(props, PW_KEY_NODE_LATENCY, "%d/48000", cfg.quantum);

    static const pw_filter_events fev = [] {
      pw_filter_events e{};
      e.version = PW_VERSION_FILTER_EVENTS;
      e.process = &Impl::onProcess;
      e.state_changed = [](void* data, pw_filter_state, pw_filter_state st, const char* error) {
        auto* d = static_cast<Impl*>(data);
        switch (st) {
          case PW_FILTER_STATE_ERROR:
            d->setError(error ? error : "filter error");
            d->state = EngineState::Error;
            break;
          case PW_FILTER_STATE_PAUSED:
          case PW_FILTER_STATE_STREAMING:
            d->state = EngineState::Running;
            break;
          case PW_FILTER_STATE_UNCONNECTED:
            if (d->state != EngineState::Error) d->state = EngineState::Connecting;
            break;
          default:
            break;
        }
      };
      return e;
    }();

    filter = pw_filter_new(core, "SweetCandy Engine", props);  // takes ownership of props
    if (!filter) return false;
    pw_filter_add_listener(filter, &filterListener, &fev, this);

    const Layout& l = cfg.layout;
    auto addPort = [&](pw_direction dir, const std::string& name, const char* ch) {
      return pw_filter_add_port(filter, dir, PW_FILTER_PORT_FLAG_MAP_BUFFERS, 0,
                                pw_properties_new(PW_KEY_FORMAT_DSP, "32 bit float mono audio", PW_KEY_PORT_NAME,
                                                  name.c_str(), PW_KEY_AUDIO_CHANNEL, ch, nullptr),
                                nullptr, 0);
    };
    for (int s = 0; s < l.strips(); ++s)
      for (int ch = 0; ch < 2; ++ch) inPorts.push_back(addPort(PW_DIRECTION_INPUT, stripPortName(l, s, ch), ch ? "FR" : "FL"));
    for (int b = 0; b < l.buses(); ++b)
      for (int ch = 0; ch < 2; ++ch) outPorts.push_back(addPort(PW_DIRECTION_OUTPUT, busPortName(l, b, ch), ch ? "FR" : "FL"));
    for (void* p : inPorts)
      if (!p) return false;
    for (void* p : outPorts)
      if (!p) return false;
    return pw_filter_connect(filter, PW_FILTER_FLAG_RT_PROCESS, nullptr, 0) == 0;
  }

  void teardownLocked() {
    tearingDown = true;
    for (auto& [k, ml] : links) destroyLink(*ml);
    links.clear();
    if (timer && tloop) pw_loop_destroy_source(pw_thread_loop_get_loop(tloop), timer);
    timer = nullptr;
    if (filter) {
      spa_hook_remove(&filterListener);
      pw_filter_destroy(filter);
      filter = nullptr;
    }
    inPorts.clear();
    outPorts.clear();
    for (auto& n : ownedNodes)
      if (n->proxy) pw_proxy_destroy(n->proxy);
    ownedNodes.clear();
    if (metadata) {
      spa_hook_remove(&metadataListener);
      pw_proxy_destroy(reinterpret_cast<pw_proxy*>(metadata));
      metadata = nullptr;
    }
    if (registry) {
      spa_hook_remove(&registryListener);
      pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
      registry = nullptr;
    }
    if (core) {
      spa_hook_remove(&coreListener);
      pw_core_disconnect(core);
      core = nullptr;
    }
    initialSyncDone = false;
    sourceClaimed = false;
    configuredSource.clear();
    tearingDown = false;
    sessionManager = false;
    initialSyncSeq = -1;
    nodes.clear();
    ports.clear();
    graphLinks.clear();
    engineNode = SPA_ID_INVALID;
    metadataId = SPA_ID_INVALID;
  }
};

// ============================================================================
PwEngine::PwEngine() : d(std::make_unique<Impl>()) { d->owner = this; }

PwEngine::~PwEngine() { stop(); }

bool PwEngine::start(const EngineConfig& cfgIn, std::string* error) {
  stop();
  std::call_once(gPwInit, [] { pw_init(nullptr, nullptr); });
  d->cfg = cfgIn;
  d->cfg.layout.clamp();
  d->cfg.quantum = std::clamp(d->cfg.quantum, 32, 4096);
  const Layout& l = d->cfg.layout;
  d->stripTargets = d->cfg.stripTargets;
  d->stripTargets.resize(l.strips());
  d->busTargets = d->cfg.busTargets;
  d->busTargets.resize(l.buses());
  d->lastRealSink = isBunnyMixNodeName(d->cfg.lastRealDefaultSink) ? std::string() : d->cfg.lastRealDefaultSink;
  d->lastRealSource =
      isBunnyMixNodeName(d->cfg.lastRealDefaultSource) ? std::string() : d->cfg.lastRealDefaultSource;
  d->params.write(d->cfg.params);
  d->state = EngineState::Connecting;
  d->setError({});

  // Build the 48 kHz mixer up front; a different graph rate swaps it later.
  d->active.store(new Mixer(l, 48000.0f));

  auto fail = [&](const std::string& msg) {
    d->setError(msg);
    if (error) *error = msg;
    d->state = EngineState::Error;
    stop();
    d->state = EngineState::Error;
    return false;
  };

  d->tloop = pw_thread_loop_new("bunnymix-pw", nullptr);
  if (!d->tloop) return fail("cannot create PipeWire thread loop");
  d->context = pw_context_new(pw_thread_loop_get_loop(d->tloop), nullptr, 0);
  if (!d->context) return fail("cannot create PipeWire context");
  if (pw_thread_loop_start(d->tloop) < 0) return fail("cannot start PipeWire thread");

  pw_thread_loop_lock(d->tloop);
  d->core = pw_context_connect(d->context, nullptr, 0);
  if (!d->core) {
    pw_thread_loop_unlock(d->tloop);
    return fail("cannot connect to PipeWire — is the pipewire service running?");
  }
  static const pw_core_events cev = [] {
    pw_core_events e{};
    e.version = PW_VERSION_CORE_EVENTS;
    e.error = [](void* data, uint32_t id, int, int res, const char* message) {
      auto* d = static_cast<Impl*>(data);
      if (id == PW_ID_CORE) {
        d->setError(std::string("PipeWire: ") + (message ? message : spa_strerror(res)));
        if (res == -EPIPE) {
          d->state = EngineState::Error;  // PipeWire went away: the app reconnects
          d->notify();
        }
      }
    };
    e.done = [](void* data, uint32_t id, int seq) {
      auto* d = static_cast<Impl*>(data);
      if (id == PW_ID_CORE && seq == d->initialSyncSeq && !d->initialSyncDone) d->onInitialSync();
    };
    return e;
  }();
  pw_core_add_listener(d->core, &d->coreListener, &cev, d.get());

  d->registry = pw_core_get_registry(d->core, PW_VERSION_REGISTRY, 0);
  static const pw_registry_events rev = [] {
    pw_registry_events e{};
    e.version = PW_VERSION_REGISTRY_EVENTS;
    e.global = &Impl::onGlobal;
    e.global_remove = &Impl::onGlobalRemove;
    return e;
  }();
  pw_registry_add_listener(d->registry, &d->registryListener, &rev, d.get());

  bool ok = true;
  for (int v = 0; v < l.virtualInputs; ++v) {
    const std::string label =
        v < int(d->cfg.virtualInputLabels.size()) ? d->cfg.virtualInputLabels[v] : "Input " + std::to_string(v + 1);
    ok &= d->createVirtualNode(virtualInputNodeName(v), "SweetCandy " + label, "Audio/Sink");
  }
  for (int b = 0; b < l.bBuses; ++b) {
    const std::string label =
        b < int(d->cfg.virtualMicLabels.size()) ? d->cfg.virtualMicLabels[b] : "Mic B" + std::to_string(b + 1);
    ok &= d->createVirtualNode(virtualMicNodeName(b), "SweetCandy " + label, "Audio/Source/Virtual");
  }
  ok &= d->createFilter();
  // Every global that exists now is announced before this round-trip
  // completes; then we know whether a session manager is running.
  d->startedAt = std::chrono::steady_clock::now();
  d->initialSyncSeq = pw_core_sync(d->core, PW_ID_CORE, 0);

  d->timer = pw_loop_add_timer(pw_thread_loop_get_loop(d->tloop), &Impl::onTimer, d.get());
  timespec value{0, 200 * 1000 * 1000}, interval{0, 200 * 1000 * 1000};
  pw_loop_update_timer(pw_thread_loop_get_loop(d->tloop), d->timer, &value, &interval, false);
  pw_thread_loop_unlock(d->tloop);

  if (!ok) return fail("cannot create SweetCandy nodes (missing PipeWire adapter/null-sink support?)");
  return true;
}

void PwEngine::stop() {
  if (d->tloop) {
    pw_thread_loop_lock(d->tloop);
    d->teardownLocked();
    pw_thread_loop_unlock(d->tloop);
    pw_thread_loop_stop(d->tloop);
  }
  if (d->context) pw_context_destroy(d->context);
  d->context = nullptr;
  if (d->tloop) pw_thread_loop_destroy(d->tloop);
  d->tloop = nullptr;
  // The audio thread is gone now; free every mixer.
  delete d->active.exchange(nullptr);
  for (auto& r : d->retired) delete r.first;
  d->retired.clear();
  if (d->state != EngineState::Error) d->state = EngineState::Stopped;
}

EngineState PwEngine::state() const { return d->state.load(); }

std::string PwEngine::lastError() const {
  std::lock_guard<std::mutex> g(d->errMutex);
  return d->lastError;
}

void PwEngine::setParams(const MixerParams& p) { d->params.write(p); }

void PwEngine::setStripTarget(int strip, const std::string& target) {
  if (!d->tloop) return;
  pw_thread_loop_lock(d->tloop);
  if (strip >= 0 && strip < int(d->stripTargets.size())) {
    d->stripTargets[strip] = target;
    d->reconcile();
  }
  pw_thread_loop_unlock(d->tloop);
}

void PwEngine::setBusTarget(int bus, const std::string& target) {
  if (!d->tloop) return;
  pw_thread_loop_lock(d->tloop);
  if (bus >= 0 && bus < int(d->busTargets.size())) {
    d->busTargets[bus] = target;
    d->reconcile();
  }
  pw_thread_loop_unlock(d->tloop);
}

bool PwEngine::moveStream(uint32_t streamId, const std::string& targetNodeName) {
  if (!d->tloop) return false;
  pw_thread_loop_lock(d->tloop);
  bool ok = false;
  const NodeRec* target = d->nodeByName(targetNodeName);
  if (d->metadata && target && d->nodes.count(streamId)) {
    // Same keys pipewire-pulse uses for "move-sink-input"; WirePlumber relinks.
    const std::string serial = std::to_string(target->serial);
    const std::string id = std::to_string(target->id);
    pw_metadata_set_property(d->metadata, streamId, "target.object", "Spa:Id", serial.c_str());
    pw_metadata_set_property(d->metadata, streamId, "target.node", "Spa:Id", id.c_str());
    ok = true;
  }
  pw_thread_loop_unlock(d->tloop);
  return ok;
}

void PwEngine::setDefaultSourceNode(const std::string& node) {
  if (!d->tloop) {
    d->cfg.defaultSourceNode = node;
    return;
  }
  pw_thread_loop_lock(d->tloop);
  const std::string was = d->cfg.defaultSourceNode;
  d->cfg.defaultSourceNode = node;
  if (!node.empty()) {
    d->sourceClaimed = false;
    d->claimDefaultSource();
  } else if (!was.empty() && d->configuredSource == was) {
    // Hand the default back to the real microphone it replaced.
    d->writeConfiguredSource(d->lastRealSource);
  }
  pw_thread_loop_unlock(d->tloop);
}

std::vector<DeviceInfo> PwEngine::devices() const {
  std::vector<DeviceInfo> out;
  if (!d->tloop) return out;
  pw_thread_loop_lock(d->tloop);
  for (const auto& [id, n] : d->nodes) {
    if (n.mediaClass.find("Audio") == std::string::npos) continue;
    DeviceInfo di;
    di.id = id;
    di.serial = n.serial;
    di.name = n.name;
    di.description = n.desc;
    di.mediaClass = n.mediaClass;
    di.appName = n.appName;
    di.mediaName = n.mediaName;
    di.ours = n.ours;
    di.outPorts = int(d->audioPorts(id, true).size());
    di.inPorts = int(d->audioPorts(id, false).size());
    for (const auto& [lid, lr] : d->graphLinks) {
      if (n.mediaClass == "Stream/Output/Audio" && lr.outNode == id) di.linkedTo = lr.inNode;
      if (n.mediaClass == "Stream/Input/Audio" && lr.inNode == id) di.linkedTo = lr.outNode;
    }
    out.push_back(std::move(di));
  }
  pw_thread_loop_unlock(d->tloop);
  return out;
}

std::string PwEngine::defaultSinkName() const {
  if (!d->tloop) return {};
  pw_thread_loop_lock(d->tloop);
  std::string s = d->defaultSink;
  pw_thread_loop_unlock(d->tloop);
  return s;
}

std::string PwEngine::effectiveDefaultName(bool source) const {
  if (!d->tloop) return {};
  pw_thread_loop_lock(d->tloop);
  std::string s = d->resolve("@default", source);
  pw_thread_loop_unlock(d->tloop);
  return s;
}

std::string PwEngine::lastRealDefaultName(bool source) const {
  if (!d->tloop) return {};
  pw_thread_loop_lock(d->tloop);
  std::string s = source ? d->lastRealSource : d->lastRealSink;
  pw_thread_loop_unlock(d->tloop);
  return s;
}

std::string PwEngine::defaultSourceName() const {
  if (!d->tloop) return {};
  pw_thread_loop_lock(d->tloop);
  std::string s = d->defaultSource;
  pw_thread_loop_unlock(d->tloop);
  return s;
}

int PwEngine::managedLinkCount() const {
  if (!d->tloop) return 0;
  pw_thread_loop_lock(d->tloop);
  int n = 0;
  for (const auto& [k, ml] : d->links) n += ml->dead ? 0 : 1;
  pw_thread_loop_unlock(d->tloop);
  return n;
}

uint32_t PwEngine::engineNodeId() const { return d->engineNode; }

int PwEngine::sessionManagerState() const {
  if (!d->tloop) return -1;
  pw_thread_loop_lock(d->tloop);
  const int s = d->initialSyncDone ? (d->sessionManager ? 1 : 0) : -1;
  pw_thread_loop_unlock(d->tloop);
  return s;
}

int PwEngine::latencySamples() const {
  int m = 0;
  for (int s = 0; s < d->cfg.layout.strips(); ++s)
    m = std::max(m, d->meters.strip[s].latencySamples.load(std::memory_order_relaxed));
  return m;
}

EngineMeters& PwEngine::meters() { return d->meters; }
const Layout& PwEngine::layout() const { return d->cfg.layout; }

}  // namespace bm
