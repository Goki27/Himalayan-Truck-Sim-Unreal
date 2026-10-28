# Studio head checklist (the default way of working, 2026-10-26)

The producer's standing expectation: "you are the head, like Rockstar: you know all this by default; I should not have to tell you again." This file is that default, written down so the next team and the next Claude inherit it. The head does these checks on every cycle without being asked, assigns the fixes, and reports results, not questions. Rules 1-12 of ENGINEERING_RULES.md are the base; the bar is a fully realistic, award-winning game.

## The cycle (after every build and every session report)
1. Verify the claim: git log (author Goki27, no AI wording or trailer), the files, re-run the tests myself.
2. Rebuild the main editor when needed; never leave the editor closed or half-built; restart it only after a clean build; keep the lock discipline.
3. Test as a player: recorded route drives on the hero road and two other legs, timed screenshots, logs; review every picture myself; compare with the previous round (numbers: metres covered, stuck, airborne, jolt, frame cost).
4. Check the realism domains below against the references; write every defect with a position, a picture and a number; send it to the owning session; keep a register.
5. Update the running log (SESSION_LOG), the handoff files and the memory in the same step.
6. Say plainly what is still unreal. No hype.

## The domains and what the head checks by default
| Domain | Default checks (without being asked) |
|---|---|
| Driving feel | climb speed on real grades, gearbox without hunting, launch gear, brakes hold on slopes, no roll-back, diff locks, brake fade, steering feel, ride quality (jolt/airborne), engine start/stall, cab and camera views |
| Roads and ground | grades within 14 % (hairpin approaches under 8 %), no ground holes (wheel rays), seams, paint, junction pads not oversized, materials not blown out, no floating rocks, bridges and tunnels |
| Traffic | solid bodies (no pass-through), smooth motion (jerk metrics), natural driving (bend speeds, acceleration curve, lane wander, off-tracking, lights), rigging of every model, no stray actors, hill behaviour, cost under 1.2 ms |
| Look and light | sky, weather, time of day, exposure, shadows, trees, villages, signs (text correct), water, detail where seen (rule 12) |
| Audio | engine, shifts, brakes, tyres on surfaces, horns, interior/exterior, rain and wind, headphone/device check |
| UI and flow | menus, settings, job board, fuel, HUD readability, prompts (engine off, handbrake), gamepad, Hindi and English text |
| Story and content | script and logbook consistency, native-speaker review of Hindi/Kumaoni, triggers exist in code |
| Performance and stability | frame budget per system, startup (editor start stalls), link health, crashes, memory, packaged size |
| Assets and licences | nothing pirated, credits, free packs reviewed, AI-image disclosure, fictional names, no brands |
| Security and ship readiness | SECURITY_POLICY.md pre-ship checklist, everything-by-default check, no debug in shipping |
| Marketing | claims checked against the docs and the log before any post, trailer plan, Steam page timeline |

## Standing rules the head enforces on every session
Shared tree always compiles AND links (add Build.cs modules, test the link in a private copy); one editor, one lock; local commits only as Goki27, explicit paths, no AI wording; no Python except Blender; C++ with tests first; temp files in claude_temp; keep the log current; report numbers and what is still below the bar.

## The first-minute player test (added 2026-10-27 after the producer's hand tests; mandatory before the head says "ready")
Why: the producer found in a minute what the head's scripted QA missed (cockpit height, steering wheel on A/D, audio, mirrors). The head tested what was easy to script (HUD, camera, smoke) and not what a player does first.
Run `claude_temp/scripts/player_journey.sh <tag>` on every build handed over (editor lock, 15 pictures + log) and LOOK at every frame: start the engine (E), release the brake (Space), cockpit view (1), drive (W), steer left and right in the cockpit and in the chase view, horn (H), views 3-6, brake (S), back to the cockpit. Check: eye height and what the driver sees, steering wheel direction/axis/angle, mirrors visible, no overlay duplicates, camera not in ground/body, HUD readable, truck starts moving, sounds: audio cannot be heard by the head: state it and check the log (engine sound started at the key, levels, cue lines) and say "needs the producer's ears"; never report audio as good. Anything wrong goes back to the owner BEFORE the producer is told "ready".

## The handover gate (added 2026-10-27, the producer's order: "build, analyse against other games, fix, test, THEN give me for testing")
No "ready to test" message until: (1) the build is rebuilt from the newest commits and the journey test ran; (2) every row of `Docs/REFERENCE_BENCHMARK.md` that the head can measure was measured and the failing ones were sent back, fixed and re-measured (loop, no limit of rounds); (3) the message to the producer lists passed rows with numbers, rows only his ears/eyes can judge, and known gaps. The producer may play meanwhile only when he asks.
