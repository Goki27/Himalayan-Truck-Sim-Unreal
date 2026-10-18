# Technical decisions (log)

Producer brief, standing: **the most realistic and best-optimised truck game; some of the toughest hill roads, which
players love driving.** Every decision below is judged against that, against how ETS2 / SnowRunner / big open-world
studios do it, and against licences. Newest first. Format: decision - options - why - how others do it.

## 2026-10-18

**D11 Repository visibility and what goes in git**
- Options: push everything to the public repo / make it private and push our work / keep third-party packs out.
- Decision (recommended to the producer, waiting for the answer): repo private; git holds code, tools, docs, config, our
  own content (/Game/HimalayanTruckSim) and the Kumaon map's actor files; third-party packs (Fab, Megascans, AsphaltMat,
  Iceland, trees, RoadBuilder sample content) stay out of git and are listed in ASSET_INVENTORY.md (zip / re-download).
- Why: Fab / Megascans licences forbid public redistribution; a public repo lets anyone copy the game; 20 GB of packs
  would also blow the GitHub LFS quota. Same policy as the Unity repo.
- Others: studios keep the game in private Perforce / Git LFS; store-bought packs are installed per machine.

**D10 Heavy world builds run as a separate background process**
- Options: run inside the open editor (blocks it, wrong-map risk) / commandlet process (`Tools/kumaon/ue_batch.py`).
- Decision: commandlet with its own log and progress lines; the editor stays free; every map script opens and checks
  the Kumaon map first (`ue_load_all.py`) and refuses to touch any other map; Kumaon is the editor startup map.
- Why: a 1 h whole-map build froze the producer's editor and, after restarts, ran in the template map.
- Others: build machines run world builders (HLOD, navigation, PCG) as commandlets overnight.

**D9 Build the map region by region**
- Decision: prove every system on the Haldwani - Nainital - Kainchi - Almora corridor (the trailer route) first,
  end to end with screenshots and numbers, then the next region; never jump from a test patch to the whole map.
- Others: ETS2 map DLCs are built and tested region by region; studios make a vertical slice first.

**D8 Road data is cleaned before RoadBuilder sees it**
- Stretches where two roads lie on top of each other (compressed dual carriageways, double OSM refs: NH109K / NH66 over
  1.4 km) belong to the higher road; the lower one becomes a branch there. Tiny self-loops are cut. Result: 35 crossing
  pairs with up to 28 crossings each -> 12 pairs, one crossing each (real junctions).

**D7 RoadBuilder patched for map scale** (Plugins/RoadBuilder, THIRD_PARTY.md lists every change)
- Junction solve: only changed junctions are recomputed (was every junction on every pass), slots collected in one pass
  (was roads x junctions), pass cap + log. Corner search capped at 200 m (was up to half the road length).

**D6 Traffic: port our Unity traffic brain to C++** (Docs/Research/TRAFFIC_SYSTEMS.md)
- No plugin handles single-lane ghat give-way, reversing columns or sight-limited overtaking; our brain does and has
  31 tests. Junction layer adapted from an MIT plugin; kinematic cars, physics only after contact.

**D5 Streaming: World Partition, roads chunked per cell, HLOD far away**
- The map is authored as one world and streamed in cells around the truck (ETS2 sectors, GTA / Forza do the same).
  Far terrain and forests are HLOD proxies; props are instanced; long roads must be split into per-cell chunks (a 20 km
  road actor would otherwise load whenever any part of it is near). Gate: 60 fps at 1080p High on this laptop.

**D4 Rivers, lakes and bridges from data, carved by the pipeline**
- OSM rivers / lakes -> Water-plugin bodies with the landscape brush off (the 16 km landscape is carved by carve.py, not by
  the editor brush); a bridge wherever a road crosses a river more than 1 m above it.

**D3 Roads: RoadBuilder (MIT) and the road defines the terrain**
- Real road geometry (arcs, spirals, lanes, markings, junctions) from the plugin; the final geometry is exported and the
  landscape is cut and filled to it. Others: ETS2 places road pieces first and the terrain follows.

**D2 Scale: 1 : 19 horizontal, 1 : 10 vertical, real road widths**
- ETS2's horizontal scale; vertical kept steeper so ghats keep 6-12 % grades and tight hairpins (the "toughest hills"
  pillar); real widths so trucks and buses fit like the real roads. Real km are shown and paid.

**D1 Engine: Unreal 5.8** (proof sprint in PROOF_SPRINT.md)
