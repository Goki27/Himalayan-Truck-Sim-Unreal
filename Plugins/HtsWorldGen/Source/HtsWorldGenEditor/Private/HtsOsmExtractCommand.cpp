#include "HtsOsmExtract.h"
#include "HtsOsmLayerExtract.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool ParseBox(const FString& Params, double& S, double& W, double& N, double& E)
	{
		FString Box;
		if (!FParse::Value(*Params, TEXT("Bbox="), Box, false)) return false;          // false: the value holds commas
		TArray<FString> P;
		Box.ParseIntoArray(P, TEXT(","));
		if (P.Num() != 4) return false;
		S = FCString::Atod(*P[0]); W = FCString::Atod(*P[1]); N = FCString::Atod(*P[2]); E = FCString::Atod(*P[3]);
		return true;
	}

	/**
	 * -Task=ExtractOsm (-Pbf=<a.osm.pbf,b.osm.pbf,...> -Bbox=<south,west,north,east> | -Regions=<regions.json> -Region=<id> -PbfFolder=<folder of the .osm.pbf files>) -Out=<folder> [-MaxBlobs=N] [-NoControls] [-NoRoads]
	 * Cuts the roads and the traffic control nodes of the box out of the .osm.pbf files (the road and control part of Tools/osm/pbf_extract.py, in C++): <Out>/roads.json, <Out>/controls.json, <Out>/extract_stats.txt.
	 * The folder is the one named; nothing outside it is written, so the files of the Python extractor stay as they are. -MaxBlobs=N reads only the first N blocks of each file (a test).
	 */
	int32 ExtractOsmMain(const FString& Params)
	{
		FHtsOsmExtractOptions O;
		FString Pbf, Out;
		FParse::Value(*Params, TEXT("Pbf="), Pbf, false);          // false: the value holds commas
		FParse::Value(*Params, TEXT("Out="), Out);
		FString RegionsFile, Region, PbfFolder;
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		FParse::Value(*Params, TEXT("PbfFolder="), PbfFolder);
		if (!RegionsFile.IsEmpty() && !Region.IsEmpty() && !PbfFolder.IsEmpty())                 // the files and the box of a region of regions.json; -Pbf and -Bbox still override them
		{
			FHtsOsmLayerOptions R;
			FString RegionError;
			if (!FHtsOsmLayerExtractor::LoadRegion(RegionsFile, Region, PbfFolder, R, RegionError)) { UE_LOG(LogHtsWorldGen, Error, TEXT("extract osm: %s"), *RegionError); return 3; }
			O.PbfFiles = R.PbfFiles; O.South = R.South; O.West = R.West; O.North = R.North; O.East = R.East;
		}
		if (!Pbf.IsEmpty()) { O.PbfFiles.Reset(); Pbf.ParseIntoArray(O.PbfFiles, TEXT(",")); }
		const bool bBox = ParseBox(Params, O.South, O.West, O.North, O.East) || (!RegionsFile.IsEmpty() && !Region.IsEmpty() && !PbfFolder.IsEmpty());
		if (O.PbfFiles.Num() == 0 || Out.IsEmpty() || !bBox)
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("extract osm: -Pbf=<files>, -Bbox=<south,west,north,east> (or -Regions, -Region, -PbfFolder) and -Out=<folder> are needed"));
			return 2;
		}
		FParse::Value(*Params, TEXT("MaxBlobs="), O.MaxBlobs);
		O.bRoads = !FParse::Param(*Params, TEXT("NoRoads"));
		O.bControls = !FParse::Param(*Params, TEXT("NoControls"));
		Out = FPaths::ConvertRelativePathToFull(Out);
		if (O.bRoads) O.RoadsFile = Out / TEXT("roads.json");
		if (O.bControls) O.ControlsFile = Out / TEXT("controls.json");
		FHtsOsmExtractStats S;
		FString Error;
		if (!FHtsOsmExtractor::Run(O, S, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("extract osm: %s"), *Error); return 3; }
		FFileHelper::SaveStringToFile(S.ToString() + TEXT("\n"), *(Out / TEXT("extract_stats.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		return S.BadBlobs == 0 ? 0 : 4;
	}

	FHtsCommandRegistrar GExtractOsm(TEXT("ExtractOsm"), &ExtractOsmMain);

	/**
	 * -Task=CompareOsmRoads -Reference=<roads.json of the Python extractor> -Candidate=<roads.json of ExtractOsm> -Bbox=<south,west,north,east>
	 * The same ways, the same tags (the candidate may have more keys), the same nodes inside the box in the same order. Exit code 0 when they are the same, 5 when not.
	 */
	int32 CompareOsmRoadsMain(const FString& Params)
	{
		FString Ref, Cand;
		double S = 0, W = 0, N = 0, E = 0;
		FParse::Value(*Params, TEXT("Reference="), Ref);
		FParse::Value(*Params, TEXT("Candidate="), Cand);
		if (Ref.IsEmpty() || Cand.IsEmpty() || !ParseBox(Params, S, W, N, E)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare osm roads: -Reference, -Candidate and -Bbox are needed")); return 2; }
		FHtsOsmCompareResult R;
		FString Error;
		if (!HtsOsm::CompareRoads(Ref, Cand, S, W, N, E, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare osm roads: %s"), *Error); return 3; }
		TArray<FString> Lines;
		R.ToString().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("compare osm roads: %s"), *L);
		return R.IsSame() ? 0 : 5;
	}

	FHtsCommandRegistrar GCompareOsmRoads(TEXT("CompareOsmRoads"), &CompareOsmRoadsMain);

	/**
	 * -Task=ConvertControls -In=<controls.json of ExtractOsm> -Out=<controls.json for the lane graph> -Regions=<Data/Regions/regions.json> -Region=<id> [-Lat0= -Lon0= -HScale=]
	 * Latitude / longitude -> game metres with the geo reference of the region (its centre from the settings, as every generator task takes it; -Lat0 / -Lon0 / -HScale override it).
	 */
	int32 ConvertControlsMain(const FString& Params)
	{
		FString In, Out;
		FParse::Value(*Params, TEXT("In="), In);
		FParse::Value(*Params, TEXT("Out="), Out);
		if (In.IsEmpty() || Out.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("convert controls: -In=<file> and -Out=<file> are needed")); return 2; }
		FHtsGeoRef Geo;
		// the region's centre: -Regions=<regions.json> -Region=<id> (what the project settings name when they hold the region); else the settings of this project (a build copy has none: Kumaon); -Lat0 / -Lon0 override both
		{
			FString RegionsFile, RegionId;
			FParse::Value(*Params, TEXT("Regions="), RegionsFile);
			FParse::Value(*Params, TEXT("Region="), RegionId);
			FString Text;
			TSharedPtr<FJsonObject> Root;
			const TSharedPtr<FJsonObject>* Regions = nullptr;
			const TSharedPtr<FJsonObject>* One = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Centre = nullptr;
			if (!RegionsFile.IsEmpty() && !RegionId.IsEmpty() && FFileHelper::LoadFileToString(Text, *RegionsFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()
				&& Root->TryGetObjectField(TEXT("regions"), Regions) && (*Regions)->TryGetObjectField(RegionId, One) && (*One)->TryGetArrayField(TEXT("center"), Centre) && Centre->Num() >= 2)
			{
				Geo.Lat0 = (*Centre)[0]->AsNumber(); Geo.Lon0 = (*Centre)[1]->AsNumber();
			}
			else if (!RegionsFile.IsEmpty() || !RegionId.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("convert controls: region '%s' not found in '%s'"), *RegionId, *RegionsFile); return 2; }
		}
		if (const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>())
		{
			double Lat = 0.0, Lon = 0.0;
			FString Named;
			if (!FParse::Value(*Params, TEXT("Regions="), Named) && Settings->RegionCentre(Lat, Lon)) { Geo.Lat0 = Lat; Geo.Lon0 = Lon; }
		}
		FParse::Value(*Params, TEXT("Lat0="), Geo.Lat0);
		FParse::Value(*Params, TEXT("Lon0="), Geo.Lon0);
		FParse::Value(*Params, TEXT("HScale="), Geo.HScale);
		Geo.Update();
		int32 Count = 0;
		FString Error;
		if (!HtsOsm::ControlsToGameMetres(FPaths::ConvertRelativePathToFull(In), FPaths::ConvertRelativePathToFull(Out), Geo, Count, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("convert controls: %s"), *Error); return 3; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("convert controls: %d controls written to %s (centre %.5f %.5f, 1 : %.1f)"), Count, *Out, Geo.Lat0, Geo.Lon0, Geo.HScale);
		return 0;
	}

	FHtsCommandRegistrar GConvertControls(TEXT("ConvertControls"), &ConvertControlsMain);

	/** -Task=PbfSelfTest [-Work=<folder>] : writes small .osm.pbf files of known content, reads them with the extractor and checks every number. Exit code 0 when all pass, 5 when not. */
	int32 PbfSelfTestMain(const FString& Params)
	{
		FString Work;
		if (!FParse::Value(*Params, TEXT("Work="), Work) || Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/pbf_selftest");
		Work = FPaths::ConvertRelativePathToFull(Work);
		FString Report;
		const bool bOk = HtsOsm::RunSelfTest(Work, Report);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("pbf self test: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("pbf self test: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
		return bOk ? 0 : 5;
	}

	FHtsCommandRegistrar GPbfSelfTest(TEXT("PbfSelfTest"), &PbfSelfTestMain);
}
