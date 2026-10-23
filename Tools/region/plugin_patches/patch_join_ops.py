"""Patch: the join pass of the plugin (HtsNetworkOps::LinkFreeEnds with bForeignOnly / bTerminalRefEnds). Usage: python -I patch_join_ops.py <plugin root> (the folder that holds Source/): works on the files of that tree, keeps EOLs, each anchor must exist exactly once in its function."""
import io, sys

ROOT = sys.argv[1].rstrip('/\\') + '/Source/HtsWorldGenCore/'


def rd(p):
    with io.open(p, 'r', encoding='utf-8', newline='') as f:
        return f.read()


def wr(p, t):
    with io.open(p, 'w', encoding='utf-8', newline='') as f:
        f.write(t)


def eol(t):
    return '\r\n' if '\r\n' in t else '\n'


def sub_in(path, start, end, old, new, count=1):
    """Replace `old` by `new` (LF written, tabs as \\t) exactly once between the first `start` and the next `end` of the file."""
    t = rd(path)
    nl = eol(t)
    old = old.replace('\n', nl); new = new.replace('\n', nl)
    a = t.index(start)
    b = t.index(end, a) if end else len(t)
    seg = t[a:b]
    assert seg.count(old) == count, '%s: %r found %d times' % (path, old[:70], seg.count(old))
    t = t[:a] + seg.replace(old, new) + t[b:]
    wr(path, t)


H = ROOT + 'Public/HtsNetworkOps.h'
C = ROOT + 'Private/HtsNetworkOps.cpp'
F0, F1 = 'void HtsNetworkOps::LinkFreeEnds(', 'void HtsNetworkOps::LinkSameRefEnds('

# ------------------------------------------------------------------ header
sub_in(H, 'struct HTSWORLDGENCORE_API FHtsLinkOptions', 'struct HTSWORLDGENCORE_API FHtsRefLinkOptions',
       "\tconst FHtsHeightField* Ground = nullptr;   // natural ground: a link keeps the height over the ground that the two roads it joins have at their ends (a straight ramp would cut through hills and float over valleys)\n};",
       "\tconst FHtsHeightField* Ground = nullptr;   // natural ground: a link keeps the height over the ground that the two roads it joins have at their ends (a straight ramp would cut through hills and float over valleys)\n"
       "\tbool bForeignOnly = false;       // the join pass (2026-10-23, regions): a link goes only to a road of ANOTHER connected piece of the network (roads that share a junction), so every link merges two pieces and none makes a loop\n"
       "\tbool bTerminalRefEnds = false;   // ... and the end of a numbered road (class 0-2 with a ref) that meets only lanes or roads of other refs counts as a free end too: the highway does not go on there, it looks for a road of its own ref; the link is a new piece of that highway\n"
       "\tdouble SameRefGapM = 0.0;        // ... and two ends of one highway that face each other across a gap this short are joined even inside one piece (something else, a detour of lanes, may connect them today and be pruned later)\n};")
sub_in(H, 'struct HTSWORLDGENCORE_API FHtsLinkStats', 'struct HTSWORLDGENCORE_API FHtsWidthOptions',
       "\tint32 FreeEnds = 0, Linked = 0, RefLinked = 0, NoTarget = 0, TooSteep = 0, Crossed = 0, DeckLinked = 0;\n",
       "\tint32 FreeEnds = 0, Linked = 0, RefLinked = 0, NoTarget = 0, TooSteep = 0, Crossed = 0, DeckLinked = 0, BadAngle = 0, TerminalLinked = 0;\n")
sub_in(H, 'struct HTSWORLDGENCORE_API FHtsLinkStats', 'struct HTSWORLDGENCORE_API FHtsWidthOptions',
       "attempts without a road in reach %d, too steep %d, would cross a road %d; bridge or tunnel ends linked %d\"), FreeEnds, Linked, Metres, RefLinked, NoTarget, TooSteep, Crossed, DeckLinked); }",
       "attempts without a road in reach %d, too steep %d, would cross a road %d, off the heading of the road %d; bridge or tunnel ends linked %d, highway ends that meet only lanes linked %d\"), FreeEnds, Linked, Metres, RefLinked, NoTarget, TooSteep, Crossed, BadAngle, DeckLinked, TerminalLinked); }")

# ------------------------------------------------------------------ cpp: helpers
sub_in(C, 'namespace\n{\n\tstruct FFreeEnd', 'struct FSegRef',
       "\t\tbool bDeck = false;                       // the end of a bridge or tunnel: its link is a road of its own\n",
       "\t\tbool bDeck = false;                       // the end of a bridge or tunnel: its link is a road of its own\n"
       "\t\tbool bTerminal = false;                   // the end of a numbered road that meets only lanes or other refs (the join pass): not free, but the highway does not go on; its link is a new piece starting at the end\n")
sub_in(C, 'FString NormRefKey(const FString& Ref)', 'FVector2d OutwardDir(',
       "\t\treturn S;\n\t}\n",
       "\t\treturn S;\n\t}\n\n"
       "\t/** Two refs name one road: equal, or they share one of the refs of a multiple ref (\"NH5;NH505\"); both normalised by NormRefKey. */\n"
       "\tbool RefsShare(const FString& A, const FString& B)\n\t{\n"
       "\t\tif (A.IsEmpty() || B.IsEmpty()) return false;\n"
       "\t\tif (A == B) return true;\n"
       "\t\tTArray<FString> Ta, Tb;\n"
       "\t\tA.ParseIntoArray(Ta, TEXT(\";\"), true);\n"
       "\t\tB.ParseIntoArray(Tb, TEXT(\";\"), true);\n"
       "\t\tfor (const FString& X : Ta) { if (Tb.Contains(X)) return true; }\n"
       "\t\treturn false;\n\t}\n")

# ------------------------------------------------------------------ cpp: LinkFreeEnds
sub_in(C, F0, F1,
       "\t\tfor (int32 r = 0; r < Out.Roads.Num(); ++r) { if (Out.Roads[r].Cls <= 2) RefKeys[r] = NormRefKey(Out.Roads[r].Ref); }\n",
       "\t\tfor (int32 r = 0; r < Out.Roads.Num(); ++r) { if (Out.Roads[r].Cls <= 2) RefKeys[r] = NormRefKey(Out.Roads[r].Ref); }\n"
       "\t\t// the join pass: the connected pieces of the network (roads that share a junction), so that a link goes to another piece only; Root() is valid with bForeignOnly\n"
       "\t\tTArray<int32> PieceOf;\n"
       "\t\tTMap<int64, int32> ArmJunction;\n"
       "\t\tauto Root = [&PieceOf](int32 a) { while (PieceOf[a] != a) { PieceOf[a] = PieceOf[PieceOf[a]]; a = PieceOf[a]; } return a; };\n"
       "\t\tif (Opt.bForeignOnly || Opt.bTerminalRefEnds)\n\t\t{\n"
       "\t\t\tPieceOf.SetNum(Out.Roads.Num());\n"
       "\t\t\tfor (int32 r = 0; r < PieceOf.Num(); ++r) PieceOf[r] = r;\n"
       "\t\t\tfor (int32 ji = 0; ji < Out.Junctions.Num(); ++ji)\n\t\t\t{\n"
       "\t\t\t\tconst FHtsJunction& J = Out.Junctions[ji];\n"
       "\t\t\t\tif (J.Arms.Num() < 2) continue;\n"
       "\t\t\t\tint32 First = INDEX_NONE;\n"
       "\t\t\t\tfor (const FHtsJunctionArm& A : J.Arms)\n\t\t\t\t{\n"
       "\t\t\t\t\tArmJunction.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);\n"
       "\t\t\t\t\tconst int32 Ri = Out.FindRoad(A.Uid);\n"
       "\t\t\t\t\tif (Ri == INDEX_NONE) continue;\n"
       "\t\t\t\t\tif (First == INDEX_NONE) First = Ri;\n"
       "\t\t\t\t\telse { const int32 Ra = Root(First), Rb = Root(Ri); if (Ra != Rb) PieceOf[Ra] = Rb; }\n"
       "\t\t\t\t}\n\t\t\t}\n"
       "\t\t\tfor (const TPair<int32, int32>& Jp : JoinedPairs)                    // the links of the earlier passes (their junction records are made by the caller, after the passes)\n\t\t\t{\n"
       "\t\t\t\tconst int32 Ia = Out.FindRoad(Jp.Key), Ib = Out.FindRoad(Jp.Value);\n"
       "\t\t\t\tif (Ia == INDEX_NONE || Ib == INDEX_NONE) continue;\n"
       "\t\t\t\tconst int32 Ra = Root(Ia), Rb = Root(Ib);\n"
       "\t\t\t\tif (Ra != Rb) PieceOf[Ra] = Rb;\n"
       "\t\t\t}\n\t\t}\n"
       "\t\t// the end of a numbered road where the highway does not go on: its junction has no other arm of a main road with a ref in common (a free end is no junction at all)\n"
       "\t\tauto IsTerminalRefEnd = [&](int32 r, int32 k) -> bool\n\t\t{\n"
       "\t\t\tconst FHtsRoad& R = Out.Roads[r];\n"
       "\t\t\tif (R.Cls > 2 || RefKeys[r].IsEmpty()) return false;\n"
       "\t\t\tconst int32* Jp = ArmJunction.Find(static_cast<int64>(R.Uid) * 2 + k);\n"
       "\t\t\tif (!Jp) return false;\n"
       "\t\t\tfor (const FHtsJunctionArm& A : Out.Junctions[*Jp].Arms)\n\t\t\t{\n"
       "\t\t\t\tif (A.Uid == R.Uid) continue;\n"
       "\t\t\t\tconst int32 Ri = Out.FindRoad(A.Uid);\n"
       "\t\t\t\tif (Ri != INDEX_NONE && Out.Roads[Ri].Cls <= 2 && RefsShare(RefKeys[Ri], RefKeys[r])) return false;\n"
       "\t\t\t}\n"
       "\t\t\treturn true;\n\t\t};\n")
# the pass loop of LinkFreeEnds recomputes everything per pass, the pieces too: the block above sits inside the pass loop (after RefKeys), which is what we want

sub_in(C, F0, F1,
       "\t\t\t\tif (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;\n\t\t\t\tconst FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();\n\t\t\t\tif (Opt.SkipDestinations && Opt.SkipDestinations->Contains(P.X, P.Y)) continue;\n",
       "\t\t\t\tbool bTerminal = false;\n"
       "\t\t\t\tif (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) { if (!Opt.bTerminalRefEnds || !IsTerminalRefEnd(r, k)) continue; bTerminal = true; }\n"
       "\t\t\t\tconst FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();\n\t\t\t\tif (Opt.SkipDestinations && Opt.SkipDestinations->Contains(P.X, P.Y)) continue;\n")
sub_in(C, F0, F1,
       "\t\t\t\tif (bTouch) continue;\n\t\t\t\tFFreeEnd F;\n\t\t\t\tF.Road = r; F.Side = k; F.P = P; F.Out = OutwardDir(R, k); F.Cls = R.Cls; F.Ref = RefKeys[r]; F.bDeck = bDeck;\n",
       "\t\t\t\tif (bTouch && !bTerminal) continue;\n\t\t\t\tFFreeEnd F;\n\t\t\t\tF.Road = r; F.Side = k; F.P = P; F.Out = OutwardDir(R, k); F.Cls = R.Cls; F.Ref = RefKeys[r]; F.bDeck = bDeck; F.bTerminal = bTerminal;\n")

# candidates
sub_in(C, F0, F1,
       "\t\t\t\t\tif (E.Cls <= 2 && T.Cls > E.Cls + 1) continue;                      // a main road ends on a road of its own kind, never on a lane\n",
       "\t\t\t\t\tif (E.Cls <= 2 && T.Cls > E.Cls + 1) continue;                      // a main road ends on a road of its own kind, never on a lane\n"
       "\t\t\t\t\tconst bool bSamePiece = Opt.bForeignOnly && Root(Sr.Road) == Root(E.Road);     // a join goes to another piece of the network (see below: except two ends of one highway close to each other)\n"
       "\t\t\t\t\tif (E.bTerminal && !RefsShare(RefKeys[Sr.Road], E.Ref)) continue;     // a highway that does not go on looks for a road of its own ref\n")
sub_in(C, F0, F1, "const bool bSameRef = bRefEnd && RefKeys[Sr.Road] == E.Ref;",
       "const bool bSameRef = bRefEnd && (Opt.bForeignOnly ? RefsShare(RefKeys[Sr.Road], E.Ref) : RefKeys[Sr.Road] == E.Ref);")
sub_in(C, F0, F1, "\t\t\tbool bSteep = false;\n\t\t\tdouble SteepGrade = 1e9, SteepDist = 0.0;\n",
       "\t\t\tbool bSteep = false, bAngle = false;\n\t\t\tdouble SteepGrade = 1e9, SteepDist = 0.0, AngleDist = 1e9, AngleDeg = 0.0;\n")
sub_in(C, F0, F1, "\t\t\t\t\tif (Ang > Opt.MaxAngleDeg) continue;\n",
       "\t\t\t\t\tif (Ang > Opt.MaxAngleDeg) { bAngle = true; if (D < AngleDist) { AngleDist = D; AngleDeg = Ang; } continue; }\n")
sub_in(C, F0, F1, "\t\t\t\telse { N.Reason = FString::Printf(TEXT(\"no road within %.0f m (reach of class %d)\"), Reach, Ci); ++Stats.NoTarget; }\n",
       "\t\t\t\telse if (bAngle) { N.Reason = FString::Printf(TEXT(\"a road is %.0f m away but joining it turns the road by %.0f degrees (limit %.0f): off the heading of the road\"), AngleDist, AngleDeg, Opt.MaxAngleDeg); ++Stats.BadAngle; }\n"
       "\t\t\t\telse { N.Reason = FString::Printf(TEXT(\"no road within %.0f m (reach of class %d)\"), Reach, Ci); ++Stats.NoTarget; }\n")

# applying
sub_in(C, F0, F1,
       "\t\t\tif (UsedTarget.Contains(C.Target) || UsedFrom.Contains(E.Road) || UsedTarget.Contains(E.Road) || UsedFrom.Contains(C.Target)) continue;\n",
       "\t\t\tif (UsedTarget.Contains(C.Target) || UsedFrom.Contains(E.Road) || UsedTarget.Contains(E.Road) || UsedFrom.Contains(C.Target)) continue;\n"
       "\t\t\tif (Opt.bForeignOnly && Root(E.Road) == Root(C.Target) && !(C.bSameRef && C.D <= Opt.SameRefGapM)) continue;          // an earlier link of this pass joined the two pieces already\n")
sub_in(C, F0, F1, "if (D > (bSameRef ? ReachMax : Reach)) continue;\n",
       "if (D > (bSameRef ? ReachMax : Reach)) continue;\n"
       "\t\t\t\t\tif (bSamePiece && !(bSameRef && D <= Opt.SameRefGapM)) continue;                 // (only a link to another piece merges pieces)\n")
sub_in(C, F0, F1, "\t\t\tif (E.bDeck)\n", "\t\t\tif (E.bDeck || E.bTerminal)\n")
sub_in(C, F0, F1, "\t\t\t\t++Stats.DeckLinked;\n", "\t\t\t\tif (E.bDeck) ++Stats.DeckLinked; else ++Stats.TerminalLinked;\n")
sub_in(C, F0, F1, "\t\t\tUsedFrom.Add(E.Road);\n\t\t\tif (C.bRelaxed) ++Stats.RefLinked;\n",
       "\t\t\tUsedFrom.Add(E.Road);\n"
       "\t\t\tif (Opt.bForeignOnly) { const int32 Ra = Root(E.Road), Rb = Root(C.Target); if (Ra != Rb) PieceOf[Ra] = Rb; }\n"
       "\t\t\tif (C.bRelaxed) ++Stats.RefLinked;\n")
sub_in(C, F0, F1, "UE_LOG(LogHtsWorldGen, Log, TEXT(\"network ops: link free ends: %s\"), *Stats.ToString());",
       "UE_LOG(LogHtsWorldGen, Log, TEXT(\"network ops: %s: %s\"), Opt.bForeignOnly ? TEXT(\"join components\") : TEXT(\"link free ends\"), *Stats.ToString());")
print('join ops patched in', ROOT)

# the join pass keeps the best link to every road in reach (three of them go on to the checks): a link that would cross another road is refused, and the end tries the next road instead of staying as it was
sub_in(C, F0, F1, "\t\t\tFCand Best{ 1e30, f, -1, -1, 0.0, 0.0, 0.0, false, false };\n",
       "\t\t\tFCand Best{ 1e30, f, -1, -1, 0.0, 0.0, 0.0, false, false };\n\t\t\tTMap<int32, FCand> PerRoad;\n")
sub_in(C, F0, F1, "if (Score < Best.Score) Best = { Score, f, Sr.Road, Sr.Seg, Tt, D, GradeT, bSameRef && (D > Reach || Grade > MaxGrade), bSameRef };\n",
       "if (Score < Best.Score) Best = { Score, f, Sr.Road, Sr.Seg, Tt, D, GradeT, bSameRef && (D > Reach || Grade > MaxGrade), bSameRef };\n"
       "\t\t\t\t\tif (Opt.bForeignOnly) { const FCand* Prev = PerRoad.Find(Sr.Road); if (!Prev || Score < Prev->Score) PerRoad.Add(Sr.Road, FCand{ Score, f, Sr.Road, Sr.Seg, Tt, D, GradeT, bSameRef && (D > Reach || Grade > MaxGrade), bSameRef }); }\n")
sub_in(C, F0, F1, "\t\t\tif (Best.Target >= 0) Cands.Add(Best);\n",
       "\t\t\tif (Best.Target >= 0)\n\t\t\t{\n"
       "\t\t\t\tif (!Opt.bForeignOnly) Cands.Add(Best);\n"
       "\t\t\t\telse\n\t\t\t\t{\n"
       "\t\t\t\t\tTArray<FCand> Top;\n"
       "\t\t\t\t\tPerRoad.GenerateValueArray(Top);\n"
       "\t\t\t\t\tTop.Sort([](const FCand& A, const FCand& B) { return A.Score < B.Score; });\n"
       "\t\t\t\t\tfor (int32 q = 0; q < Top.Num() && q < 3; ++q) Cands.Add(Top[q]);\n"
       "\t\t\t\t}\n\t\t\t}\n")

sub_in(C, F0, F1, "\tTMap<int64, FHtsEndNote> NoteMap;                                       // why an end is still free, by (uid, side)\n",
       "\tTMap<int64, FHtsEndNote> NoteMap;                                       // why an end is still free, by (uid, side)\n"
       "\tTArray<TPair<int32, int32>> JoinedPairs;                                // the join pass: the roads that links of earlier passes joined (uids)\n")
sub_in(C, F0, F1, "\t\t\tif (Opt.bForeignOnly) { const int32 Ra = Root(E.Road), Rb = Root(C.Target); if (Ra != Rb) PieceOf[Ra] = Rb; }\n",
       "\t\t\tif (Opt.bForeignOnly) { JoinedPairs.Add(TPair<int32, int32>(Out.Roads[E.Road].Uid, Out.Roads[C.Target].Uid)); const int32 Ra = Root(E.Road), Rb = Root(C.Target); if (Ra != Rb) PieceOf[Ra] = Rb; }\n")

# the notes of a free end accumulate in join mode (every refused candidate says why; the log of the join then shows what stopped an end)
sub_in(C, F0, F1, "\tTArray<TPair<int32, int32>> JoinedPairs;                                // the join pass: the roads that links of earlier passes joined (uids)\n",
       "\tTArray<TPair<int32, int32>> JoinedPairs;                                // the join pass: the roads that links of earlier passes joined (uids)\n"
       "\tauto AddNote = [&NoteMap, &Opt](const FHtsEndNote& N)\n\t{\n"
       "\t\tconst int64 Key = static_cast<int64>(N.Uid) * 2 + N.Side;\n"
       "\t\tFHtsEndNote* Old = Opt.bForeignOnly ? NoteMap.Find(Key) : nullptr;\n"
       "\t\tif (!Old) NoteMap.Add(Key, N);\n"
       "\t\telse if (!Old->Reason.Contains(N.Reason)) Old->Reason += TEXT(\"; \") + N.Reason;\n\t};\n")
sub_in(C, F0, F1, "NoteMap.Add(static_cast<int64>(N.Uid) * 2 + N.Side, N);", "AddNote(N);")
sub_in(C, F0, F1, "NoteMap.Add(static_cast<int64>(Nt.Uid) * 2 + Nt.Side, Nt);", "AddNote(Nt);", 2)

# the clearance a link keeps from other roads can be scaled (the join pass: highways meet lanes in crowded places, a 23 m link was refused for a lane 7 m away at 1 m difference in height)
sub_in(H, 'struct HTSWORLDGENCORE_API FHtsLinkOptions', 'struct HTSWORLDGENCORE_API FHtsRefLinkOptions',
       "\tdouble SameRefGapM = 0.0;",
       "\tdouble CloseScale = 1.0;         // multiplies the clearance a link keeps from the other roads it passes (the join pass uses half: a highway meets the lanes around it in crowded places)\n\tdouble SameRefGapM = 0.0;")
sub_in(C, F0, F1, "+ FMath::Min(Dz, 15.0)) * Soft;", "+ FMath::Min(Dz, 15.0)) * Soft * Opt.CloseScale;")
