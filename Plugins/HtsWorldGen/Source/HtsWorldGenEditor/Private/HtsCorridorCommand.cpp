#include "HtsCorridor.h"
#include "HtsCorridorTiles.h"
#include "HtsCorridorLevel.h"
#include "HtsCorridorMaterial.h"
#include "HtsCellImport.h"
#include "HtsBridgeGlue.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshAttributes.h"
#include "MeshDescription.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HtsFurniture.h"
#include "HtsCorridorOsm.h"
#include "HtsCorridorRoads.h"
#include "HtsCorridorWater.h"
#include "HtsLevelTools.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "HtsTerrainGen.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	/** -Task=CorridorExtract -Pbf=<a.osm.pbf;b.osm.pbf> -Box=<south,west,north,east> -Out=<snapshot.json> : the OSM source snapshot of a box (every tag, versions, timestamps, tagged nodes). */
	int32 CorridorExtractMain(const FString& Params)
	{
		FString Pbf, Box, Out;
		if (!FParse::Value(*Params, TEXT("Pbf="), Pbf, false) || !FParse::Value(*Params, TEXT("Box="), Box, false) || !FParse::Value(*Params, TEXT("Out="), Out))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorExtract -Pbf=<a;b> -Box=<s,w,n,e> -Out=<file>"));
			return 1;
		}
		TArray<FString> Files, B;
		Pbf.ParseIntoArray(Files, TEXT(";"));
		Box.ParseIntoArray(B, TEXT(","));
		if (B.Num() != 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Box needs 4 numbers")); return 1; }
		const double T0 = FPlatformTime::Seconds();
		FHtsCorridorOsm O; FString Err;
		if (!FHtsCorridorOsm::Extract(Files, FCString::Atod(*B[0]), FCString::Atod(*B[1]), FCString::Atod(*B[2]), FCString::Atod(*B[3]), O, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor extract: %s"), *Err); return 3; }
		if (!O.SaveJson(Out, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Err); return 4; }
		int32 Tagged = 0; for (const FHtsOsmNodeRec& N : O.Nodes) Tagged += N.Tags.Num() > 0;
		for (const FHtsOsmFileMeta& F : O.Files) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor extract: %s %lld bytes, modified %s, replication %s, %s"), *F.Path, F.Size, *F.Modified, F.ReplicationTimestamp ? *FDateTime::FromUnixTimestamp(F.ReplicationTimestamp).ToIso8601() : TEXT("-"), *F.WritingProgram);
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor extract: %d ways, %d nodes (%d tagged), %lld duplicate ways, %lld duplicate nodes, %.1f s -> %s"), O.Ways.Num(), O.Nodes.Num(), Tagged, O.DuplicateWays, O.DuplicateNodes, FPlatformTime::Seconds() - T0, *Out);
		return 0;
	}

	/**
	 * -Task=CorridorBuild -Snapshot=<snapshot.json> -Dem=<folder of N..E...hgt.gz> -Waypoints=<lat,lon;lat,lon;...> -Name=<name> -OutDir=<folder>
	 *   [-Buffer=150] [-Step=5] [-SigmaZ=30] [-PlanTol=6] [-Catalogue=Data/Vehicles/catalogue.json] [-Truck=heavy_tahr] [-TerrainVerts=8129 -TerrainQuad=4 [-Roads]]
	 * Writes corridor.json, corridor.obj, tag_coverage.md, acceptance.md / .json. With -TerrainVerts: terrain.r16 / .json (the level's landscape); with -Roads too:
	 * the road meshes in roads/ (cells + report.json), terrain.r16 carved to them and the DEM-only square as terrain_dem.r16 / .json. Exit 0 when every acceptance test passes, 5 when one fails.
	 */
	int32 CorridorBuildMain(const FString& Params)
	{
		FString Snap, Dem, Wp, Name, OutDir, Cat, TruckId = TEXT("heavy_tahr");
		if (!FParse::Value(*Params, TEXT("Snapshot="), Snap) || !FParse::Value(*Params, TEXT("Dem="), Dem) || !FParse::Value(*Params, TEXT("Waypoints="), Wp, false) || !FParse::Value(*Params, TEXT("OutDir="), OutDir) || !FParse::Value(*Params, TEXT("Catalogue="), Cat))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorBuild -Snapshot= -Dem= -Waypoints=lat,lon;lat,lon -OutDir= -Catalogue= [-Name=] [-Truck=] [-Buffer=] [-Step=] [-SigmaZ=] [-PlanTol=] [-SquareM= [-SquareMargin=]] [-TerrainVerts= -TerrainQuad= [-Roads [-NoWater]]]"));
			return 1;
		}
		FParse::Value(*Params, TEXT("Name="), Name);
		FParse::Value(*Params, TEXT("Truck="), TruckId);
		HtsCorridor::FSpec Spec;
		Spec.Name = Name;
		FParse::Value(*Params, TEXT("Buffer="), Spec.BufferM);
		FParse::Value(*Params, TEXT("Step="), Spec.StepM);
		FParse::Value(*Params, TEXT("SigmaZ="), Spec.SigmaZM);
		FParse::Value(*Params, TEXT("PlanTol="), Spec.PlanToleranceM);
		FParse::Value(*Params, TEXT("SquareM="), Spec.SquareM);           // the whole network of the terrain square ((TerrainVerts - 1) x TerrainQuad), cut at its edge
		FParse::Value(*Params, TEXT("SquareMargin="), Spec.SquareMarginM);
		{
			FString Sc;      // R2a: -SquareCentre=lat,lon (a tile of a region)
			if (FParse::Value(*Params, TEXT("SquareCentre="), Sc, false))      // false: the comma is part of the value
			{
				FString A, B;
				if (!Sc.Split(TEXT(","), &A, &B) || !FMath::IsFinite(FCString::Atod(*A)) || !FMath::IsFinite(FCString::Atod(*B))) { UE_LOG(LogHtsWorldGen, Error, TEXT("-SquareCentre=lat,lon expected (got %s)"), *Sc); return 3; }
				Spec.SquareCentre = FVector2d(FCString::Atod(*A), FCString::Atod(*B));
				if (!(Spec.SquareM > 0.0)) { UE_LOG(LogHtsWorldGen, Error, TEXT("-SquareCentre needs -SquareM (the square mode)")); return 3; }
				FString Ti;      // R2c: -Tile=i,j (the square at the anchor + (i, j) x SquareM), -GridHeight= (the region's grid height), -ZScale= (the region's landscape z scale)
				if (FParse::Value(*Params, TEXT("Tile="), Ti, false)) { FString I, J; if (!Ti.Split(TEXT(","), &I, &J)) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Tile=i,j expected (got %s)"), *Ti); return 3; } Spec.Tile = FIntPoint(FCString::Atoi(*I), FCString::Atoi(*J)); }
				FParse::Value(*Params, TEXT("GridHeight="), Spec.GridHeightM);
				FParse::Value(*Params, TEXT("ZScale="), Spec.ZScale);
			}
		}
		TArray<FString> Pts; Wp.ParseIntoArray(Pts, TEXT(";"));
		for (const FString& P : Pts) { FString A, B; if (P.Split(TEXT(","), &A, &B)) Spec.Waypoints.Add(FVector2d(FCString::Atod(*A), FCString::Atod(*B))); }
		IFileManager::Get().MakeDirectory(*OutDir, true);
		const double T0 = FPlatformTime::Seconds();
		FHtsCorridorOsm Osm; FString Err;
		if (!FHtsCorridorOsm::LoadJson(Snap, Osm, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Err); return 3; }
		HtsCorridor::FCorridor C;
		{
			// G14: the register's masonry arches are level by design (the arch frame has no gradient): their ways go into the spec, the corridor levels their profile at the higher end
			TArray<FString> LvNotes;
			HtsBridgeGlue::LevelDeckWays(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bridges")), Spec.LevelDeckWays, &LvNotes);
			for (const FString& N : LvNotes) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor %s: %s"), *Name, *N);
		}
		if (!HtsCorridor::Build(Osm, Dem, Spec, C, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor build: %s"), *Err); return 3; }
		{
			FString Lv; for (int64 Wd : Spec.LevelDeckWays) Lv += FString::Printf(TEXT("%s%lld"), Lv.IsEmpty() ? TEXT("") : TEXT(", "), Wd);
			{
				double BlendMax = 0.0; for (const HtsCorridor::FEdgeEnd& E : C.EdgeEnds) BlendMax = FMath::Max(BlendMax, E.BlendM);
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s edge ends: %d road ends on the square's boundary pinned (R2c; the longest blend %.1f m); tile %d,%d, square centre %.1f / %.1f, half %.1f m, grid %.9f / %.9f k0 %.12f"), *Name, C.EdgeEnds.Num(), BlendMax, Spec.Tile.X, Spec.Tile.Y, C.SquareCentreXY.X, C.SquareCentreXY.Y, C.SquareHalfM, C.Grid.Lat0Deg, C.Grid.Lon0Deg, C.Grid.K0);
			}
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s decks: %d level by design (register arches: %s), %d capped at %.0f %% (GL1), %d join pins (largest %.2f m)"), *Name, C.DecksLevelled, Lv.IsEmpty() ? TEXT("none") : *Lv, C.DecksCapped, 100.0 * Spec.DeckMaxGrade, C.JoinPins, C.JoinMaxM);
			for (const HtsCorridor::FDeckLevel& Dl : C.DeckLevels)
			{
				FString Ap; for (const HtsCorridor::FDeckApproach& A : Dl.Approaches) Ap += FString::Printf(TEXT("; way %lld at node %lld: pin %+.2f m (own %.2f, grade %+.1f %% away), blend %.0f m at %.0f %%"), A.Way, A.Node, A.DzM, A.OwnZ, 100.0 * A.OwnGrade, A.BlendM, 100.0 * A.CapGrade);
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s deck %lld level at %.2f m (chord ends %.2f / %.2f; rule: %s; design value until a photo or survey, BRIDGE_KIT.md R1 / R2)%s"), *Name, Dl.Way, Dl.HeightM, Dl.Z0, Dl.Z1, *Dl.Rule, *Ap);
			}
		}
		HtsCorridor::FTruck Truck;
		if (!HtsCorridor::ReadTruck(Cat, TruckId, Truck, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("truck: %s"), *Err); return 3; }
		FHtsDemMosaic Mosaic;
		if (!FHtsTerrainGen::LoadMosaic(Dem, FMath::FloorToInt32(Osm.South), FMath::CeilToInt32(Osm.North), FMath::FloorToInt32(Osm.West), FMath::CeilToInt32(Osm.East), Mosaic, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Err); return 3; }
		TArray<HtsCorridor::FTest> Tests;
		HtsCorridor::Accept(C, Osm, Mosaic, Truck, Tests);

		// ---- route summary (what the corridor choice is judged on)
		double Km = 0, Up = 0, Down = 0, MaxGrade = 0, MaxGrade500 = 0, ZMin = 1e9, ZMax = -1e9; FVector3d MaxGradeAt(0), MaxGrade500At(0);
		{
			const TArray<FVector3d>& L = C.RouteLine;
			TArray<double> S; S.Add(0);
			for (int32 i = 1; i < L.Num(); ++i) { Km += FVector3d::Dist(L[i - 1], L[i]) / 1000.0; S.Add(S.Last() + FVector2d(L[i].X - L[i - 1].X, L[i].Y - L[i - 1].Y).Size()); const double D = L[i].Z - L[i - 1].Z; (D > 0 ? Up : Down) += FMath::Abs(D); }
			for (const FVector3d& P : L) { ZMin = FMath::Min(ZMin, P.Z); ZMax = FMath::Max(ZMax, P.Z); }
			// sustained grades over 100 m and 500 m of plan length (a 30 m surface model is too rough for the 100 m figure: both are given)
			auto Steepest = [&](double Win, double& Out, FVector3d& At)
			{
				int32 j = 0;
				for (int32 i = 0; i < L.Num(); ++i)
				{
					while (j + 1 < L.Num() && S[j] - S[i] < Win) ++j;
					if (S[j] - S[i] >= Win) { const double G = FMath::Abs(L[j].Z - L[i].Z) / (S[j] - S[i]); if (G > Out) { Out = G; At = L[i]; } }
				}
			};
			Steepest(100.0, MaxGrade, MaxGradeAt);
			Steepest(500.0, MaxGrade500, MaxGrade500At);
		}
		int32 Hairpins = 0, Bridges = 0, RouteRoads = 0; double WMin = 1e9, WMax = 0, MinR = 1e9; TSet<FString> Places;
		HtsCorridor::FTruck CsvTruck = Truck;
		FString Csv = TEXT("way,highway,at_m,x,y,z,turn_deg,radius_m,width_m,width_method,steerable,need_beyond_carriageway_m,swept_width_m,class\n");
		for (const HtsCorridor::FRoad& R : C.Roads)
		{
			if (!R.bOnRoute) continue;
			++RouteRoads;
			TArray<HtsCorridor::FHairpin> H; HtsCorridor::FindHairpins(R.Centre, 120.0, 60.0, H); Hairpins += H.Num();
			for (const HtsCorridor::FHairpin& Hp : H)
			{
				const HtsCorridor::FHairpinFit F = HtsCorridor::FitBend(CsvTruck, Hp.RadiusM, R.Width.FinalM);
				const TCHAR* Cls = !F.bSteerable ? TEXT("needs reversing") : (F.NeedM <= 1e-6 ? TEXT("fits") : TEXT("leaves carriageway"));
				Csv += FString::Printf(TEXT("%lld,%s,%.1f,%.2f,%.2f,%.2f,%.1f,%.2f,%.2f,%s,%d,%.3f,%.3f,%s\n"), R.Source->Id, *R.Highway, Hp.AtM, Hp.Apex.X, Hp.Apex.Y, Hp.Apex.Z, Hp.TurnDeg, Hp.RadiusM, R.Width.FinalM, HtsRoadWidth::MethodName(R.Width.Method), F.bSteerable ? 1 : 0, F.NeedM, F.SweptWidthM, Cls);
			}
			Bridges += R.bBridge;
			WMin = FMath::Min(WMin, R.Width.FinalM); WMax = FMath::Max(WMax, R.Width.FinalM);
			TArray<double> Rad; HtsCorridor::Radii(R.Centre, 10.0, Rad); for (double X : Rad) MinR = FMath::Min(MinR, FMath::Abs(X));
		}
		for (const HtsCorridor::FFeature& F : C.Features) if (F.Kind.StartsWith(TEXT("place="))) { if (const FString* Nm = F.Source->Tags.Find(TEXT("name"))) Places.Add(*Nm); }
		int32 TaggedW = 0, AllW = 0; for (const HtsCorridor::FRoad& R : C.Roads) { ++AllW; TaggedW += R.Width.Method == HtsRoadWidth::EMethod::Tagged; }
		const FString Summary = FString::Printf(TEXT("route %.2f km (3D), %d roads on the route, %d in the corridor; heights %.0f..%.0f m, climb %.0f m, descent %.0f m; steepest 100 m %.1f %% at (%.0f, %.0f), steepest 500 m %.1f %% at (%.0f, %.0f) (DEM-derived, see the DEM note); %d hairpins (120 deg in 60 m) on the route, smallest radius %.1f m; %d bridge ways; route widths %.2f..%.2f m; %d of %d corridor roads have a mapped width; places near the route: %s"),
			Km, RouteRoads, C.Roads.Num(), ZMin, ZMax, Up, Down, 100.0 * MaxGrade, MaxGradeAt.X, MaxGradeAt.Y, 100.0 * MaxGrade500, MaxGrade500At.X, MaxGrade500At.Y, Hairpins, MinR, Bridges, WMin, WMax, TaggedW, AllW, *FString::Join(Places.Array(), TEXT(", ")));
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s: %s"), *Name, *Summary);

		// ---- files
		HtsCorridor::SaveJson(C, OutDir / TEXT("corridor.json"), Err);
		HtsCorridor::SaveObj(C, OutDir / TEXT("corridor.obj"), Err);
		FFileHelper::SaveStringToFile(Csv, *(OutDir / TEXT("hairpins.csv")));
		if (!HtsCorridor::SaveGraphV2(C, Osm, OutDir / TEXT("graph_v2.json"), Err)) UE_LOG(LogHtsWorldGen, Error, TEXT("corridor graph: %s"), *Err);
		int32 TerrainVerts = 0; double TerrainQuad = 4.0;
		FParse::Value(*Params, TEXT("TerrainVerts="), TerrainVerts);
		FParse::Value(*Params, TEXT("TerrainQuad="), TerrainQuad);
		if (TerrainVerts > 0)
		{
			// the corridor level's landscape at 1:1 (-TerrainVerts=8129 -TerrainQuad=4: 32.5 km a side)
			HtsCorridor::FTerrain Ter;
			if (!HtsCorridor::BuildTerrain(C, Mosaic, TerrainVerts, TerrainQuad, Ter, Err) || !HtsCorridor::SaveTerrain(Ter, C, OutDir / TEXT("terrain.r16"), OutDir / TEXT("terrain.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor terrain: %s"), *Err); return 4; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s terrain: %d x %d at %.1f m (%.1f km a side), DEM %.1f .. %.1f m, actor z %.1f m, z scale %.3f (step %.2f cm), written"), *Name, Ter.Verts, Ter.Verts, Ter.QuadM, (Ter.Verts - 1) * Ter.QuadM / 1000.0, Ter.ZMin, Ter.ZMax, Ter.ActorZM, Ter.ZScale, Ter.ZScale / 128.0);
			if (FParse::Param(*Params, TEXT("Roads")))
			{
				// the road meshes and the terrain carved to them (HtsCorridorRoads): terrain.r16 becomes the carved ground, the DEM-only square stays as terrain_dem.r16, the meshes go to roads/
				// the water of the square (HtsCorridorWater): the courses are always built (the crossings are the roads' culverts and bridges); with -NoWater the beds are not carved and no level files are written
				HtsCorridorWater::FResult Water; const HtsCorridorWater::FSpec WSpec;
				const bool bWater = !FParse::Param(*Params, TEXT("NoWater"));
				if (!HtsCorridorWater::Build(Osm, C.Grid, Ter, WSpec, Water, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor water: %s"), *Err); return 4; }
				HtsCorridorWater::MarkCovered(Water, C, Ter.QuadM); HtsCorridorWater::AnchorBridges(Water, C, WSpec);
				HtsCorridorRoads::FResult Rd;
				const double RoadT0 = FPlatformTime::Seconds();
				// the culvert headwalls (env-gap's kit at the crossings' culvert sites): the barriers, parapets and walls leave a gap there (head 31 Oct). The gap: the course's width + 3 m, at least
				// 5 m, centred on the crossing (a 1,200 mm pipe's headwall with its wings is about 3 m wide: a design value until the kit's measure is in; the audit counts the pieces inside, 0 is the check)
				TArray<FHtsFurnitureKeepOut> KeepOut;
				const HtsCorridorRoads::FFrame KoFrame = HtsCorridorRoads::MakeFrame(Ter);        // the gaps' middles go to the furniture's (game) frame: a gap also clears other roads' pieces around it
				{
					TArray<HtsCorridorWater::FCrossing> KCul, KBrg; TArray<int32> KNone;
					HtsCorridorWater::Crossings(Water, C, KCul, KBrg, KNone);
					for (const HtsCorridorWater::FCrossing& X : KCul)
					{
						double WidthM = 0.0;
						if (Water.Rivers.IsValidIndex(X.Course))
						{
							const HtsCorridorWater::FRiver& Rv = Water.Rivers[X.Course];
							int32 Near = 0; double Best = 1e300;
							for (int32 i = 0; i < Rv.Pts.Num(); ++i) { const double D = FVector2d(Rv.Pts[i] - X.At).SizeSquared(); if (D < Best) { Best = D; Near = i; } }
							if (Rv.Width.IsValidIndex(Near)) WidthM = Rv.Width[Near];
						}
						FHtsFurnitureKeepOut Ko; Ko.Way = C.Roads.IsValidIndex(X.Road) && C.Roads[X.Road].Source ? C.Roads[X.Road].Source->Id : 0; Ko.S = X.S; Ko.HalfM = 0.5 * FMath::Max(5.0, WidthM + 3.0);
						{ const FVector3d G = KoFrame.GridToGame(X.At); Ko.At = FVector2d(G.X, G.Y); Ko.bHasAt = true; }
						KeepOut.Add(Ko);
					}
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s furniture keep-outs: %d culvert sites, gaps of 5 m and up (the course width + 3 m)"), *Name, KeepOut.Num());
				}
				// keep-outs from another session's file (env-gap's 2,358 cross-drain headwalls, 31 Oct 2026): -KeepOut=<file>; entries not on their way at their s are dropped, and more than 5 % of them
				// refuses the file (a chainage frame mismatch would otherwise lose the gaps silently)
				FString KeepOutFile;
				if (FParse::Value(*Params, TEXT("KeepOut="), KeepOutFile, false))
				{
					TArray<FHtsFurnitureKeepOut> Ext; TArray<FVector2d> ExtXY; FString KoMsg, DropMsg;
					if (!HtsCorridorRoads::LoadKeepOutFile(KeepOutFile, Ext, ExtXY, KoMsg)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor %s keep-out file: %s"), *Name, *KoMsg); return 4; }
					const int32 Read = Ext.Num();
					const int32 Off = HtsCorridorRoads::DropKeepOutsOffRoad(C, Ext, ExtXY, 5.0, DropMsg);
					if (Read > 0 && Off > Read / 20) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor %s keep-out file %s: %d of %d entries are not on their way at their s (%s): a chainage frame mismatch, the file is refused"), *Name, *KeepOutFile, Off, Read, *DropMsg); return 4; }
					for (int32 e = 0; e < Ext.Num(); ++e) if (ExtXY.IsValidIndex(e)) { const FVector3d G = KoFrame.GridToGame(FVector3d(ExtXY[e].X, ExtXY[e].Y, 0.0)); Ext[e].At = FVector2d(G.X, G.Y); Ext[e].bHasAt = true; }
					KeepOut.Append(Ext);
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s furniture keep-outs: %d from %s (%d dropped as not on their way at their s%s%s%s%s), %d in all"), *Name, Ext.Num(), *KeepOutFile, Off, Off > 0 ? TEXT(": ") : TEXT(""), *DropMsg, KoMsg.IsEmpty() ? TEXT("") : TEXT("; "), *KoMsg, KeepOut.Num());
				}
				if (!HtsCorridorRoads::Build(C, Ter, Rd, Err, bWater ? &Water : nullptr, &KeepOut, /* furniture */ false)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 4; }
				// the water settles on the carved ground (a road cut or a neighbour's bed may lower a lip), then the carve runs again on the settled water: at most 3 passes
				for (int32 Pass = 1; bWater && Pass <= 3; ++Pass)
				{
					const int32 Low = HtsCorridorWater::Settle(Water, Rd.Carved);
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s water: settle pass %d lowered %d points"), *Name, Pass, Low);
					if (Low == 0) break;
					if (!HtsCorridorRoads::Build(C, Ter, Rd, Err, &Water, &KeepOut, /* furniture: off since 31 Oct, env-gap owns the roadside */ false)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 4; }
				}
				if (bWater)
				{
					HtsCorridorWater::Check(Water, C, Ter, Rd.Carved, WSpec);
					if (!HtsCorridorWater::SaveJson(Water, OutDir / TEXT("water.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor water: %s"), *Err); return 4; }
					int32 Ribbons = 0;
					if (!HtsCorridorWater::SaveLevelFiles(Water, Ter.QuadM, OutDir / TEXT("water_rivers.json"), OutDir / TEXT("water_lakes.json"), Err, &Ribbons)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor water: %s"), *Err); return 4; }
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s water: %d ribbons -> water_rivers.json, water_lakes.json (hts.Corridor.Water in the editor)"), *Name, Ribbons);
					double WaterKm = 0.0;
					for (const HtsCorridorWater::FRiver& R : Water.Rivers) for (int32 i = 1; i < R.Pts.Num(); ++i) WaterKm += FVector2d(R.Pts[i] - R.Pts[i - 1]).Size() / 1000.0;
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s water: %d courses (%.1f km), %d lakes -> water.json"), *Name, Water.Rivers.Num(), WaterKm, Water.Lakes.Num());
					for (const HtsCorridorWater::FCheck& K : Water.Checks)
						UE_LOG(LogHtsWorldGen, Log, TEXT("corridor water %s %s: %s: %s"), *K.Id, K.bInfo ? TEXT("INFO") : (K.bPass ? TEXT("PASS") : TEXT("FAIL")), *K.Text, *K.Detail);
				}
				const FString RoadDir = OutDir / TEXT("roads");
				IFileManager::Get().DeleteDirectory(*RoadDir, false, true);
				if (!HtsCorridor::SaveTerrain(Ter, C, OutDir / TEXT("terrain_dem.r16"), OutDir / TEXT("terrain_dem.json"), Err) || !HtsCorridor::SaveTerrain(Rd.Carved, C, OutDir / TEXT("terrain.r16"), OutDir / TEXT("terrain.json"), Err) || !Rd.Cells->WriteHrc(RoadDir, Err))
				{
					UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 4;
				}
				// the ground-use layer (the landscape material's road-distance field and bare faces; CreateCorridorLevel makes the texture)
				if (!HtsCorridorRoads::SaveGroundUse(Rd.GroundUse, OutDir / TEXT("ground_use.rgba8"), OutDir / TEXT("ground_use.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor ground use: %s"), *Err); return 4; }
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s ground use: %d x %d texels of %.3f m, %.2f %% road, %.2f %% bare faces -> ground_use.rgba8 + .json"), *Name, Rd.GroundUse.Size, Rd.GroundUse.Size, Rd.GroundUse.TexelM,
					100.0 * Rd.GroundUse.RoadTexels / FMath::Max<double>(1.0, double(Rd.GroundUse.Size) * Rd.GroundUse.Size), 100.0 * Rd.GroundUse.BareTexels / FMath::Max<double>(1.0, double(Rd.GroundUse.Size) * Rd.GroundUse.Size));
				// the junction surfaces and decks as outlines for the kit placement (env-gap)
				if (!HtsCorridorRoads::SaveSurfaces(C, Rd, RoadDir / TEXT("surfaces.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 4; }
				if (!HtsCorridorRoads::SaveDeckJoints(Rd, RoadDir / TEXT("deck_joints.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 3; }
				{
					FString Pd; for (const HtsCorridorRoads::FDeckJoint& J : Rd.NetStats.DeckJoints) if (J.bPad) Pd += FString::Printf(TEXT("%s%lld/%lld %.0f deg"), Pd.IsEmpty() ? TEXT("") : TEXT(", "), J.DeckWay, J.RoadWay, J.BendDeg);
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s deck joints: %d two-arm deck / road joints -> roads/deck_joints.json; %d too sharp for the deck-line rule got a junction surface cut on the deck line (%s)"), *Name, Rd.NetStats.DeckJoints.Num(), Rd.NetStats.DeckPads, Pd.IsEmpty() ? TEXT("none") : *Pd);
				}
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s surfaces: %d junction surfaces -> roads/surfaces.json; strip mouths under a pad: %d, worst above the pad %.3f m at grid (%.1f, %.1f, %.1f) on strip %d (way %lld), worst below %.3f m"), *Name, Rd.Pads.Num(), Rd.MouthsUnderPad, Rd.MouthAboveWorstM, Rd.Frame.GameToGrid(Rd.MouthAboveAt).X, Rd.Frame.GameToGrid(Rd.MouthAboveAt).Y, Rd.MouthAboveAt.Z, Rd.MouthAboveStrip, Rd.NetStats.RoadOf.IsValidIndex(Rd.MouthAboveStrip) && C.Roads.IsValidIndex(Rd.NetStats.RoadOf[Rd.MouthAboveStrip]) && C.Roads[Rd.NetStats.RoadOf[Rd.MouthAboveStrip]].Source ? C.Roads[Rd.NetStats.RoadOf[Rd.MouthAboveStrip]].Source->Id : 0ll, Rd.MouthBelowWorstM);
				for (int32 k = 0; k < FMath::Min(8, Rd.MouthSpots.Num()); ++k) { const auto& Sp = Rd.MouthSpots[k]; const FVector3d G = Rd.Frame.GameToGrid(Sp.At); const int32 Ri = Rd.NetStats.RoadOf.IsValidIndex(Sp.Strip) ? Rd.NetStats.RoadOf[Sp.Strip] : INDEX_NONE; UE_LOG(LogHtsWorldGen, Log, TEXT("corridor surfaces: mouth above its pad: %.2f m at grid (%.1f, %.1f, %.1f), strip %d, way %lld (%s)"), Sp.AboveM, G.X, G.Y, G.Z, Sp.Strip, C.Roads.IsValidIndex(Ri) && C.Roads[Ri].Source ? C.Roads[Ri].Source->Id : 0ll, C.Roads.IsValidIndex(Ri) ? *C.Roads[Ri].Highway : TEXT("?")); }
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor surfaces: %d mouth vertices more than 0.3 m above their pad"), Rd.MouthSpots.Num());
				// where the roads meet the water courses: culvert sites, bridges with their clearance, OSM bridges over no mapped course (R6 structures, the kit's culverts)
				{
					TArray<HtsCorridorWater::FCrossing> Cul, Brg; TArray<int32> None;
					HtsCorridorWater::Crossings(Water, C, Cul, Brg, None);
					if (!HtsCorridorWater::SaveCrossingsJson(Water, C, Cul, Brg, None, RoadDir / TEXT("crossings.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor crossings: %s"), *Err); return 4; }
					TSet<int32> Over; for (const HtsCorridorWater::FCrossing& X : Brg) Over.Add(X.Road);
					UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s crossings: %d culvert sites, %d bridge roads over a course (%d crossings), %d bridge roads over no mapped course -> roads/crossings.json"), *Name, Cul.Num(), Over.Num(), Brg.Num(), None.Num());
					// R6 step 3 (31 Oct 2026): a bridge-kit parameter set, its validation and the kit-piece instances per bridge road (HtsBridgeGlue) -> roads/bridges.json (the records, grid metres) and
					// roads/bridge_instances.json (the instances in the game frame, cm, for the level step); a refusal is logged, not fatal: the roads are built, the bridge files are extra
					{
						HtsBridgeGlue::FResult Bg; FString BgErr;
						if (!HtsBridgeGlue::Build(C, &Water, Brg, None, Rd.Frame, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bridges")), Bg, BgErr)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor %s bridges: %s"), *Name, *BgErr); }
						else
						{
							if (!HtsBridgeGlue::SaveBridgesJson(Bg, RoadDir / TEXT("bridges.json"), BgErr)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor %s bridges.json: %s"), *Name, *BgErr); }
							if (!HtsBridgeGlue::SaveInstancesJson(Bg, Rd.Frame, RoadDir / TEXT("bridge_instances.json"), BgErr)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor %s bridge_instances.json: %s"), *Name, *BgErr); }
							UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s bridges: %d bridge roads (%d over a course, %d over none, %d from the register), %d built with %lld kit-piece instances, %d refused by the validator -> roads/bridges.json, roads/bridge_instances.json"), *Name, Bg.Bridges.Num(), Bg.WithCourse, Bg.WithoutCourse, Bg.Registered, Bg.Built, Bg.Instances, Bg.Refused);
						}
					}
				}
				// graph v2 again, now with the mesh's own edges per sample (ml / mr): traffic's lane limit is min(hw, ml / mr)
				TArray<TArray<FVector2d>> Edges;
				HtsCorridorRoads::MeshEdges(C, Rd, Edges);
				int32 Short = 0, All = 0;
				for (int32 r = 0; r < C.Roads.Num(); ++r) for (const FVector2d& E : Edges[r]) { ++All; Short += (FMath::Min(E.X, E.Y) < 0.5 * C.Roads[r].Width.FinalM - 1e-3) ? 1 : 0; }
				if (!HtsCorridor::SaveGraphV2(C, Osm, OutDir / TEXT("graph_v2.json"), Err, &Edges)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor graph: %s"), *Err); return 4; }
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s graph v2 with mesh edges: %d of %d samples have a mesh edge inside hw"), *Name, Short, All);
				// the minimap's road file (the game reads Data/Map/minimap_roads_<map name>.bin; run_main_roads.sh copies it there)
				const TArray<uint8> Mm = HtsCorridorRoads::MinimapBytes(C, 1.5);
				if (!FFileHelper::SaveArrayToFile(Mm, *(OutDir / TEXT("minimap_roads.bin")))) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor minimap: cannot write %s"), *(OutDir / TEXT("minimap_roads.bin"))); return 4; }
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s minimap: %d bytes, %u roads"), *Name, Mm.Num(), Mm.Num() >= 8 ? *reinterpret_cast<const uint32*>(Mm.GetData() + 4) : 0u);
				const FString Rep = HtsCorridorRoads::Report(Rd);
				FFileHelper::SaveStringToFile(Rep + TEXT("\n"), *(RoadDir / TEXT("report.json")));
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s roads (%.1f s): %s"), *Name, FPlatformTime::Seconds() - RoadT0, *Rep);
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s roads: mesher %s"), *Name, *Rd.Mesh.ToString());
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s furniture: %s; %d triangles into the road cells; on a road after the removal: %d; inside a culvert keep-out: %d"), *Name, *Rd.FurnitureStats.ToString(), Rd.FurnitureTriangles, Rd.FurnitureOnRoad, Rd.FurnitureInKeepOut);
				if (Rd.WidthWorstM > 1e-3 || Rd.NarrowedStations > 0) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor roads: the mesh is not the record's width at %d stations (worst %.3f m)"), Rd.NarrowedStations, Rd.WidthWorstM);
				for (int32 k = 0; k < FMath::Min(12, Rd.NarrowSpots.Num()); ++k) { const auto& Sp = Rd.NarrowSpots[k]; UE_LOG(LogHtsWorldGen, Log, TEXT("corridor roads: narrowed: way %lld at %.0f m, (%.0f, %.0f): %.2f m of %.2f m"), Sp.Way, Sp.S, Sp.Grid.X, Sp.Grid.Y, Sp.Value, Sp.Want); }
				for (int32 k = 0; k < FMath::Min(12, Rd.BuriedSpots.Num()); ++k) { const auto& Sp = Rd.BuriedSpots[k]; UE_LOG(LogHtsWorldGen, Log, TEXT("corridor roads: ground over an edge: way %lld at %.0f m, (%.0f, %.0f, %.1f): %.2f m"), Sp.Way, Sp.S, Sp.Grid.X, Sp.Grid.Y, Sp.Grid.Z, Sp.Value); }
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor roads: %d strips narrowed somewhere, %d with ground over an edge somewhere"), Rd.NarrowSpots.Num(), Rd.BuriedSpots.Num());
			}
		}
		{
			TArray<const FHtsOsmWayRec*> AllWays, CorWays; TArray<const FHtsOsmNodeRec*> AllNodes, CorNodes;
			for (const FHtsOsmWayRec& W : Osm.Ways) AllWays.Add(&W);
			for (const FHtsOsmNodeRec& N : Osm.Nodes) if (N.Tags.Num()) AllNodes.Add(&N);
			for (const HtsCorridor::FRoad& R : C.Roads) CorWays.Add(R.Source);
			for (const HtsCorridor::FFeature& F : C.Features) CorNodes.Add(F.Source);
			FString Md = FString::Printf(TEXT("# Tag coverage\n\nSnapshot box %.4f, %.4f .. %.4f, %.4f. Source files:\n\n"), Osm.South, Osm.West, Osm.North, Osm.East);
			for (const FHtsOsmFileMeta& F : Osm.Files) Md += FString::Printf(TEXT("- `%s`: %lld bytes, modified %s, OSM replication timestamp %s, written by %s\n"), *F.Path, F.Size, *F.Modified, F.ReplicationTimestamp ? *FDateTime::FromUnixTimestamp(F.ReplicationTimestamp).ToIso8601() : TEXT("(none in the header)"), *F.WritingProgram);
			Md += TEXT("\n") + HtsCorridor::TagCoverage(Osm, AllWays, AllNodes, TEXT("Region (the whole snapshot box)"));
			Md += TEXT("\n") + HtsCorridor::TagCoverage(Osm, CorWays, CorNodes, FString::Printf(TEXT("Corridor %s (roads within %.0f m of the route)"), *Name, Spec.BufferM));
			Md += TEXT("\nOSM data (c) OpenStreetMap contributors, ODbL 1.0.\n");
			FFileHelper::SaveStringToFile(Md, *(OutDir / TEXT("tag_coverage.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		int32 Failed = 0;
		FString Md = FString::Printf(TEXT("# Corridor %s: acceptance\n\n%s\n\nGrid: transverse Mercator on WGS 84, origin %.6f N %.6f E, k0 %.9f (ground at %.0f m). DEM: %s.\n\n| result | id | test | value | limit | unit | detail |\n|---|---|---|---|---|---|---|\n"),
			*Name, *Summary, C.Grid.Lat0Deg, C.Grid.Lon0Deg, C.Grid.K0, C.MeanHeightM, *C.DemTiles);
		FString Js = TEXT("[");
		for (int32 i = 0; i < Tests.Num(); ++i)
		{
			const HtsCorridor::FTest& T = Tests[i];
			Failed += !T.bPass;
			Md += FString::Printf(TEXT("| %s | %s | %s | %.6g | %.6g | %s | %s |\n"), T.bPass ? TEXT("PASS") : TEXT("FAIL"), *T.Id, *T.What, T.Value, T.Limit, *T.Unit, *T.Detail.Replace(TEXT("|"), TEXT("/")));
			Js += FString::Printf(TEXT("%s\n{\"id\":\"%s\",\"pass\":%s,\"value\":%.9g,\"limit\":%.9g}"), i ? TEXT(",") : TEXT(""), *T.Id, T.bPass ? TEXT("true") : TEXT("false"), T.Value, T.Limit);
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s %s: %s = %.6g %s (limit %.6g) %s"), T.bPass ? TEXT("PASS") : TEXT("FAIL"), *T.Id, *T.What, T.Value, *T.Unit, T.Limit, *T.Detail.Left(600));
		}
		FFileHelper::SaveStringToFile(Md, *(OutDir / TEXT("acceptance.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		FFileHelper::SaveStringToFile(Js + TEXT("]\n"), *(OutDir / TEXT("acceptance.json")));
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor %s: %d tests, %d failed, %.1f s"), *Name, Tests.Num(), Failed, FPlatformTime::Seconds() - T0);
		return Failed == 0 ? 0 : 5;
	}

	/**
	 * -Task=CreateCorridorLevel -Terrain=<terrain.json of CorridorBuild> -Map=/Game/HimalayanTruckSim/Maps/Corridor/<Name> [-Material=<landscape material>] [-Roads=<roads folder of CorridorBuild -Roads>]
	 * [-Replace] : a NEW World Partition map with the 1:1 terrain, a player start on the route and the road meshes (HtsCorridorLevel.h). Refuses an existing map (unless -Replace) and every
	 * path outside the corridor folder; Kumaon is never loaded.
	 */
	int32 CreateCorridorLevelMain(const FString& Params)
	{
		// the 1:1 instance of the auto material when -Task=CorridorMaterial made it (the parent alone reads the corridor as 1:10: snow everywhere)
		FString Terrain, Map, Material = FPackageName::DoesPackageExist(HtsCorridorMaterial::InstancePath) ? FString(HtsCorridorMaterial::InstancePath) : FString(HtsCorridorMaterial::ParentPath);
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CreateCorridorLevel -Terrain=<terrain.json> -Map=%s<Name> [-Material=<path>]"), HtsCorridorLevel::MapFolder);
			return 1;
		}
		FParse::Value(*Params, TEXT("Material="), Material);
		FString Roads;
		FParse::Value(*Params, TEXT("Roads="), Roads);
		if (!Roads.IsEmpty()) Roads = FPaths::ConvertRelativePathToFull(Roads);
		if (!Material.IsEmpty() && !Material.Contains(TEXT("."))) Material += TEXT(".") + FPackageName::GetShortName(Material);
		HtsCorridorLevel::FPlan P; FString Err, Report;
		if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Terrain), Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor level: %s"), *Err); return 3; }
		const bool bOk = HtsCorridorLevel::CreateLevel(P, Material, Roads, FParse::Param(*Params, TEXT("Replace")), Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor level: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: %s made from %s"), *P.Map, *P.R16);
		return 0;
	}

	/** -Task=CheckCorridorLevel -Terrain=<terrain.json> -Map=<the map> [-Roads=<roads folder>] : opens the saved corridor map again and checks it against the .r16 (HtsCorridorLevel::CheckLevel). Changes nothing. */
	int32 CheckCorridorLevelMain(const FString& Params)
	{
		FString Terrain, Map;
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CheckCorridorLevel -Terrain=<terrain.json> -Map=%s<Name>"), HtsCorridorLevel::MapFolder);
			return 1;
		}
		FString Roads;
		FParse::Value(*Params, TEXT("Roads="), Roads);
		if (!Roads.IsEmpty()) Roads = FPaths::ConvertRelativePathToFull(Roads);
		HtsCorridorLevel::FPlan P; FString Err, Report;
		if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Terrain), Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor level check: %s"), *Err); return 3; }
		const bool bOk = HtsCorridorLevel::CheckLevel(P, Roads, Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level check: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor level check: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level check: PASS %s"), *P.Map);
		return 0;
	}

	/** -Task=UpdateCorridorRoads -Terrain=<terrain.json> -Map=<the map> -Roads=<a folder with only the changed road cells>: their meshes are built again in place (HtsCorridorLevel::UpdateRoads); the map file is not touched. */
	int32 UpdateCorridorRoadsMain(const FString& Params)
	{
		FString Terrain, Map, Roads, Err, Report;
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map) || !FParse::Value(*Params, TEXT("Roads="), Roads))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=UpdateCorridorRoads -Terrain=<terrain.json> -Map=%s<Name> -Roads=<folder with the changed cells>"), HtsCorridorLevel::MapFolder);
			return 1;
		}
		HtsCorridorLevel::FPlan P;
		if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Terrain), Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 3; }
		const bool bOk = HtsCorridorLevel::UpdateRoads(P, FPaths::ConvertRelativePathToFull(Roads), Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor roads: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor roads: %s"), *Err); return 4; }
		return 0;
	}
	FHtsCommandRegistrar GUpdateCorridorRoads(TEXT("UpdateCorridorRoads"), &UpdateCorridorRoadsMain);

	FHtsCommandRegistrar GCorridorExtract(TEXT("CorridorExtract"), &CorridorExtractMain);
	FHtsCommandRegistrar GCheckCorridorLevel(TEXT("CheckCorridorLevel"), &CheckCorridorLevelMain);
	FHtsCommandRegistrar GCreateCorridorLevel(TEXT("CreateCorridorLevel"), &CreateCorridorLevelMain);

	/** -Task=AddCorridorTile -Terrain=<the tile's terrain.json> -Map=<the region map> -Tile=T_<i>_<j> -Offset=<x m>,<y m> [-Roads=<the tile's roads folder>] [-Material=<the corridor instance>] [-Replace=tile]
	 *  (R2b, the region button): the tile into the existing map at the offset in the map's game frame (HtsCorridorLevel::AddTile). */
	int32 AddCorridorTileMain(const FString& Params)
	{
		FString Terrain, Map, Tile, Off, Material = FPackageName::DoesPackageExist(HtsCorridorMaterial::InstancePath) ? FString(HtsCorridorMaterial::InstancePath) : FString(HtsCorridorMaterial::ParentPath);
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map) || !FParse::Value(*Params, TEXT("Tile="), Tile) || !FParse::Value(*Params, TEXT("Offset="), Off, false))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=AddCorridorTile -Terrain=<terrain.json> -Map=%s<Name> -Tile=T_<i>_<j> -Offset=<x m>,<y m> [-Roads=<folder>] [-Material=<path>] [-Replace=tile]"), HtsCorridorLevel::MapFolder);
			return 1;
		}
		FString Ox, Oy;
		if (!Off.Split(TEXT(","), &Ox, &Oy) || !FMath::IsFinite(FCString::Atod(*Ox)) || !FMath::IsFinite(FCString::Atod(*Oy))) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Offset=<x m>,<y m> expected (got %s)"), *Off); return 1; }
		FParse::Value(*Params, TEXT("Material="), Material);
		FString Roads, Replace;
		FParse::Value(*Params, TEXT("Roads="), Roads);
		FParse::Value(*Params, TEXT("Replace="), Replace);
		if (!Roads.IsEmpty()) Roads = FPaths::ConvertRelativePathToFull(Roads);
		if (!Material.IsEmpty() && !Material.Contains(TEXT("."))) Material += TEXT(".") + FPackageName::GetShortName(Material);
		HtsCorridorLevel::FPlan P; FString Err, Report;
		if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Terrain), Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor tile: %s"), *Err); return 3; }
		const bool bOk = HtsCorridorLevel::AddTile(P, Material, Roads, Tile, FCString::Atod(*Ox), FCString::Atod(*Oy), Replace == TEXT("tile"), Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor tile: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor tile: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor tile: %s added to %s from %s"), *Tile, *P.Map, *P.R16);
		return 0;
	}
	FHtsCommandRegistrar GAddCorridorTile(TEXT("AddCorridorTile"), &AddCorridorTileMain);
	/** -Task=CheckTileSeams -A=<frozen tile folder> -B=<its neighbour> (R2c, the region button): the seam the two tiles share (HtsCorridorTiles::CheckSeams): the shared terrain column /
	 *  row and the road ends on the line paired and compared; the report as one line and as JSON; exit 5 when it fails. */
	int32 CheckTileSeamsMain(const FString& Params)
	{
		FString A, B;
		if (!FParse::Value(*Params, TEXT("A="), A) || !FParse::Value(*Params, TEXT("B="), B)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CheckTileSeams -A=<frozen tile folder> -B=<its neighbour> (corridor.json + terrain.json + terrain.r16 in each)")); return 1; }
		HtsCorridorTiles::FSeamReport R; FString Err;
		if (!HtsCorridorTiles::CheckSeams(FPaths::ConvertRelativePathToFull(A), FPaths::ConvertRelativePathToFull(B), R, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("tile seams: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("tile seams: %s"), *R.Text());
		UE_LOG(LogHtsWorldGen, Log, TEXT("tile seams: %s"), *R.Json());
		for (const FString& N : R.Names) UE_LOG(LogHtsWorldGen, Warning, TEXT("tile seam: %s"), *N);
		if (!R.bPass) { UE_LOG(LogHtsWorldGen, Error, TEXT("tile seams: FAIL (%d unmatched, worst dz %.3f m, terrain %.3f m)"), R.Unmatched, R.WorstDzM, R.TerrainWorstM); return 5; }
		return 0;
	}
	FHtsCommandRegistrar GCheckTileSeams(TEXT("CheckTileSeams"), &CheckTileSeamsMain);
	/** -Task=CorridorMaterial : the 1:1 landscape material instance MI_HTS_Landscape_Corridor (HtsCorridorMaterial.h); the parent's two data samples become texture parameters once. */
	int32 CorridorMaterialMain(const FString& Params)
	{
		FString Report, Err, GroundRead;
		if (FParse::Value(*Params, TEXT("GroundRead="), GroundRead, false))
		{
			// G4: the ground as rendered (a BaseColor buffer read, linear r,g,b): the grass tints are set so it lands on the measured Kumaon target
			TArray<FString> C; GroundRead.ParseIntoArray(C, TEXT(","), true);
			if (C.Num() != 3 || !C[0].IsNumeric() || !C[1].IsNumeric() || !C[2].IsNumeric()) { UE_LOG(LogHtsWorldGen, Error, TEXT("-GroundRead=r,g,b needs three linear numbers (got '%s')"), *GroundRead); return 2; }
			const FLinearColor Rd(FCString::Atof(*C[0]), FCString::Atof(*C[1]), FCString::Atof(*C[2]), 1.f);
			if (!(Rd.R > 0.f && Rd.G > 0.f && Rd.B > 0.f && Rd.R <= 1.f && Rd.G <= 1.f && Rd.B <= 1.f)) { UE_LOG(LogHtsWorldGen, Error, TEXT("-GroundRead=r,g,b: every channel must be in (0, 1] (got '%s')"), *GroundRead); return 2; }
			HtsCorridorMaterial::SetGroundRead(Rd);
		}
		FString GroundTarget;
		if (FParse::Value(*Params, TEXT("GroundTarget="), GroundTarget, false))
		{
			// G5 (head 31 Oct): the target as an argument, Y,r,g[,b] (luminance, chromaticity fractions; b = 1 - r - g when left out), so a re-measured target needs no rebuild
			TArray<FString> C; GroundTarget.ParseIntoArray(C, TEXT(","), true);
			for (const FString& S : C) if (!S.IsNumeric()) { UE_LOG(LogHtsWorldGen, Error, TEXT("-GroundTarget=Y,r,g[,b] needs numbers (got \'%s\')"), *GroundTarget); return 2; }
			if (C.Num() != 3 && C.Num() != 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("-GroundTarget=Y,r,g[,b] needs three or four numbers (got \'%s\')"), *GroundTarget); return 2; }
			const double Ty = FCString::Atod(*C[0]), Tr = FCString::Atod(*C[1]), Tg = FCString::Atod(*C[2]), Tb = C.Num() == 4 ? FCString::Atod(*C[3]) : 1.0 - Tr - Tg;
			if (!(Ty > 0.0 && Ty <= 1.0 && Tr >= 0.0 && Tg >= 0.0 && Tb >= 0.0 && Tr + Tg + Tb > 0.5 && Tr + Tg + Tb < 1.5)) { UE_LOG(LogHtsWorldGen, Error, TEXT("-GroundTarget: Y in (0, 1], fractions >= 0 summing near 1 (got \'%s\')"), *GroundTarget); return 2; }
			HtsCorridorMaterial::SetGroundTarget(Ty, FVector3d(Tr, Tg, Tb), FString::Printf(TEXT("-GroundTarget=%s (the caller\'s measurement)"), *GroundTarget));
		}
		int32 Season = -1;
		if (FParse::Value(*Params, TEXT("Season="), Season) && !HtsCorridorMaterial::SetSeason(Season)) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Season=<n> takes 0 pre-monsoon, 1 monsoon, 2 post-monsoon, 3 winter (got %d)"), Season); return 2; }
		const bool bOk = HtsCorridorMaterial::Make(Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor material: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor material: %s"), *Err); return 4; }
		return 0;
	}

	/** -Task=CorridorGroundUse -Terrain=<terrain.json> -Map=<map> [-Material=<instance>] : G7, the ground-use texture and the instance's GroundTex / DataOffsetM / DataSizeM as the level step sets them,
	 *  without re-creating the level (look16: a material run after the level wiped them; G5c keeps a real texture, this puts it back). */
	int32 CorridorGroundUseMain(const FString& Params)
	{
		FString Terrain, Map, Material = FPackageName::DoesPackageExist(HtsCorridorMaterial::InstancePath) ? FString(HtsCorridorMaterial::InstancePath) : FString(HtsCorridorMaterial::ParentPath);
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorGroundUse -Terrain=<terrain.json> -Map=%s<Name> [-Material=<path>]"), HtsCorridorLevel::MapFolder);
			return 1;
		}
		FParse::Value(*Params, TEXT("Material="), Material);
		if (!Material.IsEmpty() && !Material.Contains(TEXT("."))) Material += TEXT(".") + FPackageName::GetShortName(Material);
		HtsCorridorLevel::FPlan P; FString Err, Info;
		if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Terrain), Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor ground use: %s"), *Err); return 3; }
		if (!HtsCorridorLevel::SetGroundUse(P, Material, Info, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor ground use: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor ground use: %s"), *Info);
		return 0;
	}
	FHtsCommandRegistrar GCorridorGroundUse(TEXT("CorridorGroundUse"), &CorridorGroundUseMain);

	/** -Task=CorridorForest -Terrain=<terrain.json> -Map=<map> -LandCover=<ESA WorldCover tile .tif> [-Material=<instance>] : the tree-cover layer of the corridor's hills (HtsCorridorLevel::SetTreeCover). */
	int32 CorridorForestMain(const FString& Params)
	{
		FString Terrain, Map, Tif, Material = HtsCorridorMaterial::InstancePath;
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map) || !FParse::Value(*Params, TEXT("LandCover="), Tif))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorForest -Terrain=<terrain.json> -Map=%s<Name> -LandCover=<tif> [-Material=<path>]"), HtsCorridorLevel::MapFolder);
			return 1;
		}
		FParse::Value(*Params, TEXT("Material="), Material);
		if (!Material.Contains(TEXT("."))) Material += TEXT(".") + FPackageName::GetShortName(Material);
		HtsCorridorLevel::FPlan P; FString Err, Info;
		Terrain = FPaths::ConvertRelativePathToFull(Terrain);
		if (!HtsCorridorLevel::ReadPlan(Terrain, Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor forest: %s"), *Err); return 3; }
		if (!HtsCorridorLevel::SetTreeCover(P, Terrain, FPaths::ConvertRelativePathToFull(Tif), Material, Info, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor forest: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor forest: %s"), *Info);
		return 0;
	}
	FHtsCommandRegistrar GCorridorForest(TEXT("CorridorForest"), &CorridorForestMain);

	/** -Task=CorridorTrees -Terrain= -Map= -LandCover= -Fixtures=<fixtures.json> -Box=minx,miny,maxx,maxy (game metres) -Out=<folder> : the trees of a stretch as instance files (HtsCorridorLevel::BuildTrees). */
	int32 CorridorTreesMain(const FString& Params)
	{
		FString Terrain, Map, Tif, Fixtures, BoxText, OutDir;
		TArray<FString> V;
		const bool bArgs = FParse::Value(*Params, TEXT("Terrain="), Terrain) && FParse::Value(*Params, TEXT("Map="), Map) && FParse::Value(*Params, TEXT("LandCover="), Tif)
			&& FParse::Value(*Params, TEXT("Fixtures="), Fixtures) && FParse::Value(*Params, TEXT("Box="), BoxText, false) && FParse::Value(*Params, TEXT("Out="), OutDir);
		BoxText.ParseIntoArray(V, TEXT(","), true);
		if (!bArgs || V.Num() != 4 || !V[0].IsNumeric() || !V[1].IsNumeric() || !V[2].IsNumeric() || !V[3].IsNumeric())
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorTrees -Terrain=<terrain.json> -Map=<map> -LandCover=<tif> -Fixtures=<fixtures.json> -Box=minx,miny,maxx,maxy -Out=<folder>"));
			return 1;
		}
		const FBox2d Box(FVector2d(FCString::Atod(*V[0]), FCString::Atod(*V[1])), FVector2d(FCString::Atod(*V[2]), FCString::Atod(*V[3])));
		HtsCorridorLevel::FPlan P; FString Err, Info;
		Terrain = FPaths::ConvertRelativePathToFull(Terrain);
		if (!HtsCorridorLevel::ReadPlan(Terrain, Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor trees: %s"), *Err); return 3; }
		FString Water;
		if (FParse::Value(*Params, TEXT("Water="), Water)) Water = FPaths::ConvertRelativePathToFull(Water);
		if (!HtsCorridorLevel::BuildTrees(P, Terrain, FPaths::ConvertRelativePathToFull(Tif), FPaths::ConvertRelativePathToFull(Fixtures), Box, FPaths::ConvertRelativePathToFull(OutDir), Info, Err, Water)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor trees: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor trees: %s"), *Info);
		return 0;
	}
	FHtsCommandRegistrar GCorridorTrees(TEXT("CorridorTrees"), &CorridorTreesMain);

	/** -Task=CorridorGroundShine [-Max=0..1] : only the ground's specular cap, so the calibrated tints of the corridor instance are not recomputed (CorridorMaterial would). */
	int32 CorridorGroundShineMain(const FString& Params)
	{
		float Max = -1.f;
		FParse::Value(*Params, TEXT("Max="), Max);
		FString Report, Err;
		if (!HtsCorridorMaterial::SetGroundShine(Max, Report, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor ground shine: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor ground shine: %s"), *Report);
		return 0;
	}

	FHtsCommandRegistrar GCorridorGroundShine(TEXT("CorridorGroundShine"), &CorridorGroundShineMain);
	FHtsCommandRegistrar GCorridorMaterial(TEXT("CorridorMaterial"), &CorridorMaterialMain);

	/** -Task=CorridorGrassHeights -Map= [-MaxCm=20] [-Csv=<file>] : the saved grass maps against the ground (HtsCorridorLevel::GrassHeights). Run it after every change of the ground. */
	int32 CorridorGrassHeightsMain(const FString& Params)
	{
		FString Map, Csv, Report, Err; double MaxCm = 20.0;
		if (!FParse::Value(*Params, TEXT("Map="), Map)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorGrassHeights -Map=<map> [-MaxCm=20] [-Csv=<file>]")); return 1; }
		FParse::Value(*Params, TEXT("MaxCm="), MaxCm); FParse::Value(*Params, TEXT("Csv="), Csv);
		const bool bOk = HtsCorridorLevel::GrassHeights(Map, MaxCm, Csv, Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("grass heights: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("grass heights: FAIL %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("grass heights: PASS %s"), *Map);
		return 0;
	}
	FHtsCommandRegistrar GCorridorGrassHeights(TEXT("CorridorGrassHeights"), &CorridorGrassHeightsMain);

	/** The edit-layer merge of a corridor map (HtsCorridorLevel::MergeLayers): needs rendering, so it runs in the editor. Returns 0 on PASS. */
	int32 MergeCorridorLayers(const FString& Terrain, const FString& Map)
	{
		HtsCorridorLevel::FPlan P; FString Err, Report;
		if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Terrain), Map, P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor merge: %s"), *Err); return 3; }
		const bool bOk = HtsCorridorLevel::MergeLayers(P, Report, Err);
		if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor merge: %s"), *Report);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor merge: FAIL %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor merge: PASS %s"), *P.Map);
		return 0;
	}

	/** -Task=MergeCorridorLayers -Terrain= -Map= : the same as a commandlet (needs -AllowCommandletRendering; the 32 km corridor crashed the renderer that way on 30 Oct, so the editor command is the way). */
	int32 MergeCorridorLayersMain(const FString& Params)
	{
		FString Terrain, Map;
		if (!FParse::Value(*Params, TEXT("Terrain="), Terrain) || !FParse::Value(*Params, TEXT("Map="), Map)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=MergeCorridorLayers -Terrain=<terrain.json> -Map=<map>")); return 1; }
		return MergeCorridorLayers(Terrain, Map);
	}

	FHtsCommandRegistrar GMergeCorridorLayers(TEXT("MergeCorridorLayers"), &MergeCorridorLayersMain);

	/** hts.Corridor.Lower <before terrain.json> <after terrain.json> <map> [quit] [raise] : the river beds into a built map (HtsCorridorLevel::LowerBeds); "raise": also upward (a road repair). */
	FAutoConsoleCommand GCorridorLowerCmd(TEXT("hts.Corridor.Lower"), TEXT("hts.Corridor.Lower <before terrain.json> <after terrain.json> <map> [quit] [raise]: cuts the water carve into a built corridor map, only downward without raise, saves"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			HtsCorridorLevel::FPlan Before, After; FString Err, Report;
			if (Args.Num() < 3) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: hts.Corridor.Lower <before terrain.json> <after terrain.json> <map> [quit]")); return; }
			const bool bOk = HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Args[0]), Args[2], Before, Err) && HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Args[1]), Args[2], After, Err)
				&& HtsCorridorLevel::LowerBeds(Before, After, Report, Err, Args.Contains(TEXT("raise")));
			if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor lower: %s"), *Report);
			if (bOk) { UE_LOG(LogHtsWorldGen, Log, TEXT("corridor lower: PASS %s"), *After.Map); } else { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor lower: FAIL %s"), *Err); }
			if (Args.Contains(TEXT("quit"))) FPlatformMisc::RequestExit(false, TEXT("hts.Corridor.Lower quit"));
		}));
	/** hts.Corridor.MergeLayers <terrain.json> <map> [quit] : in the editor (rendering on); "quit" closes the editor afterwards (an unattended run with -ExecCmds). */
	FAutoConsoleCommand GCorridorMergeCmd(TEXT("hts.Corridor.MergeLayers"), TEXT("hts.Corridor.MergeLayers <terrain.json> <map> [quit]: merges the corridor landscape's edit layers into the heightmap the game draws, checks it against the .r16, saves"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (Args.Num() < 2) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: hts.Corridor.MergeLayers <terrain.json> <map> [quit]")); return; }
			MergeCorridorLayers(Args[0], Args[1]);
			if (Args.Num() > 2 && Args[2].Equals(TEXT("quit"), ESearchCase::IgnoreCase)) FPlatformMisc::RequestExit(false, TEXT("hts.Corridor.MergeLayers quit"));
		}));
	/** hts.Corridor.GrassAudit <terrain.json> <map> <roads folder> <x,y;x,y ... game metres> [quit] : in the editor (the grass maps render from the material): spawns the landscape grass
	 *  around each spot as the game would and counts the instances that stand on a road surface (0 is the check; producer rule R8) and inside the bare band. */
	FAutoConsoleCommand GCorridorGrassCmd(TEXT("hts.Corridor.GrassAudit"), TEXT("hts.Corridor.GrassAudit <terrain.json> <map> <roads folder> <x:y;x:y game m (or x,y)> [quit]: the landscape grass around each spot, counted on the road surfaces (0 = PASS)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const bool bQuit = Args.Num() > 4 && Args[4].Equals(TEXT("quit"), ESearchCase::IgnoreCase);
			if (Args.Num() < 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: hts.Corridor.GrassAudit <terrain.json> <map> <roads folder> <x:y;x:y> [quit] (a colon or a comma in a pair; -ExecCmds eats commas)")); }
			else
			{
				TArray<FVector2d> Spots; TArray<FString> Parts; Args[3].ParseIntoArray(Parts, TEXT(";"));
				for (const FString& S : Parts) { TArray<FString> Xy; FString Pair = S; Pair.ReplaceInline(TEXT(":"), TEXT(",")); Pair.ParseIntoArray(Xy, TEXT(",")); if (Xy.Num() == 2) Spots.Add(FVector2d(FCString::Atod(*Xy[0]), FCString::Atod(*Xy[1]))); }   // x:y as well as x,y: the editor's -ExecCmds splits its commands on commas (look13c, 31 Oct: "no spots")
				HtsCorridorLevel::FPlan P; FString Err, Report;
				if (!HtsCorridorLevel::ReadPlan(FPaths::ConvertRelativePathToFull(Args[0]), Args[1], P, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("grass audit: %s"), *Err); }
				else
				{
					const bool bOk = HtsCorridorLevel::GrassAudit(P, FPaths::ConvertRelativePathToFull(Args[2]), Spots, Report, Err);
					if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("grass audit: %s"), *Report);
					if (bOk) { UE_LOG(LogHtsWorldGen, Log, TEXT("grass audit: PASS %s"), *P.Map); } else { UE_LOG(LogHtsWorldGen, Error, TEXT("grass audit: FAIL %s"), *Err); }
				}
			}
			if (bQuit) FPlatformMisc::RequestExit(false, TEXT("hts.Corridor.GrassAudit quit"));
		}));
	/** hts.Corridor.RebuildGrass <map> [quit] : in the editor (rendering on), the grass maps that hang off the ground or are out of date (HtsCorridorLevel::RebuildGrass), saved. */
	FAutoConsoleCommand GCorridorRebuildGrassCmd(TEXT("hts.Corridor.RebuildGrass"), TEXT("hts.Corridor.RebuildGrass <map> [quit]: draws the wrong or outdated grass maps of a corridor map again and saves them"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			FString Report, Err;
			if (Args.Num() < 1) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: hts.Corridor.RebuildGrass <map> [quit]")); return; }
			const bool bOk = HtsCorridorLevel::RebuildGrass(Args[0], Report, Err);
			if (!Report.IsEmpty()) UE_LOG(LogHtsWorldGen, Log, TEXT("rebuild grass: %s"), *Report);
			if (bOk) { UE_LOG(LogHtsWorldGen, Log, TEXT("rebuild grass: PASS %s"), *Args[0]); } else { UE_LOG(LogHtsWorldGen, Error, TEXT("rebuild grass: FAIL %s"), *Err); }
			if (Args.Contains(TEXT("quit"))) FPlatformMisc::RequestExit(false, TEXT("hts.Corridor.RebuildGrass quit"));
		}));
	/** hts.Corridor.Water <folder> <map> <square side m> [quit] : in the editor (the Water plugin's bodies need it), the rivers and lakes of CorridorBuild's water_rivers.json /
	 *  water_lakes.json as Water bodies of the corridor map (UHtsLevelTools::BuildWaterBodiesFiles: the earlier bodies go first), saved; never the Kumaon map. */
	FAutoConsoleCommand GCorridorWaterCmd(TEXT("hts.Corridor.Water"), TEXT("hts.Corridor.Water <folder of water_rivers.json + water_lakes.json> <map> <square side m> [quit]: the corridor's rivers and lakes as Water bodies, saved"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const bool bQuit = Args.Num() > 3 && Args[3].Equals(TEXT("quit"), ESearchCase::IgnoreCase);
			FString Err;
			const double Side = Args.Num() > 2 ? FCString::Atod(*Args[2]) : 0.0;
			if (Args.Num() < 3 || !(Side > 0.0)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: hts.Corridor.Water <folder> <map> <square side m> [quit]")); }
			else if (!HtsCorridorLevel::CheckMapPath(Args[1], Err) || !GEditor || !FPackageName::DoesPackageExist(Args[1])) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor water level: %s"), Err.IsEmpty() ? *FString::Printf(TEXT("map %s does not exist"), *Args[1]) : *Err); }
			else
			{
				UWorld* World = GEditor->GetEditorWorldContext().World();
				if (!World || World->GetOutermost()->GetName() != Args[1]) World = UEditorLoadingAndSavingUtils::LoadMap(Args[1]);
				if (!World || World->GetOutermost()->GetName() != Args[1]) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor water level: %s did not open"), *Args[1]); }
				else { UE_LOG(LogHtsWorldGen, Log, TEXT("corridor water level: %s"), *UHtsLevelTools::BuildWaterBodiesFiles(World, Args[0] / TEXT("water_rivers.json"), Args[0] / TEXT("water_lakes.json"), Side, Args[1])); }
			}
			if (bQuit) FPlatformMisc::RequestExit(false, TEXT("hts.Corridor.Water quit"));
		}));
	/** -Task=MeshBounds -Paths=/Game/a,/Game/b [-Repair] : every static mesh under the paths is loaded and its bounds checked (finite, not absurd, no fast-build flag left); the count of bad meshes is
	 *  the result (0 = PASS, exit 5 otherwise). -Repair clears the fast-build flag, runs a synchronous full build and saves the bad ones (head 31 Oct: 138 Kumaon cells with NaN bounds in every cook). */
	int32 MeshBoundsMain(const FString& Params)
	{
		FString PathList;
		// the whole comma-separated list: FParse::Value stops at the first comma by default (the Kumaon count of 31 Oct 04:29 read one path)
		if (!FParse::Value(*Params, TEXT("Paths="), PathList, false)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=MeshBounds -Paths=/Game/a,/Game/b [-Repair] [-NoSave] [-FreshKey] [-Inspect] [-List=<file>] [-ReportAll]")); return 1; }
		const bool bRepair = FParse::Param(*Params, TEXT("Repair"));
		const bool bInspect = FParse::Param(*Params, TEXT("Inspect"));      // every bad mesh's source geometry and render data in the log
		// -List=<file>: only the meshes named in the file (one asset path or object name per line; the 126 of the Kumaon repair, 31 Oct 2026); -ReportAll: every mesh's bounds line, not only the bad ones
		TSet<FString> Only; FString ListFile;
		if (FParse::Value(*Params, TEXT("List="), ListFile, false))
		{
			TArray<FString> Lines; FFileHelper::LoadFileToStringArray(Lines, *ListFile);
			for (FString& Ln : Lines) { Ln.TrimStartAndEndInline(); if (!Ln.IsEmpty()) { Only.Add(Ln); int32 Dot; if (Ln.FindLastChar(TEXT('/'), Dot)) Only.Add(Ln.Mid(Dot + 1)); } }
			UE_LOG(LogHtsWorldGen, Log, TEXT("mesh bounds: only the %d names of %s"), Lines.Num(), *ListFile);
		}
		const bool bReportAll = FParse::Param(*Params, TEXT("ReportAll"));
		const bool bNoSave = FParse::Param(*Params, TEXT("NoSave"));          // with -Repair: build, finish, read and report, but save nothing (a probe of what a build gives with the current DDC)
		const bool bFreshKey = FParse::Param(*Params, TEXT("FreshKey"));      // with -Repair: flip bUseFullPrecisionUVs on the source model before the build = a NEW derived-data key (perf's method, 31 Oct: the shared DDC holds poisoned results for the Kumaon cells)
		TArray<FString> Paths; PathList.ParseIntoArray(Paths, TEXT(","), true);
		FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		TArray<FAssetData> Assets;
		for (const FString& P : Paths) { TArray<FAssetData> A; ARM.Get().GetAssetsByPath(FName(*P), A, true); for (const FAssetData& D : A) if (D.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName()) Assets.Add(D); }
		int32 Bad = 0, Fast = 0, NotFinite = 0, Repaired = 0; TArray<UPackage*> ToSave;   // NotFinite: NaN / absurd bounds in the editor (the cook's NaN comes from the asynchronous build that the flag makes it take: head 31 Oct 07:20)
		for (int32 i = 0; i < Assets.Num(); ++i)
		{
			if (Only.Num() && !Only.Contains(Assets[i].AssetName.ToString()) && !Only.Contains(Assets[i].GetObjectPathString()) && !Only.Contains(Assets[i].PackageName.ToString())) continue;
			UStaticMesh* SM = Cast<UStaticMesh>(Assets[i].GetAsset());
			if (!SM) { ++Bad; UE_LOG(LogHtsWorldGen, Warning, TEXT("mesh bounds: %s did not load"), *Assets[i].GetObjectPathString()); continue; }
			const FBoxSphereBounds Bnd = SM->GetBounds();
			const bool bFinite = !Bnd.ContainsNaN() && FMath::IsFinite(Bnd.SphereRadius) && Bnd.BoxExtent.GetAbsMax() < 1.0e7 && Bnd.SphereRadius > 0.0;
			if (bReportAll) UE_LOG(LogHtsWorldGen, Log, TEXT("mesh bounds all: %s: extent %s, radius %g, fast build %d, finite %d, bytes %lld, full uv %d"), *SM->GetPathName(), *Bnd.BoxExtent.ToString(), Bnd.SphereRadius, SM->bDoFastBuild ? 1 : 0, bFinite ? 1 : 0, (long long)SM->GetResourceSizeBytes(EResourceSizeMode::EstimatedTotal), SM->GetNumSourceModels() > 0 && SM->GetSourceModel(0).BuildSettings.bUseFullPrecisionUVs ? 1 : 0);
			if (SM->bDoFastBuild) ++Fast;
			if (!bFinite) ++NotFinite;
			if (bFinite && !SM->bDoFastBuild) continue;
			++Bad;
			if (Bad <= 10) UE_LOG(LogHtsWorldGen, Log, TEXT("mesh bounds: %s: extent %s, radius %g, fast build %d"), *SM->GetPathName(), *Bnd.BoxExtent.ToString(), Bnd.SphereRadius, SM->bDoFastBuild ? 1 : 0);
			if (bInspect)
			{
				// -Inspect (31 Oct 2026, after 126 Kumaon furniture cells came out of the synchronous build with garbage bounds): the source geometry of each bad mesh, so the cause can be seen
				const FMeshDescription* MD = SM->GetMeshDescription(0);
				int32 NanVerts = 0, Denormal = 0, Verts = 0, Tris = 0, Polys = 0;
				FBox SrcBox(ForceInit);
				if (MD)
				{
					const FStaticMeshConstAttributes Attr(*MD);
					const TVertexAttributesConstRef<FVector3f> Pos = Attr.GetVertexPositions();
					auto Denorm = [](float v) { return v != 0.0f && FMath::Abs(v) < 1.0e-30f; };
					for (const FVertexID V : MD->Vertices().GetElementIDs())
					{
						++Verts;
						const FVector3f Pv = Pos[V];
						if (Pv.ContainsNaN() || !FMath::IsFinite(Pv.X) || !FMath::IsFinite(Pv.Y) || !FMath::IsFinite(Pv.Z)) ++NanVerts;
						else { if (Denorm(Pv.X) || Denorm(Pv.Y) || Denorm(Pv.Z)) ++Denormal; SrcBox += FVector(Pv); }
					}
					Tris = MD->Triangles().Num(); Polys = MD->Polygons().Num();
				}
				const FStaticMeshRenderData* RD = SM->GetRenderData();
				const int32 Lods = RD ? RD->LODResources.Num() : -1;
				const int32 RdVerts = (RD && RD->LODResources.Num()) ? RD->LODResources[0].GetNumVertices() : -1, RdTris = (RD && RD->LODResources.Num()) ? RD->LODResources[0].GetNumTriangles() : -1;
				const int32 Sections = (RD && RD->LODResources.Num()) ? RD->LODResources[0].Sections.Num() : -1;
				UE_LOG(LogHtsWorldGen, Log, TEXT("mesh inspect: %s: source %s (%d vertices, %d not finite, %d denormal, %d triangles, %d polygons, source extent %s); render data %d LODs, LOD0 %d vertices %d triangles %d sections; nanite %d; materials %d; asset extent %s"), *SM->GetPathName(),
					MD ? TEXT("present") : TEXT("MISSING"), Verts, NanVerts, Denormal, Tris, Polys, SrcBox.IsValid ? *SrcBox.GetExtent().ToString() : TEXT("none"), Lods, RdVerts, RdTris, Sections, SM->IsNaniteEnabled() ? 1 : 0, SM->GetStaticMaterials().Num(), *Bnd.BoxExtent.ToString());
			}
			if (!bRepair) continue;
			if (bFreshKey && SM->GetNumSourceModels() > 0) { FStaticMeshSourceModel& Src = SM->GetSourceModel(0); Src.BuildSettings.bUseFullPrecisionUVs = !Src.BuildSettings.bUseFullPrecisionUVs; }
			FBoxSphereBounds After;
			const bool bGood = HtsBuildStaticMeshNow(SM, After);
			if (bReportAll || bNoSave) UE_LOG(LogHtsWorldGen, Log, TEXT("mesh bounds built: %s: extent %s, radius %g, finite %d%s"), *SM->GetPathName(), *After.BoxExtent.ToString(), After.SphereRadius, bGood ? 1 : 0, bNoSave ? TEXT(" (not saved)") : TEXT(""));
			if (bGood && !bNoSave) { ++Repaired; SM->MarkPackageDirty(); ToSave.AddUnique(SM->GetOutermost()); }
			else if (bGood) ++Repaired;
			else UE_LOG(LogHtsWorldGen, Error, TEXT("mesh bounds: %s: the synchronous build still gave bounds that are not finite (extent %s)"), *SM->GetPathName(), *After.BoxExtent.ToString());
			if (ToSave.Num() >= 40) { UEditorLoadingAndSavingUtils::SavePackages(ToSave, false); ToSave.Reset(); }
		}
		if (ToSave.Num() > 0) UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);
		UE_LOG(LogHtsWorldGen, Log, TEXT("mesh bounds: %d static meshes under %s: %d bad (%d with bounds that are not finite in the editor, %d with the fast-build flag), %d repaired and saved: %s"), Assets.Num(), *PathList, Bad, NotFinite, Fast, Repaired, (Bad - Repaired) == 0 ? TEXT("PASS") : TEXT("FAIL"));
		return (Bad - Repaired) == 0 ? 0 : 5;
	}
	FHtsCommandRegistrar GMeshBounds(TEXT("MeshBounds"), &MeshBoundsMain);

	FHtsCommandRegistrar GCorridorBuild(TEXT("CorridorBuild"), &CorridorBuildMain);
}
