#!/bin/bash
# Fetches Godot 4.5.1-stable (the commit the game's own C# library was built from) and the build tool SCons.
set -e; W=/root/sts2; cd $W; [ -d godot/.git ] || git clone -q --depth 1 -b 4.5.1-stable -c advice.detachedHead=false https://github.com/godotengine/godot.git
git -C godot log -1 --format=%H; [ -x venv/bin/scons ] || { python3 -m venv venv; venv/bin/pip -q install scons==4.9.1; }; venv/bin/scons --version | sed -n 2p
