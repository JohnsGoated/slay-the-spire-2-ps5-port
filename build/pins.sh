#!/bin/bash
# Where every outside part comes from (address, commit) and what was changed in it. usage: wsl.sh pins.sh [folder for the patches]
cd /root/sts2; P=$1; find . -maxdepth 5 -name .git -not -path './venv/*' -not -path './box/*' 2>/dev/null | while read g; do d=${g%/.git}; [ -n "$(git -C $d remote get-url origin 2>/dev/null)" ] || { echo "$d (no address)"; continue; }
echo "$d $(git -C $d remote get-url origin) $(git -C $d rev-parse HEAD) changed=$(git -C $d status --porcelain -uno | wc -l) new=$(git -C $d status --porcelain | grep -c '^??')"; done
