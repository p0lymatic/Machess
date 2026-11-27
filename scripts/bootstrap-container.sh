#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p .cache
# Serialize first-time setup if build and smoke are requested together.
exec 9>.cache/docker-build.lock
flock 9
if ! docker image inspect machess-build:bookworm >/dev/null 2>&1; then
    docker build --cpu-period=100000 --cpu-quota=200000 --memory=2g --memory-swap=2g \
        -t machess-build:bookworm -f scripts/Dockerfile .
fi
