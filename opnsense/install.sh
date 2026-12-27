#!/bin/sh
# Run from an extracted release as root. No arguments only checks compatibility.
set -eu
PATH=/usr/local/sbin:/usr/local/bin:/sbin:/bin:/usr/sbin:/usr/bin
export PATH
cd "$(dirname "$0")"
backup=/root/udpbroadcastrelay-26.7-backup
service=/usr/local/etc/rc.d/os-udpbroadcastrelay
relay=udpbroadcastrelay-1.1_1.pkg
plugin=os-udpbroadcastrelay-1.0_7.pkg
action=${1:-check}

fail() { echo "$*" >&2; exit 1; }

case "$action" in
    check|install|rollback) ;;
    *) fail "Usage: sh install.sh [check|install|rollback]" ;;
esac
[ "$(id -u)" = 0 ] || fail "Run as root on OPNsense."
[ "$(uname -s)" = FreeBSD ] && [ "$(uname -m)" = amd64 ] ||
    fail "These packages require FreeBSD on amd64."
abi=$(pkg config ABI) || fail "Cannot identify the package ABI."
[ "$abi" = FreeBSD:15:amd64 ] || fail "Expected FreeBSD:15:amd64, found $abi."
version=$(opnsense-version -v) || fail "Cannot identify OPNsense."
[ -n "$version" ] || fail "Cannot identify OPNsense."
userland=$(freebsd-version -u) || fail "Cannot identify the FreeBSD userland."
case "$userland" in
    15.0-*|15.0) fail "These packages were built for FreeBSD 15.1 or newer." ;;
    15.*) ;;
    *) fail "Expected FreeBSD 15 userland." ;;
esac
[ -s /conf/config.xml ] || fail "Cannot find the OPNsense configuration."
current_relay=$(pkg query '%v' udpbroadcastrelay) || fail "Install the official relay first."
current_plugin=$(pkg query '%v' os-udpbroadcastrelay) || fail "Install the official plugin first."
echo "OPNsense $version, $userland, $abi"
echo "Installed udpbroadcastrelay $current_relay, os-udpbroadcastrelay $current_plugin"

if [ "$action" = rollback ]; then
    case "$current_relay/$current_plugin" in
        1.1_1/1.0_7|1.1_1/1.0_6|1.1/1.0_7) ;;
        *) fail "Unexpected installed versions. Check the saved packages before restoring." ;;
    esac
    cd "$backup"
    relay=udpbroadcastrelay-1.1.pkg
    plugin=os-udpbroadcastrelay-1.0_6.pkg
else
    [ "$current_relay/$current_plugin" = 1.1/1.0_6 ] ||
        fail "Expected official udpbroadcastrelay 1.1 and os-udpbroadcastrelay 1.0_6."
fi
sha256 "$relay" "$plugin" | cmp -s - SHA256 || fail "Package checksum mismatch."
for file in "$relay" "$plugin"; do
    [ "$(pkg query -F "$file" '%n-%v.pkg')" = "$file" ] || fail "Wrong package: $file"
done
[ -x "$service" ] || fail "Relay service script missing."

# The lab used the 26.7.9 base/kernel with 26.7.11p3 core metadata.
# Compare the full version so new patch releases also get a warning.
case "$version/$userland" in
    26.7.9/15.1-RELEASE-p6|26.7.11p3/15.1-RELEASE-p6) ;;
    *)
        echo "WARNING: OPNsense $version with FreeBSD $userland has not been tested." >&2
        echo "Lab setup: OPNsense 26.7.9 base, 26.7.11p3 core metadata, FreeBSD 15.1-RELEASE-p6." >&2
        echo "You can proceed at your own risk. Back up your configuration first." >&2
        ;;
esac

if [ "$action" = check ]; then
    echo "Package checks passed. No changes made. Run 'sh install.sh install' to continue."
    exit 0
fi

if [ "$action" = install ]; then
    [ ! -e "$backup" ] || fail "Archive the previous backup first: $backup"
    (
        umask 077
        mkdir "$backup"
        cd "$backup"
        cp /conf/config.xml config.xml
        pkg query '%n %v' udpbroadcastrelay os-udpbroadcastrelay > versions.txt
        pkg create -o . udpbroadcastrelay os-udpbroadcastrelay
        sha256 udpbroadcastrelay-1.1.pkg os-udpbroadcastrelay-1.0_6.pkg > SHA256
    )
    echo "Saved original packages and private configuration in $backup"
fi

"$service" stop
pkg add -f "./$relay" || fail "Relay install failed. Check $backup before restarting."
pkg add -f "./$plugin" || fail "Plugin install failed. Restore both packages from $backup."
if [ "$action" = install ]; then
    udpbroadcastrelay --help | grep -q -- '--preserve-limited-broadcast' ||
        fail "The installed binary does not support limited broadcasts."
fi
"$service" start
pkg query '%n %v' udpbroadcastrelay os-udpbroadcastrelay
echo "Check each enabled instance in Services > UDP Broadcast Relay."
