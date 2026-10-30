# Roadside / environment dressing in reference games: checklist for Kumaon

Research date: 2026-10-30. Web research only; nothing built, no game files opened.
Purpose: list every road and roadside dressing item that the reference games ship, so our
Indian (Kumaon / Uttarakhand) set misses nothing.

## How to read this

Games: **E** = Euro Truck Simulator 2, **A** = American Truck Simulator (both SCS),
**SR** = SnowRunner, **MR** = MudRunner/Spintires, **AR** = Alaskan Road Truckers,
**TB** = The Bus (TML), **OM** = OMSI 2, **BN** = BeamNG.drive (Italy/Utah), **FH** = Forza Horizon 4/5,
**TMI** = Truck Masters: India (Highbrow Interactive, the closest Indian commercial truck sim),
**MOD** = Indian map mods for ETS2.

Evidence: **V** = the source text was read in this session and confirms the item.
**K** = known from the games themselves (seen in play / well-known), and the linked source is the
closest page for that category, not proof of the exact item. Treat K rows as "check in game before
quoting". Source ids (S1..) are listed at the end.

The last column is the Kumaon equivalent we need, so the table doubles as our build list.

---

## 0. The SCS map item types (the skeleton everything hangs on)

| SCS item type | What it places | Ev | Src | Our UE equivalent |
|---|---|---|---|---|
| Road | spline road with "road look", terrain profile both sides, 3 railing slots, 2 repeating-model slots, 3 vegetation slots (sparsity + from/to distance), "shoulder blocked" | V | S2 | road spline actor carrying a "road look" bundle (railing + posts + vegetation + profile) |
| Prefab | pre-built junction / rest area / fuel station / toll / depot with AI lanes and spawn points | V | S1, S34 | prefab Blueprint / Level Instance with lanes |
| Building | repeated building rows along a curve (building schemes) | V | S1 | spline-spawned building rows |
| Model | single static object (sign post, bin, shrine, house) | V | S1 | static mesh / HISM |
| Sign | sign post + panel(s) + text from templates | V | S1, S5 | sign kit: post + panel + text template |
| Curve | continuous object along a spline (fences, walls, wires, pipes) | V | S1 | spline mesh actor |
| Bezier patch | free terrain patch (fields, quarries, embankments) | V | S1 | landscape spline / mesh patch |
| Cut plane | hides geometry behind it for streaming / performance | V | S1 | HLOD / cull volume |
| Mover | animated object on a path (ferries, cranes, flags, rotating blades) | V | S1 | spline mover / anim BP |
| Walker | pedestrian / animal on a path | V | S1 | walker spline (people, cows, goats, monkeys) |
| Terrain | free terrain item with profile + material | V | S1, S3 | landscape edits |
| Trajectory | hand-drawn AI lane (parking lots, depots) | V | S3 | AI lane spline |
| Far Model | scenery shown beyond the 1500 m view distance, max 4-5 per sector | V | S3 | far-peak impostors / HLOD (Nanda Devi, Panchachuli ridge) |
| Hookup (1.47) | dynamic parked vehicles with spawn probability, LOD, fixed seed | V | S3 | parked-truck / jeep spawner with probability |
| Visibility Area | shows / hides assigned objects when the player is inside | V | S3 | trigger-based detail show/hide |
| Context Area (1.47) | urban / residential / commercial / company context for traffic and hookups | V | S3 | bazaar / village / forest context volumes |
| Traffic Area | access rules per area, trailer types | V | S3 | traffic rule volume |
| Compound | grouped items moved as one | V | S1 | packed level actor |
| Random Road Event (unit) | procedurally spawned roadworks / accidents with sign layers before them, lane + shoulder + curve + bridge/tunnel limits | V | S4 | procedural landslide-clearing / roadworks / breakdown events |

---

## 1. Signs

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Regulatory signs (speed, no overtaking, no entry, weight / height limits) | E A BN TB OM | V | S5, S20 | IRC:67 mandatory signs (red circle), "Heavy vehicles prohibited" on narrow links |
| Warning signs (curves, hairpins, steep descent, falling rocks, animals) | E A BN SR AR | K | S5 | IRC warning triangles: hairpin L/R, steep descent, "falling rocks", "landslide prone area" |
| Direction / navigation signs, sign templates with real place names | E A | V | S6 (1600 unique nav signs in West Balkans) | green NH / white-on-blue SH boards, place names in Hindi + English |
| Bilingual / two-alphabet signs | E | V | S6 | Devanagari + Latin on every board |
| Modular sign kit (base + panels, wood or metal pole variants per region) | A | V | S5 (~200 new signs, combinable parts) | painted steel pole, concrete pillar, rock-painted signs on cliff faces |
| Overhead gantries, dynamic message signs (VMS) | A E | V | S9 | rare in Kumaon; only near Haldwani / Kathgodam bypass |
| Hanging signs, dynamic warnings | E (Russia) | V | S8 | not needed |
| Signs on bridges and sound barriers | A | V | S5 | signs fixed to bridge parapets and breast walls |
| Diagram signs for upcoming junctions | A | V | S5 | "Y" junction boards at Kainchi, Bhowali, Garampani |
| Exit numbers / control-city signs | A | V | S5 | not needed |
| Tourist / brown signs, viewpoints | A E | V | S9, S38 | Uttarakhand tourism boards, "view point", "Dham" signs |
| Toll signs (bilingual) | E | V | S6 | FASTag plaza signs (plains approach only) |
| Km / hectometre markers | E A | K | S2 (repeating models slot) | IRC:8 km stones, coloured top by road class (NH yellow, SH green, others per IRC:8, verify), 200 m stones between |
| Welcome / state-border / county signs | A | V | S12, S13 (welcome centres) | "Welcome to Uttarakhand / Devbhoomi", district boundary gates |
| Advertising billboards | A E FH | K | S5 | hoardings at bazaars, painted wall ads (cement, mobile, schools) |
| Road safety slogans | MOD TMI | K | S27 | BRO-style slogans ("Be gentle on my curves"), PWD boards |
| Signs painted on rocks / walls | none of the refs | — | — | painted rock slogans, chevrons painted on rock faces |
| Chevron curve boards | E A BN | K | S20 | yellow/black chevrons on every hairpin, often on parapet walls |
| Sign wear (faded, bent, bullet holes, stickers) | A BN | K | S20 | sun-faded, bent by trucks, paan stains, posters glued on |

## 2. Road markings

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Centre / edge lines, dashed / solid, per road look | E A BN TB OM | V | S2, S20 | NH: white centre + edge; rural link: often no markings at all |
| Horizontal signage (text, arrows on road) | E | V | S8 | "SLOW", "STOP", school zone text |
| Zebra crossings | TB OM E | K | S29 | at bazaars and schools |
| Hatched areas / islands | E A | K | S34 | hairpin apex hatching (NH only) |
| Rumble strips / transverse bars | E A BN | K | S20 | yellow transverse bar markings before curves, speed breakers |
| Speed bumps (physical) | E BN FH | K | S28 | speed breakers at every village, painted white/yellow |
| Worn / faded / patched markings as decals | A BN | K | S33 (BN decal road editor) | faded markings, tar patches, fresh paint only after resurfacing |

## 3. Barriers and railings

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Guardrail (W-beam) as railing slot on road | E A BN | V | S2 (railing tab) | W-beam crash barrier on NH 109 / NH 309A stretches |
| Bridge walls / parapets as railing | E A | V | S2 | masonry bridge parapets painted black/white |
| Tunnel walls as railing | E A | V | S2 | not needed (few tunnels) |
| Concrete barriers (New Jersey) | E A | K | S4 | median barriers near plains; temporary blocks at slide zones |
| Bigger, denser railings and curbs per region | E (Russia) | V | S8 | stone parapet walls (most common edge item in Kumaon) |
| Cable barrier | A | K | S9 | rare |
| Wooden / log railings | SR MR | K | S21 | log + stone edge on forest tracks |
| Painted stone blocks / bollards at the edge | — | — | — | white/black painted stone blocks, "tyre posts", oil drums filled with stones |
| Reflector posts / delineators | E A BN | K | S2 (repeating model slot) | road studs (cat eyes), delineator posts on curves, reflectors on parapets |
| Kerbs / curbs | E A TB OM BN | V | S8, S20 | high kerbs in towns, drain covers as kerbs |
| Fences (farm, wire, wood) | E A BN | V | S20 | barbed wire on poles, dry-stone terrace walls, bamboo |
| Noise walls | E A | V | S5 | not needed |
| Bollards | TB OM | K | S29 | at temple steps and town squares |

## 4. Walls and slope protection

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Retaining walls (valley side) | E A BN | V | S20 (walls) | dry-stone and masonry retaining walls, weep holes, gabions |
| Breast walls (hill side) | E A | K | S2 (terrain profile) | breast walls below cut slopes, often with weep holes and moss |
| Rock cuts / blasted faces | E A BN | K | S15 | vertical cut faces with drill marks |
| Rockfall nets / draped mesh | E (Alps, Balkans) A (Colorado) | K | S7 | wire mesh on cut faces near Bhowali / Kainchi, shotcrete patches |
| Rockfall fences / catch fences | E | K | S7 | rare, newer works only |
| Gabion baskets | SR | K | S21 | gabion walls at every slide repair |
| Terraced fields along the road | FH BN | K | S20 | Kumaon terrace fields, stone terrace walls |
| Shotcrete / sprayed concrete slopes | E | K | S7 | new NH widening cuts |
| Snow / avalanche galleries (snow sheds) | A (British Columbia) | V | S15 | not on our corridor; maybe high passes later |

## 5. Drainage

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Side ditches / roadside drains | E A BN | K | S2 | open stone-lined drain on hill side, every km |
| Culverts (pipe and box) with headwalls | E A SR | K | S21 | hume pipe culverts, causeways at nala crossings |
| Fords / water crossings | SR MR FH | K | S22 | "Irish bridges" / causeways where nala crosses road |
| Drain grates / gullies | TB OM | K | S29 | town drain covers |
| Waterfalls / streams over the road | SR | K | S21 | monsoon streams crossing the road, wet patches |

## 6. Lighting

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Street lights as repeating road models | E A | V | S2 (lamps in model tab) | only in towns / bazaars; solar street lights on poles in villages |
| High-mast lights at junctions / plazas | E A | K | S14 | toll plaza, bus stand |
| Tunnel lighting, emergency phones, ventilation | E | V | S7 | not needed |
| Working lights mod (towns lit) | BN | V | S20 (mod noted) | shop lights, tube lights at dhabas, string lights at temples |
| Lights on trucks / warning beacons at works | E A | K | S4 | JCB beacons at slide clearing |

## 7. Utilities: poles, wires, transformers, towers

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Power lines and pylons (curve items) | E A BN | K | S1 (curve) | concrete / rail-section poles, LT lines sagging across the road, HT pylons on ridges |
| Transformers on poles | E A | K | S1 | pole-mounted transformers in villages |
| Telecom towers | E A FH | K | S1 | mobile towers on ridgetops (Jio / Airtel / BSNL) |
| Wind turbines (movers) | E A | V | S18 (wind farms at construction depots) | not typical; maybe none |
| Pipes along the road | SR MR | K | S21 | black plastic water pipes along the edge, Jal Nigam pipes on bridges |
| Water tanks / towers | SR AR | V | S25 (motel with water tower) | overhead water tanks in villages |
| Cable / ropeway | — | — | — | trolley ropeways over rivers, ropeway at Nainital |

## 8. Traffic control

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Traffic lights (incl. on gantries) | E A TB OM | V | S9 | Haldwani only; hill towns use police at junctions |
| Tunnel traffic lights | E | V | S7 | not needed |
| Toll booths / plazas (several designs) | E | V | S14 | NH toll plaza near plains; FASTag lanes |
| Weigh stations with pass device | A | V | S10, S19 | weighbridges (private dharam kanta) and RTO / forest check posts |
| Ports of entry (state border) | A | V | S11 | state border / forest check barrier ("Check post") |
| Police stops / checkpoints | E A TMI | V | S27 | police barrier with drums and rope, Forest Dept "Van Chowki" barrier |
| Border crossings | E | K | S6 | not on corridor |
| Level crossings | E A | V | S8 | Kathgodam railhead only |
| Railway crossings, unique per country | E | V | S8 | same |

## 9. Services

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Fuel stations (prefabs, refuel point) | E A AR SR | V | S25, S24 | small IOCL / HP / BPCL pumps with one canopy, often on a bend |
| Fuel station with shop / snacks | AR | V | S25 | pump with tea stall next door |
| Rest areas | A | V | S11, S12, S13 | not common; "view point" lay-bys instead |
| Welcome centres | A | V | S12, S13 | tourism information huts |
| Truck stops / big parking | E A | V | S35 | Haldwani transport nagar; hill side: widened shoulder at dhabas |
| Lay-bys / passing bays | E | K | S2 | passing places on narrow roads (important for traffic negotiation) |
| Repair / service garages | E A SR | V | S21 (repair area) | tyre / puncture shop (painted tyre sign), welding shop, mechanic under a tin roof |
| Motels / diners | AR | V | S25 (roadside motel) | dhabas, hotels with signboards, homestays |
| Dhabas | TMI MOD | V | S27 | dhaba with plastic chairs, tandoor smoke, parked trucks, charpais |
| Chain-up / brake-check areas, runaway ramps | A (Colorado) | K | S32 | brake-cooling water stops (hosepipe from a spring), no runaway ramps |
| Trailer stores, warehouses, log stations | SR MR | V | S21, S22 | timber depots (forest dept), apple / fruit mandis |
| Watchtowers (reveal map) | SR MR | V | S23 | fire lookout towers, viewpoints; gameplay discovery hook |
| Garages (player base) | E A SR | V | S21 | transport company yard |

## 10. Shelters and bus stops

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Bus stops / shelters with signs and timetables | TB OM E | V | S29, S30 | small concrete shelter painted with MLA name, or just a tree with a bench |
| Bus bays / pockets | OM | K | S29 | widened shoulder where Roadways bus stops |
| Benches, bins | TB OM E A | K | S29 | stone benches, "Use me" dustbins, broken plastic bins |
| Advertising columns, kiosks | TB | K | S30 | paan / tea kiosks, PCO / recharge booths |
| Rain shelters / tin sheds | — | — | — | tin-roof waiting sheds at village junctions |

## 11. Roadside buildings

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Building rows along the road (building items) | E A | V | S1 | bazaar rows: ground-floor shops with shutters, upper-floor houses |
| Farm houses, barns, silos | E A FH | K | S1 | Kumaoni stone houses with slate roofs, cowsheds (goth) |
| Factories / company depots | E A | V | S18 | small industries in Haldwani; nursery, dairy collection |
| Settlements by region | E | V | S37 | villages on spurs; stacked houses on the valley side |
| Construction company depots | A | V | S39 | BRO / PWD yards with drums and road rollers |
| Abandoned / derelict buildings | SR MR | K | S21 | half-built concrete frames with rebar sticking out (very common) |

## 12. Religious / cultural

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Roadside landmarks / statues | E (Nordic) | V | S16 | Kainchi Dham, Golu Devta (bells), Hanuman statues |
| Roadside shrines | BN FH (Mexico) | K | S28 | small shrines on hairpins, red flags, bells, trident |
| Temples | TMI MOD | K | S31 | village temples with stone roofs, temple gates over the road |
| Memorial stones / accident markers | — | — | — | small memorials where trucks fell |
| Prayer flags | — | — | — | sparse in Kumaon, common higher (Dharchula) |
| Painted tree trunks (white / red bands) | MOD | K | S31 | white/red painted trunks along the edge, very characteristic |
| Truck art (Horn OK Please) | MOD TMI | K | S27 | on traffic trucks, not roadside |

## 13. Construction / road works

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Random roadwork events: sign layer, then works layer | E A | V | S4 | procedural slide-clearing / resurfacing events |
| Cones, barrels, temporary signs, lane shifts | E A BN | K | S4 | drums, painted stones, a man with a red flag |
| Construction sites as depots | E | V | S18 | NH widening sites, bridge construction |
| Machinery (excavators, rollers, cranes) | E A SR | K | S18 | JCB, road roller, tar boiler with smoke, tipper trucks |
| Workers | E A | K | S4 | labour gangs, women carrying stones |
| Material heaps | SR E | K | S21 | gravel / sand piles on the shoulder (very common hazard) |
| Accident events blocking lanes | E A | V | S4 | broken-down truck with stones behind wheels and branches as warning |

## 14. Hazards

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Rockslides blocking roads, cleared by gameplay | SR | V | S41 | landslide debris, half-lane closures, JCB clearing |
| Broken bridges | SR | V | S41 | washed-out culverts, Bailey bridges as stopgap |
| Falling rocks zones | E A | K | S7 | "shooting stone zone" with loose boulders on the road |
| Avalanches / snow sheds | A AR | V | S15, S25 | not on corridor |
| Snow poles / snow fences | E A AR | K | S25 | not on corridor (snow only on ridges in winter) |
| Fallen trees | AR | V | S25 | fallen pine after storm |
| Floods / water on road | SR FH | K | S22 | monsoon flooding at nala crossings |
| Mud / bad surface | SR MR | V | S21 | mud after slide, broken tar, gravel stretches |
| Black ice / frost | AR | K | S25 | winter frost on shaded bends (ridge roads) |

## 15. Bridges and tunnels

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Landmark bridges (suspension, long spans) | E | V | S17 | Kosi bridges, Kathgodam bridge |
| Standard bridge prefabs, bigger per region | E | V | S8 | RCC slab bridges, steel truss Bailey bridges |
| Wooden / log bridges | SR MR | K | S21 | footbridges, log bridges on forest tracks |
| Suspension footbridges | — | — | — | jhula pul (wire rope footbridges) over rivers |
| Tunnels (60+ in West Balkans) | E | V | S7 | rare; plan none on corridor |
| Snow sheds | A | V | S15 | none |
| Causeways / submersible bridges | SR | K | S22 | common at nalas |

## 16. Vegetation edge

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| 3 vegetation slots per road with sparsity and distance band | E A | V | S2 | pine (chir), oak (banj), deodar, lantana bushes, grass, ferns |
| Low-poly / smooth detail vegetation toggles | E A | V | S2 | grass LOD near road, nothing on the shoulder |
| "Shoulder blocked" to keep items off the edge | E A | V | S2 | keep dressing off the passing shoulder |
| Grass and weeds on the shoulder | E A BN FH | K | S20 | dry grass, pine needles drifts, cannabis weed (wild) |
| Trees overhanging the road | BN FH | K | S20 | pine branches over hairpins |
| Pine needle and leaf litter | — | — | — | brown pine needle mats in chir pine zone |

## 17. Wear, damage, decals, litter

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Road condition by road class (prefabs and textures adapted) | E (Russia) | V | S8 | NH smooth, district roads patched and broken |
| Dirt / gravel roads | E SR BN | V | S8 | kachha link roads |
| Decal roads (patches, skid marks, cracks) | BN | V | S33 | potholes, tar patches, oil stains at dhabas, skid marks on hairpins |
| Potholes | SR BN | K | S21 | potholes in monsoon season |
| Puddles | E A SR | K | S21 | rain puddles in potholes |
| Litter | BN | K | S20 | plastic bags, bottles at viewpoints and dhabas |
| Dust on signs and walls | — | — | — | road dust coat near works |

## 18. Animals and people

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Walkers (pedestrians) | E A TB OM | V | S1 | villagers, schoolchildren, women carrying grass bundles |
| Animals (walker items, wildlife) | E FH | V | S40 (FH: wild dogs, donkeys, goats) | cows, goats, dogs, monkeys, langurs on parapets |
| Parked vehicles (hookups) | E A | V | S3 | parked jeeps (Bolero / Max taxis), two-wheelers, tractors |
| Context-based traffic (tractors rural, sweepers urban) | E A | V | S3 | taxis, Roadways buses, tractors, gas cylinder trucks |
| Livestock crossing the road | MOD TMI | K | S27 | cattle and goat herds on the road |

## 19. Dynamic / animated items

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Movers (ferries, cranes, flags, turbines) | E A | V | S1 | flags at temples, prayer flags, rope trolleys |
| Swinging gates / barriers | E A | K | S14 | toll barrier, forest check post boom |
| Dynamic signs (VMS) | E A | V | S9 | none |
| Random events (accidents, works) | E A | V | S4 | slides, breakdowns |

## 20. Ambient sound and particles

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Ambient sound emitters | E A | K | S1 | river noise in valleys, temple bells, dhaba radio, crickets at night |
| Particle emitters (smoke stacks) | E A | K | S1 | tandoor smoke at dhabas, forest fire smoke (spring), tar boiler smoke |
| Dust | SR BN | K | S21 | dust behind trucks on kachha roads |

## 21. Far scenery

| Item | Games | Ev | Src | Kumaon version |
|---|---|---|---|---|
| Far model items beyond 1500 m, 4-5 per sector | E A | V | S3 | Himalaya snow peaks (Trishul, Nanda Devi, Panchachuli) as far models |
| Distant settlements / city lights | E A FH | K | S3 | Nainital / Almora town lights at night |
| Viewpoints | E A | V | S38 | view points on bends with a parapet and a tea stall |

---

## Lessons from how SCS dresses roads (copy these)

1. **The road dresses itself.** One road piece carries its terrain profile, up to 3 railings,
   2 repeating models (lamps, posts, km stones) and 3 vegetation bands with distance and
   sparsity (S2). Build our road spline with a "road look" bundle, not hand-placed props.
2. **Prefabs for everything with lanes.** Junctions, fuel stations, toll plazas, rest areas and
   depots are prefabs carrying AI lanes and spawn points (S1, S34). Make Kumaon prefabs:
   dhaba lay-by, fuel pump on a bend, police check post, bazaar strip, slide-clearing zone.
3. **Signs are a system, not a picture.** SCS rebuilt US signs as base + panel kits (~200 parts)
   because believable signs with wrong logic still feel wrong (S5); West Balkans has 1600 nav
   signs from templates (S6). Build an IRC sign kit + text templates (Hindi + English).
4. **Variation by probability, not by hand.** Hookups (parked vehicles with spawn probability)
   and context areas (rural / urban traffic mix) give variety for free (S3).
5. **Events with placement rules.** Random road events check lane count, shoulder space,
   curvature, bridge / tunnel bans and place warning signs at set distances before the event
   (S4). This is our landslide / breakdown / roadworks system.
6. **Regional variants and road condition.** Prefabs and textures are adapted per road class
   and condition; railings and curbs were made "bigger and denser" for Russia (S8). Kumaon NH
   and district roads need different looks (parapet vs W-beam, marked vs unmarked, smooth vs patched).
7. **Density.** SCS compresses the world (about 1:20), so its item density per km is higher
   than reality and placement is limited by scale (S5). We are 1:1: use real spacing (km stones
   every 1 km, 200 m stones, delineators on every curve) and use BeamNG Italy as a 1:1-ish
   benchmark: 4,300 hand-placed signs on 120 km = about 36 signs per km plus markings,
   fences, curbs, walls (S20).
8. **A landmark every few minutes.** SCS writes whole posts about roadside landmarks (S16, S17):
   unique memorable items break up repetition. Plan one landmark per 5-10 km
   (Kainchi Dham, Golu Devta bells, Kosi bridge, view points).
9. **Far models sell the scale.** Distant scenery uses dedicated far models with a hard budget
   (4-5 per sector) (S3). Budget the Himalaya peaks the same way.
10. **Research trips.** SCS visits weigh stations, truck stops and rest areas before building
    (S35). Our references: photos of NH 109 / Almora road, IRC codes, BRO boards.

## Gaps found (no reference game covers them; we must design from real Kumaon references)

- Stone parapet walls painted black/white as the main edge barrier.
- Painted rocks / walls with slogans and chevrons; BRO slogan boards.
- White/red painted tree trunks.
- Half-built concrete frames with rebar; tin-roof sheds; jhula pul footbridges.
- Brake-cooling water stops, passing places on single-lane roads.
- Monkeys / langurs on parapets, grass-carrying women, cattle on hairpins.
- Pine needle mats on the edge; forest-fire smoke in spring.

## Sources

| Id | Title | URL |
|---|---|---|
| S1 | SCS Map Editor shortcuts (item types) | https://modding.scssoft.com/wiki/Documentation/Tools/Map_Editor/Shortcuts |
| S2 | SCS Road Item Properties Dialog | https://modding.scssoft.com/wiki/Tutorials/Map_Editor/Roads/Road_Item_Properties_Dialog |
| S3 | SCS New Editor Features (old + 1.47): far model, hookup, visibility, context areas | https://modding.scssoft.com/wiki/Documentation/Tools/Map_Editor/New_Editor_Features_info_-_old_%2B_1.47 |
| S4 | SCS unit journey_events_road_event (Random Road Events) | https://modding.scssoft.com/wiki/Documentation/Engine/Units/journey_events_road_event |
| S5 | SCS blog: Under The Hood, US Traffic Signs (2017) | https://blog.scssoft.com/2017/11/under-hood-us-traffic-signs.html |
| S6 | SCS blog: West Balkans, Languages and Signs (2023) | https://blog.scssoft.com/2023/09/west-balkans-languages-and-signs.html |
| S7 | SCS blog: West Balkans, Tunnels (2023) | https://blog.scssoft.com/2023/09/west-balkans-tunnels.html |
| S8 | SCS blog: Heart of Russia, Road Network (2022) | https://blog.scssoft.com/2022/01/heart-of-russia-road-network.html |
| S9 | SCS blog: Wyoming, Road Network (2021) | https://blog.scssoft.com/2021/06/wyoming-road-network.html |
| S10 | SCS blog: Wyoming, Weigh Stations (2021) | https://blog.scssoft.com/2021/07/wyoming-weigh-stations.html |
| S11 | SCS blog: Montana, Ports of Entry (2022) | https://blog.scssoft.com/2022/07/montana-ports-of-entry-new-cargoes-to.html |
| S12 | SCS blog: Arkansas, Weigh Stations, Rest Areas, Welcome Centre (2024) | https://blog.scssoft.com/2024/02/arkansas-weigh-stations-rest-areas.html |
| S13 | SCS blog: Louisiana, Welcome Centers, Rest Areas, Weigh Stations (2025) | https://blog.scssoft.com/2025/04/louisiana-welcome-centers-rest-areas.html |
| S14 | SCS blog: Iberia, Tollgates and Toll Roads (2021) | https://blog.scssoft.com/2021/01/iberia-tollgates-toll-roads.html |
| S15 | SCS blog: British Columbia, Tunnels and Snow Sheds (2026) | https://blog.scssoft.com/2026/08/british-columbia-tunnels-and-snow-sheds.html |
| S16 | SCS blog: Nordic Horizons, Roadside Landmarks (2025) | https://blog.scssoft.com/2025/04/nordic-horizons-roadside-landmarks.html |
| S17 | SCS blog: Nordic Horizons, Road Network (2025) | https://blog.scssoft.com/2025/06/nordic-horizons-road-network.html |
| S18 | SCS blog: West Balkans, Construction Sites (2023) | https://blog.scssoft.com/2023/06/west-balkans-construction-sites.html |
| S19 | SCS blog: ATS 1.6 Open Beta (weigh station pass) | https://blog.scssoft.com/2017/03/ats-16-open-beta.html |
| S20 | BeamNG 0.15 release (Italy: 120 km, 4,300 signs, fences, curbs, walls) | https://beamng.com/game/news/patch/a-small-car-on-a-big-map-version-0-15-released |
| S21 | MapRunner: SnowRunner Black Badger Lake POIs (sawmill, log station, watchtower, fuel, warehouse) | https://maprunner.info/wisconsin/black-badger-lake |
| S22 | MapRunner: SnowRunner Grainwoods River POIs (repair area, resupply, fuel storage) | https://www.maprunner.info/wisconsin/grainwoods-river |
| S23 | Spintires/SnowRunner wiki: Watchtower | https://spintires.fandom.com/wiki/Watchtower |
| S24 | Spintires/SnowRunner wiki: Fuel Station | https://spintires.fandom.com/wiki/Fuel_Station |
| S25 | Motor1: Alaskan Road Truckers gameplay (gas station shop, motel, avalanches, fallen trees) | https://www.motor1.com/news/671649/alaskan-road-truckers-gameplay-trailer/ |
| S26 | Traxion: Alaskan Road Truckers review | https://traxion.gg/alaskan-road-truckers-review-rpg-haulage-without-character/ |
| S27 | Highbrow Interactive: Truck Masters India (dhabas, toll plazas, ghats, weighbridges, police checks) | https://highbrowinteractive.com/games/truck-masters-india |
| S28 | Trusted Reviews: How Forza Horizon 5 created Mexico | https://www.trustedreviews.com/news/how-forza-horizon-5-created-such-a-realistic-mexico-4172043 |
| S29 | OMSI 2 Steam page | https://store.steampowered.com/app/252530 |
| S30 | Notebookcheck: The Bus (Berlin 1:1) | https://www.notebookcheck.com/The-Bus-Berlin-bekommt-KI-Strassenbahnen.1094898.0.html |
| S31 | ModLand: New India Map Mod for ETS2 | https://www.modland.net/euro-truck-simulator-2/maps/new-india-map-mod-for-ets2-136-to-141.html |
| S32 | Colorado DOT truck safety fact sheet (runaway ramps, chain stations; real world, ATS Colorado) | https://freight.colorado.gov/sites/freight/files/documents/TruckSafetyCampaignFactSheet.pdf |
| S33 | BeamNG Decal Road Editor docs | https://documentation.beamng.com/world_editor/tools/decalroad_editor |
| S34 | SCS Map Editor tutorial: Roads | https://modding.scssoft.com/wiki/Tutorials/Map_Editor/Roads |
| S35 | SCS blog: Arkansas, Research Trip (2023) | https://blog.scssoft.com/2023/10/arkansas-research-trip.html |
| S37 | SCS blog: Nordic Horizons, Settlements (2025) | https://blog.scssoft.com/2025/07/nordic-horizons-settlements.html |
| S38 | SCS blog: Iceland, Viewpoints (2026, title only seen) | https://blog.scssoft.com/2026/10/iceland-viewpoints.html |
| S39 | SCS blog: Iowa, Des Moines (construction company depot) | https://blog.scssoft.com/2025/06/iowa-des-moines.html |
| S40 | Forza.net: FH5 Road to Mexico (wildlife: wild dogs, donkeys, goats) | https://forza.net/news/forza-horizon-5-road-to-mexico-june-update |
| S41 | Qt3 forum SnowRunner AAR (bridge lost, rockslide cleared on highway) | https://forum.quartertothree.com/t/snowrunner-aka-spintires-3-aka-mudrunner-2/147514?page=30 |

## Limits of this research

- Searches found no SCS post on rockfall nets, guardrails or snow poles by name (blog search for
  "rockfall" and "guardrail" returned nothing); those rows are K (seen in play) not V.
- No Indian ETS2 mod page described dhabas / temples / cows in text; the MOD rows are K.
  Truck Masters: India (S27) is the only verified Indian source for dhabas, tolls, ghats, weighbridges, police checks.
- The Bus / OMSI pages found give no street-furniture lists; those rows are K.
- SnowRunner wiki pages returned HTTP 402 to the fetcher; content came from search snippets and MapRunner.
- IRC:8 km-stone colours by road class should be checked against the code before modelling.
