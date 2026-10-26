# Docs/Story: the storyline and script of Himalayan Truck Sim

Cargo Craft Games. Written 2026-10-26 from the approved proposal `Docs/STORY_AND_OPENING.md`. Plain Markdown (UTF-8); Hindi in Devanagari with an English line beside it. This folder is meant to be shared with the next team. **Start with `STORY_SUMMARY.md` (five minutes).**

| # | File | What | Read it if you are |
|---|---|---|---|
| 0 | `STORY_SUMMARY.md` | the whole story on one page, findings, decisions, who builds what | everyone |
| 1 | `STORY_BIBLE.md` | premise, themes, tone and the "never" list; the world and the year; the people; the company; real places with true details; language policy; sources | writer, art, audio, localisation |
| 2 | `STORY_STRUCTURE.md` | three acts; the father's last night (the truth and seven clues); 21 missions with job parameters; unlock rules; set pieces; endings; checks | design, UI, jobs |
| 3 | `SCRIPT_OPENING.md` | the first ten minutes, shot by shot, with camera, sound, music, hint cards tied to triggers, skip rules (generated lines) | cinematics, audio, UI, driving |
| 4 | `SCRIPT_DIALOGUE.md` | every line, with speaker, trigger, conditions, length, variants, flagged words (generated) | writers, translators, actors |
| 5 | `LOGBOOK_PAGES.md` | the father's 80 pages: place, reveal trigger, loading tip, basis of the advice (generated) | UI, writers, a hill driver |
| 6 | `TRIGGERS.md`, `STORY_DATA_SPEC.md` | the 141 triggers the story may use, with their status (generated); the data schema and the 12-point check | programmers |
| 7 | `STORY_OPEN_QUESTIONS.md` | decisions for the producer; native-speaker and cultural reviews; facts to check; findings in the project data | producer, reviewers |
| 8 | `STORY_HANDOVER.md` | what each session must build, with priorities and tests | the other sessions |
| 9 | `STORY_AWARD_BAR.md`, `ROAD_LIFE.md` | the award bar, the emotional map, the pitch; the moments, signs, reactions, reply chips and tea trail (generated) | producer, writers, level and audio |
| data | `Data/Story/*.json` | the machine-readable story: triggers, meta (people, places, windows, flags), missions, dialogue (6 files), logbook, moments | code |

**Master and generated files.** The JSON in `Data/Story/` is the master. `TRIGGERS.md`, `SCRIPT_DIALOGUE.md`, `LOGBOOK_PAGES.md` and the line tables of `SCRIPT_OPENING.md` are generated from it by PowerShell scripts (no Python), which live outside the repository in `D:\HimalayanTruckSim_UE\claude_temp\story\` (`gen_triggers.ps1`, `gen_dialogue_md.ps1`, `gen_logbook_md.ps1`, `gen_opening_md.ps1`, the template `SCRIPT_OPENING.tpl.md`, and `validate_story.ps1`, the 12-point check). Edit the JSON, run the check, regenerate, commit both. The other files are hand-written.

**Status marks used everywhere:** ✔ verified on a web page in this session; ◐ common knowledge, to check; ⚑ native speaker or cultural review needed.

**Rules the writing follows (the producer's):** fictional names only, no real brands, operators or private persons; a respectful, never mocking portrayal of Kumaon and its neighbours; the story never blocks the driving and every line is skippable; no villain (the mountain is the enemy); Hindi and English text first, recorded voice later.

**The award-level pass (added the same day):** `STORY_AWARD_BAR.md` (what juries reward, who relates to what, the emotional map, an honest scorecard, the pitch kit, the quality gates) and `ROAD_LIFE.md` (generated from `Data/Story/moments.json`: 28 road moments, 20 original road signs, 10 truck-art slogans, 12 reactions, 8 reply chips for Aama, the father's tea trail).
