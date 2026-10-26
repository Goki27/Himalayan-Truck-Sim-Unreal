# Story and opening (studio-head proposal, 2026-10-26; builds on GAME_DESIGN.md)

Status: DECIDED as the working plan; every item can be changed by the producer. Fictional names only (standing rule): the company is "Kumaon Hills Transport", no real operators, no real brands.

## 1. What kind of story (and what not)
ETS2 and SnowRunner have almost no story: they win on feel and freedom. GTA opens with a cinematic and teaches by doing. Our decision: **a small, human, grounded story that never blocks the driving**. No power fantasy, no villain, no chase. The antagonist is the mountain: weather, fatigue, debt and time. The story is carried by a few people, the radio, phone messages and one object: **the father's logbook**.
- **The player:** Himanshu "Hima" Bisht (name changeable by the player), 23, from a village near Almora, a driving licence and no job.
- **The weight:** his father drove trucks on the Kumaon ghats for 25 years and died two winters ago on the Almora road; the family owes Rs 25,000 for the funeral and the farm loan. The goal bar of the whole game is **"repay the family loan"**, and then "own your truck". (The start stats in `Data/World/progress_rules.json` list Rs 25,000 as starting money: change that to a DEBT of Rs 25,000 and start cash Rs 0.)
- **The logbook:** the father's handwritten notebook of roads: where the hairpins are, where the brakes get hot, where the fog sits, where the dhaba serves good tea. It is the tutorial voice (tips are pages in his handwriting), the loading-screen text, and the unlock map: finishing a route "fills" a page. This turns real road knowledge (OSM, our tough-roads research) into story.
- **The people:** (1) **Aama** (mother) at home: calls, messages, the reason to come back; (2) **Dinesh bhaiya**, the cousin who found the job; (3) **Bisht-ji**, no, avoid same surname: the dispatcher **Joshi-ji** at the Haldwani depot; (4) **Ustad Karan Singh**, the old driver who rides the first trip and teaches; (5) recurring roadside faces (dhaba owner, a bus conductor, army convoy havildar) who send small jobs and notes. Names are placeholders to be checked with Kumaoni speakers.
- **Voice and language:** Hindi and English subtitles, Kumaoni flavour in the dialogue and ambience; recorded voice later (budget), text + ambience first.

## 2. The opening, minute by minute (about 10 minutes to the first free drive)
The producer's references: how GTA opens, how ETS2 opens (profile -> HQ city -> garage). Ours:
1. **0:00 Black, sound only (15 s).** Pre-dawn village: a cowbell, wind in the pines, a pressure cooker, a distant bus horn on the ridge. Title card in truck-art lettering: the game's name. (Skippable at any time with one key.)
2. **0:15 Dawn at the village (60 s, in-engine, the Kumaon level's valley with the sky/weather system at golden hour and mist).** Camera drifts down terraced fields to a house; Aama on the veranda with tea; Hima on the step with the logbook and a phone message from Dinesh: "Haldwani depot is hiring drivers. Come today." A few quiet lines, no more.
3. **1:15 The road to the depot (90 s, cinematic montage, in-engine).** From the window of a hill bus (we own the bus model; the interior is a shell, so we show the road through the window and the driver's hands): hairpins, Kainchi Dham's temple, the lake at Nainital, Bhimtal, the plains opening at Kathgodam, Haldwani's heat. This is also the best trailer footage and shows the whole map in 90 seconds. Laid over it: the father's voice-less notes appearing as handwriting.
4. **2:45 Haldwani depot (2 min, short first-person walk: the first control).** Walk through a yard of trucks (the player's first free movement is walking; the only on-foot part of the game). Joshi-ji tests him: "Papa ka naam suna hai... chalao, dekhte hain." He hands over keys of the company's old truck (the Yak 6x4) and says the rule: one trip Haldwani -> Nainital, Ustad rides with you.
5. **4:45 Start, the first real control (this is the tutorial and it is diegetic).** In the cab: **engine off, handbrake on** (as the game really starts): the prompt "press E". Ustad sits in the passenger seat and speaks in short lines: start the engine, release the handbrake, pull away, shift, take the first hairpin, use the engine brake downhill. Every line is a hint card that can be switched off; a "driving school" mode lets experts skip him.
6. **6:00 The first job: Haldwani -> Nainital (NH109, about 28 real km, 1,234 m of game road on the hero stretch).** Real hairpins, a landslide-warning board, a bus coming down that you must let pass. Ustad tells one story from the father at the Kainchi bend. At the Nainital gate he steps out: "Ab tumhari gaadi hai. Ghat sambhal ke."
7. **9:00 Delivery, first pay (Rs 1,800 minus fuel, a receipt screen, the loan bar moves by 7 %).** A message from Aama. The world map opens: three pins (Almora, Nainital, Haldwani). **Free play begins.**
For returning players and testers: "New game" plays the story intro, "Free drive" skips it and starts on the world map (the three-pin start already in `WORLD_MAP.md`); a skip button is always on screen.

## 3. The shape of the whole game (three acts, then the regions)
- **Act 1, "The ghat" (Kumaon, about 8-10 hours):** local jobs around Haldwani, Nainital, Almora; licence class 1; learn brakes, gears, hairpins, wet roads; first monsoon week; the first loan payment. Ends with the first night run in fog to deliver medicine/apples to a village.
- **Act 2, "Long roads":** longer routes (Pithoragarh, Munsiyari, Dharchula), heavier cargo, trailers, landslide closures with detours, the winter snow line above 2,000 m, a bad month where the truck breaks down and he must borrow. The father's logbook reveals the last route he drove and why.
- **Act 3, "Own truck":** the loan is cleared, he buys his own truck, fits it out (truck art by the player!), and chooses: stay in Kumaon or take the long freight roads to Himachal, Ladakh and western Nepal (the regions already built as data). End state: not a "win" screen but open freight career; the bus career is a later expansion, kept from `GAME_DESIGN.md`.
- **The always-on loop** under the story: job board -> load -> drive -> deliver -> pay -> upgrade, like ETS2, but with consequences that only hills have (brake fade, fog, closures, narrow-road etiquette with the hill traffic).

## 4. Why this is better than "pick a truck and go" (the producer's bar: an award-winning game)
- A reason to care about every hairpin (the father's notes), a goal bar that is emotional and measurable (the loan), and a tutorial that is a person, not a pop-up.
- The first ten minutes are our trailer and our Steam page screenshots, and they teach the map, the controls and the tone before the player has been asked to understand a single menu.
- It uses what we already have or are building: the level, the world map, the sky/weather system (golden hour, mist, monsoon), the hill traffic behaviour (the bus you must let pass), the camera views (cinematic view 7), the truck and the HUD (engine off, handbrake, hint cards), the UI session (new game / free drive / loan bar / logbook screens).

## 5. What has to be built (order, owner, model)
1. Story data and flow in the UI core: new game vs free drive, a mission/beat system (plain-C++ core with tests), the loan and logbook screens: UI session.
2. The intro montage as a Sequencer asset using the cinematic camera, sky presets and a hill-bus window rig: main chat with the sky and camera sessions.
3. The depot and the on-foot walk (a small level piece, the walk controller, 3 character models): assets session; characters via MetaHuman or modelled in Blender (decision at the time).
4. Ustad's tutorial script as data (hint cards, triggers on the real vehicle state: engine off, handbrake on, hairpin ahead, brake heat): driving session, tests first.
5. Writing: dialogue in Hindi and English with Kumaoni flavour, to be checked by native speakers.
Budget rule: if time is short, the first version is: title + dawn shot + the bus-window montage + the cab with Ustad's hints; the walking part can wait.
