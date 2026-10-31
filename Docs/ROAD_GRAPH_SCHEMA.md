# Road graph file, schema version 1 (`road_graph.json`)

The contract between the generator stage N14 (HtsWorldGen, writes the file) and the traffic plugin (HtsTraffic, reads it). Background and reasons: `Docs/TRAFFIC_SYSTEM.md` sections 6-9. Neither side includes a header of the other; this file is the only shared thing. Change it here first, then in both programs. How the writer is run and what it computes: `Docs/ROAD_GRAPH_EXPORT.md`.

## Conventions
- Units: game metres, seconds, radians. Coordinates of the network: x east, y south, z up (the engine's left-handed frame: facing east, the right hand points south).
- **Heading** of a direction (dx, dy) is `atan2(dy, dx)`; it grows when the road turns right (clockwise on the map, like the engine's yaw). **Curvature** is `d(heading)/ds`: positive = turning right, negative = turning left, 1/m.
- **Left of a direction** (dx, dy) is the vector (dy, -dx); right is (-dy, dx). Traffic drives on the LEFT: a vehicle travelling in the direction of increasing `s` keeps to the left of the reference line, a vehicle travelling in the direction of decreasing `s` keeps to the left of its own direction, which is the RIGHT of the reference line.
- **Lateral offset `d`** of a point on a road is measured from the reference line, positive to the left of the direction of increasing `s`. The through carriageway (the lanes) spans `d = -hw .. +hw`. Its lanes are packed from the left edge: first the `lanes_fwd` lanes of the direction of increasing `s` (lane 0 next to the left edge), then the `lanes_bwd` lanes of the other direction, all of width `lw = 2 hw / (lanes_fwd + lanes_bwd)`. Centre of forward lane `k`: `d = hw - (k + 0.5) lw`. Centre of backward lane `k` (lane 0 is next to the right edge, which is the left edge for that direction of travel): `d = -hw + (k + 0.5) lw`. With one lane per direction the centres lie at `d = +hw/2` and `d = -hw/2`.
- Every array of a road has exactly `n` entries, one per station; `s` starts at 0 and strictly increases (stations 2-3 m apart, denser in bends).
- Numbers are written with at most 3 decimals for lengths and heights, 5 for curvature and grade, 6 for angles; the file is written with the same key order and number format every time (determinism: same input, same bytes).
- The reader never trusts the file: it checks every array length, every index and every number for finiteness, and refuses a file with errors by returning a readable list of faults (never a crash).

## Top level
| Key | Type | Meaning |
|---|---|---|
| `format` | string | always `"hts_road_graph"` |
| `version` | int | 1 |
| `region` | string | region id, for example `"uttarakhand"` |
| `run` | string | run tag of the generator run, for example `"uk18c"` |
| `drive_side` | string | `"left"` (a value of `"right"` mirrors every rule of the traffic) |
| `counts` | object | `roads`, `junctions`, `connectors`, `places`, `signals`, `components` (the reader checks them against the arrays) |
| `hash` | string | 16 hex digits, FNV-1a 64 of the file text with the value of this key replaced by 16 zeros |
| `roads`, `junctions`, `connectors`, `places`, `signals`, `components` | arrays | below; an index in any other block is the position in these arrays |

## roads[i]
| Key | Type | Meaning |
|---|---|---|
| `uid` | int | uid of the road in the prepared network (changes from run to run) |
| `key` | string | stable key: `<ref or class>@<offset>`, for example `"NH109@1250"` (offset in metres from the start of the way chain); overrides refer to it |
| `cls` | int | 0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK |
| `ref`, `name` | string | may be empty |
| `width` | number | width of the through carriageway in metres as built (the mean of `2 * hw` over the stations, informative only: the stations rule) |
| `structure` | string | `"none"`, `"bridge"`, `"tunnel"`, `"viaduct"`, `"river"`, `"ford"` |
| `dual` | bool | one carriageway of a divided road (two lanes per direction when `lanes_fwd` is 2) |
| `roundabout` | bool | road is part of a roundabout |
| `oneway` | int | 0 two-way, 1 only in the direction of increasing `s`, -1 only in the direction of decreasing `s` |
| `lanes_fwd`, `lanes_bwd` | int | lanes in the direction of increasing / decreasing `s` (a one-way road has 0 on the other side) |
| `speed_kmh` | number | lane speed limit, the flow target (not the sign); the simulation lowers it for bends, grade and sight |
| `from_j`, `to_j` | int | junction at the start (`s = 0`) and at the end of the road, -1 when the road ends free |
| `comp` | int | index into `components` |
| `n` | int | station count, at least 2 |
| `s`, `x`, `y`, `z` | number[n] | arc length from the start and position of the reference line; the first and last station lie on the pad outline of the junction there (the road is trimmed) |
| `hdg` | number[n] | heading of the direction of increasing `s` |
| `curv` | number[n] | signed curvature |
| `grade` | number[n] | `dz/ds` in the direction of increasing `s` (positive = climbing) |
| `hw` | number[n] | half width of the through carriageway, the lanes only (no lay-by, no shoulder): the lanes span `d = -hw .. +hw`, the lane centres follow from it (Conventions) |
| `el`, `er` | number[n] | distance from the reference line to the left / right edge of the DRIVABLE surface, left and right of the direction of increasing `s`: the lanes plus every lay-by, bay or paved shoulder a vehicle can stand on. Always `el >= hw` and `er >= hw`; the width of a bay at a station is `el - hw` (left) or `er - hw` (right), 0 where there is none |
| `vl`, `vr` | number[n] | width of usable verge ground beyond the left / right edge (0 where there is none) |
| `bl`, `br` | int[n] | what lies beyond the verge, left / right: 0 open ground, 1 wall or barrier, 2 rock cut, 3 drop |
| `dl`, `dr` | number[n] | height of the drop in metres where `bl` / `br` is 3, else 0 |
| `sf`, `sb` | number[n] | sight distance in metres along the lane of the direction of increasing `s` (`sf`) and of decreasing `s` (`sb`): how far the road can be seen before a bend or crest hides it, computed on the carved heights; at a road end the look goes on through the junction (along the arriving lane's straightest connector, onto the next road, through up to 16 roads, at most 300 m in all), so a station near the end of a road sees into the junction; it is 0 only at a dead end or at the end of a tunnel |

## junctions[j]
| Key | Type | Meaning |
|---|---|---|
| `x`, `y`, `z`, `r` | number | pad centre and radius |
| `kind` | string | `"T"`, `"X"`, `"Y"`, `"N"` (five or more arms), `"roundabout"`, `"merge"`, `"joint"` (structure joint, two arms), `"deadend"` |
| `control` | string | `"priority"`, `"giveway"`, `"stop"`, `"signal"`, `"none"` |
| `signal` | int | index into `signals` or -1 |
| `outline` | number[][] | pad outline, `[[x, y], ...]` counter-clockwise on the map, may be empty |
| `arms` | object[] | one per road end at this junction: `road`, `end` (0 start, 1 end), `width`, `rank` (priority rank: 0 is the highest, equal ranks share), `control` (`"priority"`, `"giveway"`, `"stop"`, `"signal"`), `hdg` (heading of the direction INTO the junction) |
| `through` | bool | optional (added after version 1, additive: a reader of version 1 ignores it; written only where true): a joint (two arms) whose two roads continue each other: the same lane count each way, the same one-way and roundabout flag, a heading change of at most 35 degrees. The connectors of such a joint are the straight movements and need no priority or conflict handling |

## connectors[k]
A path through a junction from the end of one road to the start of another, along the lane centres, with the lane of the arriving direction on the left.
| Key | Type | Meaning |
|---|---|---|
| `j` | int | junction |
| `from_road`, `from_end`, `from_lane` | int | road, which end of it (0 start, 1 end) and lane (0 is the lane next to the edge on the driver's left) the connector leaves from |
| `to_road`, `to_end`, `to_lane` | int | the same for the road it enters; `to_end` is the end of that road where it begins its way out |
| `kind` | string | `"straight"`, `"left"`, `"right"`, `"uturn"`, `"merge"`, `"diverge"` (left turn is the short inside turn, right turn crosses the oncoming stream) |
| `bez` | number[12] | cubic Bezier through the pad: four control points `x0 y0 z0 x1 y1 z1 x2 y2 z2 x3 y3 z3`; the first lies at the lane centre of the arriving road end, the last at the lane centre of the leaving road end |
| `len` | number | length in metres |
| `vmax_kmh` | number | speed limit of the turn: from the sharpest bend of the path over a window of 4 m (3 m/s2 lateral), at most the roads' limit, at least 6 km/h, a U-turn at most 10 km/h |
| `rank` | int | priority rank of the movement (0 highest) |
| `conflicts` | object[] | `other` (connector index), `s` (arc length on this connector), `so` (on the other), `kind` (`"cross"`, `"merge"`, `"diverge"`) |

## places[p]
| Key | Type | Meaning |
|---|---|---|
| `kind` | string | `"passing"` (lay-by, wide bend, pad where a vehicle can wait), `"busstop"`, `"busbay"`, `"toll"`, `"gate"`, `"fuel"`, `"turnarea"`, `"speedbump"`, `"crossing"`, `"checkpoint"`, `"parking"` |
| `road` | int | road |
| `s`, `len` | number | start and length along the road |
| `side` | string | `"L"` or `"R"` (left or right of the direction of increasing `s`), `"B"` both |
| `width` | number | usable width beside the carriageway |
| `x`, `y`, `z` | number | position of the middle |

## signals[q]
`junction` (int), `cycle` (seconds), `phases`: `[{ "start": t, "green": g, "amber": a, "connectors": [k, ...] }, ...]`; used in towns only.

## components[c]
`roads` (int[]), `length` (metres), `spawn` (bool, true only for parts of 3 km or more).

## Example
`Plugins/HtsTraffic/Tests/data/mini_graph.json`: a signalised T junction with three roads of 60 m (west, east, and a village road to the south), a bus bay, a lay-by, a rock cut and a drop. It is written by the traffic core's own writer (`WriteRoadGraph`) and read back by its loader with every check on; the tests that touch the format go through it. The generator's golden-file test should produce the same key order, the same number formats and a valid hash.

## What the reader checks
Every fault has a code, a path such as `roads[12].s[5]` and a plain-words message. An error refuses the whole file (the graph stays empty); warnings and infos are kept and the file is used.

| Code | Level | Meaning |
|---|---|---|
| `parse` | error | not valid JSON (the reader is strict: no comments, no trailing commas, no NaN, UTF-8 only, depth at most 64; an array holds only numbers or no numbers) |
| `bad_format`, `unsupported_version` | error | `format` is not `hts_road_graph`, `version` is not 1 |
| `missing_key`, `bad_type`, `bad_value`, `bad_enum` | error | key absent, wrong JSON type, not a whole number where one is needed, text not in the list of the table |
| `range` | error | a number outside its allowed range (positions within 1000 km, heading within 4 pi, curvature within 5/m, grade within 1.5, `hw` 0.25 to 25 m, `speed_kmh` 1 to 200 ...) |
| `bad_length` | error | an array does not hold exactly `n` entries (`bez` exactly 12) |
| `count_mismatch` | error | `counts` differs from the real number of entries |
| `bad_s`, `not_increasing` | error | `s` does not start at 0 or does not strictly increase |
| `bad_lanes` | error | lane counts do not fit `oneway`, or a road has no lane |
| `edge_inside_lanes` | error | `el` or `er` smaller than `hw` |
| `arm_mismatch` | error | an arm names a road end whose `from_j` / `to_j` is another junction |
| `connector_arm`, `connector_lane` | error | a connector uses a road end that is not an arm of its junction, or a lane the road does not have there |
| `signal_connector` | error | a signal phase lists a connector of another junction |
| `bad_hash`, `hash_mismatch`, `hash_not_found` | error | the `hash` is not 16 hex digits, does not match the text, or is not within the first 4 KB |
| `arm_missing` | warning | a road names a junction that has no arm for that road end |
| `connector_start_off_lane`, `connector_end_off_lane` | warning | a connector starts or ends more than 1.5 m from the lane centre where the road ends (the convention check: a left-right mix-up shows here first) |
| `conflict_not_symmetric` | warning | a conflict is not listed on the other connector too |
| `component_mismatch` | warning | `comp` of a road names a component that does not list the road |
| `duplicate_key`, `duplicate_uid`, `empty_key` | warning | keys and uids should be unique and keys not empty |
| `long_step`, `sharp_curve`, `steep_grade` | warning | stations more than 30 m apart, a bend tighter than 1 m radius, a grade above 60 % |
| `unknown_key` | info | a key that is not part of version 1 (ignored) |

## Graph v2 (the 1:1 corridor, 31 Oct 2026)
The corridor map does not use a road_graph.json. It uses road's lane graph v2 (graph_v2.json of -Task=CorridorBuild, schema 2), which is read by HtsGraphV2.h (LoadGraphV2) into the same RoadGraph.
- In the game, a map named M with Data/Map/M/graph_v2.json (and terrain.json beside it) drives on that graph. Every other map uses UHtsTrafficSettings::GraphPath.
- Frame: game x = grid x - OffX, game y = -grid y - OffY, z unchanged. OffX and OffY come from terrain.json (road's HtsCorridorRoads::FFrame).
- What the reader derives:
  - lanes: hw = min(hw, ml, mr);
  - el = er = hw (the corridor has no paved shoulder);
  - bl / br from edge_l / edge_r (wall and structure → wall, drop → drop, otherwise open);
  - dl / dr = -gl / -gr on a drop;
  - class, lanes and speed from the world builder's tables (HtsRoadClasses.cpp, HtsRoadGraph.cpp).
- Ways are cut at their shared nodes: 2 arms make a joint (the network merges it), 3 or more a junction.
- Keys are "way.record@s": one OSM way can fill several records.
- The output is written as v1 text and read back with LoadRoadGraph, so every check in this document applies.
