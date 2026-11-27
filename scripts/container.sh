#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if ! docker image inspect machess-build:bookworm >/dev/null 2>&1; then
    scripts/bootstrap-container.sh
fi
exec docker run --rm --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" \
    machess-build:bookworm "$@"
