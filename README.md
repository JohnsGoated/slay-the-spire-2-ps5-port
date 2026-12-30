# Slay the Spire 2 for PS5 (unofficial port)

Slay the Spire 2 (PC, Early Access) as a native program for a jailbroken PS5, with your own mods and your own saves. It is not an emulator and not a stream: the engine (Godot 4.5.1), .NET and the graphics driver are built for the PS5 and run the game's own files.

**No game files are included.** You need your own copy from Steam, the Windows version. The game's animation and sound libraries (Spine and FMOD) aren't included either: the port runs them straight from your copy. The icon and background in the PS5's menu are drawn for this port. This is a fan project and has nothing to do with Mega Crit or Sony.

## Install

1. Put the `PPSA57202` folder in `/data/homebrew/` on the PS5, or install it from the store.
2. Start it. Without the game's files it shows a screen that says what goes where, with your PS5's address.
3. Copy your own files in, with a file manager or over FTP. The screen says when it has found them. Press Cross to start.

| What | From your PC | To the PS5 |
|---|---|---|
| **Game** (needed) | everything in `Steam/steamapps/common/Slay the Spire 2` | `PPSA57202/game` |
| **Mods** | Steam Workshop mods: everything in `Steam/steamapps/workshop/content/2868840`. Mods in the game folder's own `mods` folder come along by themselves | `PPSA57202/mods` |
| **Saves** | `%APPDATA%\SlayTheSpire2\steam`, or the folder with a number as its name in it | `PPSA57202/saves` |

The first start prepares the game's effects, which takes about a minute. That happens once.

Later changes work the same way. Close the game, copy new mods or a newer save in, and start it again. If you put in a whole save folder from the PC, it becomes your save and the one from before is kept next to it as `saves-before-1`. To take your progress back to the PC, copy what is in `PPSA57202/saves` over the numbered folder (make a copy of that one first).

To update the port, copy the new files over the old ones. `game`, `mods`, `saves` and `user` stay as they are.

## What to expect

- 1080p at 60 pictures a second, in menus and in fights. When a room opens there can be a hitch of up to about a tenth of a second, and a little more in the first fight after a start
- Controller with PlayStation icons, music, sound, saving, continuing and quitting work
- Mods load as on the PC, through the game's own mod loader, including ones built on BaseLib and RitsuLib. Mods that start another Windows program can't work on a PS5. Play Advisor is one, so the port leaves it out
- Tested so far on one PS5 with firmware 12.40, with game version 0.111.1 and Steam's public beta 0.115.0. The port needs a version of the game made with Godot 4.5; it tells you if yours isn't
- Trophies: see [below](#trophies)
- Steam's own things (cloud saves, playing with Steam friends) aren't there

If something goes wrong, `PPSA57202/log.txt` and `log-before.txt` (the run before) say what happened.

## Trophies

The game's 22 achievements plus a platinum go into the PS5's own trophy list. They stay on your console and aren't PSN trophies. What your save shows you already did counts too.

For this, the port sends a small helper program (`clr/trophy_relay.elf`) to the payload loader on port 9021. It adds two folders to the console's trophy storage and touches no other game's trophies: `/user/trophy2/nobackup/conf/NPWR95720_00` and `/user/home/<your user>/trophy2/nobackup/data/NPWR95720_00`. It needs at least one other game with trophies on the console. Stay offline from PSN.

To turn it off, put a file `args.txt` with the line `PORT_NO_TROPHIES=1` in the `PPSA57202` folder before the first start.

On the PS5 it was tested on, the console took over the set and the 8 trophies already earned in the save. An unlock during play hasn't been checked yet.

## Credits

- [Mega Crit](https://www.megacrit.com) made the game. Buy it on [Steam](https://store.steampowered.com/app/2868840/Slay_the_Spire_2/)
- [Godot Engine](https://godotengine.org), [.NET](https://github.com/dotnet/runtime), [Harmony](https://github.com/pardeike/Harmony) by Andreas Pardeike and [MonoMod](https://github.com/MonoMod/MonoMod)
- [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan), PS5_Mesa and PS5_PayloadSDK by mihawk-99, and [Mesa](https://mesa3d.org): the Vulkan driver
- [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) by John Törnblom and contributors, and BlackBearReloaded's PS5 native app start-up code
- [PS5-Dotnet](https://github.com/JKamsker/PS5-Dotnet) by JKamsker, used with their permission: .NET on the PS5
- [RecompTrophy](https://github.com/cptlamarca/RecompTrophy) by lamarking: the trophies

The port was made with Claude Code.
