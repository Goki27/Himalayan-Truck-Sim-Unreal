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
}

FString FHtsMesherStats::ToString() const
{
	return FString::Printf(TEXT("strips %d (%d poor), %d strip tris; pads %d of %d, %d tris (%d retried, %d ear clipped, %d holes plugged); %d free ends linked, %d dead-end pads, %d roads widened, %d stack decks; %d duplicate roads, %d ends joined, %d gaps bridged, %d dead-end spurs removed, %d rounded corners, %d nodes, %d micro roads contracted, %d connector roads dropped, %d bends merged; %d arms cut back (%.0f m); joints %d, corner joints %d; tips %d (%d tris); %d stub loops skipped; bridges %d, tunnels %d (%d tris); %.1f s"),
		Strips, PoorStrips, StripTris, PadsBuilt, Pads, PadTris, PadsRetried, PadsEarClipped, PadHolesPlugged, Linked, DeadEndPads, Widened, StackDecks, Duplicates, Snapped, Bridged, StubsDropped, Fillets, Nodes, Contracted, Collapsed, BendsMerged, Trimmed, TrimmedMetres, JointsSquared, CornerJoints, Tips, TipTris, Loops, Bridges, Tunnels, StructTris, Seconds);
}

void FHtsRoadMesher::ComputeTrims(const FHtsRoadNetwork& Net, const FHtsMesherOptions& Options, TMap<TPair<int32, int32>, double>& OutTrims)
{
	OutTrims.Reset();
	struct FArm { double Ang, H, Dist; int32 Uid, Side; };
	for (const FHtsJunction& J : Net.Junctions)
	{
		TArray<FArm> Arms;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || Net.Roads[Ri].Pts.Num() < 2) continue;
			const FHtsRoad& R = Net.Roads[Ri];
			const FVector3d& E = A.Side == 0 ? R.Pts[0] : R.Pts.Last();
			const FVector2d V(E.X - J.X, E.Y - J.Y);
			double Dist = V.Size();
			if (Dist > Options.PadMaxArmM) continue;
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
					const double Along = FVector2d::DotProduct(FVector2d(J.X, J.Y) - HtsXy(E), U);
					if (Along > 1.0) Dist = -Along;
				}
			}
			Arms.Add({ FMath::Atan2(V.Y, V.X), FHtsRoadClasses::Get(R.Cls).Shoulder + R.Width * 0.5, Dist, A.Uid, A.Side });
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
		for (int32 k = 0; k < N; ++k)
		{
			const double Extra = Need[k] - Arms[k].Dist;
			if (Extra > 0.3) OutTrims.Add(TPair<int32, int32>(Arms[k].Uid, Arms[k].Side), FMath::Min(Extra, Options.ExtraMaxM));
		}
	}
}

void FHtsRoadMesher::PrepareNetwork(const FHtsRoadNetwork& NetIn, const FHtsMesherOptions& Options, FHtsRoadNetwork& Out, FHtsMesherStats* Stats)
{
	FHtsRoadNetwork Cur = NetIn;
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
		Report(TEXT("topology repair"), Cur);
	};
	auto Stubs = [&]()
	{
		if (!Options.Stubs.bEnabled) return;
		FHtsRoadNetwork Next;
		FHtsStubStats SS;
		HtsNetworkOps::DropDeadEndStubs(Cur, Options.Stubs, Next, SS);
		if (Stats) Stats->StubsDropped += SS.Roads;
		Cur = MoveTemp(Next);
		Report(TEXT("dead-end removal"), Cur);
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
	if (Options.Link.bEnabled)
	{
		FHtsRoadNetwork Next;
		FHtsLinkStats LS;
		HtsNetworkOps::LinkFreeEnds(Cur, Options.Link, Next, LS);
		if (Stats) Stats->Linked = LS.Linked;
		Cur = MoveTemp(Next);
		Report(TEXT("free-end links"), Cur);
		Topology();
	}
	Stubs();
	if (Options.Merge.bEnabled)
	{
		FHtsRoadNetwork Next;
		FHtsMergeStats MS;
		HtsNetworkOps::MergeThroughNodes(Cur, Options.Merge, Next, MS);
		if (Stats) { Stats->BendsMerged = MS.Merged; Stats->Fillets = MS.Fillets; }
		Cur = MoveTemp(Next);
		Report(TEXT("bend merge"), Cur);
	}
	if (Options.Stack.bEnabled)
	{
		FHtsRoadNetwork Next;
		FHtsStackStats SS;
		HtsNetworkOps::MarkStackedLegs(Cur, Options.Stack, Next, SS);
		if (Stats) Stats->StackDecks = SS.Decks;
		Cur = MoveTemp(Next);
		if (SS.Decks > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Cur, Options.Topology, Rep, TS);          // the new nodes where a deck starts and ends get their junction records
			Cur = MoveTemp(Rep);
		}
		Report(TEXT("stacked legs"), Cur);
	}
	Out = MoveTemp(Cur);
	Out.Reindex();
}

bool FHtsRoadMesher::Build(const FHtsRoadNetwork& NetIn, const FHtsGeoRef& Geo, const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& Stats, FHtsRoadNetwork* OutPrepared, TArray<FHtsPadHull>* OutPadHulls)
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
		if (Courses[i].Num() >= 2) Strips[i].Init(Net.Roads[i], Courses[i], i, Options.bCondition);
	});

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
			if (FVector2d::DotProduct(Tt, IntoA) > 0.5)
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
		Stats.StripTris += Strips[i].AddToCells(OutCells, Ground, &GroundCheck);
	}

	Stats.EdgeM = GroundCheck.Edges; Stats.BuriedEdgeM = GroundCheck.BuriedM; Stats.FloatingEdgeM = GroundCheck.FloatingM; Stats.GroundSpots = GroundCheck.Worst;

	// ---- junction surfaces (the network's pads, plus a small pad at every sharp corner where two roads meet end to end)
	TSet<uint64> Covered;
	if (Options.bPads)
	{
		TArray<FHtsJunction> Junctions = Net.Junctions;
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
	}

	// ---- free ends: not an arm of a built pad and not meeting another road: lanes and tracks narrow to a point, highways get a rounded bulb
	for (int32 i = 0; i < NR; ++i)
	{
		const FHtsStrip& St = Strips[i];
		if (St.P.Num() < 2 || St.Length < 6.0 || St.bBridge || Net.Roads[i].bTunnel) continue;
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
		}
	}
	// ---- bridges and tunnels
	if (Options.bStructures)
	{
		FHtsStructures Structures;
		Structures.BuildPierBlock(Strips);
		for (int32 i = 0; i < NR; ++i)
		{
			const FHtsStrip& St = Strips[i];
			if (St.P.Num() < 2) continue;
			if (Net.Roads[i].bTunnel) { Stats.StructTris += Structures.AddTunnel(OutCells, St); ++Stats.Tunnels; }
			else if (Net.Roads[i].bBridge && St.Length > 1.0) { Stats.StructTris += Structures.AddBridge(OutCells, St, i, Ground); ++Stats.Bridges; }
		}
	}
	Stats.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("meshes: %s"), *Stats.ToString());
	return true;
}
