#!/bin/bash
# Joins the PS5 build of .NET into one object file, out/app/clr.o, that shows only the names a program needs to start it.
# Everything else (ICU, OpenSSL, zlib, the C++ library) becomes private, so it can't clash with Godot's own copies.
set -eo pipefail; here=$(cd "$(dirname "$0")" && pwd); W=/root/sts2; O=$W/work/runtime/artifacts/obj/coreclr/freebsd.x64.Release; A=$W/out/app; H=$W/work/runtime/src/coreclr/hosts/ps5host; mkdir -p $A
export PATH=/usr/lib/llvm-18/bin:$PATH PS5_PAYLOAD_SDK=$W/vk/.deps/native/ps5-payload-sdk; S=$PS5_PAYLOAD_SDK/target/lib; cc="sh $W/vk/tooling/prospero-clang18"
# the host's own files again, with the app's settings
F="-O2 -fPIC -DPS5_APP -DNDEBUG -I$H -I$O/inc -I$W/work/runtime/src/coreclr/hosts/inc -I$W/work/runtime/src/native -include $here/../port/host/app_compat.h"
for f in clr_mem ps5native; do $cc -x c++ -std=c++17 $F -fno-rtti -I$here/../port/host -c $here/../port/host/$f.cpp -o $A/h_$f.o & done
sed 's/^int main(int argc/extern "C" int ps5host_main(int argc/; s#/data/sts2port/ps5host.conf#/app0/clr/ps5host.conf#; s#/data/sts2port/launch.req#/app0/clr/launch.req#' $H/ps5host.cpp > $A/ps5host_app.cpp
sed -i 's/^    RedirectOutput(cfg);$/    (void)RedirectOutput;/' $A/ps5host_app.cpp; sed -i 's/^        \/\/ Content root for ASP.NET Core/        printf("ps5host: TPA names: %zu, %zu bytes, StackTrace %s\\n", seen.size(), tpa.size(), strstr(tpa.c_str(), "StackTrace.dll") ? "there" : "missing");\n&/' $A/ps5host_app.cpp; cat $here/../port/host/ps5host_godot.inc >> $A/ps5host_app.cpp; sed -i "s/^        std::vector<const char\*> argv;$/        if (g_godotName) { g_host = hostHandle; g_domain = domainId; return coreclr_create_delegate(hostHandle, domainId, g_godotName, \"GodotPlugins.Game.Main\", \"InitializeFromGameProject\", g_godotFunction); }\n&/; s/^    long long g_startMs = 0;/&\n    const char* g_godotName = nullptr; void* g_host = nullptr; unsigned g_domain = 0; void** g_godotFunction = nullptr;/" $A/ps5host_app.cpp; [ $(grep -c g_godotName $A/ps5host_app.cpp) = 3 ]
$cc -x c++ -std=c++17 $F -c $A/ps5host_app.cpp -o $A/h_ps5host.o &
for f in ps5env runtimeconfig componentdeps crashreport; do $cc -x c++ -std=c++17 $F -c $H/$f.cpp -o $A/h_$f.o & done
$cc -x c -std=gnu17 $F -c $here/../port/host/app_compat.c -o $A/h_app_compat.o & 
for j in $(jobs -p); do wait $j; done
cd $O; L=$(bash $here/box.sh bash -c 'cd /work/runtime/artifacts/obj/coreclr/freebsd.x64.Release; ninja -t commands hosts/ps5host/ps5host | tail -1' | sed 's/ && cd .*//' | tr ' ' '\n' | grep -E '\.(o|a)$' | grep -v 'hosts/ps5host/' | grep -v libunwind.a | sed 's#^/work/#/root/sts2/work/#' | sort -u)
ld.lld -r -o $A/clr0.o -u DotNetRuntimeInfo -u g_dacTable -u MetaDataGetDispenser -u DotNetRuntimeContractDescriptor $A/h_*.o $(echo "$L" | grep '\.o$') $O/hosts/ps5host/CMakeFiles/ps5host.dir/work/runtime/artifacts/obj/_version.c.o --start-group $(echo "$L" | grep '\.a$') $S/libc++.a $S/libc++abi.a $S/libunwind.a --end-group
R=""; for n in mmap munmap mprotect madvise posix_madvise msync mlock munlock dladdr dup close open flock fstat stat lseek read pread access sys_mmap rename readdir sysctlbyname fsync; do R="$R --redefine-sym $n=clr_$n"; done
printf '%s\n' ps5host_main ps5host_godot ps5host_helper ps5host_install_crash_reporter coreclr_initialize coreclr_create_delegate coreclr_execute_assembly coreclr_shutdown_2 coreclr_set_error_writer clr_properties ps5native_api clr_mmap clr_munmap clr_mprotect clr_madvise clr_posix_madvise clr_msync clr_mlock clr_munlock > $A/keep.txt
llvm-nm $A/clr0.o | awk '$2=="C"{print $3}' >> $A/keep.txt
# clr_mem.cpp and ps5native.cpp call the real mmap; their calls are marked first
llvm-objcopy --strip-debug --keep-global-symbols=$A/keep.txt $R $A/clr0.o $A/clr.o
ls -la $A/clr0.o $A/clr.o; llvm-nm -u $A/clr.o | awk '{print $NF}' | sort > $A/undef.txt; wc -l < $A/undef.txt
