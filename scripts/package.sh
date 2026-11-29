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
version=$(python3 scripts/release_contract.py version)
platform=desktop
hildon_dep=''
if ldd build/machess | grep -q libhildon; then hildon_dep=', libhildon1'; platform=leste; fi
sed -e "s/@VERSION@/$version/g" -e "s/@PLATFORM@/$platform/g" -e "s/@ARCH@/$arch/g" -e "s/@HILDON@/$hildon_dep/g" packaging/control.in > "$stage/DEBIAN/control"
if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
    find "$stage" -print0 | xargs -0 touch -h -d "@$SOURCE_DATE_EPOCH"
fi
dpkg-deb --threads-max=2 -Zxz --root-owner-group --build "$stage" "$out/machess_${version}_${platform}_${arch}.deb"
dpkg-deb --info "$out/machess_${version}_${platform}_${arch}.deb"

python3 scripts/release_contract.py manifest "$out/machess_${version}_${platform}_${arch}.deb" > "$out/machess-update.json"
