"""Sheets of the IN-ENGINE frames (ue_bridge_frames.py, private copy): UE frame | the same CC photo as the Blender sheet.
  blender -b --factory-startup --python make_ue_sheets.py"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
sys.argv = [a for a in sys.argv if a != '--']
import make_bridge_sheets as S
UE = r'D:\HimalayanTruckSim_UE\claude_temp\bridges\ue\frames'
OUT = r'D:\HimalayanTruckSim_UE\claude_temp\bridges\sheets_ue'
os.makedirs(OUT, exist_ok=True)
for name, ex, photo, loc, tgt, lens in S.SHEETS:
    f = os.path.join(UE, 'ue_%s.png' % name); ph = os.path.join(S.REFS, photo)
    if os.path.exists(f) and os.path.exists(ph):
        S.compose(f, ph, os.path.join(OUT, 'sheet_ue_%s.png' % name)); print('SHEET', name)
    else:
        print('SHEET missing', name)
