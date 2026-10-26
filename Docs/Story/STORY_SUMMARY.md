# STORY_SUMMARY: the whole story on one page (five minutes)

For the producer. Written 2026-10-26. Everything below is draft 1 and can be changed; the files named at the end hold the detail.

## The story in one paragraph
Himanshu "Hima" Bisht, 23, from a village above Almora, has a licence and no job. His father Dev Singh drove Kumaon's ghat roads for 25 years and died on the Almora road two winters ago; the family owes **Rs 25,000**. A cousin says the Haldwani depot of **Kumaon Hills Transport** is hiring. Hima drives the company's oldest truck, pays the debt down trip by trip, and learns the mountain from his father's **handwritten logbook**: hairpins, brakes, fog, good tea. The logbook is the tutorial, the loading-screen tip and the map of unlocked roads. Underneath runs one quiet question: *what did Baba do on his last night, and why?* Nobody is a villain. The enemy is the mountain: weather, tiredness, debt and hurry. The answer, found in seven clues: after a hard winter, Baba took a double-rate, **17-tonne** night run (the limit is 14.5 t) on worn brakes, against his own red-ink rules; his old friend refused to ride with him, his cousin had just asked for his money, his dispatcher had made the offer. Everyone carries a little of it; none is to blame; **it was only the night.** The player lives the same offer a year later, and chooses. Later, with his own truck, he drives that same bend the right way, and meets his father there once, for a moment: "I love you very much, Hima."

## The three acts
| Act | Calendar | Roads | What it is | Ends with |
|---|---|---|---|---|
| **1 "The ghat"** (7 missions, 8 to 10 h) | late May to July | Haldwani, Kathgodam, Bhowali, Nainital, Kainchi, Almora, Ranikhet | learn brakes, gears, hairpins; the Kainchi fair detour (13 to 16 June, real); the first monsoon | a night fog run with medicine to **his own village**; a quarter of the loan paid |
| **2 "Long roads"** (9 missions, 20 to 25 h) | July to February | Tanakpur, Pithoragarh, Bageshwar, Kausani, Thal, Munsiyari, Dharchula, Mukteshwar | convoys and gates, a landslide detour on the day of his father's Shraddh, **the bad month** (overload fine, flat tyre, hot engine), Jauljibi fair, winter rations to Munsiyari, snow at Mukteshwar | **the anniversary night**, the last page, the loan paid |
| **3 "Own truck"** (5 missions, open) | March on | Himachal (apples), western Nepal, Ladakh (Manali to Leh, 427 km) | buy the truck, paint it with truck art, the long roads; a storm: wait or push | **Baba's Last Load**: the father's bend, an apparition, "I love you"; the epilogue; the **bus career** hook (Bhuwan da's bell, Pooja's question) |

The twenty-one missions: **M01** First Climb (the opening trip with Ustad) · **M02** The Descent (engine brake, brake heat) · **M03** RTO Day (heavy licence) · **M04** The Almora Road (Kainchi tea, clue 1) · **M05** Mela Week (heavy vehicles barred; Ramnagar road; army convoy) · **M06** First Rain · **M07** Night in the Fog · **M08** The Long Climb · **M09** Home Before the Shraddh (landslide closure and detour) · **M10** The Weighbridge · **M11** Flat Tyre · **M12** Hot Engine (Dinesh's confession) · **M13** The Jauljibi Road · **M14** Munsiyari Winter (the rice at cost) · **M15** Snow at Mukteshwar (Ustad's confession, hill licence) · **M16** The Peepal Bend (the choice, the last page) · **M17** Own Truck · **M17B** Baba's Last Load (the same road and bend, done right: the apparition, "I love you, Hima") · **M18** Apple Season · **M19** Mahakali Bridge · **M20** The Final Long Road.

## The first ten minutes (timed, shot by shot in `SCRIPT_OPENING.md`)
Black and sound (15 s) → dawn on the terraces and a veranda with Aama and a phone message (60 s) → **a hill-bus window across the real map**: Almora, Khairna, Kainchi, Bhowali, Nainital, Bhimtal, Kathgodam, Haldwani, with Baba's handwriting appearing over each (90 s) → the depot and Joshi-ji (120 s) → the cab with Ustad: engine off, handbrake on, start, release, first gear (75 s) → **Haldwani to Nainital**: hairpin, horn, let the bus pass, a landslide board, a story about a bend (165 s) → the receipt: Rs 1,750 of 25,000, a bar moves 7 % → the world map opens. Every line is skippable; "Free drive" skips the story.

## What was written (all in `Docs/Story/` and `Data/Story/`)
| File | What |
|---|---|
| `STORY_BIBLE.md` | premise, themes, the "never" list, people (the player, Aama, Pooja, Dinesh, Joshi-ji, Ustad, Dev, Madam Lohani, 8 roadside faces + 2 regional guests), the company, places with true cultural details (✔ verified, ◐ to check) |
| `STORY_STRUCTURE.md` | acts, the truth and 7 clues, the dark dial, 21 missions with cargo, km, deadline, weather, gates, set pieces, endings, order table, distance checks |
| `SCRIPT_OPENING.md` | the first ten minutes with camera, sound, music, hint cards tied to triggers, skip rules |
| `SCRIPT_DIALOGUE.md` | **436 entries** (Hindi + English, speaker, trigger, conditions, length, 31 variant groups, 10 Kumaoni words marked for review): **241 spoken lines (about 17 min of audio)**, 114 text messages, 39 hint cards |
| `LOGBOOK_PAGES.md` | **80 pages**: 55 loading tips, the clue pages, the last page; 20 advice pages flagged for a real hill driver |
| `TRIGGERS.md`, `STORY_DATA_SPEC.md`, `Data/Story/*.json` | **141 triggers** (67 exist today, 29 derive, 37 new, 8 depend on open systems), the schema, the 12-point check (all PASS), the machine-readable story |
| `STORY_OPEN_QUESTIONS.md`, `STORY_HANDOVER.md` | 20 producer decisions, the review lists, 11 data findings; the work for each session |

## Five findings you should know
1. **Our hill roads are about 0.62 of the real length** (14 routes, 0.54 to 0.72). Pay and deadline by "real km" need a decision.
2. **Kainchi Dham is on the Almora road, not the Nainital road**: the first-trip story moved to an invented bend, Teen-Dhara Mod; the kilometre figure of the proposal is corrected (22.9 table km, about 41 real).
3. **The jobs data places "Kainchi Dham" 6.5 km from the real Kainchi** (near Garampani); the story uses the village node.
4. **The Kainchi fair (15 June) really bars heavy vehicles for about three days**: it became a mission (verified from the June 2026 advisories).
5. **The loan fits the code that exists**: a ledger that starts at -Rs 25,000 (the debt limit is already Rs 50,000); the milestones are flags.

## What I need from you (the top six, details in `STORY_OPEN_QUESTIONS.md`)
1. **Dark level:** B (as written) or A (soft)? I recommend B.
2. **Ustad's name:** "Karan Singh" is a public figure's name; I suggest Karam Singh.
3. **Voice plan:** text and ambience now; seven voices (about 10 minutes) in phase 1, natives only.
4. **Who reads the Hindi and the Kumaoni:** one speaker each from Almora, Pithoragarh, Nainital and Munsiyari; one reader for Nepali, Ladakhi and Himachali later.
5. **Economy:** table km or real km in pay; start money -25,000; licence 2 at the RTO test.
6. **Pooja (the sister) and the walk in the depot:** keep and dolly-first, as proposed.

## What each session builds (details in `STORY_HANDOVER.md`)
**UI:** the story loader, state in the save, the story player, mission gating, the loan bar, the logbook screen, hint cards, message cards. **Sky and weather:** the opening presets, story weather per mission, a calendar the story can read. **Audio:** the sound bed and original flute and hudka music, a voice channel with ducking, the cab radio. **Traffic:** the bus meeting as an event (M01), convoys, gates, closures including a partial one, the "Sunny" pusher. **Driving:** derived triggers (lugging, brake heat, steep grade), overload, and fallbacks for overheat, puncture, fatigue, chains. **Road and level:** player-side hairpin events, the Kainchi dhaba, the village, two named bends, a weighbridge, the depot piece. **Assets:** three characters, the Yak livery, truck art. **HUD and camera:** hint cards and the bus-window rig.

## The award-level pass (added the same day, `STORY_AWARD_BAR.md`)
You asked for a story players relate to and enjoy, at the level of an award. I checked what juries reward (the narrative and impact categories, and the games that did it before: *Kentucky Route Zero*, *Death Stranding*), scored the first draft honestly and fixed its two weakest points: **too little humour and too little life between the missions.** New: 28 road moments (a goat herd takes the road, a langur steals a banana, children cheer a horn tap, an old man says "You're Dev Singh's boy, aren't you?"), 20 original hill-road signs in the spirit of the Border Roads Organisation, truck-art slogans, 12 reactions to how you drive, reply chips so you can answer Aama, and the father's tea trail (`ROAD_LIFE.md`). Also: the emotional map of all 21 missions, the six signature moments, the voice priority list (14 lines), the pitch kit and the quality gates. The thing that will decide an award is not the writing but the native review, the voice at the key moments, and the polish of those six moments.
