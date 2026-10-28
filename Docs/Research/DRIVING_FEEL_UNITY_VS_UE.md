# Driving feel: Unity vs Unreal (2026-10-27)

The producer, after driving the UE build: "to be honest I am not enjoying the driving at all; Unity driving was far better than this". The head's order:
- compare the numbers;
- give the player a modern first truck (D-TRUCK1);
- tune the response.

Sources:
- **Unity:** the frozen project D:\HimalayanTruckSim (TruckController.cs, Data/Specs/heavy_kraz250.asset, KeyboardTruckInput.cs, TruckCameraRig.cs, the Truck_Rigid_Kraz250 prefab, Docs/BENCHMARKS.md), read 2026-10-27.
- **UE:** the vehicle core and its offline drives (Tests/VehicleCore: Test_FirstTruck, Test_Validation, HtsVehFeel.h).

**What follows from the comparison:**
- Unity's starter truck was the same KrAZ-class lorry at 240 hp. What made it pleasant was a **9-speed box with close steps** and a **50° steering lock**.
- The UE KrAZ re-spec gave it the real 5-speed with a range box: steps of up to 1.8x and long rpm drops after each shift. It also got the real 30.7° lock.
- The steering dynamics were already the same in both: 1.1 s to full lock on the keys, about 0.7 s back, a 0.2 s lag.
- The new first truck (Tahr) has close 9-speed steps and a 44° lock.

| Item | Unity starter (KrAZ, tuned) | UE Army lorry (heavy_yak, the real KrAZ-250) | UE first truck (heavy_tahr, NEW) |
|---|---|---|---|
| Mass empty / laden | 10.85 / 24.85 t | 11.2 / 24.0 t | 9.5 / 28.0 t |
| Engine | 240 hp NA, 883 Nm at 1300-1940 | 176 kW (240 PS) NA, 883 Nm at 1250 | 236 kW turbo-diesel six, 1250 Nm at 1200-1600 |
| Engine response | pedal 0/1, no lag; 1.4 s free rev | pedal 0/1, no lag; inertia 3.8 kg m² | pedal 0/1; turbo 0.35 s; inertia 2.1 kg m² |
| Gearbox | 9: 12.65-1.00, final drive 4.3 | 5 x 2 range: 5.26-0.66 x 1.23, final drive 8.21 | 9: 9.48-0.75, final drive 5.375 |
| Shift (torque gap) | 1.1 s | auto 0.5 s, manual 0.9 s | auto 0.35 s, manual 0.9 s |
| 0-60 km/h empty / laden | not recorded (the 28 t sister truck: laden 48 s) | 20.3 s / 47.4 s | **12.4 s / 31.5 s** |
| 0-30 km/h empty / laden | not recorded | not recorded | 4.8 s / 8.8 s |
| Top speed | governed 80 | 75 (the catalogue's) | 80.5 (governed 80) |
| Climb, laden | 8 %: 14 km/h | 12 %: 8.4 km/h in 1st | **20 %: 12.1 km/h in 2nd** |
| Steepest laden start | not recorded | 43 % (24 t) | 25 % pulls away to 8.9 km/h (maker: 60 %) |
| Steering lock (inner) | 50° | 30.7° | 44° |
| Keys: to full lock / back (walking pace) | 1.1 s / 0.7 s | 1.1 s / 0.7 s (0.9 and 1.45 per s) | **1.15 s / 0.6 s** (D-STEER2: ETS-like, 33 % in 0.25 s) |
| Lag of the road wheels | 0.2 s | 0.2 s | same |
| Steering wheel rate, low speed | about 410° per s (450° lock to lock) | 405° per s (ratio 12.5) | the key sets the road wheels (D-STEER2); the cab picture 240° per s at most |
| Road wheel at 40 / 80 km/h (keys) | about 15° / 5° | about 10° / 2.5° (0.4 g limit) | 5.9° / 1.8° (AASHTO comfort side friction, 0.23 g at 40 km/h; at 80 km/h the floor of 4 % of the lock, 0.3 g) |
| Brakes | 0.45 g, air 0.45 s, no ABS | 0.52 g, 0.45 s, no ABS | 0.55 g, 0.45 s, ABS |
| Clutch | automated (slips below the engage rpm), no pedal, no stall | automated in Automatic and Manual | **Pure real: the driver's pedal** (D-CLUTCH1): 430 mm, 1690 Nm, bite at 40 % above the floor; stalls under 450 rpm |
| Gear change | 1.1 s torque gap, automatic | auto 0.5 s, Manual 0.5 s (was 0.9) | auto and Manual 0.35 s, rev-matched; Pure real: the clutch down, the synchroniser 0.4 s, the throttle is the driver's; without the clutch a grind |
| Start, laden, 12 %, first | not recorded | not measured | half clutch 2.5 s at half throttle: no stall, 120 kJ into the clutch; keyboard: throttle 0.7 then release moves off, no throttle stalls |
| Lateral grip | the whole truck to 0.8 g | tyre model, peak 0.8 | same |
| Chase camera | 12.6 m back, 4.6 m up, pitch 11°, FOV 58, +2.5 m at 80 km/h, no shake | 16.0 m back, 2.97 m up | same |

**Open:**
- **Camera:** UE sits 3.4 m further back and 1.6 m lower than Unity's, with no speed change. That costs speed sensation. This is the HUD/camera session's code; the proposal is about 12.5 m back, 4.5 m up, pitch 11°, +2.5 m at 80 km/h.
- **Steering at speed:** the keyboard's 0.4 g bend limit gives 10° at 40 km/h; Unity gave about 15° (0.6 g). The limit stops a laden truck tipping over (`Robust_Player_Slams_The_Steering_At_Speed`). A higher limit when the truck is empty is the option.
- **Career and story data** still name heavy_yak as the company truck (Jobs/trucks.json, HtsEconomySubsystem, Story/missions.json). Those are the UI and story sessions' files.

## Smoothness and cameras (2026-10-28 evening, D-SMOOTH1)

The producer: "in Unity the driving was so smooth: the interior/cockpit driving view, everything, no issues". This section compares the motion pipeline, the input ramps and the cameras.

Units:
- Unity's camera FOV is vertical; ours is horizontal. At 16:9, 68° vertical is 100° horizontal and 58° vertical is 89°.
- A Cinemachine damping is the time to 99 %, so the time constant τ = damping / 4.6.

| Item | Unity | UE | Verdict |
|---|---|---|---|
| Physics step | fixed 100 Hz with rigidbody interpolation (the shown pose lags up to a step); catches up to 0.1 s a frame | Chaos substeps of at most 1/120 s, at most 6 per frame, ending exactly on the frame; real time down to 20 fps (with substepping UE caps a frame at 6 × 1/120 s, not MaxPhysicsDeltaTime) | keep: nothing to interpolate |
| Camera update | Cinemachine in LateUpdate | `CalcCamera` after physics; the cockpit camera is a child of the body; the spring arm ticks after physics | keep |
| Cab sway / head input | acceleration measured every physics step, low-passed at 8 per second | was the raw acceleration of the last substep, read once a frame (aliased chatter), and v / dt after a teleport | **fixed**: `AccelLocalSmooth` (D-SMOOTH1) |
| Key steering | linear, 1.1 s to the lock, 0.7 s back; RVP road-wheel lag τ 0.195 s | ETS ease-out, 1.15 s (35 % of the lock in 0.15 s), 0.4 s back; lag τ 0.125 s | keep (D-STEER2) |
| Key steering lock, km/h 20 / 40 / 60 / 80 | 27.5° / 14.9° / 8.3° / 5.0° (50° × RVP curve × keyboard factor): asks 0.34 / **0.70 / 0.86 / 0.93 g** | 44° / 5.9° / 2.0° / 1.8°: asks 0.54 / 0.23 / 0.18 / 0.27 g | keep: from 40 km/h Unity asked 2-2.5 times the laden rollover threshold, and its tyres slid. Flag: our whole lock at 20 km/h (the hairpin rule) asks 0.54 g. |
| Brake key → chamber | linear 0.45 s: 50 % at 0.23 s, 90 % at 0.41 s; release 10 % left at 0.25 s | ease-out 0.55 s + air τ 0.14 s: 50 % at 0.29 s, 90 % at 0.57 s; release 10 % left at 0.41 s | keep: inside FMVSS 121 / R13; a tap gives a light brake |
| Throttle key | 0/1 | 0/1 | same |
| Shift (torque gap) | 1.1 s | 0.35 s (AMT, D-TRANS1) | keep |
| Cockpit mount | rigid to the eye anchor (HardLock, damping 0) | rigid child of the body | same |
| Cockpit look smoothing | eye rotation Slerp at 6 per second (τ 0.17 s) | raw mouse delta | **HUD: adopt 6 per second** |
| Look into turns | off (the producer, 2026-10-16) | setting, default on | **HUD: default off** |
| Cab sway | 1.6 Hz, ζ 0.35, 0.5° / 0.4° per m/s², limit 3° | 1.3 Hz, ζ 0.45, 0.8° / 0.55° per m/s², limit 4°; head bob 2.5 Hz | keep |
| Cockpit FOV / pitch | 100° horizontal / 18° down | 89° horizontal (setting 60-110) / 8° down | keep (the producer's UE picks) |
| Chase follow | position τ 0.07-0.13 s, yaw τ 0.24 s, aim τ 0.09 s | lag τ 0.083 s, rotation τ 0.2 s | keep: the same |

Not yet shown in the game: a before/after film of the cab view on a rough road (the editor was held by the producer's test).
