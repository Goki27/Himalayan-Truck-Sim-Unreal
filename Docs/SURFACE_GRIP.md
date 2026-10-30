# Surface and weather grip (Phase 4, producer directive 29 Oct 2026, Part 7)

What a wheel's grip is, where each number comes from, how sure we are, and which tests hold it. Plain statement of status first.

## Status (classification of every claim)

| Claim | Class |
|---|---|
| Grip core `Vehicle/Core/HtsVehGrip.h` (surface + weather -> `Mu`, `RollMul`), 11-surface table now reachable | Implemented, Automated tests passed |
| Wheel ground callback sets `Mu`, `RollMul`, `Surface` per hit from the physical material and the sampled weather (`HtsVehicleSim.cpp`) | Implemented, Compiled (UE game module in a private copy; the main editor build after aca8caed2 renamed two locals that hid a unity-build name), In-game validated for the weather part |
| Pawn samples the world state 4x/s and pushes it by value (`HtsTruckPawn.cpp`, `HtsGripAt`) | Implemented, Compiled |
| Braking distance dry / wet / puddles / snow / ice, rigid truck (Tahr 6x4), empty and laden, vs sourced bands | Automated tests passed (`Test_Grip.cpp`) |
| A wet road changes the stopping distance in the running game | **In-game validated** (editor Play, 6 runs, table below; not a packaged build; snow and ice not exercised in game) |
| Surface by physical material on the real roads and terrain | **Known limitation**: no `PM_HTS_*` asset exists in `Content` (the `Physics` folder is empty) and no road material carries one, so every wheel is "dry asphalt x weather" today |
| Surface by road class | Not implemented (the road meshes carry no per-hit class; see limitations) |
| Speed dependence of wet grip, hydroplaning, temperature of the rubber, tyre pressure/wear | **Known limitation**, not modelled |

## Data flow

```
game thread (every frame, pawn)                                   physics thread (every Chaos substep, 1/120 s)
HtsGripAt(world state, truck)          --every 0.25 s-->  FHtsDriverInput::Grip (HtsVeh::GripEnv, by value, under the sim lock)
   = HtsEnv::Sample.{Wetness, Puddle,                                      |
     SnowCover01, Ice01}                                                   v
FHtsVehicleSim::RefreshSurfaceMap()  --every 2 s-->  pointer->surface table  --> wheel trace hit.PhysMaterial (pointer compared only)
   (loaded PM_HTS_<Kind> physical materials)                                |
                                                                            v
                                    HtsVeh::ApplyGrip(hit, surface, weather) -> GroundHit.Mu / RollMul / Surface
                                    core (HtsVehVehicle.cpp, HtsVehSlip.cpp): friction = TyreGrip x Mu x load sensitivity; rolling = RollingResistance x RollMul
```

* The physics thread reads no `UObject`: the weather is a trivially copyable struct, the material table is a `TMap<const UPhysicalMaterial*, int32>` built on the game thread and swapped in under a lock; a hit's material pointer is only compared. A stale pointer (material garbage-collected) misses and the hit is dry asphalt.
* Trailers get the tractor's weather (`L.Grip = Input.Grip`), their own wheel traces.
* The material-name mapper is one function (`HtsVeh::SurfaceOfMaterialName`); the audio's surface probe calls it too (it had its own copy).
* API for other systems (the traffic AI braking for the weather): `HtsGripAt(*UHtsWorldStateSubsystem, Location) (Vehicle/HtsGripSample.h)` gives the weather; `HtsVeh::GripOf(Surface::AsphaltDry, GripAt(...)).Mu` is the friction multiplier of a road there (1 dry, 0.65 soaked, 0.55 with standing water, 0.25 snow, 0.10 ice). Absolute friction of a truck tyre = `Spec::TyreGrip` (0.8) x that.

## The model (`GripOf`)

Relative to the tyre's dry-asphalt grip (`Spec::TyreGrip` = 0.8 in the specs).

1. Base = the surface's table value (`HtsVehSurface.h`: asphalt dry 1.00, wet 0.65, concrete 0.95, worn 0.85, gravel 0.65, dirt 0.60, mud 0.35, snow 0.25, ice 0.10, grass 0.50, ford 0.55).
2. Wet film `W` (0..1): paved surfaces x (1 - 0.35 W); standing water `P` on top x (1 - 0.15 P W); unpaved (gravel, dirt, grass) x (1 - 0.25 W). The material "asphalt wet" is soaked already and loses only to standing water. Mud, snow, ice, ford are what they are.
3. Snow cover `S` (white share of the road): friction moves to snow (0.25) by S, never up; rolling resistance toward 3.0 x asphalt.
4. Black ice `I` x (1 - S): friction moves to ice (0.10), rolling toward 1.2 x.
5. Floors and ceilings: Mu in [0.05, 1.0], RollMul in [0.5, 10]. NaN, negative and absent inputs count as 0 (no information, no effect); infinity saturates at 1.
6. Load sensitivity is not repeated here: the tyre model already lowers the peak friction per newton as the wheel load rises (`LoadSensitivityLong` 0.136 along, `LoadSensitivity` 0.043 across, TMeasy truck set) and applies it on top of `Mu` per wheel.

The weather source (`HtsEnv::World::SampleAt`) computes its own `GripScale` for asphalt with the same formula; `Test_Grip.cpp` (`Grip_Snow_And_Ice_Cover_Any_Surface`) keeps the two equal.

## Sources, and how far to trust each number

| Quantity | Value used | Source | Quality / uncertainty |
|---|---|---|---|
| Tyre-road peak / sliding friction by surface | dry asphalt 0.8-0.9 / 0.75; wet asphalt 0.5-0.7 / 0.45-0.6; gravel 0.6 / 0.55; dry earth 0.68 / 0.65; wet earth 0.55 / 0.4-0.5; packed snow 0.2 / 0.15; ice 0.1 / 0.07 | J. Y. Wong, *Theory of Ground Vehicles*, surface table, as quoted in `Docs/Research/TRUCK_PHYSICS_REFERENCE.md` (secondary: https://hpwizard.com/tire-friction-coefficient.html, 2026-10-26; the book itself was not opened) | Secondary copy of a textbook table; each value is a range, +-0.1 on wet and +-0.05 on snow is honest. A truck tyre on concrete averages 0.756 dry, 0.641 wet in the same source |
| Table multipliers (wet 0.65, snow 0.25, ice 0.10, gravel 0.65, mud 0.35) | x 0.8 = 0.52, 0.20, 0.08, 0.52, 0.28 absolute | derived from the row above | Inside every band above; mud has no source row (design value, 0.15-0.40 band) |
| Wet film loss, paved | 35 % (soaked) | same table: 0.5-0.7 against 0.8-0.9 = 22-45 % lower, mid 33 % | design value inside the sourced range |
| Standing water loss | a further 15 % | none direct; hydroplaning trend only | **design value, +-10 %** |
| Wet loss, unpaved | 25 % | wet earth 0.55 against dry 0.68 = 19 % | design value |
| Snow cover blends to the snow friction | S = clamp(depth / 3 cm) | environment model (`HtsEnvState.cpp SnowCover`) | design: how fast a road turns white |
| Rolling resistance multipliers | asphalt 1, gravel 1.8, dirt 3.5, mud 7, snow 3 | Wong tables of rolling coefficients, from memory 2026-10-24 (`HtsVehSurface.h`) | **uncertain, factor of 2** for soft ground; real values depend on tyre, pressure, soil |
| Loaded braking limit | R13 type 0, N3: 0.15 v + v^2/130 (v km/h) = 36.7 m from 60 km/h; 5.0 m/s2 | UN R13 / EU 71/320 (web, in the reference doc) | regulation |
| High-friction test surface | peak friction 0.9, 60 mph, vehicle at GVW | 49 CFR 571.121 via Federal Register 1995-03-10 (https://www.govinfo.gov/content/pkg/FR-1995-03-10/html/95-5412.htm); tractor limit 250 ft | regulation; the text of the current CFR was not re-read |
| Truck tyre load sensitivity | -13.6 % per load doubling along, -4.3 % across | TMeasy truck set, derived from Chrono code (reference doc, B3) | derived, already in the core |
| Empty truck on dry asphalt | 0.6-0.8 g | reference doc ("memory, consistent with the DRIVING.md realism rows") | memory-grade |
| Wet grip of truck tyres below car tyres, falls with speed above ~80 km/h | not modelled | Golden 1976 (TRB TRID 64675, search extract) | known gap, see below |
| Hydroplaning speed | not modelled | Horne and Dreher (NASA TN D-2056, 1963): 10.35 sqrt(p psi) mph, as quoted by a TTI report (https://library.ctr.utexas.edu/hostedPDFs/tti/147-1.pdf); 120 psi gives about 113 mph = 182 km/h; a TTI truck test found a smaller exponent (0.21) so lower for trucks | far above the 75-80 km/h governors of the trucks, so left out on purpose; would matter for a faster vehicle or a deep puddle |
| Speed constant of wet friction (IFI) | not modelled | PIARC International Friction Index, ASTM E1960 (F(S) = F60 exp((60-S)/Sp); formula from memory, the standard text was not retrieved) | known gap |

No claim of perfect accuracy. The model reproduces textbook friction ranges and the legal braking limit; it is not validated against measurements of a real truck on a real wet road.

## Not modelled (known limitations)

* Wet grip falling with speed (PIARC speed constant) and hydroplaning: a real wet stop from 80 km/h is longer than the constant-friction value used here, by an amount that depends on tyre tread and road texture (not data we have).
* Rubber temperature, tyre pressure and wear; winter tyres and chains (a producer decision on chains would be a Mu multiplier on snow/ice).
* Surface by road class: the baked road meshes carry no class per hit. `SurfaceOfRoadClass` exists in the table but nothing at runtime knows the class under a wheel; the road graph would need a spatial index on the game thread.
* Surface from physical material: the glue is done and tested at the unit level, but no `PM_HTS_*` asset is assigned, so mud, gravel, dirt and grass off the road, and the terrain's own surfaces, are all "dry asphalt x weather". Next content step (editor, lock): create `PM_HTS_<Kind>` assets in `Content/HimalayanTruckSim/Physics`, assign them to the road material, the landscape layers and the ford/gravel/track materials. No re-bake of the roads is needed (the physical material comes from the material slot at runtime).
* Snow and mud deformation, sinking, ruts (SnowRunner-style): a large separate system (discovery L-03).
* Wetness is the road-band state by altitude (500 m bands), the same under a tunnel roof unless `bCovered` is passed (the pawn does not know yet).

## Tests

* `Tests/VehicleCore/Test_Grip.cpp` (9 tests, 24k checks), run with `Tests/VehicleCore/run_tests.bat --filter Grip`:
  * mapping: material names (all 11 kinds, unknown/empty/null), dry = table, wet/puddle/snow/ice formulas, same formula as the environment's `GripScale`, monotone in the weather;
  * break tests: NaN, infinities, negatives, 1e300, unknown surface ids, 20,000 random-bit-pattern environments, all stay finite and inside [0.05, 1] and [0.5, 10];
  * braking from 60 km/h with ABS, Tahr empty (9.5 t) and laden (28 t), dry / soaked / standing water / packed snow / black ice, each peak deceleration and stopping distance in a band built from the friction ranges above; order of surfaces; laden dry stop within the R13 limit; laden and empty stop alike on snow and ice (tyre limited);
  * coasting: snow and mud slow a rolling truck.
* Harness: `Terrain::Weather` (Harness.h) calls the same `ApplyGrip` as the game.

Measured (60 km/h, flat, full pedal, ABS), the numbers behind the bands:

| Surface | empty: peak g / stop m | laden: peak g / stop m |
|---|---|---|
| dry asphalt | 0.79 / 20.3 | 0.54 / 30.7 |
| wet (soaked) | 0.52 / 29.0 | 0.51 / 31.6 |
| wet with standing water | 0.44 / 33.6 | 0.44 / 35.4 |
| packed snow | 0.21 / 71.4 | 0.20 / 72.7 |
| black ice | 0.09 / 173 | 0.08 / 180 |

The laden truck is brake-limited on dry (0.55 g brakes) and barely feels the wet; the empty truck is tyre-limited and stops 43 % longer in the wet. This is how a real heavy truck with brakes sized for the gross mass behaves.

## In-game check (run 29 Oct 2026, editor Play, main editor with commit 0399c84ec + aca8caed2)

Setup: Tahr (`heavy_tahr`, slip driveline) on the 614 m straight of SH37 (road graph uid 2205, 0.5 % slope, paved class 1; the truck starts at x -2022.34 y 5319.78 yaw 97.8, 20 m into the straight), 16.7 m/s at the start, throttle off, full service brake from t = 2.0 s, via `Data/Generated/ue_drive_args.json` (`weather_preset`, `script`, `start_speed`, `cargo`). One Play session per case, same seed (12345). Driver: `claude_temp/grip/run_stop_matrix.sh`. The only thing that changes between the runs is the weather preset. The stop distance is measured from the brake onset (speed 15.2-15.6 m/s then: the truck coasts and the road is not perfectly smooth) to speed < 0.3 m/s from the 0.5 s truck log.

| Case (weather at the truck, from the weather log) | grip scale | laden (18.5 t cargo, 28 t) stop m / mean decel | empty (9.5 t) stop m / mean decel |
|---|---|---|---|
| ClearNoon: dry road | 1.00 | 26.7 / 0.47 g | 17.0 / 0.69 g |
| OvercastWet: wet 0.46-0.49, puddle 0.74-0.77 | 0.79 | 29.0 / 0.43 g | not run |
| SnowPass: wet 1.0, 3 C, light rain, no snow or ice at 195 m | 0.65 | 30.5 / 0.41 g | not run |
| StormAfternoon: wet 1.0, puddle 1.0, rain 35 mm/h | 0.55 | 32.7 / 0.38 g | 28.3 / 0.42 g |

Reading it: the weather alone lengthens the stop, in the order of the road state; the laden truck, brake-limited on dry, loses 9-22 %, the empty truck, tyre-limited, 66 % (storm / dry). The harness predicted +15 % laden and +65 % empty for the soaked-with-standing-water case, and its dry laden stop scaled to this entry speed (30.7 m x (15.6 / 16.7)^2 = 26.8 m) agrees with the 26.7 m measured. Evidence: logs `claude_temp/grip/out/stop_<Preset>_<load>.log`, the weather at the start of each run `claude_temp/grip/out/weather_at_start.txt`, console `claude_temp/grip/out_matrix_console.log`.

Limits of this check: Editor Play, not a packaged build; one run per case, no repeats (the physics is deterministic at a fixed step but the Play timing is not); the 0.5 s log resolution gives about +-0.5 m on the distance; the truck started from the same spot each time but the coasting and the road bumps (grade swings of up to 9 % in the log, a road-mesh matter) change the entry speed by 0.4 m/s. The sampled weather is the road-band state at 195 m, so snow and ice were NOT exercised in game (SnowPass is cold rain at that altitude): snow and ice stay Automated-tests-only. The wheels' surface was dry asphalt throughout (no physical-material assets), so the effect shown is the weather part of the grip only.

## Files

`Vehicle/Core/HtsVehGrip.h` (core), `Vehicle/HtsVehicleSim.{h,cpp}` (glue, material table), `Vehicle/HtsTruckPawn.{h,cpp}` (sample + push), `Vehicle/HtsGripSample.h` (`HtsGripAt`), `Vehicle/HtsVehicleAudio.cpp` (uses the shared mapper), `Tests/VehicleCore/Test_Grip.cpp`, `Tests/VehicleCore/Harness.h` (`Terrain::Weather`).
