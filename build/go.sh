#!/bin/bash
# Links, sends and starts the game, then shows the lines that matter. usage: go.sh [seconds]
cd "$(dirname "$0")/.."; export MSYS_NO_PATHCONV=1; bash build/wsl.sh game.sh > out/link.log 2>&1; if grep -qE 'error:|undefined symbol|duplicate symbol' out/link.log; then grep -E 'error:|undefined symbol|duplicate symbol' out/link.log | head -20; exit 1; fi
python build/play.py eboot game | tail -1; python build/play.py launch --while-converting | tail -1; for i in $(seq 1 $((${1:-40} / 4))); do sleep 4; python build/play.py log 100000 > out/last.log; grep -qE 'fatal|compiled ahead \(mods' out/last.log && break; done
grep -nE 'win:|fmod:|libs:|fatal|MODDED|fps|compiled|GDExt|spine' out/last.log | cut -c1-220 | head -${2:-40}; a=$(grep -E 'ps5host:   (rip|frame)' out/last.log | sed -E 's/.*(rip|frame [0-9]+) (0x[0-9a-f]+).*/\2/' | head -16); [ -n "$a" ] && { grep -E 'ps5host:   (rip|frame)' out/last.log | head -3; bash build/wsl.sh sym.sh $a; }
