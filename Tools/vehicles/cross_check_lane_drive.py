"""Cross-checks the places where the lane drive-through (Tests/VehicleCore/run_lane_drive.bat) could not drive a lane with the defects of the road audit
(quality.json of a whole-map run): which failure places sit at a known tight bend (N12), under a low deck / blocked lane (N23, I98), on a steep stretch, and which are
unknown to the audit. Also the other way round: how many tight bends of N12 the truck really failed at.

  python -I cross_check_lane_drive.py <lanes.csv> <quality.json> [--reach 15] [--out report.md]
"""
import csv
import json
import math
import sys
from collections import Counter, defaultdict

KINDS = ["tight_bend", "lane_blocked", "low_deck", "steep", "graph_overlap", "overlap", "lip", "spike", "crack", "gap", "tjoin", "pocket", "graph_sight", "free_end"]


def main():
    args = sys.argv[1:]
    reach = 15.0
    out = None
    pos = []
    i = 0
    while i < len(args):
        if args[i] == "--reach":
            reach = float(args[i + 1]); i += 2
        elif args[i] == "--out":
            out = args[i + 1]; i += 2
        else:
            pos.append(args[i]); i += 1
    if len(pos) != 2:
        print(__doc__)
        return 2
    rows = []
    with open(pos[0], newline="") as f:
        for r in csv.DictReader(f):
            if r["fail_kind"] != "-":
                rows.append(r)
    defects = json.load(open(pos[1]))["defects"]
    cell = 25.0
    grid = defaultdict(list)
    for d in defects:
        if d["kind"] in KINDS:
            grid[(int(d["x"] // cell), int(d["y"] // cell))].append(d)

    def near(x, y):
        found = {}
        cx, cy = int(x // cell), int(y // cell)
        n = int(math.ceil(reach / cell))
        for dx in range(-n, n + 1):
            for dy in range(-n, n + 1):
                for d in grid.get((cx + dx, cy + dy), ()):
                    dist = math.hypot(d["x"] - x, d["y"] - y)
                    if dist <= reach and (d["kind"] not in found or dist < found[d["kind"]]):
                        found[d["kind"]] = dist
        return found

    cnt = Counter()
    unknown = []
    hit_bends = set()
    for r in rows:
        x, y = float(r["fail_x"]), float(r["fail_y"])
        f = near(x, y)
        for k in f:
            cnt[k] += 1
        main_kind = next((k for k in ("tight_bend", "lane_blocked", "low_deck", "steep") if k in f), None)
        cnt["any of N12 / N23 / steep"] += 1 if main_kind else 0
        if not main_kind:
            unknown.append((r["key"], int(r["cls"]), int(r["dir"]), x, y, float(r["max_grade_pct"]), sorted(f)))
    # the other way round: tight bends with a failure within reach
    fail_pts = [(float(r["fail_x"]), float(r["fail_y"])) for r in rows]
    fgrid = defaultdict(list)
    for x, y in fail_pts:
        fgrid[(int(x // cell), int(y // cell))].append((x, y))
    bends = [d for d in defects if d["kind"] == "tight_bend"]
    n = int(math.ceil(reach / cell))
    for b in bends:
        cx, cy = int(b["x"] // cell), int(b["y"] // cell)
        if any(math.hypot(px - b["x"], py - b["y"]) <= reach for dx in range(-n, n + 1) for dy in range(-n, n + 1) for px, py in fgrid.get((cx + dx, cy + dy), ())):
            hit_bends.add(id(b))
    lines = []
    lines.append(f"Lane drive failures with a place: {len(rows)} lanes (within {reach:.0f} m of an audit defect):")
    for k in KINDS:
        if cnt[k]:
            lines.append(f"  {k:14s} {cnt[k]:6d}  ({100.0 * cnt[k] / max(len(rows), 1):.0f} %)")
    lines.append(f"  at a tight bend, a low deck / blocked lane, or a steep stretch: {cnt['any of N12 / N23 / steep']} ({100.0 * cnt['any of N12 / N23 / steep'] / max(len(rows), 1):.0f} %)")
    lines.append(f"  unknown to the audit: {len(unknown)}")
    lines.append(f"Tight bends (N12) with a drive failure within reach: {len(hit_bends)} of {len(bends)}")
    lines.append("")
    lines.append("Failure places unknown to the audit (first 40):")
    for u in unknown[:40]:
        lines.append(f"  {u[0]:28s} cls{u[1]} dir{u[2]:+d} at ({u[3]:9.1f}, {u[4]:9.1f}) grade {u[5]:4.1f} %  near: {', '.join(u[6]) or '-'}")
    text = "\n".join(lines)
    print(text)
    if out:
        with open(out, "w", encoding="utf-8") as f:
            f.write(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
