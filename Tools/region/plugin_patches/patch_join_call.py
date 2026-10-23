"""Patch: PrepareNetwork calls the join pass twice (HtsRoadMesher.cpp): early, after the link steps (the stacking, crossing and water steps follow), and late, after the pruning of the roads that lead nowhere (what that
removes leaves new free ends; nothing follows that could make a deck of a link, so it refuses crossings and water). Usage: python -I patch_join_call.py <plugin root>"""
import io, sys

P = sys.argv[1].rstrip('/\\') + '/Source/HtsWorldGenCore/Private/HtsRoadMesher.cpp'
t = io.open(P, 'r', encoding='utf-8', newline='').read()
nl = '\r\n' if '\r\n' in t else '\n'


def block(late):
    L = [
        'if (Options.Link.bEnabled && Options.bJoinPieces)',
        '{',
    ]
    if late:
        L += [
            '\t// the same once more after the roads that lead nowhere were removed (what that pruning cuts away leaves new free ends, the Manali - Atal Tunnel highway among them): a numbered road looks farther, and nothing',
            '\t// follows that could make a deck of a link, so no link crosses a road or water',
        ]
    else:
        L += [
            '\t// the pieces the data and the clean-up left apart (2026-10-23, the regions: Himachal\'s NH5 and NH3 came out in 6 and 9 pieces, a gap of 30-250 m where the finalize step dropped what lay between, a village that hangs',
            '\t// on one lane): every free end, and the end of a numbered road that meets only lanes, joins the nearest road of ANOTHER piece of the network within reach (its own ref first, steeper and farther). Every link merges',
            '\t// two pieces; the stacking, crossing and water steps follow and handle what a link meets; the step runs only with -JoinPieces (off by default)',
        ]
    L += [
        '\tFHtsLinkOptions J = Options.Link;',
        '\tJ.bForeignOnly = true; J.bTerminalRefEnds = true; J.bDeckEnds = true; J.bOnlyDecks = false; J.SkipDestinations = nullptr; J.Passes = 4; J.SameRefGapM = 60.0; J.CloseScale = 0.5;',
        '\tJ.bRefuseAnyCrossing = %s; J.Water = %s;' % (('true', 'Options.Water') if late else ('false', 'nullptr')),
        '\tconst double JoinReachM[6] = { %s };' % ('300.0, 300.0, 240.0, 150.0, 120.0, 120.0' if late else '250.0, 250.0, 200.0, 150.0, 120.0, 120.0'),
        '\tfor (int32 c = 0; c < 6; ++c) { J.ReachM[c] = FMath::Max(J.ReachM[c], JoinReachM[c]); J.MaxGrade[c] = FMath::Max(J.MaxGrade[c], Options.LateGrade[c]); }       // a join is a last-resort link: the grade limits of the late links (the Khardung La road needed 17 % over 250 m, the plain limit is 16 %); a highway end that joins its own ref may be steeper still (RefMaxGrade)',
        '\tJ.RefReachM = %s; J.RefMaxGrade = 0.32; J.MaxAngleDeg = 130.0;' % ('700.0' if late else '400.0'),
        '\tFHtsRoadNetwork Next;',
        '\tFHtsLinkStats LS;',
        '\tHtsNetworkOps::LinkFreeEnds(Cur, J, Next, LS);',
        '\tfor (const FHtsEndNote& N : LS.Notes) { if (N.Cls <= 2) UE_LOG(LogHtsWorldGen, Log, TEXT("join left@TAG@: class %d road %d end %d at (%.0f, %.0f): %s"), N.Cls, N.Uid, N.Side, N.Pos.X, N.Pos.Y, *N.Reason); }'.replace('@TAG@', ' (late)' if late else ''),
        '\tif (LS.Linked > 0)',
        '\t{',
        '\t\tif (Stats) { Stats->Link.Linked += LS.Linked; Stats->Link.Metres += LS.Metres; Stats->Link.TerminalLinked += LS.TerminalLinked; Stats->Linked = Stats->Link.Linked; }',
        '\t\tCur = MoveTemp(Next);',
        '\t\tReport(TEXT("component joins%s"), Cur);' % (' (late)' if late else ''),
        '\t\tTopology();',
        '\t}',
        '}',
        '',
    ]
    return ''.join('\t' + l + nl if l else nl for l in L)


for anchor, late in (('\tif (Stubs() > 0) { LinkStep(); RefLinkStep(); }', False), ('\tif (Options.JointGaps.bEnabled && HtsNetworkOps::BridgeJointGaps(Cur, Options.JointGaps) > 0)', True)):
    a = anchor.replace('\n', nl)
    assert t.count(a) == 1, (anchor, t.count(a))
    t = t.replace(a, block(late) + a)
io.open(P, 'w', encoding='utf-8', newline='').write(t)
print('join calls patched in', P)
