# Online multiplayer: design notes

Status: groundwork. Nothing here is implemented yet beyond what the game and runtime already do; this
is the plan and what has been checked.

## Approach: lockstep on inputs

Every player runs the whole game; only controller inputs travel over the network. Each emulated frame,
every machine applies the same inputs for every player, so every machine computes the same game. This is
how Dolphin's netplay works, and it fits a recompilation well: a match's state is ~90 MB of console
memory plus GPU state (too big to send), while one player's input for one frame is ~16 bytes.

Requirement: given the same inputs, the game must run *identically* on every machine.

### Checked: the runtime is deterministic in RT_DETERMINISTIC mode

`RT_DETERMINISTIC=1` already exists (virtual time instead of the wall clock, GPU work on the game thread,
interrupts delivered at fixed points). Two runs of the same scripted session (boot → menus → Practice →
batting with swings, 6000 frames, 120 frames compared) produced **bit-identical frames**, also when both
ran at the same time on one machine. So the recompiled code, the interrupt timing and the renderer's
effect on the game are reproducible given the inputs.

Not yet checked: two different machines (e.g. AMD vs Intel CPU, AMD vs NVIDIA GPU). Expected to hold
for the CPU side (same binary, SSE2 doubles, `-ffp-contract=off`, no x87); the risk is the GPU if the
game reads rendered pixels back into game logic (EFB reads / copies used for gameplay, not just display).
A desync check (below) will show it.

## What has to be built

1. **Players 2-4.** The runtime emulates only Wii Remote 1 (WPAD channel 0; others report "no
   controller"). Give each channel its own emulated remote + Nunchuk, and each player their own bindings
   (`controls.ini` sections per player; launcher: a player selector on the Controls tab). This is also
   **local multiplayer** on one PC with several controllers, and it's the input path netplay feeds.
   Where: `wpad.c` (WPADProbe / WPADRead / connect + extension callbacks per channel), `input.c` (per
   player bindings and device assignment), `controls.c` (part-of-game tracking per player: one player
   bats while another fields).

2. **Real-time deterministic mode.** Deterministic mode currently runs as fast as it can. Pace it to the
   console's 59.94 Hz retrace from the wall clock while keeping virtual time inside the game (sleep
   until the next frame is due). Check the frame rate with GPU work on the game thread at full
   resolution; if it's too slow, keep the GPU thread but make the GPU's interrupts (token / finish)
   land at deterministic points (e.g. the next retrace) instead of when the GPU thread gets there.
   The emulated clock starts at 2000-01-01 in this mode; netplay can start it from a date the host
   picks (saves are dated with it).

3. **The input exchange.** At each retrace (`wpad_tick`, where inputs enter the game) a machine needs
   every player's input for that frame:
   - local inputs are sampled, tagged with frame number N + delay (2-4 frames, i.e. 33-66 ms, hides
     the network round trip), applied locally at that frame and sent to the others;
   - the frame waits until all players' inputs for it have arrived (a stall rather than a desync);
   - UDP, each packet repeats the last few frames' inputs (losses cost nothing extra);
   - per player per frame: buttons (16 bits), Nunchuk stick (2 bytes), shake state, pointer (4 bytes).
   Input sent is the Wii-side state after `controls.c`, so players can use different bindings.

4. **Session setup.** In the launcher: Host (port) / Join (address), player slots, chat-free lobby.
   Before starting, all machines must match: disc (main.dol SHA-1, already checked by the build),
   build (a hash of mss.exe), settings that affect the game (4:3 / 16:9 changes the camera, so it must
   match), and **save data** (unlocked characters / stadiums live in the save): the host sends its save
   files, every machine runs from a temporary copy (`RT_NAND` already points the runtime at another
   save folder), so nobody's own save changes.

5. **Desync detection.** Every second, hash the game's state (MEM1, or the parts the game logic uses)
   and exchange the hash; on mismatch, stop and report the frame (and save both states for debugging —
   `RT_SNAP` already writes them).

6. **Connectivity.** Start with direct connections (host forwards a UDP port, or Tailscale / ZeroTier
   style virtual LANs). Later: a small relay or hole-punching service.

7. **Later: rollback.** Lockstep with a few frames of delay is the simple, robust start. Rollback
   (predict remote inputs, re-simulate on correction) needs fast save / restore of the whole emulated
   state several times per frame; possible later (MEM1 + MEM2 + CPU + GPU state), not for the first
   version.

## Order of work

1 → 2 → a local "two copies on one PC" test of 3 (loopback) → 4 → 5 → test between two PCs → 6.

Useful existing pieces: `RT_DETERMINISTIC` (virtual time), `RT_ACTIONS` / `RT_INPUT` (scripted inputs:
the same mechanism remote inputs will use), `RT_SNAP` (state dumps), `RT_NAND` (separate save folder),
the main.dol hash check in `tools/setup.py`.
