# Unity driving -> Unreal: values and what was done (2026-10-24, producer: "do everything like our Unity project for driving")

Source of the Unity numbers: a read-only extraction of the frozen Unity project (`D:\HimalayanTruckSim`, `TruckController.cs`, the RVP suspension, `heavy_kraz250.asset`, `Docs/*`), with file and line for every row, kept in `scratch/unity_driving_numbers.md` (outside the repo). "derived" = arithmetic from file values. The Unity suspension and tyre side forces are in `ForceMode.Acceleration` (mass independent, with a lever-arm quirk: pitch response 7-8 times too strong, roll 0.7 times), so their raw numbers do not port by value: the behaviour is ported by measurement (`Tests/VehicleCore/Test_Feel.cpp`). Engine, gearbox, brakes are in real units and port 1:1.

| Item | Unity | Unreal before | Unreal now | Why / state |
|---|---|---|---|---|
| Mass empty | 10,851 kg (kerb 10.5 t + 330 l fuel + 75 kg) | 12,700 kg | 12,700 kg | the real KrAZ-250 kerb of the proof sprint, kept |
| Centre of mass height | 1.2 m empty, 1.65 m loaded | 1.25 / 1.65 | same | equal |
| Inertia | tensor of 5 solid boxes: I/m pitch 7.7, yaw 7.2, roll 1.64 (derived) | Chaos from the two welded boxes | Chaos from the boxes plus the low shapes | not measured in the engine yet (open) |
| Angular damping | 0.05 | 0.15 | 0.4 | a hit rotates the truck, the suspension and this settle it |
| Max angular velocity | 50 rad/s | 400 deg/s | 120 deg/s | a hit cannot roll the truck faster |
| Max depenetration speed | 10 m/s (never a launch there: kinematic traffic) | engine default | 1.5 m/s | eases the body out of a wall |
| Physics step | 0.01 s (100 Hz; 0.02 limit-cycled the explicit damper) | 1/120 s substep | same | equal in effect |
| Suspension travel | 0.28 m, all wheels | 0.22 front, 0.24 tandem | 0.28 (FeelTravel) | long travel |
| Spring | 1 g at half travel over 6 wheels, exponent 2 | static load at half travel, linear | same | natural frequency about 1.3 Hz here (Unity derived 1.9 Hz) |
| Damping | one term, ratio about 0.58 (derived) | 0.25 bump / 0.40 rebound | 0.45 / 0.60 | settles in 0.6 s with under 3 cm undershoot (test) |
| Anti-roll bars | none | 0.8 front, 0.6 tandem | 0.2 times that | body rolls 2.3 degrees at 0.3 g from the springs; the sway layer adds the rest |
| Bump stop | `hardContactForce` 8 (30 launched the truck: 9 hops in 10 s) | 10 x spring beyond the travel, no cap | capped at 5 x static load, ledges over 0.10 m rejected, launch speed capped at 2 m/s | root cause of "hit = fly", see DRIVING.md |
| Collision shapes | 6 V-HACD hulls, floored 0.5 m over the wheel bottoms | body and cab boxes 0.95 m over the road | plus bumpers and side skirts from 0.40 m | wheels are rays, so low obstacles need body shapes |
| Traffic contact | kinematic until the closing speed along the normal passes 3 m/s, then an inelastic wreck sharing the momentum by mass (friction 0.3 / 0.4, bounce 0) | traffic has no collision | unchanged | OPEN for the traffic session: the contact model of the traffic core |
| Body / cab sway | eye only: 1.6 Hz, ratio 0.35, 0.5 / 0.4 degrees per m/s2, limits 3 degrees | none | whole body mesh and the eye: 1.3 Hz, ratio 0.45, 0.8 pitch / 0.55 roll degrees per m/s2, limit 4 | heavier than the Unity eye on purpose |
| Steering ramp, return | keyboard 1.1 s to full lock, 0.7 s back | 0.55 s, 0.31 s | 1.1 s, 0.69 s | gamepad stick not ramped |
| Steering lag | RVP steerRate 0.05: about 0.2 s | none | 0.2 s on the road wheels | |
| Steering lock at speed | 0.45 at 36 km/h, 0.24 at 72 km/h | 0.55, 0.23 | same | equal |
| Steering wheel | 450 degrees at full lock, follows the road wheels | static | follows (450 degrees) | pivot and axis from the mesh bounds; direction not yet seen in the editor |
| Engine | 240 hp / 883 Nm at 1300, idle 650, redline 2500 | 400 hp / 1570 Nm (YaMZ-7511 class), idle 600, redline 2200 | same | the proof-sprint engine is kept on purpose (marked UE: in the catalogue) |
| Gears | 9: 12.65 .. 1.00, final 4.3 | 9: 11.2 .. 0.75, final 5.11 | same | kept with the engine |
| Gear change | 1.1 s without drive | 0.6 s | 0.9 s | a slower box; 1.1 s is for the lane drive to judge (hill starts) |
| Service brake | 0.45 g, 0.45 s build-up, no ABS | 0.40 g, 0.5 s | same | open: 0.45 g would match the Unity 60 to 0 in 35-45 m |
| Engine start | OFF at spawn; E (tap) starts, 1.3 s of starter loop, catch at 1.25 x idle; again = off | always running | OFF at spawn; E starts: 1.5 s starter loop, then the note blips above the idle; again = off | the HUD says ENGINE OFF - press E |
| Gear sound | one clip (qubodup 157451, 0.6 s) at every shift, volume 0.63, no pitch variation; air puff 0.35 on gear to gear | clunk + air hiss of the producer drop, loud | the same clip, 0.28 on a manual shift, 0.07 on an automatic one, pitch 0.9 .. 1.1 each time, engine note dip / blip | air puff on shifts not used |
| Keys | E engine; Left Shift / Left Ctrl gears; B / ; ' engine brake; Space parking brake | E gear up, Q gear down, K engine | E engine; wheel and `.` `,` gears; K and Q free | the producer's order |

Not found in the Unity project (so nothing to copy): anti-roll bars, separate bump and rebound damping, unsprung wheel mass, a velocity clamp or ignore-layer rule for crashes, brake squeal and creak sounds, any 0-60 / top speed / 60-0 number for the KrAZ.
