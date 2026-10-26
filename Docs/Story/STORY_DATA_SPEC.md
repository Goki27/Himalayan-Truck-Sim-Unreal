# STORY_DATA_SPEC: the story as data (for the UI and mission code)

Part 6 of the writing package in `Docs/Story/`. The machine-readable story lives in `Data/Story/*.json` (UTF-8, no byte-order mark). The code that reads it never parses prose: it loads these files, checks them against the list of triggers (`TRIGGERS.md`), and reacts. Everything below is the contract; the check script `claude_temp/story/validate_story.ps1` (PowerShell, no Python) enforces it.

**Status: DRAFT 1.** Written 2026-10-26. No code reads these files yet; the loader is a task of the UI session (`STORY_HANDOVER.md`). Plain JSON, one array per file; a loader written in the plain-C++ style of `UI/Core` (`HtsUiFile`) can read them with the strict JSON reader already used by the world map (`HtsWorldJson`).

## 1. Files

| File | What | Master of |
|---|---|---|
| `triggers.json` | every trigger name, its arguments, status (exists, derive, new, design), source | `TRIGGERS.md` (generated) |
| `story_meta.json` | the manifest, people (speakers), places, named road features, calendar windows, flags, the loan, limits | all ids that other files use |
| `missions.json` | the twenty-one story missions: route, cargo, gates, rewards, beats, fallbacks | `STORY_STRUCTURE.md` section 3 (the markdown table is indicative; the JSON wins where they differ) |
| `dialogue_opening.json` | the opening and the first trip (OP.*, HC.*) | `SCRIPT_OPENING.md` |
| `dialogue_act1.json`, `dialogue_act2.json`, `dialogue_act3.json` | missions M02 to M20 and the epilogues (M*.*, HC.M*, EP.*) | `SCRIPT_DIALOGUE.md` |
| `dialogue_people.json` | phone pools of Aama, Pooja, Dinesh, Joshi-ji, Madam Lohani; Ustad's call-ins; Bhuwan da | `SCRIPT_DIALOGUE.md` |
| `radio_pool.json` | Kumaon Awaaz FM and the regional radio items | `SCRIPT_DIALOGUE.md` |
| `logbook.json` | the father's 80 pages | `LOGBOOK_PAGES.md` |
| `moments.json` | road moments, original road signs, truck-art slogans, reactions, reply chips, the tea trail | `ROAD_LIFE.md` (generated) |

Load order: `triggers`, `story_meta`, `missions`, the dialogue files, `logbook`. The manifest in `story_meta.json` lists them. A file that fails to parse or fails the checks in section 5 stops the story (the free game still runs; the log says which check failed).

## 2. Schemas

### 2.1 Dialogue entry (all dialogue files; the `entries` array)

```json
{"id": "M02.006", "mission": "M02", "speaker": "ustad", "channel": "cab",
 "trigger": "veh.brake.temp.warn", "args": {"c": 250},
 "conditions": ["mission:M02:active", "passenger:ustad"],
 "text_hi": "ब्रेक गरम हो रहे हैं। गियर और नीचे, पाँव उठा।",
 "text_en": "The brakes are heating. Lower the gear, lift your foot.",
 "tags": ["tutorial"], "once": true}
```

| Field | Type | Meaning |
|---|---|---|
| `id` | string, unique over all files | `OP.nnn` opening, `HC.*` hint card, `Mnn.nnn` mission, `PL.<person>.nnn` pool, `RD.nnn` radio, `EP.nnn` epilogue |
| `mission` | `M01` to `M20`, `POOL` or `EPILOGUE` | which mission owns the line (`POOL` and `EPILOGUE` are never gated by one mission) |
| `speaker` | person id of `story_meta.json` | a person, `hint` (HUD voice), `title` (title cards) or `dev` (logbook captions) |
| `channel` | `title`, `village`, `bus`, `depot`, `cab`, `phone`, `msg`, `roadside`, `radio`, `hint`, `ui`, `logbook_caption` | how the line is shown: `cab` and `roadside` = spoken, subtitle; `phone` = spoken through a phone filter; `msg` = text card with a soft tone (3 lines); `hint` = a HUD card (never voiced); `ui` = an interface string |
| `trigger`, `args` | a name of `triggers.json`; an object whose keys the trigger declares | `args.id = "any"` on a `job.*` trigger means any job; arguments are compared for equality, except the `.above`, `.below`, `.reached` thresholds |
| `conditions` | array of strings (vocabulary in `TRIGGERS.md`) | all must hold when the trigger fires; a leading `!` negates |
| `text_hi`, `text_en` | Devanagari; English subtitle | `{key:Action}` = the key label of the control table (`Vehicle/Core/HtsVehControls.h`, `Action` enum names); `{driver}`, `{town}`, `{minutes}`, `{load}`, `{limit}` = runtime values |
| `group`, `weight` | string, number (default 1) | alternatives of the same moment: pick one by weight, never the one played last |
| `once` | bool | play once per career (the story state remembers it) |
| `cooldown_s` | number | do not play again for this many game seconds |
| `skip` | `"must"` | the first skip key does not skip this line (the second does) |
| `tags` | strings | `kumaoni:<word>` and `*_review` = native review; `clue:C1..C7`, `level_b` (hidden at dark level A), `design_only` (waits for a region level), `optional` (may be cut), `page:LB.nnn` (equal to a logbook page), `verified:*` / `needs_check:*` (fact status), `tutorial`, `story`, `hint`, `ui`, `choice` |

**Playing rules (the story player):**
1. When a trigger fires, collect the entries with that trigger name whose `args` match and whose `conditions` hold.
2. Drop entries with `once` that were played, and entries within `cooldown_s` of their last play; drop `level_b` entries at dark level A; drop `design_only` entries unless the region exists.
3. Among entries of one `group` choose one by `weight`, not the last played. Entries without a group all play, in file order, one after another.
4. A line never freezes the truck. Voiced lines queue (one speaker at a time); a line that has waited more than 8 s in the queue is shown as text only; a hint card replaces the older card of the same trigger.
5. A skipped line is written to the logbook "messages" page (`story.line.skipped`); a skipped teaching line (tag `tutorial`) returns once as its hint card.
6. `story.line.played` is raised for every line shown, so the state is saved (`once`, last played).

### 2.2 Logbook page (`logbook.json`, `pages`)

`id` (`LB.001` to `LB.080`), `page`, `title_hi`, `title_en`, `text_hi`, `text_en` (at most 140 characters each, the last page is the exception), `ink` (`blue`, `pencil`, `red`, `tea`), `date` (optional `mm-dd`, written on the page), `place` (place id), `category`, `trigger`, `args`, `conditions` (reveal), `tip` (also a loading-screen tip), `clue`, `basis` (the source of the driving advice), `tags`. A `fallback:<trigger>:<id>` tag names the trigger to use when the main one is a "design" trigger that does not exist yet.

### 2.3 Mission (`missions.json`)

`id`, `act`, `title_hi`, `title_en`, `kind` (`drive`, `test`, `garage`), `status` (`buildable` or `design_only`), `from`, `to`, `via` (place ids), `cargo` (id of `Data/Jobs/cargo.json`), `tonnes`, `actual_tonnes` (when the slip lies), `alt_tonnes` (M16), `truck` (id of `trucks.json` or `own`), `table_km` (our road, `routes.json`), `real_km` and `real_km_status`, `climb_up_m`, `max_grade_pct`, `deadline`, `start`, `weather`, `window` (id of a calendar window), `passenger` (`ustad`, `pant` or null), `special` (text list), `gates` (`flags`, `deliveries`, `reputation`, `licence`, `loan_paid`, `money`; a flag written `a or b` accepts either), `rewards` (`reputation`, `licence`, `fixed_pay_rs`, `gift_rs`, `flags`, `loan_effect`), `beats` (list of `trigger`, `args`, `does`), `fallback`, `dependencies`, `clues`.

**A mission appears on the job board** (`story.mission.available`) when all `gates` hold and the calendar window (if any) is open or its fallback has run. Accepting it is the normal `job.accepted`; the story adds the passenger, the weather preset, the start time and the scripted pay. **A mission completes** at `job.delivered` for its id (or the garage purchase for M17); then its `rewards` apply and `story.mission.completed` is raised. Missions can never be lost: a failed or abandoned job is offered again.

### 2.4 `story_meta.json`

- `people[]`: `id`, `name_en`, `name_hi`, `role`, `channels`, optional `optional`, `design_only`, `review`.
- `places[]`: `id`, `source` (`jobs_places`, `kumaon_places`, `story_invented`, `design_only`), `name_en`, `name_hi`, `lat`, `lon`, optional `game_x`, `game_y`, `note`. A `place.entered` trigger fires inside a radius (the economy's yard radius; 150 real metres for a dhaba or a village centre, 400 for a market).
- `features[]`: named bends (`teen_dhara_mod`, `do_peepal_mod`) for `road.feature.entered`; the level builder places them by order along the road.
- `windows[]`: `id`, `from`, `to` (`mm-dd`), `mission`, `fallback` (`next_free_day`, `shift_line`, `none`), `source`.
- `flags[]`: every flag the data may set or test.
- `loan`: the debt (Rs 25,000), its parts, the milestones, the recommended ledger mapping.
- `limits`: the text limits the check enforces.

## 3. State the game must save (with the career)

`story.flags` (a list), `story.missions` (`locked`, `available`, `active`, `completed` per id), `story.played` (id → last game time, count), `story.pages` (revealed page ids and their date), `story.choices` (M16, M20, the wall rule), `story.dark_level` (A or B), `story.windows` (which ran, which fell back), `story.messages` (skipped story lines for the logbook). The story state is saved with the career file of `HtsUi::CareerState`; an old save without it starts the story at M01 only if the career has zero deliveries.

## 4. Settings the story needs

`story.mode` (New career with story / Free drive without), `story.dark_level` (A or B), `hints.cards` (on or off), `hints.ustad` (voice on or off; "driving school"), `language` (Hindi, English, both), `subtitles` (on), `text_size`.

## 5. Validation checklist (all pass on 2026-10-26)

Run `claude_temp/story/validate_story.ps1`. It prints PASS or FAIL.

| # | Check | Result |
|---|---|---|
| 1 | every file parses as JSON | PASS (10 files) |
| 2 | trigger names are unique | PASS (141) |
| 3 | every `trigger` of every dialogue entry, page and mission beat is in `triggers.json`, and its `args` keys are declared there | PASS |
| 4 | dialogue ids are unique; every `speaker` is in `people`; `text_hi` has Devanagari and `text_en` is not empty; no stray Latin letters in `text_hi` outside placeholders; length limits (hint 70, subtitle 2 x 42, message 3 x 42, radio 20 s); variant groups have 3 to 5 members | PASS, 0 warnings |
| 5 | every condition has a known kind; `mission:` and `place:` and `passenger:` conditions name real ids | PASS |
| 6 | every place id used (`place.*` args, pages, missions, conditions) is in the place registry; jobs places have the coordinates of `Data/Jobs/places.json` | PASS |
| 7 | missions: cargo ids in `cargo.json`; tonnes inside the cargo range; the cargo's licence is not above the gate; truck ids in `trucks.json`; `table_km` equals the sum of the `routes.json` pairs along the route; table/real ratio between 0.4 and 1.15 | PASS (median ratio 0.60) |
| 8 | the logbook has 60 to 100 pages (80); ids match page numbers; ink is valid; text length | PASS |
| 9 | every `story.page.revealed` points to a real page; every `page:` tag equals its logbook page text (the opening captions) | PASS |
| 10 | every `{key:Action}` placeholder is an `Action` of the control table | PASS |
| 11 | every flag used in a condition or a mission is in `flags` | PASS |
| 12 | every calendar window id used exists | PASS |

**What is not checked by a script (done by reading):** whether a spoken line reads naturally (an independent Hindi proofread was done on 2026-10-26 and its findings applied); whether the real-world facts are right (marks ✔ and ◐ in the documents); whether the driving advice is right for a real heavy truck (`LOGBOOK_PAGES.md` lists the 20 pages that need a hill driver); whether the story hangs together (`STORY_STRUCTURE.md` section 7).

## 6. How to add or change something

1. Add the entry to the right JSON file with a new unique id; use only trigger names, speaker ids, place ids and flags from the registries (add a registry entry first if needed).
2. Run the check script; fix every FAIL.
3. Regenerate the markdown (the three `gen_*.ps1` scripts in `claude_temp/story/`); commit the JSON and the markdown together.
4. A new trigger goes into `triggers.json` with its status; if it is "new" the owner session is named in `TRIGGERS.md`.

## 7. Sources

`Data/Jobs/cargo.json`, `places.json`, `routes.json`, `trucks.json`, `economy.json`; `Data/World/progress_rules.json`; `Source/HimalayanTruckSim/UI/Core/*` (flow, notifier, loading model); `Vehicle/Core/HtsVehControls.h`; the files of this package.

## 8. Break tests of the check itself (2026-10-26)

The check was attacked with ten deliberate faults in a copy of the data (`claude_temp/story/mut/`): a mistyped trigger name, a duplicate id, an unknown speaker, a missing logbook page, a wrong kilometre figure, a Hindi line in Latin letters, an unknown place id, an unregistered flag, an unknown key placeholder, an unknown cargo id. **All ten were caught** (nine on the first run; the tenth, a flag typo, first landed in a tag, not a condition, so the mutant was moved and caught on the second run). The unmutated data passes with 0 failures and 0 warnings. What the check cannot catch is wrong content that is well formed: a wrong fact, a mistranslation, an unnatural line. Those are the reviews of `STORY_OPEN_QUESTIONS.md` section B.

## 9. `moments.json` (added the same day)

Arrays: `moments` (`id` MO.nnn, `mood` funny/tender/awe/tense, `trigger` and `args` as for dialogue, `conditions`, `rarity` common/uncommon/rare, `cooldown_s`, `staging` (English description for the level, traffic and animation people), `lines` (`id`, `speaker`, `text_hi`, `text_en`), `systems` (what it needs), `tags`), `signs` (SG.nnn: `text_hi`, `text_en`, `placement`), `truck_art` (TA.nnn), `reactions` (dialogue entries in the same schema as the dialogue files, mission `POOL`), `replies` (`id`, `to` = the id of an Aama message of channel `msg`, 2 or 3 `chips`, each with `text_hi`, `text_en`, `answer_hi`, `answer_en`), `tea_stops` (TS.nnn: `place`, `name_*`, `dev_note_*`). The playing rules are those of 2.1; a moment never takes control of the truck; a reply chip never changes the plot and is optional. The check script validates all of it (check 13: ids, moods, rarities, triggers, speakers, Devanagari, reply targets, tea-stop places, at least 20 signs).
