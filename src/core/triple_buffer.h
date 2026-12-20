// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — lock-free single-producer / single-consumer triple buffer.
//
// The UI thread publishes complete parameter snapshots; the audio thread picks
// up the newest one at the start of each cycle. Neither side ever blocks or
// allocates, and the reader never sees a half-written snapshot.
#pragma once

#include <atomic>
#include <cstdint>

namespace bm {

template <typename T>
class TripleBuffer {
 public:
  explicit TripleBuffer(const T& initial = T{}) {
    for (auto& b : buf_) b = initial;
  }

  // ---- writer side (one thread) ----
  T& writeSlot() { return buf_[back_]; }
  void publish() {
    const uint8_t prev = mid_.exchange(static_cast<uint8_t>(back_ | kDirty), std::memory_order_acq_rel);
    back_ = prev & kIndex;
  }
  void write(const T& v) {
    writeSlot() = v;
    publish();
  }

  // ---- reader side (one thread, RT-safe) ----
  /// Returns the newest published value; `changed` tells whether it is new.
  const T& read(bool* changed = nullptr) {
    const bool dirty = (mid_.load(std::memory_order_acquire) & kDirty) != 0;
    if (dirty) {
      const uint8_t prev = mid_.exchange(static_cast<uint8_t>(front_), std::memory_order_acq_rel);
      front_ = prev & kIndex;
    }
    if (changed) *changed = dirty;
    return buf_[front_];
  }

 private:
  static constexpr uint8_t kDirty = 0x4, kIndex = 0x3;
  T buf_[3];
  int front_ = 0;
  int back_ = 2;
  std::atomic<uint8_t> mid_{1};
};

}  // namespace bm
