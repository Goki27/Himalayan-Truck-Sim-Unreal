# Audio research B: what players and reviewers say about truck / heavy-vehicle sound

Date accessed for every source: 2026-10-26. Method: WebSearch + WebFetch only; nothing downloaded.
Evidence tags: (web) = read on the page by me; (web, search extract) = only in the search result summary; (memory) = not confirmed on a page.
Quotes are max 15 words, in quotation marks, attributed; everything else is paraphrase.

## 0. Limits of this research (read first)

- reddit.com is blocked for the search tool, so NO Reddit threads were read. Steam discussions, Steam Workshop comments, SCS wiki/blog, Focus (SnowRunner/RoadCraft) forums, mod shops and press were used instead.
- steamcommunity.com started returning HTTP 429 mid-run; Steam changelog pages of the "Sound Fixes Pack" were therefore only seen in search extracts (tag: search extract).
- nexusmods, modsbase, truckersmp forum pages: not readable / not returned. modland and primagames/pcinvasion returned 403. Gumroad shop pages returned only titles when fetched.
- No source in this run ranks "which audio detail players notice first". The ranking in section 6 is by frequency of mention in a small sample (about 55 sources), NOT a poll. Many mentions are modder/seller feature lists, which show what modders sell, not proven player demand. I mark those.
- No GDC/ADC talk on TRUCK audio was found. Closest: Giants (Farming Simulator) FarmCon/dev.com vehicle-sound talk, Turn 10 and Project CARS audio articles.
- Name check: "Sound Fixes Pack" is made by "Drive Safely" per the mod's own maker replying on the SCS forum (S17), not "Piva"; Piva appears in its changelog as the author of a traffic mod it cooperates with (search extract). "Real Engine Sounds" is described only by a low-quality blog (not trusted, not cited as fact). "Realistic Brakes and Sounds" and a named "Jake brake mod" for ETS2 were not found as pages.

## 1. SCS Software (ETS2 / ATS) official statements

S1. SCS blog, ETS2 1.37 release (5 May 2020). https://blog.scssoft.com/2020/05/euro-truck-simulator-2-137-release.html (web)
- FMOD becomes the sound engine; SCS says it "radically redefines the way we mix vehicle and environment sounds."
- Engine sounds were revisited; most AI vehicles incl. trains got new sounds; first true Doppler for passing vehicles; tunnel reverb; train-crossing sounds; openable windows blend closed insulated cab to outside noise; a menu to adjust many individual sounds.
- SCS calls it only the first phase and promises tuning from feedback.

S2. SCS blog, ETS2 1.37 open beta (Apr 2020). https://blog.scssoft.com/2020/04/the-ets2-137-open-beta-is-here.html (web)
- Moves from two separate interior and exterior sound sets to ONE unified SFX set; filters and effects are applied in the final mix. All old sounds were re-implemented in FMOD. Sound modders must learn a new approach; old packs do not work.

S3. SCS blog, ETS2 1.39 (3 Nov 2020). https://blog.scssoft.com/2020/11/ets2-139-update-release.html (web)
- Adds a turbo-sound slider because some players found the turbo whistle hard to tolerate. Also "improved interior cab sound mixing", sound positioning, cabin spatial mixing, sound distribution to accessories.
- (web, search extract) The search summary claimed SCS said the separate turbo channel was introduced earlier and tuned from in-cab recordings; I did not see that on the fetched page. The SCS wiki (S4) says the turbo event exists "from version 1.39". Treat the exact intro version as unconfirmed.

S4. SCS modding wiki, truck engine sound. https://modding.scssoft.com/wiki/Documentation/Engine/Sound/TruckEngine (web)
- The SCS truck engine model is only FOUR FMOD events: engine, exhaust, turbo (looped, 3D) and start_bad (one-shot failed start).
- Parameters: engine/play, engine/brake (0-1, the ONLY engine-brake control, no separate brake event), engine/load (0-1; below 0.05 means idle), engine/rpm; turbo is driven by engine/turbo (0-1).
- Source point is 1 m above the first axle by default. Takeaway for us: ETS2 has no per-stage engine-brake events, no separate blow-off event, no per-cylinder or shift-driven events in the engine bank.

S5. SCS modding wiki, truck chassis sound. https://modding.scssoft.com/wiki/Documentation/Engine/Sound/TruckChassis (web)
- Seven chassis events only: air_brake (random one-shot on service-brake release, parameter air_pressure 0-1), air_cutoff (compressor unloaded by governor), reverse (looped beeper), lift_axle, hook_attach, hook_detach, trailer_cables. No tyre, suspension, cabin-rattle, gearbox or horn events appear on that page.

S6. Fan wiki of ETS2 1.38 patch notes (21 Jul 2020). https://trucksimulator.wiki.gg/wiki/Patch_Notes/Euro_Truck_Simulator_2/Update_1.38 (web; secondary source)
- FMOD 2.01.01; each truck got its own horn; a bug where the retarder sound played with the engine off was fixed.

S6b. SCS blog 1.38 open beta roof horns (9 Jul 2020), https://blog.scssoft.com/2020/07/ets2-138-open-beta-roof-horns.html (web, search extract): roof air horns were a long-requested realism feature; the base game had no roof-horn attachment points at launch.

S6c. TechRaptor on ETS2 1.15 (old). https://techraptor.net/content/euro-truck-simulator-2-1-15-patch-include-better-truck-sounds (web, search extract; page itself returned 403): SCS said a new recording setup let their sound engineer capture engine detail; Iveco Stralis Hi-Way and Actros 1845 were recorded first.

## 2. ETS2 / ATS players: complaints and praise

S7. Steam thread on 1.37 FMOD sounds. https://steamcommunity.com/app/227300/discussions/0/2566438792562665068 (web)
- Complaint: a player says "all truck s sound the same" (2020). Another called the FMOD change "a train wreck". Another found sounds "tediously boreing" on long drives.
- Praise: one player had "no problems with the sound in 1.37"; others said 1.38 beta "resolves most engine issues".
- Old sound packs are incompatible with FMOD (a player).

S8. Steam thread "truck sounds". https://steamcommunity.com/app/227300/discussions/0/3763355849161524317 (web)
- Complaints: trucks "sound like a sick garbage disposal" (original poster); mix is bad, blamed on FMOD; horn recordings sound odd on open roads; brand ranking by one player: Volvo and Mercedes fine, Scania average, DAF and Iveco bad.
- Others content or listen to music/radio; some point to Zeemods for real-truck recordings.

S9. Steam thread, 1.37 beta rain and engine. https://steamcommunity.com/app/227300/discussions/0/2259061617885994208 (web)
- Rain on the cab is "far too loud", hides engine and wipers; sounds like hail on a bin, not rain on a roof. A player: engine "too loud with opened windows or too quiet with windows closed"; after the patch it sounds like it sits in the passenger seat.
- Praise: improved world/traffic sounds and Doppler.

S10. Steam thread, reverse beep. https://steamcommunity.com/app/227300/discussions/0/458607518206630428 (web)
- Reverse beep "really loud" (a player); engine and brake sounds hard to hear from the cab; players use mods to boost engine and brake level.

S11. Steam thread, chase-cam engine level. https://steamcommunity.com/app/227300/discussions/0/591769544351098562 (web)
- Players want engine volume in chase view cut by about half without lowering other audio; the single effects slider is too coarse.

S12. Steam thread, whistle under throttle. https://steamcommunity.com/app/227300/discussions/0/1696043806556087216 (web)
- A high whine whenever throttle is pressed "became unbearable" (original poster); players blame the turbo ("a washing machine during its spin cycle"). Silencing turbo files or sound mods did not help the poster; turning sound effects off kills all engine sound.

S13. Steam thread, high-pitch noise. https://steamcommunity.com/app/227300/discussions/0/2790495976027089366 (web)
- Described as nails on a chalkboard; worse in 1.37, better in 1.38 per one player. Brake screeches may come from engine brake/retarder effects; "certain sounds need isolation" because sliders bundle sounds. You "cant 'unhear' it" (themajor).
- Lesson for us: turbo/high-frequency whine is the most irritating if tuned wrong; give it its own control.

S14. Steam thread, "best engine sound" (mostly ATS). https://steamcommunity.com/app/227300/discussions/0/1457328392113119951 (web)
- Praised: Kriechbaum's mods "close to the real deal"; a Scania V8 mod where "turbo sounds spot on" (a player). Complaint: "alot of the European trucks dont have very good diesel/turbo noises" (MayTheSchwartzBeWithYou). Many mods broke after updates (e.g. no engine sounds on 1.50).

S15. Steam ATS thread on engine-brake sound. https://steamcommunity.com/app/270880/discussions/0/4846527127884513230 (web)
- Engine-brake sound is part of the engine bank and cannot be edited separately (Kuromi). Red Wolf: new trucks' engine brake "sounds more like a fart than anything"; he uses a modded motor with good jakes.
- The original poster says "Sound really helps me tell if the gearing is right" (function, not just atmosphere).

S16. Quarter to Three forum, ETS2/ATS thread, page 37. https://forum.quartertothree.com/t/american-truck-simulator-and-its-older-sibling-european-truck-simulator/74643?page=37 (web)
- Bateau: stock engines "sound nothing like their real life counterparts"; "all retarders in the game sound the same if you don't mod it". Telefrog: a cabin mic is not enough; drivers also hear wind and feel the engine. Bumhead: "clearly a demand to 'fix' the audio in the truck sims." Others play on music/podcasts and do not care.

S17. SCS forum, Sound Fixes Pack reverse beeper. https://forum.scssoft.com/viewtopic.php?p=1366414 (web)
- skycamel: beeper "very load"; wants it "at reduced volume" not off. The maker (Drive Safely) points to the game option "Sound of reverse" and the mod's files. Confirms an on/off beeper option exists in ETS2.

E1. Steam ETS2 thread, engine brake. https://steamcommunity.com/app/227300/discussions/0/1474221865191802348 (web): only one comment ("Engine brake does not work for me in ETS2"), a gameplay matter, no audio info.

E2. Sound Fixes Pack changelogs on Steam (ETS2 648591060, ATS 830663438). (web, search extract only; page fetches hit HTTP 429)
- Speed-based tyre-bump and suspension sound system; additional asphalt tyre layer tuned for interior camera (v20.32); overhaul of gravel sounds on dirt/gravel roads (v20.36); complete rework of suspension/tyre-bump (v21.75); asphalt tyre noise slightly raised (v21.79); smoother grass/gravel to asphalt transition at high speed and gravel bass trimmed (v25.47); reverse beeper volume lowered (v21.87); cabin rattle, cabin noise, interior suspension reworked (v23.12); reworked default air-brake and parking-brake sounds; reverb under bridges and overpasses; interior EQ/damping so the cab is not louder than outside; ATS 2020 "first test" of wind rush with windows open at speed.
- Reading: a volunteer pack had to add what the stock game lacks: surface-specific tyre layers, speed-dependent bumps, wind, reverb.

E3. Crashmods listing of Sound Fixes Pack (V2.7, ETS2 1.60-1.61). https://crashmods.com/mods/sound-fixes-pack-renault-premium-and-scania-traffic-sounds (web)
- Features: AI-traffic engine rework for specific trucks, new horn variations, standalone air horns (8), police sirens, rain/thunder overhaul "including wet-road tire sounds", trailer coupling/landing gear/sliding axle sounds. Leaves player-truck sounds untouched (works with other truck sound mods).

## 3. Sound-mod feature lists (what modders sell; seller claims, (web) unless stated)

S18. Scania NextGen I6 sound mod by Max2712, v5.6 (ETS2 1.43). https://allmods.net/euro-truck-simulator-2/ets-2-sounds/scania-nextgen-i6-sound-mod-v-2-0-1-38/ (web)
- Real air-gear and air-brake sounds and a real low-air-pressure sound; blinker/wiper; interior stick and switch sounds recorded in a real truck, multiple samples per control.
- Turbo: "new turbo samples" plus blow-off effect at certain rpm. Engine brake: new sounds, an "engine brake deactivate" effect, engine braking on up-shift, lower retarder volume with smoother transition.
- Cabin: custom attenuation for cabin isolation; window sounds; engine start/off sounds outside; 3D-positioned lift-axle and reverse sounds; manual gearbox and clutch sounds with start/stop variants by gearbox type; compressor sounds reworked twice.

S19. Zeemods DAF 105 MX-300 pack. https://www.zeemods.com/p/daf-105-mx-300-sound-engine-pack/ (web)
- Mics at engine bay, intake, exhaust; full rpm range; engine brake and retarder; metal-fatigue ticks and failed start; interior switches/park brake/low-air warning; gearbox sounds by auto/manual; air brakes and axle lift.
- "Dynamic Volume": engine, exhaust, turbo, intake fade realistically over distance. "Dynamic Sound": exhaust changes under load and with truck weight. "Dynamic Acoustics": environment reverb and width.

S20. Zeemods Volvo FH4 D13K pack. https://www.zeemods.com/p/volvo-fh4-d13k-sound-and-engine-pack (web): same structure as S19 (engine brake, gearbox, ticks, failed start, load- and weight-dependent exhaust, reverb).

S21. Zeemods about page. https://www.zeemods.com/about/ (web)
- Three layers: (1) engine voice incl. exhaust, intake, turbo, engine brake; (2) truck detail: cab sounds, controls, rattles, air systems; (3) environment: wind, road, tyres, trailers, weather. States it records real trucks with pro equipment.

S22. Road and Wind Noise sound mod v1.2.1 (ETS2 1.46). https://allmods.net/euro-truck-simulator-2/ets-2-sounds/road-wind-noise-sound-mod-v-1-2-1-46/ (web)
- Surface set: asphalt road noise with tyre whine, gravel road noise, rumble strips, curb/bump sounds; windshield wind noise; open-window rush that scales with opening; speed-dependent cab ambience. (Suspension bounce moved to truck level in v1.2.1.)

E4. Max2712 / Gumroad listings (Scania, Volvo, MAN, Mercedes). (web, search extract; fetched pages returned only titles)
- Engine recorded every 100 rpm, 4 synchronized mics around engine/exhaust (4+1 channel); 3D-positioned interior and exterior; cabin attenuation; MAN pack: multi-directional soundscape that changes with position around the truck; Actros OM471: 3-stage engine brake with own sounds per stage, dynamic air compressor on braking/low air; the maker advises turning off the game's "reverb effect of the cabin".
E5. Aeronildo Scania R500 V8 open-pipe pack. https://aeronildo.gumroad.com/l/ets2scaniav8sound (web, search extract): real air brake and horn from Scania NG, gear air sound, low-air warning.
E6. Nescau pack V2.0 (ETS2 1.37) on modland. (web, search extract): blow-off valve sound is a toggle and only fires when throttle goes up to about 70%.
E7. Scania V8 open pipe with FKM exhaust, v2.0 changelog. (web, search extract): blow-off loudness depends on turbo pressure.
E8. Aeronildo shifting-sounds mod. (web, search extract): the author says SCS default shift sounds are unrealistic and play at random, not following the gear pattern.
E9. ATS jake-brake mod changelogs on Steam (CAT C15, Detroit 60 Series, Cummins N14). (web, search extract): multi-stage jake (3rd stage added), volume/pitch variation per stage; known issues: jake tail continues about half a second after release; "weird" sound when downshifting during jake; modders say engine-brake sound is molded into the engine bank.
E10. Interior Rattle Sound mod (ETS2) on Steam. (web, search extract): cabin sounds linked to suspension; ATS version requested; works/doesn't depending on game version.
E11. Wind Noise Mod v1.0 (ETS2 1.39), allmods. (web, search extract): wind only at higher speeds "so it doesn't get annoying"; follows the interior slider.

## 4. Other games

### 4.1 SnowRunner / MudRunner / Expeditions / RoadCraft (Saber, Focus)

S24. Focus RoadCraft forum, "request for RPM-based audio". https://community.focus-entmt.com/focus-entertainment/roadcraft/forums/116-general/threads/47222-engine-sound-system-feedback-%E2%80%94-request-for-rpm-based-audio (web)
- Engine audio not tied to RPM or throttle load; turbo and governor do not react to strain; "Audio loops reset when the throttle is reapplied" (WarFrog935). Praises MudRunner's E-7429, BeamNG and Spintires Plus as RPM-based examples.
- Others: "they all sound basically the same" across speed, terrain, drivetrain, gear (Maltanoro); reverse gears loud and irritating; engine loses low/mid when the camera pulls back and is muffled in rain; volume differs widely between vehicles.

S30. Steam RoadCraft thread. https://steamcommunity.com/app/2104890/discussions/0/600779252329135769 (web)
- Same engine loop repeated "with a gear crunch" (a player); engine sounds "very flat and annoying"; revving at 9000 rpm at 15 km/h makes no sense; reverse is constant over-revving; engines cannot be switched off so parked vehicles make a wall of noise; "the worst engine sounds of all Saber games" (a player). Counter: some find it better than SnowRunner; one is "rather impressed".
S31. Steam RoadCraft thread 2. https://steamcommunity.com/app/2104890/discussions/0/569247849657706337 (web): SnowRunner has "a generic useless engine revving sound" (Bobby).
S32. CogConnected RoadCraft review. https://cogconnected.com/review/roadcraft-review/ (web): critic lists "Authentic audio" as a strength; trees crack and boom when falling. (Critics and forum players disagree.)
S25. CogConnected SnowRunner review (2020). https://cogconnected.com/review/snow-runner-review/ (web): good on ice and mud but most sounds "unrealistically similar and immersion breaking"; no snow crunch so snow sounds like mud; collisions like crumpling paper; "Bad sound design" in the flaw list.
S26. Thumbculture SnowRunner review. https://www.thumbculture.co.uk/?p=15336 (web): praises engines revving with tyres slipping and the ground giving way; "great audio experience", though the reviewer admits not listening closely.
S27. Focus SnowRunner idea "Jake brakes". https://community.focus-entmt.com/focus-entertainment/snowrunner/ideas/16280-jake-brakes (web): asks for an engine brake that slows the truck "and makes a loud noise"; 33 votes shown.
S28. Focus SnowRunner idea, Mercedes engine sounds. https://community.focus-entmt.com/focus-entertainment/snowrunner/ideas/16303-create-new-engine-sounds-for-mercedes-dual-pack-2 (web): trucks reuse the engine sound of unrelated trucks (5-cyl Mercedes vs 2-stroke Detroit V8, turbo V10 vs air-cooled V8); poster calls it "absolutely makes no sense".
S29. Focus SnowRunner idea "little details". https://community.focus-entmt.com/focus-entertainment/snowrunner/ideas/14284-the-little-details-matter-too (web): "there's no sound the tire makes when it is spinning on tar or asphalt"; wants more than two tyre-in-water sounds.
E12. Focus idea 15848 (search extract): new trucks reuse start/shutdown sounds from unrelated vehicles.
S33. Steam Expeditions thread. https://steamcommunity.com/app/2477340/discussions/0/4302697906482591312 (web): engine sound makes audio cut in and out; workaround muting engine sound; other players report no issue (bug, not design).
S34. OEAMTC review of Expeditions (German). https://www.oeamtc.at/autotouring/serie/expeditions-a-mudrunner-game-im-test-offroad-abenteuer-fuer-geduldige-70054096 (web): sound "rather unspectacular and lifeless"; mostly your vehicle and ground contact make noise.
E13. MudRunner/Spintires reviews (Gamereactor, others). (web, search extract): "Big trucks sound like they should" (reviewer); another calls the sound "very mixed" with very loud engine noise.

### 4.2 Buses, trucks, farming

S35. Steam, The Bus (TML) engine-sound thread. https://steamcommunity.com/app/491540/discussions/0/3076495389980546105 (web)
- 2021: sounds "more like an electric motor rather than a petrol/diesel one" (MoonSakuya); "just a placeholder" (hadi2games). 2023: "the audio sounds are not real" and the studio should record real buses as OMSI 2 did (Marc18FRA); diesel engines "still not loud enough" (Nasenhupe); sounds "destroy the immersion". TML 2.2 changelog "Fixed Scania Citywide sound" mostly restored in-cab engine sound (web, search extract).
S36. Jumpdashroll interview with TML. https://www.jumpdashroll.com/article/the-bus-berlin-tml-studios-interview (web): checked, contains NOTHING on sound design (only radio).
E14. Bus Simulator 21 reviews (Thumbculture, Prima). (web, search extract): buses "absolutely fine" but "not particularly unique"; main audio gripe is repetitive passenger chatter; 2.29 patch fixed vehicle audio delay.
E15. OMSI 2 add-ons (Aerosoft store copy). (web, search extract): marketed on sounds from recordings of the real prototype and "original" engine sound; seller claims only.
S37. Soedesco, Truck Driver "American Dream" update. https://www.soedesco.com/news/truck-driver-the-american-dream-update-now-live-on-ps5-and-steam-coming-to-xbox-later-this-week (web)
- Added a "More Realistic" engine profile next to "More Arcade"; samples come from a "custom audio synthesizer for vehicle engines", layered over existing sounds; each truck gets its own engine character; traffic got new engine sounds.
S38. Soedesco patch #33. https://www.soedesco.com/news/truck-driver-the-american-dream-gets-significant-console-update (web): reworked in-cabin audio to "better simulate how sounds are heard inside a real truck cabin"; engine retuned (pitch, low-pass, volume, frequency) for deeper, heavier tone; engine-off cabin ambience; voices slider.
S39. Xbox Hub, Alaskan Road Truckers Highway Edition. https://thexboxhub.com/alaskan-road-truckers-highway-edition-review (web): "the sound is good with all the engine noise you would want".
S40. iXBT, Alaskan Road Truckers patch (Sep 2025). https://ixbt.games/en/news/2025/09/14/polskogo-konkurenta-euro-truck-i-ats-prodolzaiut-cinit-v-alaskan-road-truckers-nastroili-zvuki-gr.amp.html (web): fixes: horn not firing, coupling sounds after load, delivery melody after load, wheel sound looping forever after load (state-restore bugs).
E16. Heavy Cargo: no audio-specific review found (searched; store pages only).
E17. Wreckfest: DSOGaming calls engine audio "truly awful"; Bit-tech praises start-line engine grunt; Wreckfest 2 said to have more distinct engine notes (web, search extract; Top Gear page 403).
E18. Assetto Corsa mods (GTPlanet, AC mods forum). (web, search extract): mod engine sound can cut out above the sample's top rpm; a mod sounds "like a tractor"; nothing truck-specific found.
S48. KingMods, FS25 "Dynamic Engine Load" mod. https://www.kingmods.net/en/fs25/mods/81438/dynamic-engine-load (web): "chug and deepen", rpm dips under load then recovers, audible from outside. Players mod this in because the base game lacks it.
S49. Giants forum, tractor sounds (thread from 2019, about earlier Farming Simulator). https://forum.giants-software.com/viewtopic.php?p=1150728 (web): pitch "changes in big steps while opening the throttle" (TheSwede); wants gear-shift sounds; another says sounds "could still definitely use an overhaul".

## 5. Developer / designer sources (how heavy-vehicle audio is built)

S41. BeamNG documentation, engine audio tuning. https://documentation.beamng.com/modding/vehicle/sections/sounds/engine_audio/ (web)
- Separate engine layer (mechanical, intake, bay) and exhaust layer; load blending (on-load vs off-load gain, min/max load mix) so lift-off is quiet and full throttle has punch; smoothers for rpm/load follow-rate; cabin filtering (cabinFilterCoef, doors, windows); tune from several cameras; starter-to-idle and shutoff must blend without level jumps.
- Turbo: keep intake and spool audible under load, do not let a bright exhaust mask spool/bypass; wastegate and blow-off must not jump above the mix. Supercharger whine "tires the ear quickly" inside the cabin; trim highs first. Common mistakes: heavy EQ, single-camera tuning, ignoring tyres/wind/transmission, mismatched engine/exhaust sample pairs.
- (web, search extract) BeamNG uses FMOD since 0.10.0, sound sets are per engine; turbo hiss/whine/blow-off scale with boost and turbo rpm; blow-off triggers on fast load drop.
S42. BeamNG forum, "Jake brake for T-series". https://www.beamng.com/threads/jake-brake-for-t-series.51832/ (web): jake brake means restricted exhaust and extra exhaust noise; one poster remembers a repetitive "THUNKA" sound; exhaust sample may need more volume. A 2018 post says the T-series diesel "doesn't sound like a semi" (web, search extract).
S43. CarThrottle, how engine noise is made for car games. https://www.carthrottle.com/post/how-audio-engineers-record-and-develop-the-engines-noises-in-car-games/ (web): engine audio is rebuilt as a "sonic model" tied to physics: rpm, load, drivetrain flex, gear shifts, transmission whine; changes by camera view; designers must fit CPU/memory limits.
S44. Designing Sound, Project CARS / Forza 5 / REV (2014). https://designingsound.org/2014/08/11/vehicle-engine-design-project-cars-forza-motorsport-5-and-rev/ (web): crossfaded layered loops are still the main method (3 to 4 days per engine for loop work); Forza uses hundreds of physics parameters incl. rpm per component, throttle, load, boost, clutch, gear. Interior "helmet cam" filtering is accurate but players find it less exciting; tyre sound is exaggerated so players feel grip; Turn 10: a film-style mix can bury engine audio, but manual-shift players need it to know when to shift.
S45. Giants news, FS22 sound. https://www.farming-simulator.com/newsArticle.php?news_id=394 (web): FarmCon talk by audio designers Kris and Nils on recording real machines and implementing them; FS22 adds dynamic engine and exhaust sound and an attachment audio system.
S46. Giants news (FS22 features). https://farming-simulator.com/newsArticle.php?news_id=214 (web): sound moves toward realism via "graduated reverberation of motors, gear selection and tonal variations depending on the load".
S47. Giants talk page, "Vehicle Sound Design for Farming Simulator". https://app.swapcard.com/event/dev-com/planning/UGxhbm5pbmdfOTc3OTM2 (web; only a short description visible): on-load vs off-load recordings, EQ profiles, loop synthesis. (web, search extract) Giants compares on-load and off-load recordings to derive EQ for real-time processing; a dynamometer was used to load a tractor; a wrong implement makes the engine "wail".
S50. Itch.io blog, turbo functions for sound mods (Jun 2023, game not named). https://itch.io/blog/543595/new-turbo-functions-updated-for-all-sound-mods (web): turbo loop driven by motor load and real rpm, volume 0.5 indoors vs 1 outdoors, lowpass indoors; "more accurate turbo simulation, which is based on actual engine load."
E19. Hyundai/Hagerty survey, Overtake poll, SteelSeries, Tampere thesis. (web, search extract; pages returned 403/blocked): 78% of gamers call sound critical, 30% the most important part; only 26% say game sound matches real life (carmaker-commissioned survey, not about trucks); sim-racers prefer engine notes over music; engine and tyre sounds are exaggerated to give gameplay feedback.
E20. GDC Vault/GDC schedule: "Making a Car Sound Like a Car" (Turn 10, 2010) and "Gran Turismo 7 sound design" (GDC listing). (web, search extract): session listings only; no truck/bus audio talk found.

## 6. Player-derived feature checklist, ranked by how many sources here mention it

Count = distinct sources in this file (S, E ids) that mention the item as complaint, request, or shipped feature. "Players" = counts from real player posts only (S7-S16, S24, S25, S29-S31, S33, S35, S49, E1).

| # | Feature | Sources | Mentioned by |
|---|---|---|---|
| 1 | Turbo spool/whistle as its own layer, tied to boost/load, with a separate level control | 13 | S3, S4, S12, S13, S14, S18, S19, S20, S21, S41, S50, E6, E7 |
| 2 | Engine pitch/timbre driven by true RPM AND load (no loops that reset, no pitch steps) | 12 | S4, S24, S30, S31, S41, S43, S44, S46, S47, S48, S49, S50 |
| 3 | Recordings from the real vehicle with multi-mic (engine/intake/exhaust/cabin), by rpm | 11 | S8, S16, S18, S19, S20, S21, S35, S43, S45, E4, E15 |
| 4 | Engine brake / jake brake with proper sound and stages, per engine | 10 | S4, S13, S15, S16, S18, S19, S20, S21, S27, S42 (+E4, E9) |
| 5 | Visible engine strain under load (labouring, deepening, rpm dip on climb) | 10 | S19, S20, S24, S41, S43, S44, S46, S47, S48, S50 |
| 6 | Interior vs exterior difference; cab insulation; not "engine in the passenger seat" | 9 | S2, S3, S9, S11, S18, S38, S41, S44, E4 (+E2) |
| 7 | Each truck/engine sounds different (no shared loops, no "all sound the same") | 8 | S7, S8, S14, S16, S24, S28, S35, S37 (+E12) |
| 8 | Separate user sliders for engine, turbo, engine-brake/retarder, effects (and chase-cam level) | 6 | S1, S3, S10, S11, S12, S13 |
| 9 | Tyre/road noise per surface (asphalt, gravel, rumble strips, snow, water, wet) | 6 | S22, S25, S29, E2, E3, (+S26) |
| 10 | Air-brake hiss tied to pressure; compressor cycling; low-air warning | 6 | S5, S18, S19, S20, E2, E4 |
| 11 | Gear/clutch/gearbox sounds that follow the real shift (and shift-grind), not random | 6 | S18, S19, S20, S30, S49, E8 |
| 12 | Engine start, failed start, shutoff, engine-off silence | 6 | S4, S18, S19, S20, S38, E12 (+S30 "cannot switch off") |
| 13 | Horns: per-truck and real air-horn recordings | 6 | S6, S6b, S8, E3, E4, E2 |
| 14 | Turbo blow-off / bypass that scales with boost and fires only when it should | 4 | S18, S41, E6, E7 |
| 15 | Wind noise by speed and window opening; smooth closed-to-open window transition | 5 | S1, S2, S22, E2, E11 |
| 16 | Reverse beeper at sane volume, with an on/off option | 5 | S10, S17, S24, S30, E2 |
| 17 | Doppler and varied AI-traffic engine sounds | 5 | S1, S2, S9, E3, E2 |
| 18 | Reverb by place: tunnels, bridges, overpasses, environment | 5 | S1, S2, S19, S21, E2 |
| 19 | Cabin rattle, creaks, suspension bumps linked to speed/suspension, switches, key jingle | 5 | S18, S19, S21, E2, E10 |
| 20 | Distance and camera behaviour (rolloff, chase vs cockpit, low-mid kept at distance) | 5 | S11, S19, S20, S24, S43 |
| 21 | No fatiguing whine/drone; check long-drive listening | 4 | S12, S13, S41, S7 ("tediously boreing") |
| 22 | Engine sound must stay audible enough to judge gearing/shift points | 4 | S10, S15, S43, S44 |
| 23 | Retarder/engine-brake volume balanced, not too loud | 3 | S13, S16, E(retarder note in search extract) |
| 24 | Rain on roof and screen at believable level | 3 | S9, E2, E3 |
| 25 | No state-restore audio bugs (loops after load, audio dropout, parked-engine noise wall) | 4 | S30, S33, S40, S24 |
| 26 | Impacts/crash and object sounds that differ by object (snow, trees, signs) | 2 | S25, S32 |
| 27 | Realistic vs arcade engine-profile choice | 1 | S37 |
| 28 | Engine-off cabin ambience | 1 | S38 |

Caveat on ranking: items 3, 10, 12, 13, 19 are mostly seller feature lists, so their count shows modder supply more than player demand. Items 2, 7, 4, 1, 21 have the strongest PLAYER voice (S12, S13, S24, S30, S7, S15, S25, S28).

What players seem to notice first (inference, not a poll): the first things in complaints are loudness and mix (engine too loud/quiet inside, chase cam, rain, reverse beep), irritating turbo/high-frequency whine, "all trucks sound the same", and engine tone not following speed/load. After that come engine brake, then shift and air sounds. No source gave a ranking.

## 7. What players say is unreal in ETS2 sound that we can beat

Ordered by strength of evidence.
1. Everything sounds alike. FMOD era players say all trucks sound the same (S7), stock engines "sound nothing like their real life counterparts" and retarders are identical (S16), DAF/Iveco rated bad (S8). Beat it: one engine model per real engine (cylinders, turbo, exhaust), recorded or synthesised from that engine's firing order.
2. Engine brake / retarder is weak or generic: "more like a fart" (S15), same retarder for all (S16), only one `brake` parameter exists in the SCS engine event (S4), tail and downshift glitches in mods (E9). Beat it: staged Jake (2/3/6 cylinder) with attack/release tails, exhaust-pressure pitch, downshift handling, separate from retarder whine.
3. Turbo is a single looped whistle that some players find unbearable (S12, S13) or lacking on European trucks (S14); no blow-off event in stock (S4). Beat it: spool tied to boost, wastegate/bypass on lift-off, interior vs exterior filtering, a dedicated slider (S3 shows SCS already had to add one).
4. Cabin mix is unstable: engine "in the passenger seat", too loud with window open, too quiet closed (S9); chase cam too loud (S11); engine and brake hard to hear in some cabs (S10). Beat it: one physical cab filter model (transmission loss + structure-borne rumble) with window/door opening, plus separate chase/cockpit mixes.
5. Stock lacks surface-aware tyre, suspension, wind and rattle layers that volunteers add (E2, S22, E3, S21). Beat it: surface x speed x load matrix (asphalt dry/wet, gravel, rumble strips, snow later), tyre whine, cab rattle driven by suspension, wind by speed and window opening.
6. Shift sounds are random relative to gear pattern (E8), no clutch/gearbox detail in stock (S18, S19). Beat it: shift events driven by actual gear, rpm mismatch, range/splitter air actions, grind on missed shift.
7. Compressor and air-system behaviour is thin (S5 lists only air-brake one-shot and cut-off). Beat it: compressor cycling, governor, pressure drop on repeated braking, low-air alarm, dump valve, parking-brake release.
8. Volume sliders are too coarse: one slider moves engine, brakes and everything else (S11, S13). Beat it: separate engine / turbo / brake / cab / environment sliders from day one.
9. Wider genre warnings (apply to our build): loops that reset on throttle (S24), rev limiter noise at low speed (S30), reverse over-revving (S24, S30), unmutable parked engines (S30), audio dropouts (S33), looping sounds after load (S40). Add a test for each.
10. Old but useful reminder: some players do not care and listen to radio or music (S16, S8). Sound must be good, but its first job is not to be tiring on long drives (S7, S12, S41).

## 8. Notes on measurement

- Source totals: about 55 distinct URLs/pages (S1-S50 plus S6b, S6c, E1-E20 as lettered above); 36 were read on the page (web), the rest are search extracts.
- Where I wrote "(+E..)" the extra source supports the item but is a search extract only.
- Not found: any independent source for how SCS recorded sound for ATS/ETS2 after 2016 (only the TechRaptor/SCS 1.15 extract); any SnowRunner/Saber audio-team interview; any The Bus/TML audio interview content; any truck-specific GDC/ADC talk.
