#!/bin/sh
# Run one native process with a bounded real WM, and tear down both with Xvfb.
set -eu
exec xvfb-run -a -s '-screen 0 800x480x24' sh -c '
    set -eu
    openbox --sm-disable > "${MACHESS_WM_LOG:-/tmp/machess-openbox.log}" 2>&1 &
    wm_pid=$!
    trap '\''kill "$wm_pid" 2>/dev/null || true; wait "$wm_pid" 2>/dev/null || true'\'' EXIT
    attempt=0
    until xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q "window id"; do
        attempt=$((attempt+1))
        if [ "$attempt" -ge 60 ]; then echo "WM readiness failed" >&2; exit 1; fi
        sleep .05
    done
    "$@"
    ' machess-wm "$@"
