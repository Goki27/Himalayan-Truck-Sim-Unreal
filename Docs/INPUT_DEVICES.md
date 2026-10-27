# Input devices: wheels, pedals, shifters, pads, force feedback (2026-10-27)

The producer's question: "our game will support driving wheels, all remotes, everything, right?"
The honest answer in one table (state of the code on 2026-10-27; **no wheel, pedal box, shifter or force feedback hardware was available on the development machine, so everything that touches a real device is simulated only**):

| Device | How it reaches the game | State |
|---|---|---|
| Keyboard, mouse | engine keys, `HtsVeh::Bindings()` table | works, tested for a long time |
| Xbox 360 / One / Series pad, Steam Deck as a pad (XInput, or Steam Input's virtual pad) | engine XInput, `Gamepad_*` keys, same table | works; rumble code written (`PlayDynamicForceFeedback`), **not felt on a real pad** |
| PlayStation DualShock 4 / DualSense, Switch Pro pad, other USB pads | DirectInput (`HtsDevN_*` keys), pressed-to-bind; with Steam Input they arrive as an Xbox pad and use the row above | simulated only; no rumble and no adaptive triggers on this path (they need Steam Input or a vendor layer) |
| USB steering wheel, DirectInput type (many makers, any model that Windows lists as a game controller) | DirectInput 8 -> `HtsDevN_Axis/Btn/Hat` keys -> mapper -> `DriveFrame` | steering axis, calibration, lock-to-lock, capture: simulated only |
| Wheel force feedback (constant force = self-aligning torque, spring, damper, road + engine vibration, kerb / impact jolts) | DirectInput effects (`Input/HtsDirectInput.cpp`) | model fully tested; **the DirectInput effect calls are compiled, not run against a real wheel** |
| Pedal sets (2 or 3 pedals, also the clutch), combined-pedal wheels | axes of a DirectInput device, press-to-bind, per-axis calibration | simulated only |
| H-pattern shifter, sequential shifter, paddles, handbrake, button boxes, flight sticks | buttons / hats / axes of a DirectInput device | simulated only |
| Wheels that only work with the maker's own driver or PC mode (Logitech G HUB, Thrustmaster driver, Fanatec / Moza software) | Windows must list the wheel as a game controller; the maker's driver installed and the wheel in its PC mode | **needs the producer's hardware test**; if the driver hides force feedback from DirectInput the wheel steers but has no force (the screen says so) |
| Maker SDKs: Logitech G SDK, Thrustmaster, Fanatec, Moza SDK (rev lights, displays, vendor-only effects, vendor-only force feedback) | not integrated | **needs a vendor layer that cannot be downloaded or shipped now** (licences and downloads are out of scope); the game works without it |
| Unreal's own plugins `GameInput` (beta, racing-wheel keys) and `RawInput` (deprecated in 5.8) | not used | their key names are still offered by "press the control" if the plugin is switched on |

## How it is built
- `Source/HimalayanTruckSim/Input/Core/` plain C++ (no Unreal): axis calibration (`HtsInpAxis`), "press the control" capture (`HtsInpCapture`), device slots and key names (`HtsInpSlots`), the saved profile and the device database (`HtsInpProfile`), wheel steering (`HtsInpSteer`), H-pattern / range / splitter shifter (`HtsInpShifter`), force feedback model (`HtsInpFfb`), the mapper that makes one `DriveFrame` per tick (`HtsInpMapper`).
- `Input/HtsDirectInput.*` Windows DirectInput 8 (devices, hot-plug, XInput pads filtered out, force feedback effects), `Input/HtsInputDevices.*` the subsystem (`UHtsInputDevices`): finds devices every 1.5 s, publishes every control as an engine key, runs capture and calibration, saves `Saved/Config/HtsDevices.json`, and gives the pawn the frame.
- Every control of every device is an engine key: `HtsDev0_Axis1` ... `HtsDev0_Btn128`, `HtsDev0_Hat1_Up`. The ordinary key rebinding (Controls > Keys), the pawn's key polling and Enhanced Input therefore see wheel buttons like keyboard keys. Four device slots; a device keeps its slot while unplugged (`HtsDev0_*` stays valid after a replug).
- `Data/Input/device_profiles.json`: defaults by vendor / product id (wheels get their steering axis and rotation range by themselves; **the ids were written from memory of public USB lists and are unverified**: a wrong id only means the generic row of the kind is used). The player sees only "Steering wheel (USB)", "Pedals (USB)", "Game controller (USB)": no brand name. `Data/Input/input_strings.json` holds the texts of the Devices screen (en + hi, to be merged into `Data/Ui/strings.json`).

## What the player can do (Controls > Devices)
1. Plug the device in: it appears (a toast "{0} connected"); a wheel is bound for steering by itself.
2. **Press the pedal you want** for each of throttle, brake, clutch, handbrake (or move the control for steering): the capture watches every axis, learns the resting value and answers with the one that moved most and held; an axis that jitters on its own is never chosen; a pedal that reads +1 at rest is reversed by itself.
3. Calibrate: press and release (or turn lock to lock); the range is found from values two frames in a row reached (a one-frame glitch does not stretch it); then dead zone, "counts as full at", curve, invert; combined pedals (throttle and brake on one axis) are a role of their own.
4. Wheel: rotation of the wheel itself (90 - 2520 degrees, set from the database) and the turn that gives full road-wheel lock (180 - 1080, default 900); speed sensitivity is **off** for wheels by default and uses the keyboard curve (full lock at walking pace, a third at 20 m/s) when switched on; no key ramp is applied to a wheel (`bSteerAbsolute`).
5. Shifter (bound control by control with `BindShifter` / `UnbindShifter`; a control that has another job is refused): gates 1..N, reverse, range switch, splitter; gear number = (range x gates + gate - 1) x splitter steps + split + 1 (4 gates + range + splitter = 16 gears). The lever is read like switches: nothing pressed = neutral, two gates at once = neutral and a warning, a gate must be stable for two frames (switch chatter). The gear request goes to the driveline only while lever and truck disagree (repeated every 0.2 s) and, in Pure real, only while the clutch is down. *Shortcut:* a 9-speed box with a crawler gear is set up as 5 gates + range; its gears above 9 are refused by the driveline.
6. Force feedback: strength, steering weight, road, engine, kerbs, impacts, damping, centring spring, reverse direction, force limit; "reset this device to default"; the force model is `HtsInpFfb`.

## Force feedback: what is sent and the safety
- Constant force = self-aligning torque of the front tyres (`VehicleOut::SelfAligningNm`, sign checked: a right turn pushes the wheel back to the left), normalised with a reference torque of 1500 N m (**design value, tune with a real wheel**) and a soft saturation; plus jolts (impact, kerb, alternating side) that die out in about half a second. Spring (centring) fades out with speed, damper, two sine vibrations (road: 15 - 60 Hz with speed and roughness; engine: three firings per revolution, 20 - 60 Hz).
- Safety, all in the core so every sink has it: the clamp of the constant force is at most **0.9** of the motor and the player cannot raise it; slew limit 15 per second (a full reversal takes 0.13 s, the wheel is never kicked from side to side in one frame); NaN / infinity = zero force; a frame longer than 0.25 s (hitch, loading) cuts the force; paused = zero; the subsystem stops every effect when the pawn has not updated for 0.25 s and when the window loses focus; effects are stopped and the device reset when the game quits.
- Pad vibration: heavy motor = road + brake lock + impacts, light motor = engine + road; follows Settings > Controls > vibration.
- Non-force-feedback wheels use their own mechanical spring: the game applies no software centring to a device that has no motor.

## Hot-plug and two devices at once
- A device that appears gets a slot and its defaults once; one that disappears keeps its slot and its bindings; a lost axis fades to neutral at 4 per second (no snap), a toast is raised once, and the keyboard takes over that role (`bHasX` false). A wheel + a pedal box + a keyboard work together; throttle / brake / clutch of the keyboard and the device are merged with `Merge()` (the larger value; a held steering key beats the wheel).
- Four slots: a fifth device is ignored with a log line.

## Tests (2026-10-27)
- Unit + integration, pure C++, no Unreal: `Tests\InputCore\run_tests.bat` (`HTS_ASAN=1` for the address sanitizer, `--scale N` for more random runs): **103 tests, 237 762 checks, all pass; ASAN at scale 5: 1 162 716 checks clean.** Files: Axis (calibration, jitter, NaN, learner), Capture, Slots, SteerShifter, Ffb, Roughness, Profile (JSON round trip, hostile files, fuzz, device database, no brand in any name), Mapper (hot-plug, NaN storm, shifter requests, merge, random hostile desks), Strings (the en + hi table).
- Editor integration: automation test `Hts.Input.Devices` (AutomationTestToolset > RunTests "Hts.Input"; private copy: `claude_temp/scripts/input_editor.sh`): a simulated wheel + shifter + pedal box go through the real path (device keys injected into a real `APlayerController` / `UPlayerInput` in a transient world, capture, calibration, mapper, force feedback). **Passes.** It does not run a real device and does not exercise an Enhanced Input mapping context (it proves the keys exist, are analogue / button as they should be and carry the values; Enhanced Input maps from those keys).
- Builds: game target and editor target (unity build) of the private copy compile and link with the main tree's current sources; one-translation-unit compile of `Input/Core` clean.

### What was attacked, and how it broke
| Attack | What broke | Fix / regression test |
|---|---|---|
| Mutation: slew limit 15 -> 1500 | the slew test used the constant itself and still passed | the test now pins 15 per second (`Ffb_SlewLimitNeverKicksTheWheel`) |
| Mutation: lost-axis fade x100 | caught by two mapper tests | (kept) |
| Test wheel + UPlayerInput without a world | engine assert `World` in `PlayerInput.cpp` | the automation test builds a transient world and a real player controller |
| Held pedal injected only when it changed | the engine accumulates analogue keys per frame: a steady pedal read 0 | analogue keys are injected every frame while non-zero (`UHtsInputDevices::TickNow`) |
| NaN / infinity on any axis, reversed or zero-width range, jitter, glitch spike while calibrating | none after the first version, kept as tests | `Axis_*`, `Mapper_NaNStorm*` |
| Pedal box pulled out mid-shift, wheel pulled out in a bend, replug, fifth device | none: fade at 4 per second, one toast, same slot back, fifth ignored | `Mapper_Unplugged*`, `Mapper_Replug*`, automation test step 8 |
| Shifter: chatter, two gates, lever vanishes | none: debounced, neutral + warning, the truck keeps its gear | `Shifter_*`, `Mapper_Shifter*` |
| 400 randomly damaged settings files, 20 000 junk roles, 5000-deep JSON, 100 kB strings | none: defaults + a capped list of sentences; the result is always a valid file without duplicate controls | `Profile_Fuzzed*`, `Profile_HugeAndHostileText` |
| Force: NaN torque, 0.6 s hitch, pause, settings above the limits, random everything | none: zero force, clamp 0.9, slew limit | `Ffb_*` (60 random runs x 300 steps) |
| Not testable here | a wheel that does not report force feedback to DirectInput, a driver that renumbers axes, focus loss with effects running, a real pad's rumble | listed in the producer's test below |

## What the producer should test (he owns a PC; hardware list asked)
1. Plug in the wheel + pedals; Controls > Devices shows "Steering wheel (USB)"; turn the wheel: the live bar follows; press each pedal for its role; calibrate.
2. Drive: steering lock to lock, no jitter at rest, pedals reach 0 and 100 %; clutch pedal in Pure real; if there is an H-shifter, every gear and reverse.
3. Force feedback: strength 30 %, then 70 %: a right turn must pull the wheel back to the left, not push it into the turn; hold the wheel loosely at 100 % strength first.
4. Pull the USB plug while driving: the truck must not jerk; the keyboard takes over; replug and everything returns without a restart.
5. Pad: rumble on a rough road and under brake lock.
6. Tell which maker software is installed (G HUB, Thrustmaster, Fanatec, Moza): it decides whether force feedback reaches DirectInput.
