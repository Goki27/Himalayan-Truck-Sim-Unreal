"""perf_at.py <label> <camx> <camy> <camHeightAboveGround> <tx> <ty> <tHeight> : moves the editor viewport (ground aware, like Tools/shot.py), lets it settle, runs ProfileGPU and prints
frame time / draws / primitives of the root plus the five most expensive passes of the GPU profile in the editor log."""
import os, re, subprocess, sys, time
sys.path.insert(0, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools')
import math, uemcp
import shot, uecapture

LOG = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Saved/Logs/HimalayanTruckSim.log'
label = sys.argv[1]
cx, cy, ch, tx, ty, th = (float(v) for v in sys.argv[2:8])
gc, gt = shot.ground_heights([(cx, cy), (tx, ty)])
cz, tz = gc + ch, gt + th
dx, dy, dz = tx - cx, ty - cy, tz - cz
yaw = math.degrees(math.atan2(dy, dx)); pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
sid = uemcp.session()
pose = {"location": {"x": cx * 100, "y": cy * 100, "z": cz * 100}, "rotation": {"pitch": pitch, "yaw": yaw, "roll": 0.0}, "scale": {"x": 1, "y": 1, "z": 1}}
uemcp.tool(sid, "call_tool", {"toolset_name": "EditorToolset.EditorAppToolset", "tool_name": "SetCameraTransform", "arguments": {"transform": pose}}, timeout=60)
time.sleep(8)                                              # streaming, shaders, grass generation
n0 = sum(1 for _ in open(LOG, errors='replace'))
code = ("import unreal\nw = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()\n"
        "unreal.SystemLibrary.execute_console_command(w, 'ProfileGPU')\n"
        "unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_invalidate_viewports()\nprint('requested')\n")
f = 'D:/HimalayanTruckSim_UE/scratch/_perf_req.py'; open(f, 'w').write(code)
subprocess.run([sys.executable, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_run.py', f], capture_output=True, text=True, timeout=120)
for i in range(4):
    time.sleep(1.5)
    uemcp.tool(sid, "call_tool", {"toolset_name": "EditorToolset.EditorAppToolset", "tool_name": "SetCameraTransform", "arguments": {"transform": pose}}, timeout=60)
lines = open(LOG, errors='replace').read().splitlines()[n0:]
txt = [l for l in lines if 'GPU Profile for Frame' in l]
if not txt:
    print(label, 'no profile in the log'); sys.exit(1)
i = [k for k, l in enumerate(lines) if 'GPU Profile for Frame' in l][-1]
blk = lines[i:i + 1200]
ft = [re.search(r'Frame Time\s*:\s*([\d.]+)ms', l) for l in blk[:6]]
ft = [m.group(1) for m in ft if m]
root = [l for l in blk if '<root>' in l]
draws = prim = 0
if root:
    m = re.search(r'┃\s*(\d+) │\s*(\d+) │\s*(\d+) │\s*(\d+) │\s*([\d.]+)% ┊[^│]*│\s*([\d.]+) ms ┃\s*(\d+) │\s*(\d+) │\s*(\d+) │\s*(\d+) │\s*([\d.]+)% ┊[^│]*│\s*([\d.]+) ms', root[0])
    if m: draws, prim, ms_incl = int(m.group(7)), int(m.group(9)), m.group(12)
rows = []
for l in blk:
    m = re.search(r'([\d.]+) ms ┃\s*\d+ │.*?│\s*([\d.]+) ms ┃\s*(.*)$', l)
    if m: rows.append((float(m.group(1)), m.group(3).strip()[:60]))
rows.sort(reverse=True)
print('%-28s frame %s ms, draws %d, primitives %d, top: %s' % (label, ft[0] if ft else '?', draws, prim, '; '.join('%s %.2f' % (n, t) for t, n in rows[:6])))
