# SCRIPT_DIALOGUE: every line of the story, in Hindi and English

Part 4 of the writing package in `Docs/Story/`. **Generated from `Data/Story/dialogue_*.json` and `radio_pool.json` (the masters) by `claude_temp/story/gen_dialogue_md.ps1`; edit the JSON, not this file.** Opening scenes and shot descriptions are in `SCRIPT_OPENING.md`; the father's logbook pages are in `LOGBOOK_PAGES.md`; the triggers and conditions are explained in `TRIGGERS.md`.

**Status: DRAFT 1.** All Hindi is written for a native check (never yet read by one); words marked ⚑ are Kumaoni or regional flavour that a speaker of that valley must confirm; ✔ marks a fact read on a web page; ◐ marks something to check. Fictional names only.

## How to read the tables

- **ID**: unique. `M04.002` = mission 4; `HC.` = a hint card (HUD); `OP.` = the opening; `PL.` = a pool entry; `RD.` = radio; `EP.` = epilogue.
- **Trigger** and **Conditions**: names from `TRIGGERS.md`; the trigger fires the line when all conditions hold. `any` = any job.
- **Length**: estimated spoken seconds (characters of Hindi divided by 12; a recording will differ). Limits: hint card 70 characters, subtitle 2 lines of 42 characters (messages 3 lines), radio item 20 seconds.
- **Variants**: lines that share a group are alternatives of the same moment; the game draws one by weight and does not repeat the last one. A group has 3 to 5 variants (checked).
- **Notes**: `once` plays once per career; `must show` lines stay on screen while the player skips others (the first skip key skips the line, the second the whole scene; these lines return in the logbook "messages" page); `level_b` is removed at the dark level A (STORY_STRUCTURE 2.2); `design_only` waits for a region level.
- **Skipping:** every line is skippable. A skipped teaching line comes back once as a hint card; a skipped story line is stored in the logbook "messages" page.

## The speakers

| id | Name | Role | Voice and register |
|---|---|---|---|
| `hima` | हिमांशु 'हिमा' बिष्ट / Himanshu 'Hima' Bisht | the player, 23 | silent by default; "ji", short answers |
| `aama` | आमा / Aama | mother, about 52 | warm, brisk; "tu" to her son; food and safety; "ठहरा" is hers |
| `pooja` | पूजा / Pooja | sister, 17 (optional character) | teasing, quick (optional) |
| `dinesh` | दिनेश भैया / Dinesh bhaiya | cousin, 29, mechanic at the Haldwani workshop | playful Hinglish; "bhai"; serious about parts |
| `joshi` | जोशी जी / Joshi-ji | dispatcher and depot manager, 58 | formal, "aap", "ji", numbers twice |
| `ustad` | उस्ताद करण सिंह / Ustad Karan Singh | old driver, 61 | terse, "tu", sayings |
| `dev` | देव सिंह बिष्ट / Dev Singh Bisht | the father, seen in the logbook and, once, at the Do-Peepal bend (M17B) | plain, practical (logbook only) |
| `lohani` | मैडम लोहानी / Madam Lohani | owner of Kumaon Hills Transport, 63 | formal, businesslike |
| `hira` | हीरा देवी / Hira Devi | keeper of the Kainchi Mod Chai-Dhaba, 55 | slow, humorous, "bhula" |
| `bhuwan` | भुवन दा / Bhuwan da | bus conductor, Almora-Haldwani, 45 | bus-conductor calls, "dajyu" |
| `negi` | हवलदार नेगी / Havildar Negi | army convoy havildar, 40 | formal, brisk, army |
| `sunny` | सनी / Sunny | shared-jeep driver and the weird driver, 26 | fast, apologetic |
| `neelam` | नीलम दीदी / Neelam Didi | host of Kumaon Awaaz FM, 38 | bright, folksy, "bhaiyo" |
| `jagdish` | जगदीश चाचा / Jagdish Chacha | puncture and repair shop at Thal, 60 | patient, tyre sayings |
| `hemwati` | हेमवती दीदी / Hemwati Didi | Johar trader at Munsiyari, 50 | calm, formal "aap" |
| `birbahadur` | बीर बहादुर / Bir Bahadur | trader from Darchula on the Nepal side, 35 | soft, slow Hindi with Nepali (review) |
| `thakur` | सुंदर ठाकुर / Sundar Thakur | apple grower at Reckong Peo, 50 | Himachali (review) |
| `stanzin` | स्टैंज़िन / Stanzin | Ladakhi driver and tea-stall keeper, 45 | Ladakhi (review) |
| `pant` | इंस्पेक्टर पंत / Inspector Pant | RTO test examiner (M03) | dry, procedural |
| `clerk` | तौल बाबू / Weighbridge clerk | weighbridge clerk at Ranikhet (M10) | flat, official |
| `rafiq` | रफ़ीक पेंटर / Rafiq the painter | truck-art painter behind the depot (M17) | friendly, craft talk |
| `radio` | रेडियो की आवाज़ / Radio voice | anonymous radio host of the other regions | anonymous host |
| `villager` | गाँव वाला / A villager or a passer-by | an anonymous roadside person (moments) |  |
| `child` | बच्चा / A child | an anonymous child (moments) |  |
| `hint` | संकेत / Hint card | the HUD and UI voice (imperative, no jokes) | imperative, no jokes |
| `title` | शीर्षक / Title card | on-screen text of the opening | - |

## M01 पहली चढ़ाई / First Climb (and the opening; the shot-by-shot script is in SCRIPT_OPENING.md)

71 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `OP.001` | title | `story.intro.shot` id=S01 | - | हिमालयन ट्रक सिम | Himalayan Truck Sim | 1.3 s | once |
| `OP.002` | title | `story.intro.shot` id=S01 | - | असली सड़कें। असली पहाड़। आपका माल। | Real roads. Real hills. Your load. | 2.8 s | once; optional |
| `OP.010` | aama | `story.intro.shot` id=S03 | - | चाय पी ले, ठंडी हो जाएगी। | Drink your tea, it'll go cold. | 2.1 s | once |
| `OP.011` | dinesh | `story.intro.shot` id=S03 | - | भाई, हल्द्वानी डिपो में ड्राइवर चाहिए। आज ही आ जा। सुबह वाली बस पकड़ ले। — दिनेश | Brother, the Haldwani depot needs drivers. Come today. Catch the morning bus. — Dinesh | 6.7 s | once |
| `OP.012` | aama | `story.intro.shot` id=S03 | - | जा। मन है तो जा। | Go. If your heart says so, go. | 1.3 s | once |
| `OP.013` | aama | `story.intro.shot` id=S04 | - | बाबा की किताब साथ ले जा। | Take Baba's book with you. | 2 s | once |
| `OP.014` | aama | `story.intro.shot` id=S04 | - | रोटी रख दी है। खा लेना। | I've packed rotis. Eat them. | 1.9 s | once |
| `OP.015` | hima | `story.intro.shot` id=S04 | - | जी, आमा। | Yes, Aama. | 1 s | once; ⚑ आमा |
| `OP.016` | aama | `story.intro.shot` id=S04 | - | पहुँचकर फ़ोन करना। | Call when you reach. | 1.5 s | once |
| `OP.017` | pooja | `story.intro.shot` id=S04 | - | भैया, जल्दी आना! | Bhaiya, come back soon! | 1.3 s | once; optional |
| `OP.020` | bhuwan | `story.intro.shot` id=S05a | - | कैंची, भवाली, काठगोदाम, हल्द्वानी! चलो, चलो! | Kainchi, Bhowali, Kathgodam, Haldwani! Come on, come on! | 3.7 s | once |
| `OP.021` | bhuwan | `story.intro.shot` id=S05a | - | दाज्यू, खिड़की वाली सीट ले लो। नज़ारा मुफ़्त है। | Dajyu, take the window seat. The view is free. | 4 s | once; ⚑ दाज्यू |
| `OP.030` | dev | `story.intro.shot` id=S05b | - | अल्मोड़ा: बाज़ार में हॉर्न धीरे। बच्चे और गायें। | Almora: soft horn in the bazaar. Children and cows. | 4 s | once |
| `OP.031` | dev | `story.intro.shot` id=S05c | - | खैरना: पुल के बाद चढ़ाई। गियर पहले से नीचे। | Khairna: the climb starts after the bridge. Shift down before it. | 3.6 s | once |
| `OP.032` | dev | `story.intro.shot` id=S05d | - | कैंची: मंदिर के पास धीरे। पैदल पहले। | Kainchi: slow near the temple. Walkers first. | 3 s | once |
| `OP.033` | dev | `story.intro.shot` id=S05e | - | भवाली: चौराहा। तीन सड़कें मिलती हैं। हॉर्न, फिर आगे। | Bhowali: the crossing. Three roads meet. Horn, then go. | 4.3 s | once |
| `OP.034` | dev | `story.intro.shot` id=S05f | - | नैनीताल: झील के ऊपर भीड़। धीरज रखना। | Nainital: crowds above the lake. Keep your patience. | 3 s | once |
| `OP.035` | dev | `story.intro.shot` id=S05g | - | भीमताल: झील की हवा तेज़। ख़ाली ट्रक को पकड़कर चलाना। | Bhimtal: strong wind off the lake. Hold an empty truck steady. | 4.3 s | once |
| `OP.036` | dev | `story.intro.shot` id=S05h | - | काठगोदाम: यहीं से पहाड़ शुरू। ब्रेक, तेल, टायर: पहले जाँच। | Kathgodam: the hills start here. Brakes, oil, tyres: check first. | 4.8 s | once |
| `OP.037` | dev | `story.intro.shot` id=S05i | - | हल्द्वानी: मंडी में सुबह पहुँचो। माल पहले, चाय बाद में। | Haldwani: reach the mandi early. Load first, tea after. | 4.6 s | once |
| `OP.040` | dinesh | `story.intro.shot` id=S06 | - | भाई! इधर! जोशी जी ऑफ़िस में हैं। | Brother! Over here! Joshi-ji is in the office. | 2.7 s | once |
| `OP.042` | joshi | `story.intro.shot` id=S06 | - | तो आप देव सिंह जी के बेटे हैं? | So you are Dev Singh-ji's son? | 2.5 s | once |
| `OP.043` | hima | `story.intro.shot` id=S06 | - | जी। | Yes, sir. | 1 s | once |
| `OP.044` | joshi | `story.intro.shot` id=S06 | - | आपके पिताजी का नाम सुना है। चलाइए, देखते हैं। | I've heard your father's name. Drive; we'll see. | 3.8 s | once |
| `OP.045` | joshi | `story.intro.shot` id=S06 | - | लाइसेंस हल्का है, इसलिए आज एक ही चक्कर: हल्द्वानी से नैनीताल। उस्ताद साथ होंगे। | Light licence, so one trip today: Haldwani to Nainital. Ustad rides with you. | 6.6 s | once |
| `OP.046` | joshi | `story.intro.shot` id=S06 | - | ये चाबी। गाड़ी सबसे पुरानी है, पर सबसे ईमानदार। | Here's the key. The oldest truck, and the most honest. | 3.9 s | once |
| `OP.047` | joshi | `story.intro.shot` id=S06 | - | दीवार पर चार नियम लिखे हैं। पढ़ लीजिएगा। | Four rules are on the wall. Read them. | 3.3 s | once |
| `OP.048` | dinesh | `story.intro.shot` id=S06 | - | बुढ़िया का ख़याल रखना, भाई। | Look after the old lady, brother. | 2.2 s | once |
| `OP.049` | ustad | `story.intro.shot` id=S06 | - | तू देव सिंह का लड़का है? | You're Dev Singh's boy? | 2 s | once |
| `OP.050` | ustad | `story.intro.shot` id=S06 | - | बैठ गाड़ी में। | Get in. | 1.2 s | once |
| `OP.051` | title | `story.intro.shot` id=S06 | - | नियम 1: ओवरलोड नहीं। | Rule 1: No overload. | 1.7 s | once |
| `OP.052` | title | `story.intro.shot` id=S06 | - | नियम 2: रात का पहाड़ी सफ़र नहीं, जब तक माल अस्पताल का न हो। | Rule 2: No night hill run, unless the load is for a hospital. | 4.9 s | once |
| `OP.053` | title | `story.intro.shot` id=S06 | - | नियम 3: ब्रेक जाँचे बिना चढ़ाई नहीं। | Rule 3: No climb without a brake check. | 3 s | once |
| `OP.054` | title | `story.intro.shot` id=S06 | - | नियम 4: पहले सवारी, फिर माल। | Rule 4: People first, then cargo. | 2.3 s | once |
| `HC.001` | hint | `veh.engine.off` | mission:M01:active | इंजन बंद - {key:Ignition} दबाएँ | ENGINE OFF - press {key:Ignition} | 1.4 s | hint |
| `OP.060` | ustad | `veh.engine.off` | mission:M01:active, passenger:ustad | पहले इंजन चालू कर। | Start the engine first. | 1.5 s | once; tutorial |
| `HC.002` | hint | `veh.engine.cranking` | mission:M01:active | चालू हो रहा है ... | STARTING ... | 1.5 s | hint |
| `OP.061` | ustad | `veh.engine.cranking` | mission:M01:active, passenger:ustad | रुक। इंजन को साँस लेने दे। | Wait. Let the engine breathe. | 2.2 s | once; tutorial |
| `HC.003` | hint | `veh.engine.running` | mission:M01:active | हैंडब्रेक लगा है - {key:ParkingBrake} दबाएँ | HANDBRAKE ON - press {key:ParkingBrake} | 2.1 s | hint |
| `OP.062` | ustad | `veh.engine.running` | mission:M01:active, passenger:ustad | अब हैंडब्रेक छोड़। | Now release the handbrake. | 1.5 s | once; tutorial |
| `HC.004` | hint | `veh.parkbrake.off` | mission:M01:active, gearbox:auto | गैस: {key:Throttle}। गियर अपने-आप लगेंगे | Throttle: {key:Throttle}. The gearbox shifts itself | 2.2 s | hint |
| `HC.005` | hint | `veh.parkbrake.off` | mission:M01:active, gearbox:manual | गियर ऊपर: {key:ShiftUp}, नीचे: {key:ShiftDown} | Gear up: {key:ShiftUp}, down: {key:ShiftDown} | 1.5 s | hint |
| `OP.063` | ustad | `veh.gear.first` | mission:M01:active, passenger:ustad | पहला गियर। धीरे-धीरे। | First gear. Slowly. | 1.8 s | once; tutorial |
| `OP.064` | ustad | `veh.moving.first` | mission:M01:active, passenger:ustad | चल पड़ी। | She's moving. | 1 s | once; tutorial |
| `OP.065` | ustad | `veh.speed.above` kmh=15 | mission:M01:active, passenger:ustad | बाएँ चल। यहाँ बाएँ ही चलते हैं। | Keep left. We always keep left here. | 2.6 s | once; tutorial |
| `HC.006` | hint | `veh.rpm.lugging` | mission:M01:active | इंजन भारी: नीचे का गियर ({key:ShiftDown}) | Engine labouring: lower gear ({key:ShiftDown}) | 2.2 s | cooldown 60 s; hint |
| `OP.066` | ustad | `veh.rpm.lugging` | mission:M01:active, passenger:ustad | इंजन बोल रहा है। नीचे का गियर। | The engine is talking. Lower gear. | 2.5 s | once; tutorial |
| `HC.007` | hint | `road.hairpin.ahead` distance_m=120 | mission:M01:active | आगे तीखा मोड़: धीमे चलें | Hairpin ahead: slow down | 2 s | cooldown 30 s; hint |
| `OP.067` | ustad | `road.hairpin.ahead` distance_m=120, index=1 | mission:M01:active, passenger:ustad | आगे मोड़ है। पहले गियर, फिर मोड़। | A bend ahead. Gear first, then the bend. | 2.8 s | once; tutorial |
| `HC.008` | hint | `road.hairpin.ahead` distance_m=60 | mission:M01:active, speed:31-200 | बहुत तेज़: ब्रेक | Too fast: brake | 1.3 s | cooldown 20 s; hint |
| `OP.068` | ustad | `road.hairpin.ahead` distance_m=60 | mission:M01:active, passenger:ustad, speed:31-200 | धीरे! मोड़ भागने की चीज़ नहीं। | Slow! A bend is not something to rush. | 2.5 s | cooldown 40 s; tutorial |
| `HC.009` | hint | `road.hairpin.ahead` distance_m=80 | mission:M01:active, !flag:horn_taught | अंधा मोड़: हॉर्न {key:Horn} | Blind bend: horn {key:Horn} | 1.4 s | cooldown 40 s; hint |
| `OP.069` | ustad | `veh.horn.blast` | mission:M01:active, passenger:ustad | ठीक। हॉर्न पहाड़ को नहीं, सामने वाले को। | Good. The horn is not for the mountain; it's for whoever is coming. | 3.3 s | once; tutorial |
| `HC.010` | hint | `traffic.bus.yield.request` | mission:M01:active | बस आ रही है: किनारे रुकें | Bus coming: pull over and stop | 2.1 s | hint |
| `OP.070` | ustad | `traffic.bus.yield.request` | mission:M01:active, passenger:ustad | बस आ रही है। मोड़ पर बस पूरी सड़क लेती है। किनारे लगा। | A bus is coming. At a bend a bus takes the whole road. Pull over. | 4.5 s | once; tutorial |
| `OP.071` | bhuwan | `traffic.bus.passed` | mission:M01:active | थैंक्यू, दाज्यू! | Thank you, dajyu! | 1.3 s | once; tutorial; ⚑ दाज्यू |
| `OP.072` | ustad | `veh.moving.first` | mission:M01:active, passenger:ustad, flag:bus_passed | देखा? पहाड़ में जो रुकता है, वही पहुँचता है। | See? In the hills, the one who stops is the one who arrives. | 3.7 s | once; tutorial |
| `HC.011` | hint | `road.sign.landslide_zone.passed` | - | भूस्खलन क्षेत्र: पत्थर गिर सकते हैं | Landslide zone: falling rocks | 2.9 s | cooldown 120 s; hint |
| `OP.073` | ustad | `road.sign.landslide_zone.passed` | mission:M01:active, passenger:ustad | बारिश में इधर से पत्थर गिरते हैं। जल्दी नहीं, पर रुकना भी नहीं। | In rain, stones fall here. No hurry, but don't stop either. | 5.2 s | once; tutorial |
| `OP.074` | ustad | `road.feature.entered` id=teen_dhara_mod | mission:M01:active, passenger:ustad | यहाँ तीन धाराएँ बहती हैं। देव सिंह इसे तीन-धारा मोड़ कहता था। | Three springs run here. Dev Singh called it Teen-Dhara Mod. | 5.1 s | once; story |
| `OP.075` | ustad | `road.feature.entered` id=teen_dhara_mod | mission:M01:active, passenger:ustad | कहता था: मोड़ को नाम दे दो, फिर वो डराता नहीं। | He used to say: give a bend a name and it stops scaring you. | 3.8 s | once; story |
| `OP.076` | ustad | `place.entered` id=nainital_market | mission:M01:active, passenger:ustad | बस। यहीं रोक। हैंडब्रेक। | That's it. Stop here. Handbrake. | 2 s | once; tutorial |
| `HC.013` | hint | `job.arrived` id=M01 | - | हैंडब्रेक लगाएँ: {key:ParkingBrake} | Set the handbrake: {key:ParkingBrake} | 1.4 s | hint |
| `OP.077` | ustad | `job.arrived` id=M01 | passenger:ustad | अब तेरी गाड़ी है। घाट पर सँभल के चलना। | She's yours now. Take care on the ghat. | 3.2 s | once; must show (not skipped by the first skip key); story |
| `OP.078` | hima | `job.arrived` id=M01 | passenger:ustad | जी, उस्ताद। | Yes, Ustad. | 1 s | once; story |
| `OP.079` | joshi | `job.delivered` id=M01 | - | माल पहुँच गया। पहले चक्कर का शगुन: ₹500। — जोशी | The load has arrived. The first-trip gift: Rs 500. — Joshi | 3.9 s | once; story; ⚑ शगुन |
| `OP.080` | aama | `job.delivered` id=M01 | - | पहुँच गया? कुछ खा ले। बाबा ख़ुश होते। | Did you reach? Eat something. Baba would have been glad. | 3.1 s | once; story |
| `OP.081` | dinesh | `job.delivered` id=M01 | - | पहली ट्रिप हो गई? बुढ़िया ने तंग तो नहीं किया? | First trip done? The old lady didn't give you trouble? | 3.8 s | once; story |
| `OP.082` | hint | `job.delivered` id=M01 | - | कर्ज़: ₹25,000 में से ₹1,750 चुकाए | Loan: Rs 1,750 of Rs 25,000 paid | 2.8 s | once; ui |
| `OP.083` | hint | `story.mission.completed` id=M01 | - | नक्शा खुल गया: अपना अगला शहर चुनें | The map is open: pick your next town | 2.8 s | once; ui |
| `OP.090` | hint | `ui.skip.pressed` scope=intro | mission:M01:active | उस्ताद की आवाज़ बंद करें? (ड्राइविंग स्कूल: बंद) | Turn Ustad's voice off? (driving school: off) | 4 s | ui |

## M02 उतराई / The Descent

15 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M02.001` | joshi | `job.accepted` id=M02 | - | भवाली से आलूबुख़ारा हल्द्वानी लाना है। उतराई है। उस्ताद भवाली में मिलेंगे। | Bring plums from Bhowali to Haldwani. It's a descent. Ustad will meet you at Bhowali. | 6.2 s | once; story |
| `M02.002` | ustad | `place.entered` id=bhowali_market | mission:M02:active | चढ़ाई में आदमी थकता है। उतराई में गाड़ी भागती है। चलने से पहले गियर नीचे कर। | Climbing tires the man. Going down, the truck runs. Shift down before you start. | 6.3 s | once; tutorial |
| `M02.003` | bhuwan | `place.entered` id=bhowali_market | mission:M02:active | दाज्यू, ये आलूबुख़ारे हैं, धीरे उतरना, पिचक जाएँगे। | Dajyu, these are plums. Go down gently, they bruise. | 4.2 s | once; ⚑ दाज्यू |
| `HC.M02.001` | hint | `veh.grade.steep` pct=-5 | downhill:5 | लंबी उतराई: नीचे का गियर | Long descent: use a low gear | 2 s | cooldown 90 s; hint |
| `M02.004` | ustad | `veh.grade.steep` pct=-5 | mission:M02:active, passenger:ustad | ब्रेक पर पाँव नहीं। इंजन से रोक। | Don't ride the brake. Hold her back with the engine. | 2.7 s | once; tutorial |
| `HC.M02.002` | hint | `veh.speed.above` kmh=25 | downhill:5, exhaustbrake:off | इंजन ब्रेक: {key:ExhaustBrake} दबाए रखें | Engine brake: hold {key:ExhaustBrake} | 1.8 s | cooldown 60 s; hint |
| `M02.005` | ustad | `veh.exhaustbrake.on` | mission:M02:active, passenger:ustad, downhill:3 | हाँ, ऐसे। अब ब्रेक रुक-रुककर दे: दबा, छोड़। दबा, छोड़। | Yes, like that. Now snub the brake: press, release. Press, release. | 4.5 s | once; tutorial |
| `HC.M02.003` | hint | `veh.brake.temp.warn` c=250 | - | ब्रेक गरम: इंजन ब्रेक और नीचे का गियर | Brakes hot: engine brake and a lower gear | 3.1 s | cooldown 45 s; hint |
| `M02.006` | ustad | `veh.brake.temp.warn` c=250 | mission:M02:active, passenger:ustad | ब्रेक गरम हो रहे हैं। गियर और नीचे, पाँव उठा। | The brakes are heating. Lower the gear, lift your foot. | 3.8 s | once; tutorial |
| `HC.M02.004` | hint | `veh.brake.temp.fade` | - | ब्रेक ढीले पड़ रहे हैं: रुककर ठंडा होने दें | Brakes fading: stop and let them cool | 3.6 s | cooldown 30 s; hint |
| `M02.007` | ustad | `veh.brake.temp.fade` | mission:M02:active, passenger:ustad | बस। यहीं रुक। किनारे लगा, दस मिनट। ब्रेक ठंडे होने दे। | That's enough. Stop here. Pull over for ten minutes. Let the brakes cool. | 4.5 s | once; tutorial |
| `M02.008` | ustad | `place.entered` id=haldwani_mandi | mission:M02:active, passenger:ustad | उतर आया। चढ़ने से ज़्यादा मुश्किल यही था। | You're down. This was harder than the climb. | 3.4 s | once; story |
| `M02.009` | ustad | `job.arrived` id=M02 | passenger:ustad | अब मैं बूढ़ा हो गया। बाक़ी रास्ता तेरा है। | I'm an old man now. The rest of the road is yours. | 3.5 s | once; must show (not skipped by the first skip key); story |
| `M02.010` | dinesh | `job.delivered` id=M02 | - | आलूबुख़ारा ठीक पहुँचा? ब्रेक जलने की बू तो नहीं आई? मंडी में आ, चाय मेरी तरफ़ से। | Did the plums arrive fine? No smell of brakes? Come to the mandi, tea is on me. | 6.8 s | once; story |
| `M02.011` | hint | `story.page.revealed` page=LB.020 | - | लॉगबुक में नया पन्ना: ब्रेक | New logbook page: Brakes | 2.2 s | once; ui |

## M03 आरटीओ का दिन / RTO Day

13 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M03.001` | joshi | `job.accepted` id=M03 | - | आज आरटीओ का दिन है। पंत साहब आपके साथ बैठेंगे। घबराइए मत। | Today is RTO day. Mr Pant will sit with you. Don't be nervous. | 4.8 s | once; story |
| `M03.002` | pant | `job.started` id=M03 | - | नमस्ते। मैं पंत। नियम सीधे हैं: स्टॉप लाइन पर रुकिए, इंडिकेटर दीजिए, चालीस से ऊपर नहीं। | Hello. I'm Pant. The rules are simple: stop at the line, signal, never above forty. | 7.2 s | once; story |
| `M03.003` | pant | `job.started` id=M03 | - | और चढ़ाई पर रुककर गाड़ी चलानी है: पीछे नहीं सरकनी चाहिए। | And a hill start: the truck must not roll back. | 4.7 s | once; story |
| `HC.M03.001` | hint | `job.started` id=M03 | - | टेस्ट: स्टॉप लाइन पर पूरा रुकें, इंडिकेटर दें, 40 से कम | Test: stop fully at the line, signal, stay under 40 | 4.6 s | once; hint |
| `M03.004` | pant | `story.test.fault` kind=stop_line | - | स्टॉप लाइन। एक ग़लती। | The stop line. One fault. | 1.8 s | cooldown 10 s; test |
| `M03.005` | pant | `story.test.fault` kind=indicator | - | इंडिकेटर दीजिए। एक ग़लती। | Signal, please. One fault. | 2.1 s | cooldown 10 s; test |
| `M03.006` | pant | `story.test.fault` kind=speed | - | चालीस से ऊपर। एक ग़लती। | Over forty. One fault. | 1.9 s | cooldown 10 s; test |
| `M03.007` | pant | `story.test.fault` kind=rollback | - | गाड़ी पीछे सरकी। एक ग़लती। | The truck rolled back. One fault. | 2.2 s | cooldown 10 s; test |
| `M03.008` | pant | `job.delivered` id=M03 | - | पास। तीन से कम ग़लतियाँ। बधाई हो। | Pass. Fewer than three faults. Congratulations. | 2.8 s | once; test |
| `M03.009` | pant | `job.failed` id=M03 | - | आज नहीं। कल फिर आइए। गाड़ी का हाल आपको मालूम है। | Not today. Come again tomorrow. You know how the truck feels now. | 4 s | once; test |
| `M03.010` | joshi | `stat.licence.reached` n=2 | - | अब आप भारी गाड़ी के ड्राइवर हैं। अकेले चलाइए। उस्ताद की दुआ साथ है। | Now you are a heavy-vehicle driver. Drive on your own. Ustad's blessings go with you. | 5.6 s | once; story |
| `M03.011` | dinesh | `stat.licence.reached` n=2 | - | लाइसेंस मुबारक, भाई! शाम को समोसे मेरी तरफ़ से। | Congratulations on the licence, brother! Samosas tonight, my treat. | 3.9 s | once; story |
| `M03.012` | hint | `stat.licence.reached` n=2 | - | लाइसेंस: भारी वाहन (श्रेणी 2) | Licence: heavy vehicle (class 2) | 2.4 s | once; ui |

## M04 अल्मोड़ा की सड़क / The Almora Road

16 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M04.001` | joshi | `job.accepted` id=M04 | - | काठगोदाम से अल्मोड़ा, सीमेंट दस टन। रास्ता भवाली और कैंची से है। चाय कैंची पर पी सकते हैं। | Kathgodam to Almora, ten tonnes of cement. The road goes by Bhowali and Kainchi. You can stop for tea at Kainchi. | 7.5 s | once; story |
| `M04.002` | hira | `place.entered` id=kainchi_dhaba | - | चाय तैयार है, भुला। गाड़ी किनारे लगा ले। | Tea is ready, little brother. Pull the truck over. | 3.3 s | variant of "hira.greet"; ⚑ भुला |
| `M04.003` | hira | `place.entered` id=kainchi_dhaba | - | आ गया भुला? बैठ, चाय गरम है। | Here you are, bhula? Sit, the tea is hot. | 2.3 s | variant of "hira.greet"; ⚑ भुला |
| `M04.004` | hira | `place.entered` id=kainchi_dhaba | - | आज बहुत भीड़ है, फिर भी तेरी जगह ख़ाली है। | Crowded today, but your seat is empty. | 3.5 s | variant of "hira.greet" |
| `M04.005` | hira | `place.entered` id=kainchi_dhaba | - | कौन-सी गाड़ी आज? वही बुढ़िया? | Which truck today? The old lady again? | 2.4 s | variant of "hira.greet" |
| `M04.006` | hira | `place.entered` id=kainchi_dhaba | - | ले, पहले चाय, बातें बाद में। | Here, tea first, talk later. | 2.3 s | variant of "hira.greet" |
| `M04.007` | hira | `place.entered` id=kainchi_dhaba | !flag:met_hira | तू देव सिंह का बेटा है। आँखें वही हैं। | You're Dev Singh's son. Same eyes. | 3.2 s | once; must show (not skipped by the first skip key); story |
| `M04.008` | hira | `place.entered` id=kainchi_dhaba | !flag:met_hira | वो भी यहीं रुकता था। हर बार। | He stopped here too. Every time. | 2.3 s | once; story |
| `M04.009` | hira | `place.entered` id=kainchi_dhaba | !flag:met_hira | कभी कुछ पूछना हो तो पूछ लेना। | If you ever want to ask something, ask. | 2.4 s | once; story |
| `M04.010` | hint | `story.page.revealed` page=LB.040 | - | लॉगबुक में नया पन्ना (लाल स्याही) | New logbook page (red ink) | 2.8 s | once; ui; clue C1 |
| `M04.011` | sunny | `traffic.weird_driver.pushed` | mission:M04:active | रास्ता दो, दाज्यू! देर हो रही है! | Give way, dajyu! I'm late! | 2.8 s | variant of "sunny.push"; ⚑ दाज्यू |
| `M04.012` | sunny | `traffic.weird_driver.pushed` | - | अरे हटो! सवारी की बस छूट जाएगी! | Move! My passengers will miss their bus! | 2.6 s | variant of "sunny.push" |
| `M04.013` | sunny | `traffic.weird_driver.pushed` | - | बस एक सेकंड, दाज्यू, बस एक सेकंड! | Just one second, dajyu, just one second! | 2.8 s | variant of "sunny.push"; ⚑ दाज्यू |
| `M04.014` | sunny | `traffic.weird_driver.pushed` | - | भाई साहब, साइड! साइड! | Brother, side! Give me side! | 1.8 s | variant of "sunny.push" |
| `M04.015` | sunny | `traffic.horn.heard` kind=Honk | flag:sunny_pushed | सॉरी, दाज्यू! सवारी वाले जल्दी में थे। | Sorry, dajyu! My passengers were in a hurry. | 3.2 s | once; ⚑ दाज्यू |
| `M04.016` | aama | `job.arrived` id=M04 | - | अल्मोड़ा पहुँच गया? घर आ, चाय पीकर जाना। | Reached Almora? Come home, have tea before you go. | 3.3 s | once; story |

## M05 मेले का हफ़्ता / Mela Week

12 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M05.001` | neelam | `calendar.window.start` id=kainchi_fair | - | कुमाऊँ आवाज़! कैंची धाम का मेला है, भाइयो। तेरह से सोलह जून तक भारी गाड़ियाँ बंद। अल्मोड़ा-रानीखेत का माल रामनगर होकर जाएगा। | Kumaon Awaaz! It's the Kainchi Dham fair, friends. Heavy vehicles are barred from 13 to 16 June. Goods for Almora and Ranikhet go by Ramnagar. | 10.3 s | once; story; ✔ kainchi_ban |
| `M05.002` | joshi | `job.accepted` id=M05 | - | कैंची रोड भारी गाड़ियों के लिए बंद है। रानीखेत के लिए रामनगर वाला रास्ता लीजिए। लंबा है, पर खुला है। | The Kainchi road is shut to heavy vehicles. Take the Ramnagar road to Ranikhet. It's longer, but open. | 8.3 s | once; story |
| `HC.M05.001` | hint | `road.closure.ahead` id=kainchi_hgv_ban, distance_m=300 | mission:M05:active | आगे भारी गाड़ियों को रोक: दूसरा रास्ता लें | Heavy vehicles barred ahead: take the other road | 3.5 s | once; hint |
| `M05.003` | dinesh | `road.closure.ahead` id=kainchi_hgv_ban, distance_m=300 | mission:M05:active | लाखों लोग दर्शन को आ रहे हैं। हम लंबे रास्ते से जाएँगे। चाय रामनगर में मिल जाएगी। | Lakhs are coming for darshan. We take the long road. There is tea at Ramnagar. | 6.8 s | once; story |
| `M05.004` | negi | `traffic.convoy.active` | - | रुकिए। काफ़िला निकल रहा है। | Hold on. The convoy is passing. | 2.2 s | variant of "negi.convoy" |
| `M05.005` | negi | `traffic.convoy.active` | - | बाईं ओर, इंजन चालू। काफ़िला निकलेगा। | To the left, engine on. The convoy will pass. | 3 s | variant of "negi.convoy" |
| `M05.006` | negi | `traffic.convoy.active` | - | आगे काफ़िला है। ओवरटेक नहीं। | A convoy ahead. No overtaking. | 2.3 s | variant of "negi.convoy" |
| `M05.007` | negi | `traffic.convoy.active` | - | थोड़ा रुकिए, जी। सेना की गाड़ियाँ निकल रही हैं। | Just a moment, please. Army vehicles are passing. | 3.9 s | variant of "negi.convoy" |
| `M05.008` | negi | `place.entered` id=ranikhet_stores | mission:M05:active | सामान ठीक है। आप कुमाऊँ से हैं? अच्छा। चाय पीकर जाइए। | Stores in order. You're from Kumaon? Good. Have tea before you go. | 4.4 s | once; story |
| `M05.009` | negi | `job.delivered` id=M05 | - | काफ़िला मिले तो आगे मत निकलिए। सब्र रखिए। पहाड़ में सब्र ही रफ़्तार है। | If you meet a convoy, don't overtake. Be patient. In the hills, patience is speed. | 5.9 s | once; story |
| `M05.010` | aama | `job.started` id=M05 | - | कैंची में बहुत भीड़ है, सुना। तू दूसरे रास्ते से जा रहा है न? | I hear Kainchi is very crowded. You're going by the other road, aren't you? | 5.1 s | once; story |
| `M05.011` | hint | `story.page.revealed` page=LB.021 | - | लॉगबुक में नया पन्ना: मेला और रामनगर | New logbook page: the fair and Ramnagar | 3 s | once; ui |

## M06 पहली बारिश / First Rain

9 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M06.001` | neelam | `env.rain.first` | mission:M06:active | कुमाऊँ आवाज़! पहाड़ों में मानसून उतर आया है, भाइयो। भवाली से ऊपर भारी बारिश। गाड़ी धीरे चलाइए। | Kumaon Awaaz! The monsoon has come down on the hills, friends. Heavy rain above Bhowali. Drive slowly. | 7.8 s | once; story |
| `M06.002` | ustad | `env.rain.first` | mission:M06:active | बारिश आ गई? ब्रेक देर से पकड़ेंगे। दूरी दुगुनी रख। | Rain's here? The brakes will bite later. Keep double the distance. | 4.2 s | once; tutorial |
| `HC.M06.001` | hint | `env.grip.below` scale=0.7 | - | सड़क गीली: दूरी बढ़ाएँ, धीरे ब्रेक | Wet road: more distance, brake gently | 2.8 s | cooldown 120 s; hint |
| `HC.M06.002` | hint | `veh.wheel.locked` | - | पहिया जाम: ब्रेक ढीला करें | Wheel locked: ease the brake | 2.2 s | cooldown 20 s; hint |
| `HC.M06.003` | hint | `road.closure.entered` id=small_slide | mission:M06:active | एक लेन खुली: चढ़ने वाला पहले जाए | One lane open: uphill goes first | 2.7 s | once; hint |
| `M06.003` | ustad | `road.closure.entered` id=small_slide | mission:M06:active | मलबा है। एक ही लेन खुली है। चढ़ने वाला पहले जाता है, पर सामने वाला बड़ा हो तो रुक जा। | Debris. One lane is open. Uphill goes first, but if the other is bigger, wait. | 7.1 s | once; tutorial |
| `M06.004` | dinesh | `job.delivered` id=M06 | - | बारिश में शीशा साफ़ रखना। कल डिपो में ब्रेक पैड देख लूँगा। | Keep the glass clear in rain. I'll check the brake pads at the depot tomorrow. | 4.8 s | once; story |
| `M06.005` | aama | `job.delivered` id=M06 | - | यहाँ भी बारिश शुरू हो गई। खेत हरे हो जाएँगे। | The rain has started here too. The fields will turn green. | 3.7 s | once; story |
| `M06.006` | hint | `story.page.revealed` page=LB.030 | - | लॉगबुक में नया पन्ना: पहली बारिश | New logbook page: the first rain | 2.7 s | once; ui |

## M07 कोहरे की रात / Night in the Fog

15 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M07.001` | aama | `job.accepted` id=M07 | - | गाँव के स्वास्थ्य केंद्र में दवा ख़त्म है, बेटा। नर्स जी परेशान हैं। | The village health centre is out of medicine, son. The nurse is worried. | 5.7 s | once; story |
| `M07.002` | joshi | `job.accepted` id=M07 | - | माल अस्पताल का है, इसलिए रात का सफ़र मंज़ूर है। कोहरा है। धीरे चलिएगा, और बीच में चाय पी लीजिएगा। | The load is for a hospital, so a night run is allowed. There is fog. Go slowly, and stop for tea on the way. | 8.1 s | once; story |
| `HC.M07.001` | hint | `env.fog.forms` | - | कोहरा: हेडलाइट {key:Headlights}, नीची रोशनी | Fog: headlights {key:Headlights}, low beam | 2.2 s | cooldown 300 s; hint |
| `M07.003` | ustad | `env.fog.forms` | mission:M07:active | कोहरे में सड़क की बाईं लकीर देख। दूर नहीं, पास। | In fog, watch the left edge line. Not far, near. | 3.9 s | once; tutorial |
| `HC.M07.002` | hint | `env.visibility.below` m=40 | - | कम दिखता है: धीमे चलें, मोड़ पर {key:HighBeam} से इशारा | Poor visibility: slow down, signal with a flash ({key:HighBeam}) at bends | 3.4 s | cooldown 300 s; hint |
| `HC.M07.003` | hint | `traffic.flash.heard` situation=coming | - | सामने से इशारा: कोई आ रहा है | A flash ahead: someone is coming | 2.3 s | cooldown 60 s; hint |
| `M07.004` | hira | `place.entered` id=kainchi_dhaba | mission:M07:active, time:night | इतनी रात? बैठ, चाय पी ले। नींद आए तो दस मिनट आँख बंद कर ले। | So late? Sit, have tea. If you're sleepy, close your eyes for ten minutes. | 4.9 s | once; story |
| `M07.005` | hira | `place.entered` id=kainchi_dhaba | mission:M07:active, time:night | तेरे बाबा की मेज़ यही थी। | This was your Baba's table. | 2.1 s | once; story |
| `HC.M07.004` | hint | `veh.fatigue.high` | - | थकान: रुककर आराम करें | Tired: stop and rest | 1.8 s | cooldown 600 s; hint |
| `M07.006` | hint | `story.page.revealed` page=LB.041 | - | लॉगबुक में नया पन्ना (लाल स्याही) | New logbook page (red ink) | 2.8 s | once; ui; clue C2 |
| `M07.007` | aama | `place.entered` id=dhaunikhet | mission:M07:active | आ गया? चाय गरम है। नर्स जी दरवाज़े पर खड़ी हैं। | You're here? The tea is hot. The nurse is standing at the door. | 3.9 s | once; story |
| `M07.008` | joshi | `loan.paid.25` | - | कर्ज़ की पहली तिमाही चुक गई। गाड़ी ठीक से खड़ी कीजिएगा। हल्द्वानी लौटकर आराम कीजिए। | The first quarter of the loan is paid. Park properly. Rest when you are back in Haldwani. | 6.9 s | once; story |
| `M07.009` | dinesh | `job.delivered` id=M07 | - | रात भर चलाया? हीरो। अब सो जा। | Drove all night? Hero. Now go to sleep. | 2.4 s | once; story |
| `M07.010` | neelam | `env.sunrise` | mission:M07:active | सुबह की पहली किरण, और एक ट्रक वाले भाई के नाम, जिसने पूरी रात सड़क नापी। सलाम, भाई। | The first light of morning, and a dedication to a truck driver who measured the road all night. Salaam, brother. | 6.9 s | once; story |
| `M07.011` | hint | `story.mission.completed` id=M07 | - | भाग 1 पूरा: घाट | Part 1 complete: The Ghat | 1.2 s | once; ui |

## M08 लंबी चढ़ाई / The Long Climb

11 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M08.001` | joshi | `job.accepted` id=M08 | - | टनकपुर से पिथौरागढ़, बारह टन चावल। बारिश बहुत है। आराम से, वक़्त का हिसाब मैं देख लूँगा। | Tanakpur to Pithoragarh, twelve tonnes of rice. It's raining hard. Easy does it; I'll watch the clock. | 7.3 s | once; story |
| `M08.002` | neelam | `job.started` id=M08 | season:monsoon | टनकपुर से चंपावत-पिथौरागढ़ की सड़क पर जगह-जगह मलबा। गेट के समय का ध्यान रखिए, भाइयो। | Debris in places on the Tanakpur–Champawat–Pithoragarh road. Mind the gate timings, friends. | 7 s | once; story |
| `HC.M08.001` | hint | `road.gate.hold` minutes=20 | - | एकतरफ़ा गेट: {minutes} मिनट रुकें | One-way gate: wait {minutes} min | 2 s | hint |
| `M08.003` | negi | `road.gate.hold` minutes=20 | mission:M08:active | गेट खुलने में बीस मिनट। चाय पी लीजिए। ऊपर से काफ़िला आ रहा है। | The gate opens in twenty minutes. Have some tea. A convoy is coming down. | 5.2 s | once; story |
| `M08.004` | sunny | `place.near` id=champawat_depot, m=3000 | mission:M08:active | अरे दाज्यू! फिर मिल गए! | Arre dajyu! We meet again! | 1.9 s | variant of "sunny.greet"; ⚑ दाज्यू |
| `M08.005` | sunny | `place.near` id=champawat_depot, m=3000 | - | तुम भी इस सड़क पर? बारिश में मेरी जीप भी रोती है, दाज्यू। | You on this road too? In the rain even my jeep cries, dajyu. | 4.8 s | variant of "sunny.greet"; ⚑ दाज्यू |
| `M08.006` | sunny | `place.near` id=champawat_depot, m=3000 | - | इस बार मैं धीरे चलूँगा। पक्का! (हँसते हुए) शायद। | This time I'll go slow. Promise! (laughs) Maybe. | 4 s | variant of "sunny.greet" |
| `M08.007` | sunny | `place.near` id=champawat_depot, m=3000 | - | सुना है तुमने नए ब्रेक पैड डलवाए। अच्छा किया। | I heard you fitted new brake pads. Good. | 3.8 s | variant of "sunny.greet" |
| `M08.008` | joshi | `job.delivered` id=M08 | - | पिथौरागढ़ पहुँच गए? अब आप पहाड़ के असली ड्राइवर हैं। | Reached Pithoragarh? Now you are a real hill driver. | 4.3 s | once; story |
| `M08.009` | aama | `job.delivered` id=M08 | - | इतनी दूर चला गया? ठंड हो तो कंबल रख लेना। | So far away? Keep a blanket if it's cold. | 3.4 s | once; story |
| `M08.010` | hint | `story.page.revealed` page=LB.050 | - | लॉगबुक में नया पन्ना: गेट और काफ़िला | New logbook page: gates and convoys | 3 s | once; ui |

## M09 श्राद्ध से पहले / Home Before the Shraddh

13 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M09.001` | aama | `calendar.window.start` id=shraddh | - | बाबा का श्राद्ध है, बेटा। शाम से पहले आ जा। पंडित जी शाम को आएँगे। | It's Baba's Shraddh, son. Come before evening. The pandit comes at dusk. | 5.5 s | once; must show (not skipped by the first skip key); story; ⚑ श्राद्ध |
| `M09.002` | joshi | `job.accepted` id=M09 | - | बागेश्वर से अल्मोड़ा, बजरी दस टन। घर जाने का ही रास्ता है। जाइए। | Bageshwar to Almora, ten tonnes of gravel. It's on your way home. Go. | 5.3 s | once; story |
| `M09.003` | neelam | `road.closure.ahead` id=bageshwar_almora_slide, distance_m=2000 | mission:M09:active | बागेश्वर-अल्मोड़ा सड़क पर पुल के पास पहाड़ टूटा है। रास्ता बंद। कौसानी होकर जाइए, भाइयो। | A slide near the bridge on the Bageshwar–Almora road. The road is shut. Go by Kausani, friends. | 7.3 s | once; story |
| `HC.M09.001` | hint | `road.closure.entered` id=bageshwar_almora_slide | - | सड़क बंद: कौसानी वाला रास्ता लें | Road closed: take the Kausani road | 2.7 s | once; hint |
| `M09.004` | bhuwan | `road.closure.entered` id=bageshwar_almora_slide | mission:M09:active | दाज्यू, मेरी बस भी यहीं फँसी है। आप निकल जाइए, कौसानी से। | Dajyu, my bus is stuck here too. You go on, by Kausani. | 4.8 s | once; ⚑ दाज्यू |
| `M09.005` | dinesh | `job.late` id=M09 | - | देर हो रही है? टेंशन मत ले। जो होना है, बाबा देख रहे हैं। | Running late? Don't take tension. Whatever is to be, Baba is watching. | 4.8 s | once; story |
| `M09.006` | aama | `job.arrived` id=M09 | flag:shraddh_late | कोई बात नहीं, बेटा। पूजा हो गई। तू पहुँच, चाय है। | It's all right, son. The ceremony is done. You come, there's tea. | 4.1 s | once; story |
| `M09.007` | aama | `job.arrived` id=M09 | flag:shraddh_home | आ गया! पंडित जी बैठे हैं। जल्दी आ। | You've come! The pandit is waiting. Hurry. | 2.8 s | once; story |
| `M09.008` | aama | `job.delivered` id=M09 | - | तेरे बाबा ने उस रात फ़ोन किया था। कैंची से। रात के ग्यारह बजे। | Your Baba phoned that night. From Kainchi. At eleven. | 5.2 s | once; story; clue C3; level_b |
| `M09.009` | aama | `job.delivered` id=M09 | - | बोले, सब ठीक है, सुबह चाय पर मिलूँगा। | He said, all is well, I'll meet you for tea in the morning. | 3.1 s | once; story; clue C3; level_b |
| `M09.010` | aama | `job.delivered` id=M09 | - | मैंने कहा था, मत जा। वो चले गए। | I had told him, don't go. He went. | 2.6 s | once; story; clue C3; level_b |
| `M09.011` | aama | `job.delivered` id=M09 | - | तुझे आज बता रही हूँ। तू बड़ा हो गया है। | I'm telling you today. You've grown up. | 3.2 s | once; story; clue C3 |
| `M09.012` | hint | `story.page.revealed` page=LB.042 | - | लॉगबुक में नया पन्ना: उधार की सूची | New logbook page: the list of debts | 2.8 s | once; ui; clue C3 |

## M10 चालान / The Weighbridge

8 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M10.001` | joshi | `job.accepted` id=M10 | - | अल्मोड़ा से रानीखेत, चावल चौदह टन। लोडर ने बोरियाँ गिन ली हैं। रवाना हो जाइए। | Almora to Ranikhet, fourteen tonnes of rice. The loader has counted the sacks. You can go. | 6.4 s | once; story |
| `HC.M10.001` | hint | `veh.overload` | - | भार सीमा से ज़्यादा: {load} टन / {limit} टन | Over the limit: {load} t / {limit} t | 2.5 s | hint |
| `M10.002` | dinesh | `veh.overload` | mission:M10:active | भाई, इस वज़न में ब्रेक को ज़्यादा ज़ोर लगाना पड़ेगा। पहले तौल ले। | Brother, at this weight the brakes have to work harder. Weigh it first. | 5.4 s | once; story; tutorial |
| `M10.003` | clerk | `road.weighbridge.entered` | - | सोलह दशमलव दो टन। सीमा चौदह दशमलव पाँच। चालान बनेगा। | Sixteen point two tonnes. The limit is fourteen point five. A fine will be written. | 4.3 s | once; story |
| `M10.004` | negi | `road.weighbridge.entered` | - | नियम सबके लिए हैं, ड्राइवर साहब। हमारे लिए भी। | The rules are for everyone, driver sahab. For us too. | 3.8 s | once; story |
| `HC.M10.002` | hint | `job.fine.charged` kind=overload, rs=1360 | - | चालान: ₹1,360 (ओवरलोड) | Fine: Rs 1,360 (overload) | 1.8 s | hint |
| `M10.005` | joshi | `job.fine.charged` kind=overload, rs=1360 | - | ग़लती हमारी थी। बोरियाँ तौली नहीं गई थीं। अब डिपो में हर माल तुलेगा। | It was our mistake. The sacks were not weighed. From now every load is weighed at the depot. | 5.7 s | once; story |
| `M10.006` | joshi | `job.fine.charged` kind=overload, rs=1360 | - | ऐसा एक बार पहले भी हुआ था। वो रात मुझे आज भी याद है। | This happened once before. I still remember that night. | 4.3 s | once; story; clue C4; level_b |

## M11 पंचर / Flat Tyre

8 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M11.001` | joshi | `job.accepted` id=M11 | - | अल्मोड़ा से कौसानी, सब्ज़ियाँ आठ टन। शाम की मंडी के लिए। | Almora to Kausani, eight tonnes of vegetables. For the evening market. | 4.7 s | once; story |
| `HC.M11.001` | hint | `veh.tyre.puncture` | - | पंचर: सुरक्षित जगह रुकें | Puncture: stop in a safe place | 2 s | hint |
| `M11.002` | dinesh | `veh.tyre.puncture` | mission:M11:active | टायर बैठ गया? घबरा मत। गाड़ी किनारे, हैंडब्रेक, पहियों के नीचे पत्थर। | Tyre gone? Don't panic. Pull over, handbrake, stones under the wheels. | 5.8 s | once; tutorial |
| `M11.003` | dinesh | `veh.stopped` | mission:M11:active, flag:puncture_seen | नट पहले ढीले कर, गाड़ी उठाने से पहले। जैक सख़्त ज़मीन पर रखना। | Loosen the nuts first, before you lift the truck. Put the jack on firm ground. | 5.2 s | once; tutorial |
| `M11.004` | dinesh | `veh.stopped` | mission:M11:active, flag:puncture_seen | टायर भी आदमी जैसा है: गरम हुआ तो फटेगा। | A tyre is like a man: get it hot and it bursts. | 3.2 s | once; story |
| `M11.005` | dinesh | `veh.stopped` | mission:M11:active, flag:spare_flat | स्पेयर में भी हवा कम है। मुझे ही देखना था। रुक, किसी को भेजता हूँ। | The spare is soft too. I should have checked. Wait, I'm sending someone. | 5.5 s | once; story |
| `HC.M11.002` | hint | `job.fine.charged` kind=tow, rs=1500 | - | टो: ₹1,500 + ₹40 प्रति कि.मी. | Tow: Rs 1,500 + Rs 40 per km | 2.4 s | ui |
| `M11.006` | aama | `job.delivered` id=M11 | - | फ़ोन नहीं उठाया, मैं घबरा गई थी। ठीक है न? | You didn't pick up; I got frightened. Are you all right? | 3.5 s | once; story |

## M12 गरम इंजन / Hot Engine

14 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M12.001` | joshi | `job.accepted` id=M12 | - | हल्द्वानी से अल्मोड़ा, सीमेंट बारह टन। दिवाली का निर्माण कार्य है, सड़क पर भीड़। | Haldwani to Almora, twelve tonnes of cement. Diwali building work, crowds on the road. | 6.7 s | once; story |
| `HC.M12.001` | hint | `veh.rpm.lugging` | mission:M12:active | ऊँचे गियर में चढ़ाई: इंजन गरम होगा | Climbing in too high a gear: the engine will overheat | 2.8 s | cooldown 60 s; hint |
| `M12.002` | dinesh | `veh.engine.overheat` | - | भाप निकल रही है? इंजन बंद कर, बोनट अभी मत खोल। दस मिनट ठंडा होने दे। | Steam? Switch off, do not open the bonnet yet. Let it cool ten minutes. | 5.7 s | once; tutorial |
| `M12.003` | dinesh | `veh.engine.overheat` | - | रेडिएटर का ढक्कन गरम में कभी नहीं खोलते, भाई। | Never open the radiator cap while it's hot, brother. | 3.8 s | once; tutorial |
| `M12.004` | dinesh | `veh.stopped` | mission:M12:active, flag:overheated | चढ़ाई में गियर नीचे रखना। इंजन ज़रा तेज़ घूमे तो पंखा और पानी भी तेज़ चलते हैं। | Keep a low gear on a climb: a faster engine drives the fan and water pump harder. | 6.6 s | once; tutorial |
| `M12.005` | dinesh | `stat.money.below` rs=0 | mission:M12:active, flag:bad_month | टो का बिल मैंने भर दिया। चार हज़ार। उधार नहीं, भाई का है। | I've paid the tow bill. Four thousand. Not a loan; a brother's. | 4.8 s | once; story |
| `M12.006` | dinesh | `job.delivered` id=M12 | flag:dinesh_lent | भाई, एक बात बतानी है। | Brother, there's something I must tell you. | 1.8 s | once; story; clue C4; level_b |
| `M12.007` | dinesh | `job.delivered` id=M12 | flag:dinesh_lent | जिस हफ़्ते वो गए, मैंने उनसे अपने पैसे माँगे थे। ₹6,200। | The week he went, I asked him for my money back. Rs 6,200. | 4.7 s | once; story; clue C4; level_b |
| `M12.008` | dinesh | `job.delivered` id=M12 | flag:dinesh_lent | वही पैसे ब्रेक लाइनिंग के थे। उन्होंने मुझे दे दिए और काम आगे टाल दिया। | That money was for the brake lining. He paid me and put the job off. | 5.9 s | once; story; clue C4; level_b |
| `M12.009` | dinesh | `job.delivered` id=M12 | flag:dinesh_lent | मैं रोज़ सोचता हूँ, अगर माँगता नहीं... | Every day I think, if only I hadn't asked... | 3.2 s | once; story; clue C4; level_b |
| `M12.010` | hima | `job.delivered` id=M12 | flag:dinesh_lent | भाई, आपकी ग़लती नहीं थी। | Brother, it wasn't your fault. | 2 s | once; story; level_b |
| `M12.011` | dinesh | `job.delivered` id=M12 | flag:dinesh_lent | बस, कह दिया। अब आराम कर। | There, I've said it. Now rest. | 2 s | once; story; level_b |
| `M12.012` | aama | `job.delivered` id=M12 | flag:dinesh_lent | दिनेश की बात मन में मत रखना, बेटा। किसी की ग़लती नहीं थी। | Don't hold Dinesh's words in your heart, son. It was no one's fault. | 4.8 s | once; story |
| `M12.013` | hint | `loan.balance.changed` rs=4000 | flag:dinesh_lent | कर्ज़ बढ़ा: +₹4,000 (दिनेश ने टो का बिल भरा) | Loan up: +Rs 4,000 (Dinesh paid the tow bill) | 3.7 s | once; ui |

## M13 जौलजीबी का रास्ता / The Jauljibi Road

8 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M13.001` | joshi | `job.accepted` id=M13 | - | पिथौरागढ़ से धारचूला, चावल बारह टन। जौलजीबी में मेला है, सड़क पर भीड़ होगी। | Pithoragarh to Dharchula, twelve tonnes of rice. There's a fair at Jauljibi; the road will be crowded. | 6.2 s | once; story |
| `M13.002` | neelam | `place.near` id=jauljibi, m=3000 | - | जौलजीबी का मेला, काली और गोरी के संगम पर, भाइयो। ऊन, मसाले, और बहुत सारी बातें। | The Jauljibi fair, at the meeting of the Kali and the Gori, friends. Wool, spices, and a great deal of talk. | 6.6 s | once; story; ✔ jauljibi_fair |
| `HC.M13.001` | hint | `road.narrows.ahead` distance_m=150 | - | एक लेन की सड़क: सामने गाड़ी हो तो किनारे रुकें | Single-lane road: pull over if a vehicle comes | 3.8 s | cooldown 120 s; hint |
| `M13.003` | birbahadur | `place.entered` id=dharchula_depot | !flag:met_birbahadur | नमस्ते, ड्राइवर साहब! नदी दोनों तरफ़ की है, चाय भी। | Namaste, driver sahab! The river belongs to both sides, and so does the tea. | 4.2 s | once; story |
| `M13.004` | birbahadur | `place.entered` id=dharchula_depot | !flag:met_birbahadur | उस पार नेपाल है, इस पार भारत। बीच में बस एक पुल। | That side is Nepal, this side is India. Between us, only a bridge. | 4 s | once; story; ✔ dharchula_border |
| `M13.005` | birbahadur | `place.entered` id=dharchula_depot | !flag:met_birbahadur | आपके बाबा भी यहाँ आते थे। मीठी चाय पीते थे। | Your Baba came here too. He liked his tea sweet. | 3.6 s | once; story |
| `M13.006` | joshi | `job.delivered` id=M13 | - | धारचूला की सीमा देख ली? आगे का रास्ता और कठिन है, पर आप तैयार हैं। | Saw the border at Dharchula? The road ahead is harder, but you're ready. | 5.5 s | once; story |
| `M13.007` | aama | `job.delivered` id=M13 | - | वहाँ बहुत ठंड होगी। गरम कपड़े पहन ले। | It must be very cold there. Wear warm clothes. | 3.1 s | once; story |

## M14 मुनस्यारी की सर्दी / Munsiyari Winter

19 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M14.001` | joshi | `job.accepted` id=M14 | - | पिथौरागढ़ से मुनस्यारी, चावल बारह टन: सर्दी का राशन। बर्फ़ से पहले पहुँचना है। | Pithoragarh to Munsiyari, twelve tonnes of rice: the winter ration. It must arrive before the snow. | 6.5 s | once; story |
| `M14.002` | neelam | `job.started` id=M14 | season:winter | आज शाम चार बजे के बाद मुनस्यारी की तरफ़ बर्फ़बारी। जल्दी निकलिए, भाइयो। | Snow towards Munsiyari after four this evening. Set out early, friends. | 5.9 s | once; story |
| `M14.003` | jagdish | `place.entered` id=thal | - | आ भई। टायर बोलता है, बस सुनना आना चाहिए। | Come, friend. A tyre speaks; you only have to know how to listen. | 3.3 s | variant of "jagdish.greet" |
| `M14.004` | jagdish | `place.entered` id=thal | - | आगे मुनस्यारी तक कोई पंप नहीं। यहीं तेल भर ले। | No pump from here to Munsiyari. Fill up here. | 3.8 s | variant of "jagdish.greet"; ✔ thal_last_service |
| `M14.005` | jagdish | `place.entered` id=thal | - | हवा देख लूँ? ठंड में दबाव घटता है। | Shall I check the air? Cold lowers the pressure. | 2.8 s | variant of "jagdish.greet" |
| `M14.006` | jagdish | `place.entered` id=thal | - | चाय पी ले। गाड़ी कहीं नहीं भाग रही। | Have some tea. The truck isn't running anywhere. | 2.9 s | variant of "jagdish.greet" |
| `M14.007` | jagdish | `place.entered` id=thal | !flag:met_jagdish | तेरे बाबा के टायर मैं ही देखता था। वो कहता था: चेन साथ रख, काम आएगी। | I used to check your Baba's tyres. He said: carry the chains, they'll come in handy. | 5.7 s | once; story |
| `M14.008` | jagdish | `env.snow.first` | mission:M14:active | चेन चढ़ा दूँ? चेन के साथ धीरे: तीस से ऊपर नहीं। | Shall I fit the chains? With chains, slowly: not above thirty. | 3.9 s | once; tutorial |
| `HC.M14.001` | hint | `env.snow.first` | - | बर्फ़: चेन, नीचे का गियर, हल्का ब्रेक | Snow: chains, low gear, gentle braking | 3.1 s | once; hint |
| `HC.M14.002` | hint | `veh.wheel.spin` | weather:snow | पहिया फिसल रहा है: गैस कम करें, {key:DiffLock} दबाए रखें | Wheel spin: ease the throttle, hold {key:DiffLock} | 3.5 s | cooldown 30 s; hint |
| `M14.009` | hemwati | `place.entered` id=munsiyari_depot | !flag:met_hemwati | आप आ गए। हम चावल की राह देख रहे थे। | You've come. We were waiting for the rice. | 2.9 s | once; story |
| `M14.010` | hemwati | `place.entered` id=munsiyari_depot | !flag:met_hemwati | आपके बाबा हर जाड़े में हमारा चावल लाते थे। भाड़ा नहीं लेते थे, बस तेल का ख़र्च। | Your Baba brought our rice every winter. No freight, only the fuel cost. | 6.6 s | once; story; clue C5; level_b |
| `M14.011` | hemwati | `place.entered` id=munsiyari_depot | !flag:met_hemwati | हम कहते थे, देव जी, घर का हिसाब रखिए। वो हँसकर चाय माँग लेते। | We would say, Dev-ji, keep your household accounts. He would laugh and ask for tea. | 5.1 s | once; story; clue C5; level_b |
| `M14.012` | hemwati | `job.delivered` id=M14 | - | ये दन आपकी गाड़ी के लिए है। हमारी बुनाई है। पहाड़ की गर्मी रखेगा। | This dan is for your truck. Our weaving. It will keep the mountain's warmth. | 5.4 s | once; story; ⚑ दन |
| `M14.013` | hemwati | `place.entered` id=munsiyari_depot | flag:met_hemwati | आइए, चाय तैयार है। | Come in, the tea is ready. | 1.5 s | variant of "hemwati.greet" |
| `M14.014` | hemwati | `place.entered` id=munsiyari_depot | flag:met_hemwati | सर्दी में सफ़र? हिम्मत है आपमें। | Travelling in winter? You have courage. | 2.7 s | variant of "hemwati.greet" |
| `M14.015` | hemwati | `place.entered` id=munsiyari_depot | flag:met_hemwati | रास्ते में बर्फ़ तो नहीं मिली? | Did you meet snow on the road? | 2.5 s | variant of "hemwati.greet" |
| `M14.016` | aama | `job.delivered` id=M14 | - | मुनस्यारी तक? बाबा हर जाड़े जाते थे। अब तू भी। | To Munsiyari? Baba went every winter. And now you. | 3.8 s | once; story |
| `M14.017` | hint | `story.page.revealed` page=LB.043 | - | केबिन में नया सामान: दन | New item in the cab: the dan | 1.9 s | once; ui |

## M15 मुक्तेश्वर में बर्फ़ / Snow at Mukteshwar

14 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M15.001` | joshi | `job.accepted` id=M15 | - | काठगोदाम से मुक्तेश्वर, सीमेंट आठ टन। बर्फ़ गिरी है। चेन ले जाइए। उस्ताद पूछ रहे थे, साथ जाएँगे। | Kathgodam to Mukteshwar, eight tonnes of cement. Snow has fallen. Take the chains. Ustad asked; he will ride with you. | 8 s | once; story |
| `M15.002` | ustad | `place.entered` id=kathgodam_yard | mission:M15:active | मैं अब भी बैठ सकता हूँ। घुटना ख़राब है, नज़र नहीं। | I can still sit. The knee is bad, not the eyes. | 4.2 s | once; story |
| `HC.M15.001` | hint | `veh.chains.on` | - | चेन चढ़ाने की जगह: रुककर चेन चढ़ाएँ | Chain-up bay: stop and fit the chains | 2.9 s | once; hint |
| `M15.003` | ustad | `env.snow.start` | mission:M15:active, passenger:ustad | बर्फ़ में ब्रेक पर नहीं, पाँव उठा। इंजन से रोक, नीचे के गियर में। | In snow do not lean on the brake. Lift your foot; slow with the engine in low gear. | 5.4 s | once; tutorial |
| `M15.004` | ustad | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | रुक। एक बात है जो कहनी थी। | Stop. There's something I have to say. | 2.2 s | once; story; clue C6; level_b |
| `M15.005` | ustad | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | उस रात देव ने मुझसे कहा, चल, साथ चल। | That night Dev said to me, come, come along. | 3 s | once; story; clue C6; level_b |
| `M15.006` | ustad | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | मुझे बुखार था। कोहरा था। मैंने मना कर दिया। | I had a fever. There was fog. I said no. | 3.6 s | once; story; clue C6; level_b |
| `M15.007` | ustad | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | मैंने कहा, मत जा। वो हँसा। बोला, आधे घंटे की बात है। | I said, don't go. He laughed. He said, it's only half an hour's matter. | 4.3 s | once; story; clue C6; level_b |
| `M15.008` | ustad | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | मैं रोक सकता था। बाँह पकड़ लेता, चाबी छीन लेता। | I could have stopped him. Taken his arm. Snatched the key. | 3.9 s | once; story; clue C6; level_b |
| `M15.009` | hima | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | उस्ताद, वो नहीं रुकते। | Ustad, he wouldn't have stopped. | 1.8 s | once; story; level_b |
| `M15.010` | ustad | `veh.speed.below` kmh=5 | mission:M15:active, passenger:ustad, weather:snow, uphill:3 | ठहरा वो ऐसा ही। चल, बर्फ़ बढ़ रही है। | That's how he was. Go on, the snow is getting heavier. | 3.1 s | once; story; ⚑ ठहरा; level_b |
| `M15.011` | joshi | `job.delivered` id=M15 | - | आपको पहाड़ी और ख़तरनाक माल का अनुमोदन मिल गया है। लाइसेंस श्रेणी तीन। | You have earned the hill and hazardous endorsement. Licence class three. | 5.8 s | once; story |
| `M15.012` | hint | `stat.licence.reached` n=3 | - | लाइसेंस: पहाड़ी और ख़तरनाक माल (श्रेणी 3) | Licence: hill and hazardous (class 3) | 3.4 s | once; ui |
| `M15.013` | aama | `job.delivered` id=M15 | - | ठंड में सँभलकर रहना। उस्ताद का हाल पूछ लेना। | Take care in the cold. Ask after Ustad. | 3.7 s | once; story |

## M16 दो-पीपल मोड़ / The Peepal Bend

23 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M16.001` | neelam | `calendar.window.start` id=anniversary | time:dusk | कुमाऊँ आवाज़! आज रात पहाड़ पर कोहरा और पाला। रात के सफ़र में बहुत सावधानी, भाइयो। | Kumaon Awaaz! Tonight fog and frost on the hills. Great care on night runs, friends. | 6.8 s | once; story |
| `M16.002` | joshi | `calendar.window.start` id=anniversary | hour:20-21 | हिमांशु जी, अल्मोड़ा सहकारी भंडार में चावल और कंबल ख़त्म हैं। | Himanshu-ji, the Almora cooperative store is out of rice and blankets. | 5.1 s | once; must show (not skipped by the first skip key); story; choice |
| `M16.002b` | joshi | `calendar.window.start` id=anniversary | hour:20-21 | सत्रह टन, सुबह छह बजे तक। दुगुना भाड़ा। | Seventeen tonnes, by six in the morning. Double rate. | 3.2 s | once; must show (not skipped by the first skip key); story; choice |
| `M16.003` | hint | `story.choice.made` choice=accept | - | आज रात, 17 टन, ₹6,400 | Tonight, 17 t, Rs 6,400 | 1.8 s | ui; choice |
| `M16.004` | hint | `story.choice.made` choice=decline | - | कल सुबह, 14.5 टन, ₹3,200 | Tomorrow at dawn, 14.5 t, Rs 3,200 | 2 s | ui; choice |
| `M16.005` | joshi | `story.choice.made` choice=decline | - | ठीक है। सुबह छह बजे, चौदह टन। यही सही रास्ता है। | All right. Six in the morning, fourteen tonnes. That is the right way. | 4 s | once; story |
| `M16.006` | joshi | `story.choice.made` choice=accept | - | ठीक है। सँभलकर। | All right. Take care. | 1.2 s | once; story |
| `M16.007` | ustad | `job.started` id=M16 | mission:M16:active | मैं बैठ रहा हूँ। बोलूँगा नहीं। | I'll ride. I won't speak. | 2.5 s | once; story |
| `M16.008` | hira | `place.entered` id=kainchi_dhaba | mission:M16:active | ये देव ने दिया था। तेरे लिए। कहा था, जब हिमा गाड़ी चलाए, तब देना। | Dev gave me this. For you. He said, give it to Hima when he drives. | 5.4 s | once; must show (not skipped by the first skip key); story; clue C7 |
| `M16.009` | hira | `place.entered` id=kainchi_dhaba | mission:M16:active | मैंने खोला नहीं। ये तेरा है। | I never opened it. It is yours. | 2.3 s | once; story; clue C7 |
| `M16.010` | hint | `story.page.revealed` page=LB.080 | - | लॉगबुक: आख़िरी पन्ना मिला | Logbook: the last page found | 2.1 s | once; ui; clue C7 |
| `M16.011` | joshi | `place.left` id=kainchi_dhaba | mission:M16:active, !flag:refused_double_rate | रुक जाइए, वहीं रुक जाइए। मैं ग़लत था। | Stop. Stop right there. I was wrong. | 3.1 s | once; story; level_b |
| `M16.012` | joshi | `place.left` id=kainchi_dhaba | mission:M16:active, !flag:refused_double_rate | उस रात भी मैंने फ़ोन किया था। नेटवर्क नहीं था। | That night too I phoned. There was no network. | 3.8 s | once; story; level_b |
| `M16.013` | joshi | `job.delivered` id=M16 | flag:refused_double_rate | आप सही थे। देव सिंह जी के बाद पहली बार मैं चैन से सो पाऊँगा। | You were right. For the first time since Dev Singh-ji, I will sleep in peace. | 5 s | once; story |
| `M16.014` | joshi | `job.delivered` id=M16 | - | एक बात और। उस रात का सच मुझे आपको बताना था। माफ़ कीजिएगा। | One more thing. I owed you the truth of that night. Forgive me. | 4.8 s | once; story; level_b |
| `M16.015` | joshi | `job.delivered` id=M16 | - | दुगुने भाड़े की बात मैंने ही की थी। सत्रह टन। | It was I who offered the double rate. Seventeen tonnes. | 3.8 s | once; story; level_b |
| `M16.016` | joshi | `job.delivered` id=M16 | - | मुझे नहीं पता था कि ब्रेक पुराने थे। मैंने तौला भी नहीं। | I did not know the brakes were old. I did not even weigh it. | 4.7 s | once; story; level_b |
| `M16.017` | joshi | `job.delivered` id=M16 | - | तब से कर्ज़ का थोड़ा ब्याज मैं चुपचाप भरता रहा हूँ। आपकी आमा को मत बताइएगा। | Since then I have been quietly paying a little of the loan's interest. Please don't tell your Aama. | 6.2 s | once; story; level_b |
| `M16.018` | hima | `job.delivered` id=M16 | - | आप दोषी नहीं हैं, जोशी जी। | You are not to blame, Joshi-ji. | 2.2 s | once; story; level_b |
| `M16.019` | joshi | `job.delivered` id=M16 | - | शायद। पर मेरे रजिस्टर में अब कोई उधार नहीं बचा। | Perhaps. But in my register, no debt is left now. | 3.9 s | once; story; level_b |
| `M16.020` | aama | `job.delivered` id=M16 | - | अब तू सब जान गया। किसी का दोष नहीं था। बस रात थी। | Now you know everything. It was no one's fault. It was only the night. | 4.1 s | once; must show (not skipped by the first skip key); story |
| `M16.021` | neelam | `job.delivered` id=M16 | time:night | आज रात का गीत उन सबके नाम, जो पहाड़ पर किसी का इंतज़ार करते हैं। | Tonight's song is for everyone who waits on the mountain for someone. | 5.3 s | once; story |
| `M16.022` | hint | `loan.paid.100` | - | कर्ज़ पूरा चुक गया | The loan is fully paid | 1.5 s | once; ui |

## M17 अपना ट्रक / Own Truck

10 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M17.001` | aama | `loan.paid.100` | - | कर्ज़ उतर गया, बेटा। समिति वाले ने रसीद दे दी। आज दिया जलाया है। | The loan is paid, son. The society man gave the receipt. I lit a lamp today. | 5.3 s | once; must show (not skipped by the first skip key); story |
| `M17.002` | lohani | `story.mission.available` id=M17 | - | मैं मैडम लोहानी बोल रही हूँ। जोशी जी ने बताया, आपने कर्ज़ पूरा किया। बधाई। | This is Madam Lohani. Joshi-ji tells me you have cleared the loan. Congratulations. | 6.2 s | once; story |
| `M17.003` | lohani | `story.mission.available` id=M17 | - | ड्राइवर से मुझे दो चीज़ें चाहिए: माल पूरा, और ड्राइवर पूरा। | From a driver I want two things: the load whole, and the driver whole. | 4.9 s | once; story |
| `M17.004` | lohani | `story.mission.available` id=M17 | - | एक पुरानी याक अलग रखी है। क़िस्तों पर अपनी बना लीजिए। | I have set an older Yak aside. Make it your own, on instalments. | 4.4 s | once; story |
| `M17.005` | rafiq | `truck.garage.opened` | mission:M17:active | रफ़ीक पेंटर। बताइए, गाड़ी पर क्या लिखें? हॉर्न ओके प्लीज़? या कोई दुआ? | Rafiq the painter. What shall we write on the truck? Horn OK Please? Or a prayer? | 5.8 s | once; story |
| `M17.006` | rafiq | `truck.garage.opened` | mission:M17:active | आँख बना दूँ? बुरी नज़र से बचाती है। | Shall I paint an eye? It keeps the evil eye away. | 2.9 s | once; story |
| `M17.007` | rafiq | `truck.garage.opened` | mission:M17:active | और नाम? गाड़ी का नाम क्या रखेंगे? | And the name? What will you call the truck? | 2.8 s | once; story |
| `M17.008` | dinesh | `truck.purchased` | - | बुढ़िया की बहन आ गई। नई वाली को भी प्यार देना, भाई। | The old lady's sister has arrived. Give the new one some love too, brother. | 4.2 s | once; story |
| `M17.009` | hint | `truck.purchased` | - | अब आप अपनी गाड़ी के मालिक हैं | You now own your truck | 2.4 s | once; ui |
| `M17.010` | joshi | `truck.purchased` | - | अपनी गाड़ी पर पहले माल का पूरा भाड़ा आपका है। ऐसा ही चाहिए था। | On your own truck, the whole freight of the first load is yours. That is how it should be. | 5.2 s | once; story |

## M17B बाबा का आख़िरी माल / Baba's Last Load

13 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M17B.001` | joshi | `job.accepted` id=M17B | - | सहकारी भंडार का जाड़े का आख़िरी माल बाक़ी है: चावल और कंबल, चौदह टन। वही सड़क। आपकी गाड़ी, आपका फ़ैसला। | The cooperative's last winter stock is pending: rice and blankets, 14 tonnes. The same road. Your truck, your call. | 8.6 s | once; story |
| `M17B.002` | aama | `job.started` id=M17B | - | वही मोड़ आएगा, बेटा। सँभलकर, धीरे-धीरे। मैंने यहाँ दिया जला रखा है। | That same bend will come, son. Slow and steady. I've kept a lamp lit here. | 5.6 s | once; story |
| `M17B.003` | hira | `place.entered` id=kainchi_dhaba | mission:M17B:active | आज तू भोर में ही आ गया। चाय पी, फिर आगे। | You're here at first light today. Tea first, then on. | 3.3 s | once; story |
| `HC.M17B.001` | hint | `road.hairpin.ahead` distance_m=200 | mission:M17B:active | दो-पीपल मोड़ आगे: धीरे, गियर, हॉर्न | Do-Peepal Mod ahead: slow, gear, horn | 2.9 s | once; hint |
| `M17B.010` | dev | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:0-25 | आ गया, बेटा। | You've come, son. | 1 s | once; story |
| `M17B.011` | dev | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:0-25 | गाड़ी धीरे चलाई तूने। मैंने देखा। | You drove slowly. I saw. | 2.8 s | once; story |
| `M17B.012` | dev | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:0-25 | जो मैं नहीं मान पाया, तूने माना। यही मेरी कमाई है। | What I could not follow, you followed. That is my earning. | 4.2 s | once; story |
| `M17B.013` | dev | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:0-25 | तुझसे बहुत प्यार है, हिमा। | I love you very much, Hima. | 2.2 s | once; must show (not skipped by the first skip key); story |
| `M17B.014` | hima | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:0-25 | मैं भी, बाबा। | Me too, Baba. | 1.1 s | once; story; optional |
| `M17B.015` | dev | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:0-25 | आगे तेरी सड़क है। चल, मैं चाय पीकर आता हूँ। | The road ahead is yours. Go; I'll come after the tea. | 3.6 s | once; story |
| `M17B.016` | dev | `road.feature.entered` id=do_peepal_mod | mission:M17B:active, speed:26-200 | धीरे, बेटा... धीरे। | Slowly, son... slowly. | 1.6 s | once; story |
| `M17B.017` | joshi | `job.delivered` id=M17B | - | माल पहुँच गया। भंडार वाले कह रहे हैं, देव सिंह जी का माल आज पूरा हुआ। | The load has arrived. The store people say Dev Singh-ji's load is complete today. | 5.8 s | once; must show (not skipped by the first skip key); story |
| `M17B.018` | aama | `job.delivered` id=M17B | - | आज सुबह तेरे बाबा सपने में आए। कुछ बोले नहीं, बस मुस्कुराए। | This morning your Baba came in my dream. He said nothing, only smiled. | 4.9 s | once; must show (not skipped by the first skip key); story |

## M18 सेब का मौसम / Apple Season (Himachal)

4 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M18.001` | lohani | `job.accepted` id=M18 | - | हिमाचल में सेब का मौसम है। रिकांग पियो से शिमला, दस टन। एनएच5 पर रात की रोक है। | It is apple season in Himachal. Reckong Peo to Shimla, ten tonnes. NH5 has a night ban. | 6.6 s | once; story; design_only |
| `M18.002` | thakur | `place.entered` id=reckong_peo_yard | - | सेब नाज़ुक हैं, साहब। चढ़ाई में धीरे, उतराई में और धीरे। | The apples are delicate, sir. Slow on the climb, slower on the descent. | 4.7 s | once; story; design_only; ⚑ himachali_review |
| `M18.003` | thakur | `place.entered` id=reckong_peo_yard | - | निगुलसरी पर पहाड़ खिसकता रहता है। रेडियो सुनते रहिए। | The hillside keeps shifting at Nigulsari. Keep the radio on. | 4.3 s | once; story; design_only; ⚑ himachali_review; ✔ nigulsari_slides |
| `M18.004` | aama | `region.entered` id=himachal | - | इतनी दूर सेब ले जा रहा है? हमारे घर के आलूबुख़ारे भी याद रखना। | Taking apples so far? Remember our plums at home too. | 5.2 s | once; story; design_only |

## M19 महाकाली का पुल / Mahakali Bridge (Nepal)

5 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M19.001` | lohani | `job.accepted` id=M19 | - | टनकपुर से नेपाल, सरिया बारह टन। काग़ज़ पूरे रखिए: बिल और सीमा की पर्ची। | Tanakpur to Nepal, twelve tonnes of steel. Keep the papers complete: the bill and the border slip. | 5.9 s | once; story; design_only |
| `M19.002` | birbahadur | `region.entered` id=nepal_west | - | पुल पार हुआ तो आप हमारे मेहमान हैं। दशैं और तिहार का समय है। | Once you cross the bridge, you are our guest. It is the time of Dashain and Tihar. | 5 s | once; story; design_only; ⚑ nepali_review; ✔ dashain_tihar |
| `M19.003` | birbahadur | `road.narrows.ahead` distance_m=200 | region:nepal_west | सड़क पतली है, पर लोग भले हैं। हॉर्न दीजिए, हम रुक जाएँगे। | The road is narrow, but the people are kind. Sound the horn, we'll stop. | 4.8 s | cooldown 300 s; story; design_only; ⚑ nepali_review |
| `HC.M19.001` | hint | `road.checkpost.entered` | region:nepal_west | सीमा: काग़ज़ दिखाइए | Border: show your papers | 1.6 s | hint; design_only |
| `M19.004` | aama | `region.entered` id=nepal_west | - | नेपाल? पहाड़ों की कोई सीमा थोड़े ही होती है। सँभलकर जाना। | Nepal? Mountains have no borders, really. Take care. | 4.8 s | once; story; design_only |

## M20 आख़िरी लंबी सड़क / The Final Long Road (Ladakh)

9 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `M20.001` | lohani | `job.accepted` id=M20 | - | मनाली से लेह, चार सौ सत्ताईस किलोमीटर, तीन दिन। सबसे बड़ी चुनौती तेल का फ़ासला है। | Manali to Leh, four hundred and twenty-seven kilometres, three days. The biggest challenge is the fuel gap. | 6.8 s | once; story; design_only; ✔ manali_leh_427 |
| `HC.M20.001` | hint | `veh.altitude.above` m=3500 | - | ऊँचाई: इंजन की ताक़त घटेगी | Altitude: the engine will lose power | 2.2 s | once; hint; design_only |
| `HC.M20.002` | hint | `fuel.stop` | region:ladakh | आगे लगभग 345 कि.मी. तक पंप नहीं: टंकी भरें | No pump for about 345 km ahead: fill the tank | 3.5 s | hint; design_only; ✔ fuel_gap |
| `M20.002` | stanzin | `region.entered` id=ladakh | - | जुले, ड्राइवर साहब! चाय पिएँगे? यहाँ पहाड़ बहुत ऊँचे हैं, साँस धीरे-धीरे लीजिए। | Julley, driver sahab! Some tea? The mountains are very high here; breathe slowly. | 6.6 s | once; story; design_only; ⚑ ladakhi_review |
| `M20.003` | stanzin | `env.snow.start` | mission:M20:active, region:ladakh | दर्रा बंद है। बर्फ़ीला तूफ़ान। कल सुबह तक खुलेगा। रुकेंगे? | The pass is shut. A snowstorm. It opens by tomorrow morning. Will you wait? | 4.8 s | once; story; design_only; choice; ⚑ ladakhi_review |
| `M20.004` | stanzin | `story.choice.made` choice=wait | - | ठीक किया। पहाड़ अपना वक़्त लेता है। | Well done. The mountain takes its own time. | 2.9 s | once; story; design_only; ⚑ ladakhi_review |
| `M20.005` | stanzin | `story.choice.made` choice=push | - | ठीक है। सँभलकर। | All right. Be careful. | 1.2 s | once; story; design_only; ⚑ ladakhi_review |
| `M20.006` | hint | `story.choice.made` choice=wait | - | रात यहीं रुकें, सुबह निकलें | Stay the night, set out in the morning | 2.2 s | ui; choice; design_only |
| `M20.007` | hint | `story.choice.made` choice=push | - | अभी चलें (ख़तरा: बर्फ़, पतली हवा) | Go now (danger: snow, thin air) | 2.8 s | ui; choice; design_only |

## Epilogues (home and road), the rule on the wall, the bus hook

18 entries.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `EP.001` | aama | `story.flag.set` flag=epilogue_home | - | कर्ज़ उतर गया। अब तू अपनी गाड़ी का मालिक है। घर आकर पूजा करवा ले। | The loan is gone. Now you own your truck. Come home and have the puja done. | 5.4 s | once; must show (not skipped by the first skip key); story |
| `EP.002` | pooja | `story.flag.set` flag=epilogue_home | - | भैया, मेरा बोर्ड का रिज़ल्ट आ गया! पास! | Bhaiya, my board result is out! I passed! | 3.2 s | once; story; optional |
| `EP.003` | joshi | `story.flag.set` flag=epilogue_home | - | डिपो में आपके पिताजी के नाम की एक जगह रखी है। आपकी गाड़ी वहीं खड़ी होती है। | A place at the depot is kept in your father's name. Your truck parks there. | 6.2 s | once; story |
| `EP.004` | ustad | `story.flag.set` flag=epilogue_home | - | बस इतना: अब तू मुझसे अच्छा चलाता है। रुकना तूने सीखा, मैंने नहीं सीखा। | Just this: you drive better than I do now. You learned to stop; I never did. | 5.8 s | once; story |
| `EP.005` | neelam | `story.flag.set` flag=epilogue_home | - | कुमाऊँ आवाज़ पर आज एक ट्रक वाले भाई के नाम, जिसने अपना कर्ज़ चुकाया और अपनी गाड़ी अपने हाथ से कमाई। सलाम। | On Kumaon Awaaz today, a dedication to a truck driver who earned both his debt's end and his own truck with his own hands. Salaam. | 8.8 s | once; story |
| `EP.010` | joshi | `story.flag.set` flag=epilogue_road | - | दीवार पर चार नियम हैं। पाँचवाँ आपका होगा। क्या लिखूँ? | There are four rules on the wall. The fifth will be yours. What shall I write? | 4.4 s | once; must show (not skipped by the first skip key); story; choice |
| `EP.011` | hint | `story.choice.made` choice=rule_never_hurry | - | कभी हड़बड़ी नहीं | Never hurry | 1.3 s | ui; choice |
| `EP.012` | hint | `story.choice.made` choice=rule_alive_first | - | पहले ज़िंदा, फिर पहुँचा | Alive first, arrived second | 1.9 s | ui; choice |
| `EP.013` | hint | `story.choice.made` choice=rule_wait_morning | - | सुबह का इंतज़ार कर लो | Wait for the morning | 1.8 s | ui; choice |
| `EP.014` | hint | `story.choice.made` choice=rule_others_road | - | पहले दूसरों का रास्ता | Others' road first | 1.8 s | ui; choice |
| `EP.015` | aama | `story.flag.set` flag=epilogue_road | !flag:pushed_through_storm | रुककर चलना सीख गया तू। मुझे बस इसी की चिंता थी। | You've learned to wait on the road. That was all I worried about. | 3.9 s | once; story |
| `EP.016` | aama | `story.flag.set` flag=epilogue_road | flag:pushed_through_storm | पहुँच गया, पर मेरी साँस अटकी रही। अगली बार रुक जाना। | You got there, but my breath stayed stuck. Next time, wait. | 4.3 s | once; story |
| `EP.017` | ustad | `story.flag.set` flag=epilogue_road | - | लेह पहुँच गया? देव सिंह मुस्कुराया होगा। | You've reached Leh? Dev Singh must have smiled. | 3.3 s | once; story |
| `EP.018` | dinesh | `story.flag.set` flag=epilogue_road | - | भाई! लेह! बुढ़िया को बता दिया। वो रात भर सपने देखती रही। | Brother! Leh! I told the old lady. She dreamed all night. | 4.7 s | once; story |
| `EP.019` | lohani | `story.flag.set` flag=epilogue_road | - | केएचटी दो बसें ले रही है। अल्मोड़ा-हल्द्वानी के लिए ऐसे ड्राइवर चाहिए जो सड़क को जानते हों। | KHT is buying two buses. For Almora–Haldwani we need drivers who know the road. | 7.6 s | once; story |
| `EP.020` | bhuwan | `story.flag.set` flag=epilogue_road | - | दाज्यू, घंटी मैं बजाऊँगा। दो बार: चलो। एक बार: रुको। | Dajyu, I'll ring the bell. Twice: go. Once: stop. | 4.3 s | once; story; ⚑ दाज्यू |
| `EP.021` | pooja | `story.flag.set` flag=epilogue_road | - | भैया, बस कब चलाओगे? | Bhaiya, when will you drive a bus? | 1.6 s | once; story; optional |
| `EP.022` | hint | `story.flag.set` flag=epilogue_road | - | बस का करियर: जल्द आ रहा है | Bus career: coming soon | 2.2 s | once; ui |

## Phone and message pools (Aama, Pooja, Dinesh, Joshi-ji, Madam Lohani)

They arrive by time of day, weather, progress and festival. Cooldowns keep a message from repeating; the loan milestones play once.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `PL.aama.001` | aama | `env.time.at` hhmm=0630 | time:day | सुबह हो गई? चाय पी ली? | Is it morning there? Have you had tea? | 1.8 s | variant of "am.morning"; cooldown 3600 s |
| `PL.aama.002` | aama | `env.time.at` hhmm=0630 | time:day | उठ गया? कुछ खा लेना, भूखे पेट मत चलाना। | Up already? Eat something; don't drive hungry. | 3.2 s | variant of "am.morning"; cooldown 3600 s |
| `PL.aama.003` | aama | `env.time.at` hhmm=0630 | time:day | आज सड़क पर सँभलकर, बेटा। | Go carefully on the road today, son. | 2 s | variant of "am.morning"; cooldown 3600 s |
| `PL.aama.004` | aama | `env.time.at` hhmm=0630 | time:day | फ़ोन चार्ज है न? रास्ते में बंद मत होने देना। | Is your phone charged? Don't let it die on the road. | 3.8 s | variant of "am.morning"; cooldown 3600 s |
| `PL.aama.010` | aama | `env.rain.start` | region:kumaon | यहाँ आज बारिश बहुत है। रुक जा कहीं। | It's raining hard here today. Stop somewhere. | 2.9 s | variant of "am.rain"; cooldown 3600 s |
| `PL.aama.011` | aama | `env.rain.start` | region:kumaon | सुना है, रास्ते बंद हो रहे हैं। किसी सुरक्षित जगह रुकना। | I hear roads are closing. Stop at a safe place. | 4.7 s | variant of "am.rain"; cooldown 3600 s |
| `PL.aama.012` | aama | `env.rain.start` | region:kumaon | गाड़ी के शीशे साफ़ रखना। भीग गया हो तो कपड़े बदल लेना। | Keep the glass clean. If you're wet, change your clothes. | 4.5 s | variant of "am.rain"; cooldown 3600 s |
| `PL.aama.020` | aama | `env.snow.start` | - | यहाँ बर्फ़ पड़ी है। सड़क पर पाला होगा। सँभलकर। | Snow has fallen here. There will be frost on the road. Be careful. | 3.8 s | variant of "am.snow"; cooldown 3600 s |
| `PL.aama.021` | aama | `env.snow.start` | - | गरम कपड़े रख लिए हैं न? कंबल गाड़ी में डाल लेना। | Did you pack warm clothes? Put a blanket in the truck. | 4 s | variant of "am.snow"; cooldown 3600 s |
| `PL.aama.022` | aama | `env.snow.start` | - | बर्फ़ में रास्ता बंद हो जाए तो गाड़ी में ही रुकना, बाहर पैदल मत निकलना। | If the road closes in snow, stay inside the truck; don't walk out. | 5.9 s | variant of "am.snow"; cooldown 3600 s |
| `PL.aama.030` | aama | `env.lights.on` | time:night, hour:22-04 | इतनी रात तक? अब रुक जा। सुबह चलना। | Still driving so late? Stop now. Go in the morning. | 2.8 s | variant of "am.night"; cooldown 7200 s |
| `PL.aama.031` | aama | `env.lights.on` | time:night, hour:22-04 | रात का रास्ता अच्छा नहीं होता, बेटा। किसी ढाबे पर रुक जा। | The night road is not good, son. Stop at a dhaba. | 4.8 s | variant of "am.night"; cooldown 7200 s |
| `PL.aama.032` | aama | `env.lights.on` | time:night, hour:22-04 | तेरे बाबा भी रात को चलते थे। मुझे नींद नहीं आती थी। | Your Baba drove at night too. I couldn't sleep. | 4.2 s | variant of "am.night"; cooldown 7200 s; story |
| `PL.aama.040` | aama | `job.delivered` id=any | stat:deliveries>=5 | पैसे पहुँचे। समिति वाला ख़ुश है। | The money has reached. The society man is pleased. | 2.7 s | variant of "am.progress"; cooldown 3600 s |
| `PL.aama.041` | aama | `job.delivered` id=any | stat:deliveries>=5 | आज दूध वाली ने तेरी तारीफ़ की। रेडियो पर नाम आया था। | The milk-woman praised you today. Your name came on the radio. | 4.3 s | variant of "am.progress"; cooldown 3600 s |
| `PL.aama.042` | aama | `job.delivered` id=any | stat:deliveries>=5 | आज तेरी पसंद की दाल बनाई है। जल्दी घर आ। | I made your favourite dal today. Come home soon. | 3.3 s | variant of "am.progress"; cooldown 3600 s |
| `PL.aama.050` | aama | `loan.paid.50` | - | आधा हो गया। बाबा देखते होंगे। | Half is done. Baba must be watching. | 2.4 s | once; story |
| `PL.aama.051` | aama | `loan.paid.75` | - | एक चौथाई बचा है। बस थोड़ा और, बेटा। | A quarter is left. Just a little more, son. | 2.9 s | once; story |
| `PL.aama.060` | aama | `calendar.date` mmdd=0716 | - | आज हरेला है। मैंने तेरे नाम का हरेला काटकर रखा है। आएगा तो सिर पर रखूँगी। | It's Harela today. I've cut a bunch in your name. When you come I'll place it on your head. | 6.1 s | ✔ harela; ⚑ हरेला; ◐ head_custom |
| `PL.aama.061` | aama | `calendar.date` mmdd=0314 | - | आज फूलदेई है। बच्चे फूल रख गए। तेरे लिए भी थोड़े रखे हैं। | It's Phool Dei today. The children left flowers. I've kept some for you too. | 4.8 s | ✔ phool_dei |
| `PL.aama.062` | aama | `calendar.date` mmdd=0114 | - | घुघुते बनाए हैं। कौवों को खिलाए और तेरे लिए भी रखे हैं। | I made the ghughutia. Fed the crows, and kept some for you. | 4.6 s | ✔ ghughutia; ⚑ घुघुते |
| `PL.pooja.001` | pooja | `job.delivered` id=any | stat:deliveries>=8 | भैया, फ़ोन उठाओ! मुझे गणित समझ नहीं आ रहा। | Bhaiya, pick up! I can't understand my maths. | 3.5 s | variant of "pj.msg"; cooldown 7200 s; optional |
| `PL.pooja.002` | pooja | `job.delivered` id=any | stat:deliveries>=8 | आज स्कूल में सबने पूछा, तुम्हारा भाई ट्रक वाला है? मैंने कहा हाँ, सबसे अच्छा। | At school today everyone asked, your brother is a truck driver? I said yes, the best. | 6.4 s | variant of "pj.msg"; cooldown 7200 s; optional |
| `PL.pooja.003` | pooja | `job.delivered` id=any | stat:deliveries>=8 | रेडियो पर तुम्हारा नाम आया! आमा रो पड़ीं... अच्छे वाले आँसू। | Your name came on the radio! Aama cried... the good kind of tears. | 5 s | variant of "pj.msg"; cooldown 7200 s; optional |
| `PL.dinesh.001` | dinesh | `env.time.at` hhmm=0700 | time:day | बुढ़िया का तेल देख लिया? सुबह ठंडे इंजन में देखना। | Did you check the old lady's oil? Check it with the engine cold, in the morning. | 4.2 s | variant of "dn.msg"; cooldown 7200 s |
| `PL.dinesh.002` | dinesh | `env.time.at` hhmm=0700 | time:day | टायर का दबाव देखा? गरम टायर में नहीं, ठंडे में नापना। | Did you check the tyre pressure? Measure cold, not on a hot tyre. | 4.4 s | variant of "dn.msg"; cooldown 7200 s |
| `PL.dinesh.003` | dinesh | `env.time.at` hhmm=0700 | time:day | वर्कशॉप में नए ब्रेक पैड आ गए। जब आए, लगवा लेना। | New brake pads have come to the workshop. Get them fitted when you come. | 4 s | variant of "dn.msg"; cooldown 7200 s |
| `PL.dinesh.004` | dinesh | `env.time.at` hhmm=0700 | time:day | इंजन की आवाज़ में कुछ बदला लगे तो बता देना, भाई। देर मत करना। | If the engine sounds different, tell me, brother. Don't wait. | 5.1 s | variant of "dn.msg"; cooldown 7200 s |
| `PL.dinesh.005` | dinesh | `job.delivered` id=any | stat:deliveries>=6 | आज मंडी में बहुत भीड़। आ जा तो चाय मेरी तरफ़ से। | The mandi is very crowded today. Come by, the tea is on me. | 4 s | variant of "dn.msg"; cooldown 7200 s |
| `PL.dinesh.006` | dinesh | `veh.brake.temp.warn` c=250 | !mission:M02:active | ब्रेक गरम हो गए? ड्रम ठंडे होने के बाद ही खोलना। हाथ मत लगाना। | Did the brakes get hot? Open the drums only after they cool. Don't touch them. | 5.2 s | cooldown 3600 s |
| `PL.joshi.001` | joshi | `job.board.opened` | stat:deliveries>=3 | आज के माल की सूची बन गई है। देख लीजिएगा। | Today's cargo list is ready. Have a look. | 3.3 s | variant of "jo.msg"; cooldown 7200 s |
| `PL.joshi.002` | joshi | `job.board.opened` | stat:deliveries>=3 | नियम तीन याद रखिए: ब्रेक जाँचे बिना चढ़ाई नहीं। | Remember rule three: no climb without a brake check. | 3.9 s | variant of "jo.msg"; cooldown 7200 s |
| `PL.joshi.003` | joshi | `job.board.opened` | stat:deliveries>=3 | वक़्त का हिसाब मैं रखता हूँ। आप बस सड़क सँभालिए। | I keep the clock. You just keep the road. | 4 s | variant of "jo.msg"; cooldown 7200 s |
| `PL.joshi.004` | joshi | `job.board.opened` | stat:deliveries>=3 | आप पर भरोसा है। इसीलिए सबसे कठिन सड़कें आपको देता हूँ। | I trust you. That's why I give you the hardest roads. | 4.5 s | variant of "jo.msg"; cooldown 7200 s |
| `PL.joshi.005` | joshi | `job.late` id=any | - | देर हो गई तो चिंता नहीं। रास्ता खुला था या नहीं, यही देखता हूँ। | No worry if you're late. I only look at whether the road was open. | 5.2 s | cooldown 3600 s; story |
| `PL.lohani.001` | lohani | `stat.deliveries.reached` n=25 | - | पच्चीस डिलीवरी हो गईं। कंपनी की तरफ़ से बधाई। — सुलोचना लोहानी | Twenty-five deliveries done. Congratulations from the company. — Sulochana Lohani | 5.2 s | once; story |
| `PL.lohani.002` | lohani | `stat.deliveries.reached` n=50 | - | पचास डिलीवरी, और एक भी माल ख़राब नहीं। ऐसे ड्राइवर कम हैं। | Fifty deliveries, and not one load damaged. Drivers like that are rare. | 4.8 s | once; story |

## Roadside faces and Ustad's call-ins (pools)

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `PL.ustad.001` | ustad | `veh.brake.temp.warn` c=250 | difficulty:learn, !mission:M02:active | ब्रेक पर पाँव रखा है, कान कहाँ हैं? इंजन से रोक। | Your foot is on the brake: where are your ears? Slow down with the engine. | 4 s | variant of "us.callin"; cooldown 900 s; tutorial |
| `PL.ustad.002` | ustad | `veh.brake.temp.warn` c=250 | difficulty:learn, !mission:M02:active | सुन, मोड़ से पहले गियर। मोड़ पर नहीं। | Listen: gear before the bend. Not in the bend. | 3.1 s | variant of "us.callin"; cooldown 900 s; tutorial |
| `PL.ustad.003` | ustad | `veh.wheel.locked` | difficulty:learn | पहिया जाम हुआ तो गाड़ी मोड़ पर नहीं मुड़ती। पाँव ढीला कर। | A locked wheel won't turn the bend. Ease your foot. | 4.8 s | variant of "us.callin"; cooldown 900 s; tutorial |
| `PL.ustad.004` | ustad | `veh.rpm.lugging` | difficulty:learn | इंजन घिसट रहा है। नीचे का गियर, फिर गैस। | The engine is dragging. Lower gear, then throttle. | 3.3 s | variant of "us.callin"; cooldown 900 s; tutorial |
| `PL.bhuwan.001` | bhuwan | `traffic.bus.yield.request` | flag:tutorial_done | दाज्यू! आज नहीं रुकना? चलो, मैं निकलता हूँ। | Dajyu! Not stopping today? Fine, I'll go through. | 3.6 s | variant of "bh.greet"; cooldown 600 s; ⚑ दाज्यू |
| `PL.bhuwan.002` | bhuwan | `traffic.bus.yield.request` | flag:tutorial_done | पहले आप, दाज्यू। चढ़ने वाले को पहले। | After you, dajyu. The one climbing goes first. | 3 s | variant of "bh.greet"; cooldown 600 s; ⚑ दाज्यू |
| `PL.bhuwan.003` | bhuwan | `traffic.bus.passed` | flag:tutorial_done | शुक्रिया, दाज्यू! चाय पर मिलते हैं। | Thank you, dajyu! We'll meet over tea. | 2.9 s | variant of "bh.greet"; cooldown 600 s; ⚑ दाज्यू |
| `PL.bhuwan.004` | bhuwan | `traffic.bus.passed` | flag:tutorial_done, !flag:bhuwan_horn_told | तुम्हारे बाबा का हॉर्न मैं दूर से पहचानता था। तुम्हारा भी वैसा ही है। | I knew your Baba's horn from far away. Yours sounds the same. | 5.8 s | once; story; ⚑ दाज्यू |

## Radio: Kumaon Awaaz FM and the other regions (pool)

Host: Neelam Didi. Items by time slot (`env.time.at`), weather, place and calendar. Regional items are drafts. The jingle items carry no music: no existing song is used; a Kumaoni tune is hummed or composed for the game.

| ID | Speaker | Trigger | Conditions | Hindi (text_hi) | English subtitle (text_en) | Length | Notes |
|---|---|---|---|---|---|---|---|
| `RD.001` | neelam | `env.time.at` hhmm=0600 | region:kumaon | कुमाऊँ आवाज़! पहाड़ की अपनी आवाज़। | Kumaon Awaaz! The mountain's own voice. | 2.8 s | variant of "rd.open"; cooldown 900 s |
| `RD.002` | neelam | `env.time.at` hhmm=0600 | region:kumaon | नमस्कार, पहाड़ वालो! कुमाऊँ आवाज़ पर आपका स्वागत है। | Namaskar, hill folk! Welcome to Kumaon Awaaz. | 4.3 s | variant of "rd.open"; cooldown 900 s |
| `RD.003` | neelam | `env.time.at` hhmm=0600 | region:kumaon | सुनते रहिए कुमाऊँ आवाज़। रास्ता लंबा है, साथ हम हैं। | Keep listening to Kumaon Awaaz. The road is long; we are with you. | 4.3 s | variant of "rd.open"; cooldown 900 s |
| `RD.004` | neelam | `env.time.at` hhmm=0600 | region:kumaon | कुमाऊँ आवाज़: सड़क समाचार और पहाड़ के गीत। | Kumaon Awaaz: road news and mountain songs. | 3.5 s | variant of "rd.open"; cooldown 900 s |
| `RD.010` | neelam | `env.time.at` hhmm=0700 | season:summer | सुबह की ख़बर: हल्द्वानी में गर्मी तेज़, नैनीताल में सुहावना। चढ़ने वाले पानी साथ रखें। | Morning report: Haldwani is hot, Nainital pleasant. If you're climbing, carry water. | 7.2 s | variant of "rd.weather.summer"; cooldown 1800 s |
| `RD.011` | neelam | `env.time.at` hhmm=0700 | season:summer | गर्मी का मौसम है, भाइयो। टायर का दबाव सुबह ठंडे में देखिए, दोपहर में नहीं। | It's the hot season, friends. Check tyre pressure in the cool morning, not at noon. | 6.2 s | variant of "rd.weather.summer"; cooldown 1800 s |
| `RD.012` | neelam | `env.time.at` hhmm=0700 | season:monsoon | पहाड़ों में आज भी बारिश। नदियाँ उफान पर, पुलों पर सावधानी रखिए। | Rain in the hills again today. Rivers are high; take care on the bridges. | 5.2 s | variant of "rd.weather.monsoon"; cooldown 1800 s |
| `RD.013` | neelam | `env.time.at` hhmm=0700 | season:monsoon | बादल घने हैं। भूस्खलन वाली जगहों पर रुकिए मत, पर जल्दबाज़ी भी नहीं। | The clouds are heavy. Don't stop at slide-prone spots, but don't hurry either. | 5.6 s | variant of "rd.weather.monsoon"; cooldown 1800 s |
| `RD.014` | neelam | `env.time.at` hhmm=0700 | season:monsoon | आज बारिश के बाद घाटी में कोहरा उतरेगा। हेडलाइट जलाकर चलिए। | After the rain, fog will settle in the valleys today. Drive with your headlights on. | 4.8 s | variant of "rd.weather.monsoon"; cooldown 1800 s |
| `RD.015` | neelam | `env.time.at` hhmm=0700 | season:autumn | साफ़ आसमान, ठंडी सुबह। साल की सबसे अच्छी सड़क का मौसम है, भाइयो। | A clear sky, a cold morning. This is the best road season of the year, friends. | 5.3 s | variant of "rd.weather.autumn"; cooldown 1800 s |
| `RD.016` | neelam | `env.time.at` hhmm=0700 | season:autumn | दूर बर्फ़ की चोटियाँ साफ़ दिख रही हैं। नज़ारा देखिए, पर नज़र सड़क पर रखिए। | The snow peaks are clear in the distance. Enjoy the view, but keep your eyes on the road. | 6.2 s | variant of "rd.weather.autumn"; cooldown 1800 s |
| `RD.017` | neelam | `env.time.at` hhmm=0700 | season:winter | तापमान शून्य के पास। पाला, और छाया वाले मोड़ों पर बर्फ़। चेन साथ रखिए। | Temperature near zero. Frost, and ice on shaded bends. Carry your chains. | 5.8 s | variant of "rd.weather.winter"; cooldown 1800 s |
| `RD.018` | neelam | `env.time.at` hhmm=0700 | season:winter | सर्दी में पुल के ऊपर बर्फ़ पहले जमती है, भाइयो। पुल पर ब्रेक नहीं। | In winter ice forms first on a bridge deck, friends. No braking on a bridge. | 5.5 s | variant of "rd.weather.winter"; cooldown 1800 s |
| `RD.019` | neelam | `env.time.at` hhmm=0700 | season:spring | बुरांश खिले हैं, भाइयो। जंगलों में आग का मौसम भी है। चिंगारी मत छोड़िए। | The buransh is in bloom, friends. It's also forest-fire season. Leave no spark. | 5.9 s | variant of "rd.weather.spring"; cooldown 1800 s; ◐ buransh_fire_season |
| `RD.020` | neelam | `env.fog.forms` | region:kumaon | सावधान: कोहरा उतर रहा है। हेडलाइट जलाएँ, गति कम रखें। | Caution: fog is coming down. Lights on, speed down. | 4.4 s | variant of "rd.fog"; cooldown 900 s |
| `RD.021` | neelam | `env.fog.forms` | region:kumaon | घाटी में कोहरा है। मोड़ पर हॉर्न या फ़्लैश दीजिए, सामने वाले को बताइए। | There's fog in the valley. At bends use the horn or a flash; tell whoever is coming. | 5.8 s | variant of "rd.fog"; cooldown 900 s |
| `RD.022` | neelam | `env.fog.forms` | region:kumaon | कोहरे में साथ चलने वाली गाड़ी से दूरी रखिए। आगे वाले की पीछे की बत्ती देखकर मत भागिए। | In fog keep your distance. Don't chase the tail-lights of the vehicle ahead. | 7.1 s | variant of "rd.fog"; cooldown 900 s |
| `RD.023` | neelam | `env.rain.start` | region:kumaon | लीजिए, बारिश शुरू। सड़क गीली, ब्रेक देर से, दूरी दुगुनी। | And here is the rain. Wet road, later brakes, double the distance. | 4.7 s | variant of "rd.rain"; cooldown 900 s |
| `RD.024` | neelam | `env.rain.start` | region:kumaon | बारिश शुरू हो गई। छाता नहीं, गाड़ी की रफ़्तार कम कीजिए। | The rain has begun. Not an umbrella: slow the truck down. | 4.6 s | variant of "rd.rain"; cooldown 900 s |
| `RD.025` | neelam | `env.rain.start` | region:kumaon | बादल बरस पड़े। पहाड़ को पानी चाहिए था, सड़क को सब्र। | The clouds have opened. The mountain needed water; the road needs patience. | 4.3 s | variant of "rd.rain"; cooldown 900 s |
| `RD.026` | neelam | `env.snow.start` | region:kumaon | ऊपर पहाड़ों में बर्फ़ गिर रही है। चेन चढ़ाइए, धीरे चलिए। | Snow is falling in the high hills. Fit your chains, drive slowly. | 4.7 s | variant of "rd.snow"; cooldown 900 s |
| `RD.027` | neelam | `env.snow.start` | region:kumaon | बर्फ़ में सबसे बड़ा दुश्मन है हड़बड़ी। नीचे का गियर, हल्का पाँव। | In snow the worst enemy is hurry. Low gear, a light foot. | 5.3 s | variant of "rd.snow"; cooldown 900 s |
| `RD.030` | neelam | `place.near` id=bhowali_market, m=3000 | month:05 | भवाली के पास हल्का जाम। पर्यटक गाड़ियाँ ज़्यादा हैं। धैर्य रखिए। | A slight jam near Bhowali. Many tourist cars. Keep your patience. | 5.3 s | variant of "rd.news.bhowali"; cooldown 1800 s |
| `RD.031` | neelam | `place.near` id=bhowali_market, m=3000 | month:06 | भवाली चौराहे पर गाड़ियाँ रेंग रही हैं। नैनीताल की ओर जाने वाले थोड़ा रुकें। | Vehicles are crawling at the Bhowali crossing. Those bound for Nainital, wait a little. | 6.2 s | variant of "rd.news.bhowali"; cooldown 1800 s |
| `RD.032` | neelam | `place.near` id=kathgodam_yard, m=3000 | time:dawn | काठगोदाम के गोदाम पर ट्रकों की लाइन लगी है। सुबह जल्दी निकलिए, भाइयो। | A queue of trucks at the Kathgodam yard. Set out early, friends. | 5.8 s |  |
| `RD.033` | neelam | `place.near` id=ranikhet_stores, m=4000 | - | रानीखेत रोड पर सेना का काफ़िला निकलेगा। ओवरटेक नहीं, भाइयो। | An army convoy will pass on the Ranikhet road. No overtaking, friends. | 4.9 s |  |
| `RD.034` | neelam | `road.sign.landslide_zone.passed` | season:monsoon | खैरना के पास सड़क पर पत्थर गिरे हैं। रास्ता खुला है, पर धीरे चलिए। | Stones have fallen on the road near Khairna. It is open, but go slowly. | 5.5 s |  |
| `RD.035` | neelam | `road.closure.cleared` id=bageshwar_almora_slide | - | बागेश्वर-अल्मोड़ा सड़क खुल गई है। सड़क वालों को सलाम। | The Bageshwar–Almora road has reopened. Salaam to the road crews. | 4.4 s |  |
| `RD.036` | neelam | `road.gate.hold` minutes=20 | - | पिथौरागढ़ रोड पर गेट हर आधे घंटे में खुलता है। इंतज़ार में चाय पी लीजिए। | On the Pithoragarh road the gate opens every half hour. Have tea while you wait. | 6 s | ✔ gate_windows |
| `RD.037` | neelam | `env.time.at` hhmm=1300 | weather:fog | सावधान: आज दोपहर बाद कोहरा। हेडलाइट जलाकर चलें। | Caution: fog this afternoon. Drive with your headlights on. | 3.9 s |  |
| `RD.040` | neelam | `calendar.date` mmdd=0314 | - | फूलदेई की सुबह! बच्चे दहलीज़ पर फूल रख रहे हैं। घर-घर ख़ुशहाली। | It's Phool Dei morning! Children are placing flowers on the doorsteps. Joy in every home. | 5.2 s | ✔ phool_dei; ⚑ फूलदेई |
| `RD.041` | neelam | `calendar.date` mmdd=0615 | - | कैंची धाम स्थापना दिवस। दर्शन के लिए लाखों लोग। कृपया शटल का इस्तेमाल करें। | Kainchi Dham foundation day. Lakhs of people are coming for darshan. Please use the shuttles. | 6.2 s | ✔ kainchi_fair |
| `RD.042` | neelam | `calendar.date` mmdd=0716 | - | हरेला की शुभकामनाएँ! हरी पत्तियाँ, हरी ख़ुशहाली। भीमताल में मेला है, सोलह से इक्कीस जुलाई। | Happy Harela! Green shoots, green prosperity. The Bhimtal fair runs from 16 to 21 July. | 7.5 s | ✔ harela_bhimtal; ⚑ हरेला |
| `RD.043` | neelam | `calendar.date` mmdd=0905 | - | नंदा देवी मेला: अल्मोड़ा और नैनीताल में डोला निकलेगा। सड़क पर भीड़ रहेगी, भाइयो। | Nanda Devi fair: the palanquin procession will go through Almora and Nainital. The roads will be crowded, friends. | 6.7 s | ✔ nanda_devi_mela |
| `RD.044` | neelam | `calendar.date` mmdd=0820 | - | पिथौरागढ़ के कुमौड़ में हिलजात्रा! मुखौटों में खेती और पशुपालन का खेल। भाद्रपद का रंग। | Hilljatra in Kumaur village, Pithoragarh! A masquerade of farming and herding. The colour of Bhadra. | 7.2 s | ✔ hilljatra |
| `RD.045` | neelam | `calendar.date` mmdd=1020 | - | दिवाली आ रही है। बाज़ार भरे हैं। गाड़ियाँ धीरे, भाइयो। | Diwali is coming. The markets are full. Drive slowly, friends. | 4.5 s |  |
| `RD.046` | neelam | `calendar.date` mmdd=1114 | - | जौलजीबी मेला शुरू हो गया! ऊन, मसाले, और पुराने साथी। काली और गोरी के संगम पर मिलिए। | The Jauljibi fair has begun! Wool, spices, and old friends. Meet at the confluence of the Kali and the Gori. | 6.9 s | ✔ jauljibi_fair |
| `RD.047` | neelam | `calendar.date` mmdd=0114 | - | उत्तरायणी की बधाई! बागेश्वर में मेला। बच्चे घुघुतों की माला पहन रहे हैं, कौवों को खिला रहे हैं। | Happy Uttarayani! The fair in Bageshwar. Children are wearing the ghughutia garlands and feeding the crows. | 7.9 s | ✔ uttarayani; ⚑ घुघुते |
| `RD.050` | neelam | `job.delivered` id=any | stat:deliveries>=5 | आज के गीत ट्रक वाले भाइयों के नाम, जो आज घाट पर हैं। | Today's songs are for the truck brothers who are on the ghat today. | 4.3 s | variant of "rd.dedic"; cooldown 3600 s |
| `RD.051` | neelam | `job.delivered` id=any | stat:deliveries>=10 | {town} के {driver} के नाम, जिसने आज फिर माल पहुँचाया। सलाम! | A dedication to {driver} of {town}, who delivered the load again today. Salaam! | 3.8 s | variant of "rd.dedic"; cooldown 3600 s |
| `RD.052` | neelam | `env.sunset` | hour:21-23 | रात के राही, तुम्हारे लिए ये धुन। | For the night travellers, this tune. | 2.8 s | variant of "rd.dedic"; cooldown 3600 s |
| `RD.053` | neelam | `job.delivered` id=any | time:night | और उनके नाम भी, जिनका घर इंतज़ार कर रहा है। | And for those whose homes are waiting. | 3.6 s | variant of "rd.dedic"; cooldown 3600 s |
| `RD.060` | neelam | `env.time.at` hhmm=1000 | - | सड़क की सीख: ढलान पर इंजन से रोकिए, ब्रेक से नहीं। | Road lesson: on a slope, slow down with the engine, not the brakes. | 4.2 s | variant of "rd.lesson"; cooldown 1800 s |
| `RD.061` | neelam | `env.time.at` hhmm=1000 | - | सड़क की सीख: मोड़ पर हॉर्न दीजिए, सामने वाले को पता चले। | Road lesson: sound the horn at a bend so the other driver knows. | 4.7 s | variant of "rd.lesson"; cooldown 1800 s |
| `RD.062` | neelam | `env.time.at` hhmm=1000 | - | सड़क की सीख: चढ़ने वाली गाड़ी को पहले रास्ता। | Road lesson: the vehicle going uphill gets the road first. | 3.8 s | variant of "rd.lesson"; cooldown 1800 s |
| `RD.063` | neelam | `env.time.at` hhmm=1000 | - | सड़क की सीख: थकान आए तो रुक जाइए। मंज़िल कहीं नहीं भागती। | Road lesson: if you grow tired, stop. The destination isn't running anywhere. | 4.8 s | variant of "rd.lesson"; cooldown 1800 s |
| `RD.064` | neelam | `env.time.at` hhmm=1000 | - | सड़क की सीख: कोहरे में सड़क की बाईं लकीर का साथ पकड़िए। | Road lesson: in fog, follow the left edge line of the road. | 4.6 s | variant of "rd.lesson"; cooldown 1800 s |
| `RD.070` | radio | `region.entered` id=himachal | - | सेब का मौसम है। एनएच 5 पर ट्रकों की कतार, निगुलसरी के पास सावधान। | It is apple season. A queue of trucks on NH5; take care near Nigulsari. | 5.4 s | variant of "rd.region.hp"; cooldown 1800 s; design_only; ⚑ himachali_review; ✔ apple_nh5 |
| `RD.071` | radio | `region.entered` id=himachal | - | रात आठ बजे से सुबह पाँच बजे तक निगुलसरी पर रास्ता बंद रहेगा। | From 20:00 to 05:00 the road at Nigulsari stays closed. | 5 s | variant of "rd.region.hp"; cooldown 1800 s; design_only; ⚑ himachali_review; ✔ night_ban |
| `RD.072` | radio | `region.entered` id=nepal_west | - | दशैं की शुभकामनाएँ! सीमा पर भीड़, काग़ज़ साथ रखिए। | Happy Dashain! Crowds at the border; keep your papers with you. | 4.2 s | variant of "rd.region.np"; cooldown 1800 s; design_only; ⚑ nepali_review; ✔ dashain |
| `RD.073` | radio | `region.entered` id=nepal_west | - | तिहार में घर-घर दीये जलते हैं। सड़क पर धीरे, बच्चे खेल रहे हैं। | In Tihar every house burns lamps. Slow on the road; children are playing. | 5.2 s | variant of "rd.region.np"; cooldown 1800 s; design_only; ⚑ nepali_review; ✔ tihar |
| `RD.074` | radio | `region.entered` id=ladakh | - | मनाली-लेह सड़क खुली है। तेल का फ़ासला लंबा है। टंकी भरकर चलिए। | The Manali–Leh road is open. The fuel gap is long. Set out with a full tank. | 5.2 s | variant of "rd.region.lk"; cooldown 1800 s; design_only; ⚑ ladakhi_review; ✔ manali_leh |
| `RD.075` | radio | `region.entered` id=ladakh | - | ऊँचाई पर साँस हल्की चलती है। गाड़ी की साँस भी। धीरे-धीरे चढ़िए। | At altitude your breath runs light, and so does the truck's. Climb slowly. | 5.2 s | variant of "rd.region.lk"; cooldown 1800 s; design_only; ⚑ ladakhi_review |
| `RD.080` | neelam | `env.time.at` hhmm=0700 | season:winter | सर्दी की सुबह: पहले घंटे में सड़क सबसे फिसलन भरी होती है। सूरज चढ़ने तक धीरे। | Winter morning: the first hour is the slipperiest. Go slowly until the sun is up. | 6.4 s | variant of "rd.weather.winter"; cooldown 1800 s |
| `RD.081` | neelam | `env.time.at` hhmm=0700 | season:spring | फूलों का मौसम, भाइयो। सड़क किनारे बुरांश और पर्यटकों की भीड़। हॉर्न कम, नज़र ज़्यादा। | Flower season, friends. Buransh by the roadside and crowds of tourists. Less horn, more watching. | 7.1 s | variant of "rd.weather.spring"; cooldown 1800 s; ◐ buransh |
| `RD.082` | neelam | `env.time.at` hhmm=0700 | season:spring | बसंत की सुबह सुहावनी है। पर पहाड़ पर आग का मौसम भी है, खिड़की से जलती चीज़ मत फेंकिए। | A lovely spring morning. But it's fire season on the hills: throw nothing burning from the window. | 7.1 s | variant of "rd.weather.spring"; cooldown 1800 s; ◐ fire_season |
| `RD.083` | neelam | `env.time.at` hhmm=0700 | season:summer | मैदान में लू, पहाड़ में ठंडी हवा। चढ़ते-चढ़ते कपड़े बदलने पड़ेंगे। | Hot wind on the plains, cool air in the hills. You'll be changing clothes as you climb. | 5.5 s | variant of "rd.weather.summer"; cooldown 1800 s |
| `RD.084` | neelam | `env.time.at` hhmm=0700 | season:autumn | त्योहारों का मौसम आ रहा है। बाज़ार भरे, सड़कें भरी। समय से निकलिए। | The festival season is coming. Full markets, full roads. Leave in good time. | 5.5 s | variant of "rd.weather.autumn"; cooldown 1800 s |
| `RD.085` | neelam | `env.snow.start` | region:kumaon | बर्फ़ के बाद पाला: पुल और छाँव वाले मोड़ पर सबसे पहले जमता है। | After snow, frost: it freezes first on bridges and shaded bends. | 5.2 s | variant of "rd.snow"; cooldown 900 s |
| `RD.086` | neelam | `place.near` id=bhowali_market, m=3000 | month:06 | भवाली से नैनीताल की तरफ़ गाड़ियाँ धीरे चल रही हैं। पहले पहुँचने की ज़िद छोड़िए। | Traffic is slow from Bhowali towards Nainital. Give up the urge to arrive first. | 6.6 s | variant of "rd.news.bhowali"; cooldown 1800 s |
| `RD.087` | radio | `region.entered` id=himachal | - | सेब की पेटियाँ भरकर ट्रक निकल रहे हैं। उतराई पर सबसे ज़्यादा सावधानी रखिए। | Trucks are leaving loaded with apple boxes. Take most care on the descents. | 6.2 s | variant of "rd.region.hp"; cooldown 1800 s; design_only; ⚑ himachali_review |
| `RD.088` | radio | `region.entered` id=nepal_west | - | सीमा पार का बाज़ार सजा है। भीड़ में पैदल चलने वालों को पहले जाने दें। | The market across the border is dressed up. In the crowd, let walkers go first. | 5.8 s | variant of "rd.region.np"; cooldown 1800 s; design_only; ⚑ nepali_review |
| `RD.089` | radio | `region.entered` id=ladakh | - | आज दर्रे पर तेज़ हवा है। ख़ाली ट्रक को पकड़कर चलाइए। | Strong wind on the pass today. Hold an empty truck steady. | 4.3 s | variant of "rd.region.lk"; cooldown 1800 s; design_only; ⚑ ladakhi_review |

## Numbers

- Entries: 436 (of which hint cards: 67, phone and message items: 147, radio items: 73).
- Variant groups: 31 (each 3 to 5 variants).
- Entries by speaker: 

## Kumaoni flavour words to be checked by native speakers (⚑)

| Word | Used in | Meaning as I understand it | Source / status |
|---|---|---|---|
| आमा | 1 lines | mother (Aama) | ⚑ Aama is the producer's placeholder; Nepali and Kumaoni both use it (to check) |
| घुघुते | 2 lines | the fried-dough sweets of the Makar Sankranti festival (the festival itself is Ghughutia) | ✔ festival verified (Ghughutia); the sweets are called ghughute ◐ |
| ठहरा | 1 lines | sentence-ending particle common in Kumaon Hindi ("that's how he was") | ⚑ not found on any page read (to check) |
| दन | 1 lines | a small woollen mat of the Johar valley | ✔ dans are mentioned as Shauka weaving (pithoragarh sources); spelling ⚑ |
| दाज्यू | 14 lines | elder brother, a respectful address to a man | ⚑ not found on any page read; widely used (to check) |
| फूलदेई | 1 lines | the spring festival of flowers on the doorstep | ✔ festival verified |
| भुला | 2 lines | younger brother, an affectionate address to a younger person | ⚑ not found on any page read (to check) |
| शगुन | 1 lines | a small gift of luck | general Hindi |
| श्राद्ध | 1 lines | the annual rite for an ancestor | general Hindi; not Kumaoni-specific |
| हरेला | 2 lines | the monsoon festival with seed pots (green shoots) | ✔ festival verified; the head custom ◐ |

Also used and verified in `STORY_BIBLE.md` section 9: the greeting पैलाग (younger to elder) and the formal जै देव ✔, the phrases तुम कस छा? (how are you?) and मी ठीक छूं (I am fine) ✔ (spelling differs between sources). They are in the bible as policy; add them to a line only after a native speaker approves the form.

## Sources

Written for this package (no existing script was copied). Facts: the web pages listed in `STORY_BIBLE.md` section 10. Hindi register: standard spoken Hindi with Kumaon-Hindi particles; to be reviewed by native speakers (`STORY_OPEN_QUESTIONS.md`).
