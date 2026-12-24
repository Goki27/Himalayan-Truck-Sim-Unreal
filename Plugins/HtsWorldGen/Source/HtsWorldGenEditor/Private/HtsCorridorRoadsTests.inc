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
	double RdZNear(const HtsCorridor::FRoad& R, double X, double Y)      // the nearest centre point within 3 m (between the densified vertices)
	{
		double Best = 9.0, Z = NAN;
		for (const FVector3d& P : R.Centre) { const double D2 = FVector2d(P.X - X, P.Y - Y).SizeSquared(); if (D2 < Best) { Best = D2; Z = P.Z; } }
		return Z;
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
	{
		// J5 an acute merge (found on the square: NH 238411816 and a tertiary 3 m beside it for 27 m, 5 m apart in height, the junction surface following the low road): where the
		// lower-ranked road's centreline lies inside the reference road's footprint the two carriageways overlap, so it takes the reference's surface height there, not only at the node
		FCorridor Cor; Cor.Spec.StepM = 5.0;
		Cor.Roads.Add(RdRoad(TEXT("primary"), { 1, 2, 3 }, { FVector2d(0, 0), FVector2d(100, 0), FVector2d(300, 0) }, 100.0));
		Cor.Roads.Add(RdRoad(TEXT("tertiary"), { 2, 5, 6, 7 }, { FVector2d(100, 0), FVector2d(160, 3), FVector2d(200, 30), FVector2d(240, 300) }, 99.0));
		Cor.Roads[0].Width.FinalM = 7.0; Cor.Roads[1].Width.FinalM = 3.75;            // half widths 3.5 + 1.875 = 5.375 m: the tertiary leaves the primary's footprint about 4 m past node 5
		JoinHeights(Cor);
		C.Near(RdZNear(Cor.Roads[1], 130, 1.5), 100.0, 0.02, TEXT("J5 30 m along the merge (1.5 m beside the primary) the tertiary is at the primary's height"));
		C.Near(RdZAt(Cor.Roads[1], 160, 3), 100.0, 0.02, TEXT("J5 60 m along (3 m beside, still inside the footprint) too"));
		C.Near(RdZAt(Cor.Roads[1], 240, 300), 99.0, 1e-9, TEXT("J5 far beyond the overlap and its fade the tertiary has its own height"));
		const double Mid = RdZNear(Cor.Roads[1], 175, 13);
		C.Check(Mid > 99.0 && Mid < 100.0, FString::Printf(TEXT("J5 past the footprint the correction fades (got %.3f)"), Mid));
		bool bA = true; for (const FVector3d& P : Cor.Roads[0].Centre) bA &= P.Z == 100.0;
		C.Check(bA && Cor.JoinPins > 1, FString::Printf(TEXT("J5 the primary is not moved; more than one pin on the tertiary (%d)"), Cor.JoinPins));
		// break: the same tertiary leaving at a right angle: the pinning stops as soon as its centreline is clear of the footprint (5.125 m: the node and the 5 m point), 10 m along it is already climbing back
		FCorridor Sq; Sq.Spec.StepM = 5.0;
		Sq.Roads.Add(RdRoad(TEXT("primary"), { 1, 2, 3 }, { FVector2d(0, 0), FVector2d(100, 0), FVector2d(300, 0) }, 100.0));
		Sq.Roads.Add(RdRoad(TEXT("tertiary"), { 2, 8 }, { FVector2d(100, 0), FVector2d(100, 200) }, 99.0));
		Sq.Roads[0].Width.FinalM = 7.0; Sq.Roads[1].Width.FinalM = 3.75;
		JoinHeights(Sq);
		const double Ten = RdZNear(Sq.Roads[1], 100, 10);
		C.Check(Ten > 99.0 && Ten < 100.0 && Sq.JoinPins <= 2, FString::Printf(TEXT("J5 break: at a right angle the pins stop at the footprint (z at 10 m %.3f, %d pins)"), Ten, Sq.JoinPins));
		// a better-ranked road crossing the tertiary 40 m along the merge decides the height at its node: the merge pins stop there (the primary's surface is not carried past another junction)
		FCorridor Cx; Cx.Spec.StepM = 5.0;
		Cx.Roads.Add(RdRoad(TEXT("primary"), { 1, 2, 3 }, { FVector2d(0, 0), FVector2d(100, 0), FVector2d(300, 0) }, 100.0));
		Cx.Roads.Add(RdRoad(TEXT("tertiary"), { 2, 9, 5, 6, 7 }, { FVector2d(100, 0), FVector2d(140, 2), FVector2d(160, 3), FVector2d(200, 30), FVector2d(240, 300) }, 99.0));
		Cx.Roads.Add(RdRoad(TEXT("secondary"), { 9, 10 }, { FVector2d(140, 2), FVector2d(140, 200) }, 97.0));
		Cx.Roads[0].Width.FinalM = 7.0; Cx.Roads[1].Width.FinalM = 3.75; Cx.Roads[2].Width.FinalM = 5.5;
		JoinHeights(Cx);
		C.Near(RdZAt(Cx.Roads[1], 140, 2), 97.0, 1e-6, TEXT("J5 at the secondary's node the tertiary takes the secondary's height (that node's own pin, not the merge)"));
		C.Near(RdZNear(Cx.Roads[1], 120, 1), 100.0, 0.02, TEXT("J5 before that node the merge still holds the primary's height"));
	}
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
	// K23 what the kit placement reads (env-gap, 30 Oct): the junction surfaces and bridge decks as outlines (roads/surfaces.json, grid metres), the strip mouths under the pads,
	// and a report that names the corridor's own cross-section
	{
		const double MidSlope = Cor.Roads[0].DemSlope.Num() == Cor.Roads[0].Centre.Num() && Cor.Roads[0].Centre.Num() > 4 ? Cor.Roads[0].DemSlope[Cor.Roads[0].Centre.Num() / 2] : -1.0;
		C.Check(MidSlope > 0.07 && MidSlope < 0.13, FString::Printf(TEXT("K23 the DEM slope is measured at every processed point (this tile falls 3 m per arc second, about 0.10: got %.3f)"), MidSlope));
		// the natural ground at each carriageway edge (the kit's walls, parapets and W-beam key on ground minus road): this tile rises to the north, the road runs east, 3.2 m wide
		const bool bEdge = Cor.Roads[0].DemEdgeL.Num() == Cor.Roads[0].Centre.Num() && Cor.Roads[0].DemEdgeR.Num() == Cor.Roads[0].Centre.Num() && Cor.Roads[0].Centre.Num() > 4;
		double Gl = 0.0, Gr = 0.0; if (bEdge) { const int32 m = Cor.Roads[0].Centre.Num() / 2; Gl = Cor.Roads[0].DemEdgeL[m] - Cor.Roads[0].Centre[m].Z; Gr = Cor.Roads[0].DemEdgeR[m] - Cor.Roads[0].Centre[m].Z; }
		C.Check(bEdge && Gl > 0.08 && Gl < 0.25 && Gr < -0.08 && Gr > -0.25, FString::Printf(TEXT("K23 ground at the edges: left (north, uphill) about +0.16 m over the road, right about -0.16 m (got %.3f / %.3f)"), Gl, Gr));
		{
			const FString Gf = Work / TEXT("graph_edges_test.json"); FString Ge; FString Gt;
			TSharedPtr<FJsonObject> Gj; const TArray<TSharedPtr<FJsonValue>>* Gr2 = nullptr; int32 NumFields = 0; double Gl2 = 1e9;
			if (HtsCorridor::SaveGraphV2(Cor, O, Gf, Ge) && FFileHelper::LoadFileToString(Gt, *Gf) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Gt), Gj) && Gj.IsValid() && Gj->TryGetArrayField(TEXT("roads"), Gr2) && Gr2->Num() > 0)
			{
				const TArray<TSharedPtr<FJsonValue>>& Sm = (*Gr2)[0]->AsObject()->GetArrayField(TEXT("samples"));
				if (Sm.Num() > 4) { const TArray<TSharedPtr<FJsonValue>>& A = Sm[Sm.Num() / 2]->AsArray(); NumFields = A.Num(); if (A.Num() >= 10) Gl2 = A[8]->AsNumber(); }
			}
			C.Check(NumFields == 10 && FMath::Abs(Gl2 - Gl) < 0.02 && Gt.Contains(TEXT("gl, gr")), FString::Printf(TEXT("K23 graph v2 samples carry gl, gr after ml, mr (%d fields, gl %.3f) and the schema names them"), NumFields, Gl2));
		}
		C.Check(Res.Pads.Num() == 1 && Res.Pads[0].Pts.Num() >= 3 && Res.Pads[0].ArmUids.Num() == 3, FString::Printf(TEXT("K23 the result keeps the junction surface of node 2 with its 3 arms (%d pads)"), Res.Pads.Num()));
		C.Check(Res.MouthsUnderPad > 0 && Res.MouthAboveWorstM <= 0.02, FString::Printf(TEXT("K23 the strip mouths run under the junction surface and none pokes above it (%d mouth vertices under a pad, worst above %.3f m, worst below %.3f m)"), Res.MouthsUnderPad, Res.MouthAboveWorstM, Res.MouthBelowWorstM));
		TArray<FHtsPadHull> Low = Res.Pads; for (FHtsPadHull& H : Low) { H.Z -= 0.5; for (float& Z : H.GridZ) Z -= 0.5f; }
		int32 Under = 0; double Above = -1e9, Below = -1e9;
		TArray<int32> Uids; for (const FHtsRoad& Rd : Res.Net.Roads) Uids.Add(Rd.Uid);
		HtsCorridorRoads::MeasureMouths(Res.Strips, Uids, Low, Under, Above, Below);
		C.Check(Under == Res.MouthsUnderPad && Under > 0 && Above >= 0.45, FString::Printf(TEXT("K23 break: a pad lowered 0.5 m puts the strip mouths above it (%d under, %.2f m above)"), Under, Above));
		const FString Sf = Work / TEXT("surfaces_test.json"); FString Se;
		C.Check(HtsCorridorRoads::SaveSurfaces(Cor, Res, Sf, Se), FString::Printf(TEXT("K23 surfaces.json written (%s)"), *Se));
		FString Txt; FFileHelper::LoadFileToString(Txt, *Sf);
		TSharedPtr<FJsonObject> J; const TArray<TSharedPtr<FJsonValue>>* Jn = nullptr; const TArray<TSharedPtr<FJsonValue>>* Dk = nullptr;
		const bool bJ = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Txt), J) && J.IsValid() && J->TryGetArrayField(TEXT("junctions"), Jn) && J->TryGetArrayField(TEXT("decks"), Dk);
		bool bArms = false, bZ = false;
		if (bJ && Jn->Num() == 1)
		{
			const TSharedPtr<FJsonObject> Jo = (*Jn)[0]->AsObject();
			TArray<int64> Arms; for (const TSharedPtr<FJsonValue>& V : Jo->GetArrayField(TEXT("ways"))) Arms.Add((int64)V->AsNumber()); Arms.Sort();
			bArms = Arms == TArray<int64>({ 10, 10, 11 });
			const TArray<TSharedPtr<FJsonValue>>& Pts = Jo->GetArrayField(TEXT("outline"));
			bZ = Pts.Num() >= 3;
			for (const TSharedPtr<FJsonValue>& V : Pts) { const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray(); bZ &= A.Num() == 3 && A[2]->AsNumber() > T.ZMin - 5.0 && A[2]->AsNumber() < T.ZMax + 5.0; }
		}
		C.Check(bJ && Jn->Num() == 1 && bArms && bZ && Dk->Num() == 0, FString::Printf(TEXT("K23 surfaces.json: one junction outline of [x, y, z] vertices inside the DEM's range, its arms as OSM ways (10, 10, 11), no deck (%s)"), bJ ? TEXT("parsed") : TEXT("not parsed")));
		const FString Rep = HtsCorridorRoads::Report(Res);
		C.Check(Rep.Contains(TEXT("ground 0.05 m under the road")) && !Rep.Contains(TEXT("0.45 m")) && Rep.Contains(TEXT("\"mouths_under_pad\"")), TEXT("K23 the report names the corridor's own cross-section (not the 19:1 numbers) and the mouths"));
		// a deck: a 40 m bridge between two approach roads on flat ground
		FCorridor Bc; Bc.Spec.StepM = 5.0;
		Bc.Roads.Add(RdRoad(TEXT("primary"), { 1, 2 }, { FVector2d(-150, 0), FVector2d(0, 0) }, 1000.05));
		Bc.Roads.Add(RdRoad(TEXT("primary"), { 2, 3 }, { FVector2d(0, 0), FVector2d(40, 0) }, 1000.05, true));
		Bc.Roads.Add(RdRoad(TEXT("primary"), { 3, 4 }, { FVector2d(40, 0), FVector2d(190, 0) }, 1000.05));
		for (FRoad& R : Bc.Roads) R.Width.FinalM = 7.0;
		FTerrain Bt; Bt.Verts = 129; Bt.QuadM = 4.0; Bt.X0 = -256.0; Bt.Y0 = 256.0; Bt.ActorZM = 1000.0; Bt.ZScale = 100.0; Bt.R16.Init(32768, 129 * 129);
		HtsCorridorRoads::FResult Br; FString Be;
		const bool bB = HtsCorridorRoads::Build(Bc, Bt, Br, Be);
		const FString Sf2 = Work / TEXT("surfaces_deck_test.json");
		bool bDeck = bB && HtsCorridorRoads::SaveSurfaces(Bc, Br, Sf2, Se);
		if (bDeck)
		{
			FString T2; FFileHelper::LoadFileToString(T2, *Sf2);
			TSharedPtr<FJsonObject> J2; const TArray<TSharedPtr<FJsonValue>>* Dk2 = nullptr;
			bDeck = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T2), J2) && J2.IsValid() && J2->TryGetArrayField(TEXT("decks"), Dk2) && Dk2->Num() == 1;
			if (bDeck)
			{
				const TArray<TSharedPtr<FJsonValue>>& Ol = (*Dk2)[0]->AsObject()->GetArrayField(TEXT("outline"));
				bDeck = Ol.Num() >= 4;
				for (const TSharedPtr<FJsonValue>& V : Ol) { const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray(); bDeck &= A.Num() == 3 && A[0]->AsNumber() > -8.0 && A[0]->AsNumber() < 48.0 && FMath::Abs(A[1]->AsNumber()) < 6.0 && FMath::Abs(A[2]->AsNumber() - 1000.05) < 0.5; }
			}
		}
		C.Check(bDeck, FString::Printf(TEXT("K23 a bridge deck is written as the outline of its strip in grid metres, 40 m long, 7 m wide, at deck height (%s %s)"), bB ? TEXT("built") : TEXT("not built"), *Be));
	}
	// K28 roadside furniture from the generator's HtsFurniture on the corridor's real surface (R5 / F1 / F2): a barrier on the valley side where the ground falls away, a breast wall on the hill
	// side where the cut face rises (on some of the cuts: the generator's dice, 35 % skipped on NH, so three roads = three seeds), nothing on the road; the pieces go into the road cells
	// under their own slots. The cells are in the game frame (y flipped): grid +y is game -y.
	{
		auto Hill = [](double Fall, HtsCorridor::FTerrain& T) { T.Verts = 129; T.QuadM = 4.0; T.X0 = -256.0; T.Y0 = 256.0; T.ActorZM = 1000.0; T.ZScale = 100.0; T.R16.SetNumUninitialized(129 * 129);
			for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) T.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - Fall * (T.Y0 - r * 4.0) * 12800.0 / T.ZScale), 0, 65535)); };   // z = 1000 - Fall * y (grid): the grid +y side of an eastbound road falls away, grid -y rises
		auto Furn = [&](double Fall, int32 Roads, double& OutValleyKm, double& OutBreastKm, double& OutSideValley, double& OutSideRock, int32& OutOnRoad, FString& OutErr)
		{
			FCorridor Fc; Fc.Spec.StepM = 5.0;
			TArray<double> Ys; for (int32 k = 0; k < Roads; ++k) Ys.Add(Roads == 1 ? 0.0 : -80.0 + 80.0 * k);
			for (int32 k = 0; k < Roads; ++k) { Fc.Roads.Add(RdRoad(TEXT("trunk"), { 1 + 2 * k, 2 + 2 * k }, { FVector2d(-200, Ys[k]), FVector2d(200, Ys[k]) }, 1000.05 - Fall * Ys[k])); Fc.Roads.Last().Width.FinalM = 7.0; }
			FTerrain Ft; Hill(Fall, Ft);
			HtsCorridorRoads::FResult Fr;
			if (!HtsCorridorRoads::Build(Fc, Ft, Fr, OutErr, nullptr, nullptr, true)) return false;      // the generator's furniture on (off in the corridor build)
			OutValleyKm = Fr.FurnitureStats.KmWBeam + Fr.FurnitureStats.KmConcrete + Fr.FurnitureStats.KmParapet + Fr.FurnitureStats.KmGuard; OutBreastKm = Fr.FurnitureStats.KmBreast; OutOnRoad = Fr.FurnitureOnRoad; OutErr = Fr.FurnitureStats.ToString();
			// the side of each piece against its nearest road: game y minus the road's game y (-Ys), + = game +y
			double SumV = 0.0, SumR = 0.0; int32 NV = 0, NR = 0;
			for (const auto& Cell : Fr.Cells->All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				const bool bValley = Sl.Key == HtsSlots::Parapet || Sl.Key == HtsSlots::Steel || Sl.Key == HtsSlots::Concrete, bRock = Sl.Key == HtsSlots::Rock;
				if (!bValley && !bRock) continue;
				for (int32 Idx : Sl.Value)
				{
					const double Y = Cell.Value.P[Idx].Y;
					double Ry = -Ys[0]; for (double Yk : Ys) if (FMath::Abs(Y + Yk) < FMath::Abs(Y - Ry)) Ry = -Yk;
					if (bValley) { SumV += Y - Ry; ++NV; } else { SumR += Y - Ry; ++NR; }
				}
			}
			OutSideValley = NV ? SumV / NV : 0.0; OutSideRock = NR ? SumR / NR : 0.0;
			return true;
		};
		double Vk = 0, Bk = 0, Sv = 0, Sr = 0; int32 OnRoad = 0; FString Fe;
		const bool b1 = Furn(0.6, 1, Vk, Bk, Sv, Sr, OnRoad, Fe);     // 0.6 m per m: 4.5 m out the ground is 2.7 m down on the grid +y (game -y) side, 2.7 m up on the other
		C.Check(b1 && Vk > 0.2 && Sv < 0.0 && OnRoad == 0, FString::Printf(TEXT("K28 a 31 degree sidehill: a barrier along the valley side (game -y) of the 400 m trunk (%.2f km, side %.1f), none on the road (%d) (%s)"), Vk, Sv, OnRoad, *Fe));
		C.Check(b1 && Bk < 1e-6, FString::Printf(TEXT("K28 a 2.7 m rise within 4.5 m is no breast wall (%.2f km)"), Bk));
		const bool b2 = Furn(1.2, 3, Vk, Bk, Sv, Sr, OnRoad, Fe);     // 1.2 m per m: the cut face rises 6-9 m at 4.5-7 m out; three roads, three dice
		C.Check(b2 && Bk > 0.2 && Sr > 0.0 && OnRoad == 0, FString::Printf(TEXT("K28 a 50 degree sidehill: breast walls along the hill side (game +y) of at least one of three trunks (%.2f km, side %.1f), none on the road (%s)"), Bk, Sr, *Fe));
		const bool b3 = Furn(0.0, 1, Vk, Bk, Sv, Sr, OnRoad, Fe);     // flat
		C.Check(b3 && Vk < 1e-6 && Bk < 1e-6, FString::Printf(TEXT("K28 break: flat ground gets no barrier and no wall (%.2f / %.2f km)"), Vk, Bk));
		// K28b (producer 31 Oct, the frames: "one continuous plain-white concrete wall"): on the hill classes the valley barrier is W-beam or parapet BLOCKS, never the continuous concrete
		// wall; the blocks 2-4 m long with 0.6-1.0 m gaps (IRC:SP:48-2023 cl. 2.7.4: "protective parapets with intermittent gaps"; the sizes from the Kumaon photos: design values), knee high
		// (0.6 m, the usual parapet size of IRC:52-2019 Table 6.2 note 5), whitewashed with a black base or white-black (the photos), never BRO yellow-black; the route's sides are accounted apart
		{
			FCorridor Pc; Pc.Spec.StepM = 5.0;
			FHtsOsmWayRec W101; W101.Id = 101;
			for (int32 k = 0; k < 12; ++k) { const double Y = -220.0 + 40.0 * k; Pc.Roads.Add(RdRoad(TEXT("trunk"), { 1 + 2 * k, 2 + 2 * k }, { FVector2d(-200, Y), FVector2d(200, Y) }, 1000.05 - 0.6 * Y)); Pc.Roads.Last().Width.FinalM = 7.0; }
			Pc.Roads[0].Source = &W101; Pc.Roads[0].bOnRoute = true;
			FTerrain Pt; Hill(0.6, Pt);
			HtsCorridorRoads::FResult Pr; FString Pe;
			const bool bP = HtsCorridorRoads::Build(Pc, Pt, Pr, Pe, nullptr, nullptr, true);
			const FHtsFurnitureStats& Fs = Pr.FurnitureStats;
			C.Check(bP && Fs.KmConcrete < 1e-9 && Fs.KmParapet > 0.3 && Fs.PrpPieces >= 40, FString::Printf(TEXT("K28b twelve trunks on a 31 degree sidehill: no continuous concrete wall (%.2f km), parapet blocks on %.2f km (%d full pieces) (%s)"), Fs.KmConcrete, Fs.KmParapet, Fs.PrpPieces, *Pe));
			C.Check(bP && Fs.PrpPieces > 0 && Fs.PrpLenMinM >= 1.9 && Fs.PrpLenMaxM <= 4.1 && Fs.PrpGapMinM >= 0.55 && Fs.PrpGapMaxM <= 1.05 && Fs.PrpHMinM >= 0.54 && Fs.PrpHMaxM <= 0.66,
				FString::Printf(TEXT("K28b the blocks are 2-4 m long (%.2f..%.2f), the gaps 0.6-1.0 m (%.2f..%.2f), the height 0.6 m (%.2f..%.2f)"), Fs.PrpLenMinM, Fs.PrpLenMaxM, Fs.PrpGapMinM, Fs.PrpGapMaxM, Fs.PrpHMinM, Fs.PrpHMaxM));
			C.Check(bP && (Fs.PrpStyles & 4) == 0 && (Fs.PrpStyles & 2) && (Fs.PrpStyles & 8), FString::Printf(TEXT("K28b the paint: whitewash + black base and white-black blocks, never BRO yellow-black (styles seen %d)"), Fs.PrpStyles));
			C.Check(bP && Fs.KmRouteSides > 0.79 && Fs.KmRouteSides < 0.81 && Fs.KmRouteWarranted > 0.2 && Fs.KmRouteWarranted <= Fs.KmRouteSides + 1e-9 && Fs.KmRouteBarrier <= Fs.KmRouteWarranted + 1e-9,
				FString::Printf(TEXT("K28b the route (way 101, 400 m): %.3f km of road sides, %.3f km warranted on the valley side, %.3f km with a barrier"), Fs.KmRouteSides, Fs.KmRouteWarranted, Fs.KmRouteBarrier));
		}
	}
	// K29 the ground stays under the road EDGES between stations too (main_look9, the whole square: one trace of 12,074 hit the landscape at the edge of a 3 m road: the carve sinks the band
	// under the CENTRELINE, the crown puts the edge 2.5 % x hw lower, and the seat only knew the cells that hold a strip vertex, so a cell between two stations was missed)
	{
		FCorridor Ec; Ec.Spec.StepM = 5.0;
		Ec.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-150, 0), FVector2d(150, 0) }, 1000.05));
		Ec.Roads[0].Width.FinalM = 7.0;
		FTerrain Et; Et.Verts = 129; Et.QuadM = 4.0; Et.X0 = -256.0; Et.Y0 = 256.0; Et.ActorZM = 1000.0; Et.ZScale = 280.0; Et.R16.Init(32768, 129 * 129);   // the square's z scale: a 16-bit step is 2.19 cm (100 hid the coincidence) Et.R16.Init(32768, 129 * 129);
		HtsCorridorRoads::FResult Er; FString Ee;
		const bool bE = HtsCorridorRoads::Build(Ec, Et, Er, Ee);
		double Worst9 = -1e9; int32 Nn9 = 0;
		if (bE)
		{
			TArray<float> Cz9; Cz9.SetNum(Er.Carved.R16.Num()); for (int32 i = 0; i < Cz9.Num(); ++i) Cz9[i] = float(Er.Frame.Geo.U16ToGameZ(Er.Carved.R16[i]));
			const FHtsHeightField Gd9(Er.Frame.Geo, MoveTemp(Cz9));
			for (const FHtsStrip& St : Er.Strips.Strips) for (int32 s = 0; s + 1 < St.Stations(); ++s) for (int32 c = 0; c < St.Columns(); ++c) for (int32 k = 1; k < 5; ++k)
			{
				const FVector3d V = FMath::Lerp(St.Vert(s, c), St.Vert(s + 1, c), k / 5.0);
				if (FMath::Abs(V.X) > 120.0) continue;
				Worst9 = FMath::Max(Worst9, Gd9.At(V.X, V.Y) - V.Z); ++Nn9;
			}
		}
		C.Check(bE && Nn9 > 50 && Worst9 <= -0.04, FString::Printf(TEXT("K29 the carved ground between stations stays at least 4 cm under every column of a 7 m crowned road (worst %.3f m over %d points) %s"), Worst9, Nn9, *Ee));
	}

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
	// G1 a bridge between two roads, and an X crossing (a residential road across the tertiary at a shared node)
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
		C.Check(bOk, FString::Printf(TEXT("G1 bridge corridor and terrain (%s)"), *E));
		if (bOk)
		{
			FHtsRoadNetwork Nb; HtsCorridorRoads::FNetStats Sb;
			HtsCorridorRoads::ToNetwork(Cb, HtsCorridorRoads::MakeFrame(Tb), Nb, Sb);
			C.Check(Sb.Pieces == 6 && Sb.Junctions == 1 && Nb.Junctions.Num() == 1 && Nb.Junctions[0].Arms.Num() == 4 && Sb.Joints == 2, FString::Printf(TEXT("G1 6 pieces, one 4-arm crossing, 2 joints at the deck ends (got %d pieces, %d junctions, %d joints, %d skipped, %d corridor roads)"), Sb.Pieces, Sb.Junctions, Sb.Joints, Sb.Skipped, Cb.Roads.Num()));
			HtsCorridorRoads::FResult Rb;
			const bool bB = HtsCorridorRoads::Build(Cb, Tb, Rb, E);
			int32 NbDeck = 0; for (const FHtsStrip& Sd : Rb.Strips.Strips) NbDeck += Sd.bBridge && Sd.Stations() >= 2;      // G14i: the deck strips themselves (the mesher counts bridges only with its generic structures, off in the corridor)
			C.Check(bB && NbDeck >= 1 && Rb.WidthWorstM <= 1e-3 && Rb.NarrowedStations == 0, FString::Printf(TEXT("R7 the deck is built and every station keeps the record width (%d deck strips, worst %.4f m) %s"), NbDeck, Rb.WidthWorstM, *E));
			C.Check(bB && Rb.Mesh.PadsBuilt == 1 && Rb.BuriedWorstM < 0.0, FString::Printf(TEXT("R7 the crossing has its surface, no edge under the ground (pads %d, buried %.3f m)"), Rb.Mesh.PadsBuilt, Rb.BuriedWorstM));
		}
	}
	// K30 the ground-use layer (FGroundUse = the landscape material's GroundTex at 1:1). Grass grew through the road (t8_hairpin_near, 30 Oct): the corridor's material instance had no
	// road-distance data and its verge rule was off, so the grass weight was 1 on the carriageway. The build now writes a signed distance field from the carriageway edges and the
	// junction surfaces; read bilinearly as the material reads it, the formation band (carriageway + shoulder + drain) must stay under VergeBareM (2.5 m: no grass), open ground
	// 6 m out must read over VergeGrassM (4 m: grass), a junction surface reads negative, a cut or fill face is bare (A), and the files round-trip.
	{
		const double VergeBareM = 2.5, VergeGrassM = 4.0;     // HtsCorridorMaterial::Params
		FCorridor Gc; Gc.Spec.StepM = 5.0;
		Gc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, 0), FVector2d(200, 0) }, 1000.05)); Gc.Roads.Last().Width.FinalM = 7.0;                                   // east-west, two lanes
		Gc.Roads.Add(RdRoad(TEXT("tertiary"), { 3, 2, 4 }, { FVector2d(200, -200), FVector2d(200, 0), FVector2d(200, 200) }, 1000.05)); Gc.Roads.Last().Width.FinalM = 5.5;     // north-south through node 2: a junction
		Gc.Roads.Add(RdRoad(TEXT("unclassified"), { 5, 6 }, { FVector2d(-200, -200), FVector2d(0, -80) }, 1000.05)); Gc.Roads.Last().Width.FinalM = 3.75;                        // 31 degrees to the texel grid, single lane
		FTerrain Gt; Gt.Verts = 129; Gt.QuadM = 4.0; Gt.X0 = -256.0; Gt.Y0 = 256.0; Gt.ActorZM = 1000.0; Gt.ZScale = 100.0; Gt.R16.Init(32768, 129 * 129);
		HtsCorridorRoads::FResult Gr; FString Ge;
		const bool bG = HtsCorridorRoads::Build(Gc, Gt, Gr, Ge);
		const HtsCorridorRoads::FGroundUse& Gu = Gr.GroundUse;
		C.Check(bG && Gu.Size == 128 && FMath::IsNearlyEqual(Gu.TexelM, 4.0) && Gu.X0 == -256.0 && Gu.Y0 == 256.0 && Gu.Rgba.Num() == 128 * 128 * 4, FString::Printf(TEXT("K30 the layer covers the 129-vertex square with 128 texels of 4 m (size %d, texel %.2f) %s"), Gu.Size, Gu.TexelM, *Ge));
		// the band of every road, read as the material reads it: samples every 0.25 m across, every 2 m along
		auto BandWorst = [&](const FVector2d& A, const FVector2d& B, double Hw, double BandM, double& OutOnRoad)
		{
			double Worst = -1e9; OutOnRoad = -1e9;
			const FVector2d T = (B - A) / (B - A).Size(), Nn(-T.Y, T.X);
			for (double s = 10.0; s < (B - A).Size() - 10.0; s += 2.0) for (double u = -(Hw + BandM); u <= Hw + BandM + 1e-9; u += 0.25)
			{
				const FVector2d P = A + T * s + Nn * u;
				const double D = Gu.DistAt(P.X, P.Y);
				Worst = FMath::Max(Worst, D);
				if (FMath::Abs(u) <= Hw) OutOnRoad = FMath::Max(OutOnRoad, D);
			}
			return Worst;
		};
		double OnRoad = 0.0;
		const double W1 = bG ? BandWorst(FVector2d(-200, 0), FVector2d(200, 0), 3.5, 1.5 + 0.6, OnRoad) : 1e9;                      // trunk: shoulder 1.5 (IRC:52 Table 6.2) + drain 0.6
		C.Check(bG && W1 <= VergeBareM && OnRoad <= 0.5, FString::Printf(TEXT("K30 the 7 m trunk's formation band reads under VergeBareM everywhere (worst %.2f m, on the carriageway %.2f m)"), W1, OnRoad));
		const double W2 = bG ? BandWorst(FVector2d(-200, -200), FVector2d(0, -80), 1.875, 1.0 + 0.6, OnRoad) : 1e9;                 // the diagonal single lane (unclassified): shoulder 1.0 + drain 0.6
		C.Check(bG && W2 <= VergeBareM && OnRoad <= 0.5, FString::Printf(TEXT("K30 the diagonal 3.75 m road's band reads under VergeBareM between the texels too (worst %.2f m, on the carriageway %.2f m)"), W2, OnRoad));
		const double Open6 = bG ? Gu.DistAt(-100.0, 3.5 + 6.0) : 0.0, Open60 = bG ? Gu.DistAt(-100.0, 60.0) : 0.0;
		C.Check(bG && Open6 > VergeGrassM && Open6 < 8.0 && Open60 > 27.0, FString::Printf(TEXT("K30 open ground 6 m beyond the edge reads %.2f m (grass), 60 m out %.2f m (the encoding's top)"), Open6, Open60));
		const double Jc = bG ? Gu.DistAt(200.0, 0.0) : 1.0, Jk = bG ? Gu.DistAt(196.5, 3.5) : 1.0;
		C.Check(bG && Jc < 0.0 && Jk < VergeBareM, FString::Printf(TEXT("K30 the junction surface reads negative at its centre (%.2f m) and bare in its kerb return (%.2f m)"), Jc, Jk));
		int64 BareFlat = 0; if (bG) for (int64 i = 3; i < Gu.Rgba.Num(); i += 4) BareFlat += Gu.Rgba[i] ? 1 : 0;
		C.Check(bG && BareFlat == 0 && Gu.RoadTexels > 100, FString::Printf(TEXT("K30 flat ground: no texel is a face (%lld), %lld texels are road"), BareFlat, Gu.RoadTexels));
		// a 31 degree sidehill (K28's): the cut face above the hill-side band and the fill face below the valley-side band are bare, the far slope is not
		FCorridor Hc; Hc.Spec.StepM = 5.0;
		Hc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, 0), FVector2d(200, 0) }, 1000.05)); Hc.Roads.Last().Width.FinalM = 7.0;
		FTerrain Ht; Ht.Verts = 129; Ht.QuadM = 4.0; Ht.X0 = -256.0; Ht.Y0 = 256.0; Ht.ActorZM = 1000.0; Ht.ZScale = 100.0; Ht.R16.SetNumUninitialized(129 * 129);
		for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) Ht.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - 0.6 * (Ht.Y0 - r * 4.0) * 12800.0 / Ht.ZScale), 0, 65535));   // z = 1000 - 0.6 y: grid -y rises (the cut side)
		HtsCorridorRoads::FResult Hr; FString He;
		const bool bH = HtsCorridorRoads::Build(Hc, Ht, Hr, He);
		auto AAt = [&](double X, double Y) { const int32 c = int32((X - Hr.GroundUse.X0) / Hr.GroundUse.TexelM), r = int32((Hr.GroundUse.Y0 - Y) / Hr.GroundUse.TexelM); return int32(Hr.GroundUse.Rgba[4 * (int64(r) * Hr.GroundUse.Size + c) + 3]); };
		const bool bHa = bH && Hr.GroundUse.Size > 0 && Hr.GroundUse.Rgba.Num() == 4 * int64(Hr.GroundUse.Size) * Hr.GroundUse.Size;     // (an empty layer must fail the check, not index it)
		const int32 ACut = bHa ? AAt(0.0, -6.0) : 0, AFill = bHa ? AAt(0.0, 6.0) : 0, AFar = bHa ? AAt(0.0, -60.0) : 1, ARoad = bHa ? AAt(0.0, 0.0) : 1;
		C.Check(bHa && ACut == 255 && AFill == 255 && AFar == 0 && ARoad == 0, FString::Printf(TEXT("K30 sidehill: the cut face (A %d) and the fill face (A %d) are bare, the far slope (A %d) and the road (A %d) are not; %lld bare texels %s"), ACut, AFill, AFar, ARoad, Hr.GroundUse.BareTexels, *He));
		// K30b (producer 31 Oct, Kakrighat: "the real road is cut into a steep rock face"): where the natural ground beyond the hill-side band rises at least 0.60 per metre (IRC:52-2019
		// cl. 2.1 steep terrain: the geology proxy) the cut face stands at the rock angle, 4 m up per metre out (IRC:SP:48-2023 cl. 1.4.1(b): soft rock 1/4:1 to 1/8:1 H:V; hard rock 80-90 deg),
		// elsewhere at the soil angle; the fill side and the road are not touched by the rule
		{
			FCorridor Rc; Rc.Spec.StepM = 5.0;
			Rc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, -0.5), FVector2d(200, -0.5) }, 1000.55)); Rc.Roads.Last().Width.FinalM = 7.0;      // the road at y 0.5 (game), on the hillside: the band edge (3.5 + 1.5 shoulder + 0.6 drain + the carve's extra) at 6.1-7.1 m, so the grid vertex at 8 m is 0.9-1.9 m beyond it, inside the carve's face reach
			FTerrain Rt; Rt.Verts = 129; Rt.QuadM = 4.0; Rt.X0 = -256.0; Rt.Y0 = 256.0; Rt.ActorZM = 1000.0; Rt.ZScale = 100.0; Rt.R16.SetNumUninitialized(129 * 129);
			for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) Rt.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - 1.0 * (Rt.Y0 - r * 4.0) * 12800.0 / Rt.ZScale), 0, 65535));   // z = 1000 - y (grid): a 45 degree sidehill, the hill side grid -y = game +y
			const HtsCorridorRoads::FFrame Rf = HtsCorridorRoads::MakeFrame(Rt);
			FHtsRoadNetwork Rn; HtsCorridorRoads::FNetStats Rns; HtsCorridorRoads::ToNetwork(Rc, Rf, Rn, Rns);
			for (FHtsRoad& Nr : Rn.Roads) Nr.ShoulderM = 1.5;      // as the mesher sets it before the corridor's carve (IRC:52 Table 6.2: the NH shoulder)
			TArray<float> Base; Base.SetNum(Rt.R16.Num()); for (int32 i2 = 0; i2 < Base.Num(); ++i2) Base[i2] = float(Rf.Geo.U16ToGameZ(Rt.R16[i2]));
			FHtsCarveInputs Ci; FHtsCarveStats Cs1, Cs2; TArray<float> Soil, Rock;
			FHtsCarveOptions Co = HtsCorridorRoads::CarveOptions(); Co.CutSlopeRock = 0.0;
			FHtsCarveOptions Cr = HtsCorridorRoads::CarveOptions(); Cr.CutSlopeRock = 4.0; Cr.RockCrossSlope = 0.60;
			const bool bCv = FHtsCarver::Carve(Rn, Ci, Base, Soil, Cs1, Rf.Geo, Co) && FHtsCarver::Carve(Rn, Ci, Base, Rock, Cs2, Rf.Geo, Cr) && Soil.Num() == Base.Num() && Rock.Num() == Base.Num();
			const int32 Ih = 66 * 129 + 64, If = 62 * 129 + 64, Ir = 64 * 129 + 64, Ib = 67 * 129 + 64;      // game (0, +8): the hill side 0.9-1.9 m beyond the band (soil cuts 3-5 m, rock 0-3 m); (0, -8): the fill side; (0, 0): the road; (0, +12): beyond the reach
			const double Dh = bCv ? Rock[Ih] - Soil[Ih] : 0.0;
			FString Prof; if (bCv) for (int32 rr = 58; rr <= 72; ++rr) Prof += FString::Printf(TEXT(" %d:%.1f/%.1f"), rr, Soil[rr * 129 + 64], Rock[rr * 129 + 64]);      // rows 58-72 at x 0: soil / rock (diagnosis)
			HtsCorridorRoads::FResult Rr2; FString Re2; const bool bB2 = HtsCorridorRoads::Build(Rc, Rt, Rr2, Re2);      // the same sidehill through Build (the corridor's options: rock 4.0): the carved rows for comparison
			if (bB2) { Prof += TEXT(" | Build:"); for (int32 rr = 62; rr <= 68; ++rr) Prof += FString::Printf(TEXT(" %d:%.1f"), rr, Rr2.Carved.HeightM(64, rr)); }
			C.Check(bCv && Dh >= 1.5 && Rock[Ih] <= Base[Ih] + 1e-3 && Soil[Ih] < Base[Ih] - 1.0 && FMath::Abs(Rock[If] - Soil[If]) < 1e-3 && FMath::Abs(Rock[Ir] - Soil[Ir]) < 1e-3 && FMath::Abs(Rock[Ib] - Soil[Ib]) < 1e-3 && HtsCorridorRoads::CarveOptions().CutSlopeRock >= 4.0,
				FString::Printf(TEXT("K30b a 45 degree sidehill: 0.9 m beyond the hill-side band the rock cut leaves the ground %.2f m higher than the soil cut (want >= 1.5; soil %.2f, rock %.2f, natural %.2f m), the fill side (%.2f vs %.2f) and the road unchanged; the corridor's rock angle %.1f; rows%s"), Dh, bCv ? Soil[Ih] : 0.0, bCv ? Rock[Ih] : 0.0, bCv ? Base[Ih] : 0.0, bCv ? Soil[If] : 0.0, bCv ? Rock[If] : 0.0, HtsCorridorRoads::CarveOptions().CutSlopeRock, *Prof));
		}
		// the files round-trip and a broken pair is refused
		const FString GuDir = Work / TEXT("ground_use_k30");
		IFileManager::Get().MakeDirectory(*GuDir, true);
		HtsCorridorRoads::FGroundUse GuBack; FString Se, Le;
		const bool bS = bG && HtsCorridorRoads::SaveGroundUse(Gu, GuDir / TEXT("ground_use.rgba8"), GuDir / TEXT("ground_use.json"), Se);
		const bool bL = bS && HtsCorridorRoads::LoadGroundUse(GuDir / TEXT("ground_use.json"), GuBack, Le);
		C.Check(bS && bL && GuBack.Size == Gu.Size && GuBack.Rgba == Gu.Rgba && FMath::IsNearlyEqual(GuBack.TexelM, Gu.TexelM) && GuBack.X0 == Gu.X0 && GuBack.Y0 == Gu.Y0 && FMath::IsNearlyEqual(GuBack.DistAt(-100.0, 9.5), Open6), FString::Printf(TEXT("K30 ground_use.rgba8 + .json round-trip (%s %s)"), *Se, *Le));
		FFileHelper::SaveStringToFile(TEXT("{\"size\":64,\"texel_m\":8.0,\"x0_m\":-256,\"y0_m\":256,\"file\":\"ground_use.rgba8\"}"), *(GuDir / TEXT("bad.json")));
		HtsCorridorRoads::FGroundUse Bad; FString Be;
		C.Check(bS && !HtsCorridorRoads::LoadGroundUse(GuDir / TEXT("bad.json"), Bad, Be) && !Be.IsEmpty(), FString::Printf(TEXT("K30 break: a json whose size does not match the raw file is refused (%s)"), *Be));
		C.Check(bG && FMath::IsFinite(Gu.DistAt(-5000.0, 5000.0)) && FMath::IsFinite(Gu.DistAt(1e6, -1e6)), TEXT("K30 break: a read outside the square clamps to the edge texel, no crash"));
	}
	// K31 the furniture's warrants from the codes (I1, 31 Oct 2026; HtsCorridorRoads::FurnitureOptions): a fill of 3 m or more gets a barrier (IRC:SP:73-2018 cl. 9.7.1(i)) and 2.5 m does not; the outside of
	// a curve of R <= 450 m on a trunk gets one with 20 m beyond the curve (same clause), the same curve on a tertiary road does not, a curve of R <= 150 m does on any road (IRC:SP:48-2023 cl. 10.9.3(c))
	// with 100 m beyond (IRC:119-2015 cl. 4.3.7); a warranted pocket of 20 m grows to a 50 m run (IRC:119-2015 cl. 4.9); on a trunk a warranted run is never left without a barrier
	{
		// flat ground with a step down of DropM beyond grid y = 7 (the formation band of a 7 m trunk ends 5.6 m from the centre: 3.5 + 1.5 + 0.6), over x in [PocketX0, PocketX1]
		auto Terrain = [](double DropM, double PocketX0, double PocketX1, HtsCorridor::FTerrain& T) { T.Verts = 129; T.QuadM = 4.0; T.X0 = -256.0; T.Y0 = 256.0; T.ActorZM = 1000.0; T.ZScale = 100.0; T.R16.SetNumUninitialized(129 * 129);
			for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) { const double Xx = T.X0 + c * 4.0, Yy = T.Y0 - r * 4.0; const double Dz = (Yy >= 7.0 && Xx >= PocketX0 && Xx <= PocketX1) ? DropM : 0.0; T.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - Dz * 12800.0 / T.ZScale), 0, 65535)); } };
		// one road of a class on that ground: the valley furniture's total length and its extent along x (the pieces' vertices in the game frame; x is the same in both frames)
		struct FK31 { double Km = 0.0, X0 = 1e9, X1 = -1e9; FString Stats; bool bOk = false; };
		auto Run = [&](const TCHAR* Highway, double Width, const TArray<FVector2d>& Plan, double DropM, double PocketX0, double PocketX1)
		{
			FK31 K;
			FCorridor Fc; Fc.Spec.StepM = 5.0;
			HtsCorridor::FRoad Rd; Rd.Highway = Highway; Rd.Width.FinalM = Width;
			for (int32 k = 0; k < Plan.Num(); ++k) Rd.NodeIds.Add(1 + k);          // one OSM node per plan vertex (the network needs them to match)
			TArray<FVector2d> Dense; HtsCorridor::Densify(Plan, 5.0, Dense);
			for (const FVector2d& V : Plan) Rd.OsmGrid.Add(FVector3d(V.X, V.Y, 1000.05));
			for (const FVector2d& V : Dense) { Rd.Centre.Add(FVector3d(V.X, V.Y, 1000.05)); Rd.DemZ.Add(1000.05); }
			Fc.Roads.Add(Rd);
			FTerrain Ft; Terrain(DropM, PocketX0, PocketX1, Ft);
			HtsCorridorRoads::FResult Fr; FString E;
			if (!HtsCorridorRoads::Build(Fc, Ft, Fr, E)) { K.Stats = E; return K; }
			K.bOk = true;
			K.Km = Fr.FurnitureStats.KmWBeam + Fr.FurnitureStats.KmConcrete + Fr.FurnitureStats.KmParapet + Fr.FurnitureStats.KmGuard;
			for (const auto& Cell : Fr.Cells->All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				if (Sl.Key != HtsSlots::Parapet && Sl.Key != HtsSlots::Steel && Sl.Key != HtsSlots::Concrete) continue;
				for (int32 Idx : Sl.Value) { K.X0 = FMath::Min(K.X0, Cell.Value.P[Idx].X); K.X1 = FMath::Max(K.X1, Cell.Value.P[Idx].X); }
			}
			K.Stats = Fr.FurnitureStats.ToString();
			return K;
		};
		const TArray<FVector2d> Straight = { FVector2d(-200, 0), FVector2d(200, 0) };
		const FK31 F32 = Run(TEXT("trunk"), 7.0, Straight, 3.2, -1e9, 1e9), F25 = Run(TEXT("trunk"), 7.0, Straight, 2.5, -1e9, 1e9);
		C.Check(F32.bOk && F32.Km > 0.3 && F25.bOk && F25.Km < 0.02, FString::Printf(TEXT("K31 a 3.2 m fill along a 400 m trunk gets a barrier (%.2f km), a 2.5 m fill does not (%.2f km): SP:73 cl. 9.7.1(i) (%s / %s)"), F32.Km, F25.Km, *F32.Stats, *F25.Stats));
		// a left turn of R = 300 m over 30 degrees between a 150 m leg and a 60 m leg, flat ground: the outside of the curve gets a barrier on a trunk (+ 20 m each way), nothing on a tertiary road
		auto Arc = [](double R, double Deg)
		{
			TArray<FVector2d> P;
			P.Add(FVector2d(-150.0, 0.0));
			for (double a = -90.0; a <= -90.0 + Deg + 1e-9; a += 5.0) P.Add(FVector2d(R * FMath::Cos(FMath::DegreesToRadians(a)), R + R * FMath::Sin(FMath::DegreesToRadians(a))));
			const FVector2d End = P.Last(), Dir(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)));
			P.Add(End + Dir * 60.0);
			return P;
		};
		const FK31 M300 = Run(TEXT("trunk"), 7.0, Arc(300.0, 30.0), 0.0, -1e9, 1e9), T300 = Run(TEXT("tertiary"), 5.5, Arc(300.0, 30.0), 0.0, -1e9, 1e9);
		C.Check(M300.bOk && M300.Km > 0.15 && M300.Km < 0.26 && M300.X0 < -10.0 && M300.X0 > -35.0 && M300.X1 > 158.0 && M300.X1 < 185.0, FString::Printf(TEXT("K31 the outside of a 300 m curve on a trunk gets a barrier over the arc + 20 m each way (%.2f km, x %.0f..%.0f; the arc spans x 0..150): SP:73 cl. 9.7.1(i) (%s)"), M300.Km, M300.X0, M300.X1, *M300.Stats));
		C.Check(T300.bOk && T300.Km < 0.02, FString::Printf(TEXT("K31 the same 300 m curve on a tertiary road gets none (%.2f km): not sharp, not a main road"), T300.Km));
		const FK31 T120 = Run(TEXT("tertiary"), 5.5, Arc(120.0, 60.0), 0.0, -1e9, 1e9);
		C.Check(T120.bOk && T120.Km > 0.2 && T120.X0 < -85.0 && T120.X0 > -115.0, FString::Printf(TEXT("K31 a 120 m curve on a tertiary road gets a barrier with 100 m before it (%.2f km, from x %.0f; the arc starts at x 0): SP:48 cl. 10.9.3(c), IRC:119 cl. 4.3.7 (%s)"), T120.Km, T120.X0, *T120.Stats));
		const FK31 Pk = Run(TEXT("trunk"), 7.0, Straight, 3.2, -10.0, 10.0);
		C.Check(Pk.bOk && Pk.Km >= 0.048 && Pk.X1 - Pk.X0 >= 48.0 && Pk.X1 - Pk.X0 <= 64.0, FString::Printf(TEXT("K31 a 20 m pocket of 3.2 m fill grows to a run of at least 50 m (%.0f m, %.3f km): IRC:119 cl. 4.9 (%s)"), Pk.X1 - Pk.X0, Pk.Km, *Pk.Stats));
		C.Check(F32.bOk && F32.Stats.Contains(TEXT("nothing 0.0 km")), FString::Printf(TEXT("K31 on a trunk no warranted stretch is left without a barrier (%s)"), *F32.Stats));
	}
	// K34 the culvert headwalls (env-gap's kit at the crossings' culvert sites, head 31 Oct): the barriers, parapets and walls leave a gap over a stretch of the road's way, and the audit counts the pieces found there (0)
	{
		auto Terrain34 = [](HtsCorridor::FTerrain& T) { T.Verts = 129; T.QuadM = 4.0; T.X0 = -256.0; T.Y0 = 256.0; T.ActorZM = 1000.0; T.ZScale = 100.0; T.R16.SetNumUninitialized(129 * 129);
			for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) { const double Yy = T.Y0 - r * 4.0; T.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - (Yy >= 7.0 ? 3.2 : 0.0) * 12800.0 / T.ZScale), 0, 65535)); } };
		// the test road has no OSM source: its way id is 0; it runs from x = -200 (s = 0) to x = 200, so s = 200 + x
		auto Gap = [&](int64 Way, double S, double HalfM, double& OutNearest, int32& OutInside, bool& OutBothSides, FString& OutErr, const FVector2d* AtGame = nullptr)
		{
			FCorridor Fc; Fc.Spec.StepM = 5.0;
			Fc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, 0), FVector2d(200, 0) }, 1000.05)); Fc.Roads.Last().Width.FinalM = 7.0;
			FTerrain Ft; Terrain34(Ft);
			HtsCorridorRoads::FResult Fr;
			FHtsFurnitureKeepOut K; K.Way = Way; K.S = S; K.HalfM = HalfM; if (AtGame) { K.At = *AtGame; K.bHasAt = true; }
			TArray<FHtsFurnitureKeepOut> Ko = { K };
			if (!HtsCorridorRoads::Build(Fc, Ft, Fr, OutErr, nullptr, &Ko)) return false;
			const double Xc = S - 200.0;
			OutNearest = 1e9; bool bLeft = false, bRight = false;
			for (const auto& Cell : Fr.Cells->All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				if (Sl.Key != HtsSlots::Parapet && Sl.Key != HtsSlots::Steel && Sl.Key != HtsSlots::Concrete) continue;
				for (int32 Idx : Sl.Value) { const double X = Cell.Value.P[Idx].X; OutNearest = FMath::Min(OutNearest, FMath::Abs(X - Xc)); bLeft |= X < Xc - 4.0; bRight |= X > Xc + 4.0; }
			}
			OutInside = Fr.FurnitureInKeepOut; OutBothSides = bLeft && bRight; OutErr = Fr.FurnitureStats.ToString();
			return true;
		};
		double Near = 0.0; int32 Inside = 0; bool bBoth = false; FString Ke;
		const bool bK = Gap(0, 200.0, 2.5, Near, Inside, bBoth, Ke);
		// the samples are 1 m apart (FurnitureOptions): a sample whose piece could reach into the gap, or whose chainage the audit measures up to 0.25 m differently on a bend (the first
		// template run with 2,398 gaps flagged 29 pieces at along 2.17-2.25 m), is cleared too: the free samples start beyond HalfM + 0.5 m + 0.25 m (3.25 for the 5 m gap, 4.25 for the 7 m one), so the nearest piece lies within one sample beyond that
		C.Check(bK && Near > 3.25 && Near <= 4.3 && Inside == 0 && bBoth, FString::Printf(TEXT("K34 a 5 m gap at s = 200 of the way: the nearest piece beyond 3.25 m and within a sample of it (%.2f), %d inside the audit discs, the run goes on both sides (%s)"), Near, Inside, *Ke));
		const bool bK2 = Gap(0, 143.7, 3.5, Near, Inside, bBoth, Ke);
		C.Check(bK2 && Near > 4.25 && Near <= 5.3 && Inside == 0 && bBoth, FString::Printf(TEXT("K34 a 7 m gap at s = 143.7 (between the samples): nearest piece beyond 4.25 m and within a sample of it (%.2f), %d inside, both sides"), Near, Inside));
		const bool bF = Gap(999, 200.0, 2.5, Near, Inside, bBoth, Ke);
		C.Check(bF && Near < 1.0 && Inside == 0, FString::Printf(TEXT("K34 break: a keep-out of another way leaves the run whole (nearest piece %.2f m from s = 200)"), Near));
		// K34d a headwall at a free road end (env-gap's spacing rule put 14 of 2,358 there, 31 Oct 06:05): the road-closed end barrier (BuildEnd, EndBackM before the end) must yield to the gap too
		const bool bE = Gap(0, 398.0, 2.5, Near, Inside, bBoth, Ke);
		C.Check(bE && Inside == 0 && Near > 3.25, FString::Printf(TEXT("K34d a 5 m gap at s = 398 of a 400 m road: nothing inside it at the road end, nearest piece %.2f m, %d inside (%s)"), Near, Inside, *Ke));
		// K34e a headwall of ANOTHER way whose spot lies on this road (a junction: the third template run found 14 parapet posts of a side road inside such gaps): the gap is spatial too.
		// The test road runs along x in the grid; its game-frame point at s = 200 is the frame's GridToGame of grid (0, 0)
		const HtsCorridorRoads::FFrame Fe = HtsCorridorRoads::MakeFrame(*[&]() { static FTerrain Te; Terrain34(Te); return &Te; }());
		const FVector3d AtG = Fe.GridToGame(FVector3d(0.0, 0.0, 0.0));
		const FVector2d AtGame(AtG.X, AtG.Y);
		const bool bS = Gap(999, 200.0, 2.5, Near, Inside, bBoth, Ke, &AtGame);
		C.Check(bS && Inside == 0 && Near > 3.25 && bBoth, FString::Printf(TEXT("K34e a keep-out keyed to another way, with its spot on this road at s = 200: the run leaves a gap there (nearest piece %.2f m, %d inside)"), Near, Inside));
		// K34g a ONE-SIDED gap (env-gap's headwalls carry their side; a culvert's gap spans the road): a ridge road with valley furniture on both sides, a headwall at the left edge (grid +y) at s = 200:
		// the left run opens, the right run stays whole (the fifth template run of 31 Oct flagged 14 pieces of the opposite side of their road)
		{
			auto TerrainG = [](HtsCorridor::FTerrain& T) { T.Verts = 129; T.QuadM = 4.0; T.X0 = -256.0; T.Y0 = 256.0; T.ActorZM = 1000.0; T.ZScale = 100.0; T.R16.SetNumUninitialized(129 * 129);
				for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) { const double Yy = T.Y0 - r * 4.0; T.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - (FMath::Abs(Yy) >= 7.0 ? 3.2 : 0.0) * 12800.0 / T.ZScale), 0, 65535)); } };
			FCorridor Fc; Fc.Spec.StepM = 5.0;
			Fc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, 0), FVector2d(200, 0) }, 1000.05)); Fc.Roads.Last().Width.FinalM = 7.0;
			FTerrain Ft; TerrainG(Ft);
			const HtsCorridorRoads::FFrame Fg = HtsCorridorRoads::MakeFrame(Ft);
			const FVector3d AtG3 = Fg.GridToGame(FVector3d(0.0, 4.2, 0.0));      // the headwall spot: the left edge (3.5) + 0.7
			FHtsFurnitureKeepOut K; K.Way = 0; K.S = 200.0; K.HalfM = 2.5; K.At = FVector2d(AtG3.X, AtG3.Y); K.bHasAt = true; K.bFullWidth = false;
			TArray<FHtsFurnitureKeepOut> Ko = { K };
			HtsCorridorRoads::FResult Fr; FString Fe3;
			const bool bOk = HtsCorridorRoads::Build(Fc, Ft, Fr, Fe3, nullptr, &Ko);
			double NearL = 1e9, NearR = 1e9; int32 Left = 0, Right = 0;
			if (bOk) for (const auto& Cell : Fr.Cells->All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				if (Sl.Key != HtsSlots::Parapet && Sl.Key != HtsSlots::Steel && Sl.Key != HtsSlots::Concrete) continue;
				for (int32 Idx : Sl.Value) { const FVector3d G = Fg.GameToGrid(Cell.Value.P[Idx]); if (G.Y > 0) { ++Left; NearL = FMath::Min(NearL, FMath::Abs(G.X)); } else { ++Right; NearR = FMath::Min(NearR, FMath::Abs(G.X)); } }
			}
			C.Check(bOk && Left > 0 && Right > 0 && NearL > 3.25 && NearR < 1.0 && Fr.FurnitureInKeepOut == 0, FString::Printf(TEXT("K34g a one-sided gap at the left edge: the left run opens (nearest piece %.2f m), the right run stays whole (nearest %.2f m), 0 inside (%d) (%s)"), NearL, NearR, Fr.FurnitureInKeepOut, *Fe3));
		}
		// K34f two hairpin legs: the lower leg A at y = 0 (3 m wide), the upper leg B at y = +6 on a bench 4 m higher, the ground rising between them, so B's valley furniture faces A at 1.8 m from
		// B's centre line = 4.2 m from A's; a headwall gap of A at its uphill edge (y = 2.2, 5 m wide) must also clear B's pieces, which stand 2.0 m from the gap's middle (the fourth template run
		// of 31 Oct found 239 such pieces of neighbouring roads inside gaps). The gap is keyed to A (way 0): only the spatial rule can reach B
		{
			auto TerrainF = [](HtsCorridor::FTerrain& T) { T.Verts = 129; T.QuadM = 4.0; T.X0 = -256.0; T.Y0 = 256.0; T.ActorZM = 1000.0; T.ZScale = 100.0; T.R16.SetNumUninitialized(129 * 129);
				for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) { const double Yy = T.Y0 - r * 4.0; const double Z = 4.0 * FMath::Clamp((Yy - 2.0) / 4.0, 0.0, 1.0); T.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 + Z * 12800.0 / T.ZScale), 0, 65535)); } };
			FCorridor Fc; Fc.Spec.StepM = 5.0;
			Fc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, 0), FVector2d(200, 0) }, 1000.05)); Fc.Roads.Last().Width.FinalM = 3.0;
			FHtsOsmWayRec WayB; WayB.Id = 77;        // B is another OSM way (both test roads would otherwise share way 0, and the keyed rule would cut B by accident)
			Fc.Roads.Add(RdRoad(TEXT("trunk"), { 3, 4 }, { FVector2d(-200, 6), FVector2d(200, 6) }, 1004.05)); Fc.Roads.Last().Width.FinalM = 3.0; Fc.Roads.Last().Source = &WayB;
			FTerrain Ft; TerrainF(Ft);
			const HtsCorridorRoads::FFrame Ff = HtsCorridorRoads::MakeFrame(Ft);
			const FVector3d AtG2 = Ff.GridToGame(FVector3d(0.0, 2.2, 0.0));
			FHtsFurnitureKeepOut K; K.Way = 0; K.S = 200.0; K.HalfM = 2.5; K.At = FVector2d(AtG2.X, AtG2.Y); K.bHasAt = true;
			TArray<FHtsFurnitureKeepOut> Ko = { K };
			HtsCorridorRoads::FResult Fr; FString Fe2;
			const bool bOk = HtsCorridorRoads::Build(Fc, Ft, Fr, Fe2, nullptr, &Ko);
			// B's pieces: furniture vertices between the legs (game y between A's edge and B's edge), far from the gap and near it
			int32 FarB = 0, NearB = 0;
			if (bOk) for (const auto& Cell : Fr.Cells->All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				if (Sl.Key != HtsSlots::Parapet && Sl.Key != HtsSlots::Steel && Sl.Key != HtsSlots::Concrete) continue;
				for (int32 Idx : Sl.Value) { const FVector3d G = Ff.GameToGrid(Cell.Value.P[Idx]); if (G.Y > 2.5 && G.Y < 5.5) { if (FMath::Abs(G.X) > 20.0) ++FarB; if (FMath::Abs(G.X) <= 2.25) ++NearB; } }
			}
			C.Check(bOk && FarB > 0 && NearB == 0 && Fr.FurnitureInKeepOut == 0, FString::Printf(TEXT("K34f hairpin legs: the upper leg's furniture faces the lower leg (%d vertices far from the gap), none of it within 2.25 m of the gap's middle (%d), the audit counts 0 inside (%d) (%s)"), FarB, NearB, Fr.FurnitureInKeepOut, *Fe2));
		}
	}
	// K40 (producer 1 Nov, the corridor from the side: "the road is too above from the ground"): the strip's apron was a vertical face from the edge down to the ground (0.6-8 m), a brown wall
	// wherever the 4 m landscape grid lies under the edge. With a verge band (the corridor: FHtsMesherOptions VergeBandM = the carve's flat verge, VergeBankH = its fill slope 2H:1V, IRC:SP:73-2018
	// cl. 4.2.3.2) the edge goes on level over the band, then down the bank to the ground: the carve's own fill, no wall. Where the ground stands above the band (the hill side) the buried face
	// stays; band 0 = the 19:1 maps' vertical apron, unchanged
	{
		struct FApron { double Reach = -1e9, Low = 1e9, WallM2 = 0.0, BankM2 = 0.0, BankDegM2 = 0.0; int32 BandVerts = 0, Tris = 0; double BandZLo = 1e9, BandZHi = -1e9; };
		// the Skirt triangles of one side (Side -1: game y < Ym) within Win of Xm: reach beyond the edge (Half), the lowest vertex, the visible (centroid 5 cm over the ground) faces steeper
		// than 60 deg (a wall) and between 10 and 60 deg (a bank, with its mean slope), the vertices at the band's outer edge
		auto Measure = [](const FHtsMeshCells& Cells, const FHtsHeightField& G, double Xm, double Ym, double Half, double Win, int32 Side, double Band, FApron& A)
		{
			for (const auto& Cell : Cells.All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				if (Sl.Key != HtsSlots::Skirt) continue;
				for (int32 t = 0; t + 2 < Sl.Value.Num(); t += 3)
				{
					const FVector3d& Pa = Cell.Value.P[Sl.Value[t]]; const FVector3d& Pb = Cell.Value.P[Sl.Value[t + 1]]; const FVector3d& Pc = Cell.Value.P[Sl.Value[t + 2]];
					const FVector3d Ct = (Pa + Pb + Pc) / 3.0;
					if (FMath::Abs(Ct.X - Xm) > Win || (Ct.Y - Ym) * Side <= 0.0) continue;
					for (const FVector3d* Pv : { &Pa, &Pb, &Pc })
					{
						const double Lat = FMath::Abs(Pv->Y - Ym) - Half;
						A.Reach = FMath::Max(A.Reach, Lat); A.Low = FMath::Min(A.Low, Pv->Z);
						if (Band > 0.0 && FMath::Abs(Lat - Band) <= 0.02) { ++A.BandVerts; A.BandZLo = FMath::Min(A.BandZLo, Pv->Z); A.BandZHi = FMath::Max(A.BandZHi, Pv->Z); }
					}
					++A.Tris;
					const FVector3d Nt = FVector3d::CrossProduct(Pb - Pa, Pc - Pa);
					const double Area = 0.5 * Nt.Size();
					if (Area < 1e-6 || Ct.Z <= G.At(Ct.X, Ct.Y) + 0.05) continue;
					const double Nz = FMath::Abs(Nt.Z) / Nt.Size();
					if (Nz < 0.5) A.WallM2 += Area;
					else if (Nz < FMath::Cos(FMath::DegreesToRadians(10.0))) { A.BankM2 += Area; A.BankDegM2 += Area * FMath::RadiansToDegrees(FMath::Acos(Nz)); }
				}
			}
		};
		// unit: one strip by itself, the 7 m road at z 1003 along game x, over a ground given as a function of game y
		FTerrain T40; T40.Verts = 129; T40.QuadM = 4.0; T40.X0 = -256.0; T40.Y0 = 256.0; T40.ActorZM = 1000.0; T40.ZScale = 100.0; T40.R16.Init(32768, 129 * 129);
		const HtsCorridorRoads::FFrame F40 = HtsCorridorRoads::MakeFrame(T40);
		auto Strip = [&](double Band, double BankH, TFunctionRef<double(double)> GroundAtY, FApron& Neg, FApron& Pos, double& OutEdgeZ)
		{
			TArray<float> Gz; Gz.SetNum(129 * 129);
			const double Corner = F40.Geo.LandscapeCornerM(), Q = F40.Geo.LandscapeQuadM;
			for (int32 j = 0; j < 129; ++j) for (int32 i = 0; i < 129; ++i) Gz[j * 129 + i] = static_cast<float>(GroundAtY(Corner + j * Q));
			const FHtsHeightField G(F40.Geo, MoveTemp(Gz));
			FHtsRoad R; R.Cls = 0; R.Width = 7.0; R.ShoulderM = 0.0; R.Pts = { FVector3d(-100, 0, 1003), FVector3d(100, 0, 1003) };
			FHtsStrip St; St.Init(R, R.Pts, 0, false); St.VergeBandM = Band; St.VergeBankH = BankH; St.Build();
			FHtsMeshCells Cells(F40.Geo);
			St.AddToCells(Cells, &G);
			OutEdgeZ = St.Vert(St.Stations() / 2, 0).Z;
			Neg = FApron(); Pos = FApron();
			Measure(Cells, G, 0.0, 0.0, 3.5, 60.0, -1, Band, Neg); Measure(Cells, G, 0.0, 0.0, 3.5, 60.0, 1, Band, Pos);
		};
		FApron An, Ap; double Ez = 0.0;
		Strip(0.0, 0.0, [](double) { return 1000.0; }, An, Ap, Ez);
		C.Check(An.Reach < 1e-6 && Ap.Reach < 1e-6 && FMath::Abs(An.Low - 999.95) < 2e-3 && FMath::Abs(Ap.Low - 999.95) < 2e-3,
			FString::Printf(TEXT("K40 no band (the 19:1 maps): the apron is the vertical face at the edge (reach %.3f / %.3f m) down to 5 cm under the ground (lowest %.3f / %.3f, want 999.950)"), An.Reach, Ap.Reach, An.Low, Ap.Low));
		Strip(0.6, 2.0, [](double) { return 1000.0; }, An, Ap, Ez);
		{
			const double ZB = Ez - 0.04 * 0.6, Want = 0.6 + 2.0 * (ZB - 1000.0) + 0.6;      // + the run-on: 0.3 m into the ground along the 2:1 line
			const double DegN = An.BankM2 > 0.0 ? An.BankDegM2 / An.BankM2 : 0.0, DegP = Ap.BankM2 > 0.0 ? Ap.BankDegM2 / Ap.BankM2 : 0.0;
			C.Check(FMath::Abs(An.Reach - Want) < 0.05 && FMath::Abs(Ap.Reach - Want) < 0.05 && An.WallM2 < 0.01 && Ap.WallM2 < 0.01,
				FString::Printf(TEXT("K40 band 0.6 m + bank 2H:1V over ground 2.9 m below the edge: the bank meets the ground %.2f m beyond the edge (%.3f / %.3f), no visible wall (%.3f / %.3f m2)"), Want, An.Reach, Ap.Reach, An.WallM2, Ap.WallM2));
			C.Check(An.BandVerts > 0 && Ap.BandVerts > 0 && FMath::Abs(An.BandZLo - ZB) < 0.01 && FMath::Abs(An.BandZHi - ZB) < 0.01 && FMath::Abs(DegN - 26.57) < 0.5 && FMath::Abs(DegP - 26.57) < 0.5,
				FString::Printf(TEXT("K40 the band's outer edge at road level - 4 %% (%d / %d vertices, z %.3f..%.3f, want %.3f), the bank at 26.6 deg (%.2f / %.2f deg over %.0f / %.0f m2)"), An.BandVerts, Ap.BandVerts, An.BandZLo, An.BandZHi, ZB, DegN, DegP, An.BankM2, Ap.BankM2));
		}
		// break: the ground falls away 1:1 from the edge, steeper than 2H:1V: the bank still lands on it, at twice the band's height over the ground (the fill wedge thins at 0.5 per metre)
		// (the ground is sampled on the 4 m rows: 1002.3 at 4 m out, 998.3 at 8 m, so 1002.2 under the band's outer edge and falling 1:1 beyond it)
		Strip(0.6, 2.0, [](double Y) { return 1002.8 - FMath::Max(FMath::Abs(Y) - 3.5, 0.0); }, An, Ap, Ez);
		{
			const double Gap = Ez - 0.04 * 0.6 - 1002.2, Low = 1002.2 - 2.0 * Gap - 0.3;
			C.Check(FMath::Abs(An.Reach - (0.8 + 2.0 * Gap)) < 0.05 && FMath::Abs(Ap.Reach - (0.8 + 2.0 * Gap)) < 0.05 && FMath::Abs(An.Low - Low) < 0.01 && FMath::Abs(Ap.Low - Low) < 0.01 && An.WallM2 < 0.01 && Ap.WallM2 < 0.01,
				FString::Printf(TEXT("K40 break, a 1:1 drop: the bank lands %.2f m beyond the edge (%.3f / %.3f), tucked 0.3 m into the ground (lowest %.3f / %.3f, want %.3f), no wall (%.3f / %.3f m2)"), 0.8 + 2.0 * Gap, An.Reach, Ap.Reach, An.Low, Ap.Low, Low, An.WallM2, Ap.WallM2));
		}
		// break: the ground 6 m under the edge, more than the bank can close within BankMaxM (8 m = 4 m of height: a retaining wall's drop, a bridge opening or a spike of the data): the vertical
		// face stays at the edge, nothing fans out over what lies beside the road (look26: a bank from a lane's 7.6 m spike reached over a truss's abutment line)
		Strip(0.6, 2.0, [](double) { return 997.0; }, An, Ap, Ez);
		C.Check(An.Reach < 1e-6 && Ap.Reach < 1e-6 && FMath::Abs(An.Low - 996.95) < 2e-3 && FMath::Abs(Ap.Low - 996.95) < 2e-3,
			FString::Printf(TEXT("K40 break, ground 6 m down: the vertical face at the edge (reach %.3f / %.3f) down to 5 cm under the ground (lowest %.3f / %.3f, want 996.950)"), An.Reach, Ap.Reach, An.Low, Ap.Low));
		// break: the ground stands above the band on both sides (a cut): the buried vertical face of 0.6 m, no band, no bank
		// (and with no bank anywhere on a side the face keeps the plain apron's two rows: as many triangles as with no band)
		{
			FApron Pn, Pp; double Ez0 = 0.0;
			Strip(0.0, 0.0, [](double Y) { return 1003.0 + FMath::Max(FMath::Abs(Y) - 3.5, 0.0); }, Pn, Pp, Ez0);
			Strip(0.6, 2.0, [](double Y) { return 1003.0 + FMath::Max(FMath::Abs(Y) - 3.5, 0.0); }, An, Ap, Ez);
			C.Check(An.Reach < 1e-6 && Ap.Reach < 1e-6 && FMath::Abs(An.Low - (Ez - 0.6)) < 2e-3 && FMath::Abs(Ap.Low - (Ez - 0.6)) < 2e-3 && An.Tris == Pn.Tris && Ap.Tris == Pp.Tris && Pn.Tris > 0,
				FString::Printf(TEXT("K40 break, a cut on both sides: the old 0.6 m face at the edge (reach %.3f / %.3f, lowest %.3f / %.3f, want %.3f), %d / %d triangles as the plain apron's %d / %d"), An.Reach, Ap.Reach, An.Low, Ap.Low, Ez - 0.6, An.Tris, Ap.Tris, Pn.Tris, Pp.Tris));
		}
		// integration: a 7 m trunk on a 31 degree sidehill through the corridor build (carve, seat, mesh on the carved ground): the valley side shows band + bank, no wall; the hill side no wall
		{
			FCorridor Vc; Vc.Spec.StepM = 5.0;
			Vc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { FVector2d(-200, 2.2), FVector2d(200, 2.2) }, 1000.05 - 0.6 * 2.2)); Vc.Roads.Last().Width.FinalM = 7.0;      // off the grid lines: the valley edge 2.3 m short of a vertex, where the 4 m grid hung the old apron 0.33 m over the ground
			FTerrain Vt; Vt.Verts = 129; Vt.QuadM = 4.0; Vt.X0 = -256.0; Vt.Y0 = 256.0; Vt.ActorZM = 1000.0; Vt.ZScale = 100.0; Vt.R16.SetNumUninitialized(129 * 129);
			for (int32 r = 0; r < 129; ++r) for (int32 c = 0; c < 129; ++c) Vt.R16[r * 129 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 - 0.6 * (Vt.Y0 - r * 4.0) * 12800.0 / Vt.ZScale), 0, 65535));   // z = 1000 - 0.6 y (grid)
			HtsCorridorRoads::FResult Vr; FString Ve;
			const bool bV = HtsCorridorRoads::Build(Vc, Vt, Vr, Ve) && Vr.Strips.Strips.Num() > 0;
			FApron Va, Ha; double Vez = 0.0, ZBv = 0.0; int32 NSt = 0;
			if (bV)
			{
				TArray<float> Cz40; Cz40.SetNum(Vr.Carved.R16.Num()); for (int32 i = 0; i < Cz40.Num(); ++i) Cz40[i] = static_cast<float>(Vr.Frame.Geo.U16ToGameZ(Vr.Carved.R16[i]));
				const FHtsHeightField Gd(Vr.Frame.Geo, MoveTemp(Cz40));
				const FHtsStrip& Sv = Vr.Strips.Strips[0];
				const FVector3d Mid = Sv.P[Sv.P.Num() / 2];
				Vez = Sv.Vert(Sv.Stations() / 2, 0).Z; ZBv = Vez - 0.04 * 0.6;
				for (const FVector3d& Ps : Sv.P) NSt += FMath::Abs(Ps.X - Mid.X) <= 60.0 ? 1 : 0;
				const int32 ValleySide = Gd.At(Mid.X, Mid.Y - 8.0) < Gd.At(Mid.X, Mid.Y + 8.0) ? -1 : 1;
				Measure(*Vr.Cells, Gd, Mid.X, Mid.Y, 3.5, 60.0, ValleySide, 0.6, Va); Measure(*Vr.Cells, Gd, Mid.X, Mid.Y, 3.5, 60.0, -ValleySide, 0.6, Ha);
				// the defect itself: the same strip with the vertical apron (band 0) over the same carved ground shows a wall on the valley side
				FHtsStrip Old = Sv; Old.VergeBandM = 0.0; Old.VergeBankH = 0.0;
				FHtsMeshCells OldCells(Vr.Frame.Geo); Old.AddToCells(OldCells, &Gd);
				FApron Vo; Measure(OldCells, Gd, Mid.X, Mid.Y, 3.5, 60.0, ValleySide, 0.0, Vo);
				C.Check(Vo.WallM2 > 10.0 && Vo.Reach < 1e-6, FString::Printf(TEXT("K40 the defect reproduced: the vertical apron shows %.1f m2 of wall over 120 m of the valley side"), Vo.WallM2));
			}
			const double DegV = Va.BankM2 > 0.0 ? Va.BankDegM2 / Va.BankM2 : 0.0;
			C.Check(bV && Va.WallM2 < 1.0 && Ha.WallM2 < 1.0 && Va.BankM2 > 10.0,
				FString::Printf(TEXT("K40 sidehill through the corridor build: no visible wall on the valley side (%.2f m2 over 120 m) nor the hill side (%.2f m2); the valley bank %.0f m2 at %.1f deg (the carve's fill face there: the hillside + 2H:1V) (%s)"), Va.WallM2, Ha.WallM2, Va.BankM2, DegV, *Ve));
			C.Check(bV && Va.BandVerts >= NSt && Va.BandZLo > ZBv - 0.05 && Va.BandZHi < ZBv + 0.05 && Va.Reach < 9.0 && Ha.Reach < 2.0,
				FString::Printf(TEXT("K40 sidehill: the valley band at road level (%d vertices for %d stations, z %.3f..%.3f, want %.3f), reach %.2f m valley, %.2f m hill"), Va.BandVerts, NSt, Va.BandZLo, Va.BandZHi, ZBv, Va.Reach, Ha.Reach));
		}
	}
}

/** K22 the whole square (producer, 30 Oct: every road in the box, tracks included): with SquareM set, every drivable way with nodes in the square (less MarginM) is a road, cut at
 *  the square's edge, a way that leaves and comes back is two roads; paths are not roads; without SquareM only the buffer of the route (as before). */
void CorridorSquare(FChecks& C, const FString& Work)
{
	using namespace HtsCorridor;
	using TP = TPair<FString, FString>;
	const FString Dem = Work / TEXT("dem_square");
	C.Check(RdWriteTile(Dem, [](int32 r, int32 c) { return int16(1500 - 3 * (r - 1440)); }), TEXT("K22 relief tile written"));
	FHtsCorridorOsm O; O.South = 29.5; O.West = 79.5; O.North = 29.7; O.East = 79.7;
	auto Node = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& N = O.Nodes.AddDefaulted_GetRef(); N.Id = Id; N.Lat = La; N.Lon = Lo; };
	auto Way = [&](int64 Id, TArray<int64> Refs, const TCHAR* Hw) { FHtsOsmWayRec& W = O.Ways.AddDefaulted_GetRef(); W.Id = Id; W.Refs = Refs; W.Tags.Keys.Add(TEXT("highway")); W.Tags.Values.Add(Hw); };
	Node(1, 29.600, 79.600); Node(2, 29.600, 79.605); Node(3, 29.600, 79.610);                                   // the route, 970 m
	Node(4, 29.605, 79.603); Node(5, 29.605, 79.607);                                                            // 550 m north: in the square, out of the buffer
	Node(6, 29.6005, 79.6052); Node(7, 29.604, 79.6052); Node(8, 29.620, 79.6052);                              // north out of the square (2.2 km)
	Node(9, 29.596, 79.600); Node(10, 29.596, 79.602); Node(11, 29.596, 79.620); Node(12, 29.595, 79.603); Node(13, 29.595, 79.601);   // out and back in
	Node(14, 29.602, 79.604); Node(15, 29.602, 79.606);                                                          // a path
	Way(10, { 1, 2, 3 }, TEXT("tertiary"));
	Way(20, { 4, 5 }, TEXT("residential"));
	Way(30, { 6, 7, 8 }, TEXT("track"));
	Way(40, { 9, 10, 11, 12, 13 }, TEXT("unclassified"));
	Way(50, { 14, 15 }, TEXT("path"));
	auto Ids = [](const FCorridor& Cor) { TArray<int64> I; for (const FRoad& R : Cor.Roads) I.Add(R.Source ? R.Source->Id : 0); I.Sort(); return I; };
	auto Txt = [](const TArray<int64>& I) { return FString::JoinBy(I, TEXT(","), [](int64 X) { return FString::Printf(TEXT("%lld"), X); }); };
	FSpec Spec; Spec.Name = TEXT("square"); Spec.Waypoints = { FVector2d(29.60, 79.60), FVector2d(29.60, 79.61) };
	FCorridor Buf; FString Err;
	C.Check(Build(O, Dem, Spec, Buf, Err) && Ids(Buf) == TArray<int64>({ 10, 30 }), FString::Printf(TEXT("K22 buffer mode (no SquareM): the route and the track that touches it only (%s %s)"), *Txt(Ids(Buf)), *Err));
	Spec.SquareM = 2000.0; Spec.SquareMarginM = 100.0;
	FCorridor Sq;
	const bool bSq = Build(O, Dem, Spec, Sq, Err);
	C.Check(bSq && Ids(Sq) == TArray<int64>({ 10, 20, 30, 40, 40 }), FString::Printf(TEXT("K22 square mode: every drivable way in the square, the out-and-back way twice, no path (%s %s)"), *Txt(Ids(Sq)), *Err));
	if (bSq)
	{
		const FRoad* T30 = Sq.Roads.FindByPredicate([](const FRoad& R) { return R.Source && R.Source->Id == 30; });
		C.Check(T30 && T30->NodeIds.Num() == 3 && T30->NodeIds[0] == 6 && T30->NodeIds[1] == 7 && T30->NodeIds[2] < 0 && T30->bClipped && T30->Centre.Num() >= 2 && FMath::Abs(T30->Centre.Last().Y - (Sq.SquareCentreXY.Y + Sq.SquareHalfM)) < 1e-6,
			FString::Printf(TEXT("K22 a way that leaves the square is cut AT THE EDGE (R2c): its last node is synthetic, on the north boundary line (got %d nodes, end y %.3f, boundary %.3f), flagged clipped"), T30 ? T30->NodeIds.Num() : -1, T30 && T30->Centre.Num() ? T30->Centre.Last().Y : 0.0, Sq.SquareCentreXY.Y + Sq.SquareHalfM));
		TArray<TArray<int64>> Runs; for (const FRoad& R : Sq.Roads) if (R.Source && R.Source->Id == 40) Runs.Add(R.NodeIds);
		auto RunIs = [](const TArray<int64>& Rn, int64 A, int64 B, bool bCutAtEnd) { return Rn.Num() == 3 && (bCutAtEnd ? (Rn[0] == A && Rn[1] == B && Rn[2] < 0) : (Rn[0] < 0 && Rn[1] == A && Rn[2] == B)); };
		C.Check(Runs.Num() == 2 && Runs.ContainsByPredicate([&](const TArray<int64>& Rn) { return RunIs(Rn, 9, 10, true); }) && Runs.ContainsByPredicate([&](const TArray<int64>& Rn) { return RunIs(Rn, 12, 13, false); }),
			TEXT("K22 out and back in: two roads, each its run of nodes inside plus the synthetic cut on the east edge (R2c)"));
		C.Check(Sq.ExcludedWays.Num() == 0, TEXT("K22 C11 coverage: no drivable way in the square dropped"));
	}
	// R2c (31 Oct 2026, the region button): a tile is cut at its EDGE, not at its last node inside. The crossing segment gets a synthetic node (id < 0) on the boundary (margin 0: the
	// terrain's edge), the road's end there is pinned to the way's smoothed DEM height at that point (EdgeCutHeight: the Gaussian along the WHOLE way's polyline, so both tiles compute
	// the same number from the same snapshot and DEM) and graded again from the pin (PinEndGrade). Two neighbouring tiles then meet: the same point, height, tangent and width on the
	// shared edge (HtsCorridorTiles::CheckSeams). A segment that crosses a corner with no node inside is a road of two synthetic nodes. One frame per region: the grid is centred on
	// the anchor (SquareCentre) at the region's GridHeightM, and tile (i, j) is the square at (i, j) x SquareM from it.
	{
		double T0 = 0, T1 = 0;
		const bool bC1 = ClipSegmentToSquare(FVector2d(-600, 0), FVector2d(600, 0), FVector2d(0, 0), 400.0, T0, T1) && FMath::IsNearlyEqual(T0, 1.0 / 6.0, 1e-12) && FMath::IsNearlyEqual(T1, 5.0 / 6.0, 1e-12);
		double U0 = 0, U1 = 0; const bool bC2 = !ClipSegmentToSquare(FVector2d(500, -600), FVector2d(500, 600), FVector2d(0, 0), 400.0, U0, U1);
		double V0 = 0, V1 = 0; const bool bC3 = ClipSegmentToSquare(FVector2d(0, 0), FVector2d(0, 800), FVector2d(0, 0), 400.0, V0, V1) && V0 == 0.0 && FMath::IsNearlyEqual(V1, 0.5, 1e-12);
		double W0 = 0, W1 = 0; const bool bC4 = ClipSegmentToSquare(FVector2d(1100, 450), FVector2d(1250, 300), FVector2d(800, 0), 400.0, W0, W1) && FMath::IsNearlyEqual(W0, 1.0 / 3.0, 1e-12) && FMath::IsNearlyEqual(W1, 2.0 / 3.0, 1e-12);
		C.Check(bC1 && bC2 && bC3 && bC4, FString::Printf(TEXT("E0 ClipSegmentToSquare: through (%.4f..%.4f), beside (none), from inside (%.4f..%.4f), the corner clip (%.4f..%.4f)"), T0, T1, V0, V1, W0, W1));
		FHtsCorridorOsm O2; O2.South = 29.5; O2.West = 79.5; O2.North = 29.7; O2.East = 79.7;
		auto Node2 = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& N = O2.Nodes.AddDefaulted_GetRef(); N.Id = Id; N.Lat = La; N.Lon = Lo; };
		auto Way2 = [&](int64 Id, TArray<int64> Refs, const TCHAR* Hw) { FHtsOsmWayRec& W = O2.Ways.AddDefaulted_GetRef(); W.Id = Id; W.Refs = Refs; W.Tags.Keys.Add(TEXT("highway")); W.Tags.Values.Add(Hw); };
		// the anchor (29.600, 79.600) is the region's grid origin; tiles of 800 m (201 x 4 m): tile 0,0 spans x, y in [-400, 400], tile 1,0 x in [400, 1200]
		Node2(101, 29.5995, 79.5970); Node2(102, 29.6020, 79.6030); Node2(103, 29.6025, 79.6080); Node2(104, 29.6025, 79.6130);     // way 110 crosses x = 400 between 102 and 103, x = 1200 between 103 and 104
		Node2(106, 29.604070, 79.611365); Node2(107, 29.602713, 79.612915);                                                            // way 120 clips the north-east corner of tile 1,0: no node inside
		Node2(108, 29.5990, 79.5985); Node2(109, 29.5985, 79.5995);                                                                    // way 130 lies inside tile 0,0
		Way2(110, { 101, 102, 103, 104 }, TEXT("tertiary"));
		Way2(120, { 106, 107 }, TEXT("unclassified"));
		Way2(130, { 108, 109 }, TEXT("track"));
		FSpec Sp; Sp.Name = TEXT("tile"); Sp.Waypoints = { FVector2d(29.5995, 79.5970), FVector2d(29.6025, 79.6080) };
		Sp.SquareM = 800.0; Sp.SquareMarginM = 0.0; Sp.SquareCentre = FVector2d(29.600, 79.600); Sp.GridHeightM = 1500.0; Sp.ZScale = 280.239132;      // the region's grid height and z scale (regions.json): one frame, one height lattice
		FCorridor Ta, Tb; FString E2;
		const bool bA = Build(O2, Dem, Sp, Ta, E2);
		FSpec Spb = Sp; Spb.Tile = FIntPoint(1, 0);
		const bool bBt = Build(O2, Dem, Spb, Tb, E2);
		auto RoadOf2 = [](const FCorridor& Cr, int64 WayId) -> const FRoad* { for (const FRoad& R : Cr.Roads) if (R.Source && R.Source->Id == WayId) return &R; return nullptr; };
		const FRoad* Ra = bA ? RoadOf2(Ta, 110) : nullptr; const FRoad* Rb = bBt ? RoadOf2(Tb, 110) : nullptr;
		const bool bIdsA = Ra && Ra->NodeIds.Num() == 3 && Ra->NodeIds[0] == 101 && Ra->NodeIds[1] == 102 && Ra->NodeIds[2] < 0 && Ra->bClipped;
		const bool bIdsB = Rb && Rb->NodeIds.Num() == 3 && Rb->NodeIds[0] < 0 && Rb->NodeIds[1] == 103 && Rb->NodeIds[2] < 0 && Rb->bClipped;
		C.Check(bA && bBt && bIdsA && bIdsB, FString::Printf(TEXT("E1 tile 0,0 cuts way 110 at its east edge with a synthetic node (got %d nodes, %d roads) and tile 1,0 holds its middle between two cuts (%d nodes, %d roads) %s"), Ra ? Ra->NodeIds.Num() : -1, Ta.Roads.Num(), Rb ? Rb->NodeIds.Num() : -1, Tb.Roads.Num(), *E2));
		C.Check(bA && bBt && FMath::IsNearlyEqual(Ta.Grid.Lat0Deg, 29.600, 1e-12) && FMath::IsNearlyEqual(Tb.Grid.Lon0Deg, 79.600, 1e-12) && Ta.Grid.K0 == Tb.Grid.K0 && Ta.SquareCentreXY == FVector2d(0, 0) && Tb.SquareCentreXY == FVector2d(800, 0) && Ta.SquareHalfM == 400.0,
			FString::Printf(TEXT("E1 one frame for both tiles: the grid at the anchor with the region's height (k0 %.12f / %.12f), tile 1,0 centred at (%.1f, %.1f)"), Ta.Grid.K0, Tb.Grid.K0, Tb.SquareCentreXY.X, Tb.SquareCentreXY.Y));
		if (bIdsA && bIdsB && Ra->Centre.Num() >= 2 && Rb->Centre.Num() >= 2)
		{
			const FVector3d Pa = Ra->Centre.Last(), Pb = Rb->Centre[0];
			const FVector2d Tta = FVector2d(Pa.X - Ra->Centre[Ra->Centre.Num() - 2].X, Pa.Y - Ra->Centre[Ra->Centre.Num() - 2].Y).GetSafeNormal();
			const FVector2d Ttb = FVector2d(Rb->Centre[1].X - Pb.X, Rb->Centre[1].Y - Pb.Y).GetSafeNormal();
			C.Check(FMath::Abs(Pa.X - 400.0) < 1e-6 && FMath::Abs(Pb.X - 400.0) < 1e-6 && FMath::Abs(Pa.Y - Pb.Y) < 1e-6, FString::Printf(TEXT("E1 both roads end on the shared edge x = 400 at the same point (tile 0,0 %.6f / %.6f, tile 1,0 %.6f / %.6f)"), Pa.X, Pa.Y, Pb.X, Pb.Y));
			C.Check(FMath::Abs(Pa.Z - Pb.Z) < 1e-6 && FVector2d::DotProduct(Tta, Ttb) > 1.0 - 1e-9 && FMath::IsNearlyEqual(Ra->Width.FinalM, Rb->Width.FinalM, 1e-9), FString::Printf(TEXT("E1 the same height (%.6f vs %.6f), tangent (dot %.9f) and width at the seam"), Pa.Z, Pb.Z, FVector2d::DotProduct(Tta, Ttb)));
			// E2 the edge ends are recorded with the pinned height; E3 both ends are graded within the road's cap from the pin
			const FEdgeEnd* Ea = Ta.EdgeEnds.FindByPredicate([](const FEdgeEnd& E) { return E.Way == 110; });
			int32 Nb = 0; const FEdgeEnd* Eb = nullptr; for (const FEdgeEnd& E : Tb.EdgeEnds) if (E.Way == 110) { ++Nb; if (E.bAtStart) Eb = &E; }
			C.Check(Ta.EdgeEnds.Num() == 1 && Ea && !Ea->bAtStart && FMath::Abs(Ea->HeightM - Pa.Z) < 1e-9 && Tb.EdgeEnds.Num() == 4 && Nb == 2 && Eb && FMath::Abs(Eb->HeightM - Pb.Z) < 1e-9 && FMath::Abs(Ea->P.X - Eb->P.X) < 1e-6 && Ea->Out.X > 0.9 && Eb->Out.X < -0.9,
				FString::Printf(TEXT("E2 edge ends recorded: tile 0,0 one (way 110's end, out +x), tile 1,0 four (way 110 both ends, way 120 both) at the pinned heights (got %d and %d, way 110 %d in tile 1,0)"), Ta.EdgeEnds.Num(), Tb.EdgeEnds.Num(), Nb));
			auto EndGrade = [](const FRoad* R, bool bAtStart) { const FVector3d& P0 = bAtStart ? R->Centre[0] : R->Centre.Last(); const FVector3d& P1 = bAtStart ? R->Centre[1] : R->Centre[R->Centre.Num() - 2]; const double L = FVector2d(P1.X - P0.X, P1.Y - P0.Y).Size(); return L > 1e-9 ? FMath::Abs(P1.Z - P0.Z) / L : 0.0; };
			const double Ga = EndGrade(Ra, false), Gb = EndGrade(Rb, true), CapA = Ra->GradeCap > 0.0 ? Ra->GradeCap : 0.07, CapB = Rb->GradeCap > 0.0 ? Rb->GradeCap : 0.07;
			C.Check(Ga <= CapA + 1e-6 && Gb <= CapB + 1e-6, FString::Printf(TEXT("E3 the grade at the seam stays within each road's cap (%.4f of %.4f, %.4f of %.4f)"), Ga, CapA, Gb, CapB));
		}
		// E4 the terrain squares abut exactly: tile 1,0's west column is tile 0,0's east column, the same DEM samples
		FHtsDemMosaic M2; FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, M2, E2);
		FTerrain Tta0, Ttb1;
		const bool bT = bA && bBt && BuildTerrain(Ta, M2, 201, 4.0, Tta0, E2) && BuildTerrain(Tb, M2, 201, 4.0, Ttb1, E2);
		HtsCorridorTiles::FSeamReport Sr;
		C.Check(bT && Ttb1.X0 == Tta0.X0 + 800.0 && Ttb1.Y0 == Tta0.Y0 && Tta0.X0 == -400.0 && Tta0.Y0 == 400.0, FString::Printf(TEXT("E4 the squares abut exactly: tile 0,0 at (%.3f, %.3f), tile 1,0 at (%.3f, %.3f) (want -400 / 400 and 400 / 400) %s"), Tta0.X0, Tta0.Y0, Ttb1.X0, Ttb1.Y0, *E2));
		if (bT)
		{
			HtsCorridorTiles::CompareTerrainEdge(Tta0, Ttb1, Sr);
			C.Check(Sr.TerrainVerts == 201 && Sr.TerrainWorstM == 0.0, FString::Printf(TEXT("E4 the shared column reads the same height on both tiles (%d vertices, worst %.6f m)"), Sr.TerrainVerts, Sr.TerrainWorstM));
		}
		// E5 a segment through a corner with no node inside is a road of two synthetic nodes, 67.6 m long; a way inside the tile is untouched
		const FRoad* R120 = bBt ? RoadOf2(Tb, 120) : nullptr;
		C.Check(R120 && R120->NodeIds.Num() == 2 && R120->NodeIds[0] < 0 && R120->NodeIds[1] < 0 && R120->NodeIds[0] != R120->NodeIds[1] && FMath::Abs(R120->LengthM() - 67.6) < 1.0 && !RoadOf2(Ta, 120),      // 67.6 m measured in the grid (the nodes were placed with a flat-earth step: 70.7 m on paper)
			FString::Printf(TEXT("E5 way 120 clips tile 1,0's corner: a road of two synthetic nodes (%d nodes, %.1f m; absent from tile 0,0)"), R120 ? R120->NodeIds.Num() : -1, R120 ? R120->LengthM() : 0.0));
		const FRoad* R130 = bA ? RoadOf2(Ta, 130) : nullptr;
		C.Check(R130 && R130->NodeIds == TArray<int64>({ 108, 109 }) && !R130->bClipped && !Ta.EdgeEnds.FindByPredicate([](const FEdgeEnd& E) { return E.Way == 130; }), TEXT("E5 a way inside the tile keeps its nodes, no cut, no edge end"));
		// E6 CheckTileSeams on the saved files: the one shared end pairs up, nothing unmatched, the terrain column equal
		const FString Da = Work / TEXT("tile_0_0"), Db = Work / TEXT("tile_1_0");
		const bool bSaved = bT && SaveJson(Ta, Da / TEXT("corridor.json"), E2) && SaveTerrain(Tta0, Ta, Da / TEXT("terrain.r16"), Da / TEXT("terrain.json"), E2) && SaveJson(Tb, Db / TEXT("corridor.json"), E2) && SaveTerrain(Ttb1, Tb, Db / TEXT("terrain.r16"), Db / TEXT("terrain.json"), E2);
		HtsCorridorTiles::FSeamReport S6;
		const bool bS6 = bSaved && HtsCorridorTiles::CheckSeams(Da, Db, S6, E2);
		C.Check(bS6 && S6.Pairs == 1 && S6.Unmatched == 0 && S6.WorstDzM < 1e-6 && S6.WorstPlanM < 1e-6 && S6.WorstBendDeg < 1e-6 && S6.TerrainWorstM == 0.0 && S6.bPass, FString::Printf(TEXT("E6 CheckTileSeams on the files: 1 pair, 0 unmatched, dz %.6f m, plan %.6f m, bend %.6f deg, terrain %.6f m, pass %d (%s %s)"), S6.WorstDzM, S6.WorstPlanM, S6.WorstBendDeg, S6.TerrainWorstM, S6.bPass ? 1 : 0, *S6.Text(), *E2));
		// E7 break: tile 1,0 built from a snapshot that lacks way 110 (a neighbour cut from other data): the end on tile 0,0 has no partner, reported by way and position, not a pass
		FHtsCorridorOsm O3 = O2; O3.Ways.RemoveAll([](const FHtsOsmWayRec& W) { return W.Id == 110; });
		FSpec Sp3 = Spb; Sp3.Waypoints = { FVector2d(29.604070, 79.611365), FVector2d(29.602713, 79.612915) };
		FCorridor Tc; FTerrain Ttc; const FString Dc = Work / TEXT("tile_1_0_cut");
		const bool bC = Build(O3, Dem, Sp3, Tc, E2) && BuildTerrain(Tc, M2, 201, 4.0, Ttc, E2) && SaveJson(Tc, Dc / TEXT("corridor.json"), E2) && SaveTerrain(Ttc, Tc, Dc / TEXT("terrain.r16"), Dc / TEXT("terrain.json"), E2);
		HtsCorridorTiles::FSeamReport S7;
		const bool bS7 = bSaved && bC && HtsCorridorTiles::CheckSeams(Da, Dc, S7, E2);
		C.Check(bS7 && S7.Pairs == 0 && S7.Unmatched == 1 && !S7.bPass && S7.Names.Num() == 1 && S7.Names[0].Contains(TEXT("110")), FString::Printf(TEXT("E7 break: a missing neighbour road is an unmatched end, named, no pass (%d pairs, %d unmatched, pass %d: %s %s)"), S7.Pairs, S7.Unmatched, S7.bPass ? 1 : 0, S7.Names.Num() ? *S7.Names[0] : TEXT("-"), *E2));
		// E8 break: tiles that do not abut are refused
		HtsCorridorTiles::FSeamReport S8;
		C.Check(bSaved && !HtsCorridorTiles::CheckSeams(Da, Da, S8, E2) && !E2.IsEmpty(), FString::Printf(TEXT("E8 break: a tile against itself does not abut: refused (%s)"), *E2));
		// E9 a tile with no road at all (tile 5,5: 4 km off every way) still builds, with its terrain (a region's empty tiles are landscape only)
		FSpec Sp9 = Sp; Sp9.Tile = FIntPoint(5, 5); FCorridor T9; FTerrain Tt9;
		const bool b9 = Build(O2, Dem, Sp9, T9, E2) && T9.Roads.Num() == 0 && T9.EdgeEnds.Num() == 0 && BuildTerrain(T9, M2, 201, 4.0, Tt9, E2) && Tt9.X0 == 3600.0 && Tt9.Y0 == 4400.0;
		C.Check(b9, FString::Printf(TEXT("E9 an empty tile builds: %d roads, terrain at (%.1f, %.1f) (want 3600 / 4400) %s"), T9.Roads.Num(), Tt9.X0, Tt9.Y0, *E2));
	}
	Spec.SquareM = -5.0;
	FCorridor Bad;
	C.Check(!Build(O, Dem, Spec, Bad, Err) && !Err.IsEmpty(), TEXT("K22 break: a negative square is refused"));
}

// G14 (31 Oct 2026, look18): bridges in the road mesh. A plain road meets a deck end to end on the deck's own start line (no road mesh over the deck's footprint, where the kit's abutment
// stands; the 19:1 mitre put the approach's outer corner over the deck at every bend), a bridge way of 6 m or less (the glue's culvert span) is meshed, seated and carved as a road (the
// road surface continues over a culvert, head 31 Oct; the kit's box and headwalls sit under and beside it), and a deck the register types as a masonry arch is level at its higher end
// (K39) with its approach pinned to it (JoinHeights).
void CorridorBridges(FChecks& C, const FString& Work)
{
	using namespace HtsCorridor;
	using TP = TPair<FString, FString>;
	// a DEM that falls 0.5 m per arc second to the east (1.9 %) and 3 m per arc second to the north: an east-west deck reads ends of different height
	const FString Dem = Work / TEXT("dem_bridges");
	C.Check(RdWriteTile(Dem, [](int32 r, int32 c) { return int16(1500 - 3 * (r - 1440) - (c - 2160) / 2); }), TEXT("B0 relief tile written"));
	FHtsCorridorOsm O; O.South = 29.5; O.West = 79.5; O.North = 29.7; O.East = 79.7;
	auto Node = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& N = O.Nodes.AddDefaulted_GetRef(); N.Id = Id; N.Lat = La; N.Lon = Lo; };
	auto Way = [&](int64 Id, TArray<int64> Refs, std::initializer_list<TP> Tags) { FHtsOsmWayRec& W = O.Ways.AddDefaulted_GetRef(); W.Id = Id; W.Refs = Refs; for (const TP& T : Tags) { W.Tags.Keys.Add(T.Key); W.Tags.Values.Add(T.Value); } };
	// west to east along 29.60 N: the approach comes in 20 deg from the south-west (node 1 is 35 m south and 97 m west of node 2), a 30 m deck, the far approach, a 5 m bridge way, the last road
	Node(1, 29.599682, 79.6000); Node(2, 29.6000, 79.6010); Node(3, 29.6000, 79.60131); Node(4, 29.6000, 79.6023); Node(5, 29.6000, 79.602352); Node(6, 29.6000, 79.6035);
	// G14b / G14d: a second chain 200 m south: the road arrives at node 8 from the south-east and the 20 m deck leaves east (a 110 deg bend at the abutment node: past the deck-line rule's limit, as 13 of the square's 147 deck joints)
	Node(7, 29.59735, 79.605353); Node(8, 29.5982, 79.6050); Node(9, 29.5982, 79.60521); Node(10, 29.5982, 79.6060);
	// G14d: a junction at the deck 20's end (node 3): way 90 leaves it north, so a junction surface sits on the abutment line (the square has one such pad: 301 over deck 357309433)
	Node(11, 29.60054, 79.60131);
	Way(10, { 1, 2 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	Way(20, { 2, 3 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("layer"), TEXT("1")) });
	Way(30, { 3, 4 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	Way(40, { 4, 5 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("layer"), TEXT("1")) });
	Way(50, { 5, 6 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	Way(60, { 7, 8 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	Way(70, { 8, 9 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("layer"), TEXT("1")) });
	Way(80, { 9, 10 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	Way(90, { 3, 11 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")) });
	FSpec Spec; Spec.Name = TEXT("bridges"); Spec.Waypoints = { FVector2d(29.599682, 79.6000), FVector2d(29.6000, 79.6035) }; Spec.SquareM = 1024.0;      // the whole network of the terrain square (256 x 4 m): the second chain is 200 m off the route
	Spec.LevelDeckWays.Add(20);                                   // as the command fills it from the register (HtsBridgeGlue::LevelDeckWays): way 20 stands for the Kosi arch
	FCorridor Cor; FString Err;
	if (!Build(O, Dem, Spec, Cor, Err)) { C.Check(false, FString::Printf(TEXT("B0 corridor for the bridge test (%s)"), *Err)); return; }
	auto RoadOf = [&](int64 WayId) -> const FRoad* { for (const FRoad& R : Cor.Roads) if (R.Source && R.Source->Id == WayId) return &R; return nullptr; };
	const FRoad* Deck = RoadOf(20); const FRoad* Far = RoadOf(30); const FRoad* Cul = RoadOf(40);
	if (!Deck || !Far || !Cul || Deck->Centre.Num() < 2 || Far->Centre.Num() < 2 || Cul->Centre.Num() < 2 || Deck->DemZ.Num() != Deck->Centre.Num()) { C.Check(false, TEXT("B0 the deck, the far approach and the culvert way are roads of the corridor")); return; }
	// B1 the level deck (K39 on the corridor): the DEM falls east, so the deck's east end read lower; the register says arch: every point at the west end's height, the far approach pinned to it
	double Hi = -1e9, Lo = 1e9; for (const FVector3d& P : Deck->Centre) { Hi = FMath::Max(Hi, P.Z); Lo = FMath::Min(Lo, P.Z); }
	// G14c: the MEAN of the chord ends (the DEM ends 1498.40 / 1498.00 read straight, under the 5 % cap), the rule logged, both approaches pinned to it before grading: no step at either
	// abutment, and each approach inside the cone of its own cap from the pin
	const double WantH = 0.5 * (Deck->DemZ[0] + Deck->DemZ.Last());
	const FRoad* Near = RoadOf(10);
	C.Check(Cor.DecksLevelled == 1 && Cor.DeckLevels.Num() == 1 && Cor.DeckLevels[0].Way == 20 && Cor.DeckLevels[0].Rule.StartsWith(TEXT("mean")) && Hi - Lo < 1e-6 && Deck->DemZ[0] > Deck->DemZ.Last() + 0.3 && FMath::IsNearlyEqual(Hi, WantH, 1e-6),
		FString::Printf(TEXT("B1 way 20 is level at the mean of its chord ends %.3f (got %.3f..%.3f, DEM ends %.2f / %.2f, %d levelled, rule '%s')"), WantH, Lo, Hi, Deck->DemZ[0], Deck->DemZ.Last(), Cor.DecksLevelled, Cor.DeckLevels.Num() ? *Cor.DeckLevels[0].Rule : TEXT("")));
	const double StepW = Near && Near->Centre.Num() ? FMath::Abs(Near->Centre.Last().Z - Hi) : 9.0, StepE = FMath::Abs(Far->Centre[0].Z - Hi);
	C.Check(StepW < 0.01 && StepE < 0.01, FString::Printf(TEXT("B1 no step at either abutment: the approaches end at the deck's height (west %.4f m, east %.4f m off; limit 1 cm)"), StepW, StepE));
	{
		double Worst = 0.0; int32 Nchk = 0;
		auto Cone = [&](const FRoad* A, bool bAtStart) { if (!A || A->Centre.Num() < 2) return; const double Cap = A->GradeCap > 0.0 ? A->GradeCap : 0.07; double Sacc = 0.0; const int32 N = A->Centre.Num();
			for (int32 k = 1; k < N && Sacc < 60.0; ++k) { const int32 i = bAtStart ? k : N - 1 - k, j = bAtStart ? k - 1 : N - k; Sacc += FVector2d(A->Centre[i].X - A->Centre[j].X, A->Centre[i].Y - A->Centre[j].Y).Size(); Worst = FMath::Max(Worst, FMath::Abs(A->Centre[i].Z - Hi) - Cap * Sacc); ++Nchk; } };
		Cone(Far, true); Cone(Near, false);
		C.Check(Nchk > 10 && Worst <= 0.002, FString::Printf(TEXT("B1 both approaches lie inside the cone of their cap from the pin over the first 60 m (worst %.3f m beyond it, %d points; caps %.1f / %.1f %%)"), Worst, Nchk, 100.0 * (Far ? Far->GradeCap : 0.0), 100.0 * (Near ? Near->GradeCap : 0.0)));
	}
	FHtsDemMosaic M;
	FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, M, Err);
	FTerrain T;
	if (!BuildTerrain(Cor, M, 257, 4.0, T, Err)) { C.Check(false, FString::Printf(TEXT("B0 terrain for the bridge test (%s)"), *Err)); return; }
	const HtsCorridorRoads::FFrame F = HtsCorridorRoads::MakeFrame(T);
	// B2 the network: the 5 m bridge way is a culvert span (HtsBridgeGlue::IsCulvertSpan) and becomes a plain road piece; the 30 m deck stays a bridge
	FHtsRoadNetwork Net; HtsCorridorRoads::FNetStats NS;
	HtsCorridorRoads::ToNetwork(Cor, F, Net, NS);
	const FHtsRoad* PDeck = nullptr; const FHtsRoad* PCul = nullptr;
	for (const FHtsRoad& R : Net.Roads) { if (R.WayId == 20) PDeck = &R; if (R.WayId == 40) PCul = &R; }
	C.Check(PDeck && PCul && PDeck->bBridge && !PCul->bBridge && PCul->Structure.IsEmpty() && NS.Culverts == 1 && NS.CulvertWays.Num() == 1 && NS.CulvertWays[0] == 40, FString::Printf(TEXT("B2 way 40 (5 m, bridge=yes) is a plain road piece, way 20 (30 m) a deck (%d culvert way(s))"), NS.Culverts));
	// B3 the mesh
	HtsCorridorRoads::FResult Res;
	const bool bBuilt = HtsCorridorRoads::Build(Cor, T, Res, Err);
	C.Check(bBuilt && Res.Cells.IsValid() && Res.Cells->TriangleCount() > 0, FString::Printf(TEXT("B3 roads built (%s)"), *Err));
	if (!bBuilt) return;
	int32 Nbridge = 0; for (const FHtsStrip& Sb : Res.Strips.Strips) Nbridge += Sb.bBridge && Sb.Stations() >= 2;
	C.Check(Nbridge == 2 && Res.Mesh.StructTris == 0, FString::Printf(TEXT("B3 two bridge strips in the mesh (the decks 20 and 70), no 19:1 generic structure on them (G14i: the kit builds the bridges); the culvert way is a road (got %d strips, %d structure triangles)"), Nbridge, Res.Mesh.StructTris));
	C.Check(Res.Mesh.PadsBuilt == 2 && Res.Pads.Num() == 2 && Res.Pads[0].bDeckArm && Res.Pads[1].bDeckArm, FString::Printf(TEXT("B3 two junction surfaces, both deck arms: the junction at the deck 20's end (node 3) and the deck pad at the 110 deg joint (node 8; G14e) (got %d built, %d hulls)"), Res.Mesh.PadsBuilt, Res.Pads.Num()));
	{
		const HtsCorridorRoads::FDeckJoint* J2 = nullptr; const HtsCorridorRoads::FDeckJoint* J8 = nullptr;
		for (const HtsCorridorRoads::FDeckJoint& J : Res.NetStats.DeckJoints) { if (J.DeckWay == 20 && J.RoadWay == 10) J2 = &J; if (J.DeckWay == 70 && J.RoadWay == 60) J8 = &J; }
		C.Check(Res.NetStats.DeckJoints.Num() == 3 && J2 && J8 && J2->BendDeg < 1.0 && !J2->bPad && FMath::Abs(J8->BendDeg - 110.0) < 2.0 && J8->bPad && Res.NetStats.DeckPads == 1,
			FString::Printf(TEXT("B3 the three deck / road joints are recorded (nodes 2, 8, 9): node 2 straight (R2e: way 10 bent onto the deck axis), node 8 at 110 deg with a pad (got %d joints, %d pads; bends %.1f / %.0f)"), Res.NetStats.DeckJoints.Num(), Res.NetStats.DeckPads, J2 ? J2->BendDeg : -1.0, J8 ? J8->BendDeg : -1.0));
		const FString Jf = Work / TEXT("deck_joints_test.json"); FString Je, Jt; TSharedPtr<FJsonObject> Jj; const TArray<TSharedPtr<FJsonValue>>* Ja = nullptr;
		const bool bJ = HtsCorridorRoads::SaveDeckJoints(Res, Jf, Je) && FFileHelper::LoadFileToString(Jt, *Jf) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Jt), Jj) && Jj.IsValid() && Jj->TryGetArrayField(TEXT("joints"), Ja) && Ja->Num() == 3;
		C.Check(bJ, FString::Printf(TEXT("B3 roads/deck_joints.json holds the three joints and reads back (%s)"), *Je));
	}
	// B4 the approach meets the deck on the deck's start line: its end tangent is the deck's; no vertex of a plain strip or a pad lies inside a deck's footprint (the kit's abutment stands on that line)
	int32 IDeck = INDEX_NONE, IApp = INDEX_NONE, ICul = INDEX_NONE;
	for (int32 i = 0; i < Net.Roads.Num(); ++i) { if (Net.Roads[i].WayId == 20) IDeck = i; if (Net.Roads[i].WayId == 10) IApp = i; if (Net.Roads[i].WayId == 40) ICul = i; }
	bool bLine = false; double Dot = 0.0;
	if (Res.Strips.Strips.IsValidIndex(IDeck) && Res.Strips.Strips.IsValidIndex(IApp) && Res.Strips.Strips[IDeck].T.Num() && Res.Strips.Strips[IApp].T.Num())
	{
		const FHtsStrip& Sd = Res.Strips.Strips[IDeck]; const FHtsStrip& Sa = Res.Strips.Strips[IApp];
		const FVector2d D0(Sd.P[0].X, Sd.P[0].Y);
		const bool bEnd = FVector2d::Distance(FVector2d(Sa.P.Last().X, Sa.P.Last().Y), D0) < FVector2d::Distance(FVector2d(Sa.P[0].X, Sa.P[0].Y), D0);      // the approach's end at node 2
		const FVector2d Axis = (FVector2d(Sd.P.Last().X, Sd.P.Last().Y) - D0).GetSafeNormal();      // the deck's straight line (the kit's frame), not its end tangent: the 19:1 mitre rotates both tangents alike
		Dot = FVector2d::DotProduct(bEnd ? Sa.T.Last() : -Sa.T[0], Axis);
		bLine = Dot > 0.9999 && FVector2d::DotProduct(Sd.T[0], Axis) > 0.9999;
	}
	C.Check(bLine, FString::Printf(TEXT("B4 the approach's end cross-section lies on the deck's start line and the deck keeps its line (approach tangent . deck axis %.4f; the bisector mitre gives cos 10 deg = 0.985)"), Dot));
	// the 20 deg joint is cut on the deck line (no overrun) and the junction surface at the deck 20's end is cut on the abutment line (G14d: no pad over a deck); the 110 deg joint of
	// way 60 onto deck 70 keeps the 19:1 bisector (the road's end would have to turn 110 deg: it would fold), so its outer corner reaches Hw * sin 55 deg = 1.31 m over the deck:
	// counted, named with its TRUE bend (G14d: 110, not 70), classed sharp (a corner at the abutment in the data, not a build fault)
	const FString Ov = Res.DeckOverrunNames.Num() ? Res.DeckOverrunNames[0] : FString();
	C.Check(Res.DeckOverruns == 0 && Res.DeckOverrunsSharp == 0, FString::Printf(TEXT("B4 no overrun at all: the 20 deg joint cut on the deck line, the 110 deg joint under a deck pad cut on the deck line with its strip cut back (G14e) (got %d, %d sharp, worst %.2f m: %s)"), Res.DeckOverruns, Res.DeckOverrunsSharp, Res.DeckOverrunWorstM, *Ov));
	// B8 (look20's seam probes, 31 Oct): the ground inside a deck's abutment zone (its first and last 1.5 m, where the carve's span opening has not started) is seated SinkM under the deck
	// surface like a road's, so the landscape never pokes through the deck at the abutment line (look20: 15-55 cm steps at 8 padded joints were the landscape); the deck's middle keeps its opening
	{
		TArray<float> Cz; Cz.SetNum(Res.Carved.R16.Num());
		for (int32 i2 = 0; i2 < Cz.Num(); ++i2) Cz[i2] = float(F.Geo.U16ToGameZ(Res.Carved.R16[i2]));
		const FHtsHeightField Gnd(F.Geo, MoveTemp(Cz));
		const FHtsRoad* Pd = nullptr; for (const FHtsRoad& Rn2 : Res.Net.Roads) if (Rn2.WayId == 20) Pd = &Rn2;
		double Worst = -1e9, Mid = 0.0; int32 Nchk = 0;
		if (Pd && Pd->Pts.Num() >= 2)
		{
			const FVector3d& A = Pd->Pts[0]; const FVector3d& B = Pd->Pts.Last();
			const FVector2d Ax = FVector2d(B.X - A.X, B.Y - A.Y).GetSafeNormal();
			for (double s = 0.3; s <= 1.2; s += 0.3)
			{
				for (int32 e = 0; e < 2; ++e)
				{
					const FVector2d P = e == 0 ? FVector2d(A.X, A.Y) + Ax * s : FVector2d(B.X, B.Y) - Ax * s;
					const double Zr = e == 0 ? A.Z + (B.Z - A.Z) * (s / FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y))) : B.Z - (B.Z - A.Z) * (s / FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)));
					Worst = FMath::Max(Worst, Gnd.At(P.X, P.Y) - Zr); ++Nchk;
				}
			}
			const FVector2d Mp(0.5 * (A.X + B.X), 0.5 * (A.Y + B.Y)); Mid = Gnd.At(Mp.X, Mp.Y) - 0.5 * (A.Z + B.Z);
		}
		C.Check(Pd && Nchk == 8 && Worst <= -HtsCorridorRoads::CarveOptions().SinkM + 0.03 && Mid < -1.0, FString::Printf(TEXT("B8 the ground under the deck 20's first and last 1.2 m sits under the deck surface (highest %.3f m over 8 probes; the seat's sink %.2f m), the middle of the span is opened (%.2f m under)"), Worst, HtsCorridorRoads::CarveOptions().SinkM, Mid));
	}
	// B9 (look21's seams, 31 Oct): at the deck PAD junction (node 8: way 60 meets deck 70 at 110 deg) the deck's strip runs to the node (no 3 m cut-back: the pad is clipped on the deck line,
	// so a cut-back left the first metres of the deck with no strip, no pad and no seat, and the landscape showed 18-71 cm above the road at 10 such joints), and the ground under the
	// deck's first 1.2 m is seated under the deck surface
	{
		const FHtsRoad* P70 = nullptr; for (const FHtsRoad& Rn2 : Res.Net.Roads) if (Rn2.WayId == 70) P70 = &Rn2;
		const FHtsStrip* S70 = nullptr; int32 I70 = INDEX_NONE;
		if (P70) for (int32 i2 = 0; i2 < Res.Net.Roads.Num() && i2 < Res.Strips.Strips.Num(); ++i2) if (Res.Net.Roads[i2].WayId == 70) { S70 = &Res.Strips.Strips[i2]; I70 = i2; }
		double StartOff = 1e9, Worst = -1e9; int32 Nchk = 0;
		if (P70 && S70 && S70->Stations() >= 2 && P70->Pts.Num() >= 2)
		{
			const FVector3d& N8 = P70->Pts[0];      // way 70 runs 8 -> 9: its start is the pad node
			StartOff = FVector2d::Distance(FVector2d(S70->P[0].X, S70->P[0].Y), FVector2d(N8.X, N8.Y));
			TArray<float> Cz; Cz.SetNum(Res.Carved.R16.Num());
			for (int32 i2 = 0; i2 < Cz.Num(); ++i2) Cz[i2] = float(F.Geo.U16ToGameZ(Res.Carved.R16[i2]));
			const FHtsHeightField Gnd(F.Geo, MoveTemp(Cz));
			const FVector3d& B9e = P70->Pts.Last();
			const FVector2d Ax = FVector2d(B9e.X - N8.X, B9e.Y - N8.Y).GetSafeNormal();
			const double Len = FVector2d::Distance(FVector2d(N8.X, N8.Y), FVector2d(B9e.X, B9e.Y));
			for (double s = 0.3; s <= 1.2; s += 0.3) { const FVector2d Pq = FVector2d(N8.X, N8.Y) + Ax * s; Worst = FMath::Max(Worst, Gnd.At(Pq.X, Pq.Y) - (N8.Z + (B9e.Z - N8.Z) * (s / Len))); ++Nchk; }
		}
		C.Check(P70 && S70 && StartOff <= 0.5 && Nchk == 4 && Worst <= -HtsCorridorRoads::CarveOptions().SinkM + 0.03, FString::Printf(TEXT("B9 the deck 70 strip starts at its pad node (%.2f m off; was cut back 3 m) and the ground under its first 1.2 m sits under the deck (highest %.3f m over %d probes; the sink %.2f m)"), StartOff, Worst, Nchk, HtsCorridorRoads::CarveOptions().SinkM));
	}
	// B9b (template #14, 31 Oct): with the deck strip at the node, the pad must END on the deck line: the pad builder kept 1 cm of pad past the line (G14d's keep tolerance), which the
	// overrun gate (its own 1 cm) counted at the square's five deck pads ("pad 429 over deck 1153620032 by 0.01 m"); no outline point of the pad at node 8 lies past the deck 70's start line by over 1 mm
	{
		const FHtsRoad* P70b = nullptr; for (const FHtsRoad& Rn2 : Res.Net.Roads) if (Rn2.WayId == 70) P70b = &Rn2;
		double Over = -1e9; int32 Npad = 0;
		if (P70b && P70b->Pts.Num() >= 2)
		{
			const FVector2d N8(P70b->Pts[0].X, P70b->Pts[0].Y), Into = (FVector2d(P70b->Pts[1].X, P70b->Pts[1].Y) - N8).GetSafeNormal();
			for (const FHtsPadHull& H : Res.Pads)
			{
				double NearM = 1e9, Worst = -1e9;
				for (const FVector2d& Pp : H.Pts) { NearM = FMath::Min(NearM, FVector2d::Distance(Pp, N8)); Worst = FMath::Max(Worst, FVector2d::DotProduct(Pp - N8, Into)); }
				if (NearM < 3.0) { ++Npad; Over = FMath::Max(Over, Worst); }      // the pad at node 8: its cut edge runs through the node
			}
		}
		C.Check(Npad == 1 && Over <= 0.001, FString::Printf(TEXT("B9b the deck pad at node 8 ends on the deck 70's start line: no outline point past it by over 1 mm (%d pad(s) at the node, farthest %.4f m past the line; was 0.01 m: G14d's keep tolerance, which the overrun gate counts)"), Npad, Over));
	}
	// B10 (G14p, 1 Nov; look24's seams 357301280 4.7 cm and 1153620032 2.2 cm): at every node where a plain road meets a deck, the road's end height equals the deck's end height (no step)
	// and the road's first segment from the node stays within 1.5 x its grade cap (a capped deck's raised end used to leave the whole step in the approach's first segment: a 47 % kink)
	{
		int32 DkJoints = 0, DkSteps = 0, DkKinks = 0; double DkWorstStep = 0.0, DkWorstGrade = 0.0;
		for (const FRoad& D : Cor.Roads)
		{
			if (!D.bBridge || D.Centre.Num() < 2 || D.NodeIds.Num() < 2) continue;
			for (int32 e = 0; e < 2; ++e)
			{
				const int64 DkNode = e == 0 ? D.NodeIds[0] : D.NodeIds.Last(); const double DkZ = e == 0 ? D.Centre[0].Z : D.Centre.Last().Z;
				for (const FRoad& A : Cor.Roads)
				{
					if (&A == &D || A.bBridge || A.bTunnel || A.Centre.Num() < 3 || A.NodeIds.Num() < 2) continue;
					const bool DkS = A.NodeIds[0] == DkNode, DkE = A.NodeIds.Last() == DkNode; if (!DkS && !DkE) continue;
					++DkJoints;
					const FVector3d& DkP0 = DkS ? A.Centre[0] : A.Centre.Last(); const FVector3d& DkP1 = DkS ? A.Centre[1] : A.Centre[A.Centre.Num() - 2];
					const double DkStep = FMath::Abs(DkP0.Z - DkZ), DkG = FMath::Abs(DkP1.Z - DkP0.Z) / FMath::Max(FVector2d::Distance(FVector2d(DkP0.X, DkP0.Y), FVector2d(DkP1.X, DkP1.Y)), 1e-9), DkCap = A.GradeCap > 0.0 ? A.GradeCap : 0.07;
					DkWorstStep = FMath::Max(DkWorstStep, DkStep); DkWorstGrade = FMath::Max(DkWorstGrade, DkG);
					if (DkStep > 0.02) ++DkSteps; if (DkG > 1.5 * DkCap + 1e-6) ++DkKinks;
				}
			}
		}
		C.Check(DkJoints >= 2 && DkSteps == 0 && DkKinks == 0, FString::Printf(TEXT("B10 every road end at a deck node meets the deck's end height and leaves it within 1.5 x its grade cap (%d joints, %d steps over 2 cm (worst %.3f m), %d kinks (steepest first segment %.1f %%); %d decks capped, %d levelled)"), DkJoints, DkSteps, DkWorstStep, DkKinks, 100.0 * DkWorstGrade, Cor.DecksCapped, Cor.DecksLevelled));
	}
	// B7 (producer 31 Oct, the Kosi arch "joins the deck at an angle with a kink"): the approach meets the deck STRAIGHT: the last stretch of way 10 (20 deg off deck 20's axis at node 2) is
	// bent onto the deck's axis in the plan (FRoad::EndTangentEnd, PlanOf's cubic blend), the end point and the deck untouched, within the OSM accuracy (6 m, Haklay 2010); the 110 deg joint
	// (way 60 -> deck 70) is past the limit (60 deg) and keeps its junction surface
	{
		const FRoad* R10 = RoadOf(10); const FRoad* R60 = RoadOf(60);
		const FVector2d Axis = (FVector2d(Deck->Centre.Last().X, Deck->Centre.Last().Y) - FVector2d(Deck->Centre[0].X, Deck->Centre[0].Y)).GetSafeNormal();
		const int32 Nr = R10 ? R10->Centre.Num() : 0;
		const FVector2d T10 = Nr >= 2 ? FVector2d(R10->Centre[Nr - 1].X - R10->Centre[Nr - 2].X, R10->Centre[Nr - 1].Y - R10->Centre[Nr - 2].Y).GetSafeNormal() : FVector2d::ZeroVector;
		const double Bend10 = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(T10 ^ Axis), T10 | Axis));
		const double EndOff = Nr ? FVector2d(R10->Centre.Last().X - R10->OsmGrid.Last().X, R10->Centre.Last().Y - R10->OsmGrid.Last().Y).Size() : 1e9;
		double Dev = 0.0;
		if (R10 && R10->OsmGrid.Num() >= 2)
		{
			const FVector2d A(R10->OsmGrid[R10->OsmGrid.Num() - 2].X, R10->OsmGrid[R10->OsmGrid.Num() - 2].Y), B(R10->OsmGrid.Last().X, R10->OsmGrid.Last().Y);
			const FVector2d U = (B - A).GetSafeNormal();
			for (const FVector3d& P : R10->Centre) { const FVector2d Q(P.X - A.X, P.Y - A.Y); Dev = FMath::Max(Dev, FMath::Abs(Q ^ U)); }
		}
		C.Check(R10 && Bend10 < 0.5 && EndOff < 1e-6 && Dev <= 6.0 && R10->EndBlendEndM >= 10.0, FString::Printf(TEXT("B7 way 10 meets deck 20 straight: its end tangent %.2f deg off the deck's axis (want < 0.5), the end point %.6f m off node 2, at most %.2f m off the mapped line, blended over %.1f m"), Bend10, EndOff, Dev, R10 ? R10->EndBlendEndM : 0.0));
		const HtsCorridorRoads::FDeckJoint* J2b = nullptr; for (const HtsCorridorRoads::FDeckJoint& J : Res.NetStats.DeckJoints) if (J.DeckWay == 20 && J.RoadWay == 10) J2b = &J;
		C.Check(J2b && J2b->BendDeg < 1.0 && !J2b->bPad && R60 && R60->EndBlendEndM == 0.0 && Res.NetStats.DeckPads == 1, FString::Printf(TEXT("B7 the network sees the joint at node 2 at %.2f deg (no pad); the 110 deg joint keeps its pad, no blend on way 60 (%d pads)"), J2b ? J2b->BendDeg : -1.0, Res.NetStats.DeckPads));
	}
	// B7b (24 Dec 2026, an 18 m hole in the road before the Kosi bridge): mapped points inside the blend keep their place along the bent plan. They fell back to the blend's start, up to 38 m off,
	// and the junction there cut the road at the wrong station. Both ends, two mapped points inside each blend
	{
		FRoad Rb; for (const double X : { 0.0, 60.0, 78.0, 90.0, 100.0 }) Rb.OsmGrid.Add(FVector3d(X, 0.0, 0.0));
		const double Lb = FMath::DegreesToRadians(20.0);
		Rb.CornerR.Init(0.0, Rb.OsmGrid.Num());
		double WorstB = 0.0; bool bOrder = true; FString At;
		for (int32 e = 0; e < 3; ++e)      // the end, the start, both
		{
			FRoad Rt = Rb;
			if (e != 1) { Rt.EndBlendEndM = 38.0; Rt.EndTangentEnd = FVector2d(FMath::Cos(Lb), FMath::Sin(Lb)); }
			if (e != 0) { Rt.EndBlendStartM = 38.0; Rt.EndTangentStart = FVector2d(FMath::Cos(Lb), FMath::Sin(Lb)); Rt.OsmGrid[1].X = 22.0; Rt.OsmGrid[2].X = 60.0 + e; }
			TArray<FVector2d> Pb; TArray<int32> Vb; PlanOf(Rt, 1.0, Pb, &Vb);
			if (Vb.Num() != Rt.OsmGrid.Num()) { bOrder = false; continue; }
			for (int32 i = 0; i < Vb.Num(); ++i)
			{
				if (!Pb.IsValidIndex(Vb[i]) || (i && Vb[i] <= Vb[i - 1])) { bOrder = false; continue; }
				WorstB = FMath::Max(WorstB, FMath::Abs(Pb[Vb[i]].X - Rt.OsmGrid[i].X)); At += FString::Printf(TEXT("%.0f->%.0f "), Rt.OsmGrid[i].X, Pb[Vb[i]].X);
			}
			bOrder &= Vb[0] == 0 && Vb.Last() == Pb.Num() - 1;
		}
		C.Check(bOrder && WorstB <= 1.5, FString::Printf(TEXT("B7b mapped points inside a road's bend onto a deck keep their place (worst %.1f m along the road, want <= 1.5; in order: %d) %s"), WorstB, bOrder ? 1 : 0, *At));
	}
	// B5 the culvert way is carved and seated like a road: the ground under its centre line sits the carve's sink under the surface, never at or above it
	TArray<float> Cz; Cz.SetNum(Res.Carved.R16.Num());
	for (int32 i = 0; i < Cz.Num(); ++i) Cz[i] = float(F.Geo.U16ToGameZ(Res.Carved.R16[i]));
	const FHtsHeightField Ground(F.Geo, MoveTemp(Cz));
	double CulHigh = -1e9; int32 Nc = 0;
	if (Res.Strips.Strips.IsValidIndex(ICul)) for (const FVector3d& P : Res.Strips.Strips[ICul].P) { CulHigh = FMath::Max(CulHigh, Ground.At(P.X, P.Y) - P.Z); ++Nc; }
	C.Check(Nc >= 2 && CulHigh <= -HtsCorridorRoads::CarveOptions().SinkM + 0.02, FString::Printf(TEXT("B5 the ground under the culvert way is the carve's sink under the road (highest %.3f m over %d stations; a bridge way's ground is never touched)"), CulHigh, Nc));
	// B6 (R2a, the region button): the same build with -SquareCentre 200 m east of the route's extent: the terrain square moves by 200 m on the quad grid, the grid origin and the
	// roads stay (every way still inside the square: 412 m half extent less the shift leaves node 1 at -169 m inside)
	{
		double Rx0 = 1e300, Rx1 = -1e300, Ry0 = 1e300, Ry1 = -1e300;
		for (const FVector3d& Pr : Cor.RouteLine) { Rx0 = FMath::Min(Rx0, Pr.X); Rx1 = FMath::Max(Rx1, Pr.X); Ry0 = FMath::Min(Ry0, Pr.Y); Ry1 = FMath::Max(Ry1, Pr.Y); }
		const FVector2d RouteC(0.5 * (Rx0 + Rx1), 0.5 * (Ry0 + Ry1));
		const FVector2d WantLL = Cor.Grid.Inverse(RouteC.X + 200.0, RouteC.Y);
		FSpec Spec2 = Spec; Spec2.SquareCentre = FVector2d(WantLL.X, WantLL.Y);
		FCorridor Cor2; FTerrain T2;
		const bool bB2 = Build(O, Dem, Spec2, Cor2, Err) && BuildTerrain(Cor2, M, 257, 4.0, T2, Err);
		C.Check(bB2 && FMath::IsNearlyEqual(Cor2.Grid.Lat0Deg, WantLL.X, 1e-12) && FMath::IsNearlyEqual(Cor2.Grid.Lon0Deg, WantLL.Y, 1e-12) && Cor2.SquareCentreXY == FVector2d(0, 0) && T2.X0 == -512.0 && T2.Y0 == 512.0,
			FString::Printf(TEXT("B6 -SquareCentre 200 m east: the grid origin moves to the given centre (R2c: one frame per region) and the terrain square is centred on it (origin %.9f / %.9f, square (%.1f, %.1f), terrain at %.1f / %.1f; %s)"), Cor2.Grid.Lat0Deg, Cor2.Grid.Lon0Deg, Cor2.SquareCentreXY.X, Cor2.SquareCentreXY.Y, T2.X0, T2.Y0, *Err));
		C.Check(bB2 && Cor2.Roads.Num() == Cor.Roads.Num(), FString::Printf(TEXT("B6 the roads stay (%d vs %d): every way still inside the moved square"), Cor2.Roads.Num(), Cor.Roads.Num()));
	}
}
