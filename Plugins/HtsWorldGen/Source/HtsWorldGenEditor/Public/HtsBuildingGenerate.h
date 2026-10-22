#pragma once

#include "CoreMinimal.h"
#include <atomic>
#include "HtsBuildings.h"
#include "HtsGeoRef.h"

struct HTSWORLDGENEDITOR_API FHtsBuildingGenerateOptions
{
	FString NetworkFile;             // the prepared road network of the road run (DumpNetwork of the generator)
	FString GroundFile;              // the carved ground of the road run (16 bit raw)
	FString BaseFile;                // the natural ground (optional: without it the cut and fill face rule is off)
	FString InputsDir;               // lakes, rivers, landmarks (Data/Generated/<region>)
	FString PlacesFile;              // building_places.json: the places with their size hints
	FString KitsFile;                // building_kits.json: the buildings with their footprints and colours (missing: the six of the Indian pack)
	FString PoisFile;                // building_pois.json: marketplaces (optional)
	FString OutFile;                 // villages_instances.json (empty: not written)
	FString WallsOut;                // the folder for the retaining walls of the terraces (cells like the road furniture, slot ROCK; empty: not written)
	FString OutGroundFile;           // the ground with the shelves of the buildings flattened, 16 bit raw: the landscape is made from this one (empty: not written)
	FString ReportFile;              // buildings_report.json (empty: not written)
	FString QualityFile;             // the defect register of the stage (json, a markdown file is written next to it; empty: not written)
	FHtsBuildingOptions Place;
	FHtsGeoRef Geo;
	TFunction<void(const TCHAR* Stage, double Fraction)> OnProgress;
	std::atomic<bool>* Cancel = nullptr;

	// the inputs in memory instead of files (self test, panel)
	const FHtsRoadNetwork* NetworkIn = nullptr;
	const FHtsHeightField* GroundIn = nullptr;
	const FHtsHeightField* NaturalIn = nullptr;
	const FHtsCarveInputs* WaterIn = nullptr;
	const TArray<FHtsBuildingPlace>* PlacesIn = nullptr;
	const TArray<FHtsBuildingKit>* KitsIn = nullptr;
	const TArray<FHtsBuildingPoi>* PoisIn = nullptr;
};

struct HTSWORLDGENEDITOR_API FHtsBuildingGenerateResult
{
	FHtsBuildingResult Result;
	TArray<FHtsBuildingKit> Kits;
	double Seconds = 0.0;
};

/** Reads the road run's network and ground, sets the buildings down, audits them and writes the instance file the level import reads. */
class HTSWORLDGENEDITOR_API FHtsBuildingGenerator
{
public:
	static FHtsBuildingGenerateOptions DefaultOptions();
	/** -Network= -Ground= -Base= -Inputs= -Places= -Kits= -Pois= -Out= -Report= -QualityOut= and the -Build... switches of FHtsBuildingOptions */
	static void ParseOptions(const FString& Params, FHtsBuildingGenerateOptions& Options);
	static bool Run(const FHtsBuildingGenerateOptions& Options, FHtsBuildingGenerateResult& Out, FString& OutError);
};
