#!/bin/sh
set -eu
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
for mode in good illegal none zero slow unsupported crash timeout searchtimeout flood stderr maia review reviewfen reviewbad reviewcrash reviewfallback reviewtimeout reviewpartialcrash; do
    ln -s "$1" "$dir/uci-$mode"
done
"$2" "$dir"
