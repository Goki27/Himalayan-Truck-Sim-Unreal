# STORY STRUCTURE: three acts, the father's last route, twenty-one missions

Part 2 of the writing package in `Docs/Story/`. Companions: `STORY_BIBLE.md` (people, places, tone), `TRIGGERS.md` (every trigger named here), `SCRIPT_OPENING.md`, `SCRIPT_DIALOGUE.md`, `LOGBOOK_PAGES.md`, `STORY_DATA_SPEC.md` (the machine version in `Data/Story/missions.json`).

**Status: DRAFT 1 for the producer.** All numbers are proposals. Distances: **table km** = measured on our generated road network (`Data/Jobs/routes.json`); **real km** = real road length (✔ read on a web page in this session, ◐ estimate to check). Trigger names in `backticks` are listed in `TRIGGERS.md` with their status (exists / derive / new / design).

## 0. Changes to the approved proposal (for the producer to confirm)

The proposal `Docs/STORY_AND_OPENING.md` is approved as the plan. Writing it out in detail showed six places where the facts or the data disagree with it. Each is fixed here and each can be reverted.

| # | Proposal says | Fact found | Fix used in this package |
|---|---|---|---|
| 1 | Ustad tells a story "at the Kainchi bend" on the Haldwani – Nainital trip | Kainchi Dham is 9 km from Bhowali on the Nainital–Almora road ✔: it is **not** on the road to Nainital | The first-trip story is told at an invented bend on the Nainital road, "Teen-Dhara Mod" (three springs); "Do-Peepal Mod" (two peepal trees) is kept for the bend of the last night. Kainchi becomes the dhaba stop of the **Almora** run (M04) |
| 2 | Haldwani – Nainital "about 28 real km"; game road 1,234 m | The real road is about 41 km (6 km to Kathgodam, then 35 to 36 km ✔); `routes.json` measures 22.86 km on our road | Both numbers are shown; first pay is a scripted Rs 1,800 so the number does not matter for the story |
| 3 | The bus window shows Kainchi, Nainital's lake, Bhimtal and Kathgodam in one ride | A through bus Almora – Haldwani goes by Bhowali and Kathgodam; Nainital's lake and Bhimtal are side trips | Creative licence kept, written as a bus that goes "via Bhowali, Nainital" in the montage; an alternative is in `SCRIPT_OPENING.md` section 3 |
| 4 | "Loan bar moves by 7 %" on the first pay of Rs 1,800 minus fuel | Rs 1,800 − fuel (about Rs 550) = Rs 1,250 = 5 % of Rs 25,000 | Joshi gives Rs 500 "shagun" (first-trip gift) so Rs 1,750 = 7 % exactly |
| 5 | The company's old truck has a heavy-vehicle (HMV) job; Hima holds a licence | `trucks.json` lets licence 1 drive the Yak; real law needs the HMV class; `economy.json` gives licence 2 at reputation 150 | Hima drives on a **learner's permit with Ustad beside him** in M01 (legal in the story); M03 "RTO Day" grants licence 2 by story override (needs the economy session to accept the override, or lower the 150) |
| 6 | Start money in `progress_rules.json` is Rs 25,000 | The story needs a **debt** of Rs 25,000 and cash 0 | Handover item for the UI / economy session; this package only needs "a loan balance, a way to pay it down, milestones at 25, 50, 75, 100 %" |

## 1. The three acts at a glance

| | Act 1 "The ghat" | Act 2 "Long roads" | Act 3 "Own truck" |
|---|---|---|---|
| **Game calendar** | late May to mid July (about 7 weeks) | mid July to February (about 7 months) | March onward (open) |
| **Place** | Haldwani, Kathgodam, Bhowali, Nainital, Almora, Kainchi, Ranikhet | Pithoragarh, Bageshwar, Kausani, Thal, Munsiyari, Dharchula, Mukteshwar | Himachal, Nepal (far west), Ladakh; Kumaon stays open |
| **Licence** | 1 (learner) → 2 at M03 | 2 → 3 (hill and hazardous endorsement) after M15 | 3 |
| **Player learns** | brakes, gears, hairpins, wet roads, hill etiquette (uphill first), the first monsoon | long climbs, closures with detours, convoys, load weight, tyres, engine heat, snow chains, black ice | patience, route planning, thin air, border paper, fuel gaps |
| **Story spine** | Hima takes the job; learns the logbook; first doubts about the night run (the Almora road) | the mosaic of the father's last week (clues C1 to C7); the bad month; the anniversary run | the loan is cleared; he buys his own truck; the last temptation (a storm) |
| **Loan bar** | 100 % owed → 75 % (end of Act 1: M07 pays the first quarter) | 75 % → 0 % (with a setback of +16 % in the bad month) | already cleared; the bar is replaced by "own truck" |
| **Feel** | warm, a little funny, wide-eyed | longer, quieter, colder | open, proud, a little lonely |
| **Ends with** | M07 night fog run to the home village | M16 anniversary run, the last logbook page | M17B Baba's Last Load (the apparition), then M20 Manali – Leh and the epilogue |
| **Play time** | about 8 to 10 hours | about 20 to 25 hours | open |

The story missions are **about one hour of play apart**; between them the player runs the free job loop (job board → load → drive → deliver → pay → upgrade). A story mission never replaces the loop; it is a job with extra people in it.

## 2. The main arc: the loan and the father's last route

**The loan.** Rs 25,000 (the funeral and the farm-society loan). **Recommended implementation (the simplest that fits the code that exists):** the career ledger (`Ledger` in `Jobs/Core/HtsJobsCareer.h`, which already allows a negative balance down to a debt limit of Rs 50,000) **starts at −Rs 25,000**; the loan bar is "how much of that hole is filled": `paid % = (balance + 25,000) / 25,000`, capped at 100 %. Every delivery fills it, every fine, tow or repair digs it again (that is the bad month, for free). No "send home" slider is needed in version 1; a slider can be added later. The money is Aama's; the story never forbids spending, only comments. Milestone flags fire once, upward: `loan.paid.25`, `.50`, `.75`, `.100` (the bar itself is live and can fall back). Needs from the UI / economy session: a start balance of −25,000 (the file `progress_rules.json` says +25,000 today) and the bar widget.

**The father's last route.** Kathgodam Goods Yard to Almora by the Bhowali – Kainchi – Garampani – Khairna road, the night of 11 to 12 February, two years before the game starts. He is never shown.

### 2.1 The truth (decided)

*Grounded, no villain, no crime.* The facts, in order:

1. **9 February.** Dinesh, needing money for the workshop, asks Dev for the Rs 6,200 he had lent him in December for the brake relining of the truck (the money was an "udhaar", a loan between relatives). Dev pays it back at once and **postpones the relining to 14 February**.
2. **10 February.** Heavy snow in the hills. The Almora cooperative store has run short of rice, kerosene and blankets. Its winter-supply contract with the company has a penalty clause: the goods must reach Almora by 06:00 on 12 February.
3. **11 February, 18:00.** Joshi-ji, trying to save the contract (and to give Dev a bonus he knows the family needs), offers **double rate** (Rs 6,400 instead of Rs 3,200) if Dev takes **17 tonnes** (the truck's limit is 14.5 t) overnight. Joshi-ji does not know the brakes are worn and does not check the weight himself. The depot rule "no overload, no night run" was Joshi's own.
4. **11 February, evening.** Dev asks **Karan Singh** to ride with him. Karan Singh has a fever and says: "माघ की रात, कोहरा, घाट। कल सुबह चलेंगे।" ("A night of Magh, fog, the ghat. We go in the morning.") He also says Dev should not go. Dev laughs: "आधे घंटे की बात है, ब्रेक ठीक है।" He goes alone at 20:30. Aama phones; Dev says he will be home for tea.
5. **11 February, 23:05.** Tea at **Hira Devi's dhaba** at Kainchi. He is tired. He writes the last logbook page, tears it out, folds it, and leaves it with her: "हिमा को देना, जब वो गाड़ी चलाए।" ("Give it to Hima when he drives.") He drives on.
6. **12 February, about 01:40.** Black ice at the bend below Garampani he calls "Do-Peepal Mod" in the logbook. 17 tonnes on worn brakes on ice. Found at first light.
7. **Official reason:** "accident in fog and ice". It is true. It is not the whole truth.

**Why nobody is to blame, and why everybody carries it:**
- **Joshi-ji:** he made the offer. He pays part of the interest quietly. He printed the rules on the depot wall afterwards.
- **Karan Singh:** he refused to go and then let his friend go alone. He has not forgiven himself.
- **Dinesh:** he asked for his money at the wrong week. He believes the postponed brake job killed Dev.
- **Aama:** she asked him not to go and he went. She kept the phone call.
- **Dev:** he broke his own red-ink rules (no Almora road at night in Magh; no overload; brake check before a climb) because of love and money, and trusted his skill. The mountain does not care about skill.

**What the story says about it (the lesson, never spoken in one line):** the mountain is patient and the schedule is not. A rule is a promise to your future self at a tired hour. The ending of the story is a driver who writes his own red-ink rule.

### 2.2 How dark (a producer's dial)

| Level | What changes | Recommended |
|---|---|---|
| **A, soft** | the cause stays "an accident"; no overload, no offer, no guilt; only the rules and the debt | for a family-friendly rating |
| **B, as written** | the truth above; guilt and forgiveness without any blame; no depiction | **recommended** |
| **C, harder** | Joshi-ji hid the overload and the contract penalty; a real conflict with him; the company shares some blame | not recommended: it creates the villain the rules forbid |

Level A is built by hiding clues C2, C4, C6 and Joshi-ji's secret in the data (`tags: "level_b"`).

### 2.3 Clues and where they are planted (the mystery map)

The logbook has **pages that show only in clear state when their trigger fires**, plus faded previews. The seven clues are placed so that each one makes the previous one mean something new. None is a scene; each is a page, a message or a line in the cab.

| # | Clue | Where | Trigger | What the player learns |
|---|---|---|---|---|
| C1 | A page in red ink, underlined: "माघ में रात को अल्मोड़ा रोड नहीं।" ("Never the Almora road at night in Magh.") | M04, Kainchi dhaba | `place.entered` kainchi dhaba, first time | Baba had a rule about exactly the road and the season where he died: he knew it was dangerous |
| C2 | A page with a booking: "ब्रेक लाइनिंग ₹6,200: 14 फरवरी." | M07, after the night fog run | `job.delivered` M07 | The brake job was booked for two days **after** the night he died |
| C3 | A list of small debts, ending with the cooperative's name; and **Aama's call account** | M09 (the Shraddh) | `job.arrived` M09 | The money pressure; Aama's guilt; the call from Kainchi |
| C4 | Dinesh admits the Rs 6,200 | M12 (hot engine day) | `veh.engine.overheat` resolved, with Dinesh on the phone | Dinesh's guilt; why the brakes were still worn |
| C5 | Hemwati Didi: "Dev ji took our rice at cost price every winter" | M14, Munsiyari | `place.entered` munsiyari | Why Dev was always short: he carried the mountain's winter on his own margin |
| C6 | Karan Singh in the cab: "I told him no. He laughed." | M15, Mukteshwar snow | `veh.speed.below` 5 km/h in snow, with Ustad aboard | The refusal; the friendship; the night run was a choice |
| C7 | The last page, given by Hira Devi; Joshi-ji's call or confession | M16, Kainchi dhaba, then the depot | `place.entered` kainchi dhaba in M16 | The whole night, in Baba's hand |

**The last page** (the only page longer than a few lines; see `LOGBOOK_PAGES.md`, page 80): it says the weather, the load, the tiredness, a sentence to Hima ("बेटा, ये किताब तेरी है."), a list of the rules he broke, and the last line: "सुबह तक पहुँच जाऊँगा। चाय पीकर चलता हूँ।" ("I'll be there by morning. I'll go after the tea.")

### 2.4 The choice at M16 (the only story choice with a flag)

At 20:00 on the anniversary night, Joshi-ji phones Hima with **the same offer**: 17 tonnes, double rate, by morning, because the Almora cooperative's winter stock is short again. The player chooses:

- **Decline** (take 14.5 t at 06:00 in daylight, normal rate): flag `refused_double_rate`; the run is calm; Hira Devi gives the page; Joshi-ji says "आप सही थे".
- **Accept** (17 t tonight): the truck handles worse, the fog and ice are real; at Kainchi dhaba the page is given; **Joshi-ji phones before Garampani and cancels**: "रुक जाओ, वहीं रुक जाओ। मैं ग़लत था।" The player can stop or go on; the drive stays his to finish. No punishment, no crash.

Both paths end at the same page, the same reveal and the same loan. Only some lines of the epilogue change.

### 2.5 The twist: Baba's Last Load (M17B), added on the producer's idea

*The idea:* the father died on a hard stretch of the ghat; later, with his own truck, the son gets the chance to do that road right, and while crossing it he sees his father, who tells him he loves him. This is the emotional end of the father's thread. It does **not** replace the truth of 2.1; it answers it.

**How it is built so it stays honest and is never cheap**
1. **It is earned, not given.** M17B needs the own truck (M17), the cleared loan and licence 3: the player has driven the whole story. The road is the same Almora road as M16, the same bend (Do-Peepal Mod), but the load is the legal 14.5 t, the hour is dawn, and the truck is the player's own.
2. **The bend is made hard.** In the data the road is "T2, gentle" (`TOUGH_ROADS.md`: NH109 scores 31.5); the extreme is the **conditions** (frost on the shaded bends, valley fog at dawn) and **the bend itself**: the road session gives Do-Peepal Mod a real hairpin with a drop on the valley side and a shrine nook on the hill side. The player feels why a tired man with a heavy load lost it there.
3. **The apparition is brief, warm and ambiguous.** Four short lines (see below), no horror music, no jump, no controlled truck. Whether it is a memory, a dream or a presence is never said; the same evening Aama writes that Baba came to her in a dream and only smiled.
4. **It rewards patience without punishing speed.** Passing the bend at 25 km/h or less plays the full scene; faster, the figure says only "Slowly, son... slowly." Everyone sees something; the patient driver hears the "I love you".
5. **It closes a line planted earlier.** The father's last page ends "I'll go after the tea"; his last words on the road are "Go; I'll come after the tea". Bhuwan da said he knew Dev's horn from far away (`PL.bhuwan.004`): the horn that announces the figure is that signal (two short blasts, one long).
6. **It is the father's only voice.** Everything else of him is handwriting. One recorded voice (casting note: warm, low, a plain Kumaon-Hindi speaker of about 50, no performance, no echo); the producer may choose text only.

**The lines** (`Data/Story/dialogue_act3.json`, `M17B.010` to `M17B.016`): "You've come, son." / "You drove slowly. I saw." / "What I could not follow, you followed. That is my earning." / "I love you very much, Hima." / (Hima, optional) "Me too, Baba." / "The road ahead is yours. Go; I'll come after the tea." And the fast pass: "Slowly, son... slowly."

**After:** at Almora the store people say "Dev Singh-ji's load is complete today" (Joshi-ji relays it) and Aama's dream message plays; the epilogue "Ghar" follows. Both lines are `skip: must` (they stay on screen while other lines are skipped), the apparition lines are never forced: a player who holds the skip key sees the road and the fog lift in silence.

## 3. The twenty-one missions (twenty drives and tests, one garage scene)

Seven missions make Act 1 (M01 to M07), nine make Act 2 (M08 to M16) and five make Act 3 (M17, M17B, M18 to M20); all twenty-one are listed here with their job parameters. `Data/Story/missions.json` is the same table in machine form.

**Columns:** Cargo and weight (t) use the cargo ids of `Data/Jobs/cargo.json`; trucks are the Yak variants of `Data/Jobs/trucks.json`. "Table km" and "real km" as above. "Deadline" is the game clock (19 times the real clock, `economy.json`). Weather and time are the world-state values the sky and weather session can set (`Docs/WEATHER_SYSTEM.md`).

### Act 1

| ID | Title (hi, en) | From → To | Cargo | Table km | Real km | Deadline, weather, time | Special condition | Gate | Reward |
|---|---|---|---|---|---|---|---|---|---|
| **M01** | पहली चढ़ाई (First Climb) | Haldwani Mandi → Nainital Market | rice_sacks 6 t, Yak flatbed | 22.86 (up 1,315 m, max 14.5 %) | about 41 (6 + 35 to 36 ✔) | no deadline (tutorial); clear, 09:40 | Ustad rides; hint cards on; bus to let pass; landslide-warning board; learner's permit | start of the game | fixed Rs 1,800 + Rs 500 shagun; rep +20; flags `tutorial_done`, `met_ustad` |
| **M02** | उतराई (The Descent) | Bhowali Fruit Market → Haldwani Mandi | apples 6 t (fragile 0.55) | 19.08 (down 1,083 m, max 18.5 %) | about 30 ◐ | 18:00 (market closes); clear, warm, 15:30 | solo; brake-heat warnings; low gear before the crest | M01 | rep +10; page "Brake" |
| **M03** | आरटीओ का दिन (RTO Day) | Haldwani Mandi → Kathgodam Yard | none (empty), test | 3.66 (up 58 m) | about 6 ◐ | none; clear, 10:00 | Inspector Pant rides; faults counted (stop line, indicator, speed ≤ 40 km/h, hill start without roll-back) | M02 and deliveries ≥ 3 | **licence 2**; rep +30; Joshi's message |
| **M04** | अल्मोड़ा की सड़क (The Almora Road) | Kathgodam Goods Yard → Almora Depot | cement_bags 10 t | 53.83 (up 1,724 m, max 18.5 %) | about 87 ◐ (Haldwani – Almora 90 to 96 ✔) | 12:00; clear then haze, 06:00 | optional tea stop at Kainchi dhaba (Hira Devi); Sunny the jeep near Khairna; clue C1 | M03, rep ≥ 40 | rep +20; page "Magh rule" (C1) |
| **M05** | मेले का हफ़्ता (Mela Week) | Kathgodam Goods Yard → (Ramnagar) → Ranikhet Stores | army_stores 9 t (licence 2) | 46.52 + 66.67 = 113.19 | about 118 ◐ (Ramnagar – Ranikhet about 60 ◐) | 17:00; hot, clear, 05:30 | **window 13 to 16 June**: Kainchi road barred to heavy vehicles ✔; goods go by Ramnagar; army convoy block; Havildar Negi at the cantonment gate | M04 | rep +30; Negi introduced |
| **M06** | पहली बारिश (First Rain) | Kathgodam Goods Yard → Nainital Market | bricks 8 t | 19.20 (max 14.5 %) | 35 to 36 ✔ | 19:00; heavy rain, wet roads, fog patches, 16:00 | **first monsoon**: a small slide leaves one lane; give way to uphill traffic; landslide-warning board; Ustad on the phone | M05 and `env.rain.first` | rep +20; monsoon pages |
| **M07** | कोहरे की रात (Night in the Fog) | Kathgodam Goods Yard → Almora → Dhaunikhet (the home village) | medicine 2.5 t (licence 2) | 53.83 + branch about 6 | about 93 ◐ | 05:00 next morning; night, fog, drizzle, 21:30 | the village health centre has run out; fog down to 25 m at Kainchi – Khairna; flash instead of horn; the player is tired; stop at Hira Devi's is optional; clue C2 | M06 and deliveries ≥ 10 | rep +50; **loan 25 %**; Act 1 ends |

### Act 2

| ID | Title | From → To | Cargo | Table km | Real km | Deadline, weather, time | Special condition | Gate | Reward |
|---|---|---|---|---|---|---|---|---|---|
| **M08** | लंबी चढ़ाई (The Long Climb) | Tanakpur Yard → Pithoragarh Depot | rice_sacks 12 t | 87.92 (up 3,136 m, max 30.7 %) | about 150 ◐ | 18:00; monsoon rain, fog, 06:00 | army convoy block and a one-way gate (about 30 minutes each way ✔ `HILL_TRAFFIC_BEHAVIOUR.md`); Sunny the jeep leans on the horn | M07, deliveries ≥ 15, rep ≥ 200, licence 2 (`kumaon_hills`) | rep +40 |
| **M09** | श्राद्ध से पहले (Home Before the Shraddh) | Bageshwar Depot → Almora Depot | gravel 10 t, Yak tipper | 41.99 direct (up 804 m, down 1,457 m); **detour 61.55 via Kausani** | about 72 ◐ | 18:00 (the ceremony at dusk); rain, fog, 12:00 | **window about 20 September to 10 October** (Pitru Paksha ◐); **landslide closure** between Bageshwar and Almora for 4 to 6 game hours, detour via Kausani (+19.6 km); Bhuwan da's bus stuck too; clue C3 | M08 | rep +40; Aama's account (C3); **loan 50 % unless the bad month intervenes** |
| **M10** | चालान (The Weighbridge) | Almora Depot → Ranikhet Stores | rice_sacks, slip says 14 t, actual 16.2 t | 34.54 (max 8.5 %) | about 50 ◐ | 14:00; clear, warm | **window 10 to 15 October**: the weighbridge at the Ranikhet entrance; fine Rs 800 per tonne over the limit of 14.5 t (`economy.json`) = Rs 1,360; heavier truck brakes worse; Joshi-ji apologises | M09 | rep −5 if fined; **the bad month begins** (arc flag `bad_month`) |
| **M11** | पंचर (Flat Tyre) | Almora Depot → Kausani Depot | vegetables 8 t | 37.41 (up 737 m) | about 52 ◐ | 20:00; dusk, rain, 17:30 | a nail on a diversion gravel stretch; the spare is flat; Dinesh coaches by phone; tow costs Rs 1,500 + Rs 40 per km | M10 | rep +0 |
| **M12** | गरम इंजन (Hot Engine) | Haldwani Mandi → Almora Depot | cement_bags 12 t | 57.49 (up 1,782 m, max 18.5 %) | 90 to 96 ✔ | 16:00; warm afternoon, Diwali traffic, 12:00 | the engine lugs in too high a gear, overheats near Kainchi; steam; cool, or tow; **Dinesh pays the tow bill, Rs 4,000, and Hima writes it in the family account** (the loan bar goes back); clue C4 | M11 | rep +0; **loan +16 %**; the bad month ends |
| **M13** | जौलजीबी का रास्ता (The Jauljibi Road) | Pithoragarh Depot → Dharchula Depot | rice_sacks 12 t | 57.71 (up 948 m, down 1,514 m, max 10.7 %) | 83 to 92 ✔ | 15:00; clear, cold, 07:00 | **window 14 to 21 November** (Jauljibi fair ✔); single-lane Kali gorge; a roadworks gate; fair traffic at the Kali – Gori confluence; Bir Bahadur at the Dharchula bridge; Nepal across the river ✔ | M12, rep ≥ 350, licence 2 (`kumaon_far`) | rep +40; Nepal known |
| **M14** | मुनस्यारी की सर्दी (Munsiyari Winter) | Pithoragarh Depot → Munsiyari Depot | rice_sacks 12 t | 82.52 (up 2,539 m, max 30.9 %) | 125 to 135 ✔ | 17:00 before the snow; cold, ice in the shade, first snow above 2,000 m, 06:30 | stop at Thal (Jagdish Chacha: tyres, chains, fuel ✔ last service stop); Hemwati Didi; clue C5; snow chains | M13, rep ≥ 400 | rep +50; **loan 75 %**; a dan for the cab |
| **M15** | मुक्तेश्वर में बर्फ़ (Snow at Mukteshwar) | Kathgodam Goods Yard → Mukteshwar Depot | cement_bags 8 t | 35.35 (up 1,804 m, max 18.5 %) | about 63 ◐ | 15:00; snow, fog, 08:00 | **window 5 to 25 January**; snow line 2,000 m; chains; Ustad rides again and tells C6; the player must stop in snow once | M14 | **licence 3**; rep +60 |
| **M16** | दो-पीपल मोड़ (The Peepal Bend) | Kathgodam Goods Yard → Almora Depot | rice_sacks and blankets, 14.5 t or 17 t | 53.83 | about 87 ◐ | 06:00 next day or tonight; fog, black ice, 20:00 | **window 11 to 12 February**; the double-rate offer; the choice (section 2.4); Ustad rides silent; Hira Devi's page (C7); Joshi-ji's call | M15 and loan ≥ 75 % | rep +50; flag `refused_double_rate` or not; **loan 100 %** within a few jobs |

### Act 3

| ID | Title | From → To | Cargo | Table km | Real km | Deadline, weather, time | Special condition | Gate | Reward |
|---|---|---|---|---|---|---|---|---|---|
| **M17** | अपना ट्रक (Own Truck) | Haldwani depot (no drive) | none | – | – | – | Madam Lohani's lease-to-own offer on a Yak 6x4; truck-art painting by Rafiq (decal sheets); Dinesh fits it | loan 100 % and cash ≥ down payment (proposal: Rs 130,000 = 20 % of Rs 650,000 `trucks.json`) | own truck, `driver_share.own` = 1.0 |
| **M17B** | बाबा का आख़िरी माल (Baba's Last Load) | Kathgodam Goods Yard → Almora Depot (by Kainchi) | rice_sacks 14.5 t (legal) in the player's own truck | 53.83 (as M16) | about 87 ◐ | 11:00; cold dawn, valley fog, late frost on shaded bends, 05:30 | **the same road and the same bend as the last night, done right.** Do-Peepal Mod is the hardest bend of the run (a cut hairpin with a real drop). Slow pass (25 km/h or less): the **apparition** and the four lines; fast pass: "Slowly, son". The truck is never controlled | M17 (own truck) | rep +80; flag `saw_father` or `father_fast_pass`; **epilogue "Ghar"** |
| **M18** | सेब का मौसम (Apple Season, Himachal) | Reckong Peo → Shimla | apples 10 t | **region not built** | about 240 ◐ | 18:00; clear, 06:00 | **window 20 August to 15 October** ✔ season; NH5 Nigulsari slide zone ✔; night ban 20:00 to 05:00 at Nigulsari ✔ (`TOUGH_ROADS.md`); apple-truck queues ✔; Sundar Thakur | `himachal`: rep ≥ 500, licence 3 | rep +60 |
| **M19** | महाकाली का पुल (Mahakali Bridge, Nepal) | Tanakpur Yard → Banbasa → Mahendranagar → Dadeldhura | steel 12 t | **region not built** | about 140 ◐ | 20:00; autumn, clear, 06:00 | **window late September to November** (Dashain and Tihar ✔); border paper; narrow Mahakali highway (`TOUGH_ROADS.md` NP5b); Bir Bahadur as guide | `nepal_west`: rep ≥ 600, licence 2, deliveries ≥ 25 | rep +60 |
| **M20** | आख़िरी लंबी सड़क (The Final Long Road, Ladakh) | Manali → Leh | packaged_food 12 t | **region not built** | 427 ✔ (via Baralacha La; Gata Loops; Tanglang La 5,328 m ✔ `TOUGH_ROADS.md`) | 3 game days; summer, cold, thin air, 05:00 | **window mid-May to November** ✔; fuel gap about 345 to 365 km ✔; power falls with altitude; at Sarchu a storm shuts the pass: wait or push (the last choice, flag `pushed_through_storm`); Stanzin | `ladakh`: rep ≥ 800, licence 3, money ≥ Rs 500,000 | rep +100; the epilogue |

Missions M18 to M20 are **design-only** until the levels of Himachal, Nepal (west) and Ladakh exist (they are "Coming later" on the world map). Their parameters are estimates from the real roads and are marked ◐.

### 3.1 Beats of each mission (short; the lines are in `SCRIPT_DIALOGUE.md`)

Every beat is `trigger → what happens`. A beat is optional unless marked **(must)**; the player can skip any line.

**M01 First Climb** (script in `SCRIPT_OPENING.md`):
- `veh.engine.off` at start → card "ENGINE OFF: press E" and Ustad's first line **(must)**;
- `veh.parkbrake.on` → card "HANDBRAKE ON: press Space"; `veh.parkbrake.off` → "Gear" ;
- first gear, first movement, `road.hairpin.ahead` (first) → "pehle gear, phir mod"; `veh.horn.blast` before a blind bend → praise;
- downhill? not on this trip; engine brake is taught on the **return** (M02); on the way up: `veh.rpm.lugging` → "नीचे का गियर";
- `traffic.bus.yield.request` → "let the bus pass"; the bus is Bhuwan da's;
- `road.sign.landslide_zone.passed` → Ustad: "बारिश में यहाँ पत्थर गिरते हैं";
- the story at Teen-Dhara Mod (`road.feature.entered` named bend): one short story about Dev;
- `place.entered` nainital_market: Ustad steps out; `job.delivered`: receipt; Aama's first message; world map opens; `story.mission.completed` M01.

**M02 The Descent:** `place.entered` bhowali_market; at the crest `road.hairpin.ahead` with a speed over 25 km/h and no engine brake → card "engine brake: X"; `veh.brake.temp.warn` → "ब्रेक गरम हैं"; `veh.brake.temp.fade` → "ब्रेक ढीले पड़ रहे हैं: रुको" ; Bhuwan da's bus passes: whistle; delivery with fragile damage report; first page of the logbook "Brake".

**M03 RTO Day:** `job.started` M03 → Inspector Pant's rules; faults raise `story.test.fault`; hill start on the Kathgodam ramp tests `veh.hillhold.active`; pass: `story.mission.completed`, licence 2; Joshi's message "अब आप ड्राइवर हैं".

**M04 The Almora Road:** `place.entered` kainchi dhaba (stop) → Hira Devi's tea and the page C1; `traffic.weird_driver.pushed` near Khairna → Sunny; arrival at `almora_depot`: Aama's call: "यहाँ से दो घंटे का रास्ता है, घर आ जा".

**M05 Mela Week:** `calendar.window.start` 13 June → radio: heavy vehicles barred; `road.closure.ahead` (a barrier on the Kainchi road) → notice; detour by Ramnagar; `traffic.convoy.active` → Negi; at the cantonment gate `place.entered` ranikhet_stores → Negi's salute; return empty.

**M06 First Rain:** `env.rain.first` heavy → Ustad's call "ब्रेक देर से"; `road.sign.landslide_zone.passed`; a small slide (`road.closure.entered` partial): one lane, uphill first (`traffic.bus.yield.request`); wipers / wet road card; Dinesh's message after delivery.

**M07 Night in the Fog:** `env.time.at` 21:30 start; `env.fog.forms`; `veh.headlights.on` card; flash language (`veh.flash`); `veh.fatigue.high` (design) → Hira Devi's dhaba offer to rest; the page C2; arrival `place.entered` village at dawn: Aama's tea message; Joshi's "पहली तिमाही" (first quarter: loan 25 %).

**M08 The Long Climb:** `traffic.convoy.active` → Negi; `road.gate.hold` → wait 30 minutes (radio fills); Sunny; arrival at Pithoragarh: Joshi: "आप अब हिल ड्राइवर हैं".

**M09 Home Before the Shraddh:** `road.closure.ahead` (bridge approach) → radio Neelam: "बागेश्वर-अल्मोड़ा रोड बंद; कौसानी होकर जाइए"; detour; deadline pressure soft; arrival: Aama's message and C3.

**M10 The Weighbridge:** loading screen shows weight 16.2 t vs limit 14.5 t `veh.overload`; `road.weighbridge.entered` → fine; Joshi: "ग़लती मेरी थी" and "ऐसा एक बार पहले भी हुआ था".

**M11 Flat Tyre:** `veh.tyre.puncture` (design) → Dinesh on the phone: step-by-step; change wheel or tow.

**M12 Hot Engine:** `veh.rpm.lugging` for more than 20 s on a grade → `veh.engine.overheat` (design) → steam, Dinesh; confession C4; `stat.money.reached` below zero → Dinesh's loan; `loan.balance.changed`.

**M13 The Jauljibi Road:** the fair: stalls and crowd (visual, `place.entered` jauljibi); Bir Bahadur at the bridge; first sight of Nepal; radio: Nepali folk tune.

**M14 Munsiyari Winter:** `place.entered` thal → Jagdish Chacha; `env.snow.first`; `veh.wheel.spin` card for chains; `place.entered` munsiyari → Hemwati; C5; the dan.

**M15 Snow at Mukteshwar:** Ustad aboard; `veh.speed.below` 5 in snow → he speaks (C6); chain-up bay; `job.delivered`: licence 3.

**M16 The Peepal Bend:** `calendar.window.start` 11 February, 20:00 → Joshi's call; choice UI `story.choice.made`; `place.entered` kainchi dhaba → Hira Devi's page (C7) read at once, in Baba's voice (text, no audio); `road.feature.entered` Do-Peepal Mod → the cab goes quiet (ambient only, no line); arrival `almora_depot` or return to Haldwani: Joshi's words.

**M17 Own Truck:** `loan.paid.100` → Aama's message; Madam Lohani's call; garage UI; `truck.purchased`.

**M17B Baba's Last Load:** `job.accepted` → Joshi-ji's message (the cooperative's last stock), Aama's lamp; `place.entered` kainchi dhaba → Hira Devi, tea at first light; `road.hairpin.ahead` 200 m → the card "Do-Peepal Mod ahead"; `road.feature.entered` do_peepal_mod, speed 25 km/h or less → Dev's horn, the fog thins, the four lines, Hima's optional answer, flag `saw_father`; above 25 km/h → "Slowly, son", flag `father_fast_pass`; `job.delivered` → the store people's line and Aama's dream; flag `epilogue_home` is set and the epilogue plays.

**M18 Apple Season, M19 Nepal, M20 Final Long Road:** design-only; the beats are in `Data/Story/missions.json` as short stubs.

## 4. Order and unlock rules

### 4.1 The gates (rule: a story mission appears on the job board only when **all** of its gates hold; the free jobs are never gated by the story)

| Gate type | Source | Used for |
|---|---|---|
| **Story flag** `story.flag.set` | the mission table above | order of the missions (M01 → M02 → …) |
| **Deliveries** `stat.deliveries.reached` | `progress_rules.json` stat | M03 (3), M07 (10), M08 (15), Nepal (25) |
| **Reputation** `stat.reputation.reached` | `progress_rules.json` stat, economy rep per job | `kumaon_hills` 200 (M08), `kumaon_far` 350 (M13), M14 400, `himachal` 500, `nepal_west` 600, `ladakh` 800 |
| **Licence** `stat.licence.reached` | progress rules | 1 → 2 (M03) → 3 (M15) |
| **Money** | economy | Ladakh Rs 500,000; own-truck down payment |
| **Loan** `loan.paid.N` | the loan bar | M16 needs 75 % |
| **Calendar window** `calendar.window.start` | the world-state clock | M05, M09, M10, M13, M14, M15, M16, M18, M19, M20 |

**Calendar windows are soft.** If the player passes the window without doing the mission, the **fallback** runs: the mission is offered on the next free day with the same cargo and a line that says "the road is the same today". Only M16 shifts its date line ("आज बाबा की बरसी नहीं, पर रात वही है": "it is not Baba's anniversary today, but the night is the same"). M05's Havildar introduction moves to M08 if missed.

### 4.2 The ladders
- **Licence:** 1 (learner) → 2 at M03 (story override of `economy.json` `licence.level2_reputation` 150) → 3 after M15 (hill and hazardous endorsement; economy value 400).
- **Reputation targets** (economy: about 1 point per 10 km, +1 on time, +2 early, −5 late, −10 failed): end of Act 1 about 150 to 200; M08 gate 200; M13 gate 350; M14 gate 400; **a story reward is bonus reputation** so the story never waits for the free loop: +20, +10, +30, +20, +30, +20, +50, +40, +40, −5, 0, 0, +40, +50, +60, +50, 0, +60, +60, +100 (sum about 800 with the free jobs adding the rest). The economy session tunes the per-job rate; the story needs only the order.
- **Loan:** 25 % at M07; 50 % at M09 (if the bad month has not happened); 75 % at M14; 100 % after M16. The bad month adds Rs 4,000 (+16 %): the milestones simply move later.
- **Own truck:** M17 gate needs loan 100 % and the down payment. The producer sets the scale (open question 9).

### 4.3 Flags (all of them)
`tutorial_done`, `met_ustad`, `licence2`, `met_hira`, `met_negi`, `first_rain_seen`, `act1_done`, `bad_month`, `dinesh_lent`, `shraddh_home`, `shraddh_late`, `hemwati_dan`, `licence3`, `refused_double_rate`, `got_last_page`, `loan_cleared`, `own_truck`, `pushed_through_storm`, `epilogue_home`, `epilogue_road`, `saw_father`, `father_fast_pass`.

## 5. Set pieces (what makes each a memory) and what systems they need

| Set piece | Mission | What the player does | Systems it needs (status) |
|---|---|---|---|
| First climb with a teacher | M01 | learns to start, shift, take hairpins, give way to a bus | hint cards (HUD session), `traffic.bus.yield.request` (traffic core has the meeting rule; the player-facing event is new) |
| Descent and hot brakes | M02 | engine brake, snub braking | brake heat model (exists in the vehicle core) |
| The mela detour | M05 | takes the Ramnagar road because heavy vehicles are barred ✔ | closure event with a way round (traffic core `SetRoadClosed`, exists) |
| First monsoon | M06 | drives wet road, passes a slide with one lane | weather `env.rain.*` (exists), a partial-closure event (new) |
| Night fog run | M07 | headlights, flash language, tiredness | `env.fog.*` (exists), fatigue (open in `GAME_SCOPE.md`) |
| Landslide closure and detour | M09 | the radio says closed; the driver chooses the way round | `road.closure.*` (exists in traffic; player notice new) |
| The bad month | M10 to M12 | weight check, puncture, overheat; borrows money | weighbridge, puncture, engine overheat (all "open" in `GAME_SCOPE.md`; each has a scripted fallback) |
| Winter snow pass | M14, M15 | chains, black ice, thin cold | snow chains and snow handling (open); `env.snow.*` (exists) |
| The anniversary night | M16 | the choice, the last page | calendar window, a choice UI, text overlay |
| Baba's last load and the apparition | M17B | drives the same bend the right way and sees his father | a bend with a real drop and a shrine nook (road session); the apparition scene (a figure, a horn, one voice or text); `road.feature.entered` (new) |
| The final long road | M20 | 427 km, thin air, fuel gap, storm | Ladakh level (not built), thin-air power loss (exists in the vehicle core) |

Each set piece must **work without its new system**: if fatigue, puncture or overheat are not built, the mission plays the same with the scripted line and no mechanic (the "story fallback" column of `missions.json`).

## 6. Endings and the bus hook

There is no "win" screen. The game goes on after the story; the epilogues are short sequences of messages that play once, anywhere, when their condition is met.

- **Epilogue "Ghar" (home):** after M17B (Baba's Last Load, the apparition). Aama: "ऋण उतर गया। अब तू अपनी गाड़ी का मालिक है। घर आकर पूजा करवा ले।" Pooja passes her exam. Joshi-ji's last word. Variant lines if `refused_double_rate`.
- **Epilogue "Lambi Sadak" (the road):** after M20. From Leh the last messages: Aama, Dinesh, Ustad (at last he sends one line), Neelam Didi's dedication, Madam Lohani's offer of two buses. Variant lines if `pushed_through_storm` (more careful words from Aama) or not.
- **Bus-career hook:** the last card of the epilogue shows a village bus stand and a sign "बस की सवारी: जल्द आ रही है" ("The bus: coming soon") with Bhuwan da ringing the bell and Pooja asking "बस कब चलाओगे?" ("when will you drive a bus?"). In the data: the flag `epilogue_road` (`story.flag.set`) unlocks the career-choice card "Bus career: coming later" in the UI (the card exists in `GAME_DESIGN.md`). The fictional operator name is "Pahadi Roadways".

## 7. Does it hold together? Checks made

### 7.1 Order table (dates, flags, loan)

| # | Mission | In-game date (window) | Licence | Loan after | Flags set | Who is on stage |
|---|---|---|---|---|---|---|
| 1 | M01 | late May | 1 (learner) | 93 % owed | tutorial_done, met_ustad | Ustad, Bhuwan |
| 2 | M02 | late May | 1 | 93 % | – | Dinesh (message) |
| 3 | M03 | early June | → 2 | 93 % | licence2 | Inspector Pant, Joshi |
| 4 | M04 | early June | 2 | 88 % | met_hira | Hira, Sunny |
| 5 | M05 | 13 to 16 June | 2 | 82 % | met_negi | Negi |
| 6 | M06 | late June | 2 | 80 % | first_rain_seen | Ustad (phone), Dinesh |
| 7 | M07 | early July | 2 | **75 %** | act1_done | Aama, Hira, Joshi |
| 8 | M08 | August | 2 | 70 % | – | Negi, Sunny |
| 9 | M09 | late Sept to 10 Oct | 2 | 65 % | shraddh_home or shraddh_late | Aama, Bhuwan, Neelam |
| 10 | M10 | 10 to 15 October | 2 | 66 % | bad_month | Joshi, Negi |
| 11 | M11 | October | 2 | 66 % | – | Dinesh |
| 12 | M12 | late Oct to early Nov | 2 | **82 %** (back by Rs 4,000) | dinesh_lent | Dinesh |
| 13 | M13 | 14 to 21 November | 2 | 78 % | – | Bir Bahadur |
| 14 | M14 | December | 2 | **75 %** | hemwati_dan | Jagdish, Hemwati |
| 15 | M15 | 5 to 25 January | → 3 | 50 % | licence3 | Ustad |
| 16 | M16 | 11 to 12 February | 3 | 20 % → 0 % within a few jobs | got_last_page, refused_double_rate? | Hira, Joshi, Ustad |
| 17 | M17 | March | 3 | 0 % | loan_cleared, own_truck | Madam Lohani, Rafiq, Dinesh |
| 17B | M17B | March, a cold dawn | 3 | 0 % | saw_father or father_fast_pass, epilogue_home | Joshi-ji, Hira, Aama, Dev (once) |
| 18 | M18 | Aug to Oct, year two | 3 | – | – | Sundar Thakur |
| 19 | M19 | Sept to Nov, year two | 3 | – | – | Bir Bahadur |
| 20 | M20 | May to Nov, year two or three | 3 | – | pushed_through_storm? | Stanzin |

The loan milestones in rows 9 to 14 are indicative: the player's own "send home" share moves them. The story only reads the flags.

Each act holds: **Act 1** ends on the home village (M07), the first quarter repaid; **Act 2** ends on the anniversary (M16) and the last page; **Act 3** begins with the loan cleared (M17) and ends on the longest road (M20).

### 7.2 Distance plausibility (real km vs table km vs straight line)

Straight line = great-circle distance between the place coordinates of `Data/Jobs/places.json` (a lower bound; the road is longer). Table km = `routes.json`. Real = ✔ or ◐ as marked.

| Route | Straight (km) | Table (km) | Real (km) | Table / real | Table / straight |
|---|---|---|---|---|---|
| Haldwani Mandi → Nainital Market | 20.1 | 22.86 | about 41 ◐ ✔ parts | 0.56 | 1.14 |
| Bhowali → Haldwani Mandi | 18.8 | 19.08 | about 30 ◐ | 0.64 | 1.01 |
| Haldwani Mandi → Kathgodam | 6.1 | 3.66 | about 6 ◐ | 0.61 | 0.60 (the two yards' road points are close) |
| Kathgodam → Almora | 38.5 | 53.83 | about 87 ◐ | 0.62 | 1.40 |
| Kathgodam → Ramnagar → Ranikhet | 42.9 + 40.5 | 46.52 + 66.67 | about 58 + 60 ◐ | 0.96 | 1.08 and 1.64 |
| Kathgodam → Nainital | 16.5 | 19.20 | 35 to 36 ✔ | 0.54 | 1.17 |
| Tanakpur → Pithoragarh | 57.5 | 87.92 | about 150 ◐ | 0.59 | 1.53 |
| Bageshwar → Almora | 28.9 | 41.99 | about 72 ◐ | 0.58 | 1.45 |
| Almora → Ranikhet | 22.5 | 34.54 | about 50 ◐ | 0.69 | 1.53 |
| Almora → Kausani | 28.0 | 37.41 | about 52 ◐ | 0.72 | 1.33 |
| Haldwani → Almora | 44.4 | 57.49 | 90 to 96 ✔ | 0.62 | 1.29 |
| Pithoragarh → Dharchula | 41.8 | 57.71 | 83 to 92 ✔ | 0.66 | 1.38 |
| Pithoragarh → Munsiyari | 53.8 | 82.52 | 125 to 135 ✔ | 0.63 | 1.53 |
| Kathgodam → Mukteshwar | 25.0 | 35.35 | about 63 ◐ | 0.56 | 1.42 |

**Reading:** every table km is **above the straight-line distance** (except the Haldwani – Kathgodam stub, a snapping effect) and **below the real road** by a median factor of about 0.62: our generated hill roads are about 0.55 to 0.72 of the real length, which is the "roads are straighter than real" finding of `TOUGH_ROADS.md` (finding 8) seen in kilometres. Two consequences, for the producer and the economy session (`STORY_OPEN_QUESTIONS.md` question 7): (a) jobs that "pay real km" pay about 40 % less on hill routes if the table km are used; (b) real km are the story's honest numbers. The one place where the table is above the real value is Ramnagar → Ranikhet (66.67 against about 60 ◐): the path the graph finds is not the direct road.

Horizontal scale check (1:19): Haldwani to Kathgodam is 311 game metres apart by the place coordinates (dx 80, dy 301) = 5.9 real km, the real value is about 6 km ✔. Haldwani to Nainital is 1,079 game metres = 20.5 real km straight, the real road is about 41 km: a winding factor of 2.0, normal for a ghat road.

### 7.3 Stress cases
- **The player skips every story line:** the missions still run as jobs; the flags still set at the delivery; the loan bar moves; the endings play.
- **The player goes out of order or ignores story missions for hours:** the missions wait on the job board; calendar windows fall back (section 4.1); nothing expires except the three hard-dated lines (M16's line, M05's detour notice, M09's ceremony), each with a fallback line.
- **The player never uses the free job loop:** he can still reach M16 with the story missions alone, but the loan bar will lag; a message from Aama ("अभी हाथ तंग है, बेटा") explains. The gates by reputation and deliveries make this impractical, which is the intent: the story sits on the loop.
- **The player starts at Almora or Nainital instead of Haldwani:** M01 is always played from the opening (the intro puts him at the Haldwani depot); after M01 free play begins at the chosen pin.
- **The player chooses "Free drive":** the story is off; the opening is skipped; the logbook still collects pages by route and weather, but the mystery pages stay locked (they need the story flags).
- **The player fails or abandons a job:** the delivery flags do not set; the mission is offered again; no mission can be lost forever.
- **The player never reaches M18 to M20:** the epilogue "Ghar" plays after M17B (the apparition), which needs only the own truck.

## 8. What changes if the producer chooses a smaller story (budget order)
1. Keep M01, M02, M04, M07, M12, M16 and the logbook (the spine: learn, home, trouble, truth).
2. Keep the radio and phone pools (no voice needed).
3. Cut M18 to M20 (the epilogue "Ghar" is the ending).
4. Cut the bad month to one mission (M12 only; the other two incidents become radio and phone lines).

## 9. Sources
Real distances and festivals: the web pages listed in `STORY_BIBLE.md` section 10 (✔). Project data: `Data/Jobs/routes.json`, `places.json`, `cargo.json`, `trucks.json`, `economy.json`, `Data/World/progress_rules.json`, `Docs/WORLD_MAP.md`, `Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md`, `Docs/Research/TOUGH_ROADS.md`. Distance table computed with a short PowerShell script (great-circle formula, no Python) on 2026-10-26.
