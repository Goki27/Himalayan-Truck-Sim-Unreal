// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests): the corridor's roads meet at one height (JoinHeights), and the corridor's road meshes and carved terrain
// (HtsCorridorRoads: the 19:1 mesher and carve reused on the 1:1 square, nothing widened).

namespace
{
	/** A corridor road by hand: OSM vertices (grid x, y), densified to 5 m like the build, every height Z. */
	HtsCorridor::FRoad RdRoad(const TCHAR* Highway, std::initializer_list<int64> Nodes, std::initializer_list<FVector2d> Plan, double Z, bool bBridge = false)
	{
		HtsCorridor::FRoad R;
		R.Highway = Highway; R.bBridge = bBridge;
		R.NodeIds = Nodes;
		TArray<FVector2d> P(Plan), Dense;
		for (const FVector2d& V : P) R.OsmGrid.Add(FVector3d(V.X, V.Y, Z));
		HtsCorridor::Densify(P, 5.0, Dense);
		for (const FVector2d& V : Dense) { R.Centre.Add(FVector3d(V.X, V.Y, Z)); R.DemZ.Add(Z); }
		return R;
	}

	double RdZAt(const HtsCorridor::FRoad& R, double X, double Y)
	{
		for (const FVector3d& P : R.Centre) if (FVector2d(P.X - X, P.Y - Y).Size() < 1e-6) return P.Z;
		return NAN;
	}

	bool RdWriteTile(const FString& Folder, TFunctionRef<int16(int32, int32)> Z)
	{
		const int32 S = FHtsTerrainGen::TileSize;
		TArray<uint8> Raw; Raw.SetNumUninitialized(S * S * 2);
		for (int32 r = 0; r < S; ++r) for (int32 c = 0; c < S; ++c) { const int16 V = Z(r, c); Raw[2 * (r * S + c)] = uint8(uint16(V) >> 8); Raw[2 * (r * S + c) + 1] = uint8(V & 0xff); }
		int32 Size = FCompression::CompressMemoryBound(NAME_Gzip, Raw.Num());
		TArray<uint8> Gz; Gz.SetNumUninitialized(Size);
		if (!FCompression::CompressMemory(NAME_Gzip, Gz.GetData(), Size, Raw.GetData(), Raw.Num())) return false;
		Gz.SetNum(Size);
		IFileManager::Get().MakeDirectory(*Folder, true);
		return FFileHelper::SaveArrayToFile(Gz, *(Folder / TEXT("N29E079.hgt.gz")));
	}
}

void CorridorJoinHeights(FChecks& C)
{
	using namespace HtsCorridor;
	{
		// J1 a track leaves a primary in the middle, 1 m higher in its own smoothed profile (a step small enough for the shortest blend, JoinBlendM)
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2, 3 }, { FVector2d(0, 0), FVector2d(100, 0), FVector2d(200, 0) }, 100.0));
		Cor.Roads.Add(RdRoad(TEXT("track"), { 2, 4 }, { FVector2d(100, 0), FVector2d(100, 100) }, 101.0));
		const double Moved = JoinHeights(Cor);
		C.Near(RdZAt(Cor.Roads[1], 100, 0), 100.0, 1e-9, TEXT("J1 the track takes the primary's height at their shared node"));
		C.Near(RdZAt(Cor.Roads[1], 100, 30), 101.0, 1e-9, TEXT("J1 30 m (JoinBlendM) along the track its own height is back"));
		const double Mid = RdZAt(Cor.Roads[1], 100, 15);
		C.Check(Mid > 100.0 && Mid < 101.0, TEXT("J1 between: a smooth blend"));
		bool bA = true; for (const FVector3d& P : Cor.Roads[0].Centre) bA &= P.Z == 100.0;
		C.Check(bA, TEXT("J1 the primary is not moved"));
		C.Near(Moved, 1.0, 1e-9, TEXT("J1 returns the largest correction"));
		C.Check(Cor.JoinPins == 1 && FMath::IsNearlyEqual(Cor.JoinMaxM, 1.0), TEXT("J1 the corridor records one pin of 1 m"));
	}
	{
		// J2 two primaries end to end: the shorter takes the longer's height
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2 }, { FVector2d(0, 0), FVector2d(50, 0) }, 104.0));
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 2, 3 }, { FVector2d(50, 0), FVector2d(250, 0) }, 100.0));
		JoinHeights(Cor);
		C.Near(RdZAt(Cor.Roads[0], 50, 0), 100.0, 1e-9, TEXT("J2 same class end to end: the shorter road takes the longer one's height"));
		C.Near(RdZAt(Cor.Roads[1], 50, 0), 100.0, 1e-9, TEXT("J2 the longer one stays"));
	}
	{
		// J3 a bridge outranks its approach roads and stays straight
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2 }, { FVector2d(0, 0), FVector2d(200, 0) }, 100.0));
		FRoad B = RdRoad(TEXT("primary"), { 2, 3 }, { FVector2d(200, 0), FVector2d(240, 0) }, 0.0, true);
		for (FVector3d& P : B.Centre) P.Z = 103.0 + 0.1 * (P.X - 200.0);           // a deck from 103 m to 107 m
		Cor.Roads.Add(B);
		JoinHeights(Cor);
		C.Near(RdZAt(Cor.Roads[0], 200, 0), 103.0, 1e-9, TEXT("J3 the approach road takes the deck end's height"));
		bool bStraight = true; for (const FVector3d& P : Cor.Roads[1].Centre) bStraight &= FMath::Abs(P.Z - (103.0 + 0.1 * (P.X - 200.0))) < 1e-9;
		C.Check(bStraight, TEXT("J3 the deck keeps its straight line"));
	}
	{
		// J4 a way that comes back to its own first node (a loop)
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		FRoad L = RdRoad(TEXT("residential"), { 7, 8, 9, 7 }, { FVector2d(0, 0), FVector2d(60, 0), FVector2d(60, 60), FVector2d(0, 0) }, 0.0);
		for (int32 i = 0; i < L.Centre.Num(); ++i) L.Centre[i].Z = 100.0 + 0.05 * i;
		Cor.Roads.Add(L);
		JoinHeights(Cor);
		C.Near(Cor.Roads[0].Centre.Last().Z, Cor.Roads[0].Centre[0].Z, 1e-9, TEXT("J4 a loop's two passes through its node meet at one height"));
		// (found on corridor A, node 3924765674: a 101 m loop whose passes were 0.66 m apart after the join, because the blend of the pinned pass moved the other one too)
		FCorridor Cs; Cs.Spec.StepM = 5.0;
		FRoad Sl = RdRoad(TEXT("residential"), { 7, 8, 9, 7 }, { FVector2d(0, 0), FVector2d(20, 0), FVector2d(20, 20), FVector2d(0, 0) }, 0.0);
		for (int32 i = 0; i < Sl.Centre.Num(); ++i) Sl.Centre[i].Z = 100.0 + 0.7 * i;
		Cs.Roads.Add(Sl);
		JoinHeights(Cs);
		C.Near(Cs.Roads[0].Centre.Last().Z, Cs.Roads[0].Centre[0].Z, 1e-9, TEXT("J4 a short loop with a 10 m difference: both passes meet exactly"));
	}
	{
		// J5 two junctions 20 m apart on one track (closer than two blend lengths): both exact
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2 }, { FVector2d(-100, 0), FVector2d(100, 0) }, 100.0));
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 3, 4 }, { FVector2d(-100, 20), FVector2d(100, 20) }, 102.0));
		Cor.Roads.Add(RdRoad(TEXT("track"), { 5, 6, 7, 8 }, { FVector2d(0, -50), FVector2d(0, 0), FVector2d(0, 20), FVector2d(0, 70) }, 102.5));
		Cor.Roads[0].NodeIds = { 1, 6, 2 }; Cor.Roads[0].OsmGrid.Insert(FVector3d(0, 0, 100), 1);
		Cor.Roads[1].NodeIds = { 3, 7, 4 }; Cor.Roads[1].OsmGrid.Insert(FVector3d(0, 20, 102), 1);
		JoinHeights(Cor);
		C.Near(RdZAt(Cor.Roads[2], 0, 0), 100.0, 1e-9, TEXT("J5 first junction exact"));
		C.Near(RdZAt(Cor.Roads[2], 0, 20), 102.0, 1e-9, TEXT("J5 second junction, 20 m on, exact too"));
		C.Near(RdZAt(Cor.Roads[2], 0, 70), 102.5, 1e-9, TEXT("J5 far end untouched"));
	}
	{
		// J7 a 10 m step: the blend grows so that the correction adds at most JoinMaxAddedGrade to the road's own grade (a 30 m blend would add 50 %)
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2, 3 }, { FVector2d(0, 0), FVector2d(100, 0), FVector2d(200, 0) }, 100.0));
		Cor.Roads.Add(RdRoad(TEXT("track"), { 2, 4 }, { FVector2d(100, 0), FVector2d(100, 500) }, 110.0));
		JoinHeights(Cor);
		double Steep = 0.0;
		const TArray<FVector3d>& P = Cor.Roads[1].Centre;
		for (int32 i = 1; i < P.Num(); ++i) Steep = FMath::Max(Steep, FMath::Abs(P[i].Z - P[i - 1].Z) / FVector2d(P[i].X - P[i - 1].X, P[i].Y - P[i - 1].Y).Size());
		C.Near(RdZAt(Cor.Roads[1], 100, 0), 100.0, 1e-9, TEXT("J7 exact at the node"));
		C.Check(Steep <= JoinMaxAddedGrade + 1e-3, FString::Printf(TEXT("J7 the blend adds at most %.0f %% of grade (got %.1f %%)"), 100.0 * JoinMaxAddedGrade, 100.0 * Steep));
		C.Near(RdZAt(Cor.Roads[1], 100, 300), 110.0, 1e-9, TEXT("J7 beyond 1.5 x 10 m / 5 % = 300 m the track's own height is back"));
		C.Check(Cor.JoinMaxGrade <= JoinMaxAddedGrade + 1e-3 && Cor.JoinMaxGrade > 0.04, FString::Printf(TEXT("J7 the corridor records the steepest added grade (%.3f)"), Cor.JoinMaxGrade));
	}
	{
		// J6 nothing shared: nothing moves
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2 }, { FVector2d(0, 0), FVector2d(50, 0) }, 100.0));
		Cor.Roads.Add(RdRoad(TEXT("track"), { 3, 4 }, { FVector2d(0, 10), FVector2d(50, 10) }, 120.0));
		C.Check(JoinHeights(Cor) == 0.0 && Cor.JoinPins == 0, TEXT("J6 no shared node: no correction"));
	}
}

void CorridorRoads(FChecks& C, const FString& Work)
{
	using namespace HtsCorridor;
	using TP = TPair<FString, FString>;
	// a DEM that rises 3 m per arc second (about 10 %) to the north: an east-west road cuts on its north side and fills on its south side, a road north climbs
	const FString Dem = Work / TEXT("dem_roads");
	C.Check(RdWriteTile(Dem, [](int32 r, int32 c) { return int16(1500 - 3 * (r - 1440)); }), TEXT("R0 relief tile written"));
	FHtsCorridorOsm O; O.South = 29.5; O.West = 79.5; O.North = 29.7; O.East = 79.7;
	auto Node = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& N = O.Nodes.AddDefaulted_GetRef(); N.Id = Id; N.Lat = La; N.Lon = Lo; };
	auto Way = [&](int64 Id, TArray<int64> Refs, std::initializer_list<TP> Tags) { FHtsOsmWayRec& W = O.Ways.AddDefaulted_GetRef(); W.Id = Id; W.Refs = Refs; for (const TP& T : Tags) { W.Tags.Keys.Add(T.Key); W.Tags.Values.Add(T.Value); } };
	Node(1, 29.60, 79.60); Node(2, 29.60, 79.605); Node(3, 29.60, 79.61); Node(4, 29.603, 79.605);
	Way(10, { 1, 2, 3 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	Way(11, { 2, 4 }, { TP(TEXT("highway"), TEXT("track")) });
	FSpec Spec; Spec.Name = TEXT("roads"); Spec.Waypoints = { FVector2d(29.60, 79.60), FVector2d(29.60, 79.61) };
	FCorridor Cor; FString Err;
	if (!Build(O, Dem, Spec, Cor, Err)) { C.Check(false, FString::Printf(TEXT("R0 corridor for the road test (%s)"), *Err)); return; }
	FHtsDemMosaic M;
	FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, M, Err);
	FTerrain T;
	if (!BuildTerrain(Cor, M, 257, 4.0, T, Err)) { C.Check(false, FString::Printf(TEXT("R0 terrain for the road test (%s)"), *Err)); return; }

	// R1 the frame: the 19:1 tools' layout (square centred on game (0, 0), y south) for the corridor's square, nothing scaled
	const HtsCorridorRoads::FFrame F = HtsCorridorRoads::MakeFrame(T);
	C.Check(F.Geo.LandscapeVerts == 257 && F.Geo.LandscapeQuadM == 4.0 && F.Geo.LandscapeActorZM == T.ActorZM && F.Geo.LandscapeZScale == T.ZScale && F.Geo.HScale == 1.0 && F.Geo.VScale == 1.0, TEXT("R1 frame: the terrain's numbers, H and V scale 1"));
	const FVector3d Nw = F.GridToGame(FVector3d(T.X0, T.Y0, 0));
	C.Check(FMath::Abs(Nw.X - F.Geo.LandscapeCornerM()) < 1e-9 && FMath::Abs(Nw.Y - F.Geo.LandscapeCornerM()) < 1e-9, TEXT("R1 the north-west vertex is the tools' corner"));
	const FVector3d Any(123.4, -56.7, 1500.0);
	C.Check((F.GameToGrid(F.GridToGame(Any)) - Any).Size() < 1e-9, TEXT("R1 grid -> game -> grid is the identity"));
	const FVector3d Ga = F.GridToGame(Any);
	C.Check((FVector2d(Ga.X + F.OffX, Ga.Y + F.OffY) - FVector2d(Any.X, -Any.Y)).Size() < 1e-9, TEXT("R1 game + offset = the level's metres (x east, y south)"));
	C.Check(FMath::Abs(F.OffX - (T.X0 + 0.5 * (T.Verts - 1) * T.QuadM)) < 1e-9 && FMath::Abs(F.OffY - (-T.Y0 + 0.5 * (T.Verts - 1) * T.QuadM)) < 1e-9, TEXT("R1 the offset is the square's centre (x east, y south)"));
	{
		TArray<float> Raw; Raw.SetNum(T.R16.Num());
		for (int32 i = 0; i < T.R16.Num(); ++i) Raw[i] = float(F.Geo.U16ToGameZ(T.R16[i]));
		const FHtsHeightField Hf(F.Geo, MoveTemp(Raw));
		double Worst = 0.0;
		for (int32 r = 3; r < 257; r += 50) for (int32 c = 5; c < 257; c += 50) { const FVector3d G = F.GridToGame(FVector3d(T.X0 + c * 4.0, T.Y0 - r * 4.0, 0)); Worst = FMath::Max(Worst, FMath::Abs(Hf.At(G.X, G.Y) - T.HeightM(c, r))); }
		C.Check(Worst < 1e-3, FString::Printf(TEXT("R1 the tools' height field reads the corridor terrain at its own vertices (worst %.2g m)"), Worst));
	}

	// R2 the network: ways cut at the nodes they share, the record's width, no shoulder
	FHtsRoadNetwork Net; HtsCorridorRoads::FNetStats NS;
	HtsCorridorRoads::ToNetwork(Cor, F, Net, NS);
	C.Check(Net.Roads.Num() == 3 && NS.Pieces == 3, FString::Printf(TEXT("R2 way 10 cut at node 2, way 11 whole: 3 pieces (got %d)"), Net.Roads.Num()));
	C.Check(Net.Junctions.Num() == 1 && Net.Junctions[0].Arms.Num() == 3, TEXT("R2 node 2 is one junction with 3 arms"));
	bool bW = Net.Roads.Num() == 3;
	for (const FHtsRoad& R : Net.Roads) bW &= R.ShoulderM == 0.0 && (R.WayId == 10 ? R.Width == 3.2 : (R.WayId == 11 && R.Width == 3.0));
	C.Check(bW, TEXT("R2 widths = the width records (3.2 m mapped, 3.0 m track estimate), shoulder 0 (none mapped)"));
	if (Net.Junctions.Num() == 1)
	{
		const FHtsJunction& J = Net.Junctions[0];
		const int32 Nd = Cor.Roads[0].NodeIds.IndexOfByKey(2);
		const FVector3d Want = F.GridToGame(Cor.Roads[0].OsmGrid[Nd]);
		C.Check(FVector2d(J.X - Want.X, J.Y - Want.Y).Size() < 1e-6, TEXT("R2 the junction sits on the OSM node (game frame)"));
		bool bZ = true;
		for (const FHtsJunctionArm& A : J.Arms) { const FHtsRoad& R = Net.Roads[Net.FindRoad(A.Uid)]; const FVector3d& E = A.Side == 0 ? R.Pts[0] : R.Pts.Last(); bZ &= FVector2d(E.X - J.X, E.Y - J.Y).Size() < 1e-6 && FMath::Abs(E.Z - J.Z) < 1e-6; }
		C.Check(bZ, TEXT("R2 every arm ends on the node at the junction's height (JoinHeights)"));
	}

	// R3 meshes: the 19:1 mesher on the corridor network, the carriageway exactly the record's width at every station
	HtsCorridorRoads::FResult Res;
	const bool bBuilt = HtsCorridorRoads::Build(Cor, T, Res, Err);
	C.Check(bBuilt && Res.Cells.IsValid() && Res.Cells->TriangleCount() > 0, FString::Printf(TEXT("R3 roads built (%s)"), *Err));
	if (!bBuilt) return;
	C.Check(Res.Stations > 100 && Res.WidthWorstM <= 1e-3 && Res.NarrowedStations == 0, FString::Printf(TEXT("R3 mesh carriageway = record width at all %d stations (worst %.4f m, %d narrowed)"), Res.Stations, Res.WidthWorstM, Res.NarrowedStations));
	C.Check(Res.Mesh.Tips == 0 && Res.Mesh.DeadEndPads == 0 && Res.Mesh.Widened == 0 && Res.Mesh.ApexesWidened == 0, TEXT("R3 no tip, cap, turning area, widening or widened apex"));
	C.Check(Res.Mesh.PadsBuilt == 1, FString::Printf(TEXT("R3 one junction surface (got %d)"), Res.Mesh.PadsBuilt));
	// R3b (frames of 30 Oct: the corridor roads drew as dirt) vertex G is the road material's edge dirt; without a shoulder the 19:1 formula ran it across the whole carriageway
	bool bClean = Res.Strips.Strips.Num() > 0;
	int32 Unpaved = 0, Paved = 0;
	for (const FHtsStrip& St : Res.Strips.Strips)
	{
		if (St.Stations() < 2) continue;
		const bool bU = St.Cond.IsValid() && St.Cond->IsUnpaved();
		(bU ? Unpaved : Paved) += 1;
		for (const FColor& Cv : St.C) bClean &= Cv.G == 0 && Cv.B == (bU ? 255 : 0);
	}
	C.Check(bClean && Unpaved > 0 && Paved > 0, FString::Printf(TEXT("R3b shoulderless strips: no edge dirt (G 0); gravel blend (B) only on unpaved roads (the track: %d unpaved, %d paved strips)"), Unpaved, Paved));
	bool bFinite = true;
	for (const auto& Kv : Res.Cells->All()) for (const FVector3d& P : Kv.Value.P) bFinite &= FMath::IsFinite(P.X) && FMath::IsFinite(P.Y) && FMath::IsFinite(P.Z);
	C.Check(bFinite, TEXT("R3 every mesh vertex finite"));

	// R4 the carve: the ground the corridor's sink under the road (HtsCorridorRoads::CarveOptions: just under the surface, no raised strip), never over an edge; far ground untouched
	C.Check(Res.Carved.Verts == T.Verts && Res.Carved.X0 == T.X0 && Res.Carved.Y0 == T.Y0 && Res.Carved.ZScale == T.ZScale && Res.Carved.ActorZM == T.ActorZM, TEXT("R4 the carved terrain keeps the square and its encoding"));
	TArray<float> Cz; Cz.SetNum(Res.Carved.R16.Num());
	for (int32 i = 0; i < Cz.Num(); ++i) Cz[i] = float(F.Geo.U16ToGameZ(Res.Carved.R16[i]));
	const FHtsHeightField Ground(F.Geo, MoveTemp(Cz));
	double SinkHigh = -1e9, SinkLow = 1e9, Buried = -1e9, VergeSum = 0.0; int32 N = 0, NV = 0;
	const FHtsJunction* J0 = Net.Junctions.Num() ? &Net.Junctions[0] : nullptr;
	for (const FHtsStrip& St : Res.Strips.Strips)
	{
		for (int32 i = 0; i < St.Stations(); ++i)
		{
			if (J0 && FVector2d(St.P[i].X - J0->X, St.P[i].Y - J0->Y).Size() < 30.0) continue;
			{ const double Gd = Ground.At(St.P[i].X, St.P[i].Y) - St.P[i].Z; SinkHigh = FMath::Max(SinkHigh, Gd); SinkLow = FMath::Min(SinkLow, Gd); }
			for (int32 c : { 0, St.Columns() - 1 }) Buried = FMath::Max(Buried, Ground.At(St.Vert(i, c).X, St.Vert(i, c).Y) - St.Vert(i, c).Z);
			for (int32 c : { 0, St.Columns() - 1 })      // the verge 1 m beyond each edge: at road level (the formation: shoulder + drain strip), not a step down
			{
				const FVector3d E = St.Vert(i, c), Cc = St.P[i]; const FVector2d Dir = FVector2d(E.X - Cc.X, E.Y - Cc.Y).GetSafeNormal();
				const double G = Ground.At(E.X + Dir.X, E.Y + Dir.Y);
				if (FMath::IsFinite(G)) { VergeSum += E.Z - G; ++NV; }
			}
			++N;
		}
	}
	C.Check(N > 100 && SinkHigh <= -HtsCorridorRoads::CarveOptions().SinkM + 0.02 && SinkLow >= -1.5, FString::Printf(TEXT("R4 ground under the centre line: never above road - the sink (the carve), never more than 1.5 m under (a 4 m cell on a grade; the apron covers it): %.2f .. %.2f m over %d stations"), SinkLow, SinkHigh, N));
	C.Check(NV > 100 && VergeSum / NV < 0.25, FString::Printf(TEXT("R4 the verge 1 m beyond each edge lies at road level, no step down (mean %.2f m under the edge over %d points: the 4 m grid blends the 1.5 m verge with the face beyond it; the 19:1 carve gave 0.53 m)"), NV ? VergeSum / NV : 0.0, NV));
	C.Check(Buried < 0.0, FString::Printf(TEXT("R4 the ground stays under both edges (highest ground over an edge %.3f m)"), Buried));
	C.Check(Res.BuriedWorstM < 0.0 && FMath::IsNearlyEqual(Res.BuriedWorstM, Buried, 0.05), TEXT("R4 the result reports the same edge clearance"));
	C.Check(Res.Carved.R16[0] == T.R16[0] && Res.Carved.R16[T.R16.Num() - 1] == T.R16.Last(), TEXT("R4 the corners of the square (far from every road) keep their DEM value"));

	// R5 the cells as the editor reads them
	const FString CellDir = Work / TEXT("roads_cells");
	IFileManager::Get().DeleteDirectory(*CellDir, false, true);
	FHtsMeshCells Back(F.Geo);
	C.Check(Res.Cells->WriteHrc(CellDir, Err) && Back.ReadHrc(CellDir, Err) && Back.TriangleCount() == Res.Cells->TriangleCount(), FString::Printf(TEXT("R5 cells written and read back, same triangles (%s)"), *Err));
	FString Rep = HtsCorridorRoads::Report(Res);
	TSharedPtr<FJsonObject> Jo;
	C.Check(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Rep), Jo) && Jo.IsValid() && Jo->HasField(TEXT("width_worst_m")) && Jo->HasField(TEXT("offset_m")), TEXT("R5 the report is JSON with the width check and the frame offset"));

	// R10 the minimap file of the corridor (the game's "HMM1" layout, Vehicle/Core/HtsVehMiniMap.h): pieces cut at the shared nodes, junction ids, world metres (x east, y south)
	{
		const TArray<uint8> Mm = HtsCorridorRoads::MinimapBytes(Cor, 1.5);
		auto U32 = [&](int32 At) { uint32 V = 0; FMemory::Memcpy(&V, Mm.GetData() + At, 4); return V; };
		auto I32 = [&](int32 At) { int32 V = 0; FMemory::Memcpy(&V, Mm.GetData() + At, 4); return V; };
		auto F32 = [&](int32 At) { float V = 0; FMemory::Memcpy(&V, Mm.GetData() + At, 4); return V; };
		const bool bHead = Mm.Num() > 8 && FMemory::Memcmp(Mm.GetData(), "HMM1", 4) == 0;
		C.Check(bHead && U32(4) == 3, FString::Printf(TEXT("R10 header HMM1 and 3 roads (way 10 cut at node 2, way 11) (got %u)"), bHead ? U32(4) : 0u));
		if (bHead && U32(4) == 3)
		{
			// walk the records: cls u8, width u8, from i32, to i32, length f32, n u32, n x (x f32, y f32)
			int32 At = 8; TArray<int32> From, To, Np; TArray<FVector2d> First; TArray<uint8> Cls; bool bFits = true;
			for (int32 r = 0; r < 3 && bFits; ++r)
			{
				bFits = At + 18 <= Mm.Num();
				if (!bFits) break;
				Cls.Add(Mm[At]); From.Add(I32(At + 2)); To.Add(I32(At + 6)); Np.Add(int32(U32(At + 14)));
				First.Add(FVector2d(F32(At + 18), F32(At + 22)));
				At += 18 + 8 * Np.Last();
			}
			C.Check(bFits && At == Mm.Num(), TEXT("R10 the records fill the file exactly"));
			if (bFits && Np.Num() == 3)
			{
				const FVector3d& G0 = Cor.Roads[0].Centre[0];
				C.Check(FMath::Abs(First[0].X - G0.X) < 0.01 && FMath::Abs(First[0].Y + G0.Y) < 0.01, TEXT("R10 points in world metres: x east, y = -grid y (south)"));
				C.Check(Np[0] == 2 && Np[1] == 2, TEXT("R10 a straight piece thins to its two ends (Douglas-Peucker 1.5 m)"));
				C.Check(To[0] == From[1] && (From[2] == To[0] || To[2] == To[0]), TEXT("R10 the three pieces share one junction id at node 2"));
				C.Check(Cls[0] == 3 && Cls[2] == 5, TEXT("R10 classes: tertiary ODR 3, track TRK 5"));
			}
		}
		FCorridor None; None.Spec = Cor.Spec;
		const TArray<uint8> E0 = HtsCorridorRoads::MinimapBytes(None, 1.5);
		C.Check(E0.Num() == 8 && FMemory::Memcmp(E0.GetData(), "HMM1", 4) == 0, TEXT("R10 no roads: a valid empty file"));
	}

	// R6 break: no roads, a road of one point, an empty terrain
	{
		FCorridor Empty = Cor; Empty.Roads.Reset();
		HtsCorridorRoads::FResult X; FString E;
		C.Check(!HtsCorridorRoads::Build(Empty, T, X, E) && !E.IsEmpty(), TEXT("R6 a corridor without roads is refused with a reason"));
		FTerrain NoT;
		C.Check(!HtsCorridorRoads::Build(Cor, NoT, X, E) && E.Contains(TEXT("terrain")), TEXT("R6 an empty terrain is refused"));
		FCorridor One = Cor; One.Roads[1].Centre.SetNum(1);
		FHtsRoadNetwork N1; HtsCorridorRoads::FNetStats S1;
		HtsCorridorRoads::ToNetwork(One, F, N1, S1);
		C.Check(S1.Skipped == 1 && N1.Roads.Num() == 1 && N1.Junctions.Num() == 0, TEXT("R6 a road of one point is skipped and counted; the other stays whole (nothing shares its node now)"));
		FCorridor Nan = Cor; Nan.Roads[0].Centre[3].Z = NAN;
		C.Check(!HtsCorridorRoads::Build(Nan, T, X, E) && E.Contains(TEXT("NaN")), TEXT("R6 a NaN height is refused before anything is meshed"));
	}
	// R8 (found on corridor A: ground up to 4.75 m over a road edge) two parallel roads 6 m apart, the northern one 5 m higher on a fill: on a 4 m landscape grid the fill face of
	// the upper road reaches the vertex row next to the lower road's edge, and the edge between that row and the road's own row lies under the ground. Every landscape cell under a
	// road surface is seated: its vertices at most the surface - 0.45 m.
	{
		FCorridor Pc; Pc.Spec.StepM = 5.0;
		Pc.Roads.Add(RdRoad(TEXT("tertiary"), { 1, 2 }, { FVector2d(-150, 0), FVector2d(150, 0) }, 1000.45));
		Pc.Roads.Add(RdRoad(TEXT("residential"), { 3, 4 }, { FVector2d(-150, 6), FVector2d(150, 6) }, 1005.0));
		Pc.Roads[0].Width.FinalM = 3.75; Pc.Roads[1].Width.FinalM = 3.0;
		FTerrain Pt; Pt.Verts = 129; Pt.QuadM = 4.0; Pt.X0 = -256.0; Pt.Y0 = 256.0; Pt.ActorZM = 1000.0; Pt.ZScale = 100.0; Pt.R16.Init(32768, 129 * 129);
		HtsCorridorRoads::FResult Pr; FString E;
		const bool bP = HtsCorridorRoads::Build(Pc, Pt, Pr, E);
		C.Check(bP && Pr.BuriedWorstM < -HtsCorridorRoads::CarveOptions().SinkM + 0.01, FString::Printf(TEXT("R8 two roads 6 m apart, 5 m apart in height: no ground over either road's edges (highest %.2f m) %s"), Pr.BuriedWorstM, *E));
		C.Check(bP && Pr.SeatLowered > 0 && Pr.SeatMaxM > 1.0, FString::Printf(TEXT("R8 the seat lowered %lld vertices, by up to %.2f m"), Pr.SeatLowered, Pr.SeatMaxM));
	}
	// R9 (corridor A: 861 stations narrowed at hairpins that OSM maps with one vertex) a 7 m road turning 115 degrees left at one vertex: the mesh pulls its inner (left) edge in
	// there; the graph's per-sample mesh edges ml / mr say so (agreed with traffic 30 Oct: lane limit = min(hw, ml / mr); el / er are traffic's own fields)
	{
		const double A = FMath::DegreesToRadians(115.0);
		FCorridor Kc; Kc.Spec.StepM = 5.0;
		Kc.Roads.Add(RdRoad(TEXT("primary"), { 1, 2, 3 }, { FVector2d(-100, 0), FVector2d(0, 0), FVector2d(100 * FMath::Cos(A), 100 * FMath::Sin(A)) }, 1000.45));
		Kc.Roads.Add(RdRoad(TEXT("track"), { 7 }, { FVector2d(50, -50) }, 1000.45));              // one point: ToNetwork skips it
		Kc.Roads[0].Width.FinalM = 7.0; Kc.Roads[1].Width.FinalM = 3.0;
		FTerrain Kt; Kt.Verts = 129; Kt.QuadM = 4.0; Kt.X0 = -256.0; Kt.Y0 = 256.0; Kt.ActorZM = 1000.0; Kt.ZScale = 100.0; Kt.R16.Init(32768, 129 * 129);
		HtsCorridorRoads::FResult Kr; FString E;
		const bool bK = HtsCorridorRoads::Build(Kc, Kt, Kr, E);
		TArray<TArray<FVector2d>> Me;
		if (bK) HtsCorridorRoads::MeshEdges(Kc, Kr, Me);
		C.Check(bK && Me.Num() == 2 && Me[0].Num() == Kc.Roads[0].Centre.Num() && Me[1].Num() == 1, FString::Printf(TEXT("R9 one (ml, mr) per sample of every road (%s)"), *E));
		if (Me.Num() == 2 && Me[0].Num() == Kc.Roads[0].Centre.Num())
		{
			double CornerMl = 1e9, FarWorst = 0.0, MrWorst = 0.0;
			for (int32 i = 0; i < Kc.Roads[0].Centre.Num(); ++i)
			{
				const double D = FVector2d(Kc.Roads[0].Centre[i].X, Kc.Roads[0].Centre[i].Y).Size();
				if (D < 3.0) CornerMl = FMath::Min(CornerMl, Me[0][i].X);
				if (D > 30.0) FarWorst = FMath::Max(FarWorst, FMath::Max(FMath::Abs(Me[0][i].X - 3.5), FMath::Abs(Me[0][i].Y - 3.5)));
				if (D > 10.0) MrWorst = FMath::Max(MrWorst, FMath::Abs(Me[0][i].Y - 3.5));      // (at the apex the mesh's spline cuts inside the one-vertex corner: the outer edge too lies short of the graph's polyline there, found by this test)
			}
			C.Check(CornerMl < 3.5 - 0.1 && CornerMl > 0.0, FString::Printf(TEXT("R9 at the corner the inner (left) mesh edge is short of hw: ml %.2f m of 3.5"), CornerMl));
			C.Check(MrWorst <= 1e-3, FString::Printf(TEXT("R9 the outer (right) edge keeps hw beyond 10 m of the corner (worst %.4f m)"), MrWorst));
			C.Check(FarWorst <= 1e-3, FString::Printf(TEXT("R9 30 m from the corner both edges are hw (worst %.4f m)"), FarWorst));
			C.Check(Me[1][0].X == 1.5 && Me[1][0].Y == 1.5, TEXT("R9 a road without a mesh keeps hw (no guess)"));
			C.Check(Kr.NarrowedStations > 0, TEXT("R9 the mesh check counts the same narrowing"));
		}
	}
	// R7 a bridge between two roads, and an X crossing (a residential road across the tertiary at a shared node)
	{
		FHtsCorridorOsm O2; O2.South = 29.5; O2.West = 79.5; O2.North = 29.7; O2.East = 79.7;
		auto Node2 = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& Nn = O2.Nodes.AddDefaulted_GetRef(); Nn.Id = Id; Nn.Lat = La; Nn.Lon = Lo; };
		auto Way2 = [&](int64 Id, TArray<int64> Refs, std::initializer_list<TP> Tags) { FHtsOsmWayRec& W = O2.Ways.AddDefaulted_GetRef(); W.Id = Id; W.Refs = Refs; for (const TP& Tg : Tags) { W.Tags.Keys.Add(Tg.Key); W.Tags.Values.Add(Tg.Value); } };
		Node2(21, 29.61, 79.60); Node2(22, 29.61, 79.602); Node2(23, 29.61, 79.6025); Node2(24, 29.61, 79.605); Node2(25, 29.609, 79.604); Node2(26, 29.611, 79.604); Node2(27, 29.61, 79.604);          // (in id order: the snapshot finds nodes by binary search)
		Way2(30, { 21, 22 }, { TP(TEXT("highway"), TEXT("tertiary")) });
		Way2(31, { 22, 23 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("bridge"), TEXT("yes")) });
		Way2(32, { 23, 27, 24 }, { TP(TEXT("highway"), TEXT("tertiary")) });
		Way2(33, { 25, 27, 26 }, { TP(TEXT("highway"), TEXT("residential")) });
		FSpec Sp; Sp.Name = TEXT("bridge"); Sp.Waypoints = { FVector2d(29.61, 79.60), FVector2d(29.61, 79.605) };
		FCorridor Cb; FTerrain Tb; FString E;
		const bool bOk = Build(O2, Dem, Sp, Cb, E) && BuildTerrain(Cb, M, 257, 4.0, Tb, E);
		C.Check(bOk, FString::Printf(TEXT("R7 bridge corridor and terrain (%s)"), *E));
		if (bOk)
		{
			FHtsRoadNetwork Nb; HtsCorridorRoads::FNetStats Sb;
			HtsCorridorRoads::ToNetwork(Cb, HtsCorridorRoads::MakeFrame(Tb), Nb, Sb);
			C.Check(Sb.Pieces == 6 && Sb.Junctions == 1 && Nb.Junctions.Num() == 1 && Nb.Junctions[0].Arms.Num() == 4 && Sb.Joints == 2, FString::Printf(TEXT("R7 6 pieces, one 4-arm crossing, 2 joints at the deck ends (got %d pieces, %d junctions, %d joints, %d skipped, %d corridor roads)"), Sb.Pieces, Sb.Junctions, Sb.Joints, Sb.Skipped, Cb.Roads.Num()));
			HtsCorridorRoads::FResult Rb;
			const bool bB = HtsCorridorRoads::Build(Cb, Tb, Rb, E);
			C.Check(bB && Rb.Mesh.Bridges >= 1 && Rb.WidthWorstM <= 1e-3 && Rb.NarrowedStations == 0, FString::Printf(TEXT("R7 the deck is built and every station keeps the record width (%d bridges, worst %.4f m) %s"), Rb.Mesh.Bridges, Rb.WidthWorstM, *E));
			C.Check(bB && Rb.Mesh.PadsBuilt == 1 && Rb.BuriedWorstM < 0.0, FString::Printf(TEXT("R7 the crossing has its surface, no edge under the ground (pads %d, buried %.3f m)"), Rb.Mesh.PadsBuilt, Rb.BuriedWorstM));
		}
	}
}
