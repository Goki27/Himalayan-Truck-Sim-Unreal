#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/**
 * The inputs of the buildings stage (Tools/kumaon/export_building_inputs.py in C++, same numbers and the same bytes): building_places.json = the places of the map with two size hints from OpenStreetMap
 * (bld: mapped buildings, com: shops, banks, hotels ... counted within a real radius that follows the type of the place), building_pois.json = the marketplaces and bus stations in real metres. The kit
 * table (building_kits.json) is plain data, one file for every map: it is copied when a template is given.
 */
class HTSWORLDGENCORE_API FHtsBuildingInputFiles
{
public:
	/** The bytes of one .npy member of a .npz file (numpy's zip of .npy files; stored or deflated; no zip64): Member without the ".npy". */
	static bool ReadNpzMember(const FString& NpzFile, const FString& Member, TArray<uint8>& OutNpy, FString& OutError);

	/** One float64 array of a .npz file (see ReadNpzMember). */
	static bool ReadNpzDoubles(const FString& NpzFile, const FString& Member, TArray<double>& Out, FString& OutError);

	/** Whole step. PlacesFile = kumaon_places.json, BuildingsNpz = buildings.npz (lat, lon), PoisFile = pois.json; writes building_places.json and building_pois.json (and building_kits.json from KitsTemplate when it is not empty) into OutFolder. */
	static bool Build(const FString& PlacesFile, const FString& BuildingsNpz, const FString& PoisFile, const FString& KitsTemplate, const FHtsGeoRef& Geo, const FString& OutFolder, FString& OutReport, FString& OutError);
};
