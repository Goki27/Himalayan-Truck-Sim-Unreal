"""Patch: an end that got a join link is not offered again, and a pair of roads gets one link (HtsNetworkOps.cpp, LinkFreeEnds, join mode).
Himachal 2026-10-23: the end of a numbered road that meets only lanes ("terminal": the highway does not go on) gets its link as a NEW road; the junction records of the link are made by the caller after the passes, so
the end still looked terminal in the next pass, found the same target (two ends of one highway within SameRefGapM may join even inside one piece) and got the same link again, and the other end of the gap linked
back: 120 groups of identical roads (193 extra copies) in Himachal, 164 (262) in Nepal-west, 150 (259) in Uttarakhand, with their overlap (M04) and connector (T15) findings.
Usage: python -I patch_join_once.py <plugin root> (after patch_join_ops.py; running it twice does nothing the second time)"""
import io, sys

ROOT = sys.argv[1].rstrip('/\\') + '/Source/HtsWorldGenCore/'
C = ROOT + 'Private/HtsNetworkOps.cpp'
t = io.open(C, 'r', encoding='utf-8', newline='').read()
nl = '\r\n' if '\r\n' in t else '\n'
a = t.index('void HtsNetworkOps::LinkFreeEnds(')
b = t.index('void HtsNetworkOps::LinkSameRefEnds(')
seg = t[a:b]


def sub(old, new):
    global seg
    old = old.replace('\n', nl)
    new = new.replace('\n', nl)
    if seg.count(new) == 1:      # applied before
        return
    assert seg.count(old) == 1, (old[:70], seg.count(old))
    seg = seg.replace(old, new)


jp = '\tTArray<TPair<int32, int32>> JoinedPairs;                                // the join pass: the roads that links of earlier passes joined (uids)\n'
sub(jp, jp + '\tTSet<int64> DoneEnds;                                                  // the join pass: the ends that got a link, by (uid, side) (a highway end that does not go on looks free until the caller makes the junction records: it would get the same link every pass)\n')
sub('\t\t\t\tbool bTerminal = false;\n\t\t\t\tif (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) { if (!Opt.bTerminalRefEnds',
    '\t\t\t\tif (DoneEnds.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;\n\t\t\t\tbool bTerminal = false;\n\t\t\t\tif (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) { if (!Opt.bTerminalRefEnds')
sub('\t\t\tif (Opt.bForeignOnly) { JoinedPairs.Add(',
    '\t\t\tif (Opt.bForeignOnly) { DoneEnds.Add(static_cast<int64>(Out.Roads[E.Road].Uid) * 2 + E.Side); JoinedPairs.Add(')
pair = '\t\t\tif (Opt.bForeignOnly && Root(E.Road) == Root(C.Target) && !(C.bSameRef && C.D <= Opt.SameRefGapM)) continue;          // an earlier link of this pass joined the two pieces already\n'
sub(pair, pair + '\t\t\tif (Opt.bForeignOnly && (JoinedPairs.Contains(TPair<int32, int32>(Out.Roads[E.Road].Uid, Out.Roads[C.Target].Uid)) || JoinedPairs.Contains(TPair<int32, int32>(Out.Roads[C.Target].Uid, Out.Roads[E.Road].Uid)))) continue;          // one link per pair of roads (the other end of a gap would link back)\n')
io.open(C, 'w', encoding='utf-8', newline='').write(t[:a] + seg + t[b:])
print('once-only ends patched in', C)
