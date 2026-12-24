#!/bin/sh
set -eu
out=$1
platform=$2
arch=$3
version=$(python3 scripts/release_contract.py version)
deb="$out/machess_${version}_${platform}_${arch}.deb"
test "$(dpkg-deb --field "$deb" Package)" = machess
test "$(dpkg-deb --field "$deb" Version)" = "$version"
test "$(dpkg-deb --field "$deb" Architecture)" = "$arch"
test "$(dpkg-deb --field "$deb" X-Machess-Platform)" = "$platform"
extract=$(mktemp -d)
trap 'rm -rf "$extract"' EXIT
dpkg-deb --extract "$deb" "$extract"
binary="$extract/usr/bin/machess"
readelf -h "$binary"
readelf -d "$binary"
case "$arch" in
    amd64) readelf -h "$binary" | grep -q 'Machine:.*Advanced Micro Devices X86-64';;
    armhf) readelf -h "$binary" | grep -q 'Machine:.*ARM'
           readelf -h "$binary" | grep -q 'Flags:.*hard-float ABI';;
    *) exit 1;;
esac
if [ "$platform" = leste ]; then
    readelf -d "$binary" | grep -q 'NEEDED.*libhildon-1.so'
    dpkg-deb --field "$deb" Depends | grep -q libhildon1
    # Hildon menu only scans applications/hildon; its launcher rejects SVG icons.
    test -f "$extract/usr/share/applications/hildon/machess.desktop"
    test -f "$extract/usr/share/icons/hicolor/64x64/apps/machess.png"
else
    if readelf -d "$binary" | grep -q libhildon; then exit 1; fi
fi
test "$("$binary" --version)" = "Machess $version $platform $arch"
# Exercise the extracted executable. Source rendering assets remain mounted here;
# the separate source-free installed smoke verifies the packaged asset path.
MACHESS_BINARY="$binary" MACHESS_UPDATES_ARTIFACTS=artifacts/updates-ci/extracted scripts/updates-smoke.sh
python3 scripts/release_contract.py manifest "$deb" > "$out/verified-manifest.json"
