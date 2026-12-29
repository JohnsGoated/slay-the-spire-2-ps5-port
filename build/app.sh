#!/bin/bash
# Links a home screen app: app.sh <name> <main object or archive>... Result in /root/sts2/out/app/<name>.bin. After link() in the MotorStorm port's build.sh.
set -eo pipefail; here=$(cd "$(dirname "$0")" && pwd); W=/root/sts2; VK=$W/vk SDK=$W/vk/.deps/native/ps5-payload-sdk N=$W/vk/tooling/native T=$W/vk/build/host/ps5-native-tool A=$W/out/app name=$1; shift
export PATH=/usr/lib/llvm-18/bin:$PATH PS5_PAYLOAD_SDK=$SDK L=$A/link-$name; mkdir -p $L/stubs
cc() { sh $VK/tooling/prospero-clang18 "$@"; }
for n in app_crt app_cpp_runtime; do cc -std=c++20 -O2 -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c $N/$n.cpp -o $L/$n.o; done
cc -x c -std=gnu17 -O2 -c $here/../port/host/tls.c -o $L/tls.o; cc -x c -std=gnu17 -O2 -c $here/../port/host/app_libc.c -o $L/app_libc.o; cc -x c -std=gnu17 -O2 -fno-builtin -c $here/../port/host/app_io.c -o $L/app_io.o
args=(); for a in "$@"; do case $a in *.cpp) o=$L/$(basename $a).o; cc -x c++ -std=c++17 -O2 -fPIC -I$here/../port/host -c $a -o $o; args+=($o);; *) args+=($a);; esac; done; set -- "${args[@]}"
# thread variables whose start-up function exists only in name: a program may call it, so each gets an empty one
llvm-nm -u $(printf '%s\n' "${args[@]}" | grep -E '\.(o|a)$') 2>/dev/null | awk '$1=="w" && $2 ~ /^_ZTH/{print $2}' | sort -u > $L/zth.txt; for a in "${args[@]}"; do llvm-nm --defined-only $a 2>/dev/null; done | awk '$NF ~ /^_ZTH/{print $NF}' | sort -u > $L/zth_have.txt
comm -23 $L/zth.txt $L/zth_have.txt | sed 's/.*/__attribute__((visibility("hidden"))) void &(void) {}/' > $L/zth.c; cc -x c -O2 -fPIC -c $L/zth.c -o $L/zth.o
stub() { cc -std=c11 -O2 -fPIC -c "$VK/vendor/ps5/sdk/stubs/$2" -o $L/$1_stub.o; $SDK/bin/prospero-lld --shared -soname $1.prx -o $L/stubs/$1.so $L/$1_stub.o; }
stub libSceAgc agc_canary_link_stub.c; stub libSceAgcDriver agc_driver_canary_link_stub.c
printf '{ local: *; };\n' > $L/local.map
printf 'INCLUDE ps5-pie-unwind.ld\nPROVIDE_HIDDEN(__image_base = ADDR(.text)); PROVIDE_HIDDEN(__image_start = ADDR(.text)); PROVIDE_HIDDEN(__text_start = ADDR(.text)); PROVIDE_HIDDEN(__text_end = ADDR(.text) + SIZEOF(.text));\n' > $L/app.ld
source $VK/tools/radv-link.sh; radv_link_recipe $VK $SDK $VK/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a
# the graphics driver as one object that shows only its entry point: its zlib and others would clash with the engine's
RV=$VK/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a; if [ -z "$NO_VULKAN" ] && ! [ $A/radv.o -nt $RV ]; then ld.lld -r -o $A/radv0.o --whole-archive $RV; { echo vk_icdGetInstanceProcAddr; llvm-nm $A/radv0.o | awk '$2=="C"{print $3}'; } > $A/radv.keep; llvm-objcopy --strip-debug --keep-global-symbols=$A/radv.keep $A/radv0.o $A/radv.o; rm $A/radv0.o; ls -la $A/radv.o; fi
[ -z "$NO_VULKAN" ] && for i in "${!radv_link_inputs[@]}"; do case ${radv_link_inputs[$i]} in --whole-archive|--no-whole-archive) unset "radv_link_inputs[$i]";; *libvulkan*) radv_link_inputs[$i]=$A/radv.o;; esac; done
[ -n "$NO_VULKAN" ] && for i in "${!radv_link_inputs[@]}"; do case ${radv_link_inputs[$i]} in --whole-archive|--no-whole-archive|*libvulkan*) unset "radv_link_inputs[$i]";; esac; done
dolink() { $SDK/bin/prospero-lld -T $L/app.ld -L $VK/tooling/psbc -L $N --eh-frame-hdr --no-dynamic-linker -z nodynamic-undefined-weak "${radv_link_flags[@]}" --version-script $N/app-symbols.map --exclude-libs=ALL --error-limit=0 -e _start -o $L/pie.elf --no-dependent-libraries --version-script=$L/local.map \
  $EXTRA_LINK "${zero[@]}" $L/app_crt.o $L/app_cpp_runtime.o $L/tls.o $L/app_libc.o $L/app_io.o $L/zth.o --start-group "$@" --end-group $L/stubs/libSceAgc.so $L/stubs/libSceAgcDriver.so "${radv_link_inputs[@]}" --as-needed $SDK/target/lib/*.so > $L/link.log 2>&1 || { set +e; grep -oE 'undefined symbol: .*' $L/link.log | sort | uniq -c | sort -rn | head -80; grep -v 'undefined symbol\|>>>' $L/link.log | sort | uniq -c | sort -rn | head -40; exit 1; }; }
zero=(); dolink "$@"
# optional functions nobody defines stay "absent" (address 0) instead of becoming imports the console would refuse
llvm-nm -D -u $L/pie.elf | awk '$1=="w"||$1=="v"{print $2}' | sort -u > $L/weak.txt; for l in $SDK/target/lib/*.so; do llvm-nm -D --defined-only $l 2>/dev/null; done | awk '{print $NF}' | sort -u > $L/stubs.txt
for s in $(comm -23 $L/weak.txt $L/stubs.txt); do zero+=(--defsym=$s=0); done; [ ${#zero[@]} = 0 ] || { echo "absent: ${zero[*]}" | sed 's/--defsym=//g; s/=0//g' | cut -c1-600; dolink "$@"; }
$T link --in $L/pie.elf --out $L/eboot.elf --stub-dir $SDK/target/lib --stub $L/stubs/libSceAgc.so --stub $L/stubs/libSceAgcDriver.so --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
$T self --sign --in $L/eboot.elf --out $A/$name.bin --magic 0x1D3D154F; ls -la $A/$name.bin
# sections the link script doesn't place, and functions whose system module may give a program nothing
llvm-readelf -SW $L/pie.elf | awk '$2 ~ /^\./ || $3 ~ /^\./' | grep -vE ' \.(text|eh_frame|eh_frame_hdr|gcc_except_table|rodata|data|data.rel.ro|got|got.plt|init_array|fini_array|preinit_array|dynsym|gnu.hash|dynstr|rela.dyn|rela.plt|dynamic|tdata|tbss|bss|symtab|strtab|shstrtab|comment|gnu.version|gnu.version_r|hash) ' || true
llvm-nm -D -u $L/pie.elf | awk '{print $NF}' | sed 's/@.*//' | sort -u > $L/imports.txt; for l in kernel_web kernel SceLibcInternal SceNet; do llvm-nm -D --defined-only $SDK/target/lib/lib$l.so | awk '{print $NF}'; done | sort -u > $L/good.txt; echo "imports: $(wc -l < $L/imports.txt), from other modules: $(comm -23 $L/imports.txt $L/good.txt | tr '\n' ' ')"
