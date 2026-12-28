#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
VERSION="${VERSION:-1.0.0}"
ARCH="$(dpkg --print-architecture)"
ROOT="$(pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
STAGE="$WORK/stage"

make clean
make
make install DESTDIR="$STAGE" PREFIX=/usr
strip "$STAGE/usr/bin/qsfm"
mv "$STAGE/usr/share/doc/qsfm/LICENSE" "$STAGE/usr/share/doc/qsfm/copyright"

mkdir -p "$WORK/debian" "$STAGE/DEBIAN" "$ROOT/dist"
printf 'Source: qsfm\n\nPackage: qsfm\nArchitecture: any\n' > "$WORK/debian/control"
DEPS="$(cd "$WORK" && dpkg-shlibdeps -O stage/usr/bin/qsfm | sed -n 's/^shlibs:Depends=//p')"

cat > "$STAGE/DEBIAN/control" <<CTL
Package: qsfm
Version: $VERSION
Architecture: $ARCH
Maintainer: QSBSD <quardinimus@gmail.com>
Homepage: https://github.com/QSBSD/QSFM
Depends: $DEPS, fonts-dejavu-core, xdg-utils
Section: utils
Priority: optional
Description: Minimalist file manager for X11
CTL

chmod -R u=rwX,go=rX "$STAGE"
dpkg-deb --root-owner-group --build "$STAGE" "$ROOT/dist/qsfm_${VERSION}_${ARCH}.deb"
cp "$STAGE/usr/bin/qsfm" "$ROOT/dist/QSFM-linux-$ARCH"
