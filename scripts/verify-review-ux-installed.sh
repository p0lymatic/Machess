#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=$(python3 scripts/release_contract.py version)
package=artifacts/review-ux-package/machess_${version}_desktop_amd64.deb
out=artifacts/review-ux/installed
mkdir -p "$out"
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -v "$PWD/$package:/tmp/machess.deb:ro" -v "$PWD/$out:/out" \
    -v "$PWD/artifacts/mate-probe/interactive/state/machess/session.json:/tmp/mate-session.json:ro" \
    -v "$PWD/scripts/results-review-smoke.sh:/tmp/results-review-smoke.sh:ro" \
    -v "$PWD/scripts/xvfb-wm.sh:/tmp/xvfb-wm.sh:ro" machess-build:input sh -c '
    set -eu
    dpkg -i /tmp/machess.deb
    test ! -e /work/src
    export HOME=/tmp G_DEBUG=fatal-criticals
    MACHESS_REVIEW_WM=1 MACHESS_WM_RUNNER=/tmp/xvfb-wm.sh MACHESS_BINARY=/usr/bin/machess MACHESS_REVIEW_ARTIFACTS=/out/native MACHESS_MATE_FIXTURE=/tmp/mate-session.json sh /tmp/results-review-smoke.sh
    chown -R "$1:$2" /out
    ' machess-review-ux-verify "$(id -u)" "$(id -g)"
