#include "HtsRoadClasses.h"

namespace
{
	FHtsRoadClass Make(int32 Id, const TCHAR* Name, std::initializer_list<const TCHAR*> Osm, double Width, double Shoulder, int32 Lanes, double Grade, double Sigma, double Crown, int32 Cols, double MinStep, FLinearColor Color)
	{
		FHtsRoadClass C;
		C.Id = Id; C.Name = Name;
		for (const TCHAR* S : Osm) C.OsmHighway.Add(S);
		C.Width = Width; C.Shoulder = Shoulder; C.Lanes = Lanes; C.Grade = Grade; C.Sigma = Sigma; C.Crown = Crown; C.Cols = Cols; C.MinStep = MinStep; C.DebugColor = Color;
		return C;
	}

	const TArray<FHtsRoadClass>& BuildTable()
	{
		static TArray<FHtsRoadClass> T;
		if (T.Num() == 0)
		{
			//                Id  Name   OSM highway values                              Width Shoulder Lanes Grade Sigma Crown  Cols MinStep colour
			T.Add(Make(0, TEXT("NH"),  { TEXT("trunk"), TEXT("motorway") },                                      7.0,  1.5, 2, 0.10, 6.0, 0.025, 13, 1.0, FLinearColor(1.0f, 0.2f, 0.2f)));
			T.Add(Make(1, TEXT("SH"),  { TEXT("primary") },                                    5.5,  1.5, 2, 0.11, 5.0, 0.025, 13, 1.0, FLinearColor(1.0f, 0.6f, 0.1f)));
			T.Add(Make(2, TEXT("MDR"), { TEXT("secondary") },                                  3.75, 1.5, 1, 0.12, 4.0, 0.020, 13, 1.0, FLinearColor(1.0f, 1.0f, 0.2f)));
			T.Add(Make(3, TEXT("ODR"), { TEXT("tertiary") },                                   3.75, 1.0, 1, 0.13, 3.5, 0.020, 9,  1.2, FLinearColor(0.3f, 1.0f, 0.3f)));
			T.Add(Make(4, TEXT("VIL"), { TEXT("unclassified"), TEXT("residential"), TEXT("living_street"), TEXT("road") }, 3.0, 0.6, 1, 0.15, 3.0, 0.015, 7, 1.5, FLinearColor(0.3f, 0.9f, 1.0f)));
			T.Add(Make(5, TEXT("TRK"), { TEXT("track"), TEXT("service") },                     2.6,  0.0, 1, 0.18, 3.0, 0.000, 7,  1.5, FLinearColor(0.6f, 0.6f, 0.6f)));
		}
		return T;
	}
}

const TArray<FHtsRoadClass>& FHtsRoadClasses::All()
{
	return BuildTable();
}

const FHtsRoadClass& FHtsRoadClasses::Get(int32 ClassId)
{
	const TArray<FHtsRoadClass>& T = BuildTable();
	return T[FMath::Clamp(ClassId, 0, T.Num() - 1)];
}

int32 FHtsRoadClasses::FromHighway(const FString& Highway)
{
	FString Hw = Highway;
	Hw.ReplaceInline(TEXT("_link"), TEXT(""));
	for (const FHtsRoadClass& C : BuildTable())
	{
		if (C.OsmHighway.Contains(Hw)) return C.Id;
	}
	return -1;
}
