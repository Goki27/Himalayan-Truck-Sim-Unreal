// The roadside stage in the editor (HtsRoadside.h is the plain-C++ core; Docs/ROADSIDE_PLACEMENT.md):
//   -Task=Roadside         places the roadside kit along a lane graph v2 and writes the instance, manifest and km-stone files
//   -Task=RoadsideLevel    spawns those instances into a corridor map (instanced meshes per 256 m cell, collision on, pitch kept)
//   -Task=CheckRoadsideLevel opens the saved map again and checks the instances against the file
#include "HtsCorridorLevel.h"
#include "HtsRoadside.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"

#include "Algo/BinarySearch.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "FileHelpers.h"   // UEditorLoadingAndSavingUtils
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"

namespace
{
	const TCHAR* const RoadsideFolder = TEXT("Roadside_Corridor");

	std::string RsUtf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

	/** The region button's tiles (road's REGION_BUTTON_DESIGN.md): -Folder=T_<i>_<j>/Roadside_Corridor puts a tile's pieces in its own folder and -Offset=x,y (game metres) moves them in the
	 *  region map; a run replaces and checks only its own folder. The corridor run (no -Folder) leaves the tiles' T_ folders alone. */
	struct FRsTarget
	{
		FString Folder = RoadsideFolder; FVector Off = FVector::ZeroVector;
		bool bTile() const { return Folder != RoadsideFolder; }
		bool Read(const FString& Params, FString& Error)
		{
			FParse::Value(*Params, TEXT("Folder="), Folder, false);
			FString O;
			if (FParse::Value(*Params, TEXT("Offset="), O, false))
			{
				FString X, Y;
				if (!O.Split(TEXT(","), &X, &Y) || !X.IsNumeric() || !Y.IsNumeric()) { Error = TEXT("-Offset=<x>,<y> takes two numbers in game metres, got ") + O; return false; }
				Off = FVector(FCString::Atod(*X), FCString::Atod(*Y), 0.0) * 100.0;
			}
			if (Folder.IsEmpty() || Folder.StartsWith(TEXT("/")) || Folder.Contains(TEXT(".."))) { Error = TEXT("-Folder= must be an outliner folder such as T_1_0/Roadside_Corridor, got ") + Folder; return false; }
			return true;
		}
		/** An actor of this run: in its folder; a corridor run also takes kit actors outside every tile folder (an earlier run before the folders existed). */
		bool Mine(AActor* A, bool bKitMesh) const
		{
			const FString P = A->GetFolderPath().ToString();
			if (bTile()) return P == Folder;
			return P.StartsWith(RoadsideFolder) || (bKitMesh && !P.StartsWith(TEXT("T_")));
		}
	};

	/** -Task=Roadside -Graph=<graph_v2.json> -Terrain=<terrain.json> -Kit=<roadside_kit_manifest.json> -Standards=<folder> -Chainage=<folder> -Out=<folder> [-Corridor=<corridor.json>] [-Country=IN]
	 *  [-Verge=2.2] [-Seed=1] : the placement and its audit. Exit 0 when the audit finds nothing. */
	int32 RoadsideMain(const FString& Params)
	{
		FString GraphFile, TerrainFile, KitFile, StdDir, ChainDir, OutDir, CorridorFile, Country = TEXT("IN");
		if (!FParse::Value(*Params, TEXT("Graph="), GraphFile) || !FParse::Value(*Params, TEXT("Terrain="), TerrainFile) || !FParse::Value(*Params, TEXT("Kit="), KitFile)
			|| !FParse::Value(*Params, TEXT("Standards="), StdDir) || !FParse::Value(*Params, TEXT("Chainage="), ChainDir) || !FParse::Value(*Params, TEXT("Out="), OutDir))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=Roadside -Graph= -Terrain= -Kit= -Standards= -Chainage= -Out= [-Corridor=] [-Country=IN] [-Verge=2.2] [-Seed=1] [-Density=as_built|code] [-Surfaces=<roads/surfaces.json>] [-Skip=P1,P2,P3|none] [-Seat=<m>] [-Pois=<pois.json>;<places.json>] [-SignsRoot=<project> -SignsOsm=<osm folder>] [-Tile [-Halo=2000]] [-Gantries=<folder>] [-ParapetPaint=BW]"));
			return 1;
		}
		FParse::Value(*Params, TEXT("Corridor="), CorridorFile);
		FString SurfacesFile; FParse::Value(*Params, TEXT("Surfaces="), SurfacesFile);   // roads/surfaces.json of the corridor build (else the junction discs)
		FParse::Value(*Params, TEXT("Country="), Country);
		auto Full = [](const FString& P) { return P.IsEmpty() ? std::string() : RsUtf8(FPaths::ConvertRelativePathToFull(P)); };
		HtsRoadside::RunArgs A;
		A.Graph = Full(GraphFile); A.Corridor = Full(CorridorFile); A.Surfaces = Full(SurfacesFile); A.Terrain = Full(TerrainFile); A.Kit = Full(KitFile); A.Standards = Full(StdDir); A.Chainage = Full(ChainDir); A.Out = Full(OutDir);
		A.Opt.DefaultCountry = RsUtf8(Country);
		FParse::Value(*Params, TEXT("Verge="), A.Opt.VergeM);
		int32 Seed = 1; FParse::Value(*Params, TEXT("Seed="), Seed); A.Opt.Seed = static_cast<uint32_t>(Seed);
		FString Density; if (FParse::Value(*Params, TEXT("Density="), Density)) A.Opt.Density = RsUtf8(Density);   // as_built (default) or code
		// road R5: the road generator builds the parapets, W-beam and guard stones: P1-P3 left out unless -Skip= says otherwise ("none" or a list)
		A.Opt.SkipRules = { "P1", "P2", "P3" };
		FString SkipList;
		if (FParse::Value(*Params, TEXT("Skip="), SkipList, false))
		{
			A.Opt.SkipRules.clear();
			TArray<FString> Ids; SkipList.ParseIntoArray(Ids, TEXT(","));
			for (const FString& Id : Ids) if (Id != TEXT("none")) A.Opt.SkipRules.insert(RsUtf8(Id));
		}
		// -Seat=<m>: the road surface = the carved ground under the centre line + the seat (road R5: the graph's z sits above the built surface)
		FParse::Value(*Params, TEXT("Seat="), A.SeatM);
		A.bTile = FParse::Param(*Params, TEXT("Tile"));   // the graph's folder is a region tile t_<i>_<j> (road's REGION_BUTTON_DESIGN.md): its neighbours' roads joined, its own square written
		FParse::Value(*Params, TEXT("Halo="), A.HaloM);
		FString GantryDir; if (FParse::Value(*Params, TEXT("Gantries="), GantryDir)) A.Gantries = Full(GantryDir);   // G2: the folder of real gantry files
		FString Paint; if (FParse::Value(*Params, TEXT("ParapetPaint="), Paint)) A.Opt.ParapetPaint = RsUtf8(Paint);   // BW: white-black parapet blocks (visual review 31 Oct)
		// G1: the sign stage's direction / town boards and route shields too (HtsSigns on the corridor at 1:1, into <Out>/signs)
		FString SignsRoot, SignsOsm;
		if (FParse::Value(*Params, TEXT("SignsRoot="), SignsRoot)) { A.SignsRoot = Full(SignsRoot); if (FParse::Value(*Params, TEXT("SignsOsm="), SignsOsm)) A.SignsOsm = Full(SignsOsm); }
		// OSM points of interest (bus stops, villages, places of worship): -Pois=<pois.json>;<places.json>
		FString PoiList;
		if (FParse::Value(*Params, TEXT("Pois="), PoiList, false))
		{
			TArray<FString> Parts; PoiList.ParseIntoArray(Parts, TEXT(";"), true);
			for (const FString& F : Parts) A.Pois.push_back(Full(F));
		}
		const double T0 = FPlatformTime::Seconds();
		HtsRoadside::RunOut O;
		if (!HtsRoadside::RunFiles(A, O)) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside: %s"), UTF8_TO_TCHAR(O.Error.c_str())); return 3; }
		for (const std::string& L : O.Log) UE_LOG(LogHtsWorldGen, Log, TEXT("roadside: %s"), UTF8_TO_TCHAR(L.c_str()));
		for (const auto& [K, V] : O.R.Count) UE_LOG(LogHtsWorldGen, Log, TEXT("roadside: rule %s: %d pieces"), UTF8_TO_TCHAR(K.c_str()), V);
		for (size_t i = 0; i < O.Fails.size() && i < 20; ++i) UE_LOG(LogHtsWorldGen, Error, TEXT("roadside audit: %s"), UTF8_TO_TCHAR(O.Fails[i].c_str()));
		UE_LOG(LogHtsWorldGen, Log, TEXT("roadside: %d pieces, %d skipped, audit %d failed, %.1f s"), static_cast<int32>(O.R.P.size()), static_cast<int32>(O.R.Skips.size()), static_cast<int32>(O.Fails.size()), FPlatformTime::Seconds() - T0);
		return O.Fails.empty() ? 0 : 5;
	}

	/** roadside_instances.json: mesh -> rows [x, y, z, yaw, sx, sy, sz, pitch] in game metres. */
	bool ReadInstances(const FString& File, TMap<FString, TArray<FTransform>>& Out, int32& Rows, FString& Error, const FVector& Off = FVector::ZeroVector)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File)) { Error = TEXT("cannot read ") + File; return false; }
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { Error = File + TEXT(" is not a JSON object"); return false; }
		Rows = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : Root->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (!KV.Value->TryGetArray(List)) { Error = KV.Key + TEXT(": not a list"); return false; }
			TArray<FTransform>& T = Out.FindOrAdd(KV.Key);
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (!V->TryGetArray(A) || A->Num() < 7) { Error = KV.Key + TEXT(": a row with fewer than 7 numbers"); return false; }
				double N[8] = { 0, 0, 0, 0, 1, 1, 1, 0 };
				for (int32 k = 0; k < FMath::Min(A->Num(), 8); ++k) N[k] = (*A)[k]->AsNumber();
				for (double X : N) if (!FMath::IsFinite(X)) { Error = KV.Key + TEXT(": a number that is not finite"); return false; }
				T.Add(FTransform(FRotator(N[7], N[3], 0.0), FVector(N[0], N[1], N[2]) * 100.0 + Off, FVector(N[4], N[5], N[6])));
				++Rows;
			}
		}
		return true;
	}

	UStaticMesh* RsMesh(const FString& Name, const FString& MeshFolder, const FString& StoneFolder)
	{
		TArray<FString> Dirs; Dirs.Add(StoneFolder);
		TArray<FString> List; MeshFolder.ParseIntoArray(List, TEXT(";"), true); Dirs.Append(List);   // -MeshFolder=a;b: the roadside kit, then the sign stage's (G1)
		for (const FString& Dir : Dirs)
		{
			if (Dir.IsEmpty()) continue;
			const FString Path = Dir / Name + TEXT(".") + Name;
			if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) return M;
		}
		return nullptr;
	}

	UWorld* RsOpen(const FString& Map, FWorldPartitionHelpers::FForEachActorWithLoadingResult* Keep, FString& Error)   // Keep: the loaded actors stay loaded while the caller holds it
	{
		if (!HtsCorridorLevel::CheckMapPath(Map, Error)) return nullptr;   // only maps in the corridor folder: Kumaon is never opened
		UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(Map);
		if (!World || World->GetOutermost()->GetName() != Map || !World->GetWorldPartition()) { Error = Map + TEXT(" did not open as a World Partition map"); return nullptr; }
		if (Keep)
		{
			FWorldPartitionHelpers::FForEachActorWithLoadingParams P;
			P.bKeepReferences = true;
			P.ActorClasses = { AActor::StaticClass() };   // the default loaded too few (10 actors: no cell actor), as CheckLevel names its classes
			TMap<FString, int32> ByClass;
			FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [&ByClass](const FWorldPartitionActorDescInstance* D) { ++ByClass.FindOrAdd(D->GetActorNativeClass() ? D->GetActorNativeClass()->GetName() : FString(TEXT("?"))); return true; }, P, *Keep);
			FString Classes; for (const TPair<FString, int32>& C : ByClass) Classes += FString::Printf(TEXT("%s %d; "), *C.Key, C.Value);
			UE_LOG(LogHtsWorldGen, Log, TEXT("roadside: actor descriptors visited by class: %s"), *Classes);
		}
		return World;
	}

	/** -Task=RoadsideLevel -Map=/Game/HimalayanTruckSim/Maps/Corridor/<Name> -Instances=<roadside_instances.json> [-MeshFolder=/Game/HimalayanTruckSim/Roads/Accessories]
	 *  [-StoneFolder=<lettered km stones>] [-CellM=256] [-Folder=T_<i>_<j>/Roadside_Corridor -Offset=<x>,<y>] : one actor per cell (outliner folder Roadside_Corridor) holding one instanced-mesh component per piece, collision on (the barriers stop
	 *  a truck), replacing what an earlier run put there; saves the map. Every mesh must exist before anything is changed. */
	int32 RoadsideLevelMain(const FString& Params)
	{
		FString Map, File, MeshFolder = TEXT("/Game/HimalayanTruckSim/Roads/Accessories"), StoneFolder;
		double CellM = 256.0;
		if (!FParse::Value(*Params, TEXT("Map="), Map) || !FParse::Value(*Params, TEXT("Instances="), File)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=RoadsideLevel -Map= -Instances= [-MeshFolder=] [-StoneFolder=] [-CellM=256]")); return 1; }
		FParse::Value(*Params, TEXT("MeshFolder="), MeshFolder); FParse::Value(*Params, TEXT("StoneFolder="), StoneFolder); FParse::Value(*Params, TEXT("CellM="), CellM);
		TMap<FString, TArray<FTransform>> ByMesh; int32 Rows = 0; FString Err;
		FRsTarget Tg; if (!Tg.Read(Params, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside level: %s"), *Err); return 1; }
		if (!ReadInstances(FPaths::ConvertRelativePathToFull(File), ByMesh, Rows, Err, Tg.Off)) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside level: %s"), *Err); return 3; }
		FWorldPartitionHelpers::FForEachActorWithLoadingResult Keep;
		UWorld* World = RsOpen(Map, &Keep, Err);
		if (!World) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside level: %s"), *Err); return 3; }
		TMap<FString, UStaticMesh*> Meshes; TArray<FString> Missing;
		for (const TPair<FString, TArray<FTransform>>& M : ByMesh) { UStaticMesh* Sm = RsMesh(M.Key, MeshFolder, StoneFolder); if (Sm) Meshes.Add(M.Key, Sm); else Missing.Add(M.Key); }
		if (Missing.Num()) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside level: %d meshes are not imported (nothing changed): %s"), Missing.Num(), *FString::Join(Missing, TEXT(", "))); return 4; }

		// the cell actors of an earlier run: destroyed, and their external actor files deleted after the save (a destroyed actor's file stayed on disk: every piece was there twice)
		TArray<AActor*> Old; TArray<FString> OldFiles;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UHierarchicalInstancedStaticMeshComponent*> Hs; It->GetComponents(Hs);
			bool bKit = false;
			for (UHierarchicalInstancedStaticMeshComponent* H : Hs) bKit |= H->GetStaticMesh() && H->GetStaticMesh()->GetName().StartsWith(TEXT("SM_HTS_Rd_"));
			if (!Tg.Mine(*It, bKit)) continue;
			Old.Add(*It);
			if (UPackage* Ext = It->GetExternalPackage()) OldFiles.Add(FPackageName::LongPackageNameToFilename(Ext->GetName(), FPackageName::GetAssetPackageExtension()));
		}
		for (AActor* A : Old) World->EditorDestroyActor(A, true);

		const double CellCm = CellM * 100.0;
		TMap<FIntPoint, TMap<FString, TArray<FTransform>>> Cells;
		for (const TPair<FString, TArray<FTransform>>& M : ByMesh)
			for (const FTransform& T : M.Value) Cells.FindOrAdd(FIntPoint(FMath::FloorToInt(T.GetLocation().X / CellCm), FMath::FloorToInt(T.GetLocation().Y / CellCm))).FindOrAdd(M.Key).Add(T);
		int32 Spawned = 0, Actors = 0;
		for (TPair<FIntPoint, TMap<FString, TArray<FTransform>>>& Cell : Cells)
		{
			double Zs = 0; int32 Nz = 0;
			for (const auto& M : Cell.Value) for (const FTransform& T : M.Value) { Zs += T.GetLocation().Z; ++Nz; }
			const FVector Centre((Cell.Key.X + 0.5) * CellCm, (Cell.Key.Y + 0.5) * CellCm, Nz ? Zs / Nz : 0.0);
			AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Centre));
			if (!Actor) continue;
			USceneComponent* Anchor = NewObject<USceneComponent>(Actor, TEXT("Anchor"));
			Actor->SetRootComponent(Anchor);
			Anchor->SetMobility(EComponentMobility::Static);
			Anchor->RegisterComponent();
			Actor->AddInstanceComponent(Anchor);
			Actor->SetActorLocation(Centre);
			for (TPair<FString, TArray<FTransform>>& M : Cell.Value)
			{
				UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, *(M.Key + TEXT("_Instances")));
				H->SetupAttachment(Anchor);
				H->SetMobility(EComponentMobility::Static);
				H->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				H->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
				H->RegisterComponent();
				Actor->AddInstanceComponent(H);
				H->SetStaticMesh(Meshes[M.Key]);
				Spawned += H->AddInstances(M.Value, true, true).Num();
			}
			Actor->SetFolderPath(FName(*Tg.Folder));
			Actor->SetActorLabel(Tg.bTile() ? FString::Printf(TEXT("Roadside_%s_%d_%d"), *Tg.Folder.Replace(TEXT("/"), TEXT("_")), Cell.Key.X, Cell.Key.Y) : FString::Printf(TEXT("Roadside_%d_%d"), Cell.Key.X, Cell.Key.Y));
			++Actors;
		}
		if (Spawned != Rows) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside level: %d of %d instances spawned; not saved"), Spawned, Rows); return 5; }
		const bool bSaved = UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
		int32 Deleted = 0;
		for (const FString& F : OldFiles) if (IFileManager::Get().FileExists(*F) && IFileManager::Get().Delete(*F, false, true, true)) ++Deleted;
		UE_LOG(LogHtsWorldGen, Log, TEXT("roadside level: %d instances of %d meshes in %d cell actors (%d old actors removed, %d of their files deleted), saved %s"), Spawned, ByMesh.Num(), Actors, Old.Num(), Deleted, bSaved ? TEXT("yes") : TEXT("NO"));
		return bSaved ? 0 : 6;
	}

	/** -Task=CheckRoadsideLevel -Map= -Instances= [-Kit=<roadside_kit_manifest.json>] : opens the saved map again: instance count per mesh equals the file, each instance where the file puts
	 *  it (1 cm), every roadside component blocks, and every mesh has collision geometry unless the kit builds it without (collision_boxes 0). Changes nothing. */
	int32 CheckRoadsideLevelMain(const FString& Params)
	{
		FString Map, File;
		if (!FParse::Value(*Params, TEXT("Map="), Map) || !FParse::Value(*Params, TEXT("Instances="), File)) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CheckRoadsideLevel -Map= -Instances= [-Folder=T_<i>_<j>/Roadside_Corridor -Offset=<x>,<y>]")); return 1; }
		TMap<FString, TArray<FTransform>> ByMesh; int32 Rows = 0; FString Err;
		FRsTarget Tg; if (!Tg.Read(Params, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: %s"), *Err); return 1; }
		if (!ReadInstances(FPaths::ConvertRelativePathToFull(File), ByMesh, Rows, Err, Tg.Off)) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: %s"), *Err); return 3; }
		FWorldPartitionHelpers::FForEachActorWithLoadingResult Keep;
		UWorld* World = RsOpen(Map, &Keep, Err);
		if (!World) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: %s"), *Err); return 3; }
		TMap<FString, TArray<FTransform>> Got;
		int32 Actors = 0;
		int32 AllActors = 0;
		TSet<FString> Folders;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			++AllActors;
			// the roadside cell actors: instanced components of kit pieces (the folder is shown too, but is not what identifies them)
			TArray<UHierarchicalInstancedStaticMeshComponent*> Hs; It->GetComponents(Hs);
			bool bMine = false;
			for (UHierarchicalInstancedStaticMeshComponent* H : Hs) if (H->GetStaticMesh() && H->GetStaticMesh()->GetName().StartsWith(TEXT("SM_HTS_Rd_"))) bMine = true;
			if (!bMine || !Tg.Mine(*It, true)) continue;   // a tile run: its own folder; the corridor run: not the tiles' folders
			++Actors; Folders.Add(It->GetFolderPath().ToString());
			for (UHierarchicalInstancedStaticMeshComponent* H : Hs)
			{
				const FString Name = H->GetStaticMesh() ? H->GetStaticMesh()->GetName() : FString();
				for (int32 i = 0; i < H->GetInstanceCount(); ++i) { FTransform T; H->GetInstanceTransform(i, T, true); Got.FindOrAdd(Name).Add(T); }
			}
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("roadside check: %d actors loaded, %d hold roadside pieces, folders: %s"), AllActors, Actors, *FString::Join(Folders.Array(), TEXT(", ")));
		int32 Failed = 0, Checked = 0;
		for (const TPair<FString, TArray<FTransform>>& M : ByMesh)
		{
			const TArray<FTransform>* G = Got.Find(M.Key);
			const int32 N = G ? G->Num() : 0;
			if (N != M.Value.Num()) { ++Failed; UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: %s: %d in the map, %d in the file"), *M.Key, N, M.Value.Num()); continue; }
			// every file instance has a map instance within 1 cm
			TArray<FVector> A, B;
			for (const FTransform& T : M.Value) A.Add(T.GetLocation());
			for (const FTransform& T : *G) B.Add(T.GetLocation());
			// matched in 3D, each map instance once, searched in the 1 cm x window: pairing two sorted lists mis-paired a board's letters stacked at one x, y
			// (the "k" of "km" on every line; main run 31 Oct: 3 false fails)
			auto ByX = [](const FVector& L, const FVector& R) { return L.X < R.X; };
			A.Sort(ByX); B.Sort(ByX);
			TArray<bool> Used; Used.SetNumZeroed(B.Num());
			for (const FVector& P : A)
			{
				int32 j = Algo::LowerBound(B, FVector(P.X - 1.0, 0.0, 0.0), ByX);
				bool bHit = false;
				for (; j < B.Num() && B[j].X <= P.X + 1.0; ++j) if (!Used[j] && FVector::Dist(P, B[j]) <= 1.0) { Used[j] = bHit = true; break; }
				if (bHit) ++Checked;   // "placed as in the file" counts the matched ones
				else { ++Failed; UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: %s at %s has no map instance within 1 cm"), *M.Key, *P.ToString()); break; }
			}
		}
		// collision: every roadside component blocks (a barrier must stop a truck) and every mesh has collision geometry. The live trace test runs in the editor (frames script):
		// a commandlet never ticks, and its traces reached 3 of 43 stones' instance bodies
		// meshes the kit builds without collision on purpose (sign plates share their post's, the hill drain lies below the ground, the parapet-top delineator): collision_boxes 0 in the kit manifest
		TSet<FString> NoCollisionByDesign;
		FString KitFile;
		if (FParse::Value(*Params, TEXT("Kit="), KitFile))
		{
			FString KitText; TSharedPtr<FJsonObject> Kit;
			if (!FFileHelper::LoadFileToString(KitText, *KitFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(KitText), Kit) || !Kit.IsValid() || !Kit->HasField(TEXT("pieces"))) { UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: cannot read the kit manifest %s"), *KitFile); return 3; }
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pc : Kit->GetObjectField(TEXT("pieces"))->Values)
				if (Pc.Value->AsObject()->GetIntegerField(TEXT("collision_boxes")) == 0) NoCollisionByDesign.Add(Pc.Key);
		}
		int32 Comps = 0, CompsBad = 0; TSet<FString> NoGeom;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (!Tg.Mine(*It, true)) continue;
			TArray<UHierarchicalInstancedStaticMeshComponent*> Hs; It->GetComponents(Hs);
			for (UHierarchicalInstancedStaticMeshComponent* H : Hs)
			{
				if (!H->GetStaticMesh() || !H->GetStaticMesh()->GetName().StartsWith(TEXT("SM_HTS_Rd_"))) continue;
				++Comps;
				if (H->GetCollisionEnabled() != ECollisionEnabled::QueryAndPhysics || H->GetCollisionProfileName() != UCollisionProfile::BlockAll_ProfileName) ++CompsBad;
				const UBodySetup* Bs = H->GetStaticMesh()->GetBodySetup();
				const FString Mn = H->GetStaticMesh()->GetName();
				const bool bBoardPart = Mn.StartsWith(TEXT("SM_HTS_Sign")) && !Mn.StartsWith(TEXT("SM_HTS_SignKit_Frame")) && !Mn.StartsWith(TEXT("SM_HTS_SignKit_Shield"));   // G1: letters, arrows, words on a board
				if ((!Bs || Bs->AggGeom.GetElementCount() == 0) && !NoCollisionByDesign.Contains(Mn) && !bBoardPart) NoGeom.Add(Mn);
			}
		}
		if (CompsBad) { ++Failed; UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: %d of %d components do not block"), CompsBad, Comps); }
		if (NoGeom.Num()) { ++Failed; UE_LOG(LogHtsWorldGen, Error, TEXT("roadside check: meshes without collision geometry: %s"), *FString::Join(NoGeom.Array(), TEXT(", "))); }
		UE_LOG(LogHtsWorldGen, Log, TEXT("roadside check: %d actors, %d meshes, %d of %d instances placed as in the file, %d components block (%d do not), %d meshes without collision; %d failed"), Actors, ByMesh.Num(), Checked, Rows, Comps - CompsBad, CompsBad, NoGeom.Num(), Failed);
		return Failed ? 5 : 0;
	}

	FHtsCommandRegistrar GRoadside(TEXT("Roadside"), &RoadsideMain);
	FHtsCommandRegistrar GRoadsideLevel(TEXT("RoadsideLevel"), &RoadsideLevelMain);
	FHtsCommandRegistrar GCheckRoadsideLevel(TEXT("CheckRoadsideLevel"), &CheckRoadsideLevelMain);
}
