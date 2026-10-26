# Exhaust smoke (2026-10-26 / 27): what the producer sees, how it is built, how to test it

The producer saw smoke at the truck ("what is that?") and asked whether anyone had studied how much smoke a truck makes in a low and a high gear; he wanted it studied first, made realistic,
and the old Unity smoke "didn't look that real". This is the result. Research and numbers: `Docs/Research/EXHAUST_SMOKE_REFERENCE.md`; decision: `Docs/DECISIONS.md` D-SMK1; the short
version of the audit: **the Unreal project had no exhaust smoke at all** (the white puff beside the truck in `claude_temp/legs/haldwani/s11.png` is level geometry).

## What the player sees (rows of the research table, class 2 = the Yak)

| Situation | What comes out |
|---|---|
| warm idle | nothing visible (the emitter is off: no cost, no cloud) |
| cold start, cold morning | a white-grey cloud for 3-6 s, then a thin white haze that thins out over 10-20 minutes of driving as the engine warms |
| hard launch from rest in 1st gear, full pedal | a thick black puff (turbo lag: the air is late, the pump is not), shade 2-4 for 1-3 s, then a dark grey ribbon behind the truck |
| long climb in a low gear at full pedal | a steady dark-grey to black stream (shade 1-2), blacker at 2000 m, blacker still lugging near the stall speed |
| a shift at full pedal | the smoke stops in the gap and a small grey-black puff comes when the torque resumes |
| cruise in a high gear | nothing, or a trace |
| descent on the exhaust brake / overrun | nothing (clean air); a worn old engine may show a faint blue trace |
| key off, stall | nothing |
| below about -18 C in moist air | white steam as well (a cold exhaust system already at about -8 C) |

The vertical stack of a tractor throws the smoke up and bends it back over the cab; the side pipe of the Yak and the Markhor rolls it back and out along the road behind the rear axle; a puff leaves
as a jet, mixes within a metre or two, is carried by the wind and hangs in the air where the truck has left it. Every vehicle has a **smoke class** (0 clean BS-VI + filter ... 4 neglected smoker)
in `SmokeOfVehicle` (`Vehicle/Core/HtsSmoke.cpp`): the Yak and the Markhor are 2 (BS-III, serviced), the hill bus and the open lorries 3, modern cars and vans 1, petrol cars and the bike have no
exhaust effect.

## How it is built

| Part | File | Tested by |
|---|---|---|
| Smoke core (plain C++): air-fuel ratio from the boost deficit, the fuel injected (limiter quality of the class), altitude, soot opacity in m^-1, cold-engine white, steam (mixing-line calculation), blue oil, start cloud, the engine's temperature, the exhaust stream (flow, exit speed, temperature, buoyancy), the smoke class table, the traffic variant | `Vehicle/Core/HtsSmoke.{h,cpp}` | `Tests/VehicleCore/Test_Smoke.cpp` (every row of the research table, the maths, the break attempts), `Test_SmokeDrive.cpp` (the real Yak core driven through the harness), `Test_SmokeTable.cpp` (every catalogue vehicle has an entry) |
| Component of the player's pawn: fills the core from the sim output, reads the air from the world state, carries the numbers to Niagara | `Vehicle/HtsExhaustSmoke.{h,cpp}` | editor drive |
| Traffic at idle quality: the nearest 6 heavy vehicles within 70 m, fed from their motion | `Vehicle/HtsTrafficSmoke.{h,cpp}` | editor drive |
| The effect: Niagara system `/Game/HimalayanTruckSim/Effects/NS_HTS_ExhaustSmoke` (user parameters `SpawnRate`, `Tau0`, `Tint`, `ExitDir`, `ExitSpeed`, `Buoyancy`, `Wind`, `VehicleVelocity`, `PuffScale`), material `M_HTS_ExhaustSmoke` | built through the editor MCP (NiagaraToolsets); the recipe is in the section below | editor drive |
| The flipbooks: a procedural 3D puff (lobes, fractal erosion, mass-conserving expansion, true self-shadowing from three light directions), 64 frames of 192 px | `Tools/blender/hts_smoke_flipbook.py` (never ships), sheets `Docs/Research/exhaust_smoke_raw/T_HTS_Smoke_puff_a.png` and `_b` | looked at (previews in the same folder) |

Console (never in a shipping build): `hts.smoke.hold <rpm> <pedal> [boost]` holds the engine state that drives the smoke (`hts.smoke.hold 0` lets go), `hts.smoke.ambient <C> <humidity> <m>` forces
the air, `hts.smoke.class <0..4>`, `hts.smoke.warm <0|1>`, `hts.smoke.stats` (the numbers and the cost to the log). Drive arguments (`Data/Generated/ue_drive_args.json`): `"smoke_warm": 85` starts
the engine warm, `"smoke_air": [temperature C, humidity 0..1]` forces the air.

The core takes boost, pedal, rpm, shift and engine-brake from the vehicle; until `VehicleOut` carries the real `TurboBoost` and the injected fuel (a request to the truck-physics session) it runs
the core's own turbo law, so the two cannot drift by more than the pedal's filter.

(The rest of this file is filled in as the build is proved: the effect recipe, the recorded drive, the measured cost, what is still open.)
