// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests) after #include "HtsBridgeGlue.h"; call BridgeGlue(C, Work) from Main after BridgeAssembler(C).
// R6 step 3, the bridge glue (HtsBridgeGlue.h). K35: the type table and the skew rule; the records of a synthetic corridor built as K8 builds its own (HtsCorridor::Build on a
// snapshot and a flat DEM tile; WriteTile of HtsCorridorBuildTests.inc), the courses by hand and the crossings of HtsCorridorWater::Crossings: a 25 m NH girder bridge over a
// river 20 deg off the square (2 spans, the skew, a 2 % deck put in by hand), an 8 m MDR slab over a stream, a 5 m deck over no course (a box culvert, imagery check), a 60 m
// truss over a river, the Kosi way id as a registered bridge (its file, the structure centred on the crossing), a bridge road without a source record.
// K36: the game frame (the rotation pins of the header: a barrier turned 180 deg on an east and on a north bridge, a tilted deck tile, a round trip through FRotationMatrix),
// the two JSON files read back with the engine's reader (the params object re-read by HtsBridgeParams::Parse), the break tests (a 0.5 m deck, a road that is no bridge, a deck
// wider than the kit takes, a span the validator refuses, a skew the kit clamps, a missing data directory, no water result, crossings of another corridor, a NaN deck, an empty corridor).

void BridgeGlue(FChecks& C, const FString& Work)
{
	namespace Bg = HtsBridgeGlue;
	using TP = TPair<FString, FString>;
	const FString Dir = Work / TEXT("bridge_glue");
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Dem = Dir / TEXT("dem");
	C.Check(WriteTile(Dem, 1000, 1000), TEXT("K35 synthetic DEM tile written"));
	const FString Data = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bridges"));
	auto Has = [](const TArray<FString>& L, const TCHAR* Text) { return L.ContainsByPredicate([Text](const FString& S) { return S.Contains(Text, ESearchCase::IgnoreCase); }); };

	// ---- K35 the type table (design values inside the validator's ranges) and the skew rule
	{
		FString T;
		TArray<double> S;
		Bg::TypeOf(5.0, TEXT(""), false, T, S);
		C.Check(T == TEXT("box_culvert") && S.Num() == 1 && FMath::IsNearlyEqual(S[0], 5.0), TEXT("K35 table: 5 m -> a box culvert of one cell"));
		Bg::TypeOf(6.0, TEXT("stream"), true, T, S);
		C.Check(T == TEXT("box_culvert"), TEXT("K35 table: 6 m is still a culvert (IRC:5-2015 cl.101.6: a bridge is over 6 m)"));
		Bg::TypeOf(6.01, TEXT("stream"), true, T, S);
		C.Check(T == TEXT("rcc_slab") && S.Num() == 1, TEXT("K35 table: just over 6 m -> a solid slab"));
		Bg::TypeOf(10.0, TEXT("river"), true, T, S);
		C.Check(T == TEXT("rcc_slab"), TEXT("K35 table: 10 m -> a slab (SP:13 Plate 9 stops at 10 m)"));
		Bg::TypeOf(10.01, TEXT("river"), true, T, S);
		C.Check(T == TEXT("rcc_girder") && S.Num() == 1, TEXT("K35 table: over 10 m -> a T-beam of one span"));
		Bg::TypeOf(20.0, TEXT(""), false, T, S);
		C.Check(T == TEXT("rcc_girder") && S.Num() == 1 && FMath::IsNearlyEqual(S[0], 20.0), TEXT("K35 table: 20 m -> one 20 m span"));
		Bg::TypeOf(20.01, TEXT(""), false, T, S);
		C.Check(T == TEXT("rcc_girder") && S.Num() == 2 && FMath::IsNearlyEqual(S[0] + S[1], 20.01), TEXT("K35 table: just over 20 m -> two equal spans"));
		Bg::TypeOf(40.0, TEXT("river"), true, T, S);
		C.Check(T == TEXT("rcc_girder") && S.Num() == 2 && FMath::IsNearlyEqual(S[1], 20.0), TEXT("K35 table: 40 m over a river -> 2 x 20 m girders"));
		Bg::TypeOf(40.01, TEXT("river"), true, T, S);
		C.Check(T == TEXT("steel_truss") && S.Num() == 1, TEXT("K35 table: over 40 m on a river -> one truss span"));
		Bg::TypeOf(40.01, TEXT("stream"), true, T, S);
		C.Check(T == TEXT("rcc_girder") && S.Num() == 3, TEXT("K35 table: over 40 m on a stream -> girders again, 3 spans"));
		Bg::TypeOf(40.01, TEXT(""), false, T, S);
		C.Check(T == TEXT("steel_truss"), TEXT("K35 table: over 40 m over no mapped course -> a truss (the same table by length)"));
		Bg::TypeOf(94.7, TEXT("river"), true, T, S);
		C.Check(T == TEXT("steel_truss") && FMath::IsNearlyEqual(S[0], 94.7), TEXT("K35 table: the corridor's longest deck (94.7 m) is inside the truss range"));
		// K40 (G14, 31 Oct): the culvert rule in one place (the road builder meshes those ways as roads), and the register's level decks (a masonry arch is level by design)
		C.Check(Bg::IsCulvertSpan(6.0) && Bg::IsCulvertSpan(0.0) && Bg::IsCulvertSpan(NAN) && !Bg::IsCulvertSpan(6.01), TEXT("K40 a deck of 6 m or less from start to end, or of no finite length, is a culvert span; 6.01 m is not"));
		{
			TSet<int64> Lv; TArray<FString> Notes;
			Bg::LevelDeckWays(Data, Lv, &Notes);
			C.Check(Lv.Num() == 1 && Lv.Contains(357309432ll) && Notes.Num() == 0, FString::Printf(TEXT("K40 the register's level decks: the Kosi arch alone (%d way(s), %d note(s))"), Lv.Num(), Notes.Num()));
			TSet<int64> None; Notes.Reset();
			Bg::LevelDeckWays(Work / TEXT("no_such_dir"), None, &Notes);
			C.Check(None.Num() == 0 && Notes.Num() == 1 && Notes[0].Contains(TEXT("kosi_357309432.json")), TEXT("K40 break: a missing data directory levels nothing and leaves one note naming the file"));
		}
		Bg::TypeOf(NAN, TEXT("river"), true, T, S);
		C.Check(T == TEXT("box_culvert") && S.Num() == 1, TEXT("K35 break: a NaN length gives a set the validator refuses, not a crash"));
		const double S20 = FMath::Sin(FMath::DegreesToRadians(20.0)), C20 = FMath::Cos(FMath::DegreesToRadians(20.0));
		C.Near(Bg::SkewDeg(FVector2d(1.0, 0.0), FVector2d(0.0, 1.0)), 0.0, 1e-9, TEXT("K35 skew: a course square to the deck is 0"));
		C.Near(Bg::SkewDeg(FVector2d(1.0, 0.0), FVector2d(S20, C20)), -20.0, 1e-9, TEXT("K35 skew: a course 20 deg clockwise from the square is -20 (+ = anticlockwise seen from above)"));
		C.Near(Bg::SkewDeg(FVector2d(1.0, 0.0), FVector2d(-S20, -C20)), -20.0, 1e-9, TEXT("K35 skew: the course's sense does not matter"));
		C.Near(Bg::SkewDeg(FVector2d(0.0, 1.0), FVector2d(C20, S20)), 20.0, 1e-9, TEXT("K35 skew: a north deck, the course 20 deg anticlockwise from east: +20"));
		C.Near(Bg::SkewDeg(FVector2d(1.0, 0.0), FVector2d(1.0, 0.0)), 90.0, 1e-9, TEXT("K35 skew: a course along the deck folds to 90 (Build clamps it to the kit's 45)"));
		C.Near(Bg::SkewDeg(FVector2d(1.0, 0.0), FVector2d(0.0, 0.0)), 0.0, 1e-9, TEXT("K35 skew: no course direction is 0"));
		C.Check(Bg::RegisterFile(357309432) && FString(Bg::RegisterFile(357309432)) == TEXT("kosi_357309432.json") && Bg::RegisterFile(101) == nullptr, TEXT("K35 the register: the Kosi way only"));
	}

	// ---- the synthetic corridor: the route (way 100) along 29.6 N, the bridge ways 55 m north of it (inside the 150 m buffer), each a road of its own
	FHtsCorridorOsm O;
	O.South = 29.5; O.West = 79.5; O.North = 29.7; O.East = 79.7;
	auto Node = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& Nr = O.Nodes.AddDefaulted_GetRef(); Nr.Id = Id; Nr.Lat = La; Nr.Lon = Lo; Nr.Version = 1; Nr.Timestamp = 1700000000; };
	auto Way = [&](int64 Id, TArray<int64> Refs, TArray<TP> Tags) { FHtsOsmWayRec& Wr = O.Ways.AddDefaulted_GetRef(); Wr.Id = Id; Wr.Version = 1; Wr.Timestamp = 1710000000; Wr.Refs = Refs; for (const TP& T : Tags) { Wr.Tags.Keys.Add(T.Key); Wr.Tags.Values.Add(T.Value); } };
	const double LatB = 29.6005, DegPerM = 1.0 / 96890.0;      // a degree of longitude at 29.6 N on the corridor grid (ellipsoid 96,875 m x the grid's 1.000157 at 1,000 m): lengths within 0.1 %
	auto Deck = [&](int64 N0, double Lon0, double LenM) { Node(N0, LatB, Lon0); Node(N0 + 1, LatB, Lon0 + LenM * DegPerM); return TArray<int64>({ N0, N0 + 1 }); };
	Node(1, 29.60, 79.600); Node(2, 29.60, 79.606);
	const TArray<int64> Na = Deck(11, 79.6000, 25.0), Nb = Deck(13, 79.6020, 8.0), Nc = Deck(15, 79.6025, 5.0), Nd = Deck(17, 79.6030, 60.0), Ne = Deck(19, 79.6040, 0.5), Nf = Deck(21, 79.6045, 120.0), Ng = Deck(23, 79.6010, 39.2);
	Way(100, { 1, 2 }, { TP(TEXT("highway"), TEXT("tertiary")) });
	Way(101, Na, { TP(TEXT("highway"), TEXT("trunk")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("width"), TEXT("7.5")), TP(TEXT("name"), TEXT("Test NH bridge")) });      // 7.5 m: the two-lane minimum (IRC:5 cl.104.3.1), so Derive gives no 1.5-lane warning
	Way(102, Nb, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("width"), TEXT("5.5")) });
	Way(103, Nc, { TP(TEXT("highway"), TEXT("unclassified")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("width"), TEXT("3.5")) });
	Way(104, Nd, { TP(TEXT("highway"), TEXT("primary")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("width"), TEXT("7")), TP(TEXT("start_date"), TEXT("1962-05")) });
	Way(105, Ne, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("bridge"), TEXT("yes")) });
	Way(106, Nf, { TP(TEXT("highway"), TEXT("primary")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("width"), TEXT("7")) });
	Way(357309432, Ng, { TP(TEXT("highway"), TEXT("trunk")), TP(TEXT("bridge"), TEXT("yes")), TP(TEXT("width"), TEXT("7")), TP(TEXT("ref"), TEXT("NH109")) });
	HtsCorridor::FSpec Spec;
	Spec.Name = TEXT("bridge_glue"); Spec.Waypoints = { FVector2d(29.60, 79.600), FVector2d(29.60, 79.606) }; Spec.BufferM = 150.0;
	HtsCorridor::FCorridor Cor;
	FString Err;
	const bool bBuilt = HtsCorridor::Build(O, Dem, Spec, Cor, Err);
	C.Check(bBuilt && Cor.Roads.Num() == 8, FString::Printf(TEXT("K35 the synthetic corridor builds with the route and 7 bridge ways (%d roads, %s)"), Cor.Roads.Num(), *Err));
	if (!bBuilt) return;
	auto RoadOf = [&](int64 WayId) { for (int32 r = 0; r < Cor.Roads.Num(); ++r) if (Cor.Roads[r].Source && Cor.Roads[r].Source->Id == WayId) return r; return (int32)INDEX_NONE; };
	const int32 Ra = RoadOf(101), Rb = RoadOf(102), Rc = RoadOf(103), Rd = RoadOf(104), Re = RoadOf(105), Rf = RoadOf(106), Rg = RoadOf(357309432), Rroute = RoadOf(100);
	C.Check(Ra >= 0 && Rb >= 0 && Rc >= 0 && Rd >= 0 && Re >= 0 && Rf >= 0 && Rg >= 0 && Rroute >= 0, TEXT("K35 every way of the snapshot is a corridor road"));
	if (Ra < 0 || Rb < 0 || Rc < 0 || Rd < 0 || Re < 0 || Rf < 0 || Rg < 0 || Rroute < 0) return;
	C.Check(Cor.Roads[Ra].bBridge && !Cor.Roads[Rroute].bBridge && Cor.Roads[Ra].Centre.Num() >= 2 && FMath::Abs(FVector2d(Cor.Roads[Ra].Centre.Last() - Cor.Roads[Ra].Centre[0]).Size() - 25.0) < 0.1,
		FString::Printf(TEXT("K35 the 25 m deck is a bridge road of about 25 m (%.3f m); the route is no bridge"), Cor.Roads[Ra].Centre.Num() ? FVector2d(Cor.Roads[Ra].Centre.Last() - Cor.Roads[Ra].Centre[0]).Size() : 0.0));
	// (a) climbs 2 % along its deck: put in by hand, the DEM tile is flat (as K15 moves a plan by hand)
	{
		TArray<FVector3d>& Ce = Cor.Roads[Ra].Centre;
		const FVector3d S0 = Ce[0];
		for (FVector3d& P : Ce) P.Z = 1000.0 + 0.02 * FVector2d(P.X - S0.X, P.Y - S0.Y).Size();
	}
	// the courses by hand (grid metres, z = the water surface; the points run downstream): a 12 m river under (a) 20 deg clockwise from the square, a 2 m stream square under (b),
	// rivers square under (d), (f) and the Kosi way (g); each crosses its deck CourseOffM past the deck's middle (the middle of an 8 / 60 / 39.2 m deck is a densified vertex, where
	// a crossing could be counted on both segments)
	const double CourseOffM = 1.3;
	HtsCorridorWater::FResult W;
	auto CrossAt = [&](int32 Road)
	{
		const HtsCorridor::FRoad& R = Cor.Roads[Road];
		const FVector3d A0 = R.Centre[0], A1 = R.Centre.Last();
		const FVector2d Dd = FVector2d(A1.X - A0.X, A1.Y - A0.Y).GetSafeNormal();
		return FVector3d(0.5 * (A0.X + A1.X) + Dd.X * CourseOffM, 0.5 * (A0.Y + A1.Y) + Dd.Y * CourseOffM, 0.5 * (A0.Z + A1.Z));
	};
	auto Course = [&](int64 WayId, const TCHAR* Kind, double WidthM, int32 Road, double ClockDeg, double WaterZ)
	{
		const FVector3d Mid = CrossAt(Road);
		const FVector2d Cd(FMath::Sin(FMath::DegreesToRadians(ClockDeg)), FMath::Cos(FMath::DegreesToRadians(ClockDeg)));      // ClockDeg clockwise from north, the flow northward
		HtsCorridorWater::FRiver& Rv = W.Rivers.AddDefaulted_GetRef();
		Rv.Way = WayId; Rv.Kind = Kind; Rv.Name = FString::Printf(TEXT("course %lld"), WayId); Rv.DepthM = 0.3;
		Rv.Pts = { FVector3d(Mid.X - Cd.X * 60.0, Mid.Y - Cd.Y * 60.0, WaterZ), FVector3d(Mid.X + Cd.X * 60.0, Mid.Y + Cd.Y * 60.0, WaterZ) };
		Rv.Width = { WidthM, WidthM };
		Rv.From = { HtsCorridorWater::EWidthFrom::Class, HtsCorridorWater::EWidthFrom::Class };
		Rv.FloorZ = { WaterZ - 0.3, WaterZ - 0.3 };
	};
	Course(1, TEXT("river"), 12.0, Ra, 20.0, 997.0);
	Course(2, TEXT("stream"), 2.0, Rb, 0.0, 998.5);
	Course(3, TEXT("river"), 15.0, Rd, 0.0, 994.0);
	Course(4, TEXT("river"), 15.0, Rf, 0.0, 994.0);
	Course(5, TEXT("river"), 12.0, Rg, 0.0, 994.1);
	TArray<HtsCorridorWater::FCrossing> Cul, Brg;
	TArray<int32> NoCourse;
	HtsCorridorWater::Crossings(W, Cor, Cul, Brg, NoCourse);
	C.Check(Brg.Num() == 5 && NoCourse.Num() == 2 && NoCourse.Contains(Rc) && NoCourse.Contains(Re), FString::Printf(TEXT("K35 the crossings: 5 decks over a course, the 5 m and the 0.5 m deck over none (%d, %d)"), Brg.Num(), NoCourse.Num()));
	HtsCorridorRoads::FFrame F;
	F.OffX = 123.4; F.OffY = -56.7;
	Bg::FResult G;
	FString Ge;
	const bool bGlue = Bg::Build(Cor, &W, Brg, NoCourse, F, Data, G, Ge);
	C.Check(bGlue && G.Bridges.Num() == 7, FString::Printf(TEXT("K35 Build: one record per bridge road, none for the route (%d records, %s)"), G.Bridges.Num(), *Ge));
	if (!bGlue) return;
	auto Rec = [](const Bg::FResult& Res, int32 Road) -> const Bg::FBridgeRecord* { for (const Bg::FBridgeRecord& B : Res.Bridges) if (B.Road == Road) return &B; return nullptr; };
	const Bg::FBridgeRecord* A = Rec(G, Ra); const Bg::FBridgeRecord* Bb = Rec(G, Rb); const Bg::FBridgeRecord* Cc = Rec(G, Rc); const Bg::FBridgeRecord* D = Rec(G, Rd);
	const Bg::FBridgeRecord* E = Rec(G, Re); const Bg::FBridgeRecord* Fr = Rec(G, Rf); const Bg::FBridgeRecord* Gg = Rec(G, Rg);
	C.Check(A && Bb && Cc && D && E && Fr && Gg && !Rec(G, Rroute), TEXT("K35 every bridge road has a record, the route (no bridge) is ignored"));
	if (!(A && Bb && Cc && D && E && Fr && Gg)) return;
	C.Check(G.WithCourse == 5 && G.WithoutCourse == 2 && G.Registered == 1 && G.Built == 5 && G.Refused == 2 && G.Instances > 1000, FString::Printf(TEXT("K35 the counts: 5 over a course, 2 without, 1 registered, 5 built, 2 refused, %lld instances"), G.Instances));

	// ---- (a) the 25 m NH girder bridge over the skewed river
	{
		const double L = A->LengthM;
		C.Check(A->Way == 101 && A->Type == TEXT("rcc_girder") && A->Params.SpansM.Num() == 2 && FMath::Abs(A->Params.SpansM[0] - L / 2.0) < 1e-9 && FMath::Abs(L - 25.0) < 0.1 && A->Source.StartsWith(TEXT("table")),
			FString::Printf(TEXT("K35 (a) %.2f m deck -> rcc_girder, 2 equal spans from the table (%s)"), L, *A->Type));
		C.Check(A->Course == 0 && A->CourseKind == TEXT("river") && A->CourseWay == 1 && FMath::Abs(A->CourseWidthM - 12.0) < 1e-9 && A->Crossings == 1 && !A->bImageryCheck, TEXT("K35 (a) the crossing: river 1, 12 m wide, one crossing, no imagery check"));
		C.Near(A->SkewMeasuredDeg, -20.0, 0.3, TEXT("K35 (a) skew from the course direction at the crossing: -20 deg (clockwise from the square)"));
		C.Near(A->SkewDeg, A->SkewMeasuredDeg, 1e-12, TEXT("K35 (a) a skew inside the kit's 45 deg is given as measured"));
		C.Near(A->Gradient, 0.02, 1e-9, TEXT("K35 (a) gradient from the deck's end heights: 2 %"));
		C.Near(A->Params.Gradient, 0.02, 1e-9, TEXT("K35 (a) ... and the parameter set carries it"));
		C.Near(A->Params.DeckWidthM, 7.5 + 0.9, 1e-9, TEXT("K35 (a) deck width = the road's 7.5 m + 2 x 0.45 m kerb"));
		C.Near(A->Params.CarriagewayM, 7.5, 1e-9, TEXT("K35 (a) carriageway = the road width"));
		const double StationA = (A->At.X - A->Start.X) * A->Dir.X + (A->At.Y - A->Start.Y) * A->Dir.Y;
		C.Near(StationA, 0.5 * L + CourseOffM, 0.05, TEXT("K35 (a) the crossing point sits 1.3 m past the deck's middle, as the course was laid"));
		C.Near(A->ClearM, 1000.0 + 0.02 * StationA - 997.0, 0.01, TEXT("K35 (a) clearance at the crossing: the 2 % deck's height there over the 997 m water (about 3.28 m)"));
		C.Near(A->Params.DeckTopAboveBedM, 4.5, 1e-6, TEXT("K35 (a) deck_top_above_bed = start z 1000 - (water 997 - 1.5 m river depth) = 4.5 m"));
		C.Near(A->BedZ, 995.5, 1e-6, TEXT("K35 (a) the bed at the water surface less the river depth"));
		C.Check(A->Params.Railing == TEXT("crash_barrier_rcc") && A->Params.Pier.Type == TEXT("wall") && A->Params.Abutment.Type == TEXT("rcc_wall") && A->Params.Material == TEXT("concrete"), TEXT("K35 (a) NH: crash barriers, wall pier (2 spans), RCC abutments"));
		C.Check(A->Params.Age.bHasYear && A->Params.Age.Year == Bg::DesignYear && FMath::IsNearlyEqual(A->Params.Age.Weathering, Bg::DesignWeathering), TEXT("K35 (a) no start_date: the design year and weathering"));
		C.Check(A->Params.Id == TEXT("osm_101") && A->Params.Name == TEXT("Test NH bridge") && A->Params.SourceTags.Contains(TEXT("bridge")) && A->Params.Provenance.Contains(TEXT("type")) && A->Params.Provenance.Contains(TEXT("deck_top_above_bed_m")), TEXT("K35 (a) id, name, the way's tags and the provenance travel with the set"));
		C.Check(A->Errors.IsEmpty() && A->bBuilt && A->Instances.Num() > 100 && A->Warnings.IsEmpty(), FString::Printf(TEXT("K35 (a) validates and assembles (%d instances; %s)"), A->Instances.Num(), *FString::Join(A->Errors, TEXT("; "))));
		TArray<HtsBridgeAssembler::FInstance> Again;
		FString Ea;
		C.Check(HtsBridgeAssembler::Assemble(A->Params, HtsBridgeParams::Derive(A->Params), Again, Ea) && Again.Num() == A->Instances.Num(), FString::Printf(TEXT("K35 (a) the instance count is Assemble's for the same set (%d vs %d)"), Again.Num(), A->Instances.Num()));
		C.Check((A->Origin - A->Start).GetAbsMax() < 1e-12 && (A->Start - Cor.Roads[Ra].Centre[0]).GetAbsMax() < 1e-12 && (A->End - Cor.Roads[Ra].Centre.Last()).GetAbsMax() < 1e-12, TEXT("K35 (a) the frame's origin is the deck start = the road's first processed point"));
		C.Near(A->YawGameDeg, 0.0, 0.1, TEXT("K35 (a) an east deck: UE yaw 0 in the game frame"));
		C.Check((A->OriginGame - F.GridToGame(A->Start)).GetAbsMax() < 1e-12, TEXT("K35 (a) the origin in the game frame through FFrame::GridToGame"));
		if (A->Instances.Num())
		{
			// the first deck-level piece (a deck tile at x = 0 on the start line) lands at the start in the game frame within 1 cm
			const HtsBridgeAssembler::FInstance& I0 = A->Instances[0];
			const Bg::FGameInstance G0 = Bg::ToGame(I0, A->Origin, A->Dir, F);
			const FVector2d Left(-A->Dir.Y, A->Dir.X);
			const FVector3d WantGrid(A->Start.X + Left.X * I0.Loc.Y, A->Start.Y + Left.Y * I0.Loc.Y, A->Start.Z);
			C.Check(I0.Piece.StartsWith(TEXT("SM_HTS_Br_DeckSlab")) && FMath::Abs(I0.Loc.X) < 1e-9 && FMath::Abs(I0.Loc.Z) < 1e-9 && (G0.LocCm - F.GridToGame(WantGrid) * 100.0).GetAbsMax() < 1.0,
				FString::Printf(TEXT("K35 (a) the first deck tile (%s at x 0) lands on the start line in the game frame within 1 cm"), *I0.Piece));
			// the right-side barrier through the whole chain: turned 180 deg on a 2 % deck: UE yaw 180, pitch -atan(0.02) (its +X runs back down the slope)
			const HtsBridgeAssembler::FInstance* Right = A->Instances.FindByPredicate([](const HtsBridgeAssembler::FInstance& I) { return I.Piece == TEXT("SM_HTS_Br_CrashBarrier_L2") && FMath::Abs(FMath::Abs(I.RotDeg.Z) - 180.0) < 1e-6; });
			const Bg::FGameInstance Gr = Right ? Bg::ToGame(*Right, A->Origin, A->Dir, F) : Bg::FGameInstance();
			C.Check(Right && FMath::Abs(FMath::Abs(Gr.Rot.Yaw) - 180.0) < 0.2 && FMath::Abs(Gr.Rot.Pitch + FMath::RadiansToDegrees(FMath::Atan(0.02))) < 0.01 && FMath::Abs(Gr.Rot.Roll) < 0.01,
				FString::Printf(TEXT("K35 (a) a right-side barrier on the 2 %% deck: UE yaw 180, pitch -1.146, roll 0 (got %.3f, %.3f, %.3f)"), Gr.Rot.Yaw, Gr.Rot.Pitch, Gr.Rot.Roll));
		}
	}
	// ---- (b) the 8 m MDR slab over the stream, (c) the 5 m deck over nothing, (d) the 60 m truss
	{
		C.Check(Bb->Type == TEXT("rcc_slab") && Bb->Params.SpansM.Num() == 1 && FMath::Abs(Bb->LengthM - 8.0) < 0.05 && Bb->CourseKind == TEXT("stream") && Bb->Params.Railing == TEXT("rcc_post") && Bb->Params.Pier.Type == TEXT("none"), TEXT("K35 (b) 8 m over a stream -> rcc_slab, one span, RCC posts on the MDR, no pier"));
		C.Near(Bb->SkewDeg, 0.0, 0.3, TEXT("K35 (b) a square crossing: skew 0"));
		C.Near(Bb->Params.DeckTopAboveBedM, 2.0, 1e-6, TEXT("K35 (b) deck_top_above_bed = 1000 - (998.5 - 0.5 m stream depth) = 2.0 m"));
		C.Near(Bb->Params.DeckWidthM, 5.5 + 0.9, 1e-9, TEXT("K35 (b) deck width 6.4 m"));
		C.Check(Bb->Errors.IsEmpty() && Bb->bBuilt && Bb->Instances.Num() > 50, FString::Printf(TEXT("K35 (b) builds (%d instances; %s)"), Bb->Instances.Num(), *FString::Join(Bb->Errors, TEXT("; "))));
		C.Check(Cc->Type == TEXT("box_culvert") && Cc->bImageryCheck && Cc->Course == INDEX_NONE && Cc->Crossings == 0 && Has(Cc->Notes, TEXT("imagery")), TEXT("K35 (c) 5 m over no course -> a box culvert, flagged for the imagery check"));
		const double Wall = HtsBridgeParams::BoxWall(Cc->LengthM);
		C.Check(Cc->Params.Culvert.bHasCellH && FMath::IsNearlyEqual(Cc->Params.Culvert.CellHM, Bg::BoxCellMinHM) && FMath::Abs(Cc->Params.DeckTopAboveBedM - (Bg::BoxCellMinHM + 2.0 * Wall)) < 1e-6 && FMath::Abs(Cc->DeckAboveBedRawM) < 1e-9 && Has(Cc->Notes, TEXT("raised")),
			FString::Printf(TEXT("K35 (c) the flat DEM gives no height under the deck: the cell squeezed to %.1f m, the deck raised to the box minimum %.3f m with a note (got %.3f)"), Bg::BoxCellMinHM, Bg::BoxCellMinHM + 2.0 * Wall, Cc->Params.DeckTopAboveBedM));
		C.Check(Cc->Errors.IsEmpty() && Cc->bBuilt && Cc->Params.Railing == TEXT("masonry_parapet") && Cc->Params.Abutment.Type == TEXT("none"), FString::Printf(TEXT("K35 (c) builds with the kit's culvert defaults (%s)"), *FString::Join(Cc->Errors, TEXT("; "))));
		C.Check(D->Type == TEXT("steel_truss") && D->Params.SpansM.Num() == 1 && FMath::Abs(D->LengthM - 60.0) < 0.1 && D->Params.Railing == TEXT("steel_rail") && D->Params.Truss.Form == TEXT("pratt") && D->Params.Material == TEXT("steel"), TEXT("K35 (d) 60 m over a river -> one steel truss span, Pratt, steel railing"));
		C.Near(D->Params.DeckTopAboveBedM, 7.5, 1e-6, TEXT("K35 (d) deck_top_above_bed = 1000 - (994 - 1.5) = 7.5 m"));
		C.Check(D->Params.Age.Year == 1962 && FMath::IsNearlyEqual(D->Params.Age.Weathering, 0.8) && D->Params.Provenance.FindRef(TEXT("age")).Contains(TEXT("start_date")), TEXT("K35 (d) start_date=1962-05 -> year 1962, weathering 0.8 (design by age: before 1980), provenance says osm"));
		C.Check(D->Errors.IsEmpty() && D->bBuilt && D->Instances.Num() > 100 && D->Params.Pier.Type == TEXT("none"), FString::Printf(TEXT("K35 (d) builds (%d instances; %s)"), D->Instances.Num(), *FString::Join(D->Errors, TEXT("; "))));
	}
	// ---- (g) the registered Kosi way: its file, the road's ends, the structure centred on the crossing
	{
		C.Check(Gg->Way == 357309432 && Gg->Type == TEXT("masonry_arch") && Gg->RegisterFile == TEXT("kosi_357309432.json") && Gg->Source.StartsWith(TEXT("register")), FString::Printf(TEXT("K35 (g) the Kosi way is read from its register file (%s: %s)"), *Gg->Type, *Gg->Source));
		C.Check(FMath::IsNearlyEqual(Gg->Params.DeckTopAboveBedM, Gg->DeckAboveBedRawM, 1e-9) && FMath::Abs(Gg->DeckAboveBedRawM - 7.4) < 0.05 && Gg->Params.Age.Year == 1923 && FMath::IsNearlyEqual(Gg->Params.Age.Weathering, 0.8) && Gg->Params.bHasLength && FMath::IsNearlyEqual(Gg->Params.LengthM, 39.94) && Gg->Params.SpansM.Num() == 1 && FMath::IsNearlyEqual(Gg->Params.SpansM[0], 30.8),
			TEXT("K35 (g) the height comes from the corridor (the deck minus the water bed, 7.4 m; the file's 5.9 replaced: G14c), the year 1923, weathering 0.8, length 39.94 m and span 30.8 m are kept"));
		C.Check((FVector2d(Gg->Params.Start) - FVector2d(Gg->Start)).Size() < 1e-9 && (FVector2d(Gg->Params.End) - FVector2d(Gg->End)).Size() < 1e-9 && FMath::Abs(Gg->Params.Gradient - Gg->Gradient) < 1e-12 && FMath::Abs(Gg->Params.SkewDeg - Gg->SkewDeg) < 1e-12,
			TEXT("K35 (g) start, end, gradient and skew come from the corridor road"));
		C.Check(Has(Gg->Notes, TEXT("file's start")) && Has(Gg->Notes, TEXT("file's end")), TEXT("K35 (g) the file's start / end lie more than 5 m from this road's: noted"));
		C.Check(Has(Gg->Notes, TEXT("from the corridor")) && Has(Gg->Notes, TEXT("the file said 5.90")) && Gg->Params.Provenance.Contains(TEXT("deck_top_above_bed_m")) && Gg->Params.Provenance[TEXT("deck_top_above_bed_m")].StartsWith(TEXT("corridor")), FString::Printf(TEXT("K35 (g) the replacement is noted with the file's 5.9 and carried in the provenance (%.2f)"), Gg->DeckAboveBedRawM));
		const double Station = (Gg->Origin.X - Gg->Start.X) * Gg->Dir.X + (Gg->Origin.Y - Gg->Start.Y) * Gg->Dir.Y;
		C.Near(Station, 0.5 * Gg->LengthM + CourseOffM - 0.5 * Gg->Derived.LengthM, 0.02, TEXT("K35 (g) the 39.94 m structure centred on the crossing 1.3 m past mid deck: the origin at station 20.9 - 19.97 = 0.93 m"));
		C.Check(Has(Gg->Notes, TEXT("centred")) && FMath::Abs(Gg->BedZ - (Gg->Origin.Z - Gg->DeckAboveBedRawM)) < 1e-9, TEXT("K35 (g) the centring noted; the bed the corridor's 7.4 m under the origin"));
		TArray<HtsBridgeAssembler::FInstance> Again;
		FString Ea;
		C.Check(Gg->Errors.IsEmpty() && Gg->bBuilt && HtsBridgeAssembler::Assemble(Gg->Params, HtsBridgeParams::Derive(Gg->Params), Again, Ea) && Again.Num() == Gg->Instances.Num() && Gg->Instances.Num() > 1000,
			FString::Printf(TEXT("K35 (g) the Kosi assembles as its file does (%d instances; %s)"), Gg->Instances.Num(), *FString::Join(Gg->Errors, TEXT("; "))));
	}
	// ---- (e) the 0.5 m deck and (f) the 120 m truss the validator refuses
	{
		C.Check(E->Errors.Num() == 1 && Has(E->Errors, TEXT("shorter")) && E->Instances.IsEmpty() && !E->bBuilt && E->Type.IsEmpty(), FString::Printf(TEXT("K35 break: a bridge road with 2 points 0.5 m apart: one message, no set, no instances (%s)"), *FString::Join(E->Errors, TEXT("; "))));
		C.Check(Fr->Type == TEXT("steel_truss") && Has(Fr->Errors, TEXT("outside steel_truss range")) && Fr->Instances.IsEmpty() && !Fr->bBuilt && Fr->Derived.Spans == 1, FString::Printf(TEXT("K35 break: a 120 m river deck asks for a truss the validator refuses: the record carries the message, no instances (%s)"), *FString::Join(Fr->Errors, TEXT("; "))));
	}

	// ---- K36 the game frame: the rotation pins of the header
	{
		HtsCorridorRoads::FFrame Fp;
		Fp.OffX = 10.0; Fp.OffY = -5.0;
		const FVector3d Og(100.0, 200.0, 1000.0);
		HtsBridgeAssembler::FInstance Bar;
		Bar.Piece = TEXT("SM_HTS_Br_CrashBarrier_L2"); Bar.Loc = FVector3d(2.0, -3.95, 0.0); Bar.RotDeg = FVector3d(0.0, 0.0, 180.0);
		// the rows are exact (FMath::Sin / Cos). A rotator rebuilt into a matrix by UE (TRotationTranslationMatrix<double>, x64 vector path) scales its degrees with the FLOAT
		// constant GlobalVectorConstants::DEG_TO_RAD (relative error 1.6e-8; the double family DOUBLE_DEG_TO_RAD_* is used elsewhere, UnrealMath.cpp line 490): exact at 0, about
		// 2.5e-8 off at 90 deg, which the first run (31 Oct) showed as 1e-9 failures at every non-zero yaw. The round trip is held to 1e-6 (0.00006 deg), the rows to 1e-9, and
		// every check prints its deviations
		constexpr double RowTol = 1e-9, TripTol = 1e-6;
		auto RowDev = [](const Bg::FGameInstance& Gi, const FVector3d& X, const FVector3d& Y, const FVector3d& Z) { return FMath::Max3((Gi.Rows[0] - X).GetAbsMax(), (Gi.Rows[1] - Y).GetAbsMax(), (Gi.Rows[2] - Z).GetAbsMax()); };
		auto TripDev = [](const Bg::FGameInstance& Gi)      // the rotator rebuilt as a matrix against the rows: UE reads the rotator the way the rows say
		{
			const FRotationMatrix M(Gi.Rot);
			return FMath::Max3((M.GetScaledAxis(EAxis::X) - Gi.Rows[0]).GetAbsMax(), (M.GetScaledAxis(EAxis::Y) - Gi.Rows[1]).GetAbsMax(), (M.GetScaledAxis(EAxis::Z) - Gi.Rows[2]).GetAbsMax());
		};
		auto Got = [](const Bg::FGameInstance& Gi)
		{
			return FString::Printf(TEXT("rows (%.9f %.9f %.9f) (%.9f %.9f %.9f) (%.9f %.9f %.9f), rot roll %.9f pitch %.9f yaw %.9f, loc_cm (%.3f %.3f %.3f)"), Gi.Rows[0].X, Gi.Rows[0].Y, Gi.Rows[0].Z, Gi.Rows[1].X, Gi.Rows[1].Y, Gi.Rows[1].Z,
				Gi.Rows[2].X, Gi.Rows[2].Y, Gi.Rows[2].Z, Gi.Rot.Roll, Gi.Rot.Pitch, Gi.Rot.Yaw, Gi.LocCm.X, Gi.LocCm.Y, Gi.LocCm.Z);
		};
		// east: the barrier at bridge (2, -3.95, 0) -> grid (102, 196.05, 1000) -> game (92, -191.05, 1000) m; turned 180 about Z: its +X points west in both frames: yaw 180
		const Bg::FGameInstance Ea = Bg::ToGame(Bar, Og, FVector2d(1.0, 0.0), Fp);
		C.Check(Ea.Piece == Bar.Piece && (Ea.LocCm - FVector3d(9200.0, -19105.0, 100000.0)).GetAbsMax() < 1e-6 && (Ea.Scale - FVector3d(1.0, 1.0, 1.0)).GetAbsMax() < 1e-12, TEXT("K36 east bridge: the right-side barrier's UE location (x east, y south, cm)"));
		C.Check(FMath::Abs(FMath::Abs(Ea.Rot.Yaw) - 180.0) < 1e-6 && FMath::Abs(Ea.Rot.Pitch) < 1e-6 && FMath::Abs(Ea.Rot.Roll) < 1e-6, FString::Printf(TEXT("K36 east bridge: a barrier turned 180 deg has UE yaw 180, pitch 0, roll 0 (got %.6f, %.6f, %.6f)"), Ea.Rot.Yaw, Ea.Rot.Pitch, Ea.Rot.Roll));
		const double EaRows = RowDev(Ea, FVector3d(-1.0, 0.0, 0.0), FVector3d(0.0, -1.0, 0.0), FVector3d(0.0, 0.0, 1.0)), EaTrip = TripDev(Ea);
		C.Check(EaRows < RowTol && EaTrip < TripTol, FString::Printf(TEXT("K36 east bridge: the rows (-1 0 0), (0 -1 0), (0 0 1) = S R S (off %.3g), and the rotator rebuilds them (off %.3g); %s"), EaRows, EaTrip, *Got(Ea)));
		// north: X_axis (0, 1), Y_axis (-1, 0): the barrier at grid (103.95, 202, 1000) -> game (93.95, -197, 1000); turned 180: its +X points south = UE +Y: yaw 90
		const Bg::FGameInstance No = Bg::ToGame(Bar, Og, FVector2d(0.0, 1.0), Fp);
		C.Check((No.LocCm - FVector3d(9395.0, -19700.0, 100000.0)).GetAbsMax() < 1e-6, TEXT("K36 north bridge: the barrier's UE location (left of the deck = grid west = UE -x)"));
		C.Check(FMath::Abs(No.Rot.Yaw - 90.0) < 1e-6 && FMath::Abs(No.Rot.Pitch) < 1e-6 && FMath::Abs(No.Rot.Roll) < 1e-6, FString::Printf(TEXT("K36 north bridge: a barrier turned 180 deg points south = UE +Y: yaw 90, pitch 0, roll 0 (got %.6f, %.6f, %.6f)"), No.Rot.Yaw, No.Rot.Pitch, No.Rot.Roll));
		const double NoRows = RowDev(No, FVector3d(0.0, 1.0, 0.0), FVector3d(-1.0, 0.0, 0.0), FVector3d(0.0, 0.0, 1.0)), NoTrip = TripDev(No);
		C.Check(NoRows < RowTol && NoTrip < TripTol, FString::Printf(TEXT("K36 north bridge: the rows (0 1 0), (-1 0 0), (0 0 1) (off %.3g), the rotator rebuilds them (off %.3g); %s"), NoRows, NoTrip, *Got(No)));
		// an unturned piece on the north bridge points north = UE -Y: yaw -90
		HtsBridgeAssembler::FInstance Plain;
		Plain.Piece = TEXT("SM_HTS_Br_Bearing");
		const Bg::FGameInstance Np = Bg::ToGame(Plain, Og, FVector2d(0.0, 1.0), Fp);
		const double NpRows = RowDev(Np, FVector3d(0.0, -1.0, 0.0), FVector3d(1.0, 0.0, 0.0), FVector3d(0.0, 0.0, 1.0)), NpTrip = TripDev(Np), NpLoc = (Np.LocCm - FVector3d(9000.0, -19500.0, 100000.0)).GetAbsMax();
		C.Check(FMath::Abs(Np.Rot.Yaw + 90.0) < 1e-6 && NpRows < RowTol && NpTrip < TripTol && NpLoc < 1e-6,
			FString::Printf(TEXT("K36 north bridge: an unturned piece has UE yaw -90 (north = -Y), rows (0 -1 0), (1 0 0), (0 0 1) (off %.3g), the round trip (off %.3g), the origin at game (90, -195) m (off %.3g cm); %s"), NpRows, NpTrip, NpLoc, *Got(Np)));
		// a deck tile on a 2 % deck (Blender rotation (0, -1.145763, 0): turned up about Y) on the east bridge: UE pitch +1.145763 (nose up along the rising deck), yaw 0; on the north bridge yaw -90
		HtsBridgeAssembler::FInstance Tile;
		Tile.Piece = TEXT("SM_HTS_Br_DeckSlab_2x2"); Tile.RotDeg = FVector3d(0.0, -1.145763, 0.0);
		const Bg::FGameInstance Te = Bg::ToGame(Tile, Og, FVector2d(1.0, 0.0), Fp), Tn = Bg::ToGame(Tile, Og, FVector2d(0.0, 1.0), Fp);
		const double Th = FMath::DegreesToRadians(1.145763);
		const double TeRows = RowDev(Te, FVector3d(FMath::Cos(Th), 0.0, FMath::Sin(Th)), FVector3d(0.0, 1.0, 0.0), FVector3d(-FMath::Sin(Th), 0.0, FMath::Cos(Th))), TeTrip = TripDev(Te);
		C.Check(FMath::Abs(Te.Rot.Pitch - 1.145763) < 1e-6 && FMath::Abs(Te.Rot.Yaw) < 1e-6 && FMath::Abs(Te.Rot.Roll) < 1e-6 && TeRows < RowTol && TeTrip < TripTol,
			FString::Printf(TEXT("K36 east bridge: a deck tile turned up by atan(0.02) has UE pitch +1.145763, yaw 0, roll 0 (got %.6f, %.6f, %.6f; rows off %.3g, round trip off %.3g)"), Te.Rot.Pitch, Te.Rot.Yaw, Te.Rot.Roll, TeRows, TeTrip));
		const double TnTrip = TripDev(Tn);
		C.Check(FMath::Abs(Tn.Rot.Pitch - 1.145763) < 1e-6 && FMath::Abs(Tn.Rot.Yaw + 90.0) < 1e-6 && FMath::Abs(Tn.Rot.Roll) < 1e-6 && TnTrip < TripTol,
			FString::Printf(TEXT("K36 north bridge: the same tile: pitch +1.145763, yaw -90, roll 0 (got %.6f, %.6f, %.6f; round trip off %.3g); %s"), Tn.Rot.Pitch, Tn.Rot.Yaw, Tn.Rot.Roll, TnTrip, *Got(Tn)));
		// a general rotation on a bridge at 37 deg: the rows stay a right-handed orthonormal triple and the rotator rebuilds them (the mirror is applied twice, never once)
		HtsBridgeAssembler::FInstance Any;
		Any.Piece = TEXT("SM_HTS_Br_PipeBarrel_D1p2_L2p5"); Any.RotDeg = FVector3d(10.0, -5.0, 30.0); Any.Loc = FVector3d(3.0, 1.5, -0.7); Any.Scale = FVector3d(1.0, 2.5, 0.9);
		const Bg::FGameInstance Ga = Bg::ToGame(Any, Og, FVector2d(FMath::Cos(FMath::DegreesToRadians(37.0)), FMath::Sin(FMath::DegreesToRadians(37.0))), Fp);
		const double Hand = FVector3d::DotProduct(FVector3d::CrossProduct(Ga.Rows[0], Ga.Rows[1]), Ga.Rows[2]);
		const double GaTrip = TripDev(Ga), GaUnit = FMath::Abs(Ga.Rows[0].Size() - 1.0), GaOrtho = FMath::Abs(FVector3d::DotProduct(Ga.Rows[0], Ga.Rows[2]));
		C.Check(FMath::Abs(Hand - 1.0) < 1e-9 && GaUnit < 1e-9 && GaOrtho < 1e-9 && GaTrip < TripTol && (Ga.Scale - Any.Scale).GetAbsMax() < 1e-12,
			FString::Printf(TEXT("K36 a general rotation on a 37 deg bridge: right-handed unit rows (x cross y . z = %.9f, |x| - 1 = %.3g, x . z = %.3g), rebuilt by the rotator (off %.3g), the scale untouched; %s"), Hand, GaUnit, GaOrtho, GaTrip, *Got(Ga)));
		C.Check(FMath::Abs(Ga.LocCm.X - (Og.X + Any.Loc.X * FMath::Cos(FMath::DegreesToRadians(37.0)) - Any.Loc.Y * FMath::Sin(FMath::DegreesToRadians(37.0)) - Fp.OffX) * 100.0) < 1e-6 && FMath::Abs(Ga.LocCm.Z - (Og.Z + Any.Loc.Z) * 100.0) < 1e-6,
			TEXT("K36 the location: origin + X_axis x + Y_axis y, z added, then the frame and cm"));
		// a zero direction falls back to east, no NaN
		const Bg::FGameInstance Gz = Bg::ToGame(Any, Og, FVector2d(0.0, 0.0), Fp);
		C.Check(!Gz.LocCm.ContainsNaN() && !Gz.Rot.ContainsNaN() && FMath::Abs(Gz.Rot.Yaw - Bg::ToGame(Any, Og, FVector2d(1.0, 0.0), Fp).Rot.Yaw) < 1e-9, TEXT("K36 break: a zero deck direction is taken as east, nothing NaN"));
	}

	// ---- K36 the two files, read back with the engine's reader
	{
		const FString Bf = Dir / TEXT("bridges.json"), If = Dir / TEXT("bridge_instances.json");
		FString Se;
		C.Check(Bg::SaveBridgesJson(G, Bf, Se), FString::Printf(TEXT("K36 bridges.json written (%s)"), *Se));
		C.Check(Bg::SaveInstancesJson(G, F, If, Se), FString::Printf(TEXT("K36 bridge_instances.json written (%s)"), *Se));
		FString Bt;
		FFileHelper::LoadFileToString(Bt, *Bf);
		TSharedPtr<FJsonObject> Bj;
		const bool bBp = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Bt), Bj) && Bj.IsValid();
		C.Check(bBp && Bj->GetStringField(TEXT("schema")) == TEXT("hts_bridges/1") && Bj->GetArrayField(TEXT("bridges")).Num() == 7 && Bj->GetObjectField(TEXT("counts"))->GetIntegerField(TEXT("built")) == 5 && Bj->GetObjectField(TEXT("design_values"))->HasField(TEXT("river_depth_m")),
			TEXT("K36 bridges.json parses: schema, 7 records, the counts, the design values"));
		if (bBp)
		{
			auto Entry = [&](double WayId) -> TSharedPtr<FJsonObject> { for (const TSharedPtr<FJsonValue>& V : Bj->GetArrayField(TEXT("bridges"))) { const TSharedPtr<FJsonObject> Ob = V->AsObject(); if (Ob.IsValid() && Ob->GetNumberField(TEXT("way")) == WayId) return Ob; } return nullptr; };
			const TSharedPtr<FJsonObject> Ja = Entry(101.0), Jc = Entry(103.0), Je = Entry(105.0), Jg = Entry(357309432.0);
			C.Check(Ja.IsValid() && Jc.IsValid() && Je.IsValid() && Jg.IsValid(), TEXT("K36 bridges.json: the records are found by way id"));
			if (Ja.IsValid() && Jc.IsValid() && Je.IsValid() && Jg.IsValid())
			{
				const TSharedPtr<FJsonObject>* Pj = nullptr;
				const bool bParams = Ja->TryGetObjectField(TEXT("params"), Pj);
				HtsBridgeParams::FBridgeParams Pp;
				FString Pe;
				const bool bReads = bParams && HtsBridgeParams::Parse(*Pj, Pp, Pe);
				const TArray<FString> PpErrs = bReads ? HtsBridgeParams::Validate(Pp) : TArray<FString>();
				C.Check(bReads && Pp.Type == TEXT("rcc_girder") && Pp.SpansM.Num() == 2 && FMath::IsNearlyEqual(Pp.DeckWidthM, 8.4) && Pp.bHasStart && Pp.bHasBedZ && PpErrs.IsEmpty(),
					FString::Printf(TEXT("K36 bridges.json: the params object reads back through HtsBridgeParams::Parse as a valid hts_bridge/1 set, deck 8.4 m (object %d, parsed %d, type %s, %d spans, deck %.3f, start %d, bed_z %d; parse: %s; validate: %s)"),
						bParams ? 1 : 0, bReads ? 1 : 0, *Pp.Type, Pp.SpansM.Num(), Pp.DeckWidthM, Pp.bHasStart ? 1 : 0, Pp.bHasBedZ ? 1 : 0, *Pe, *FString::Join(PpErrs, TEXT("; "))));
				C.Check(Ja->GetStringField(TEXT("type")) == TEXT("rcc_girder") && !Ja->GetBoolField(TEXT("imagery_check")) && Ja->GetObjectField(TEXT("course"))->GetStringField(TEXT("kind")) == TEXT("river") && Ja->GetIntegerField(TEXT("instances")) == A->Instances.Num() && Ja->GetBoolField(TEXT("built"))
					&& FMath::Abs(Ja->GetNumberField(TEXT("skew_deg")) - A->SkewDeg) < 0.001 && Ja->GetArrayField(TEXT("start")).Num() == 3 && Ja->GetObjectField(TEXT("derived"))->GetIntegerField(TEXT("girders")) == A->Derived.Girders,
					TEXT("K36 bridges.json (a): type, course, counts, skew, start, the derived girder count"));
				C.Check(Jc->GetBoolField(TEXT("imagery_check")) && Jc->HasTypedField<EJson::Null>(TEXT("course")) && Jc->GetStringField(TEXT("type")) == TEXT("box_culvert") && Jc->GetArrayField(TEXT("notes")).Num() > 0, TEXT("K36 bridges.json (c): imagery check, course null, the notes"));
				C.Check(Je->GetArrayField(TEXT("errors")).Num() == 1 && Je->GetIntegerField(TEXT("instances")) == 0 && !Je->GetBoolField(TEXT("built")), TEXT("K36 bridges.json (e): the message, no instances"));
				C.Check(Jg->GetStringField(TEXT("register_file")) == TEXT("kosi_357309432.json") && Jg->GetStringField(TEXT("source")).StartsWith(TEXT("register")), TEXT("K36 bridges.json (g): the register file named"));
			}
		}
		FString It;
		FFileHelper::LoadFileToString(It, *If);
		TSharedPtr<FJsonObject> Ij;
		const bool bIp = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(It), Ij) && Ij.IsValid();
		C.Check(bIp && Ij->GetArrayField(TEXT("bridges")).Num() == 7 && Ij->GetIntegerField(TEXT("count")) == 7 && Ij->GetStringField(TEXT("frame")).Contains(TEXT("rot_rows")), TEXT("K36 bridge_instances.json parses: 7 bridges, the frame text"));
		if (bIp)
		{
			TSharedPtr<FJsonObject> Ja;
			for (const TSharedPtr<FJsonValue>& V : Ij->GetArrayField(TEXT("bridges"))) { const TSharedPtr<FJsonObject> Ob = V->AsObject(); if (Ob.IsValid() && Ob->GetNumberField(TEXT("way")) == 101.0) Ja = Ob; }
			bool bOk = Ja.IsValid() && Ja->GetIntegerField(TEXT("count")) == A->Instances.Num() && Ja->GetArrayField(TEXT("instances")).Num() == A->Instances.Num() && FMath::Abs(Ja->GetNumberField(TEXT("yaw_deg")) - A->YawGameDeg) < 0.001;
			if (bOk && A->Instances.Num())
			{
				const TSharedPtr<FJsonObject> J0 = Ja->GetArrayField(TEXT("instances"))[0]->AsObject();
				const Bg::FGameInstance G0 = Bg::ToGame(A->Instances[0], A->Origin, A->Dir, F);
				const TArray<TSharedPtr<FJsonValue>>& Lc = J0->GetArrayField(TEXT("loc_cm"));
				const TArray<TSharedPtr<FJsonValue>>& Rd3 = J0->GetArrayField(TEXT("rot_deg"));
				const TArray<TSharedPtr<FJsonValue>>& Rows = J0->GetArrayField(TEXT("rot_rows"));
				bOk = J0->GetStringField(TEXT("piece")) == A->Instances[0].Piece && Lc.Num() == 3 && Rd3.Num() == 3 && Rows.Num() == 3 && Rows[0]->AsArray().Num() == 3 && J0->GetArrayField(TEXT("scale")).Num() == 3
					&& FMath::Abs(Lc[0]->AsNumber() - G0.LocCm.X) < 1.0 && FMath::Abs(Lc[1]->AsNumber() - G0.LocCm.Y) < 1.0 && FMath::Abs(Lc[2]->AsNumber() - G0.LocCm.Z) < 1.0
					&& FMath::Abs(Rd3[0]->AsNumber() - G0.Rot.Roll) < 0.001 && FMath::Abs(Rd3[1]->AsNumber() - G0.Rot.Pitch) < 0.001 && FMath::Abs(Rd3[2]->AsNumber() - G0.Rot.Yaw) < 0.001
					&& FMath::Abs(Rows[0]->AsArray()[0]->AsNumber() - G0.Rows[0].X) < 1e-5 && FMath::Abs(Rows[2]->AsArray()[2]->AsNumber() - G0.Rows[2].Z) < 1e-5;
			}
			C.Check(bOk, TEXT("K36 bridge_instances.json (a): the count, the yaw, the first instance's piece, loc_cm within 1 cm, rot_deg [roll, pitch, yaw], 3 x 3 rows, the scale"));
		}
	}

	// ---- K36 break tests on copies of the corridor and the lists
	{
		// a deck wider than the kit takes: (a) at 45 m carriageway -> a 45.9 m deck, above the validator's 40 m: the message, no instances; the others still build
		HtsCorridor::FCorridor Wide = Cor;
		Wide.Roads[Ra].Width.FinalM = 45.0;
		Bg::FResult Gw;
		FString Ew;
		const bool bW = Bg::Build(Wide, &W, Brg, NoCourse, F, Data, Gw, Ew);
		const Bg::FBridgeRecord* Aw = bW ? Rec(Gw, Ra) : nullptr;
		C.Check(bW && Aw && !Aw->bBuilt && Aw->Instances.IsEmpty() && Has(Aw->Errors, TEXT("above 40 m")) && Gw.Built == 4 && Gw.Refused == 3, FString::Printf(TEXT("K36 break: a 45.9 m deck is refused by the validator with its message, the other 4 still build (%s)"), Aw ? *FString::Join(Aw->Errors, TEXT("; ")) : *Ew));
		// a skew past the kit's 45 deg: the river under (a) turned to 80 deg off the square: measured -80, given -45 with a note, still built
		HtsCorridorWater::FResult W2 = W;
		{
			const FVector3d Mid = CrossAt(Ra);
			const FVector2d Cd(FMath::Sin(FMath::DegreesToRadians(80.0)), FMath::Cos(FMath::DegreesToRadians(80.0)));
			W2.Rivers[0].Pts = { FVector3d(Mid.X - Cd.X * 60.0, Mid.Y - Cd.Y * 60.0, 997.0), FVector3d(Mid.X + Cd.X * 60.0, Mid.Y + Cd.Y * 60.0, 997.0) };
		}
		TArray<HtsCorridorWater::FCrossing> Cul2, Brg2;
		TArray<int32> None2;
		HtsCorridorWater::Crossings(W2, Cor, Cul2, Brg2, None2);
		Bg::FResult Gs;
		FString Es;
		const bool bS = Bg::Build(Cor, &W2, Brg2, None2, F, Data, Gs, Es);
		const Bg::FBridgeRecord* As = bS ? Rec(Gs, Ra) : nullptr;
		C.Check(bS && As && FMath::Abs(As->SkewMeasuredDeg + 80.0) < 0.5 && FMath::Abs(As->SkewDeg + 45.0) < 1e-9 && Has(As->Notes, TEXT("clamped")) && As->bBuilt && Has(As->Warnings, TEXT("skew")),
			FString::Printf(TEXT("K36 break: a course 80 deg off the square: measured -80, the kit gets -45 with a note, Derive warns (IRC:5 cl.105.3.3), built (%.1f / %.1f)"), As ? As->SkewMeasuredDeg : 0.0, As ? As->SkewDeg : 0.0));
		// a missing data directory: the registered bridge gets a note and the table (still built), the others as before
		Bg::FResult Gm;
		FString Em;
		const bool bM = Bg::Build(Cor, &W, Brg, NoCourse, F, Dir / TEXT("no_such_data"), Gm, Em);
		const Bg::FBridgeRecord* Gmg = bM ? Rec(Gm, Rg) : nullptr;
		const Bg::FBridgeRecord* Gma = bM ? Rec(Gm, Ra) : nullptr;
		C.Check(bM && Gmg && Gmg->RegisterFile.IsEmpty() && Has(Gmg->Notes, TEXT("register file")) && Gmg->Type == TEXT("rcc_girder") && Gmg->Params.SpansM.Num() == 2 && Gmg->bBuilt && Gmg->Source.StartsWith(TEXT("table")) && Gm.Registered == 0,
			FString::Printf(TEXT("K36 break: no data directory: the Kosi way gets a note and the table (2 x 19.6 m girders), still built (%s)"), Gmg ? *FString::Join(Gmg->Notes, TEXT(" | ")) : *Em));
		C.Check(bM && Gma && Gma->Instances.Num() == A->Instances.Num() && Gm.Built == G.Built && Gm.Refused == G.Refused, TEXT("K36 break: ... and the other bridges build as before"));
		// no water result: the crossings still count, the course's kind unknown (a stream's depth, skew 0), a note
		Bg::FResult Gn;
		FString En;
		const bool bN = Bg::Build(Cor, nullptr, Brg, NoCourse, F, Data, Gn, En);
		const Bg::FBridgeRecord* An = bN ? Rec(Gn, Ra) : nullptr;
		C.Check(bN && Gn.WithCourse == 5 && An && An->CourseKind.IsEmpty() && FMath::Abs(An->SkewDeg) < 1e-9 && Has(An->Notes, TEXT("no water result")) && FMath::Abs(An->Params.DeckTopAboveBedM - (1000.0 - (997.0 - Bg::StreamDepthM))) < 1e-6 && An->bBuilt,
			TEXT("K36 no water result: the crossings count, the kind unknown -> the stream depth, skew 0, a note, built"));
		// crossings of another corridor
		TArray<HtsCorridorWater::FCrossing> Bad = Brg;
		Bad[0].Road = 99;
		C.Check(!Bg::Build(Cor, &W, Bad, NoCourse, F, Data, Gn, En) && En.Contains(TEXT("road 99")), FString::Printf(TEXT("K36 break: a crossing naming a road that is not there is refused with the reason (%s)"), *En));
		Bad = Brg;
		Bad[0].Course = 77;
		C.Check(!Bg::Build(Cor, &W, Bad, NoCourse, F, Data, Gn, En) && En.Contains(TEXT("course 77")), TEXT("K36 break: a crossing naming a course that is not there is refused"));
		// a bridge road without a source record (way 0) and one with a NaN height, added by hand
		HtsCorridor::FCorridor Hand = Cor;
		{
			HtsCorridor::FRoad& Hr = Hand.Roads.AddDefaulted_GetRef();
			Hr.bBridge = true; Hr.Highway = TEXT("tertiary"); Hr.Width.FinalM = 4.0;
			Hr.Centre = { FVector3d(5000.0, 5000.0, 1000.0), FVector3d(5012.0, 5000.0, 1000.0) };
			HtsCorridor::FRoad& Hn = Hand.Roads.AddDefaulted_GetRef();
			Hn.bBridge = true; Hn.Highway = TEXT("tertiary"); Hn.Width.FinalM = 4.0;
			Hn.Centre = { FVector3d(6000.0, 5000.0, 1000.0), FVector3d(6012.0, 5000.0, NAN) };
		}
		Bg::FResult Gh;
		FString Eh;
		const bool bH = Bg::Build(Hand, &W, Brg, NoCourse, F, Data, Gh, Eh);
		const Bg::FBridgeRecord* H0 = bH ? Rec(Gh, Hand.Roads.Num() - 2) : nullptr;
		const Bg::FBridgeRecord* H1 = bH ? Rec(Gh, Hand.Roads.Num() - 1) : nullptr;
		C.Check(bH && Gh.Bridges.Num() == 9 && H0 && H0->Way == 0 && H0->Type == TEXT("rcc_girder") && H0->bImageryCheck && H0->bBuilt && H0->Params.Id == TEXT("osm_0") && H0->Params.SourceTags.Num() == 0,
			TEXT("K36 a bridge road without a source record: way 0, the table, built (no tags, no name)"));
		C.Check(bH && H1 && Has(H1->Errors, TEXT("NaN")) && H1->Instances.IsEmpty() && !H1->bBuilt, TEXT("K36 break: a NaN in a deck end: the message, nothing placed"));
		// an empty corridor
		HtsCorridor::FCorridor Empty;
		Bg::FResult G0;
		FString E0;
		C.Check(Bg::Build(Empty, nullptr, TArray<HtsCorridorWater::FCrossing>(), TArray<int32>(), F, Data, G0, E0) && G0.Bridges.Num() == 0 && G0.Instances == 0 && Bg::SaveBridgesJson(G0, Dir / TEXT("empty.json"), E0) && Bg::SaveInstancesJson(G0, F, Dir / TEXT("empty_instances.json"), E0),
			TEXT("K36 break: an empty corridor gives no records and two empty files, no failure"));
		C.Check(!Bg::SaveBridgesJson(G, Dir / TEXT("dem") / TEXT("N29E079.hgt.gz") / TEXT("x.json"), E0) && E0.Contains(TEXT("cannot write")), TEXT("K36 break: a file that cannot be written is refused by name"));
	}
}
