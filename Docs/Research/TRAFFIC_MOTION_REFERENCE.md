# Traffic motion reference (how the AI vehicles should MOVE)

Written 2026-10-27 for the smooth-traffic task (producer: "the way they are driving does not look realistic"; the brain, i.e.
HtsDriver / MeetingDirector / junction rules, stays as it is: this is about the motion layer between the brain's targets and
what the player sees). Web reading only. Each number says where it comes from and how sure it is; the tests in
`Plugins/HtsTraffic/Tests/Test_Motion.cpp` use these numbers as their thresholds.

## 1. Speed changes (longitudinal)

| quantity | value | source, confidence |
|---|---|---|
| comfortable longitudinal jerk | about 1 m/s3; 2 m/s3 is the "acceptable" ceiling | driving-simulator study on pedestrian warnings ([arXiv 2112.09074](https://arxiv.org/pdf/2112.09074)) and a CAV longitudinal model ([arXiv 2001.00135](https://arxiv.org/pdf/2001.00135)) both use +-1 comfortable / +-2 acceptable; a 2025 trajectory framework uses +-0.9 ([arXiv 2509.01291](https://arxiv.org/pdf/2509.01291)). Good. |
| "small" vs "large" jerk in vehicle control | about 3 m/s3 small, about 10 m/s3 large | vehicle-control patents ([US 10471938](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/10471938)). Medium. |
| comfortable deceleration, most drivers | 3.4 m/s2 (11.2 ft/s2): about 90 % of drivers brake harder than this, so it is a design floor, not a typical rate | AASHTO via [TxDOT Roadway Design Manual 4.11.1](https://www.txdot.gov/manuals/des/rdw/chapter-4--basic-design-criteria/4-11-sight-distance/4-11-1-stopping-sight-distance.html), [Wikipedia: stopping sight distance](https://en.wikipedia.org/wiki/Stopping_sight_distance). Good. |
| hard braking for an unexpected object | above 4.5 m/s2 (14.8 ft/s2) for most drivers | same AASHTO literature ([Wikipedia](https://en.wikipedia.org/wiki/Stopping_sight_distance)). Good. |
| car drivers use only part of their car's acceleration | yes; loaded heavy trucks often accelerate at what the engine allows | AASHTO Green Book via [FDOT acceleration research](https://www.fdot.gov/docs/default-source/content-docs/rail/publications/studies/safety/4quad/AccelerationResearch.pdf). Good (qualitative). Heavy-truck figures by configuration: Danaher et al., SAE 2019-01-0411 (268 tests; not read, paywalled). |

What it means for the game: traffic acceleration and normal braking are jerk-limited to about 2 m/s3 (1 m/s3 for a gentle
start and the last metre of a stop). Emergency braking may be sharper and must look like it (the body dives). The brain today
limits jerk at 14 m/s3 braking and 6 m/s3 accelerating (HtsDriver.cpp, the `MoveTowards(LastA, ...)` line). That is a "large" jerk by the patent figure, so the
motion layer smooths what is SHOWN, or the brain's constants change (the hill session's file: asked, not done).

## 2. Bends (lateral)

| quantity | value | source, confidence |
|---|---|---|
| drivers pick their bend speed by lateral acceleration, and accept MORE of it on tighter bends | yes: "the maximum lateral acceleration developed was the major determinant of speed selection ... decreasing with increased curve radius" | TRRL study ([TRID 59610](https://trid.trb.org/View/59610)); Navin's test track at R 16 / 26 / 60 / 100 m ([TRR 1998](https://independent.academia.edu/FrankNavin)). Good (qualitative). |
| comfortable lateral acceleration (passengers, automated cars) | about 3 m/s2 within a preferred 2-4 m/s2 range; gentler bends: lower | 2025 test-track study, 28 participants ([TRID 2739352](https://trid.trb.org/View/2739352)). Medium. |
| drivers follow the radius, not the posted limit | yes, 96 curves | Chalmers real-traffic study ([research.chalmers.se 196576](https://research.chalmers.se/en/publication/196576)). Good. |
| cars vs loaded trucks and buses | no source separated them in this reading; trucks and buses use LESS (rollover margin, standing passengers): the brief's 1.5-2 m/s2 is kept as the design value | not found. Weak. |

The brain already slows for bends (`Driver::CurveSpeed`: v = sqrt(a_lat / k) on its own lane radius, braking before it with a
look-ahead, ComfortLateral per type 1.6-2.6 m/s2). Test: the measured v^2 k on the shown path stays within the type's value
plus 10 %.

## 3. Lane position and lane changes

| quantity | value | source, confidence |
|---|---|---|
| natural wander (standard deviation of lateral position, SDLP) | about 0.2-0.3 m in normal driving | "about 30 cm" ([US 11951995](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/11951995)); on-road test method ([IJGM S19639](https://doi.org/10.2147%2FIJGM.S19639)). Medium. |
| indicator before a lane change | most lane changes start within 2 s of the indicator; about 30 % of lane changes have no indicator, and half of the signalled ones signal AFTER the move starts; the quickest changes were signalled 4.5-5 s ahead | Gothenburg public roads ([Chalmers 538666](https://research.chalmers.se/en/publication/538666)); Safety Pilot, 31,211 overtakes ([Driving Symposium](https://pubs.lib.uiowa.edu/driving/article/id/28351)); California needs 5 s ([arXiv 2305.16401](https://ar5iv.labs.arxiv.org/html/2305.16401)). Good. |

## 4. Long vehicles on bends: off-tracking

| quantity | value | source, confidence |
|---|---|---|
| low-speed off-tracking (the rear axle runs inside the front one) | OT = R - sqrt(R^2 - sum L^2), about sum L^2 / 2R on gentle bends (L = wheelbase; sum over the articulation joints) | sum-of-squares method, Western Highway Institute 1970, revised by SAE ([MDPI 14/13/5570](https://www.mdpi.com/2076-3417/14/13/5570)); FHWA ([TSW working paper 5](https://www.fhwa.dot.gov/reports/tswstudy/TSWwp5.pdf)); calculator example: transit bus, 7.6 m wheelbase, 30.5 m radius: 0.97 m ([calculator.academy](https://calculator.academy/trailer-offtracking-calculator/)). Good. |
| the "bicycle" (tractrix) model underestimates off-tracking of tandem rear axles | yes (tyre scrub) | FHWA TSW wp5. Good: we accept it (tandem lorries off-track a little less than real). |

A bus (wheelbase about 6 m) on a 10 m hairpin: OT = 10 - sqrt(100 - 36) = 2.0 m. That is the wide swing hill drivers make.

## 5. Body motion (suspension)

| quantity | value | source, confidence |
|---|---|---|
| roll gradient by class | large car 7.0 deg/g, small car 5.0, sports car 4.2, high-performance road car 3.0, racing car 1.5 | [suspensionsecrets.co.uk](https://suspensionsecrets.co.uk/calculating-ideal-spring-and-roll-bar-rates). Medium (a tuning site; Gillespie's textbook values not read). |
| SUVs, vans, buses, lorries | softer / higher than cars: no source read; taken as 7-9 deg/g (an SUV, van) and 8-10 deg/g (a bus, a loaded lorry) | not found. Weak. |
| pitch (dive, squat) | no source read; taken as about 0.6 of the roll gradient (1.5-4 deg/g) | not found. Weak. |

## 6. Two-wheelers

| quantity | value | source, confidence |
|---|---|---|
| lean in a steady bend | tan(lean) = v^2 / (g R) | [arXiv 1611.03857](https://arxiv.org/pdf/1611.03857), [Cycle World 1978](https://magazine.cycleworld.com/article/1978/1/1/may-the-force-work-with-you). Good. |
| most motorcycles' maximum lean | 25-50 degrees | [J.S. Held validation](https://www.jsheld.com/uploads/Validation-of-Equations-for-Motorcycle-and-Rider-Lean-on-a-Curve.pdf). Good. |

## Not found in this reading (kept as design values, marked in the code)

- truck / bus vs car lateral acceleration in bends (1.5-2 vs 2-3 m/s2);
- steering-wheel rate of a normal driver (used: front-wheel steer rate at most 25 deg/s at the road wheels for cars, 15 for
  heavy vehicles);
- pitch gradients;
- the acceleration-vs-speed shape per class (used: the brain's own IDM free-road term, a0 (1 - (v/v0)^4)).
