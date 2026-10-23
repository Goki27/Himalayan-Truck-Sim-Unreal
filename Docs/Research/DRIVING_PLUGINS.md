# Driving: which systems we studied, what we take, what we build (2026-10-22)

Studio: Cargo Craft Games. Task (producer, 2026-10-22): "take any 2-3 good plugins as reference and build the best one" for driving.
Method: read-only research (engine source on disk, GitHub raw files, official docs, SCS / BeamNG / Saber sources). Nothing was downloaded, installed or run.
Raw notes with every source URL / file path and date: `Docs/Research/driving_raw/` (`chaos_vehicles.md`, `physics_libraries.md`, `games_driving.md`; about 1,000 lines). Facts and opinions are tagged there; this file is the decision.

## 1. The question and the short answer

We already have a driving sim of our own (`HtsVehicleSim`, 2015 lines in `Source/HimalayanTruckSim/Vehicle/`): 3-ray contact patch, spring / damper / bump stop / anti-roll, friction-circle tyre with a low-speed anchor, engine torque curve with turbo lag, 9- and 13-speed automatic, air-brake lag, exhaust brake, real units, stepped on the Chaos physics thread at 1/120 s. It drove 3.1 km of the real map. It does NOT have: a wheel angular velocity (rpm is kinematic), a clutch or engine inertia, a differential (torque is shared by grip), slip-based tyre forces (so no real wheelspin, wheel lock, ABS), surface types, brake heat, air pressure, hill-start hold, input shaping, steering force feedback, a correct centre of gravity (see 5.1).

Decision (justified in section 5): **extend `HtsVehicleSim`, do not replace it and do not adopt a plugin.** Its skeleton (physics-thread callback, real units, data-asset spec, ground traces) is the same skeleton every serious reference uses; what it lacks are specific, well-documented sub-models. We rebuild those sub-models in plain C++ (`Vehicle/Core/`, testable without Unreal) following three references:

| # | Reference | Licence | What we take from it |
|---|---|---|---|
| 1 | **KinetiForge** (UE5 C++, Chaos async callback) | MIT | structure and tyre/driveline numerics: per-wheel angular velocity, slip ratio and angle, relaxation, implicit clutch and limited-slip differential, constraint-style low-speed holding, slope compensation, input shaping (separate apply / release rates), suspension caps |
| 2 | **Jolt Physics vehicles** (C++) | MIT | the compact implicit engine - clutch - differential - wheel solve, the wheel-ground impulse clamp, brake-lock rule, gearbox timers and the slip-gated upshift |
| 3 | **Project Chrono::Vehicle** (TMeasy tyre, KrAZ + trailer) | BSD-3 | truck tyre parameter set (TMeasy, verified), combined slip by direction, Dahl low-speed blend, aligning torque for force feedback, spherical hitch for the trailer |

Feel layer (what the player experiences) comes from games, not from physics libraries: **ETS2 / ATS** (input pipeline, 120 Hz force feedback built from front-axle forces, throttle torque map with spool-up, hill-start assist, air pressure, 3-step engine brake), **SnowRunner** (diff lock / AWD / low range as decisions with a felt cost), **BeamNG** (parameter source only: two-point load sensitivity, Stribeck friction, brake thermals, ABS target slip 0.18). From **Chaos Vehicles** we mine five ideas (sprung-mass solve for N axles, pedal rate limiters, per-wheel physical-material friction, spring-form safety rules, parked-vehicle sleep). Vehicle Physics Pro (documentation only) and PhysX docs are tuning checklists.

## 2. Candidates, with pros, problems, issues, scale, licence

### 2.1 Chaos Wheeled Vehicles (Epic, in the engine, `Plugins/Experimental/ChaosVehiclesPlugin`)
- **What it is.** Skeletal-mesh pawn with a movement component; one solver callback runs all vehicles on the physics thread and applies deferred forces (our `FHtsSimCallback` does the same). Suspension is a solver constraint per wheel (PBD), friction forces act at the contact point.
- **Good:** physics-thread plumbing; position-level spring (`S = k dt^2`, `D = c dt`, no pull, capped push-out); least-variance sprung masses for N springs; input rate limiters (throttle 6 up / 10 down per s, steering 2.5 / 5 with a squared curve); per-wheel `UPhysicalMaterial::Friction`; sleep rule for parked vehicles; network state list.
- **Problems (from the source, UE 5.8):** plugin is flagged Experimental; lateral force is `|slip angle| x stiffness` with a friction multiplier of 2.0 (mu about 1.4); longitudinal slip is declared but never computed; no clutch; differential is a fixed equal split; engine rpm is read from the LAST driven wheel only; `WheelWidth` is never used; roll bar only for 2-wheel axles; no hitch / trailer code at all; needs a skeletal mesh with a bone per wheel; unit fudge factors (`*10000`, `*0.25`) make physical tuning impossible. Forum: "wheel width has no effect", twitch on clients, a 62 t vehicle sliding like an ice skater (single reports).
- **Scale:** one ray per wheel; one comment says batching saves 0.5 ms for 100 vehicles. We measured nothing.
- **Verdict:** mine five ideas, do not adopt. Plugin only the rigid frame and cost we already have.

### 2.2 Chaos Modular Vehicles (`ChaosModularVehicle`, Experimental, plugin v0.1)
- Inertia-based driveline modules (engine, clutch, axle, wheel) and in 5.8 two-way ground interaction; tyre is the same thin model with friction multiplier 3.0, torque split equally ("TODO: is this correct?"), no differential, no trailer. **Verdict:** not a base; reference for an inertia-based driveline only. Mover / ChaosMover: character movement, no vehicle code. Skip.

### 2.3 Fab truck kits
- Could not read Fab pages (HTTP 403): no prices or reviews. None found that verifiably targets 6x4 / 8x4 trucks with a fifth wheel. Closest technically: the open "Modular Movement" repo (claims Pacejka, LSD, diff lock; 11 stars, UE 5.4, licence not seen) and an MIT fork of Chaos with a clutch (UE 5.3). **Verdict:** nothing to buy. Pirated copies of paid packs found earlier in the assets folder were never opened (standing rule).

### 2.4 Randomation Vehicle Physics (RVP, Unity, MIT) and the Unity game's TruckController
- Our Unity base. Weak physical model: wheel "RPM" is kinematic and 5.2x the true rpm (author: won't fix), torque is a lerp weight, force mode `Acceleration` (physically wrong lever arm, the bug our trailer hit), authored for 0.01 s. 24 open issues, last tested on Unity 2019.
- **Take:** surface-type friction table, speed-sensitive steering curve. The drivetrain and brake / air numbers of the Unity `TruckSpec` (brake thermal mass, fade temperatures, air tank, bsfc) are the project's own and come over unchanged.

### 2.5 Vehicle Physics Pro (Edy, Unity, commercial)
- Community is free but limited to 4 wheels per vehicle and 1 vehicle per scene (a 6x4 cannot run in it); source only in Enterprise (EUR 5,900). Documentation is the best written tuning knowledge: block driveline (shaft momentum / inertia / reaction torque), >= 2 substeps per driven axle, damping-ratio bands, differential parameter sets, ABS sets, `tireImpulseRatio` 0.4 for heavy vehicles that jitter at rest.
- **Verdict:** ideas only, never copy. Used as a checklist.

### 2.6 KinetiForge (UE5 C++, MIT, github.com/myoozy/KinetiForge-Vehicle-System)
- Chaos async callbacks, per-wheel angular velocity, 2-D transient slip (relaxation), TMeasy-like tyre with degressive load sensitivity and combined slip, implicit friction clutch with torsional spring-damper, LSD / transfer case with inertia-weighted speed matching, suspension with unsprung mass at sub-steps <= 1/480 s, constraint force instead of a stiction state, slope compensation for parked vehicles, input shaping, 86 automated tests. Works on UE 5.8 per its maintainer (issue #11).
- **Problems:** single maintainer; no trailers; no heavy-truck data; frame-rate dependent bits (auto-clutch bias without dt); the maintainer reports a GC / thread-safety risk from UObject access on the physics path (our `Step_PT` calls world traces and takes `AActor*` ignores there: we fix it, see 6.4).
- **Verdict:** the closest working example of what we are building; reference for structure, not a dependency.

### 2.7 Jolt Physics vehicles (MIT)
- `WheeledVehicleController`: engine, clutch, differentials, wheels with angular velocity; the drivetrain is solved implicitly each step (dense (N+1) x (N+1) system, Gaussian elimination); wheel-ground longitudinal / lateral impulses clamped to friction x suspension impulse; gearbox timers (shift time, clutch release ramp, latency) and a slip-gated upshift.
- **Problems:** car defaults; clamps are a box not a circle; no trailer, no heavy-truck data.
- **Verdict:** best small reference for the numerics we lack.

### 2.8 Chrono::Vehicle (BSD-3)
- Published truck tyre parameter set (TMeasy, `GuessTruck80Par`, verified verbatim), combined slip by direction, Dahl / Coulomb low-speed blend (1-3 m/s), aligning torque for steering feel (pneumatic trail), X-wheel multi-axle driveline with Torsen-like bias, KrAZ-64431 tractor with a 3-axle semi-trailer on a spherical hitch.
- **Problems:** not a game loop; Fiala tyre is not for serious handling per its own docs.
- **Verdict:** numbers and formulas, no code dependency.

### 2.9 PhysX Vehicle SDK docs, Unity WheelCollider
- Stability rule `alpha = sqrt(m/k)/dt > 5` (ours: 13 at 1/120 s, 6.6 at 1/60 s); sticky tyre; tractor-trailer sticky release; autobox latency must exceed shift time. WheelCollider is single-ray with material-independent friction: the model we are leaving.

## 3. What the games teach (feel layer, from `driving_raw/games_driving.md`)
- **ETS2 / ATS:** 1.58 (Feb 2026) moved throttle to a torque map with spool-up and added a hill-start assist for exactly the truck-on-a-slope problem; FFB since 1.42 runs at 120 Hz in its own thread as ONE constant-force signal from front-axle forces (centering full at 0 km/h and again at 90 km/h, internal friction depends on steering speed); air-pressure sim; 3-step engine brake. No brake-temperature work anywhere (players asked in 2013-14).
- **SnowRunner / MudRunner / Roadcraft:** surface-dependent grip and tyre families, diff lock / AWD / low range as choices; the Roadcraft complaint is that locks make it trivial: the cost must be felt (understeer, scrub on hard ground, driveline wind-up, fuel).
- **BeamNG (parameters only):** load-sensitive friction with a no-load and a full-load value, Stribeck friction (exponent 1.75), brake thermals (rotor mass, venting), ABS target slip 0.18 at 100 Hz.
- **Gaps nobody fills (our openings):** brake fade and retarder derating as a hill-descent mechanic; tight hairpins that need road width or a reverse shunt for a rigid truck (our KrAZ-250: minimum turning radius about 7.7 m at the tandem; a 3.6 m road radius is physically impossible in one sweep); traction aids with a felt cost on paved mountain roads; FFB that carries trailer information; tyre load sensitivity that matters for loaded trucks; hill-start / spool-up as a skill with an assist.

## 4. Ranked work list (value for a mountain-road truck sim, cost S/M/L)
1. Correct static axle loads and centre of gravity (S) - found by this study, affects every hill (5.1).
2. Wheel angular velocity + implicit clutch / differential solve + slip-based tyre force: wheelspin, wheel lock, ABS, diff lock with a cost (L).
3. Tyre: TMeasy-style truck set, combined slip, relaxation, Stribeck drop, two-point load sensitivity, low-speed hold with slope compensation (M).
4. Surface table from physical materials: dry / wet asphalt, gravel, mud, snow (S).
5. Brakes: air pressure and lag (tractor + trailer), per-axle thermal model and fade, retarder / exhaust brake derating, ABS (M).
6. Input: pedal ramps, rate-limited steering with speed scaling and no dead zone, wheel-friendly automatic, hill-start hold (S).
7. Steering force feedback from front-axle forces (aligning torque), 120 Hz (M).
8. Gearbox: slip-gated upshift, shift timers, adaptive modes, low range (M).
9. Trailer: fifth wheel (spherical hitch with pitch / roll limits and friction), per-axle brakes, loaded CG (L, after the above).
10. Cost: ms per truck at Low .. Epic (traces: 18 per step now; options: 1-ray + swept sphere, staggered traces for traffic) (S).

## 5. Why extend `HtsVehicleSim` (the written justification)
- It already has the one thing that is expensive to get right and that Chaos Vehicles / KinetiForge / Jolt also have: a solver-thread callback with forces applied once per substep, in real units, from a data asset. Replacing it with Chaos Vehicles would give up: multi-axle trucks (fixed equal split, one-sided RPM, no hitch), the Unity-tested drivetrain (turbo lag, 9 / 13 speed automatic, air lag, exhaust brake), and a spec that follows the Unity data. Adopting KinetiForge would bring a single-maintainer dependency, no trailers and a known thread-safety caveat, for code we can write ourselves from its public structure.
- The audit of our own code found real defects (below), all fixable inside the existing structure. A restart would re-create them.
- The refactor needed for testing (plain-C++ core + thin Unreal glue) is the same structure HtsTraffic's core uses (252 standalone tests, 21 s): fast tests are the precondition for tuning a 14-30 t truck on a 30 % grade without a 10-minute editor loop.

### 5.1 Defects found in our own sim while reading it (to fix first)
1. **Centre of gravity too far forward.** `ComputeStaticLoads` is a lever rule between the steer axle and the mean of the other axles. The KrAZ-250 spec had `CogXEmpty = 0.75 m`, which puts 53 % of the empty weight on the steer axle (the comment says 36 %). The driven tandem therefore carried only 47 % of the weight: traction on the 30 % climb was starved. New data uses the front-axle share (0.36-0.40 for the Yak family, 0.40 for the Markhor, 0.60 for the Monal tractor, which really is front-heavy) and the exact mass-weighted CG for any cargo (`Data/Vehicles/catalogue.json`, `Tests/VehicleCore/tools/VehicleDataMain.cpp`).
2. The spec tooltip and an unused variable give the lateral peak slip as `atan(tan(pi/2C))/B`; the right form is `tan(pi/2C)/B` (the numbers in the code are right: 8.6 degrees). Our lateral stiffness (B = 10, C = 1.6) is about 1.7x the TMeasy truck set and saturates at half its angle: re-fit.
3. Tyre forces are applied at the contact patch, which makes pitch / roll torque of F x (CG height). VPP needs `tireImpulseRatio` 0.4 for heavy vehicles for this reason; PhysX applies above the wheel centre and below the CG. Measure pitch / roll twitch at rest on 30 % in the tests before changing.
4. `Step_PT` takes `AActor*` ignores and calls `UWorld` traces on the physics thread (KinetiForge's maintainer flags exactly this pattern). Store plain actor ids on the game thread; add them with the id overload.
5. Drive torque "shared by grip" is a perfect locked differential everywhere: no turning-cost, no diff choice.

## 6. Build plan (details in `Docs/DRIVING.md`)
1. `Vehicle/Core/*` plain C++ (no Unreal types): maths, tyre, driveline (engine, clutch, gearbox, differentials, implicit solve), brakes (air, thermal, ABS), vehicle step with a ground-query callback. Spec numbers in a plain struct filled from `UHtsVehicleSpec`.
2. `Tests/VehicleCore/` (project root, outside the module's `Source/`): standalone runner (cl.exe, like HtsTraffic), a 6-DOF rigid-body harness with analytic ground (flat, slope, cross slope, bumps, hairpin), and scenario tests with numbers: static loads, standing start on 0 / 15 / 30 %, acceleration, braking distance, ABS, hairpin at the minimum radius, diff lock, brake fade on a 10 % descent, ride over potholes, fuzzed inputs, determinism.
3. `HtsVehicleSim` becomes the Unreal glue (state in, forces out); legacy model kept behind a spec flag until the new one passes every test; A/B numbers kept.
4. Editor: main rebuild, hands-free route tests (`scratch/run_route_test.sh`), screenshots.
5. Benchmarks per phase against ETS2 / SnowRunner in `Docs/BENCHMARKS.md`; internal tools gated with `InternalTools` and listed in `Docs/TESTING_TOOLS.md`.

## 7. What we could not read (so nobody is surprised)
Fab pages (403), Reddit (not fetchable), KinetiForge default structs (only summarised), Jolt issue list, the RVP manual PDF, any VPP source, GDC Vault (maintenance), Beckman / Monster originals (blocked, mirror read). Missing numbers (estimates marked in the raw notes): hill-start hold time (start 1.0-1.5 s), truck AMT shift time, turbo lag, fifth-wheel yaw / roll limits, brake fade onset temperatures (the Unity `TruckSpec` has the project's values: fade starts 350 C, full at 600 C, minimum effectiveness 0.3).
