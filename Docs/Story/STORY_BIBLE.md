# STORY BIBLE: "The Logbook" (working title of the story; the game stays Himalayan Truck Sim)

Studio: Cargo Craft Games. Written 2026-10-26 for the producer and the next team. Builds on the approved proposal `Docs/STORY_AND_OPENING.md` ("this story looks really good, let's do it"). Part 1 of the writing package in `Docs/Story/` (index: `README.md`).

**Status of this file: DRAFT 1 for the producer.** Every name, number and line can be changed. Nothing here is code. Fictional names only: no real brands, operators or private persons. Hindi is written in Devanagari with an English line next to it; all Hindi and every Kumaoni word needs a native check before release (list in `STORY_OPEN_QUESTIONS.md`).

How facts are marked in this package:
- ✔ **verified**: read on a web page in this session (source in section 10).
- ◐ **common knowledge, to check**: widely known or from memory; no page read; a person who knows the place must confirm before it is printed.
- ⚑ **native review**: language or cultural detail that a Kumaoni (or Himachali, Ladakhi, Nepali) speaker must read.

---

## 1. Premise in one minute

Himanshu "Hima" Bisht is 23, from a village above Almora, with a light-vehicle licence and no job. Two winters ago his father Dev Singh, a Kumaon ghat truck driver for 25 years, died on the Almora road at night. The family owes Rs 25,000: the funeral and the farm-society loan. A cousin says the Haldwani depot of Kumaon Hills Transport is hiring. Hima takes the keys of the company's oldest truck. His father left one thing: a handwritten logbook of the roads, with the hairpins, the hot-brake stretches, the fog corners and the good tea.

The player drives the real roads of Kumaon, pays the debt down trip by trip, learns the roads from the logbook, and slowly learns the one thing the logbook cannot say on a single page: why a careful man with 25 years of rules broke every one of them on his last night, and why nobody is to blame for it except the mountain, the weather and the clock.

**The question of the story:** *what did Baba do on his last night, and why?* It is answered only through logbook pages, a few radio and phone messages and three conversations. Nothing is ever shown on screen.

**The goal bar of the game:** "repay the family loan" (Rs 25,000), then "own your truck". It is always visible and always measurable.

## 2. Themes

1. **Debt and duty.** Money owed to the living and to the dead. The loan bar is the plot clock: it never asks for revenge, only for trips.
2. **The mountain is patient; the schedule is not.** Every real danger in the game (fog, black ice, brake fade, tiredness, overload, a closed road) is the same enemy: hurry. The father's rules are all ways of refusing to hurry.
3. **Knowledge is the inheritance.** A father leaves a son hairpins and habits, not money. The logbook turns real road research into love.
4. **Giving way is the ethic of the hills.** The downhill vehicle waits, the strong one waits for the narrow bend, the one who hurries loses. The traffic rules in the game (uphill priority, horn and flash language, weird drivers) are the moral texture of the story.
5. **Dignity of work.** Drivers, mechanics, dhaba cooks, conductors, dispatchers, shopkeepers: no one is a joke, no one is a hero. Everyone is good at something specific.

## 3. Tone, and what the story must never do

**Tone:** quiet, warm, specific, dry humour. A cup of tea, a thermos lid, a phone buzzing on the dashboard. It sounds like people who know each other talking in the cab, not like a film trailer. Sadness is allowed; melodrama is not. Short lines. The landscape does the feeling.

**The story never:**
- blocks the driving: no cutscene over 90 seconds anywhere except the opening montage; no forced waiting; no failure that ends a career; every line can be skipped; every dialogue plays while driving, never freezes the truck;
- has a villain, a chase, a crime, a rival company or a corrupt official. The antagonist is weather, fatigue, debt and time. Even the fines are procedure, not persecution;
- shows the father's death, a crash, a body or blood. It is never replayed, never explained by a flashback. (The father appears once, alive and at peace, in the apparition of M17B: see 6.7; that is the only supernatural moment, it is never frightening and never explained.)
- blames anyone. Joshi-ji, Ustad and the father all made reasonable choices; the point of the mystery is that a reasonable choice at a bad hour can still cost everything;
- mocks accent, caste, religion, region, poverty, disability or a language. No "hill people are simple" jokes, no "mystical mountain" clichés, no tourist-guide voice. Local faith is shown the way a driver sees it: a hand to the forehead at a roadside shrine, a bell, a coconut left at a bend;
- uses a real brand, a real operator, a real private person, a real politician or a real accident record (the father's bend and the dhaba are invented; a real accident is never recreated);
- explains the controls in a way that cannot be turned off. Every hint card has an off switch, and a "driving school: off" mode removes Ustad's voice for experts;
- moralises about drink, gambling or women. (None of these appear.)

## 4. How the story is told (the delivery rules)

| Channel | What it carries | Length rule | Who raises it |
|---|---|---|---|
| **The logbook** (father's pages) | tutorial voice, loading-screen tips, the mystery, the route-unlock map | one page = 1 to 4 short lines | a route is completed, a bend is passed, a weather is seen first |
| **Cab talk** (Ustad on the first trips, Dinesh on the phone) | teaching, humour, small confessions | a line is 1 to 3 seconds; a talk is at most 6 lines | triggers on the vehicle |
| **Phone messages** (Aama, Pooja, Dinesh, Joshi-ji, Madam Lohani) | the home thread, the job thread, the loan | 1 to 2 lines, text on screen, a soft tone | progress, time of day, weather, region |
| **Radio** (Kumaon Awaaz FM, host Neelam Didi) | weather, road news, small-town colour, dedications | 6 to 20 seconds | time, weather, region, closures |
| **Roadside faces** | a recurring face at fixed places: a tea, a warning, a favour | 2 to 5 lines | the truck stops or passes at the place |
| **Hint cards** (HUD) | what to press now, in short imperative words | at most 70 characters | a vehicle or road trigger |

Text limits for every line in the package: **hint card ≤ 70 characters; subtitle ≤ 2 lines of ≤ 42 characters; radio item ≤ 20 s spoken; logbook page ≤ 140 characters per language** (a few last pages may be longer and say so). Hindi lines are written to be read aloud: short sentences, spoken forms, no Sanskritised words where a driver would say the plain one.

**Skippable, by rule:** every dialogue line has an id, a skip key and a "repeat later" behaviour (a skipped teaching line returns once as a hint card; a skipped story line moves into the logbook "messages" page so nothing is lost). A player who skips everything still reaches the ending and sees the loan bar move.

## 5. The world and the time

### 5.1 Present day
The story is set now: smartphones, messages, digital payments, a toll-tag lane, a radio in every cab. No year is ever shown. The story's own dates are days and months only; the game calendar is run by the sky and weather system (`Docs/WEATHER_SYSTEM.md`).

### 5.2 The year in Kumaon (what the player sees, month by month)
Altitudes are real metres. The snow line in the game is above about 2,000 m in a normal winter and lower after a strong western disturbance. ◐ unless a source is marked.

| Month | Weather and road | Festival or event (✔ = verified) | Story use |
|---|---|---|---|
| Jan | cold, fog on the plains at night, black ice in shade above 1,500 m, snow above 2,000 m | Uttarayani / Ghughutia around Makar Sankranti: children with garlands of fried-dough shapes, crows fed ✔; Uttarayani fair at Bageshwar ✔ | winter act, Mukteshwar snow run |
| Feb | cold, snow at Mukteshwar and Munsiyari, fog | (the father's last night falls here: 11 to 12 February) | anniversary run (M16) |
| Mar | spring, rhododendron, wheat green | Phool Dei at the start of Chaitra: children put flowers and rice on doorsteps, get small gifts ✔ | Act 3 begins; Aama's message |
| Apr | warm, dry, first forest-fire smoke ◐ | Baisakhi / Bikhauti fairs in Almora district ◐ | tourist season starts |
| May | hot on the plains (40 °C), tourist jam at Nainital | – | **game starts** (late May) |
| Jun | pre-monsoon, then the monsoon arrives about the second half of the month ◐ | Kainchi Dham foundation day fair on 15 June; heavy vehicles banned about 13 to 16 June (milk, LPG, petrol exempt); goods for Almora use the Ramnagar road ✔ | first long haul, detour (M05) |
| Jul | monsoon: rain, fog, slides | Harela 16 July: seeds sown in small pots, green shoots, tree planting; Harela fair 16 to 21 July at Bhimtal ✔ | first rain (M06), radio colour |
| Aug | monsoon peak: closures | Hilljatra masquerade in Pithoragarh (Bhadra, about Aug / Sep) ✔; Kinnaur apple lorries start (Aug to Nov) ✔ | long climb (M08) |
| Sep | monsoon ends, first clear days | Nanda Devi fair in Almora, Nainital, Bhowali, Bageshwar, with a procession of the goddess's palanquin ✔; Pitru Paksha (late Sep to early Oct, date varies) ◐ | home before the Shraddh (M09) |
| Oct | the best driving month: clear, cool; Dussehra, Diwali near the month end ◐ | Almora Dussehra effigy procession ◐ | the bad month (M10 to M12) |
| Nov | dry, cold nights, first snow above 3,000 m | Jauljibi fair at the Kali and Gori confluence, about 14 to 21 November, a trade fair since the days of the Tibet trade ✔ | Jauljibi road (M13) |
| Dec | cold, first snow at 2,000 m | Kumaoni Baithaki Holi songs begin in winter ◐⚑ | Munsiyari winter (M14) |

### 5.3 The three weathers that matter
- **Monsoon (about mid-June to mid-September):** wet roads (grip well under dry), fog, rain at night, slides that close a road for half an hour to a day, a closed road with a way round. A slide shut the Nainital temple itself in 1880 and the temple was rebuilt in 1883 ✔: the mountain has always done this, and the road men always clear it.
- **Fog and night:** low visibility, the horn is replaced by a headlight flash before a blind bend at night (the traffic system already does this), tiredness grows. Driving windows are 05:00 to 19:00 on the official list and 04:00 to 22:00 in the advisory list; trucks are a night population anyway (`Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md` row 29).
- **Winter snow and black ice:** above about 2,000 m, in the shade of a cut and on a bridge deck first. Snow chains, low gear, no sudden braking.

### 5.4 Scale: how long a story mission really is
The map is compressed 1:19 horizontally. A 23-km real job is about 1.2 game-km: **about 2 to 4 minutes of driving**. A 170-km road is 9 game-km: **12 to 20 minutes**. The jobs table `Data/Jobs/routes.json` measures km on our generated roads, which are shorter and straighter than the real ones (about 0.55 to 0.65 of the real road for hill routes: Section 8, and the finding is in `STORY_OPEN_QUESTIONS.md`). So the story is told in small pieces, many per hour, and the long dramatic distances come from the player's own chain of jobs, not from one drive.

## 6. The people

Format for each: who, voice, speech habits (two sample lines, Hindi and English), wants, secret, arc, what the game uses them for. Kumaoni words are in ⚑ review. No one is to be played for laughs at their accent.

### 6.1 Himanshu "Hima" Bisht (the player, 23)
- **Who:** from a village above Almora. Finished the 12th class, did an electrician course that was never used, passed the light-vehicle test last year. Quiet, observant, a good learner, not a hero. The player may change the name (the game calls the character "Hima" or the chosen name; Aama uses a pet form). Speaks little; most of what he says is a short "ji" or a question. He is silent in the cab by default: the player is not given long speeches.
- **Wants:** to take the weight off Aama; to be useful; to understand what his father was like on the road.
- **Fears:** becoming the one who makes the next mistake.
- **Sample lines:** "जी, मैं ड्राइवर की नौकरी के लिए आया हूँ।" / "Sir, I've come about the driver's job." (a rare spoken line, in the depot). "एक और मोड़, फिर चाय।" / "One more bend, then tea." (an optional player-voice hint).
- **Arc:** a boy who follows rules because they are written → a driver who understands why they are written → a man who can say "no" to a job that breaks them. The arc is carried by choices (M16, M20), never by narration.
- **Game use:** the player's save profile name; start town chosen on the world map (Almora, Nainital or Haldwani). The story works from any of the three pins: the opening always shows the village and the bus; the start town only decides where free play begins after the first trip.

### 6.2 Aama (mother, about 52)
- **Who:** farmer on terraced fields (wheat, mandua, rajma, a few cows, an orchard of plums and walnuts), member of the village women's group; she kept the household together after the funeral. Does not complain; asks practical questions.
- **Voice:** warm, brisk, few words, never speaks of the debt first. Calls Hima "बेटा" or the Kumaoni "च्यला" ⚑ (son). Ends almost every message with food and safety.
- **Speech habits:** "खाना खा लिया?", "फ़ोन उठा लिया कर।", "ठहरा" ⚑ at sentence ends ("तू तो ऐसा ही ठहरा"). Never sends more than two sentences; a long silence in a message means worry.
- **Sample lines:** "खाना खा लेना, और गाड़ी धीरे चलाना।" / "Eat something, and drive slowly." "आज बारिश बहुत है यहाँ। रुक जा कहीं।" / "It's raining hard here today. Stop somewhere."
- **Wants:** her son home safe; the field kept; the family name clear of debt.
- **Secret:** she kept the phone call of that night: Dev rang her from Kainchi at about 11 pm and said all was well. She has never told Hima what he said at the end ("आज रात की बात है, कल तुम्हारे साथ चाय पियूँगा") and that she had asked him not to go. She carries that "I asked and he went."
- **Arc:** from worried to proud; she hands over the last piece (the call) in the Shraddh scene (M09) and the last words of the story are hers.
- **Game use:** phone-message pool (home thread); the village as a destination (M07, M09); the loan reports ("the society man came today").

### 6.3 Pooja (sister, 17, optional character)
- **Who:** in the 12th class at the Almora school, board exam in spring; sharper than Hima and knows it. Messages are short and a little teasing. **Optional:** the story works without her; she is included to give Aama's thread a second voice and a reason for school fees. The producer decides (Open question 4).
- **Sample line:** "भैया, गाना बदल लो, रेडियो पर वही पुराना बज रहा है।" / "Bhaiya, change the song, the radio is playing the same old one."
- **Arc:** passes her exam; at the end she is the one who chooses the bus career hook (she asks "बस कब चलाओगे?" / "when will you drive a bus?").

### 6.4 Dinesh bhaiya (cousin, 29), "the one who found the job"
- **Who:** works as a mechanic in the Kumaon Hills Transport workshop in Haldwani; Hima's mother's sister's son. Cheerful, fast-talking, always has grease on his hands and a spare part in his pocket. He calls the old company truck "बुढ़िया" (the old lady) and talks to it.
- **Voice:** playful, quick, Hinglish; teases; goes serious at once when a part is wrong.
- **Speech habits:** "अरे भाई", "टेंशन नहीं लेने का", "एक मिनट, सुन तो", ends with "बुढ़िया का ख़याल रखना।" Gives repair advice in one sentence and one comparison ("टायर भी आदमी जैसा है: गरम हुआ तो फटेगा.").
- **Sample lines:** "अरे भाई, बुढ़िया है पर दिल की साफ़ है।" / "She's old, brother, but her heart is clean." "पहले टायर देख, फिर रास्ता।" / "Tyres first, then the road."
- **Wants:** to see Hima settled; to be forgiven for something small: he was the one who lent Dev the brake-lining money on credit and then asked for it back in the same winter. He thinks that tipped Dev into taking the night run.
- **Secret:** the above. He tells it in M12, the hot-engine day, when the roles reverse and he lends Hima money.
- **Arc:** from comic relief to the family's rock; he becomes the player's garage voice (truck shop, tuning, repairs).
- **Game use:** workshop and garage screens, breakdown help (a call, then a scooter arrives), the truck-art day (M17).

### 6.5 Joshi-ji (dispatcher, 58), Haldwani depot
- **Who:** Hari Dutt Joshi, dispatcher and depot manager of Kumaon Hills Transport for 31 years. Cardigan, reading glasses on a string, a thermos, a big register. Courteous, slow, exact. He knows every driver's family.
- **Voice:** formal and kind. Always "जी". Never raises his voice; when angry he gets more polite.
- **Speech habits:** "देखिए", "तो ऐसा है", counts on his fingers, repeats numbers twice ("दो टन, दो टन"). Says "देखते हैं" for both "yes" and "I hope".
- **Sample lines:** "पापा का नाम सुना है। चलाओ, देखते हैं।" / "I've heard your father's name. Drive; we'll see." "माल पहुँचे, सही सलामत और वक़्त पर। बाक़ी सब बाद में।" / "The load arrives safe and on time. Everything else comes after."
- **Wants:** a depot where no driver ever needs to hurry; to be forgiven.
- **Secret:** on the evening of 11 February, he offered Dev double rate if the 17-tonne winter load reached Almora by morning, because the Almora cooperative would lose its contract otherwise. He did not know Dev's brakes were worn and the load was over. He has since printed a rule on the depot wall: "ओवरलोड नहीं, रात का सफ़र नहीं" ("no overload, no night run"). He has been quietly paying part of the family's interest; Aama does not know.
- **Arc:** from tester to ally; confesses in M14 or M16; at the end he hands the depot to the player's choice of work.
- **Game use:** job board, licence steps, safety rules, the register screen, overload and weighbridge talk.

### 6.6 Ustad Karan Singh (old driver, 61)
- **Who:** the best hill driver of the depot, Dev's co-driver (khalasi) in his twenties and his friend for 35 years. Moustache, a cap, a pocket of fennel seed, a Kumaoni folk tune under his breath. Bad knee, steady hands.
- **Voice:** terse; teaches with sentences, not explanations; silence is part of the lesson. He calls Hima "तू" and the truck "गाड़ी".
- **Speech habits:** "सुन", "धीरे", "ठहरा" ⚑, proverbs of his own invention ("पहाड़ से बात नहीं करते, उसकी सुनते हैं."). Repeats a rule exactly the same way each time.
- **Sample lines:** "पहले गियर, फिर मोड़।" / "Gear first, then the bend." "ब्रेक पर पाँव नहीं, कान रख।" / "Don't rest your foot on the brake; keep your ear on the engine."
- **Wants:** to see Dev's son do it right; to stop remembering the night.
- **Secret:** the night of 11 February, Dev asked him to ride along. Karan Singh had a fever and said the fog was too heavy; he said he would not go and that Dev should not go either. Dev laughed and went alone. He has never forgiven himself for not forcing him to stay.
- **Arc:** a stern teacher on the first trip; absent for two months (a dispatcher's order: he is "retired"); returns for the winter snow run (M15) because he cannot stay away; tells his part in the cab; at the anniversary (M16) he asks to ride and says nothing, and that silence is the scene.
- **Game use:** the tutorial voice; the "driving school" mode; he turns up as an optional call-in for a hairpin the player fails repeatedly.
- **Name check:** "Karan Singh" is also the name of a well-known public figure. See Open question 3 for alternatives (Karam Singh, Kishan Singh).

### 6.7 Dev Singh Bisht (the father), seen through the logbook and, once, at his bend
- **Who:** died on a February night two years ago, at 52, after 25 years on the Kumaon ghat roads. Neat handwriting in blue ballpoint, corrections in pencil; red ink for the rules he swore never to break; tea rings on some pages. He writes in Hindi with a few English words (brake, RPM, gear).
- **Voice on the page:** plain, practical, dry, loving without saying so. A teacher who never had a classroom. Writes advice as if talking to a younger driver ("बेटा" appears only on the last pages).
- **What the pages show:** the roads (tips, hairpins, brakes, weather), the people (the tea man at Kainchi, Hemwati at Munsiyari), the money (a column of small debts), and in the last winter a slow squeeze: he writes about fees, medicines, a brake job put off "next month".
- **Truth of his last night (the mystery):** see `STORY_STRUCTURE.md` section 3. In one sentence: after a month of worry, the evening before, he took Joshi-ji's double-rate offer for an over-weight winter load to Almora, against his own red-ink rule, because a bad winter and a loan were on his back; ice and a worn brake finished it. Nobody forced him. Nobody could have stopped him but himself.
- **Arc:** the player meets him page by page. At the end he is not forgiven or condemned: he is understood.
- **The one apparition (M17B "Baba's Last Load", added 2026-10-26 on the producer's idea):** after the player owns his truck, he is offered the same road, the same bend, the legal load, in daylight: the delivery his father never finished. At **Do-Peepal Mod** the fog thins, a horn sounds (two short, one long: the signal Bhuwan da said he would know anywhere), and a figure stands by the shrine nook with a steel tea glass, in a blue shirt and a woollen cap. If the player passes slowly (25 km/h or less) the father says four short lines, ending with "मैं तुझसे बहुत प्यार करता हूँ, हिमा" ("I love you very much, Hima") and turns the last words of the logbook ("I'll go after the tea") into a goodbye: "Go; I'll come after the tea." If the player passes fast, the figure says only "Slowly, son... slowly." The truck is never stopped or controlled. **It stays ambiguous** (a memory, a dream, a presence): that evening Aama writes that Baba came to her in a dream and only smiled. It is the father's only voice in the whole game; no scary music, no jump, warm morning light. The producer can choose text only instead of a voice (open question 21).

### 6.8 Madam Lohani (owner of Kumaon Hills Transport, 63)
- **Who:** Sulochana Lohani, built the company with her late husband, now runs it from an office above the Haldwani depot. Sharp, fair, businesslike, unsentimental. Appears by phone and twice in person. Not a villain: she offers the lease-to-own of the player's own truck and mentors the career.
- **Sample line:** "ड्राइवर से मुझे सिर्फ़ दो चीज़ें चाहिए: माल पूरा, और ड्राइवर पूरा।" / "From a driver I want two things: the load whole, and the driver whole."
- **Game use:** the company's rules, the truck-purchase offer (M17), the epilogue.

### 6.9 The recurring faces (eight, plus two regional guests)
Each has fixed places and a short recurring routine. They appear only by roadside, radio or phone; none follows the player.

1. **Hira Devi** (55), keeper of the **Kainchi Mod Chai-Dhaba**, a tea and gutka stall at a bend on the Nainital–Almora road near Kainchi (invented stall; Kainchi Dham itself ✔ is real: 9 km from Bhowali, on the Nainital–Almora road ✔).
   Voice: slow, humorous, calls every driver "भुला" ⚑ (younger brother) and every woman "दीदी". Always has tea on before the truck stops. She was the last person to see Dev; he left her a folded last page of his logbook "for Hima, when he drives" (M16). Recurring: a free glass of tea the first time each season; a warning ("आज नीचे कोहरा है"). Arc: gives the last page.
   Lines: "चाय तैयार है, भुला। गाड़ी किनारे लगा लो।" / "Tea is ready, little brother. Pull the truck over."
2. **Bhuwan da** (45), conductor of the local bus between Almora and Haldwani. Whistles twice for "go", once for "stop". The bus the player must let pass in the first trip is his. He knows the road better than any map and says things like "दाज्यू, साइड दो" ⚑. Arc: becomes the player's friend; at the end he is the one who rings the bus bell in the bus-career hook.
3. **Havildar Negi** (40), an army convoy havildar (non-commissioned officer) on the Ranikhet and Pithoragarh roads. Formal, brisk, courteous; his convoys move as a block and everyone gives way. Hand signals; a small salute to the Yak's "Kumaon" plate. First seen in M05. Recurring: a convoy event; he asks small favours (stop at a tea place and keep the road clear). No real unit names.
4. **Sunny** (26), a shared-jeep ("maxi taxi") driver on the Almora–Pithoragarh road; he is the **weird driver** of the traffic system with a heart: leans on the horn, takes the narrows against priority, then backs up and apologises. Comic but never stupid. A recurring near-miss and a recurring "sorry, dajyu!". Arc: in Act 3 he gives the player a lift to the bus stand and says "मैंने सीखा।" ("I learned.")
5. **Neelam Didi** (38), radio host of **Kumaon Awaaz FM**, "सड़क समाचार" (road news) and "ट्रक वाले भाइयों के नाम" (dedications). Bright, folksy, reads the weather like a poem; names the player's town and, after big deliveries, the player's name. Voice of the world: weather, closures, festivals. See the radio pool.
6. **Jagdish Chacha** (60), puncture and repair shop at **Thal** (a real stop: the last place to get a vehicle serviced or refuelled before Munsiyari ✔). Patient, hums, tests a tyre by listening. Teaches tyres and spares; M11 and M14. Lines: "टायर बोलता है, बस सुनना आना चाहिए।" / "A tyre speaks; you only need to know how to listen."
7. **Hemwati Didi** (50), a Johar (Shauka ✔) trader of woollens and rajma at **Munsiyari**; receives the winter stock (M14); knew Dev for fifteen winters. She gives Hima a hand-woven dan (small woollen mat) ✔ for the truck's cab. Voice: calm, direct, a little formal; uses "आप" with everyone, even children.
8. **Bir Bahadur** (35), a trader from **Darchula on the Nepal side** who crosses the river at Dharchula. Humorous about borders ("नदी दोनों तरफ़ की है, चाय भी"), the first face of Act 3's Nepal road. Needs a native review of Nepali. Voice: soft, slow Hindi with Nepali words ⚑.
- **Regional guests (Act 3):** **Sundar Thakur** (50), an apple grower at Reckong Peo, Himachal (apple season ✔ August to November; trucks queue on NH5 ✔). **Stanzin** (45), a Ladakhi driver and tea-stall keeper on the Manali-Leh road (Ladakhi review). Short, three-line roles; native review mandatory.

### 6.10 The voices that are not people
- **Hint cards:** system voice; always in the imperative, never jokes ("ब्रेक छोड़ें: Space").
- **Kumaon Awaaz FM jingles:** short, non-licensed songs written for the game (no existing songs; a Kumaoni folk tune is hummed, never sung, until a rights holder is agreed).

## 7. The company: Kumaon Hills Transport (KHT)

- **What it is:** a mid-sized family freight company of 14 trucks founded 1989 by the Lohanis. Headquarters and workshop at the Haldwani mandi yard (game place `haldwani_mandi`), sub-yards at Almora (`almora_depot`) and Pithoragarh (`pithoragarh_depot`). Carries vegetables, fruit, building material, army stores, medicines.
- **Livery:** deep green cab, cream flatbed, a deodar tree over a wheel; "कुमाऊँ हिल्स ट्रांसपोर्ट" in truck-art lettering; the player later paints his own (truck art, M17).
- **Rules on the depot wall (fictional):** 1. ओवरलोड नहीं (no overload). 2. रात का पहाड़ी सफ़र नहीं, जब तक माल अस्पताल का न हो (no night hill run unless the load is for a hospital). 3. ब्रेक जाँचे बिना चढ़ाई नहीं (no climb without a brake check). 4. पहले सवारी, फिर माल (people first, then cargo: a vehicle in trouble is helped). These four rules are the mission design's four temptations (section 5 of `STORY_STRUCTURE.md`).
- **Pay:** the company keeps most of the freight price; the driver's share is the `driver_share.company` value of `Data/Jobs/economy.json` (0.30 today). A driver who owns his truck keeps all (1.0). The story needs this gap: it is why owning is the goal.
- **Fleet:** the Yak 6x4 flatbed (the old truck, Dinesh's "बुढ़िया"), a tipper, a water tanker, a cement bulker (the Yak variants of `Data/Jobs/trucks.json`). All fictional.
- **People:** Madam Lohani (owner), Joshi-ji (dispatcher), Dinesh (mechanic), a few named in passing: Sharma (the loader supervisor), Pandey (the night watchman), Rafiq (the truck painter who works from a shed behind the depot: truck-art master, M17). All voiced only as lines on radio, loudspeaker or in passing.

## 8. The real places and roads each act uses

Game coordinates come from `Data/Generated/uttarakhand/kumaon_places.json` (x, y in game metres from the Uttarakhand centre; 1 game m = 19 real m). **Table km** is the length measured on our generated road network (`Data/Jobs/routes.json`); **real km** is the road distance read from web pages in this session (✔) or my estimate (◐, no page read).

| Place | Game x, y | Role in the story | One true cultural detail | Status |
|---|---|---|---|---|
| **Haldwani** | 1157, 4280 | the plains gateway; KHT depot; the mandi (market) | the Bhabhri dialect of Kumaoni is spoken around Haldwani and Ramnagar ✔; the big fruit and vegetable mandi sends goods up the hills ◐ | ✔ dialect, ◐ mandi |
| **Kathgodam** | 1237, 3979 | the railhead; the foot of the hills; goods yard; where the climb starts (6 km real from Haldwani ◐) | the last station of the line from the plains and the real start of the ghat road ◐ | ◐ |
| **Bhimtal** | 1290, 3488 | the lake town below Bhowali | Harela fair every 16 to 21 July at the Ramlila ground ✔ | ✔ |
| **Nainital** | 817, 3256 | the lake town; Act 1 destination (M01, M06) | Naina Devi temple on the north shore; the 1880 landslide destroyed it and it was rebuilt in 1883 ✔; Nanda Devi fair in September ✔ | ✔ |
| **Bhowali** | 1111, 3297 | the junction where the roads to Nainital, Almora and the plains meet; the fruit market | a junction town and fruit market ◐ | ◐ |
| **Kainchi Dham** | 1042, 3020 (village node; temple hamlet node at 1082, 3071) | the dhaba stop; the 15 June fair; heavy vehicle ban | foundation day fair on 15 June ✔; 9 km from Bhowali, 17 km from Nainital on the Nainital–Almora road ✔ | ✔ |
| **Almora** | 1844, 2027 | the village home area; Act 1 and 2 depot; the Dussehra and Nanda Devi fairs | the Nanda Devi fair procession ✔; Kasar Devi ridge about 5 km from town ✔; bal mithai and singori sweets ✔ (as Kumaoni sweets; the Almora link ◐) | ✔ / ◐ |
| **Ranikhet** | 650, 1782 (map node "Rānikhet") | the army town; M05 and M10 | the Kumaon Regimental Centre museum ✔; Jhula Devi temple with hundreds of bells hung by devotees ✔ | ✔ |
| **Bageshwar** | 2393, 654 | M09 start; the Uttarayani fair | Uttarayani fair ✔ and river bathing ✔ | ✔ |
| **Kausani** | the node in the places file (29.34 N, 79.50 E) is the wrong place; use `kausani_depot` lat 29.8446 lon 79.6034 from `Data/Jobs/places.json` | M11 destination | the Himalayan view, tea gardens ◐ | ◐ (data note) |
| **Mukteshwar** | 1767, 2781 | winter snow stop (M15) | an old hill station at about 2,300 m with regular winter snow ◐ | ◐ |
| **Tanakpur** | 4110, 5098 | M08 start; the plains corner by the Sharda barrage | rice and cement yards; the road to Banbasa and the Nepal border ◐ | ◐ |
| **Champawat** | 4021, 3566 | a stop on the long climb | Kumaoni is spoken here in its eastern forms (the lesson page was set at Champawat and Lohaghat) ✔ | ✔ |
| **Pithoragarh** | 4646, 2119 | the sub-yard; M08, M13, M14 start | **Hilljatra**: a masquerade of farming and herding scenes in Bhadra, about eight days after Gor-Maheshwar, brought from West Nepal and first played in Kumaur village ✔ | ✔ |
| **Thal** | 4260, 715 | puncture stop, M14 | the last place to get a vehicle serviced or refuelled before Munsiyari ✔ | ✔ |
| **Munsiyari** | 4744, -672 (map node "Munsyari") | M14 | the Johar valley's Shauka traders ✔; hand-knitted dans (woollen mats) in Tibetan-influenced patterns ✔; 125 to 135 km from Pithoragarh by road ✔ | ✔ |
| **Jauljibi** | 5464, 1150 | M13 fair | the trade fair at the confluence of the Kali and Gori, moved to Kartik Purnima in 1914, now in November; once the meeting place of Shauka, Dokpa (west Tibet) and Nepali traders ✔ | ✔ |
| **Dharchula** | 6302, 587 (map node "Dhārchula") | M13 destination; Nepal view | the Kali river is the border and the town is split in two: Dharchula in India, Darchula in Nepal; the name comes from the Rung language "Darchyo" (a holy flag) plus "la" ✔; crossing for locals is open ✔; the Tawaghat confluence is 30 km away ✔ | ✔ |
| **Reckong Peo, Himachal** | not on the map yet | M18 (apples, NH5) | apple trucks from August to November, slides at Nigulsari and Chaura ✔; the harvest is a local economy ✔ | ✔ trade, ◐⚑ culture |
| **Manali to Leh** | not built | M20 (the final long road) | the 427-km road opened by the Border Roads Organisation via Baralacha La; closed about six months every winter ✔; fuel gap about 345 to 365 km (`TOUGH_ROADS.md` ✔) | ✔ road, ◐⚑ Ladakhi culture |
| **Darchula and Dadeldhura, Nepal** | not built | M19 | Dashain and Tihar; far-west autumn fairs in the month of Kattik ✔; Darchula's thapla system of village customs ✔ | ✔ / ⚑ |

**Roads used:** NH109 (Haldwani – Kathgodam – Bhowali – Kainchi – Almora, also the road to Nainital, ✔ named in sources), SH37 (Almora, the start spot of the Almora pin), the Ramnagar – Ranikhet road, NH9 (Tanakpur – Champawat – Pithoragarh – Dharchula), the Thal – Birthi – Munsiyari road, and the Bageshwar – Kausani – Almora link. Real length facts ✔: Kathgodam – Nainital 35 to 36 km; Haldwani – Almora 90 to 96 km; Almora – Pithoragarh 122 km; Pithoragarh – Munsiyari 125 to 135 km; Pithoragarh – Dharchula 83 to 92 km.

**A note on honesty:** our compressed map has far fewer hairpins than the real hill roads (`TOUGH_ROADS.md` finding 8). The father's pages name his own "bends" by nickname and by **order along the road** ("the third bend after the bridge"), not by real hairpin counts, so the pages stay true whatever the level builders find.

## 9. Language policy

- **Two languages everywhere:** Hindi (Devanagari) and English, each complete. Hindi first in the data (`text_hi`), English as the subtitle (`text_en`).
- **Kumaoni flavour, small and respectful:** Hindi sentences with Kumaon-Hindi habits (the particles "ठहरा" and "बल" ⚑, the address forms "दाज्यू" (elder brother) and "भुला" (younger brother) ⚑, the greeting "पैलाग" ✔ (younger greeting an elder with respect) and the formal "जै देव" ✔), and a handful of full Kumaoni phrases taken from published lessons: "तुम कस छा?" (how are you?) and "मी ठीक छूं" (I am fine) ✔ (spelling varies by source; ⚑). Words flagged for native review carry the tag `kumaoni:<word>` in the data.
- **No dialect for comedy.** Kumaoni is never used to make a character look foolish. Dialects differ by valley (Bhabhri near Haldwani, Central or Kali around Almora, Soriyali around Pithoragarh, Johari around Munsiyari ✔), so words are kept few and one real speaker per valley should review them.
- **Voice recording is later.** Text and ambience first. Lines are written to be recorded: short, with natural pauses marked by commas.
- **Transliteration:** English captions use "Aama", "Baba", "bhaiya", "didi", "ji", "dajyu", "bhula" without translation after the first use; the hint-card word for the ghat is "ghat road".

## 10. Sources and status

Web pages read on 2026-10-26 (search results only, no downloads):
- Harela, Harela Mela (Bhimtal 16 to 21 July), Phool Dei, Ghughutia, Nanda Devi Mela: Wikipedia "Harela", "Harela Mela"; utsav.gov.in "Nanda Devi Mela"; incredibleindia.gov.in "Nanda Devi Mela"; veenaworld.com, ghughuti.org, vajiramandravi.com (festival lists).
- Kumaoni food (bhatt ki churkani, aloo ke gutke, singori, bal mithai, jhangora ki kheer): thebetterindia.com, outlooktraveller.com, 30stades.com.
- Kumaoni language (greetings, dialects, sample sentences): Wikipedia "Kumaoni language"; euttaranchal.com "Learn Kumaoni lesson 2"; omniglot.com.
- Distances: nainital.nic.in "Kainchi Dham" (9 km from Bhowali, 17 km from Nainital); savaari.com and hurryupcabs.com (Kathgodam – Nainital about 35 to 36 km; Haldwani – Almora about 90 km); almora.rkmm.org (Almora – Pithoragarh 122 km); cabbazar.com and tripoto.com (Pithoragarh – Munsiyari 125 to 135 km); Wikipedia "Dharchula" and Adi Kailash (about 83 to 92 km from Pithoragarh, Tawaghat 30 km from Dharchula).
- Kainchi Dham fair and traffic: Wikipedia "Kainchi Dham"; indiatvnews.com and dynamitenews.com (June 2026 advisory: heavy goods vehicles barred about 13 to 16 June, milk, LPG and fuel exempt, Ramnagar route for Almora goods); etvbharat.com.
- Jauljibi fair: Wikipedia "Jauljibi", euttaranchal.com, tribuneindia.com, utsav.gov.in.
- Hilljatra and Pithoragarh culture: kumaon.gov.in "Hilljatra", pithoragarh.nic.in, nvli.in.
- Ranikhet and Almora places: incredibleindia.gov.in, makemytrip.com (Jhula Devi), housing.com.
- Dharchula and the Kailash road: Wikipedia "Dharchula", "Gunji", "Adi Kailash"; adventure.tourism.gov.in.
- Himachal apples and NH5: tribuneindia.com (Kinnaur apple season, Nigulsari and Chaura slides), deccanherald.com.
- Manali – Leh: tribuneindia.com, newsonair.gov.in, voiceofladakh.in (427 km, closed about six months).
- Far-west Nepal: Wikipedia "Darchula District", myrepublica.nagariknetwork.com, onlinekhabar.com.
- Truck culture: Wikipedia "Truck art in South Asia", trucksbuses.com ("Horn OK Please"), outlooktraveller.com.
- Driving practice (descents): open-exam-prep.com study guides on downgrades, brake fade, retarders and runaway ramps (set the gear before the descent; do not coast; snub braking); bankspower.com.
- How other games do narrative: Alaskan Road Truckers adds role-playing to the sandbox and opens with a short "last job" video (traxion.gg, entertainium.co); SnowRunner is contract-driven with no storyline (inquirer.net, gamespot.com). The rest (Euro Truck Simulator 2's near-absent story, The Bus, Fernbus) is from the proposal and common knowledge ◐.
- In the project: `Docs/STORY_AND_OPENING.md`, `Docs/GAME_DESIGN.md`, `Docs/GAME_SCOPE.md`, `Docs/WORLD_MAP.md`, `Data/World/progress_rules.json`, `Data/Jobs/*.json`, `Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md`, `Docs/Research/TOUGH_ROADS.md`, `Docs/KUMAON_MAP.md`.

Not verified in this session (marked ◐ above and listed in `STORY_OPEN_QUESTIONS.md`): the Bikhauti fair, Almora's Dussehra, the Pitru Paksha dates, Kathgodam as the railway end, the Bhowali fruit market, Kinnauri and Ladakhi festivals and food, the whole Kumaoni word list, all Nepali, Ladakhi and Himachali speech.
