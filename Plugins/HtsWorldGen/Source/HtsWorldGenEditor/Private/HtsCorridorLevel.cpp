#include "HtsCorridorLevel.h"

#include "HtsWorldGenCore.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Landscape.h"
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

bool HtsCorridorLevel::CreateLevel(const FPlan& P, const FString& MaterialPath, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	// everything is checked before the new map exists
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s exists already: this tool only makes new maps (pick another -Map name, or delete that map in the editor)"), *P.Map); return false; }
	for (const TCHAR* Kind : { TEXT("__ExternalActors__"), TEXT("__ExternalObjects__") })
	{
		const FString Dir = LevExternalDir(Kind, P.Map);
		if (IFileManager::Get().DirectoryExists(*Dir)) { OutError = FString::Printf(TEXT("%s is left over from an earlier map of that name: its actors would join the new map (remove it or pick another -Map name)"), *Dir); return false; }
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

	const bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	TArray<FString> ActorFiles;
	IFileManager::Get().FindFilesRecursive(ActorFiles, *LevExternalDir(TEXT("__ExternalActors__"), P.Map), TEXT("*.uasset"), true, false);
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);          // one height step, at least 1 cm (float precision at 2 km is 0.02 cm)
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"saved\":%s,\"actor_files\":%d,\"verts\":%d,\"quad_m\":%g,\"extent_m\":%.1f,\"components\":%d,\"streaming_proxies\":%d,\"material\":\"%s\",")
		TEXT("\"start_cm\":[%.1f,%.1f,%.1f],\"start_yaw_deg\":%.2f,\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"seconds\":%.1f}"),
		*P.Map, bSaved ? TEXT("true") : TEXT("false"), ActorFiles.Num(), P.Verts, P.QuadM, (P.Verts - 1) * P.QuadM, Components, Proxies, Material ? *Material->GetPathName() : TEXT("none"),
		StartCm.X, StartCm.Y, StartCm.Z, P.StartYawDeg, Samples, Missing, WorstCm, TolCm, FPlatformTime::Seconds() - T0);
	if (!bSaved) { OutError = TEXT("the map or one of its actor packages could not be saved (see the log)"); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("read-back: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components in streaming proxies, %d expected"), Components, WantComponents); return false; }
	return true;
}

bool HtsCorridorLevel::CheckLevel(const FPlan& P, FString& OutReport, FString& OutError)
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
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	// the streaming proxies and the player start are spatially loaded: load them all and keep them loaded for the samples
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass(), APlayerStart::StaticClass() };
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
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);
	const FVector WantStart = P.bStart ? StartWorldCm(P, H) : FVector::ZeroVector;
	const double StartOffCm = P.bStart ? (StartCm - WantStart).Size() : 0.0;
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"landscapes\":%d,\"streaming_proxies\":%d,\"components\":%d,\"player_starts\":%d,\"start_off_cm\":%.2f,\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"seconds\":%.1f}"),
		*P.Map, Landscapes, Proxies, Components, Starts, StartOffCm, Samples, Missing, WorstCm, TolCm, FPlatformTime::Seconds() - T0);
	if (Landscapes != 1) { OutError = FString::Printf(TEXT("%d landscapes in the map, 1 expected"), Landscapes); return false; }
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components loaded, %d expected"), Components, WantComponents); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("after reload: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	if (P.bStart && (Starts != 1 || StartOffCm > 1.0)) { OutError = FString::Printf(TEXT("%d player starts, %.1f cm from the planned spot"), Starts, StartOffCm); return false; }
	return true;
}
