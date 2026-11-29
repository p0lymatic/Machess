#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=$(python3 scripts/release_contract.py version)
scripts/ensure-stockfish-image.sh
package=${MACHESS_PACKAGE:-artifacts/review-package/machess_${version}_desktop_amd64.deb}
fixture=${MACHESS_MATE_FIXTURE:-artifacts/mate-probe/interactive/state/machess/session.json}
out=${MACHESS_INSTALLED_ARTIFACTS:-artifacts/results-review/installed}
test -f "$package"
test -f "$fixture"
mkdir -p "$out"
# Installed binaries/assets only. No source tree mounted, no external network.
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -v "$PWD/$package:/tmp/machess.deb:ro" -v "$PWD/$out:/out" \
    -v "$PWD/$fixture:/tmp/mate-session.json:ro" \
    -v "$PWD/scripts/results-review-smoke.sh:/tmp/results-review-smoke.sh:ro" \
    -v "$PWD/scripts/offline-smoke.sh:/tmp/offline-smoke.sh:ro" machess-build:bookworm sh -c '
    set -eu
    dpkg -i /tmp/machess.deb
    export XDG_CONFIG_HOME=/tmp/machess-review-installed G_DEBUG=fatal-criticals
    xvfb-run -a -s "-screen 0 1024x768x24" /usr/bin/machess --smoke-test --screenshot-dir=/out
    MACHESS_BINARY=/usr/bin/machess MACHESS_OFFLINE_ARTIFACTS=/out/offline sh /tmp/offline-smoke.sh
    MACHESS_BINARY=/usr/bin/machess MACHESS_REVIEW_ARTIFACTS=/out/review MACHESS_MATE_FIXTURE=/tmp/mate-session.json sh /tmp/results-review-smoke.sh
    chown -R "$1:$2" /out
    ' machess-verify "$(id -u)" "$(id -g)"
