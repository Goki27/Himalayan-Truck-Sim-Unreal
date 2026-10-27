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

## The effect recipe (Niagara system and material, rebuilt through the editor MCP if the asset is lost)

`/Game/HimalayanTruckSim/Effects/NS_HTS_ExhaustSmoke` (CPU, one sprite emitter "Fountain", world space), made with the NiagaraToolsets of the editor's MCP (`claude_temp/scripts/nc.sh`, `ssd.sh`, `addm.sh`: JSON calls, no code ships):
- user parameters (all named `User.<name>`, the component sets them every frame): `SpawnRate` (float, puffs/s), `Tau0` (float, optical depth through the pipe: k x d), `Tint` (colour), `ExitDir` (Vector3f, world), `ExitSpeed` (cm/s), `Buoyancy` (cm/s2), `Wind` (Vector3f, cm/s), `VehicleVelocity` (Vector3f, cm/s), `PuffScale` (float).
- emitter update: Emitter State (infinite), Spawn Rate = `User.SpawnRate`.
- particle spawn: Initialize Particle (lifetime 2.9-3.5 s, colour = `User.Tint`, uniform size 100 cm), Shape Location (sphere 2 cm), Add Velocity in a 6 degree cone about `User.ExitDir` at `0.85 x User.ExitSpeed`, a second Add Velocity (linear) of `User.VehicleVelocity` (the puff leaves with the truck's speed).
- particle update: Particle State, Gravity Force with `(0, 0, User.Buoyancy x exp(-age / 0.4))` (hot gas rises, the lift dies out as it mixes: 0.4 s), Wind Force (`User.Wind`), Curl Noise Force (60, 0.02: the swirl), Drag with `1.1 + 18 exp(-age / 0.15)` per second (a jet loses its speed within a couple of metres, then the puff hangs in the air; set through the Drag input as an HLSL expression), Solve Forces and Velocity, then one Set Parameters module: `Particles.SpriteSize = 2.4 R(s) x PuffScale` (the flipbook's tile width, R(s) = 0.16 + 0.89 (1 - (1 - s)^2.2) m, s the normalised age) and `Particles.DynamicMaterialParameter.x = Tau0 x 0.9 (0.16 / R)^2 x mass(s) x edge(s)` (the optical depth of the densest pixel of the frame: the smoke is conserved while the cloud expands; mass(s) = 1 - 0.55 smoothstep(0.45, 1, s); edge fades in over 3 % and out over the last 15 %).
- sprite renderer: material `M_HTS_ExhaustSmoke`, sub-image 8 x 8 blended, sorted by view depth, no shadows, culled beyond 150 m.
- material `M_HTS_ExhaustSmoke` (translucent, lit with the volumetric non-directional lighting, two sided, used with Niagara sprites): `Opacity = 1 - exp(-A^2 x Tau)` with A the sheet's alpha channel (every frame is stored at its own full strength, decoded by A^2) and Tau = the dynamic parameter x 6; colour = the particle colour x the baked lighting: the sheet's R, G, B are the smoke lit from the left, the right and above (true self-shadowing from the Blender script), mixed by the sun's direction in view space (`SkyAtmosphereLightDirection`, sign set by the parameter `SunSign`), and blended towards 1 (flat) as the smoke gets thin.
- **Calibration (decided with the offline preview `Tools/blender/hts_smoke_preview.py`, which composites the flipbook along the smoke core's output with the same particle model)**: the literal optical depth of one puff (k x pipe diameter, falling as (R0/R)^2) is what a physicist would compute for a single puff seen from the side, and it is far too faint to read as smoke (a Ringelmann-3 launch was a few grey streaks); real plumes are seen along their length, where the soot of tens of puffs adds up, and a puff here stands for the gas of 1/45 s of the exhaust, which fills a sphere of 25 cm, not the 10 cm of the pipe. (first offline estimate; see "Calibration as built" below: the editor needed 96) The material therefore multiplies Tau by **6** (visibility gain, one number, the first thing to change if the producer finds the smoke too thick or too thin) and the component scales the puff by 1.4. With them the hard launch reads as a dense black trail that rises and thins over 3 s, the full-pedal climb as a thin dark-grey stream behind the truck, a cruise as nothing.

- **Calibration as built (2026-10-27, after the first drives in the editor):** the first drives showed no smoke at all; the causes were in the Niagara asset, not in the core (the core's numbers and the 0.04-0.06 ms cost were right): (1) the module that sets the sprite size and the dynamic material parameter had stored no expressions (size 0, so nothing was drawn), (2) its optical-depth expression used `smoothstep`, which the CPU vector VM does not have (the system failed to compile and made no particles: now written as `t*t*(3-2t)` of a saturated t), (3) the drag module held the stock constant 1.25 instead of `1.1 + 18 exp(-age / 0.15)`, so the speeds are now handed over unscaled (`HtsSmokeFx::VelocityScale = 1`, the offline 7 % workaround is gone), (4) the material's opacity took the sheet's alpha channel alone: it now takes `1 - exp(-A^2 x tau x 96)`, the **96 is a Constant in `M_HTS_ExhaustSmoke`** (visibility gain: the line of sight crosses many puffs; the first thing to change if the producer finds the smoke too thick or too thin; `HtsSmokeFx::TauGain` stays 1), (5) the buoyancy dies out in 0.4 s instead of 1.2 s (a hot jet's lift is gone within about a metre once it mixes). Soot tint is neutral dark `(0.066, 0.066, 0.07)` (the brown cast of the first frames came from the old `(0.075, 0.068, 0.062)`).
- **Proof drives (main editor, `Data/Generated/ue_drive_args.json`, shots in `claude_temp/out/smoke_drive/shots_dbg_*`):** hard launch / climb with the full pedal at the roadside camera (drive argument `smoke_mirror` puts the pipe on the camera side, debug only): a dark grey-brown plume leaves the pipe and rises behind the cab; the cold start at 4 C / 80 % humidity (`smoke_air`): a white-grey plume; the route climb in the chase view: a dark ribbon behind the right side of the truck at full pedal, nothing at cruise. Core cost 0.04-0.06 ms a frame (`hts.smoke.stats`); the Niagara cost (about 30-90 live puffs) is not measured separately yet. `hts.smoke.fx` in the log line of `hts.smoke.stats` shows the live particle count, the emitter state and the component position, the first thing to read when a drive shows no smoke.

## Not done / still open (honest)
- The real engine boost and the injected fuel are not in `VehicleOut` (the smoke core runs the same law on the pedal): until the truck-physics session adds them, a traction-control cut or a stability cut of the fuel is seen by the smoke only through `TractionControl`.
- The traffic's vertical stacks of the lorries (the catalogue has no stack position for the Indian lorries): all traffic uses the low tail pipe.
- The plume near the pipe (a metre from the camera) still reads as soft discs rather than a torn cloud: a second, finer flipbook for the first second of a puff is not made.
- The lit look uses the volumetric translucency lighting of the engine and the baked self-shadowing of the sheet: a close look from inside the plume, shadows of the smoke on the road and the smoke lit by the headlights at night are not done.
- Two flipbooks exist (`puff_a`, `puff_b`, different seeds); the effect uses `puff_a` only; a second sheet for the white haze of a cold engine (softer, longer-lived) is not made.
