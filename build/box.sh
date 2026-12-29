#!/bin/bash
# Runs a command in the build box: a plain Ubuntu 24.04 folder inside WSL, separate from the MotorStorm build setup.
# Same paths as PS5-Dotnet's container: /src = port scripts, /work = build tree, /out = results. Usage: box.sh <command...>
B=/root/sts2/box; mkdir -p $B/{src,work,out} /root/sts2/{src,work,out}
export B; exec unshare -m bash -c 'mount --bind /root/sts2/src $B/src; mount --bind /root/sts2/work $B/work; mount --bind /root/sts2/out $B/out
mount -t proc proc $B/proc; mount --rbind /dev $B/dev; mount --rbind /sys $B/sys; cp -L /etc/resolv.conf $B/etc/resolv.conf
exec chroot $B /usr/bin/env -i HOME=/root TERM=dumb LANG=en_US.UTF-8 PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin FLAVOR="${FLAVOR:-Checked}" PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk PS5_ICU_INCLUDE=/opt/ps5-icu/include DOTNET_CLI_TELEMETRY_OPTOUT=1 "$@"' _ "$@"
