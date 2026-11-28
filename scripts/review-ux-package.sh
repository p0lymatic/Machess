#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p artifacts/review-ux-package
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:input \
    env MACHESS_PACKAGE_OUTPUT=artifacts/review-ux-package scripts/package.sh
