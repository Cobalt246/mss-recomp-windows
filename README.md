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
| **Context Sensitive** | this port's controls (below): every action bindable, the Nunchuk scheme with batting and pitching sideways; the game's Controls screen can't change it |
| **Emulated Wii Remote** | bind the Wii Remote's and Nunchuk's buttons, the Nunchuk stick, motions (sideways swing, overhand swing down, shake: held = repeated), the pointer and tilt, as in an emulator; the game's own schemes, picked in its Controls screen as on a Wii. The defaults are laid out for the remote held sideways (d-pad / left stick = its d-pad as you see it, A = 2, X = 1; motions unbound, Nunchuk unplugged); "Flip D-pad in menus" turns that d-pad back upright in menus (outside a match, and the pause menu), which read it upright; the game shows its own Wii button icons |
| **Real Wii Remote** | a Wii Remote (+ Nunchuk) paired with Windows: Settings > Bluetooth & devices > Add device > Bluetooth, press the red sync button (or 1 and 2), pick Nintendo RVL-CNT-01; buttons, motion, pointer (needs a sensor bar), rumble and the player LED as on a Wii (no speaker sounds) |

Each player picks a device: any device (keyboard, mouse and every controller), keyboard and mouse,
controller 1-4 (in the order Windows lists them; the launcher shows their names) or Wii Remote 1-4.
Player 1 starts as Context Sensitive on any device; the others are off until set up. In netplay everybody plays
with their own Player 1 settings.

Every action in the game has its own binding, and any key, mouse button or controller input can be
bound to it: Xbox (XInput) and PlayStation / Switch pads by name, any other (DirectInput) controller by
its raw buttons, sticks, triggers and hats. Several actions can share an input; each one only works in
its part of the game (Swing only while batting, Confirm only in menus, ...).

Set them up in the launcher's **Controls** tab: double-click an action and press the key, mouse button
or controller input; right-click to remove one or reset it. They're saved in
`%APPDATA%\mss-recomp\controls.ini`, which can also be edited by hand (delete it to get the defaults back).

| Part of the game | Actions |
|---|---|
| Menus | Confirm, Back, Up / Down / Left / Right, Pointer up / down / left / right (the mouse always moves the pointer too) |
| General | Pause (+), Minus (−), HOME menu |
| Batting | Swing (tap: slap; hold: wind up, release: swing), Bunt (hold), Star swing, Move left / right, Move to center |
| Pitching | Pitch (tap: throw; hold: wind up / charge, release: throw), Star pitch, Curve left / right, Changeup, Move left / right / to center |
| Fielding | Move up / down / left / right (also picks the base to throw to), Throw, Dash (mash), Jump, Attack, Swap fielder |
| Baserunning | Advance all, Return all, Dash (mash), Choose 1st / 2nd / 3rd / home |
| Items | Aim up / down / left / right, Fire |
| Wii buttons | Wii Remote A, B, 1, 2, Nunchuk C, Z, Shake: for close plays ("press the button shown") and anything else |

The defaults are a starting point (controller: Cross / A = confirm, swing, pitch, throw, advance; Circle /
B = back, return runners; Square / X = dash, bunt; Triangle / Y = star swing / pitch, jump; left stick =
move; right stick = pointer; keyboard: Space, arrows, WASD, Z, ...). The pointer follows the mouse
exactly (the Wii's pointer smoothing is off). Esc quits; Alt+Enter or F11 switches fullscreen on and off.

**Button icons** (Context Sensitive players): the game's Wii Remote button icons (in menus, hints and the control guides) are
redrawn with your own controls: the icon for "A" in a menu shows your Confirm binding, the "2" while
batting shows your Swing binding, and so on. They follow the device you're using: Xbox letters,
PlayStation shapes, Nintendo letters, or keyboard keys and mouse buttons. The launcher's Game tab can fix
one style, or bring back the game's own Wii Remote icons.

How it works: the game itself only understands a Wii Remote, in three styles. The runtime plays it
with the Nunchuk style everywhere (so fielders and runners are yours and Toy Field works) and switches
to the sideways style for batting and pitching (tap / hold swings and pitches), feeding the game only
the inputs of the style in use; for Context Sensitive players the in-game Controls screen has no effect.
`RT_CONTROLS=wii` turns this off and gives the game's own styles, as on a Wii.

## Netplay (experimental)

Play with friends over the internet or a local network from the launcher's **Netplay** tab: one
player hosts (picks a UDP port, forwarded on their router for internet play), the others join with
`address:port`. Inputs are exchanged in lockstep with the smallest delay the connection allows (one
frame, 17 ms, on a LAN). Everyone needs this same version and the USA disc; the host's save is used for
the session without changing anyone's own. Details and status: [docs/NETPLAY.md](docs/NETPLAY.md).

## Settings

The launcher's **Game** tab: fullscreen, 4:3, internal resolution, the button icon style, texture packs, controller rumble, and a log window for troubleshooting
(otherwise the log goes to `%APPDATA%\mss-recomp\mss.log`), plus buttons that open the saves and mods
folders. Without the launcher, `mss.exe` reads the same options as environment variables:

| Option | Effect |
|---|---|
| `RT_FULLSCREEN=1` | whole monitor, at its own resolution and shape |
| `RT_43=1` | 4:3 instead of the default 16:9 widescreen |
| `RT_SCALE=N` | internal resolution N × the console's 528 lines (default: follows the window height) |
| `RT_ASPECT_OFF=1` | stretch the picture instead of adapting the view to the window shape |
| `RT_MODS=a.dll;b.dll` | load mods |
| `RT_CONTROLS=wii` | the game's own Wii Remote control styles instead of the bindings |
| `RT_GLYPHS=xbox` | button icons in one style (`xbox`, `ps`, `nintendo`, `keyboard`), or `off` for the Wii Remote icons |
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
section copied from Dolphin's game settings works too. Codes that change the game's memory work (RAM
writes, button activators, on/off switches); codes that patch the game's instructions (`C2` / `C0`
lines, writes into code) can't work, because the recompiled game doesn't run from those instructions.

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
post-process), read and write game memory, run code every frame, rewrite the Wii Remote state before
the game reads it (`on_input`), and draw overlays with OpenGL just before each frame is shown
(`on_present`). Unhooked functions cost one bit test at entry.

The build also compiles the examples into `build\mods`: `rainbow.dll` (tints lit colours through the
rainbow), `autoswing.dll` (the 2 button does a full swing) and `fpsbar.dll` (a frame-time bar). To use
one, copy it to `%APPDATA%\mss-recomp\mods` (paste that into File Explorer's address bar and create the
`mods` folder if it isn't there), or list it in `RT_MODS`. Your own mods: put a `.c` file in `mods\` and
run `build-windows.bat` again.

## Known limits

- Only the USA disc (RMBE01) is supported: the function names in `tools/rmbe01_names.txt` are addresses
  in that build.
- Real Wii Remotes (control mode 3): no speaker sounds, no Wii MotionPlus.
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
- `runtime/input.c`, `controls.c` – the action bindings (keyboard, mouse, XInput / DirectInput) and their
  translation into the game's Wii Remote / Nunchuk styles, part by part of a match
- `runtime/glyphs.c` – the game's button icons redrawn with the bound inputs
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
input, see `runtime/wpad.c`; `RT_INPUT_FRAMES=1` times it by frame), `RT_ACTIONS="from-to:bat_swing,...;..."`
(scripted actions, by frame), `RT_CTLLOG` (which part of the game the controls think is active),
`RT_SNAP=f1,f2@dir` (memory snapshots for diffing), `RT_STYLE=0/1` (with `RT_CONTROLS=wii`: force the
upright / sideways style). The tracing build (`make EXTRA=-DTRACE`) and other `make` targets are run from
an **MSYS2 UCRT64** terminal (Start menu), which `build-windows.bat` installed.
