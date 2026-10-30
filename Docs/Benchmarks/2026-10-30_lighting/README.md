# Lighting proof frames, 30 Oct 2026 (sky session)

Game frames only. The real reference photos they were compared with stay outside the project (licences: CC BY / CC BY-SA, attribution in `claude_temp/sky_p5/refs/*.txt` and `claude_temp/env_gap/refs/*.txt`); the side-by-side sheets are in `claude_temp/sky_p5/sheets/`. Write-up: `Docs/LIGHTING.md`.

| File | What | Build | Compared with |
|---|---|---|---|
| night_exposure_floor_ev-4_old.png | Kumaon, 22:00, parked at the B0 start, chase 22 m: the old night floor EV -4 (white at 0.075 cd/m2): the lit ground clips to near white | main 9e83545a0 with `hts.wx.exposure -4 3` | `sheets/exposure_best_pair.png` |
| night_exposure_floor_ev-2_new.png | the same pose at the new floor EV -2 (white at 0.3 cd/m2): lit road and pools, dark hillside | main 9e83545a0 with `hts.wx.exposure -2 3` (now the default, db25a217e) | Wayanad Churam NH 766 at night (Dhruvaraj S, CC BY 2.0) |
| night_exposure_ladder_-3_-2_-1_0.png | the floor ladder on one pose | main 9e83545a0 | - |
| night_chase_ev-2.png, night_cab_ev-2.png | chase and cab at the EV -2 floor, refitted beam, lens glow on oncoming lamps | main 841f6e6b7 | `sheets/ghat2_*` (Wayanad Churam) |
| overcast_kumaon_1_before.png | OvercastWet 10:30, Kumaon hero road: the diffuse sky light not rendered (two stops dark) | the old package build | Lansdowne in monsoon (Navdeep Gusain, CC BY-SA 4.0) |
| overcast_kumaon_2_boost.png | SkyDiffuseBoost: overcast daylight, the road reads wet; blue cast | private build = 0be459495 | same |
| overcast_kumaon_3_boost_tint.png | boost + SkyDiffuseTint (6,750 K): neutral grey-green | private build = 303c37e8b | same; `sheets/overcast_tint_kumaon.png` |
| overcast_corridor_before.png / overcast_corridor_boost_tint.png | corridor start (1,600 m), OvercastWet, road session's camera: before / after the boost and tint. After: the light is right for the exposure, but the corridor's pale ground (road session's landscape material) now reads near white: open item | main before 0be459495 / main 303c37e8b | Bhowali Chouraha (ArmouredCyborg, CC BY-SA 4.0), Lansdowne; `sheets/overcast_tint_corridor.png` |
| storm_in_cloud_corridor.png | StormInCloud at the corridor: rain 74 mm/h, 44 m of sight (inside the cloud base 1,100 m) | main 45a8adbed | - |
| storm_below_cloud_corridor.png | StormBelowCloud: the same rain, cloud base 1,000 m above the road, 534 m of sight | main 45a8adbed | Lansdowne in monsoon; `sheets/storm_below_vs_lansdowne.png` |
