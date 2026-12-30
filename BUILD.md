# Building

The build runs on Windows with WSL 2 (Ubuntu with clang 18, set its name in `PORT_WSL`) and Git Bash. `build/wsl.sh <script>` runs a script inside WSL; everything outside this repo lands in `/root/sts2` there. The game's own files are read from your Steam copy. Nothing of the game is in this repo.

| Part | Version | What is changed |
|---|---|---|
| [PS5-Dotnet](https://github.com/JKamsker/PS5-Dotnet) (.NET 10.0.16) | as of 2026-12-10 | `build/host.sh` and `build/clrobj.sh` add `port/host`. Its own patch isn't copied here, `build/setup.sh` takes it from your clone |
| [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) | `7f492b4c` | nothing |
| [PS5_PayloadSDK](https://github.com/mihawk-99/PS5_PayloadSDK) | `b83202be` | nothing |
| [Godot](https://github.com/godotengine/godot) | 4.5.1-stable | `port/godot` (the PS5 platform) and `build/godot_patch.py` |
| [Harmony](https://github.com/pardeike/Harmony) | 2.4.3 | `patches/Harmony-2.4.3.patch` |
| [MonoMod](https://github.com/MonoMod/MonoMod) | `c2060542` | `patches/MonoMod.patch` (the PS5 as a system) |

1. **.NET:** clone PS5-Dotnet, then `wsl.sh setup.sh <its port folder>`, `wsl.sh dotnet.sh`, `wsl.sh host.sh all`, `wsl.sh clrobj.sh`.
2. **Graphics driver:** clone PS5_Vulkan to `/root/sts2/vk` and build its RADV release library with its own scripts.
3. **Engine:** `wsl.sh godot-get.sh`, `wsl.sh godot.sh`.
4. **Harmony:** clone it to `src/harmony` with MonoMod in `src/harmony/LocalMonoMod`, apply the two patches, `dotnet build Lib.Harmony/Lib.Harmony.csproj -c Release -f net10.0`.
5. **The program:** `wsl.sh game.sh`, `wsl.sh relay.sh` (the trophy helper), `python build/stage.py`, `build/helper.sh` (the port's .NET part).
6. **Package:** `python build/release.py <version>` makes the zip and stops if a file of the game is in it. It needs `pip install pillow numpy etcpak`: the menu's background is also written as `pic0.dds`, because the PS5 only takes a background in from that file, while the game is being added.

`build/try.sh`, `play.py`, `shot.py`, `probe.py` and `bench.py` start and measure the app on a PS5 (`PS5_HOST` is its address).

## Where things are

- `port/host`: what a PS5 app needs around .NET and the engine. `win_lib.cpp` and `game_libs.cpp` load the player's own Spine and FMOD libraries (Windows DLLs)
- `port/godot/platform/ps5`: screen, sound, controller, files
- `port/helper`: the port's .NET part (compiling ahead, effects, trophies). `port/trophies`: the program that hands trophies to the console
- `port/setup`: the screen that says which files are missing
