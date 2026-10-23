"""Patch: the option of the join pass in the files of the roads session (HtsRoadMesher.h, HtsGenerate.cpp). Usage: python -I patch_join_main.py <plugin root>
FHtsMesherOptions::bJoinPieces (default OFF, the main session's rule of 2026-10-23: the pass is an optional fallback after the restore stage); -JoinPieces on the command line of a generator run switches it on;
the bench scenarios about the join switch it on themselves (patch_join_test.py), every other scenario runs as before."""
import io, sys

R = sys.argv[1].rstrip('/\\') + '/Source/'


def edit(path, anchor_line_part, add_after):
    t = io.open(path, 'r', encoding='utf-8', newline='').read()
    nl = '\r\n' if '\r\n' in t else '\n'
    lines = t.split(nl)
    hits = [i for i, l in enumerate(lines) if anchor_line_part in l]
    assert len(hits) == 1, '%s: %r found %d times' % (path, anchor_line_part, len(hits))
    indent = lines[hits[0]][:len(lines[hits[0]]) - len(lines[hits[0]].lstrip('\t'))]
    lines.insert(hits[0] + 1, indent + add_after)
    io.open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    print('patched', path)


edit(R + 'HtsWorldGenCore/Public/HtsRoadMesher.h', 'FHtsLinkOptions Link;                    // free ends that can reach a road with a sane grade join it',
     'bool bJoinPieces = false;               // the join pass (off by default; -JoinPieces): every free end, and the end of a numbered road that meets only lanes, joins a road of ANOTHER piece of the network (a highway cut into pieces, a village that hangs on one lane)')
edit(R + 'HtsWorldGenEditor/Private/HtsGenerate.cpp', 'O.Mesher.Link.bEnabled = !FParse::Param(*Params, TEXT("NoLink"));',
     'O.Mesher.bJoinPieces = FParse::Param(*Params, TEXT("JoinPieces"));')
