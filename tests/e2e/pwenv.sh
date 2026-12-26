#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Starts a private, throw-away PipeWire daemon (own XDG_RUNTIME_DIR, no sound
# card needed) so SweetCandy can be tested end to end on CI, in a container, or
# on your desktop without touching your real audio session.
#
#   source tests/e2e/pwenv.sh start                # exports XDG_RUNTIME_DIR etc.
#   source tests/e2e/pwenv.sh start --wireplumber  # ... plus a WirePlumber session manager
#   source tests/e2e/pwenv.sh stop                 # stops ONLY the processes it started
#
# Without --wireplumber no session manager runs: SweetCandy configures and links
# its own ports, and the test harness does the same for its helper streams.
# With --wireplumber the graph behaves like a desktop session (WirePlumber
# picks defaults, links apps, configures device ports). Bluetooth monitoring is
# switched off in the private config: it needs systemd-logind, which CI
# containers do not have (WirePlumber 0.4 exits without it).
BM_PWENV_DIR="${BM_PWENV_DIR:-${TMPDIR:-/tmp}/bunnymix-pwenv}"

pwenv_start() {
  mkdir -p "$BM_PWENV_DIR/runtime" "$BM_PWENV_DIR/home"
  chmod 700 "$BM_PWENV_DIR/runtime"
  export XDG_RUNTIME_DIR="$BM_PWENV_DIR/runtime"
  export HOME="$BM_PWENV_DIR/home"
  export XDG_CONFIG_HOME="$HOME/.config"
  export PIPEWIRE_LOG_SYSTEMD=false
  touch "$BM_PWENV_DIR/pids"
  if [ ! -S "$XDG_RUNTIME_DIR/bus" ]; then
    dbus-daemon --session --address="unix:path=$XDG_RUNTIME_DIR/bus" --fork --nopidfile \
      --print-pid >> "$BM_PWENV_DIR/pids" 2>/dev/null || true
  fi
  export DBUS_SESSION_BUS_ADDRESS="unix:path=$XDG_RUNTIME_DIR/bus"
  if [ ! -S "$XDG_RUNTIME_DIR/pipewire-0" ]; then
    pipewire > "$BM_PWENV_DIR/pipewire.log" 2>&1 &
    echo $! >> "$BM_PWENV_DIR/pids"
  fi
  for _ in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/pipewire-0" ] && break; sleep 0.1; done
  sleep 0.5
  if [ "${2:-}" = "--wireplumber" ]; then
    # WirePlumber 0.4 (Lua) and 0.5 (SPA-JSON) drop-ins; each version ignores the other.
    mkdir -p "$XDG_CONFIG_HOME/wireplumber/bluetooth.lua.d" "$XDG_CONFIG_HOME/wireplumber/wireplumber.conf.d"
    printf 'bluez_monitor.enabled = false\nbluez_midi_monitor.enabled = false\n' \
      > "$XDG_CONFIG_HOME/wireplumber/bluetooth.lua.d/80-bunnymix-test-no-bluetooth.lua"
    printf 'wireplumber.profiles = {\n  main = {\n    monitor.bluez = disabled\n    monitor.bluez-midi = disabled\n  }\n}\n' \
      > "$XDG_CONFIG_HOME/wireplumber/wireplumber.conf.d/80-bunnymix-test-no-bluetooth.conf"
    # Never start a second session manager in the same private session (two
    # WirePlumbers fight over every device and link).
    if ! { [ -f "$BM_PWENV_DIR/wireplumber.pid" ] && kill -0 "$(cat "$BM_PWENV_DIR/wireplumber.pid")" 2>/dev/null; }; then
      # forget the default devices and where apps played in an earlier run
      rm -f "${BM_PWENV_DIR:?}"/home/.local/state/wireplumber/{restore-stream,default-nodes}
      wireplumber > "$BM_PWENV_DIR/wireplumber.log" 2>&1 &
      echo $! >> "$BM_PWENV_DIR/pids"
      echo $! > "$BM_PWENV_DIR/wireplumber.pid"
    fi
    # Ready once it has published the "default" metadata object.
    for _ in $(seq 50); do pw-cli ls Metadata 2>/dev/null | grep -q '"default"' && break; sleep 0.1; done
    sleep 0.5
  fi
}

pwenv_stop() {
  if [ -f "$BM_PWENV_DIR/pids" ]; then
    while read -r pid; do [ -n "$pid" ] && { kill "$pid" 2>/dev/null || true; }; done < "$BM_PWENV_DIR/pids"
    rm -f "$BM_PWENV_DIR/pids" "$BM_PWENV_DIR/wireplumber.pid"
  fi
  sleep 0.3
  rm -f "$BM_PWENV_DIR/runtime/pipewire-0" "$BM_PWENV_DIR/runtime/pipewire-0-manager" \
        "$BM_PWENV_DIR/runtime/"*.lock "$BM_PWENV_DIR/runtime/bus" 2>/dev/null
}

case "${1:-start}" in
  start) pwenv_start "$@" ;;
  stop) pwenv_stop ;;
esac
