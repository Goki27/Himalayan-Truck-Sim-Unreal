# Toll plaza and train station: reference research (2026-10-26)

Research for the toll plaza kit and the modular train station kit of the Himalayan Truck Sim (producer order 2026-10-26: "start building the toll station and the modular train station ... do research properly; wherever there is a toll, add this"). Web reading only (no downloads, no accounts); every line carries an evidence tag: **[A]** official source (code, ministry, railway board), **[B]** reputable secondary (news, encyclopaedia), **[C]** forum / vendor / game wiki, **[E]** engineering estimate, **[D]** our own data (files of this project). Sources with URL and the date read are at the end of each part. Nothing of any pack was copied: the Fab listing and the producer's model are references only (parts 3 and 4).

**What was decided from this research** (the kit numbers; the reasons are the tagged lines below):

| Decision | Value | Why |
|---|---|---|
| Toll lane width (clear between islands) | 3.4 m normal, 4.5 m oversize | code 3.2 m [A]; the game truck is 2.5 m wide and is steered by a keyboard: 3.4 m for margin |
| Island | 1.9 m wide, 0.20 m kerb, nose 3 m + core 12 m + nose 3 m = 18 m (the code asks 25 m at big plazas) | code [A]; hill plazas are short |
| Lane pitch (modular grid) | 5.3 m = 3.4 lane + 1.9 island | derived |
| Booth | 2.4 x 1.6 x 2.8 m, window sill 0.9 m | sill [A], size [E] |
| Canopy clearance | 5.5 m under the beam, roof top about 7.2 m | NH minimum 5.5 m [A]; our truck is 3.5 m |
| Boom barrier | arm 3.4 m, a separate arm mesh whose pivot is the hinge | barrier animation in game |
| Lane sign wording | "E-TOLL" / "CASH" / "ALL" (+ Hindi), no brand text | names the lane type, not a product |
| Station grid | 3 m cell, 6 m bay; rail head Z 0, platform top Z 0.84 m, coping 1.675 m from the track centre | [B] SOD slides |
| FOB clearance over the rails | 6.5 m (6.25 m is the minimum with 25 kV) | [B] |
| Name boards | classic yellow board, black Hindi + English + height line, 3.0 x 0.9 m on two posts | [B]/[C]: what the Kumaon stations show; the new blue/white 0.6 m board is an option |

---

# PART 1: TOLL PLAZAS

Read-only web research, 2026-10-26. Evidence tags: [A] official, [B] reputable secondary, [C] forum/blog/game-wiki, [E] engineering estimate.
Source numbers in brackets like (S3) point to the source list at the end. Facts are paraphrased.

Important caveat: IRC SP:84 PDFs were too large/binary for the fetch tool. The SP:84-2014 clause values below come from an archive.org HTML copy of the official text (S1), read through a summarising fetcher, so each clause number is as reported by that read; re-check against the PDF before quoting in any design document. Several things asked for (booth cabin size, canopy height, island width on newer editions, hill-plaza lane counts) have NO verified Indian official number; those are marked [E].

---

### 1. Indian NH toll plaza layout (national highway, plains)

### 1.1 Lanes and capacity
- IRC SP:84-2014 (four-laning through PPP), clause 10.3: land at the plaza must allow at least 16 toll lanes (sized for 20-year peak traffic), i.e. a big plaza is about 8 lanes per direction on paper. [A] (S1)
- Cl. 10.4.12: the two middle lanes should be usable in either direction (tidal/reversible flow). [A] (S1)
- Cl. 10.4.12: service time target at most 10 s per vehicle at peak; design capacity about 240 veh/h per semi-automatic (manual) lane and 1,200 veh/h per ETC lane; if waiting passes 3 min, add lanes. [A] (S1)
- Cl. 10.4.10: ETC lanes: two per direction, one dedicated plus one standby. A pre-screening RFID reader and a boom barrier sit about 50-70 m ahead of the lane islands to eject vehicles without a tag. [A] (S1)
- Cl. 10.4.9: every lane has an electrically operated boom barrier working with synchronised traffic lights. [A] (S1)
- A 2019 MoRTH ETC guideline reportedly asks for at least 4 lanes at a collection point, preferably 6 (text garbled in extraction; low confidence). [B] (S12)
- Typical small plaza on a 4-lane NH: 3 lanes per direction (1 FASTag, 1 FASTag/hybrid, 1 oversize/ cash). [E]

### 1.2 FASTag vs cash rules (as of late 2025 / 2026)
- Fee Rules 2008, rule 2(1)(hb): a "FASTag lane" is a lane reserved for vehicles with a FASTag or similar device. A vehicle without FASTag entering it pays double (proviso to rule 6(3)). [A] (S9)
- Since all lanes except one per direction became FASTag-only (2021 reports), one lane per side stayed as the hybrid/cash lane. [B] (S13)
- From 15 Nov 2025 (amended rules, reported 4 Oct 2025): no valid FASTag = 2x fee if paid in cash, 1.25x if paid by UPI. [B] (S10)
- Rule 3(4)/11: two-wheelers, three-wheelers, tractors etc. pay no fee on the NH; ambulances, funeral vans, listed dignitaries, security vehicles exempt. No separate lane is mandated by the rule. [A] (S9)
- NHAI May 2021 guidance: a yellow line 100 m before the booth in every lane; if the queue passes it, vehicles are let through free until the queue is back inside 100 m. 10 s service time target. [B] (S11)
- Barrier-free tolling (multi-lane free flow, MLFF): first plaza Choryasi on NH-48, Gujarat, announced 1 May 2026; ANPR cameras plus FASTag RFID readers on overhead gantries, no stopping, vehicles up to 80 km/h; unpaid toll gets an electronic notice, clear within 72 h or pay double. About 5 MLFF sites operating by July 2026; government target all NHs barrier-free by about March 2027 (some reports say 2029 - sources conflict). [B] (S6, S7, S8)
- For the game: a plaza set 2026 may be dated either (classic lanes with barriers, or gantry-only). A kit should offer both: barrier lanes AND a bare gantry. [E]

### 1.3 Lane, island, booth (IRC SP:84-2014 Section 10)
- Toll lane width 3.2 m; lane for over-dimensioned vehicles 4.5 m (cl. 10.4.2). [A] (S1)
- Island: at least 25 m long and 1.9 m wide (cl. 10.4.3; the 2009 edition said 1.8 m wide). Islands with weigh-in-motion at least 35 m long, 22.5 m on the approach side. [A] (S1, S2)
- Island has reinforced-concrete end barriers, impact attenuators, reflective chevrons (cl. 10.4.3, 10.4.16). [A] (S1)
- Booth stands at the centre of each island (cl. 10.4.4); toll window sill 0.9 m above ground; large glass window, CCTV, light, fan, A/C provision. Booth plan dimensions are NOT given in the code. [A] (S1)
- Booth footprint estimate: about 2.4 m x 1.6 m, height about 2.8 m inside the 1.9 m island, leaving about 0.15-0.2 m each side. Supplier listings show small steel cabins (about 1.2 m x 1.2 m x 2.6 m, 6x4 ft) which are portable-booth products, not code values. [E] (also S14 [C])
- Cash handling: tunnel office-to-booths at least 3 m wide x 2.5 m high unless overhead cash system is used (cl. 10.4.5). [A] (S1)
- Booths and the office are "building works" under CPWD/National Building Code (cl. 1.10). [A] (S1)

### 1.4 Canopy and clearances
- Canopy covers all lanes and booths; round columns stand on the islands, so no columns in the lanes (cl. 10.4.7). Vertical clearance is only given as "as prescribed in this Manual". [A] (S1)
- SP:84-2014 Section 2: minimum vertical clearance over an NH carriageway 5.5 m (overpass), vehicular underpass 5.5 m. Natural reading: canopy clearance at least 5.5 m. [A] (S3)
- A JICA project report for an Indian toll plaza gives 6.0 m as the canopy clearance limit and lanes of 3.2 m (normal) and 4.6 m (large vehicle). [B] (S4)
- Canopy overall height for modelling: about 7.5-9 m to the top of the roof/space frame. [E]
- The user's truck (8 x 2.5 x 3.5 m) clears 5.5-6.0 m with at least 2 m margin; the 4.5 m lane (large vehicle) fits it with 1 m each side. [E]
- Overheight gantry: no Indian figure found; put a rigid limit bar about 4.5 m ahead of the plaza at the lanes without a canopy, e.g. on hill plazas. [E]

### 1.5 Approach, taper, speed control
- Transition from the 4-lane section to the plaza: taper 1 in 20 to 1 in 10 (cl. 10.4.6), so widening by about 12-16 m on each side would need roughly 120-320 m. [A] for the ratio (S1); length is [E] arithmetic
- Taper/plaza area is concrete (rigid) pavement (cl. 10.4.14). [A] (S1)
- Transverse bar markings may be used to check speed (cl. 10.4.16); the code does not mention speed breakers or rumble strips. Real plazas do use rumble strips and painted bars before the lanes. [A] (S1) / [E] for rumbles
- Median at plaza: no official figure found. The IRC SP:73/SP:63 summaries on third-party sites mention 15 m median and 3.65 m lane, unverified. [C] (S5)
- Plain-terrain NH median is 5.0 m raised or 7.0 m depressed; mountainous raised median 2.5 m (SP:84 Table 2.2). [A] (S3)

### 1.6 Lane signals, LED signs, lighting
- Overhead lane signs show lane type and state: red cross closed, green arrow open (cl. 10.4.15). [A] (S1)
- Pavement "STOP" text and stop line; diagonal markings on the central island, chevrons on side islands. [A] (S1)
- Lighting (cl. 10.4.17): booth/office 200-300 lux; approach road at least 40 lux over at least 500 m; approach poles 10 m tall, 2 m overhang, 50 m staggered spacing; high mast 30 m; canopy up to 100 lux; standby generator. [A] (S1)

### 1.7 Signage, fee board, languages
- Fee Rules 2008, rule 12(2): fee boards in Hindi and English 1,000 m before the plaza and in English and the local language 500 m before. Boards show fee per class, concessions, exempt classes, contacts. [A] (S9)
- The SP:84 text: plaza warning sign 1 km ahead and a repeater 500 m ahead. [A] (S1)
- NHAI has standardised the rate board (concessionaire name, plaza name, fee table); a 2025 NHAI order also asks that monthly/annual-pass info be displayed in English, Hindi and the regional language. [B] (S15)
- At the plaza: "FASTag" lane label on top of the lane, rate board near the entry, helpline number. Board size: no figure found; estimate 3 m x 2 m on 2 posts for the rate board. [E]

### 1.8 Buildings, weighing, enforcement
- Separate administrative building (cash room, monitors, meeting, toilets, pass sales, strong room, garage for security van) (cl. 10.4.20). [A] (S1)
- Weigh-in-motion at each toll-lane approach; static weighbridge and offloading area after the barrier in each direction (cl. 10.4.11). [A] (S1)
- CCTV in each booth (cl. 10.4.4). ALPR is part of MLFF gantries. [A] (S1) / [B] (S6)
- Ambulance / VIP / oversize: oversize lane is 4.5 m. A separate ambulance lane is not required; ambulances are fee-exempt and use a normal lane or the oversize lane. [A] (S1, S9) / [E]
- Where trucks queue: heavy vehicles use the outermost lanes (right or left) in practice; the 4.5 m lane is for oversize. [E]

### 1.9 Exit/merge
- Exit taper: code mentions the transition only once (1:20-1:10); mirror it on the exit. [E]

---

### 2. The hill version (Uttarakhand / Himachal)

- No official layout document for small hill plazas was found. No IRC/NHAI standard specific to two-lane hill plazas was found. Treat everything below as estimate unless tagged.
- SP:84 Table 2.2: raised median in mountainous terrain is 2.5 m (vs 5-7 m in plains), so a hill plaza has a narrower median and no space for 8 lanes. [A] (S3)
- Typical hill plaza look (design guess): 1 lane per direction FASTag/hybrid + 1 extra lane (so 2 lanes per direction, 4 in total) with a small shared canopy, 2-3 booths, a single-storey office, retaining wall on the hill side. [E]
- Named plazas near our area (what is known):
  - **Nagla** plaza, Udham Singh Nagar, on NH-9 Rampur-Rudrapur section (km 449.050-490.550); notification 25 Mar 2026, S.O. 1600(E); base rates Rs per km: car 0.65, LCV 1.05, bus/truck 2-axle 2.20, 3-axle 2.40, multi-axle 3.45, oversized 4.20. Part of the stretch is two-lane with paved shoulder at 60 %. Lane count not stated. [B] (S16, S17)
  - **Koyla** plaza (Rampur, UP) is the next plaza on the same section. [B] (S16)
  - **Deoria** (NH-74, Udham Singh Nagar), **Banushi** (NH-125, Sitarganj-Khatima-Tanakpur), **Bahadrabad**, **Bhagwanpur**, **Lacchhiwala** are the other Uttarakhand plazas listed by a guide; none is in the Kathgodam-Nainital hills. [B] (S17)
  - The Delhi-Nainital route lists three plazas before Haldwani (Ghaziabad, Moradabad, Rampur) and says the roughly 30 km hill road Haldwani-Nainital has no NH toll. [C] (S18)
  - I found NO named NHAI plaza at Kathgodam, Bhimtal, Ramnagar, Kashipur or Rudrapur town. Not found does not mean absent.
- Nainital town toll ("Lake Bridge Tax"): the municipality collects it at Tallital for vehicles from Haldwani/Bhowali and at Sukhatal for vehicles from the Kaladhungi side; district page last updated 2018, no amounts. [B] (S19)
- July 2026: Nainital Municipal Board planned Rs 100 for two-wheelers, Rs 200/300 for cars (local/outside) at Tallital Lake Bridge, Barapathar, Phansi Gadhera; suspended on 17 July 2026 after protests. Not clear if reinstated. [B] (S20)
- Uttarakhand "green cess": a levy on vehicles from other states (about Rs 20-80 per light vehicle per the 2024 report; Rs 80 light, Rs 140 bus per a 2026 report), collected with ANPR cameras at about 15 border points or via FASTag at plazas. Reports conflict on whether old physical check posts still stand; one 2024 report says old check posts were abolished. [B] (S21, S22)
- I found no verified toll barrier at Kainchi Dham or Mussoorie from this search; Kainchi Dham traffic is managed by police parking plus shuttle (June 2026 fair). Treat as game fiction if used. [B] (S23)
- Himachal reference: Baloh plaza on Kiratpur-Nerchowk NH (four-lane), listed with a tariff page, no lane count. Not a two-lane hill example. [B] (S24)

---

### 3. How games model toll booths

- ETS2: two gate types: single (fixed fee) and ticketed (take ticket in, pay out, price by distance). [C] (S25)
- Original ETS2 gates require a full stop: stop, press interact key, barrier lifts; hitting the barrier damages the truck. [C] (S25, S26)
- Telepass / electronic lanes let you roll through; Scandinavia DLC electronic lanes have no barrier; later DLC lanes keep a barrier with a speed limit about 30 km/h (France), 40 km/h recommended elsewhere. Gates enforce a reduced approach speed limit. [C] (S25, S26)
- Known bug: truck trapped under barrier after payment. [C] (S26)
- ATS: a few single gates, mostly San Francisco bridges and ferries; some let you pass while the barrier is still open behind the previous vehicle. [C] (S27)
- Indian games: Truck Masters India (Highbrow Interactive) advertises toll plazas, weighbridges and police checkposts as gameplay; Bus Simulator Ultimate India mentions toll collection. No detailed behaviour described. [C] (S28)
- What players expect: slow-down zone, lane choice (manual vs electronic), visible fee, barrier animation, auto-pay on roll-through, penalty for smashing barrier. [E]

---

### 4. Modelling checklist: modular Indian toll plaza kit (metres)

Dimensions marked * come from IRC SP:84 text; others are estimates [E].

- Toll lane module: width 3.2* (normal), 4.5* (oversize lane). Use 3.5 for a hill truck lane if you want margin. [E]
- Island module: length 25* minimum (35* with WIM), width 1.9*, height 0.15-0.2 kerb; end nose with concrete barrier, impact attenuator drum/box, yellow-black chevrons* (nose length about 3 m [E]).
- Booth: about 2.4 x 1.6 plan, 2.8 high [E]; window sill 0.9*; glass front/side, AC unit on roof, sliding window, small step.
- Canopy: columns round about 0.5 m diameter [E] on the island (never in the lane)*; clear height 5.5* minimum (use 6.0 per JICA); roof overall about 7.5 m [E]; span covers all lanes; lamps on soffit.
- Boom barrier: arm length about 3.2-3.5 m [E], arm height about 1.0 m, red-white; one per lane*; post box 0.4 x 0.4 x 1.1.
- Lane signal head: red cross / green arrow* at canopy front edge, about 0.6 x 0.6 [E]; separate signal at barrier.
- Overhead lane sign: 'FASTag' / 'Cash' / 'Closed' about 2.5 x 0.8 [E], bilingual Hindi + English.
- ETC reader gantry: portal about 5.5 m clear, reader box on the beam; second one at the pre-screen point 50-70 m before the islands*.
- Rumble strips / painted transverse bars before plaza (3-5 sets, strip 0.5 m wide) [E]; speed limit signs 30 / 20 km/h.
- Approach funnel: taper 1:20 to 1:10*; from 2 hill lanes (7 m) to 4-6 plaza lanes (14-20 m) means roughly 140-280 m [E]; MLFF: skip taper, just a gantry on the plain road.
- Yellow queue line 100 m before booths (painted, per NHAI 2021) [B].
- Kerb, median 2.5 m (hill) [A]; plain median 5.0.
- Lighting: 10 m approach poles at 50 m*, 30 m high mast*, canopy lights.
- Admin building: about 20 x 8 x 4 m single storey [E] with cash room; pedestrian tunnel 3 m x 2.5 m* (or just a crossing with a flagman, simpler).
- Weigh-in-motion pad per lane approach (35 m island*) and static weighbridge about 18 x 3.5 m [E] after the barrier on heavy routes.
- Signs: toll fee board at 1,000 m (Hindi + English) and 500 m (English + local language)*; plaza warning 1 km*; rate board at the plaza about 3 x 2 [E]; helpline plate.
- Concrete pavement slab in the plaza zone*; drainage grates at lane ends.
- CCTV poles, speed camera optional; generator shed; toilet block (small).
- Hill extras: retaining wall, crash barrier, stone parapet; check-post barrier + small hut; hand-lifted pole barrier; ANPR pole with camera [E].
- Barrier-free variant: gantry with RFID + ANPR cameras, no booths, signboard 'Barrier-Free Tolling / MLFF' [B].

---

### Sources (each listed once; read on 2026-10-26)

- S1 https://ia801606.us.archive.org/11/items/govlawircy2014sp84/irc.gov.in.sp.084.2014.en.html - IRC SP:84-2014 text (archive.org copy), Section 10 - read 2026-10-26
- S2 https://law.resource.org/pub/in/bis/irc/irc.gov.in.sp.084.2014.pdf and ...2009 edition (via search snippets only; PDF too large to fetch) - read 2026-10-26
- S3 same archive.org HTML as S1, sections 2 and 7 - read 2026-10-26
- S4 https://openjicareport.jica.go.jp/pdf/12304598_07.pdf (search snippet only, PDF too large to fetch) - 2026-10-26
- S5 https://infralens.in/code/IRC-SP-63-2018 (unreliable summary) - 2026-10-26
- S6 https://www.tribuneindia.com/news/business/no-congestion-no-waiting-india-launches-first-barrier-less-tolling-system-on-nh-48-in-gujarat/ (search summary) - 2026-10-26
- S7 https://opengovasia.com/india-launches-barrier-free-multi-lane-free-flow-tolling-system-on-nh-48-in-gujarat/ (search summary) - 2026-10-26
- S8 https://indianinfrastructure.com/2025/12/18/centre-announces-barrier-free-toll-collection-by-2026/ - 2026-10-26
- S9 https://www.legitquest.com/act/national-highways-fee-determination-of-rates-and-collection-rules-2008/9B4C - Fee Rules 2008 - 2026-10-26
- S10 https://www.newsonair.gov.in/govt-revises-national-highways-fee-rules-higher-charges-for-vehicles-without-valid-fastag - 2026-10-26
- S11 https://factly.in/explainer-what-is-the-new-100-metres-rule-in-toll-plazas (search summary; also taxguru and Hitavada) - 2026-10-26
- S12 https://morth.nic.in/sites/default/files/circulars_document/Toll-2019.03.07-Guidelines%2C%20SOP%20for%20toll%20notifications%20and%20mandatory%20ETC%20Infrastructure%20in%20all%20Toll%20Lanes_%20MoRTH%20Guidelines_07.03.2019.pdf (search snippet only) - 2026-10-26
- S13 https://www.tribuneindia.com/news/j-k/come-december-1-toll-plazas-in-jk-to-go-cashless-2695 (search summary) - 2026-10-26
- S14 https://m.indiamart.com/impcat/toll-booth.html and https://worldarchitecture.org/architecture-projects/mggm/vadodarabharuchtollplaza-project-pages.html (search snippets) - 2026-10-26
- S15 https://www.newsonair.gov.in/nhai-directs-display-of-monthly-and-annual-pass-information-at-all-national-highway-fee-plazas and https://www.punekarnews.in/?p=5758 (search snippets) - 2026-10-26
- S16 https://advocategandhi.com/nh-09-rampur-rudrapur-section-koyla-village-rampur-uttar-pradesh-nagla-village-udham-singh-nagar-uttarakhand-a-comprehensive-legal-analysis-of-toll-fee-notification-2026/ - 2026-10-26
- S17 https://tollguru.mapup.ai/toll-wiki/uttarakhand-toll-roads - 2026-10-26
- S18 https://www.trivenicabs.in/toll-cost/delhi-to-nainital - 2026-10-26
- S19 https://nainital.nic.in/tips-for-tourists/ - 2026-10-26
- S20 https://thecsrjournal.in/nainital-municipal-corporation-puts-two-wheeler-entry-fee-on-hold-amid-outcry/ (search summary) - 2026-10-26
- S21 https://www.energetica-india.net/news/uttarakhand-to-introduce-green-cess-on-vehicles-entering-from-other-states (search summary) - 2026-10-26
- S22 https://www.etvbharat.com/en/bharat/uttarakhand-to-start-collecting-green-cess-at-15-points-from-february-15-enn26020803686 (search summary) - 2026-10-26
- S23 https://www.indiatvnews.com/news/india/kainchi-dham-fair-2026-no-private-vehicle-entry-allowed-police-issue-major-traffic-advisory-check-details-here-2026-06-11-1044510 (search summary) - 2026-10-26
- S24 https://www.goodreturns.in/baloh-fee-plaza-toll-plaza-tp1048.html (search summary) - 2026-10-26
- S25 https://trucksimulator.wiki.gg/wiki/Toll_Gate/Euro_Truck_Simulator_2 - 2026-10-26
- S26 https://racinggames.gg/article/stop-hitting-the-barrier-a-guide-to-euro-truck-simulator-2-tolls (search summary) - 2026-10-26
- S27 https://trucksimulator.wiki.gg/wiki/Toll_Gates/American_Truck_Simulator (search summary) - 2026-10-26
- S28 https://highbrowinteractive.com/games/truck-masters-india (search summary) - 2026-10-26

Blocked/unreadable: parkplus.io (HTTP 403), factly.in direct page (403), NHAI PDFs (6-laning manual, vol-II, ETC lane procedure) and IRC SP:87-2019 PDF (binary, unreadable by the fetch tool), JICA PDF (over size limit), eparlib.nic.in (DNS failure), SP:84-2014 PDF (over size limit).

---

# PART 2: TRAIN STATIONS

Read 2026-10-26. Evidence tags: [A] official, [B] reputable secondary, [C] forum/blog/game-wiki/vendor, [E] engineering estimate.
All metres unless stated. Sources are numbered S1..S22 and listed at the end.
Honesty note: several official documents (RDSO drawings, Works Manual, 2023 signage booklet) could not be read as text; where a number comes only from a secondary summary it is tagged [B]/[C] and flagged "verify".

---

### 0. The Fab page given (what it really is)

- The listing 0d4fdf99-... opened in the Browser tool (WebFetch got HTTP 403). It is NOT a train station: it is "Modular Toll Station - Vol. 1" by DerSky, Unreal Engine format, last update 3 July 2026, first published 13 Feb 2023. [C] S1
- Contents per the seller: 23 meshes with variations; modular roof with colour variations; 4 roof meshes; 2 pillars; barrier + base; height barriers; bollard, pylon, lamp, bin, fence, payment machine, concrete blockers, traffic island, divider; big sign (30 variants) and LED sign (6 variants); traffic-light + lamp blueprint (on/off, intensity); 3 master materials with ORM textures; dust/dirt on meshes. [C] S1
- Not stated by the seller: LOD count, collision, Nanite, tile size. [C] S1
- Useful as a feature-list template only (roof colour variants, sign variants, blueprint lights, master-material + ORM workflow). It gives no railway data.

---

### 1. Indian Railways (broad gauge) design numbers

### 1.1 Gauge, track, rails, sleepers
- Broad gauge = 1.676 m between rail inner faces. [B] S9 (Wikipedia Tanakpur infobox "1,676 mm"), standard fact [E-confirmed]
- Wheel gauge 1.599-1.602 m; tread dia of new wheel 0.914-1.092 m; flange projection 28.5-35 mm. [B] S3
- Centre-to-centre of tracks, new works: min 5.300 m (existing works 4.265 m). [B] S3
- Rail section: 52 kg/m and 60 kg/m (60 kg = UIC60, 172 mm high, 150 mm foot, [E] from UIC60 geometry). [B] S12
- Sleeper density for main-line BG renewals/new lines: min 1660 per km = about 0.60 m spacing; loops/sidings up to 50 km/h: 1540 per km = about 0.65 m. [B] S12 (PWM correction slip as quoted)
- Concrete (PSC) sleeper length about 2.60 m [C] S12; wooden BG sleeper 2.75 x 0.25 x 0.13 m [C] S12. Use 2.60 for modelling [E].
- Ballast depth and shoulder: not verified; use 0.30 m under sleeper, shoulder 0.35 m [E].
- Station-yard gradient: new works 1 in 1200 desirable (existing 1 in 400); so station tracks are nearly level. [B] S3
- Buffer height of rolling stock above rail: 1.030-1.105 m; coach floor height 1.220 m; coach body width 3.250 m; body length max 21.34 m (bogie vehicle). [B] S3 Buffer-stop face height should match: use about 1.10 m [E].
- Formation width, single line, straight, embankment: 6.85 m (cutting 6.25 m) as read from the presentation; the column labels are scrambled, verify. [B] S3

### 1.2 Platform (height, edge, width, length)
- Platform height above rail level: high-level 0.760 min / 0.840 max; medium-level 0.455; goods platform 1.065. [B] S3 (IRICEN SOD slides); high-level 0.76-0.84 also in IS 13180 summary [B] S11
- Platform coping face to track centre: 1.670 min / 1.680 max (straight track). [B] S3, [B] S11. The task's "1.67 m" is confirmed.
- Platform wall (not coping) face to track centre: 1.675 min / 1.905 max. [B] S3
- Any structure from rail level to 0.305 m above rail: new works 1.905 m from track centre (existing 1.675 m); structures above 0.305 up to 4.420 m: 1.905 m rising to 2.360 m in station yards (new works), so canopy columns/walls must stay about 2.36 m from track centre. [B] S3
- Platform clear width: min 3.6 m for a passenger platform; island platform at an important station min 6.0 m (IS 13180 summary). [B] S11. A study-guide page quotes min 6 m island / 4 m side platform citing Works Manual 2022, not verified. [C] S10
- Platform surface cross slope 1 in 40 to 1 in 60 away from track; coping min M20 concrete; longitudinal gradient max 1 in 1000. [B] S11
- Platform length: 24 coaches + engine = about 600 m on a BG main line; Howrah's new Platform 24 is 635 m; a standard loop is about 650 m. [C] S10, [B] S14. "Short" platforms at branch stations are common (Kumaon passenger trains are short) [E]; model lengths below in section 4.
- Kathgodam history: one high-level and one rail-level platform in 2010, a new high-level island platform was then being built; works later listed as "raising platform level, yard remodelling". [A] S5 (Lok Sabha answers as relayed)

### 1.3 Foot overbridge (FOB), clearances
- Minimum height of the FOB underside above rail level where 25 kV AC traction is used: 6.250 m (ROB: 5.870 m). [B] S3. So the task's "6.25 m" is confirmed; Kathgodam line is electrified (S6), so use 6.25 m or more.
- FOB width: practice varies. Examples 4.0 m and 6.1 m at one station [A] S13 (Lok Sabha answer); a study guide says 6 m wide, 4 m clear height (not confirmed) [C] S10; a news article says a 2012-13 guideline asked 10 m for busy stations [B] S15 (page blocked, taken from search snippet; verify).
- Recommended for the kit: FOB clear width 3.0 m (halt/medium) and 4.0 m (terminus), stairs width the same [E].
- Stair riser: slide deck gives max 0.178, min 0.102 (unverified origin). [C] S16. Use 0.165 riser x 0.30 tread [E].
- Platform shelter extension up to the FOB landings (rule of thumb in lecture notes). [C] S13b

### 1.4 Shed / canopy
- No official height/column spacing found. Indian platform shelters are usually a steel roof on "Y"-shaped or single columns, corrugated sheet roof; the Fab Indian props pack shows a Y-column shelter with blue corrugated roof and tactile-edge tiles. [C] S17
- Modelling values: roof underside 4.5-5.0 m above platform top (about 5.3-5.8 m above rail), column spacing 6.0 m, column line at least 2.36 m from track centre per SOD above (practically 3.0-3.5 m, i.e. 1.3-1.8 m behind the platform edge), roof overhang toward track must stay inside the structure gauge (check 2.36 m rule) [E].

### 1.5 Platform edge line, tactile, accessibility
- Railway Board "Guidelines on accessibility for divyangjan" issued 24 Nov 2022, gazetted 13 Nov 2023; includes tactile guiding blocks (raised-dot near the edge, line tiles to guide). [B] S18
- Indian practice: yellow warning strip near the edge; width and setback not verified. Use 0.60 m wide yellow strip, 0.60 m back from the coping, with raised-dot tactile tile [E] (UK DDA uses 0.6-0.7 m from edge [B] S18b, not an Indian figure).

### 1.6 Signage and name boards
- Official "Standard Signages at Stations" (April 2023, addendum ACS No.1 dated 20 June 2024): blue text on white and white text on blue; small/medium station tertiary board is a 0.60 m square (up to 0.75 m if wall mounted or viewed from afar) set with its diagonal horizontal, centre at 2.0 m above the platform, lettering 35-75 mm, red ring cut by a blue band; language order Hindi then English in Hindi-speaking states, local language / Hindi / English in other states. [A] S7 (read through search summary, the PDF is a scan and could not be read directly)
- Principal name board at each platform end, secondary boards about every two coaches, at least one visible from any compartment. [B] S7b (parliament answer, via search summary)
- The classic board still seen at nearly all stations, including Kumaon: yellow board with black lettering, station name in Hindi, English (and a regional language where applicable), and a line "height above mean sea level" in metres; e.g. Wikipedia lists reduced levels like 313.95 m at Motichur. [C] S8 (ixigo) and [B] S8b (Wikipedia). The new official standard replaces this look with blue/white boards gradually. For Uttarakhand (Hindi state) the order is Hindi then English (Sanskrit is the second official language, Dehradun board fact-check). [B] S8c
- Platform number boards: yellow/white boards, numbers 1-4, combined "1-2", "3-4" boards in the Fab Indian pack; official dimensions not found. [C] S17
- Warning signs seen in Indian packs: "Caution 25000 Volts", Danger, No Smoking. [C] S17

### 1.7 Other furniture (no official dimensions found)
- Benches: classic red+white bench, steel seating unit; platform clock; PA horn; lamp posts; bins; luggage trolley; water cooler; electrical boxes. [C] S17
- Level crossing: interlocked gates; check-rail clearance on level crossings min 51 mm / max 57 mm. [B] S3 (gate geometry not found; use road width 5.5-7.0 m between lifting barriers, barrier arm about 3.2-4.0 m each [E]).
- Fences, kiosks, tea stalls: stalls of 3 x 3 m footprint fit the 3 m grid [E]; Fab Indian pack includes a vendor stall [C] S17b.
- Buffer stop: dead-end hydraulic/friction buffers; RDSO draft spec covers energy-absorbing buffer stops for 16-22.5 t axle loads and 52/60 kg rails; height not read. [B] S19. Use 1.10 m buffer centre height [E, from the buffer height above].

---

### 2. Real stations nearby

All from Wikipedia infoboxes (tag [B]) unless stated; infobox numbers sometimes conflict and are flagged.

| Station | Code | Elevation | Platforms / tracks | Notes |
|---|---|---|---|---|
| Kathgodam | KGM | 518 m (infobox); text says 625 m, conflict | 3 (text says 4) / 6 | Terminus of the old metre-gauge Rohilkund & Kumaon Railway; line opened to Kathgodam 1884; Izzatnagar division, North Eastern Railway; British colonial building style; foot of Shivalik hills; electrified (2023); selected for Amrit Bharat redevelopment (about Rs 14.78 crore) per a Grok-based encyclopaedia, weak. [B] S2, [C] S6 |
| Haldwani | HDW | 443 m (suspicious: same value as Lalkuan) | 3 / not stated | Main station before the terminus; first train reached Haldwani 24 Apr 1884. [B] S4, S20 |
| Lalkuan Jn | LKU | 443 m | 5 / 9 | The only real "Junction" of the area; links Bareilly line and Kathgodam; Haridwar link history from 1886. [B] S21 |
| Kashipur Jn | KPV | 237 m | 3 / 4 | Called Junction, well sheltered. [B] S22 |
| Ramnagar | RMR | 344 m | 4 / 4 | Line extended from Moradabad 1907; electrification "under progress". [B] S23 |
| Tanakpur | TPU | 263 m | 3 (+2 under construction) / 2, broad gauge 1.676 m | Steep slope story: a train rolled back 35 km after brake failure. [B] S24 |
| Rudrapur City | RUPC | not read | 2 / 4 | Small station, platforms not well sheltered. [B] S25 |
| Kaladhungi | none | none | none | No railway station found (it is a road town); do not model. [E] |

- Gauge history: Kathgodam line was metre gauge from 1884. A 2007 Lok Sabha answer says a broad-gauge line already existed on Lalkuan-Kathgodam. [A] S26 The Bareilly-Lalkuan section was converted in about Dec 2011 / 2012; Tribune reported the work finishing in 2012. [B] S6, S27. The task's "1994" date is NOT supported by any source I found, treat as unconfirmed.
- Layout of a terminus: a few platforms ending at buffer stops, a station building across the end or along the side, a goods yard and sidings with the timber heritage. Kathgodam: one high-level and one rail-level platform in 2010, then an island platform. [A] S5, [E] for the layout
- Building style: British colonial red-brick/cream building with pitched roof at the old Kumaon stations (Kathgodam described as Victorian-era red brick) [C] S6. Cream+maroon and yellow boards: I found no documented colour standard; this is the common look of Indian Railways stations. [E]
- Halt vs junction: halts ('F' category) are the smallest stops: one or two platforms, a shelter, a name board, maybe a ticket hut; Indian Railways must get Railway Board approval to close a halt. [B] S28. No physical layout standard was found; typical size from [E].
- Photos cannot be saved; no source text described Kathgodam's roofing material or colours beyond "British colonial style". [C]

---

### 3. Feature checklists of Fab / Unreal packs (comparables)

| Pack | Pieces | Notes |
|---|---|---|
| Modular Toll Station Vol.1 (the given page) | 23 meshes + variants | Master materials x3, ORM, colour roof variants, light blueprint, dirt. [C] S1 |
| Modular Subway Station Pack (Harish hari77, UE 5.7, published 2026-04-27, price from about Rs 335) | 24+ static meshes | Platform tiles, benches, stalls, poles, walls, roofs, props; master + instances; PBR BaseColor/Normal/Roughness/ORM; Nanite compatible, Lumen compatible; day and night demo scenes; clean folder structure. No LODs, no trim sheets stated. [C] S29 |
| Railway Station Platform Modular Pack (Poly Valley Studio, FBX, 4K PBR, Rs 1,791+) | 11 props | Floor modules, roof/canopy, FOB stairs, waiting shelter, vendor stall, railings, bench, structural bits; "snap-friendly". [C] S17b |
| Indian Railway Platform Props Pack (VFX Shashwat, forum) | 5 structures + 40+ signs + props | FOB with blue corrugated roof, Y-column shelter, open gable shelter, reservation office with outside stairs, station office; 40+ Hindi/English signs (yellow name boards, platform numbers, 25 kV warning); track section, bench, clock, PA horn, lamp, bins, trolley. [C] S17 |

Typical checklist to copy: master material + instances with colour/dirt parameters; PBR with packed ORM; trim sheet or shared atlas; Nanite on; collision on every piece; day/night demo scene; light blueprint; sign variants; consistent grid and pivots; LOD data is rarely stated (with Nanite, LODs are optional; keep simple LODs for non-Nanite foliage-free props [E]).

---

### 4. Modular kit recommendations (all [E] unless tagged)

### 4.1 Grid
- Base grid 3.0 m horizontal (shelter bay 6 m = 2 cells; platform widths are 1.5 m multiples, see below), sub-snap 0.5 m; vertical step 0.15 m (stair riser 0.15-0.165).
- Key datum: rail head = Z 0. Platform top Z 0.84 m (use 0.76 for halts at the low end). Platform coping face at 1.675 m from track centre. Track centre spacing 5.3 m (new yards). Track gauge 1.676 m.
- Platform widths: side platform 4.5 m (3.6 min clear + margin) for medium/terminus, 3.0 m for a halt (below IS minimum 3.6 m, it is a game halt); island platform 6.0 m (official min for important stations) or 7.5 m with FOB stair.
- Length cell: 6.0 m bay (two 3 m cells) for canopy and platform segments; end ramp 6.0 m long, slope 1 in 6 [E].

### 4.2 Piece list per variant
Common to all:
1. Platform slab segment 6 x 4.5 x 0.84 with coping edge, tactile strip, yellow line (variants: plain, wet, worn).
2. Platform end ramp 6 m.
3. Coping/edge trim piece 1.5 m (separate for broken edges).
4. Platform wall/face with brick/stone (rail side) 6 m.
5. Yellow name board on 2 posts: board about 3.0 x 0.9 m, bottom at 2.2 m (classic style); also the new 0.60 m blue tertiary board.
6. Platform number board.
7. Bench x2 variants, lamp post (4.5 m tall), bin, clock, water point.
8. Fence segments 3 m (chain-link and pipe railing).
9. Track pieces: rail 60 kg, sleepers 2.60 m at 0.60 m spacing, ballast section, buffer stop.
10. OHE mast (about 8.0 m above rail, 4.0 m from track centre [E]) and catenary only if electrified lines are shown.

Small halt (1 platform, about 80-120 m, 14-20 bays):
- 1 side platform 3.0-3.6 m wide, 1 open gable shelter 6 x 3 m, 1 ticket hut/office 4.5 x 3 m, name board (yellow), bench, lamp posts every 12 m. No FOB. Stone/brick plinth.

Medium station (2-3 platforms, Haldwani/Kashipur class, 300-450 m):
- Station building 15-24 m long x 6 m deep, pitched tiled roof (cream + maroon trim [E]), verandah 3 m deep, booking window and waiting room modules; 6 m bay Y-column canopy (steel roof, 4.5-5.0 m under); FOB with stairs 3.0 m wide, clearance over rails 6.25 m (use 6.5 m); stalls (3 x 3 m); signal post (about 5 m high mast with colour-light head [E]); level crossing with gate at yard end.

Terminus (Kathgodam class, 3-4 platforms, 6 tracks):
- End-on concourse across the platform ends (cross platform 6 m), station building 30-40 m long with a clock tower option, terminal roof or trainshed bay 12 m span, buffer stops with hydraulic buffers, island platform 6.0-7.5 m, platform lengths 300-600 m (a game version 250-400 m [E]), water columns, engine shed/loco pit (diesel/electric depot), goods shed 6 x 24 m, retiring rooms block.

### 4.3 Technical delivery (Blender to UE)
- Trim sheet 2048 for brick/stone/concrete/metal; master material with colour+dirt parameters; Nanite enabled for large pieces; simple collision (box per slab, per column); LOD0 only except instanced props; pivot at bottom-corner on the grid; name prefix HTS_Stn_*. Keep rail-height datum at Z 0.

---

### Sources (URL, date read 2026-10-26)

- S1 Fab: Modular Toll Station Vol.1 (given listing, read through the Browser tool): https://www.fab.com/listings/0d4fdf99-3fd2-4401-9110-ecd888f498f2
- S2 Wikipedia, Kathgodam railway station: https://en.wikipedia.org/wiki/Kathgodam_railway_station
- S3 IRICEN / S.K. Bansal, Schedule of Dimensions slides (IRSOD 2004), hosted by IRIMEE: https://rskr.irimee.in/sites/default/files/SOD-EXPLANATION.pdf (text extracted locally)
- S4 Wikipedia, Haldwani railway station: https://en.wikipedia.org/wiki/Haldwani_railway_station
- S5 Lok Sabha answers on Kathgodam platforms (via search): https://eparlib.nic.in/bitstream/123456789/581590/1/86061.pdf and https://eparlib.nic.in/bitstream/123456789/612257/1/114212.pdf
- S6 Grokipedia, Kathgodam railway station (weak source): https://grokipedia.com/page/Kathgodam_railway_station
- S7 Railway Board, Standard Signages addendum ACS No.1, 20 Jun 2024 (scan; used via search summary): https://indianrailways.gov.in/railwayboard/uploads/directorate/GATI-SHAKTI/2024/ACS%20No_%201-%20Signage%20guideline%20for%20Railway%20station%20dt_%2020_06_2024.pdf and CR copy https://cr.indianrailways.gov.in/cris//uploads/files/1722333570427-23072024%20Signage%20Guidelines%20for%20Railway%20Stations.pdf
- S7b Rajya Sabha question on name-board placement: https://rsdebate.nic.in/bitstream/123456789/90530/1/PQ_195_15032002_S194_p34_p34.pdf
- S8 ixigo, "Why is mean sea level written on railway station boards": https://www.ixigo.com/travel-stories/why-is-the-sea-level-written-on-railway-station-boards-story-1167117
- S8b Wikipedia, Motichur railway station: https://en.wikipedia.org/wiki/Motichur_railway_station
- S8c The Quint fact-check, Dehradun station board: https://www.thequint.com/neon/web-culture/no-urdu-hasnt-replaced-sanskrit-name-at-dehradun-railway-station-fact-check
- S9 Wikipedia, Tanakpur railway station: https://en.wikipedia.org/wiki/Tanakpur_railway_station
- S10 IIT Kanpur SATHEE railway GK (study guide, Works Manual 2022 figures, unverified): https://sathee.iitk.ac.in/sathee-railway-exams/student-corner/railway-gk/operations/terminal-operations and https://sathee.iitk.ac.in/sathee-railway-exams/student-corner/railway-gk/indian-railway-features/infrastructure
- S11 InfraLens summary of IS 13180:1991: https://infralens.in/code/IS-13180
- S12 SATHEE track components / JICA DFC report / PWM correction slip (via search): https://rrb.iitk.ac.in/sathee-railway-exams/student-corner/railway-gk/track-engineering/track-components and https://openjicareport.jica.go.jp/pdf/11866266_02.pdf
- S13 Lok Sabha answer, Ghaziabad FOBs 4.0 m and 6.1 m: https://eparlib.nic.in/bitstream/123456789/961876/1/AU1473.pdf ; S13b lecture notes https://www.rcet.org.in/uploads/academics/rohini_28896616599.pdf
- S14 Swarajya, Howrah platform 24 (635 m): https://swarajyamag.com/news-brief/howrah-stations-new-platform-24-to-begin-operations-tomorrow-with-24-coach-train-capacity
- S15 The Statesman, Mumbai stampede FOB norms (403 on fetch; snippet only): https://www.thestatesman.com/india/mumbai-stampede-railway-norms-violated-overbridge-1502508204.html
- S16 SlideShare, Indian Railways station layout (unverified origin): https://www.slideshare.net/skmeena3/different-cross-sections-of-rails-and-railway-station-layout
- S17 Unreal forum, VFX Shashwat Indian Railway Platform Props Pack: https://forums.unrealengine.com/t/vfx-shashwat-indian-railway-platform-props-pack/2744424
- S17b Fab, Railway Station Platform Modular Pack (Poly Valley Studio): https://www.fab.com/listings/62f9bf38-d832-4399-ad6f-11d259d9135a
- S18 Railway Board divyangjan guidelines (slides via search): https://docs.google.com/presentation/d/19tfIhNHN2epnWR_0uJ7ZN7pGMTwDLQBV/htmlpresent ; S18b UK tactile paving: https://www.marshalls.co.uk/landscaping/commercial-paving/products/tactile-platform-edge-paving
- S19 RDSO draft buffer-stop spec: https://rdso.indianrailways.gov.in/uploads/Final%20draft%20spec(1).pdf
- S20 Wikipedia, Haldwani: https://en.wikipedia.org/wiki/Haldwani
- S21 Wikipedia, Lalkuan Junction: https://en.wikipedia.org/wiki/Lalkuan_Junction_railway_station
- S22 Wikipedia, Kashipur Junction: https://en.wikipedia.org/wiki/Kashipur_Junction_railway_station
- S23 Wikipedia, Ramnagar railway station: https://en.wikipedia.org/wiki/Ramnagar_railway_station
- S24 see S9
- S25 Wikipedia, Rudrapur City: https://en.wikipedia.org/wiki/Rudrapur_City_railway_station
- S26 Lok Sabha 2007 answer, Lalkuan-Kathgodam BG exists: https://eparlib.sansad.in/bitstream/123456789/540578/1/40541.pdf
- S27 Tribune, Mar 2012 gauge conversion: https://www.tribuneindia.com/2012/20120313/dun.htm
- S28 Railway Board halt master circular 18 Jun 2025: https://indianrailways.gov.in/railwayboard/uploads/directorate/traffic_comm/18_06_2025%20Para%209_0%20of%20Halt%20-%20Master%20Circular.pdf
- S29 Fab, Modular Subway Station Pack: https://www.fab.com/listings/7380018a-7962-4d9f-b9eb-5522929e25bc

Not read (blocked/404/scan): Indian Railways Works Manual, IRSOD 2022 full text (404), RDSO platform-shed drawings, signage booklet body.

---

# PART 3: THE PRODUCER'S DROPPED MODEL (checked 2026-10-26)

`D:\HimalayanTruckSim_UE\assets\posto-pedagio-toll-station-rodoanel-ccr\` is a Brazilian toll plaza (a Blender file and one 1080 px texture). The folder name carries a real concession company and **no licence file or author is in the folder**. It was opened read-only in a headless Blender with scripts disabled (`claude_temp/scripts/toll/inspect_ref.py`). [D]
- 42 objects, 105,054 polygons (six lane meshes of 14,824 polygons each), one material, one texture. Too heavy and not licensed for the game: **not imported, not copied, not in git.** Used as a layout reference only, like the Fab listing: six lanes at a 5.1 m pitch, a roof of 35 x 15 m on pillars 4.76 m high, a booth of 2.4 x 1.2 x 2.1 m on a 0.17 m plinth, one pillar row at the exit end. These agree with the code numbers of part 1 (pitch 5.1 m against our 5.3 m).
- If the producer wants it used for real: find the author and the licence first (the Sketchfab page shows it; CC-BY needs credit, CC-BY-NC cannot go into a Steam game), remove the brand and logos from the texture and remodel the mesh to a budget. We model our own instead.

# PART 4: THE FAB LISTING (checked 2026-10-26)

"Modular Toll Station - Vol. 1" (DerSky, Unreal format, updated 3 July 2026; the page opened in the browser tool, the plain fetch got HTTP 403). Feature checklist, taken as a list of ideas only [C]: modular roof with colour variants, 2 pillars, barrier + base, height barriers, bollard, pylon, lamp, bin, fence, payment machine, concrete blockers, traffic island, divider, big sign (30 variants), LED sign (6 variants), a lamp and traffic-light blueprint, 3 master materials with ORM textures, dirt on the meshes. Our kit covers every item with our own geometry and adds what an Indian plaza needs (part 1). That listing does not state LODs, collision or tile size.

# PART 5: OUR DATA: tolls and stations in the map [D]

Sources: `scratch/net_uk_v5/stage1_extract/controls.json` (the OSM extract of the data step: signals, toll, gates ... with the ids of the roads that carry the node, `Docs/OSM_DATA_STEP.md`) and `Data/Raw/osm/uttarakhand/pois.json` (OSM nodes with `railway=station|halt`). Game coordinates (x east, y south, metres) from the region geo-reference (centre 29.95 N 79.30 E, 1:19, landscape half width 8,128 m). The full lists are in `claude_temp/out/toll_station/data_scan.txt` (script `claude_temp/scripts/toll/data_scan.ps1`, PowerShell, no Python).

**Toll nodes:** 78 in the download box, 49 inside the landscape, **25 plazas** after joining nodes closer than 40 game metres (the two directions of one plaza, or the lanes of a big one, are separate OSM nodes): 10 nodes at (893, 5932) (the biggest, on the Rudrapur - Kichha side), 4 each at Brijghat (-6050, 6879) and (-1033, 6517), 2 each at Siwaya (-8066, 4972), Joya (-4464, 6481), (-2103, 4111) near Kashipur, (-4332, 3157), (-7314, -1062), (-6489, 220), (-5963, -1510), (-8067, -313), (2857, 7980); single nodes at (831, 3305) (the nearest to the hero road, north-west of Kathgodam), (-6193, -2942), (-6271, -2967), (-6107, -2475), (-7726, 2124), (-7728, 6446) "Khadkhadi Main Entry Toll Plaza", (-8063, -2690), (-2690, 6773), (-2784, 6760), (3195, 5923), (3920, 7164), (4029, 5770), (4412, 5574). Several have no way id in the extract: the placement stage snaps to the nearest road within a limit and reports the ones it cannot place. The data step already put 38 of the 78 into the lane graph as toll controls (`Docs/ROAD_GRAPH_SCHEMA.md`).

**Railway stations:** 185 `station` and 6 `halt` nodes in the box, about 150 inside the landscape. The ones that matter for the game:

| Station | game (x, y) | class used for the kit |
|---|---|---|
| Kathgodam | (1252, 3977) | **terminus**: the hero road NH 109 starts here |
| Haldwani Railway Station | (1185, 4273) | medium (3 platforms) |
| Lalkuan Junction | (1104, 5115) | medium + junction (5 platforms, 9 tracks) |
| Pantnagar | (1107, 5427) | small |
| Haldi Road, Tanda Halt, Rudrapur City | (809, 5300), (664, 5052), (405, 5706) | small / medium |
| Kashipur Junction | (-1722, 4338) | medium |
| Ramnagar | (-904, 3261) | medium |
| Kotdwara | (-3949, 1195) | terminus (end of the Garhwal branch) [E] |
| Tanakpur | (4109, 5137) | small terminus (end of the Tanakpur line) |
| Haridwar, Rishikesh, Dehradun, Roorkee, Moradabad Jn ... | see the file | medium / terminus by name |

Rail LINES are not in the data yet (the layer extractor skips `railway=rail` ways): the platform direction of a station comes from a new small extraction, described in `Docs/TOLL_AND_STATION.md`.

# PART 6: DESIGN CHOICES FOR OUR KITS

1. Own geometry from scratch in Blender, nothing imported from any pack. Real size in metres, Z up, travel / front +X, left +Y, origin on the ground (as the sign kit and the vehicles).
2. Materials: six tileable PBR sets (concrete, paint, metal, stone, roof, rubber; 1024 px, albedo + normal + ORM, generated by our Blender script) tinted by the vertex colour, so one grey texture gives cream, maroon, yellow, blue. No licence question: every pixel is generated by our script.
3. Collision: simple boxes named `UCX_<mesh>_NN` in each FBX (the engine turns them into the simple collision of the mesh).
4. Sign lettering reuses the sign kit glyph and Hindi word meshes (`SM_HTS_SignGlyph*`, `SM_HTS_SignWord_hi_*`).
5. Lane count follows the road (2-lane hill road: one booth lane each way with a median island; NH 4-lane: 2 + 2; wide plains road: up to 6 + 6), canopy modules of 5.3 m per lane.
