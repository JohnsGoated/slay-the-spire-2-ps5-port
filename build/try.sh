#!/bin/bash
# One round for the game: link (add "engine" to build Godot first), send, start, show the log. usage: try.sh [engine] [seconds] [lines]
cd "$(dirname "$0")"; export MSYS_NO_PATHCONV=1; if [ "$1" = engine ]; then shift; bash wsl.sh godot.sh > ../out/engine.log 2>&1 || { grep -E 'error' ../out/engine.log | head; exit 1; }; fi
bash wsl.sh game.sh > ../out/link.log 2>&1; if grep -qE 'error:|undefined symbol|duplicate symbol' ../out/link.log; then grep -E 'error:|undefined symbol|duplicate symbol' ../out/link.log | head -20; exit 1; fi
python play.py eboot game && python play.py launch --while-converting | tail -1 && python play.py wait ${1:-45} "end request" > /dev/null; python play.py log 100000 > ../out/last.log; tail -${2:-60} ../out/last.log | cut -c1-230
a=$(grep -E 'ps5host:   (rip|frame)' ../out/last.log | sed -E 's/.*(rip|frame [0-9]+) (0x[0-9a-f]+).*/\2/' | head -16); [ -n "$a" ] && bash wsl.sh sym.sh $a
