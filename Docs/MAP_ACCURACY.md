# Map accuracy: how true is the map data of Himalayan Truck Sim?

Audit of 2026-10-23 (map: Uttarakhand square, UE 5.8 project, data of that morning: road run `uk71`, carved ground 11:10, OSM extract of the Geofabrik files of 2026-10-19 20:21 UTC, SRTM tiles of 2000).
Everything below was **measured offline** with numpy on the project's own files; nothing was downloaded, nothing in the level or the plugin was touched.
"Real" metres = what the player's odometer shows (game metres x 19; heights x 10). "Game" metres = Unreal metres.
Live numbers: run `python -X utf8 -I D:\HimalayanTruckSim_UE\scratch\accuracy\run_accuracy.py` after every refresh (3 minutes on a quiet machine, up to 20 while a refresh runs); it writes a one-page report and tells you which number got WORSE than the baseline of this audit.

## Summary (what you need to read)

1. **No map at 1:19 across / 1:10 up can be 100 % accurate, and this one is not.** What is wrong is now measured and can be re-checked with one command (`run_accuracy.py`, 3 to 20 minutes). Section 1 = what is provably true, section 2 = what a player will notice, ranked, with a fix or a decision for each.
2. **Positions:** every place sits exactly where OpenStreetMap puts it (1 m). The flat map is slightly stretched: 1.4 % too wide at the north edge, 1.4 % too narrow at the south edge, 0.25 % too short north-south (corners 2.5 km off a distance-true map). Invisible in play; changing it would shift everything by up to 2.6 km and force a full rebuild, so it stays (for the next regions it can be done right, D5).
3. **Heights:** flat ground matches the satellite data to 2 m (the game ground is 9 m below one surveyed airport point and 8 m above the other); steep ground carries 30 m of invented rock detail; the high summits are 54 m (0.8 %) too low on median and 200 to 360 m on six steep rock spires of the Gangotri massif (Nanda Devi 7,793 m instead of 7,816 m).
4. **Hill towns read too low on their boards:** the boards print the game's ground height (Rudraprayag 660 m instead of 895 m, Chakrata 2,015 instead of 2,118 m; median error over 17 towns 28 m).
5. **Roads that exist** lie 36 m (median) from the real road, 90 % within about 215 m. But only 71 to 74 % of the real trunk / primary / secondary length has a game road within 200 m, and 33 to 61 % of the lesser classes.
6. **The biggest problem: the road network is cut.** 15 of 27 well known town pairs have no route in the game (Haridwar - Rishikesh, Dehradun - Mussoorie, Rishikesh - Badrinath, Haldwani - Nainital ...); NH 7 lies in 14 pieces (OSM: 4). Where a route exists, hill roads show 13 to 37 % fewer km than the signposts (Pithoragarh - Dharchula 59 km instead of 90).
7. **Names:** 6 of 76 famous places (Kausani, Hemkund Sahib, Tungnath, Naini Lake, Kainchi Dham, Roopkund) are not in the game, and a hamlet called Kausani stands in for the real one; 3,118 names start in lower case, 483 carry accents (which is why Bageshwar is not marked as district capital), 24 of 133 sign towns have no Hindi line, `Bhimdatta` is malformed.
8. **Borders:** OSM's Uttarakhand outline matches the official area to 0.1 % and, set against the Natural Earth India-point-of-view outline the main session downloaded, its Nepal and Tibet borders lie within 4 km (median 1.2 to 1.8 km, the 10 m dataset's own roughness; Himachal's Tibet stretch within 6 km). In Ladakh the project holds no OSM border at all and the Natural Earth India outline covers 97 % of that square (Gilgit-Baltistan and Aksai Chin included), which is the legal picture; OSM's de facto lines must never reach a player-visible map there.
9. **Water, snow, regions:** lake levels within 20 m except Bhimtal (-52 m) and Tehri (60 m low: SRTM is older than the dam); 1.4 % of river length runs uphill; the highest game road is a 5,075 m track, the highest numbered ones NH134A 4,466 m and NH9 4,382 m, against real roads to 5,600 m on the Tibet side; snow starts at 4,300 m. The Ladakh and Nepal-west landmark lists are 365 and 371 km wide: no 309 km square holds them.
10. **Fixed / for you to decide:** I fixed three small things in code and data (name clean-up including accents in `build_places.py`, a wrong comment in `geo.py`, a new test list `accuracy_places.json`), and wrote the re-check script and a plugin acceptance task (`-Task=AccuracyPlaces`, built and passing, one new file in the plugin). **You decide:** the odometer rule (D1), town-board altitudes (D2), summit heights (D3), Hindi forms (D4), the projection of the next regions (D5), borders (D6), the region squares (D7); each is in section 2 with its cost.

## 1. What we can prove

| # | what | bound (real units) | proof | holds for |
|---|---|---|---|---|
| B1 | east-west distance, game x 19 against the true geodesic | +1.37 % at the north edge (31.3 N), -0.08 % at the centre, -1.43 % at the south edge (28.6 N) | Vincenty geodesic on WGS84 against the project's projection, 41 x 41 grid, scale depends on latitude only | the whole 309 km square |
| B2 | north-south distance | -0.25 % on every meridian (110,574 m per degree is the equator value, 110,852 m at 30 N) | same | whole square |
| B3 | any distance in any direction | between 0.9857 and 1.0136 of the truth; bearings off by at most 0.47 degree | principal scales (Tissot) from the numerical Jacobian on the ellipsoid | whole square |
| B4 | position of every place in the game against the lat / lon it came from | 0.95 m real (0.05 game m: the file rounds to 0.1 m) | all 19,772 entries of `kumaon_places.json` recomputed | all places |
| B5 | OSM place node against the place's recognised centre (own knowledge) | median 326 m, p90 1.3 km (my own list is good to 1 to 3 km) | 70 of 78 places matched by name | towns, temples, peaks |
| B6 | ground height on flat ground (34 % of the map) | game = SRTM within 2 m (p95), 15 m (p99) | 66 M vertices recomputed from the tiles | slope < 5 degrees |
| B7 | ground height on steep ground (47 % of the map) | game minus SRTM: rms 29 to 32 m, p95 56 to 62 m, p99 85 to 92 m, beyond 119 m in rare spots | same | slope > 20 degrees (the invented rock detail, `terrain_detail`) |
| B8 | ground on level ground against a surveyed point | Jolly Grant airport: SRTM 550 m, game 549 m, surveyed 558 m; Pantnagar: SRTM 236 m, game 238 m, surveyed 230 m (-9 m, +8 m) | aerodrome reference points (own knowledge) | flat sites only (2 points) |
| B9 | peak height | median -23 m over 458 OSM peaks (game ground, +-4 m search around the node); above 6,000 m (199 peaks): highest SRTM sample within 500 m of the node -54 m on median (p10 -130 m), SRTM at the node -74 m, game ground at the node -81 m; true deficits up to -361 m (Thalay Sagar) | OSM `ele` tags | peaks; SRTM is the limit, the OSM node is often beside the summit |
| B10 | pass height | median +8 m, rms 49 m over 39 passes | OSM `ele` tags | passes |
| B11 | road position | kept NH / SH / MDR roads lie 36 m (median) from the OSM line, 90 % within 209 to 223 m, 99 % within 375 m (samples farther than 400 m count as missing) | 107 k OSM samples, nearest game road | roads that exist |
| B12 | road height against the terrain | NH height minus SRTM: abs. error median 13 m, p90 69 m; SH 18 / 81 m | game road z x 10 against SRTM along every road | all classes (section 3.4) |
| B13 | distance along game roads (odometer, game x 19) against the OSM road distance | hill roads 0.63 to 0.87 (Tanakpur - Champawat 0.63, Pithoragarh - Dharchula 0.66, Almora - Bageshwar 0.72, Uttarkashi - Gangotri 0.77, Devprayag - Srinagar 0.87); plains 0.87 to 1.20 (Haldwani - Kathgodam 0.87, Haldwani - Ramnagar 1.02, Haridwar - Roorkee 1.20) | route over the game graph and over the OSM graph, 12 town pairs that have a game route | the pairs listed (more once the network is connected) |
| B14 | state outline | OSM Uttarakhand 53,422 km2, official 53,483 km2: -0.11 %; no open ring in any admin relation | area on the authalic sphere of the stitched rings | Uttarakhand |
| B15 | how much of Uttarakhand the square holds | 99.4 % by area (Pithoragarh 98.5 %: the Kalapani - Lipulekh strip is outside) | polygon against the square | state |
| B16 | data age | OSM: 2026-10-19; SRTM: February 2000, so 26 years old (Tehri reservoir, new roads, glacier retreat are not in the ground) | file headers | all |
| B17 | what the sources promise (published, not measured here) | SRTM 1 arc-second: absolute vertical +-16 m (90 %), horizontal +-20 m, worse on steep faces and under forest canopy (it is a surface model: trees count); OSM roads traced from imagery: typically +-5 to 15 m; OSM place nodes: tens to hundreds of metres from the centre one would name | the data providers' specifications and general experience | the limit under every number above |

## 2. What does not hold, ranked by what a player notices

| # | deviation | size | cause | fix or decision |
|---|---|---|---|---|
| 1 | **Roads that do not connect**: no route between 15 of 27 known town pairs; Rishikesh, Dehradun, Mussoorie, Nainital, Joshimath, Badrinath each sit on a piece of 9 to 65 km, the main piece is 21,820 km (picture `roads_pieces.png`); NH 7 in 14 pieces | the largest deviation in the data | the cut is made of 133 loose road ends (NH 66, SH 33, MDR 34): 2 touch a road of another piece (a missing junction: NH 7 at 30.183 N 78.142 E, an MDR at 30.518 N 77.891 E), 7 are within 400 m of one, 41 within 2 km, 75 within 5 km (table in 3.4); the town centres of Rishikesh (2.0 km), Mussoorie (1.0 km), Nainital (0.4 km) are not on a road | owner: connectivity session; closing the 41 gaps under 2 km is the first step; this audit re-measures it (gates `roads.routes_found`, `roads.pieces_*`, `roads.free_ends_*`) |
| 2 | **"Real km" shown are short**: hill roads 13 to 37 % short of the OSM road distance (Pithoragarh - Dharchula 59 / 90 km, Tanakpur - Champawat 46 / 74, Almora - Bageshwar 49 / 68, Uttarkashi - Gangotri 76 / 98); plains between 0.87 and 1.20 | the odometer and the boards print game km x 19 | the 1:19 squeeze straightens hairpins; `real_m` of the OSM way is kept but not shown | **D1**: keep (decided 2026-10-21), or print real road km: `--km-scale 1.29` (the signs session's median for NH / SH), better the way length `real_m` per route; a one-line change in the sign generator and the odometer |
| 3 | **Hill towns too low on the boards** (`ALT. xxx m` = game ground x 10): Rudraprayag -235 m, Chakrata -103, Ranikhet -104, Lansdowne -71, Joshimath -70, Bageshwar -65 (median abs. error over 17 towns: 28 m) | up to 235 m | the OSM node sits on the valley side; SRTM smooths the slopes; the rock detail lowers steep ground by 3 to 5 m (real) on average | **D2**: print a curated altitude (OSM `ele`, else a list in `signs_overrides.json`) instead of the ground height; 17 rows to start with are in 3.5 |
| 4 | **Summits too low**: above 6,000 m the SRTM summit is 54 m low on median (0.8 %), p10 130 m; six rock spires are 200 to 360 m low (Thalay Sagar -361, Bhrigupanth -293, Chamrao Parvat -291, Manda I -220, Vasuki Parvat -214, Shivling -204); at the OSM node the game ground is 81 m low on median because the node is often beside the summit (Bhagirathi I -611 m at the node, but SRTM has a 6,785 m summit within 2 km, 71 m under its 6,856 m) | up to 5 % of the height | SRTM radar shadow on steep faces (the `skadi` tiles arrive void-filled, the fill source is not recorded, so no void is left to find); some OSM summit nodes are 0.5 to 1 km off the DEM summit | **D3**: snap the 171 named summits above 6,000 m to their official height (a smooth lift of about 300 m radius; 5 to 36 game m, about 1 % of a mountain) or accept |
| 5 | **Missing and wrong places**: 6 of 76 reference places have no OSM place node (Kausani, Hemkund Sahib, Tungnath, Kainchi Dham, Naini Lake, Roopkund; the two airports are not extracted by design); `Kausani` in the game is a hamlet 57 km from the real town, and the `Kausani: 3` entry of `signs_overrides.json` would attach to that hamlet | about 8 % of the famous places | `pbf_extract.py` keeps `place=*` nodes only, not places mapped as areas or relations | add centroids of place ways / relations to the extractor (owner: regions session) and an override list for the 20 best known places |
| 6 | **Roads missing**: trunk 71 %, primary 74 %, secondary 74 %, tertiary 61 %, minor 34 % of the OSM length have a game road within 200 m; 4,070 + 2,580 km of minor roads and 117 km of NH were dropped as overlaps; finalize took out 1,730 km of NH / SH / MDR pieces (`inside a pad` 568 km, `stub (cascade)` 542 km, `stub under 30 m` 203 km, `trimmed away` 195 km) | see 3.4 | the squeeze: roads 30 m apart in reality lie on top of each other | by design for minor roads; for NH / SH the dropped pieces are the cuts of item 1 |
| 7 | **Town centres without a road**: Virbhadra 3.8 km, Pilibhit 2.4 km, Bhimtal 2.1, Rishikesh 2.0, Jaspur 1.9, Kichha 1.6, Dakpathar 1.4, Kaladhungi 1.3 (Kedarnath 10.7 km is right: there is no road) | a town the player cannot reach | town streets are among what finalize drops (stage `island`: 97 km of NH / SH / MDR pieces, far more of the minor classes) and the thinning of dense grids | town streets as a protected class (owner: main session) |
| 8 | **Names**: 3,118 lower-case starts (`naugaon`), 483 diacritics (`Bāgeshwar`, `Rāmnagar`, `Rānikhet`), 41 census codes (`Kandikhal (002)`), 52 names with no Latin letters (21 Chinese peak names, 30 Devanagari, 1 Urdu), 121 duplicates within 300 m, 24 sign destinations without Hindi, `Bhimdatta` = `भिम् डत्ता` | cosmetic, visible on every board and label | OSM spelling | **fixed in code (not yet run): `clean_name()` in `build_places.py`**; **D4**: Hindi forms below |
| 9 | **Rivers uphill** 132 km of 9,258 (1.4 %); Tehri reservoir at 770 m (full level 830 m); Bhimtal 1,318 m (real 1,370 m) | small | DEM noise; the lake level is the 15th percentile of the shore ground | none needed now; Tehri needs the dam level from outside data |
| 10 | **Highest roads**: game 5,075 m (a track, 31.34 N 78.75 E), numbered roads NH134A 4,466 m, NH9 4,382 m (the Adi Kailash road), NH7 4,059 m; OSM has roads to 5,614 m (secondary, Mana Pass) and 5,608 m (tertiary, Tibet); the NH above 4,000 m: OSM 16 km, game 1 km | 15 km of NH above 4,000 m missing | the high links are dropped as stubs | none now (Lipulekh at 81.03 E is outside the square) |
| 11 | **Region squares**: Ladakh misses Zoji La, Kunzum La, Umling La; Nepal-west misses Jomsom, Muktinath, Pokhara, Lo Manthang, Mahendranagar, Annapurna I | the landmark lists are 365 and 371 km wide, the square is 309 km | the landmark spread is wider than the square | **D7**: pick which landmarks go, or two squares each (regions session is moving them) |
| 12 | **The projection** itself (B1 to B3) | below what a player can see | equirectangular around the centre, equator value for the north-south constant | **D5** below |

### Decisions for you

**Status 2026-10-23 15:00:** all seven are still open (no producer answer is recorded). D6 is followed in practice by the world map (Natural Earth outline approved 11:30, no OSM border or label drawn). D7 has a proposal: the region `ladakh_zoji` in `regions.json` (centre 34.2 N 76.95 E; Zoji La, Dras, Sonamarg, Kargil, Leh, Khardung La, Nubra and west Pangong inside; Hanle and Demchok outside); the main session decided on 2026-10-23 (11:09, again 13:12) to use it for Ladakh and to move nepal_west to 28.6 N 82.5 E (Mustang, Pokhara), nepal_east around 27.9 N 85.5 E becomes a later map; `regions.json` is not changed yet. D5 is overtaken (below). D1 is unchanged (`gen_sign_manifest.py`: km_scale 1.0 = the odometer / job rule, producer decision 2026-10-21).

- **D1 Odometer / sign km**: keep game km x 19 (what you confirmed on 2026-10-21; plains roughly right, hill roads 13 to 37 % short) or print real road km. I recommend printing real km on the boards (the OSM way length is already carried as `real_m`; no new data), keeping the odometer as the game's own.
- **D2 Altitudes on town boards**: use OSM `ele` / curated values instead of the carved ground. Cost: one table, 30 minutes; the 17 rows I could check are in section 3.5.
- **D3 Summits**: snap the high named summits to their official height. Cost: a small stage in the heightmap build (about 1 hour with a test); it changes the terrain of every mountain top, so it needs your yes.
- **D4 Hindi**: add the 24 missing forms (14 I am sure of are listed in 3.5) and fix `Bhimdatta` -> `भीमदत्त`; needs the sign-kit word meshes rebuilt (Blender + WPF shaping), so it belongs to the next sign run.
- **D5 Projection**: keep it for Uttarakhand (switch = everything rebuilt, up to 2.6 km real of movement at the corners, every placed object and sculpt off by up to 135 game m). For Himachal, Ladakh and Nepal-west (not built yet, so free; **since 2026-10-23 they are built, headless, with the unchanged equirectangular constants of `Tools/kumaon/geo.py`, and the Nepal-west height map already clips Dhaulagiri: 25 vertices, ceiling 8,096 m real; a better projection now means rebuilding them**): use exact ellipsoid constants at the region centre (N-S error falls from -0.25 % to 0.02 %, E-W drift stays +-1.4 %), or better a transverse Mercator / conic centred on the region (all errors below 0.04 %, no angle error). 20 lines in `geo.py` and `HtsGeoRef.h`, a per-region switch in `regions.json`.
- **D6 Borders**: draw only the Natural Earth India point-of-view outline for every international line in any map the player sees (it is on disk now, approved); OSM only for internal state and district lines of Uttarakhand. Checked: OSM and Natural Earth agree within 4 km at the Nepal and Tibet borders of Uttarakhand; for Ladakh only Natural Earth exists in the project.
- **D7 Squares**: Ladakh and Nepal-west cannot hold their landmark lists in one square (section 3.7): choose the landmarks to keep.

## 3. Method and measurements

### 3.1 The projection

The game maps latitude / longitude to metres with `x = (lon - lon0) * 111320 cos(lat0)`, `y = (lat - lat0) * 110574`, then divides by 19 (heights by 10), around the centre (29.95 N, 79.30 E). I re-implemented it (and checked it against `geo.py` + `mapspec.py` to 1e-9 m), and compared it with the WGS84 ellipsoid: Vincenty geodesics (verified against the published Flinders - Buninyong test: 54,972.271 m), UTM / transverse Mercator (Karney's 6th-order series, verified against the UTM northing of 40 N: 4,427,757.2 m), a Lambert conic, and the principal scales of each projection on a 41 x 41 grid over the square. The square is 28.5534 - 31.3466 N, 77.6989 - 80.9011 E.

| line across the square | game x 19 (km) | true geodesic (km) | error (m) | error |
|---|---:|---:|---:|---:|
| N edge (east-west, 31.3 N) | 308.9 | 304.7 | +4165 | +1.37 % |
| centre line (east-west) | 308.9 | 309.1 | -247 | -0.08 % |
| S edge (east-west, 28.6 N) | 308.9 | 313.3 | -4475 | -1.43 % |
| W edge (north-south) | 308.9 | 309.6 | -776 | -0.25 % |
| central meridian (north-south) | 308.9 | 309.6 | -776 | -0.25 % |
| E edge (north-south) | 308.9 | 309.6 | -776 | -0.25 % |
| diagonal NW-SE | 436.8 | 437.5 | -680 | -0.16 % |
| diagonal NE-SW | 436.8 | 437.5 | -680 | -0.16 % |
| half diagonal centre-NE | 218.4 | 218.0 | +399 | +0.18 % |
| half diagonal centre-SW | 218.4 | 219.5 | -1103 | -0.50 % |

| projection | east-west scale (game / true) | north-south scale | worst angle error (deg) | moves the map by up to (game m) | = (real km) |
|---|---:|---:|---:|---:|---:|
| current (equirectangular, constants 110574 / 111320 cos) | 0.9857 - 1.0136 | 0.9973 - 0.9977 | 0.93 | - | - |
| equirectangular, exact ellipsoid constants at the centre | 0.9865 - 1.0145 | 0.9998 - 1.0002 | 0.84 | 21 | 0.4 |
| transverse Mercator, central meridian = centre, k0 = 1 | 1.0000 - 1.0003 | 1.0000 - 1.0003 | 0.00 | 135 | 2.6 |
| transverse Mercator, central meridian = centre, k0 = 0.9998 | 0.9998 - 1.0001 | 0.9998 - 1.0001 | 0.00 | 135 | 2.6 |
| UTM zone 44N (central meridian 81 E, k0 0.9996) | 0.9996 - 1.0009 | 0.9996 - 1.0009 | 0.00 | 308 | 5.8 |
| Lambert conformal conic, parallels at centre +-0.93 deg | 0.9999 - 1.0002 | 0.9999 - 1.0002 | 0.00 | 133 | 2.5 |
| azimuthal equidistant at the centre | 1.0000 - 1.0001 | 1.0000 - 1.0001 | 0.01 | 134 | 2.5 |

The same projection on the regions still to be built (scale of game distances against the true ones over each 309 km square):

| region | centre | current: east-west | current: north-south | exact constants: east-west | exact constants: north-south | transverse Mercator: any direction |
|---|---|---:|---:|---:|---:|---:|
| uttarakhand | 29.95 N, 79.30 E | 0.9857 - 1.0136 | 0.9973 - 0.9977 | 0.9865 - 1.0145 | 0.9998 - 1.0002 | 1.0000 - 1.0003 |
| himachal | 31.85 N, 77.35 E | 0.9845 - 1.0147 | 0.9970 - 0.9974 | 0.9854 - 1.0156 | 0.9998 - 1.0002 | 1.0000 - 1.0003 |
| ladakh | 34.15 N, 77.60 E | 0.9831 - 1.0160 | 0.9966 - 0.9971 | 0.9841 - 1.0170 | 0.9998 - 1.0002 | 1.0000 - 1.0003 |
| nepal_west | 28.60 N, 82.00 E | 0.9865 - 1.0129 | 0.9975 - 0.9979 | 0.9872 - 1.0137 | 0.9998 - 1.0002 | 1.0000 - 1.0003 |
| ladakh_zoji | 34.20 N, 76.95 E | 0.9830 - 1.0160 | 0.9966 - 0.9971 | 0.9841 - 1.0171 | 0.9998 - 1.0002 | 1.0000 - 1.0003 |

What a better projection would cost: every Python tool reads the constants through `Tools/kumaon/geo.py` (4 lines) and `mapspec.py`; copies of the formula live in `Tools/region/connectivity.py`, `Tools/roads/gen_sign_manifest.py` (class `Region`), `Tools/osm/pbf_extract.py` and the plugin's `HtsGeoRef.h`. Everything built from them (heightmap, roads, places, forest, rocks, villages, buildings, signs, gantries, landmarks, rivers, lakes, the biome / ground masks, the landscape import and every actor in the level) would move by up to 135 game m at the corners, so the full chain of `region_build.sh` (17 minutes), the plugin run, the environment bakes and the editor import would have to be repeated, and anything an artist placed or sculpted by hand would be off. Not recommended for Uttarakhand; recommended for the regions not yet built.

### 3.2 Elevation

Source: 20 SRTM 1-arc-second tiles (N28 - N31, E077 - E081) of the AWS `skadi` set, bilinear at the vertices (`build_heightmap.py`), plus `terrain_detail` (ridged noise of 8 to 256 m wavelength, up to 6.8 game m = 68 m real, at full strength where the real slope exceeds about 20 degrees (34 degrees in game units), mean -3 to -5 m on steep ground), plus the road carve. Findings:

- No void (-32768) in the 20 tiles (nor in any of the 64 tiles on disk, the other regions' included), all shared tile edges identical; 13 isolated spikes or pits (more than 150 m above or below all eight neighbours) among the 260 M samples of the 20 tiles. The tiles are void-filled before they reach us, so fill areas cannot be located; the only flat plateaus (a pixel equal to its four neighbours, above 1,500 m) are lake surfaces (Rakshastal, Manasarovar: 81.2 - 81.5 E, outside the square).
- The heightmap can hold 0 to 8,096 m (uint16, actor z 400 m, z scale 160): enough for Uttarakhand (7,793 m), too low for the Nepal square (SRTM gives Dhaulagiri 8,141 m, official 8,167 m; 45 m of the top would be cut flat).
- The stale `source` text in `kumaon_base.json` ("N28-N30 E078-E081") is old metadata; the data itself covers E077 (checked: the western strip is not clamped).

| ground (real slope) | share of the map | mean (m) | rms (m) | abs. error median (m) | p95 (m) | p99 (m) |
|---|---:|---:|---:|---:|---:|---:|
| flat (real slope < 5 deg) | 34 % | -0.1 | 3.5 | 0 | 2 | 15 |
| moderate (5-20 deg) | 19 % | -1.4 | 18.8 | 7 | 39 | 64 |
| steep (20-35 deg) | 30 % | -3.2 | 29.5 | 19 | 56 | 85 |
| very steep (> 35 deg) | 17 % | -5.2 | 32.3 | 20 | 62 | 92 |

Road carve: 24.4 M vertices (37 % of the map) are cut or filled by the roads; over those vertices the change is 1 m (median), 67 m (p95), 121 m (p99), 199 m and more at the worst spots (63 % cut, 37 % fill). This is the price of keeping roads drivable in a world whose grades are 1.9 x steeper than real (design grades 10 to 18 %).

Against the elevation tags OpenStreetMap carries (`ele`, typed in by mappers from surveys, independent of SRTM): error = height minus tag.

| OSM elevation tag on | n | height read from | bias (m) | median (m) | rms (m) | p90 abs. error (m) | max (m) |
|---|---:|---:|---:|---:|---:|---:|---:|
| peaks | 458 | SRTM at the node | -54 | -28 | 108 | 142 | 964 |
|  |  | SRTM, highest sample within 500 m | -23 | -15 | 93 | 121 | 954 |
|  |  | game ground at the node | -59 | -34 | 112 | 147 | 958 |
|  |  | game ground, highest of 9 x 9 m around | -40 | -23 | 94 | 127 | 958 |
| passes | 39 | SRTM at the node | -8 | +0 | 45 | 67 | 130 |
|  |  | SRTM, highest sample within 500 m | +163 | +151 | 194 | 281 | 435 |
|  |  | game ground at the node | -9 | +8 | 50 | 101 | 120 |
|  |  | game ground, highest of 9 x 9 m around | +17 | +30 | 56 | 95 | 115 |
| villages / towns | 8 | SRTM at the node | -69 | -67 | 126 | 197 | 256 |
|  |  | SRTM, highest sample within 500 m | +288 | +276 | 342 | 551 | 627 |
|  |  | game ground at the node | -96 | -88 | 147 | 208 | 327 |
|  |  | game ground, highest of 9 x 9 m around | -56 | -35 | 125 | 180 | 284 |
| all | 505 | SRTM at the node | -50 | -23 | 104 | 138 | 964 |
|  |  | SRTM, highest sample within 500 m | -4 | -11 | 113 | 163 | 954 |
|  |  | game ground at the node | -56 | -31 | 109 | 144 | 958 |
|  |  | game ground, highest of 9 x 9 m around | -36 | -21 | 92 | 125 | 958 |

| peak height (OSM tag) | n | SRTM at the node minus tag, median (m) | p90 abs. error (m) | highest SRTM within 500 m minus tag, median (m) | p10 / p90 (m) |
|---|---:|---:|---:|---:|---:|
| 0 - 2000 m | 85 | -5 | 22 | +2 | -16 / +25 |
| 2000 - 3000 m | 83 | -7 | 28 | -2 | -19 / +17 |
| 3000 - 5000 m | 48 | -11 | 101 | +4 | -31 / +130 |
| 5000 - 6000 m | 43 | -29 | 251 | -10 | -96 / +178 |
| 6000 - 7000 m | 184 | -75 | 177 | -55 | -131 / -7 |
| 7000 - 8000 m | 15 | -64 | 226 | -26 | -88 / -15 |

Summits with the largest SRTM deficit (highest SRTM sample within 500 m of the OSM node against the OSM tag), and the largest errors at the node:

| peak (largest SRTM deficit) | OSM tag (m) | SRTM at the node (m) | highest SRTM within 500 m (m) | SRTM - tag (m) | game ground at the node (m) |
|---|---:|---:|---:|---:|---:|
| Thalaiyasagar | 6904 | 6523 | 6543 | -361 | 6543 |
| Bhrigupanth | 6772 | 6477 | 6479 | -293 | 6480 |
| Chamrao Parvat | 6910 | 6587 | 6619 | -291 | 6562 |
| Manda I | 6511 | 6227 | 6261 | -250 | 6176 |
| Vasuki Parvat | 6792 | 6520 | 6578 | -214 | 6506 |
| Shivling | 6543 | 6330 | 6339 | -204 | 6325 |
| Vasuki S | 6702 | 6421 | 6499 | -203 | 6417 |
| Changabang | 6864 | 6668 | 6670 | -194 | 6667 |
| Chikula We | 6038 | 5838 | 5845 | -193 | 5795 |
| Manda II | 6568 | 6383 | 6400 | -168 | 6366 |

The OSM node of a summit is often beside the summit: the largest errors at the node (below) are mostly the node, not the DEM.

| peak (largest error at the OSM node) | OSM tag (m) | SRTM at the node (m) | highest SRTM within 500 m (m) | game ground at the node (m) |
|---|---:|---:|---:|---:|
| Bhagirathi 1 | 6856 | 6224 | 6785 | 6245 |
| Satopanth | 7075 | 6553 | 7064 | 6528 |
| Gorur Forked Peak | 6267 | 5827 | 6104 | 5859 |
| Thalaiyasagar | 6904 | 6523 | 6543 | 6543 |
| HATHI PARVAT | 6727 | 6363 | 6583 | 6386 |
| Chamrao Parvat | 6910 | 6587 | 6619 | 6562 |

### 3.3 Places

`kumaon_places.json` holds 19,772 named places (the square holds 19,770 named OSM place nodes); the 5,068 unnamed ones are not in. Placement is exact (B4). Two data problems: (1) the `z` of 1,245 places (6.3 %) is from the carved ground of 2026-10-21 02:33 and differs from today's ground by more than 3 game m (111 by more than 10 m): it feeds `build_villages.py` (plains / hills style at 600 m) and `building_places.json`; re-run `build_places.py` after the chain. (2) `hq` flags 12 of the 13 district headquarters of the state and Gairsain besides; Bageshwar is not flagged because OSM spells the town `Bāgeshwar` (a macron) and the match is on the plain spelling.

| OSM place type | places | nearest game road: median (m) | p90 (m) | within 500 m | within 2 km | none within 11 km |
|---|---:|---:|---:|---:|---:|---:|
| city | 17 | 135 | 629 | 76 % | 100 % | 0 |
| town | 123 | 159 | 571 | 86 % | 98 % | 0 |
| village | 3790 | 248 | 1754 | 66 % | 92 % | 0 |
| hamlet | 13226 | 566 | 2466 | 46 % | 86 % | 17 |
| suburb | 61 | 289 | 1455 | 64 % | 97 % | 0 |
| isolated_dwelling | 1358 | 1444 | 4683 | 20 % | 62 % | 11 |
| locality | 327 | 1042 | 7498 | 35 % | 57 % | 20 |
| peak | 434 | 5374 | 11915 | 4 % | 15 % | 120 |
| pass | 436 | 2269 | 8874 | 29 % | 45 % | 20 |

Towns and cities farthest from any game road (any class):

| town / city | type | nearest game road (m real) |
|---|---|---:|
| Kedarnath | town | 9466 |
| Virbhadra | town | 2853 |
| Jaspur | town | 1880 |
| Kichha | town | 1559 |
| Pilibhit | city | 1550 |
| Rishikesh | town | 1452 |
| Bhimtal | town | 1305 |
| Kaladhungi | town | 1269 |
| Sultanpur | town | 967 |
| Thakurdwara | town | 962 |
| Mussoorie | town | 911 |
| Gopeshwar | town | 789 |
| Bhimdatta | city | 646 |
| Roorkee | city | 617 |
| Hasanpur | town | 586 |

The reference list (own knowledge: Wikipedia-style coordinates and altitudes from memory, +-1 to 3 km and +-50 to 150 m; the aerodromes are surveyed reference points). Columns: the OSM node of the same name against my position; my altitude, OSM's `ele`; SRTM and the game ground at the OSM node; error of the game ground; nearest game road.

| place (own knowledge list) | kind | OSM node vs own position (m) | own altitude (m) | OSM ele tag (m) | SRTM at the OSM node (m) | game ground (m) | game - own (m) | nearest game road (m) |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Dehradun | city | 273 | - | 435 | 648 | 654 | - | 217 |
| Haridwar | city | 912 | 249 | - | 285 | 286 | +37 | 899 |
| Rishikesh | town | 3014 | 372 | - | 372 | 372 | +0 | 1770 |
| Roorkee | city | 1288 | 268 | - | 270 | 265 | -3 | 263 |
| Mussoorie | town | 703 | 2005 | - | 2046 | 2057 | +52 | 1411 |
| Chakrata | town | 378 | 2118 | - | 2134 | 2015 | -103 | 9 |
| Vikasnagar | town | 294 | - | - | 468 | 468 | - | 991 |
| New Tehri | town | 551 | - | - | 1791 | 1761 | - | 3 |
| Uttarkashi | town | 539 | 1158 | - | 1129 | 1132 | -26 | 502 |
| Harsil | village | 528 | 2620 | - | 2493 | 2533 | -87 | 199 |
| Guptkashi | town | 981 | 1319 | - | 1394 | 1280 | -39 | 235 |
| Rudraprayag | town | 228 | 895 | - | 663 | 662 | -233 | 57 |
| Karnaprayag | town | 554 | - | - | 801 | 781 | - | 117 |
| Gopeshwar | town | 279 | - | - | 1464 | 1479 | - | 789 |
| Joshimath | town | 336 | 1890 | - | 1896 | 1822 | -68 | 33 |
| Pauri | town | 638 | 1650 | - | 1623 | 1624 | -26 | 392 |
| Srinagar | town | 640 | 560 | - | 570 | 569 | +9 | 270 |
| Devprayag | town | 139 | 475 | - | 487 | 438 | -37 | 75 |
| Lansdowne | town | 269 | 1706 | - | 1654 | 1641 | -65 | 170 |
| Kotdwar | town | 280 | 404 | - | 381 | 382 | -22 | 202 |
| Nainital | town | 665 | - | - | 2057 | 2103 | - | 290 |
| Bhimtal | town | 441 | 1370 | - | 1341 | 1332 | -38 | 1305 |
| Haldwani | city | 1509 | 424 | - | 439 | 433 | +9 | 198 |
| Kathgodam | town | 208 | 554 | - | 518 | 524 | -30 | 60 |
| Ramnagar | town | 58 | 344 | - | 368 | 369 | +25 | 570 |
| Kashipur | city | 151 | 210 | - | 236 | 232 | +22 | 124 |
| Rudrapur | city | 543 | - | - | 213 | 209 | - | 34 |
| Sitarganj | town | 378 | - | - | 215 | 214 | - | 76 |
| Khatima | town | 41 | - | - | 213 | 207 | - | 299 |
| Tanakpur | town | 112 | - | - | 261 | 258 | - | 125 |
| Champawat | town | 159 | 1615 | - | 1658 | 1632 | +17 | 89 |
| Pithoragarh | town | 441 | 1514 | - | 1617 | 1539 | +25 | 91 |
| Dharchula | town | 732 | 915 | - | 893 | 951 | +36 | 227 |
| Munsiyari | town | 182 | 2200 | - | 2277 | 2246 | +46 | 150 |
| Almora | town | 650 | 1638 | - | 1621 | 1620 | -18 | 379 |
| Ranikhet | town | 363 | 1869 | - | 1760 | 1716 | -153 | 574 |
| Kausani | village | no OSM node | 1890 | - | - | - | - | - |
| Bageshwar | town | 87 | 960 | - | 884 | 893 | -67 | 257 |
| Mukteshwar | village | 228 | 2286 | - | 2344 | 2241 | -45 | 144 |
| Moradabad | city | 565 | 190 | - | 201 | 202 | +12 | 275 |
| Bijnor | city | 345 | - | - | 238 | 232 | - | 89 |
| Najibabad | town | 78 | - | - | 273 | 268 | - | 19 |
| Rampur | city | 369 | - | - | 195 | 195 | - | 251 |
| Pilibhit | city | 216 | - | - | 190 | 189 | - | 1550 |
| Gangotri | temple | 37 | 3100 | 3300 | 3044 | 2973 | -127 | 27 |
| Yamunotri | temple | 1881 | 3293 | - | 3213 | 3151 | -142 | 5101 |
| Kedarnath | temple | 145 | 3583 | - | 3539 | 3471 | -112 | 9466 |
| Badrinath | temple | 131 | 3133 | - | 3110 | 3113 | -20 | 37 |
| Hemkund Sahib | temple | no OSM node | 4329 | - | - | - | - | - |
| Tungnath | temple | no OSM node | 3680 | - | - | - | - | - |
| Har Ki Pauri | temple | 85 | - | - | 290 | 305 | - | 29 |
| Kainchi Dham | temple | no OSM node | - | - | - | - | - | - |
| Jageshwar | temple | 241 | 1870 | - | 1808 | 1750 | -120 | 60 |
| Jolly Grant Airport | airport | no OSM node | 558 | - | - | - | - | - |
| Pantnagar Airport | airport | no OSM node | 230 | - | - | - | - | - |
| Naini Lake | lake | no OSM node | 1938 | - | - | - | - | - |
| Bhimtal Lake | lake | 378 | 1370 | - | 1341 | 1332 | -38 | 1305 |
| Roopkund | lake | no OSM node | 5029 | - | - | - | - | - |
| Gaumukh | glacier | 717 | 3892 | - | 4094 | 4101 | +209 | 15308 |
| Nanda Devi | peak | 108 | 7816 | 7816 | 7790 | 7784 | -32 | - |
| Kamet | peak | 117 | 7756 | 7756 | 7610 | 7651 | -105 | 12693 |
| Trisul | peak | 1165 | 7120 | 7120 | 7062 | 7081 | -39 | 16044 |
| Chaukhamba I | peak | 317 | 7138 | 7138 | 7074 | 7076 | -62 | - |
| Nanda Kot | peak | 246 | 6861 | 6861 | 6832 | 6828 | -34 | - |
| Panchchuli II | peak | 945 | 6904 | 6903 | 6756 | 6758 | -146 | 11243 |
| Kedarnath Main | peak | 872 | 6940 | 6940 | 6870 | 6886 | -54 | - |
| Dunagiri | peak | 127 | 7066 | 7066 | 7034 | 6978 | -88 | 11042 |
| Hardeol | peak | 139 | 7151 | 7151 | 7077 | 7081 | -70 | 16243 |
| Changabang | peak | 168 | 6864 | 6864 | 6668 | 6667 | -197 | 16292 |
| Abi Gamin | peak | 10 | 7355 | 7355 | 7233 | 7274 | -81 | 13702 |
| Mana Peak | peak | 2 | 7272 | 7272 | 7019 | 7054 | -218 | 13209 |
| Neelkanth | peak | 1602 | 6596 | 6596 | 6506 | 6500 | -96 | 8114 |
| Shivling | peak | 1 | 6543 | 6543 | 6330 | 6325 | -218 | 16754 |
| Satopanth | peak | 5 | 7075 | 7075 | 6553 | 6528 | -548 | - |
| Bhagirathi I | peak | 5 | 6856 | 6856 | 6224 | 6245 | -611 | - |
| Mana Pass | pass | 1515 | 5545 | 5674 | 5623 | 5575 | +30 | 27 |
| Niti Pass | pass | 9560 | 5068 | 5023 | 5062 | 5045 | -23 | 12 |
| Bali Pass | pass | 4187 | 4800 | 4800 | 4844 | 4851 | +51 | 7689 |

Reading it: OSM and my own knowledge agree to 326 m (median); towns on steep ground differ by 100 to 230 m from the altitude of the town's upper part (Rudraprayag, Almora, Ranikhet: the node is on the valley side), which is a property of the definition as much as of the data; the high peaks are 100 to 600 m low (3.2). The two aerodromes, whose coordinates are surveyed, are the cleanest check: the game ground is 9 m below Jolly Grant's published 558 m and 8 m above Pantnagar's 230 m.

### 3.4 Roads

OSM source: 365,290 ways, 156,012 km (path / footway / cycleway 16,016 km are not game roads). Game: the plugin input `kumaon_roads_prepared.json` (25,006 roads). Coverage = share of the sampled OSM length (every 120 m on NH / SH / MDR, 250 m ODR, 500 m the rest) with a game road of the same or a better class within 100 / 200 / 400 real metres.

| class | OSM km (all ways) | OSM km sampled in the square | game roads / km x 19 | OSM length with a game road of the same or better class within 100 / 200 / 400 m | distance game road to OSM line p50 / p90 / p99 (m) |
|---|---:|---:|---:|---:|---:|
| NH (trunk, motorway) | 6665 | 5635 | 2374 / 2874 | 63 / 74 / 83 % | 34 / 205 / 370 |
| SH (primary) | 4709 | 4239 | 1789 / 2577 | 62 / 76 / 86 % | 43 / 222 / 373 |
| MDR (secondary) | 3696 | 3003 | 1460 / 1797 | 66 / 76 / 85 % | 32 / 207 / 370 |
| ODR (tertiary) | 19580 | 16774 | 6419 / 7859 | 53 / 64 / 74 % | 38 / 233 / 380 |
| VIL (unclassified, residential) | 83856 | 125156 | 13065 / 13139 | 24 / 39 / 58 % | 133 / 323 / 391 |
| TRK (track, service) | 21491 | 30753 | 3491 / 2804 | 25 / 38 / 56 % | 123 / 324 / 392 |

How the network is cut: the ends that belong to no junction, and how far each is from a road of another piece (the connectivity work starts here):

NH / SH / MDR road ends that are in no junction: 158 (NH 73, SH 48, MDR 37). Touching a road of another piece (40 m or less, a missing junction): 4; a foreign piece within 400 m: 16, within 2 km: 69, within 5 km: 95.

| road | class | end of the road at | gap to a road of another piece (m) | its own piece (km) | the other piece (km) |
|---|---|---|---:|---:|---:|
| NH7 | NH | 30.1833 N, 78.1422 E | 0 | 26 | 15 |
| NH9 | SH | 28.7303 N, 77.9056 E | 0 | 6 | 22944 |
| SH | MDR | 30.5181 N, 77.8906 E | 0 | 112 | 523 |
| NH9 | SH | 28.7561 N, 77.9561 E | 0 | 6 | 22944 |
| NH03 | SH | 29.3548 N, 80.6128 E | 164 | 144 | 31 |
| NH507 | NH | 30.5381 N, 77.8958 E | 180 | 7 | 523 |
| NH34 | NH | 30.5515 N, 78.3193 E | 185 | 233 | 523 |
| SH 37 | SH | 29.5721 N, 79.6778 E | 236 | 22944 | 15 |
| NH707 | NH | 30.9510 N, 77.8518 E | 247 | 27 | 523 |
| NH109 | NH | 29.4279 N, 79.5086 E | 249 | 22944 | 32 |
| NH309 | NH | 30.0761 N, 78.9779 E | 296 | 19 | 22944 |
| NH9 | NH | 28.7548 N, 77.9588 E | 297 | 22944 | 6 |
| NH107 | NH | 30.4540 N, 79.0741 E | 377 | 353 | 111 |
| - | MDR | 30.1555 N, 78.6128 E | 383 | 353 | 120 |

Pictures: `Docs/MAP_ACCURACY_pictures/roads_pieces.png` (game NH / SH / MDR roads, one colour per connected piece, grey = the main piece, blue squares = towns more than 1 km from a road) and `roads_missing.png` (red = OSM main road with no game road within 400 m).

Numbered roads (OSM sums every way of a ref, both carriageways of a dual road included; "pieces" = connected components):

| ref | OSM km (ways, pieces) | game km x 19 (roads, pieces) | covered by a game road of that ref within 200 m |
|---|---:|---:|---:|
| NH9 | 927 (615, 13) | 441 (377, 4) | 73 % |
| NH34 | 652 (565, 11) | 292 (224, 6) | 75 % |
| NH7 | 524 (460, 4) | 276 (246, 15) | 67 % |
| NH334 | 450 (545, 14) | 91 (123, 5) | 53 % |
| NH309 | 393 (274, 3) | 218 (179, 5) | 73 % |
| NH109 | 363 (155, 5) | 215 (138, 4) | 76 % |
| NH707A | 305 (98, 2) | 163 (93, 8) | 77 % |
| NH109K | 287 (94, 3) | 199 (128, 1) | 86 % |
| NH66 | 283 (97, 4) | 169 (110, 6) | 68 % |
| NH734 | 259 (230, 2) | 94 (97, 3) | 70 % |
| SH10 | 224 (55, 6) | 137 (84, 2) | 69 % |
| NH03 | 210 (67, 2) | 102 (76, 7) | 83 % |
| SH64 | 208 (33, 3) | 126 (62, 1) | 76 % |
| NH309A | 204 (49, 1) | 129 (59, 3) | 72 % |
| SH32 | 202 (65, 6) | 110 (63, 3) | 76 % |
| SH51 | 179 (30, 6) | 119 (82, 1) | 90 % |
| SH60 | 174 (18, 3) | 123 (64, 1) | 66 % |
| SH15 | 164 (52, 18) | 115 (90, 3) | 87 % |
| NH707 | 158 (59, 1) | 65 (35, 3) | 86 % |
| SH52 | 148 (64, 4) | 97 (54, 1) | 80 % |
| NH05 | 146 (133, 4) | 71 (71, 1) | 80 % |
| SH57 | 143 (46, 3) | 58 (31, 2) | 78 % |
| NH534 | 141 (55, 3) | 97 (73, 2) | 81 % |
| NH530 | 141 (71, 2) | 20 (16, 1) | 60 % |

The OSM sums over-count: both carriageways of a dual road are separate ways (NH 7: 164 of its 460 ways are one-way) and the ref sits on every alignment that carries it (NH 7 = 524 km of ways, of which 473 km form the main piece from Vikasnagar / Dehradun through Rishikesh to Badrinath and Mana, plus three short ones). I do not know the official lengths of the national highways reliably enough to use them (the 2010 renumbering and the Char Dham upgrades changed them), so the length of a numbered road is tested through signposted distances along it, in the next table (Rishikesh - Badrinath on NH 7: OSM 292 km, signposted 295 to 299; Haridwar - Rishikesh: 26 against 24). A second session measured the same squeeze from the curve side: map roads turn 80 to 118 degrees per km where the real ones turn 529 to 772 (`Docs/Research/TOUGH_ROADS.md`), which is why hill roads come out shorter.

Distances between well known towns (the "known" column is my own knowledge of signposted road distances, +- the tolerance given; the OSM column is the shortest path over the OSM trunk .. tertiary roads, which reproduces the known values within 8 % for 22 of 27 pairs, median ratio 0.98 (the others: Dehradun - Mussoorie -25 %, Haridwar - Roorkee -14 %, Haldwani - Ramnagar -11 %, Almora - Pithoragarh -9 %, Haridwar - Rishikesh +9 %, where my signpost memory may be at fault); "NO ROUTE" = the two towns are on different pieces of the game network):

| pair | known by road (km, own knowledge) | OSM roads (km) | game roads x 19 = odometer (km) | game / known | straight line (km) |
|---|---:|---:|---:|---:|---:|
| Haridwar - Rishikesh | 24 +- 2 | 26 | NO ROUTE | - | 24 |
| Dehradun - Rishikesh | 43 +- 3 | 40 | NO ROUTE | - | 34 |
| Dehradun - Haridwar | 53 +- 4 | 52 | NO ROUTE | - | 44 |
| Dehradun - Mussoorie | 33 +- 8 | 25 | NO ROUTE | - | 15 |
| Haridwar - Roorkee | 32 +- 4 | 28 | 31 | 0.98 | 26 |
| Rishikesh - Devprayag | 70 +- 4 | 70 | NO ROUTE | - | 30 |
| Devprayag - Srinagar | 35 +- 3 | 33 | NO ROUTE | - | 20 |
| Srinagar - Rudraprayag | 34 +- 3 | 32 | NO ROUTE | - | 20 |
| Rishikesh - Rudraprayag | 140 +- 6 | 135 | NO ROUTE | - | 69 |
| Rishikesh - Joshimath | 252 +- 8 | 249 | NO ROUTE | - | 132 |
| Joshimath - Badrinath | 44 +- 4 | 43 | NO ROUTE | - | 22 |
| Rishikesh - Badrinath | 297 +- 8 | 292 | NO ROUTE | - | 135 |
| Haridwar - Badrinath | 322 +- 8 | 317 | NO ROUTE | - | 157 |
| Uttarkashi - Gangotri | 99 +- 6 | 98 | NO ROUTE | - | 56 |
| Rudraprayag - Guptkashi | 41 +- 5 | 42 | NO ROUTE | - | 29 |
| Haldwani - Kathgodam | 6 +- 2 | 6 | 5 | 0.89 | 6 |
| Kathgodam - Nainital | 35 +- 3 | 36 | NO ROUTE | - | 16 |
| Haldwani - Nainital | 40 +- 5 | 42 | NO ROUTE | - | 21 |
| Nainital - Almora | 68 +- 8 | 73 | NO ROUTE | - | 31 |
| Haldwani - Almora | 92 +- 8 | 97 | 348 | 3.79 | 45 |
| Almora - Ranikhet | 50 +- 4 | 47 | 55 | 1.10 | 23 |
| Almora - Bageshwar | 70 +- 6 | 68 | 49 | 0.69 | 28 |
| Almora - Pithoragarh | 125 +- 10 | 113 | 139 | 1.11 | 53 |
| Pithoragarh - Dharchula | 92 +- 8 | 90 | 59 | 0.65 | 42 |
| Pithoragarh - Champawat | 77 +- 8 | 74 | 276 | 3.58 | 30 |
| Tanakpur - Champawat | 75 +- 8 | 74 | NO ROUTE | - | 29 |
| Haldwani - Ramnagar | 60 +- 8 | 53 | 52 | 0.87 | 44 |

Kilometres printed on the direction boards (sign km = game route x 19) against the OSM road distance from the board to the destination (a seeded sample):

19 of 120 sampled board / destination pairs are measurable (both ends within 300 m of an OSM trunk .. tertiary road and a plausible path): board km / OSM road km: median 0.78, p10 0.45, p90 0.98.

| destination on the board | km on the board | km by OSM road | straight line km | board / OSM |
|---|---:|---:|---:|---:|
| Khalanga | 15 | 16 | 12 | 0.91 |
| Ranikhet | 30 | 16 | 16 | 1.85 |
| Kapkot | 25 | 27 | 19 | 0.93 |
| Khalanga | 35 | 51 | 26 | 0.68 |
| Almora | 46 | 54 | 27 | 0.86 |
| Bijnor | 29 | 61 | 29 | 0.47 |
| Bijnor | 38 | 68 | 30 | 0.56 |
| Ranikhet | 51 | 65 | 31 | 0.78 |
| Almora | 57 | 62 | 32 | 0.92 |
| Almora | 68 | 73 | 35 | 0.94 |
| Almora | 45 | 56 | 36 | 0.81 |
| Haridwar | 58 | 77 | 37 | 0.75 |
| Bijnor | 39 | 97 | 38 | 0.40 |
| Bijnor | 40 | 106 | 41 | 0.38 |
| Almora | 66 | 110 | 42 | 0.60 |
| Bijnor | 52 | 113 | 45 | 0.46 |
| Pithoragarh | 94 | 94 | 55 | 1.01 |
| Bijnor | 80 | 125 | 62 | 0.64 |
| Pithoragarh | 109 | 111 | 69 | 0.98 |

What the pipeline dropped (overlap removal of `network.py`, then finalize's stages):

| class | ways dropped by the overlap removal (network.py) | real km (x 19) |
|---|---:|---:|
| NH (trunk, motorway) | 188 | 117 |
| SH (primary) | 60 | 43 |
| MDR (secondary) | 64 | 40 |
| ODR (tertiary) | 1055 | 836 |
| VIL (unclassified, residential) | 5963 | 4070 |
| TRK (track, service) | 3915 | 2580 |

| finalize stage | NH / SH / MDR pieces taken out and their length (x 19) |
|---|---|
| inside a pad | NH: 4410 pieces 300 km / SH: 2565 pieces 139 km / MDR: 2571 pieces 129 km |
| stub (cascade) | NH: 1677 pieces 195 km / SH: 1554 pieces 151 km / MDR: 2556 pieces 197 km |
| stub under 30 m | NH: 633 pieces 94 km / SH: 368 pieces 50 km / MDR: 462 pieces 59 km |
| trimmed away | NH: 369 pieces 80 km / SH: 286 pieces 51 km / MDR: 386 pieces 64 km |
| island | NH: 367 pieces 55 km / SH: 166 pieces 17 km / MDR: 239 pieces 25 km |
| crowded pad | NH: 282 pieces 56 km / SH: 79 pieces 15 km / MDR: 80 pieces 16 km |
| overlap pass | NH: 7 pieces 8 km / SH: 7 pieces 8 km / MDR: 6 pieces 5 km |
| levels do not meet | NH: 15 pieces 6 km / SH: 9 pieces 3 km / MDR: 3 pieces 1 km |

Height of the game roads against the SRTM terrain at the same place (what a driver's altimeter would disagree about):

| class | vertices | bias (m) | abs. error median (m) | p90 (m) | p99 (m) | max (m) |
|---|---:|---:|---:|---:|---:|---:|
| NH (trunk, motorway) | 13348 | -3 | 12 | 68 | 133 | 362 |
| SH (primary) | 13566 | -10 | 18 | 79 | 145 | 546 |
| MDR (secondary) | 9216 | -6 | 3 | 61 | 127 | 332 |
| ODR (tertiary) | 43807 | -3 | 3 | 52 | 115 | 256 |
| VIL (unclassified, residential) | 75077 | -2 | 1 | 42 | 110 | 325 |
| TRK (track, service) | 15661 | -2 | 1 | 24 | 107 | 238 |

### 3.5 Names

The game takes `name:en`, else `name`, of the OSM place node.

| what | places | examples |
|---|---:|---|
| script latin | 19712 | Gulavthi [village]; Madho Tanda [village]; Nyoriya Husenpur [village] |
| starts lower case | 3118 | naugaon [village]; baburkhol [village]; timli [hamlet] |
| diacritics on a Latin name (Bageshwar is spelled with a macron) | 483 | Rāmnagar [town]; Bāgeshwar [town]; Baijnāth [town] |
| bracket / slash / semicolon / comma | 43 | Chandrapuri (001) [village]; Kandikhal (002) [hamlet]; Pokhri(004) [village] |
| digit in name | 41 | Chandrapuri (001) [village]; Kandikhal (002) [hamlet]; JN1 [village] |
| script devanagari | 30 | दुगालखोला [village]; न्वाली [village]; सित्तड [village] |
| only a Devanagari name in OSM (no name:en) | 30 | दुगालखोला [village]; न्वाली [village]; सित्तड [village] |
| script cjk | 21 | 库日 [peak]; 贾达普 [peak]; 索囊 [peak] |
| name and name:en differ (both Latin) | 12 | Joshimath [town] name='Joshīmath' en='Joshimath'; Bahadrabad [suburb] name='Bahādrābād' en='Bahadrabad'; Chaukhamba [peak] name='Chaukhamba III' en='Chaukhamba' |
| all upper case | 12 | BAMPA [hamlet]; ARIES [locality]; KAGA [hamlet] |
| script latin+devanagari | 5 | Gaga गागा [hamlet]; खाण्यासिनी Khanyasni [village]; Ratkot Tibba रतकोट तिब्बा [peak] |
| script latin+cjk | 3 | 乌扎拉 - Unta Dhura [pass]; 马香拉 Mangsha Dhura [pass]; 公达次仁Sangthang [peak] |
| longer than 32 characters | 2 | Mohabatpur Bhagwantpur Ki Maddaya [village]; Fatehpur Range (Dhamua Dunga Area) (CT) [locality] |
| script arabic | 1 | محلہ کلکتہ [locality] |

Hindi on the boards (`name:hi`, else `name:ne`, else `signs_overrides.json`). The 24 destinations without a Hindi line: Agastmuni, Asmoli, Bahsuma, Balach, Bara Wara Khas, Barhapura, Bhensia, Dhampur, Fulbari 25 Ghar, Ganeshpur, Gangori, Garja, Gauchar, Haldaur, Kalika Bajar, Khabri Avwal, Khalanga, Lohaghat, Mawana, Narendranagar, Sahanpur, Sainj, Sherkot, Umri Kalan. Forms I am sure of (own knowledge; to be checked before use): Agastmuni अगस्त्यमुनि, Asmoli असमोली, Bahsuma बहसूमा, Dhampur धामपुर, Ganeshpur गणेशपुर, Gangori गंगोरी, Gauchar गौचर, Haldaur हल्दौर, Kalika Bajar कालिका बाज़ार, Khalanga खलंगा, Lohaghat लोहाघाट, Mawana मवाना, Narendranagar नरेन्द्रनगर, Sahanpur सहानपुर. `Bhimdatta` carries `भिम् डत्ता` (a space and a halant inside the Nepali OSM tag); the name is `भीमदत्त`. Eight Hindi lines come from the Nepali tag `name:ne` (Kiratpur, Babathan, Laksmipur, Beldadi, Amraiya, Attairya, Syauli, Amargadhi): Devanagari, but Nepali spelling.

Altitude printed on the town boards against my altitude (board = OSM `ele`, else game ground x 10 rounded to 5 m):

| town | board (m) | own (m) | error (m) |
|---|---:|---:|---:|
| Roorkee | 270 | 268 | +2 |
| Mussoorie | 2,005 | 2,005 | 0 |
| Rishikesh | 365 | 372 | -7 |
| Srinagar | 570 | 560 | +10 |
| Haldwani | 435 | 424 | +11 |
| Champawat | 1,630 | 1,615 | +15 |
| Pithoragarh | 1,540 | 1,514 | +26 |
| Ramnagar | 370 | 344 | +26 |
| Uttarkashi | 1,130 | 1,158 | -28 |
| Kathgodam | 525 | 554 | -29 |
| Haridwar | 290 | 249 | +41 |
| Bageshwar | 895 | 960 | -65 |
| Joshimath | 1,820 | 1,890 | -70 |
| Lansdowne | 1,635 | 1,706 | -71 |
| Chakrata | 2,015 | 2,118 | -103 |
| Ranikhet | 1,765 | 1,869 | -104 |
| Rudraprayag | 660 | 895 | -235 |

### 3.6 Borders and water

OSM admin relations in the extract: 4 states, 13 districts, 6 sub-districts (levels 4, 5, 6). No country-level (level 2) relation is extracted: the international border appears only as part of the state outlines. Areas are computed on the ellipsoid (equal-area cylindrical on the authalic sphere).

| admin level | name | rings | open rings | area on the ellipsoid (km2) |
|---|---|---:|---:|---:|
| 4 | Himachal Pradesh | 1 | 0 | 55679 |
| 5 | Uttarkashi | 1 | 0 | 8025 |
| 5 | Chamoli | 1 | 0 | 7803 |
| 5 | Pithoragarh district | 1 | 0 | 7215 |
| 5 | Bageshwar | 1 | 0 | 2235 |
| 5 | Rudraprayag | 1 | 0 | 1987 |
| 5 | Tehri Garhwal | 1 | 0 | 3909 |
| 5 | Almora | 1 | 0 | 3145 |
| 5 | Champawat | 1 | 0 | 1769 |
| 5 | Udham Singh Nagar | 1 | 0 | 2664 |
| 5 | Pauri Garhwal | 1 | 0 | 5280 |
| 5 | Haridwar | 1 | 0 | 2289 |
| 5 | Dehradun | 1 | 0 | 3109 |
| 4 | Uttar Pradesh | 3 | 0 | 241030 |
| 4 | Haryana | 2 | 0 | 44207 |
| 5 | Nainital | 1 | 0 | 3993 |
| 4 | Uttarakhand | 1 | 0 | 53422 |

- **Uttarakhand**: 53,422 km2 against 53,483 km2 official (-0.11 %); bounding box 28.724 - 31.459 N, 77.571 - 81.046 E. The east edge 81.046 E is beyond Lipulekh (81.03 E): the outline includes the Kalapani - Lipulekh - Limpiyadhura area the way India's official map does (Nepal's 2020 map does not), so against the Survey of India depiction this outline is consistent. Barahoti (Chamoli, Tibet border) is not separately checked. 99.4 % of the state is inside the 309 km square; the missing strip is the Kalapani - Lipulekh end of Pithoragarh (98.5 % of the district is in), the Harsil - Nelong tip of Uttarkashi (98.1 %) and the Yamuna edge of Dehradun (98.2 %).
- **The legal rule** (the project's working assumption; I could not check it offline and this is not legal advice): the external boundary of India must be shown as the Survey of India depicts it. The Geospatial Information Regulation Bill of 2016 proposed heavy penalties for a wrong or false boundary; my recollection is that it lapsed in 2019 and that the National Map Policy (2005) and the 2021 geospatial guidelines are what apply today, so whether it is an Act, a guideline or both is for someone who knows to confirm. The safe and expected course is the same either way. OSM draws the lines the way they are *held* (de facto): in Ladakh that is the Line of Control / Line of Actual Control, not India's claimed boundary (which includes Gilgit-Baltistan and Aksai Chin); the Nepal side of Kalapani and some China-side stretches differ too. A game that shows OSM borders, border labels or "country" names in the Ladakh or Himachal squares, or a world map built from OSM relations, would be on the wrong side of that rule. In the Uttarakhand square the OSM state outline is already the Indian one (above), and nothing else in the data draws a border: the district lines appear only in the preview PNG.
- **Against the Natural Earth India point-of-view outline** (`Data/Raw/world/ne_10m_admin_0_countries_ind.geojson`, 13 MB, public domain, downloaded by the main session after your approval on 2026-10-23, read here without any other download). It is a generalised 1:10 million dataset, so differences under 2 to 3 km are its own roughness, not a border question. Both outlines were rasterised on 0.004 degree cells over each square; the border distance is measured from every cell of the Natural Earth India boundary to the nearest cell of the OSM boundary:

| square | border | length of the Natural Earth line (km) | distance to the OSM line: median (km) | p90 (km) | max (km) | beyond 3 km | where the maximum is |
|---|---|---:|---:|---:|---:|---:|---|
| uttarakhand | Nepal | 287 | 1.8 | 2.7 | 3.8 | 4 % | 29.32 N, 80.25 E |
| uttarakhand | Tibet (China) | 274 | 1.2 | 2.6 | 4.0 | 2 % | 30.56 N, 80.18 E |
| himachal | Tibet (China) | 154 | 2.3 | 4.5 | 5.9 | 30 % | 32.22 N, 78.46 E |

| square | square (km2) | India in Natural Earth (km2) | India in OSM (UK + HP + UP + Haryana) (km2) | only in Natural Earth (km2) | only in OSM (km2) |
|---|---:|---:|---:|---:|---:|
| uttarakhand | 95722 | 75261 | 76102 | 78 | 918 |
| himachal (OSM has 4 states only) | 95715 | 91311 | 65970 | 25875 | 533 |

What the four squares contain, country by country, on the India point of view (share of each square's area):

| square | India | Nepal | China | Pakistan | Bhutan | Afghanistan | elsewhere |
|---|---:|---:|---:|---:|---:|---:|---:|
| uttarakhand | 78.7 % | 10.0 % | 11.3 % | - | - | - | - |
| himachal | 95.4 % | - | 4.6 % | - | - | - | - |
| ladakh | 97.1 % | - | 2.9 % | - | - | - | - |
| nepal_west | 26.2 % | 69.0 % | 4.8 % | - | - | - | - |

  Reading it: in the Uttarakhand square the two outlines are the same line within about 4 km all along the Nepal border (287 km) and the Tibet border (274 km); OSM puts the border on average 1.6 km outside the generalised line (918 km2 of OSM-only area against 78 km2 of Natural-Earth-only: 1.2 % of India's area in the square). At 30.1 - 30.5 N Natural Earth India reaches 81.003 E and OSM Uttarakhand 81.046 E: both contain the Kalapani - Lipulekh - Limpiyadhura strip, as India's official map does. On the Himachal Tibet stretch (Spiti, Kinnaur, 154 km) the distance is 2.3 km median and 5.9 km at most. The Himachal square's "only in Natural Earth" area (25,875 km2) is not a difference: the project holds OSM polygons of four states only (Uttarakhand, Himachal, Uttar Pradesh, Haryana), none of Punjab, Jammu and Kashmir or Ladakh. In the Ladakh square Natural Earth India covers 97 % (92,853 of 95,649 km2); there is nothing from OSM to compare with, and that is the right state of things.
- **What to use**: for every outline of India, Nepal, China or Pakistan that a player can see, the Natural Earth India point-of-view file (all squares the same, consistent with the legal rule above); OSM only for internal lines inside India that Natural Earth does not have (states, districts) and only inside the Uttarakhand square, where it was checked; nothing from OSM for the Ladakh and Himachal squares' outer lines.

Rivers and lakes against OSM water and the terrain:

- OSM rivers in the square: 11,780 km (plus 2,485 km of canals); the game has 632 river lines (9,258 km x 19); the z of a river line is 1.2 game m above the carved ground at the median vertex and 8 game m below it at the 5th percentile; 132 km of river (x 19) climbs more than 1 game m on its way down (1.4 %).
- Lake levels (game level against the median of SRTM over the lake, and against the known level where I know one):

| lake | area (ha) | game water level (m) | SRTM median over the lake (m) | known level (own knowledge, m) |
|---|---:|---:|---:|---:|
| Saddle Dam | 5900 | 352 | 347 | - |
| (unnamed) | 4682 | 185 | 187 | - |
| Tehri Reservoir | 2747 | 770 | 719 | 830 |
| Nanak sagar | 2241 | 208 | 210 | - |
| Haripura Reservoir | 994 | 237 | 239 | - |
| (unnamed) | 577 | 775 | 789 | - |
| (unnamed) | 213 | 225 | 228 | - |
| (unnamed) | 186 | 251 | 253 | - |
| (unnamed) | 168 | 752 | 746 | - |
| (unnamed) | 162 | 728 | 750 | - |
| (unnamed) | 111 | 345 | 348 | - |
| Bairaj lake | 73 | 330 | 335 | - |

Tehri: SRTM was flown in 2000, the dam closed in 2006, so SRTM shows the old valley (719 m median); the game level 770 m is the 15th percentile of the shore; the full reservoir level is 830 m.

### 3.7 Snow line, highest roads, region squares

Snow in the landscape material: starts at 4,300 m, full at 4,900 m, only on gentle ground (`ue_landscape_material.py`); grass ends at 3,600 - 4,200 m. The permanent snow line in Garhwal / Kumaon is about 4,800 - 5,200 m (lower on shady faces, 5,500 m and more on the Tibetan side); seasonal snow in winter reaches 2,000 - 2,500 m. So the material shows a late-autumn picture; a winter variant needs a lower line (a scalar: `SnowLineAltM`).

Highest points of the game roads by class: NH (trunk) 4,059 m (NH7 near Mana), SH 4,382 m (NH9, 30.345 N 80.661 E), MDR 2,308 m, ODR 4,466 m (NH134A, 31.344 N 79.135 E), VIL 4,692 m, TRK 5,075 m.

| class | above 3000 m: OSM / game km | above 3500 m: OSM / game km | above 4000 m: OSM / game km | above 4500 m: OSM / game km | above 5000 m: OSM / game km |
|---|---:|---:|---:|---:|---:|
| NH (trunk, motorway) | 41 / 33 | 27 / 24 | 16 / 14 | 7 / 4 | 0 / 0 |
| SH (primary) | 55 / 42 | 24 / 17 | 10 / 6 | 0 / 0 | 0 / 0 |
| MDR (secondary) | 17 / 15 | 17 / 15 | 17 / 15 | 17 / 15 | 10 / 10 |
| ODR (tertiary) | 163 / 94 | 111 / 71 | 82 / 53 | 60 / 33 | 40 / 18 |
| VIL (unclassified, residential) | 263 / 171 | 208 / 153 | 152 / 104 | 101 / 68 | 26 / 7 |
| TRK (track, service) | 92 / 38 | 47 / 26 | 47 / 26 | 42 / 22 | 15 / 6 |

| highest road points | altitude (m) | class | lat, lon |
|---|---:|---|---|
| game | 5583 | 2 | 31.069, 79.414 |
| game | 5495 | 3 | 31.075, 79.421 |
| game | 5403 | 2 | 31.047, 79.399 |
| game | 5357 | 2 | 31.041, 79.394 |
| game | 5328 | 2 | 31.039, 79.391 |
| OSM (DEM at the sample) | 5614 | secondary | 31.068, 79.412 |
| OSM (DEM at the sample) | 5608 | tertiary | 31.260, 79.362 |
| OSM (DEM at the sample) | 5513 | tertiary | 31.077, 79.421 |
| OSM (DEM at the sample) | 5498 | track | 31.215, 79.306 |
| OSM (DEM at the sample) | 5434 | unclassified | 31.044, 79.396 |

Region squares of `regions.json` as they are today (landmarks of the auditor's own list; the regions session is moving the squares):

| region | status | square of 309 km | landmarks outside the square | DEM tiles of the download box missing |
|---|---|---|---|---:|
| uttarakhand | active | 28.55 - 31.35 N, 77.70 - 80.90 E | - | 0 |
| himachal | planned | 30.45 - 33.25 N, 75.72 - 78.98 E | - | 0 |
| ladakh | planned | 32.75 - 35.55 N, 75.92 - 79.28 E | Zoji La, Kunzum La, Umling La | 0 |
| nepal_west | planned | 27.20 - 30.00 N, 80.42 - 83.58 E | Jomsom, Muktinath, Pokhara, Lo Manthang, Mahendranagar, Annapurna I | 0 |
| ladakh_zoji | proposed | 32.80 - 35.60 N, 75.27 - 78.63 E | - | 0 |

The landmark sets: Ladakh spans 241 km north-south and 365 km east-west (Zoji La 75.47 E to Umling La 79.40 E), Nepal-west 213 x 371 km (Mahendranagar 80.18 E to Pokhara 83.99 E), Himachal 162 x 228 km (fits), Uttarakhand 223 x 273 km (fits). A 309 km square cannot hold the first two: drop the extremes or use two squares. Also: the heightmap range ends at 8,096 m, below Dhaulagiri (8,167 m, inside the Nepal-west square).

## 4. The regression at work: later runs of 2026-10-23

The same 3-minute run on two later networks (the machine's numbers, nothing retyped): the run adopted at 16:03 (after this audit) and the candidate of the road-connectivity session (`scratch/conn/runs/p_cut`, byte-identical to `g_B2`, the "restore" stage that puts back what the cleaning cut). The first made the cut worse (nine of the 27 town pairs routable, NH 9 in 4 pieces after 1), the second joins all of them. The shortfall of the hill-road km is not touched by either (median 0.76 of the signposted distance on the candidate: D1).

| measure | uk71 (11:10, this audit) | adopted run of 16:03 | connectivity candidate p_cut (16:32) |
|---|---:|---:|---:|
| known town pairs with a route (of 27) | 12 | 9 | 27 |
| NH7 pieces (OSM 4) | 14 | 15 | 1 |
| NH9 pieces (OSM 13) | 1 | 4 | 1 |
| NH34 pieces (OSM 11) | 6 | 6 | 1 |
| NH109 pieces (OSM 5) | 3 | 4 | 1 |
| NH / SH / MDR loose ends touching another piece | 2 | 4 | 0 |
| loose ends with another piece within 400 m | 7 | 16 | 0 |
| NH covered within 200 m (%) | 71.4 | 73.9 | 84.7 |
| SH covered within 200 m (%) | 74.1 | 75.5 | 82.3 |
| MDR covered within 200 m (%) | 74.4 | 76.3 | 83.3 |
| distance of kept roads to the OSM line, median (m) | 36.4 | 36.4 | 31.7 |
| towns within 500 m of a road (%) | 84.6 | 86.2 | 93.5 |
| towns more than 1 km from a road | 9 | 8 | 3 |
| game route / known km, median over the pairs that have a route | 0.90 | 0.98 | 0.76 |
| highest game road (m) | 5075 | 5583 | - |

## 5. What I changed, and what I did not

Changed (local commits of this audit, not pushed; `git log -- Docs/MAP_ACCURACY.md` lists them; only these files):
- `Tools/kumaon/geo.py`: two comments only (the old text said "< 0.3 % scale error"; the true figure is above). No constant changed.
- `Tools/kumaon/build_places.py`: `clean_name()` strips a census code, folds diacritics on Latin names (so Bageshwar becomes a district HQ) and capitalises an all-lower-case start (3,657 of the 22,788 raw names change; Devanagari, Chinese and Arabic names are untouched). **Not run**: the next `build_places.py` run (after the chain) picks it up and also refreshes the stale `z` values.
- New: `Docs/MAP_ACCURACY.md`, `Docs/MAP_ACCURACY_pictures/`, `Data/Regions/uttarakhand/accuracy_places.json` (161 places, 116 with an altitude, 71 with a road tolerance; 8 known altitude misses and 5 towns known to be far from a road are flagged), and everything in `D:\HimalayanTruckSim_UE\scratch\accuracy\`.

Not changed: the plugin (the main session owns `HtsAcceptance.cpp`, `HtsGenerate.cpp`, the mesher), the connectivity code, the extractor, the level, any generated data. The plugin task `-Task=AccuracyPlaces` is in the plugin as one new file, `Plugins/HtsWorldGen/Source/HtsWorldGenEditor/Private/HtsAccuracyCommand.cpp` (register row I103): A01 the C++ and the Python projection agree (0.5 m), A02 the carved ground is within the altitude tolerance at the places, A03 no height moved by 100 m, A04 every town has a road within its tolerance. It was built in the private copy `HtsDevAcc` (git HEAD plus the file, 3 compile workers, 10 minutes) and passes on the whole-map run uk71: A01 0.13 m, A02 0, A03 0, A04 0; with the wrong region centre all four fail (A01 281.5 km, A02 104 places, A03 112, A04 63), so the test can fail. The main project has not been rebuilt by me.

## 6. Files and how to run

| what | where |
|---|---|
| regression (3 minutes on a quiet machine, up to 20 while a refresh runs) | `python -X utf8 -I D:\HimalayanTruckSim_UE\scratch\accuracy\run_accuracy.py [--net <net_prepared.json>] [--write-baseline | --promote] [--skip projection,dem,places,roads,names,water,borders_ne]` (exit code 1 when a gate is WORSE than `baseline.json`, rewritten 2026-10-23 13:05 with 77 gates; `--promote` accepts the last run as the new baseline without running again` -> `out/accuracy_report.md` (one page), `out/accuracy_summary.json`, `baseline.json` |
| the audits | `proj_audit.py`, `dem_audit.py`, `places_audit.py`, `roads_audit.py`, `sign_distances.py`, `names_audit.py`, `water_borders_audit.py` (each prints its table and writes `out/<name>.json`) |
| shared maths | `acc_common.py` (geodesic, UTM, LCC, Tissot, the game projection), `selftest_maths.py` (10 checks against published values), `net_index.py` (nearest road) |
| reference places (own knowledge) | `ref_places.py` (edit the list, not the code) |
| accuracy places for the plugin | `make_accuracy_places.py` -> `Data/Regions/uttarakhand/accuracy_places.json` |
| pictures, this document | `make_pictures.py`, `make_doc.py` + `MAP_ACCURACY.template.md`: THIS DOCUMENT IS GENERATED, edit the template in `scratch/accuracy/`, not the .md, or the next `make_doc.py` run loses the change (template, baseline and `out/` are not in git; the audits are numpy only) |
| plugin task | `plugin/HtsAccuracyCommand.cpp` (installed in the plugin), `plugin/acc_copy.py` + `acc_build.py` + `acc_run.sh` (private copy, build, run); run it: `UnrealEditor-Cmd.exe <project> -run=HtsWorldGen -Task=AccuracyPlaces -Places=Data/Regions/uttarakhand/accuracy_places.json -Ground=<run>/carved.r16 -Network=<run>/net_prepared.json -Regions=Data/Regions/regions.json -Region=uttarakhand -Multiprocess -nullrhi`; its Python twin `check_accuracy_places.py` runs the same four tests on the same JSON (same numbers: projection worst 0.13 m, 0 / 0 / 0) |

Limits of this audit: my own reference coordinates and altitudes are good to 1 to 3 km / 50 to 150 m, so they find gross errors, not small ones; SRTM and OSM are each checked against the other and against my memory, but not against a survey; the road distances I call "known" are signpost values from memory; the legal paragraph is not legal advice.
