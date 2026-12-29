#!/bin/bash
# Builds the port's .NET helper and sends it.
cd "$(dirname "$0")/.."; export MSYS_NO_PATHCONV=1 DOTNET_ROOT="$(cygpath -w $PWD/tools/dotnet11)"; tools/dotnet11/dotnet.exe build port/helper/Sts2Port.csproj -c Release 2>&1 | grep -E 'error' | sort -u | head -5
cp port/helper/bin/Release/net10.0/Sts2Port.dll out/app-game/clr/shared/; python build/ps5.py put out/app-game/clr/shared/Sts2Port.dll /data/homebrew/PPSA57202/clr/shared/Sts2Port.dll | tail -1
