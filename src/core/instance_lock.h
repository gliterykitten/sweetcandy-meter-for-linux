// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — single-instance guard.
//
// The GUI and the headless engine both create the same virtual devices
// (bunnymix.vin1 ...). Two copies would fight over them, so whichever starts
// first holds an flock() on $XDG_RUNTIME_DIR/bunnymix.lock; the kernel drops it
// automatically if the process dies.
#pragma once

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <cstdlib>
#include <string>

namespace bm {

class InstanceLock {
 public:
  bool acquire() {
    const char* rt = std::getenv("XDG_RUNTIME_DIR");
    path_ = std::string(rt && *rt ? rt : "/tmp") + "/bunnymix.lock";
    fd_ = ::open(path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd_ < 0) return true;  // cannot lock -> do not block the user
    if (::flock(fd_, LOCK_EX | LOCK_NB) != 0) {
      ::close(fd_);
      fd_ = -1;
      return false;
    }
    return true;
  }
  ~InstanceLock() {
    if (fd_ >= 0) ::close(fd_);
  }
  const std::string& path() const { return path_; }

 private:
  int fd_ = -1;
  std::string path_;
};

}  // namespace bm
