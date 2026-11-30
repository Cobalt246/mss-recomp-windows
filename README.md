# Mario Super Sluggers — native Windows recompilation

A static recompilation of Mario Super Sluggers (Wii) that runs natively on **Windows**: the game's
PowerPC code is translated to C and built together with a host runtime that stands in for the Wii
hardware and SDK (memory, threads, disc, saves, Wii Remote, GPU, audio).

This is the Windows version of [PotatoCannon11/mss-recomp](https://github.com/PotatoCannon11/mss-recomp),
which did the recompilation and the original runtime. **On Linux, use that project.** This fork adds:

- **Windows support** (MinGW-w64 + SDL2 + OpenGL), and
- a **one-step build from your own disc image**: no decompilation project or `symbols.txt` needed.

**Bring your own game.** Nothing from the game is stored in this repository. You need your own
Mario Super Sluggers disc image, **USA release (RMBE01)**, as `.wbfs`, `.iso` or `.rvz`.

## Installation

Requirements: Windows 10 (version 1803) or newer, 64-bit, a graphics driver with OpenGL 4.4, and about
3 GB of free disk space.

1. **Download the code:** on this page click the green **Code** button → **Download ZIP**, then
   right-click the ZIP → **Extract All**. Put it somewhere permanent, such as your Documents folder.
2. **Build the game:** drag your disc image (`.wbfs` or `.iso`) onto **`build-windows.bat`** in the
   extracted folder. Or double-click `build-windows.bat` and pick the disc image when it asks.

   If Windows shows "Windows protected your PC" (it does for downloaded `.bat` files), click
   **More info** → **Run anyway**. A window opens and does everything:
   - The first time, it installs the compiler it needs (MSYS2, about 1 GB) using Windows' own `winget`.
     If Windows asks for permission, say yes. If `winget` itself is missing (some older or trimmed-down
     Windows installs), the builder offers to install it (Microsoft's "App Installer") or opens its
     Microsoft Store page.
   - It checks that your disc is the USA version, then extracts it and builds the game. This takes a
     few minutes.
   - It says **Done!** when it has finished.
3. **Play:** double-click **`build\Launcher.exe`**, set up your controls and options, and press **Play**.
   For quick access, right-click it → **Show more options** → **Send to** → **Desktop (create shortcut)**.

The `build` folder holds everything the game needs (`mss.exe`, `Launcher.exe`, the SDL DLLs and the game
files in `build\disc`), so you can also move or copy it anywhere on its own.

**Updating:** download the new ZIP, extract it, and drag your disc image onto `build-windows.bat` in the
new folder. Your saves and controls are kept separately (in `%APPDATA%\mss-recomp`), so they carry over.

## Controls

Up to four players, each with their own **control mode**, device and bindings (launcher: Controls tab,
pick the player at the top):

| Mode | What it is |
|---|---|
| **Emulated Wii Remote** | bind the Wii Remote's and Nunchuk's buttons, the Nunchuk stick, motions (sideways swing, overhand swing down, shake: held = repeated), the pointer and tilt, as in an emulator; the game's own schemes, picked in its Controls screen as on a Wii. "Sideways D-Pad Toggle" switches the d-pad between upright and the remote held sideways, like Dolphin's Toggle Sideways (it starts upright). Nothing is bound to start with (the launcher warns if you press Play without any binds); the game shows its own Wii button icons |
| **Real Wii Remote** | a Wii Remote (+ Nunchuk) paired with Windows: Settings > Bluetooth & devices > Add device > Bluetooth, press the red sync button (or 1 and 2), pick Nintendo RVL-CNT-01; buttons, motion, pointer (needs a sensor bar), rumble and the player LED as on a Wii (no speaker sounds) |

Each player picks a device: any device (keyboard, mouse and every controller), keyboard and mouse,
controller 1-4 (in the order Windows lists them; the launcher shows their names) or Wii Remote 1-4.
Player 1 starts as an Emulated Wii Remote on any device; the others are off until set up. In netplay everybody plays
with their own Player 1 settings.

Any key, mouse button or controller input can be bound to a Wii Remote or Nunchuk input: Xbox (XInput)
and PlayStation / Switch pads by name, any other (DirectInput) controller by its raw buttons, sticks,
triggers and hats. Set them up in the launcher's **Controls** tab: double-click an action and press the
key, mouse button or controller input; right-click to remove one. They're saved in
`%APPDATA%\mss-recomp\controls.ini`, which can also be edited by hand.

Nothing is bound until you bind it. The game shows its own Wii button icons. The pointer follows the mouse exactly (the Wii's pointer smoothing is
off). Esc quits; Alt+Enter or F11 switches fullscreen on and off.

## Netplay

Play with friends over the internet or a local network from the launcher's **Netplay** tab: one
player hosts (picks a UDP port, forwarded on their router for internet play), the others join with
`address:port`. Inputs are exchanged in lockstep with the smallest delay the connection allows (one
frame, 17 ms, on a LAN). Everyone needs this same version and the USA disc; the host's save is used for
the session without changing anyone's own. Details and status: [docs/NETPLAY.md](docs/NETPLAY.md).

## Settings

The launcher's **Game** tab: fullscreen, 4:3, internal resolution, texture packs, controller rumble, and a log window for troubleshooting
(otherwise the log goes to `%APPDATA%\mss-recomp\mss.log`), plus buttons that open the saves and mods
folders. **Save file picture...** replaces the drawing shown next to one of your save files on the file
select screen with any image, in the game's 16 drawing colours; the old one is kept in `picture-backups`.
("Unlock everything" plays on its own save with all three files at 100%: an empty file starts as a copy of
the first one. Their pictures are built in: `python tools/unlock_picture.py file1.png file2.png file3.png`
makes `runtime/unlock_picture.h`, then rebuild.) Without the launcher, `mss.exe` reads the same options as environment variables:

| Option | Effect |
|---|---|
| `RT_FULLSCREEN=1` | whole monitor, at its own resolution and shape |
| `RT_43=1` | 4:3 instead of the default 16:9 widescreen |
| `RT_SCALE=N` | internal resolution N × the console's 528 lines (default: follows the window height) |
| `RT_ASPECT_OFF=1` | stretch the picture instead of adapting the view to the window shape |
| `RT_MODS=a.dll;b.dll` | load mods |
| `RT_VOLUME=80` | sound volume in percent (default 80) |
| `RT_RUMBLE=0` | no controller rumble (the game's Wii Remote rumble goes to every connected controller) |
| `RT_TEXDUMP=1`, `RT_TEXPACKS=0` | dump the game's textures as PNGs / don't load texture packs (see Texture packs) |
| `RT_HEADLESS=1` | no window (with `RT_FRAMES=dir` to dump frames, `RT_WAV=file.wav` to record audio) |

Any window shape works and the window can be resized live: the picture fills it with nothing stretched
or cropped (wider shows more to the sides, taller shows more above and below; the HUD keeps its
proportions). `RT_ASPECT=21:9` sets the shape for headless runs.

**Saves** are kept in `%APPDATA%\mss-recomp\nand`.

## How the build works

`build-windows.bat` (`tools/build-windows.ps1`) installs MSYS2 with `winget` if it's missing (and winget itself, after asking, if that's missing), adds the
MSYS2 packages for GCC, make, SDL2 and Python, then runs the one-step build in `tools/setup.py`:

1. extracts the disc to `build\disc` with [decomp-toolkit](https://github.com/encounter/decomp-toolkit)
   (downloads its pinned, checksum-verified release into `tools\` if needed);
2. checks that `main.dol` is the USA release this runtime was written for;
3. has dtk analyse `main.dol` and write `build\dtk\symbols.txt` (function boundaries, jump tables);
4. names the Wii SDK functions the runtime replaces: `tools\rmbe01_names.txt` (found by reading the
   game's code: interrupt handler registrations, call sites, SDK source order), then
   `tools\ref_names.txt`; it warns if any replacement finds no function;
5. recompiles `main.dol` into `build\gen\*.c`, compiles it with the runtime into `build\mss.exe`, and
   builds the example mods.

Running `build-windows.bat` again skips whatever is already done, so after changing the code it just
recompiles. `build\mss.exe` with no arguments plays `build\disc`; `mss.exe <main.dol> <extracted disc
folder>` plays any other extracted copy.

## Cheats (Gecko codes)

The launcher's **Cheats** tab takes Gecko codes, the same as for Dolphin or a Wii: **Add code**, paste
it, tick it. They're kept in `%APPDATA%\mss-recomp\gecko.ini` in Dolphin's format, so a `[Gecko]`
section copied from Dolphin's game settings works too. Every Gecko code type that works on data runs:
writes, conditionals and button activators, on/off switches, base address and pointer codes, repeats,
gotos and subroutines, Gecko registers and memory copies.

Codes that change the game's **instructions** (writes into its code, like `042C9210 2C1800FF`) and
insert codes (`C2` lines: their own instructions, run in place of one of the game's) need one rebuild
after you add them, and run in a separate copy of the game, `build\mss-gecko.exe`: **Play with codes** on
the Cheats tab starts it, while **Play** keeps starting your normal game, which the build leaves as it is.
The game is recompiled ahead of time, so new instructions in memory don't change what runs by themselves:
the build reads every code in `gecko.ini` (`tools/gecko_patches.py`) and compiles the codes build with
each instruction they write in both versions, and their own instructions translated; the game then runs
whichever is in memory, as a Wii would. Only the few files that differ from the normal game are compiled
again. The launcher tells you when a code needs the rebuild and offers it; after that the code switches
on and off like any other. Codes that run their own PowerPC code some other way (`C0` / `C4` / `F2` /
`F4` lines) can't work.

## Texture packs

Any of the game's textures can be replaced with your own pictures (higher resolution ones too). Put
the PNGs in `%APPDATA%\mss-recomp\textures` (the launcher's Game tab has an **Open textures folder**
button), in any subfolders. They're named the way Dolphin names custom textures
(`tex1_<width>x<height>_<hash>[_<palette hash>]_<format>.png`), so packs and tools made for Dolphin work
the same way.

To make one: tick **Dump the game's textures** in the launcher (or `RT_TEXDUMP=1`) and play; every
texture the game shows is saved once to `textures\dump`. Edit the ones you want, at any size, and put
them in `textures` (outside `dump`). `RT_TEXPACKS=0` turns packs off.

## Mods

Native mods are C DLLs using `runtime/mod_api.h`. A mod
can hook any recompiled game function by name (run before it, replace it, or call the original and
post-process), read and write game memory, run code every frame, read or rewrite player 1's Wii Remote
(as built from their binds) before the game reads it (`on_input`; not with a real Wii Remote), and draw overlays with OpenGL just before each frame is shown
(`on_present`). Unhooked functions cost one bit test at entry.

The build also compiles the examples into `build\mods`: `rainbow.dll` (tints lit colours through the
rainbow), `autoswing.dll` (the 2 button does a full swing) and `fpsbar.dll` (a frame-time bar). To use
one, copy it to `%APPDATA%\mss-recomp\mods` (paste that into File Explorer's address bar and create the
`mods` folder if it isn't there), or list it in `RT_MODS`. Your own mods: put a `.c` file in `mods\` and
run `build-windows.bat` again.

## Known limits

- Only the USA disc (RMBE01) is supported: the function names in `tools/rmbe01_names.txt` are addresses
  in that build.
- Real Wii Remotes: no speaker sounds, no Wii MotionPlus.
- A few of the original project's debugging tools are Linux-only: the host profiler (`RT_HOSTPROF`),
  data watchpoints (`RT_WATCH`) and the `kill -USR1` thread dump (use `RT_DUMP_AFTER=<seconds>`).
- The code still builds on Linux, but this fork is tested and documented for Windows only.
- `STATUS.md` is the original project's development log.

## Source layout

- `build-windows.bat`, `tools/build-windows.ps1` – installs the toolchain and runs the build (game + launcher)
- `tools/setup.py` – disc image → extracted disc, symbols and generated C
- `tools/ppcrecomp.py` – Gekko → C translator (all 21k functions, jump tables, paired singles)
- `runtime/runtime.c` – guest memory map, DOL loader, low-memory boot state, CPU services
- `runtime/threads.c` – guest threads as host coroutines (fibers on Windows); interrupts at safe points
- `runtime/disc.c`, `hle.c`, `ios.c` – disc access through the FST; SDK replacements; NAND saves
- `runtime/wiimote_hid.c` – real Wii Remotes paired with Windows (HID reports: buttons, accelerometer, IR, Nunchuk, rumble, LEDs)
- `runtime/input.c`, `wpad.c`, `controls.c` – the bindings (keyboard, mouse, XInput / DirectInput) and each
  player's emulated Wii Remote / Nunchuk built from them
- `runtime/gecko.c` – Gecko codes (cheats), run at every retrace
- `runtime/texpack.c` – texture packs and dumps (Dolphin-style names, PNG through Windows' GDI+)
- `runtime/net.c` – netplay: session setup and the lockstep input exchange
- `runtime/wpad.c`, `window.c` – the emulated Wii Remote and Nunchuk; window and presentation (SDL2)
- `tools/launcher/Launcher.cs` – the launcher (controls and options, Windows Forms)
- `runtime/gpu.c`, `gfx.c` – GX command stream decoding and the OpenGL renderer
- `runtime/audio.c` – the DSP's AX audio, mixed in software
- `runtime/platform.c`, `glapi.c` – the Windows-specific pieces (files, libraries, GL loading)

## Debugging

`RT_TRACE`, `RT_HLELOG`, `RT_GFXLOG`, `RT_PADLOG`, `RT_FPS`, `RT_DUMP_AFTER=<s>` (thread dump),
`RT_DETERMINISTIC` (virtual time, reproducible runs), `RT_INPUT="from-to:KEYS;..."` (scripted Wii Remote
input, see `runtime/wpad.c`; `RT_INPUT_FRAMES=1` times it by frame), `RT_ACTIONS="from-to:wm_2,...;..."`
(scripted actions, by frame), `RT_SNAP=f1,f2@dir` (memory snapshots for diffing), `RT_STYLE=0/1` (force
the upright / sideways style). The tracing build (`make EXTRA=-DTRACE`) and other `make` targets are run from
an **MSYS2 UCRT64** terminal (Start menu), which `build-windows.bat` installed.
