#include "HtsWorldGenSettings.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

UHtsWorldGenSettings::UHtsWorldGenSettings()
{
	CategoryName = TEXT("Plugins");
	SectionName = TEXT("Hts World Generator");
}

void UHtsWorldGenSettings::ApplyTo(FHtsWidthOptions& Out) const
{
	Out.Scale = RoadWidthScale;
	Out.ExtraM = ExtraCarriagewayM;
	Out.TruckM = TruckWidthM;
	Out.PassGapM = PassGapM;
	Out.MinM[0] = MinNhM;
	Out.MinM[1] = MinShM;
	Out.MinM[2] = MinMdrM;
	Out.MinM[3] = MinOdrM;
	Out.MinM[4] = MinVilM;
	Out.MinM[5] = MinTrkM;
}

FString UHtsWorldGenSettings::GeneratedFolder() const
{
	const FString Base = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
	return (Region.IsEmpty() || Region == TEXT("kumaon")) ? Base : Base / Region;
}

bool UHtsWorldGenSettings::RegionCentre(double& OutLat, double& OutLon) const
{
	if (Region.IsEmpty() || Region == TEXT("kumaon")) { OutLat = 29.60; OutLon = 79.88; return true; }
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Regions/regions.json")))) return false;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return false;
	const TSharedPtr<FJsonObject>* Regions = nullptr;
	if (!Root->TryGetObjectField(TEXT("regions"), Regions)) return false;
	const TSharedPtr<FJsonObject>* One = nullptr;
	if (!(*Regions)->TryGetObjectField(Region, One)) return false;
	const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
	if (!(*One)->TryGetArrayField(TEXT("center"), C) || C->Num() < 2) return false;
	OutLat = (*C)[0]->AsNumber(); OutLon = (*C)[1]->AsNumber();
	return true;
}
