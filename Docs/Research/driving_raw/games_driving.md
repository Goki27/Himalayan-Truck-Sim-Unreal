# Games-side driving research: how the best truck games drive, what players love and hate

Project: Himalayan Truck Sim (UE 5.8.3, C++, PC only, Cargo Craft Games). Written 2026-10-22 by a read-only researcher (web search and fetch only; nothing downloaded, installed or run).
Scope: the GAMES side (ETS2/ATS, SnowRunner family, BeamNG, Alaskan Road Truckers and others, racing-sim principles) plus the truck engineering facts a game can use.

## How to read this file

Every statement carries a tag and a source id. Source ids (S1, S2, ...) are listed with URL and date in the table at the end of the Method section. "Fetched" means I read the page on 2026-10-22; "snippet" means I only saw a search-engine summary of the page (the page itself was blocked or not fetched) and the claim is weaker.

| Tag | Meaning |
|---|---|
| [F] | Fact stated by the developer or an official/technical page I read (source id given). |
| [P] | Player report or opinion on a forum/review. Anecdote unless I say it recurs. |
| [S] | Snippet only: seen in a search-result summary, page not read. Treat as a lead. |
| [E] | Engineering estimate or general knowledge that I could NOT source from a page I read. Validate before use. |
| [O] | My opinion / inference. Kept separate from facts. |

Complaint "frequency": I could not get counts (Steam/Reddit do not expose them to a fetch). I use "recurs" when two or more independent sources say the same thing, "single thread" otherwise.

## Method (what was done)

30 web searches (standard mode) and about 60 page fetches. The SCS developer blog (blog.scssoft.com) was the best primary source: its Blogger search pages (`/search?q=...`) are fetchable and gave the 1.58 physics post, the Force Feedback FAQ, the trailer posts and the retarder/air-pressure history. BeamNG documentation (documentation.beamng.com) gave the tyre and brake parameter set.

Not readable (details at the end): Reddit (no thread fetched), Fab, Forza support page (403), overtake.gg (403), Reiza forum (401), GDC Vault (maintenance redirect), asawicki.info "Car Physics for Games" (human-verification page, not bypassed), miata.net Beckman series (403), PC Games Hardware (403), modland (403), Volvo retarder PDF (binary, unreadable).

## Sources

### ETS2 / ATS, SCS primary (all fetched 2026-10-22)
| id | URL | source date | what it is |
|---|---|---|---|
| S1 | https://blog.scssoft.com/2026/01/158-update-physics-collisions-changes.html | 2026-01-25 | "1.58 Update: Physics & Collisions Changes" |
| S2 | https://blog.scssoft.com/2026/01/euro-truck-simulator-2-158-update-open.html | 2026-01-29 | 1.58 open beta post |
| S3 | https://blog.scssoft.com/2026/02/euro-truck-simulator-2-158-update.html | 2026-02-12 | 1.58 release post |
| S4 | https://blog.scssoft.com/2026/01/158-update-driving-academy-double.html | 2026-01-23 | Driving Academy double-trailer module |
| S5 | https://blog.scssoft.com/2021/10/force-feedback-faq.html | 2021-10-07 | Force Feedback FAQ (new FFB engine) |
| S6 | https://blog.scssoft.com/2021/10/ets2ats-142-release.html | 2021-10-21 | 1.42 release (FFB rewrite, steering animation range) |
| S7 | https://blog.scssoft.com/2022/05/euro-truck-simulator-2-144-update.html | 2022-05-12 | 1.44 release (power steering curves, understeer slip, suspension height) |
| S8 | https://blog.scssoft.com/2017/06/technically-sounding-balancing.html | 2017-06-15 | "Balancing the Heavyweights": trailer axles, weight distribution |
| S9 | https://blog.scssoft.com/2016/05/advanced-trailer-coupling.html | 2016-05-18 | Optional physical kingpin/fifth-wheel coupling |
| S10 | https://blog.scssoft.com/2016/05/euro-truck-simulator-2-124-open-beta.html | 2016-05-24 | 1.24 open beta (torque converter, torque curves in data) |
| S11 | https://blog.scssoft.com/2017/03/game-updates-arrive-today.html | 2017-03-23 | ATS 1.6 / ETS2 1.27 (engine sim, adaptive transmission, diff lock, air pressure, 3-step engine brake) |
| S12 | https://blog.scssoft.com/2016/04/parallel-game-update.html | 2016-04-11 | retarder stability fix, advanced shifting simulation |
| S13 | https://blog.scssoft.com/2013/09/ets2-updated-to-152.html | 2013-09-19 | steering sensitivity range, non-linearity for mouse |
| S14 | https://blog.scssoft.com/2012/06/release-post-release.html | 2012-06-08 | wheel-friendly automatic gearbox option |
| S15 | https://blog.scssoft.com/2025/04/euro-truck-simulator-2-154-update.html | 2025-04-01 | 1.54: PhysX replaces Bullet for object collisions |
| S16 | https://blog.scssoft.com/search?q=retarder (also ?q=physics, ?q=trailer+physics, ?q=gearbox, ?q=steering+sensitivity) | index pages, 2026-10-22 | post lists; used to show what SCS has and has NOT written about |
| S17 | https://modding.scssoft.com/wiki/Games/ETS2/Modding_guides/1.28 | 2017 | physics.sii gained trailer/spreader joint pitch+roll values |

### ETS2 community
| id | URL | date | note |
|---|---|---|---|
| S18 | https://forum.scssoft.com/viewtopic.php?p=1824469 | undated, after 2021 (mentions 1.42) | "Editing the non-linearity": controls.sii steering formulas, default ratio math |
| S19 | https://forum.scssoft.com/viewtopic.php?p=1379008 | 2013-02..07, revived 2020-07 | "Trucks do not appear to decelerate well" |
| S20 | https://steamcommunity.com/app/227300/discussions/0/864959809960184394 | 2013-02-17/18 | "Drifting": trailer weight/length and stability |
| S21 | https://steamcommunity.com/app/227300/discussions/0/458606248621536684 | 2016-01-14..19 | "Retarder Problem (overbalance)" |
| S22 | https://steamcommunity.com/app/227300/discussions/0/864959088388781558 | 2013-02-08, 2014-01-16 | brake wear/fade request |
| S23 | https://steamcommunity.com/app/227300/discussions/0/5427423328666025088 | 2022-09-16 | G29 self-centering; cites SCS guidance (900 deg, centering spring off) |
| S24 | https://www.beamng.com/posts/1243592/ | 2020-11-10 | player argues ETS2 delayed steering is friendlier than racing games |
| S25 | https://community.granitedevices.com/t/euro-truck-simulator-2-and-simucube-2/9326 | 2022-02-07 | Simucube users on the 1.42 FFB rework |
| S26 | https://community.granitedevices.com/t/no-force-feedback-in-ets2/3501 | 2019-09-22/23 | old ETS2 FFB (spring + friction); posters are Granite Devices staff and users, NOT SCS |
| S27 | https://www.nerdsandscoundrels.com/euro-truck-simulator-2-improve-truck-physics-without-mods/ | 2018-12-13, updated 2023-11-16 | console stability commands |
| S28 | https://steamcommunity.com/sharedfiles/filedetails/comments/1825630569 | 2022-10..2023-12 | comments on a Workshop physics-tweak mod |
| S29 | https://racinggames.gg/article/everything-new-with-euro-truck-simulator-2s-158-update | 2026-02-16 | 1.58 summary |

### SnowRunner / MudRunner / Spintires / Roadcraft
| id | URL | date | note |
|---|---|---|---|
| S30 | https://mudrunnermods.com/?p=40604 | 2020-02-12 | "Terrain Physics - SnowRunner" |
| S31 | https://gamingbolt.com/snowrunner-interview-physics-progression-customization-and-more | 2020-05-05 | lead designer Vitaliy Yaruta |
| S32 | https://www.thesixthaxis.com/2020/05/05/snowrunner-interview-trucks-toughness-sequel-vitaliy-yaruta/ | 2020-05-05 | Yaruta, engine/physics |
| S33 | https://pcgamesn.com/spintires-mudrunner/spintires-mudrunner-trailer | 2017-10-12 | Zagrebelny on mud physics |
| S34 | https://www.mudrunnermods.com/?p=42107 | undated (about 2020) | "Gameplay Customization": AWD, diff lock, gearbox |
| S35 | https://steamcommunity.com/app/1465360/discussions/0/4580716151535319825 | 2021-10-14 .. 2023-02-15 | SnowRunner physics/damage complaint thread (14 replies) |
| S36 | https://steamcommunity.com/app/1465360/discussions/0/4164121860544547432 | 2021-06-11 | SnowRunner random suspension/tyre damage |
| S37 | https://steamcommunity.com/app/1465360/discussions/0/4290313152619490912 | 2024-03-06/07 | when to use diff lock / AWD |
| S38 | https://steamcommunity.com/app/2477340/discussions/0/4302697675607467878 | 2024-03-03 | low gear in Expeditions |
| S39 | https://steamcommunity.com/app/1465360/discussions/0/4363501885834985906 | 2024-05-03/04 | tyre choice |
| S40 | https://steamcommunity.com/app/2104890/discussions/0/569247849657706337 | 2025-03-15..18 | Roadcraft vs SnowRunner |
| S41 | https://community.focus-entmt.com/focus-entertainment/roadcraft/blogs/195-roadcraft-devblog-building-the-engine | 2025-04-25 | Roadcraft devblog |

### BeamNG
| id | URL | date | note |
|---|---|---|---|
| S42 | https://documentation.beamng.com/modding/vehicle/sections/wheels/ | undated docs, fetched 2026-10-22 | pressureWheel tyre model, friction, brake and thermal parameters |
| S43 | https://beamng.com/game/news/blog/the-new-wheel-and-tire-model | 2013-02-25 | devblog on the wheel+tyre model |
| S44 | https://beamng.com/game/about/physics | undated | soft-body node/beam description |
| S45 | https://beamng.com/threads/any-plans-for-tire-thermal-simulation.77308 | 2021-03 | BeamNG vehicle-systems lead on thermals |

### ART and other titles
| id | URL | date | note |
|---|---|---|---|
| S46 | https://traxion.gg/alaskan-road-truckers-review-rpg-haulage-without-character/ | 2023-10-23 | Alaskan Road Truckers review |
| S47 | https://waytoomany.games/2023/10/31/review-truck-driver-the-american-dream/ | 2023-10-31 | Truck Driver: The American Dream review (Xbox) |
| S48 | https://marlvel.ai/apps/truck-masters-india-simulator/reviews | not read (403); search summary 2026-10-22 | aggregator of 883 mobile reviews, snippet only |

### Racing-sim and engineering
| id | URL | date | note |
|---|---|---|---|
| S49 | https://support.forza.net/hc/en-us/articles/360012861313-FM7-Wheel-Introduction | not read (403); snippet 2026-10-22 | Forza FFB: alignment torque from mechanical + pneumatic trail |
| S50 | https://gdcvault.com/play/1026468/Vehicle-Physics-and-Tire-Dynamics and https://www.gamedeveloper.com/programming/video-the-physics-powering-i-just-cause-4-s-i-many-vehicles | GDC 2019; gamedeveloper page 2021-05-20 | Just Cause 4 tyre-dynamics talk; abstract only (snippet) |
| S51 | https://en.wikipedia.org/wiki/Steering_ratio | fetched 2026-10-22 | steering ratio definition and typical values |
| S52 | https://www.transportengineer.org.uk/content/features/braking-and-stability-retarders | 2019-03-07 | retarder/engine-brake numbers (Chris Tindall) |
| S53 | https://en.wikipedia.org/wiki/Engine_brake | fetched 2026-10-22 | compression-release brake power, wheel lock on slippery roads |
| S54 | https://en.wikipedia.org/wiki/Brake_fade | fetched 2026-10-22 | fade types, trucks and descents |
| S55 | https://en.wikipedia.org/wiki/Air_brake_(road_vehicle) | fetched 2026-10-22 | 100-120 psi system pressure, relay valves |
| S56 | https://sgi.sk.ca/air-brake/-/knowledge_base/air-brake/answer-key and https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/4478459 | not fetched; snippets 2026-10-22 | air-brake lag about 0.4 s / 0.5 s or more |
| S57 | https://odr.chalmers.se/items/e5477d8d-b35c-47c8-9f53-8903775653d6 | 2018 | Chalmers thesis: fifth-wheel model changes articulation angle and path (abstract only) |
| S58 | ISO 1726-2 pivot angles, quoted in a UNECE-related discussion; the exact page was not identified (candidate https://globalautoregs.com/documents/11152) | snippet 2026-10-22 | fifth-wheel pitch 3.5 deg forward / 4.5 deg rearward |
| S59 | https://www.iveco.com/philippines/products/PublishingImages/stralis/IVECO%20STRALIS%20BROCHURE_07-30-2019.pdf and https://udtrucks.co.za/sites/default/files/2022-12/Quon%20E70%20GW26%20460TT%20Specs%20October%202020.pdf | 2019 / 2020; snippets 2026-10-22 | published gradeability figures for 6x4 tractors |
| S60 | https://en.wikipedia.org/wiki/Automated_manual_transmission , /Turbo_lag , /Hill-start_assist | fetched 2026-10-22 | negative results: no truck shift time, no turbo-lag numbers, no hold time |

---

## 0. What our sim already has (for context, read from the code and DRIVING.md)

[F, our code, 2026-10-22] `HtsVehicleSim.cpp`: three rays per wheel with spring/damper/bump stop and anti-roll; friction-circle tyre with load sensitivity and a low-speed anchor; Ackermann steering; drive torque shared by grip (locked-diff behaviour); 9-speed (KrAZ-250) / 13-speed (Monal 6x4 tractor) auto box with 0.6-1.0 s shifts; turbo lag 0.8 s; air-brake lag 0.45-0.6 s (trailer 0.6 s); three-level exhaust brake at 0.7-0.75 of peak torque; parking brake 0.3 g; no ABS yet; no brake thermal model; no FFB; no trailer dynamics yet (spec has a kingpin and a fifth-wheel point); steering input is mapped directly to wheel angle scaled by speed (full lock at walking pace, a third at 20 m/s).

[O, computed from `HtsVehicleSpec.cpp`] KrAZ-250 geometry: front axle +3.389 m, tandem at -1.530 / -2.981 m, 36 deg lock. The steer wheelbase to the tandem centre is about 5.6 m, so the kinematic minimum turning radius at the tandem is about 5.6 / tan 36 = 7.7 m (about 9.6 m at the front axle). The Monal 6x4 day-cab tractor (front +3.096 m, tandem -2.297 / -3.707 m, 38 deg lock) gives about 6.1 / tan 38 = 7.8 m. A 3.6 m radius hairpin therefore cannot be driven in one sweep by this truck: it needs the road width, the shoulder, or a reverse shunt. That matches the autopilot "stuck on the hairpin" result and means hairpins are a skill mechanic (swing wide, then shunt), which no truck game I found models for 6x4 trucks with trailers.

---

## 1. ETS2 / ATS (SCS)

### 1.1 How its driving works (facts)

Engine and throttle
- [F, S1/S2/S3, 2026-01..02] 1.58 (released 2026-02-12) reworked vehicle behaviour physics: throttle response is now computed from an engine torque map; engine drag off-throttle is more realistic (coasting feels more natural); the engine revs slightly to build torque before pulling away, which caused trouble on inclines, so a hill start assistant was added; turbo sound follows engine state. SCS says the aim is more realism and responsiveness while keeping the familiar truck feel (beta post S2). The posts contain no numbers.
- [F, S1] Optional "double throttle" for keyboard: hold = partial throttle (cruising), double-tap = full throttle (overtaking, climbing). Off by default.
- [F, S11, 2017-03] Engine simulation was reworked to include friction, braking and fuel use; modders get a "resistance torque" value measured at 2000 rpm. Adaptive transmission modes (power / normal / eco), input-shaft simulation for double-clutch boxes, and a differential lock with a dashboard button were added in the same update.
- [F, S10, 2016-05] Torque converter simulation improved; manual clutch data split into its own physics section; torque curves and rpm limits live in data files.

Gearbox and shifting
- [F, S14, 2012-06] A "steering-wheel friendly" automatic option stops the pedals swapping in reverse; shift-up/down buttons can nudge the automatic.
- [F, S12, 2016-04] Advanced shifting simulation with real shifter layouts for Scania, Volvo and ZF.

Brakes, retarder, air
- [F, S11, 2017-03] Air-pressure simulation (build-up, cut-off, application pressure); engine brake has three positions "as most current trucks"; without a toggle the up/down inputs scale like the retarder.
- [F, S16, search pages 2026-10-22] The SCS blog index shows posts on retarder levels, auto retarder with cruise control, air-brake sound timing, trailer brake, a combined engine-brake/retarder control (1.28, 2017) and, in 2026-02, an indicators widget for engine brake/retarder level and air pressure. I found NO post about brake temperature, brake fade or overheating.
- [F, S12, 2016-04-11] SCS listed "improved truck stability during retarder usage" (no detail) after players reported tipping when applying the retarder in a turn [P, S21, 2016-01].

Steering and force feedback
- [F, S5/S6, 2021-10] FFB was rewritten from scratch in 1.42: runs at 120 Hz independent of the game loop; all effects are summed into ONE constant-force signal sent to the wheel (works with any DirectInput/evdev constant-force wheel); centering and tyre friction are computed from the forces on the front steering axle and are meant to mimic the hydraulic steering gear of modern trucks, so the feel changes on bends, straights and rough ground.
- [F, S5] Sliders (0..1, multiplied by overall gain): high-speed centering (full at 90 km/h and above), low-speed centering (full at 0 km/h), internal friction (steering-mechanism friction), engine resonance (advise not above 0.15), terrain surface (not above 0.2), bumps, collisions, plus vibration effects. Overall gain goes up to the wheel's reported maximum of 10 N; above 6 N may be unsafe.
- [F, S7, 2022-05] 1.44 revised the power-steering curves and the pressure gain of the self-centering effect; internal friction now varies with how fast you steer; new effects: gearbox grind (missed manual shift) and an understeer slip effect; adjustable suspension height to ease trailer hook-ups.
- [F, S13, 2013-09] Steering sensitivity slider range widened; steering non-linearity now also applies to mouse input.
- [F, S6] Since 1.42 there is a steering-wheel animation range setting (the on-screen wheel can show more than the default rotation).
- [P, S18, after 2021] Default mapping: 900 deg wheel to the in-game "max visual rotation" of 38 deg gives about 11.9:1; the poster says one real Iveco is about 22-26:1 and suggests 20-40:1 for trucks. The in-game non-linearity slider produces a dead zone near centre (felt sluggish). The thread's controls.sii replacement formulas keep the centre linear and ramp sensitivity near full lock. These are one forum poster's analysis of a config file, not an SCS statement.

Trailers
- [F, S8, 2017-06] Every trailer axle has its own suspension and its own brake; weight distribution across multi-axle, multi-pivot trailers was "the hardest problem"; numerical stability of the suspension simulation is an ongoing challenge; European trailers use steerable/self-steering axles to cut tyre scrub, US trailers use several pivots; backing up and reversed steering needed a lot of debugging. No equations or wheel counts are given.
- [F, S9, 2016-05-18] Default coupling is forgiving (generous tolerance, can even approach at an angle); an optional mode makes the kingpin and fifth wheel real collision bodies. SCS kept it optional because it could intimidate new players.
- [F, S17] physics.sii has trailer and spreader joint pitch and roll values (meaning and ranges not documented there).
- [F, S4, 2026-01-23] 1.58 Driving Academy double-trailer module: reversing exercises come in pairs, one starting straight and one starting misaligned ("the most common situation"). SCS said multi-trailer physics took years (reported by PC Gamer, search summary only).
- [F, S7] Adjustable suspension height exists mainly to make hook-ups easier.

Wheels and ground
- [F, S1] 1.58: off-road wheels camber like a solid axle; steered wheels gain caster. ATS road collision geometry was smoothed because the old triangle model made a "sawtooth" along the road centre as road roll changed, which reduced wheel friction and hurt stability.
- [F, S15, 2025-04-01] PhysX replaced Bullet for vehicle/obstacle collisions (cones no longer levitate).

Mod-community numbers: I found no public fuel/torque/gear-ratio tables that I could read. What is public: the steering mapping above (S18), the console variables `g_trailer_stability`, `g_truck_stability`, `g_suspension_stiffness` (S27, set to 0 by players "for realism"; the article gives no defaults or meaning), a Workshop tweak where brake intensity 0.5 and a maximum of 3 were discussed (S28), and a mod comment that 6x2 trucks with a lifted axle can fail to steer while accelerating (S28).

### 1.2 What players love (evidence is thin)
- [P, S24, 2020-11] One player prefers ETS2's delayed steering and slow centering on a gamepad over racing-game behaviour (opinion; claims it makes driving easier without being arcade).
- [P, S23, 2022-09] Wheel users value being able to turn the game's centering spring off and use the new FFB (SCS-guided settings: 900 deg, centering spring off in wheel software).
- [F, S4/S3] SCS invests in teaching (Driving Academy doubles, trailer hook-up prompt) which suggests reversing and trailers are the skill players want to master.
- I found no scored satisfaction data for 1.58 itself; the Steam/forum beta threads were not reachable.

### 1.3 What players complain about
| complaint | evidence | strength |
|---|---|---|
| Trucks barely slow when lifting off throttle; gears/engine brake do little on descents (and the opposite claim, "slows too much") | S19, 2013-02..07 and 2020-07 | single thread, both directions; SCS answered with throttle/engine-drag rework in 1.58 [F, S1] |
| No brake wear / brake fade; retarder too strong and hard to control | S22, 2013-02 and 2014-01 | single thread; SCS blog shows no thermal work [F, S16] |
| Retarder in a turn tips the truck (weight shifts, only drive axle braked) | S21, 2016-01 | recurs within thread; SCS "improved stability" [F, S12]; tyre type also blamed |
| Short, heavy trailers (hoppers) least stable; light long trailers most stable; 6x4 more stable than 4x2; tyre forces feel static so load does not add grip | S20, 2013-02 | single thread; physically plausible for the first two [O], third is a player claim |
| Rain/wet drifting not convincing (some think rain is only visual) | S20, 2013-02 | single thread |
| Built-in stability assists hide real dynamics (players zero the stability console variables) | S27, 2018/2023 | single article [O: inference that assists exist] |
| Steering non-linearity dead zone; on-screen wheel does not match controller range | S18 | single thread |
| FFB rework 1.42 disliked by many; centering fights with wheel software spring | S25 (2022-02), S23 (2022-09), S26 (2019-09, old FFB felt like a bungee spring) | recurs |
| Keyboard/pad throttle too binary (SCS answered with double-tap) | S1 | [F] SCS acted |

### 1.4 Copy first, improve later
Copy first: (a) FFB architecture of S5 (separate 120 Hz thread, constant-force sum, centering/friction from front-axle forces, low-speed vs high-speed centering blend, internal friction that depends on steering speed, understeer slip cue, gearbox grind cue); (b) steering sensitivity + non-linearity sliders that do NOT create a centre dead zone, plus a wheel-range/animation-range setting; (c) throttle as torque map with spool-up, hill start assist, double-tap keyboard throttle; (d) air-pressure sim and a 3-position engine brake plus staged retarder; (e) optional "wheel-friendly" automatic (no pedal swap) and diff lock button; (f) optional physical kingpin coupling and a Driving Academy for reversing from straight and misaligned.
Improve: (1) brake thermal and retarder derating (nothing in SCS posts); (2) real tyre load sensitivity and static-to-sliding friction (players say tyre forces feel static, S20); (3) trailer articulation with real fifth-wheel friction/roll stiffness and no hidden stability assist, exposed instead as an optional ESC-style aid [O]; (4) mountain-road dynamics (30 percent grades, hairpins) that ETS2 roads do not exercise.

---

## 2. SnowRunner / MudRunner / Spintires / Roadcraft (Saber, Zagrebelny)

### 2.1 How it works (facts)
- [F, S33, 2017-10-12] Spintires creator Pavel Zagrebelny: mud is very complex (depth, thickness, wetness); the ground deforming around the tyres is the thing that attracted him and that other games have not copied; he thinks it is not perfected.
- [F, S30, 2020-02-12] SnowRunner terrain: "extrudable" surfaces (grass, dirt, sand) can be dug into, non-extrudable (asphalt, rock) cannot; each soft surface has its own base viscosity (sand stickier than grass; MudRunner used one value for all); darker tint = more viscous; hidden extrusion data and a new wetness mask let map makers make traps; wet non-extrudable surfaces behave as ice on winter maps; shallow snow acts like mud, deep snow always high viscosity; heavier loads sink deeper but gain traction; off-road tyres improve grip in snow and mud; weight distribution matters; water has current, heavy vehicles resist it, snorkels set the safe depth. No numbers published.
- [F, S31, 2020-05-05] Lead designer Vitaliy Yaruta: physics "plays a major role"; grip varies per surface (ice needs chains); tyres unlock through rank; a top-heavy build (big roof load) handles badly on rocky passes; a stronger engine costs fuel; the game "is not about speed" and off-roading is a fight of gear, grip, crawling and winching.
- [F, S32, 2020-05-05] The team kept MudRunner's "open physics playground", rejected easier physics and said the community asked for more punishing physics; the engine moved to Swarm (from World War Z) to allow bigger maps.
- [F, S34, about 2020] Diff lock forces wheels to the same speed: off = turns more easily, on = turning is harder but power goes to a wheel that still has contact; availability per truck: always on, switchable, unavailable or upgradable. AWD can be always on, switchable or absent. Raised suspension helps on rocks and protects against damage; chains for snow; engine upgrades cost fuel; extra low gears help in mud.
- [P, S37, 2024-03] Players: use diff lock and AWD manually; always-on systems make missions easier but hide how the terrain feels; match tyres (mud tyres) and truck to cargo mass; use winch/second truck.
- [P, S38, 2024-03] Low gear = more torque via a different ratio, top speed capped (no upshifts), useful for controlled hill descents without throttle.
- [P, S39, 2024-05] Off-road tyres fastest and most economical; mud tyres slowest but least likely to get you stuck; mud tyres slip on hard surfaces (costs time and fuel); raising suspension can matter more than tyre choice in deep mud; staying slow and in low gear avoids wheelspin.
- [F, S41, 2025-04-25] Roadcraft (same studio family): SnowRunner-style terrain adapted to the Swarm engine; limited sand piling and digging depth; Havok debugger; vehicle damage not included at launch.

### 2.2 What players love
- [P, S40, 2025-03] Roadcraft mud, tyres and handling "resemble SpinTires"; tracked vehicles feel heavy and rigid; one player says SnowRunner gives a better feeling of driving large trucks than Roadcraft.
- [F, S31/S34] Decisions that matter: tyre families per surface, diff lock/AWD/low range choices, winching, load placement.

### 2.3 What players complain about
| complaint | evidence | strength |
|---|---|---|
| Damage is inconsistent: pebbles and barriers wreck suspension/tyres at road speed, yet boulders are sometimes shrugged off; physics too forgiving in other ways | S35 (2021-10..2023-02, 14 replies), S36 (2021-06) | recurs |
| Tiny branch or road sign can stop or flip a truck; trailers that spin or flip after re-hitching; mud feels like "super glue" | S35 | single thread, several posters |
| Heavy trucks feel weightless on a gamepad (no controller feedback) | S35 (2021-10-14) | single post |
| Trucks unrealistically slow / struggle over barriers and stumps | S35 | single post |
| Want deeper damage: cab crush, frame bend, transmission damage, tyre cuts, spares | S35 (2021-10-16) | single post |
| Roadcraft: diff lock + AWD make crossing the map trivial ("too easy"); some call it an arcade step back | S40 (2025-03) | single thread |
| Reddit: trailers launching into the air, bouncing like solid tyres on leaf springs without dampers | seen only in search summaries of Reddit threads [S], not fetched | lead only |
| Framerate-dependent torque (higher fps = less torque) | search summary of a review aggregator [S], not verified | lead only |

### 2.4 Copy first, improve later
Copy first: surface-dependent friction with tyre families (highway / all-terrain / off-road / mud / chains); switchable diff lock and AWD with a real cost (S34: locked diff makes turning harder); a low range that caps speed and multiplies torque; load changes grip and sinking; winch/recovery as a rule not an exploit. For our PC-only mountain roads the part that matters first is NOT soft-soil deformation but: locks, low range, tyre-surface grip, wet/gravel/ice friction values, and load/CG.
Improve: make locks and AWD cost real things (understeer, driveline wind-up on hard surface, tyre scrub, fuel), so they are decisions and not a cheat (the Roadcraft complaint, S40); consistent, explainable damage (SnowRunner complaint S35); gamepad haptics that carry weight (S35); framerate-independent physics (our fixed 0.01 s step already does this).

---

## 3. BeamNG.drive (feel benchmark only)

### 3.1 How it works (facts)
- [F, S44] Soft-body: vehicles are nodes (point masses) and beams (spring + damper, can deform permanently or break); beams do not transmit torsion.
- [F, S43, 2013-02-25] The wheel and tyre are simulated separately (tyre can take lateral force without passing all of it to the suspension); the tyre flexes visibly mid-corner; low-profile tyres give "sharper corner response".
- [F, S42] `pressureWheel` model: tyre = nodes/beams/triangles around the hub; sidewall, reinforcement, tread and periphery beam groups set lateral stiffness, longitudinal stiffness and high-speed grip; inflation pressure is a parameter.
- [F, S42] Friction: each ground surface has static and sliding friction plus a Stribeck velocity; tyre values multiply them; separate rolling and sliding coefficients; Stribeck exponent default 1.75 (lower = more gradual transition); load sensitivity: the coefficient falls linearly with normal force from a no-load value to a full-load value, evaluated PER TREAD NODE, not per wheel; "softness" (default 0.6) blends racing-rubber vs hard-compound behaviour; tread coefficient scales per ground type (mud tyres good in mud, poor on pavement).
- [F, S42] Brakes: torque in Nm, parking torque, a small brake spring for stability; optional brake thermals with rotor diameter (default 0.35 m), rotor mass (default 10 kg), type (vented disc, disc, drum, carbon-ceramic), rotor material, venting coefficient; pad material defines force vs temperature (details undocumented); pressure in/out delay default 0.04 s each; input split / progressive-digressive curve; ABS target slip ratio default 0.18 at 100 Hz pulsation.
- [P/F, S45, 2021-03] A BeamNG vehicle-systems lead said tyre thermal work is planned but needs careful calibration and affects many systems, no date promised; players say there is no single tyre equation, behaviour emerges from the node/beam structure.
- [F, S42] The documentation lists differential types for jbeam (open splits torque about evenly; LSD and viscous create cross-torque; locked behaves like a very stiff spring); I could not read the wiki page itself (redirect), this is from a search summary [S].

### 3.2 What players love / complain about
- [P, S24, S45] Love: tyre flex and weight transfer feel (the reason it is the benchmark). Players keep asking for tyre temperature, wear and brake wear (S45, 2021-03).
- [S] A comparison summary says Rigs of Rods is better regarded for heavy trucks; BeamNG is broader (secondary, weak).
- I could not read any BeamNG semi-truck handling review (only forum mentions of coupling difficulty, 2016).

### 3.3 What a rigid-body sim can borrow cheaply (all [O], mapped to [F, S42] parameters)
1. Load-sensitive friction with a no-load and a full-load coefficient (we already have `LoadSensitivity`; make it a per-surface two-point curve) - cost: tiny.
2. Static-to-sliding friction drop with a Stribeck-shaped transition (exponent about 1.75) instead of our flat 0.75 factor for a locked wheel - cost: small, improves lock-up and ABS feel.
3. Brake thermal model per axle: lumped rotor/drum mass, heat in = brake power, cooling by speed-dependent airflow, friction vs temperature curve with a kneepoint (S54) - cost: small to medium; parameters named in S42 (diameter, mass, type, venting).
4. Brake pressure rise/fall delays (BeamNG 0.04 s for cars; trucks: 0.4-0.6 s from S56) and progressive brake curve.
5. ABS: target slip ratio about 0.18, 100 Hz pulsation (S42) as a starting point.
6. Differential families as data: open / LSD / viscous / locked, with a lock-torque coefficient rather than "always shared by grip".
7. Suspension damping set by ratio of critical (we do this: 0.3 bump / 0.45 rebound on the trailer axle). BeamNG documents beam stiffness, not damping ratios, so there is no number to copy.

---

## 4. Alaskan Road Truckers and the other recent heavy-truck games

### 4.1 Alaskan Road Truckers (Oct 2023)
- [F, S46, 2023-10-23] Review: driving is "well behind" other simulation titles; keyboard steering moves at one fixed speed, so the wheel returns to centre at the same rate whether or not the opposite key is held; the truck lurches switching drive/reverse in automatic; precision too coarse to line up the truck with the trailer; no penalties for speeding or red lights; repairs and fluids are a mini-game; delivery parking graded 1-5 stars; DualSense steering jittery and pedals on the left stick.
- [S] Steam rating "Mixed" (about 2,700 reviews at the time of my search, search summary of the Steam store page); the developer's Patch 2 notes (https://alaskanroadtruckers.wiki.gg/wiki/Patch_Notes/Patch_2, search summary) said they did not expect this many bugs.
- [O] ART's value for us is as the survival-roleplay reference (harsh roads, repairs, fuel), not as a driving-model reference; its input pipeline is the cautionary example.

### 4.2 Truck Driver: The American Dream (2023)
- [P, S47, 2023-10-31] A review calls handling unresponsive on every surface (like an 18-wheeler with a flat tyre on frozen lake), physics "wonky" (pinball effect after hitting a fence), controls poor. Console version. No trailer-specific complaint.

### 4.3 Roadcraft (2025)
See section 2: praise for mud/tyre handling, complaints that AWD + diff lock trivialise travel; vehicle damage not in at launch (S40, S41).

### 4.4 Indian and mobile titles (Truck Masters India, Truck Simulator Ultimate, Bus Simulator Indonesia)
- [S, S48] An aggregator summary of 883 Truck Masters India reviews says users like the Indian road settings and "truck physics"; main complaints were crashes/performance after updates, ads and high truck prices; I could not read the page (403).
- [S] A Bus Simulator Indonesia changelog entry mentions a fix for tilt-steering sensitivity (3.7.1).
- I found no hill-climb or steering complaints for any of them. [O] This means the physics bar in the market we sell into is low and mostly judged on "feels like a heavy Indian truck"; the PC differentiator is believable weight, air brakes and hill behaviour.

### 4.5 Copy / improve
Copy first: nothing physics-wise from ART/TDAD. Copy the structure of ART's workshop/repair loop only if the producer wants survival gameplay (not a driving-model topic).
Improve: avoid ART's fixed-rate keyboard steering and drive/reverse lurch (S46) and TDAD's pinball collisions (S47): rate-limited input, smooth direction change, damped collision response.

---

## 5. Racing-sim principles usable for trucks

[S, S49, snippet] Forza's support page states that FFB is calculated from the alignment torque at the tyre contact patch, combining mechanical trail (geometric lever from caster; more caster = more alignment force) and pneumatic trail (tyre deformation; torque rises with slip, then falls sharply just before peak cornering force); FFB does not change handling. [S, same] A forum poster says DiRT Rally 2 uses a basic spring for self-aligning torque instead of tyre forces.
[S, search results from the AMS/Reiza forum, 401 on fetch] Reiza staff say FFB output is "a percentage" and they rarely have tyre self-aligning data, so output is approximate.
[S, GDC 2019 listing and gamedeveloper.com 2021-05-20, S50] Avalanche (Just Cause 4) argued the Magic Formula is not ideal for arcade/simcade and proposed a designer-friendly tyre model with fewer parameters; I could not read the slides.
[S, forum search results] Slip-curve shape: older textbooks show lateral/longitudinal force peaking then dropping 15-30 percent, newer measured data often show a flatter drop-off (which gives forgiving, drift-friendly handling); rFactor-style tyre files move the curve peak with load and speed.
[F, S51] Steering ratio: cars about 12:1 to 20:1; larger/heavier vehicles use higher ratios so the wheel is lighter; variable-ratio steering is slowest around centre and quickest near lock.
Applied to trucks:
- [O] Truck FFB is power-steering FFB: the wheel force is the hydraulic-assist-filtered, geared-down front-axle self-aligning torque plus friction, not the raw rack force. SCS arrived at the same design (S5).
- [O] The best cue for a truck at its limit is the same as in racing: the wheel goes LIGHT when the steer axle exceeds peak slip (pneumatic trail collapse), which is the understeer warning; SCS added an "understeer slip" effect in 1.44 (S7).
- [O] Speed-sensitive steering lock for non-wheel inputs (our full lock to a third) is standard practice in driving games, but I found no published number in a source I could read; S18's formula implies a linear mode that covers about 50 percent of the range for highway driving (poster's design).

---

## 6. Truck engineering facts that matter for feel

| topic | fact | tag / source |
|---|---|---|
| Air brake lag | about 0.4 s for a well-maintained system; delays of 0.5 s or more are not uncommon on tractor-trailers; grows with long lines and low pressure; relay valves shorten it; release time varies less than apply time | [S, S56] |
| Air system pressure | typical 100-120 psi (6.9-8.3 bar); spring brakes apply fully if pressure is lost; relay valves are needed to avoid slow application | [F, S55] |
| Brake fade | three kinds: friction fade (temperature kneepoint), fluid fade, mechanical fade (drum expansion); on a 5-axle truck/trailer with 10 brakes one fading brake pushes load to the others; remedy: lower gear, engine/compression braking, periodic braking, better cooling | [F, S54] |
| Engine brakes | Volvo VEB about 290-300 kW at 2,400 rpm; DAF MX engine brake up to 340 kW at 2,100 rpm; compression-release brakes can approach the engine's rated power at 2,100 rpm (one example: 600 hp braking from a 565 hp engine); exhaust butterflies are described as having a more limited effect | [F, S52, S53] |
| Hydrodynamic retarders | DAF intarder up to 4,000 Nm (3,500 Nm with manual box); Scania R4100D 4,100 Nm (up from 3,500); Allison low-input retarder 750-2,170 Nm; ECUs cut retarding force at a preset temperature; high rpm helps cooling; Daimler says retarders cut service-brake use by 50-80 percent | [F, S52] |
| Engine/retarder on slippery roads | excessive engine braking can lock the drive wheels; relief by upshifting or disengaging | [F, S53] |
| Gradeability | brochure figures: Iveco Stralis 6x4 tractor 55.3 percent at 60 t and 40.5 percent at 45 t; UD Quon GW26 6x4 about 38.9 percent at its combination mass (about 56 t per the sheet's "D/T" column); a MAN 6x6 at 250 t only 14.2 percent in first gear. These are drivetrain-limited theoretical figures; traction is the real limit | [S, S59] |
| Fifth wheel | ISO 1726-2 pivot about the transverse axis 3.5 deg forward / 4.5 deg rearward; roll compensation exists because stiff trailers stress couplings; articulation angle in manoeuvres depends noticeably on the fifth-wheel model (friction/stiffness) | [S, S58], [F, S57] |
| Jackknife | a controller example limits articulation to about 30 deg at steering angles over 25 deg (that is a control scheme, not a physical limit); physically the limit is cab/trailer contact | [S, patent search result], [O] |
| Hill start | no hold-time or truck figures in what I could read | [F, S60 negative] |
| AMT shift times / turbo lag | no truck numbers in what I could read | [F, S60 negative] |
| Steering lock-to-lock on trucks | no reliable source; one LinkedIn comment says 2.5-4 turns (weak); the SCS forum poster says real ratio is about 22-26:1 for one Iveco | [S] / [P, S18] |

---

## 7. Feel rules for a truck sim (numbers where sources give them)

Basis column: F = sourced fact, P = player claim, S = snippet, E = my estimate (validate), O = opinion/design target.

### Steering and input
| # | rule | number | basis |
|---|---|---|---|
| 1 | Wheel input maps 1:1 to the steering wheel angle; ratio is a truck spec value. ETS2 default is about 11.9:1; the forum poster wants 20-40:1 for a 1080 deg wheel and says real trucks are about 22-26:1. Starting point: spec ratio 18-22:1 and a wheel-range setting of 540-1080 deg. At 38 deg road-wheel lock: 18:1 gives about 3.8 turns lock to lock, 22:1 gives about 4.6 turns | 18-22:1 | P (S18), E for turns |
| 2 | Keyboard/pad must NOT be direct or fixed-rate (ART complaint). Separate press rate, release/centre rate and speed scaling, all tunable; slow centre is liked by some pad players | rates: tune | F (S46), P (S24) |
| 3 | Lock reduction with speed for non-wheel input; ours is 100 percent at walking pace to 33 percent at 20 m/s; poster's highway mode is about 50 percent | 33-50 percent at 20 m/s | O (ours), P (S18) |
| 4 | Non-linearity must not make a centre dead zone | none | P (S18) |
| 5 | FFB runs in its own thread at 120 Hz, summed into one constant-force signal, computed from the steer-axle forces; two centering terms (low speed full at 0 km/h, high speed full at 90 km/h) plus internal friction that depends on steering speed | 120 Hz; 0 and 90 km/h | F (S5, S7) |
| 6 | Cue effects with safe ceilings: engine resonance <= 0.15, terrain <= 0.2 (of full scale); overall torque scale 10 N wheel-reported max, over 6 N can be unsafe on some hardware | 0.15 / 0.2 / 6 N | F (S5) |
| 7 | Add understeer light-wheel cue (pneumatic trail collapse near peak slip) and a missed-shift grind cue | n/a | F (S7), S (S49) |

### Brakes, engine brake, retarder
| # | rule | number | basis |
|---|---|---|---|
| 8 | Air-brake apply lag of 0.4-0.6 s (ours 0.45-0.6 s) with trailer lag larger; release faster than apply; longer with low pressure | 0.4-0.6 s | S (S56) |
| 9 | Model air pressure: build-up, cut-off, drain on repeated applications; warn below threshold; spring brakes at loss | 100-120 psi | F (S11, S55) |
| 10 | ABS starting point: target slip ratio 0.18, pulse at 100 Hz, pedal feedback in FFB/haptics | 0.18, 100 Hz | F (S42, car defaults) |
| 11 | Brake fade: friction kneepoint on a temperature curve, load shifts to other brakes when one fades; design target (opinion): service braking alone on a long 8-10 percent descent should fade in minutes, engine brake/retarder/lower gear must hold | tune by playtest | F (S54) for mechanism, O for target |
| 12 | Engine brake at three levels, auto-applied with brake pedal optional; strength of compression brake of the order of rated power at 2,100 rpm; plain exhaust flap much weaker (no number found). Ours: Monal 6x4 tractor exhaust brake 0.75 x 2,305 Nm at rated 1,800 rpm = about 326 kW, 92 percent of its 354 kW (475 hp) rated power, fine for a compression brake, high for a flap | up to about 1.0 x rated power | F (S53), O (comparison) |
| 13 | Hydrodynamic retarder (if a truck has one): 1,800-4,100 Nm at the propshaft, derated when coolant/oil is hot | 3,500-4,100 Nm | F (S52) |
| 14 | Engine brake/retarder act on driven wheels only through the friction circle: weight shift, tipping and drive-wheel lock on slippery roads must emerge, and trailer push must be visible | n/a | P (S21), F (S53) |

### Drivetrain and hill behaviour
| # | rule | number | basis |
|---|---|---|---|
| 15 | Throttle -> torque map with spool-up; engine drag when off throttle; revs build before pull-away | ours: turbo lag 0.8 s | F (S1) |
| 16 | Hill start assist: on a grade, hold brake for a short time after the pedal is released so the driver can reach the throttle; heavy trucks need it more because spool-up lets the truck roll back (SCS added it for exactly this reason) | hold time not published; start 1.0-1.5 s | F (S1), E (time) |
| 17 | Automatic option without pedal swap in reverse for wheel users | n/a | F (S14) |
| 18 | Offer auto (adaptive power/normal/eco), sequential and H-shifter with clutch; torque converter or crawl torque for creeping | n/a | F (S10-S12) |
| 19 | Diff lock: on = turning harder, better traction on uneven ground; make the cost felt (understeer, scrub on hard surface). Low range: more torque, capped top speed, hill-descent aid | n/a | F (S34), P (S38) |
| 20 | 30 percent at 30 t is inside published 6x4 gradeability (40-55 percent at 45-60 t theoretical); the real limit is traction and cross-slope, which is where our own test already sits (66 kN traction vs 45 kN resistance) | 30 percent | S (S59), F (our DRIVING.md) |

### Chassis, tyres, trailers
| # | rule | number | basis |
|---|---|---|---|
| 21 | Tyre friction falls with load (two-point curve), drops from static to sliding (Stribeck, exponent about 1.75), is surface- and tyre-family dependent; ETS2 players feel it as "static", which is a gap | 1.75 | F (S42), P (S20) |
| 22 | Suspension keeps each wheel on the road and divides load per axle; use damping as a ratio of critical per axle (ours 0.3-0.45 on the trailer axle) | n/a | F (S8) |
| 23 | Camber on rough ground and caster on steered wheels are worth adding for feel; SCS added both in 1.58 | n/a | F (S1) |
| 24 | Short, heavy trailers and short wheelbase tractors less stable than long ones; 6x4 steadier than 4x2: let it emerge from yaw inertia and fifth-wheel position, not from a hidden stability constant | n/a | P (S20), O |
| 25 | Fifth wheel: free yaw (full jackknife possible), pitch about 3.5 deg forward / 4.5 deg back, limited roll with friction and stiffness; tune friction because it changes articulation and path | pitch 3.5/4.5 deg | S (S58), F (S57) |
| 26 | Each trailer axle has its own brake and suspension; European-style steerable axles vs multi-pivot US designs; reversing must respond in a way the player understands (SCS found this hard) | n/a | F (S8) |
| 27 | Trailer swing angle: no published numbers; rig should be able to jackknife past 90 deg until body contact, and the stability aid (if any) should be an option | not sourced | E/O |
| 28 | Coupling: default tolerant, optional strict physical kingpin | n/a | F (S9) |
| 29 | Hairpins: kinematic minimum radius = steer wheelbase / tan(lock). For KrAZ-250 about 7.7 m at the tandem; a 3.6 m radius road needs width or a reverse shunt | 7.7 m | O (computed) |

---

## 8. Ranked list of features to build (copy first, improve later)

Rank is value for a mountain-road truck sim with trailers, cost in brackets (S small, M medium, L large). "Have" is read from our code.

| rank | feature | why / source | have | cost |
|---|---|---|---|---|
| 1 | Input pipeline: rate-limited keyboard/pad steering, speed-scaled lock, no dead zone, wheel range and ratio, wheel-friendly auto option | S13, S18, S24, S46, S14 | partial (speed scaling only) | S |
| 2 | Steering force feedback: SAT from front-axle forces, low/high-speed centering, internal friction, understeer light cue, 120 Hz thread | S5, S7, S49 | missing | M |
| 3 | Brake system: air lag tractor+trailer, pressure sim, ABS option, spring parking brake, release rate | S56, S11, S42 | lag and parking have; ABS/pressure missing | S |
| 4 | Brake thermal + fade and retarder/engine-brake derating | S54, S52, S42; players ask (S22, S45) | missing | M |
| 5 | Engine brake / retarder staged and driven-axle only, with stability emerging | S11, S12, S21, S53 | engine brake have | S |
| 6 | Hill start assist and torque spool-up at pull-away | S1 | missing | S |
| 7 | Trailer articulation: fifth wheel with friction/roll/pitch limits, trailer axle brakes and suspension, loaded CG | S8, S9, S57, S58 | spec only | M-L |
| 8 | Traction choices: switchable diff lock (axle + inter-axle), AWD where it exists, low range with speed cap, cost felt | S34, S37, S38, S40 | grip-share lock only | M |
| 9 | Tyre model: static-to-sliding, two-point load sensitivity, surface families (asphalt, wet, gravel, snow), tyre type per truck | S42, S39, S30 | partial | M |
| 10 | Transmission modes: adaptive auto, sequential, H-shifter with clutch, torque converter option | S10-S12 | auto only | M-L |
| 11 | Camber/caster on rough ground, solid-axle-like off-road behaviour | S1 | missing | S |
| 12 | Driving Academy style reversing trainer (straight and misaligned starts) | S4 | missing | S-M |
| 13 | Damage: consistent, explainable, scaled to impact speed and part strength | S35, S36 | missing | M |
| 14 | Optional stability assist (ESC-like) as a switch, default off for sim mode | S27 [O] | missing | S |
| 15 | Soft-ground viscosity on shoulders/tracks (SnowRunner idea) | S30 | missing | L (later) |
| 16 | Gamepad haptics that carry weight (steer axle load, brake, bumps) | S35 | missing | S-M |

Recommended combination [O]: ETS2/ATS for controls, FFB, air brakes, retarder staging, hill start, coupling UX; SnowRunner/Roadcraft for traction choices (locks, low range, tyre families) with the "make the cost felt" fix; BeamNG only as a parameter source for tyre load sensitivity, Stribeck friction, brake thermals and ABS defaults. Racing-sim FFB principles come in through the SCS truck version of them.

---

## 9. Gaps nobody fills (what players ask for that no game gives)

Each gap lists the evidence and my judgement.
1. Brake fade, brake temperature and retarder derating as a hill-descent mechanic in a driving game. Evidence: players asked (S22, 2013-02 and 2014-01); BeamNG has thermal parameters but no heavy-truck descent game around them (S42); SCS blog has no thermal posts (S16). [O] Strong gap for 30 percent grades.
2. Tight mountain hairpins for rigid trucks and trailers that need width or a reverse shunt (see section 0 computed radius). No game I found models it; ETS2 road geometry avoids it. [O] Strong gap, and it suits our map.
3. Traction aids with a real cost and a real benefit on paved/gravel mountain roads (diff lock, low range, inter-axle lock). SnowRunner does it off-road only; ETS2 added a diff lock button but roads never demand it; Roadcraft players say locks make it trivial (S40). [O] Gap on the on-road side.
4. FFB that carries trailer information (trailer yaw pulling through the fifth wheel into the steer axle) and heavy-truck steer-axle load. SCS FFB is front-axle based (S5) but I found no statement about trailer coupling feeding the wheel. [O] Likely gap; verify with testers.
5. Believable tyre load sensitivity and weight-dependent grip on loaded trucks (ETS2 players say forces feel static, S20). [P/O]
6. Consistent damage with mechanical meaning (frame, cab, tyre, transmission) rather than random pebble damage (S35, S36). [P]
7. Gamepad driving that conveys weight (S35) and keyboard steering that is not fixed-rate (S46). [P]
8. Hill-start and spool-up behaviour for heavy loads as an actual skill (SCS added an assistant to hide the problem, S1). [O] Opportunity: assist on by default, off in sim mode.
9. Realistic "downhill engine brake feel" (players disagree whether ETS2 slows too much or too little, S19); a published truck-specific torque map per truck lets the sim answer it. [P/O]
10. Indian-market realism (overloaded 6x4, poor roads, hill roads) in a PC sim: the mobile titles are judged mainly on stability, ads and graphics (S48 snippet), no PC title serves it. [O]

---

## 10. What I could not read (so you know)

- Reddit: no Reddit thread could be fetched in this session; the Reddit items above are search-result summaries only and are marked [S] (SnowRunner trailers launching, leaf-spring bounce, framerate torque).
- Fab pages: not needed for this task, not attempted.
- Forza support page (403), Reiza AMS FFB thread (401), overtake.gg "So you think you know about force feedback" (403): only search summaries. So the racing-sim FFB statements in section 5 are [S] (snippet) and should be re-checked by someone with browser access.
- GDC Vault (Just Cause 4 tyre talk, Saints Row vehicles, Skylanders) redirected to a maintenance page: abstracts only. I found no GDC talk on self-aligning torque or steering assist, and none from Forza, Gran Turismo or Project CARS physics teams.
- asawicki.info "Car Physics for Games" (Marco Monster) and Brian Beckman's "Physics of Racing" (miata.net) are the standard free references for slip angle, traction circle, weight transfer; both were blocked (human-verification page / 403). I did not bypass the verification.
- PC Games Hardware 1.58 article (403) and the PC Gamer double-trailer article: only search summaries (developer quote on realism/responsiveness is also in S2).
- modland.net ETS2 "Improved Truck Physics" pages (403): the claim that such mods change fifth-wheel roll, retarder effectiveness, brake max temperature and cooling/heating rates is from a search summary [S]; I could not read parameter names or values.
- Volvo RET-TH retarder fact sheet (binary PDF) and the DAF retarder infosheet: unreadable; retarder numbers come from S52 only.
- Steam beta feedback for ETS2 1.58 (physics, hill start, steering): the forum open-beta threads were not reachable; no reception data.
- Steam reviews for Alaskan Road Truckers and Truck Driver: The American Dream (load dynamically): only the two critic reviews (S46, S47).
- The BeamNG wiki pages for differentials and jbeam physics theory redirect to the documentation front page: differential types are [S].
- Numbers I could NOT find in any readable source (so rules 16, 25, 27 and 29 are estimates or computed): hill-start hold time, truck AMT shift time, turbo lag duration, steering lock-to-lock turns for heavy trucks, fifth-wheel yaw/roll limits, trailer swing angles, brake fade onset temperatures, speed-sensitive steering curves used by racing sims, ETS2 internal tuning values (fuel, torque, gear ratios).
- The 2015-2016 SCS forum posts about one-pivot trailer physics and the ETS2 Steam "steering" threads are mentioned only as search-summary context and are not used as facts.
