# Security and anti-tamper policy (decided 2026-10-26 by the studio head, after the producer's "zero-trust" brief)

Genre and scope (the brief left this blank): a **single-player** realistic truck career simulator for Steam (`GAME_SCOPE.md`, `GAME_DESIGN.md`); no multiplayer, online economy or leaderboard is planned today. The client is the whole game, so the player owns the machine. That decides what protection is worth its cost.

## Adopted (applies to every new system from now)
1. **Server-ready state design.** Game rules (jobs, pay, fuel, money, progress, damage) live in plain-C++ cores with explicit state transitions and validation functions, deterministic and seeded; the UI and the pawn only request actions. A payout is computed from what happened (distance, cargo, damage, time), never read from a stored "money earned" value. If an online part is ever added (leaderboards, convoy, cloud economy), these cores move to a server unchanged and the client becomes untrusted.
2. **Sanity checks in the cores.** Speed vs. distance moved, fire/horn/action rate limits, cargo weight vs. axle load, teleport limits. They also catch real bugs (the vehicle core already survives NaN, zero mass, odd frame times, and has tests for each).
3. **Save-file integrity.** Saves are versioned, validated on load (ranges, enum values, cross-checks such as money against the job ledger) and carry a keyed checksum (HMAC) so a casual edit is detected and handled with a clear, friendly message ("save damaged, restoring the last good copy"), with rolling backups. A tamper is never punished silently: the player is told.
4. **Shipping hygiene (no debug door in a shipped build).** Every test and debug feature is compiled out of Shipping (`#if !UE_BUILD_SHIPPING`) or lives in editor-only modules (the MCP and toolset plugins are already editor-only; the key test, obstacles, start speed and shot hooks already are). **Open finding, to fix before any player build:** in `HtsTruckPawn.cpp` `BeginPlay` the arguments file `Data/Generated/ue_drive_args.json` (vehicle, driveline, script, route, shots, log) is parsed outside the Shipping guard; gate the whole block. Add a pre-ship audit script that greps for debug strings and checks the packaged build has no `ue_drive_args`, no MCP port and no test maps.
5. **Release build settings** (decide at packaging time, tracked in the pre-ship checklist): Shipping configuration, no editor-only plugins, Steam's own protection of the executable (the Steamworks DRM wrapper) if the producer wants it, code signing, no symbols/PDBs in the depot, logging reduced.
6. **If multiplayer or an online economy is ever added:** server-authoritative RPCs with validation, rate limits and replay logs; a protected-value wrapper for currency and progress; Epic Online Services Anti-Cheat (free) for the cheating of other players. Not before.

## Rejected for this game, with the reason
- **Anti-debugger loops, hook detection and silent "graceful crash" on a failed check.** A single-player game cannot win against its own player, and the cost is real: false positives crash honest players (virtual machines, overlays, capture tools, Windows updates), which turns into negative Steam reviews and refunds. A silent crash is also the kind of "fake" the producer's rules forbid ("no visible cheats, never a fake that breaks the mood"). Revisit only for an online mode.
- **Memory XOR obfuscation of every sensitive value.** It slows nobody who has Cheat Engine for more than a minute, costs performance in hot loops (the vehicle physics budget is 0.5 ms a frame) and makes debugging, tests and tuning harder. Allowed later only for currency/progress in an online mode.
- **Deceptive names and split asynchronous "authorization" chains.** They break the team's rules (readable code, test-first, hand-over to other people and other Claude sessions) and hide real bugs. Names stay honest.
- **Commercial anti-tamper packers** (Denuvo-class): a business decision with a licence cost and a performance risk; not needed for a first release, revisit after launch if piracy is measured.

## Pre-ship security checklist (owner: main chat; run before any player build)
- [ ] Gate the drive-args block in `AHtsTruckPawn::BeginPlay` and check every other file that reads `Data/Generated` at runtime.
- [ ] Audit script: no `ue_drive_args`, `HtsDev*`, MCP/toolset plugin, test map or key-test strings in the package.
- [ ] Save system with checksum, versioning, rolling backup and tests (corrupt, truncated, future-version, edited-money files).
- [ ] Shipping config packaged on a clean machine; no PDBs in the depot; log level reduced.
- [ ] Decide on the Steamworks DRM wrapper and code signing.
