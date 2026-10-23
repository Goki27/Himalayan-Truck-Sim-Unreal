// NOT COMPILED YET (the dev copy was busy with the refresh chain when this was written, 2026-10-23). A new file only: no existing file of the plugin changes.
// Copy to Plugins/HtsWorldGen/Source/HtsWorldGenEditor/Private/ and build; then:
//   UnrealEditor-Cmd.exe <project> -run=HtsWorldGen -Task=AccuracyPlaces -Places=Data/Regions/uttarakhand/accuracy_places.json -Ground=<run>/carved.r16 -Network=<run>/net_prepared.json -Regions=Data/Regions/regions.json -Region=uttarakhand
#include "HtsAcceptance.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsRoadBuild.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	struct FAccuracyPlace
	{
		FString Name, Kind;
		double Lat = 0.0, Lon = 0.0, X = 0.0, Y = 0.0;      // X, Y: the game position the Python tools (mapspec.latlon_to_game) give
		bool bHasAlt = false;
		double AltM = 0.0, AltTolM = 150.0, ExpectedErrM = 0.0;
		bool bKnownMiss = false;                             // the height is known not to hold today (SRTM at a high summit): drift is still watched
		double RoadTolM = -1.0;                              // > 0: a road of the network must pass within this many real metres
		bool bKnownFar = false;                              // the town is known to be farther from the roads today (listed in Docs/MAP_ACCURACY.md)
	};

	bool LoadPlaces(const FString& File, TArray<FAccuracyPlace>& Out, FString& Error)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File)) { Error = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { Error = TEXT("not valid JSON"); return false; }
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Root->TryGetArrayField(TEXT("places"), Arr)) { Error = TEXT("no \"places\" array"); return false; }
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) continue;
			FAccuracyPlace P;
			O->TryGetStringField(TEXT("name"), P.Name);
			O->TryGetStringField(TEXT("kind"), P.Kind);
			O->TryGetNumberField(TEXT("lat"), P.Lat); O->TryGetNumberField(TEXT("lon"), P.Lon);
			O->TryGetNumberField(TEXT("x"), P.X); O->TryGetNumberField(TEXT("y"), P.Y);
			P.bHasAlt = O->TryGetNumberField(TEXT("alt_m"), P.AltM);
			O->TryGetNumberField(TEXT("alt_tol_m"), P.AltTolM);
			O->TryGetNumberField(TEXT("expected_err_m"), P.ExpectedErrM);
			O->TryGetBoolField(TEXT("known_miss"), P.bKnownMiss);
			if (!O->TryGetNumberField(TEXT("road_tol_m"), P.RoadTolM)) P.RoadTolM = -1.0;
			O->TryGetBoolField(TEXT("known_far"), P.bKnownFar);
			Out.Add(P);
		}
		return Out.Num() > 0;
	}

	/** Distance in game metres from a point to the nearest segment of any road of class <= MaxCls (brute force: a few hundred places against half a million segments). */
	double NearestRoad(const FHtsRoadNetwork& Net, double X, double Y, int32 MaxCls)
	{
		double Best = TNumericLimits<double>::Max();
		for (const FHtsRoad& R : Net.Roads)
		{
			if (R.Cls > MaxCls) continue;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector2d A(R.Pts[i].X, R.Pts[i].Y), B(R.Pts[i + 1].X, R.Pts[i + 1].Y), AB = B - A;
				const double L2 = FMath::Max(AB.SizeSquared(), 1e-12);
				const double T = FMath::Clamp(((X - A.X) * AB.X + (Y - A.Y) * AB.Y) / L2, 0.0, 1.0);
				Best = FMath::Min(Best, FVector2d::Distance(FVector2d(X, Y), A + AB * T));
			}
		}
		return Best;
	}

	void AddTest(FHtsAcceptanceReport& Rep, const TCHAR* Id, const TCHAR* Name, double Value, double Limit, const TCHAR* Unit, const FString& Examples)
	{
		FHtsTestResult T;
		T.Id = Id; T.Group = TEXT("accuracy"); T.Name = Name; T.Value = Value; T.Limit = Limit; T.Unit = Unit; T.bPass = Value <= Limit; T.bCritical = false; T.Examples = Examples;
		Rep.Tests.Add(T);
	}

	/**
	 * -Task=AccuracyPlaces -Places=<accuracy_places.json> -Ground=<carved.r16> [-Network=<net_prepared.json>] -Regions=<regions.json> -Region=<id> [-Report=<file.md>]
	 * The places of Data/Regions/<region>/accuracy_places.json (written by scratch/accuracy/make_accuracy_places.py; Docs/MAP_ACCURACY.md) against the finished map:
	 *   A01 the C++ projection puts every place where the Python projection does (limit 0.5 real m: the two implementations of geo.py must stay one),
	 *   A02 the carved ground at the place is within its altitude tolerance of the true altitude (places listed as known misses are excluded),
	 *   A03 no height moved by more than 100 m from the value measured when the file was written (a shifted or rescaled heightmap, a wrong zScale),
	 *   A04 every town with a road tolerance has a game road within it (towns listed as known far are excluded).
	 */
	int32 AccuracyPlacesMain(const FString& Params)
	{
		FString PlacesFile, GroundFile, NetFile, RegionsFile, RegionId, ReportFile;
		FParse::Value(*Params, TEXT("Places="), PlacesFile);
		FParse::Value(*Params, TEXT("Ground="), GroundFile);
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), RegionId);
		FParse::Value(*Params, TEXT("Report="), ReportFile);
		if (PlacesFile.IsEmpty() || GroundFile.IsEmpty() || RegionsFile.IsEmpty() || RegionId.IsEmpty())
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=AccuracyPlaces -Places=<accuracy_places.json> -Ground=<carved.r16> [-Network=<net_prepared.json>] -Regions=<regions.json> -Region=<id> [-Report=<md>]"));
			return 2;
		}
		FString Error;
		FHtsGeoRef Geo;
		if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, RegionId, Geo.Lat0, Geo.Lon0, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("accuracy: %s"), *Error); return 3; }
		Geo.Update();
		TArray<FAccuracyPlace> Places;
		if (!LoadPlaces(PlacesFile, Places, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("accuracy: %s"), *Error); return 3; }
		FHtsHeightField Ground;
		if (!FHtsHeightField::LoadR16(GroundFile, Geo, Ground, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("accuracy: %s"), *Error); return 3; }
		FHtsRoadNetwork Net;
		const bool bNet = !NetFile.IsEmpty() && Net.LoadJson(NetFile, Error);
		if (!NetFile.IsEmpty() && !bNet) { UE_LOG(LogHtsWorldGen, Error, TEXT("accuracy: %s"), *Error); return 3; }

		FHtsAcceptanceReport Rep;
		double MaxProj = 0.0; FString ProjAt;
		int32 BadAlt = 0, Drift = 0, FarTowns = 0, NAlt = 0, NRoad = 0; FString AltEx, DriftEx, FarEx;
		for (const FAccuracyPlace& P : Places)
		{
			const FVector2d G = Geo.LatLonToGame(P.Lat, P.Lon);
			const double Miss = FVector2d::Distance(G, FVector2d(P.X, P.Y)) * Geo.HScale;
			if (Miss > MaxProj) { MaxProj = Miss; ProjAt = FString::Printf(TEXT("%s %.2f m"), *P.Name, Miss); }
			if (P.bHasAlt)
			{
				++NAlt;
				const double Err = Ground.At(G.X, G.Y) * Geo.VScale - P.AltM;
				if (!P.bKnownMiss && FMath::Abs(Err) > P.AltTolM) { ++BadAlt; if (BadAlt <= 4) AltEx += FString::Printf(TEXT("%s %+.0f m; "), *P.Name, Err); }
				if (FMath::Abs(Err - P.ExpectedErrM) > 100.0) { ++Drift; if (Drift <= 4) DriftEx += FString::Printf(TEXT("%s %+.0f (was %+.0f); "), *P.Name, Err, P.ExpectedErrM); }
			}
			if (bNet && P.RoadTolM > 0.0)
			{
				++NRoad;
				const double D = NearestRoad(Net, G.X, G.Y, 4) * Geo.HScale;
				if (!P.bKnownFar && D > P.RoadTolM) { ++FarTowns; if (FarTowns <= 4) FarEx += FString::Printf(TEXT("%s %.0f m; "), *P.Name, D); }
			}
		}
		AddTest(Rep, TEXT("A01"), TEXT("C++ and Python projection agree on every reference place"), MaxProj, 0.5, TEXT("real m (worst)"), ProjAt);
		AddTest(Rep, TEXT("A02"), TEXT("carved ground within its altitude tolerance at the reference places"), BadAlt, 0, TEXT("places"), AltEx);
		AddTest(Rep, TEXT("A03"), TEXT("no reference height moved by more than 100 m since the baseline"), Drift, 0, TEXT("places"), DriftEx);
		if (bNet) AddTest(Rep, TEXT("A04"), TEXT("every reference town has a game road within its tolerance"), FarTowns, 0, TEXT("towns"), FarEx);
		UE_LOG(LogHtsWorldGen, Log, TEXT("accuracy: %d places, %d with an altitude, %d with a road tolerance\n%s"), Places.Num(), NAlt, NRoad, *Rep.Table());
		if (!ReportFile.IsEmpty()) Rep.WriteMarkdown(FPaths::ConvertRelativePathToFull(ReportFile));
		return Rep.Failed() ? 5 : 0;
	}

	FHtsCommandRegistrar GAccuracyPlaces(TEXT("AccuracyPlaces"), &AccuracyPlacesMain);
}
