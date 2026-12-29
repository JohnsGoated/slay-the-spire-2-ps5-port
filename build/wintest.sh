#!/bin/bash
# Builds and runs the PC test of the Windows library loader. usage: wsl.sh wintest.sh
W=/root/sts2; R=$(cd "$(dirname "$0")/.." && pwd); H=$R/port/host; export PS5_GAME_DATA="/mnt/c/Program Files (x86)/Steam/steamapps/common/Slay the Spire 2/data_sts2_windows_x86_64"
/usr/lib/llvm-18/bin/clang++ -std=c++17 -g -O1 -D_GNU_SOURCE -w -I$W/godot -I$W/godot/platform/ps5 $H/win_test.cpp $H/win_lib.cpp -o /tmp/win_test -lpthread -lm || exit 1
B=$(dirname "$(find $W $R/out -name Master.bank 2>/dev/null | head -1)"); echo "banks: $B"; ls $B; timeout 60 /tmp/win_test "$B" Music.bank SFX.bank 2>&1 | head -70; echo "exit ${PIPESTATUS[0]}"
