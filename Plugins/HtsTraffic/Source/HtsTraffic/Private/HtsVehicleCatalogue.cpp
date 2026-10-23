#include "HtsVehicleCatalogue.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** "/Game/.../Body" -> "/Game/.../Body.Body": a soft object path needs the asset name repeated, the catalogue's own package path does not carry it. */
	FSoftObjectPath ToObjectPath(const FString& PackagePath)
	{
		return FSoftObjectPath(PackagePath + TEXT(".") + FPackageName::GetShortName(PackagePath));
	}
}

TMap<FString, FHtsCataloguePart> HtsVehicleCatalogue::LoadParts(const TArray<FString>& WantedIds)
{
	TMap<FString, FHtsCataloguePart> Out;

	const FString Path = FPaths::ProjectDir() / TEXT("Data/Vehicles/catalogue.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: could not read %s"), *Path);
		return Out;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: %s did not parse as JSON"), *Path);
		return Out;
	}

	const TArray<TSharedPtr<FJsonValue>>* Vehicles = nullptr;
	if (!Root->TryGetArrayField(TEXT("vehicles"), Vehicles) || !Vehicles)
	{
		UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: %s has no \"vehicles\" array"), *Path);
		return Out;
	}

	for (const TSharedPtr<FJsonValue>& Entry : *Vehicles)
	{
		const TSharedPtr<FJsonObject>* Obj;
		if (!Entry->TryGetObject(Obj)) continue;

		FString Id;
		if (!(*Obj)->TryGetStringField(TEXT("id"), Id) || !WantedIds.Contains(Id)) continue;

		FString Body, ArtDir;
		const TArray<TSharedPtr<FJsonValue>>* Wheels = nullptr;
		if (!(*Obj)->TryGetStringField(TEXT("body"), Body) || !(*Obj)->TryGetStringField(TEXT("art_dir"), ArtDir) ||
			!(*Obj)->TryGetArrayField(TEXT("wheels"), Wheels) || !Wheels || Wheels->Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: catalogue entry %s has no body or no wheels, skipped"), *Id);
			continue;
		}

		FHtsCataloguePart Part;
		Part.Id = Id;
		Part.Body = TSoftObjectPtr<UStaticMesh>(ToObjectPath(Body));

		bool bOk = true;
		for (const TSharedPtr<FJsonValue>& WheelVal : *Wheels)
		{
			const TSharedPtr<FJsonObject>* WheelObj;
			FString MeshName;
			const TArray<TSharedPtr<FJsonValue>>* Hub = nullptr;
			if (!WheelVal->TryGetObject(WheelObj) || !(*WheelObj)->TryGetStringField(TEXT("mesh"), MeshName) ||
				!(*WheelObj)->TryGetArrayField(TEXT("hub"), Hub) || !Hub || Hub->Num() != 3)
			{
				bOk = false;
				break;
			}
			Part.WheelMeshes.Add(TSoftObjectPtr<UStaticMesh>(ToObjectPath(ArtDir + MeshName)));
			Part.HubsM.Add(FVector((*Hub)[0]->AsNumber(), (*Hub)[1]->AsNumber(), (*Hub)[2]->AsNumber()));
		}
		if (!bOk)
		{
			UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: catalogue entry %s has a malformed wheel, skipped"), *Id);
			continue;
		}

		Out.Add(Id, Part);
	}

	return Out;
}
