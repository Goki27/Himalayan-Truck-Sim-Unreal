#pragma once

#include "CoreMinimal.h"

/** One road class: the OSM highway values that map to it and its design numbers (game metres). Same table as Tools/roads/roadspec.py CLASSES. */
struct HTSWORLDGENCORE_API FHtsRoadClass
{
	int32 Id = 0;
	FString Name;
	TArray<FString> OsmHighway;      // without the _link suffix
	double Width = 3.75;             // carriageway, real width kept
	double Shoulder = 1.0;           // paved / compacted strip each side
	int32 Lanes = 1;
	double Grade = 0.12;             // steepest design grade
	double Sigma = 4.0;              // horizontal smoothing (game m)
	double Crown = 0.02;
	int32 Cols = 9;                  // finest cross-section (columns across) of a broken stretch
	double MinStep = 1.0;            // metres between stations of a broken stretch
	FLinearColor DebugColor = FLinearColor::White;
};

class HTSWORLDGENCORE_API FHtsRoadClasses
{
public:
	static const TArray<FHtsRoadClass>& All();
	static const FHtsRoadClass& Get(int32 ClassId);
	/** Class id of an OSM highway value (a _link suffix is ignored), -1 when we do not build that kind of road. */
	static int32 FromHighway(const FString& Highway);
};
