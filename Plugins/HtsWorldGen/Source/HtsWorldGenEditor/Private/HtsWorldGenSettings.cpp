#include "HtsWorldGenSettings.h"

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
