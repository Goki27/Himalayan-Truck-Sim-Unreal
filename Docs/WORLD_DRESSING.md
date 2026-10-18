# World dressing - the land between the towns (producer, 2026-10-18)

Rule: a corridor such as Almora -> Haldwani reads like the real one. Jungle where there is jungle, terraced fields where
there are fields, houses and a bazaar where there is a village or market, a bridge wherever the road crosses a river.
Everything is data-driven from OpenStreetMap + the DEM so it covers all six districts, then artists polish by hand on
their own edit layer / data layers (ARTIST_GUIDE.md).

| Thing | Data source | Status | How it is placed |
|---|---|---|---|
| Rivers | OSM `waterway=river` (751 ways, in roads.json) | spline JSON done (`build_rivers.py`, 255 splines / 211 km); UE Water rivers next | `SpawnRiversFromJson` + bed carved in `carve.py` |
| Bridges | road x river crossings (RoadBuilder geometry x river splines); OSM `bridge=yes` (2,943 ways) confirms | next | `build_bridges.py` -> carve leaves the valley under the span, deck + piers instanced |
| Lakes | OSM `natural=water` (1,796 polygons: Naini, Bhimtal, Sattal, Naukuchiatal...) | next | Water-plugin lakes |
| Jungle | OSM `landuse=forest` / `natural=wood` polygons **(not fetched yet - next Overpass run)**; today: altitude + slope biome | biome v1 done | PCG forest, biome texture R/G/B |
| Terraced fields | OSM `landuse=farmland` (not fetched yet) + slope; Kumaon terraces are the signature look | planned | PCG terrace steps + crop/grass; terraces carved as small steps into the landscape |
| Villages / hamlets | OSM `place=village` (2,991), `place=hamlet` (10,122), `population` on 616 | data in hand | PCG scatter of the producer's village pack along the road through the place, size by population |
| Towns / markets | OSM `place=town` (64), `place=city` (8), `amenity=marketplace`, `shop=*` (not fetched yet) | data in hand | bazaar strip: shop fronts, hoardings (fictional brands), parked vehicles, people |
| Bus stops / stands | OSM `highway=bus_stop`, `amenity=bus_station` (not fetched yet) | planned | furniture + spawn points (GAME_DESIGN.md) |
| Peaks / passes | OSM `natural=peak` (459) | data in hand | map labels, view points |

Order of work: roads (now) -> rivers + bridges -> lakes -> jungle from real forest polygons -> villages + markets with the
producer's packs -> terraces -> bus stops. Each step is one Python tool in Tools/kumaon plus one editor command, rerunnable.

Next Overpass fetch (needs the producer's OK, it is a download): `landuse`, `natural=wood|scrub|grassland`,
`amenity=marketplace|bus_station`, `highway=bus_stop`, `shop`, `building` counts per place. Same bbox, one query.
