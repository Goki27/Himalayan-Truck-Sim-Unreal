"""Patch: two ends of one highway that face each other across a short gap (SameRefGapM) join end to end, even over a steep step (the Atal tunnel gap of Himachal's NH3: 12 m apart, 5.7 m of height, 47 %).
Before, the grade term of the score preferred a foot point 32 m down the other piece (less steep) and the link then lay along that piece; now the grade does not count in the score for such a gap (the nearest
end wins), the limit is 60 %, and RelaxGrades, which runs after the early join, spreads the step over the road of the end. That needs a road long enough to take the step at the relax grade (5 m of road per metre
of step; a short stub joined over a step stays a step: N11 found a 5 m one in Himachal). Usage: python -I patch_join_gap.py <plugin root> (after patch_join_ops.py)"""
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
    assert seg.count(old) == 1, (old[:60], seg.count(old))
    seg = seg.replace(old, new)


sub('\t\t\tconst bool bRefEnd = !E.Ref.IsEmpty();' + nl,
    '\t\t\tconst bool bRefEnd = !E.Ref.IsEmpty();' + nl + '\t\t\tconst double LenE = Len2D(Out.Roads[E.Road].Pts);' + nl)
sub('const double GradeT = bSameRef ? FMath::Max(MaxGrade, Opt.RefMaxGrade) : MaxGrade;',
    'const bool bGap = Opt.bForeignOnly && bSameRef && D <= Opt.SameRefGapM && !E.bDeck && !E.bTerminal && LenE >= 5.0 * FMath::Abs(Zf - E.P.Z);          // the two ends of one highway across a short gap: join end to end, the step may be steep (the relax step spreads it over the road of the end)' + nl
    + '\t\t\t\t\tconst double GradeT = bGap ? 0.6 : bSameRef ? FMath::Max(MaxGrade, Opt.RefMaxGrade) : MaxGrade;')
sub('const double Score = D + 0.12 * Ang + 150.0 * Grade;', 'const double Score = D + 0.12 * Ang + 150.0 * (bGap ? 0.0 : Grade);')
io.open(C, 'w', encoding='utf-8', newline='').write(t[:a] + seg + t[b:])
print('gap join patched in', C)
