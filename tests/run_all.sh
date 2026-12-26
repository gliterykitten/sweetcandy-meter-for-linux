#!/usr/bin/env bash
# Runs every SweetCandy test: unit tests, the speech noise-suppression
# benchmark, and end-to-end tests against a private PipeWire daemon:
# one without a session manager, two with WirePlumber (like a desktop):
# routing, devices being unplugged and plugged back in, and the live
# microphone bar following the real mic signal; sidebar navigation with real
# clicks and sliders driven by real mouse/keyboard input, checked against the
# audio (both need Xvfb and xdotool, skipped without them).
#
# Needs: pipewire, python-numpy, python-scipy, espeak-ng; wireplumber for the
# session-manager test (skipped with a notice if it is not installed).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
build="${1:-$root/build}"
work="$(mktemp -d)"
status=0
echo "== unit tests"; ctest --test-dir "$build" --output-on-failure -j"$(nproc)"
echo "== noise suppression benchmark"; python3 "$root/tests/quality/denoise_eval.py" "$build" "$work/quality" --assert
echo "== voice preset benchmark"; python3 "$root/tests/quality/preset_eval.py" "$build" "$work/presets" --assert
echo "== interface size (Appearance > Interface size scales the whole window)"
python3 "$root/tests/e2e/run_e2e_uisize.py" "$build" "$work/uisize" || status=1
# The window tests below measure exact pixel sizes, so they run at 100 %.
export QT_SCALE_FACTOR=1

echo "== end to end (private PipeWire, no session manager)"
export BM_PWENV_DIR="$work/pwenv"
# shellcheck source=/dev/null
source "$root/tests/e2e/pwenv.sh" start
python3 "$root/tests/e2e/run_e2e.py" "$build" "$work/e2e" || status=1
source "$root/tests/e2e/pwenv.sh" stop

if command -v wireplumber >/dev/null 2>&1; then
  echo "== end to end (private PipeWire + WirePlumber, like a desktop)"
  export BM_PWENV_DIR="$work/pwenv-wp"
  # shellcheck source=/dev/null
  source "$root/tests/e2e/pwenv.sh" start --wireplumber
  python3 "$root/tests/e2e/run_e2e_wp.py" "$build" "$work/e2e-wp" || status=1
  source "$root/tests/e2e/pwenv.sh" stop

  echo "== device unplug / replug (private PipeWire + WirePlumber)"
  export BM_PWENV_DIR="$work/pwenv-rc"
  # shellcheck source=/dev/null
  source "$root/tests/e2e/pwenv.sh" start --wireplumber
  python3 "$root/tests/e2e/run_e2e_reconnect.py" "$build" "$work/e2e-rc" || status=1
  source "$root/tests/e2e/pwenv.sh" stop

  echo "== background: SweetCandy Microphone as the default input, tray, close to tray, recovery (sway + WirePlumber)"
  export BM_PWENV_DIR="$work/pwenv-bg"
  # shellcheck source=/dev/null
  source "$root/tests/e2e/pwenv.sh" start --wireplumber
  python3 "$root/tests/e2e/run_e2e_background.py" "$build" "$work/e2e-bg" || status=1
  source "$root/tests/e2e/pwenv.sh" stop

  echo "== live microphone bar follows the real mic signal (private PipeWire + WirePlumber)"
  export BM_PWENV_DIR="$work/pwenv-mb"
  # shellcheck source=/dev/null
  source "$root/tests/e2e/pwenv.sh" start --wireplumber
  python3 "$root/tests/e2e/run_e2e_micbar.py" "$build" "$work/e2e-mb" || status=1
  echo "== navigation: real clicks on the sidebar (Xvfb + xdotool)"
  python3 "$root/tests/e2e/run_e2e_nav.py" "$build" "$work/e2e-nav" || status=1
  source "$root/tests/e2e/pwenv.sh" stop

  echo "== sliders: real mouse and keys, checked against the audio (private PipeWire + WirePlumber)"
  export BM_PWENV_DIR="$work/pwenv-sl"
  # shellcheck source=/dev/null
  source "$root/tests/e2e/pwenv.sh" start --wireplumber
  python3 "$root/tests/e2e/run_e2e_sliders.py" "$build" "$work/e2e-sl" || status=1
  source "$root/tests/e2e/pwenv.sh" stop
else
  echo "== end to end with WirePlumber, unplug/replug, mic bar: SKIPPED (wireplumber not installed)"
fi
[ $status -eq 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED (logs in $work)"
exit $status
