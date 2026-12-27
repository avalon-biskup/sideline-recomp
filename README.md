<div align="center">

<img src="recomp/assets/banner.png" alt="SideLine" width="100%">

# SideLine Recomp

**The 1996 DOS shoot 'em up, wider, with rumble, and free of its CD.**<br>
Play EMAG's *SideLine* as a real macOS, Windows or Linux program. No DOSBox, no emulator, no disc in the drive.

![macOS 11+](https://img.shields.io/badge/macOS-11%2B%20·%20Apple%20silicon-1f6feb?style=flat-square&logo=apple)
![Windows](https://img.shields.io/badge/Windows-10%20and%2011%20·%2064--bit-0078d4?style=flat-square)
![Linux](https://img.shields.io/badge/Linux-Ubuntu%2022.04%2B%20·%20x86--64-e95420?style=flat-square&logo=ubuntu&logoColor=white)
![Widescreen](https://img.shields.io/badge/widescreen-16%3A9%20and%2016%3A10-2ea043?style=flat-square)
![Players](https://img.shields.io/badge/players-1%20or%202-8957e5?style=flat-square)
[![License](https://img.shields.io/badge/license-GPL%20v3%2B-blue?style=flat-square)](LICENSE)

[At a glance](#-at-a-glance) · [First start](#-first-start) · [Before and after](#-before-and-after) · [What's new](#-what-was-added) · [Controls](#-controls) · [Good to know](#-good-to-know) · [Build it](#-build-it-yourself) · [How it works](#-how-it-works) · [Credits](#-built-on-the-work-of-others)

</div>

<br>

<p align="center">
  <img src="docs/airship.png" alt="An airship opens fire over the red sky of stage 3" width="49%">
  <img src="docs/boss.png" alt="A boss blows up in stage 8" width="49%">
</p>

## ✨ At a glance

| | |
|---|---|
| 🖥️ **True widescreen** | 16:9 shows a third more of the level, with nothing stretched. 16:10 and the original 4:3 are one click away |
| ⚡ **A native program** | The game's own code, translated to C and compiled for your computer |
| 🎵 **CD music without the CD** | The disc's 8 music tracks play from 55 MB of MP3, made from your own copy the first time you start |
| 🔊 **Even volume** | Songs are levelled, so the end-of-stage music no longer drowns out the rest |
| 🎮 **Controllers that rumble** | Bombs, bosses, hits and power-ups each have their own feel. Each player can choose their controller and its buttons |
| 👥 **Two players** | The second player can join at any time, on the same keyboard or with a controller |
| 🍎🪟🐧 **macOS, Windows and Linux** | One app for each, with nothing else to install. You add your copy of the game once |

## 📂 First start

The app doesn't contain the game. The first time you open it, choose your own copy of SideLine, or drop it on the window:

| | |
|---|---|
| 🗜️ **A zip** | Such as the eXoDOS release. No need to unpack it |
| 💿 **The CD image** | `.cue`, `.bin`, `.img` or `.iso` |
| 📁 **A folder** | One that holds the CD image, or a zip with it |

It checks the files, copies what it needs and turns the CD music into MP3. That takes seconds on a recent Mac, and it's only
done once. Your original is never changed, and you can delete or move it afterwards.

<sub>The installed game folder alone isn't enough: SideLine leaves its biggest files on the CD. An `.iso` works but has no music, because that format can't hold it.</sub>

### With RecompLauncher

SideLine also works with [RecompLauncher](https://recomplauncher.com). It asks for your CD image, sets the game up, shows
the settings on the game's page, and Play goes straight into the game. Everything the game writes then stays in its own
folder there.

## 📸 Before and after

The same places in both: the original 4:3 picture on the left, 16:9 on the right. Ships and scenery keep their size and
shape. The extra room is ahead of you, so you see what's coming sooner.

**Stage 3:** the next platform and both lightning arms come into view

<p align="center">
  <img src="docs/sky-before.png" alt="Stage 3, before: 4:3" width="42%">
  <img src="docs/sky-after.png" alt="Stage 3, after: 16:9" width="56%">
</p>

**Stage 6:** more of the cave, and the enemies waiting in it

<p align="center">
  <img src="docs/caves-before.png" alt="Stage 6, before: 4:3" width="42%">
  <img src="docs/caves-after.png" alt="Stage 6, after: 16:9" width="56%">
</p>

**Stage 7:** the whole platform, and the gun below it

<p align="center">
  <img src="docs/machines-before.png" alt="Stage 7, before: 4:3" width="42%">
  <img src="docs/machines-after.png" alt="Stage 7, after: 16:9" width="56%">
</p>

| Picture | Size | Compared with the original |
|---|---|---|
| **4:3** | 320 x 240 | The original view |
| **16:10** | 384 x 240 | 20% wider |
| **16:9** | 428 x 240 | 34% wider |

<p align="center"><sub>Menus, title screens and stage 5, a vertical shaft drawn exactly 320 pixels wide, stay in 4:3.</sub></p>

## 🎨 What was added

### One window before you play

<img src="docs/launcher.png" alt="The launcher on macOS, the first time it opens" width="46%" align="right">

It opens before each game and remembers your choices.

**Aspect ratio.** 4:3 as in 1996, 16:10 or 16:9.

**Full screen.** Or a window. Alt+Enter switches while you play.

**Smooth scaling.** Softens the pixels. Leave it off to keep them sharp.

**Volume.** Music and effects, each on its own.

**Controllers.** One choice for each player: automatic, off, or one of those connected. **Buttons…** beside it changes
what each button does: click an action, then press the button you want.

<br clear="right">

### Rumble you can read

| | Feel |
|---|---|
| 🎁 **Picking up a power-up** | A short, light tap |
| 💥 **Getting hit** | A medium jolt |
| 💣 **Dropping a bomb** | Long and strong, at full power |
| 👾 **A boss exploding** | The longest one, at full power |

### More from the game

<p align="center">
  <img src="docs/swarm.png" alt="A swarm of mines fires in every direction" width="49%">
  <img src="docs/lightning.png" alt="A boss closes in between two bolts of lightning" width="49%">
</p>
<p align="center">
  <img src="docs/corridor.png" alt="A corridor full of moving gun platforms" width="49%">
  <img src="docs/beam.png" alt="The beam weapon against a boss" width="49%">
</p>

<p align="center"><sub>All pictures are taken from the game, at three times their size. Click one to see it in full.</sub></p>

## 🎮 Controls

| | Player 1 | Player 2 | Controller |
|---|---|---|---|
| **Move** | arrow keys | `W` `A` `S` `D` | stick or d-pad |
| **Fire** | `Space` or `Z` | left `Ctrl` | A |
| **Change weapon** | `X` | left `Alt` | B or right shoulder |
| **Bomb** | `C` | left `Shift` | X or Y |
| **Start or join** | `Enter` | `Enter` | Start |

On automatic, the first controller plugged in is player 1 and the second is player 2. The launcher lets you choose instead, and change the controller's buttons. `Esc` or the controller's Back button goes back, `Y` and `N` answer "Continue?", and `Alt`+`Enter` switches full screen.

## 📋 Good to know

- **macOS** has been played, with a controller too. That was before the game import and the controller choice were added.
- **Windows** builds, but hasn't been run on a Windows PC yet, the import included.
- **Linux** needs Ubuntu 22.04, or another system with glibc 2.35 or later. It has been checked in an emulated Ubuntu 22.04, not on a real PC with a screen, speakers and a controller.
- **macOS 11 to 26** should work, but the app has only been run on macOS 27.
- **RecompLauncher** support was checked by running the same commands it uses, not in the launcher itself.
- **The ending** hasn't been checked on any of them.
- **On Windows "N" editions**, install the Media Feature Pack, or the CD music stays silent.
- **Songs that aren't on the CD** are MIDI. Each system plays them with its own instruments, so they sound a little different.

Under RecompLauncher, that's `recompdata` in the game's folder. Otherwise, the imported game, high scores, and the log on Windows and Linux are kept here:

| | Folder |
|---|---|
| 🍎 **macOS** | `~/Library/Application Support/SideLine` |
| 🪟 **Windows** | `%APPDATA%\SideLine` |
| 🐧 **Linux** | `~/.local/share/SideLine` |

## 🔧 Build it yourself

**You need `MAIN.EXE` from your own copy of SideLine.** This repository holds no game files, no music and none of the
code translated from the game. Everything is built on a Mac, for all three systems.

> [!IMPORTANT]
> A finished build has no game files in it, but it does contain code translated from the game. Keep it to yourself.

**1. Add three files** to the `recomp` folder:

| File | Where it goes |
|---|---|
| `MAIN.EXE`, from the CD | `orig/` |
| `lame-4.1.tar.gz`, from [LAME](https://lame.sourceforge.io) | `linux/dl/`, for all three systems |
| `SDL2-2.32.10.tar.gz`, from [SDL](https://github.com/libsdl-org/SDL/releases) | `linux/dl/`, for macOS and Linux |

**2. Translate the game and compile it:**

```bash
cd recomp
tools/b.sh
```

**3. Make the app you want:**

```bash
tools/bundle.sh        # macOS: SideLine.app
tools/build_win.sh     # Windows: a zip
tools/build_linux.sh   # Linux: an AppImage
```

`tools/release.sh` then packs all three for a GitHub release, with [recomplauncher.json](recomplauncher.json) in each.

Builds go to `recomp/dist`. To send them elsewhere, set `DEST_MACOS`, `DEST_WINDOWS` or `DEST_LINUX` in
`recomp/tools/local.sh`, which git ignores.

<details>
<summary><b>What each system needs</b></summary>
<br>

| | Tools | Downloads |
|---|---|---|
| **macOS** | Xcode command line tools; Homebrew `cmake` and `ninja`; Python with `capstone` | Only the files above |
| **Windows** | The above, and Homebrew `mingw-w64` | `SDL2-devel-2.32.10-mingw.tar.gz` from [SDL](https://github.com/libsdl-org/SDL/releases), unpacked in `recomp/win/sdl2` |
| **Linux** | The above, and a running Docker engine | The files above and below, in `recomp/linux/dl` |

| Linux file | From |
|---|---|
| `minimp3.h`, `minimp3_ex.h` | [minimp3](https://github.com/lieff/minimp3) |
| `tsf.h` | [TinySoundFont](https://github.com/schellingb/TinySoundFont) |
| `GeneralUser-GS.sf2` | [GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS) |
| `runtime-x86_64` | [AppImage runtime](https://github.com/AppImage/type2-runtime) |

If you change the SoundFont, remake `src/song_gain_sf2.h` with `tools/midi_levels_linux.c`, which measures how loud each
song is.

</details>

## 🧠 How it works

```mermaid
flowchart LR
  A["MAIN.EXE<br>1996, 32-bit DOS"] --> B["recomp.py<br>translates it"]
  B --> C["C code<br>about 137,000 lines"]
  H["Hooks<br>widescreen, rumble"] --> D
  C --> D["Compiler"]
  R["Runtime<br>picture, sound, input"] --> D
  D --> E["macOS · Windows · Linux"]
```

Nothing is emulated while you play. The game's machine code is translated to C ahead of time, and a small runtime stands
in for DOS, the VGA card and the sound card.

| File | Job |
|---|---|
| [recomp.py](recomp/tools/recomp.py) | Reads `MAIN.EXE` and writes the C code |
| [import.c](recomp/src/import.c) | Finds the game in a folder, zip or CD image, checks it and makes the MP3s |
| [rt.c](recomp/src/rt.c) | Memory, timing and the DOS calls the game makes |
| [video.c](recomp/src/video.c) | The VGA picture, the window, keyboard and controllers |
| [wide.c](recomp/src/wide.c) | Widescreen. The game builds its picture column by column, so this gives it more columns to draw |
| [rumble.c](recomp/src/rumble.c) | Rumble, set off by the game's own routines for bombs, hits, power-ups and bosses |
| [hooks.txt](recomp/src/hooks.txt) | The places in the game where these additions plug in |
| `audio.m`, `audio_win.c`, `audio_linux.c` | Music and effects on each system |
| `main.m`, `main_win.c`, `main_linux.c` | The launcher on each system |
| [buttons.c](recomp/src/buttons.c) | What each controller button does, for each player |
| [setup.c](recomp/src/setup.c), [recomplauncher.json](recomplauncher.json) | Setup and settings for RecompLauncher |

## 🧱 Built on the work of others

| Project | What it does here |
|---|---|
| [SDL](https://www.libsdl.org) | Window, picture, sound and controllers |
| [Capstone](https://www.capstone-engine.org) | Reads the game's machine code |
| [LAME](https://lame.sourceforge.io) | Makes the MP3 files, inside the app |
| [minimp3](https://github.com/lieff/minimp3) | Plays them on Linux |
| [TinySoundFont](https://github.com/schellingb/TinySoundFont) and [GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS) | Play the MIDI songs on Linux |
| [stb_truetype](https://github.com/nothings/stb) and [DejaVu Sans](https://dejavu-fonts.github.io) | The launcher's text on Linux |
| [MinGW-w64](https://www.mingw-w64.org) | Builds the Windows version from a Mac |
| [AppImage runtime](https://github.com/AppImage/type2-runtime) | Makes the Linux version a single file |

**Made for this project:** the translator, the runtime, the game import, widescreen, rumble, the levelled music, the launchers and the
packaging for the three systems.

## ⚖️ License

The code made for this project is free software under the [GNU General Public License, version 3](LICENSE) or, at your
option, any later version. It comes with no warranty.

The license doesn't cover *SideLine* itself: the game, its artwork (including the pictures, banner and icon here), its music,
and the code translated from `MAIN.EXE` in the finished builds belong to their owners. The projects listed above keep their
own licenses.

---

<div align="center">
<sub>A fan project, not made or approved by EMAG. SideLine, its artwork and the pictures here are © 1996 Electronic Music and Animated Graphics Co., Ltd.</sub>
</div>
