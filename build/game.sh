#!/bin/bash
# Links the game's program for the PS5: Godot, .NET and the loader for the player's own Spine and FMOD libraries. Result: out/app/game.bin.
here=$(cd "$(dirname "$0")" && pwd); W=/root/sts2; cd $W/godot
grep -E '\.(o|a)$' $W/out/app/godot.args | grep -v '^-' | sed "s#^#$W/godot/#; s#^$W/godot//#/#" > $W/out/app/godot.in; grep '^-l' $W/out/app/godot.args | tr '\n' ' '; wc -l < $W/out/app/godot.in
# clang's PS5 target refuses Windows' way of calling functions, FreeBSD's (the same machine and headers) has it
S=$W/vk/.deps/native/ps5-payload-sdk; for n in win_lib game_libs; do /usr/lib/llvm-18/bin/clang++ -target x86_64-unknown-freebsd11 -march=znver2 -std=c++17 -O2 -fPIC -fno-plt -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-stack-protector -femulated-tls -fdenormal-fp-math=ieee \
  -D__PROSPERO__=1 -nostdinc++ -isysroot $S -isystem $S/target/include/c++/v1 -isystem $S/target/include -isystem $S/target/include_common -I$W/godot -I$W/godot/platform/ps5 -c $here/../port/host/$n.cpp -o $W/out/app/$n.o || exit 1; done
bash $here/app.sh game $(cat $W/out/app/godot.in) $W/out/app/clr.o $W/out/app/win_lib.o $W/out/app/game_libs.o
