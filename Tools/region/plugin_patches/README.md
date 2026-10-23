# Plugin patches of the regions work (2026-10-23)

The join pass (a numbered road that the data chain cut into pieces is joined again; free ends join a road of another piece), as seven scripts for `Plugins/HtsWorldGen`. They are **not installed in the main tree**: the roads session decides (see Docs/REGIONS.md, "Cost of the join pass").

```
python -I patch_join_ops.py   <plugin root>   # LinkFreeEnds in join mode (HtsNetworkOps.h / .cpp)
python -I patch_join_main.py  <plugin root>   # FHtsMesherOptions::bJoinPieces (default OFF), -JoinPieces in HtsGenerate.cpp (the join scenarios switch it on themselves)
python -I patch_join_call.py  <plugin root>   # the two calls in PrepareNetwork (early after the link steps, late after the pruning)
python -I patch_join_gap.py   <plugin root>   # two ends of one highway within 60 m join end to end even over a steep step
python -I patch_join_hill.py  <plugin root>   # a link that would run more than 45 m off the lie of the land is refused
python -I patch_join_once.py  <plugin root>   # an end gets one link, a pair of roads gets one link (before: 193 copies of links in Himachal)
python -I patch_join_test.py  <plugin root>   # bench scenarios: join_broken_highway, join_terminal_link_once, join_other_ref_left_alone, join_lanes_of_two_villages
```
`<plugin root>` = `Plugins/HtsWorldGen`. Each script keeps the EOL of its file and stops when an anchor is missing or found twice; the order matters. `patchlib.py` is their helper.

Written against the plugin sources of 2026-10-23 11:30. Checked on the main tree of 2026-10-23 about 17:00 (private build copy `D:\HimalayanTruckSim_UE\HtsDevReg`, which `scratch/reg/dev/reg_sync_main.sh` mirrors from the main tree and then patches):
all seven scripts apply without a conflict, 78 files compile, the bench runs 228 scenarios, 42,587 checks, 0 failed. `join_terminal_link_once` fails without `patch_join_once.py`. The whole-map runs of Docs/REGIONS.md were made on
the frozen copy of 15:00 plus the scripts (216 scenarios, failing only on N29 and the pad-fork scenarios of the roads session, none from the join).
