#include "HtsAcceptance.h"

#include "HtsRoadClasses.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

bool HtsLoadOsmBaseline(const FString& RoadsJson, const FHtsGeoRef& Geo, FHtsRoadNetwork& Out, FString& OutError)
{
	Out = FHtsRoadNetwork();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *RoadsJson)) { OutError = FString::Printf(TEXT("cannot read %s"), *RoadsJson); return false; }
	Bytes.Add(0);
	rapidjson::Document D;
	D.ParseInsitu<rapidjson::kParseFullPrecisionFlag>(reinterpret_cast<char*>(Bytes.GetData()));
	if (D.HasParseError() || !D.IsObject() || !D.HasMember("elements") || !D["elements"].IsArray()) { OutError = FString::Printf(TEXT("%s is not an ExtractOsm roads.json (no elements)"), *RoadsJson); return false; }
	for (const auto& E : D["elements"].GetArray())
	{
		if (!E.IsObject() || !E.HasMember("tags") || !E.HasMember("geometry") || !E.HasMember("id") || !E["geometry"].IsArray()) continue;
		const auto& T = E["tags"];
		if (!T.IsObject() || !T.HasMember("highway") || !T["highway"].IsString()) continue;
		const int32 Cls = FHtsRoadClasses::FromHighway(UTF8_TO_TCHAR(T["highway"].GetString()));
		if (Cls < 0) continue;                                      // footway, path, cycleway ...: no road
		FHtsRoad R;
		R.Cls = Cls;
		R.WayId = E["id"].GetInt64();
		R.Uid = Out.Roads.Num();
		R.Width = FHtsRoadClasses::Get(Cls).Width;
		for (const auto& G : E["geometry"].GetArray())
		{
			if (!G.IsObject() || !G.HasMember("lat") || !G.HasMember("lon")) continue;
			const double La = G["lat"].GetDouble(), Lo = G["lon"].GetDouble();
			if (!(FMath::Abs(La) <= 90.0 && FMath::Abs(Lo) <= 180.0)) continue;
			const FVector2d P = Geo.LatLonToGame(La, Lo);
			R.Pts.Add(FVector3d(P.X, P.Y, 0.0));
		}
		if (R.Pts.Num() >= 2) Out.Roads.Add(MoveTemp(R));
	}
	Out.Reindex();
	return true;
}
