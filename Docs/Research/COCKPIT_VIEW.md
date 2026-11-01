# Cockpit view (cab view, key 1): research, numbers, decision D-COCK1

Producer, 1 Nov 2026, play test of the 1:1 corridor in the cab view:
> "the cockpit view of ETS or SnowRunner is better: it gives a much better idea of the overall road; here I don't get much idea of the road. Why is our cockpit view not that enjoyable?"

His two shots:
- (a) at a hairpin, the windscreen faces the rock cut, and the road turning left is hidden behind the A-pillar and the dashboard;
- (b) on a bend, the bonnet, wiper and dash cover the lower third, the road is a band in the middle, and two big flags sit in the view.

## 1. What the sources say

Every row is a source read on 1 Nov 2026 (web pages only, nothing downloaded). Where a number is a community value or a design value, it says so.

| Topic | Finding | Source | Quality |
|---|---|---|---|
| ETS2 / ATS interior FOV | The SCS config `g_fov` is a VERTICAL field of view. The default is 50 deg vertical, which is about 79 deg horizontal at 16:9. Players who want realism use 50-60. | [west-games ATS FOV calculator](https://west-games.com/ats-fov-calculator/); [Steam ETS2 thread](https://steamcommunity.com/app/227300/discussions/0/2259060348511941361/?l=german) | community |
| SCS cabin camera definition | `camera_fov: 70`, `head_offset: (2.15, 0.18, 0.0)`, mouse limits 150/390 deg, `mouse_up_down_default: -20`, and a shake animation (`shake_anim_scale` 0.0008-0.01). The units of the default look are not documented. | [gist sk-zk, cabin_basic.sii](https://gist.github.com/sk-zk/2bde423b52b06af632266a4d1dc6dfdf) | game data, units unclear |
| ETS2 / ATS head physics | Options > Gameplay > Camera: "physical camera movement" (the head shakes and bumps), "physical movement factor" and "interior camera horizon locking factor" (how much the head keeps level against the cab's roll and pitch). | [r/trucksim thread](https://redlib.hbubli.cc/r/trucksim/comments/1kf3ldh/how_to_disable_autostabilizing_camera_which); [ATS Steam thread](https://steamcommunity.com/app/270880/discussions/0/4039230885223222908) | community |
| ETS2 look presets | Look-left / look-up presets in degrees (a camera mod moved "left window" from 70 to 80 deg). The player turns the head with keys or an axis. | [Steam Workshop changelog 3003629942](https://steamcommunity.com/sharedfiles/filedetails/changelog/3003629942) | community |
| ETS2 smooth head turning | The "Smooth Interior Camera" mod (auto-centring, smooth rotation) was popular enough that SCS took its features into game version 1.53. | [hry-sic on GitHub](https://github.com/Hary309/hry-sic) | primary (the mod's page) |
| Look into turns (BeamNG) | The "LookAhead" interior-camera mod turns the view into curves from the steering input, with the sensitivity scaled by speed. Rated 4.59/5 from 87 ratings. The author stopped it because BeamNG added a native version. Complaints: "nauseating" (1 review), stutter (1). | [LookAhead Interior Camera](https://beamng.com/resources/lookahead-interior-camera.2593/) | primary (mod page + reviews) |
| SnowRunner cockpit | A first-person view with modelled interiors and working mirrors. Players ask for a key to lean out of the window because they cannot see "the path/road ahead" and the front wheels on narrow tracks. Per-truck mods move the camera forward or to the wheel because the plate or bonnet blocks the view. | [Focus: interior view](https://community.focus-entmt.com/focus-entertainment/snowrunner/tutorials/4-game-tutorials/12-gameplay/36-interior-view/54-snowrunner-interior-view); [idea 15930, lean out](https://community.focus-entmt.com/focus-entertainment/snowrunner/ideas/15930-specified-keybind-for-leaning-out-the-window); [M925 mod](https://www.mudrunnermods.com/?p=63528) | primary + community |
| Where drivers look in bends | Drivers look at the TANGENT POINT, the inside edge of the bend where the road turns away. Its direction relative to the heading gives the curvature of the road ahead. Gaze leads steering by about 0.8 s. The model is debated (drivers also look at points on the future path near it), but the gaze still goes into the bend. | Land & Lee 1994, Nature 369 ([nature.com](https://www.nature.com/articles/369742a0)); Lappi and others, review ([PMC3425540](https://pmc.ncbi.nlm.nih.gov/articles/PMC3425540)) | primary |
| Head tilt in bends | Drivers tilt the head INTO the curve (toward its centre). Passengers sway out, passively (r² 0.3-0.7 against the lateral force). The size of the tilt was not readable without the full text. | Zikovitz & Harris 1999, Ergonomics 42(5) 740-746 ([TRID record](https://trid.trb.org/View/501298)) | primary (abstract) |
| Truck driver eye height | Design value 2.33 m (7.6 ft) above the road, since the 2001 Green Book; it was 2.45 m (8 ft) before. Large trucks range 1.80-2.40 m. | AASHTO Green Book, via [Indiana DOT memo 2002](https://secure.in.gov/dot/div/contracts/standards/memos/deleted/2002/0207-pc.pdf) and [MnDOT sight-distance notes](https://www.dot.state.mn.us/context-sensitive-solutions/pdf/2010/9-sight.pdf) | standard (secondary) |
| Front blind zone of bonneted trucks | Conventional (bonneted) cabs see worse ahead than cab-overs. All ten visibility-related start-from-stop crashes in the Massachusetts study were conventional cabs. The Volpe fleet study found front blind zones over 10 ft (3 m). The often-quoted "about 20 ft (6 m)" comes from law-firm pages. | [Together for Safer Roads (Volpe)](https://togetherforsaferroads.org/our-work/direct-vision-star-rating-system/); Massachusetts direct vision report (403 on fetch: quoted via the search summary only) | mixed: 6 m is NOT a primary number |
| Indian bonneted trucks (Tata SE / LPK, Ashok Leyland Comet) | No published eye height or front blind distance was found. | the searches of 1 Nov | gap: a risk |

What players praise in cockpit views (ETS2, BeamNG, SnowRunner threads above):
- the head moves smoothly;
- the head turns into curves (BeamNG's mod, then the native version);
- a field of view that is not fish-eye;
- the road visible over the dash.

What they hate:
- views that "snap";
- the camera blocked by the plate, bonnet or pillar on narrow tracks (SnowRunner);
- motion that makes them sick (one LookAhead review);
- a camera that does not re-centre.

## 2. Our view against them, in numbers

The truck is the Tahr (Kraz250 model, right-hand drive). The cab view runs at 16:9 with a horizontal FOV of 89 deg, which is 57.9 deg vertical.

| | Before (27 Oct rule) | After (D-COCK1) | How measured |
|---|---|---|---|
| Eye in the cab (x fwd, y right, z up, m) | (1.87, 0.55, 2.43): 0.93 m back along the column, then lowered until the hub showed at 93 % of the picture | (2.03, 0.55, 2.45): 0.45 m behind and 0.42 m above the hub, which is the model's own driver eye (Loc_CamEye) | log of 30 Oct / `EyeFromWheel` |
| Head pitch | -8 deg | -5 deg | code |
| Horizon in the picture (from the top) | 37 % | 42 % | `ScreenYFraction` |
| Lowest visible road line (windscreen base / dash), deg below horizontal | 13.9 (frame read: the wiper line at 59 % of the height) | about 17-19 (estimate: the cowl 16 cm nearer); measured by `hts.CabSight` in the after run | frame `ghat2_cab` (30 Oct) / pending log |
| Near road on flat ground, from the eye | 9.8 m (about 7.3 m past the front) | about 7-8 m (estimate) | `NearRoadM` |
| Road share of the picture height | 22 % (37 % to 59 %) | about 29 % (estimate) | `RoadShareOfHeight` |
| Cab (dash, wiper, wheel) share of the picture | 41 % | about 29 % (estimate) | as above |
| Head yaw in the hairpin above Kosi (R 10.6 m) | 6.9 deg (a quarter of the road wheel angle, at most 12), and only when the setting was ON (default OFF) | 21.5 deg toward the inside, default ON | `LookAheadTargetYawDeg` |
| Where the tangent point of that hairpin shows | 35.8 deg to the left of the heading: 29 deg off the view centre, behind the right-hand cab's far A-pillar | 14 deg off the view centre, inside the windscreen | geometry: acos(1 - d/R), d 2 m |
| Head tilt at 0.3 g in a bend | none (the head moved 1.2 cm sideways, `HeadBob`) | 1.5 deg into the bend (at most 3), plus the same 1.2 cm | `HeadBob::LeanDeg` |

Before/after cab frames from the same spots (the corridor start x 10441.58 y 4369.84 yaw -176.8, and `hairpin_kosi`) need the main editor binary with this change. Runner: `claude_temp/cockpit_view/cab_frames.ps1`. The measured `COCKPIT sight` lines replace the estimates above when they exist.

## 3. Why our view felt worse (verified, not assumed)

1. **The eye was framed for the wheel, not for the road.** `EyeForHub` lowered the eye until the hub showed at 93 % of the picture with the head 8 deg down. The dash, wiper and wheel took 41 % of the picture, and the road was a 22 % band. This was true.
2. **The eye was far back.** It sat 0.93 m back along the 49-deg column, which is 0.61 m horizontally behind the hub. The model's own eye is 0.43 m. True.
3. **No head turn in hairpins.** Not quite: a look-into-turns existed, but it was OFF by default and gave at most 12 deg (6.9 deg in the Kosi hairpin). In practice it was absent. True.
4. **Static head motion.** Partly: the head bobbed 1.2 cm sideways at 0.3 g, but did not tilt. True for the tilt.
5. **The flags.** The two tricolours are dash props inside the body mesh, in front of the passenger seat. Moving or removing them is a mesh edit (a separate asset task). They move lower in the picture with the new pitch. Not fixed here.
6. **"A flat interior".** Not measured here. The cab materials are the Unity Phong instances (Docs/TRUCK_CAB_FIX.md). Out of scope.

## 4. Decision D-COCK1 (1 Nov 2026)

- **Eye:** a seated head 0.45 m behind and 0.42 m above the wheel's hub, along the column's horizontal direction. This is the truck model's own driver eye; the seat ergonomics are not sourced, so it is a design value. The bonnet stays: the near road is still 7-8 m ahead, as for a real bonneted truck (front blind zones of 3-6 m and more; see the table).
- **Pitch:** -5 deg (was -8). The horizon is at 42 % of the height, and the wheel's top shows at 70-76 %.
- **Look into turns, ON by default:**
  - The head turns toward the tangent point, acos(1 - d k): d = 2.0 m is the eye's distance to the lane's inner edge; k = tan(road wheel) / wheelbase, using the truck's own wheelbase.
  - The head takes 0.6 of the angle, at most 35 deg, smoothed over 0.4 s.
  - It is off when reversing; the down-look on descents stays.
  - The setting "Look into turns" still turns it off.
  - Saved settings files of version 1-2 hold the old default (off), not a choice, so they get the new default. Settings version 3.
- **Head tilt:** into the bend, 0.5 deg per m/s² (1.5 deg at 0.3 g), at most 3 deg, on the same 2.5 Hz spring as the head bob. It acts against the cab's outward roll.
- **Field of view:** stays 89 deg horizontal (setting 60-110). ETS's default (about 79 deg horizontal) would show the road bigger. That is the player's slider, not changed here.
- **Diagnostics:** `hts.CabSight [x y z]` and a log line at spawn give, from the body mesh's opaque triangles:
  - the angle the eye sees down past the cab, at each yaw (a NaN marks a pillar);
  - the near road;
  - the road share of the picture.
  - Not in Shipping.

**Design values and risks:**
- EyeBehindHubM 0.45 and EyeAboveHubM 0.42: from the model, not from ergonomics.
- TangentEdgeM 2.0.
- HeadShareOfGaze 0.6.
- MaxLookYawDeg 35.
- LeanDegPerMs2 0.5 and MaxLeanDeg 3.
- The near-road numbers after the change are estimates until the in-game log is read.
- A large automatic head turn can feel nauseating to some players (BeamNG review). It can be switched off.

## 5. Tests

- `Tests/VehicleCore` 759/759 (754 before, plus 5 new):
  - `Cockpit_Look_Into_Turns_Uses_The_Truck_Wheelbase_And_The_Setting`
  - `Cockpit_Head_Tilts_Into_The_Bend_A_Little_And_Is_Bounded`
  - `Cockpit_Sight_Line_Over_The_Bonnet_Finds_The_Near_Road`
  - `Cockpit_Sight_Line_A_Pillar_Blocks_The_Horizontal_And_Bad_Input_Is_Refused`
  - `Cockpit_Road_Share_Of_The_Picture`
  - plus the eye, composition and look-ahead tests rewritten.
- `Tests/UiCore` 201/201: settings version 3, and an old file's "off" is not a choice.
- **Break attempts:**
  - NaN eye, yaw and vertex;
  - a degenerate triangle;
  - a triangle across the eye's vertical;
  - an A-pillar dead ahead of the look;
  - a 60,000-triangle cab at 25 yaws;
  - wheelbase 0 or negative;
  - road wheel 90 deg and 1e9;
  - keyboard steering flicked at 2 Hz;
  - a 1-s frame;
  - a 30-g side hit;
  - settings versions "3" (text) and -3.
- **What broke:**
  - The sight line collapsed a vertical cut (a pillar) to one point and missed it. Fixed by picking the two cut points furthest apart.
  - Two test expectations were wrong: a shelf below the bonnet line, and a tolerance after 5 time constants.

## 6. Producer feedback 1 Nov 18:0x: "ok but not good"

He played after D-COCK1 and said "currently it's ok but not good, I didn't like it that much". Two changes followed (commit "Cockpit: the look stays"):
- **The look stays.** In the cab view the free look no longer swings back after 1.5 s (`LookSwingsBack`). The head stays where the player puts it, as in ETS2, for example looking down at the wheel. Pressing 1 again looks straight ahead. The outside views still swing back after 3 s.
- **Developer truck switch (F9, not in Shipping).** F9 spawns the next drivable truck of the catalogue at the same spot and shows its name (`NextTruckId`). It is for comparing the cabs.

His reference is an ETS2 Renault T, a cab-over ("The Steering Bro" on YouTube). There the wheel and dash fill the lower third, the windscreen is huge, the road starts close, and the mirrors are big. What carries over to our bonneted truck:
- **Does not carry over:**
  - The near road. A cab-over driver sits above the front axle with no bonnet, so the road shows a few metres ahead. A bonneted truck hides more by design (Volpe: conventional cabs see worse ahead). Copying it would mean deleting the bonnet, which breaks realism.
  - The windscreen size. That is the cab model's geometry, not the camera.
- **Carries over:**
  - The wheel and dash framed in the lower third. This is our pitch and eye; it can be tuned after the frames.
  - Bigger mirrors in the picture. Our mirror sizes are the model's; check them against real Indian trucks.
  - A look that stays where it is put (done).
  - A narrower default field of view. ETS uses about 79 deg horizontal, which makes the road bigger.
- **Truck type:** a cab-over (forward-control) truck, like the Tata Signa or Ashok Leyland's AVTR cab, would give the ETS picture for real. If the producer wants that view, the answer is a cab-over truck in the catalogue, not a camera change. Not designed now.
