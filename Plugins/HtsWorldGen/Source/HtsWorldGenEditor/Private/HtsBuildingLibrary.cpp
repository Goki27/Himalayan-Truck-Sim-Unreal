#include "HtsBuildingLibrary.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "UObject/UnrealType.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HtsBuildingGenerate.h"
#include "HtsBuildings.h"
#include "HtsWorldGenEditor.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr int32 CustomFloats = 6;               // r, g, b, hue shift, brightness, age

	struct FBatch
	{
		TArray<FTransform> Transforms;
		TArray<float> Data;                         // CustomFloats per instance
	};

	const TCHAR* TierFolder(int32 Tier) { return Tier == 0 ? TEXT("Core") : (Tier == 1 ? TEXT("Fill") : TEXT("Detail")); }

	/** Distance beyond which a tier is hidden: the detail tier goes first. */
	double TierCull(double KitCullM, int32 Tier) { return KitCullM * (Tier == 0 ? 1.0 : (Tier == 1 ? 0.75 : 0.5)); }
}

int32 FHtsBuildingImporter::Import(const FString& InstanceFile, const FString& KitFile, const FString& Folder, double CellSizeM, FString& OutError)
{
	if (!GEditor) { OutError = TEXT("no editor"); return -1; }
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) { OutError = TEXT("no editor world"); return -1; }
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *InstanceFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *InstanceFile); return -1; }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { OutError = FString::Printf(TEXT("%s is not valid JSON"), *InstanceFile); return -1; }

	FHtsBuildingInputs Kits;
	if (!KitFile.IsEmpty() && IFileManager::Get().FileExists(*KitFile))
	{
		if (!Kits.LoadKits(KitFile, OutError)) return -1;
	}
	else Kits.Kits = FHtsBuildingInputs::DefaultKits();
	TMap<FString, const FHtsBuildingKit*> ByMesh;
	for (const FHtsBuildingKit& K : Kits.Kits) ByMesh.Add(K.Mesh, &K);

	// the instanced mesh of the game module that hides the higher tiers at a lower quality level (hts.VillageQuality); without the game module a plain hierarchical instanced mesh is made
	UClass* TierClass = FindObject<UClass>(nullptr, TEXT("/Script/HimalayanTruckSim.HtsVillageTierHISM"));
	if (!TierClass) UE_LOG(LogHtsWorldGen, Warning, TEXT("import buildings: the game module has no HtsVillageTierHISM: the tiers will not follow the quality level"));
	FIntProperty* TierProp = TierClass ? FindFProperty<FIntProperty>(TierClass, TEXT("Tier")) : nullptr;

	FScopedSlowTask Slow(3.0f, FText::FromString(TEXT("Importing the buildings into the level ...")));
	Slow.MakeDialog(true);

	Slow.EnterProgressFrame(1.0f, FText::FromString(TEXT("Removing the old instances")));
	TArray<AActor*> Old;
	for (TActorIterator<AActor> It(World); It; ++It) { if (It->GetFolderPath().ToString().StartsWith(Folder)) Old.Add(*It); }
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	Slow.EnterProgressFrame(1.0f, FText::FromString(TEXT("Sorting the instances into cells")));
	const double CellCm = CellSizeM * 100.0;
	// cell -> tier -> mesh name -> instances
	TMap<FIntPoint, TMap<int32, TMap<FString, FBatch>>> Cells;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : Root->Values)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!KV.Value->TryGetArray(List)) continue;
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!V->TryGetArray(A) || A->Num() < 7) continue;
			const FVector P((*A)[0]->AsNumber() * 100.0, (*A)[1]->AsNumber() * 100.0, (*A)[2]->AsNumber() * 100.0);
			const FIntPoint C(FMath::FloorToInt(P.X / CellCm), FMath::FloorToInt(P.Y / CellCm));
			const int32 Tier = A->Num() >= 14 ? FMath::Clamp(static_cast<int32>((*A)[13]->AsNumber()), 0, 2) : 1;
			FBatch& B = Cells.FindOrAdd(C).FindOrAdd(Tier).FindOrAdd(KV.Key);
			B.Transforms.Add(FTransform(FRotator(0.0, (*A)[3]->AsNumber(), 0.0), P, FVector((*A)[4]->AsNumber(), (*A)[5]->AsNumber(), (*A)[6]->AsNumber())));
			for (int32 K = 0; K < CustomFloats; ++K) B.Data.Add(A->Num() >= 13 ? static_cast<float>((*A)[7 + K]->AsNumber()) : (K < 3 ? 1.0f : (K == 4 ? 1.0f : 0.0f)));
		}
	}

	Slow.EnterProgressFrame(1.0f, FText::FromString(TEXT("Spawning the actors")));
	TMap<FString, UStaticMesh*> Meshes;
	int32 Total = 0, NumActors = 0;
	for (TPair<FIntPoint, TMap<int32, TMap<FString, FBatch>>>& Cell : Cells)
	{
		const FVector Centre((Cell.Key.X + 0.5) * CellCm, (Cell.Key.Y + 0.5) * CellCm, 0.0);
		for (TPair<int32, TMap<FString, FBatch>>& TierPair : Cell.Value)
		{
			AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Centre));
			if (!Actor) continue;
			USceneComponent* Anchor = NewObject<USceneComponent>(Actor, TEXT("Anchor"));
			Actor->SetRootComponent(Anchor);
			Anchor->SetMobility(EComponentMobility::Static);
			Anchor->RegisterComponent();
			Actor->AddInstanceComponent(Anchor);
			Actor->SetActorLocation(Centre);
			int32 InActor = 0;
			for (TPair<FString, FBatch>& M : TierPair.Value)
			{
				const FHtsBuildingKit* const* KitPtr = ByMesh.Find(M.Key);
				const FString Asset = (KitPtr && !(*KitPtr)->Asset.IsEmpty()) ? (*KitPtr)->Asset : FString(TEXT("/Game/HimalayanTruckSim/Indian/Village/")) + M.Key;
				UStaticMesh** Found = Meshes.Find(M.Key);
				UStaticMesh* Mesh = Found ? *Found : LoadObject<UStaticMesh>(nullptr, *(Asset + TEXT(".") + FPaths::GetBaseFilename(Asset)));
				if (!Found) Meshes.Add(M.Key, Mesh);
				if (!Mesh) { UE_LOG(LogHtsWorldGen, Warning, TEXT("import buildings: no mesh %s (%s)"), *M.Key, *Asset); continue; }
				UHierarchicalInstancedStaticMeshComponent* H = TierClass ? NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, TierClass, *(M.Key + TEXT("_Instances"))) : NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, *(M.Key + TEXT("_Instances")));
				if (TierProp) TierProp->SetPropertyValue_InContainer(H, TierPair.Key);
				H->SetupAttachment(Anchor);
				H->SetMobility(EComponentMobility::Static);
				H->NumCustomDataFloats = CustomFloats;
				H->RegisterComponent();
				Actor->AddInstanceComponent(H);
				H->SetStaticMesh(Mesh);
				const double CullM = TierCull(KitPtr ? (*KitPtr)->CullM : 900.0, TierPair.Key);
				H->SetCullDistances(0, FMath::RoundToInt(CullM * 100.0));
				const TArray<int32> Idx = H->AddInstances(M.Value.Transforms, true, true);
				for (int32 I = 0; I < Idx.Num(); ++I) H->SetCustomData(Idx[I], MakeArrayView(M.Value.Data.GetData() + I * CustomFloats, CustomFloats), false);
				H->MarkRenderStateDirty();
				InActor += Idx.Num();
			}
			Actor->Tags.AddUnique(FName(*FString::Printf(TEXT("HtsVillageTier%d"), TierPair.Key)));
			Actor->SetFolderPath(FName(*(Folder / TierFolder(TierPair.Key))));
			Actor->SetActorLabel(FString::Printf(TEXT("Cell_%d_%d_%s"), Cell.Key.X, Cell.Key.Y, TierFolder(TierPair.Key)));
			Total += InActor;
			++NumActors;
		}
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("import buildings: %d instances in %d actors"), Total, NumActors);
	return Total;
}

int32 UHtsBuildingLibrary::ImportBuildings(const FString& InstanceFile, const FString& KitFile, const FString& Folder, float CellSizeM)
{
	FString Error;
	const int32 N = FHtsBuildingImporter::Import(InstanceFile, KitFile, Folder.IsEmpty() ? FString(TEXT("Villages")) : Folder, CellSizeM > 1.f ? CellSizeM : 500.0, Error);
	if (N < 0) UE_LOG(LogHtsWorldGen, Error, TEXT("import buildings: %s"), *Error);
	return N;
}

void FHtsWorldGenEditorModule::BuildBuildings(const TArray<FString>& Args)
{
	FHtsBuildingGenerateOptions Opt = FHtsBuildingGenerator::DefaultOptions();
	FString Params;
	for (const FString& A : Args) Params += A + TEXT(" ");
	FHtsBuildingGenerator::ParseOptions(Params, Opt);
	FHtsBuildingGenerateResult R;
	FString Error;
	if (!FHtsBuildingGenerator::Run(Opt, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("buildings: %s"), *Error); return; }
	const int32 N = FHtsBuildingImporter::Import(Opt.OutFile, Opt.KitsFile, TEXT("Villages"), 500.0, Error);
	if (N < 0) UE_LOG(LogHtsWorldGen, Error, TEXT("buildings: not imported: %s"), *Error);
}

void FHtsWorldGenEditorModule::ImportBuildings(const TArray<FString>& Args)
{
	const FHtsBuildingGenerateOptions Opt = FHtsBuildingGenerator::DefaultOptions();
	FString Error;
	const int32 N = FHtsBuildingImporter::Import(Args.Num() > 0 ? FPaths::ConvertRelativePathToFull(Args[0]) : Opt.OutFile, Args.Num() > 1 ? FPaths::ConvertRelativePathToFull(Args[1]) : Opt.KitsFile, TEXT("Villages"), 500.0, Error);
	if (N < 0) UE_LOG(LogHtsWorldGen, Error, TEXT("import buildings: %s"), *Error);
}
