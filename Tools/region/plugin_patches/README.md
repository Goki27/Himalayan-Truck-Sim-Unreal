# Plugin patches of the regions work (2026-10-23)

`patch_join_*.py` add the join pass (a numbered road that the data chain cut into pieces is joined again, free ends join a road of another piece) to the plugin: `python -I patch_join_ops.py <plugin root>`, then `patch_join_main.py`, `patch_join_call.py`, `patch_join_test.py`
(`<plugin root>` = `Plugins/HtsWorldGen`; each script keeps the EOL of its file and stops when an anchor is missing or found twice). Written against the plugin sources of 2026-10-23 11:30; tested in the private build copy HtsDevReg (bench 210 scenarios, 0 failed).
Details and numbers: Docs/REGIONS.md, section "Join pass". They are not installed in the main tree until the roads session says so.
