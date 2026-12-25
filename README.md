# SideLine (EMAG, 1996) for macOS, Windows and Linux

A static recompilation of the DOS game: `MAIN.EXE` is translated to C and compiled natively, with widescreen,
controller rumble and a launcher. The builds are self-contained: no CD image or DOSBox needed to play.

**This repository holds no game files.** You need your own copy of the game and its CD image to build it.

| | Player 1 | Player 2 |
|---|---|---|
| Move | arrow keys | W A S D |
| Fire | Space or Z | left Ctrl |
| Change weapon | X | left Alt |
| Bomb | C | left Shift |

Return starts or joins, Y/N answers "Continue?", Alt+Return toggles full screen.
Game controllers: A fire, B change, X bomb, Start, Back = Esc.

High scores are kept in `~/Library/Application Support/SideLine`.

Widescreen shows more of the level (16:9 = 428x240, 16:10 = 384x240, original = 320x240).
Menus, title screens and stage 5 (a vertical shaft drawn exactly 320 pixels wide) stay at the original width.

## Building
1. Put the game's files (`MAIN.EXE`, `SIDELINE.PKS`, ...) in `recomp/orig`.
2. Put the files the game loads in `recomp/data`: `API4GW.INI`, `APIFONT.FNT`, `MUSIC.MPF`, `RANK.DAT`, `SIDELI95.CFG`,
   `SIDELINE.CD`, `SIDELINE.CFG`, `SIDELINE.PKS`, `SOUND.DPF`, plus `recomp/assets/banner.png`.
3. Make the music from the CD image: `recomp/tools/extract_music.sh sideline.BIN recomp/data/music` (needs `lame`).
4. In `recomp`: `cmake -G Ninja -S . -B build` (after a first `python3 tools/recomp.py orig/MAIN.EXE gen src/hooks.txt`),
   then `tools/b.sh` regenerates the C and compiles it.

| Platform | Script | Needs |
|---|---|---|
| macOS | `tools/bundle.sh` | Xcode command line tools, cmake, ninja, Homebrew `sdl2-compat` and `sdl3`, Python with `capstone` |
| Windows | `tools/build_win.sh` | Homebrew `mingw-w64`; `SDL2-devel-2.32.10-mingw.tar.gz` unpacked in `win/sdl2` |
| Linux | `tools/build_linux.sh` | a running Docker engine and the downloads below in `linux/dl` |

Output goes to `$DEST`, else to `DEST_MACOS` / `DEST_WINDOWS` / `DEST_LINUX` set in `tools/local.sh` (not in git), else to `recomp/dist`.

Linux downloads: `SDL2-2.32.10.tar.gz` (libsdl-org/SDL), `minimp3.h` and `minimp3_ex.h` (lieff/minimp3), `tsf.h`
(schellingb/TinySoundFont), `GeneralUser-GS.sf2` (mrbumpy409/GeneralUser-GS), `runtime-x86_64` (AppImage/type2-runtime).
If the SoundFont changes, regenerate `src/song_gain_sf2.h` with `tools/midi_levels_linux.c`.

Scores, settings and logs: `~/Library/Application Support/SideLine`, `%APPDATA%\SideLine`, `~/.local/share/SideLine`.
