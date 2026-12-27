# UDP Broadcast Relay with Limited Broadcast support

This fork adds **Preserve Limited Broadcast** to the OPNsense UDP Broadcast
Relay plugin and the `--preserve-limited-broadcast` option to the relay.
Enable it on individual instances whose devices expect discovery packets
addressed to `255.255.255.255`. One example is a Sonos SSDP M-SEARCH on UDP
1900. The setting is **off by default**, including for existing configurations.

| Destination received by OPNsense | Default | Option enabled |
| --- | --- | --- |
| `255.255.255.255` | Outgoing subnet broadcast | `255.255.255.255` |
| Incoming subnet broadcast | Outgoing subnet broadcast | Outgoing subnet broadcast |
| Multicast group, e.g. `239.255.255.250` | Same group | Same group |

The new option affects the destination only. Leave **Source Address** empty
to preserve the original sender and UDP source port. Existing source overrides,
M-SEARCH proxy settings and DSCP or TTL loop markers still apply.

## Install on OPNsense

This unofficial build upgrades the official `udpbroadcastrelay 1.1` and
`os-udpbroadcastrelay 1.0_6` packages to `1.1_1` and `1.0_7` respectively.
Install the official plugin under **System → Firmware → Plugins** first if
it is missing.

**Untested OPNsense versions produce a warning.** Both `check` and `install`
compare the full version, including patch revisions, with the lab versions
listed below. A warning alone allows you to continue. No override is needed.
The installer still checks for amd64, the `FreeBSD:15:amd64` package ABI,
FreeBSD 15.1 or later within 15.x, the original package versions above and
intact package files.

1. Export your configuration under **System → Configuration → Backups**.
   Use a test firewall first. The install briefly stops all relay instances.
2. Download `udpbroadcastrelay-limited-broadcast-26.7-amd64.tar.gz` from
   [GitHub Releases](https://github.com/msnjdev/udpbroadcastrelay-limited-broadcast/releases).
   Copy the release asset to `/root/` on the firewall. The GitHub source
   archive requires a separate build.
3. Open a root shell on OPNsense. Compare the first command's output with
   the SHA-256 published for the release before extracting the archive.
   The packages are locally built and unsigned.

```sh
cd /root
sha256 udpbroadcastrelay-limited-broadcast-26.7-amd64.tar.gz
tar -xzf udpbroadcastrelay-limited-broadcast-26.7-amd64.tar.gz
cd udpbroadcastrelay-limited-broadcast
sh install.sh check
```

4. If the checks pass and you accept any version warning, run the installer
   in the same directory. It repeats the checks and proceeds immediately.

```sh
sh install.sh install
```

The script saves the current packages, their versions and a private copy of
`config.xml` in `/root/udpbroadcastrelay-26.7-backup/`. Keep this directory
private for rollback. It uses `pkg` for both replacements, then starts the
configured instances. An existing backup directory prevents overwrites.

## Enable and verify

Open **Services → UDP Broadcast Relay**, edit the SSDP instance and enable
**Preserve Limited Broadcast**. Select only the intended interfaces. Keep
UDP **1900** and the SSDP multicast group **239.255.255.250** if in use.
Save and check the service status. Leave the option off on unrelated
instances such as Govee on UDP 4001 or mDNS on UDP 5353.

```sh
pkg query '%n %v' udpbroadcastrelay os-udpbroadcastrelay
ps axww | grep '[u]dpbroadcastrelay --id'
```

Only the enabled instance should show `--preserve-limited-broadcast`.
Capture a discovery request on both VLANs. For example, replace `vlan20`
with the actual egress device.

```sh
tcpdump -eni vlan20 'udp dst port 1900 and dst host 255.255.255.255'
```

Expect the Ethernet destination `ff:ff:ff:ff:ff:ff`, the original payload
and one copy per other configured interface. Check for the device's unicast
`200 OK` reply to the requesting phone. Existing firewall policy must permit
that return path. The plugin does not modify firewall rules.

**Scope.** On FreeBSD, preserved packets use a write-only BPF descriptor bound
to each Ethernet or VLAN interface. This sends a link-layer frame outside the
normal routed IP output path. Review the selected interfaces and ingress
policy before enabling it. There is no IP fragmentation on this path.
Unsupported links or unavailable BPF devices cause startup to fail with the
option enabled.

## Roll back or update

Clear **Preserve Limited Broadcast** on all instances and save. From the
extracted release directory run the following commands.

```sh
cd /root/udpbroadcastrelay-limited-broadcast
sh install.sh rollback
pkg query '%n %v' udpbroadcastrelay os-udpbroadcastrelay
```

The script stops the service, restores the saved packages and starts the
service again. Check all configured instances and repeat a capture. If
configuration recovery is needed, restore the exported XML through
**System → Configuration → Backups**. A full restore also reverts unrelated
changes made since the backup. The script leaves the current XML in place.

If a package operation fails partway, check the installed versions. The
rollback command accepts a mix of the original and modified versions.
If either package is missing, stop the service if available, then use
`pkg add -f` with the two saved packages, relay first and plugin second.
Recheck the instance settings and service state.

After firmware updates, check both versions and the running flags again.
A compatible patch update may keep both packages. An official package
upgrade can replace local changes. Check the ABI, dependencies and plugin
compatibility before reusing a build. This installer never locks packages.

## Lab coverage

The VM used the OPNsense **26.7.9** kernel and base, **26.7.11p3** core
metadata and FreeBSD **15.1-RELEASE-p6**. The installer recognizes those
two OPNsense version strings with that FreeBSD build. Other combinations
trigger the warning, including revisions such as `26.7.9_3`.

The lab covered packet forwarding on Ethernet and tagged VLANs, checksums,
source overrides, loop suppression, multicast, backup, package installation,
service restart and rollback. The VM used pre-rendered service settings.
The live GUI, configd, persistence across reboots and configuration imports,
and discovery with real Sonos and Govee devices still need verification.

## Build the OPNsense packages

The release includes the required sources under `source/`. From a Git
checkout, fetch the [relay revision selected by the port](https://github.com/opnsense/ports/blob/725e9093601820fc4e7e11d6c2e0edf1375f3ea8/net/udpbroadcastrelay/Makefile)
and the matching plugin sources first.

```sh
mkdir -p source
git clone https://github.com/marjohn56/udpbroadcastrelay.git source/relay
git -C source/relay checkout --detach 07d747947047f4c01a3b7dd26bb15beafffeadff
git clone --depth 1 --branch 26.7.9 https://github.com/opnsense/plugins.git source/plugins
```

Use a clean, disposable OPNsense 26.7 amd64 builder with FreeBSD 15.1,
a compiler and native `pkg`. Run as root from the project or release root.
The script applies the [relay patch](opnsense/patch-main.c) and
[plugin patch](opnsense/plugins.patch) in temporary copies. It registers
the daemon on the builder so the plugin package records its dependency.

```sh
sh opnsense/build.sh source/relay source/plugins /tmp/relay-packages
```

To create the GitHub asset in `dist/`, run the following from the Git
checkout using both upstream Git repositories and the verified packages.
Publish the archive SHA-256 alongside the asset.

```sh
sh opnsense/release.sh source/relay source/plugins /tmp/relay-packages
```

## Linux standalone relay (Git checkout only)

The Linux program in the repository root uses positional arguments. The
OPNsense packages use the separate upstream daemon with multicast support.

```sh
make
./udp-broadcast-relay --help
sudo ./udp-broadcast-relay -d --preserve-limited-broadcast 1 1900 eth0 eth1
```

The positional arguments are instance ID (1–99), UDP port and two or more
interfaces. The Linux program requires raw socket privileges. Use `-f` to
fork, `-u USER` to drop privileges after setup and `-s IP` to override the
sender address. Omit the new flag for the original broadcast or PPP behavior.

CONTRIBUTORS
-----------------

-   Patrick Huesmann submitted a patch to make udp-broadcast-relay send
    the packets to the NICs it did not receive them from, based on the
    actual socket, not the broadcast IP. This is useful if more than one
    physical networks share the same broadcast range.
-   Савченко В. М. submitted an `ip-up.local` an `ip-down.local` file to
    automatically restart udp-broadcast-relay when new ppp-interfaces
    come up, see `ppp-if.up-local` for details.
-   Roman Hoog Antink contributed the option `-s` to spoof the source IP of
    forwarded packages.

Thanks to all contributors!

ORIGINAL LINUX PROJECT
--------------------------

-   Web: <http://www.joachim-breitner.de/udp-broadcast-relay/>
-   e-mail:   Joachim Breitner <<mail@joachim-breitner.de>>
-   Github: <https://github.com/nomeata/udp-broadcast-relay/>

HISTORY
-------

*   0.3 2003-09-28

    Sending packets also to ppp addresses

*   0.2 2003-09-18

    Flags for debugging and forking, Compilefixes, Makefile-Target
    "clean"

*   0.1 2003-09-15

    Initial rewrite of udp_broadcast_fw

CREDITS
-------

This is based upon [udp_broadcast_fw](http://www.serverquery.com/udp_broadcast_fw/) by Nathan O'Sullivan.

HISTORY of udp_broadcast_fw
---------------------------

*   0.1.1 - 19 Feb 02

    Moved fork() code to just before main loop so that errors would
    appear

*   0.1 - 18 Feb 02

    Initial release

LICENSE
-------

This code is made available under the GPL. Read the COPYING file inside
the archive for more info.
