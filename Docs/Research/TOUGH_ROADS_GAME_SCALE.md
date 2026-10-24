# Tough roads at game scale: what is possible, and a first slice (proposal, 2026-10-24)

Written by the main session during the night; nothing of this is built. It answers one question that `TOUGH_ROADS.md` leaves open: *the prepared roads are 6 times straighter than the real ones; how many real hairpins can the game actually carry?*

## 1. The scale makes a 1:1 copy impossible
- Horizontal scale 1 : 19 (`mapspec.py`), vertical 1 : 10. A real hairpin of radius 10-25 m is 0.5-1.3 m in the game: no truck can drive it (a truck needs 22-23 m between the outer wheel tracks at full lock, `Docs/DRIVING.md` row "minimum turning circle", so about 11-12 m outer-wheel radius).
- So a game hairpin has to be a **truck-scale switchback**: centre-line radius 14 m or more, 6-7 m of road, legs of 20-30 m on both sides. One bend of 180 degrees needs about 44 m of road (pi x 14) plus its legs: **one hairpin per 70-90 game metres at most** = one per 1.3-1.7 real km.
- Real hairpin climbs have one every 150-500 real metres (the research counts 7,388 hairpins on the roads of the map). At game scale that is one per 8-26 game metres: 3 to 10 times more than fit. **The game can show every real hairpin region, but not every hairpin**; each real stack of n hairpins becomes about n / 3 to n / 10 game switchbacks, in the same place, keeping the same character (a stack of tight bends on a steep face).

## 2. What the data can say today
- `tough_osm_curve.py` (research, reference only) found the real hairpin events (>= 150 degrees in 80 m) and sharp bends (>= 60 degrees in 40 m) in the original OpenStreetMap geometry; the prepared network keeps one vertex every 5 game m (95 m real) and cannot carry them.
- The bend opener (I117, N43) *removes* bends the carve cannot hold: tight bends of the numbered roads 513 -> 108. The restore stage presses restored stretches to a drivable grade. Both go the opposite way of this proposal and have to know about it (a protected flag on a game switchback).

## 3. Proposed first slice (small, measurable, reversible)
1. **Detector first** (a new acceptance test, N45, report only at first): per toughness class of the research (T3+ stretches of 10 km) the game hairpins per km of the final network against the capped target min(real events, length / 80 m). Numbers go into the run report; nothing is changed yet. Today: 90 hairpin-like bends on the whole network.
2. **Switchback insertion** as a plugin stage after the restore stage and before the pads (`HtsNetworkOps::InsertSwitchbacks`): for every real hairpin stack on a T3+ road, replace a straight stretch of about 80 m by a zigzag of two radius-14 m arcs between legs that run along the contour (offset 25-30 m across the slope); the vertical profile keeps the grade limit of the class (the stretch gets the length it needs to climb); mark the roads `switchback` so the bend opener, the thinning and the stack stage leave them alone.
3. **Tests**: unit tests on synthetic slopes (the zigzag fits the grade, the radius is 14 m or more, no overlap with the road itself, the ends meet the old road without a kink), bench scenarios, N11 (grade), N40 (nothing removed), N43 (no new tight bend by the old definition), a drive test of the traffic and driving sessions through one stack.
4. **Natural cliffs beside the hard roads** (section A2 of `NEXT_STEPS.md`) is independent and can go first: for T3+ stretches keep the natural ground (narrow the bench, let the apron be the retaining wall). It changes the carve only, not the road lines.

## 4. What it costs and what it risks
- Moves the road lines of T3+ stretches again: everything placed relative to the roads goes stale (signs, gantries, landmarks, forest, rocks, buildings, the lane graph: `ENGINEERING_RULES.md` rule 8); the refresh chain (now C++ only) rebuilds all of it, a run of about 5 minutes plus the editor refresh.
- Effort: detector and report half a day; the insertion stage with tests 2-3 days; the cliff carve 1 day.
- Decision needed from the producer: accept **fewer hairpins than the real road** (capped by what a truck can drive, 3-10 times fewer on dense stacks) in exchange for hairpins you can really drive, and the toughness tiers where it starts (proposal: T4 and T5 first, i.e. the 11 roads at 70+ of `TOUGH_ROADS.md`, then T3).
