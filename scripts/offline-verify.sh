#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/ensure-stockfish-image.sh
# Engine/game smoke has no external network at all. HTTP fixtures still use loopback.
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:bookworm sh -c '
    set -eu
    scripts/build.sh > artifacts/offline-final-build.log 2>&1
    build/stockfish-test > artifacts/offline-stockfish.log 2>&1
    MACHESS_SCREENSHOT_DIR=artifacts/offline-baseline scripts/smoke.sh > artifacts/offline-baseline.log 2>&1
    scripts/offline-smoke.sh > artifacts/offline-native.log 2>&1
    '
