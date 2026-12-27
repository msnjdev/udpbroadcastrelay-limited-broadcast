#!/bin/sh
# Run as root in a disposable, clean OPNsense 26.7 amd64 build VM.
# Arguments are the upstream relay and plugin source directories, then output.
set -eu
[ "$#" = 3 ] || { echo "usage: $0 relay-src plugins-src out-dir" >&2; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
relay=$(cd "$1" && pwd)
plugins=$(cd "$2" && pwd)
mkdir -p "$3"
out=$(cd "$3" && pwd)
[ "$(pkg config ABI)" = FreeBSD:15:amd64 ] && [ "$(uname -m)" = amd64 ] ||
    { echo "Expected FreeBSD:15:amd64" >&2; exit 1; }
case $(freebsd-version -u) in
    15.1-*) ;;
    *) echo "Expected OPNsense 26.7 with FreeBSD 15.1" >&2; exit 1 ;;
esac
if pkg info -e udpbroadcastrelay || [ -e /conf/config.xml ]; then
    echo "Use a clean build VM. The build registers the relay dependency." >&2
    exit 1
fi

work=$(mktemp -d)
cd "$work"
mkdir -p src stage/usr/local/sbin meta plugins/net
cp "$relay/main.c" "$relay/Makefile" "$here/../limited_broadcast.h" src/
patch -s -V none -d src -p0 < "$here/patch-main.c"
make -C src CFLAGS="-O2 -pipe -std=c99 -Wall" udpbroadcastrelay
src/udpbroadcastrelay --help | grep -q -- '--preserve-limited-broadcast'
install -s -m 0755 src/udpbroadcastrelay stage/usr/local/sbin/
cat > meta/+MANIFEST <<'MANIFEST'
name: udpbroadcastrelay
version: "1.1_1"
origin: net/udpbroadcastrelay
comment: "UDP relay with optional limited broadcast preservation"
maintainer: "local"
www: "https://github.com/msnjdev/udpbroadcastrelay-limited-broadcast"
prefix: /usr/local
categories: [net]
licenselogic: single
licenses: [GPLv2]
MANIFEST
cat > meta/+DESC <<'DESC'
Relay UDP broadcasts and multicast between selected network interfaces.
Use --preserve-limited-broadcast to keep 255.255.255.255 as the destination
of limited broadcasts. Each instance defaults to subnet broadcast delivery.
DESC
echo /usr/local/sbin/udpbroadcastrelay > plist
pkg create -m "$work/meta" -r "$work/stage" -p "$work/plist" -o "$out"
pkg add "$out/udpbroadcastrelay-1.1_1.pkg"

# The official plugin makefile reads the installed dependency's version.
cp -R "$plugins/Mk" "$plugins/Templates" "$plugins/Scripts" plugins/
cp -R "$plugins/net/udpbroadcastrelay" plugins/net/
patch -s -V none -d plugins -p1 < "$here/plugins.patch"
if find plugins/net/udpbroadcastrelay/src \( -name '*.orig' -o -name '*.rej' \) | grep -q .; then
    echo "Unexpected patch files in plugin source" >&2
    exit 1
fi
make -C plugins/net/udpbroadcastrelay package PLUGIN_ABI=26.7 \
    PLUGIN_PHP=85 PLUGIN_PYTHON=313 PLUGIN_HASH=limited-broadcast PLUGIN_TREE=local PKGDIR="$out"
cd "$out"
sha256 udpbroadcastrelay-1.1_1.pkg os-udpbroadcastrelay-1.0_7.pkg > SHA256
