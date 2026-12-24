#!/bin/sh
set -eu
# Run in the bounded image; every launch gets explicit isolated state, never user saves.
app=${MACHESS_BINARY:-build/machess}
out=${MACHESS_OFFLINE_ARTIFACTS:-artifacts/offline-native}
mkdir -p "$out"
state=$(mktemp -d)
trap 'rm -rf "$state"' EXIT
export G_DEBUG=fatal-criticals
export XDG_DATA_HOME="$state/data" XDG_CONFIG_HOME="$state/config" XDG_STATE_HOME="$state/state"
mkdir -p "$XDG_DATA_HOME"
for scenario in start setup resume thinking resume-thinking crash-thinking resume-crash black resume-black online engines-download; do
    case "$scenario" in
        start) group=start;;
        setup|resume) group=white;;
        thinking|resume-thinking) group=thinking;;
        crash-thinking|resume-crash) group=crash;;
        black|resume-black) group=black;;
        online) group=online;;
        engines-download) group=engines;;
    esac
    mkdir -p "$out/$scenario" "$state/$group"
    if [ "$scenario" = engines-download ]; then
        mkdir -p "$state/$group/data"
    fi
    result=0
    if [ "$scenario" = engines-download ]; then
        XDG_DATA_HOME="$state/$group/data" python3 tests/engines_fixture.py --gui \
            xvfb-run -a -s '-screen 0 1024x768x24' "$app" \
            "--offline-smoke=$scenario" "--smoke-state-dir=$state/$group" "--screenshot-dir=$out/$scenario" || result=$?
    else
        xvfb-run -a -s '-screen 0 1024x768x24' "$app" \
            "--offline-smoke=$scenario" "--smoke-state-dir=$state/$group" "--screenshot-dir=$out/$scenario" || result=$?
    fi
    if [ "$scenario" = crash-thinking ]; then
        test "$result" -eq 137
        echo 'Expected native SIGKILL exit 137; relaunch follows'
    else
        test "$result" -eq 0
    fi
    cp "$state/$group/state/session.json" "$out/$scenario/session.json"
done
