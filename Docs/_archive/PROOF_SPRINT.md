# Unreal proof sprint (2026-10-18 to 2026-10-21)

Gate agreed 2026-10-18 (Plan 1). Unity numbers come from the Unity project's `Docs/BENCHMARKS.md` (section 2b
and 6) and its proof logs; every Unreal number needs a log or a frame under `Docs/Benchmarks/<date>_<topic>/`.
A hard fail on any gate row means back to Unity.

## Gate
| # | Row | Unity today (reference) | Unreal | Proof | Verdict |
|---|---|---|---|---|---|
| a1 | Standing still: no body chatter | pitch rate 0.00 deg/s parked (after the 0.01 s step fix); 25 Hz shimmer before | | | |
| a2 | Driving: smooth camera | camera speed change 0.02 m/s per frame, angular chatter 0.2 deg/s per step | | | |
| a3 | 6x4 tractor + loaded trailer climbs an 8 % hairpin | CT680 empty, W held on 8 %: gears 2-9, lowest 24.5 km/h; KrAZ 24.9 t: lowest 14.2 km/h, no stall | | | |
| a4 | Trailer follows through hairpins | test 22: 40 s autopilot, up to 27.5 km/h: max roll 5.3 deg, relative pitch <= 2.7 deg, compression mean 0.50 / min 0.25, 7 airborne wheel frames of 2004 | | | |
| a5 | Brakes downhill, holds on a slope | parked in neutral on 9 % holds; Space releases and it rolls back; air lag, exhaust brake, fade modelled | | | |
| b | Agent loop: edit C++ -> compile -> play -> screenshot | Unity RunCommand: seconds per C# check, ~1 min per domain reload | function-body edit: Live Coding 14-24 s + rebuild 1,500 roads 1 s + viewport capture ~3 s = ~20-30 s; new class / header: editor close + Build.bat 15 s + restart ~15 s = ~1 min | 2026-10-18 HtsRoad winding and skirt fixes (log in this chat's work, captures in Docs/Benchmarks/2026-10-18_kumaon_v1) | PASS |
| c | Dusk + rain hairpin >= 60 fps, 1080p High, this laptop (RTX PRO 4000 16 GB) | 69 fps (Unity URP, no RT) | | | |
| d | Side-by-side shot clearly beats Unity | Unity 4K marketing renders (`Docs/Website/renders_4k`) | | | |

## Physics approach (decided 2026-10-18)
Existing tools checked: Chaos Vehicles (built in, Experimental: FWD/RWD/AWD only, no hitch, needs a skeletal mesh per
truck, heavy trucks reported sliding), Chaos Modular Vehicle (no differential/tyre/trailer docs), KinetiForge (MIT, needs
the producer's OK to download), R-Tune / Advanced Vehicle System (paid; the copies in `D:\HimalayanTruckSim_UE\assets`
are cracked and are never used).
Decision: our own C++ vehicle sim, the same split as the Unity game (RVP did suspension and side grip, TruckController
the drivetrain), but in real units with forces only (no acceleration-mode lever-arm bug):
- runs inside the Chaos solver on every physics substep (a `TSimCallbackObject`, the pattern Chaos Vehicles uses), so
  the 120 Hz step is ours, not the frame rate's;
- per wheel: ray/sphere trace, spring + damper sized from the static load (half travel at rest, any load), bump stop;
- tyres: slip-angle side force with load sensitivity and a low-speed stick term (no creep or shimmer at rest);
- drivetrain ported from Unity `TruckController.cs` (torque curve, 13 gears, clutch slip, governor, traction limit,
  air brakes with apply lag, exhaust brake, parking brake, static hold), auto gearbox first in a simple form;
- trailer: the same wheel sim without an engine, joined at the kingpin by a physics constraint (fifth wheel: position
  locked, yaw free to +-85 deg, pitch +-15 deg, roll +-3 deg).
Chaos Vehicles stays available as the fallback if the custom sim fails the gate.

## Log
- 2026-10-18 19:40: sprint started in the new Unreal chat. Editor + remote tooling working (handover from the HimalyanTruck
  session). Local git with LFS created (no GitHub remote: needs the producer's OK).
- 2026-10-18 20:00-20:45: producer re-prioritised: level + roads before physics, full Kumaon map with all six
  districts (Docs/KUMAON_MAP.md). Physics core is written and compiles but is parked. Agent loop measured (row b).
