#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/ensure-stockfish-image.sh
if ! docker image inspect machess-build:input >/dev/null 2>&1; then
    docker build --cpu-period=100000 --cpu-quota=200000 --memory=2g --memory-swap=2g \
        -t machess-build:input -f scripts/Dockerfile.input .
fi
