# Traffic tier clocks: the decision for Tier B and Tier C

## Rule above everything else: nothing the player can see may be fake (D43, 2026-10-23, producer studio decision)

Every tier, spawn, throttle and "director" decision below is bound by this first. The cost plan pays for it; it never trades against it.

1. **No in-view phantom pass-through.** The 60-second give-up that lets a column drive through another vehicle is out *in sight*: replace it with a real manoeuvre (the vehicle with the lower claim backs to the last lay-by or wide point, with the horn / hazard sequence already built). Out of sight the old removal rule may stay. Test: 1,000 randomised narrow-road runs, zero phantoms in view.
2. **Spawn and despawn only out of sight** (behind terrain, beyond the far radius, never in a mirror). No teleport, no pop, no rubber-banding of position.
3. **A tier changes nothing visible.** Same driver code in every tier (settled below), LOD cross-fade for meshes, the same materials, wheels turning wherever a wheel reads as more than about 3 pixels at Low, engine sound fading by distance with no sudden loudness jump.
4. **The decision-rate throttle only applies where the player cannot tell.** Far and mid vehicles only, smoothly interpolated every frame with stop-aware extrapolation between decisions; any vehicle within the player's sight distance decides every tick.
5. **Quality level (Low..Epic) scales counts and radii only, never behaviour.** A Low game has fewer cars, not dumber near ones.
6. **Density follows the real per-km table** (NH 8, SH 5, MDR 3, ODR 1.5, VIL 0.5, TRK 0.1): a lonely mountain road is both the realistic and the cheap choice. Never pad a road with traffic to look busy.
7. **A "director" may only bias *when and where* an out-of-sight vehicle starts** (an oncoming bus timed to appear round a bend) — once spawned it obeys the same rules as every other vehicle. No scripted theatre.

The cost plan that pays for the above, in order: profile first (per-phase timers, 300/600 vehicles, no cut before the numbers exist) — the decision-rate throttle below, with a safe between-decisions rule — worker threads over independent road/tier groups (ParallelFor; game thread only interpolates and draws) — tier-based engine-side rendering (actors only for tier A, instanced meshes for B/C, physics shells only in the contact ring) — a performance gate test (300/600 vehicles under a stored ms limit, like the roads benchmark).

Written 2026-10-23, before building it, so the next working session on `HtsTraffic` starts from a decision, not an open question. Background: the spawn planner and the budget governor (`Docs/TRAFFIC_SYSTEM.md` 13.1) exist; the thing they are meant to protect — the per-step cost of the traffic system — is not yet under control, because every vehicle the planner spawns still runs the full Tier A driver (meeting director, junction control, IDM, overtaking) regardless of how far it is from an observer. Measured on the hero road (NH109, High quality, ~290 vehicles, a loaded machine): 3.0-9.5 ms per 0.05 s step, against a High budget of 1.2 ms (section 11). The budget governor can shrink the population under load, but cannot by itself make the per-vehicle cost small enough that the population it allows is worth having.

## What section 7.4 already settled

| Tier | Clock | Model |
|---|---|---|
| A, near | 30 Hz | full driver: meetings, junction rules, overtaking, lateral position |
| B, mid | 10 Hz | "same decisions on a coarser clock; no horn voices, cheaper sight checks" |
| C, far | 2 Hz | "one-dimensional flow along the road: leader / follower, speed by class and grade, no lateral play" |

And 7.4's closing line, which is the real constraint on any design: *"A vehicle moves between tiers without a visible change: same state, only the clock and drawing change."*

## The decision

**Tier B and Tier C stay on the same `Driver` / `JunctionControl` / `TrafficWorld` code as Tier A.** No second, parallel simulation model, and so no state translation when a vehicle crosses a tier boundary — the promotion/demotion rule above is satisfied for free, because there is only ever one state. What changes per tier is which parts of one `TrafficWorld::Step` a vehicle takes part in:

1. **Decision throttling.** Each vehicle gets a `NextDecisionTime`. On a tick where `Now < NextDecisionTime`, it is not given a slot in the meeting director's participant list and its `Driver::Tick` is not called at all; its position is carried forward at its last computed `V` and `Accel` (a one-line kinematic extrapolation, clamped so it cannot run past where it would have stopped — it still has to respect the stop mark it already knew about). On a tick where `Now >= NextDecisionTime`, it gets a full `Driver::Tick` as today, and `NextDecisionTime` is set to `Now + 1/ClockHz[Tier]`. This is the only new piece of logic; everything else below is which inputs it is given.
2. **Tier A (30 Hz, every tick):** unchanged — full meeting director, full junction control, full driver.
3. **Tier B (10 Hz):** the measured time step experiment (13.1: dt 0.1 = 111 contacts/14 removed/19 deep pairs, dt 0.25 = 104/17/10 on the same 20 seeds) found the driver model itself holds up at a 4 Hz decision rate, so 10 Hz needs no change to the model, only the throttle above. It keeps the meeting director and full junction control — the complaint register's C01-C09, C17 (blind merges, deadlocks, signal stalls, narrow-road etiquette) are exactly the behaviours Tier B vehicles are still close enough to be seen doing wrong.
4. **Tier C (2 Hz):** "no lateral play" is read literally: a Tier C vehicle is excluded from the meeting director's participant list regardless of its decision clock (so it never claims a passing place, never triggers a stand-off), and its `D` is pinned to the lane centre every tick (no drift, no overtaking state). It still gets a `JunctionVehicle` entry in `JunctionControl::Step` every tick it is near one, the same way the player's entry works today (13.1) — cheap, and it is what keeps a Tier A vehicle from driving into a Tier C one at a junction — but its *own* verdict is only read on its decision ticks, at 2 Hz. Between decisions it follows the vehicle ahead on its own road only (no cross-junction `FindLead` walk), at the class-and-grade wanted speed already in `Driver::CruiseSpeed`, braking for anyone closer than the usual following gap. This is "leader / follower, speed by class and grade" without a second model: it is the existing driver with the meeting and cross-junction lookahead switched off and the clock slowed down.
5. **Promotion and demotion:** since every vehicle is a full `WorldVehicle` the whole time, moving tiers is just changing which list it is eligible for and how often `NextDecisionTime` fires — no position or state is translated, so there is nothing to cause a visible jump. A vehicle promoted into Tier A mid-stand-off, mid-overtake or mid-junction-wait resumes exactly where its last decision left it, because that is still its real state, not a reconstruction.

## Why not a second, cheaper model for Tier C

A true one-dimensional flow model (positions and speeds only, no `Body` rectangles, no `JunctionVehicle`) would be cheaper still, but every vehicle would need two representations and a translation step at every promotion and demotion — exactly the seam 7.4 says must not show. Given the measured cost is dominated by the meeting director and the cross-junction lookahead (both skipped above), not by the rectangle math itself, the saving from a second model looks small next to the risk of a visible pop at the tier boundary. Revisit this only if Tier C still costs too much after the throttle above is measured.

## Tried 2026-10-23 and reverted: cutting the meeting seat and the cross-junction lookahead for tier C is not safe as written

Built and measured before the decision-rate throttle itself (point 1 above): tier C excluded from the meeting director's participant list, and its `FindLead` call skipped outright (no virtual lead across a junction boundary, following only a same-road leader via the ordinary `Env.Bodies`). Both pieces individually broke an existing test (`Spawn_ThePopulationReachesTheDensityAndStaysUnderTheCaps`, a plain cross-roads scene where most of the population sits past the High radius and so is tier C by construction) with a real, new contact. Reverted in full (`WorldVehicle::Tier` and `TrafficWorld::SetVehicleTier` removed along with the two call sites — dead plumbing once the exclusions it supported are gone); 284 of 284 tests green again.

Why each one actually mattered, found by testing rather than assumed:
- **Cutting `FindLead` removes the one mechanism that gives a vehicle reaction distance for a slow or stopped body just beyond a junction it is approaching.** Without it, a vehicle only reacts once it has already handed over onto the next road and can see the body through the ordinary per-road list — by which point it can be too close to brake. This is the exact class of bug this session fixed early on for sight at joints (carrying sight across a merged junction); cutting the lookahead for distant traffic reintroduces it there.
- **Cutting the meeting seat removes the negotiation that keeps two vehicles meeting on a narrow road from occupying the same space** (who pulls in, who waits) — "no lateral play" was read as "the player will not see it drift," but it also means nobody arbitrates the meeting at all, and two tier C vehicles can simply fail to take turns.
- Neither cut was ever measured to save anything, either — the belief that these two were the dominant cost was architectural reasoning from section 7.4's wording, not a profile. **The next attempt at tier C's cost should profile first** (which part of `Driver::Tick` and `JunctionControl::Decide` actually takes the time at distance) rather than cut a named feature and hope.

What stands from the original decision: the **decision-rate throttle** (point 1 — a `NextDecisionTime` per vehicle, full `Driver::Tick` only on a decision tick, the same state the whole time so promotion and demotion show nothing) is a different lever from the two cuts above and was not tried this round. It still needs a safe rule for what happens to a vehicle's motion between decisions (simple constant-acceleration extrapolation is not obviously safe either, by the same logic that caught the two cuts above — it would need to at least respect the gap to whatever `Env.Bodies` already lists on its own road) and should be the next thing measured, in isolation, before any feature is cut again.

## What this does not decide yet

- The exact `NextDecisionTime` jitter (vehicles should not all decide on the same tick) — stagger by vehicle id at spawn, as the spawn planner's own rate limiting already does for spawns.
- Whether Tier C needs the collision guard at all (its "no lateral play" promise plus a leader/follower-only gap should make most of what the guard catches moot at that distance; measure before cutting it).
- The actual budget split between the planner's rate limiting (already built) and this throttle — they are not the same lever: the governor controls *how many* vehicles exist per tier, this controls *how often* each one thinks.

Next step when this is picked up: implement the throttle in `TrafficWorld::Step` (a `NextDecisionTime` field on `WorldVehicle`, a tier lookup from the nearest observer distance, the three behaviour branches above), with the existing hero-road recipe (`Debug_SpawnHero`) and a new promotion/demotion test (a vehicle followed across a tier boundary mid-decision must show no jump in `S`, `D` or `V` beyond normal driving) as the proof.
