#include "HtsMapBuildLibrary.h"

#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "LandscapeSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/HtsRoad.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsMap, Log, All);

bool UHtsMapBuildLibrary::NewPartitionedMap(const FString& AssetPath)
{
	if (!GEditor) return false;
	UWorld* World = GEditor->NewMap(/*bIsPartitionedWorld*/ true);
	if (!World) return false;
	const bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, AssetPath);
	UE_LOG(LogHtsMap, Log, TEXT("NewPartitionedMap %s saved=%d"), *AssetPath, bSaved ? 1 : 0);
	return bSaved;
}

FString UHtsMapBuildLibrary::CreateLandscapeFromRaw(const FString& RawFile, int32 Size, int32 QuadsPerSection, int32 SectionsPerComponent,
	FVector Scale, FVector CornerLocation, int32 GridSizeComponents, UMaterialInterface* Material)
{
	if (!GEditor) return TEXT("ERROR no editor");
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return TEXT("ERROR no world");
	const int32 QuadsPerComponent = QuadsPerSection * SectionsPerComponent;
	if (QuadsPerComponent <= 0 || (Size - 1) % QuadsPerComponent != 0)
		return FString::Printf(TEXT("ERROR size %d is not components x %d quads + 1"), Size, QuadsPerComponent);

	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *RawFile)) return TEXT("ERROR cannot read ") + RawFile;
	const int64 Expected = int64(Size) * Size * 2;
	if (Bytes.Num() != Expected) return FString::Printf(TEXT("ERROR %s has %d bytes, expected %lld"), *RawFile, Bytes.Num(), Expected);

	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Size * Size);
	FMemory::Memcpy(Heights.GetData(), Bytes.GetData(), Bytes.Num());
	Bytes.Empty();

	TMap<FGuid, TArray<uint16>> HeightDataPerLayers;
	HeightDataPerLayers.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayers;
	MaterialLayerDataPerLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	const double T0 = FPlatformTime::Seconds();
	ALandscape* Landscape = World->SpawnActor<ALandscape>(CornerLocation, FRotator::ZeroRotator);
	if (!Landscape) return TEXT("ERROR spawn failed");
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorRelativeScale3D(Scale);
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((Size * Size) / (2048 * 2048) + 1), (uint32)2);
	Landscape->Import(FGuid::NewGuid(), 0, 0, Size - 1, Size - 1, SectionsPerComponent, QuadsPerSection, HeightDataPerLayers, *RawFile,
		MaterialLayerDataPerLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());

	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!Info) return TEXT("ERROR no landscape info after import");
	Info->UpdateLayerInfoMap(Landscape);
	Landscape->SetActorLabel(TEXT("Kumaon_Landscape"));
	// Edit layer 0 ("Layer") belongs to the pipeline and is replaced on every rebuild; artists sculpt on the layer
	// above it, which a rebuild never touches (Docs/ARTIST_GUIDE.md).
	if (Landscape->GetLayerIndex(FName(TEXT("Artist_Sculpt"))) == INDEX_NONE) Landscape->CreateLayer(FName(TEXT("Artist_Sculpt")));

	if (ULandscapeSubsystem* LS = World->GetSubsystem<ULandscapeSubsystem>())
	{
		if (LS->IsGridBased() && GridSizeComponents > 0) LS->ChangeGridSize(Info, GridSizeComponents);
	}
	UE_LOG(LogHtsMap, Log, TEXT("CreateLandscapeFromRaw %s: %d x %d in %.1f s"), *RawFile, Size, Size, FPlatformTime::Seconds() - T0);
	return Landscape->GetPathName();
}

int32 UHtsMapBuildLibrary::BuildRoadsFromJson(const FString& JsonFile, UMaterialInterface* RoadMaterial, UMaterialInterface* ShoulderMaterial)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return -1;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *JsonFile)) { UE_LOG(LogHtsMap, Error, TEXT("cannot read %s"), *JsonFile); return -1; }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;
	const TArray<TSharedPtr<FJsonValue>>* Roads = nullptr;
	if (!Root->TryGetArrayField(TEXT("roads"), Roads)) return -1;

	TArray<AHtsRoad*> Old;
	for (TActorIterator<AHtsRoad> It(World); It; ++It) Old.Add(*It);
	for (AHtsRoad* R : Old) World->EditorDestroyActor(R, true);

	const double T0 = FPlatformTime::Seconds();
	int32 Count = 0;
	static const TCHAR* ClassFolder[] = { TEXT("Roads/NH"), TEXT("Roads/SH"), TEXT("Roads/ODR") };
	for (const TSharedPtr<FJsonValue>& V : *Roads)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& Pts = O->GetArrayField(TEXT("pts"));
		if (Pts.Num() < 2) continue;
		TArray<FVector> World3; World3.Reserve(Pts.Num());
		for (const TSharedPtr<FJsonValue>& P : Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = P->AsArray();
			World3.Add(FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) * 100.0);
		}
		const FVector Origin = World3[0];
		FActorSpawnParameters SP; SP.bDeferConstruction = true;
		AHtsRoad* Road = World->SpawnActor<AHtsRoad>(AHtsRoad::StaticClass(), FTransform(Origin), SP);
		if (!Road) continue;
		for (FVector& P : World3) P -= Origin;
		Road->Points = MoveTemp(World3);
		Road->RoadClass = (int32)O->GetNumberField(TEXT("cls"));
		Road->WidthM = (float)O->GetNumberField(TEXT("width"));
		Road->Ref = O->GetStringField(TEXT("ref"));
		Road->RoadName = O->GetStringField(TEXT("name"));
		Road->RealLengthM = (float)O->GetNumberField(TEXT("real_m"));
		Road->RoadMaterial = RoadMaterial;
		Road->ShoulderMaterial = ShoulderMaterial;
		Road->FinishSpawning(FTransform(Origin));
		Road->SetFolderPath(FName(ClassFolder[FMath::Clamp(Road->RoadClass, 0, 2)]));
		Road->SetActorLabel(FString::Printf(TEXT("Road_%s_%04d"), Road->Ref.IsEmpty() ? TEXT("ODR") : *Road->Ref.Replace(TEXT(" "), TEXT("")), Count));
		++Count;
	}
	const TArray<TSharedPtr<FJsonValue>>* Junctions = nullptr;
	int32 Pads = 0;
	if (Root->TryGetArrayField(TEXT("junctions"), Junctions))
	{
		for (const TSharedPtr<FJsonValue>& V : *Junctions)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			const FVector At(O->GetNumberField(TEXT("x")) * 100.0, O->GetNumberField(TEXT("y")) * 100.0, O->GetNumberField(TEXT("z")) * 100.0);
			FActorSpawnParameters SP; SP.bDeferConstruction = true;
			AHtsRoad* Pad = World->SpawnActor<AHtsRoad>(AHtsRoad::StaticClass(), FTransform(At), SP);
			if (!Pad) continue;
			Pad->bJunctionPad = true;
			Pad->PadRadiusM = (float)O->GetNumberField(TEXT("r"));
			Pad->RoadMaterial = RoadMaterial;
			Pad->ShoulderMaterial = ShoulderMaterial;
			Pad->FinishSpawning(FTransform(At));
			Pad->SetFolderPath(FName(TEXT("Roads/Junctions")));
			Pad->SetActorLabel(FString::Printf(TEXT("Junction_%04d"), Pads));
			++Pads;
		}
	}
	UE_LOG(LogHtsMap, Log, TEXT("BuildRoadsFromJson: %d roads, %d junction pads in %.1f s"), Count, Pads, FPlatformTime::Seconds() - T0);
	return Count;
}
