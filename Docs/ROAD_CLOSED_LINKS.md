# Road links closed to vehicles

Decision D-GRD2 (`DECISIONS.md`), register row I132 (`HTS_WORLDGEN_PLUGIN.md`). The list below is from the whole-map road run of 2026-10-27 (inputs fin7, network `net_uk_v4`, tag `cl5`). It changes with every road run: the run log names every closed road on a line `network ops: closed link <uid> ...`, and the uids are those of that run.

## The rule

- **Which roads.** Only roads the generator made, with no OpenStreetMap way behind them (`FHtsRoad::bMade`):
  - a link to a free end that is a road of its own;
  - a bridged pair of facing ends;
  - the road beyond a deck end;
  - a joint-gap piece;
  - a stretch taken back from the numbered-road skeleton.

  Roads of the data are never closed: their grades are reported (acceptance N46, `-Task=GradeReport`).
- **When.** The steepest sustained grade over 30 m is above **25 %** after the network grade solve. That is the startability of a laden Indian hauler: Tata Signa 4825.TK 25-26 %, Ashok Leyland 4825 23.3 % (`Research/TRUCK_PHYSICS_REFERENCE.md`). The hero road's bar is 16 %.
- **What happens:**
  - The road, its surface and the ground under it stay, so N40 does not move.
  - It gets `HtsRoadAccess::Closed` (bit 8).
  - The road graph leaves it out: no traffic is spawned on it, no lane leads into it, and no job route can use it.
  - A road-closed barrier (yellow-black concrete blocks) stands 1.5 m inside each end, just outside the junction surface.
  - A made deck or tunnel of the same link closes with it.
  - An open road that ran on into it ends in a turning area before the barrier.
- **Lengthened with switchbacks:** none yet. That needs the switchback geometry work, which is still open.
- **Switches:** `-NoCloseLinks` builds without the stage; `-CloseLinkGrade=0.25` sets the limit (under 8 % is refused).

## The list (24 roads, 1,275 m of game road, about 24 km real)

Coordinates are game metres (x east, y south). The drop is between the two ends.

| Uid | Class | From | To | Length m | Drop m | Steepest % | At | Note |
|---|---|---|---|---|---|---|---|---|
| 270739 | NH | (-1653.8, -724.2) | (-1656.7, -734.8) | 24 | 12.4 | 52.1 | (-1652.8, -724.0) |  |
| 270744 | NH | (-3115.2, 658.2) | (-3063.9, 662.8) | 67 | 26.3 | 44.6 | (-3088.0, 670.7) | the NH534 example of D-GRD1 |
| 271568 | SH | (-6843.2, -3457.3) | (-6865.7, -3470.5) | 33 | 14.0 | 43.0 | (-6863.0, -3461.1) |  |
| 270761 | MDR | (-1171.4, 1858.7) | (-1226.5, 1869.3) | 58 | 21.6 | 41.6 | (-1221.7, 1869.3) |  |
| 274355 | SH | (6255.3, 2690.9) | (6252.4, 2713.7) | 24 | 9.8 | 40.9 | (6254.9, 2691.8) |  |
| 271569 | SH | (-6810.1, -3464.5) | (-6843.2, -3457.3) | 34 | 13.4 | 39.4 | (-6829.4, -3460.3) |  |
| 274354 | SH | (6252.4, 2713.7) | (6277.1, 2745.5) | 41 | 15.6 | 38.0 | (6252.6, 2714.6) |  |
| 271567 | MDR | (-3482.2, -1185.0) | (-3477.9, -1255.2) | 73 | 26.8 | 37.7 | (-3481.5, -1185.7) |  |
| 271566 | SH | (-2922.1, 158.9) | (-2943.2, 139.8) | 29 | 10.9 | 37.6 | (-2922.8, 158.3) |  |
| 270743 | NH | (-4143.7, -2491.0) | (-4117.1, -2495.0) | 36 | 12.6 | 35.3 | (-4134.2, -2499.8) |  |
| 274957 | VIL | (8105.2, 3524.6) | (8127.0, 3546.5) | 31 | 10.8 | 34.9 | (8105.9, 3525.3) |  |
| 270769 | NH | (1915.7, 1995.7) | (1892.6, 1954.9) | 48 | 16.0 | 34.6 | (1907.6, 1977.0) |  |
| 270762 | SH | (-2891.8, 172.9) | (-2922.1, 158.9) | 34 | 11.6 | 34.5 | (-2915.5, 164.3) |  |
| 270758 | MDR | (-4472.7, -1814.8) | (-4475.0, -1744.0) | 80 | 25.3 | 34.0 | (-4483.4, -1773.2) |  |
| 275329 | SH | (2611.6, 1464.1) | (2611.2, 1498.8) | 35 | 11.9 | 33.9 | (2609.3, 1484.7) |  |
| 270763 | SH | (-7275.9, -4876.5) | (-7322.4, -4917.0) | 68 | 23.1 | 33.8 | (-7294.7, -4897.6) |  |
| 272429 | NH | (-7361.4, -3349.9) | (-7373.8, -3338.1) | 17 | 5.4 | 31.1 | (-7362.2, -3349.4) |  |
| 270726 | SH | (-6398.6, -3143.7) | (-6383.9, -3105.2) | 62 | 13.7 | 30.5 | (-6396.1, -3107.2) |  |
| 270752 | NH | (-7351.2, -3363.0) | (-7361.4, -3349.9) | 17 | 5.1 | 30.3 | (-7351.6, -3362.1) |  |
| 270760 | NH | (-3306.3, 754.3) | (-3297.6, 792.3) | 40 | 11.4 | 28.7 | (-3306.3, 755.3) |  |
| 271001 | NH | (-4221.7, -2472.8) | (-4400.7, -2503.6) | 346 | 71.9 | 28.5 | (-4227.9, -2497.8) | the longest: 6.6 km real of highway |
| 271565 | SH | (-3058.7, 660.0) | (-3026.8, 649.7) | 34 | 9.5 | 27.7 | (-3037.2, 650.4) |  |
| 269885 | NH | (1282.6, -3593.2) | (1284.7, -3578.3) | 16 | 4.1 | 25.6 | (1282.3, -3592.2) |  |
| 271559 | SH | (-6383.9, -3105.2) | (-6361.9, -3106.5) | 28 | 6.3 | 22.2 | (-6383.1, -3105.7) | deck of link 270726 |

By class: NH 9 roads (611 m), SH 11 (422 m), MDR 3 (211 m), VIL 1 (31 m). Later stages split two of them, so the road graph leaves out 26 roads.

## Not done, and still not right

- **Nothing was lengthened.** Every road above is a candidate for switchbacks where the map has room. Each closure cuts its highway, and traffic and jobs route round it.
- **56 roads of the data (6.6 km) are as steep somewhere and stay open** (decision D-GRD1 part 3: report only). They include made stretches that the network step merged into a road of the data: those are part of that road now and cannot be closed alone. Keeping such stretches out of the merge left hard joints on the ramp, with ground drawn twice and folded strips (M04, M06), so it was not done.
- **Links the link stage appended to a road of the data** (most of the 99.6 km of new link road) are not separate roads. They show only in N46 and GradeReport.
- **Steep links still look wrong where they meet their pads:** bare wedges, pads under the ground, ground drawn twice (N27, G06, M04 in the bench scenarios). Closing the link does not change that.
- **Traffic sees a closed road only because it is missing from `road_graph.json`.** The traffic plugin does not read the `access` key.
- **The barrier is the concrete-block one of the free highway ends.** There is no "road closed" sign board yet.
- **Turning areas against the whole-map baseline (lk15):**
  - MDR 19494 at closed link 270758 (-4476, -1738) has its turning pad, but the road graph does not find it: T06 is +1. The pad lies on a hill and is buried by up to 7 m (G06, as the old pad there was).
  - SH 271558 (24 %) now ends in a flat turning disc at the closed deck 271559. Its seams step by 12 cm or more at (-6369, -3111) and (-6349, -3087) (M03 +2), and its far joint at (-6270, -2970) gained a seam step and a folded strip (M03 +1, M06 +1).
  - A turning area on a 24 % road is itself not right: that piece needs the switchback work.
