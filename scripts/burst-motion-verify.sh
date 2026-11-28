#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/ensure-input-image.sh
mkdir -p artifacts/burst-motion
# Prior complete native flow is intentionally reused, including all twelve suites.
scripts/input-motion-verify.sh > artifacts/burst-motion/prior-verification.log 2>&1
docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" machess-build:input \
    sh -c 'scripts/burst-motion-smoke.sh' > artifacts/burst-motion/native.log 2>&1
scripts/burst-preview.py artifacts/burst-motion/native/burst-expressive artifacts/burst-motion/burst-native.mp4
