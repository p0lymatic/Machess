#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/ensure-input-image.sh
mkdir -p artifacts/burst-package
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:input \
    env MACHESS_PACKAGE_OUTPUT=artifacts/burst-package scripts/package.sh
