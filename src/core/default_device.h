// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — what "System default" means for a strip input or an A bus.
//
// The session manager (WirePlumber) keeps one default sink and one default
// source. SweetCandy can never use one of its own devices for "System default"
// (that would feed the mix back into itself), but users are told to make
// "SweetCandy Desktop" their default output, so that case is the normal one.
//
// Choice, in order:
//   1. the session manager's default, if it is a real (non-SweetCandy) device
//      that exists now;
//   2. the last real device that was the default, if it still exists — when
//      the user switches the default to SweetCandy Desktop, A1 stays on the
//      headphones they were just using;
//   3. the real device with the highest priority.session, which is how
//      WirePlumber itself ranks devices (analog/USB above HDMI). For sources,
//      hardware (Audio/Source) wins over other apps' virtual sources. Ties go
//      to the lowest node id, so the result is stable.
//
// Pure function on plain data: unit-tested without PipeWire.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bm {

struct DefaultCandidate {
  uint32_t id = 0;
  std::string name;        // node.name
  std::string mediaClass;  // Audio/Sink, Audio/Source, Audio/Source/Virtual, ...
  int priority = 0;        // priority.session
};

/// True for node names SweetCandy itself creates ("bunnymix.*").
bool isBunnyMixNodeName(const std::string& name);

/// Can this node serve as the default for this direction?
bool isDefaultCandidate(const DefaultCandidate& c, bool source);

/// node.name to use for "@default", or "" if no real device exists.
std::string pickDefaultDevice(const std::vector<DefaultCandidate>& nodes, const std::string& sessionDefault,
                              const std::string& lastRealDefault, bool source);

}  // namespace bm
