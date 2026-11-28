#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/ensure-input-image.sh
mkdir -p artifacts/input-motion
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:input sh -c '
    set -eu
    scripts/build.sh > artifacts/input-motion/build-tests.log 2>&1
    build/stockfish-test > artifacts/input-motion/stockfish.log 2>&1
    state=$(mktemp -d)
    trap '\''rm -rf "$state"'\'' EXIT
    cp artifacts/mate-probe/interactive/state/machess/session.json "$state/session.json"
    chmod 600 "$state/session.json"
    build/review-stockfish "$state" > artifacts/input-motion/review-stockfish.log 2>&1
    MACHESS_SCREENSHOT_DIR=artifacts/input-motion/baseline scripts/smoke.sh > artifacts/input-motion/baseline.log 2>&1
    MACHESS_OFFLINE_ARTIFACTS=artifacts/input-motion/offline scripts/offline-smoke.sh > artifacts/input-motion/offline.log 2>&1
    MACHESS_REVIEW_ARTIFACTS=artifacts/input-motion/review scripts/results-review-smoke.sh > artifacts/input-motion/review.log 2>&1
    MACHESS_REQUIRE_WM=1 scripts/input-motion-smoke.sh > artifacts/input-motion/native.log 2>&1
    sha256sum -c tests/input-preserved.sha256 > artifacts/input-motion/preserved.log
    '
