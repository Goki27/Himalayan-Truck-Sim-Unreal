# People and animals beside the road, and what UE 5.8 Mass AI can do for us (research, 2026-10-31)

Producer question (31 Oct, via the head session): a LinkedIn post shows UE 5.8 Mass AI with 1,000 MetaHumans and 500 cars following Toronto's traffic rules. Can it help us with humans, traffic or anything?

This is research and a plan only. No code was written, nothing was run in the editor, nothing was downloaded into the project, and no file outside this doc was changed. The work belongs after roads, rivers and ground (the producer's order) and inside the feature freeze; it starts only on the producer's go.

Evidence tags: **[V]** the page itself was read; **[S]** a search summary only; **[OWN]** read in our repository or the installed engine `D:\UE\UE_5.8` (5.8.3); **[DOC]** already evidenced in one of our own docs (the doc is named); **DESIGN** an unsourced number, a design value and a risk (listed in section 8).

## 0. Summary and recommendation

**Answer to the producer.** Yes, it helps, but not the way the post suggests. What helps us from UE 5.8:

- the **way crowds are drawn**: instanced skinned meshes with animation on the GPU, and vertex-animation bakes;
- the **MetaHuman licence** and the new **MetaHuman Crowd** asset bake.

What does not fit:

- **Mass, ZoneGraph and MassTraffic as the brain.** Our own traffic already owns the hard part: narrow hill meetings, uphill right of way and the horn language. A second simulation would split the "who yields to whom" logic in two.
- **A thousand people on screen.** A Kumaon hill road shows tens at a time, not thousands.

**What to build** (phase P7, "life on the road", after roads, rivers and ground):

1. **People and animals become new kinds of road users inside our own `HtsTrafficCore`.** Kinds: walker, child group, load carrier, cow, dog, goat flock, monkey troop, mule.
   - They walk the verges that graph v2 already marks (edge kinds `edge_l`/`edge_r`, main 2da1b4a3d) and gather at real places: bazaars, bus stops, temples, schools and dhabas from OSM.
   - They reach the cars through the bodies the core already uses for obstacles and the player (`TrafficWorld::AddObstacle`, `Hts::Body`) [OWN].
   - Their step runs on the same worker task, with the same seeds and the same standalone tests.
   - No Mass, no ZoneGraph, no NavMesh.
2. **Drawing:**
   - Far: engine instanced skinned meshes with GPU animation tracks. This is the path the 5.8 MetaHuman Crowd plugin uses (`FSharedAnimTrackPool`, ISKM [OWN]) and the path Epic staff recommend over Animation Sharing [V].
   - Fallback: a vertex-animation bake (AnimToTexture), whose runtime is a plain mesh and material.
   - Near: a small pool (8 to 16) of skeletal actors under the Animation Budget Allocator.
3. **Characters:** MetaHumans (standard UE EULA since June 2025 [V]), baked down with the 5.8 MetaHuman Crowd editor pipeline (merged body, hair cards, baked skin [OWN, V]). Kumaoni clothes and the animals come from Fab or Blender (gap list, section 6).

**Frame cost budget, Epic 1080p, all DESIGN values, to be proven by the in-run toggle A/B of `Docs/PERF_STEP4_REPORT_2026-10-31.md`:**

| Thread | Budget | For |
|---|---|---|
| Game thread | ≤ 0.2 ms | |
| Worker threads | ≤ 0.4 ms | |
| GPU | ≤ 0.5 ms | at most 16 near and 150 far agents within 300 m |

- **The binding limit is the GPU.** The packaged build already sits at 15.15 ms GPU (60.0 fps) on `hairpin_dusk` [DOC: PERF_STEP4 section 1]. A crowd can only enter there if it pays for itself, for example from the measured Nanite shadow fixed cost (−0.7 to −0.9 ms, awaiting the producer) [DOC]. The look may never be lowered for it (master directive).
- **Reference point:** Epic's own City Sample is not a 60 fps model. Its documented GPU frame is 33.37 ms at 1080p with 50 % screen percentage [V].

**When:** after roads, rivers and ground, as section 9 orders it. Effort was estimated in `Docs/TRAFFIC_SYSTEM.md` as 3 weeks of code plus assets [DOC]; this study does not change that estimate.

**What the producer must decide (section 10):**
- that people never die under the truck (rating, tone);
- the clothes and art set;
- whether to buy the farm-animal pack;
- the order slot.

## 1. What UE 5.8 ships for crowds and traffic

### 1.1 The parts, read from the installed engine [OWN] (`.uplugin` flags, `D:\UE\UE_5.8\Engine`)

| Part | Where / version | Flag | What it is |
|---|---|---|---|
| MassEntity | `Engine/Source/Runtime/MassEntity` (moved out of the plugin; the plugin page says "DEPRECATED ... moved to the engine" [S]) | no flag on the 5.8 overview page [V] | ECS storage and processors (archetypes, chunks, queries), multithreaded by default (`mass.FullyParallel`) [V MassSample] |
| MassGameplay | plugin 0.4 | Experimental | spawner, LOD (High / Medium / Low / Off, no default distances published [V]), representation (actor or ISM), movement; "ISM animation is considered experimental" [V] |
| MassAI | 0.4 | Experimental | ZoneGraph navigation, avoidance, StateTree behaviour |
| MassCrowd | 0.4 | Experimental | "Spline based AI crowd system" on ZoneGraph lanes |
| ZoneGraph, ZoneGraphAnnotations | 0.5 | Experimental | authored lane graph; Epic staff, April 2025: no further development planned, cannot be built at runtime [DOC: TRAFFIC_SYSTEM 2.4, 16.1, forum 2596673] |
| StateTree, SmartObjects | 0.1 | no flag | behaviour trees as state machines; interaction spots |
| InstancedActors | 0.1 | Experimental | Mass-backed instanced actors |
| **MetaHumanCrowd (new in 5.8)** | 1.0.0 | Experimental | Mass + MassCrowd + Mover + SmartObjects; near = spawned actor, far = instanced skinned mesh with shared GPU animation tracks; editor pipeline merges body, converts grooms to cards, bakes skin; stats library (alive / on screen / as actor / as ISKM) |
| AnimToTexture | 2.1 | Experimental | editor bake of skeletal animation into textures (vertex animation); "only one LOD" [V blog] |
| AnimationSharing | 1.0 | no flag | leader-follower pose sharing; Epic staff June 2026: "much slower than the ISKM approach" [V forum 2734825] |
| AnimationBudgetAllocator | 1.0 | no flag | caps skeletal animation ms; `a.Budget.BudgetMs` default 1.0, example 1.0-2.5 ms by view-distance quality [V] |
| UAFMass | 0.1 | Experimental | the new animation framework bridged to Mass |
| MassTraffic | not in the engine | | exists only in the City Sample project [DOC: TRAFFIC_SYSTEM 2.4] |

The 5.8 roadmap promised a "Mass Entity framework major overhaul" and a MassCore module. In the 5.8 preview thread a user could not find MassCore, and Epic's James Keeling named a new chunk processing queue (`mass.UseProcessingQueue`, "faster on high core count devices", no figures) and Iris replication "still being worked on" [V forum 2733180]. Whether MassCore shipped in 5.8 final was not found; the official 5.6-5.8 release notes pages rendered empty to the reader.

### 1.2 Cost per agent: what is published
- **No Epic figure for Mass milliseconds per agent was found**, for any 5.x version or for City Sample, and no LOD radii either. The Unreal Fest 2022 talk (Mario Palmero, "Large numbers of entities with Mass") was found by title only.
- **City Sample (Matrix Awakens):** 35,000 simulated pedestrians and 17,000 simulated vehicles on a 4.1 × 5.0 km city (a press stats list, no source named [V]; a second article attributes the counts to Epic [S]). Epic's own page:
  - "hundreds of crowd characters" visible;
  - the closest ones fully rigged MetaHumans, distant ones "vertex-animated Static Meshes generated from the MetaHumans";
  - requirements: a 12-core 3.4 GHz CPU, 64 GB RAM, RTX 2080, 8 GB VRAM;
  - GPU frame 57.50 ms at native 4K and 33.37 ms at 1080p with 50 % screen percentage [V].
- **Representation is what costs** (the only independent A/B found). Yeonju Cho, June 2026, RTX 3070, 1080p at 90 %, no Mass, UE version not stated, 6,072 agents [V 80.lv]:

  | | Skeletal mesh | VAT + HISM |
  |---|---|---|
  | Game thread | 34.15 ms | 0.66 ms |
  | GPU | 32.00 ms | 17.51 ms |
  | Draw calls | 21,369 | 276 |
  | Fps | 28.4 | 57.3 |

- **MetaHuman Crowd scale claim:** "tens to thousands of characters" and "runs on all Unreal Engine target platforms" [V 5.8 release notes]; "hundreds on mobile and thousands on higher-end platforms" [V 80.lv, gamesbeat]. No ms or fps given. Epic's crowd page says: "use caution when shipping with it" [V].
- **Not usable as evidence:**
  - A Politecnico di Torino thesis (2026) says Mass is "stabilizing at approximately 800 fully-simulated agents", with avoidance and representation the overhead, but gives no ms, hardware or version [V].
  - Vendor claims (80,000 agents at 60 fps, 0.13-0.41 ms per AI character) give no hardware or method [S].
- **Known issues:** editor crashes with `MassAgentComponent` in 5.6 (Aug 2025) [S]; the MassTraffic crash and jam threads in our traffic doc [DOC: TRAFFIC_SYSTEM 16.1].

### 1.3 Licences
- **City Sample and its packs** (Crowds: 6 bodies, 12 heads, 10 grooms; Vehicles: 13 drivable): "licensed for use only in Unreal Engine-based products, including commercial projects" [V cgchannel 2022]; Fab tag "UE-Only Content" [S]. The Fab page itself refused (403), so read the licence on the producer's Fab account before any use. This is not legal advice.
- **MetaHuman** (since 4 June 2025):
  - covered by the standard Unreal Engine EULA;
  - usable in other engines;
  - counted as non-engine products (no 5 % royalty);
  - free under USD 1 M a year of revenue;
  - not to be used to train AI models [V cgchannel 2025].
- **RigLogic / DNA:** open-sourced under MIT in 5.8 [V 80.lv].
- **MetaHuman Crowd sample content:** licence not found.

### 1.4 MetaHumans in crowds: memory and GPU
- **Epic's LOD specification, in vertices (not triangles)** [V platform-support page]:
  - head LOD0-7: 24,000 / 12,000 / 6,000 / 2,500 / 1,300 / 560 / 270 / 130;
  - body LOD0-3: 30,500 / 7,600 / 3,350 / 1,507;
  - hair strands 50,000 / 25,000 (LOD0-1); cards 30,000 to 1,500 (LOD0-4); hair mesh 500 / 250 / 100 (LOD5-7);
  - textures up to 8,192 on PC.
  - Epic's caveat: "doesn't mean that each MetaHuman will use exactly these numbers".
- **How crowds stay cheap** [V crowd docs, OWN headers]:
  - Strand grooms become card meshes; LOD3 is "the highest quality LOD for card-based hair".
  - Far characters drop the post-process Anim Blueprint (ISKM has "no support for anim blueprint" [V forum]).
  - Only the needed LODs are kept; scalable face normal maps use "a magnitude less memory" [V gamesbeat].
  - Instead of one animation track per character, a few looping tracks at fixed phase offsets are shared per sequence, plus a small pool of blend tracks (`MetaHumanMassSharedAnimTrackPool.h`; default blend 0.25 s, 1-20 tracks per sequence [OWN]).
- **Memory per character and GPU ms per MetaHuman: not found.** Our own measurement is the only way (section 9, step P7c).
- **On our laptop** (RTX PRO 4000 Blackwell Laptop, 16 GB; [DOC: PERFORMANCE A]):
  - Packaged Epic 1080p runs 65-80 fps on the drives, GPU-bound, with the game thread around 5 ms [DOC: PERF_STEP4 summary].
  - VRAM: 12.19 GB was in use with the editor idle (all processes, one reading) [DOC: PERFORMANCE B].
  - Hence: a near pool of at most 16 full skeletal characters at body LOD1-2 with card hair; everything else ISKM at LOD3+ or vertex-animated; never strands. All DESIGN until measured.

## 2. Who is on and beside the road in Kumaon, and how drivers react

### 2.1 What the law and the State say
Already in our docs, read from the Motor Vehicles (Driving) Regulations 2017 and Uttarakhand pages [DOC: TRAFFIC_SYSTEM 4.1, HILL_TRAFFIC_BEHAVIOUR row 27]:
- **Speed:** 25 km/h near schools, hospitals and work zones, and on roads with no footpath where people walk on the carriageway (Reg 16(5), S.O. 1522(E)).
- **Animals:** reduce speed, pass with space, stop if they are crossing (Reg 25). Uttarakhand Traffic Police: cows and buffalo move forward, dogs and monkeys may back up.
- **Horn:** not needless, none in silence zones (Reg 23; MV Act s.194F since 1 Sep 2019 [S]). The Uttarakhand Transport Department tells drivers to "always use horn on curves and bends on hill routes" [S Announcement-12].
- **Pedestrians:** Reg 5 asks for special care around pedestrians, cyclists, children, the elderly and disabled people (secondary legal site [S]). The exact text could not be re-read this pass: the gazette PDFs are scans.

### 2.2 Numbers found

| Topic | Figure | Source |
|---|---|---|
| Pedestrians killed, India | 32,825 of 168,491 deaths in 2022 (19.5 %); 35,221 of 172,890 in 2023 (20.4 %); share was 8.7 % in 2012 | MoRTH via OpenCity [V], PTI [S] |
| Uttarakhand road deaths | 1,042 killed in 2022; 1,054 killed in 2023 | state data via ETV Bharat [S], state transport table [S] |
| Uttarakhand pedestrian or animal-crash deaths | **not found** (Indiastat paywall; MoRTH 2023 PDF did not render) | |
| Walking speed, design | 1.2 m/s crossing speed in IRC:103; Indian 15th-percentile crossing speeds lower | IIT Kanpur thesis abstract [S] |
| Walking speed, measured | free-flow 1.576 m/s on sidewalks, 1.340 m/s in precincts (19 sites, 5 cities) | Rastogi, Ilango & Chandra 2013, Eur. Transport 53 [V] |
| Walking on hill gradients | linear speed-density; free-flow speed differs by about 37 % from flat Indian sites (Shimla, Dharamshala, 3-7.5 %); uphill slower than downhill | Gupta, Singh & Pundir, Transp. Res. Procedia 2017 [S]; Naidu et al. [V] (no m/s values) |
| Pedestrian crossing gaps | lognormal; smaller than in developed countries; vehicle speed matters for spatial, not temporal, gaps; rolling-gap crossing | Pawar & Patil 2015, Safety Science 86 (2016) [S] |
| Footpath width | 1.8 m residential, 2.5 m commercial (IRC:103 cl. 6.1.5.2) | ITDP handout, secondary [S] |
| Crossing warrants | IRC:103 kept the 1988 PV² warrants (1980s flows) in 2012; revised values proposed | Jain & Rastogi, Transport 2020 [V] |
| Children to school | 60.6 % of children aged 6-14 travel at least 1 km; 47.3 % of those walk (national); an Almora report of 30 min plus about 6 km on foot | NSO household travel survey [S]; The Quint [S] (anecdote) |
| Load carriers | Uttarakhand farm women carry 30-40 kg on their backs; fodder 2-4 h a day; Himalayan average about 2.5 km a day with 14-18 kg | krishikosh [S]; serialsjournals [S] |
| Hill road shoulder | 1.0 m earthen shoulder on the valley side used for the crash barrier or parapet; at least 0.6 m drain on the hill side | MoRTH circular [S] |
| Stray cattle, India | about 50 lakh stray cattle and 153 lakh stray dogs (Livestock Census 2019) | DAHD Lok Sabha reply [S] |
| Animal crashes | more than 550 deaths involving stray animals (2015, national); Uttar Pradesh 2018: 1,842 crashes, 933 deaths | road ministry via AFP [S]; The Hitavada [S] |
| Wildlife roadkill | NH-74 Haridwar Forest Division: 222 roadkills on 30 km in 7.5 months, clustered at animal trails; 26 leopards in a decade on 27 km (Haridwar-Najibabad) | WII thesis record [S]; WII scientist in the news [S] |
| Macaques | 5 groups each using 1.1-1.7 km of an 11 km NH (Madhya Pradesh), 54 killed in a year; Rajaji corridor: people "stop their cars to feed them" | Pragatheesh 2011, JoTT 3(4) [V]; WTI [V] |
| Goats and sheep | average flock 175 sheep and 60 goats per breeder (Uttarkashi, Pithoragarh) | CGIAR report [S] |
| Mules | Kedarnath route 2023: 6,933 registered, 115 dead in 2 months; official capacity 5,000 | The Wire [S]; ThePrint [S] |
| Kainchi Dham (on our corridor road) | 9 km from Bhowali; about 0.8 million visitors a year before, 2.4 million in 2024; on 15 June the Bhowali-Kainchi road is closed from 08:00 on the 14th to 19:00 on the 15th, with 15 parking areas and shuttles | Wikipedia citing the district [V]; ETV Bharat [V] |
| Horn use | about 3 horn blows per km for "normal usage" vehicles | SAE 2024-28-0178 [S] |
| **Per-km densities of walkers or animals on Kumaon roads** | **not found** in any study | |

### 2.3 Where (for the spawn spots)
- **Bazaars on the road:** Almora Lala Bazar and Mall Road, Kosi Bazaar, Ranikhet Sadar Bazaar, Bhowali chauraha. Commons photos exist for each (section 7). No footfall counts.
- **Bus stops and taxi stands:** shared jeeps stop where a passenger waves [DOC: HILL_TRAFFIC_BEHAVIOUR row 28].
- **Temples:** Kainchi Dham, with daily crowds and the 15 June mela closure.
- **Schools:** children walk kilometres on road edges at the start and end of the school day.
- **Villages with no footpath:** 25 km/h by law. Women with fodder loads walk the verges.
- **Cattle** stand or lie on the carriageway (Commons category "Cattle on roads in Uttarakhand").
- **Monkeys** gather where people feed them.

## 3. How they meet our cars

### 3.1 Should pedestrians and animals be a Mass layer, or entries in our own subsystem?
**Entries in our own subsystem.** Reasons:
1. **One brain decides who yields.** A walker on a 5.6 m road is exactly a meeting problem: the truck slows, honks, passes with a lateral gap, or waits.
   - The meeting director, the horn language (`DriverEvent`, `FHtsTrafficHornTap`), the 25 km/h cap and the player's body all live in `HtsTrafficCore` [OWN].
   - A Mass world beside it would need a two-way bridge every step, and every yield rule would exist twice.
2. **Our roads are not ZoneGraph lanes.** ZoneGraph cannot be built at runtime and gets no more development [DOC]. A NavMesh over a 1:1 mountain corridor is a large build for a strip a few metres wide.
   - Our graph v2 already carries the verge strips (`edge_l`/`edge_r` runs [s0, s1, kind, slope]) [DOC: traffic Phase 3 memory, main 2da1b4a3d].
3. **Same tests, same determinism.** The core is plain C++ with a standalone runner (519/519 green at the last count) and seeded randomness [DOC]. Walkers become scenarios ("a child group at a hairpin apex", "cows lying across a single-lane bend") like the 20 Phase 3 scenarios.
4. **Same budget discipline.** The core step is 1.4 ms median on the real map since 0f57665e0 [DOC]. A walker on a verge is a one-dimensional agent (station along the edge, lateral offset): far cheaper than a vehicle.
5. **Mass is Experimental** (0.4 for the gameplay, AI and crowd plugins) and was overhauled again in 5.8 [OWN, V]. Shipping on it repeats the risk our traffic doc already rejected [DOC: TRAFFIC_SYSTEM 5].

**What we still take from Epic:** the representation (ISKM with shared GPU animation tracks, or a vertex-animation bake), the Animation Budget Allocator for the near pool, and the MetaHuman Crowd editor pipeline as an offline asset bake. Its runtime Mass processors are not used.

### 3.2 Kinds and rules (sourced where a source exists, else DESIGN)

| Kind | Moves | Reaction to a vehicle | Source |
|---|---|---|---|
| Walker, adult | along the verge at 1.2-1.6 m/s, slower uphill; steps to the hill-side wall or into a bay when a heavy vehicle passes | crosses only with an accepted gap (lognormal, shorter than Western values) | speeds [V Rastogi 2013, S IRC:103]; gaps [S Pawar & Patil]; stepping aside **DESIGN** (photos to confirm) |
| Child group (school times) | 2-6 children, slower, bunched; morning and afternoon windows | less predictable; drivers drop to 25 km/h | Reg 16(5) [DOC]; group size and windows **DESIGN** |
| Load carrier (fodder, firewood) | slow (the Haryana comparison: 42.8 kg at 3.4 km/h [S]); wide load; cannot step aside quickly | the vehicle waits or passes slowly | [S]; hill pace **DESIGN** |
| Cow or buffalo | stands or lies on the carriageway; walks slowly forward when honked | "cows and buffalo move forward"; stop if crossing | Reg 25 + Uttarakhand Traffic Police [DOC] |
| Dog | lies on the verge or road; may chase; backs up | "dogs ... may back up" | [DOC] |
| Goat or sheep flock | flock of tens fills the road; herder walking behind | wait or creep through at walking speed | flock size [S CGIAR]; road behaviour **DESIGN** |
| Monkey troop | sits on parapets at feeding spots; darts across | "monkeys may back up"; brake hazard | [DOC]; feeding spots [V WTI] |
| Mule train | on pilgrim routes, single file | wait or pass slowly | [S]; Kumaon presence **DESIGN** |

**Driver side** (extends the existing driver; no new brain):
- 25 km/h cap where walkers are present and there is no footpath.
- A horn tap before passing a walker at a bend, using the horn rules already in the core.
- Lateral clearance as for a body.
- A stop for crossing animals.
- Patience before a honk at a blocking cow, in seconds as in the horn studies of HILL_TRAFFIC_BEHAVIOUR S6 [DOC].

**Player side:**
- Walkers react to the player's truck as to any vehicle: the player is a road user like any other, rule 2 of the traffic doc [DOC].
- They react to the player's horn through `SetPlayerSignals`, which already exists [OWN].

**Contact:** people and animals never die under the truck. They step clear early; if a contact is still predicted, the AI vehicle stops, and the player's truck gets a fail state or a penalty. This is a **producer decision** (rating and tone).

### 3.3 The cost, step by step (DESIGN until measured)
- **Simulation:**
  - at most 300 agents in the active ring, at 10 Hz near and 2 Hz far;
  - a one-dimensional state of about 64 bytes each;
  - inside the existing worker step, ≤ 0.4 ms.
- **Game thread:** writing instance transforms and animation track indices, ≤ 0.2 ms. The UI rule of 31 Oct applies: no WaitStep in per-frame paths; the game thread reads a cached copy.
- **GPU:** ≤ 0.5 ms for at most 16 near and 150 far. Shadows from far crowds are off beyond a distance, and must be checked visually.
- **Measured with:** `stat HtsTraffic` and the in-run 2-s toggle (people on/off), paired over 25 segments, on `highway_noon`, `hairpin_dusk` and a bazaar drive. Same-camera crops are taken against the noise floor (method in PERF_STEP4).

## 4. Ideas from the post that fit us
The post itself could not be read: LinkedIn returned HTTP 999 and the author's ArtStation returned 403.
- **Confirmed:** Roberto Filip's own forum post describes a "Toronto Waterfront Digital Twin (2020-2023)", "a 2km² 1:1 scale city environment" [V forum 2739881]. A search summary says his work used live traffic camera feeds and Toronto Open Data [S].
- **Not confirmed:** the 1,000 MetaHumans and 500 cars. The likely engine side is the 5.8 MetaHuman Crowd plugin (section 1.1).

Ideas that fit us:
1. **Rules from the region's own standards, as data.** We already do this for signs (IRC + OSM, the C++ `Signs` stage [DOC: ROAD_SIGNS]) and for right of way (`TRAFFIC_RIGHT_OF_WAY.md`). Extend the same pipeline to people:
   - school, cattle and pedestrian warning signs (gap list row 14, MISSING [DOC: ROAD_ENV_GAP_LIST]);
   - zebra crossings and bus stops from OSM crossing and stop tags;
   - 25 km/h zones from village extents.
   Each sign then also drives the AI: a school sign starts the 25 km/h and child rules.
2. **A live debug view of the rules.** Our editor panel draws roads only (`SHtsTrafficPanel`, `DrawDebugLine` [OWN]). Add an overlay for each agent's state and claim, showing who yields to whom, the meeting director's stage, the walker's chosen gap and the horn events. It is the fastest way to show the producer that the rules are real and to debug them; editor-only, never shipped.
3. **Real counts to calibrate density.** He used city traffic cameras and open data. We have no Indian equivalent found; our substitute is counting people and animals in CC photos of the actual places (section 7) and the Kainchi Dham figures.
4. **Not for us:** 1,000 people on screen, a city digital twin, signal phases (the hills have none [DOC]).

## 5. Fit with what exists (read, not changed)
- **`Plugins/HtsTraffic`** [OWN]:
  - core `HtsTrafficCore`: plain C++ with tests; `TrafficWorld::AddObstacle(Body)`, the bodies per road, the player's body and parts, horn events, `SetPlayerSignals`;
  - UObject layer `UHtsTrafficSubsystem`: ISM far bodies, tier-A actors, horn voices capped at `MaxHornVoices` 4.
  - New kinds go into the core as agents with their own step function; the subsystem draws them.
- **Budget table:** traffic High is 1.2 ms on the game thread and 1.8 ms on workers [DOC: TRAFFIC_SYSTEM 11]. People and animals get their own line, not a share of it.
- **Asset gap list** [DOC: ASSET_GAPS #8, #9]:
  - MetaHuman with a traditional kurta outfit and an NPC animation pack (Fab);
  - "Animated Farm Animals & Farmer" (Cubic, Fab): cows, bulls, goats, dogs, sheep, horse.
  - Monkeys or langurs and mules are not covered.
  - The Fab licence tier must be read on the producer's account.

## 6. Art needed (none of it in the project today [DOC: ASSET_GAPS row "Pedestrians and animals: missing"])
- **People:**
  - MetaHuman bodies and faces of the region;
  - clothes: men in kurta-pajama or trousers with a sweater or shawl and a Pahadi cap; women in saree or salwar-kameez with a shawl; school uniforms; load slings;
  - animations: walk, slope walk, idle, step-aside, carry, wave the jeep down, sit on a parapet.
- **Animals:** cows (hill breed, small), buffalo, dogs, goats, sheep, rhesus macaques and langurs, mules.
- **Look rule:** each piece is shown as a game frame beside a CC photo of the real place (the producer's standing rule).

## 7. Reference photos (Wikimedia Commons; licence per file, check each file page) [V]
- Cattle on roads in Uttarakhand (6 files): https://commons.wikimedia.org/wiki/Category:Cattle_on_roads_in_Uttarakhand; India (63 files): https://commons.wikimedia.org/wiki/Category:Cattle_on_roads_in_India
- Streets in Uttarakhand (40 files: Almora bazaar, Kosi Bazaar, Ranikhet market entrance, Bhowali Chouraha, Nainital market): https://commons.wikimedia.org/wiki/Category:Streets_in_Uttarakhand ; street vendors: https://commons.wikimedia.org/wiki/Category:Street_vendors_in_Uttarakhand
- Mountain roads in Uttarakhand (80 files): https://commons.wikimedia.org/wiki/Category:Mountain_roads_in_Uttarakhand ; Roads in Uttarakhand (women carrying fodder): https://commons.wikimedia.org/wiki/Category:Roads_in_Uttarakhand
- Macaques by state: https://commons.wikimedia.org/wiki/Category:Macaca_mulatta_in_India_by_state_or_territory

## 8. Risks

| # | Risk | Why | Mitigation |
|---|---|---|---|
| R1 | GPU budget at the hairpin | the GPU is already at 15.15 ms on `hairpin_dusk` [DOC]; any crowd cost there drops fps | budget ≤ 0.5 ms (DESIGN), offset by a measured saving, in-run A/B gate; never lower the look |
| R2 | Experimental engine parts | ISKM animation, MetaHuman Crowd and AnimToTexture are Experimental [OWN, V]; Epic: "use caution when shipping" | runtime path limited to ISKM rendering (or plain static mesh + material for VAT); the Experimental editor tools only bake assets; a fallback (VAT) chosen at P7c |
| R3 | No density data | no per-km figures for walkers or animals on Kumaon roads were found | count from CC photos per place type; label every density DESIGN; producer looks at frames beside photos |
| R4 | Unread primary texts | IRC:103-2012 is an image scan; MV Driving Regs 2017 gazette and MoRTH 2023 PDFs did not render | read offline (OCR) before P7b; the numbers above from secondary sources are marked [S] |
| R5 | Rating and tone | hitting people or animals | producer decision: no deaths, fail state or penalty |
| R6 | Licences | City Sample content is UE-only [V]; the MetaHuman Crowd sample licence not found; Fab packs per account tier | read on the producer's Fab account; MetaHuman under the standard EULA [V] |
| R7 | Art volume | regional clothes, animals, animations: none in the project | Fab first, then Blender (asset order rule) |
| R8 | Design values in this doc | walker step-aside, child group size and times, load-carrier hill pace, flock road behaviour, mule presence in Kumaon, every budget number, agent counts | each is a test parameter that can be changed in one table; each needs a photo or a measurement before the producer signs off |

## 9. Order (after roads, rivers and ground; each step needs the producer's go)
- **P7a, evidence (no code, about 2 days):**
  - OCR IRC:103-2012 and the MV Driving Regulations 2017 gazette;
  - count people and animals per photo in the Commons categories by place type (bazaar, bus stop, village, open road, hairpin);
  - read the Fab licences on the producer's account;
  - output: a density table with sources.
- **P7b, core (TDD, in a private copy as Phase 3 was):**
  - new agent kinds in `HtsTrafficCore` on graph v2 verge runs and OSM spots;
  - driver reactions (25 km/h, horn, clearance, stop for crossing);
  - scenarios first (red), then code;
  - break tests: a flock blocking a single-lane hairpin, a child stepping out at a blind bend, cows lying in a passing bay, the player honking repeatedly, 1,000 agents spawned at once, an empty verge graph.
- **P7c, representation spike (measured):**
  - one walker and one cow as ISKM with shared tracks versus a VAT bake, in a test level;
  - in-run toggle A/B on the three drives; pick the path that meets ≤ 0.5 ms GPU with no visible loss.
- **P7d, assets:**
  - MetaHuman bake with the crowd pipeline (cards, merged body);
  - regional clothes; animals from Fab or Blender;
  - frames beside photos.
- **P7e, places:** bazaars, bus stops, Kainchi Dham (with the 15 June closure as an event), schools with time windows, villages.
- **P7f, debug overlay and tuning:** the rule overlay of section 4; density dials per quality level in the budget governor.

Effort: 3 weeks of code (TRAFFIC_SYSTEM section 13, P7) plus assets; not re-estimated here.

## 10. Producer decisions
1. Go for P7 in this slot, after roads, rivers and ground.
2. People and animals never die; the contact rule.
3. The art set: MetaHuman plus Fab clothes and animals, and the budget for any purchase.
4. The density dials shown to players (off / low / real).

## 11. Sources

| # | Source | Read | Used for |
|---|---|---|---|
| 1 | Installed engine `D:\UE\UE_5.8\Engine\Plugins` (`.uplugin` files), `Engine/Source/Runtime/MassEntity`, MetaHumanCrowd headers (`MetaHumanMassSharedAnimTrackPool.h`, `MetaHumanMassCrowdVisualizationTrait.h`, `MetaHumanCrowdStatsLibrary.h`) | OWN | flags, versions, crowd design |
| 2 | https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-mass-entity-in-unreal-engine | V | MassEntity status |
| 3 | https://dev.epicgames.com/documentation/unreal-engine/overview-of-mass-gameplay-in-unreal-engine | V | LOD levels, ISM animation experimental |
| 4 | https://forums.unrealengine.com/t/mass-entity-5-8-preview/2733180 | V | 5.8 overhaul state |
| 5 | https://dev.epicgames.com/documentation/metahuman/metahuman-5-8-release-notes-in-unreal-engine | V | MetaHuman Crowd claims |
| 6 | https://dev.epicgames.com/documentation/metahuman/create-metahuman-crowds-in-unreal-engine ; https://dev.epicgames.com/documentation/metahuman/metahuman-crowds-in-unreal-engine | V | Experimental warning, ISKM, cards |
| 7 | https://dev.epicgames.com/documentation/unreal-engine/city-sample-project-unreal-engine-demonstration | V | City Sample crowds, GPU ms, requirements |
| 8 | https://playfront.de/en/the-matrix-awakens-unreal-engine-5-demo-verfuegbar-beeindruckende-stats/ | V | 35,000 / 17,000 counts |
| 9 | https://80.lv/articles/6-000-agents-on-one-game-thread-novel-high-performance-framework-for-gpu-driven-crowd-systems | V | skeletal vs VAT A/B |
| 10 | https://forums.unrealengine.com/t/animbank-and-instanced-skinned-mesh-component/2734825 | V | Epic recommendation ISKM + AnimSequenceTransformProvider |
| 11 | https://dev.epicgames.com/documentation/unreal-engine/animation-budget-allocator-in-unreal-engine | V | budget cvar |
| 12 | https://dev.epicgames.com/documentation/metahuman/platform-support-and-lod-specifications-for-metahumans ; .../controlling-metahuman-levels-of-detail-lods-in-unreal-engine | V | LOD vertex counts, card hair |
| 13 | https://www.cgchannel.com/2022/04/download-epic-games-free-city-sample-assets-for-ue5 | V | City Sample licence and pack contents |
| 14 | https://www.cgchannel.com/2025/06/you-can-now-sell-metahumans-or-use-them-in-unity-or-godot/ | V | MetaHuman licence |
| 15 | https://80.lv/articles/populate-your-ue5-8-worlds-with-metahuman-crowds ; https://gamesbeat.com/epic-games-launches-metahuman-5-8-to-create-real-time-game-character-crowds/ | V | crowd scale, RigLogic MIT, normal-map memory |
| 16 | https://github.com/Megafunk/MassSample | V | threading cvars, API churn warning |
| 17 | https://webthesis.biblio.polito.it/id/eprint/39951 | V | 800-agent remark (not used as a number) |
| 18 | https://forums.unrealengine.com/t/lfw-paid-roberto-filip-senior-ue5-technical-director-technical-artist/2739881 | V | the post's author and project |
| 19 | https://teletype.in/@hardway/anim2texture | V | AnimToTexture in City Sample, one LOD |
| 20 | https://opencity.in/road-crashes-in-2023-pedestrians-left-high-and-dry-as-fatalities-mount/ | V | pedestrian deaths 2022-23 |
| 21 | https://ideas.repec.org/a/sot/journl/y2013i53p5.html (Rastogi, Ilango & Chandra 2013) | V | walking speeds |
| 22 | https://journals.vilniustech.lt/index.php/Transport/article/view/12474 (Jain & Rastogi 2020) | V | PV² warrants history |
| 23 | https://www.iitk.ac.in/transEL/thesis%20abstracts/Akhil-Tiwari_16103401_abstract.pdf | S | IRC:103 1.2 m/s |
| 24 | https://www.itdp.in/wp-content/uploads/2014/04/11.-Footpath-Design_Handout.pdf | S | IRC:103 footpath widths |
| 25 | https://publications.iith.ac.in/publication/critical-gap-estimation-for-pedestrians-at-uncontrolled-mid-block-1 | S | pedestrian gaps |
| 26 | https://ph04.tci-thaijo.org/index.php/SUJST/article/view/14975 | V | uphill/downhill walking |
| 27 | https://morth.gov.in/sites/default/files/circulars_document/MoRTH_Website%20Circulated.pdf | S | hill shoulder and drain |
| 28 | https://www.dahd.gov.in/sites/default/files/2025-04/LS2014.pdf | S | stray cattle and dogs |
| 29 | https://threatenedtaxa.org/index.php/JoTT/article/view/674 (Pragatheesh 2011) | V | macaque groups and deaths |
| 30 | https://old.wti.org.in/?p=3189 | V | macaque feeding on the Haridwar-Dehradun road |
| 31 | https://digitalrepository.wii.gov.in/items/8a4b0e28-12c4-4a6f-81fe-246a3c4d607f | S | NH-74 roadkill |
| 32 | https://cgspace.cgiar.org/bitstreams/53e76ea0-0a9c-4100-93ca-543e869293c3/download | S | flock sizes |
| 33 | https://thewire.in/rights/115-equines-died-on-char-dham-route-in-two-months-hc-issues-notice-to-uttarakhand-govt ; https://theprint.in/ground-reports/kedarnath-pilgrimage-is-injuring-mules-8000-overworked-animals-1-medical-shelter/2124601/ | S | mules |
| 34 | https://en.wikipedia.org/wiki/Kainchi_Dham ; https://www.etvbharat.com/en/!bharat/kanchi-dham-foundation-day-turn-out-of-devotees-expected-to-cross-5-lakh-on-june-15-enn25061202627 | V | Kainchi Dham visitors and closure |
| 35 | https://transport.uk.gov.in/upload/announcements/Announcement-12.pdf | S | horn on hill curves |
| 36 | https://saemobilus.sae.org/papers/reliability-assessment-audio-generating-devices-horn-2024-28-0178 | S | horn blows per km |
| 37 | https://news.careers360.com/nso-survey-rte-act-50pc-students-walk-school-1km-radius-national-statistics-office-travel-cost-urban-rural-population-nhts-report | S | children walking to school |
| 38 | https://krishikosh.egranth.ac.in/handle/1/77200 ; https://serialsjournals.com/abstract/38653_37.pdf | S | head and back loads |
| 39 | Our docs: `TRAFFIC_SYSTEM.md`, `Research/HILL_TRAFFIC_BEHAVIOUR.md`, `PERFORMANCE.md`, `PERF_STEP4_REPORT_2026-10-31.md`, `ASSET_GAPS.md`, `ROAD_ENV_GAP_LIST.md`, `ROAD_SIGNS.md` | DOC | law, budgets, measured frame times, assets |

**Refused or unreadable:**
- 403: Fab listings, unrealengine.com 5.8 news, the author's ArtStation, factly.in.
- Other errors: LinkedIn (HTTP 999); invenglobal (HTTP 500); transport.uk.gov.in data and Do's pages (404); eparlib (DNS).
- Scans or no text: IRC:103-2012 and IRC:52-2019 (law.resource.org), the MoRTH 2023 report, the Kerala Police circular on the 2017 Regulations.
- Rendered empty: the dev.epicgames.com 5.6-5.8 release notes.
