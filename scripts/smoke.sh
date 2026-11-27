#!/bin/sh
set -eu
screenshots=${MACHESS_SCREENSHOT_DIR:-artifacts}
mkdir -p "$screenshots"
export XDG_CONFIG_HOME=/tmp/machess-smoke-config
export G_DEBUG=fatal-criticals
xvfb-run -a -s '-screen 0 1024x768x24' build/machess --smoke-test "--screenshot-dir=$screenshots"
