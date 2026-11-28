#!/bin/sh
# Bounded real GTK captures, isolated preferences/session, no network credentials.
set -eu
cd "$(dirname "$0")/.."
app=${MACHESS_BINARY:-build/machess}
out=${MACHESS_BURST_ARTIFACTS:-artifacts/burst-motion/native}
mkdir -p "$out"
state=$(mktemp -d)
trap 'rm -rf "$state"' EXIT
export G_DEBUG=fatal-criticals XDG_DATA_HOME="$state/data" XDG_CONFIG_HOME="$state/config"
for scenario in burst-expressive burst-restore burst-soft burst-off burst-cancel burst-online burst-small burst-flipped burst-geometric burst-minimal burst-black burst-check-resign burst-geometry burst-close; do
    group=$scenario
    if [ "$scenario" = burst-restore ]; then group=burst-expressive; fi
    mkdir -p "$state/$group" "$out/$scenario"
    rm -f "$out/$scenario"/frame-*.png
    xvfb-run -a -s '-screen 0 1024x768x24' "$app" "--offline-smoke=$scenario" \
        "--smoke-state-dir=$state/$group" "--screenshot-dir=$out/$scenario"
    cp "$state/$group/appearance.ini" "$out/$scenario/appearance.ini"
    if [ "$scenario" != burst-online ]; then
        cp "$state/$group/state/session.json" "$out/$scenario/session.json"
    fi
done
mkdir -p "$state/burst-fullscreen" "$out/burst-fullscreen"
MACHESS_WM_LOG="$out/burst-fullscreen/wm.log" "${MACHESS_WM_RUNNER:-scripts/xvfb-wm.sh}" "$app" --offline-smoke=burst-fullscreen \
    "--smoke-state-dir=$state/burst-fullscreen" "--screenshot-dir=$out/burst-fullscreen"
