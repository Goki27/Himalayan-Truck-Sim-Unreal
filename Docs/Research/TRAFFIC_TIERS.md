# Traffic tier clocks: the decision for Tier B and Tier C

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

## What this does not decide yet

- The exact `NextDecisionTime` jitter (vehicles should not all decide on the same tick) — stagger by vehicle id at spawn, as the spawn planner's own rate limiting already does for spawns.
- Whether Tier C needs the collision guard at all (its "no lateral play" promise plus a leader/follower-only gap should make most of what the guard catches moot at that distance; measure before cutting it).
- The actual budget split between the planner's rate limiting (already built) and this throttle — they are not the same lever: the governor controls *how many* vehicles exist per tier, this controls *how often* each one thinks.

Next step when this is picked up: implement the throttle in `TrafficWorld::Step` (a `NextDecisionTime` field on `WorldVehicle`, a tier lookup from the nearest observer distance, the three behaviour branches above), with the existing hero-road recipe (`Debug_SpawnHero`) and a new promotion/demotion test (a vehicle followed across a tier boundary mid-decision must show no jump in `S`, `D` or `V` beyond normal driving) as the proof.
