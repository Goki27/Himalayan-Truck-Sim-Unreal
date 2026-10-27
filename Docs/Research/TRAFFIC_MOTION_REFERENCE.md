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
motion layer smooths what is SHOWN, or the brain's constants change. Tried 2026-10-27 with the main chat's approval and reverted:
every variant (2/3 m/s3 with an emergency exemption at 4.5 m/s2, comfort band only, throttle only) broke one of the brain's own
guarantees (the stop gap behind the truck, the guard's creep, a junction soak with a contact at seed 7005). The brain's jerk is
tied to those guarantees, so lowering it is a retune for the hill session. Measured as it is (`run_tests.bat --filter
Debug_TheBrainsJerkMeasured --set jerk=1`): up 6.0 m/s3, down 10.3 m/s3 within comfort braking. A known gap: the jerk shows as
body pitch.

## 2. Bends (lateral)

| quantity | value | source, confidence |
|---|---|---|
| drivers pick their bend speed by lateral acceleration, and accept MORE of it on tighter bends | yes: "the maximum lateral acceleration developed was the major determinant of speed selection ... decreasing with increased curve radius" | TRRL study ([TRID 59610](https://trid.trb.org/View/59610)); Navin's test track at R 16 / 26 / 60 / 100 m ([TRR 1998](https://independent.academia.edu/FrankNavin)). Good (qualitative). |
| comfortable lateral acceleration (passengers, automated cars) | about 3 m/s2 within a preferred 2-4 m/s2 range; gentler bends: lower | 2025 test-track study, 28 participants ([TRID 2739352](https://trid.trb.org/View/2739352)). Medium. |
| drivers follow the radius, not the posted limit | yes, 96 curves | Chalmers real-traffic study ([research.chalmers.se 196576](https://research.chalmers.se/en/publication/196576)). Good. |
| cars vs loaded trucks and buses | on the same curve, instrumented cars and trucks showed no clear difference in lateral acceleration at a given speed; trucks are driven about 5-10 mph slower, and the authors proposed truck advisory speeds at a 10 deg ball-bank reading against 13 deg for cars | Texas Transportation Institute, TxDOT project 0-4318, "Safe speeds on curves for vehicles with high centres of gravity" ([report 4318-1](https://library.ctr.utexas.edu/hostedPDFs/tti/4318-1.pdf), summary 0-4318-S; read through the search summaries, as the PDFs did not open here). Medium. |
| heavy trucks in normal driving (33 Volvo trucks, logged) | speed is set before the curve and the lateral acceleration then stays about constant through it; the fitted model gives 54.5 km/h at R 250 m, i.e. about 0.9 m/s2 on a gentle bend (worked out here from the fitted v0; the paper gives no comfort value) | Romano, Godio, Bruzelius, Johannesson, [arXiv 2608.19980](https://arxiv.org/html/2608.19980), 2026. Medium. In the same simulator data, trucks brake at a median 1.06-1.16 m/s2 and accelerate at 0.44-0.52 m/s2 when they change speed |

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
| ride frequency, street cars | 1.0-1.5 Hz (comfort cars 1.0-1.2, sports 1.5-2.5) | [Penske Shocks](https://www.penskeshocks.com/blog/natural-frequency-ride-frequency-cpm-in-race-suspension), [speed.academy](https://speed.academy/how-to-choose-spring-rates-eibach-koni-marcor/). Medium (suspension makers and tuners, all agree; Gillespie not read). Used: cars 1.3-1.4 Hz |
| ride frequency, heavy vehicles | a coach's body bounces at 1.75 Hz and pitches at 1.88 Hz laden, 2.40 / 2.65 Hz empty (model matched to stop-braking trials) | IMSDACMD 2020 paper 166 ([abstract](https://imsdacmd2020.iitd.ac.in/web-abstracts/pdf/WEB_ABSTRACTS/IMSDACMD2020_166.pdf)). Medium. Doubling the load lowers the frequency by sqrt(2) (frequency = sqrt(k/m) / 2 pi). Used: bus, truck, tanker 1.8 Hz (they run laden). Until 2026-10-27 the code had 1.0-1.1 Hz, "heavy bodies sit on slower springs": wrong, the test `Motion_EachBodyPitchesAtItsMeasuredRideFrequency` now holds the measured bands |
| damping ratio | 0.5-0.55 used | not found as a ratio (one source gives a "damping intensity" of 0.3-0.6 for cars without defining it as zeta). Weak: a design value |

## 6. Two-wheelers

| quantity | value | source, confidence |
|---|---|---|
| lean in a steady bend | tan(lean) = v^2 / (g R) | [arXiv 1611.03857](https://arxiv.org/pdf/1611.03857), [Cycle World 1978](https://magazine.cycleworld.com/article/1978/1/1/may-the-force-work-with-you). Good. |
| most motorcycles' maximum lean | 25-50 degrees | [J.S. Held validation](https://www.jsheld.com/uploads/Validation-of-Equations-for-Motorcycle-and-Rider-Lean-on-a-Curve.pdf). Good. |

## Not found in this reading (kept as design values, marked in the code)

- truck / bus vs car lateral acceleration in bends: now partly sourced (section 2: the same lateral acceleration at a given speed,
  trucks driven 5-10 mph slower); the per-type ComfortLateral values belong to the brain (DefaultVehicleTypes, hill session);
- steering-wheel rate of a normal driver: searched again 2026-10-27 (naturalistic lane-change and curve studies give yaw rates,
  about 1.4 deg/s maximum on local roads and 0.6 on highways, [arXiv 1808.00869](https://arxiv.org/pdf/1808.00869), but no
  steering rates); used: 25-40 deg/s at the road wheels by class (MotionClassOf), a design value;
- pitch gradients and damping ratios;
- roll gradients of SUVs, vans, buses and lorries (a bus study only ranks anti-roll-bar layouts, [TRID 1833946](https://trid.trb.org/View/1833946));
- the acceleration-vs-speed shape per class (used: the brain's own IDM free-road term, a0 (1 - (v/v0)^4)).
