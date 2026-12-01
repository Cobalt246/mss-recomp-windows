# Online multiplayer

Status: part of the main build. Played between PCs over the internet; sessions of 2-4 players stay in
sync (also tested on one PC with simulated lag, jitter and packet loss).

## How to play

In the launcher's **Netplay** tab:

- **Host:** pick a UDP port (default 7700) and the number of players, press **Host**, and tell the
  others your address and the port. On a local network that's the address the tab shows. Over the
  internet it's your public address, and your router has to forward that UDP port to your PC (or use a
  virtual LAN like Tailscale or ZeroTier and give its address).
- **Join:** enter `address:port` and press **Join**.
- **Gecko codes:** host with **Host with Gecko Codes** (`RT_NET_GECKO=1`). Each joining game sends a
  fingerprint of the codes ticked on its Cheats tab (the same set in any order gives the same
  fingerprint) and whether its copy has every code it needs built in. The host turns away anyone whose
  fingerprint differs ("mismatching Gecko codes") or whose copy needs **Rebuild with codes**, and tells
  them so. Codes then run on every machine at the same retrace, like the game itself. With the plain
  **Host** the codes are off everywhere. The launcher starts the codes build (`mss-gecko.exe`) to host
  with codes and to join, when there is one.

The game starts on every machine once everybody has joined. Player 1 is the host, the others are
players 2-4 in the order they joined; in the game they are remotes 2-4 (e.g. "Press A to participate").
The launcher's **Cancel** stops waiting. The game takes a while to start on some PCs, so a player
waits up to a minute for the host to answer, and once the session is set up, up to a minute for the
others' games to start. During play, 20 seconds without input from someone ends the session.

Without the launcher: `RT_NET_HOST=7700 [RT_NET_PLAYERS=2..4] mss.exe` / `RT_NET_JOIN=host:7700 mss.exe`,
`RT_NET_DELAY=n` fixes the input delay, `RT_NETLOG=1` logs the session.

Requirements, checked before the game starts: the same game (main.dol hash) and the same runtime
(a hash of the source, so separately compiled copies of the same version connect). The host's save data
is sent to everyone and each machine plays from a temporary copy (`%TEMP%\mss-netplay-<n>`), so the
unlocks are the host's and nobody's own save changes. The host's 4:3 / 16:9 setting is used.

## How it works

**Lockstep on inputs.** Every player runs the whole game; only controller inputs travel. Each
retrace (59.94 per second, when the game reads the Wii Remotes), every machine feeds the game the same
inputs for every player, so every machine computes the same game. What travels is the Wii-side state
after the bindings (`WiiFrame`, 20 bytes: buttons, accelerometer, pointer, Nunchuk stick), so players
can have different controls.

**Determinism.** The session runs in deterministic mode: virtual time advanced by the game's own
progress, GPU work and interrupts at fixed points, so the same inputs give the same game. Real-time
pacing (`RT_REALTIME`) holds it to the console's speed: a retrace is never shown sooner than the
console would, and a machine that falls behind (or waits for another player) moves its schedule rather
than rushing. Virtual time per loop iteration and time-base read is set close to a real Wii CPU so busy
scenes keep 60 fps.

**Latency.** A player's input for retrace *t* is sent at their retrace *t − delay*; retrace *t* waits
until every player's input for it has arrived. The host measures the round trip before starting and
picks the smallest delay that covers half of it plus a 4 ms margin:

| Round trip | Input delay |
|---|---|
| under ~25 ms (LAN, same city) | 1 frame (17 ms) |
| ~25-58 ms | 2 frames (33 ms) |
| ~58-92 ms | 3 frames (50 ms) |

That's the whole added latency: inputs are read at the retrace where the game consumes them (no
extra buffering), and there's no frame pacing queue in between. Each packet repeats every frame the
receiver hasn't acknowledged, and a network thread answers at once when another machine says it's
waiting for frames this one has: a lost packet costs a few milliseconds (median 5 ms in a test with
20% of packets dropped, `RT_NET_LOSS=20`), not a frame. A machine that is ahead in phase waits once and then adopts the other's phase, so stalls
don't repeat.

**Topology.** A star: players send to the host, the host forwards everyone's inputs to everyone. Only
the host needs a reachable port. With 3-4 players, inputs between two non-host players take two hops.

**Desync check.** Every 2 seconds each machine hashes an eighth of the game's memory (a different
eighth each time) and the hashes are compared; a mismatch stops the session with a message, rather
than letting the players see different games.

## What could go wrong / next steps

- **Different PCs.** Expected to be deterministic across CPUs (same code, SSE2 doubles, no fused
  multiply-add); the GPU could matter if the game read rendered pixels back into game logic. The
  desync check will show it. Not tested yet.
- **Adaptive delay.** The delay is fixed for the session. Changing it in-game needs all machines to
  switch at the same retrace (doable: announce "from retrace N, delay D").
- **Rollback.** Would hide the delay entirely (local inputs apply immediately; the game is re-run
  when a remote input differs from the prediction). It needs saving and restoring the whole emulated
  state several times a frame: guest memory (fast with dirty-page tracking) but also the guest threads,
  which run as host fibers with their own host stacks, and the runtime's own state (DVD, audio, GPU).
  A big project; lockstep with a 1-2 frame delay comes first.
- **Spectators, reconnecting, chat:** not done.
- **NAT traversal.** Only the host needs a forwarded port; hole punching through a small rendezvous
  server would remove even that.
