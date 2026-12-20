#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Measures SweetCandy's RAM, CPU and audio latency in a private PipeWire +
# WirePlumber session (your real audio session is not touched).
#
#   tests/perf/measure.sh BUILD_DIR [OUT.jsonl]
#
# Environment overrides (to compare builds): BM_GUI_BIN, BM_ENGINE_BIN,
# BM_LATENCY_BIN, BM_PERF_SECONDS (sampling window, default 20), BM_GUI_ARGS
# (extra GUI arguments, e.g. "--renderer gpu"), BM_PERF_LABEL (label prefix).
#
# GUI numbers need a display. Without $DISPLAY the script starts Xvfb, where
# Qt Quick renders with Mesa's software rasteriser (llvmpipe): GUI CPU is then
# much higher than on a real GPU. Compare builds with each other, not with a
# desktop.
set -u
BUILD=$(cd "${1:?usage: measure.sh BUILD_DIR [OUT.jsonl]}" && pwd)
OUT=${2:-/dev/stdout}
HERE=$(cd "$(dirname "$0")" && pwd)
GUI=${BM_GUI_BIN:-$BUILD/bunnymix}
ENGINE=${BM_ENGINE_BIN:-$BUILD/bunnymix-engine}
LAT=${BM_LATENCY_BIN:-$BUILD/bunnymix-latency}
SECS=${BM_PERF_SECONDS:-20}
PY=${PYTHON:-python3}
WORK=$(mktemp -d "${TMPDIR:-/tmp}/bunnymix-perf.XXXX")
export BM_PWENV_DIR=$WORK/pwenv
# shellcheck source=../e2e/pwenv.sh
source "$HERE/../e2e/pwenv.sh" start --wireplumber >/dev/null 2>&1
XVFB_PID=
if [ -z "${DISPLAY:-}" ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
  Xvfb :93 -screen 0 1920x1080x24 >/dev/null 2>&1 &
  XVFB_PID=$!
  export DISPLAY=:93
  sleep 1
fi
export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-xcb}
PIDS=()
cleanup() {
  for p in "${PIDS[@]}"; do kill "$p" 2>/dev/null; done
  [ -n "$XVFB_PID" ] && kill "$XVFB_PID" 2>/dev/null
  source "$HERE/../e2e/pwenv.sh" stop >/dev/null 2>&1
  rm -rf "$WORK"
}
trap cleanup EXIT

# A headset (Audio/Sink) and a USB mic (a source we can play speech into).
pw-cli create-node adapter '{ factory.name=support.null-audio-sink node.name=fake_headset node.description="USB Headset" media.class=Audio/Sink audio.position=[FL,FR] object.linger=true priority.session=1100 }' >/dev/null
pw-cli create-node adapter '{ factory.name=support.null-audio-sink node.name=fake_mic node.description="USB Microphone" media.class=Audio/Source/Virtual audio.position=[FL,FR] object.linger=true priority.session=2100 }' >/dev/null
sleep 1

# Test audio: 120 s of speech (espeak-ng, if installed) and of chords.
"$PY" - "$WORK" <<'EOF'
import math, struct, sys, wave
w = wave.open(sys.argv[1] + "/music.wav", "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
frames = bytearray()
for i in range(48000 * 120):
    t = i / 48000.0
    chord = (220, 277.2, 329.6) if int(t / 2) % 2 == 0 else (196, 246.9, 293.7)
    v = sum(math.sin(2 * math.pi * f * t) for f in chord) * 0.08
    s = int(max(-1, min(1, v)) * 32767)
    frames += struct.pack("<hh", s, s)
w.writeframes(bytes(frames)); w.close()
EOF
if command -v espeak-ng >/dev/null; then
  TXT="Hello, this is a microphone test for the bunny mixer. The quick brown fox jumps over the lazy dog."
  for _ in $(seq 12); do echo "$TXT"; done | espeak-ng -s 150 -w "$WORK/speech.wav" --stdin 2>/dev/null
else
  cp "$WORK/music.wav" "$WORK/speech.wav"
fi

play() {  # file target-node
  pw-cat --playback "$1" -P "{ node.name=perf_play_$2 node.autoconnect=false }" >/dev/null 2>&1 &
  PIDS+=($!)
  for _ in $(seq 40); do pw-link -o 2>/dev/null | grep -q "^perf_play_$2:output_" && break; sleep 0.1; done
  local outs; outs=$(pw-link -o | grep "^perf_play_$2:output_")
  local fl; fl=$(echo "$outs" | head -1)
  local fr; fr=$(echo "$outs" | tail -1)
  for p in playback input; do
    pw-link "$fl" "$2:${p}_FL" 2>/dev/null
    pw-link "$fr" "$2:${p}_FR" 2>/dev/null
  done
}
stop_players() {
  pkill -f 'node.name=perf_play_' 2>/dev/null
  sleep 0.5
}
sample() {  # pid label
  "$PY" "$HERE/procstat.py" "$1" "$SECS" "$2" | tee -a "$OUT"
}
wait_devices() {
  for _ in $(seq 80); do pw-link -i 2>/dev/null | grep -q '^bunnymix.vmic3:input_FR' && break; sleep 0.1; done
  sleep 2
}

measure_proc() {  # kind binary
  local kind=$1 bin=$2
  rm -rf "$XDG_CONFIG_HOME/bunnymix"
  mkdir -p "$XDG_CONFIG_HOME/bunnymix"   # skip the first-run welcome card
  echo '{"format":"bunnymix-session","version":1,"ui":{"welcomeSeen":true}}' > "$XDG_CONFIG_HOME/bunnymix/state.json"
  # shellcheck disable=SC2086
  if [ "$kind" = gui ]; then "$bin" ${BM_GUI_ARGS:-} >/dev/null 2>"$WORK/$kind.log" & else "$bin" >/dev/null 2>"$WORK/$kind.log" & fi
  local pid=$!
  PIDS+=($pid)
  wait_devices
  sleep 10   # past start-up and the UI's 6 s settle period: steady idle
  sample $pid "${BM_PERF_LABEL:-}$kind-idle"
  play "$WORK/speech.wav" fake_mic
  play "$WORK/music.wav" bunnymix.vin1
  play "$WORK/music.wav" bunnymix.vin2
  sleep 2
  sample $pid "${BM_PERF_LABEL:-}$kind-active"
  if [ "$kind" = gui ] && command -v xdotool >/dev/null; then
    local wid; wid=$(xdotool search --pid $pid 2>/dev/null | tail -1)
    if [ -n "$wid" ]; then
      xdotool windowunmap "$wid"
      sleep 2
      sample $pid "${BM_PERF_LABEL:-}$kind-hidden-active"
      xdotool windowmap "$wid"
    fi
  fi
  stop_players
  if [ "$kind" = engine ] && [ -x "$LAT" ]; then
    for path in "--direct" "--to fake_headset --from fake_headset:monitor_FL" \
                "--to bunnymix.vin1 --from fake_headset:monitor_FL" \
                "--to bunnymix.vin1 --from bunnymix.vmic3" "--to fake_mic --from bunnymix.vmic1"; do
      local res; res=$("$LAT" $path --seconds 6 2>&1 | grep '^RESULT' || echo "RESULT failed")
      echo "{\"label\": \"latency $path\", \"result\": \"$res\"}" | tee -a "$OUT"
    done
  fi
  kill $pid 2>/dev/null
  wait $pid 2>/dev/null
  echo "{\"label\": \"$kind-exit\", \"stderr_lines\": $(grep -vc '^$' "$WORK/$kind.log")}" | tee -a "$OUT"
}

[ -x "$ENGINE" ] && [ -z "${BM_SKIP_ENGINE:-}" ] && measure_proc engine "$ENGINE"
[ -x "$GUI" ] && measure_proc gui "$GUI"
