# SCRIPT_OPENING: the first ten minutes, shot by shot

Part 3 of the writing package in `Docs/Story/`. Builds on `Docs/STORY_AND_OPENING.md` section 2 (approved). **The line tables of this file are expanded from `Data/Story/dialogue_opening.json` (the master) by `claude_temp/story/gen_opening_md.ps1`; the shot descriptions are hand-written in `claude_temp/story/SCRIPT_OPENING.tpl.md`.** Every `trigger` name is in `TRIGGERS.md`.

**Status: DRAFT 1.** Hindi never read by a native speaker; the music and sound notes are a brief for the audio session, not finished sound. The first trip is mission M01 (`STORY_STRUCTURE.md`).

## 0. At a glance

| Time | Shot | What | Length | Where (map) |
|---|---|---|---|---|
| 0:00 | S01 | black, sound only; title card | 15 s | pre-dawn, nowhere |
| 0:15 | S02 | dawn over the terraces | 20 s | the home village near Almora (Dhaunikhet, `story_meta.json`) |
| 0:35 | S03 | the veranda: Aama, the phone message, the logbook | 25 s | the village house |
| 1:00 | S04 | leaving: bread, the book, a last word | 15 s | the village step and path |
| 1:15 | S05 | the bus-window montage (nine legs of 10 s) | 90 s | Almora, Khairna, Kainchi, Bhowali, Nainital, Bhimtal, Kathgodam, Haldwani |
| 2:45 | S06 | the Haldwani depot: the only walk of the game | 120 s | Haldwani Mandi yard |
| 4:45 | S07 | in the cab with Ustad: start, brake, first gear | 75 s | the depot gate |
| 6:00 | S08 | the first drive, Haldwani to Nainital (M01) | about 165 s | NH109, 22.86 table km (about 41 real km) |
| 8:45 | S09 | delivery, pay, the loan bar | 45 s | Nainital Market |
| 9:30 | S10 | the world map opens; free play begins | 30 s | Uttarakhand map, three pins |

The game clock: S02 to S04 at 05:10 to 05:40 (sunrise preset `ValleyFogDawn` to `GoldenHour`); the bus leaves at 05:45 and reaches Haldwani about 09:10; the depot at 09:20; the first drive starts at 09:40 (`ClearNoon`, a little haze on the plains, 33 degrees at Haldwani, cool at Nainital).

## 1. How the skip works (the producer's rule: every line is skippable)

| Player does | What happens | What is kept |
|---|---|---|
| **Tap the skip key** (`Enter`; gamepad `Y`) during a line | the line ends at once; the picture goes on | the line is stored in the logbook "messages" page; a skipped **teaching** line returns once as a hint card |
| **Tap during a shot with no line** | the shot is cut short (it jumps to its last frame, then S+1) | nothing is lost: the logbook pages of the montage are filled by travel, not by watching |
| **Hold the skip key for 1 s** in S01 to S05 | "Skip the intro?" (a one-line card, `ui.skip.pressed` scope=intro); on confirm the game goes to S06 (the depot) | pages 1 to 8 are written; flag `tutorial_skipped` is **not** set (the cab tutorial still plays) |
| **Hold in S06** (depot) | the walk is cut: the player is put in the cab; Joshi's lines arrive as messages | the keys, the rules wall and Rs 500 are all kept |
| **Hold in S07 to S08** | "Turn Ustad's voice off? (driving school: off)" (`OP.090`); Ustad stays in the seat in silence; hint cards stay | flag `tutorial_skipped`; the player may re-enable in settings |
| **Main menu: "New career"** | plays S01 to S10 | the story intro; the `Skip intro` button is on the first screen |
| **Main menu: "Free drive"** | no intro, no story, no loan; the start town is chosen on the map (`Docs/WORLD_MAP.md`) | the logbook still fills pages by route and weather; the mystery pages stay blank (they need the story flags) |
| **A returning player** (a save exists) | S01 is a 3 s title, then the menu; the intro is never forced a second time | - |

A line that **cannot** be skipped by the first key press is marked `skip: must` in the data and shown in the tables below; only OP.077 (Ustad's farewell) is such a line in this file, and the second key press skips it as well.

## 2. S01: black and sound (0:00 to 0:15)

- **Picture:** black. At 0:12 the title card fades in: the game's name in truck-art lettering (hand-painted look, a fine red and yellow border); under it, smaller, the tagline of the main menu. The studio name sits in the bottom corner for 2 s.
- **Sound (one layer at a time, each 3 s apart):** a cowbell far off; wind through chir pine; a pressure cooker beginning to whistle in a house; a rooster; a bus horn on the far ridge (two short blasts: Bhuwan da's bus, the first appearance of his signal); then the whistle stops.
- **Music:** none for 10 s, then a single note of a bamboo flute under the title. Original composition only; no existing song.
- **Skip:** tap = jump to S02.
- **Lines:** **title** (`OP.001`): हिमालयन ट्रक सिम / *Himalayan Truck Sim* **title** (`OP.002`): असली सड़कें। असली पहाड़। आपका माल। / *Real roads. Real hills. Your load.*
- **Build:** the title card and the sound bed: audio session; the font: UI session (a truck-art style is in the decal sheet order of `ASSET_ORDERS_2026-10-26.txt`).

## 3. S02 to S04: the village at dawn (0:15 to 1:15)

### S02 (0:15 to 0:35), the terraces
- **Camera:** a slow crane drift (cinematic view 7) from the sky down over terraced fields, 4 m above the crops, towards a house with a tin roof and a wall of stacked stone. 24 mm equivalent, shallow handheld sway.
- **World state:** `ValleyFogDawn`: a valley fog pooling in the river below, the first sun on the far peaks (the snow range is visible in the distance in May ◐). Terraces green with wheat stubble and young mandua. A woman with a basket on the path (far).
- **Sound:** bird chorus, a river below, a cowbell. Nothing else.
- **Skip:** tap = S03.

### S03 (0:35 to 1:00), the veranda
- **Camera:** eye level, on the step. Aama on the veranda with a steel glass of tea; Hima on the step, the logbook on his knee (the cover shows only a worn blue notebook, a tea ring, his father's name in pencil). A phone buzzes on the step; its message fills the screen for 3 s.
- **Lines:** **aama** (`OP.010`): चाय पी ले, ठंडी हो जाएगी। / *Drink your tea, it'll go cold.* **dinesh** (`OP.011`): भाई, हल्द्वानी डिपो में ड्राइवर चाहिए। आज ही आ जा। सुबह वाली बस पकड़ ले। — दिनेश / *Brother, the Haldwani depot needs drivers. Come today. Catch the morning bus. — Dinesh* **aama** (`OP.012`): जा। मन है तो जा। / *Go. If your heart says so, go.*
- **Business:** Hima reads the message once. He looks at the book. He closes it. No line from Hima.
- **Sound:** the tea glass on stone; the phone; far dogs.
- **Music:** the flute enters on the phone message, very quiet.
- **Skip:** tap = the line; hold = S05.

### S04 (1:00 to 1:15), leaving
- **Camera:** two shots: Aama's hands wrapping rotis in cloth (close); Hima on the stone path, the village behind him, the bus stop on the road far below (wide).
- **Lines:** **aama** (`OP.013`): बाबा की किताब साथ ले जा। / *Take Baba's book with you.* **aama** (`OP.014`): रोटी रख दी है। खा लेना। / *I've packed rotis. Eat them.* **hima** (`OP.015`): जी, आमा। / *Yes, Aama.* **aama** (`OP.016`): पहुँचकर फ़ोन करना। / *Call when you reach.* **pooja** (`OP.017`): भैया, जल्दी आना! / *Bhaiya, come back soon!*
- **Customs:** a pinch of curd and sugar for luck before a journey ◐⚑ (a common North Indian custom; to be confirmed for Kumaon by a native review). If the producer prefers, cut it.
- **Sound:** the pressure cooker again; a door; steps on stone; the bus horn near now.
- **Skip:** tap = S05.

## 4. S05: the bus-window montage (1:15 to 2:45)

**The idea:** the whole map in ninety seconds, seen from a local hill bus: nine legs of ten seconds each, ending at the plains. It is also the best trailer footage. The father's notes appear over each leg as **handwriting** (pages 1 to 8 of the logbook; the same texts as `LOGBOOK_PAGES.md`, with a pen stroke animation of 2 s), never as a voice.

**Camera rig (the hill-bus window rig, built by the camera and sky sessions):** a seated eye 1.55 m above the road, 0.4 m from the window glass, looking slightly forward. The **right-hand window seat** shows the valley and the lakes on the way down (traffic keeps left, the hill is on the left); one cut per leg switches to the **left** window for the hill side (temple, market). The bus's driver's hands on a thin wheel and a little dashboard shrine (a marigold garland, a small picture of a deity) are visible in the first and the last leg. The bus is the project's `Bus_City_A` (the Indian bus model of the 2026-10-26 vehicles pass) with the interior as a shell: only the window frame, the seat back and the metal bar are modelled.

**Creative licence, stated plainly:** a through bus from Almora to Haldwani goes by Khairna, Kainchi, Bhowali and Kathgodam; Nainital's lake and Bhimtal are side trips (`STORY_STRUCTURE.md` section 0 item 3). The montage shows them as glimpses: at Bhowali a sign reads "Nainital 11 km", the next leg shows the lake from the Mall side as a **cut**, then Bhimtal's lake from the Bhimtal road. If the producer wants it strictly true, drop S05f and S05g (and add 20 s of Kathgodam and the Gaula river) or give the bus the board "Almora – Nainital – Haldwani" (a through bus by the Nainital route exists in practice ◐ to check with a local).

| Leg | Time | Where (game x, y) | What the window shows | Father's page (caption) |
|---|---|---|---|---|
| **S05a** | 1:15 | the village road stop above Almora | the bus pulls up in a swirl of dust; Bhuwan da on the step whistles twice (go), calls the stops; the player boards, takes the window seat | **bhuwan** (`OP.020`): कैंची, भवाली, काठगोदाम, हल्द्वानी! चलो, चलो! / *Kainchi, Bhowali, Kathgodam, Haldwani! Come on, come on!* **bhuwan** (`OP.021`): दाज्यू, खिड़की वाली सीट ले लो। नज़ारा मुफ़्त है। / *Dajyu, take the window seat. The view is free.* |
| **S05b** | 1:25 | Almora (1844, 2027) | the bazaar at 06:15: shutters going up, a cow in the road, school children, the clock; the bus horn softly | **dev** (`OP.030`): अल्मोड़ा: बाज़ार में हॉर्न धीरे। बच्चे और गायें। / *Almora: soft horn in the bazaar. Children and cows.* |
| **S05c** | 1:35 | Khairna (910, 2647) | the road drops to the river Kosi and the bridge (a few seconds on the bridge deck); the climb starts on the far side; the sun is up | **dev** (`OP.031`): खैरना: पुल के बाद चढ़ाई। गियर पहले से नीचे। / *Khairna: the climb starts after the bridge. Shift down before it.* |
| **S05d** | 1:45 | Kainchi (1042, 3020) | a roadside temple gate, marigold stalls, pilgrims in line; the conductor touches his forehead; a dhaba steams (Hira Devi's, unnamed) | **dev** (`OP.032`): कैंची: मंदिर के पास धीरे। पैदल पहले। / *Kainchi: slow near the temple. Walkers first.* |
| **S05e** | 1:55 | Bhowali (1111, 3297) | the three-way crossing; fruit stalls; a signboard in Hindi and English: Nainital 11, Kathgodam, Almora | **dev** (`OP.033`): भवाली: चौराहा। तीन सड़कें मिलती हैं। हॉर्न, फिर आगे। / *Bhowali: the crossing. Three roads meet. Horn, then go.* |
| **S05f** | 2:05 | Nainital (817, 3256) | a cut to the lake from the road above, boats, the crowd on the Mall, the temple spire by the water | **dev** (`OP.034`): नैनीताल: झील के ऊपर भीड़। धीरज रखना। / *Nainital: crowds above the lake. Keep your patience.* |
| **S05g** | 2:15 | Bhimtal (1290, 3488) | the second lake, wind on the water, an island, a dam road; the bus rocks in a gust | **dev** (`OP.035`): भीमताल: झील की हवा तेज़। ख़ाली ट्रक को पकड़कर चलाना। / *Bhimtal: strong wind off the lake. Hold an empty truck steady.* |
| **S05h** | 2:25 | Ranibagh to Kathgodam (1237, 3979) | the long hairpins down; the trees change from pine to sal; the first sight of the plains; a goods train at the Kathgodam yard | **dev** (`OP.036`): काठगोदाम: यहीं से पहाड़ शुरू। ब्रेक, तेल, टायर: पहले जाँच। / *Kathgodam: the hills start here. Brakes, oil, tyres: check first.* |
| **S05i** | 2:35 | Haldwani (1157, 4280) | heat haze, the mandi, a hundred trucks in rows, the bus stops; Hima steps down; a loader calls his name by mistake | **dev** (`OP.037`): हल्द्वानी: मंडी में सुबह पहुँचो। माल पहले, चाय बाद में। / *Haldwani: reach the mandi early. Load first, tea after.* |

- **Sound:** the bus's engine (the Indian bus audio of the vehicles pass), a conductor's whistle (twice for go, once for stop), a radio in the driver's cab playing the Kumaon Awaaz jingle (`RD.001`) and a fragment of a folk tune hummed, never sung; at Kainchi a temple bell; at Nainital a crowd; at Kathgodam a train horn.
- **Music:** the flute and a soft hudka (a small hourglass drum) pulse, rising with the plains. Original.
- **Sky:** a continuous morning from `GoldenHour` to `ClearNoon` over 90 s of film time; the haze thickens towards Haldwani.
- **Skip:** tap = the next leg; hold = S06.
- **Build:** the Sequencer asset with the camera rig and sky presets: main chat with the sky and camera sessions (proposal section 5 item 2).

## 5. S06: the Haldwani depot (2:45 to 4:45)

**The only walk of the game.** A short first-person walk of about 80 metres. Controls shown once: `W A S D` and the mouse. If the walk controller is not built (proposal section 5 item 3, "the walking part can wait"), S06 is a **dolly shot** along the same path with the same lines and a "press `E` to talk" prompt that advances the scene.

| Beat | Time | Where | What |
|---|---|---|---|
| walk 1 | 2:45 | the gate of the mandi yard | rows of trucks, loaders with sacks, a tea stall radio; the player walks to the workshop |
| Dinesh | 3:05 | the workshop door | a man in grease waves; points at the glass office |
| Joshi | 3:20 | the glass office | Joshi-ji at a big register, thermos, cardigan |
| the wall | 3:55 | the wall of the office | four rules in truck-art lettering (the company rules, `STORY_BIBLE.md` section 7) |
| the truck | 4:15 | the yard | the old Yak 6x4 flatbed, green and cream, its cab door open; Dinesh pats it; Ustad leans on the bumper, chewing fennel |

- **Lines (in order):** **dinesh** (`OP.040`): भाई! इधर! जोशी जी ऑफ़िस में हैं। / *Brother! Over here! Joshi-ji is in the office.* **joshi** (`OP.042`): तो आप देव सिंह जी के बेटे हैं? / *So you are Dev Singh-ji's son?* **hima** (`OP.043`): जी। / *Yes, sir.* **joshi** (`OP.044`): आपके पिताजी का नाम सुना है। चलाइए, देखते हैं। / *I've heard your father's name. Drive; we'll see.* **joshi** (`OP.045`): लाइसेंस हल्का है, इसलिए आज एक ही चक्कर: हल्द्वानी से नैनीताल। उस्ताद साथ होंगे। / *Light licence, so one trip today: Haldwani to Nainital. Ustad rides with you.* **joshi** (`OP.046`): ये चाबी। गाड़ी सबसे पुरानी है, पर सबसे ईमानदार। / *Here's the key. The oldest truck, and the most honest.* **joshi** (`OP.047`): दीवार पर चार नियम लिखे हैं। पढ़ लीजिएगा। / *Four rules are on the wall. Read them.* **title** (`OP.051`): नियम 1: ओवरलोड नहीं। / *Rule 1: No overload.* **title** (`OP.052`): नियम 2: रात का पहाड़ी सफ़र नहीं, जब तक माल अस्पताल का न हो। / *Rule 2: No night hill run, unless the load is for a hospital.* **title** (`OP.053`): नियम 3: ब्रेक जाँचे बिना चढ़ाई नहीं। / *Rule 3: No climb without a brake check.* **title** (`OP.054`): नियम 4: पहले सवारी, फिर माल। / *Rule 4: People first, then cargo.* **dinesh** (`OP.048`): बुढ़िया का ख़याल रखना, भाई। / *Look after the old lady, brother.* **ustad** (`OP.049`): तू देव सिंह का लड़का है? / *You're Dev Singh's boy?* **ustad** (`OP.050`): बैठ गाड़ी में। / *Get in.*
- **Camera:** first person at 1.7 m; a short pause on the rules wall (the four rule cards appear as UI cards one by one, 2 s each).
- **Sound:** the yard (diesel idling, a forklift beep, loaders' calls), the glass door, a ceiling fan, the radio at the tea stall playing a Kumaon Awaaz item.
- **Loading:** the real loading of M01 happens off-screen: "rice, six tonnes", a 20-second bar at the weigh scale (the weighbridge of the depot: it will matter in M10).
- **Skip:** tap = the line; hold = into the cab (S07).
- **Build:** a small level piece (yard, office, wall), the walk controller (or the dolly), three character models (Dinesh, Joshi, Ustad) (`STORY_AND_OPENING.md` section 5 item 3).

## 6. S07: in the cab with Ustad (4:45 to 6:00)

The truck starts **with the engine off and the parking brake on**, as the game really starts (`DRIVING.md`). The HUD prompts that already exist ("ENGINE OFF - press E", "STARTING ...", "HANDBRAKE ON - press Space", `Vehicle/Core/HtsVehView.h`) carry the keys; Ustad's lines never name a key. Cards use `{key:Action}` so a remapped key is always right. Ustad sits in the passenger seat, looking ahead, one hand on the grab bar.

| Step | Trigger | Hint card (HUD) | Ustad says |
|---|---|---|---|
| 1 engine off | `veh.engine.off` | **hint** (`HC.001`): इंजन बंद - {key:Ignition} दबाएँ / *ENGINE OFF - press {key:Ignition}* | **ustad** (`OP.060`): पहले इंजन चालू कर। / *Start the engine first.* |
| 2 starting | `veh.engine.cranking` | **hint** (`HC.002`): चालू हो रहा है ... / *STARTING ...* | **ustad** (`OP.061`): रुक। इंजन को साँस लेने दे। / *Wait. Let the engine breathe.* |
| 3 handbrake on | `veh.engine.running` | **hint** (`HC.003`): हैंडब्रेक लगा है - {key:ParkingBrake} दबाएँ / *HANDBRAKE ON - press {key:ParkingBrake}* | **ustad** (`OP.062`): अब हैंडब्रेक छोड़। / *Now release the handbrake.* |
| 4 release the brake | `veh.parkbrake.off` | **hint** (`HC.004`): गैस: {key:Throttle}। गियर अपने-आप लगेंगे / *Throttle: {key:Throttle}. The gearbox shifts itself* (automatic) or **hint** (`HC.005`): गियर ऊपर: {key:ShiftUp}, नीचे: {key:ShiftDown} / *Gear up: {key:ShiftUp}, down: {key:ShiftDown}* (manual gearbox) | - |
| 5 first gear | `veh.gear.first` | - | **ustad** (`OP.063`): पहला गियर। धीरे-धीरे। / *First gear. Slowly.* |
| 6 first movement | `veh.moving.first` | - | **ustad** (`OP.064`): चल पड़ी। / *She's moving.* |
| 7 keep left | `veh.speed.above` 15 km/h | - | **ustad** (`OP.065`): बाएँ चल। यहाँ बाएँ ही चलते हैं। / *Keep left. We always keep left here.* |

- **Camera:** view 1 (the driver's eye) is forced for S07 and offered again after; the player can switch with `1` to `7` at any time (`DRIVING.md`).
- **Sound:** the starter, the idle settling, the handbrake's air release (the vehicle core has the air brakes), Ustad's breathing and a fennel crunch.
- **Skip:** the hint cards have an off switch in settings; hold the skip key to silence Ustad.

## 7. S08: the first drive, Haldwani to Nainital (6:00 to 8:45), M01

NH109 from the depot, through Kathgodam, up to Nainital: 22.86 table km (`routes.json`) or about 41 real km; about 1.2 game km; 2 to 3 minutes at a climbing speed. No timer, no deadline. All lines are optional; **the teaching beats are the cards of the table below**, each tied to a trigger the game can raise (`TRIGGERS.md`, status in the second column).

| # | Trigger (status) | Hint card | Ustad (or another) says | What it teaches |
|---|---|---|---|---|
| 8 | `veh.rpm.lugging` (derive) | **hint** (`HC.006`): इंजन भारी: नीचे का गियर ({key:ShiftDown}) / *Engine labouring: lower gear ({key:ShiftDown})* | **ustad** (`OP.066`): इंजन बोल रहा है। नीचे का गियर। / *The engine is talking. Lower gear.* | shift down on a climb |
| 9 | `road.hairpin.ahead` first (new) | **hint** (`HC.007`): आगे तीखा मोड़: धीमे चलें / *Hairpin ahead: slow down* | **ustad** (`OP.067`): आगे मोड़ है। पहले गियर, फिर मोड़। / *A bend ahead. Gear first, then the bend.* | gear before the bend |
| 10 | `road.hairpin.ahead` too fast (new) | **hint** (`HC.008`): बहुत तेज़: ब्रेक / *Too fast: brake* | **ustad** (`OP.068`): धीरे! मोड़ भागने की चीज़ नहीं। / *Slow! A bend is not something to rush.* | slow before the apex |
| 11 | `road.hairpin.ahead` blind (new) | **hint** (`HC.009`): अंधा मोड़: हॉर्न {key:Horn} / *Blind bend: horn {key:Horn}* | - | the horn |
| 12 | `veh.horn.blast` (exists) | - | **ustad** (`OP.069`): ठीक। हॉर्न पहाड़ को नहीं, सामने वाले को। / *Good. The horn is not for the mountain; it's for whoever is coming.* | the horn is for others |
| 13 | `traffic.bus.yield.request` (new) | **hint** (`HC.010`): बस आ रही है: किनारे रुकें / *Bus coming: pull over and stop* | **ustad** (`OP.070`): बस आ रही है। मोड़ पर बस पूरी सड़क लेती है। किनारे लगा। / *A bus is coming. At a bend a bus takes the whole road. Pull over.* | let the bus pass at the bend |
| 14 | `traffic.bus.passed` (new) | - | **bhuwan** (`OP.071`): थैंक्यू, दाज्यू! / *Thank you, dajyu!* then **ustad** (`OP.072`): देखा? पहाड़ में जो रुकता है, वही पहुँचता है। / *See? In the hills, the one who stops is the one who arrives.* | the bus passes; Ustad's saying |
| 15 | `road.sign.landslide_zone.passed` (new) | **hint** (`HC.011`): भूस्खलन क्षेत्र: पत्थर गिर सकते हैं / *Landslide zone: falling rocks* | **ustad** (`OP.073`): बारिश में इधर से पत्थर गिरते हैं। जल्दी नहीं, पर रुकना भी नहीं। / *In rain, stones fall here. No hurry, but don't stop either.* | landslide boards in rain |
| 16 | `road.feature.entered` teen_dhara_mod (new) | - | **ustad** (`OP.074`): यहाँ तीन धाराएँ बहती हैं। देव सिंह इसे तीन-धारा मोड़ कहता था। / *Three springs run here. Dev Singh called it Teen-Dhara Mod.* **ustad** (`OP.075`): कहता था: मोड़ को नाम दे दो, फिर वो डराता नहीं। / *He used to say: give a bend a name and it stops scaring you.* | a story about Dev, and the name of a bend |
| 17 | `place.entered` nainital_market | - | **ustad** (`OP.076`): बस। यहीं रोक। हैंडब्रेक। / *That's it. Stop here. Handbrake.* | stop here |
| 18 | `job.arrived` | **hint** (`HC.013`): हैंडब्रेक लगाएँ: {key:ParkingBrake} / *Set the handbrake: {key:ParkingBrake}* | **ustad** (`OP.077`): अब तेरी गाड़ी है। घाट पर सँभल के चलना। / *She's yours now. Take care on the ghat.* **hima** (`OP.078`): जी, उस्ताद। / *Yes, Ustad.* | the farewell |

**Hint cards that the first drive does not reach (they fire on the descent, M02, or anywhere later; they are written now because they are part of the same tutorial):**

| Trigger | Hint card | Ustad (M02) |
|---|---|---|
| `veh.grade.steep` -5 % | **hint** (`HC.M02.001`): लंबी उतराई: नीचे का गियर / *Long descent: use a low gear* | **ustad** (`M02.004`): ब्रेक पर पाँव नहीं। इंजन से रोक। / *Don't ride the brake. Hold her back with the engine.* |
| `veh.speed.above` 25 km/h downhill, exhaust brake off | **hint** (`HC.M02.002`): इंजन ब्रेक: {key:ExhaustBrake} दबाए रखें / *Engine brake: hold {key:ExhaustBrake}* | **ustad** (`M02.005`): हाँ, ऐसे। अब ब्रेक रुक-रुककर दे: दबा, छोड़। दबा, छोड़। / *Yes, like that. Now snub the brake: press, release. Press, release.* |
| `veh.brake.temp.warn` (derive, 250 C) | **hint** (`HC.M02.003`): ब्रेक गरम: इंजन ब्रेक और नीचे का गियर / *Brakes hot: engine brake and a lower gear* | **ustad** (`M02.006`): ब्रेक गरम हो रहे हैं। गियर और नीचे, पाँव उठा। / *The brakes are heating. Lower the gear, lift your foot.* |
| `veh.brake.temp.fade` (derive, 350 C or effectiveness under 0.9) | **hint** (`HC.M02.004`): ब्रेक ढीले पड़ रहे हैं: रुककर ठंडा होने दें / *Brakes fading: stop and let them cool* | **ustad** (`M02.007`): बस। यहीं रुक। किनारे लगा, दस मिनट। ब्रेक ठंडे होने दे। / *That's enough. Stop here. Pull over for ten minutes. Let the brakes cool.* |

(The first trip climbs 1,315 m and descends 14 m, so the engine brake and brake heat arrive on the first descent: M02 starts at Bhowali with Ustad beside the player once more, his last ride.)

- **The bus:** Bhuwan da's bus is a scripted meeting: it comes down at a bend where the road holds one vehicle (the hairpin rule: whoever is nearer the bend goes, tie: the downhill one waits, `HILL_TRAFFIC_BEHAVIOUR.md` rows 1 and 7); the traffic core's director decides it; the player must stop before the bend. If the player does not stop, the bus stops (the core handles it) and Ustad says "ठीक" with a sigh: no failure.
- **Weather and light:** `ClearNoon`; the sun on the hairpins; a visible slide scar and a warning board; a short fog patch above Bhowali (optional beauty shot).
- **Traffic:** light: a jeep, a tipper, the bus; no weird driver on this trip (they start at M04).
- **Music:** none while driving; the engine and the road are the music. A single flute phrase at the Teen-Dhara Mod story, 4 s.

## 8. S09 and S10: delivery, pay and the map (8:45 to 10:00)

- **Arrival:** the truck stops at the Nainital Market gate (`job.arrived`); Ustad's farewell; the driver's door opens by itself for him; he walks off along the lake road (a 4 s shot in the mirror).
- **The receipt screen (`Screen::Delivery`):**

| Line | Rs |
|---|---|
| Freight, Haldwani Mandi to Nainital Market, 6 t rice (scripted for the first trip) | +1,800 |
| Fuel (about 38 litres at the reference price) | -550 |
| The first-trip gift (shagun) from Joshi-ji | +500 |
| **To the loan** | **1,750 = 7 percent of Rs 25,000** |

The ledger moves from -25,000 to -23,250; the loan bar fills 7 percent (`STORY_STRUCTURE.md` section 2, recommended implementation). The numbers are scripted for the first trip only; later jobs use the economy formulas.
- **Lines:** **joshi** (`OP.079`): माल पहुँच गया। पहले चक्कर का शगुन: ₹500। — जोशी / *The load has arrived. The first-trip gift: Rs 500. — Joshi* **aama** (`OP.080`): पहुँच गया? कुछ खा ले। बाबा ख़ुश होते। / *Did you reach? Eat something. Baba would have been glad.* **dinesh** (`OP.081`): पहली ट्रिप हो गई? बुढ़िया ने तंग तो नहीं किया? / *First trip done? The old lady didn't give you trouble?* **hint** (`OP.082`): कर्ज़: ₹25,000 में से ₹1,750 चुकाए / *Loan: Rs 1,750 of Rs 25,000 paid*
- **The map:** **hint** (`OP.083`): नक्शा खुल गया: अपना अगला शहर चुनें / *The map is open: pick your next town*; the world map opens with the three pins (Almora, Nainital, Haldwani); the player picks where free play starts (`Docs/WORLD_MAP.md`). The first story missions wait on the job board with a gold marker (M02 first).
- **Camera:** the receipt over a still of the gate; fade to the map at 9:30.
- **Skip:** tap = the next message; hold = the map. The receipt itself is never skipped (it is the UI of the economy).
- **Flags and rewards:** `tutorial_done`, `met_ustad`, reputation +20; the job board opens (`job.board.opened`); the logbook gets its first pages.

## 9. If time is short: the budget order (from the proposal, kept)

1. Keep S01, S02, S05 (the bus montage) and S07 to S09 (the cab with Ustad and the first pay). Cut S03 and S04 to one shot with two lines (OP.010, OP.012).
2. Keep S06 as the dolly shot; the walk waits.
3. Cut S05f and S05g; keep the rest.
4. The Hindi and English subtitles are always kept; the recorded voice is a later step.

## 10. Acceptance checklist for the build (what to test)

1. Every hint card shows the key from the control table and changes when the key is remapped.
2. A tap on the skip key never skips a `must` line; a hold of 1 s always works.
3. Each of the 20 cards and lines fires **once** in a normal run and **never twice** after a load of a save made in the middle of M01 (the story state is saved with the career).
4. The first trip works with the hint cards off, with Ustad off, and with both off.
5. The bus at the bend never traps the truck (a stand-off ends in 20 s by the traffic escalation ladder).
6. The receipt equals the scripted numbers; the loan bar is at 7 percent.
7. A player who skips S01 to S06 still gets the rules wall as four cards in the logbook.
8. The opening plays correctly from each of the three start pins.

## 11. Sources

`Docs/STORY_AND_OPENING.md` (the approved timing), `Docs/DRIVING.md` and `Vehicle/Core/HtsVehView.h` (the prompts), `Vehicle/Core/HtsVehControls.h` (keys), `Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md` (the bus and the bend), `Data/Jobs/routes.json` and `economy.json` (the distance and the fuel), `Docs/Story/STORY_BIBLE.md` section 8 (the places, game coordinates from `kumaon_places.json`), the weather presets of `Docs/WEATHER_SYSTEM.md` (`ClearNoon`, `GoldenHour`, `ValleyFogDawn`). Truck-art and the "Horn OK Please" culture: Wikipedia "Truck art in South Asia". The Kainchi temple bell and pilgrims, Nainital's temple by the lake and the Bhimtal lake: `STORY_BIBLE.md` section 8 (✔ and ◐ marks there).
