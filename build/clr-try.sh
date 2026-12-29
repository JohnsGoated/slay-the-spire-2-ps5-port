#!/bin/bash
# One round for the .NET test app: build (add "all" to join .NET again), send, start, show the log. Stops at a build error.
cd "$(dirname "$0")"; export MSYS_NO_PATHCONV=1; q=quick; [ "$1" = all ] && q=; o=$(bash wsl.sh clrtest.sh $q 2>&1); echo "$o" | grep -E 'error:|undefined symbol' && exit 1; echo "$o" | grep -q 'clrtest.bin$' || { echo "$o" | tail -5; exit 1; }
python play.py eboot clr && python play.py launch --while-converting | tail -1 && python play.py wait ${2:-45} "end request" | tail -n +${3:-18}
