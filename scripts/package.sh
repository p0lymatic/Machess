#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
# Use the same native compiler/architecture as the target. No fake ARM package.
scripts/build.sh "$@"
stage="$PWD/build/package"
rm -rf "$stage"
DESTDIR="$stage" meson install -C build --no-rebuild
mkdir -p "$stage/DEBIAN"
arch=$(dpkg --print-architecture)
out=${MACHESS_PACKAGE_OUTPUT:-artifacts}
mkdir -p "$out"
hildon_dep=''
if ldd build/machess | grep -q libhildon; then hildon_dep=', libhildon1'; fi
sed -e "s/@ARCH@/$arch/g" -e "s/@HILDON@/$hildon_dep/g" packaging/control.in > "$stage/DEBIAN/control"
dpkg-deb --root-owner-group --build "$stage" "$out/machess_0.1.0_$arch.deb"
dpkg-deb --info "$out/machess_0.1.0_$arch.deb"
