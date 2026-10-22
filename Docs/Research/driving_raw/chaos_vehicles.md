# Epic-built-in vehicle systems and Fab truck kits: research for the Himalayan Truck Sim driving decision

Written 2026-10-22 by a read-only researcher (no code run, nothing downloaded or installed, no git). Engine: UE 5.8.3 on disk at `D:\UE\UE_5.8`.
Everything marked **FACT** was read in the engine source or on a web page (source named). Everything marked **OPINION** is my inference and can be wrong.

Path aliases used below:
- `CVC` = `D:\UE\UE_5.8\Engine\Source\Runtime\Experimental\ChaosVehicles\ChaosVehiclesCore\` (the simulation core: Private\*.cpp, Public\*.h, Private\SimModule\*.cpp)
- `CVP` = `D:\UE\UE_5.8\Engine\Plugins\Experimental\ChaosVehiclesPlugin\Source\ChaosVehicles\` (the UE glue of the wheeled system)
- `CMV` = `D:\UE\UE_5.8\Engine\Plugins\Experimental\ChaosModularVehicle\Source\` (modular vehicle plugin, engine module is `ChaosModularVehicleEngine`)
- `SOL` = `D:\UE\UE_5.8\Engine\Source\Runtime\Experimental\Chaos\` (the physics solver; holds the suspension constraint)
- `HTS` = `D:\HimalayanTruckSim_UE\HimalayanTruckSim\Source\HimalayanTruckSim\Vehicle\` (our sim)

Where the task says "the engine source": note that the plugin folder `ChaosVehiclesPlugin` only holds the UE integration (movement component, wheel class, manager). The real simulation classes (`FSimpleWheelSim`, `FSimpleSuspensionSim`, engine, transmission, steering, aero, and the whole modular "sim module tree") live in the engine module `ChaosVehiclesCore` (alias `CVC`). I read both.

---------------------------------------------------------------------------------------------------

## 0. What we have (read first, 10 minutes)

**FACT** (`HTS\HtsVehicleSim.cpp`, `HtsVehicleSim.h`, `HtsVehicleSpec.h`, `Docs\DRIVING.md`):
- One `FHtsVehicleSim` per truck or trailer, stepped by a Chaos `TSimCallbackObject<..., Presimulate>` (`HtsVehiclePhysicsSubsystem.cpp` line 10, `OnPreSimulate_Internal`, `GetDeltaTime_Internal()`). Real units (m, kg, N), cm only at the body handle.
- Per wheel: 3 `LineTraceSingleByChannel(ECC_Visibility)` along a 0.6 m patch, mean height; spring sized so static load sits at half travel; damper by ratio of critical; bump stop `F += 10 K (c - travel) + Crit*vel`; anti-roll by left/right compression difference.
- Tyre: `mu = TyreGrip * clamp(1 - LoadSensitivity*(N/N0 - 1), 0.5, 1.3)`, side force `-mu N sin(C atan(B alpha))`, friction circle, low-speed contact-patch anchor (spring + damper to an anchor point, blended out between 0.5 and 1.5 m/s), lockup (side force x0.25), optional ABS clamp 0.95 mu N.
- Drivetrain: torque curve (smoothstep rise, rated-power cap, droop), turbo lag, friction and exhaust-brake torque, clutch slip start, 9-speed auto with load-aware shifts, governor, drive torque shared among driven wheels **by grip** (a locked diff), air-brake lag, parking brake per axle, aero drag as a vector at the CoM.
- Forces are written with `H->AddForce(F, false)` / `H->AddTorque(T, false)` on the physics-thread handle each step.

---------------------------------------------------------------------------------------------------

## 1. Chaos Wheeled Vehicles (ChaosVehiclesPlugin + ChaosVehiclesCore)

### 1.1 Architecture (file names)
**FACT**
1. `CVP\Public\ChaosWheeledVehicleMovementComponent.h` / `Private\ChaosWheeledVehicleMovementComponent.cpp` (3035 lines): `UChaosWheeledVehicleMovementComponent` (game-thread setup, wheel setups, engine/transmission/differential/steering config structs) and `UChaosWheeledVehicleSimulation` (the physics-thread sim: `UpdateState`, `UpdateSimulation`, `PerformSuspensionTraces`, `ApplySuspensionForces`, `ProcessSteering`, `ApplyInput`, `ProcessMechanicalSimulation`, `ApplyWheelFrictionForces`).
2. `CVP\Private\ChaosVehicleMovementComponent.cpp` (2099 lines): base class, input smoothing, sleeping, aero, torque-control, `FVehicleState` capture.
3. `CVP\Private\ChaosVehicleManager.cpp` + `ChaosVehicleManagerAsyncCallback.cpp`: registers one solver `SimCallback` (`FChaosVehicleManagerAsyncCallback`). Each solver step `OnPreSimulate_Internal()` runs all vehicles in `PhysicsParallelFor` (flag `GVehicleDebugParams.EnableMultithreading`, default true, `CVP\Public\ChaosVehicleMovementComponent.h` line 51), then applies the **deferred forces** single-threaded ("forces cannot be executed multi-threaded", `ChaosVehicleManagerAsyncCallback.cpp` line 138). Same mechanism as our `FHtsSimCallback`.
4. `CVP\Private\DeferredForces.cpp`: forces are collected during the sim and flushed with `RigidHandle->AddForce(F, false)` and `AddTorque`. The `bAllowSubstepping` flag is stored (`DeferredForces.h` line 12) but I found no code that reads it.
5. Core classes in `CVC`: `SimpleVehicle.h` (`FSimpleWheeledVehicle` = plain arrays of `FSimpleEngineSim`, `FSimpleTransmissionSim`, `FSimpleDifferentialSim`, `FSimpleWheelSim`, `FSimpleSuspensionSim`, `FSimpleSteeringSim`, `FSimpleAerodynamicsSim`, aerofoils, thrusters, arcade torque/stabilize controls), `WheelSystem.cpp/.h`, `SuspensionSystem.cpp/.h`, `SuspensionUtility.cpp/.h`, `EngineSystem.cpp/.h`, `TransmissionSystem.cpp/.h`, `TransmissionUtility.cpp`, `SteeringSystem.cpp/.h`, `AerodynamicsSystem.cpp`, `TireSystem.h`.
6. Real chassis support is **not** the force-based spring: each wheel owns a solver constraint `Chaos::FSuspensionConstraint` (`SOL\Private\Chaos\PBDSuspensionConstraints.cpp`), created in `FixupSkeletalMesh()` (`CVP\Private\ChaosWheeledVehicleMovementComponent.cpp` lines 1249-1275) and updated every step with `Solver->SetSuspensionTarget(Constraint, HitLocation, Normal, bInContact, HitProxy)` (line 635). Fallback: cvar `p.Vehicle.DisableConstraintSuspension` swaps to plain force springs without hard stops (line 660).
7. Requires a **skeletal mesh + physics asset**: `CanCreateVehicle()` refuses a wheel with `BoneName == NAME_None` (lines 1299-1313); wheel positions come from bones (`LocateBoneOffset`, line 1698). Wheel animation through `AnimNode_WheelController` (anim graph).
8. Network: `FNetworkVehicleInputs` / `FNetworkVehicleStates` (`ChaosVehicleManagerAsyncCallback.cpp` lines 181-488) for Chaos Network Physics Prediction (rollback and resim). State captured: last local velocity, engine omega, each wheel omega + angular position, each suspension's last displacement, last spring length, averaging buffers.
9. Per-step order on the physics thread (`TickVehicle`, `ChaosVehicleMovementComponent.cpp` lines 144-188): if not sleeping: `UpdateState` -> `ApplyInput` -> `UpdateSimulation` (aero, aerofoil, thrust, torque control, then engine/transmission, suspension forces, steering, wheel friction) -> `FillOutputState`.

### 1.2 What it does best
**FACT** (code), then **OPINION** where marked.
- **Tyre model** (`CVC\Private\WheelSystem.cpp` `FSimpleWheelSim::Simulate`, lines 54-247):
  - `SlipAngle = |atan2(Vy, Vx)|`, folded to <= 90 deg, forced to 0 when `|Vy| <= 0.05` (`CVC\Public\VehicleUtility.h` lines 146-161).
  - `AvailableGrip = ForceIntoSurface * SurfaceFriction * FrictionMultiplier` (line 84). Defaults: `FrictionForceMultiplier = 2.0` (`CVP\Private\ChaosVehicleWheel.cpp` line 29), modular wheel `FrictionMultiplier = 3.0` (`CVC\Public\SimModule\WheelModule.h` line 78). `SurfaceFriction` = the hit's `UPhysicalMaterial::Friction` per wheel per step (`ChaosWheeledVehicleMovementComponent.cpp` lines 517-520; needs `TraceParams.bReturnPhysicalMaterial = true`, set in `Update()` line 1772).
  - Drive force `= DriveTorque / Re`, brake force `= BrakeTorque / Re`; "braking" means `BrakeTorque > |DriveTorque|` (the brake simply wins over the throttle).
  - Side force: `|SlipAngle| * CorneringStiffness` (property x 10000, `ChaosVehicleWheel.h` line 359) or a user `LateralSlipGraph` (slip angle in degrees -> force, y x 10000), clamped to `MassPerWheel * 0.4 * |Vy| / dt` and signed against Vy. (The `ClippedAngle` computed at line 156 is never used, so the 8 degree limit does nothing in the default branch.)
  - Friction circle: if `|(Fx,Fy)| > AvailableGrip` both are scaled by `grip/|F|` and by `SideSlipModifier` (default 1.0); a braking wheel that clips is marked locked and `Omega *= 0.9` per step.
  - ABS = clamp brake force to `0.98 * grip` when `ABSEnabled && braking && force > grip` (lines 101-112). Traction control = same for the drive force (lines 114-125). Ideal, instant, no pulsing.
  - Wheel spin: while in contact `Omega += (GroundOmega - Omega + SlipOmega)` (i.e. the wheel snaps to ground speed; `SlipOmega = ExcessTorque/Inertia*dt`, clamped to `MaxSpinRotation = 30 rad/s`), line 221.
  - `Sx` (longitudinal slip) is declared and returned by `GetNormalizedLongitudinalSlip()` but never computed (only `Sx(0.f)` in the constructor, `WheelSystem.cpp` line 27). `GetNormalisedFrictionFromSlipAngle()` (`WheelSystem.h` line 273, `1.125(1-e^(-20 s)) - 0.25 s`) is never called anywhere in `D:\UE\UE_5.8\Engine` (grep). `WheelWidth` is copied into the wheel config and never read by any sim code (grep of `CVC` and `CVP`: only the constructor default and the copy in `ChaosVehicleWheel.h` line 344).
- **Friction force application**: at the contact point `HitResult.ImpactPoint` (line 548; `bLegacyWheelFrictionPosition` false by default), in a ground frame built from `Cross(VehicleRight, HitNormal)`, steering applied as a yaw rotation of the local wheel velocity (lines 523-539).
- **Suspension**
  - Static sprung masses: `FSuspensionUtility::ComputeSprungMasses` (`CVC\Private\SuspensionUtility.cpp`): for N >= 3 springs it solves a least-variance mass distribution that keeps the CoM, by Lagrange multipliers: `m_i = m/N - 0.5 (x_i lambda0 + y_i lambda1 + lambda2)` with `lambda = (L^T L)^-1 (L^T v - 2u)`. For 2 springs: projection of the CoM on the line. Used by `SetupSuspension()` (`ChaosWheeledVehicleMovementComponent.cpp` lines 1646-1668).
  - Damping from a ratio: `c = zeta * 2 * m_sprung * sqrt(k / m_sprung)` (`CVC\Public\SuspensionUtility.h` line 57). `RestingForce = m_sprung * g`.
  - Notional spring (`FSimpleSuspensionSim::Simulate`, `SuspensionSystem.cpp` lines 43-52): `F = x * k - xdot * c`. Optional visual smoothing: mean of the last N (0-10) spring lengths (`GetSpringLength`).
  - Tyre load given to the friction model: `Load = WheelLoadRatio * F_spring + (1 - WheelLoadRatio) * RestingForce`, default ratio 0.5 (`ChaosVehicleWheel.cpp` line 50; `ChaosWheeledVehicleMovementComponent.cpp` line 665). Tooltip: lower ratio "cures lift off over-steer" (`ChaosVehicleWheel.h` lines 179-186).
  - Real support, the PBD suspension constraint (`SOL\Private\Chaos\PBDSuspensionConstraints.cpp`): position-level spring `DLambda = S * compression - D * velocity` with `S = k dt^2`, `D = c dt`, "suspension springs cannot apply downward forces" (`DLambda < 0 -> 0`, lines 578-588); hard stop at `MinLength` is a frictionless contact manifold "prevents the vehicle chassis from ever hitting the ground" (lines 381-396), push-out limited by `MaxPushout = 5 cm` and `MaxPushoutVelocity = 100 cm/s * dt` (lines 17-21, 435); no-spring-beyond-MaxLength (lines 529-534). Parameters pushed in by the component: `SpringStiffness = MToCm(SpringRate) * 0.25`, `SpringDamping = DampingRatio * 5.0`, `HardstopStiffness = 1` (lines 1266-1272).
  - **Anti-slide on slopes**: when the surface normal `z > 0.707` (slope < 45 deg) and body speed < 1 mph the spring pushes along world up instead of the normal; blended back to the normal up to 10 mph (cvars `p.Chaos.Suspension.SlopeThreshold/SlopeSpeedThreshold/SlopeSpeedBlendThreshold`, `PBDSuspensionConstraints.cpp` lines 23-30, 505-526).
  - Anti-roll: per axle `dF = (F_left - F_right) * RollbarScaling` (default 0.15) added to one wheel and removed from the other (`ApplySuspensionForces`, lines 695-717); "only works with 2 wheels on an axle".
- **Scene queries**: ray (default) or sphere sweep (`ESweepShape`) per wheel, `ECC_WorldDynamic` channel, simple or complex (`SweepType`); optional batch mode (one overlap query for all wheels, then per-component traces; cvars `p.Vehicle.BatchQueries` default false). Source comment: "batching is about 0.5ms (25%) faster when there's 100 vehicles on a flat terrain" (`ChaosWheeledVehicleMovementComponent.cpp` line 337).
- **Engine** (`CVC\Private\EngineSystem.cpp`, `CVP\Public\ChaosWheeledVehicleMovementComponent.h` lines 222-309): "Simple Normally Aspirated Engine ... No turbo/turbo lag" (`EngineSystem.h` lines 17-24). Normalised user torque curve x `MaxTorque`, evaluated at the current RPM **clamped to [idle, max]**. In gear the engine speed is a first-order lag to the wheel-implied speed: `Omega += (TargetSpeed - Omega) * 4.0 * dt` (`EngineSystem.cpp` line 64). In neutral/changing gear it free-runs with `EngineRevUpMOI` and a quadratic rev-down rate (lines 51-60). Never stalls (`Omega >= idle`). Defaults: 300 Nm, max 4500, idle 1200 rpm, `EngineBrakeEffect` 0.05.
- **Transmission** (`TransmissionSystem.cpp`, `ChaosWheeledVehicleMovementComponent.cpp` `ProcessMechanicalSimulation` lines 854-911): `wheel torque = engine torque * gear ratio * final drive * efficiency` (`TransmissionSystem.h` line 198). Auto box: change up when RPM >= `ChangeUpRPM` (default 4500), down when <= `ChangeDownRPM` (2000), never to neutral. A gear change goes through neutral for `GearChangeTime` (default 0.4 s), no torque meanwhile. Shifting is only allowed when not in the air and no wheel is slipping (disabled under network prediction "since it is breaking determinism", lines 837-852, 878-885). Throttle is **squared** before the engine (`PEngine.SetThrottle(ThrottleInput * ThrottleInput)`, line 801). Engine braking = `RPM * EngineBrakeEffect` applied as brake torque on driven wheels when the throttle is off (lines 804-815). Output cut to 0 above max RPM.
- **Differential** (`TransmissionUtility.cpp` lines 68-123): `FSimpleDifferentialSim` only holds a type (`Undefined/AWD/FWD/RWD`) and a `FrontRearSplit`; each driven wheel just gets a **fixed** `TorqueRatio`: `1/N driven wheels`, or `split/NumWheelsOnAxle` for AWD. No open/limited-slip/locked behaviour, no inter-axle or inter-wheel difference.
- **Steering** (`SteeringSystem.h`): `SingleAngle`, `AngleRatio` (the wheel on the side you turn towards gets the full angle, the other gets `AngleRatio` x angle, default 0.7) or `Ackermann` (a 4-bar linkage solved with two-circle intersection, `SteeringUtility.h`). Speed-dependent scaling by a curve over **mph**; defaults 0 mph 1.0, 20 mph 0.8, 60 mph 0.4, 120 mph 0.3 (`ChaosWheeledVehicleMovementComponent.h` lines 477-482).
- **Brakes**: per wheel `MaxBrakeTorque` (default 1500 Nm), `MaxHandBrakeTorque` 3000; "parking enabled" applies handbrake torque on **all** wheels (lines 827-831); `bReverseAsBrake` auto-reverse: brake pedal at < 1 m/s selects reverse; `WrongDirectionThreshold` 100 cm/s, `StopThreshold` 10 cm/s (`ChaosVehicleMovementComponent.cpp` lines 627-628, 1126-1192).
- **Aero** (`AerodynamicsSystem.cpp`): `F = 0.5 * rho * Area * Cd * v^2` along the **forward speed only** at the CoM, plus a downforce coefficient; `rho = 1.225`; default area = `ChassisWidth * ChassisHeight` = 180 x 140 cm (lines 12-35; `ChaosVehicleMovementComponent.cpp` line 1653).
- **Input feel** (`ChaosVehicleMovementComponent.cpp` lines 629-648, `.h` lines 401-413): per-input rise/fall rate limiters + curve (linear, squared, custom). Defaults per second: throttle 6 up / 10 down, brake 6 / 10, **steering 2.5 up / 5 down with a squared curve**, handbrake 12 / 12.
- **Sleep** (`ChaosVehicleMovementComponent.cpp` lines 1366-1429): body goes to sleep when no input, all wheels on the ground, body up-axis z > `SleepSlopeLimit` 0.866 (30 deg), speed < `SleepThreshold` 10 cm/s, for `SleepCounterThreshold` 15 steps; wakes on input >= 0.02 (`ControlInputWakeTolerance`).
- **Tooling/editor workflow**: Blueprint class `AWheeledVehiclePawn` + one `UChaosVehicleWheel` blueprint per axle type (radius, mass, friction multiplier, spring rate, damping ratio, sweep shape ...), torque curve as `FRuntimeFloatCurve`, console cvars `p.Vehicle.*` (show forces, raycasts, limits, throttle/steering override), debug pages `p.Vehicle.NextDebugPage`, stat group `STATGROUP_ChaosVehicle`.
- **Networking**: server-authoritative with rollback/resim state structs (see 1.1 item 8).
- **Force feedback**: nothing implemented. A grep for force feedback / self-aligning in `CVC`, `CVP` and `CMV` finds only a comment block listing "Mz : self-aligning moment" among the tyre quantities (`CVC\Public\WheelSystem.h` lines 28-29), with no code behind it. **OPINION**: self-aligning torque would have to come from our own tyre side forces (we already have slip angle and side force per wheel).

### 1.3 Problems and known issues (with sources)
**FACT from the engine source on disk**
- Plugin is **Experimental**: `D:\UE\UE_5.8\Engine\Plugins\Experimental\ChaosVehiclesPlugin\ChaosVehiclesPlugin.uplugin` -> `"IsExperimentalVersion": true`, `"IsBetaVersion": false`, `"EnabledByDefault": false`, `VersionName 1.0` (read 2026-10-22).
- Not designed for a heavy multi-axle truck out of the box: differential is a fixed equal split (above); no clutch (the UTC fork in section 4 notes the original clamps RPM at idle at low speed); `Sx` never computed; `WheelWidth` never used; rollbar only for exactly 2 wheels per axle; `ProcessMechanicalSimulation` takes the wheel RPM from the **last** driven wheel in the loop (it overwrites `WheelRPM` instead of averaging, lines 864-871).
- Two springs with different constants: the chassis is carried by the constraint (`k*0.25`, `c = zeta*5`), but the tyre load comes from a separate analytic spring (`SpringRate`, `ComputeDamping(...)`, blended with the resting force). **OPINION**: nothing forces them to agree, so tyre load can differ from the real contact force; heavy mass makes the mismatch larger. Unit fudge factors (`*10000`, `*0.25`, `*5.0`) make tuning by physical numbers impossible.
- Trailers: no hitch, fifth wheel or trailer class in the plugin or the core. The only trailer text is four comments in `CVP\Public\ChaosVehicleMovementComponent.h` lines 969-981 ("can use this to feed control to a connected trailer") and a TODO in `CVC\Private\SuspensionUtility.cpp` line 228 (a trailer with all wheels at the rear breaks the sprung-mass solve: "need to think about handling this").
- Determinism: code itself disables wheel-slip gating under network physics prediction "since it is breaking determinism" (`ChaosWheeledVehicleMovementComponent.cpp` line 840).
- The 4.26-era Epic page "only four-wheel vehicles are supported" is outdated: `SetupVehicle` says "we are allowed any number of wheels not limited to only 4" (line 1461).

**FACT from the web (read 2026-10-22)**
- Epic forum, Chaos Vehicle thread list (tag page `https://forums.unrealengine.com/tag/Vehicles`, titles only, I did not open the threads): "Chaos vehicle wheel width has no effect" (2025-06-26, 5 replies; matches the code finding), "Root Component Transform Value Twitch/Jitter On Clients for ChaosVehicles" (2025-12-01), "Chaos Vehicle suspension constraints become permanently unstable after GeometryCollection fracture in same solver" (2025-12-16), "RPMS only updating after getting X velocity" (2025-12-11), "ChaosVehiclePlugin suspension problems" (2024-12-16), "Chaos Vehicle - Other Pawns can push vehicle." (2025-02-03).
- `https://forums.unrealengine.com/t/adding-options-for-tracked-vehicles-in-chaos-vehicles/2747067` (SamBordoni, 2026-08-28): 62 t tanks with many wheels per side "sliding along the ground like an ice skater" when yaw-steered at 20 mph; heavy tuning needed; no replies. One user, one case: **OPINION** it shows that a very heavy vehicle on the default friction model is hard to tune, not that trucks fail.
- `https://forums.unrealengine.com/t/chaos-vehicle-wheels-falling-through-the-ground-even-when-parented-to-root/2746591` (same author, 2026-08-26): wheels fall through ground; fix hints: joint local-rotation axes (X forward, Z up), Blender export units; physics-asset editing crashes. Pure content-setup pain of the skeletal workflow.
- Parked-vehicle jitter: advice "raise damping ratio, reduce max raise/drop, let the body sleep" comes only from a vendor blog (`https://bugnet.io/blog/how-to-fix-unreal-chaos-vehicle-wheels-jittering-at-rest`, 2026-06-18, no exact values, generic): treat as low value. The DEV Community teaser by Federico Grenoville (2025-09-24, `https://dev.to/fgrenoville/taming-chaos-stable-vehicle-suspensions-with-async-physics-in-ue5-319l`) says instability is "tied to the frame rate" and recommends Chaos async physics (fixed step); the full article (Medium/levelup.gitconnected.com) returned HTTP 403, so I have no numbers.
- Vendor blog claim "Chaos Vehicles in UE5.7 is production-ready for small studios" (StraySpark, 2026-04-17, `https://www.strayspark.studio/blog/chaos-vehicles-masterclass-shipping-racing-game-2026`). **Credibility low**: it says "Stock FrictionMultiplier is 1.0" (the source says 2.0) and that Chaos uses the "Network Prediction Plugin backend" (the source uses Chaos Network Physics Prediction components). It sells tools. Do not rely on it.
- Epic forum 2023-10-15, `https://forums.unrealengine.com/t/chaosvehicles/1333154` (GazthSonika): "has Epic abandoned the Chaos Vehicle plugin", experimental for a long time; no replies on the captured page.
- Trailers: only a UE4-era Answers thread about a constraint-hitched trailer that stops moving (`https://answers.unrealengine.com/questions/346728/view.html`, from search summary; not opened).

### 1.4 Scale and cost
- **Wheel count**: any (arrays). Rollbar only for 2-wheel axles. A dual wheel is either two wheels or one wheel; width has no effect on grip (see above).
- **Step rate**: the solver step (`GetDeltaTime_Internal()`); fixed if async physics is on, otherwise frame/substep dependent. It is not a vehicle-internal sub-stepper.
- **Cost**: only one number in the sources: batching saves "about 0.5ms (25%)" for 100 vehicles on flat terrain (source comment, hardware unknown), i.e. roughly 2 ms for 100 four-wheelers unbatched. **Not measured by me.** Vehicles are simulated in parallel (`PhysicsParallelFor`); `p.Vehicle.EnableMultithreading`.
- Our truck: 6 wheels x 3 rays = 18 line traces per step, 120 steps/s = 2160 traces/s per truck (**FACT** from `HtsVehicleSim.cpp` lines 271-280). **OPINION**: that is the main cost of ours; Chaos does 1 ray per wheel.

### 1.5 Licence
Source files carry "Copyright Epic Games, Inc. All Rights Reserved." Per the brief, the Epic EULA lets us read and learn from engine source and use it inside UE projects; we do not copy code verbatim anywhere else; we take ideas and formulas. I did not read the EULA text myself (not on disk under `D:\UE\UE_5.8` root, I searched).

### 1.6 Ideas and formulas worth taking for OUR sim; what NOT to take
**Worth taking (ideas only, re-implemented in our own units)**
1. **Minimum-variance static loads for N axles** (`ComputeSprungMasses`). Ours is a two-group lever rule (`ComputeStaticLoads`, `HtsVehicleSim.cpp` lines 139-165): all steer axles vs all other axles, equal per wheel inside a group, lateral CoG ignored. An 8x4 or a tandem with a one-sided load (tanker, dump tipped) would be better with the least-squares form above. **OPINION**: medium value, cheap.
2. **Position-level spring with `S = k dt^2`, `D = c dt`, no-pull clamp and a capped push-out speed** for the bump stop. Our bump stop is explicit (`10 K x + Crit v`). At 1/120 s it is fine now (natural frequency about 28 rad/s), but if we ever raise stiffness or drop the step, this formulation is the safe one.
3. **Input rate limiters with per-input curves**: throttle 6/10 per s, brake 6/10, steering 2.5/5 per s with a squared curve, handbrake 12/12; plus squaring the throttle. Ours only smooths steering (1.8 - 3.2 per s, `HtsTruckPawn.cpp` line 264) and feeds raw pedals. **OPINION**: pedal ramps are cheap and matter for keyboard/gamepad feel.
4. **Per-wheel physical-material friction** (`UPhysicalMaterial::Friction` from the hit, needs `bReturnPhysicalMaterial`). Ours uses one `TyreGrip` for the whole truck; the realism bar in memory (wet roads, gravel) needs a surface factor. Take the mechanism (surface mu multiplier per wheel), not the numbers.
5. **Sleep policy for parked vehicles** (speed < 10 cm/s, up-axis z > 0.866, all wheels grounded, no input for 15 steps; wake on input >= 0.02). Useful for parked AI trucks and traffic, not for the player truck (DRIVING.md says we keep the body awake on purpose).
6. **Batching scene queries** (one overlap, then per-component traces) if the trace budget becomes a problem with traffic: documented 25 % at 100 vehicles in a comment.
7. **WheelLoadRatio idea**: a knob between dynamic load and static (sprung-weight) load to tame lift-off oversteer. Only if a trailer swings.
8. **Reaction on a dynamic ground body** (modular wheel applies `-F` to the body under the wheel, section 2.2; 5.8 release note "two-way interaction between the vehicle and the ground"): only if trucks drive on moving bodies (ferries, other trucks).

**Do NOT take**
- The lateral model `|alpha| * C` with `FrictionMultiplier` 2-3 (mu 1.4 - 2.1 on asphalt), the `0.4 * m * v/dt` clamps, `Sx` never computed. Ours is load-sensitive, friction-circle, with a low-speed anchor: better for heavy trucks.
- The fixed-ratio differential and equal split; last-wheel RPM; no clutch (our grip-weighted share and clutch slip start are better).
- Skeletal mesh / bone / physics-asset requirement and anim-graph wheels.
- cm-based unit fudge factors, two inconsistent suspension models, forward-only aero.

### 1.7 One-line verdict
Good engineering reference (sim callback + deferred forces, PBD suspension, sprung-mass solve, sleep, network state list), but its tyre and drivetrain are too thin for 12-30 t multi-axle trucks and it has no trailer; **do not adopt as the base; mine ideas 1-5**.

---------------------------------------------------------------------------------------------------

## 2. Chaos Modular Vehicles (ChaosModularVehicle + ChaosModularVehicleExamples)

### 2.1 Architecture (file names)
**FACT**
1. Plugin `CMV\..\ChaosModularVehicle.uplugin`: `VersionName "0.1"`, `IsExperimentalVersion: true`, modules `ChaosModularVehicle`, `ChaosModularVehicleEngine`, `ChaosModularVehicleEditor`; depends on EnhancedInput. `D:\UE\UE_5.8\Engine\Plugins\Experimental\ChaosModularVehicleExamples\ChaosModularVehicleExamples.uplugin`: `VersionName 1.0`, `IsBetaVersion: true`, depends on `Mover` + `ChaosMover`.
2. The vehicle is a **cluster union** of Geometry Collection pieces (`ClusterUnionVehicleComponent`, `ModularVehicleClusterPawn/Actor`) or, new in 5.8, a skeletal mesh (`ModularVehicleSkeletalPawn`; 5.8 release notes: "Support for building vehicles from a skeletal mesh").
3. Simulation = a tree of **sim modules** `FSimModuleTree` (`CVC\Private\SimModule\SimModuleTree.cpp`): `FChassisSimModule`, `FSuspensionSimModule` (in `CMV\ChaosModularVehicleEngine\Private\...\SuspensionSimModule.cpp`), `FWheelSimModule`, `FEngineSimModule`, `FMotorSimModule` (electric), `FClutchSimModule`, `FTransmissionSimModule`, `FAxleSimModule`, aerofoil, thruster. UE-side components `VehicleSim*Component` configure them. Modules can be added/removed at runtime (`AppendTreeUpdates`, `DeleteNode`).
4. Processing order (`SimModuleTree.cpp` `Simulate`, lines 224-254): `LeafFirstBFS`, `RootFirst`, `LeafFirst` or `ManualOverride`; torque is pushed parent -> child and speed/braking summed child -> parent through `FTorqueSimModule::TransmitTorque`.
5. Driver: `FChaosSimModuleManagerAsyncCallback::OnPreSimulate_Internal` (`CMV\ChaosModularVehicleEngine\Private\...\ChaosSimModuleManagerAsyncCallback.cpp` lines 65-129): parallel per vehicle, deferred forces, then contact modification hook (unused).
6. Ground queries are done **on the physics thread with internal interfaces**: one AABB overlap for all wheel rays, then per-suspension `LineTrace` / `ShapeSweep` against the physics objects (`ModularVehicleSimulationCU.cpp` `PerformAdditionalSimWork`, lines 217-634), complex collision forced (`bTraceComplex = true`).
7. Suspension = the same solver constraint as the wheeled system (`SuspensionSimModule::CreateConstraint`: stiffness `rate*0.25`, damping `damp*5`).
8. Networking: `FNetworkModularVehicleInputs/States`, per-module net data, resim; optional reduced-bandwidth delta serialisation cvars.
9. Examples content (`ChaosModularVehicleExamples\Content`, binary `.uasset`, only names read): sports car skeletal, `CompleteModularVehicle_Offroad_4`, `..._Offroad_6` (a 6-wheeler), aircraft, hovercraft, test levels, Mover platform actors that carry vehicles.

### 2.2 What it does best
**FACT**
- **Real rotational dynamics chain**: engine module integrates `omega += (drive + load) dt / EngineInertia` (default inertia 100), wheel modules integrate with `WheelInertia` (default 100), axle and clutch modules exist (`TorqueSimModule.cpp` lines 67-104; `EngineModule.cpp`). Wheel speed is pulled to ground speed by `TorqueFromGroundInteraction = (GroundOmega - omega) * Inertia / dt` (`WheelModule.cpp` line 66). So RPM, wheel lock and brake torque act through inertia instead of being kinematic.
- **Same tyre model** as the wheeled system (`WheelModule.cpp` lines 33-245 are a near copy): friction multiplier default **3.0**, ABS and traction control **on by default**, `SlipModifier` 0.9, `AutoHandbrake` option (brake torque applied below a speed when no pedal, "stops vehicles rolling around").
- **Two-way ground interaction**: wheel friction force applied to a dynamic `GroundBody` as `-F` with torque about its CoM (`WheelModule.cpp` lines 190-221, cvars `p.ModularVehicle.ApplyWheelForceToGroundBody.Enabled`); wheel velocity measured relative to the ground body (`SimModuleTree.cpp` lines 487-500). 5.8 release notes list "Added two-way interaction between the vehicle and the ground" (read 2026-10-22, `https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-8-release-notes`).
- Runtime assembly/destruction, per-module net data; automatic gearbox with `GearHysteresisTime` default 2.0 s between upshifts.
- Tooling: Blueprint/asset-driven vehicle building; input via Enhanced Input; the module system is the stated extension point for custom modules (Epic doc page `https://dev.epicgames.com/documentation/unreal-engine/chaos-modular-vehicles-overview`: "custom simulation modules", "client predicted server authoritative physics (with rewind resimulation)").

### 2.3 Problems and known issues
**FACT**
- Experimental in the `.uplugin` (v0.1). 5.5 release notes label it "Chaos Modular Vehicles (Experimental)", with "Static Mesh support planned" (`https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-5-release-notes`, read 2026-10-22). The 5.8 notes carry no maturity label and two bullets only (skeletal-mesh build, two-way ground interaction). Epic's overview page says it was made more flexible "but with certain limitations" and does not list them.
- Drivetrain is still crude: `TransmitTorque` splits torque **equally among children** with a code TODO "We are performing equal torque splitting here is that correct/desired?" (`TorqueSimModule.cpp` line 39); no differential module exists in `CVC\Public\SimModule` (files: Aerofoil, Axle, Chassis, Clutch, Engine, Motor, Thruster, Torque, Transmission, Wheel); clutch module nudges parent/child speeds by a fixed 0.1 factor (`ClutchModule.cpp` lines 43-44); the engine torque curve is the same simple normalised curve, no turbo.
- No trailer or hitch module (grep of `CMV` for trailer/hitch/tow/fifth/articulated finds nothing; in `CVC` only the TODO comment quoted in 1.3).
- Forum (read 2026-10-22): "Chaos Modular Vehicles. Wheels fall off?" (`https://forums.unrealengine.com/t/chaos-modular-vehicles-wheels-fall-off/2735416`, reply by BRGEzedeRocco 2026-07-14: check initial overlap, spawn above ground, set procedural mesh collision to "Use Complex Collision As Simple"); "Chaos Modular Vehicles Settings Examples" (UE 5.6.1, unanswered in the capture). Only a few community threads exist; **OPINION**: small user base, little public tuning knowledge.
- Geometry-collection/cluster-union building is a different content pipeline from our static-mesh truck rig (Body + Tyre_FL..RR). **OPINION**: costly to adopt.

### 2.4 Scale and cost
Any number of wheel modules; per-step cost is a tree walk plus one overlap and 1 ray per suspension (complex collision). No ms figures anywhere in the source or in Epic text. 5.8 `ModularVehicleSimulationCU.cpp` forces complex tracing, which on a 309 km landscape with heavy meshes could cost more than our simple-channel traces. **OPINION**, not measured.

### 2.5 Licence
Same Epic EULA position as 1.5.

### 2.6 Ideas worth taking; what NOT to take
**Take (ideas)**
- The **module tree with inertias** as a model for a real clutch + driveline in our own sim: engine inertia, clutch torque capacity, wheel inertia, brake torque acting on wheel speed; lets ABS and lock-up and engine-brake behave without special cases. Formula in use: `omega += (T_drive + T_load - T_brake sign) dt / I`.
- The **wheel-on-moving-ground** velocity subtraction and reaction force, for ferries or convoy contact.
- Auto-handbrake concept (brake torque held below a speed with no pedal) as a hill-hold: our parking brake is manual (Space).
- The list of what must be captured for resim (net data structs) if we ever need deterministic replay for the autopilot QA.

**Do NOT take**: the equal torque split, the 0.1 clutch hack, friction multiplier 3.0, complex-collision tracing, cluster-union/GeometryCollection content flow, `Experimental` API churn (v0.1).

### 2.7 One-line verdict
More modular and inertia-based than the wheeled plugin, but same thin tyre, equal torque split, no differential, no trailer and still v0.1 Experimental; **not a base for our trucks; keep as a design reference for an inertia-based driveline**.

---------------------------------------------------------------------------------------------------

## 3. Mover / ChaosMover (relevant only if a vehicle uses it)

**FACT**
- `Mover.uplugin` and `ChaosMover.uplugin` (5.8.3 on disk): `"IsExperimentalVersion": true`. `Mover\README.md` line 5: "The Mover plugin is Experimental. Many features are incomplete or missing." It describes a character-movement successor with rollback networking; "MoverComponent Defaults Are Currently Focused on Characters" (line 205); physics-based example is a Manny character pawn (`L_PhysicallyBasedCharacter`, line 162).
- grep for "Vehicle" or "Wheel" in `Mover\` finds nothing; in `ChaosMover\` one unrelated line (`ECC_Vehicle` block response, `ChaosMoverBackend.cpp` line 594).
- The only vehicle link is the modular-vehicle examples' Mover **platforms** (actors that carry vehicles): `ChaosModularVehicleExamples\Content\MoverPlatforms\BP_ChaosMoverPlatform_*Vehicle`.
- The 5.8 release notes (first 100k characters, summarised by the fetch tool) mention "moving Mover out of Experimental status" and ChaosMover "adds trajectory prediction for motion-matching workflows". The installed `.uplugin` still says Experimental; I cannot tell whether the note is a goal or done.

**Verdict:** not relevant for a wheeled truck simulator. Skip.

---------------------------------------------------------------------------------------------------

## 4. Fab and other third-party truck / vehicle kits

**Could not read Fab pages: every `fab.com/listings/...` fetch returned HTTP 403, so there are NO prices, review counts or ratings below. Names and claims come only from search-engine summaries of the listings (may be inaccurate), plus one public GitHub page I could read.** No pirated sources were searched.

| Kit | Author / where | What it claims (summary, unverified) | Notes |
|---|---|---|---|
| **Modular Movement** (component-based vehicles) | GitHub `https://github.com/irajsb/ModularMovementComponent` (read 2026-10-22) + a Fab listing (`fab.com/listings/4ffb079a-52ff-4098-b27a-492701886ee7` or `d90e2566-5dc9-4c94-9963-c02dd7889c4a`, unreadable; mapping uncertain) | Separate engine / gearbox / wheel components; tyre models "default, Pacejka, arcade, tank"; SI units for suspension; "AWD, Diff lock, and LSD"; wheel attachments "to trailers or other components"; "Physical Constraint Wheels" | 170 commits, **11 stars**, 2 forks, 3 open issues, UE5 with a 5.4 example, licence file not shown on the page; "steeper learning curve than default vehicles" per listing. Closest on paper to our needs (Pacejka + LSD + trailer wheels) but tiny user base. |
| **AxleDrive** | Fab listing (via search summary; id not captured) | Component-based plugin for arcade to sim-cade handling; per-wheel suspension with ride frequency and damping; lateral curve shaping | Sim-cade focus, not heavy-truck. |
| **GrandPa:Hauler / GrandPa:Nomad Apocalypse Truck** | Fab `08a674d6-a932-42b7-8739-69408f03eca1` (probably Hauler), `bdced51a-cd4a-4554-ab73-809438e82e84` (Nomad) | Chaos Vehicle plugin truck, built with UE 5.4.4, Enhanced Input, rigged suspension, cabin and cargo modules detachable | Art-style truck, no hitch or fifth wheel mentioned, project ~1.8 GB. Not a heavy-vehicle kit. |
| **ContainerTrailer** (Blueprint-only) | Fab (id among `4354a684-...`, `185a1e5f-...`) | Attach, detach and transport trailers and containers; depends on built-in Chaos Vehicles plus two extra add-ons; UE 5.3-5.7 Windows | The only listing that mentions trailer coupling on Chaos; "tractor-trailer fifth wheel mechanics" not described. |
| **A drivable truck "with realistic physics" + trailer attach/unhitch** | Fab (id not captured) | Realistic truck physics, trailer attach/unhitch function | Engine version not stated; no more detail. |
| **Vehicle Upgrade System for Chaos Vehicles** | Fab `3877830d-ba6c-4059-bb28-92ad501e59ff` (probable) | Blueprint tuning plugin: powertrain, turbo/nitro, suspension tweaks; needs Chaos Vehicles + Enhanced Input | Tuning layer only, no trailers. |
| **Offroad MC** | Unreal Marketplace doc page `https://docs.unrealengine.com/marketplace/ko/product/offroad-mc` (403, summary only) | Offroad vehicle with a **modular trailer** on Chaos Vehicle | Old listing, no numbers. |
| **UTC_ChaosVehiclesPlugin** (not Fab) | GitHub `UniversalToolCompiler/UTC_ChaosVehiclesPlugin` wiki (read 2026-10-22) | MIT-licensed research fork of Epic's plugin, made with UE5.3: manual transmission with clutch and stall, engine idle drives wheels at low RPM, sphere cast adjusted for wheel width, animated mechanical parts | Its "Fixes from original": original clamps RPM at idle at low speed, and the engine could not slow in neutral. Confirms two gaps I found in the code (clamp to idle, no clutch). One open issue; UE5.3 only. |
| **Landscape displacement collision** (tangential) | Fab (via search) | Optional "Dynamic Weight Scaling": heavy vehicles sink into soft ground | Not a vehicle kit. |

For all of these: **OPINION**: nothing I could verify is built for 6x4 / 8x4 rigs with a fifth-wheel semi-trailer and 30 % grades, with force feedback, on a sub-stepped physics thread. None is worth a purchase before a hands-on test; Modular Movement is the one to inspect first if we want an outside reference (GitHub is free to read, licence still to check), AxleDrive second.

### 4.1 Verdict (one line)
Unverifiable on price and reviews; no listing I found targets heavy articulated trucks; the only technically interesting outside reference is the open Modular Movement repo (Pacejka + LSD claims) and the MIT UTC fork (clutch, stall).

---------------------------------------------------------------------------------------------------

## 5. Comparison with our HtsVehicleSim

**FACT-based table**

| Area | Chaos Wheeled / Modular | HtsVehicleSim |
|---|---|---|
| Thread / step | solver `SimCallback`, one step per solver step, parallel over vehicles, deferred forces | same `SimCallback` mechanism, our substep 1/120 s, forces written directly in the callback |
| Content | skeletal mesh + physics asset (+ bone wheels); modular: geometry collections | static meshes, spec data asset, trucks welded to a small body |
| Chassis support | solver PBD constraint with hard stop + separate analytic spring for tyre load | one explicit spring/damper/bump-stop per wheel; tyre load = the force actually applied |
| Tyre | `|alpha| * C` or user slip curve, friction multiplier 2 (3), friction circle, no `Sx`, no load sensitivity, no low-speed anchor | load-sensitive mu, Pacejka-like side force, friction circle, contact-patch anchor at low speed, lockup |
| Traction/brake | ABS/TC instant clamp 0.98 grip | optional ABS clamp 0.95, load-shared service brake, air-brake lag, parking brake per axle, exhaust brake |
| Engine/gearbox | NA engine, RPM locked to wheels, no clutch, shifts through neutral on fixed rpm | torque curve with rated-power cap, turbo lag, clutch slip start, load-aware auto shift, governor |
| Differential | fixed ratio split | locked diff: share by grip |
| Steering | single/ratio/4-bar Ackermann, speed curve (mph) | geometric Ackermann from wheelbase, speed scaling |
| Aero | forward-speed only | vector drag |
| Surface friction | per wheel from physical material | one `TyreGrip` (gap) |
| Input feel | rate limiters per input, throttle squared | steering smoothing only (gap) |
| Sleep | built-in rule (30 deg, 10 cm/s) | deliberately never sleeps |
| Network | rollback/resim state | none (single-player PC) |
| Trailers | none | kingpin/ExternalLoad hooks, trailer spec (`MakeBox136`), no hitch constraint yet |
| Debug/tooling | cvars, debug pages, stats | hands-free scripts, autopilot QA, TRACK/ANOM logs |

**What Chaos does that we lack (FACT)**: PBD hard-stop suspension inside the solver; least-variance sprung masses for N axles; per-wheel physical-material friction; ray or sphere sweep option and batched queries; input rate limiters; a sleep policy; two-way ground interaction (modular); inertia-based driveline (modular); rollback networking; cvars and debug draw out of the box.

**What we do better (FACT)**: heavy-truck drivetrain (rated power, turbo lag, clutch slip, exhaust brake, load-aware shifts); grip-weighted torque share on the tandem; load-sensitive tyre with combined-slip friction circle and a sticky low-speed model (a parked truck on a 30 % slope neither creeps nor shimmers); real-unit parameters with no fudge constants; air brake lag; patch-averaged ground sampling for potholes; full-vector aero; static-mesh rig; Ackermann from geometry. **OPINION**: our core is already ahead of both Chaos systems for our use; what is worth borrowing is small (items 1-5 in 1.6, driveline inertia in 2.6).

---------------------------------------------------------------------------------------------------

## 6. What I could not read

- **Fab listings**: all HTTP 403, so no price, rating, review or support information; names, authors and claims are second-hand from search summaries; ID-to-name mapping for three listings is probable, not certain.
- **Epic doc pages**: `chaos-vehicles-overview` returned only a table-of-contents stub; the 5.6 and 5.7 release-note pages returned empty (the "5.7" URL redirected to the 5.8 notes). I read the 5.5 release notes (all ~379k characters) and the 5.8 release notes (all ~357k characters), both in 100k-character pieces through a summariser tool, which can miss items. No 5.6/5.7 vehicle changes found or ruled out.
- **Medium / levelup.gitconnected.com article** (async physics settings): HTTP 403; only the DEV Community teaser read.
- **Forum threads**: opened 4 (tracked vehicles, wheels falling through ground, Modular wheels fall off, Chaos Vehicle abandoned). The other titles quoted (jitter on clients, suspension unstable after fracture, wheel width, RPM) are titles from a tag listing only. Epic's issue tracker was not searched; Reddit and YouTube produced nothing usable in the 15-search budget (no Reddit result at all; trailers on Chaos: only a UE4-era Answers thread).
- **Binary content** (`.uasset`, `.umap`) of `ChaosModularVehicleExamples` and the example vehicles' parameter values (names only).
- **Not read in depth**: `CVC` aerofoil/thrust/arcade systems, anim nodes, editor modules, `ModularVehicleClusterPawn` and the cluster-union physics proxy, `ChaosMover` internals, the engine's default async-physics project settings.
- **No measurements**: nothing was run, so no ms per vehicle, no step-rate test, no behaviour test of Chaos on a 30 % grade or with a trailer. All "how it behaves" statements are from reading code.
- **EULA text** not read (not found on disk); licence section restates the brief.
- Web claims from vendor blogs (bugnet.io, StraySpark) are low credibility and partly contradicted by the source; they are listed only to say they exist.
