#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=artifacts/review-ux
mkdir -p "$out"
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:input sh -c '
    set -eu
    out=artifacts/review-ux
    scripts/build.sh > "$out/build-tests.log" 2>&1
    state=$(mktemp -d)
    trap '\''rm -rf "$state"'\'' EXIT
    cp artifacts/mate-probe/interactive/state/machess/session.json "$state/session.json"
    chmod 600 "$state/session.json"
    build/review-stockfish "$state" > "$out/stockfish.log" 2>&1
    build/stockfish-test > "$out/offline-stockfish.log" 2>&1
    MACHESS_SCREENSHOT_DIR="$out/baseline" scripts/smoke.sh > "$out/baseline.log" 2>&1
    MACHESS_OFFLINE_ARTIFACTS="$out/offline" scripts/offline-smoke.sh > "$out/offline.log" 2>&1
    MACHESS_REVIEW_WM=1 MACHESS_REVIEW_ARTIFACTS="$out/native" scripts/results-review-smoke.sh > "$out/native.log" 2>&1
    MACHESS_INPUT_ARTIFACTS="$out/input" MACHESS_REQUIRE_WM=1 scripts/input-motion-smoke.sh > "$out/input.log" 2>&1
    MACHESS_BURST_ARTIFACTS="$out/burst" scripts/burst-motion-smoke.sh > "$out/burst.log" 2>&1
    '
