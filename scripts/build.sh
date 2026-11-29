#!/bin/sh
set -eu
# Run inside the isolated container, or directly on Maemo Leste with development dependencies.
cd "$(dirname "$0")/.."
if [ ! -f build/build.ninja ]; then
    meson setup build --prefix=/usr --buildtype=debugoptimized "${@}"
else
    meson setup --reconfigure build --prefix=/usr "${@}"
fi
ninja -C build -j2
meson test -C build --print-errorlogs --num-processes 2 --timeout-multiplier "${MACHESS_TEST_TIMEOUT_MULTIPLIER:-1}"
