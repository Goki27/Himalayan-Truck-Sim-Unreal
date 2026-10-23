# Game design - premise and careers (producer, 2026-10-18)

## Pillars (producer)
1. **Realism** - real Kumaon geography, real road widths and markings, real trucks' weight and power, PC look (ETS2 / SnowRunner / The Bus bar).
2. **Best optimisation** - 60 fps at 1080p High on the target laptop; streaming, instancing, budgets (DECISIONS.md D5).
3. **The toughest hills players love** - steep ghats, hairpins, single-lane roads with give-way, landslides and weather;
   hard but fair, rewarding to master.

## Premise
A young Indian man from Kumaon is unemployed and looking for work. He can take one of two driving jobs:

| Career | Build order | Start | Loop |
|---|---|---|---|
| **Truck driving** | **first - everything is built for this** | drives a company truck, no money | takes cargo jobs from the company; later buys his own truck (ETS2-style progression) |
| **Bus driving** | later, after the truck game is complete | drives a company bus | picks passengers up at a stop, drops them off along the route at their stops (Fernbus / The Bus loop) |

Both careers share the same world: Kumaon map, roads, traffic, weather, time, economy (fuel, tolls, fines, pay in real km),
vehicle physics base, damage, job board. The bus career only adds passengers, stops, timetables and the bus vehicle class.

## What the map build has to carry for both careers (do it now, cheap)
- **Bus stops and bus stands** are road furniture: a pull-in bay on NH/SH, a shelter + sign at villages, a bus stand in
  every town (Haldwani, Nainital, Almora, Pithoragarh, Bageshwar, Champawat, Ranikhet, Kashipur, Rudrapur, Tanakpur,
  Lohaghat, Dharchula, Munsiyari, Kausani, Bhowali, Bhimtal). Source: OSM `highway=bus_stop`, `amenity=bus_station`
  (fetch with the next Overpass run; not in the current roads.json). Placed like the km stones: never in a lane (R8).
- Towns get a **company depot** (truck career) and a **bus stand** (bus career) as spawn / job points.
- Road widths already follow IRC, so a 12 m bus fits every NH/SH; ODR hairpins (14 m inner radius) are bus-feasible.

## Naming
Fictional operator names only (standing rule). Placeholder: "Kumaon Hills Transport" (truck), "Pahadi Roadways" (bus).
Real operators (KMOU, Uttarakhand Roadways) are not used.

## Story beats (first pass, to be refined with the producer)
1. Intro: home village, no job, a cousin mentions the depot in Haldwani is hiring drivers.
2. Choice screen: truck depot or bus stand (bus greyed out until built).
3. Truck: first job Haldwani -> Nainital (short, teaches the ghat); the company truck is the KrAZ-class rig.
4. Progression: pay -> licence class -> longer routes (Pithoragarh, Munsiyari, Dharchula) -> own truck.

> **Status 2026-10-23:** the start is now chosen on the world map (`WORLD_MAP.md`): three pins (Almora, Nainital, Haldwani), the first job is not fixed to Haldwani -> Nainital, and the start stats are placeholders in `Data/World/progress_rules.json` (reputation 0, licence 1, money Rs 25,000, unlock rules per region). The "no money" start and the first-job beat above predate this and are not yet reconciled.
