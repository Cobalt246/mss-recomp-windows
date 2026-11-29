# Mario Super Sluggers — native Windows and Linux recompilation

A static recompilation of Mario Super Sluggers (Wii) that runs natively on **Windows** and Linux: the
game's PowerPC code is translated to C and built together with a host runtime that stands in for the
Wii hardware and SDK (memory, threads, disc, saves, Wii Remote, GPU, audio).

This is a fork of [PotatoCannon11/mss-recomp](https://github.com/PotatoCannon11/mss-recomp), which did
the recompilation and the Linux runtime. This fork adds:

- **Windows support** (MinGW-w64 + SDL2 + OpenGL), and
- a **one-step build from your own disc image**: no decompilation project or `symbols.txt` needed.

**Bring your own game.** Nothing from the game is stored in this repository. You need your own
Mario Super Sluggers disc image, **USA release (RMBE01)**, as `.wbfs`, `.iso` or `.rvz`.

## Quick start (Windows)

1. **Install MSYS2** from https://www.msys2.org (or run `winget install MSYS2.MSYS2`).
2. Open **MSYS2 UCRT64** from the Start menu and install the build tools:

       pacman -S --needed git make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-python

3. Get the code and build it from your disc image (Windows paths are written `/c/...` in this shell):

       git clone https://github.com/Cobalt246/mss-recomp-windows.git
       cd mss-recomp-windows
       make GAME="/c/Users/you/Games/Mario Super Sluggers.wbfs" -j8

   The first build takes a few minutes and about 2 GB of disk (mostly the extracted game).

4. **Play:** double-click `build\mss.exe`. The `build` folder is self-contained (`mss.exe`, the SDL DLLs
   and the extracted game in `build\disc`), so you can move it anywhere.

Requirements: Windows 10 (1803) or newer, 64-bit, and a GPU driver with OpenGL 4.4.

## Quick start (Linux)

Install gcc, make, Python 3, SDL2 and the EGL/GL development files from your distribution, then:

    make GAME=path/to/game.wbfs -j8
    ./build/mss

## Controls

| Wii Remote | Keyboard / mouse | Gamepad (Xbox, PlayStation, Switch Pro, ...) |
|---|---|---|
| Pointer | mouse | right stick |
| A / B | left / right click | A / B |
| 1 / 2 | Z / X | X / Y |
| D-pad | arrow keys | d-pad or left stick |
| + / − / HOME | Enter / Backspace / H | Start / Back / Guide |
| Swing (batting), pull up (pitching wind-up) | Space | RT or RB |
| Throw (pitching) | C | LT |
| Quit | Esc | |

Gamepads can be plugged in at any time; moving the mouse takes the pointer back from the stick.
With `RT_NUNCHUK=1` a Nunchuk is attached (the game's Remote + Nunchuk style): WASD / left stick =
stick, Q / LB = Z, E / left-stick click = C.

Real Wii Remotes work on **Linux only** (Bluetooth through the kernel's hid-wiimote driver, picked up
automatically, Nunchuk included; `RT_NO_WIIMOTE=1` ignores them). Pair once: hold 1+2 and run
`bluetoothctl` → `scan on` → `connect <address of "Nintendo RVL-CNT-01">`. There is no sensor bar, so
point with the mouse.

## Settings

Options are environment variables. On Windows, set them before starting the game:

    rem Command Prompt (or put these lines in a .bat file next to mss.exe)
    set RT_FULLSCREEN=1
    mss.exe

    # PowerShell
    $env:RT_FULLSCREEN = "1"; .\mss.exe

| Variable | Effect |
|---|---|
| `RT_FULLSCREEN=1` | whole monitor, at its own resolution and shape |
| `RT_43=1` | 4:3 instead of the default 16:9 widescreen |
| `RT_SCALE=N` | internal resolution N × the console's 528 lines (default: follows the window height) |
| `RT_ASPECT_OFF=1` | stretch the picture instead of adapting the view to the window shape |
| `RT_NUNCHUK=1` | attach a Nunchuk (see Controls) |
| `RT_MODS=a.dll;b.dll` | load mods (Linux: `a.so:b.so`) |
| `RT_HEADLESS=1` | no window (with `RT_FRAMES=dir` to dump frames, `RT_WAV=file.wav` to record audio) |

Any window shape works and the window can be resized live: the picture fills it with nothing stretched
or cropped (wider shows more to the sides, taller shows more above and below; the HUD keeps its
proportions). `RT_ASPECT=21:9` sets the shape for headless runs.

**Saves** are kept in `%APPDATA%\mss-recomp\nand` on Windows and `~/.local/share/mss-recomp/nand` on
Linux.

## How the build works

`make GAME=<image>` runs `tools/setup.py` and then compiles:

1. extracts the disc to `build/disc` with [decomp-toolkit](https://github.com/encounter/decomp-toolkit)
   (uses `dtk` from PATH, or downloads the pinned, checksum-verified release into `tools/`);
2. checks that `main.dol` is the USA release this runtime was written for;
3. has dtk analyse `main.dol` and write `build/dtk/symbols.txt` (function boundaries, jump tables);
4. names the Wii SDK functions the runtime replaces: `tools/rmbe01_names.txt` (found by reading the
   game's code: interrupt handler registrations, call sites, SDK source order), then
   `tools/ref_names.txt`; it warns if any replacement finds no function;
5. recompiles `main.dol` into `build/gen/*.c`.

Running it again skips whatever is already done, and plain `make` rebuilds after code changes.
`build/mss` with no arguments plays `build/disc`; `build/mss <main.dol> <extracted disc root>` plays any
other extracted copy.

## Mods

Native mods are C shared libraries (`.dll` on Windows, `.so` on Linux) using `runtime/mod_api.h`. A mod
can hook any recompiled game function by name (run before it, replace it, or call the original and
post-process), read and write game memory, run code every frame, rewrite the Wii Remote state before
the game reads it (`on_input`), and draw overlays with OpenGL just before each frame is shown
(`on_present`). Unhooked functions cost one bit test at entry.

`make mods` builds the examples into `build/mods`: `rainbow` (tints lit colours through the rainbow),
`autoswing` (the 2 button does a full swing) and `fpsbar` (a frame-time bar). Load them with `RT_MODS`,
or drop them in `%APPDATA%\mss-recomp\mods` (Linux: `~/.local/share/mss-recomp/mods`).

## Known limits

- Only the USA disc (RMBE01) is supported: the function names in `tools/rmbe01_names.txt` are addresses
  in that build.
- Windows has no real Wii Remote support yet; use mouse, keyboard or a gamepad.
- Linux-only debugging tools: the host profiler (`RT_HOSTPROF`), data watchpoints (`RT_WATCH`) and the
  `kill -USR1` thread dump (use `RT_DUMP_AFTER=<seconds>` instead).
- `STATUS.md` is the original project's development log.

## Source layout

- `tools/setup.py` – disc image → extracted disc, symbols and generated C
- `tools/ppcrecomp.py` – Gekko → C translator (all 21k functions, jump tables, paired singles)
- `runtime/runtime.c` – guest memory map, DOL loader, low-memory boot state, CPU services
- `runtime/threads.c` – guest threads as host coroutines (fibers on Windows); interrupts at safe points
- `runtime/disc.c`, `hle.c`, `ios.c` – disc access through the FST; SDK replacements; NAND saves
- `runtime/wpad.c`, `window.c` – Wii Remote from host input; window, input and presentation (SDL2)
- `runtime/gpu.c`, `gfx.c` – GX command stream decoding and the OpenGL renderer
- `runtime/audio.c` – the DSP's AX audio, mixed in software
- `runtime/platform.c`, `glapi.c` – the Linux / Windows differences (files, libraries, GL loading)

## Debugging

`RT_TRACE`, `RT_HLELOG`, `RT_GFXLOG`, `RT_PADLOG`, `RT_FPS`, `RT_DUMP_AFTER=<s>` (thread dump),
`RT_DETERMINISTIC` (virtual time, reproducible runs), `RT_INPUT="from-to:KEYS;..."` (scripted input,
see `runtime/wpad.c`), `make EXTRA=-DTRACE` (tracing build), `tools/hang.sh <s>` (guest stack of a
hang, Linux).
