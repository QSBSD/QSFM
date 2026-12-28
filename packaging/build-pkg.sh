#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
VERSION="${VERSION:-1.0.0}"
ROOT="$(pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
STAGE="$WORK/stage"

gmake clean
gmake
gmake install DESTDIR="$STAGE" PREFIX=/usr/local
strip "$STAGE/usr/local/bin/qsfm"

dep() {
    printf '  %s: {origin: "%s", version: "%s"}\n' "$1" "$(pkg query %o "$1")" "$(pkg query %v "$1")"
}

{
    cat <<MAN
name: qsfm
version: "$VERSION"
origin: x11-fm/qsfm
comment: "Minimalist file manager for X11"
desc: "Minimalist file manager for X11"
maintainer: "quardinimus@gmail.com"
www: "https://github.com/QSBSD/QSFM"
prefix: /usr/local
licenselogic: single
licenses: [BSD2CLAUSE]
deps: {
MAN
    dep libxcb
    dep xcb-util-image
    dep xcb-util-keysyms
    dep xcb-util-cursor
    dep freetype2
    dep fontconfig
    dep dejavu
    dep xdg-utils
    echo '}'
} > "$WORK/+MANIFEST"

cat > "$WORK/plist" <<PL
bin/qsfm
share/applications/qsfm.desktop
share/doc/qsfm/LICENSE
PL

mkdir -p "$ROOT/dist"
pkg create -M "$WORK/+MANIFEST" -p "$WORK/plist" -r "$STAGE" -o "$ROOT/dist"
cp "$STAGE/usr/local/bin/qsfm" "$ROOT/dist/QSFM-freebsd-$(uname -p)"
