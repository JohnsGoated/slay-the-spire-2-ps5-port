#!/bin/bash
# From Git Bash: wsl.sh <script in build/> [args]. Runs it in the build distro (wsl.exe mangles anything more complicated).
export MSYS_NO_PATHCONV=1; s=$1; shift; h=$(cd "$(dirname "$0")" && pwd); exec wsl.exe -d ${PORT_WSL:-playden-build} -- bash /mnt$h/$s "$@"
