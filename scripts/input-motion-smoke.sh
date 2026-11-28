#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
app=${MACHESS_BINARY:-build/machess}
out=${MACHESS_INPUT_ARTIFACTS:-artifacts/input-motion/native}
mkdir -p "$out"
state=$(mktemp -d)
trap 'rm -rf "$state"' EXIT
export G_DEBUG=fatal-criticals XDG_DATA_HOME="$state/data" XDG_CONFIG_HOME="$state/config"
for scenario in motion-expressive motion-restore motion-soft motion-off motion-cancel motion-online; do
    group=$scenario
    if [ "$scenario" = motion-restore ]; then group=motion-expressive; fi
    mkdir -p "$state/$group" "$out/$scenario"
    xvfb-run -a -s '-screen 0 1024x768x24' "$app" "--offline-smoke=$scenario" \
        "--smoke-state-dir=$state/$group" "--screenshot-dir=$out/$scenario"
done
