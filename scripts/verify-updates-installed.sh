#!/bin/sh
# Fresh desktop/CI container installation test, not an updater or a device upgrade.
set -eu
cd "$(dirname "$0")/.."
version=$(python3 scripts/release_contract.py version)
package=${MACHESS_PACKAGE:-artifacts/updates-ci/packages/machess_${version}_desktop_amd64.deb}
out=${MACHESS_UPDATES_INSTALLED_ARTIFACTS:-artifacts/updates-ci/installed}
image=${MACHESS_UPDATES_IMAGE:-machess-build:input}
test -f "$package"
mkdir -p "$out"
exec docker run --rm --network=none --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -e HOME=/tmp -v "$PWD/$package:/tmp/machess.deb:ro" -v "$PWD/$out:/out" \
    -v "$PWD/VERSION:/checks/VERSION:ro" \
    -v "$PWD/tests/updates_fixture.py:/checks/tests/updates_fixture.py:ro" \
    -v "$PWD/scripts/release_contract.py:/checks/scripts/release_contract.py:ro" \
    -v "$PWD/scripts/updates-smoke.sh:/checks/scripts/updates-smoke.sh:ro" \
    -w /checks "$image" sh -c '
    set -eu
    test ! -e /work/src && test ! -e /work/data && test ! -e /usr/bin/machess
    dpkg -i /tmp/machess.deb
    test -f /usr/share/machess/pieces/classic-wp.svg
    /usr/bin/machess --version
    MACHESS_BINARY=/usr/bin/machess MACHESS_UPDATES_ARTIFACTS=/out sh scripts/updates-smoke.sh
    chown -R "$1:$2" /out
    ' machess-installed-updates "$(id -u)" "$(id -g)"
