"""Patch: a join link that follows neither the lie of the land nor the height the two roads it joins keep over it is refused (HtsNetworkOps.cpp, LinkFreeEnds, join mode only).
Himachal 2026-10-23: after the NH3 gap was closed a 223 m link of the NH3 further north ran as a straight ramp 100 m under a ridge (the ground follow gives up when the link would be too steep for its class and
the straight ramp stays) and the carve moved 120 m of ground (G04). Usage: python -I patch_join_hill.py <plugin root> (after patch_join_ops.py)"""
import io, sys

ROOT = sys.argv[1].rstrip('/\\') + '/Source/HtsWorldGenCore/'
C = ROOT + 'Private/HtsNetworkOps.cpp'
t = io.open(C, 'r', encoding='utf-8', newline='').read()
nl = '\r\n' if '\r\n' in t else '\n'
a = t.index('void HtsNetworkOps::LinkFreeEnds(')
b = t.index('void HtsNetworkOps::LinkSameRefEnds(')
seg = t[a:b]
old = ('\t\t\t\tif (MaxG <= 1.25 * FMath::Max(C.GradeLimit, Opt.MaxGrade[FMath::Clamp(E.Cls, 0, 5)])) Curve = MoveTemp(Follow);          // too steep for its class: the straight ramp stays' + nl)
assert seg.count(old) == 1, seg.count(old)
new = old + nl.join([
    '\t\t\t\tif (Opt.bForeignOnly)',
    '\t\t\t\t{',
    '\t\t\t\t\t// a join link that follows neither the land nor the height its two roads keep over it would cut through a ridge or bridge a valley (shortcut: 45 m of deviation (the carve test G04 allows 60 m), the same for every class; tighten when a link that cuts a hill shows up below it)',
    '\t\t\t\t\tconst double MaxLinkDevM = 45.0;',
    '\t\t\t\t\tdouble Dev = 0.0;',
    '\t\t\t\t\tfor (int32 k = 0; k <= N; ++k) Dev = FMath::Max(Dev, FMath::Abs(Curve[k].Z - Gs[k] - (Off0 + (Off1 - Off0) * (static_cast<double>(k) / N))));',
    '\t\t\t\t\tif (Dev > MaxLinkDevM)',
    '\t\t\t\t\t{',
    '\t\t\t\t\t\t++Stats.TooSteep;',
    '\t\t\t\t\t\tFHtsEndNote Nt;',
    '\t\t\t\t\t\tNt.Uid = Out.Roads[E.Road].Uid; Nt.Side = E.Side; Nt.Pos = E.P; Nt.Cls = E.Cls;',
    '\t\t\t\t\t\tNt.Reason = FString::Printf(TEXT("the link to road %d (%.0f m) would run %.0f m off the lie of the land (through a ridge or over a valley)"), Out.Roads[C.Target].Uid, Lc, Dev);',
    '\t\t\t\t\t\tAddNote(Nt);',
    '\t\t\t\t\t\tcontinue;',
    '\t\t\t\t\t}',
    '\t\t\t\t}',
]) + nl
seg = seg.replace(old, new)
io.open(C, 'w', encoding='utf-8', newline='').write(t[:a] + seg + t[b:])
print('hill check patched in', C)
