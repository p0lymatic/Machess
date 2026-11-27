#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/bootstrap-container.sh
if ! docker run --rm --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 machess-build:bookworm test -x /usr/games/stockfish; then
    docker build --cpu-period=100000 --cpu-quota=200000 --memory=2g --memory-swap=2g \
        -t machess-build:bookworm -f scripts/Dockerfile.engine .
fi
