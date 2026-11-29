#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=$(python3 scripts/release_contract.py version)
scripts/ensure-stockfish-image.sh
package=${MACHESS_PACKAGE:-artifacts/machess_${version}_desktop_amd64.deb}
out=${MACHESS_INSTALLED_ARTIFACTS:-artifacts/offline-installed}
test -f "$package"
mkdir -p "$out"
# No source tree mounted: only a package, evidence directory and verification scripts.
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -v "$PWD/$package:/tmp/machess.deb:ro" -v "$PWD/$out:/out" \
    -v "$PWD/scripts/offline-smoke.sh:/tmp/offline-smoke.sh:ro" machess-build:bookworm sh -c '
    set -eu
    dpkg -i /tmp/machess.deb
    export XDG_CONFIG_HOME=/tmp/machess-installed G_DEBUG=fatal-criticals
    xvfb-run -a -s "-screen 0 1024x768x24" /usr/bin/machess --smoke-test --screenshot-dir=/out
    MACHESS_BINARY=/usr/bin/machess MACHESS_OFFLINE_ARTIFACTS=/out/offline sh /tmp/offline-smoke.sh
    chown -R "$1:$2" /out
    ' machess-verify "$(id -u)" "$(id -g)"
