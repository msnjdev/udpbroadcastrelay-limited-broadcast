#!/bin/sh
# Package the tested files with the sources selected by the OPNsense port.
set -eu
[ "$#" = 3 ] || { echo "usage: $0 relay-git plugins-git package-dir" >&2; exit 1; }
repo=$(cd "$(dirname "$0")/.." && pwd)
name=udpbroadcastrelay-limited-broadcast
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
stage=$work/$name
mkdir -p "$stage/source/relay" "$stage/source/plugins" "$stage/opnsense"
export COPYFILE_DISABLE=1
git -C "$1" archive -o "$work/relay.tar" 07d747947047f4c01a3b7dd26bb15beafffeadff \
    main.c Makefile LICENSE
git -C "$2" archive -o "$work/plugins.tar" a01a2e8cef738b3762830a7bbfc6e857384328f1 \
    Mk Scripts Templates net/udpbroadcastrelay LICENSE
tar -xf "$work/relay.tar" -C "$stage/source/relay"
tar -xf "$work/plugins.tar" -C "$stage/source/plugins"
cp "$3/udpbroadcastrelay-1.1_1.pkg" "$3/os-udpbroadcastrelay-1.0_7.pkg" "$3/SHA256" "$stage/"
cd "$repo"
cp opnsense/install.sh README.md COPYING limited_broadcast.h "$stage/"
cp opnsense/build.sh opnsense/patch-main.c opnsense/plugins.patch "$stage/opnsense/"
mkdir -p dist
archive=dist/$name-26.7-amd64.tar.gz
tar -czf "$archive" --uid 0 --gid 0 --uname root --gname wheel -C "$work" "$name"
echo "$archive"
