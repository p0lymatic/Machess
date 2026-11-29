#!/bin/sh
# Runs only inside a matching native-architecture CI container. No target fallback.
set -eu
platform=$1
arch=$2
test "$(dpkg --print-architecture)" = "$arch"
case "$platform/$arch" in
    desktop/amd64) hildon=disabled;;
    leste/amd64|leste/armhf) hildon=enabled;;
    *) echo 'Unsupported build target' >&2; exit 1;;
esac
export CXXFLAGS='-ffile-prefix-map=/work=. -fdebug-prefix-map=/work=.'
export MACHESS_PACKAGE_OUTPUT=artifacts/updates-ci/packages
scripts/package.sh "-Dhildon=$hildon"
python3 tests/ci_test.py
scripts/verify-package.sh "$MACHESS_PACKAGE_OUTPUT" "$platform" "$arch"
# These flows use source fixtures and inert packages; they do not prove device installation.
scripts/updates-smoke.sh
if [ "$platform" = desktop ]; then
    MACHESS_SCREENSHOT_DIR=artifacts/updates-ci/game scripts/smoke.sh
    MACHESS_OFFLINE_ARTIFACTS=artifacts/updates-ci/offline scripts/offline-smoke.sh
    MACHESS_INPUT_ARTIFACTS=artifacts/updates-ci/input scripts/input-motion-smoke.sh
fi
