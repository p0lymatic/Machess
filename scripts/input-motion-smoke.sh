#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
app=${MACHESS_BINARY:-build/machess}
out=${MACHESS_INPUT_ARTIFACTS:-artifacts/input-motion/native}
mkdir -p "$out"
state=$(mktemp -d)
trap 'rm -rf "$state"' EXIT
export G_DEBUG=fatal-criticals XDG_DATA_HOME="$state/data" XDG_CONFIG_HOME="$state/config"
mkdir -p "$XDG_DATA_HOME" "$XDG_CONFIG_HOME"
for scenario in motion-expressive motion-restore motion-soft motion-off motion-cancel motion-online keyboard fullscreen-request; do
    group=$scenario
    if [ "$scenario" = motion-restore ]; then group=motion-expressive; fi
    mkdir -p "$state/$group" "$out/$scenario"
    rm -f "$out/$scenario"/frame-*.png
    xvfb-run -a -s '-screen 0 1024x768x24' "$app" "--offline-smoke=$scenario" \
        "--smoke-state-dir=$state/$group" "--screenshot-dir=$out/$scenario"
done

if command -v openbox >/dev/null 2>&1; then
    mkdir -p "$state/fullscreen" "$out/fullscreen"
    MACHESS_WM_LOG="$out/fullscreen/wm.log" "${MACHESS_WM_RUNNER:-scripts/xvfb-wm.sh}" "$app" --offline-smoke=fullscreen \
        "--smoke-state-dir=$state/fullscreen" "--screenshot-dir=$out/fullscreen"
elif [ "${MACHESS_REQUIRE_WM:-0}" = 1 ]; then
    echo 'Openbox is required for actual fullscreen verification' >&2
    exit 1
else
    echo 'Actual fullscreen verification skipped: no WM; request-only test above is not success proof'
fi
