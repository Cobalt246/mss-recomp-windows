# Mario Super Sluggers for Windows

Mario Super Sluggers (Wii) running as a Windows program. The game's code has been recompiled to C and
runs on a small runtime that takes the place of the Wii's hardware, so there's no emulator involved.

This is the Windows fork of [PotatoCannon11/mss-recomp](https://github.com/PotatoCannon11/mss-recomp),
which did the recompilation itself. If you're on Linux, use that project instead.

**You need your own copy of the game.** Nothing from the game is in this repository. You'll need a disc
image of the **USA release (RMBE01)** as a `.wbfs`, `.iso` or `.rvz` file.

### [⬇ Download the latest release](https://github.com/Cobalt246/mss-recomp-windows/releases/latest)

## Installing

You'll need 64-bit Windows 10 (version 1803) or newer, a graphics driver with OpenGL 4.4, and about
3 GB of free space.

1. Go to the [**latest release**](https://github.com/Cobalt246/mss-recomp-windows/releases/latest) and download the `mss-recomp-windows-<version>.zip` file from **Assets**.
   Right-click the ZIP and choose **Extract All**. Put the folder somewhere it can stay, like Documents.
2. Drag your disc image onto **`build-windows.bat`** in that folder (or double-click it and pick the
   disc image when it asks).

   Windows may say "Windows protected your PC", since the file was downloaded. Click **More info**, then
   **Run anyway**. A window opens and takes care of the rest:
   - The first time, it installs the compiler it needs (MSYS2, about 1 GB) through Windows' `winget`.
     Say yes if Windows asks for permission. If your Windows doesn't have `winget`, it offers to install
     it or opens its Microsoft Store page.
   - It checks the disc is the USA version, extracts it and builds the game. This takes a few minutes.
   - It says **Done!** when it's finished.
3. Open **`build\Launcher.exe`**, set up your controls, and press **Play**. To get a desktop shortcut,
   right-click it, choose **Show more options**, then **Send to**, then **Desktop (create shortcut)**.

The `build` folder has everything the game needs, so you can move or copy it on its own.

**Updating:** download the newest ZIP from [Releases](https://github.com/Cobalt246/mss-recomp-windows/releases),
extract it, and drag your disc image onto `build-windows.bat` in the new folder. Your saves, controls and cheats live in `%APPDATA%\mss-recomp`, so they carry over.

## The launcher

- **Controls:** set up players 1 to 4 (see below).
- **Game:** fullscreen, 4:3, internal resolution, texture packs, rumble, **Unlock everything**, a log
  window for troubleshooting, and buttons to open the saves, mods and textures folders.
- **Cheats:** Gecko codes (see below).
- **Netplay:** host or join an online game.

The game's sound plays at 80% by default, since it's very loud otherwise. Esc quits, and Alt+Enter or F11
switches fullscreen on and off. The window can be any size or shape: the picture fills it without
stretching, and wider windows just show more to the sides.

## Controls

Each player (1 to 4) has a control mode, a device, and their own binds. Pick the player at the top of the
Controls tab.

**Emulated Wii Remote** works like Dolphin: you bind your keyboard, mouse or controller to the Wii
Remote and Nunchuk buttons, the Nunchuk stick, the pointer, tilt and motions (swing, shake, pitch up,
pitch down). You then pick the game's control scheme in its own Controls screen, the same as on a Wii.
- Nothing is bound to start with. The launcher warns you if you press Play without any binds.
- The motions play once per press (Shake keeps going while held). Pitching: Pitch Up winds up, Pitch
  Down throws (quickly one after the other: an uncharged pitch). Batting: Pitch Down alone is a slap hit,
  Pitch Up then Pitch Down a charged hit. Running: any motion.
- **Sideways D-Pad Toggle** switches the d-pad between upright and sideways, like Dolphin's toggle. It
  starts upright, and a small message in the corner shows which way it's set.
- Tick **Nunchuk plugged in** if you want the Nunchuk.
- Xbox, PlayStation and Switch controllers are recognised by name. Any other controller works with its
  raw buttons and sticks.

**Real Wii Remote** uses an actual Wii Remote paired with Windows. Go to Settings, Bluetooth & devices,
Add device, Bluetooth, then press the red sync button under the battery cover (or 1 and 2 together) and
pick Nintendo RVL-CNT-01. The pointer needs a sensor bar.

A Mayflash DolphinBar works too: set it to mode 4, sync the remote to the bar, and the bar is also the
sensor bar. That's the only setup tested so far (buttons, pointer and Nunchuk). If you use a remote some
other way, such as plain Bluetooth, please
[open an issue](https://github.com/Cobalt246/mss-recomp-windows/issues) and let us know how it went,
good or bad.

The device for each player can be any device, the keyboard and mouse, controller 1 to 4, or Wii Remote
1 to 4. The pointer follows the mouse exactly. Rumble goes to the player's controller.

**Controller motion** (Controls tab): with a DualShock 4, DualSense, Switch Pro Controller or Joy-Con, swinging
and tilting the controller moves the Wii Remote, and turning it moves the pointer. Hold it like a remote, its far
edge (a Joy-Con's top end) toward the screen. Two Joy-Cons used together swing with the right one. The bound
Swing / Pitch buttons still work.

Controls are saved in `%APPDATA%\mss-recomp\controls.ini`, which you can also edit by hand.

## Netplay

Play with friends online or on a local network from the **Netplay** tab. One person hosts (they pick a
UDP port and forward it on their router for online play) and the others join with `address:port`. Up to
four players.

- Everyone needs the same version of this project and the USA disc.
- Everyone plays with their own Player 1 settings.
- The host's save is used for the session. Nobody's own save is changed. If the host has **Unlock
  everything** on, everyone gets the unlocked save.
- If someone's PC is slow to start the game, the others wait up to a minute for them.
- Cheats and mods are switched off during netplay, so the games stay in sync.

More detail is in [docs/NETPLAY.md](docs/NETPLAY.md).

## Unlock everything and save pictures

**Unlock everything** (Extras tab) plays on a separate save where all three files have everything
unlocked: every character, star player, stadium and night game. Your own save isn't touched. Any empty
file starts as a copy of the first one.

**Save file picture...** (Game tab) swaps the drawing shown next to one of your save files for any image.
The game only has 16 drawing colours, so the window shows a preview, and you can try **Dither** for
photos. The old picture is kept in `%APPDATA%\mss-recomp\picture-backups`.

## Cheats (Gecko codes)

Paste codes in on the **Cheats** tab with **Add code...** and tick the ones you want. They're stored in
`%APPDATA%\mss-recomp\gecko.ini` in Dolphin's format, so you can also paste a `[Gecko]` section from
Dolphin's game settings into it.

Codes that only change the game's data (most cheats) just work, including button activators, on/off
switches, pointer codes and Gecko registers.

Codes that change the game's instructions, or insert their own (`C2` lines), need an extra step, because
the game was compiled ahead of time and changing instructions in memory doesn't do anything by itself:
- When you add one, the launcher tells you and asks whether to rebuild now or later. You can also press
  **Rebuild with codes** at any time.
- The rebuild compiles your codes into a separate copy of the game. Only the bits that change get
  recompiled, so it doesn't take long.
- Press **Play with codes** to play that copy. **Play** still starts the normal, unmodified game.
- After that, the code turns on and off with its tick box like any other.

`C0`, `C4` and `F2`/`F4` codes can't work in this port.

## CPU levels 5 and 6 (from Slugout)

Tick **CPU Levels 5 & 6 (from Slugout)** on the Extras tab for two more buttons on the CPU level menu
(exhibition and Challenge): **Superstar Level** and **Legend Level**. They play as level 4 plus
Slugout's harder CPU batting, pitching, fielding, running and substitutions. In Challenge, Bowser's
team always plays at level 5. With the box unticked, the game is the stock game. For netplay,
everybody needs the box ticked.

Slugout's level 5 and 6 code is in `tools/slugout` and is built in automatically. It needs numpy and
Pillow for Python (the Windows build installs them).

## Texture packs

You can replace any of the game's textures with your own images, at any resolution. Put PNGs in
`%APPDATA%\mss-recomp\textures` (in any subfolders). They use Dolphin's naming
(`tex1_<width>x<height>_<hash>[_<palette hash>]_<format>.png`), so Dolphin packs and tools work.

To make your own, tick **Dump the game's textures** on the Extras tab and play. Every texture the game
shows is saved once to `textures\dump`. Edit the ones you want and put them in `textures` (not in
`dump`).

## Mods

Mods are DLLs written in C against `runtime/mod_api.h`. A mod can hook any game function by name, read
and write the game's memory, run code every frame, change Player 1's input before the game sees it, and
draw on top of the picture with OpenGL.

The build makes three examples in `build\mods`: `rainbow.dll` (colours cycle through the rainbow),
`autoswing.dll` (pressing 2 does a full swing) and `fpsbar.dll` (a frame-time bar). To use one, copy it
to `%APPDATA%\mss-recomp\mods` (the Game tab has a button for that folder). To make your own, put a `.c`
file in `mods\` and run `build-windows.bat` again.

## Known issues

- Only the USA disc (RMBE01) is supported.
- Real Wii Remotes are only tested through a DolphinBar (see above), and the remote's speaker doesn't
  play sounds.
- The code still builds on Linux, but this fork is only tested on Windows.

## Running without the launcher

`build\mss.exe` with no arguments plays the game in `build\disc`. `mss.exe <main.dol> <disc folder>`
plays another extracted copy. The launcher's options are environment variables:

| Option | What it does |
|---|---|
| `RT_FULLSCREEN=1` | fullscreen at the monitor's own resolution |
| `RT_43=1` | 4:3 instead of 16:9 |
| `RT_SCALE=N` | internal resolution, N times the Wii's 528 lines (default: follows the window) |
| `RT_ASPECT_OFF=1` | stretch the picture instead of fitting it to the window |
| `RT_VOLUME=80` | volume in percent (default 80) |
| `RT_RUMBLE=0` | no controller rumble |
| `RT_MOTION=1` | controller motion (gyro and accelerometer) as the Wii Remote's |
| `RT_UNLOCK_ALL=1` | the Unlock everything save |
| `RT_MODS=a.dll;b.dll` | load mods |
| `RT_TEXDUMP=1`, `RT_TEXPACKS=0` | dump textures / don't load texture packs |
| `RT_HEADLESS=1` | no window (with `RT_FRAMES=dir` to save frames, `RT_WAV=file.wav` to record sound) |

Saves are in `%APPDATA%\mss-recomp\nand` (and `nand-unlocked` for Unlock everything).

## How the build works

`build-windows.bat` runs `tools/build-windows.ps1`. That installs MSYS2 through `winget` if needed (and
`winget` itself, after asking), adds GCC, make, SDL2 and Python, then runs `tools/setup.py`:

1. extracts the disc to `build\disc` with [decomp-toolkit](https://github.com/encounter/decomp-toolkit),
   downloading its pinned, checksum-checked release into `tools\` if needed;
2. checks `main.dol` is the USA release;
3. has dtk work out the function boundaries and jump tables (`build\dtk\symbols.txt`);
4. names the Wii SDK functions the runtime replaces (`tools\rmbe01_names.txt`, then
   `tools\ref_names.txt`);
5. recompiles `main.dol` into `build\gen\*.c` and builds `build\mss.exe`, the launcher and the example
   mods;
6. if any of your Gecko codes change instructions, builds the codes copy as well (`tools/gecko_patches.py`
   lists them, `build\gen-gecko` holds the few files that differ, and `build\mss-gecko.exe` is the
   result).

Running it again skips whatever's already done, so after a code change it only recompiles.

## Source layout

- `build-windows.bat`, `tools/build-windows.ps1`: install the tools and run the build
- `tools/setup.py`: disc image to extracted disc, symbols and generated C
- `tools/ppcrecomp.py`: the PowerPC to C translator
- `tools/gecko_patches.py`: which instructions Gecko codes change, for the codes build
- `tools/unlock_picture.py`: makes the Unlock everything save's built-in pictures
- `tools/launcher/Launcher.cs`: the launcher (Windows Forms)
- `runtime/runtime.c`: memory, DOL loading, boot state, CPU services
- `runtime/threads.c`: the game's threads (fibers on Windows), interrupts
- `runtime/disc.c`, `hle.c`, `ios.c`: disc access, SDK replacements, saves
- `runtime/input.c`, `wpad.c`, `controls.c`: binds, and each player's Wii Remote built from them
- `runtime/wiimote_hid.c`: real Wii Remotes paired with Windows
- `runtime/gecko.c`: the Gecko code handler
- `runtime/unlock.c`: Unlock everything
- `runtime/net.c`: netplay
- `runtime/gpu.c`, `gfx.c`: graphics (GX to OpenGL)
- `runtime/audio.c`: sound
- `runtime/texpack.c`: texture packs and dumps
- `runtime/mod.c`: mod loading and hooks
- `runtime/window.c`, `platform.c`, `glapi.c`: the window, Windows-specific bits, OpenGL loading

## Debugging

Useful switches: `RT_TRACE`, `RT_HLELOG`, `RT_GFXLOG`, `RT_PADLOG`, `RT_FPS`, `RT_DUMP_AFTER=<seconds>`
(thread dump), `RT_DETERMINISTIC` (reproducible runs), `RT_INPUT="from-to:KEYS;..."` (scripted Wii
Remote input, see `runtime/wpad.c`; add `RT_INPUT_FRAMES=1` to time it by frame),
`RT_ACTIONS="from-to:wm_2,...;..."` (scripted binds by frame), `RT_MEMDUMP=<frame>:<file>` (memory
dump), `RT_WINDOW_HIDDEN=1` with `RT_WINSHOT=<frame>:<file>` (a silent hidden window and a screenshot of
it), `RT_NET_LAG`, `RT_NET_JITTER`, `RT_NET_LOSS` (a fake bad connection for netplay testing).

The tracing build (`make EXTRA=-DTRACE`) and other `make` targets are run from an **MSYS2 UCRT64**
terminal, which `build-windows.bat` installed. A few of the original project's tools are Linux-only: the
host profiler (`RT_HOSTPROF`), watchpoints (`RT_WATCH`) and the `kill -USR1` thread dump.
`STATUS.md` is the original project's development log.

## Credits

- [PotatoCannon11/mss-recomp](https://github.com/PotatoCannon11/mss-recomp) by PotatoCannon11: the
  original recompilation of Mario Super Sluggers (for Linux) that this fork is built on.
- [Wii-Patches/Super-Sluggers-Patch](https://github.com/Wii-Patches/Super-Sluggers-Patch) by quatric
  (MIT License): the emulated Wii Remote's motions (swing, shake, pitch up and down) are their
  recordings of a real Wii Remote, played back the way their Classic and GameCube controller
  patch does it.
- Rakki and the Slugout team: the CPU level 5 and 6 code, from Slugout, used with permission
  (`tools/slugout`).
