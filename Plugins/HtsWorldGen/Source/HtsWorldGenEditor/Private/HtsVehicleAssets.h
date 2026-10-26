#pragma once

// The vehicle data assets (spec, def, catalogue) made from Data/Vehicles/catalogue.json by reflection: the C++ port of Tools/vehicles/ue_make_vehicle_assets.py, used by
// UHtsLevelTools::CreateVehicleAssets. The classes are passed in (the tool finds /Script/HimalayanTruckSim.HtsVehicle* by name; the tests pass stand-ins with the same property
// names), so the plugin does not link against the game module. All input is checked before the first asset is made.

#include "CoreMinimal.h"

class UClass;
class UObject;

struct FHtsVehicleAssetClasses
{
	UClass* Spec = nullptr;
	UClass* Def = nullptr;
	UClass* Catalogue = nullptr;
};

/** What the assets are made of: the editor's asset functions (or in-memory ones in the tests). Save returns false when the asset could not be saved. */
struct FHtsVehicleAssetEnv
{
	TFunction<bool(const FString& PackagePath)> Exists;
	TFunction<UObject*(const FString& PackagePath)> Load;                          // the existing asset or null
	TFunction<UObject*(const FString& PackagePath, UClass* Class)> Create;         // a new asset (registered, dirty)
	TFunction<bool(UObject* Asset)> Save;
};

struct FHtsVehicleAssetResult
{
	int32 Vehicles = 0;
	int32 SpecsCreated = 0, SpecsKept = 0, SpecsRecreated = 0;
	int32 DefsCreated = 0, DefsKept = 0, DefsRecreated = 0;
	int32 CatalogueEntries = 0;
	int32 PartsSkipped = 0;          // a part named in the catalogue whose mesh is not in the project (the old script skipped it silently)
	int32 SaveFailures = 0;
	TArray<FString> Made;            // DS_ / DA_ names of the assets made or remade
	FString Error;                   // empty = fine; a problem found BEFORE anything was made leaves every count at 0
};

/** CatalogueText: the JSON of Data/Vehicles/catalogue.json. Base: "/Game/HimalayanTruckSim/Vehicles". bDryRun: check and count, make nothing. */
bool HtsCreateVehicleAssets(const FString& CatalogueText, const FHtsVehicleAssetClasses& Classes, const FHtsVehicleAssetEnv& Env, const FString& Base, bool bForce, bool bDryRun, FHtsVehicleAssetResult& Out);
