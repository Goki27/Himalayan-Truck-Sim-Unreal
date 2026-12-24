// The corridor level's plan (HtsCorridorLevel.h): included by HtsCorridorSelfTest.cpp inside namespace HtsCorridorTests. The engine half (new map, landscape, save) is checked by the
// command itself on every run (read-back of the heights after the save) and by the runs in Docs/ROAD_SOURCE_FORENSICS.md.

namespace
{
	/** A 255 x 255 terrain on disk (one 254-quad component + 1): a ramp rising 1 step per column, the JSON as SaveTerrain writes it. */
	bool LevWriteTerrain(const FString& Dir, int32 Verts, int32 R16Bytes, const FString& JsonBody, FString& OutJson)
	{
		TArray<uint8> B; B.SetNumZeroed(R16Bytes);
		for (int32 i = 0; i + 1 < R16Bytes; i += 2) { const int32 Col = (i / 2) % FMath::Max(Verts, 1); const uint16 V = uint16(32768 + Col); B[i] = uint8(V & 0xff); B[i + 1] = uint8(V >> 8); }
		OutJson = Dir / TEXT("lev_terrain.json");
		return FFileHelper::SaveArrayToFile(B, *(Dir / TEXT("lev_terrain.r16"))) && FFileHelper::SaveStringToFile(JsonBody, *OutJson);
	}

	FString LevJson(int32 Verts, const TCHAR* Quad = TEXT("4.0"), const TCHAR* ZScale = TEXT("280.0"), const TCHAR* Start = TEXT(",\"start\":{\"x\":10.0,\"y\":-20.0,\"z\":1490.0,\"dx\":0.0,\"dy\":-1.0}"))
	{
		return FString::Printf(TEXT("{\"name\":\"lev\",\"verts\":%d,\"quad_m\":%s,\"x0_m\":-508.0,\"y0_m\":508.0,\"actor_z_m\":1500.0,\"z_scale\":%s%s}"), Verts, Quad, ZScale, Start);
	}
}

void CorridorLevel(FChecks& C, const FString& Work)
{
	using namespace HtsCorridorLevel;
	const FString Map = FString(MapFolder) + TEXT("AlmoraRanikhet");
	FString Err, J;

	// L1 map path: only a new map in the corridor folder, never Kumaon or anything outside
	C.Check(CheckMapPath(Map, Err), FString::Printf(TEXT("L1 %s is accepted (%s)"), *Map, *Err));
	C.Check(!CheckMapPath(TEXT("/Game/HimalayanTruckSim/Maps/Kumaon"), Err), TEXT("L1 the Kumaon map is refused"));
	C.Check(!CheckMapPath(TEXT("/Game/HimalayanTruckSim/Maps/Corridor_X"), Err), TEXT("L1 a map beside the corridor folder is refused"));
	C.Check(!CheckMapPath(FString(MapFolder), Err), TEXT("L1 an empty map name is refused"));
	C.Check(!CheckMapPath(FString(MapFolder) + TEXT("../Kumaon"), Err), TEXT("L1 a path that climbs out of the folder is refused"));
	C.Check(!CheckMapPath(FString(MapFolder) + TEXT("a/b"), Err), TEXT("L1 a sub folder is refused (one flat folder)"));
	C.Check(!CheckMapPath(FString(MapFolder) + TEXT("Almora Ranikhet"), Err), TEXT("L1 a name with a space is refused"));
	C.Check(CheckMapPath(TEXT("/game/himalayantrucksim/maps/corridor/X"), Err), TEXT("L1 package paths are case-insensitive in Unreal: lower case is the same folder"));

	// L2 axes: grid x east, y north (metres) -> Unreal +X east, +Y south (cm); yaw from +X toward +Y
	C.Check(GridToWorldCm(10.0, 20.0, 30.0).Equals(FVector(1000.0, -2000.0, 3000.0), 1e-9), TEXT("L2 grid (10 E, 20 N, 30 up) m = Unreal (1000, -2000, 3000) cm: north is -Y"));
	C.Near(GridYawDeg(1.0, 0.0), 0.0, 1e-9, TEXT("L2 heading east = yaw 0"));
	C.Near(GridYawDeg(0.0, -1.0), 90.0, 1e-9, TEXT("L2 heading south = yaw 90"));
	C.Near(GridYawDeg(0.0, 1.0), -90.0, 1e-9, TEXT("L2 heading north = yaw -90"));
	C.Near(FMath::Abs(GridYawDeg(-1.0, 0.0)), 180.0, 1e-9, TEXT("L2 heading west = yaw 180"));

	// L3 a good plan: the landscape transform puts every vertex where the grid says, at 1:1
	FPlan P;
	const bool bOk = LevWriteTerrain(Work, 255, 255 * 255 * 2, LevJson(255), J) && ReadPlan(J, Map, P, Err);
	C.Check(bOk, FString::Printf(TEXT("L3 a 255-vertex terrain is read (%s)"), *Err));
	if (bOk)
	{
		C.Check(P.Verts == 255 && P.Map == Map && P.R16.EndsWith(TEXT("lev_terrain.r16")), TEXT("L3 size, map, and the .r16 beside the JSON"));
		C.Check(P.CornerCm().Equals(FVector(-50800.0, -50800.0, 150000.0), 1e-6), TEXT("L3 corner = the north-west vertex: (x0, -y0, actor z) in cm"));
		C.Check(P.ScaleCm().Equals(FVector(400.0, 400.0, 280.0), 1e-9), TEXT("L3 scale = quad m x 100 horizontally, z_scale vertically (no game factor)"));
		double Worst = 0.0;
		const int32 Cs[] = { 0, 7, 254 };
		for (int32 Col : Cs) for (int32 Row : Cs)
		{
			const uint16 V = uint16(32768 + 100 * Row - Col);
			const double HeightM = P.ActorZM + (double(V) - 32768.0) * P.ZScale / 12800.0;          // FTerrain::HeightM
			const FVector Want = GridToWorldCm(P.X0 + Col * P.QuadM, P.Y0 - Row * P.QuadM, HeightM);
			Worst = FMath::Max(Worst, (VertexWorldCm(P, Col, Row, V) - Want).Size());
		}
		C.Check(Worst < 1e-6, FString::Printf(TEXT("L3 landscape vertex (col, row, value) = the grid point at the DEM height (worst %.3g cm)"), Worst));
		C.Check(P.bStart, TEXT("L3 the route start is read"));

		// L4 player start: on the road, never inside the terrain (the processed road may lie below the DEM)
		TArray<uint16> H; H.Init(32768, 255 * 255);                       // terrain 1500 m everywhere
		FPlan Low = P; Low.StartGrid.Z = 1490.0;
		FPlan High = P; High.StartGrid.Z = 1510.0;
		C.Near(StartWorldCm(Low, H).Z, (1500.0 + 2.0) * 100.0, 1e-6, TEXT("L4 a road 10 m under the terrain: start 2 m above the terrain"));
		C.Near(StartWorldCm(High, H).Z, (1510.0 + 2.0) * 100.0, 1e-6, TEXT("L4 a road on a bridge 10 m above: start 2 m above the road"));
		C.Check(FMath::IsNearlyEqual(StartWorldCm(P, H).X, 1000.0) && FMath::IsNearlyEqual(StartWorldCm(P, H).Y, 2000.0), TEXT("L4 start (10 E, -20 N) m = Unreal (1000, 2000) cm"));
		C.Near(P.StartYawDeg, 90.0, 1e-9, TEXT("L4 the start faces along the route (south here)"));
		FPlan Out = P; Out.StartGrid.X = 1.0e6;
		C.Near(StartWorldCm(Out, H).Z, (1500.0 + 2.0) * 100.0, 1e-6, TEXT("L4 a start outside the square reads the nearest edge (no read out of bounds)"));
	}

	// L5 break: everything wrong in the input is refused BEFORE a map is made
	FPlan X;
	C.Check(!ReadPlan(Work / TEXT("no_such.json"), Map, X, Err), TEXT("L5 a missing JSON is refused"));
	C.Check(LevWriteTerrain(Work, 257, 257 * 257 * 2, LevJson(257), J) && !ReadPlan(J, Map, X, Err) && Err.Contains(TEXT("254")), TEXT("L5 257 vertices (not 254 k + 1) is refused with the reason"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2 - 2, LevJson(255), J) && !ReadPlan(J, Map, X, Err) && Err.Contains(TEXT("bytes")), TEXT("L5 a short .r16 is refused"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2, LevJson(255, TEXT("0.0")), J) && !ReadPlan(J, Map, X, Err), TEXT("L5 quad 0 is refused"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2, LevJson(255, TEXT("4.0"), TEXT("-1.0")), J) && !ReadPlan(J, Map, X, Err), TEXT("L5 a negative z scale is refused"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2, LevJson(255, TEXT("\"4\"")), J) && !ReadPlan(J, Map, X, Err), TEXT("L5 a quad given as text is refused"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2, TEXT("{\"verts\":255,"), J) && !ReadPlan(J, Map, X, Err), TEXT("L5 broken JSON is refused"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2, LevJson(255, TEXT("4.0"), TEXT("280.0"), TEXT("")), J) && ReadPlan(J, Map, X, Err) && !X.bStart, TEXT("L5 no start in the JSON: the plan is read, no player start"));
	C.Check(LevWriteTerrain(Work, 255, 255 * 255 * 2, LevJson(255), J) && !ReadPlan(J, TEXT("/Game/HimalayanTruckSim/Maps/Kumaon"), X, Err), TEXT("L5 the plan refuses the Kumaon map"));
	IFileManager::Get().Delete(*(Work / TEXT("lev_terrain.r16")));
	C.Check(!ReadPlan(J, Map, X, Err), TEXT("L5 a missing .r16 is refused"));

	// L7 the corridor's landscape material instance: 1:1 values, each with its source or labelled a design value (producer order 30 Oct)
	{
		using namespace HtsCorridorMaterial;
		C.Near(SlopeOf(0.0), 0.0, 1e-12, TEXT("L7 steep(0 deg) = 1 - cos 0 = 0"));
		C.Near(SlopeOf(35.0), 1.0 - FMath::Cos(FMath::DegreesToRadians(35.0)), 1e-12, TEXT("L7 steep(35 deg) = 1 - cos 35 (the material's 1 - normal.z)"));
		TMap<FString, double> V; bool bSourced = true;
		for (const FParam& Pm : Params()) { V.Add(Pm.Name, Pm.Value); bSourced &= FMath::IsFinite(Pm.Value) && FString(Pm.Source).Len() > 10; }
		C.Check(bSourced && V.Num() >= 12, TEXT("L7 every value finite and with its source or the words 'design value'"));
		C.Check(V.FindRef(TEXT("VerticalScale")) == 1.0, TEXT("L7 altitude = world z at 1:1 (the Kumaon default 10 made the corridor 7,800-21,900 m: snow everywhere)"));
		C.Check(FMath::IsNearlyEqual(V.FindRef(TEXT("RockSlopeStart")), SlopeOf(35.0)) && V.FindRef(TEXT("RockSlopeFull")) > V.FindRef(TEXT("RockSlopeStart")), TEXT("L7 rock from 35 deg (soil-mantled threshold), rising to full"));
		C.Check(V.FindRef(TEXT("FieldSlopeStart")) < V.FindRef(TEXT("FieldSlopeFull")) && V.FindRef(TEXT("FieldSlopeFull")) < V.FindRef(TEXT("RockSlopeStart")) && FMath::IsNearlyEqual(V.FindRef(TEXT("FieldSlopeStart")), SlopeOf(15.0)), TEXT("L7 fields from 15 deg out, gone before rock starts"));
		C.Check(V.FindRef(TEXT("ForestFloorAmount")) > 0.5 && V.FindRef(TEXT("ForestStartAltM")) > 9000.0 && V.FindRef(TEXT("RockUnderForest")) > 0.5 && V.FindRef(TEXT("CanopyNearM")) < V.FindRef(TEXT("CanopyFarM")) && V.FindRef(TEXT("CanopyFarM")) < 5000.0 && V.FindRef(TEXT("BuiltUpBare")) == 0.0 && V.FindRef(TEXT("VergeBareM")) >= 1.85 + 0.5 && V.FindRef(TEXT("VergeGrassM")) > V.FindRef(TEXT("VergeBareM")) && V.FindRef(TEXT("VergeGrassM")) <= 4.0, TEXT("L7 the forest comes from the tree-cover layer (no altitude belt); no Kumaon data on the corridor: built-up off; the verge rule ON: bare to VergeBareM (the widest formation band 1.85 m plus a texel margin), full grass by 4 m (R8; grass grew through the road while it was off, 30 Oct)"));
		C.Check(V.Contains(TEXT("Season")) && V.FindRef(TEXT("Season")) == 2.0, TEXT("L7 the season parameter exists and reads post-monsoon (2) for the default date 14 October (G6, head 31 Oct: the parameter first, the switch after)"));
		C.Check(V.FindRef(TEXT("FieldAltStartM")) < V.FindRef(TEXT("FieldAltFullM")) && V.FindRef(TEXT("FieldAltFullM")) < 776.0, TEXT("L7 no procedural field patches: gone below the corridor's lowest ground (776 m), no farmland data (the Voronoi patches read as camo next to real photos, 30 Oct)"));
		C.Check(FMath::IsNearlyEqual(V.FindRef(TEXT("MacroTileM")), 900.0 * FHtsGeoRef().HScale) && FMath::IsNearlyEqual(V.FindRef(TEXT("Macro2TileM")), 140.0 * FHtsGeoRef().HScale) && !V.Contains(TEXT("GrassTileM")),
			TEXT("L7 the land-cover variation at real size: the parent's macro tiles (900 / 140 Kumaon game m) x 19 at 1:1 (the camo next to real photos, 30 Oct); surface texture tiles stay"));
		bool bFieldSizes = true;
		for (const TPair<const TCHAR*, double>& F : { TPair<const TCHAR*, double>(TEXT("FieldPatchM"), 150.0), TPair<const TCHAR*, double>(TEXT("FieldColorM"), 60.0), TPair<const TCHAR*, double>(TEXT("FieldWarpM"), 230.0), TPair<const TCHAR*, double>(TEXT("FieldWarpAmountM"), 160.0) })
			bFieldSizes &= FMath::IsNearlyEqual(V.FindRef(F.Key), F.Value * FHtsGeoRef().HScale);
		C.Check(bFieldSizes, TEXT("L7 the field patch sizes (Kumaon game m) x 19 too, ready for a farmland layer (head 30 Oct: every 1:19 size in one pass)"));
		C.Check(V.FindRef(TEXT("SnowLineAltM")) > 2191.0, TEXT("L7 no snow below the corridor's highest ground (2,191 m)"));
		// L7b ground shine (7 Dec 2026): sun glancing off distant hills washed the olive ground to cream (A/B in game with ShowFlag.Specular 0)
		{
			const FName CapName(TEXT("GroundSpecularMax"));
			C.Check(V.Contains(TEXT("GroundSpecularMax")) && V.FindRef(TEXT("GroundSpecularMax")) > 0.0 && V.FindRef(TEXT("GroundSpecularMax")) < 0.5, TEXT("L7b the corridor caps the ground's specular below the engine's 0.5"));
			UMaterial* Tm = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
			UMaterialExpressionConstant* Src = NewObject<UMaterialExpressionConstant>(Tm);
			Src->R = 0.5f;
			Tm->GetExpressionCollection().AddExpression(Src);
			Tm->GetExpressionInputForProperty(MP_Specular)->Connect(0, Src);
			bool bAdded = false; FString Me;
			const bool bOk1 = CapGroundSpecular(Tm, bAdded, Me);
			const UMaterialExpressionMin* Mn = Cast<UMaterialExpressionMin>(Tm->GetExpressionInputForProperty(MP_Specular)->Expression);
			const UMaterialExpressionScalarParameter* Cp = Mn ? Cast<UMaterialExpressionScalarParameter>(Mn->B.Expression) : nullptr;
			C.Check(bOk1 && bAdded && Mn && Mn->A.Expression == Src && Cp && Cp->ParameterName == CapName && Cp->DefaultValue >= 0.5f, FString::Printf(TEXT("L7b the pin reads min(its old source, the parameter), default uncapped (%s)"), *Me));
			const int32 Count = Tm->GetExpressions().Num();
			C.Check(CapGroundSpecular(Tm, bAdded, Me) && !bAdded && Tm->GetExpressions().Num() == Count, TEXT("L7b twice is once"));
			UMaterial* Te = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
			const bool bOk3 = CapGroundSpecular(Te, bAdded, Me);
			const UMaterialExpressionMin* Me3 = Cast<UMaterialExpressionMin>(Te->GetExpressionInputForProperty(MP_Specular)->Expression);
			C.Check(bOk3 && Me3 && !Me3->A.Expression && Me3->ConstA == 0.5f, TEXT("L7b an empty pin keeps the engine's 0.5 under the cap"));
			C.Check(!CapGroundSpecular(nullptr, bAdded, Me) && !bAdded, TEXT("L7b no material is refused"));
		}
		C.Check(FString(InstancePath).StartsWith(TEXT("/Game/HimalayanTruckSim/Materials/Landscape/")) && FString(InstancePath) != FString(ParentPath), TEXT("L7 the corridor instance sits beside the Kumaon one, never replaces the parent"));
	}

	// L6 the roads of the level: their own asset folder, the frame of the plan, a cells folder that belongs to this plan only
	C.Check(RoadAssetFolder(Map) == TEXT("/Game/HimalayanTruckSim/Roads/Corridor/AlmoraRanikhet"), TEXT("L6 road meshes in /Game/HimalayanTruckSim/Roads/Corridor/<map name> (never Kumaon's Roads/Cells)"));
	if (bOk)
	{
		HtsCorridor::FTerrain T; T.Verts = P.Verts; T.QuadM = P.QuadM; T.X0 = P.X0; T.Y0 = P.Y0; T.ActorZM = P.ActorZM; T.ZScale = P.ZScale;
		const HtsCorridorRoads::FFrame Want = HtsCorridorRoads::MakeFrame(T), Got = FrameOf(P);
		C.Check(Got.OffX == Want.OffX && Got.OffY == Want.OffY && Got.Geo.LandscapeVerts == Want.Geo.LandscapeVerts && Got.Geo.LandscapeQuadM == Want.Geo.LandscapeQuadM && Got.Geo.LandscapeActorZM == Want.Geo.LandscapeActorZM && Got.Geo.LandscapeZScale == Want.Geo.LandscapeZScale,
			TEXT("L6 the level's frame = the frame CorridorBuild meshed in"));
		const FString Rd = Work / TEXT("lev_roads");
		IFileManager::Get().DeleteDirectory(*Rd, false, true);
		FHtsMeshCells Cells(Got.Geo);
		FHtsMeshBatch Bt; Bt.P = { FVector3d(0, 0, 1500), FVector3d(4, 0, 1500), FVector3d(0, 4, 1500) }; Bt.N.Init(FVector3f(0, 0, 1), 3); Bt.UV.Init(FVector2f(0, 0), 3); Bt.C.Init(FColor::White, 3); Bt.Tris = { FIntVector(0, 1, 2) };
		Cells.Add(Cells.KeyOf(0, 0), Bt, HtsSlots::ODR);
		FString E;
		const bool bW = Cells.WriteHrc(Rd, E);
		auto Report = [&](double Ox, double Oy) { FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"offset_m\":[%.3f,%.3f]}"), Ox, Oy), *(Rd / TEXT("report.json"))); };
		TUniquePtr<FHtsMeshCells> Back;
		Report(Got.OffX, Got.OffY);
		C.Check(bW && ReadRoads(P, Rd, Back, E) && Back.IsValid() && Back->TriangleCount() == 1, FString::Printf(TEXT("L6 a cells folder of this plan is read (%s)"), *E));
		Report(Got.OffX + 4.0, Got.OffY);
		C.Check(!ReadRoads(P, Rd, Back, E) && E.Contains(TEXT("offset")), TEXT("L6 cells meshed for another square (offset 4 m off) are refused"));
		// L13 changed cells into a built map: only over meshes the map has (a new cell has no actor there), nothing written otherwise. NEVER with P itself: its map is the real one, and this test runs in the
		// real project: a pass would put one triangle over a real road cell
		{
			FPlan None = P; None.Map = FString(MapFolder) + TEXT("ZzNoSuchMap_L13");
			const FString Folder = RoadAssetFolder(None.Map), Disk = FPackageName::LongPackageNameToFilename(Folder);
			const bool bFree = !IFileManager::Get().DirectoryExists(*Disk);
			C.Check(bFree && Folder != RoadAssetFolder(Map), TEXT("L13 the test's map does not exist"));
			FString Rep;
			Report(Got.OffX, Got.OffY);
			C.Check(bFree && !UpdateRoads(None, Rd, Rep, E) && E.Contains(TEXT("SM_RoadCell_")), FString::Printf(TEXT("L13 a changed cell the map does not have is refused by name (%s)"), *E));
			C.Check(!IFileManager::Get().DirectoryExists(*Disk), TEXT("L13 a refused update writes nothing"));
			Report(Got.OffX + 4.0, Got.OffY);
			C.Check(bFree && !UpdateRoads(None, Rd, Rep, E) && E.Contains(TEXT("offset")), TEXT("L13 changed cells of another square are refused"));
		}
		IFileManager::Get().Delete(*(Rd / TEXT("report.json")));
		C.Check(!ReadRoads(P, Rd, Back, E), TEXT("L6 cells without their report (no frame) are refused"));
		C.Check(!ReadRoads(P, Work / TEXT("no_such_roads"), Back, E), TEXT("L6 a missing roads folder is refused"));
	}

	// L8 the collision check's verdict per trace (I2b, 31 Oct): a hit on a road mesh is the road (its height goes to worst_cm); something else at the road's own height within the mesh
	// tolerance is a tie (look13: one of 12,074 traces hit the landscape at z = the sample z, a bilinear cell meeting the road's plane); beyond it the landscape pokes through, or the road
	// collision has a hole: other, the failure
	{
		using HtsCorridorLevel::TraceVerdict; using HtsCorridorLevel::ETraceVerdict;
		C.Check(TraceVerdict(true, 151127.0, 151127.0, 2.0) == ETraceVerdict::Road && TraceVerdict(true, 151130.5, 151127.0, 2.0) == ETraceVerdict::Road, TEXT("L8 a road mesh hit is the road whatever its height"));
		C.Check(TraceVerdict(false, 151127.0, 151127.0, 2.0) == ETraceVerdict::Tie && TraceVerdict(false, 151128.9, 151127.0, 2.0) == ETraceVerdict::Tie && TraceVerdict(false, 151125.1, 151127.0, 2.0) == ETraceVerdict::Tie, TEXT("L8 another actor within 2 cm of the road surface is a tie"));
		C.Check(TraceVerdict(false, 151129.5, 151127.0, 2.0) == ETraceVerdict::Other && TraceVerdict(false, 151124.0, 151127.0, 2.0) == ETraceVerdict::Other, TEXT("L8 another actor more than 2 cm above (poking through) or below (a hole in the road collision) is other"));
	}
	// L9 -Paths=a,b: FParse::Value stops at the comma unless told not to (the Kumaon count of 31 Oct 04:29 read only the first path)
	{
		FString One, All;
		FParse::Value(TEXT("-Task=MeshBounds -Paths=/Game/a,/Game/b -Repair"), TEXT("Paths="), One);
		FParse::Value(TEXT("-Task=MeshBounds -Paths=/Game/a,/Game/b -Repair"), TEXT("Paths="), All, false);
		C.Check(One == TEXT("/Game/a") && All == TEXT("/Game/a,/Game/b"), FString::Printf(TEXT("L9 FParse::Value reads the whole path list only with bShouldStopOnSeparator false (%s | %s)"), *One, *All));
	}

	// L10 the bridge instances file (R6 step 4, 31 Oct): one transform per kit piece from loc_cm and the exact rows (the local axes in the game frame), rot_deg only without rows, the scale per axis;
	// the bridges' way / type / built / origin / yaw; refusals by name
	{
		const FString BFile = Work / TEXT("bridge_instances.json");
		FFileHelper::SaveStringToFile(TEXT("{\"schema\":\"hts_bridge_instances_game/1\",\"frame\":\"t\",\"count\":2,\"instances\":3,\n\"bridges\":[\n{\"way\":5,\"road\":0,\"type\":\"rcc_slab\",\"built\":true,\"origin_m\":[1.0,2.0,3.0],\"yaw_deg\":90.0,\"count\":2,\"instances\":[\n")
			TEXT("{\"piece\":\"SM_HTS_Br_Bearing\",\"loc_cm\":[100.0,200.0,300.0],\"rot_deg\":[0.0,0.0,90.0],\"rot_rows\":[[0.0,1.0,0.0],[-1.0,0.0,0.0],[0.0,0.0,1.0]],\"scale\":[1.0,1.0,1.0]},\n")
			TEXT("{\"piece\":\"SM_HTS_Br_Girder_D1p6_L2_Old\",\"loc_cm\":[0.0,0.0,-50.0],\"rot_deg\":[0.0,-1.145763,0.0],\"scale\":[2.0,1.0,1.0]}]},\n")
			TEXT("{\"way\":6,\"road\":1,\"type\":\"steel_truss\",\"built\":false,\"origin_m\":[0.0,0.0,0.0],\"yaw_deg\":0.0,\"count\":1,\"instances\":[{\"piece\":\"SM_HTS_Br_Bearing\",\"loc_cm\":[1.0,2.0,3.0],\"rot_deg\":[0.0,0.0,0.0],\"rot_rows\":[[1.0,0.0,0.0],[0.0,1.0,0.0],[0.0,0.0,1.0]],\"scale\":[1.0,1.0,1.0]}]}]}\n"), *BFile);
		TArray<HtsCorridorLevel::FBridgePlacement> Br; FString Be;
		const bool bRead = HtsCorridorLevel::ReadBridgeInstances(BFile, Br, Be);
		const bool bHead = bRead && Br.Num() == 2 && Br[0].Way == 5 && Br[0].Type == TEXT("rcc_slab") && Br[0].bBuilt && Br[0].OriginCm.Equals(FVector(100.0, 200.0, 300.0), 0.01) && FMath::IsNearlyEqual(Br[0].YawDeg, 90.0) && Br[0].Instances.Num() == 2 && !Br[1].bBuilt && Br[1].Instances.Num() == 1;
		C.Check(bHead, FString::Printf(TEXT("L10 two bridges read: way 5 rcc_slab built at (1, 2, 3) m yaw 90 with 2 instances, way 6 not built with 1 (%d bridges, %s)"), Br.Num(), *Be));
		if (bHead)
		{
			const FTransform& X0 = Br[0].Instances[0].Xf; const FTransform& X1 = Br[0].Instances[1].Xf;
			C.Check(Br[0].Instances[0].Piece == TEXT("SM_HTS_Br_Bearing") && X0.GetLocation().Equals(FVector(100.0, 200.0, 300.0), 0.01) && FMath::IsNearlyEqual(FMath::UnwindDegrees(X0.Rotator().Yaw), 90.0, 1e-4) && FMath::IsNearlyZero(X0.Rotator().Pitch, 1e-4) && X0.GetScale3D().Equals(FVector::OneVector, 1e-6),
				FString::Printf(TEXT("L10 the first instance: the rows (0 1 0), (-1 0 0), (0 0 1) give yaw 90 (got %s), location (100, 200, 300) cm"), *X0.Rotator().ToString()));
			C.Check(Br[0].Instances[1].Piece == TEXT("SM_HTS_Br_Girder_D1p6_L2_Old") && FMath::IsNearlyEqual(X1.Rotator().Pitch, -1.145763, 1e-4) && FMath::IsNearlyZero(X1.Rotator().Yaw, 1e-4) && X1.GetScale3D().Equals(FVector(2.0, 1.0, 1.0), 1e-6) && X1.GetLocation().Equals(FVector(0.0, 0.0, -50.0), 0.01),
				FString::Printf(TEXT("L10 the second instance (no rows): rot_deg gives pitch -1.145763 (got %s), scale (2, 1, 1), 50 cm under the origin"), *X1.Rotator().ToString()));
		}
		C.Check(HtsCorridorLevel::BridgePieceAsset(TEXT("SM_HTS_Br_Bearing"), TEXT("/Game/HimalayanTruckSim/Bridges/Kit")) == TEXT("/Game/HimalayanTruckSim/Bridges/Kit/SM_HTS_Br_Bearing.SM_HTS_Br_Bearing"), TEXT("L11 a piece name maps to its kit asset path"));
		TArray<HtsCorridorLevel::FBridgePlacement> Bx; FString Bxe;
		Bx.Add(HtsCorridorLevel::FBridgePlacement());
		C.Check(!HtsCorridorLevel::ReadBridgeInstances(Work / TEXT("no_such_bridges.json"), Bx, Bxe) && Bx.IsEmpty() && Bxe.Contains(TEXT("cannot read")), FString::Printf(TEXT("L10 break: a missing file is refused, the output emptied (%s)"), *Bxe));
		FFileHelper::SaveStringToFile(TEXT("{\"schema\":\"hts_bridges/1\",\"bridges\":[]}"), *(Work / TEXT("bridges_wrong.json")));
		C.Check(!HtsCorridorLevel::ReadBridgeInstances(Work / TEXT("bridges_wrong.json"), Bx, Bxe) && Bxe.Contains(TEXT("hts_bridge_instances_game/1")), FString::Printf(TEXT("L10 break: the records file (another schema) is refused by its schema name (%s)"), *Bxe));
		FFileHelper::SaveStringToFile(TEXT("{\"schema\":\"hts_bridge_instances_game/1\",\"bridges\":[{\"way\":1"), *(Work / TEXT("bridges_cut.json")));
		C.Check(!HtsCorridorLevel::ReadBridgeInstances(Work / TEXT("bridges_cut.json"), Bx, Bxe) && !Bxe.IsEmpty(), FString::Printf(TEXT("L10 break: a truncated file is refused with a reason (%s)"), *Bxe));
	}


	// L12 (head 31 Oct 07:45): the editor compiles static meshes ASYNCHRONOUSLY and UStaticMesh::Build() returns before the render data is final, so a bounds read right after it is a half-built
	// number for the meshes whose compile has not finished (the Kumaon repair of 07:01 read 126 sound furniture cells as extents of 4e15). 48 transient meshes built from mesh descriptions the
	// importer's way, each read through the shared build helper: every read finite, equal to the source extent within 1 cm, and no compile left in flight. NOT seen red: in this commandlet the
	// transient meshes compiled synchronously (the race shows on asset meshes loaded from packages, as the repair's 126 did); the proof of the fix is the final repair's after counts
	{
		int32 Built = 0, Finite = 0, Exact = 0; FString First;
		for (int32 m = 0; m < 48; ++m)
		{
			const int32 N = 40; const double W = 1000.0 + m * 10.0, H = 500.0;
			FMeshDescription MD; FStaticMeshAttributes Attr(MD); Attr.Register();
			TVertexAttributesRef<FVector3f> Pos = Attr.GetVertexPositions();
			TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs(); UVs.SetNumChannels(1);
			TPolygonGroupAttributesRef<FName> Slots = Attr.GetPolygonGroupMaterialSlotNames();
			const FPolygonGroupID G = MD.CreatePolygonGroup(); Slots[G] = FName(TEXT("Mat0"));
			TArray<FVertexInstanceID> VI; VI.Reserve((N + 1) * (N + 1));
			double Zmin = 1e9, Zmax = -1e9;
			for (int32 j = 0; j <= N; ++j) for (int32 i = 0; i <= N; ++i)
			{
				const double Px = W * i / N - W / 2, Py = H * j / N - H / 2, Pz = Px * Py / 2000.0;
				Zmin = FMath::Min(Zmin, Pz); Zmax = FMath::Max(Zmax, Pz);
				const FVertexID V = MD.CreateVertex(); Pos[V] = FVector3f(float(Px), float(Py), float(Pz));
				const FVertexInstanceID I = MD.CreateVertexInstance(V); UVs.Set(I, 0, FVector2f(float(i) / N, float(j) / N)); VI.Add(I);
			}
			for (int32 j = 0; j < N; ++j) for (int32 i = 0; i < N; ++i)
			{
				const int32 Ia = j * (N + 1) + i, Ib = Ia + 1, Ic = Ia + N + 1, Id = Ic + 1;
				MD.CreatePolygon(G, { VI[Ia], VI[Ib], VI[Id] }); MD.CreatePolygon(G, { VI[Ia], VI[Id], VI[Ic] });
			}
			UStaticMesh* SM = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
			SM->SetNumSourceModels(1);
			SM->GetStaticMaterials().Add(FStaticMaterial(nullptr, FName(TEXT("Mat0"))));
			UStaticMesh::FBuildMeshDescriptionsParams Params; Params.bBuildSimpleCollision = false; Params.bFastBuild = true; Params.bAllowCpuAccess = true;
			TArray<const FMeshDescription*> MDs = { &MD };
			if (!SM->BuildFromMeshDescriptions(MDs, Params)) continue;
			++Built;
			FBoxSphereBounds Bb; const bool bFin = HtsBuildStaticMeshNow(SM, Bb) && !SM->IsCompiling();      // the helper leaves no compile in flight
			const FVector Want(W / 2, H / 2, (Zmax - Zmin) / 2);
			if (bFin) ++Finite;
			if (bFin && Bb.BoxExtent.Equals(Want, 1.0)) ++Exact; else if (First.IsEmpty()) First = FString::Printf(TEXT("mesh %d: finite %d, extent %s, wanted %s"), m, bFin ? 1 : 0, *Bb.BoxExtent.ToString(), *Want.ToString());
		}
		C.Check(Built == 48 && Finite == 48 && Exact == 48, FString::Printf(TEXT("L12 48 meshes built from mesh descriptions: every bounds read after the build is finite (%d) and equal to the source extent (%d of %d built) (%s)"), Finite, Exact, Built, *First));
	}

}
