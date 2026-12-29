#!/bin/bash
# Names for crash addresses of the game (or: SYMS=clrtest). usage: wsl.sh sym.sh <address>...
/usr/lib/llvm-18/bin/llvm-nm -nC --defined-only /root/sts2/out/app/link-${SYMS:-game}/pie.elf | grep -i ' [tw] ' > /tmp/syms; python3 - "$@" <<'P'
import sys, bisect
s = [l.rstrip().split(' ', 2) for l in open('/tmp/syms')]; k = [int(x[0], 16) for x in s]
for v in sys.argv[1:]: a = int(v, 16) - 0x400000; i = bisect.bisect(k, a) - 1; print(v, s[i][2][:150], hex(a - k[i]))
P
