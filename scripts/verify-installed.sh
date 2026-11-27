#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
scripts/bootstrap-container.sh
test -f artifacts/machess_0.1.0_amd64.deb
# Only artifacts is mounted: the installed program must find its installed SVGs.
exec docker run --rm --cpus=2 --memory=2g --memory-swap=2g --pids-limit=256 \
    -v "$PWD/artifacts:/out" machess-build:bookworm sh -c '
    dpkg -i /out/machess_0.1.0_amd64.deb
    mkdir -p /tmp/screens
    export XDG_CONFIG_HOME=/tmp/machess-installed G_DEBUG=fatal-criticals
    xvfb-run -a -s "-screen 0 1024x768x24" /usr/bin/machess --smoke-test --screenshot-dir=/tmp/screens
    cp /tmp/screens/native-game.png /out/installed-native-game.png
    chown "$1:$2" /out/installed-native-game.png
    ' machess-verify "$(id -u)" "$(id -g)"
