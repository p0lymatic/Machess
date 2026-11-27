#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if ! docker image inspect machess-build:bookworm >/dev/null 2>&1; then
    docker build --cpus=2 --memory=2g -t machess-build:bookworm -f scripts/Dockerfile .
fi
exec docker run --rm --cpus=2 --memory=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" \
    machess-build:bookworm "$@"
