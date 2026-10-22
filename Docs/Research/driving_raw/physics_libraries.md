# Physics-library research for the Himalayan Truck Sim driving system

Prepared 2026-10-22 by a read-only research pass (fetch + read only; nothing downloaded, cloned, installed or run).
All web pages and raw GitHub files were accessed on **2026-10-22**. Tags like [R3] point to the source list at the end of each candidate section.

How to read this file
- "Facts" = what a source says. "Opinion" (marked **[Opinion]**) = my judgement for OUR sim.
- "Derived" = my own arithmetic from source numbers or from our code; assumptions are stated.
- Reliability note: pages were read through the WebFetch tool, which summarises with a small model. Equations marked "as reported" were extracted that way and are NOT yet checked against the source line by line. The one place I re-fetched verbatim to verify is the Chrono TMeasy truck parameter table (it matched). Check any number against the source before you code it.
- Our code read first: `HtsVehicleSim.h/.cpp`, `HtsVehicleSpec.h`, `Docs/DRIVING.md` (what we have: 3-ray patch, spring-damper-bumpstop, anti-roll, friction-circle tyre with a Pacejka-like lateral curve and a low-speed anchor, engine torque curve with turbo lag, 9-speed automatic, air-brake lag, exhaust brake; kinematic engine rpm = driven rpm, no per-wheel angular velocity, no real differential, no clutch inertia, no surface types).

## 0. Verdicts at a glance (opinion)

| Candidate | Licence | Useful to us | One-line verdict |
|---|---|---|---|
| RVP (Unity) | MIT code | suspension layout, surface-type friction, steering-speed curve; NOT drivetrain | Already our Unity base; weak physics model (torque is a lerp weight, "RPM" is not rpm); take 3 small ideas, leave the rest. |
| Vehicle Physics Pro (Unity, commercial) | EULA; no source in Community | best written tuning knowledge: substeps, damping ratio, differential/clutch parameter sets, inertia method | Documentation-only source; the free Community edition is limited to 4 wheels and 1 vehicle per scene, so it cannot even run a 6x4. |
| KinetiForge (UE5, C++) | MIT | closest match: UE C++, Chaos async callbacks, TMeasy-like tyre + relaxation, implicit clutch, LSD, suspension sub-steps | Best single code reference; single maintainer, no trailers, GC/thread-safety caveat that also applies to us. |
| Jolt vehicles | MIT | compact implicit engine-clutch-diff-wheel solve; impulse-style wheel/ground constraint; gearbox shift timers | Best small reference for the drivetrain numerics we lack. |
| Chrono::Vehicle | BSD-3 | TMeasy truck parameter set, Dahl low-speed blend, aligning torque (FFB), KrAZ-64431 + trailer hitch model | Best source for truck tyre numbers and a clean hitch constraint. |
| PhysX Vehicle SDK docs / Unity WheelCollider | PhysX BSD-3 (from memory, not re-read); Unity closed | stability rules (spring frequency vs step, damping ratio), sticky tyre, tractor-trailer sticky release | Best documentation of the stability rules; WheelCollider itself is not a model to copy. |
| Theory (Monster, Pacejka, brush/Fiala, relaxation) | n/a (formulas) | closed-form tyre curves, aligning torque | Fiala/TMeasy give us parameterised curves with physical meaning. |

---------------------------------------------------------------------------------------------------

## 1. Randomation Vehicle Physics (RVP), Unity, MIT

### 1.1 Architecture (facts)
- Pure MonoBehaviour system on one Rigidbody; no solver of its own. `VehicleParent` holds inputs, grounded-wheel count, an averaged ground normal ("norm" object) and a local velocity measured relative to the velocity of the surface under the wheels [R9].
- Per FixedUpdate each `Wheel` does: one raycast along the spring direction from the full-compression point; reads surface friction (GroundSurfaceInstance, TerrainSurface dominant splat type, or collider material dynamicFriction x 2, else 1.0); computes a kinematic "raw RPM" from the contact-point velocity; applies drive; computes slip; applies friction [R3].
- Wheel angular velocity is NOT a state with inertia. rawRPM = 50 * v_long / r (so "RPM" is 50 x rad/s, about 5.2 x true rpm; the author calls it a won't-fix mistake, issue #8) [R3][R13]. `currentRPM` is a nested lerp of rawRPM toward the target drive rpm, with the torque and brake terms used as lerp weights, not as N*m [R3].
- Tyre friction: forwardSlip = 0.01*(rawRPM - currentRPM)/stretch; sidewaysSlip = 0.1 * lateral contact speed (m/s)/stretch. Each axis goes through an AnimationCurve (default linear 0..1 then flat), coupled to the other axis by `slipDependence` factors, multiplied by a ground-normal curve (reduces side grip on steep ground), a compression factor (default 0.5), the surface friction, then low-pass filtered with `frictionSmoothness` (default 0.5, a per-step lerp, so frame-rate dependent); applied with AddForceAtPosition [R3].
- Suspension: spring direction from caster/side angles; "compression" c = min(targetCompression, clamp01(hitDistance/suspensionDistance)) (value 1 = fully extended); force F = springForce * (curve(1-c)^max(1,springExponent) - (1-targetCompression) - springDampening*clamp(travelVel,-1,1)), so the damper saturates at 1 m/s of travel velocity; applied along the ground normal at the wheel or contact point. No anti-roll bar in the file; optional hard-collider capsule as bump stop; "hard contact force" when no collider [R4].
- Drivetrain: `GasMotor` (torque curve on rpm/1000, default EaseInOut(0,0,8,1); `inertia` 0..0.99 is only a lerp factor), `GearboxTransmission` (per-gear ratio/minRPM/maxRPM, shiftDelay counted in physics steps, torque and rpm zeroed during a shift, auto shift by thresholds on the next gear's rpm band), `DriveForce` objects pass {rpm, torque, feedbackRPM, curve}; torque is divided among N outputs by (1/N)^driveDividePower (default 3) [R5][R6][R7][R8].
- Steering: `SteeringControl` speed curve default Linear(0 -> 1, 30 -> 0.1) on forward speed; per-step lerp `steerRate` 0.1 [R11].
- Assist: `VehicleAssist` (drift spin torque, straighten, downforce curve Linear(0,0 -> 20,1), roll-over help), all in ForceMode.Acceleration [R10].
- Trailers: `VehicleParent.towVehicle` instantiates a prefab with a Unity `Joint`, connects it to the tractor rigidbody and sets the trailer's `inputInherit` so it copies throttle/brake/steer [R9].
- Timestep: authored for 0.01 s (`TimeMaster.fixedTimeFactor = 0.01/initialFixedTime`, used to scale lerp factors) [R12].

### 1.2 What it does best (facts + opinion)
- Surface types: per-collider GroundSurfaceInstance and splat-map TerrainSurface give a friction value per surface and a surface-type id for effects [R3]. This is the one thing we lack that RVP solves in a usable way.
- Stability trick: friction is reduced with suspension compression and with ground-normal tilt (`compressionFrictionFactor`, `normalFrictionCurve`) [R3]. Opinion: cheap and relevant for 30 % grades / cross slopes.
- Speed-sensitive steering as a curve, separate from the player's input [R11].
- Raycast cost control: "wheel groups" spread the raycasts across fixed steps (author: raycasts are the most expensive part, for AI vehicles) [R13 #44].
- Tooling: inspector presets, telemetry; MIT with a PDF manual (not readable here).

### 1.3 Problems and known issues (facts, sourced)
- Author statements: package was "never meant for physically accurate simulation"; "semi-realistic" [R13 #8][R15].
- Issue #8: the "RPM" unit is wrong by design and will not be fixed. Issue #26 (open since 2017): engine power cannot be computed from a real torque curve. Issue #11: automatic box upshifts when wheels spin freely, which cuts torque, wheels slow, box downshifts, loop. Issue #12: wheels do not spin freely on low-friction surfaces because traction control is implicit in the RPM blend. #35 handbrake uncontrollable, #57 no turn-over when drifting, #1 two-wheel balance. 24 open issues; last tested Unity 2019.2.9 [R1][R13].
- Issue #44: lowering the fixed step makes the car "jump finely"; owner: stable "as large as 0.02", lower steps can cause issues "because forces are designed to scale with the timestep length" [R13 #44].
- Force-mode / lever arm: every RVP force goes through `ForceMode.Acceleration` by default (`wheelForceMode`, `suspensionForceMode`) [R9]. A Unity forum thread (Feb-May 2025) quotes Unity support: in Unity 2022 LTS and earlier `AddForceAtPosition` with Acceleration/VelocityChange converted the torque using mass instead of the inverse inertia tensor; corrected in Unity 2023 / 6, after which a raycast-suspension vehicle felt "2-3x stronger" and swayed heavily; workaround `AddForceAtPosition(force*mass, ForceMode.Impulse)` [R14]. This is a forum report (secondary), not release notes. Opinion: RVP's tuned defaults (2016-2019) therefore depend on the old, physically wrong torque scaling; this matches the "Unity trailer bug" our own `HtsVehicleSim.h` header mentions (acceleration-mode lever-arm terms).
- No anti-roll bar, no differential (only the (1/N)^3 torque split), no clutch, no wheel inertia, `GetRawRPM` is kinematic [R3][R4][R7].

### 1.4 Scale / cost
- One raycast per wheel per FixedUpdate (optionally staggered by wheel groups); step 0.01-0.02 s. No ms figures published; mobile figure from the author: 40-60 fps with five cars on a Droid Razr M [R15].

### 1.5 Licence
- Code MIT; models/textures public domain; sounds freesound mixed licences; font Apache [R1]. MIT = we may use formulas and ideas; copying code needs the copyright/licence notice.

### 1.6 Worth taking for OUR sim
1. Surface friction/type table (RVP GroundSurface / TerrainSurface idea). Our trace is `LineTraceSingleByChannel(ECC_Visibility)` in `Step_PT`; set `Params.bReturnPhysicalMaterial = true` and read `HitResult.PhysMaterial->Friction` plus a surface-type enum (KinetiForge does the same, see 3.6 item 14). RVP fallback: collider material dynamic friction x 2 (our road PhysMats would need friction authored with that convention in mind).
2. Friction attenuation on tilted ground and on compressed suspension: mu_eff = mu * ((1-k) + k*(1-compression)) * normalCurve(n.up) with default k = 0.5 [R3]. Opinion: test it only on the slope/hairpin routes; it can double-count our load-sensitivity.
3. Speed-sensitive steer scale curve (default 1 at 0, 0.1 at 30 m/s in RVP units) [R11]. We already have "full lock at walking pace, a third at 20 m/s"; keep ours, but make it a curve asset.
4. Wheel-group staggering for AI/traffic trucks (not the player).
NOT to take: acceleration-mode force scaling, the RPM definition, torque-as-lerp-weight, `driveDividePower`, per-step friction lerp (frame-rate dependent), the arcade assists, hover/burnout code.

### 1.7 Verdict
RVP is a good rigid-body-plus-raycast scaffolding but a weak physical model; keep only its surface-type idea and steering curve, never its drivetrain.

### 1.8 Sources (all accessed 2026-10-22)
- [R1] https://github.com/JustInvoke/Randomation-Vehicle-Physics (repo page; MIT; 72 commits, 24 open issues)
- [R2] https://api.github.com/repos/JustInvoke/Randomation-Vehicle-Physics/git/trees/master?recursive=1 (file list; `Assets/RVP_Manual.pdf` exists)
- [R3] https://raw.githubusercontent.com/JustInvoke/Randomation-Vehicle-Physics/master/Assets/Scripts/Drivetrain/Wheel.cs
- [R4] .../Assets/Scripts/Suspension/Suspension.cs
- [R5] .../Assets/Scripts/Drivetrain/GasMotor.cs
- [R6] .../Assets/Scripts/Drivetrain/GearboxTransmission.cs
- [R7] .../Assets/Scripts/Drivetrain/Transmission.cs
- [R8] .../Assets/Scripts/Drivetrain/DriveForce.cs
- [R9] .../Assets/Scripts/Vehicle%20Control/VehicleParent.cs
- [R10] .../Assets/Scripts/Vehicle%20Control/VehicleAssist.cs
- [R11] .../Assets/Scripts/Vehicle%20Control/SteeringControl.cs
- [R12] .../Assets/Scripts/Scene/TimeMaster.cs
- [R13] https://github.com/JustInvoke/Randomation-Vehicle-Physics/issues (list) and /issues/44, /issues/8, /issues/12, /issues/11
- [R14] https://discussions.unity.com/t/addforceatposition-physics-broken-in-unity-6/1594092 (forum report on the Unity 6 torque change)
- [R15] https://discussions.unity.com/t/randomation-vehicle-physics-2-0-now-open-source-on-github/571805 (author thread)

---------------------------------------------------------------------------------------------------

## 2. Edy's Vehicle Physics Pro (VPP), Unity, commercial

### 2.0 Premise check (facts)
- The brief said the Community edition was released "free with source". What I could read says otherwise: Community is free but limited to **4 wheels per vehicle, 1 vehicle per scene, desktop builds, Q&A support**; Professional is EUR 590 (1-20 wheels); **"Full source code" is listed under Enterprise (EUR 5,900)** [V3]. The Asset Store page for the Community edition (v1.7, 13 Aug 2025, 70.8 MB, standard Asset Store EULA) carries no description and does not say source is included [V26]. So there is no VPP code I can read; everything below is from official documentation. A 6x4 (6 wheels, 10 with duals) cannot run in Community at all.
- An older, free, WheelCollider-based "Edy's Vehicle Physics" (2010s) still has a Trac wiki; it is a different product and was not read beyond search snippets.

### 2.1 Architecture (facts, from the official docs)
- Driveline is a tree of **Blocks** hosted by a vehicle controller: engine, clutch, gearbox, differentials, torque splitter, brakes, retarder (page "Work In Progress"), steering, inertia [V1][V11][V22].
- `Block.Connection` models a physical shaft with angular momentum L, inertia I, reaction torque Tr and drive torque outTd [V11].
- Each substep runs two passes: **ComputeStateUpstream** (wheels -> engine: collect L, I, Tr, which defines the angular velocity along every shaft) then **EvaluateTorqueDownstream** (engine -> wheels: drive torque goes out; wheels compute tyre force, reaction torque and new momentum) [V11]. Example: a gear of ratio r sends L/r, I/r^2, Tr/r upstream and torque*r downstream; an open diff sums the two sides' L, I, Tr upstream and splits torque 50/50 downstream [V12].
- **Inertial blocks** (engine, wheels) are integrated: GetState -> SetSubstepState -> upstream -> downstream -> GetSubstepDerivative -> SetState; State holds L, linear momentum P, reactive momentum Lr [V11].
- **Dynamics Solver substeps** are subdivisions of Unity's physics step, per vehicle: default `solverSubsteps` = 2 (range 1-20); guidance: 1 for traffic or parked cars, 2 minimum for player vehicles, 4 for reasonable precision, 8 good, 20 maximum; 8-wheeled AWD at least 4; "at least two substeps per driven axle"; above 20 some blocks oscillate. Unity step default 0.02 s; velocity, downforce and tyre forces are computed at the Unity rate, the driveline inside the substeps (0.01 s x 10 substeps = 1000 Hz) [V6][V23]. Marketing page: substeps "for any update rate: 50, 400, 1000, 2000 Hz" and physics rates as low as 16 Hz [V2].
- Contact and suspension: `VPWheelCollider` (spring 30000 N/m, damper 1500 N*s/m, travel 0.25 m, mass 20 kg, radius 0.3 defaults); the current docs still describe it as driving Unity's WheelCollider (runtime spring/damper values are pushed to it each step), while the changelog says a "New VPP Wheel Collider" replaced Unity's in Jan 2024 and a "Scriptable Wheel Collision" and "kinematic suspension" model are in the 2026 develop branch. The docs are ambiguous on which is shipping [V5][V17]. VPP replaced PhysX's damper in 2017 ("faulty by design") and the PhysX "faked sprung mass" model in Nov 2020 [V17].
- Tyre force: **friction as a function of slip VELOCITY (m/s) at the contact patch**, applied isotropically (one friction vector against the slip vector; forward slip reduces sideways grip automatically). Curve models Flat / Linear / Smooth (default) / Parametric / Pacejka; "advanced tyre friction model providing static, adherent and sliding forces" [V4][V2]. A "Tire Friction Model 2.0" with slip ratio, slip angle and load function is listed for the 2026 develop branch [V17].
- Anti-roll bar, advanced damper (slow/fast bump and rebound), dynamic suspension (re-computes spring rate to hold ride height under cargo), progressive suspension (bump stop / leaf spring) are separate add-on components [V25][V7].
- Articulation: `VPVehicleJoint` wraps a Unity **ConfigurableJoint**; match-inertia options for bodies of very different mass [V13].

### 2.2 What it does best
- Drivetrain realism with a general topology: engine friction (frictionTorque + rotationalFriction*w + viscousFriction*w^2), engine inertia, stall, torque converter with lock curve, friction-disc clutch, 5 differential types, inter-axle and H-drive layouts for 1-4 driven axles [V9][V10][V15][V24].
- Tuning knowledge: damping-ratio bands, spring-rate rule of thumb, how to estimate engine inertia from rev-up/rev-down times, ABS parameter sets, ESC/TCS/steering aids [V6][V7][V8][V14][V16].
- Cargo: `VPDynamicSuspension` keeps average compression at a target as cargo changes, with a "truck example" of a 1 s update interval when stopped and 60 s when moving [V25]. Rolling friction with per-axle factors: "a three-axle truck with twin rear wheels might use 1, 2, 2" [V20].
- Heavy-vehicle showcase: articulated buses, Kenworth T680 tractor with trailer, wheel loader, backhoe, diesel-electric dumper; Jan 2025 added mining dumper components [V1][V17]. (I found no independent player or developer reports on heavy-vehicle feel; see 2.9.)

### 2.3 Problems and known issues (facts)
- Docs warn that very small wheel inertia hurts stability; damper ratio above 1.0 is "potentially unstable", above 1.6 "mostly unstable" (PhysX damper handling); low `tireSideDeflectionRate` resonates with lateral forces at speed; a single substep "often causes oscillating values"; wheel speeds in a locked-diff test "pursue each other" at 1-4 substeps and stay within 1-2 rpm at 10-20 [V6][V5].
- `tireImpulseRatio` (default 0.5): tyre forces applied at contact-point height induce an unwanted torque, so the impulse is scaled; "drop to 0.4 or less if heavy vehicles jitter at rest" [V23]. Opinion: this is a symptom of the same pitch/roll-at-rest problem that a contact-point force application creates in our sim (Chaos at 120 Hz).
- Vehicle joint: constraints can snap the bodies if anchors are not aligned on enable; joints break above Max Force [V13]. Dec 2022 changelog: "major improvements in the Vehicle Joint component for stability and consistency" [V17].
- Edy on Unity WheelCollider trailers (forum, search snippet, not fully read): a trailer whose centre of mass lies outside the wheel footprint is "not supported"; the inertia tensor stays default (1,1,1) if colliders are absent at enable time [V27].
- Documentation gaps: relaxation/transient tyre behaviour, load sensitivity, explicit combined-slip equations and wheel angular-velocity integration are not documented on the Tires page [V4].

### 2.4 Scale / cost
- Per-vehicle substeps 1-20; the author states no significant CPU penalty from 1 to 8 substeps and a profiler rise from 10 [V6]. Community: 4 wheels, 1 vehicle [V3]. No ms numbers published.

### 2.5 Licence
- Community: Asset Store EULA (extension asset), free [V26]. Professional/Enterprise: "Vehicle Physics Pro SDK License Agreement" (PDF not read); revenue/fund threshold EUR 200,000 forces Enterprise [V3]. Commercial = **ideas only, never copy**.

### 2.6 Worth taking (formulas, constants, design ideas)
1. **Friction vs slip velocity, with an adherent state**: default curve: mu = 0.95 below 0.5 m/s, rises to peak 1.1 at 1.5 m/s, falls to 0.8 at 4 m/s and stays; `maxAdherentSpeed` = 23/3.6 m/s fades the adherent part out; scripting defaults adherent 0.95, peak (1.5 m/s, 1.1), limit (6 m/s, 0.8) [V4]. Opinion: use this shape only for our low-speed band (our anchor blend runs 0.5-1.5 m/s) because a fixed slip-velocity peak does not scale with speed (VPP needs a "Steering Limit" aid for that, [V6]).
2. **Block-style driveline with L, I, Tr** (shaft momentum / inertia / reaction torque): the upstream/downstream pass lets one engine see the equivalent inertia of 4 driven wheels, a clutch and gear reflections. Reflection rules: I_in = I_out/r^2, torque_out = torque_in*r [V12]. Opinion: implement the fixed 6x4 topology in a small struct rather than a generic block graph.
3. **Substep rule**: >= 2 substeps per driven axle, 4+ for 8-wheelers [V6]. For a 6x4 (2 driven axles) that is >= 4 substeps of the driveline at our 1/120 s step if explicit; implicit schemes (section 4a/3) need fewer.
4. **Suspension tuning**: damping ratio realistic 0.2-0.6; spring rate rule: sprung mass/wheels*2*9.81/suspensionDistance (rest at 50 % travel); damper ~ spring/20; damper base rough value rigidbody.mass*2; natural frequency of a family car "between 5 and 10" (units not stated) [V5][V6][V7]. Derived: our rest-at-half-travel rule gives f = sqrt(g/(0.5*Travel))/(2*pi) = 1.44 Hz for Travel 0.24 m (independent of mass).
5. **Damper with slow/fast bump and rebound**: auto-populate Bump = 2/3*base, Rebound = 3/2*base; slow/fast: LowBump 2/3, HighBump 1/3, LowRebound 3/2, HighRebound 3/4 of base [V25]. We have bump 0.25 / rebound 0.4 ratio (rebound/bump 1.6, VPP uses 2.25).
6. **Progressive spring**: `minCompression` 0.7, `maxSpringRateOffset`, linearity factor (0.5 = linear); example 50,000 N/m + 10,000 offset over 50-100 % [V25]. Our bump stop is a 10x spring above Travel; a progressive start before the stop would remove the hard knock.
7. **Engine inertia from rev times**: measure rev-up/rev-down at neutral and estimate inertia and engine brake curve [V8]. Equation for us: I_e ~= integral(T_net) dt / delta_omega using our own `RevUpTime` 1.5 s and the torque curve (derived method, no number given by VPP).
8. **Clutch**: friction disc `maxTorqueTransfer` ~ 2 x engine max torque; torque capacity scales with pedal (0 -> full, 1 -> none); torque converter `lockRpm` default 2000, idle lock 4-10 % so automatics creep [V10].
9. **Differentials** (parameters/defaults): Open (no parameters); Locked; Viscous preload 0, powerStiffness/coastStiffness 0.2; Clutch pack preload 50 Nm, friction 0.4, powerAngle 45, coastAngle 80; Torque-bias preload 0, powerRatio 5, coastRatio 5 [V9].
10. **ABS**: modes Simple / MultiPosition / Continuous; trigger relative to the tyre's peak slip (offsets min 0.3 / max 1.5 m/s) or fixed slip (0.5 / 5.0 m/s); `minPressureRatio` 0.25 [V14].
11. **Brake**: `maxBrakeTorque` 2000 Nm per brake, bias 0.7, `handbrakeAxle` 0.5 = all axles for a heavy-vehicle parking brake [V14].
12. **Steering**: per-axle modes (Steerable / Ratio / Reference with a reference transform; negative ratios for the rear axle of buses), `maxSteerAngle` 35 default, Ackermann reference at the middle of the rear axle for true Ackermann, `steeringWheelRange` 600 deg default [V21].
13. **Trailer joint**: match-inertia mode for bodies of very different mass, and "do not raise the physics rate instead" [V13].
NOT to take: any VPP code (not available, commercial); `tireImpulseRatio` as a fix without understanding the cause (it hides a force-application-height problem); Community edition (4 wheels).

### 2.7 Verdict
The best documentation of how a serious Unity driveline is tuned and sub-stepped, but nothing we can run or copy; read it as a checklist.

### 2.8 Sources (all accessed 2026-10-22)
- [V1] https://vehiclephysics.com/  [V2] .../about/features/  [V3] .../about/licensing/  [V4] .../blocks/tires/  [V5] .../components/wheel-collider/
- [V6] .../advanced/misc-topics-explained/  [V7] .../advanced/how-suspensions-work/  [V8] .../advanced/configuring-realistic-vehicles/
- [V9] .../blocks/differential/  [V10] .../blocks/clutch/  [V11] .../advanced/block-reference/  [V12] .../advanced/custom-blocks/
- [V13] .../components/vehicle-joint/  [V14] .../blocks/brakes/  [V15] .../blocks/engine/  [V16] .../components/vehicle-controller/
- [V17] .../about/changelog/  [V20] .../components/vehicle-dynamics/  [V21] .../blocks/steering/  [V22] .../blocks/retarder/ (empty, WIP)
- [V23] .../advanced/vehiclebase-reference/  [V24] .../blocks/driveline/  [V25] .../components/vehicle-suspension/
- [V26] https://assetstore.unity.com/packages/tools/physics/vehiclephysics-pro-community-edition-153556
- [V27] https://forum.unity.com/threads/attach-a-trailer-to-a-truck.491743/ and https://discussions.unity.com/t/attach-a-trailer-to-a-truck/675649 (web-search snippet only)

### 2.9 What players of heavy-vehicle sims say
I could not find any. Two searches for truck/trailer experience reports with VPP returned only vendor pages. Reddit was not reachable through search and no direct fetch was attempted. **Not established.**

---------------------------------------------------------------------------------------------------

## 3. KinetiForge (UE5, C++, MIT) - github.com/myoozy/KinetiForge-Vehicle-System

### 3.1 Architecture (facts)
- UE plugin (`KinetiForge.uplugin`), C++, "modular vehicle physics ... tuned in real time", built on UE 5.3; 171 stars, 20 forks, 244 commits, 12 open issues; README also in Chinese [K1].
- Runs on **Chaos async physics callbacks** (project setting "Async Physics"; recommended step 1/90-1/120 s, never above 1/60 or below 30 Hz; the README prefers a fixed async step to sub-stepping; companion `AsyncTickPhysics` module) [K1][K14]. `VehicleDriveRuntime::Update` runs the whole vehicle from a Chaos callback; thread selection can also target the Frozen GameThread callback [K2].
- Per physics step [K2]: PreStep (axles/wheels/suspension) -> **drivetrain substeps** (input assist -> engine and output torque -> transfer case -> axles and wheels -> clutch feedback to next substep) -> PostStep (apply chassis and ground reactions, publish). Suspension is a separate stage; paired independent suspensions integrate both unsprung masses together in local substeps.
- States: per wheel angular velocity, acceleration, **transient slip (2-D)**, wheel load, slip ratio/angle, brake torque, locked/ABS flags; per strut length/velocity/virtual unsprung mass; engine angular velocity; clutch angle difference [K3][K8][K6][K10].
- Tyre: per-axis lookup tables (Fx, Fy) normalised by linear stiffness, combined slip by direction-dependent interpolation ("TMeasy-like" as the README says), relaxation length, degressive load sensitivity, camber-induced lateral drift [K1][K3].
- Contact: `FVehicleSuspensionContactBridge` does the world query with modes LineTrace, SphereTrace, BoxTrace (45 degree box), SphereTraceNoRefinement, MultiSphereTrace through `FPhysicsInterface::RaycastSingle` / `GeomSweepSingle`; if the wheel bottoms out it re-queries with a line trace; friction from the hit's `PhysMaterial` (default 1.0); applies the reaction impulse to the hit body through Chaos handles [K7].
- Force application: tyre + suspension force are turned into an impulse over the macro step (Impulse = (TireForce + normal-projected suspension force)*dt) and applied at the impact point or the hub with the lever arm from the centre of mass; angular impulse = lever x impulse [K4].
- Drivetrain: 1-D, implicit; engine model with starter, spark, injectors, turbo, stall; friction clutch with torsional spring-damper; manual/sequential/AMT/automatic logic; LSD that doubles as transfer case; basic TCS/ABS [K1][K5][K6][K10].
- Quality: 86 automation tests plus frozen baselines in `Tests/Baselines/VehicleRuntime-v1`; the "old complete vehicle backend has been removed" [K2].
- Trailers: **not mentioned** in README, maintenance guide, source list or issues [K1][K2][K13].

### 3.2 What it does best
- Tyre model with physical structure: relaxation (first-order, implicit), combined slip, load sensitivity, slip-velocity-based low-speed blend [K3].
- Drivetrain numerics: implicit clutch coupling and reflected inertia; LSD and transfer case using inertia-weighted speed matching [K5][K10].
- Suspension: real geometry (MacPherson, double wishbone, solid axle, lookup tables), unsprung mass with implicit integration at <= 1/480 s sub-steps, stability caps on spring and damper, hard bottom-out constraint, paired anti-roll solve [K8].
- Input shaping: separate apply/release rates for pedals and steering, speed-dependent steering scale, auto-hold [K11].
- Low-speed holding: constraint force instead of a stiction state, plus slope-gravity compensation for parked vehicles on a hill [K3].
- It is the only candidate that is UE C++, uses the same Chaos callback mechanism as we do, and has been tried by its maintainer on UE 5.8 (Jul 2026, issue #11) [K13].

### 3.3 Problems and known issues (facts, sourced)
- README limitations: no camber thrust; no angular momentum conservation (no bikes); unsprung mass needs 120 Hz async; "too little moment of inertia can make the vehicle fly away"; collision bodies must cover the suspension top mounts; P1-P4 electric motor and ESP are open APIs only [K1].
- Issue #11 (maintainer, 19 Jul 2026): tested on UE 5.8, "core vehicle system appears to work" without code changes; **a GC/thread-safety issue affects all tested versions**: UObjects are probably accessed from the physics-update path while GC invalidates them; stack trace does not point at KinetiForge; refactor to plain-data state planned [K13]. The maintainer's own note in the guide: the UE 5.3 world query entry and hit-component/material handling "still need UObject access" [K2]. **Directly relevant to us**: `Step_PT` calls `World->LineTraceSingleByChannel` and passes `AActor*` ignores on the physics thread.
- Issue #5 (crash on uneven terrain after minutes): cause traced to the example map's `BP_FPSCounter` using the engine's `EventAsyncPhysicsTick` node; reproduced on UE 5.3 [K13]. Issue #12 wheels raised (setup), #3 wheel collision after roll-over (title only), #16 Packed Level Actor editor crash [K13].
- Known documented issues in the guide: recorded wheel-rotation interpolation, a 1000 Hz PIE exit hang with audio, corner crashes and lost ground collision in an old example map [K2].
- Frame-rate dependence found in code: auto-clutch rpm bias is added per update without dt [K11]; `SlipVelocityTolerance` is hard-coded 0 so an anti-stick term is inactive [K3]. Single maintainer (who mentions being busy with university exams in issue #11 [K13]); no trailers; no heavy-truck data.

### 3.4 Scale / cost
- 120 Hz async physics recommended (90-120 Hz range); suspension sub-steps = ceil(dt/(1/480)) (4 at 1/120 s); drivetrain and tyre run in internal physical sub-steps (count not read). No ms figures published; the guide says to measure with Unreal Insights scopes before adding caches [K1][K2][K8].

### 3.5 Licence
- MIT (LICENSE file, README, source header copyright 2026 Zhengyi Miao) [K1][K8]. We may use ideas and formulas; copying code needs the notice.

### 3.6 Worth taking (formulas, constants, design) - "as reported", verify against source
1. **Slip ratio** kappa = (w*R - Vx)*grounded / max(|Vx|, |w*R|, 1) (the "1" keeps it bounded at walking speed) [K3].
2. **Slip angle with low-speed blend**: SA = lerp(-deg(Vy), deg(asin(-Vy/|V|)), a), a = clamp(map(|V|^2, 0.01..0.1 -> 0..1)) [K3].
3. **Transient (relaxation) slip, implicit**: S_next = (S + v_slip*dt/sigma) / (1 + |V|*dt/sigma), |V| floored at 0.1 m/s, sigma = RelaxationLength per axis; the angle channel is atan(S)/(pi/2) [K3]. Opinion: gives smooth steering build-up and removes high-frequency tyre buzz at 1/120 s; sigma for a truck tyre is of order 0.3-1 m (a tyre-test paper plots relaxation length of an all-steel 275/70R22.5 truck tyre on a 0-1.1 m axis; exact values not confirmed, see 4d).
4. **Wheel spin with a clamp that cannot reverse relative slip**: T_max = |dw*I/dt + T_drive| (+tolerance); T_f = clamp(R*Fx_last, +-T_max); w += dt/I*(T_drive - T_f); brake in a second stage opposing spin; lock if sign flips and brake torque > 0 [K3].
5. **Constraint force instead of stiction**: F_stop = -(Vx*M_long/dt + T_drive/R + F_ground); F_brake = clamp(F_stop, +-T_brake/R); lateral: F_lat = V_slip_lat*M_lat/dt, with effective mass m_eff(d) = 1/(1/m + (r x d)^T I^-1 (r x d)) and scaled by load [K3][K8]. This is the same idea as our anchor, expressed through effective mass.
6. **Slope compensation for parked vehicles**: G_y = LatDir.z*F_n; G_x = clamp(LongDir.z*F_n, +-T_brake/R) when locked [K3]. Relevant to the 30 % grade standing start.
7. **Load sensitivity**: Norm = m_static*g; L = Load/Norm; b = (1-S)/(2+2S) with S = WheelLoadInfluenceFactor; Grip = mu*L/(1+b*L)*Norm (degressive; S = 1 is linear) [K3]. Compare ours: mu*(1-k*(N/N0-1)), clamp 0.5-1.3.
8. **Combined slip**: n = |S| (.) K; w = (1-b, b) (.) (1/MaxFx, 1/MaxFy); d = normalise(n (.) w); Fx = MaxFx*lerp(FxLUT(|kappa|), FxLUT(SlipInput.x)*d.x, interference); same for Fy [K3].
9. **ABS**: predict w_pred = w + a*dt; kappa_pred = (w_pred*R - Vx)/max(...); active only if enabled, brake demanded, |Vx| > ActivationSpeed, |kappa_pred| > OptimalSlip and kappa_pred*Vx < 0; factor = clamp(1 - (|kappa_pred| - OptimalSlip)*Sensitivity, 0, 1) on brake torque [K3]. TCS: factor ~ 1 - (avg|slip| - Optimal)*Sensitivity applied to axle drive torque [K9].
10. **Suspension numerics**: caps MaxSpring = 4*m_eff/dt^2 and MaxDamping = m_eff/dt; implicit strut update v_new = v*/(1 + c*dt/m_u + k*dt^2/m_u) with v* = v + F_static/m_u*dt, damper branch chosen from the predicted velocity; unsprung mass = wheel inertia equivalent (2*I/R^2) + hub/brake mass; ground limit interpolated linearly across the step and treated as a constraint [K8]. Anti-roll bar solved jointly for left and right (paired 2x2 implicit with an active-set over free / bump-stopped / ground-limited cases) [K8].
11. **Clutch** (friction-clutch mode): T_cap = T_engine,max*Capacity; lock = clamp(gearSelected - pedal, 0, 1); I_r = I_g*I_e/(I_g+I_e); k_s = series(k_shaft, k_clutch); c = zeta*2*sqrt(k_s*I_r); T = (k_s*theta + (k_s*dt + c)*s)/(1 + (k_s*dt + c)*dt/I_r), s = w_engine - w_gearbox, clamp to +-T_cap; if saturated theta is not advanced; else theta += s*dt; theta *= lock. Fluid-coupling and hard-lock modes: T = c_v*s/(1 + c_v*dt/I_r) and T = s*I_r/dt, both clamped [K10]. Gear path: T_out = T_in*ratio*eta; I_refl = I_out/ratio^2 [K10].
12. **LSD / transfer case**: T_open = 0.5*G*T_in; lock ratio lambda = DriveLock if T_open*w_avg >= 0 else CoastLock; I_red = I_L*I_R/(I_L+I_R); T_transfer = lambda*I_red*(w_L - w_R)/dt; T_L = T_open - T_transfer, T_R = T_open + T_transfer. Axle level: w_lock = sum(I_i*w_i)/sum(I_i); bias_i = lambda*I_i*(w_lock - w_i)/dt; the biases sum to exactly 0 [K5]. Opinion: this is the cleanest way to turn our "grip-shared" torque into a real diff once each wheel has an angular velocity.
13. **Engine**: dw = dt/J*(T_ind - T_load + T_starter); T_ind = theta*(T_fric + T_max*LUT(rpm)) with a 32-point LUT; friction T_fric = T_start + k_f*|rpm| + k_p*|rpm|*(1-theta) (the pumping term is the engine brake); turbo: spool target = clamp(rpm/FullBoostRpm)*theta, boost = spool^2 mapped to max pressure, torque x (1 + P*eta), anti-lag option; rev limiter by a spark-cut timer [K6]. Compare ours: `Friction` + `Exhaust` with no inertia.
14. **Contact queries**: sphere-sweep with refinement and box sweeps handle kerbs and holes better than one ray; bottom-out falls back to a line trace; friction from `UPhysicalMaterial::Friction` (default 1.0) with combine modes Constant / Average (default) / Multiply / Min / Max against the tyre's own multiplier [K7][K3]. Opinion: a swept sphere of tyre radius and half-width could replace our 3-ray mean; measure cost first.
15. **Input shaping**: `InterpAxis` = FInterpConstantTo with separate apply and release rates (X, Y); steering scale curve of |Vx|; response curve; rev-match throttle during shifts (`+= dt*5/ShiftDelay`, clamped) [K11]. A steering wheel gets the separate centring rate and a direct-input bypass.
NOT to take: the generic `Async` scheduling/ownership layer (heavy, built around Blueprint dependencies); geometry solvers for suspension types a KrAZ does not have (MacPherson, wishbone; trucks use leaf springs and rigid axles); the explicit per-step `SlipVelocityTolerance = 0` pattern; UObject access from the physics callback as written.

### 3.7 Verdict
The closest working example of what we are building (UE C++, Chaos async, per-wheel state, implicit drivetrain); read it as the primary code reference, but do not depend on it: single maintainer, no trailers, GC-safety caveat.

### 3.8 Sources (all accessed 2026-10-22)
- [K1] https://github.com/myoozy/KinetiForge-Vehicle-System
- [K2] https://raw.githubusercontent.com/myoozy/KinetiForge-Vehicle-System/main/Docs/RuntimeMaintenance.md
- [K3] .../Source/KinetiForge/Private/VehicleWheelSolver.cpp  [K4] .../VehicleWheelPhysics.cpp  [K5] .../VehicleDifferentialSolver.cpp
- [K6] .../VehicleEngineSolver.cpp  [K7] .../VehicleSuspensionContactBridge.cpp  [K8] .../VehicleSuspensionSolver.cpp  [K9] .../VehicleAxleSolver.cpp
- [K10] .../VehicleTransmissionSolver.cpp  [K11] .../VehicleInputSolver.cpp  [K12] .../VehiclePhysicsStep.cpp
- [K13] https://github.com/myoozy/KinetiForge-Vehicle-System/issues (list) and /issues/11, /issues/5, /issues/12
- [K14] https://api.github.com/repos/myoozy/KinetiForge-Vehicle-System/git/trees/main?recursive=1 (file list; `Source/AsyncTickPhysics`, `Source/KinetiForge`, `Docs/`)

---------------------------------------------------------------------------------------------------

## 4. Other relevant systems (four picked)

### 4a. Jolt Physics vehicles (C++, MIT)

#### 4a.1 Architecture (facts)
- `VehicleConstraint` = a constraint on the chassis body. Per step [J6]: pre-step callback -> controller `PreCollide` (steer) -> **wheel traces** by a `VehicleCollisionTester` (ray, sphere cast or cylinder cast; full test only every n steps per wheel with `(step + wheelIndex) % n == 0`, predicted contact in between) -> anti-roll impulses -> controller `PostCollide` (drivetrain) -> then the constraint solver: suspension spring (push-only soft constraint), max-up (bump stop, rigid + Baumgarte), longitudinal and lateral friction parts, pitch/roll limit.
- Suspension spring is a soft constraint in frequency/damping form: m_eff = 1/(1/m + (r x up)^T I^-1 (r x up)); k = m_eff*w^2; c = 2*m_eff*zeta*w, w = 2*pi*f; divided by cos(incline) with a floor of 0.1; defaults f = 1.5 Hz, zeta = 0.5, travel 0.3-0.5 m, wheel radius 0.3 [J6][J7].
- `WheeledVehicleController` is "largely based on" Marco Monster's article [J2]. Wheels have angular velocity with inertia (default 0.9 kg*m^2) and damping (0.2), brake torque 1500 Nm, handbrake 4000 Nm [J2].
- Slip ratio |w*r - v_L|/max(1e-3, |v_L|); slip angle acos(|v_L|/|v|); friction from piecewise-linear curves (long default (0,0),(0.06,1.2),(0.2,1.0); lateral (0,0),(3,1.2),(20,1.0) degrees); tyre max impulse = friction * suspension impulse via a user callback; longitudinal and lateral impulses clamped independently (a box), not a circle [J1][J2].
- **Drivetrain solved implicitly** each step: clutch torque tc = S*(w_e - sum(R_j*w_j)/N), S = clutchFriction*clutchStrength (default 10); engine I_e*dw_e/dt = T_E - tc; wheel i: I_i*dw_i/dt = T_i + R_i*F_i*tc; implicit Euler gives a dense (N+1)x(N+1) linear system solved by Gaussian elimination; the previous frame's ground impulse is estimated into the wheel torque and removed afterwards [J1].
- Differentials: any number, each with ratio and torque split; LSD blend alpha = min((w_max/w_min - 1)/(K - 1), 1), `mDifferentialLimitedSlipRatio` default 1.4 (FLT_MAX = open) [J1][J2][J8].
- Engine: max torque 500, min/max rpm 1000/6000, inertia 0.5, damping 0.2; T = throttle*Tmax*curve(rpm/maxRpm) [J3]. Transmission defaults: 5 gears (2.66, 1.78, 1.3, 1.0, 0.74), switch 0.5 s, clutch release 0.3 s, latency 0.5 s, shift up 4000 rpm, down 2000 rpm [J4].
- Tracked and motorcycle controllers exist (not read). No trailer/articulation support was found in the vehicle code or in a web search [J9].

#### 4a.2 What it does best
- A compact, tested, readable way to couple engine, clutch, differentials and wheel spin without explicit-Euler instability.
- Wheel-speed matching as a clamped impulse: desired w = v_long/R; impulse = (w - w_des)*I/R clamped to +-F_max (accumulated); wheel w -= dlambda*R/I [J1]. Brake lock: tau_lock = |w|*I/dt; if brake torque > tau_lock the wheel is set to 0 and the excess becomes a brake impulse (tau_b - tau_lock)*dt/R, else torque -sign(w)*tau_b [J1].
- Gearbox timing: during a shift clutch friction 0; then a linear ramp 0 -> 1 over the release time; shift lockout (latency) starts only after full engagement; neutral and reverse chosen by input sign; shifts up only if `canShiftUp = !wheelsSlipping && rpm >= old_rpm` with `wheelsSlipping` = a driven wheel has no contact or slip > 0.1 [J1][J5].

#### 4a.3 Problems and known issues
- A jMonkeyEngine user's tuning guide (single car, no truck): the default friction curves flatten too early and the box clamp blocks drifting; the automatic clutch overrode friction and locked wheels after shifts; the clutch could not overcome drag at top speed until it was made bidirectional; shared Ackermann-less steering lost grip at low speed; stiff anti-roll (20,000) destabilised the car at 60 Hz with 1 collision substep, 2 substeps fixed it; weight-transfer figures disagreed with real braking [J9]. Documentation lists lateral slip in degrees although it is radians internally [J9].
- Jolt's GitHub issue list could not be loaded (page error), so open vehicle issues are not reviewed [J10].
- No heavy-truck or trailer data anywhere I could read.

#### 4a.4 Scale / cost
- No ms numbers. Cost control: staggered collision tests and predicted contacts [J6]; the guide above used 60-240 Hz with 1-2 collision substeps [J9].

#### 4a.5 Licence
- MIT (SPDX header in the files I read) [J2][J3].

#### 4a.6 Worth taking
1. The implicit engine-clutch-wheel system (4a.1) for our 6x4: unknowns = engine w_e + 4 driven wheels (5x5 system); the right-hand side includes estimated ground reaction torques; solve per substep. With open differentials the clutch sees the AVERAGE wheel speed (`avg_omega = |sum w/n * G_diff|`) [J1].
2. Brake-lock and ground-impulse clamp formulas (above).
3. LSD alpha formula (default K = 1.4; I would start trucks at an open axle diff with a lockable inter-axle diff).
4. Gearbox timers and the slip-gated upshift; our `AutoShift` already skips upshifts on a slipping clutch but has no wheelspin gate.
5. Suspension frequency/damping soft-constraint form with m_eff and incline correction; hard max-up constraint with position correction.
6. Staggered collision tests with predicted contacts for traffic.
NOT to take: the box friction clamp (circle/ellipse is better for combined slip), the car defaults, anything based on Jolt's constraint solver or rigid-body units.

#### 4a.7 Verdict
Best small reference for drivetrain and wheel-ground numerics; no help with trailers or heavy-truck parameters.

#### 4a.8 Sources (all accessed 2026-10-22)
- [J1] https://raw.githubusercontent.com/jrouwe/JoltPhysics/master/Jolt/Physics/Vehicle/WheeledVehicleController.cpp  [J2] .../WheeledVehicleController.h
- [J3] .../VehicleEngine.h  [J4] .../VehicleTransmission.h  [J5] .../VehicleTransmission.cpp  [J6] .../VehicleConstraint.cpp  [J7] .../Wheel.h  [J8] .../VehicleDifferential.cpp
- [J9] https://hub.jmonkeyengine.org/t/jolt-vehicle-tuning-guide/49569 (third-party tuning guide)
- [J10] https://jrouwe.github.io/JoltPhysics/ (design doc: the "Vehicles" text was not in the part the fetch returned) and https://github.com/jrouwe/JoltPhysics/issues (failed to load)

---

### 4b. Project Chrono::Vehicle (C++, BSD-3)

#### 4b.1 Architecture (facts)
- A multibody dynamics library; vehicles are assemblies of templates: chassis, suspension, steering, driveline, powertrain, tyres, brakes, terrain, driver [C1]. Not a real-time game loop.
- Tyre models: rigid, **TMeasy** (Georg Rill; truck and passenger parameter sets), Pacejka 89 / **Pac02** (TIR files), **Fiala** (brush model with transient slip states), TMsimple, FEA tyres [C2]. Handling tyres have no collision geometry, only terrain height, normal and friction; an "envelope" contact (Sui and Hershey) for uneven roads [C2].
- Powertrain: simple, map-based and shafts-based engines; automatic/manual transmissions with shift points, latency and a torque converter (capacity factor and torque ratio vs speed ratio); shafts-based coupling via 1-D shaft elements [C3].
- Drivelines: 4WD/2WD shafts-based (planetary differentials, clutches for locking), simple 4WD (constant split + Torsen-like bias), **X-wheel kinematic driveline for multi-axle heavy trucks** (equal share per driven axle, Torsen-like bias per axle) [C4][C9].
- Heavy models: KrAZ 64431 (6x4 tractor, toe-bar leaf front, two leaf rear; **3-axle semi-trailer "connected through a hitch"**), MAN Kat 1 5/7/10 t (all-wheel drive, coil solid axles), FMTV MTV 5 t 6x4 with balancer-beam bogie [C5].
- Hitch: `ChChassisConnectorHitch` is a passive **spherical joint** (`ChLinkLockSpherical`) at the rear chassis's front connector point (three translations locked, rotation free) [C8].

#### 4b.2 What it does best
- Published truck tyre parameter sets and their derivation; transient tyre force with documented low-speed handling; validated steady-state cornering comparisons (Pac02/TMsimple/TMeasy vs KRC data) [C2][C6].

#### 4b.3 Problems and known issues
- Docs: TMeasy basic has "no belt dynamics and no dynamic parking torque"; Fiala "should not be used for serious vehicle handling simulations"; Pac02 lacks inflation-pressure and large-camber terms [C2].
- In the Fiala source the transient state is algebraic (no relaxation ODE) and the stand-still algorithm mentioned in the header is not implemented in that file [C7].
- Chrono's own cost/real-time figures were not read.

#### 4b.4 Scale / cost
- Not found for game use.

#### 4b.5 Licence
- BSD 3-Clause, "Copyright (c) 2016, Project Chrono Development Team" [C10]. Ideas and formulas free; code only with the notice.

#### 4b.6 Worth taking (verified table; the rest as reported)
1. **TMeasy truck parameter set (GuessTruck80Par, section ratio 80 %, mu0 = 0.8), verbatim from source** [C6]:
   - pn = 0.5*tyreLoad*(p_use/p_li)^0.8 (nominal load = half the tyre's rated load), pn_max = 3.5*pn, vertical stiffness CZ = load/(0.16*sectionHeight), vertical damping DZ = 2*zeta*sqrt(CZ*m_tyre), rolling resistance coefficient 0.015.
   - Longitudinal (value at pn / value at 2*pn; forces are x pn or x 2pn): initial slope dfx0 17.7764 / 14.5301; peak force fxm 0.89965 / 0.77751; peak slip sxm 0.10811 / 0.12389; sliding force fxs 0.46183 / 0.42349; sliding slip sxs 0.66667 / 0.66667.
   - Lateral: dfy0 7.4013 / 6.8505; fym 0.75876 / 0.72628; sym 0.33167 / 0.33216; fys 0.68276 / 0.65319; sys 1.0296 / 1.0296.
   - Aligning torque: nL0 0.178 / 0.19; sq0 0.36484 / 0.36538; sqe 1.0296 / 1.0296.
   - Interpretation (derived): peak mu_x = 0.90 at nominal load, 0.78 at double load (13 % load sensitivity); peak mu_y 0.76 / 0.73 (4 %); initial lateral slope 7.4 x load per unit slip (rad); peak lateral at s_y = 0.33 (18 degrees); peak longitudinal slip 10.8 %.
   - The passenger-car set (GuessPassCar70Par) differs mainly in dfy0 (15.98 vs 7.40) and sym (0.149 vs 0.332) [C6].
2. **TMeasy curve** (as reported): d_f,loc = max(2*f_m/s_m, d_f0); adhesion branch f = d_f,loc*s_m*s_n/(1 + (s_n + p)*s_n) with s_n = s/s_m, p = d_f,loc*s_m/f_m - 2; sliding branch f = f_s for s > s_s; between, two parabolas (or a cubic fallback) [C6].
3. **Combined slip by direction**: s_c = sqrt(s_x^2 + s_y^2), cos a = s_x/s_c, sin a = s_y/s_c; each curve parameter is the hypot of its two axis values weighted by cos/sin (d_f0 = hypot(dfx0*cos a, dfy0*sin a); f_m = mu_scale*hypot(fxm*cos a, fym*sin a); same for s_m, f_s, s_s); then Fx = f*cos a, Fy = f*sin a [C6]. mu_scale = mu_road/mu0 with mu_road clamped to 0.1-1.0.
4. **Slip definitions**: R_eff = (2*R_unloaded + r_stat)/3; v_sx = v_x - w*R_eff; s_x = -v_sx/(R_eff*|w| + 0.01), s_y = -v_sy/(...) [C6].
5. **Low-speed blend**: below 1 m/s the tyre uses a Dahl/Coulomb bristle model; blend factor = sine-step of v_x from 1.0 to 3.0 m/s [C6]. Bristle state: z_dot = v_s - sigma0*z*|v_s|/f_c, f_c = Fz*mu_scale; force = -(sigma0*z + sigma1*z_dot), clipped to the friction circle; BDF1 or trapezoidal integration. Opinion: this is the textbook form of our "patch anchor" (spring + damper to an anchor point, blended out 0.5-1.5 m/s); Chrono blends later and with a velocity-dependent friction state.
6. **Aligning torque for force feedback**: P_len = 2*sqrt(R_unloaded*deflection); M_z = -F_y*P_len*n_to; the pneumatic-trail fraction n_to starts at nL0 = 0.178 of the patch length at zero slip, reaches zero near s_y = sq0 (0.365), goes slightly negative and is cut to 0 at s_y >= sqe (1.03); active only above 1 m/s (as reported) [C6]. Fiala gives the same quantity in closed form: M_z = U*Fz*width*(1-H)*H^3*sign(alpha) [C7]. Opinion: this is what we need for steering-wheel FFB (pneumatic trail), not a gameplay assist.
7. **Fiala brush model** (closed form, parameters c_slip N/slip, c_alpha N/rad, u_max, u_min): SsA = min(1, sqrt(kappa^2 + tan^2 alpha)); U = u_max - (u_max - u_min)*SsA, then U *= mu/mu0; S_crit = |U*Fz/(2*c_slip)|, alpha_crit = atan(3*U*Fz/c_alpha); Fx = c_slip*kappa for |kappa| < S_crit else sign*(U*Fz - (U*Fz)^2/(4*|kappa|*c_slip)); H = 1 - c_alpha*|tan alpha|/(3*U*Fz); Fy = -U*Fz*(1 - H^3)*sign(alpha) for |alpha| <= alpha_crit else -U*Fz*sign(alpha) [C7]. Rolling resistance torque smoothed by a sine step of |v_x| over 0.125-0.5 m/s [C7].
8. **Multi-axle driveline**: X-wheel driveline splits the driveshaft torque equally over driven axles (alpha = 1/N_axles) and applies a Torsen-like bias per axle: bias ratio 1 below a small wheel-speed difference, rising linearly to `max_bias` (example 2.0); slow wheel gets alpha = bias/(1+bias) of the axle torque; the driveshaft speed fed back is the mean of the axle mean speeds [C9][C4].
9. **Hitch**: spherical joint at the rear chassis's front connector (three rotations free) is how Chrono models the KrAZ semi-trailer [C8][C5]. Opinion: a real fifth wheel also allows roll/pitch of the plate within limits; a spherical joint plus a roll-stiffness term is the usual simplification.
NOT to take: the shaft/solver infrastructure (ChSystem), FEA tyres, the `Synchronize` loop structure; Fiala as the handling tyre (the docs themselves advise against it).

#### 4b.7 Verdict
The best numerical source for truck tyre parameters and FFB-grade aligning torque, plus a clean hitch idea; the library itself is not a runtime candidate.

#### 4b.8 Sources (all accessed 2026-10-22)
- [C1] https://api.projectchrono.org/manual_vehicle.html  [C2] .../wheeled_tire.html  [C3] .../vehicle_powertrain.html  [C4] .../wheeled_driveline.html  [C5] .../vehicle_models.html
- [C6] https://raw.githubusercontent.com/projectchrono/chrono/main/src/chrono_vehicle/wheeled_vehicle/tire/ChTMeasyTire.cpp (GuessTruck80Par re-fetched verbatim)
- [C7] .../tire/ChFialaTire.cpp  [C8] .../src/chrono_vehicle/chassis/ChChassisConnectorHitch.cpp  [C9] .../wheeled_vehicle/driveline/ChSimpleDrivelineXWD.cpp
- [C10] https://raw.githubusercontent.com/projectchrono/chrono/main/LICENSE

---

### 4c. PhysX Vehicle SDK documentation and Unity WheelCollider

#### 4c.1 Architecture (facts)
- PhysX 5.1 Vehicle SDK: components + component sequences; **substep groups** run the stiff parts several times per update; the vehicle is a set of sprung masses equal to one rigid body; one scene query per suspension per frame; tyre force = linear terms (longStiff, latStiffX/Y, camberStiff) then limited by load x friction, with a friction-vs-slip graph of three points; a **sticky tyre** state replaces the tyre force by velocity constraints when both speeds stay under thresholds for a time [P1].
- Unity WheelCollider: one raycast per wheel (PhysX), slip-based friction computed separately from the engine's materials, friction curve with extremumSlip/Value and asymptoteSlip/Value (defaults 0.2/0.4 for extremum slip, 1 for value, 0.5/0.8 and 0.75/0.5 for asymptote, stiffness 1); the ground PhysicsMaterial does NOT affect wheels [P2][P3][P4].

#### 4c.2 What it does best
- The clearest written stability rules (below) and a documented answer for tractor-trailer chains.

#### 4c.3 Problems and known issues
- WheelCollider: steps and drops "pop" because only the ray centre sees the geometry; ground must be smooth [P4]. VPP's author calls PhysX dampers "faulty by design" [V17].
- PhysX doc troubleshooting: jitter when the spring's natural frequency is too high for the timestep; vehicle never leaves 1st gear when the autobox latency is shorter than the shift time; slowing unnaturally when longitudinal slip oscillates between + and -: substep near zero speed or set a minimum passive slip denominator; for large masses check the default peak torque (car-sized) [P1].

#### 4c.4 Scale / cost
- Not given.

#### 4c.5 Licence
- PhysX SDK: BSD-3 (from memory; licence text not read this session). Unity WheelCollider: closed, ideas only.

#### 4c.6 Worth taking
1. **Stability rule**: stiffness = f_n^2*m_sprung; alpha = sqrt(m_sprung/stiffness)/dt = number of updates per spring oscillation, **keep alpha > 5**; damping ratio = c/(2*sqrt(k*m)); suggested 0.8-1.2 for stable play (VPP says realistic 0.2-0.6). Derived for ours: alpha = 1/(w*dt) = 13 at 1/120 s and 6.6 at 1/60 s for the 1.44 Hz default; so our spring is safe at 1/120 s, marginal at 1/60.
2. **Sticky tyre thresholds**: with small timesteps or substeps set both sticky thresholds to 0 so tyre forces always apply [P1]. Opinion: same conclusion as our anchor design: at 1/120 s the force path is fine and only a small blend zone is needed.
3. **Tractor-trailer sticky release**: when one vehicle in a chain accelerates, release the sticky constraints on all (`PxVehicleAccelerationIntentCompute`, `PxVehicleTireStickyStateReset`), with a one-step latency unless update order is changed [P1]. For us: release the trailer's low-speed anchors whenever the tractor's throttle/brake intent says go.
4. **Autobox**: latency must be well above the switch time; accelerator is disconnected during a shift [P1].
5. **Low-speed wheel angle blend**: threshold speed below which the integrated wheel rotation angle blends toward rolling speed (visual spin) [P1].
6. **Force application point**: above the wheel centre, below the centre of mass; too low overloads the inner wheel [P1].
7. **Wheel MOI**: 0.5*m*r^2 [P1]; wheel damping rate sensible in (0.25, 2).
8. **Differential**: multi-wheel diff with any torque split; torque ratios must sum to 1; LSD follows the ratios until a slip limit, then shifts to the slower wheel [P1].
NOT to take: WheelCollider itself (single ray, material-independent friction, popping on steps); PhysX car-sized default numbers.

#### 4c.7 Verdict
Read the Vehicle SDK guide as the rulebook for stability numbers and chain behaviour; WheelCollider is the model we are replacing.

#### 4c.8 Sources (all accessed 2026-10-22)
- [P1] https://nvidia-omniverse.github.io/PhysX/physx/5.1.3/docs/Vehicles.html (two reads, to the end)
- [P2] https://docs.unity3d.com/ScriptReference/WheelFrictionCurve.html  [P3] .../ScriptReference/WheelCollider.html  [P4] https://docs.unity3d.com/Manual/wheel-colliders-introduction.html

---

### 4d. Theory sources for a game-grade tyre

#### 4d.1 Facts
- Marco Monster, "Car Physics for Games" (v1.9, 2003): F_drive = T_engine*x_g*x_d*eta/R_w with eta = 0.7 "typical"; drag F = -C_drag*v*|v| with C_drag = 0.5*Cd*A*rho; rolling resistance F = -C_rr*v with C_rr ~ 30*C_drag (author doubts it); weight transfer W_f = (c/L)*W - (h/L)*M*a; wheel rotation either from speed or by integrating angular acceleration = torque/inertia; slip ratio SR = (w*R - Vlong)/|Vlong|, force peaks near 6 % slip; lateral force linear F = C_a*alpha at small angles, peak near 3 degrees in his example; friction limit mu*W (1.0 street, up to 1.5 racing); recommends a small step with Euler and warns of blow-up; recommends Pacejka's Magic Formula for better tyres [T1]. He does not discuss anti-roll bars or a friction circle [T1].
- Pacejka Magic Formula: y = D*sin(C*atan(B*x - E*(B*x - atan(B*x)))), 10-20 coefficients per tyre fitted to test data, from Pacejka "Tyre and Vehicle Dynamics" 3rd ed. p. 165 [T2]. (Wikipedia does not define B, C, D, E; the usual names stiffness, shape, peak, curvature are from outside this source.)
- Relaxation length: rolling distance for the lateral force to reach 63 % of steady state; measured values for an all-steel 275/70R22.5 truck tyre depend on load (10, 20, 30 kN) and slip angle with the plotted axis spanning 0-1.1 m; exact values not confirmed [T3]. The first-order single-contact-point model uses sigma = lateral (cornering) stiffness / lateral carcass stiffness, order of the contact-patch length (0.3-1 m for trucks, from general knowledge, NOT confirmed by a source I read).
- Brush / Fiala and TMeasy closed forms are in 4b.6.

#### 4d.2 Worth taking for OUR tyre (derived comparison)
- Our lateral curve: F_y = mu*N*sin(C*atan(B*alpha)) with B = 10, C = 1.6: initial slope B*C = 16 x mu*N per rad (12.8 x N at mu 0.8); peak where C*atan(B*alpha) = pi/2, i.e. alpha_peak = tan(pi/(2C))/B = 0.150 rad = 8.6 degrees. The tooltip in `HtsVehicleSpec.h` and the unused `PeakSlip` in `HtsVehicleSim.cpp` say atan(tan(pi/2C))/B, which equals (pi/2C)/B = 0.098 rad: a documentation bug (the numbers in the code are right, the formula text is not).
- Compare TMeasy truck: initial slope 7.4 x N per rad (s_y is about tan(alpha) for a rolling wheel), peak at s_y = 0.33 (18 degrees), peak mu_y 0.76. Derived: ours is 12.8/7.4 = 1.7x stiffer and saturates at about half the angle. Matching the TMeasy slope with C = 1.6 and mu = 0.8 needs B*C*0.8 = 7.4, i.e. B = 5.8, which moves the peak to tan(pi/3.2)/5.8 = 0.258 rad = 14.8 degrees. **[Opinion]** a loaded 20 t truck on a 3.6 m hairpin lives in the saturated region, so a softer B (about 5.8) is worth testing against real braking/cornering data; the TMeasy set comes from one tyre dataset (Pacejka book) and is not a measurement of a KrAZ tyre.
- Stiffness problem of an explicit wheel-spin integrator (derived, assumptions: wheel inertia 10 kg*m^2 guess, R 0.548 m, F_z 30 kN, TMeasy slope C = 17.8*F_z): the slip loop rate is R^2*C/(I*v) ~ 16,000/v per second; explicit Euler is stable only when rate*dt < 2, i.e. v > 67 m/s at dt = 1/120. So adding a per-wheel w state with a force proportional to slip MUST be integrated implicitly or as a clamped constraint (what Jolt, KinetiForge, PhysX and Chrono all do). A relaxation state (sigma/v time constant) lowers the stiffness but creates a 20-30 Hz oscillator at 10 m/s with the same assumptions, again needing implicit treatment.

#### 4d.3 Sources (all accessed 2026-10-22)
- [T1] https://rsms.me/etc/car-physics/ (mirror of Monster's article; the asawicki.info mirror returned a bot check)
- [T2] https://en.wikipedia.org/wiki/Hans_B._Pacejka  [T3] web search results on relaxation length including Luty truck-tyre measurements (yadda.icm.edu.pl, "Influence of the Tire Relaxation on the Simulation Results"; not opened)

---------------------------------------------------------------------------------------------------

## 5. Comparison with our HtsVehicleSim

What we have (read from code): ray-based contact patch with 3 rays; suspension spring sized for static load at half travel, damper by ratio of critical, bump stop 10x spring, anti-roll as fraction of spring rate; tyre = friction circle on mu*N with lateral curve mu*N*sin(C*atan(B*alpha)) at speed and a spring-damper "anchor" below 1.5 m/s; longitudinal force is demand-based (drive force shared by grip, brake as hold capacity, lock at 95 % of mu*N), not slip-based; engine rpm is kinematic when the clutch is "engaged" (driven rpm), engine torque curve with turbo lag; torque to wheels shared by grip (a "perfect" locked differential); wheel spin is for visuals only; auto box with interlocks; air-brake lag; exhaust brake.

| Capability | Ours | RVP | VPP | KinetiForge | Jolt | Chrono | PhysX SDK |
|---|---|---|---|---|---|---|---|
| Per-wheel angular velocity with inertia | no | no (kinematic RPM) | yes (inertial blocks, substeps) | yes (implicit, clamp) | yes (implicit with engine) | yes (shafts) | yes |
| Real differential (open / LSD / locked) | grip-share only | none ((1/N)^3 split) | open, locked, viscous, clutch pack, Torsen, torque splitter, H-drive, inter-axle | LSD with drive/coast lock, transfer case | LSD blend (K 1.4) per differential | Torsen-like bias, planetary shafts | multi-wheel + LSD, any split |
| Clutch + engine inertia | no | no | friction disc, torque converter, inertia, stall | torsional spring-damper, implicit; stall; starter | implicit clutch strength 10 | shafts + torque converter maps | clutch strength, engine MOI |
| Slip-ratio tyre (wheelspin, lock, ABS from slip) | no (demand-based) | pseudo (rpm blend) | slip-velocity friction | yes (TMeasy-like) | slip curves | TMeasy / Pac02 / Fiala | yes |
| Tyre relaxation / transient | no (anchor only) | friction lerp (crude) | optional side deflection | yes, implicit | no | TMeasy, Pac02 yes | no |
| Surface types / friction by material | no | yes (ground + terrain surface) | ground-materials component | PhysMaterial friction, 5 combine modes | per-body friction | terrain friction scale | friction pairs |
| Load sensitivity | linear k=0.1 | no | no (documented) | degressive formula | none | built into TMeasy (13 % per doubling) | via graph |
| Aligning torque (FFB) | no | no | wheel-device support only | no | no | yes (TMeasy, Fiala) | no |
| Suspension numerics | explicit damper from finite-difference velocity | spring curve, clamped damper | WheelCollider based; advanced damper, progressive, dynamic | implicit, unsprung mass, caps | soft constraint, max-up constraint | multibody | alpha > 5 rule |
| Anti-roll | yes (fraction of spring rate) | no | yes | yes (paired solve) | yes (impulse) | yes | yes |
| ABS / TCS / ESC | bABS flag only | no | all three | ABS + TCS | user code | no | no |
| Trailer / fifth wheel | own pawn + kingpin load | Joint + input inheritance | ConfigurableJoint + inertia match | none | none | spherical hitch (KrAZ trailer) | sticky release chain |
| Low-speed holding | anchor | none | adherent friction + rolling static | constraint force + slope compensation | impulse clamp | Dahl blend 1-3 m/s | sticky tyre |
| Steering feel inputs | speed-scaled steer | speed curve | steering help / limit | apply/release rates + curve | none | driver models | filter by speed |
| Fit for a UE truck sim (opinion) | n/a | low | docs only | high (UE C++) but single maintainer | medium (drivetrain only) | medium (numbers only) | medium (rules) |

**[Opinion] suggested reference mix** (the brief asked to pick 2-3 reference systems for this side):
1. **KinetiForge** as the structural reference (UE C++ on the Chaos callback, per-wheel state, relaxation, implicit clutch/LSD, suspension caps and sub-steps, constraint-style low-speed holding, input shaping).
2. **Jolt** for the compact implicit engine-clutch-differential-wheel solve and the gearbox timer/slip-gate logic; it is the shortest path from our kinematic rpm to a real drivetrain.
3. **Chrono TMeasy (truck set) + Fiala aligning torque** for the tyre numbers and FFB; use VPP and PhysX documentation as tuning checklists, and RVP only for the surface-type idea.

**[Opinion] order of change** (smallest risk first): (a) surface friction from PhysMats; (b) soft implicit damper + caps + progressive bump stop; (c) per-wheel w state with the clamped-impulse ground constraint (Jolt/KinetiForge pattern), keeping our anchor for standing; (d) implicit engine-clutch solve with open/locked/LSD differentials (inter-axle first); (e) relaxation and TMeasy-style combined curve with truck parameters; (f) aligning torque into the FFB path; (g) ABS/TCS built on slip.

Items from our own code worth a second look because the libraries disagree with it (facts from code, opinions marked):
- `HtsVehicleSim.cpp:309` damper velocity = finite difference of the 3-ray mean compression; KinetiForge caps damping at m_eff/dt and integrates the damper implicitly; PhysX wants alpha > 5. Ours satisfies alpha, but the finite-difference velocity inherits any ray noise (3-ray mean helps). **[Opinion]** low risk today at 1/120 s.
- Tyre forces are applied at the contact patch (`AddForceAt(Total, Wh.Point)`), which makes pitch/roll torque F*h about a 1.15-1.8 m centre-of-mass height. VPP scales tyre impulses by `tireImpulseRatio` 0.5 (0.4 for heavy vehicles that jitter at rest) for exactly this reason; PhysX recommends applying tyre force above the wheel centre and below the centre of mass; Jolt documents contact-point application as "more accurate ... but less stable" than a fixed point [V23][P1][J7]. **[Opinion]** watch for pitch/roll twitch at rest on a 30 % grade; if it appears, move the application height rather than scale forces.
- Our physics-thread world queries (`LineTraceSingleByChannel`, `AddIgnoredActor`) match the pattern KinetiForge's maintainer flags as a GC/thread-safety risk [K13][K2]. **[Opinion]** worth a defensive review (cache ignore list as plain data, no UObject deref in the callback after setup).

---------------------------------------------------------------------------------------------------

## 6. What I could not read

- **RVP manual** (`Assets/RVP_Manual.pdf`, 255 KB): fetched as compressed binary; not extractable with the allowed tools (no scripts run). Project-settings and trailer-setup guidance from the manual is therefore missing. Unity forum posts about RVP trucks/trailers: not found.
- **VPP source and Pro/Enterprise documents**: no source available (Enterprise only). The VPP "SDK License Agreement" PDF, the Components "Ground Materials" page, the Vehicle Base reference beyond solver settings, the torque-splitter and other-blocks pages were not read. Several formulas in the VPP pages (friction maximum force, suspension rate formulas, aero force) did not survive extraction. **No independent player or developer reports for heavy-vehicle feel** (two searches, nothing relevant; Reddit not reachable via search; no direct fetch attempted). The Unity forum VPP threads were not opened.
- **VPP tyre internals**: relaxation, load sensitivity and combined-slip behaviour are undocumented on the public Tires page; the 2026 "Tire Friction Model 2.0" has only a changelog line.
- **KinetiForge**: README read only as summarised; tyre/suspension config structs and their default values (RelaxationLength, MaxFx, WheelLoadInfluenceFactor, Stroke, spring, damper) were not found (headers in separate files not fetched); `VehicleSuspensionSolver.cpp` (87 KB) read through a summary; commit dates and release history not shown; no performance figures. The source files were read through a summarising fetch, so equations are "as reported".
- **Jolt**: the "Vehicles" section of the design document (not in the returned text), the Doxygen classes, `VehicleEngine.cpp`, the collision-tester source, the tracked/motorcycle controllers, and the GitHub issue list (failed to load). No data on heavy trucks or trailers.
- **Chrono**: `ChTMeasyTire.h` (relaxation state equations, `InterpQ`/`InterpL` load interpolation), the Pac02 implementation, the KrAZ model data files and tyre JSON, the real-time/performance figures, and the transient-state theory pages were not read. The TMeasy truck parameter table WAS verified verbatim; the curve/combined-slip equations are "as reported".
- **PhysX**: licence file not re-read (BSD-3 from memory); the "tuning heavy vehicles" section does not exist in the docs; clutch accuracy and gearbox parameter tables read only partly.
- **Theory**: Brian Beckman's "Physics of Racing" (miata.net mirror returned 403) and Pacejka's book were not read; Monster's slip-angle equations are images in the source and were not captured; the asawicki.info mirror returned a bot check (the rsms.me mirror was used). A typical truck relaxation-length value and the formula sigma = C_alpha/C_y are NOT confirmed by a source I read.
- Search limits: 14 web searches were used (limit 30); Reddit and most forums were not directly fetched.
