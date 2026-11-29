#!/bin/sh
set -eu
app=${MACHESS_BINARY:-build/machess}
out=${MACHESS_UPDATES_ARTIFACTS:-artifacts/updates-ci/native}
mkdir -p "$out"
metadata=$("$app" --version)
# Version output is a fixed four-field local contract, never server-provided text.
set -- $metadata
test "$#" -eq 4 && test "$1" = Machess
export MACHESS_FIXTURE_PLATFORM=$3 MACHESS_FIXTURE_ARCH=$4
state=$(mktemp -d)
trap 'rm -rf "$state"' EXIT
export G_DEBUG=fatal-criticals
for scenario in updates updates-none; do
    mkdir -p "$out/$scenario" "$state/$scenario"
    python3 tests/updates_fixture.py --gui xvfb-run -a -s '-screen 0 800x480x24' \
        "$app" "--offline-smoke=$scenario" "--smoke-state-dir=$state/$scenario" "--screenshot-dir=$out/$scenario"
done
