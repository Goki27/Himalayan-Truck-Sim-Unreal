#include "HtsBuildings.h"

#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "RapidJsonIncludes.h"

namespace
{
	double Num(const rapidjson::Value& V, const char* Key, double Default = 0.0)
	{
		const auto It = V.FindMember(Key);
		return (It != V.MemberEnd() && It->value.IsNumber()) ? It->value.GetDouble() : Default;
	}

	FString Str(const rapidjson::Value& V, const char* Key)
	{
		const auto It = V.FindMember(Key);
		if (It == V.MemberEnd()) return FString();
		if (It->value.IsString()) return FString(UTF8_TO_TCHAR(It->value.GetString()));
		if (It->value.IsInt64()) return FString::Printf(TEXT("%lld"), static_cast<long long>(It->value.GetInt64()));
		return FString();
	}

	bool PairOf(const rapidjson::Value& V, const char* Key, double& OutA, double& OutB)
	{
		const auto It = V.FindMember(Key);
		if (It == V.MemberEnd() || !It->value.IsArray() || It->value.Size() < 2 || !It->value[0].IsNumber() || !It->value[1].IsNumber()) return false;
		OutA = It->value[0].GetDouble();
		OutB = It->value[1].GetDouble();
		return true;
	}

	bool ParseFile(const FString& File, TArray<uint8>& Bytes, rapidjson::Document& Doc, FString& OutError)
	{
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			OutError = FString::Printf(TEXT("cannot read %s"), *File);
			return false;
		}
		Bytes.Add(0);
		Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
		if (Doc.HasParseError())
		{
			OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset()));
			return false;
		}
		return true;
	}

	/** A colour given as sRGB 0..1 in the files is a linear multiplier here. */
	FLinearColor FromSrgb(double R, double G, double B)
	{
		return FLinearColor(static_cast<float>(FMath::Pow(FMath::Max(R, 0.0), 2.2)), static_cast<float>(FMath::Pow(FMath::Max(G, 0.0), 2.2)), static_cast<float>(FMath::Pow(FMath::Max(B, 0.0), 2.2)), 1.0f);
	}

	EHtsBuildingKind KindOf(const FString& S)
	{
		if (S.Equals(TEXT("shop"), ESearchCase::IgnoreCase)) return EHtsBuildingKind::Shop;
		if (S.Equals(TEXT("stall"), ESearchCase::IgnoreCase)) return EHtsBuildingKind::Stall;
		return EHtsBuildingKind::House;
	}

	FString JsonEscape(const FString& S)
	{
		FString Out;
		for (const TCHAR C : S)
		{
			if (C == TEXT('"') || C == TEXT('\\')) { Out.AppendChar(TEXT('\\')); Out.AppendChar(C); }
			else if (C >= 32) Out.AppendChar(C);
		}
		return Out;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------- options

FHtsBuildingOptions::FHtsBuildingOptions()
{
	auto Add = [this](const TCHAR* Type, double Radius, int32 Min, int32 Max, double Shops, double Market, int32 OsmFull)
	{
		FHtsSettlementSpec S;
		S.RadiusM = Radius; S.MinBuildings = Min; S.MaxBuildings = Max; S.ShopShare = Shops; S.MarketRadiusM = Market; S.OsmFull = OsmFull;
		Settlement.Add(Type, S);
	};
	//  type                radius  min  max  shops market osm
	Add(TEXT("city"),              320.0, 120, 520, 0.55, 80.0, 3000);
	Add(TEXT("town"),              210.0,  50, 200, 0.50, 55.0, 600);
	Add(TEXT("suburb"),            120.0,  20,  70, 0.30,  0.0, 300);
	Add(TEXT("village"),           110.0,   8,  40, 0.20,  0.0, 60);
	Add(TEXT("hamlet"),             48.0,   2,   9, 0.10,  0.0, 20);
	Add(TEXT("isolated_dwelling"),  30.0,   1,   2, 0.00,  0.0, 3);
	Add(TEXT("locality"),           60.0,   2,   8, 0.10,  0.0, 15);
}

void FHtsBuildingOptions::ParseParams(const FString& Params)
{
	int32 I = 0;
	float F = 0.f;
	if (FParse::Value(*Params, TEXT("BuildSeed="), I)) Seed = I;
	if (FParse::Value(*Params, TEXT("BuildDensity="), F)) Density = F;
	if (FParse::Value(*Params, TEXT("BuildRoadGap="), F)) RoadGapM = F;
	if (FParse::Value(*Params, TEXT("BuildMaxCarve="), F)) MaxCarveM = F;
	if (FParse::Value(*Params, TEXT("BuildBuildingGap="), F)) BuildingGapM = F;
	if (FParse::Value(*Params, TEXT("BuildMaxPerPlace="), I)) MaxPerPlace = I;
	if (FParse::Param(*Params, TEXT("BuildNoTerraces"))) bTerraces = false;
	if (FParse::Value(*Params, TEXT("BuildHillCut="), F)) HillCutFactor = F;
	if (FParse::Value(*Params, TEXT("BuildHillBoost="), F)) HillBoost = F;
	if (FParse::Value(*Params, TEXT("BuildMaxRows="), I)) MaxRows = I;
	if (FParse::Param(*Params, TEXT("BuildNoRows"))) bRows = false;
	if (FParse::Param(*Params, TEXT("BuildNoWalls"))) bWalls = false;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------- inputs

TArray<FHtsBuildingKit> FHtsBuildingInputs::DefaultKits()
{
	const TArray<FLinearColor> Pale = {
		FromSrgb(1.00, 0.97, 0.90), FromSrgb(1.00, 0.93, 0.76), FromSrgb(1.00, 0.95, 0.66), FromSrgb(0.84, 0.94, 0.80), FromSrgb(0.80, 0.90, 1.00),
		FromSrgb(1.00, 0.83, 0.86), FromSrgb(1.00, 0.86, 0.72), FromSrgb(0.95, 0.82, 0.55), FromSrgb(0.88, 0.86, 0.95), FromSrgb(0.93, 0.86, 0.72) };
	const TArray<FLinearColor> Neutral = { FromSrgb(1.00, 1.00, 1.00), FromSrgb(1.00, 0.96, 0.90), FromSrgb(0.92, 0.98, 1.00), FromSrgb(0.98, 0.92, 0.85) };
	const TArray<float> Hues = { 0.0f, 0.08f, -0.12f, -0.22f, 0.30f, 0.42f };

	auto Make = [](const TCHAR* Mesh, EHtsBuildingKind Kind, double Hx, double Hy, double Height, double WHill, double WPlain, double MaxRange)
	{
		FHtsBuildingKit K;
		K.Mesh = Mesh; K.Kind = Kind; K.HalfX = Hx; K.HalfY = Hy; K.Height = Height; K.WeightHill = WHill; K.WeightPlain = WPlain; K.MaxRangeM = MaxRange;
		K.Asset = FString::Printf(TEXT("/Game/HimalayanTruckSim/Indian/Village/%s"), Mesh);
		return K;
	};
	TArray<FHtsBuildingKit> Out;
	{
		FHtsBuildingKit K = Make(TEXT("SM_IN_House_Village_B"), EHtsBuildingKind::House, 4.18, 5.68, 6.5, 1.0, 0.3, 1.4);
		K.Tints = Pale; K.WallMode = 0; Out.Add(K);
	}
	{
		FHtsBuildingKit K = Make(TEXT("SM_IN_House_Village_C"), EHtsBuildingKind::House, 4.11, 4.08, 5.0, 0.9, 0.5, 1.3);
		K.Tints = Neutral; K.WallMode = 2; Out.Add(K);
	}
	{
		FHtsBuildingKit K = Make(TEXT("SM_IN_House_Plains_A"), EHtsBuildingKind::House, 5.02, 6.03, 6.5, 0.0, 1.0, 1.4);
		K.Tints = Pale; K.WallMode = 0; Out.Add(K);
	}
	{
		FHtsBuildingKit K = Make(TEXT("SM_IN_Shop_TinShed_A"), EHtsBuildingKind::Shop, 2.92, 2.98, 3.6, 0.8, 0.6, 1.0);
		K.HueShifts = Hues; K.WallMode = 1; K.Tints = Neutral; K.MaxCutM = 2.0; Out.Add(K);
	}
	{
		FHtsBuildingKit K = Make(TEXT("SM_IN_Shop_Kirana_A"), EHtsBuildingKind::Shop, 3.83, 2.71, 4.0, 0.7, 0.9, 1.0);
		K.HueShifts = Hues; K.WallMode = 1; K.Tints = Neutral; K.MaxCutM = 2.0; Out.Add(K);
	}
	{
		FHtsBuildingKit K = Make(TEXT("SM_IN_Shop_TeaStall_A"), EHtsBuildingKind::Stall, 1.24, 0.57, 3.2, 0.5, 0.4, 0.35);
		K.SetbackMinM = 0.1; K.SetbackMaxM = 1.0; K.MaxOffsetM = 2.5; K.CullM = 450.0; K.Tints = Pale; K.WallMode = 0; K.bTerrace = false; Out.Add(K);
	}
	return Out;
}

bool FHtsBuildingInputs::LoadKits(const FString& File, FString& OutError)
{
	Kits.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(File, Bytes, Doc, OutError)) return false;
	const auto It = Doc.IsObject() ? Doc.FindMember("kits") : Doc.MemberEnd();
	if (!Doc.IsObject() || It == Doc.MemberEnd() || !It->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no kits array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		FHtsBuildingKit K;
		K.Mesh = Str(E, "mesh");
		K.Asset = Str(E, "asset");
		K.Kind = KindOf(Str(E, "kind"));
		PairOf(E, "half", K.HalfX, K.HalfY);
		K.Height = Num(E, "height", K.Height);
		K.FrontYawDeg = Num(E, "front_yaw", 0.0);
		K.WeightHill = Num(E, "weight_hill", 1.0);
		K.WeightPlain = Num(E, "weight_plain", 1.0);
		PairOf(E, "scale", K.ScaleMin, K.ScaleMax);
		K.AspectJitter = Num(E, "aspect", K.AspectJitter);
		K.MaxRangeM = Num(E, "max_range", K.MaxRangeM);
		K.MaxCutM = Num(E, "max_cut", K.MaxCutM);
		const auto TerIt = E.FindMember("terrace");
		if (TerIt != E.MemberEnd() && TerIt->value.IsBool()) K.bTerrace = TerIt->value.GetBool();
		PairOf(E, "setback", K.SetbackMinM, K.SetbackMaxM);
		K.MaxOffsetM = Num(E, "max_offset", K.MaxOffsetM);
		K.CullM = Num(E, "cull", K.CullM);
		K.WallMode = static_cast<int32>(Num(E, "wall_mode", 0.0));
		const auto TintIt = E.FindMember("tints");
		if (TintIt != E.MemberEnd() && TintIt->value.IsArray())
		{
			for (const rapidjson::Value& T : TintIt->value.GetArray())
			{
				if (T.IsArray() && T.Size() >= 3) K.Tints.Add(FromSrgb(T[0].GetDouble(), T[1].GetDouble(), T[2].GetDouble()));
			}
		}
		const auto HueIt = E.FindMember("hue_shifts");
		if (HueIt != E.MemberEnd() && HueIt->value.IsArray())
		{
			for (const rapidjson::Value& H : HueIt->value.GetArray()) { if (H.IsNumber()) K.HueShifts.Add(static_cast<float>(H.GetDouble())); }
		}
		if (K.Mesh.IsEmpty()) continue;
		Kits.Add(MoveTemp(K));
	}
	if (Kits.Num() == 0)
	{
		OutError = FString::Printf(TEXT("%s: no kit in the file"), *File);
		return false;
	}
	return true;
}

bool FHtsBuildingInputs::LoadPlaces(const FString& File, FString& OutError)
{
	Places.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(File, Bytes, Doc, OutError)) return false;
	const auto It = Doc.IsObject() ? Doc.FindMember("places") : Doc.MemberEnd();
	if (!Doc.IsObject() || It == Doc.MemberEnd() || !It->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no places array"), *File);
		return false;
	}
	Places.Reserve(It->value.Size());
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		FHtsBuildingPlace P;
		P.Id = Str(E, "id");
		P.Name = Str(E, "name");
		P.Type = Str(E, "type");
		P.X = Num(E, "x"); P.Y = Num(E, "y"); P.Z = Num(E, "z");
		P.Population = static_cast<int32>(Num(E, "population"));
		P.Importance = static_cast<int32>(Num(E, "importance", 4.0));
		P.OsmBuildings = static_cast<int32>(Num(E, "bld"));
		P.Commercial = static_cast<int32>(Num(E, "com"));
		Places.Add(MoveTemp(P));
	}
	// census figures for towns whose population the data lacks (the hills are barely mapped: Nainital has none and 58 mapped buildings, so its building count fell to the minimum of a town): the file next to the places,
	// {"populations": {"Nainital": 41000, ...}}, applied to cities and towns of that name; the number of buildings of a place follows log10 of its population (HtsBuildingPlacer WantOf)
	{
		const FString PopFile = FPaths::GetPath(File) / TEXT("places_population.json");
		TArray<uint8> PopBytes;
		rapidjson::Document PopDoc;
		FString PopError;
		if (IFileManager::Get().FileExists(*PopFile) && ParseFile(PopFile, PopBytes, PopDoc, PopError) && PopDoc.IsObject())
		{
			const auto Pm = PopDoc.FindMember("populations");
			if (Pm != PopDoc.MemberEnd() && Pm->value.IsObject())
			{
				int32 Applied = 0;
				for (FHtsBuildingPlace& Pl : Places)
				{
					if (Pl.Type != TEXT("city") && Pl.Type != TEXT("town")) continue;
					const FTCHARToUTF8 Key(*Pl.Name);
					const auto V = Pm->value.FindMember(Key.Get());
					if (V != Pm->value.MemberEnd() && V->value.IsNumber()) { Pl.Population = static_cast<int32>(V->value.GetDouble()); ++Applied; }
				}
				UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: %d town populations taken from %s"), Applied, *PopFile);
			}
		}
	}
	return true;
}

bool FHtsBuildingInputs::LoadPois(const FString& File, FString& OutError)
{
	Pois.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(File, Bytes, Doc, OutError)) return false;
	const auto It = Doc.IsObject() ? Doc.FindMember("pois") : Doc.MemberEnd();
	if (!Doc.IsObject() || It == Doc.MemberEnd() || !It->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no pois array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		FHtsBuildingPoi P;
		P.Kind = Str(E, "kind");
		P.Name = Str(E, "name");
		P.X = Num(E, "x"); P.Y = Num(E, "y");
		Pois.Add(MoveTemp(P));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------- result

FString FHtsBuildingStats::ToString() const
{
	return FString::Printf(TEXT("%d buildings in %d of %d places (%d on terraces, %d of them in rows behind the road; %d retaining walls, %.0f m; %d places got less than half of what they asked for, %d market zones); %d spots tried, rejected: %d overlap, %d road, %d junction surface, %d water, %d landmark, %d too steep, %d on a carve face, %d neighbour shelf at another height, %d at the map edge; %.1f s"),
		Placed, PlacesWithBuildings, Places, Terraced, Rows, WallRuns, WallM, PlacesShort, Markets, Candidates, RejOverlap, RejRoad, RejPad, RejWater, RejLandmark, RejSlope, RejCarve, RejCouple, RejEdge, Seconds);
}

bool FHtsBuildingResult::WriteInstancesJson(const TArray<FHtsBuildingKit>& Kits, const FString& File, FString& OutError) const
{
	TArray<TArray<int32>> ByKit;
	ByKit.SetNum(Kits.Num());
	for (int32 I = 0; I < Instances.Num(); ++I)
	{
		if (Kits.IsValidIndex(Instances[I].Kit)) ByKit[Instances[I].Kit].Add(I);
	}
	FString Out;
	Out.Reserve(Instances.Num() * 120 + 1024);
	Out += TEXT("{");
	bool bFirstKit = true;
	for (int32 K = 0; K < Kits.Num(); ++K)
	{
		if (ByKit[K].Num() == 0) continue;
		if (!bFirstKit) Out += TEXT(",");
		bFirstKit = false;
		Out += FString::Printf(TEXT("\"%s\":["), *JsonEscape(Kits[K].Mesh));
		bool bFirst = true;
		for (const int32 Idx : ByKit[K])
		{
			const FHtsBuildingInstance& B = Instances[Idx];
			if (!bFirst) Out += TEXT(",");
			bFirst = false;
			Out += FString::Printf(TEXT("[%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]"), B.X, B.Y, B.Z, B.YawDeg, B.Sx, B.Sy, B.Sz, B.Tint.R, B.Tint.G, B.Tint.B, B.HueShift, B.Bright, B.Age, B.Tier);
		}
		Out += TEXT("]");
	}
	Out += TEXT("}");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("cannot write %s"), *File);
		return false;
	}
	return true;
}

bool FHtsBuildingResult::WriteReportJson(const TArray<FHtsBuildingKit>& Kits, const FString& File) const
{
	FString Out = FString::Printf(TEXT("{\n \"buildings\": %d,\n \"places\": %d,\n \"places_with_buildings\": %d,\n \"places_short\": %d,\n \"wanted\": %d,\n \"markets\": %d,\n \"spots_tried\": %d,\n \"terraced\": %d,\n \"rejected\": {\"overlap\": %d, \"road\": %d, \"junction\": %d, \"water\": %d, \"landmark\": %d, \"slope\": %d, \"carve_face\": %d, \"couple\": %d, \"edge\": %d},\n \"seconds\": %.1f,\n \"per_mesh\": {"),
		Stats.Placed, Stats.Places, Stats.PlacesWithBuildings, Stats.PlacesShort, Stats.Wanted, Stats.Markets, Stats.Candidates, Stats.Terraced, Stats.RejOverlap, Stats.RejRoad, Stats.RejPad, Stats.RejWater, Stats.RejLandmark, Stats.RejSlope, Stats.RejCarve, Stats.RejCouple, Stats.RejEdge, Stats.Seconds);
	for (int32 K = 0; K < Kits.Num(); ++K)
	{
		Out += FString::Printf(TEXT("%s\"%s\": %d"), K == 0 ? TEXT("") : TEXT(", "), *JsonEscape(Kits[K].Mesh), Stats.PerKit.IsValidIndex(K) ? Stats.PerKit[K] : 0);
	}
	Out += TEXT("},\n \"tests\": [");
	for (int32 T = 0; T < Acceptance.Tests.Num(); ++T)
	{
		const FHtsTestResult& R = Acceptance.Tests[T];
		Out += FString::Printf(TEXT("%s\n  {\"id\": \"%s\", \"name\": \"%s\", \"value\": %.3f, \"limit\": %.3f, \"unit\": \"%s\", \"pass\": %s}"), T == 0 ? TEXT("") : TEXT(","), *R.Id, *JsonEscape(R.Name), R.Value, R.Limit, *JsonEscape(R.Unit), R.bPass ? TEXT("true") : TEXT("false"));
	}
	Out += TEXT("\n ]\n}\n");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	return FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
