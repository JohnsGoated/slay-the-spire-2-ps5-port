#!/bin/bash
# Builds Godot 4.5.1 (with C#) for the PS5 app: copies port/godot over the source, patches it, compiles, and notes the objects to link in out/app/godot.args.
set -o pipefail; here=$(cd "$(dirname "$0")" && pwd); W=/root/sts2; G=$W/godot; mkdir -p $W/bin $W/out/app
cat > $W/bin/ps5cc <<X
#!/bin/sh
export PS5_PAYLOAD_SDK=$W/vk/.deps/native/ps5-payload-sdk PS5_CLANG=/usr/lib/llvm-18/bin/clang
exec sh $W/vk/tooling/prospero-clang18 "\$@"
X
cat > $W/bin/ps5collect <<X
#!/bin/bash
case "\$1" in --version|-v|-dumpversion|-Wl,--version) exec $W/bin/ps5cc --version;; esac
printf '%s\n' "\$@" > $W/out/app/godot.args; while [ \$# -gt 0 ]; do [ "\$1" = -o ] && touch "\$2"; shift; done
X
chmod +x $W/bin/*; cp -r $here/../port/godot/platform/ps5 $G/platform/; find $G/platform/ps5 -type f -exec sed -i 's/\r$//' {} +
python3 $here/godot_patch.py $G || exit 1
cd $G; $W/venv/bin/scons platform=ps5 target=template_release arch=x86_64 -j${JOBS:-20} -k module_mono_enabled=yes vulkan=yes opengl3=no d3d12=no metal=no accesskit=no sdl=no lto=none debug_symbols=no \
  module_openxr_enabled=no module_mobile_vr_enabled=no module_webxr_enabled=no module_camera_enabled=no module_raycast_enabled=no module_upnp_enabled=no disable_path_overrides=no progress=no "$@" > $W/out/godot.log 2>&1; r=$?
grep -E 'error:|Error [0-9]' $W/out/godot.log | sed 's/^\S*godot\///' | sort | uniq -c | sort -rn | head -${SHOW:-40}; echo "scons: $r, $(grep -c '^\(Compiling\|/root/sts2/bin/ps5cc\)' $W/out/godot.log) lines"; exit $r
