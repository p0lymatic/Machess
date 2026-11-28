#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/ensure-stockfish-image.sh
mkdir -p artifacts/results-review
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:bookworm sh -c '
    set -eu
    scripts/build.sh > artifacts/results-review/build-tests.log 2>&1
    state=$(mktemp -d)
    trap '\''rm -rf "$state"'\'' EXIT
    cp artifacts/mate-probe/interactive/state/machess/session.json "$state/session.json"
    chmod 600 "$state/session.json"
    build/review-stockfish "$state" > artifacts/results-review/stockfish.log 2>&1
    build/stockfish-test > artifacts/results-review/offline-stockfish.log 2>&1
    MACHESS_SCREENSHOT_DIR=artifacts/results-review/baseline scripts/smoke.sh > artifacts/results-review/baseline.log 2>&1
    MACHESS_OFFLINE_ARTIFACTS=artifacts/results-review/offline scripts/offline-smoke.sh > artifacts/results-review/offline.log 2>&1
    scripts/results-review-smoke.sh > artifacts/results-review/native-final.log 2>&1
    '
