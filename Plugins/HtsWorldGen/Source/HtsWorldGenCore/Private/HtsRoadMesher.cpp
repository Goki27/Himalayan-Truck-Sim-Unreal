#include "HtsRoadMesher.h"

#include "Async/ParallelFor.h"
#include "HtsPadBuilder.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsRoadEnds.h"
#include "HtsStructures.h"
#include "HtsStrip.h"
#include "HtsWorldGenCore.h"

namespace
{

	/** Copy of a course with CutStart / CutEnd metres taken off its ends (never more than 40 % of its length from one end); returns false when nothing is cut. */
	bool TrimCourse(const TArray<FVector3d>& Pts, double CutStart, double CutEnd, TArray<FVector3d>& Out, double& OutCs, double& OutCe)
	{
		const int32 N = Pts.Num();
		TArray<double> S;
		S.SetNum(N);
		double A = 0.0;
		for (int32 i = 0; i < N; ++i) { if (i) A += FVector2d::Distance(HtsXy(Pts[i]), HtsXy(Pts[i - 1])); S[i] = A; }
		const double L = S.Last();
		const double Cs = FMath::Min(CutStart, 0.4 * L), Ce = FMath::Min(CutEnd, 0.4 * L);
		if (Cs + Ce < 0.3 || L - Cs - Ce < 3.0) return false;
		const double Lo = Cs, Hi = L - Ce;
		auto At = [&](double Dist) -> FVector3d
		{
			int32 I = 0;
			while (I + 2 < N && S[I + 1] < Dist) ++I;
			const double T = (Dist - S[I]) / FMath::Max(S[I + 1] - S[I], 1e-9);
			return Pts[I] + (Pts[I + 1] - Pts[I]) * FMath::Clamp(T, 0.0, 1.0);
		};
		Out.Reset();
		Out.Add(At(Lo));
		for (int32 i = 0; i < N; ++i) { if (S[i] > Lo + 1e-6 && S[i] < Hi - 1e-6) Out.Add(Pts[i]); }
		Out.Add(At(Hi));
		OutCs = Cs; OutCe = Ce;
		return true;
	}

	struct FEndRef { int32 Strip; bool bAtStart; FVector2d Pos; };

	/** The direction an arm leaves its node in: from the road's end, along the road for up to 6 m. */
	FVector2d ArmOut(const FHtsRoad& R, int32 Side)
	{
		const FVector3d& E = Side == 0 ? R.Pts[0] : R.Pts.Last();
		double Acc = 0.0;
		int32 K = Side == 0 ? 0 : R.Pts.Num() - 1;
		const int32 Step = Side == 0 ? 1 : -1;
		FVector2d Far = HtsXy(E);
		while (K + Step >= 0 && K + Step < R.Pts.Num() && Acc < 6.0) { K += Step; Acc += FVector2d::Distance(HtsXy(R.Pts[K]), Far); Far = HtsXy(R.Pts[K]); }
		FVector2d U = Far - HtsXy(E);
		const double L = U.Size();
		return L > 1e-6 ? U / L : FVector2d(1, 0);
	}

	/**
	 * A node where exactly two roads meet and at least one of them is a bridge or a tunnel, and the road simply goes on (similar width, the two arms leave in about opposite directions): the structure
	 * continues the road. No junction surface is built there - a pad would wrap around the deck, cover the first metres of the tube or leave bare holes beside the abutment (producer, 2026-10-20: "a brown slab
	 * on the highway") - and the roads are not cut back: the two strips meet end to end like any two roads that join.
	 */
	bool IsStructureJoint(const FHtsRoadNetwork& Net, const FHtsJunction& J)
	{
		if (J.Arms.Num() != 2 || J.bDeadEnd) return false;
		if (J.bDeckPad) return false;      // G14e (corridor): a sharp deck / road joint gets a junction surface, cut on the deck line by the pad builder
		const int32 Ia = Net.FindRoad(J.Arms[0].Uid), Ib = Net.FindRoad(J.Arms[1].Uid);
		if (Ia == INDEX_NONE || Ib == INDEX_NONE || Ia == Ib) return false;
		const FHtsRoad &A = Net.Roads[Ia], &B = Net.Roads[Ib];
		if (A.Pts.Num() < 2 || B.Pts.Num() < 2) return false;
		if (!(A.bBridge || A.bTunnel || B.bBridge || B.bTunnel)) return false;
		if (A.bDual != B.bDual || FMath::Abs(A.Width - B.Width) > 1.5) return false;
		const FVector2d Da = ArmOut(A, J.Arms[0].Side), Db = ArmOut(B, J.Arms[1].Side);
		if (FVector2d::DotProduct(Da, Db) >= -0.5) return false;          // the roads leave the node at more than 120 degrees to each other
		// ... and their ends really meet: a junction made by a link or a collapsed short road keeps the two ends where they were, up to 45 m apart (607 joints on the Uttarakhand map): no strip would
		// reach across, and without a junction surface there is a hole with a rounded dead end on each side (producer, 2026-10-22, the viaduct end at 1295 / 3806)
		const FVector3d& Ea = J.Arms[0].Side == 0 ? A.Pts[0] : A.Pts.Last();
		const FVector3d& Eb = J.Arms[1].Side == 0 ? B.Pts[0] : B.Pts.Last();
		return FVector2d::Distance(HtsXy(Ea), HtsXy(Eb)) <= 2.5;
	}
}

FString FHtsMesherStats::ToString() const
{
	return FString::Printf(TEXT("strips %d (%d poor), %d strip tris; pads %d of %d, %d tris (%d retried, %d ear clipped, %d holes plugged); %d free ends linked, %d broken highways joined, %d dead-end pads, %d roads widened, %d stack decks; %d duplicate roads, %d ends joined, %d gaps bridged, %d dead-end spurs removed, %d rounded corners, %d nodes, %d micro roads contracted, %d connector roads dropped, %d bends merged; %d arms cut back (%.0f m); joints %d, corner joints %d; tips %d (%d tris); %d stub loops skipped; bridges %d, tunnels %d (%d tris); %.1f s"),
		Strips, PoorStrips, StripTris, PadsBuilt, Pads, PadTris, PadsRetried, PadsEarClipped, PadHolesPlugged, Linked, RefLink.Linked, DeadEndPads, Widened, StackDecks, Duplicates, Snapped, Bridged, StubsDropped, Fillets, Nodes, Contracted, Collapsed, BendsMerged, Trimmed, TrimmedMetres, JointsSquared, CornerJoints, Tips, TipTris, Loops, Bridges, Tunnels, StructTris, Seconds);
}

void FHtsRoadMesher::ComputeTrims(const FHtsRoadNetwork& Net, const FHtsMesherOptions& Options, TMap<TPair<int32, int32>, double>& OutTrims, bool bBands)
{
	OutTrims.Reset();
	struct FArm { double Ang, H, Dist; int32 Uid, Side; FVector2d E, U; bool bDir; };
	for (const FHtsJunction& J : Net.Junctions)
	{
		if (IsStructureJoint(Net, J)) continue;                                   // the roads meet end to end there: nothing is cut back
		TArray<FArm> Arms;
		FVector2d DeckDir = FVector2d::ZeroVector; double DeckH = 0.0; int32 DeckUid = -1;      // G14l: the deck arm of a deck pad (not cut back): its axis leaving the node and its half width, for the road arm's minimum cut-back
		// the arms of a junction that has a tunnel arm take their direction from the road: an arm that ends exactly at the node (distance 0) would get the angle 0 from its offset and be cut back by the
		// 24 m maximum, which put the tube of every tunnel 24 m inside the hill. (The same degenerate angle cuts back about half of all arms of the map; correcting it everywhere makes the pads
		// lose the room they were built on: more overlaps and gaps, see the plugin document, so only the portals use the corrected angle.)
		bool bPortalJunction = false;
		for (const FHtsJunctionArm& Pa : J.Arms) { const int32 Pr = Net.FindRoad(Pa.Uid); if (Pr != INDEX_NONE && Net.Roads[Pr].bTunnel) bPortalJunction = true; }
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || Net.Roads[Ri].Pts.Num() < 2) continue;
			const FHtsRoad& R = Net.Roads[Ri];
			if (J.bDeckPad && R.bBridge)      // G14l (31 Oct): the deck arm of a deck pad stays in the pad model but is not cut back: the pad is clipped on the deck line, the deck strip runs to the node (a cut-back left 3 m of bare landscape there)
			{
				const FVector3d& De = A.Side == 0 ? R.Pts[0] : R.Pts.Last(); const FVector3d& Dn = A.Side == 0 ? R.Pts[1] : R.Pts[R.Pts.Num() - 2];
				DeckDir = FVector2d(Dn.X - De.X, Dn.Y - De.Y).GetSafeNormal(); DeckH = 0.5 * R.Width; DeckUid = A.Uid;
			}
			const FVector3d& E = A.Side == 0 ? R.Pts[0] : R.Pts.Last();
			const FVector2d V(E.X - J.X, E.Y - J.Y);
			double Dist = V.Size();
			if (Dist > Options.PadMaxArmM) continue;
			double ArmAng = FMath::Atan2(V.Y, V.X);                                  // the direction the arm leaves the node in: taken from the road below (an arm that ends exactly at the node has no offset to take it from)
			FVector2d Ud(1, 0);                                                      // the direction of the road beyond its end (the first 6 m), for the fork rule below
			bool bHaveDir = false;
			// an arm whose road runs on past the node (the node lies ahead of the road's end, along the road) is cut back by that much more: its first metres belong to the pad
			{
				double Acc = 0.0;
				int32 K = A.Side == 0 ? 0 : R.Pts.Num() - 1;
				const int32 Step = A.Side == 0 ? 1 : -1;
				FVector2d Far = HtsXy(E);
				while (K + Step >= 0 && K + Step < R.Pts.Num() && Acc < 6.0) { K += Step; Acc += FVector2d::Distance(HtsXy(R.Pts[K]), Far); Far = HtsXy(R.Pts[K]); }
				FVector2d U = Far - HtsXy(E);
				const double UL = U.Size();
				if (UL > 1e-6)
				{
					U /= UL;
					Ud = U; bHaveDir = true;
					if (bPortalJunction || (Options.bTrueArmAngle && V.Size() < 2.0)) ArmAng = FMath::Atan2(U.Y, U.X);        // the direction of the end from the node means nothing when the end lies on the node
					const double Along = FVector2d::DotProduct(FVector2d(J.X, J.Y) - HtsXy(E), U);
					if (Along > 1.0) Dist = -Along;
				}
			}
			Arms.Add({ ArmAng, (R.ShoulderM >= 0.0 ? R.ShoulderM : FHtsRoadClasses::Get(R.Cls).Shoulder) + R.Width * 0.5, Dist, A.Uid, A.Side, HtsXy(E), Ud, bHaveDir });
		}
		const int32 N = Arms.Num();
		if (N < 2) continue;
		Arms.Sort([](const FArm& A, const FArm& B) { return A.Ang < B.Ang; });
		TArray<double> Need;
		Need.Init(0.0, N);
		for (int32 k = 0; k < N; ++k)
		{
			const FArm& A = Arms[k];
			const FArm& B = Arms[(k + 1) % N];
			double Phi = FMath::Fmod(B.Ang - A.Ang, 2.0 * PI);
			if (Phi < 0.0) Phi += 2.0 * PI;
			if (Phi < FMath::DegreesToRadians(175.0))
			{
				const double Dn = 0.5 * (A.H + B.H) / FMath::Max(FMath::Tan(0.5 * Phi), 0.05);
				Need[k] = FMath::Max(Need[k], Dn);
				Need[(k + 1) % N] = FMath::Max(Need[(k + 1) % N], Dn);
			}
		}
		// two arms that leave the node at a small angle: the model above takes each arm as the straight line from the node to its end, which under-cuts roads that bend (a viaduct that swings away from
		// the node: chord angle 75 degrees, real directions 31, producer 2026-10-22, the bridge end at 1562 / 2306). Their bands stayed on top of each other beyond the pad (3,174 junctions of the Uttarakhand
		// map, 753 by more than 2 m). The real directions beyond the ends decide: both arms are cut back until the distance between their centre lines reaches the sum of the half widths.
		TArray<double> Bands;
		Bands.Init(0.0, N);
		if (bBands && Options.bForkBands)
		{
			for (int32 a = 0; a < N; ++a) for (int32 b = a + 1; b < N; ++b)
			{
				const FArm &A = Arms[a], &B = Arms[b];
				if (!A.bDir || !B.bDir) continue;
				const double Cs = FVector2d::DotProduct(A.U, B.U);
				if (Cs > 0.99 || Cs < 0.766) continue;                        // only forks (under 40 degrees): (nearly) parallel arms are a matter of duplicate roads, and from 40 degrees on the chord model above holds; star junctions stay as they were
				const FVector2d D = A.E - B.E, W = A.U - B.U;
				const double H = A.H + B.H + 0.5;                          // half a metre of ground between the two bands: rows that touch leave slivers in the pad
				const double Q = FVector2d::DotProduct(W, W), P = FVector2d::DotProduct(D, W), C = FVector2d::DotProduct(D, D) - H * H;
				const double Disc = P * P - Q * C;
				if (Q < 1e-9 || Disc <= 0.0) continue;                       // the centre lines never come closer than the half widths
				const double S1 = (-P - FMath::Sqrt(Disc)) / Q, S2 = (-P + FMath::Sqrt(Disc)) / Q;
				if (S1 > 0.0 || S2 <= 0.0) continue;                         // the bands do not overlap at the ends (or only where the roads cross later)
				Bands[a] = FMath::Max(Bands[a], S2); Bands[b] = FMath::Max(Bands[b], S2);
			}
		}
		for (int32 k = 0; k < N; ++k)
		{
			if (J.bDeckPad && Arms[k].Uid == DeckUid) continue;      // G14l: the deck arm keeps its length
			double Extra = FMath::Max(Need[k] - Arms[k].Dist, Bands[k]);
			if (J.bDeckPad && !DeckDir.IsNearlyZero())
			{
				// G14l: the road arm of a deck pad ends square at least so far back that its corners clear the deck's footprint: c >= (Hd + Hr |cos phi|) / sin phi, phi the angle between the road
				// leaving the node and the deck's axis (2.3 m for two 3.2 m roads at a 110 deg joint); the pad covers the gap. A road along the deck (phi under 12 deg) keeps the usual cut-back
				const FVector2d Rd(FMath::Cos(Arms[k].Ang), FMath::Sin(Arms[k].Ang));
				const double Cph = FVector2d::DotProduct(Rd, DeckDir), Sph = FMath::Abs(Rd ^ DeckDir);
				if (Sph > 0.2) Extra = FMath::Max(Extra, (DeckH + Arms[k].H * FMath::Abs(Cph)) / Sph + 0.1 - Arms[k].Dist);
			}
			if (Extra > 0.3) OutTrims.Add(TPair<int32, int32>(Arms[k].Uid, Arms[k].Side), FMath::Min(Extra, Options.ExtraMaxM));
		}
	}
}

void FHtsRoadMesher::PrepareNetwork(const FHtsRoadNetwork& NetIn, const FHtsMesherOptions& Options, FHtsRoadNetwork& Out, FHtsMesherStats* Stats)
{
	FHtsRoadNetwork Cur = NetIn;
	if (Options.bSanitize)
	{
		FHtsSanitizeStats SanS;
		HtsNetworkOps::Sanitize(Cur, SanS, Options.Sanity);
		if (Stats) Stats->Input = MoveTemp(SanS);
	}
	Cur.Reindex();
	auto Report = [](const TCHAR* Stage, const FHtsRoadNetwork& N)
	{
		double Km[6] = { 0, 0, 0, 0, 0, 0 };
		for (const FHtsRoad& R : N.Roads) Km[FMath::Clamp(R.Cls, 0, 5)] += R.Length() / 1000.0;
		UE_LOG(LogHtsWorldGen, Log, TEXT("network after %s: %d roads, %d junctions, %.1f km (NH %.1f SH %.1f MDR %.1f ODR %.1f VIL %.1f TRK %.1f)"), Stage, N.Roads.Num(), N.Junctions.Num(), N.TotalKm(), Km[0], Km[1], Km[2], Km[3], Km[4], Km[5]);
	};
	Report(TEXT("input"), Cur);
	if (Options.Widen.bEnabled)
	{
		const int32 NW = HtsNetworkOps::WidenRoads(Cur, Options.Widen);
		if (Stats) Stats->Widened = NW;
	}
	{
		const int32 NWeld = HtsNetworkOps::WeldChains(Cur);
		if (Stats) Stats->Welded = NWeld;
		if (NWeld > 0) Report(TEXT("chains welded"), Cur);
	}
	// stub loops (register row I57): a road whose two ends are arms of one junction and that is shorter than the loop limit gets no strip from the mesher, so the network does not keep it
	auto DropLoops = [&]()
	{
		if (!Options.Loops.bEnabled) return;
		FHtsLoopOptions LO = Options.Loops;
		LO.MaxM = Options.LoopMaxM;
		LO.MaxMainM = Options.LoopMainMaxM;
		FHtsRoadNetwork Next;
		FHtsLoopStats LS;
		HtsNetworkOps::DropStubLoops(Cur, LO, Next, LS);
		if (LS.Roads == 0) return;
		if (Stats) Stats->LoopsDropped += LS.Roads;
		Cur = MoveTemp(Next);
		Report(TEXT("stub loops"), Cur);
	};
	// short gaps (register row I58): two junctions with less than a vehicle's waiting room between their pads become one (the cut-backs of the pads decide, so they are computed on the network as it is now)
	auto CollapseGaps = [&]()
	{
		if (!Options.Gaps.bEnabled) return;
		for (int32 Pass = 0; Pass < Options.Gaps.Passes; ++Pass)
		{
			TMap<TPair<int32, int32>, double> Trims;
			ComputeTrims(Cur, Options, Trims);
			FHtsRoadNetwork Next;
			FHtsGapStats GS;
			HtsNetworkOps::CollapseShortGaps(Cur, Options.Gaps, Trims, Next, GS);
			if (GS.Roads == 0) break;
			if (Stats) Stats->GapRoads += GS.Roads;
			Cur = MoveTemp(Next);
			Report(TEXT("short gaps"), Cur);
		}
	};
	// every stage reads Cur and writes Next (the stages take distinct in / out objects)
	auto Topology = [&]()
	{
		if (!Options.Topology.bEnabled) return;
		FHtsRoadNetwork Next;
		FHtsTopologyStats TS;
		HtsNetworkOps::RepairTopology(Cur, Options.Topology, Next, TS);
		if (Stats) { Stats->Contracted += TS.Contracted; Stats->Nodes = TS.Nodes; }
		Cur = MoveTemp(Next);
		if (Options.Collapse.bEnabled)
		{
			FHtsRoadNetwork Col;
			FHtsCollapseStats CS;
			HtsNetworkOps::CollapseShortConnectors(Cur, Options.Collapse, Col, CS);
			if (Stats) Stats->Collapsed += CS.Roads;
			Cur = MoveTemp(Col);
		}
		DropLoops();
		Report(TEXT("topology repair"), Cur);
	};
	auto Stubs = [&]() -> int32
	{
		if (!Options.Stubs.bEnabled) return 0;
		FHtsRoadNetwork Next;
		FHtsStubStats SS;
		HtsNetworkOps::DropDeadEndStubs(Cur, Options.Stubs, Next, SS);
		if (Stats) Stats->StubsDropped += SS.Roads;
		Cur = MoveTemp(Next);
		Report(TEXT("dead-end removal"), Cur);
		return SS.Roads;
	};
	auto LinkStep = [&]()
	{
		if (!Options.Link.bEnabled) return;
		FHtsRoadNetwork Next;
		FHtsLinkStats LS;
		HtsNetworkOps::LinkFreeEnds(Cur, Options.Link, Next, LS);
		if (Stats)
		{
			const FHtsLinkStats Before = Stats->Link;                 // a second call adds to the first: what was joined stays counted, the notes are those of the free ends that are left now
			Stats->Link = LS;
			if (Before.FreeEnds > 0) Stats->Link.FreeEnds = Before.FreeEnds;
			Stats->Link.Linked += Before.Linked;
			Stats->Link.Metres += Before.Metres;
			Stats->Link.RefLinked += Before.RefLinked;
			Stats->Link.DeckLinked += Before.DeckLinked;
			Stats->Linked = Stats->Link.Linked;
		}
		Cur = MoveTemp(Next);
		Report(TEXT("free-end links"), Cur);
		Topology();
	};
	if (Options.Duplicates.bEnabled)
	{
		FHtsRoadNetwork Next;
		const int32 N = HtsNetworkOps::DropDuplicateRoads(Cur, Options.Duplicates, Next);
		if (Stats) Stats->Duplicates = N;
		Cur = MoveTemp(Next);
		Report(TEXT("duplicates"), Cur);
	}
	if (Options.Snap.bEnabled)
	{
		// first the loose ends that point at the side of a road (they become T junctions), then the clean-up of nodes and spurs, then the pieces between facing ends
		FHtsSnapOptions SidesOnly = Options.Snap;
		SidesOnly.bFacing = false;
		FHtsRoadNetwork Next;
		FHtsSnapStats SS;
		HtsNetworkOps::ConnectFreeEnds(Cur, SidesOnly, Next, SS);
		if (Stats) Stats->Snapped = SS.Snapped + SS.EndSnapped;
		Cur = MoveTemp(Next);
		Report(TEXT("side connections"), Cur);
	}
	Topology();
	if (Options.Snap.bEnabled)
	{
		FHtsSnapOptions Again = Options.Snap;
		FHtsRoadNetwork Next;
		FHtsSnapStats SS;
		HtsNetworkOps::ConnectFreeEnds(Cur, Again, Next, SS);
		if (Stats) { Stats->Snapped += SS.Snapped + SS.EndSnapped; Stats->Bridged = SS.Bridged; }
		Cur = MoveTemp(Next);
		Report(TEXT("facing-end connections"), Cur);
		Topology();
	}
	auto RefLinkStep = [&]()
	{
		if (!Options.RefLink.bEnabled) return;
		FHtsRoadNetwork Next;
		FHtsRefLinkStats RS;
		HtsNetworkOps::LinkSameRefEnds(Cur, Options.RefLink, Next, RS);
		if (Stats) { const int32 Before = Stats->RefLink.Linked; Stats->RefLink = RS; Stats->RefLink.Linked += Before; }
		if (RS.Linked == 0) return;
		Cur = MoveTemp(Next);
		Report(TEXT("broken highways joined"), Cur);
		Topology();
	};
	// the main roads that the data step cut out are taken back from the numbered-road skeleton (register row I112): first the stretches that join the components of the network, then, with the junctions of those made,
	// the numbered road ends that are still open. After the links and the dead-end removal: what is left is what a straight link cannot do (farther than it reaches, refused where the carve cannot hold both roads,
	// a highway through a town or around a hairpin), and the road itself can.
	int32 RestoreCalls = 0;
	auto RestoreStep = [&]() -> int32
	{
		const int32 Call = RestoreCalls++;
		if (!Options.Restore.bEnabled || !Options.Restore.Skeleton) return 0;
		int32 Added = 0;
		FHtsRestoreOptions RO = Options.Restore;
		RO.EdgeLo = Options.Sanity.MinXY; RO.EdgeHi = Options.Sanity.MaxXY;
		const FString DebugDir = FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_RESTORE_DIR"));       // debugging aid: the network before and between the two phases is written there
		// the connect step repeats while it finds something (a stretch whose end did not join leaves a short gap to the road it was meant for, and a stretch that crosses another one's contact is judged by the next round,
		// which sees the first as a road: the later rounds add only what is still missing), then the ends step
		constexpr int32 ConnectRounds = 5;
		for (int32 Phase = 0; Phase <= ConnectRounds; ++Phase)
		{
			if (!DebugDir.IsEmpty()) { FString Err; Cur.SaveJson(DebugDir / FString::Printf(TEXT("restore_c%d_phase%d.json"), Call, Phase), Err); }
			RO.bConnect = Options.Restore.bConnect && Phase < ConnectRounds;
			RO.bEnds = Options.Restore.bEnds && Phase == ConnectRounds;
			if (!RO.bConnect && !RO.bEnds) continue;
			FHtsRestoreStats RS;
			HtsNetworkOps::RestoreMainRoads(Cur, RO, RS);
			if (Stats) Stats->Restore.Add(RS);
			Added += RS.RoadsAdded;
			if (RS.RoadsAdded == 0) { if (Phase < ConnectRounds) Phase = ConnectRounds - 1; continue; }                // nothing to connect any more: on to the ends
			if (!DebugDir.IsEmpty() && Phase == 0) { FString Err; Cur.SaveJson(DebugDir / FString::Printf(TEXT("restore_c%d_applied0.json"), Call), Err); }
			if (Options.Widen.bEnabled) HtsNetworkOps::WidenRoads(Cur, Options.Widen);
			if (Options.Snap.bEnabled)
			{
				FHtsSnapOptions SidesOnly = Options.Snap;                  // the ends of the new roads lie on the roads they join: the ones that land on a side split it
				SidesOnly.bFacing = false;
				FHtsRoadNetwork Next;
				FHtsSnapStats SS;
				HtsNetworkOps::ConnectFreeEnds(Cur, SidesOnly, Next, SS);
				Cur = MoveTemp(Next);
			}
			if (!DebugDir.IsEmpty() && Phase == 0) { FString Err; Cur.SaveJson(DebugDir / FString::Printf(TEXT("restore_c%d_snapped0.json"), Call), Err); }
			Report(Phase < ConnectRounds ? TEXT("restored connections") : TEXT("restored road ends"), Cur);
			Topology();
		}
		return Added;
	};
	LinkStep();
	RefLinkStep();                                                // the free ends of one highway that lie within reach of each other: join them, steep and turning back if need be
	if (Stubs() > 0) { LinkStep(); RefLinkStep(); }               // the spurs that were removed leave new free ends: they get their own chance to join a road
	RestoreStep();                                                // what the links could not close (farther than they reach, or refused where the carve cannot hold both roads) is taken back along the real road
	if (Options.Merge.bEnabled)
	{
		FHtsRoadNetwork Next;
		FHtsMergeStats MS;
		HtsNetworkOps::MergeThroughNodes(Cur, Options.Merge, Next, MS);
		if (Stats) { Stats->BendsMerged = MS.Merged; Stats->Fillets = MS.Fillets; }
		Cur = MoveTemp(Next);
		Report(TEXT("bend merge"), Cur);
	}
	if (Options.Bends.bEnabled)
	{
		// before the stacked legs and crossings are looked for: they must see the geometry the roads will really have
		FHtsBendStats BS;
		HtsNetworkOps::OpenBends(Cur, Options.Bends, BS);
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: %s"), *BS.ToString());
	}
	if (Options.Grades.bEnabled)
	{
		FHtsGradeStats GS;
		HtsNetworkOps::RelaxGrades(Cur, Options.Grades, GS);
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: %s"), *GS.ToString());
	}
	if (Options.Stack.bEnabled)
	{
		// a deck splits its road: the pieces that are left between decks can lie over another road as a whole, so the pass repeats until it finds nothing new (the acceptance test N14 asks for exactly that)
		int32 DecksAll = 0;
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			FHtsRoadNetwork Next;
			FHtsStackStats SS;
			FHtsStackOptions StackOpt = Options.Stack;
			if (Pass > 0) { StackOpt.MinDeckM = FMath::Min(StackOpt.MinDeckM, 8.0); StackOpt.PadM = FMath::Min(StackOpt.PadM, 4.0); }     // what is left of a road between two decks is part of the same viaduct, however short
			HtsNetworkOps::MarkStackedLegs(Cur, StackOpt, Next, SS);
			DecksAll += SS.Decks;
			Cur = MoveTemp(Next);
			if (SS.Decks == 0 && SS.TailsCut == 0) break;
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);          // the new nodes where a deck starts and ends get their junction records
			Cur = MoveTemp(Rep);
		}
		if (Stats) Stats->StackDecks = DecksAll;
		Report(TEXT("stacked legs"), Cur);
	}
	if (Options.Cross.bEnabled)
	{
		const int32 Cr = HtsNetworkOps::SplitCrossings(Cur, Options.Cross);
		if (Stats) Stats->Crossings = Cr;
		if (Cr > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);          // the node of every crossing gets its junction record
			Cur = MoveTemp(Rep);
			Report(TEXT("crossings"), Cur);
		}
	}
	if (Options.Water && (Options.Water->Rivers.Num() > 0 || Options.Water->Lakes.Num() > 0))
	{
		const int32 D = HtsNetworkOps::MarkWaterCrossings(Cur, *Options.Water);
		if (Stats) Stats->WaterDecks = D;
		if (D > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);          // the new nodes where a deck starts and ends get their junction records
			Cur = MoveTemp(Rep);
			Report(TEXT("water crossings"), Cur);
		}
	}
	if (Options.OsmBridges.bEnabled && Options.Water && Options.Water->OsmBridges.Num() > 0)
	{
		FHtsOsmBridgeStats OS;
		const int32 D = HtsNetworkOps::MarkOsmBridges(Cur, *Options.Water, Options.OsmBridges, OS);
		if (Stats) { Stats->OsmDecks = D; Stats->Osm = OS; }
		if (D > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);          // the new nodes where a deck starts and ends get their junction records
			Cur = MoveTemp(Rep);
			Report(TEXT("OSM bridges"), Cur);
		}
	}
	if (Options.OsmTunnels.bEnabled && Options.Water && Options.Water->OsmTunnels.Num() > 0)
	{
		// the real tunnels (the data stage dropped their flag): a hill over the road makes the stretch a tunnel, the road ends in portals
		FHtsOsmBridgeStats OT;
		const int32 D = HtsNetworkOps::MarkOsmTunnels(Cur, *Options.Water, Options.Link.Ground, Options.OsmTunnels, OT);
		if (Stats) { Stats->OsmTunnelsMade += D; Stats->OsmTunnelStats = OT; }
		if (D > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);          // the nodes of the portals get their junction records
			Cur = MoveTemp(Rep);
			Report(TEXT("OSM tunnels"), Cur);
		}
	}
	if (Options.Link.bEnabled && Options.Link.bDeckEnds)
	{
		// the decks that the stacking, the water crossings and the OSM bridges made can end in the open (the road beyond them is a gap of the data): like the ends of the data they look for the road beyond
		// them first; a link that would cross another road is refused at any height (nothing follows that could make a deck of it)
		FHtsLinkOptions Late = Options.Link;
		Late.bOnlyDecks = true;
		Late.bRefuseAnyCrossing = true;
		Late.Water = Options.Water;
		FHtsRoadNetwork Next;
		FHtsLinkStats LS;
		HtsNetworkOps::LinkFreeEnds(Cur, Late, Next, LS);
		if (LS.DeckLinked > 0)
		{
			if (Stats) { Stats->Link.DeckLinked += LS.DeckLinked; Stats->Link.Linked += LS.Linked; Stats->Link.Metres += LS.Metres; Stats->Linked = Stats->Link.Linked; }
			Cur = MoveTemp(Next);
			Report(TEXT("links of the new decks"), Cur);
			Topology();
		}
	}
	if (Options.DeckEnds.bEnabled)
	{
		// the decks that the stacking and the water crossings made can hang at a free end (the road beyond them is missing in the data): nothing is removed (producer, 2026-10-23), the deck gets a road beyond it
		FHtsDeckEndOptions DE = Options.DeckEnds;
		DE.Ground = Options.Link.Ground;
		FHtsDeckEndStats DS;
		if (HtsNetworkOps::ExtendDeckEnds(Cur, DE, DS) > 0)
		{
			if (Stats) Stats->DeckEndsExtended += DS.Extended;
			Topology();
			Report(TEXT("roads beyond the deck ends"), Cur);
		}
	}
	{
		// the last word on the pieces the lane graph cannot use: roads too short between their pads, then the loops that the merging left (and the decks of the water and bridge stages made)
		CollapseGaps();
		DropLoops();
	}
	if (Options.Destinations && Options.bLateLinks)
	{
		// roads that go nowhere (producer: "many roads go till the end and then they go nowhere"): what still has a free end outside every destination looks for a road once more (farther, steeper,
		// no crossings, no water); what cannot join one is removed when it is short enough (pass by pass, what hangs on it goes with it); an end inside a destination is a real dead end and stays
		for (int32 Round = 0; Round < 3; ++Round)
		{
			int32 Changed = 0;
			{
				FHtsLinkOptions L = Options.Link;
				L.bDeckEnds = false; L.bOnlyDecks = false; L.bRefuseAnyCrossing = true; L.Water = Options.Water; L.SkipDestinations = Options.Destinations; L.Passes = 2;
				for (int32 c = 0; c < 6; ++c) { L.ReachM[c] = FMath::Max(L.ReachM[c], Options.LateReachM[c]); L.MaxGrade[c] = FMath::Max(L.MaxGrade[c], Options.LateGrade[c]); }
				FHtsRoadNetwork Next;
				FHtsLinkStats LS;
				HtsNetworkOps::LinkFreeEnds(Cur, L, Next, LS);
				if (LS.Linked > 0)
				{
					if (Stats) { Stats->LateLinked += LS.Linked; Stats->Link.Linked += LS.Linked; Stats->Link.Metres += LS.Metres; Stats->Linked = Stats->Link.Linked; }
					Cur = MoveTemp(Next);
					Changed += LS.Linked;
					Report(TEXT("late links"), Cur);
					Topology();
				}
			}
			{
				FHtsStubOptions Lost = Options.Stubs;
				Lost.Keep = Options.Destinations; Lost.Passes = 12;
				FHtsRoadNetwork Next;
				FHtsStubStats SS;
				HtsNetworkOps::DropDeadEndStubs(Cur, Lost, Next, SS);
				if (SS.Roads > 0)
				{
					if (Stats) { Stats->StubsDropped += SS.Roads; Stats->LostDropped += SS.LostRoads; Stats->LostMetres += SS.LostMetres; }
					Cur = MoveTemp(Next);
					Changed += SS.Roads;
					Report(TEXT("roads that led nowhere"), Cur);
					Topology();
					if (Options.Merge.bEnabled)
					{
						FHtsRoadNetwork Mg;
						FHtsMergeStats MS;
						HtsNetworkOps::MergeThroughNodes(Cur, Options.Merge, Mg, MS);
						if (Stats) { Stats->BendsMerged += MS.Merged; Stats->Fillets += MS.Fillets; }
						Cur = MoveTemp(Mg);
					}
				}
			}
			if (Options.Water && (Options.Water->Rivers.Num() > 0 || Options.Water->Lakes.Num() > 0))
			{
				// what the pruning and the links changed may run through water without a deck (a road whose bridge was removed as a bridge to nowhere, then joined across): the deck goes back
				const int32 D = HtsNetworkOps::MarkWaterCrossings(Cur, *Options.Water);
				if (D > 0)
				{
					if (Stats) Stats->WaterDecks += D;
					Changed += D;
					FHtsRoadNetwork Rep;
					FHtsTopologyStats TS;
					HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);
					Cur = MoveTemp(Rep);
					Report(TEXT("water crossings (after the pruning)"), Cur);
				}
			}
			if (Options.DeckEnds.bEnabled)
			{
				FHtsDeckEndOptions DE = Options.DeckEnds;
				DE.Ground = Options.Link.Ground;
				FHtsDeckEndStats DS;
				const int32 Ext = HtsNetworkOps::ExtendDeckEnds(Cur, DE, DS);
				if (Ext > 0) { if (Stats) Stats->DeckEndsExtended += Ext; Changed += Ext; Topology(); Report(TEXT("roads beyond the deck ends (after the links)"), Cur); }
			}
			if (Changed == 0) break;
		}
	}
	if (Options.JointGaps.bEnabled && HtsNetworkOps::BridgeJointGaps(Cur, Options.JointGaps) > 0)
	{
		Topology();
		// the new roads are ordinary roads: they cross other roads, rivers and OSM bridges like any, and the stages that handle that run once more
		auto Rep = [&]() { FHtsRoadNetwork R2; FHtsTopologyStats T2; HtsNetworkOps::RepairTopology(Cur, Options.Topology, R2, T2); Cur = MoveTemp(R2); };
		if (Options.Cross.bEnabled && HtsNetworkOps::SplitCrossings(Cur, Options.Cross) > 0) Rep();
		if (Options.Water && (Options.Water->Rivers.Num() > 0 || Options.Water->Lakes.Num() > 0) && HtsNetworkOps::MarkWaterCrossings(Cur, *Options.Water) > 0) Rep();
		if (Options.OsmBridges.bEnabled && Options.Water && Options.Water->OsmBridges.Num() > 0)
		{
			FHtsOsmBridgeStats OS2;
			if (HtsNetworkOps::MarkOsmBridges(Cur, *Options.Water, Options.OsmBridges, OS2) > 0) Rep();
		}
		if (Options.OsmTunnels.bEnabled && Options.Water && Options.Water->OsmTunnels.Num() > 0)
		{
			FHtsOsmBridgeStats OT2;
			if (HtsNetworkOps::MarkOsmTunnels(Cur, *Options.Water, Options.Link.Ground, Options.OsmTunnels, OT2) > 0) Rep();
		}
		if (Options.Stack.bEnabled)
		{
			FHtsRoadNetwork Next;
			FHtsStackStats SS;
			HtsNetworkOps::MarkStackedLegs(Cur, Options.Stack, Next, SS);
			Cur = MoveTemp(Next);
			if (SS.Decks > 0) Rep();
		}
		Report(TEXT("joint gap roads"), Cur);
	}
	if (Options.Restore.bEnabled && Options.Restore.Skeleton && RestoreStep() > 0)
	{
		// the restoration a second time: the stacking of hairpin legs whose levels do not meet, the crossings, the decks and the late links cut main roads that the first call had joined (NH03 at a hairpin: a viaduct
		// that ends in the open, 262 km round); the new roads are ordinary roads, they get their grades and cross other roads, rivers and bridges like any, and the steps that handle that run once more
		auto Rep = [&]() { FHtsRoadNetwork R2; FHtsTopologyStats T2; HtsNetworkOps::RepairTopology(Cur, Options.Topology, R2, T2); Cur = MoveTemp(R2); };
		if (Options.Grades.bEnabled) { FHtsGradeStats GS; HtsNetworkOps::RelaxGrades(Cur, Options.Grades, GS); }
		if (Options.Cross.bEnabled && HtsNetworkOps::SplitCrossings(Cur, Options.Cross) > 0) Rep();
		if (Options.Water && (Options.Water->Rivers.Num() > 0 || Options.Water->Lakes.Num() > 0) && HtsNetworkOps::MarkWaterCrossings(Cur, *Options.Water) > 0) Rep();
		if (Options.Stack.bEnabled)
		{
			FHtsRoadNetwork Next;
			FHtsStackStats SS;
			HtsNetworkOps::MarkStackedLegs(Cur, Options.Stack, Next, SS);
			Cur = MoveTemp(Next);
			if (SS.Decks > 0) Rep();
		}
		Report(TEXT("restored roads (second call)"), Cur);
	}
	if (Options.Switchbacks.bEnabled)
	{
		// highways too short for their drop get a zigzag, after the restoration (its stretches of the skeleton run straight down the slope: SH 10 above Haldwani, 22 % over 220 m) and the first opener, before the
		// late bend opener (it rounds what is left of the corners where a zigzag joins a winding road; the zigzag's own 14 m bends are over its target) and the grade solve (which lays the heights over the longer road)
		FHtsSwitchbackOptions SO = Options.Switchbacks;
		SO.EdgeLo = Options.Sanity.MinXY; SO.EdgeHi = Options.Sanity.MaxXY;
		FHtsSwitchbackStats SS;
		const int32 Made = HtsSwitchbacks::Lengthen(Cur, SO, SS);
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: %s"), *SS.ToString());
		for (int32 i = 0; i < SS.NoRoomAt.Num(); ++i) UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: switchbacks: no room on road %d at (%.1f, %.1f, %.1f)"), SS.NoRoomUid[i], SS.NoRoomAt[i].X, SS.NoRoomAt[i].Y, SS.NoRoomAt[i].Z);
		if (Stats) Stats->SwitchbacksMade = Made;
	}
	if (Options.Bends.bEnabled)
	{
		// the opener a second time, after the late steps: the roads that the restoration added and the roads that stacking, crossings and joint gaps changed after the first call were never opened (register row I117;
		// 160 of 513 bends under the class radius lay on restored roads); roads that are fine are not touched, the crossing check of the opener is the same
		FHtsBendStats BS2;
		HtsNetworkOps::OpenBends(Cur, Options.Bends, BS2);
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: late %s"), *BS2.ToString());
	}
	if (Options.Clearance.bEnabled)
	{
		FHtsClearanceStats CS;
		HtsNetworkOps::LiftDecksOverRoads(Cur, Options.Clearance, CS);
		if (Stats) Stats->ClearanceLifts = CS.Decks;
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: clearance: %s"), *CS.ToString());
	}
	{
		const int32 NR2 = HtsNetworkOps::ReconcileStructureHeights(Cur);
		if (Stats) Stats->StructureRamps = NR2;
	}
	{
		// the passes (links, turning areas, snaps) can leave a point a few decimetres outside the landscape that the sanitizing step cut the data to: it is moved onto the border (acceptance N17)
		const double Lo = Options.Sanity.MinXY, Hi = Options.Sanity.MaxXY;
		int32 Moved = 0;
		if (Lo > -1.0e29 && Hi < 1.0e29)
		{
			for (FHtsRoad& R : Cur.Roads)
			{
				bool bTouched = false;
				for (FVector3d& P : R.Pts)
				{
					const double X = FMath::Clamp(P.X, Lo, Hi), Y = FMath::Clamp(P.Y, Lo, Hi);
					if (X != P.X || Y != P.Y) { P.X = X; P.Y = Y; bTouched = true; ++Moved; }
				}
				if (bTouched) { for (int32 i = R.Pts.Num() - 1; i > 0; --i) { if (FVector2d::DistSquared(HtsXy(R.Pts[i]), HtsXy(R.Pts[i - 1])) < 1e-8) R.Pts.RemoveAt(i); } }
			}
			for (FHtsJunction& J : Cur.Junctions) { J.X = FMath::Clamp(J.X, Lo, Hi); J.Y = FMath::Clamp(J.Y, Lo, Hi); }
		}
		if (Moved > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("network: %d points outside the landscape moved onto its border"), Moved);
	}
	{
		const int32 NM = HtsNetworkOps::DropMicroRoads(Cur);
		if (NM > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("network: %d roads without a course or shorter than 1 m dropped"), NM);
	}
	if (Options.NetGrades.bEnabled)
	{
		// the grades of the whole network at once, LAST: a road alone with both ends fixed could not get under the limit (the 27 % ramp between two switchback nodes below Nainital); every stage
		// before decides on heights (links, stacking, crossings, the clearance lift), so the solve comes after them all (run earlier, one village road of the data was lost: N40 +18 m)
		FHtsNetGradeStats NG;
		HtsGrades::SolveNetwork(Cur, Options.NetGrades, NG);
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: %s"), *NG.ToString());
	}
	if (Options.CloseLinks.bEnabled)
	{
		// what the solve could not bring under a laden truck's climb on a link the generator made is closed, after the solve (it decides the last heights)
		TArray<FHtsClosedLink> Closed;
		HtsGrades::CloseSteepLinks(Cur, Options.CloseLinks, Closed);
		for (const FHtsClosedLink& L : Closed)
			UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: closed link %d (class %d) from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f), %.0f m, steepest %.1f %% at (%.1f, %.1f)%s"), L.Uid, L.Cls, L.A.X, L.A.Y, L.A.Z, L.B.X, L.B.Y, L.B.Z,
				L.LengthM, 100.0 * L.Grade, L.At.X, L.At.Y, L.Link >= 0 ? *FString::Printf(TEXT(", a piece of link %d"), L.Link) : TEXT(""));
		int32 Made = 0, DataSteep = 0;
		double DataSteepM = 0.0;
		for (const FHtsRoad& R : Cur.Roads)
		{
			Made += R.bMade ? 1 : 0;
			if (!R.bMade && HtsGrades::SteepestSustained(R, Options.CloseLinks.WindowM) > Options.CloseLinks.MaxGrade) { ++DataSteep; DataSteepM += R.Length(); }
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: closed links: %d roads closed to vehicles (made links steeper than %.0f %% over %.0f m, of %d made roads); %d roads of the data (%.1f km) are that steep somewhere and stay open (report only, D-GRD1)"),
			Closed.Num(), 100.0 * Options.CloseLinks.MaxGrade, Options.CloseLinks.WindowM, Made, DataSteep, DataSteepM / 1000.0);
		const int32 Turns = HtsGrades::TurnBeforeClosedLinks(Cur);                 // an open road that went on as a closed one ends at the barrier: its turning area (T06)
		if (Turns > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: closed links: %d open roads end at a closed one and get a turning area"), Turns);
		if (Stats) Stats->ClosedLinks = MoveTemp(Closed);
	}
	if (Options.bApexes)
	{
		// last: the courses and heights are final here; the apex is a rule in plan around the turn, so the strips, the carve and the furniture all read the same widening
		Cur.Reindex();
		const int32 Widened = HtsHairpins::WidenApexes(Cur, Options.Hairpins);
		UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: hairpins: %d apexes widened on the outer side for the truck's swept path (up to %.1f m, %.1f m on numbered roads)"), Widened, Options.Hairpins.MaxApexM, Options.Hairpins.ApexCap(0));
		if (Stats) Stats->ApexesWidened = Widened;
	}
	Out = MoveTemp(Cur);
	Out.Reindex();
}

int32 FHtsRoadMesher::FlagSpanPads(const FHtsRoadNetwork& Net, TArray<FHtsPadHull>& Hulls)
{
	struct FS { float X, Y, Z, Half; int32 Uid; };
	TArray<FS> S;
	for (const FHtsRoad& R : Net.Roads)
	{
		const double Half = 0.5 * R.Width + (R.ShoulderM >= 0.0 ? R.ShoulderM : FHtsRoadClasses::Get(R.Cls).Shoulder);
		double Acc = 0.0, Next = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			while (Next <= Acc + L && L > 1e-6)
			{
				const FVector3d Q = A + (B - A) * ((Next - Acc) / L);
				S.Add({ static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Half), R.Uid });
				Next += 2.0;
			}
			Acc += L;
		}
	}
	const double GS = 12.0;
	TMap<uint64, TArray<int32>> Grid;
	auto Key = [](int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); };
	for (int32 i = 0; i < S.Num(); ++i) Grid.FindOrAdd(Key(FMath::FloorToInt(S[i].X / GS), FMath::FloorToInt(S[i].Y / GS))).Add(i);
	int32 Flagged = 0;
	for (FHtsPadHull& H : Hulls)
	{
		H.bSpan = false;
		if (!H.bDeckArm || H.Pts.Num() < 3) continue;
		double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
		for (const FVector2d& P : H.Pts) { X0 = FMath::Min(X0, P.X); Y0 = FMath::Min(Y0, P.Y); X1 = FMath::Max(X1, P.X); Y1 = FMath::Max(Y1, P.Y); }
		const double Reach = 26.0;
		const int32 Gx0 = FMath::FloorToInt((X0 - Reach) / GS), Gx1 = FMath::FloorToInt((X1 + Reach) / GS), Gy0 = FMath::FloorToInt((Y0 - Reach) / GS), Gy1 = FMath::FloorToInt((Y1 + Reach) / GS);
		auto DistToHull = [&H](const FVector2d& Q) -> double
		{
			double Best = 1e30; bool bIn = true;
			for (int32 i = 0; i < H.Pts.Num(); ++i)
			{
				const FVector2d A = H.Pts[i], B = H.Pts[(i + 1) % H.Pts.Num()];
				const FVector2d E = B - A;
				const double L2 = E.X * E.X + E.Y * E.Y;
				const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(Q - A, E) / L2, 0.0, 1.0);
				Best = FMath::Min(Best, FVector2d::Distance(Q, A + E * T));
				if (E.X * (Q.Y - A.Y) - E.Y * (Q.X - A.X) < 0.0) bIn = false;
			}
			return bIn ? 0.0 : Best;
		};
		bool bHit = false;
		for (int32 Gx = Gx0; Gx <= Gx1 && !bHit; ++Gx) for (int32 Gy = Gy0; Gy <= Gy1 && !bHit; ++Gy)
		{
			const TArray<int32>* L = Grid.Find(Key(Gx, Gy));
			if (!L) continue;
			for (int32 si : *L)
			{
				const FS& B = S[si];
				const double Dz = H.Z - B.Z;
				if (Dz < 3.0 || H.ArmUids.Contains(B.Uid)) continue;
				if (DistToHull(FVector2d(B.X, B.Y)) < 0.8 * Dz + B.Half + 2.0) { bHit = true; break; }
			}
		}
		if (bHit) { H.bSpan = true; ++Flagged; }
	}
	return Flagged;
}

double FHtsRoadMesher::DeckLineMaxTurnDeg(const FHtsMesherOptions& Options, double LengthM, double Hw)
{
	const double Blend = FMath::Max(1.0, FMath::Min(5.0, LengthM / 3.0));      // FHtsStrip::SetEndTangent's own blend
	const double FoldDeg = FMath::RadiansToDegrees(0.8 * Blend / FMath::Max(Hw, 0.5));
	return FMath::Min(FoldDeg, Options.DeckLineMaxBendDeg);
}

bool FHtsRoadMesher::Build(const FHtsRoadNetwork& NetIn, const FHtsGeoRef& Geo, const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& Stats, FHtsRoadNetwork* OutPrepared, TArray<FHtsPadHull>* OutPadHulls, FHtsMeshedStrips* OutStrips)
{
	const double T0 = FPlatformTime::Seconds();
	Stats = FHtsMesherStats();
	// network preparation: duplicates, nodes, micro roads, short connectors, plain bends
	FHtsRoadNetwork Prepared;
	if (Options.bSkipPreparation) { Prepared = NetIn; Prepared.Reindex(); }
	else PrepareNetwork(NetIn, Options, Prepared, &Stats);
	const FHtsRoadNetwork& Net = Prepared;
	if (OutPrepared) *OutPrepared = Prepared;
	TMap<TPair<int32, int32>, double> Trims;
	ComputeTrims(Net, Options, Trims);

	// ---- courses (trimmed where an arm is cut back) and strips
	const int32 NR = Net.Roads.Num();
	TArray<TArray<FVector3d>> Courses;
	Courses.SetNum(NR);
	TArray<double> CutStart, CutEnd;
	CutStart.Init(0.0, NR); CutEnd.Init(0.0, NR);
	TMap<TPair<int32, int32>, int32> SidePad;
	for (int32 ji = 0; ji < Net.Junctions.Num(); ++ji) for (const FHtsJunctionArm& A : Net.Junctions[ji].Arms) SidePad.Add(TPair<int32, int32>(A.Uid, A.Side), ji);
	for (int32 i = 0; i < NR; ++i)
	{
		const FHtsRoad& R = Net.Roads[i];
		if (R.Pts.Num() < 2 || R.Length() < 1.0) continue;
		{
			const int32* Pa = SidePad.Find(TPair<int32, int32>(R.Uid, 0));
			const int32* Pb = SidePad.Find(TPair<int32, int32>(R.Uid, 1));
			if (Pa && Pb && *Pa == *Pb && R.Length() < (R.Cls <= 2 ? Options.LoopMainMaxM : Options.LoopMaxM)) { ++Stats.Loops; continue; }
		}                      // a zero-length piece of the data is no road
		const double* A = Trims.Find(TPair<int32, int32>(R.Uid, 0));
		const double* B = Trims.Find(TPair<int32, int32>(R.Uid, 1));
		double Cs = 0.0, Ce = 0.0;
		if ((A || B) && TrimCourse(R.Pts, A ? *A : 0.0, B ? *B : 0.0, Courses[i], Cs, Ce))
		{
			CutStart[i] = Cs; CutEnd[i] = Ce;
			Stats.Trimmed += (Cs > 0.0) + (Ce > 0.0);
			Stats.TrimmedMetres += Cs + Ce;
		}
		else
		{
			Courses[i] = R.Pts;
		}
	}
	TArray<FHtsStrip> Strips;
	Strips.SetNum(NR);
	ParallelFor(NR, [&](int32 i)
	{
		if (Courses[i].Num() >= 2) { Strips[i].Init(Net.Roads[i], Courses[i], i, Options.bCondition); Strips[i].VergeBandM = Options.VergeBandM; Strips[i].VergeBankH = Options.VergeBankH; if (!Net.Roads[i].bBridge && !Net.Roads[i].bTunnel && !Net.Roads[i].bDual) Strips[i].PassM = Options.Widen.TwoTrucksM(); }
	});
	// the ends of the roads that run into a tunnel portal: the hill face leans over their last metres, the ground check leaves them out
	for (const FHtsJunction& Jn : Net.Junctions)
	{
		bool bTun = false;
		for (const FHtsJunctionArm& A : Jn.Arms) { const int32 Ri = Net.FindRoad(A.Uid); if (Ri != INDEX_NONE && Net.Roads[Ri].bTunnel) bTun = true; }
		if (!bTun || Jn.Arms.Num() > 2) continue;
		for (const FHtsJunctionArm& A : Jn.Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || Net.Roads[Ri].bTunnel) continue;
			if (A.Side == 0) Strips[Ri].PortalSkipStart = 8.0; else Strips[Ri].PortalSkipEnd = 8.0;
		}
	}

	// ---- joints: exactly two road ends meet (no pad): both take the same cross-section direction and height
	const double G = 32.0;
	TMap<FIntPoint, TArray<FEndRef>> EndGrid;
	for (int32 i = 0; i < NR; ++i)
	{
		if (Strips[i].P.Num() < 2) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			const bool bAtStart = k == 0;
			const FVector3d& P = bAtStart ? Strips[i].P[0] : Strips[i].P.Last();
			EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add({ i, bAtStart, HtsXy(P) });
		}
	}
	TArray<TTuple<int32, bool, int32, bool, FVector2d>> Corners;
	for (int32 i = 0; i < NR; ++i)
	{
		FHtsStrip& St = Strips[i];
		if (St.P.Num() < 2) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			const bool bAtStart = k == 0;
			const FVector3d& P = bAtStart ? St.P[0] : St.P.Last();
			const int32 Gi = FMath::FloorToInt(P.X / G), Gj = FMath::FloorToInt(P.Y / G);
			TArray<FEndRef, TInlineAllocator<4>> Other;
			for (int32 di = -1; di <= 1; ++di) for (int32 dj = -1; dj <= 1; ++dj)
			{
				const TArray<FEndRef>* Cell = EndGrid.Find(FIntPoint(Gi + di, Gj + dj));
				if (!Cell) continue;
				for (const FEndRef& E : *Cell) { if (E.Strip != i && FVector2d::Distance(HtsXy(P), E.Pos) <= 1.5) Other.Add(E); }
			}
			if (Other.Num() != 1 || i > Other[0].Strip) continue;
			FHtsStrip& O = Strips[Other[0].Strip];
			const bool bA2 = Other[0].bAtStart;
			const FVector2d IntoA = bAtStart ? -St.T[0] : St.T.Last();
			const FVector2d IntoB = bA2 ? -O.T[0] : O.T.Last();
			FVector2d Tt = IntoA - IntoB;
			const double NT = Tt.Size();
			if (NT < 0.5) { Corners.Add(MakeTuple(i, bAtStart, Other[0].Strip, bA2, HtsXy(P))); continue; }       // a hairpin: the two roads turn back on each other
			Tt /= NT;
			const bool bMitre = FVector2d::DotProduct(Tt, IntoA) > 0.5;      // the bisector within 60 deg of both roads: a joint; else a corner. G14h: judged BEFORE the deck line replaces Tt
			                                                                     // (judged after it, a deck / road bend over 60 deg read as a corner when the road strip came first: the two overruns of template #9)
			bool bPadHere = false;
			if (Options.bDeckLineJoints && St.bBridge != O.bBridge && !Net.Roads[i].bTunnel && !Net.Roads[Other[0].Strip].bTunnel)
			{
				// G14 (corridor): the deck keeps its line; the plain road's end is cut on the deck's own start / end line, where the kit's abutment stands, as long as the bend stays under about 45 deg
				// (a sharper joint keeps the bisector: the road's end cross-section would stretch by 1 / cos). IntoA runs along this strip into the node, -IntoB along the other out of it, the same sense.
				const bool bDeckA = St.bBridge;
				const FVector2d Td = bDeckA ? IntoA : -IntoB;          // the deck's direction through the node
				// G14g: one decision, the network's (HtsCorridorRoads::ToNetwork): a joint too sharp for the rule is a bDeckPad junction here, keeps the bisector and gets a pad cut on the deck line;
				// every other deck / road joint takes the deck line (this strip is already cut back, so a limit from its own length would disagree with the network's)
				for (const FHtsJunction& Jn : Net.Junctions) if (Jn.bDeckPad && FVector2d::Distance(FVector2d(Jn.X, Jn.Y), HtsXy(P)) <= 1.5) { bPadHere = true; break; }
				if (!bPadHere) Tt = Td;
			}
			if (bPadHere) continue;      // G14l: a deck pad ends both strips square on their own tangents: the deck's at the node (no cut-back), the road's at its cut-back under the pad; the bisector or a corner piece reached the road's end over the deck (B4, 1.31 m)
			if (bMitre)
			{
				St.SetEndTangent(bAtStart, bAtStart ? -Tt : Tt);
				O.SetEndTangent(bA2, bA2 ? Tt : -Tt);
				const double Za = bAtStart ? St.P[0].Z : St.P.Last().Z;
				const double Zb = bA2 ? O.P[0].Z : O.P.Last().Z;
				if (FMath::Abs(Za - Zb) > 0.02 && FMath::Abs(Za - Zb) < 4.0 && !(St.bBridge || O.bBridge || Net.Roads[i].bTunnel || Net.Roads[Other[0].Strip].bTunnel))
				{
					const double Zj = 0.5 * (Za + Zb);
					St.PinZ(bAtStart, Zj); O.PinZ(bA2, Zj);
				}
				++Stats.JointsSquared;
			}
			else
			{
				Corners.Add(MakeTuple(i, bAtStart, Other[0].Strip, bA2, HtsXy(P)));
			}
		}
	}
	Stats.CornerJoints = Corners.Num();

	// ---- build the cross-sections and add the surfaces
	ParallelFor(NR, [&](int32 i) { if (Strips[i].P.Num() >= 2) Strips[i].Build(); });
	FHtsGroundCheck GroundCheck;
	for (int32 i = 0; i < NR; ++i)
	{
		if (Strips[i].P.Num() < 2) continue;
		++Stats.Strips;
		Stats.PoorStrips += Strips[i].bPoor ? 1 : 0;
		if (Strips[i].TightM > 0.5)
		{
			const FHtsStrip& Ti = Strips[i];
			int32 K = 0; while (K + 1 < Ti.S.Num() && Ti.S[K] < Ti.TightS) ++K;
			Stats.TightSpots.Add({ Ti.P[K], Net.Roads[i].Uid, Ti.TightRadiusM, Ti.TightM, Ti.Half });
		}
		if (Strips[i].NarrowM > 0.5)
		{
			const FHtsStrip& Sq = Strips[i];
			int32 K = 0; while (K + 1 < Sq.S.Num() && Sq.S[K] < Sq.NarrowS) ++K;
			Stats.NarrowSpots.Add({ Sq.P[K], Net.Roads[i].Uid, Sq.NarrowUseM, Sq.NarrowM, Sq.NarrowRadiusM });
		}
		Stats.StripTris += Strips[i].AddToCells(OutCells, Ground, &GroundCheck);
	}

	Stats.EdgeM = GroundCheck.Edges; Stats.BuriedEdgeM = GroundCheck.BuriedM; Stats.FloatingEdgeM = GroundCheck.FloatingM; Stats.RaisedEdgeM = GroundCheck.RaisedM; Stats.WallEdgeM = GroundCheck.WallM; Stats.GroundSpots = GroundCheck.Worst;

	// ---- junction surfaces (the network's pads, plus a small pad at every sharp corner where two roads meet end to end)
	TSet<uint64> Covered;
	if (Options.bPads)
	{
		TArray<FHtsJunction> Junctions = Net.Junctions;
		const int32 NJ0 = Junctions.Num();
		Junctions.RemoveAll([&](const FHtsJunction& Jn) { return IsStructureJoint(Net, Jn); });
		Stats.StructureJoints = NJ0 - Junctions.Num();
		for (const TTuple<int32, bool, int32, bool, FVector2d>& C : Corners)
		{
			FHtsJunction J;
			J.X = C.Get<4>().X; J.Y = C.Get<4>().Y; J.R = 2.0;
			const FHtsStrip& A = Strips[C.Get<0>()];
			J.Z = C.Get<1>() ? A.P[0].Z : A.P.Last().Z;
			J.Arms.Add({ Net.Roads[C.Get<0>()].Uid, C.Get<1>() ? 0 : 1 });
			J.Arms.Add({ Net.Roads[C.Get<2>()].Uid, C.Get<3>() ? 0 : 1 });
			Junctions.Add(J);
		}
		// dead ends: a road that stops in the open (no pad, no other road end within 1.5 m) gets a turning area, a pad with one arm whose disc starts just before the end row
		if (Options.bDeadEnds)
		{
			for (int32 i = 0; i < NR; ++i)
			{
				const FHtsStrip& St = Strips[i];
				if (St.P.Num() < 2 || St.Length < 6.0 || St.bBridge || Net.Roads[i].bTunnel || !Net.Roads[i].Structure.IsEmpty()) continue;
				for (int32 k = 0; k < 2; ++k)
				{
					const bool bAtStart = k == 0;
					if (SidePad.Contains(TPair<int32, int32>(Net.Roads[i].Uid, bAtStart ? 0 : 1))) continue;
					const FVector3d& P = bAtStart ? St.P[0] : St.P.Last();
					bool bMeets = false;
					const int32 Gi = FMath::FloorToInt(P.X / G), Gj = FMath::FloorToInt(P.Y / G);
					for (int32 di = -1; di <= 1 && !bMeets; ++di) for (int32 dj = -1; dj <= 1 && !bMeets; ++dj)
					{
						const TArray<FEndRef>* Cell = EndGrid.Find(FIntPoint(Gi + di, Gj + dj));
						if (!Cell) continue;
						for (const FEndRef& E : *Cell) { if (E.Strip != i && FVector2d::Distance(HtsXy(P), E.Pos) <= 1.5) { bMeets = true; break; } }
					}
					if (bMeets) continue;
					const FVector2d Tn = bAtStart ? St.T[0] : St.T.Last();
					const FVector2d Out = bAtStart ? -Tn : Tn;
					const double R = FMath::Clamp(St.Half + 1.4, 3.8, 7.0);
					FHtsJunction J;
					J.X = P.X + Out.X * (R - 0.5); J.Y = P.Y + Out.Y * (R - 0.5); J.Z = P.Z;
					J.R = R + 1.0; J.CoreR = R; J.W = 2.0 * St.Half; J.Cls = St.Cls; J.bDeadEnd = true;
					J.Arms.Add({ Net.Roads[i].Uid, bAtStart ? 0 : 1 });
					Junctions.Add(J);
					++Stats.DeadEndPads;
				}
			}
		}
		FHtsPadBuilder::BuildAll(Net, Junctions, Geo, Strips, CutStart, CutEnd, Ground, Options, OutCells, Stats, Covered, OutPadHulls);

		// joints of two roads whose ends lie apart and that no pad took in (the pad reaches 30 m from its centre and fails on a few shapes; the data has gaps of up to 76 m): a straight connector strip
		// between the two ends, of the better class and the wider width, so that no road ends in a hole (acceptance test N22)
		int32 Connectors = 0;
		for (const FHtsJunction& Jn : Net.Junctions)
		{
			if (Jn.Arms.Num() != 2 || Jn.bDeadEnd) continue;
			const int32 Ia = Net.FindRoad(Jn.Arms[0].Uid), Ib = Net.FindRoad(Jn.Arms[1].Uid);
			if (Ia == INDEX_NONE || Ib == INDEX_NONE || Ia == Ib || Strips[Ia].P.Num() < 2 || Strips[Ib].P.Num() < 2) continue;
			if (IsStructureJoint(Net, Jn)) continue;
			const bool bAStart = Jn.Arms[0].Side == 0, bBStart = Jn.Arms[1].Side == 0;
			const uint64 Ka = (static_cast<uint64>(Ia) << 1) | (bAStart ? 1u : 0u), Kb = (static_cast<uint64>(Ib) << 1) | (bBStart ? 1u : 0u);
			if (Covered.Contains(Ka) || Covered.Contains(Kb)) continue;                                       // a pad took the arm in
			const FVector3d Ea = bAStart ? Strips[Ia].P[0] : Strips[Ia].P.Last();
			const FVector3d Eb = bBStart ? Strips[Ib].P[0] : Strips[Ib].P.Last();
			const double Gap = FVector2d::Distance(HtsXy(Ea), HtsXy(Eb));
			if (Gap < 2.5 || Gap > 120.0) continue;
			const FHtsRoad &A = Net.Roads[Ia], &B = Net.Roads[Ib];
			FHtsRoad C;
			C.Uid = -1; C.Cls = FMath::Min(A.Cls, B.Cls); C.Width = FMath::Max(A.Width, B.Width); C.bDual = A.bDual && B.bDual;
			TArray<FVector3d> Course;
			const int32 Ns = FMath::Max(1, FMath::CeilToInt(Gap / 3.0));
			for (int32 k = 0; k <= Ns; ++k) Course.Add(Ea + (Eb - Ea) * (static_cast<double>(k) / Ns));
			C.Pts = Course;
			FHtsStrip Conn;
			Conn.Init(C, Course, NR + Connectors, Options.bCondition); Conn.VergeBandM = Options.VergeBandM; Conn.VergeBankH = Options.VergeBankH;
			if (Conn.P.Num() < 2) continue;
			Conn.Build();
			Stats.StripTris += Conn.AddToCells(OutCells, Ground, &GroundCheck);
			Covered.Add(Ka); Covered.Add(Kb);                                                                  // no cap or tip on the two ends
			++Connectors;
		}
		if (Connectors > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("meshes: %d joints whose ends lie apart and got no junction surface were joined by a connector strip"), Connectors);
	}

	// ---- free ends: not an arm of a built pad and not meeting another road: lanes and tracks narrow to a point, highways get a rounded bulb
	for (int32 i = 0; i < NR; ++i)
	{
		const FHtsStrip& St = Strips[i];
		if (!Options.bFreeEnds || St.P.Num() < 2 || St.Length < 6.0 || St.bBridge || Net.Roads[i].bTunnel) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			const bool bAtStart = k == 0;
			if (Covered.Contains((static_cast<uint64>(i) << 1) | (bAtStart ? 1u : 0u))) continue;
			const FVector3d& P = bAtStart ? St.P[0] : St.P.Last();
			bool bMeets = false;
			const int32 Gi = FMath::FloorToInt(P.X / G), Gj = FMath::FloorToInt(P.Y / G);
			for (int32 di = -1; di <= 1 && !bMeets; ++di) for (int32 dj = -1; dj <= 1 && !bMeets; ++dj)
			{
				const TArray<FEndRef>* Cell = EndGrid.Find(FIntPoint(Gi + di, Gj + dj));
				if (!Cell) continue;
				for (const FEndRef& E : *Cell) { if (E.Strip != i && FVector2d::Distance(HtsXy(P), E.Pos) <= 1.5) { bMeets = true; break; } }
			}
			if (bMeets) continue;
			const int32 T = St.Cls >= 3 ? HtsRoadEnds::AddTip(OutCells, St, bAtStart, Ground) : HtsRoadEnds::AddCap(OutCells, St, bAtStart, Ground);
			++Stats.Tips; Stats.TipTris += T;
			Stats.TipSpots.Add(P); Stats.TipRoads.Add(Net.Roads[i].Uid);
		}
	}
	// ---- bridges and tunnels
	if (Options.bStructures)
	{
		FHtsStructures Structures;
		Structures.BuildPierBlock(Strips);
		TSet<int64> ContinuedEnds;                                       // (uid, side) of a deck end at a node where another deck goes on at the same height: no abutment there (the deck is high over the ground, and whatever road lies under the node would be walled in)
		for (const FHtsJunction& Jn : Net.Junctions)
		{
			TArray<TPair<int64, double>, TInlineAllocator<6>> DeckArms;
			for (const FHtsJunctionArm& A : Jn.Arms)
			{
				const int32 Ri = Net.FindRoad(A.Uid);
				if (Ri == INDEX_NONE || !Net.Roads[Ri].bBridge || Net.Roads[Ri].bTunnel || Net.Roads[Ri].Pts.Num() < 2) continue;
				DeckArms.Add(TPair<int64, double>(static_cast<int64>(A.Uid) * 2 + A.Side, A.Side == 0 ? Net.Roads[Ri].Pts[0].Z : Net.Roads[Ri].Pts.Last().Z));
			}
			if (DeckArms.Num() < 2) continue;
			for (const TPair<int64, double>& D : DeckArms)
			{
				for (const TPair<int64, double>& O : DeckArms) { if (O.Key != D.Key && FMath::Abs(O.Value - D.Value) <= 0.6) { ContinuedEnds.Add(D.Key); break; } }
			}
		}
		TSet<int64> ArmedEnds;                                       // (uid, side) of every arm of a junction of two or more: a tunnel end that is none of them has no road leading out of it
		for (const FHtsJunction& Jn : Net.Junctions) { if (Jn.Arms.Num() >= 2) for (const FHtsJunctionArm& A : Jn.Arms) ArmedEnds.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
		for (int32 i = 0; i < NR; ++i)
		{
			const FHtsStrip& St = Strips[i];
			if (St.P.Num() < 2) continue;
			if (Net.Roads[i].bTunnel)
			{
				const int64 U2 = static_cast<int64>(Net.Roads[i].Uid) * 2;
				Stats.StructTris += Structures.AddTunnel(OutCells, St, i, Ground, &Stats.Tunnel, !ArmedEnds.Contains(U2), !ArmedEnds.Contains(U2 + 1));
				++Stats.Tunnels;
			}
			else if (Net.Roads[i].bBridge && St.Length > 1.0) { Stats.StructTris += Structures.AddBridge(OutCells, St, i, Ground, ContinuedEnds.Contains(static_cast<int64>(Net.Roads[i].Uid) * 2), ContinuedEnds.Contains(static_cast<int64>(Net.Roads[i].Uid) * 2 + 1)); ++Stats.Bridges; }
		}
	}
	if (OutStrips)
	{
		// the road graph stage (N14) reads the finished strips: it gets them as they are, with the cut-backs (`Road` points into this function's copy of the network, so it is cleared)
		for (FHtsStrip& St : Strips) St.Road = nullptr;
		OutStrips->CutStart = CutStart;
		OutStrips->CutEnd = CutEnd;
		OutStrips->Strips = MoveTemp(Strips);
	}
	Stats.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("meshes: %s"), *Stats.ToString());
	return true;
}
