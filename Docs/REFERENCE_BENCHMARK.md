# Reference benchmark: what "good" means (head, 2026-10-27; order of the producer: build, analyse against other games, fix, test, THEN hand over)

Method: every feature that a player feels in the first minute is compared with the reference games (ETS2 / ATS first, SnowRunner for terrain, The Bus for rain/light) and with our own Unity version (the producer found its driving and audio better). The numbers below are targets written from the head's knowledge of those games and general simulation practice, NOT measured side by side (no reference game runs on this laptop): the producer can drop reference screenshots / short videos in `D:\HimalayanTruckSim_UE\assets\reference_games\` (ETS2 cockpit, chase view, mirrors, menu) so the next pass uses real pictures. Until then these are the bar; a feature is not handed over before its row passes by measurement (picture analysis or log numbers) and the head's own run of `claude_temp/scripts/player_journey.sh`.

| Area | Reference (ETS2-class) | How we measure | Pass |
|---|---|---|---|
| Cockpit eye | eye 30-40 cm behind the wheel rim, 8-10 cm above the wheel top; wheel occupies the lower 25-30 % of the 16:9 frame, hub visible; dash top edge at 68-72 % of the frame height; horizon at 35-45 % | picture pairs from journey test (centre, look down 35 deg, look left 40 deg), measure rim top / dash top / horizon rows | all three inside the bands; wheel rim never above 60 % height |
| Cockpit FOV | about 70-75 deg horizontal default, slider 55-100 | log the camera FOV | 70-75 default |
| Look down | the eye leans forward/up a few cm so dials are readable | pictures at pitch 0 / -35 | dial numerals readable at -35 |
| Mirrors | left and right main mirror plus wide-angle, live, at the frame edges in the default eye; adjustable | picture of the default view and 40 deg head turn | both mirrors visible and live, cost < 1 ms |
| Glass | windscreen and side glass clear (no tint haze); dirt/rain only when weather says so | pictures: sky/horizon contrast through the glass vs without | contrast loss < 10 % in clear weather |
| Instruments | speedo, tacho, air, temp, fuel on the cab dash lit and readable day and night; no duplicate overlay | cab pictures day / dusk | numerals readable at 1080p |
| Start | engine off at spawn; hold the start key about 2 s with the clutch pressed; engine catches; tap does nothing; hold 1 s stops | journey test + log lines | as written |
| Gears | easy up/down keys + clutch; auto mode available; HUD shows mode | key table test + journey | no key collisions; both modes |
| Pull-away feel | ETS2 default truck (about 450-500 hp, 12-14 speed): 0-60 km/h empty about 12-15 s; loaded 22 t about 25-30 s; steady 12 % at 15-20 km/h loaded | timed acceleration drive (log) | empty 0-60 in 12-18 s; loaded 25-40 s |
| Steering | 1:1 response at parking speed, speed-sensitive ratio, wheel lock-to-lock 900-1080 deg (truck wheel ~ 3 turns), steering lag under 0.15 s | STEER log lines | lag < 0.15 s; return-to-centre in 1-2 s |
| Engine response | throttle-to-torque lag 0.1-0.2 s | log rpm vs throttle step | < 0.2 s |
| Speed sensation | FOV widening with speed, chase camera lag, road texture rate | pictures at 20/50/80 km/h | visible but subtle |
| Sound | engine start sequence (starter, catch, idle settle 1-2 s), idle -26 LUFS-ish, full load about -14, gear shift thump, air brake release, turbo/exhaust brake; interior muffled | log of cues + the producer's ears (the head cannot hear) | all cues fire in order; producer approves |
| Traffic | a vehicle every 100-200 m in each direction on a national highway within sight, mixed classes, rush near towns | TRAFFIC count lines per 10 s | 8-20 visible vehicles within 500 m on the NH; 3+ in the first 30 s |
| HUD | speed, gear, limit, nav distance, fuel, warnings always visible; mini map GPS-like | pictures | present, readable |
| Camera views | 7 views, smooth, never in ground/body | descent + plaza tests | already passing |
| Frame cost | 60 fps on the producer's laptop at 1080p High | log ms | < 16.6 ms game+render |

Process (the gate, in `STUDIO_HEAD_CHECKLIST.md`): build -> journey test + the rows above by measurement -> compare with the reference/Unity -> send defects to owners -> rebuild -> repeat until the rows pass -> only then tell the producer "ready", listing what passed, what is not measurable by the head (audio: producer's ears) and what is still below the bar.

## Realistic manual driving (producer, 2026-10-27: "if you release the clutch too early the vehicle stops / the engine stalls: the same should be reflected here, we are building reality")
| Behaviour | Real world | Pass |
|---|---|---|
| Start | clutch pressed (manual), hold start ~1.5-2.5 s, cold may need longer | journey log: cranking -> running in 1.5-3 s |
| Release the clutch too fast in 2nd/3rd at low speed | engine lugs and stalls (< ~450 rpm), lamps, message, restart needed | physics test: stall fires once |
| Moving off | 1st gear, clutch to the bite point, a little throttle, truck creeps without stall even on 12 % laden | test |
| Shift without clutch | grind / refusal, wear counter | test |
| Shift with rpm mismatch | jerk on release proportional to the mismatch; over-rev limit with fuel cut | test |
| Slip too long | clutch heat, smell/smoke, torque capacity drops | test |
