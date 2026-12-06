# DATA WE NEED to make Himalayan Truck Sim feel as good as ETS2

Fill the "ETS2" column. How: **M** = measure while playing (screen recording, count frames/distances), **P** = public material (SCS blog, modding wiki, patch notes, forums). Not by decompiling or unpacking the game. Mark guesses with `?`.

## 1. Traffic
| # | Data | Unit | How | ETS2 |
|---|---|---|---|---|
| 1 | Following gap at 30 / 50 / 80 km/h | s | M | |
| 2 | Reaction time to your braking | s | M | |
| 3 | Normal and emergency braking of cars and trucks | m/s2 | M | |
| 4 | Pull-away acceleration, car and truck | m/s2 | M | |
| 5 | Speed against the limit, spread between drivers | km/h | M | |
| 6 | Speed on tight bends | km/h | M | |
| 7 | Side clearance kept when passing you or a parked truck | m | M | |
| 8 | Gap accepted to merge or turn across | s | M | |
| 9 | Overtake: allowed where, gap needed, abort rule | s, text | M | |
| 10 | Wait before honking / steering round / giving up | s | M | |
| 11 | Wait and distance before a stuck car is removed | s, m | M | |
| 12 | Reaction to horn, flash, hazards | text | M | |
| 13 | Spawn and despawn distance, ahead and behind | m | M | |
| 14 | Vehicles per km by road type, day and night | count | M | |
| 15 | Share of cars, vans, trucks, buses; number of distinct models and colours seen | %, count | M | |

## 2. Collision and recovery
| # | Data | Unit | How | ETS2 |
|---|---|---|---|---|
| 16 | Speed at which a car starts to be moved by a hit | km/h | M | |
| 17 | Distance a car travels when hit at 10 / 30 / 60 | m | M | |
| 18 | Can a vehicle be pushed off the road | yes/no | M | |
| 19 | Time a wreck stays | s | M | |
| 20 | Damage per impact speed | % | M | |
| 21 | Recovery: options, cost, time penalty, where you reappear | text | M, P | |

## 3. Cameras, cab, mirrors
| # | Data | Unit | How | ETS2 |
|---|---|---|---|---|
| 22 | Default cab field of view and its slider range | deg | M | |
| 23 | Nearest road visible ahead from the seat | m | M | |
| 24 | Road share of the screen in cab view | % | M | |
| 25 | Mirrors: count, screen size, what each covers | text | M | |
| 26 | Look left / right angle and time to reach it | deg, s | M | |
| 27 | How far and when the view turns into a bend | deg | M | |
| 28 | Chase camera distance, height, pitch, lag | m, deg, s | M | |
| 29 | What the chase camera does at walls and vehicles | text | M | |

## 4. Truck handling and feel
| # | Data | Unit | How | ETS2 |
|---|---|---|---|---|
| 30 | 0-50 km/h empty and loaded | s | M | |
| 31 | 50-0 km/h empty and loaded | s, m | M | |
| 32 | Steering wheel lock-to-lock and key steering time | turns, s | M | |
| 33 | Turning circle | m | M | |
| 34 | Steering response delay | s | M | |
| 35 | Speed held downhill with engine brake / retarder steps | km/h | M | |
| 36 | Rollback on a hill start | m | M | |
| 37 | Gears, shift time, shift speeds | count, s | M, P | |
| 38 | Fuel use per 100 km, empty and loaded | L | M | |
| 39 | Camera shake and sound change by surface | text | M | |

## 5. Jobs and economy
| # | Data | Unit | How | ETS2 |
|---|---|---|---|---|
| 40 | Fields shown for a job | list | M | |
| 41 | Pay per km, bonuses, penalties | currency | M | |
| 42 | Delivery time allowance against distance | min/km | M | |
| 43 | First truck cost and jobs needed to afford it | currency, count | M, P | |
| 44 | Level and skill unlock pace | jobs | M, P | |
| 45 | Rest, fuel and repair limits | h, % | M, P | |

## 6. World and performance
| # | Data | Unit | How | ETS2 |
|---|---|---|---|---|
| 46 | Lane and shoulder width by road type (judged against truck width 2.5 m) | m | M | |
| 47 | Distance terrain and objects stay visible | m | M | |
| 48 | Roadside objects per 100 m, town and country | count | M | |
| 49 | Frame rate in town, country, rain, with your PC | fps | M | |

## Priority
Do 1-15, 16-21, 22-29 first. They match what is wrong in our game today.

## Sending it back
The filled column, plus screenshots for rows 22-29 and anything surprising. Our matching values will be added beside yours to give the gap list.
