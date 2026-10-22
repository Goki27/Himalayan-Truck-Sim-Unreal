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

void UHtsWorldGenSettings::ApplyTo(FHtsTunnelPlanOptions& Out) const
{
	Out.bEnabled = bPlanTerrainTunnels;
	Out.EnterM = TunnelEnterCutM;
	Out.ExitM = FMath::Min<double>(TunnelExitCutM, TunnelEnterCutM);
	Out.MinLenM = TunnelMinLengthM;
}

void UHtsWorldGenSettings::ApplyTo(FHtsLinkOptions& Out) const
{
	Out.bDeckEnds = bLinkDeckEnds;
	Out.DeckReachM = DeckLinkReachM;
}

void UHtsWorldGenSettings::ApplyTo(FHtsOsmBridgeOptions& Out) const
{
	Out.bEnabled = bOsmBridges;
	Out.MinRealM = OsmBridgeMinRealM;
	Out.SnapM = OsmBridgeSnapM;
	Out.MinDeckM[0] = OsmDeckMinNhM;
	Out.MinDeckM[1] = OsmDeckMinShM;
	Out.MinDeckM[2] = OsmDeckMinDistrictM;
	Out.MinDeckM[3] = OsmDeckMinVillageM;
}

void UHtsWorldGenSettings::ApplyTo(FHtsCarveOptions& Out) const
{
	Out.OpeningClearM = BridgeClearanceM;
}

void UHtsWorldGenSettings::ApplyTo(FHtsBuildingOptions& Out) const
{
	Out.Seed = BuildingSeed;
	Out.Density = BuildingDensity;
	Out.RoadGapM = BuildingRoadGapM;
	Out.BuildingGapM = BuildingGapM;
	Out.MaxCarveM = BuildingMaxCarveM;
}

FString UHtsWorldGenSettings::RegionsFolder() const
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Regions") / (Region.IsEmpty() ? FString(TEXT("kumaon")) : Region));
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
