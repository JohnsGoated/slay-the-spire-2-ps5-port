#!/bin/bash
# Builds .NET (Release) for the PS5 in the build box: OpenSSL, ICU, the runtime, the framework. Logs in /root/sts2/out/logs.
here=$(cd "$(dirname "$0")" && pwd); export FLAVOR=Release; L=/root/sts2/out/logs; mkdir -p $L; run() { bash "$here/box.sh" "${@:2}" > $L/$1.log 2>&1; echo "$(date +%T) $1 rc=$?"; }
run openssl bash /src/thirdparty/openssl/build.sh & run icu bash /src/thirdparty/icu/build.sh & wait
run clr bash /src/build-clr.sh -numproc 20
run host bash -c 'export CLR_PS5=1 ROOTFS_DIR=$PS5_PAYLOAD_SDK/target TARGET_BUILD_ARCH=x64; cd /work/runtime/artifacts/obj/coreclr/freebsd.x64.Release && ninja -j 20 ps5host && ls -la hosts/ps5host/ps5host'
run managed bash /src/build-managed.sh
tail -4 $L/{openssl,icu,host,managed}.log
