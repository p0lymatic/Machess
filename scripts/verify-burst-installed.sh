#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=$(python3 scripts/release_contract.py version)
scripts/ensure-input-image.sh
package=${MACHESS_PACKAGE:-artifacts/burst-package/machess_${version}_desktop_amd64.deb}
out=${MACHESS_BURST_INSTALLED_ARTIFACTS:-artifacts/burst-motion/installed}
test -f "$package"
mkdir -p "$out"
MACHESS_PACKAGE="$package" MACHESS_INSTALLED_ARTIFACTS="$out/prior" scripts/verify-input-installed.sh
# Again install exactly the delivered deb, with installed assets and no source tree.
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -v "$PWD/$package:/tmp/machess.deb:ro" -v "$PWD/$out:/out" \
    -v "$PWD/scripts/burst-motion-smoke.sh:/tmp/burst-motion-smoke.sh:ro" \
    -v "$PWD/scripts/xvfb-wm.sh:/tmp/xvfb-wm.sh:ro" machess-build:input sh -c '
    set -eu
    dpkg -i /tmp/machess.deb
    test ! -e /work/src
    export HOME=/tmp G_DEBUG=fatal-criticals
    MACHESS_BINARY=/usr/bin/machess MACHESS_BURST_ARTIFACTS=/out/native MACHESS_WM_RUNNER=/tmp/xvfb-wm.sh sh /tmp/burst-motion-smoke.sh
    chown -R "$1:$2" /out
    ' machess-burst-verify "$(id -u)" "$(id -g)"
