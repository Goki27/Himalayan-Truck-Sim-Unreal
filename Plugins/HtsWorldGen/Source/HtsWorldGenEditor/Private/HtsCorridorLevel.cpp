#include "HtsCorridorLevel.h"

#include "HtsWorldGenCore.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "PhysicsEngine/BodySetup.h"
#include "HtsCellImport.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeDataAccess.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "LandscapeStreamingProxy.h"
#include "LandscapeSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"

const TCHAR* const HtsCorridorLevel::MapFolder = TEXT("/Game/HimalayanTruckSim/Maps/Corridor/");

namespace
{
	// the Kumaon landscape's layout (HtsLevelTools ReplaceLandscape -> HtsMapBuildLibrary::CreateLandscapeFromRaw): 2 x 127-quad sections per component, 2 x 2 components per streaming proxy
	constexpr int32 LevQuadsPerSection = 127, LevSectionsPerComponent = 2, LevGridComponents = 2;
	constexpr int32 LevQuadsPerComponent = LevQuadsPerSection * LevSectionsPerComponent;
	constexpr double LevStartAboveM = 2.0;

	bool LevNumber(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double& Out)
	{
		const TSharedPtr<FJsonValue> V = O->TryGetField(Key);
		if (!V.IsValid() || V->Type != EJson::Number) return false;
		Out = V->AsNumber();
		return FMath::IsFinite(Out);
	}

	/** Terrain height (m) at a grid point: bilinear over the four vertices around it, clamped to the square. */
	double LevTerrainM(const HtsCorridorLevel::FPlan& P, const TArray<uint16>& H, double X, double Y)
	{
		const double Cf = FMath::Clamp((X - P.X0) / P.QuadM, 0.0, double(P.Verts - 1)), Rf = FMath::Clamp((P.Y0 - Y) / P.QuadM, 0.0, double(P.Verts - 1));
		const int32 C0 = FMath::Min(int32(Cf), P.Verts - 2), R0 = FMath::Min(int32(Rf), P.Verts - 2);
		const double A = Cf - C0, B = Rf - R0;
		const auto V = [&](int32 C, int32 R) { return double(H[int64(R) * P.Verts + C]); };
		const double Val = (V(C0, R0) * (1.0 - A) + V(C0 + 1, R0) * A) * (1.0 - B) + (V(C0, R0 + 1) * (1.0 - A) + V(C0 + 1, R0 + 1) * A) * B;
		return P.ActorZM + (Val - 32768.0) * P.ZScale / 12800.0;
	}

	/** Content folder of a map's one-file-per-actor packages (World Partition): a left-over folder of an earlier map of the same name would put its actors into the new map. */
	/**
	 * The RENDERED height value at a landscape vertex: the merged heightmap (not an edit layer), which the game draws. With edit layers the merge runs on the GPU; a commandlet
	 * without rendering never merges and the landscape draws flat while its collision and its layer data are right (frames of 30 Oct: roads over a blue nothing).
	 */
	bool LevRenderedHeight(ULandscapeInfo* Info, int32 Col, int32 Row, int32 Verts, uint16& Out)
	{
		if (!Info) return false;
		const int32 MaxKey = (Verts - 1) / LevQuadsPerComponent - 1;
		const FIntPoint Key(FMath::Min(Col / LevQuadsPerComponent, MaxKey), FMath::Min(Row / LevQuadsPerComponent, MaxKey));
		ULandscapeComponent* Comp = Info->XYtoComponentMap.FindRef(Key);
		if (!Comp) return false;
		FLandscapeComponentDataInterface Data(Comp, 0, /*bWorkOnEditingLayer*/ false);
		Out = Data.GetHeight(Col - Key.X * LevQuadsPerComponent, Row - Key.Y * LevQuadsPerComponent);
		return true;
	}

	/** Worst |rendered - .r16| (cm) over 5 x 5 vertices (offset by Shift), and how many had no component. */
	double LevRenderedWorstCm(ULandscapeInfo* Info, const HtsCorridorLevel::FPlan& P, const TArray<uint16>& H, int32 Shift, int32& OutSamples, int32& OutMissing)
	{
		double Worst = 0.0; OutSamples = 0; OutMissing = 0;
		for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
		{
			const int32 Col = FMath::Min(i * (P.Verts - 1) / 4 + Shift, P.Verts - 1), Row = FMath::Min(j * (P.Verts - 1) / 4 + Shift, P.Verts - 1);
			uint16 V = 0;
			++OutSamples;
			if (!LevRenderedHeight(Info, Col, Row, P.Verts, V)) { ++OutMissing; continue; }
			Worst = FMath::Max(Worst, FMath::Abs((double(V) - double(H[int64(Row) * P.Verts + Col])) * P.ZScale / 128.0));
		}
		return Worst;
	}

	FString LevExternalDir(const TCHAR* Kind, const FString& Map) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / Kind / Map.RightChop(6)); }    // "/Game/" -> Content/
}

FVector HtsCorridorLevel::FPlan::CornerCm() const { return GridToWorldCm(X0, Y0, ActorZM); }
FVector HtsCorridorLevel::FPlan::ScaleCm() const { return FVector(QuadM * 100.0, QuadM * 100.0, ZScale); }

FVector HtsCorridorLevel::GridToWorldCm(double X, double Y, double Z) { return FVector(X * 100.0, -Y * 100.0, Z * 100.0); }

double HtsCorridorLevel::GridYawDeg(double Dx, double Dy) { return FMath::RadiansToDegrees(FMath::Atan2(-Dy, Dx)); }

bool HtsCorridorLevel::CheckMapPath(const FString& Map, FString& OutError)
{
	const FString Folder(MapFolder);
	const FString Name = Map.StartsWith(Folder, ESearchCase::IgnoreCase) ? Map.RightChop(Folder.Len()) : FString();
	bool bName = !Name.IsEmpty() && Name.Len() <= 64;
	for (const TCHAR Ch : Name) bName &= (Ch < 128 && FChar::IsAlnum(Ch)) || Ch == TEXT('_');
	if (bName) return true;
	OutError = FString::Printf(TEXT("map %s: the corridor level must be one name (letters, digits, _) directly in %s; Kumaon and every other folder are refused"), *Map, MapFolder);
	return false;
}

bool HtsCorridorLevel::ReadPlan(const FString& TerrainJson, const FString& Map, FPlan& Out, FString& OutError)
{
	Out = FPlan();
	if (!CheckMapPath(Map, OutError)) return false;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *TerrainJson)) { OutError = FString::Printf(TEXT("cannot read %s"), *TerrainJson); return false; }
	TSharedPtr<FJsonObject> O;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O.IsValid()) { OutError = FString::Printf(TEXT("%s is not JSON"), *TerrainJson); return false; }
	double Verts = 0.0;
	if (!LevNumber(O, TEXT("verts"), Verts) || !LevNumber(O, TEXT("quad_m"), Out.QuadM) || !LevNumber(O, TEXT("x0_m"), Out.X0) || !LevNumber(O, TEXT("y0_m"), Out.Y0)
		|| !LevNumber(O, TEXT("actor_z_m"), Out.ActorZM) || !LevNumber(O, TEXT("z_scale"), Out.ZScale))
	{
		OutError = FString::Printf(TEXT("%s: verts, quad_m, x0_m, y0_m, actor_z_m and z_scale must all be numbers (the file of -Task=CorridorBuild)"), *TerrainJson);
		return false;
	}
	if (Verts != FMath::FloorToDouble(Verts) || Verts < LevQuadsPerComponent + 1.0 || Verts > 46340.0 || FMath::Fmod(Verts - 1.0, double(LevQuadsPerComponent)) != 0.0)
	{
		OutError = FString::Printf(TEXT("%s: verts %.0f is not %d k + 1 (255, 509, ..., 8129): the landscape is built of %d-quad components"), *TerrainJson, Verts, LevQuadsPerComponent, LevQuadsPerComponent);
		return false;
	}
	if (Out.QuadM <= 0.0 || Out.QuadM > 1000.0) { OutError = FString::Printf(TEXT("%s: quad_m %g must be above 0 and at most 1000"), *TerrainJson, Out.QuadM); return false; }
	if (Out.ZScale <= 0.0) { OutError = FString::Printf(TEXT("%s: z_scale %g must be above 0"), *TerrainJson, Out.ZScale); return false; }
	Out.Verts = int32(Verts);
	Out.R16 = FPaths::ChangeExtension(TerrainJson, TEXT("r16"));
	const int64 Want = int64(Out.Verts) * Out.Verts * 2, Got = IFileManager::Get().FileSize(*Out.R16);
	if (Got != Want)
	{
		OutError = Got < 0 ? FString::Printf(TEXT("height map %s not found"), *Out.R16) : FString::Printf(TEXT("height map %s has %lld bytes, %lld bytes are needed for %d x %d vertices"), *Out.R16, Got, Want, Out.Verts, Out.Verts);
		return false;
	}
	O->TryGetStringField(TEXT("name"), Out.Name);
	const TSharedPtr<FJsonObject>* St = nullptr;
	if (O->TryGetObjectField(TEXT("start"), St))
	{
		double Dx = 0.0, Dy = 0.0;
		if (!LevNumber(*St, TEXT("x"), Out.StartGrid.X) || !LevNumber(*St, TEXT("y"), Out.StartGrid.Y) || !LevNumber(*St, TEXT("z"), Out.StartGrid.Z) || !LevNumber(*St, TEXT("dx"), Dx) || !LevNumber(*St, TEXT("dy"), Dy) || (Dx == 0.0 && Dy == 0.0))
		{
			OutError = FString::Printf(TEXT("%s: \"start\" needs the numbers x, y, z, dx, dy (a direction that is not 0, 0)"), *TerrainJson);
			return false;
		}
		Out.bStart = true;
		Out.StartYawDeg = GridYawDeg(Dx, Dy);
	}
	Out.Map = Map;
	return true;
}

FString HtsCorridorLevel::RoadAssetFolder(const FString& Map) { return FString(TEXT("/Game/HimalayanTruckSim/Roads/Corridor/")) + FPackageName::GetShortName(Map); }

HtsCorridorRoads::FFrame HtsCorridorLevel::FrameOf(const FPlan& P)
{
	HtsCorridor::FTerrain T;
	T.Verts = P.Verts; T.QuadM = P.QuadM; T.X0 = P.X0; T.Y0 = P.Y0; T.ActorZM = P.ActorZM; T.ZScale = P.ZScale;
	return HtsCorridorRoads::MakeFrame(T);
}

bool HtsCorridorLevel::ReadRoads(const FPlan& P, const FString& RoadsDir, TUniquePtr<FHtsMeshCells>& Out, FString& OutError)
{
	Out.Reset();
	const HtsCorridorRoads::FFrame F = FrameOf(P);
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(RoadsDir / TEXT("report.json")))) { OutError = FString::Printf(TEXT("%s has no report.json (the roads folder of -Task=CorridorBuild -Roads carries its frame there)"), *RoadsDir); return false; }
	TSharedPtr<FJsonObject> O;
	const TArray<TSharedPtr<FJsonValue>>* Off = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O.IsValid() || !O->TryGetArrayField(TEXT("offset_m"), Off) || Off->Num() != 2) { OutError = FString::Printf(TEXT("%s/report.json has no offset_m [x, y]"), *RoadsDir); return false; }
	const double Ox = (*Off)[0]->AsNumber(), Oy = (*Off)[1]->AsNumber();
	if (!(FMath::Abs(Ox - F.OffX) <= 1e-3) || !(FMath::Abs(Oy - F.OffY) <= 1e-3))
	{
		OutError = FString::Printf(TEXT("the roads in %s were meshed for another square (frame offset %.3f, %.3f m; this terrain's is %.3f, %.3f m)"), *RoadsDir, Ox, Oy, F.OffX, F.OffY);
		return false;
	}
	Out = MakeUnique<FHtsMeshCells>(F.Geo);
	if (!Out->ReadHrc(RoadsDir, OutError)) { Out.Reset(); return false; }
	return true;
}

FVector HtsCorridorLevel::VertexWorldCm(const FPlan& P, int32 Col, int32 Row, uint16 V)
{
	return P.CornerCm() + FVector(Col * P.QuadM * 100.0, Row * P.QuadM * 100.0, (double(V) - 32768.0) * P.ZScale / 128.0);
}

FVector HtsCorridorLevel::StartWorldCm(const FPlan& P, const TArray<uint16>& Heights)
{
	const bool bTerrain = P.Verts >= 2 && Heights.Num() == int64(P.Verts) * P.Verts;
	const double Z = FMath::Max(P.StartGrid.Z, bTerrain ? LevTerrainM(P, Heights, P.StartGrid.X, P.StartGrid.Y) : P.StartGrid.Z) + LevStartAboveM;
	return GridToWorldCm(P.StartGrid.X, P.StartGrid.Y, Z);
}

bool HtsCorridorLevel::CreateLevel(const FPlan& P, const FString& MaterialPath, const FString& RoadsDir, bool bReplace, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	// everything is checked before the new map exists
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	TUniquePtr<FHtsMeshCells> Roads;
	if (!RoadsDir.IsEmpty() && !ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	const FString RoadDir = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(RoadAssetFolder(P.Map) + TEXT("/")));
	const FString MapFile = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(P.Map, FPackageName::GetMapPackageExtension()));
	// a World Partition map writes its default HLOD layers beside itself: <Name>_HLODLayer_Instanced / _Merged
	TArray<FString> Hlod;
	IFileManager::Get().FindFiles(Hlod, *(FPaths::GetPath(MapFile) / (FPackageName::GetShortName(P.Map) + TEXT("_HLODLayer_*.uasset"))), true, false);
	for (FString& F : Hlod) F = FPaths::GetPath(MapFile) / F;
	if (bReplace)
	{
		for (const FString& F : Hlod)
		{
			if (!IFileManager::Get().Delete(*F, false, true, true)) { OutError = FString::Printf(TEXT("replace: %s could not be deleted"), *F); return false; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: replace: deleted %s"), *F);
		}
		Hlod.Reset();
		// only what this tool made under this one name (the map path was checked: one name directly in the corridor folder)
		if (IFileManager::Get().FileExists(*MapFile)) { if (!IFileManager::Get().Delete(*MapFile, false, true, true)) { OutError = FString::Printf(TEXT("replace: %s could not be deleted"), *MapFile); return false; } UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: replace: deleted %s"), *MapFile); }
		for (const FString& Dir : { LevExternalDir(TEXT("__ExternalActors__"), P.Map), LevExternalDir(TEXT("__ExternalObjects__"), P.Map), RoadDir })
		{
			if (!IFileManager::Get().DirectoryExists(*Dir)) continue;
			if (!IFileManager::Get().DeleteDirectory(*Dir, false, true)) { OutError = FString::Printf(TEXT("replace: %s could not be deleted (open in another program?)"), *Dir); return false; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: replace: deleted %s"), *Dir);
		}
	}
	// (after a replace the file system decides: the package cache of this process still lists the deleted map; found by the replace break run, which then made no map at all)
	if ((!bReplace && FPackageName::DoesPackageExist(P.Map)) || IFileManager::Get().FileExists(*MapFile)) { OutError = FString::Printf(TEXT("map %s exists already: this tool only makes new maps (pick another -Map name, or -Replace)"), *P.Map); return false; }
	if (Hlod.Num() > 0) { OutError = FString::Printf(TEXT("%s is left over from an earlier map of that name (pick another -Map name, or -Replace)"), *Hlod[0]); return false; }
	for (const TCHAR* Kind : { TEXT("__ExternalActors__"), TEXT("__ExternalObjects__") })
	{
		const FString Dir = LevExternalDir(Kind, P.Map);
		if (IFileManager::Get().DirectoryExists(*Dir)) { OutError = FString::Printf(TEXT("%s is left over from an earlier map of that name: its actors would join the new map (remove it or pick another -Map name)"), *Dir); return false; }
	}
	if (Roads.IsValid())
	{
		TArray<FString> Left;
		IFileManager::Get().FindFilesRecursive(Left, *RoadDir, TEXT("*.uasset"), true, false);
		if (Left.Num() > 0) { OutError = FString::Printf(TEXT("%s holds %d road assets of an earlier run (pick another -Map name, or -Replace)"), *RoadDir, Left.Num()); return false; }
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	UMaterialInterface* Material = MaterialPath.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
	if (!MaterialPath.IsEmpty() && !Material) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor level: material %s not found: the landscape gets the engine default"), *MaterialPath);

	UWorld* World = GEditor->NewMap(/*bIsPartitionedWorld*/ true);
	if (!World || !World->GetWorldPartition()) { OutError = TEXT("the editor did not make a World Partition map"); return false; }

	TMap<FGuid, TArray<uint16>> HeightLayers;
	HeightLayers.Add(FGuid(), H);
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayers;
	MaterialLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
	ALandscape* Landscape = World->SpawnActor<ALandscape>(P.CornerCm(), FRotator::ZeroRotator);
	if (!Landscape) { OutError = TEXT("the landscape actor could not be spawned"); return false; }
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorRelativeScale3D(P.ScaleCm());
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((P.Verts * P.Verts) / (2048 * 2048) + 1), (uint32)2);
	Landscape->Import(FGuid::NewGuid(), 0, 0, P.Verts - 1, P.Verts - 1, LevSectionsPerComponent, LevQuadsPerSection, HeightLayers, *P.R16, MaterialLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!Info) { OutError = TEXT("no landscape info after the import"); return false; }
	Info->UpdateLayerInfoMap(Landscape);
	const FString Short = FPackageName::GetShortName(P.Map);
	Landscape->SetActorLabel(Short + TEXT("_Landscape"));
	// as Kumaon (Docs/ARTIST_GUIDE.md): edit layer 0 belongs to the pipeline, artists sculpt on the layer above
	if (Landscape->GetLayerIndex(FName(TEXT("Artist_Sculpt"))) == INDEX_NONE) Landscape->CreateLayer(FName(TEXT("Artist_Sculpt")));
	if (ULandscapeSubsystem* LS = World->GetSubsystem<ULandscapeSubsystem>()) if (LS->IsGridBased()) LS->ChangeGridSize(Info, LevGridComponents);
	// the edit layers are merged on the GPU into the heightmap the game draws (LevRenderedHeight). A run that cannot render (a -nullrhi commandlet) leaves that to MergeLayers
	// in the editor (hts.Corridor.MergeLayers); CheckLevel fails until it is done. (With -AllowCommandletRendering the merge of the 32 km landscape crashed in the renderer, 30 Oct.)
	const bool bMerge = FApp::CanEverRender();
	if (bMerge) Landscape->ForceLayersFullUpdate();
	int32 RenderSamples = 0, RenderMissing = 0;
	const double RenderWorstCm = bMerge ? LevRenderedWorstCm(Info, P, H, 0, RenderSamples, RenderMissing) : -1.0;
	if (!bMerge) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor level: the landscape's edit layers are not merged here (no rendering): the game draws it flat until hts.Corridor.MergeLayers runs in the editor"));

	FVector StartCm = FVector::ZeroVector;
	if (P.bStart)
	{
		StartCm = StartWorldCm(P, H);
		APlayerStart* Start = World->SpawnActor<APlayerStart>(StartCm, FRotator(0.0, P.StartYawDeg, 0.0));
		if (!Start) { OutError = TEXT("the player start could not be spawned"); return false; }
		Start->SetActorLabel(Short + TEXT("_RouteStart"));
	}

	// read-back: the collision heights (what a wheel stands on) at 5 x 5 vertices against the .r16, before and independent of the save
	int32 Samples = 0, Missing = 0;
	double WorstCm = 0.0;
	for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
	{
		const int32 Col = FMath::Min(i * (P.Verts - 1) / 4, P.Verts - 2), Row = FMath::Min(j * (P.Verts - 1) / 4, P.Verts - 2);
		const FVector W = VertexWorldCm(P, Col, Row, H[int64(Row) * P.Verts + Col]);
		const TOptional<float> Got = Landscape->GetHeightAtLocation(FVector(W.X, W.Y, 0.0), EHeightfieldSource::Editor);
		++Samples;
		if (!Got.IsSet()) { ++Missing; continue; }
		WorstCm = FMath::Max(WorstCm, FMath::Abs(double(Got.GetValue()) - W.Z));
	}
	int32 Proxies = 0, Components = 0;
	for (TActorIterator<ALandscapeStreamingProxy> It(World); It; ++It) { ++Proxies; Components += It->LandscapeComponents.Num(); }

	bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	// the roads go into the saved map (their actors get the map's external packages), then the map is saved again
	int32 RoadMeshes = 0, RoadActors = 0;
	if (bSaved && Roads.IsValid())
	{
		if (GEditor->GetEditorWorldContext().World() != World) { OutError = TEXT("the editor world is not the new map: no road actors are spawned"); return false; }
		const HtsCorridorRoads::FFrame F = FrameOf(P);
		FHtsImportSettings S;
		S.AssetFolder = RoadAssetFolder(P.Map);
		S.ActorFolder = TEXT("Roads_Corridor");
		S.OriginOffsetM = FVector2d(F.OffX, F.OffY);
		// the roadside furniture (HtsFurniture) travels in the road cells under its own slots: the 19:1 furniture materials
		S.SlotMaterials.Add(HtsSlots::Parapet, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Stone"));
		S.SlotMaterials.Add(HtsSlots::Concrete, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Stone"));
		S.SlotMaterials.Add(HtsSlots::Steel, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Steel"));
		S.SlotMaterials.Add(HtsSlots::Rock, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Rock"));
		RoadMeshes = FHtsCellImporter::Import(*Roads, S);
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) RoadActors += It->GetFolderPath().ToString().StartsWith(S.ActorFolder) ? 1 : 0;
		bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	}
	TArray<FString> ActorFiles;
	IFileManager::Get().FindFilesRecursive(ActorFiles, *LevExternalDir(TEXT("__ExternalActors__"), P.Map), TEXT("*.uasset"), true, false);
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);          // one height step, at least 1 cm (float precision at 2 km is 0.02 cm)
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"saved\":%s,\"actor_files\":%d,\"road_cells\":%d,\"road_meshes\":%d,\"road_actors\":%d,\"verts\":%d,\"quad_m\":%g,\"extent_m\":%.1f,\"components\":%d,\"streaming_proxies\":%d,\"material\":\"%s\",")
		TEXT("\"start_cm\":[%.1f,%.1f,%.1f],\"start_yaw_deg\":%.2f,\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"rendered\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f},\"seconds\":%.1f}"),
		*P.Map, bSaved ? TEXT("true") : TEXT("false"), ActorFiles.Num(), Roads.IsValid() ? Roads->CellCount() : 0, RoadMeshes, RoadActors, P.Verts, P.QuadM, (P.Verts - 1) * P.QuadM, Components, Proxies, Material ? *Material->GetPathName() : TEXT("none"),
		StartCm.X, StartCm.Y, StartCm.Z, P.StartYawDeg, Samples, Missing, WorstCm, TolCm, RenderSamples, RenderMissing, RenderWorstCm, FPlatformTime::Seconds() - T0);
	if (!bSaved) { OutError = TEXT("the map or one of its actor packages could not be saved (see the log)"); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("read-back: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	if (bMerge && (RenderMissing > 0 || RenderWorstCm > TolCm)) { OutError = FString::Printf(TEXT("the RENDERED heightmap (the merged edit layers) is not the terrain: %d of %d vertices missing, worst %.1f cm off: the game would draw it flat (run with -AllowCommandletRendering, not -nullrhi)"), RenderMissing, RenderSamples, RenderWorstCm); return false; }
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components in streaming proxies, %d expected"), Components, WantComponents); return false; }
	if (Roads.IsValid() && (RoadMeshes != Roads->CellCount() || RoadActors != Roads->CellCount())) { OutError = FString::Printf(TEXT("roads: %d cells, %d meshes built, %d actors placed"), Roads->CellCount(), RoadMeshes, RoadActors); return false; }
	return true;
}

bool HtsCorridorLevel::CheckLevel(const FPlan& P, const FString& RoadsDir, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *P.Map); return false; }
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	TUniquePtr<FHtsMeshCells> Roads;
	if (!RoadsDir.IsEmpty() && !ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	// the streaming proxies and the player start are spatially loaded: load them all and keep them loaded for the samples
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass(), APlayerStart::StaticClass(), AStaticMeshActor::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	ALandscape* Landscape = nullptr;
	int32 Landscapes = 0, Proxies = 0, Components = 0, Starts = 0;
	FVector StartCm = FVector::ZeroVector;
	for (TActorIterator<ALandscape> It(World); It; ++It) { ++Landscapes; Landscape = *It; }
	for (TActorIterator<ALandscapeStreamingProxy> It(World); It; ++It) { ++Proxies; Components += It->LandscapeComponents.Num(); }
	for (TActorIterator<APlayerStart> It(World); It; ++It) { ++Starts; StartCm = It->GetActorLocation(); }
	int32 Samples = 0, Missing = 0;
	double WorstCm = 0.0;
	if (Landscape)
	{
		for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
		{
			const int32 Col = FMath::Min(i * (P.Verts - 1) / 4 + 37, P.Verts - 2), Row = FMath::Min(j * (P.Verts - 1) / 4 + 53, P.Verts - 2);    // other vertices than CreateLevel's
			const FVector W = VertexWorldCm(P, Col, Row, H[int64(Row) * P.Verts + Col]);
			const TOptional<float> Got = Landscape->GetHeightAtLocation(FVector(W.X, W.Y, 0.0), EHeightfieldSource::Editor);
			++Samples;
			if (!Got.IsSet()) { ++Missing; continue; }
			WorstCm = FMath::Max(WorstCm, FMath::Abs(double(Got.GetValue()) - W.Z));
		}
	}
	// the roads: one actor per cell in the outliner folder, and the collision is the mesh: a trace onto a surface point taken from the cells lands on a road cell at that point's height
	int32 RoadActors = 0, Traces = 0, TraceMiss = 0, TraceOther = 0, TraceOff = 0, Overlaps = 0;
	double TraceWorstCm = 0.0, OverWorstCm = 0.0;
	if (Roads.IsValid())
	{
		// a map opened in a commandlet does not tick: the road meshes' triangle collision is built here (from the saved assets) and their bodies made, as a running game does on load
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			if (!It->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor"))) continue;
			UStaticMeshComponent* Comp = It->GetStaticMeshComponent();
			UStaticMesh* Mesh = Comp ? Comp->GetStaticMesh() : nullptr;
			if (!Mesh || !Mesh->GetBodySetup()) continue;
			Mesh->GetBodySetup()->CreatePhysicsMeshes();
			Comp->RecreatePhysicsState();
		}
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) RoadActors += It->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor")) ? 1 : 0;
		const HtsCorridorRoads::FFrame F = FrameOf(P);
		TArray<FIntPoint> Keys; Roads->All().GetKeys(Keys);
		Keys.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		FCollisionQueryParams Q(FName(TEXT("HtsCorridorRoadCheck")), /*bTraceComplex*/ true);
		for (const FIntPoint& K : Keys)
		{
			const FHtsMeshCells::FCell& Cell = Roads->All()[K];
			for (const auto& Sl : Cell.TrisBySlot)
			{
				const bool bSurface = Sl.Key < HtsSlots::Skirt || (Sl.Key >= HtsSlots::JunctionNH && Sl.Key <= HtsSlots::JunctionTRK);
				if (!bSurface || Sl.Value.Num() < 3) continue;
				const TArray<int32>& I = Sl.Value;
				for (int32 t : { 0, (I.Num() / 3 / 2) * 3 })                  // the first triangle and one from the middle, per surface slot and cell
				{
					const FVector3d Cg = (Cell.P[I[t]] + Cell.P[I[t + 1]] + Cell.P[I[t + 2]]) / 3.0;
					const FVector W((Cg.X + F.OffX) * 100.0, (Cg.Y + F.OffY) * 100.0, Cg.Z * 100.0);
					FHitResult Hit;
					++Traces;
					if (!World->LineTraceSingleByChannel(Hit, W + FVector(0, 0, 1.0), W - FVector(0, 0, 200.0), ECC_Visibility, Q)) { if (++TraceMiss <= 3) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: trace at (%.0f, %.0f, %.0f) cm hit nothing"), W.X, W.Y, W.Z); continue; }
					const AActor* A = Hit.GetActor();
					if (!A || !A->IsA<AStaticMeshActor>() || !A->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor"))) { if (++TraceOther <= 3) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: trace at (%.0f, %.0f, %.0f) cm hit %s at z %.0f cm"), W.X, W.Y, W.Z, A ? *A->GetActorNameOrLabel() : TEXT("nothing named"), Hit.ImpactPoint.Z); continue; }
					TraceWorstCm = FMath::Max(TraceWorstCm, FMath::Abs(Hit.ImpactPoint.Z - W.Z));
					if (FMath::Abs(Hit.ImpactPoint.Z - W.Z) > 2.0 && ++TraceOff <= 8) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: slot %s, cell %d %d, trace at (%.0f, %.0f, %.1f) cm hit %s at z %.1f cm (%+.1f cm)"), HtsSlots::Name(Sl.Key), K.X, K.Y, W.X, W.Y, W.Z, *A->GetActorNameOrLabel(), Hit.ImpactPoint.Z, Hit.ImpactPoint.Z - W.Z);
					// overlaps: another road surface over this one (a junction surface over a strip end, two strips at a joint) is reported, the collision check above is the pass / fail
					FHitResult Up;
					if (World->LineTraceSingleByChannel(Up, W + FVector(0, 0, 200.0), W - FVector(0, 0, 200.0), ECC_Visibility, Q) && Up.ImpactPoint.Z - W.Z > 2.0)
					{
						OverWorstCm = FMath::Max(OverWorstCm, Up.ImpactPoint.Z - W.Z);
						if (++Overlaps <= 8) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: overlap: slot %s at (%.0f, %.0f, %.1f) cm has %s %.1f cm above it"), HtsSlots::Name(Sl.Key), W.X, W.Y, W.Z, Up.GetActor() ? *Up.GetActor()->GetActorNameOrLabel() : TEXT("?"), Up.ImpactPoint.Z - W.Z);
					}
				}
			}
		}
	}
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);
	// the heightmap the game draws (the merged edit layers), at 25 other vertices: the collision alone passed while the game drew the corridor flat (30 Oct)
	int32 RenderSamples = 0, RenderMissing = 0;
	const double RenderWorstCm = Landscape ? LevRenderedWorstCm(Landscape->GetLandscapeInfo(), P, H, 37, RenderSamples, RenderMissing) : 1e9;
	UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level check: rendered heightmap: %d samples, %d missing, worst %.3f cm (tolerance %.3f cm)"), RenderSamples, RenderMissing, RenderWorstCm, TolCm);
	const FVector WantStart = P.bStart ? StartWorldCm(P, H) : FVector::ZeroVector;
	const double StartOffCm = P.bStart ? (StartCm - WantStart).Size() : 0.0;
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"landscapes\":%d,\"streaming_proxies\":%d,\"components\":%d,\"player_starts\":%d,\"start_off_cm\":%.2f,\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"roads\":{\"cells\":%d,\"actors\":%d,\"traces\":%d,\"missed\":%d,\"hit_other\":%d,\"off_over_2cm\":%d,\"worst_cm\":%.3f,\"overlaps\":%d,\"overlap_worst_cm\":%.1f},\"seconds\":%.1f}"),
		*P.Map, Landscapes, Proxies, Components, Starts, StartOffCm, Samples, Missing, WorstCm, TolCm, Roads.IsValid() ? Roads->CellCount() : 0, RoadActors, Traces, TraceMiss, TraceOther, TraceOff, TraceWorstCm, Overlaps, OverWorstCm, FPlatformTime::Seconds() - T0);
	if (Landscapes != 1) { OutError = FString::Printf(TEXT("%d landscapes in the map, 1 expected"), Landscapes); return false; }
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components loaded, %d expected"), Components, WantComponents); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("after reload: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	if (RenderMissing > 0 || RenderWorstCm > TolCm) { OutError = FString::Printf(TEXT("after reload: the RENDERED heightmap is not the terrain (%d of %d missing, worst %.1f cm): the game draws it flat"), RenderMissing, RenderSamples, RenderWorstCm); return false; }
	if (P.bStart && (Starts != 1 || StartOffCm > 1.0)) { OutError = FString::Printf(TEXT("%d player starts, %.1f cm from the planned spot"), Starts, StartOffCm); return false; }
	if (Roads.IsValid() && RoadActors != Roads->CellCount()) { OutError = FString::Printf(TEXT("%d road actors for %d cells"), RoadActors, Roads->CellCount()); return false; }
	if (Roads.IsValid() && (Traces == 0 || TraceMiss > 0 || TraceOther > 0 || TraceWorstCm > 2.0)) { OutError = FString::Printf(TEXT("road collision: %d traces, %d missed, %d hit something else first, worst %.2f cm off the mesh (2 cm)"), Traces, TraceMiss, TraceOther, TraceWorstCm); return false; }
	return true;
}

bool HtsCorridorLevel::MergeLayers(const FPlan& P, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (!FApp::CanEverRender()) { OutError = TEXT("this run cannot render: the edit layers are merged on the GPU (run hts.Corridor.MergeLayers in the editor)"); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *P.Map); return false; }
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World || World->GetOutermost()->GetName() != P.Map) World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);       // only this one map is opened (never Kumaon: CheckMapPath)
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	ALandscape* Landscape = nullptr; int32 Landscapes = 0;
	for (TActorIterator<ALandscape> It(World); It; ++It) { ++Landscapes; Landscape = *It; }
	if (Landscapes != 1 || !Landscape) { OutError = FString::Printf(TEXT("%d landscapes in %s, 1 expected"), Landscapes, *P.Map); return false; }
	int32 S0 = 0, M0 = 0;
	const double Before = LevRenderedWorstCm(Landscape->GetLandscapeInfo(), P, H, 11, S0, M0);
	Landscape->ForceLayersFullUpdate();
	int32 S1 = 0, M1 = 0;
	const double After = LevRenderedWorstCm(Landscape->GetLandscapeInfo(), P, H, 11, S1, M1);
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);
	// the merge rewrites the heightmap textures without marking anything dirty (a "save dirty" saved 0 packages and the reload was flat again): every proxy's own package
	// (World Partition: one per streaming proxy) is marked and saved explicitly
	TArray<UPackage*> Pkgs;
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It) { It->MarkPackageDirty(); Pkgs.AddUnique(It->GetPackage()); }
	const bool bSaved = Pkgs.Num() > 0 && UEditorLoadingAndSavingUtils::SavePackages(Pkgs, false);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"rendered_before\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f},\"rendered_after\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f},\"tol_cm\":%.3f,\"saved\":%s,\"packages\":%d,\"seconds\":%.1f}"),
		*P.Map, S0, M0, Before, S1, M1, After, TolCm, bSaved ? TEXT("true") : TEXT("false"), Pkgs.Num(), FPlatformTime::Seconds() - T0);
	if (M1 > 0 || After > TolCm) { OutError = FString::Printf(TEXT("after the merge the rendered heightmap is still not the terrain (%d missing, worst %.1f cm)"), M1, After); return false; }
	if (!bSaved) { OutError = TEXT("saving failed (see the log)"); return false; }
	return true;
}
