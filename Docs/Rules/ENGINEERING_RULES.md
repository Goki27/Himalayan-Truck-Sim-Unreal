# Engineering rules

Rule numbers 1 to 12 are cited in code and docs: keep them.

## Tests (producer, 24 Oct)
1. **Unit tests always** for every function, class or rule written or changed.
2. **Integration tests** whenever something is built: the pieces together, in the real environment (editor, real files, a drive).
3. **TDD.** Failing test first, watch it fail, then the code. A bug fix starts with a test that reproduces it.
4. **Break your own work:** empty / huge / odd input, wrong order, cancel midway, missing or locked file, two things at once. Fix the cause, keep the break as a regression test.
5. **"Done" names its tests** and results, and what broke. Say which level was reached: compiled / unit tests / in game / not tested.

## Shared machine
6. **One editor, one lock.** `bash Tools/editor/editor_lock.sh acquire <who>` before Play, drives, automation or a restart; `release <who>` right after, also on failure. One job, 30 minutes at most. Killing a waiting script can leave its child holding the lock: check `status`.
7. **The shared tree always compiles and links.** Work out risky edits in a private copy; copy in when green. Never save a header while a main build runs. Before a rebuild look at others' unfinished work (`git diff HEAD --stat`).
8. **Data placed relative to roads goes stale when roads change:** rerun the audits before installing it.
9. **Search a new class / file name before writing it.**
10. **Private-copy work is not done** until it is in the main tree and committed.

## The bar (producer, 26 Oct)
11. **Realistic, award level:** real sizes, masses, rules and distances; looks right next to ETS2 / SnowRunner / The Bus; inside a measured frame budget; no placeholder or visible cheat in the shipped path; fix the root, sweep the siblings.
12. **Detail where it is seen:** hero kits modelled with real thickness, bevels and bolts, Nanite for static pieces, LODs for the far ones; triangle counts and frame cost written down.

## Dangerous: each of these has destroyed work once
13. **Never run Unreal automation tests on the real project** (they deleted 2,703 road cell files). Copy the project to a throwaway folder first.
14. **Commit through a private index**, only your own files: `python claude_temp/toll/commit.py "<message>" <files>`. Never plain `git commit`, `git add -A`, reset, checkout or stash in this tree: other chats have uncommitted work in it.
15. A script that changes the project is never run on the real target "just to see the guard work".
16. Do not cook or package the old Kumaon map (damaged cell saves, 31 Oct; the ban was not lifted in the notes).
17. After editor work put the viewport back (the camera spot, region loaded). One heavy job (build, render, headless editor) at a time.

## Code traps
- C++ with plain cores that test without the editor. Python only for editor automation, Blender and throwaway scripts.
- Unity build: no generic names in anonymous namespaces; the full editor target is the compile that counts.
- Per-frame code never calls a getter that waits for the traffic thread.
- Files keep their own CRLF / LF. MSYS `sed -i` strips CR; Bash heredocs eat backslashes. Check `git diff --stat` after patching.
- A frame that looks lit proves nothing: A/B with that light off and traffic cleared, fixed exposure.
