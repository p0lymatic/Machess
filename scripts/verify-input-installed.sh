#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=$(python3 scripts/release_contract.py version)
scripts/ensure-input-image.sh
package=${MACHESS_PACKAGE:-artifacts/input-package/machess_${version}_desktop_amd64.deb}
fixture=${MACHESS_MATE_FIXTURE:-artifacts/mate-probe/interactive/state/machess/session.json}
out=${MACHESS_INSTALLED_ARTIFACTS:-artifacts/input-motion/installed}
test -f "$package"
test -f "$fixture"
mkdir -p "$out"
# Installed binary/assets only: no source tree mounted, no network or host services.
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -v "$PWD/$package:/tmp/machess.deb:ro" -v "$PWD/$out:/out" \
    -v "$PWD/$fixture:/tmp/mate-session.json:ro" \
    -v "$PWD/scripts/results-review-smoke.sh:/tmp/results-review-smoke.sh:ro" \
    -v "$PWD/scripts/offline-smoke.sh:/tmp/offline-smoke.sh:ro" \
    -v "$PWD/scripts/input-motion-smoke.sh:/tmp/input-motion-smoke.sh:ro" \
    -v "$PWD/scripts/xvfb-wm.sh:/tmp/xvfb-wm.sh:ro" machess-build:input sh -c '
    set -eu
    dpkg -i /tmp/machess.deb
    export HOME=/tmp XDG_CONFIG_HOME=/tmp/machess-input-installed G_DEBUG=fatal-criticals
    xvfb-run -a -s "-screen 0 1024x768x24" /usr/bin/machess --smoke-test --screenshot-dir=/out
    MACHESS_BINARY=/usr/bin/machess MACHESS_OFFLINE_ARTIFACTS=/out/offline sh /tmp/offline-smoke.sh
    MACHESS_BINARY=/usr/bin/machess MACHESS_REVIEW_ARTIFACTS=/out/review MACHESS_MATE_FIXTURE=/tmp/mate-session.json sh /tmp/results-review-smoke.sh
    MACHESS_BINARY=/usr/bin/machess MACHESS_INPUT_ARTIFACTS=/out/input MACHESS_REQUIRE_WM=1 MACHESS_WM_RUNNER=/tmp/xvfb-wm.sh sh /tmp/input-motion-smoke.sh
    chown -R "$1:$2" /out
    ' machess-input-verify "$(id -u)" "$(id -g)"
