#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
app=${MACHESS_BINARY:-build/machess}
out=${MACHESS_REVIEW_ARTIFACTS:-artifacts/results-review/native}
fixture=${MACHESS_MATE_FIXTURE:-artifacts/mate-probe/interactive/state/machess/session.json}
mkdir -p "$out"
state=$(mktemp -d)
trap 'rm -rf "$state"' EXIT
export G_DEBUG=fatal-criticals XDG_DATA_HOME="$state/data" XDG_CONFIG_HOME="$state/config"
for scenario in result-win result-loss result-stalemate result-save-error mate-review review-restore review-tactic review-online; do
    if [ "$scenario" = result-save-error ] && [ "$(id -u)" -eq 0 ]; then
        echo 'Permission-denial GTK fixture skipped under root; verified by unprivileged source run'
        continue
    fi
    if [ "$scenario" = mate-review ] || [ "$scenario" = review-restore ]; then group=mate; else group=$scenario; fi
    mkdir -p "$state/$group" "$out/$scenario"
    if [ "$scenario" = mate-review ]; then
        mkdir -m 700 "$state/$group/state"
        cp "$fixture" "$state/$group/state/session.json"
        chmod 600 "$state/$group/state/session.json"
    fi
    xvfb-run -a -s '-screen 0 1024x768x24' "$app" "--offline-smoke=$scenario" \
        "--smoke-state-dir=$state/$group" "--screenshot-dir=$out/$scenario"
    cp "$state/$group/state/session.json" "$out/$scenario/session.json"
done

if [ "${MACHESS_REVIEW_WM:-0}" = 1 ]; then
    mkdir -p "$state/fullscreen/state" "$out/review-fullscreen"
    chmod 700 "$state/fullscreen/state"
    cp "$state/mate/state/session.json" "$state/fullscreen/state/session.json"
    chmod 600 "$state/fullscreen/state/session.json"
    MACHESS_WM_LOG="$out/review-fullscreen/wm.log" "${MACHESS_WM_RUNNER:-scripts/xvfb-wm.sh}" "$app" \
        --offline-smoke=review-fullscreen "--smoke-state-dir=$state/fullscreen" \
        "--screenshot-dir=$out/review-fullscreen"
fi
