#!/bin/bash
# Adds this port's host files to the .NET tree, rebuilds the test host (a payload) and collects what goes to the PS5 in out/dotnet.
set -e; here=$(cd "$(dirname "$0")" && pwd); W=/root/sts2; H=$W/work/runtime/src/coreclr/hosts/ps5host; A=$W/work/runtime/artifacts; O=$here/../out
cp "$here"/../port/host/ps5native.{cpp,h} $H/; sed -i 's/\r$//' $H/ps5native.*
grep -q ps5native.cpp $H/CMakeLists.txt || sed -i 's/^add_executable_clr(ps5host ps5host.cpp/add_executable_clr(ps5host ps5host.cpp ps5native.cpp/' $H/CMakeLists.txt
grep -q PS5_NATIVE_API $H/ps5host.cpp || sed -i 's/^#include "runtimeconfig.h"/&\n#include "ps5native.h"/; s/^            {"RUNTIME_IDENTIFIER", "freebsd-x64"},/&\n            {"PS5_NATIVE_API", std::to_string((unsigned long long)(uintptr_t)ps5native_api())},/; s/^        setenv("DOTNET_PS5_EXE_PATH", exePath.c_str(), 1);/&\n        setenv("DOTNET_EnableWriteXorExecute", "0", 0); \/\/ one writable and executable mapping, so Harmony can patch in place/' $H/ps5host.cpp
sed -i "s|/data/dotnet/ps5host.conf\"|/data/sts2port/ps5host.conf\"|; s|/data/dotnet/launch.req|/data/sts2port/launch.req|" $H/ps5host.cpp
[ $(grep -c 'PS5_NATIVE_API\|ps5native.h\|WriteXor' $H/ps5host.cpp) = 3 ]
bash "$here/box.sh" bash -c 'export CLR_PS5=1 ROOTFS_DIR=$PS5_PAYLOAD_SDK/target TARGET_BUILD_ARCH=x64; cd /work/runtime/artifacts/obj/coreclr/freebsd.x64.Release && ninja -j 20 ps5host' | grep -E 'error|warning: unused|FAILED|Linking.*ps5host' || true
mkdir -p "$O/dotnet/shared"; cp $A/obj/coreclr/freebsd.x64.Release/hosts/ps5host/ps5host "$O/ps5host.elf"
if [ "$1" = all ]; then rsync -r --delete $A/bin/microsoft.netcore.app.runtime.freebsd-x64/Release/runtimes/freebsd-x64/lib/net10.0/ "$O/dotnet/shared/"
cp $A/bin/coreclr/freebsd.x64.Release/IL/System.Private.CoreLib.dll "$O/dotnet/shared/"; mkdir -p "$O/dotnet/icu"; cp $W/work/thirdparty/icu/install/share/icu/*/icudt*.dat "$O/dotnet/icu/"; fi
ls -la "$O/ps5host.elf"; ls "$O/dotnet/shared" | wc -l; du -sh "$O/dotnet"
