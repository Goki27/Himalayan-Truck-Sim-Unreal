#include "HtsOsm.h"

#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

namespace
{
	const char* TagValue(const rapidjson::Value& Tags, const char* Key)
	{
		const auto It = Tags.FindMember(Key);
		if (It == Tags.MemberEnd() || !It->value.IsString()) return nullptr;
		return It->value.GetString();
	}

	FString Utf8(const char* S)
	{
		return S ? FString(UTF8_TO_TCHAR(S)) : FString();
	}

	bool OneOf(const char* S, std::initializer_list<const char*> List)
	{
		if (!S) return false;
		for (const char* L : List)
		{
			if (FCStringAnsi::Strcmp(S, L) == 0) return true;
		}
		return false;
	}
}

bool FHtsOsmReader::ReadOverpassJson(const FString& File, FHtsOsmData& Out, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *File);
		return false;
	}
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject())
	{
		OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset()));
		return false;
	}
	const auto ElementsIt = Doc.FindMember("elements");
	if (ElementsIt == Doc.MemberEnd() || !ElementsIt->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no elements array"), *File);
		return false;
	}
	const rapidjson::Value& Elements = ElementsIt->value;
	Out.ElementCount = static_cast<int32>(Elements.Size());
	Out.HighwayWays.Reset();
	for (rapidjson::SizeType i = 0; i < Elements.Size(); ++i)
	{
		const rapidjson::Value& E = Elements[i];
		const auto TypeIt = E.FindMember("type");
		if (TypeIt == E.MemberEnd() || !TypeIt->value.IsString() || FCStringAnsi::Strcmp(TypeIt->value.GetString(), "way") != 0) continue;
		const auto TagsIt = E.FindMember("tags");
		const auto GeomIt = E.FindMember("geometry");
		const auto NodesIt = E.FindMember("nodes");
		if (TagsIt == E.MemberEnd() || !TagsIt->value.IsObject() || GeomIt == E.MemberEnd() || !GeomIt->value.IsArray() || GeomIt->value.Empty()) continue;
		const rapidjson::Value& Tags = TagsIt->value;
		const char* Highway = TagValue(Tags, "highway");
		if (!Highway) continue;
		FHtsOsmWay W;
		const auto IdIt = E.FindMember("id");
		W.Id = (IdIt != E.MemberEnd() && IdIt->value.IsInt64()) ? IdIt->value.GetInt64() : 0;
		W.Highway = Utf8(Highway);
		W.Ref = Utf8(TagValue(Tags, "ref"));
		const char* NameEn = TagValue(Tags, "name:en");
		W.Name = Utf8(NameEn ? NameEn : TagValue(Tags, "name"));
		W.Surface = Utf8(TagValue(Tags, "surface"));
		W.Lanes = Utf8(TagValue(Tags, "lanes"));
		W.Oneway = Utf8(TagValue(Tags, "oneway"));
		W.Junction = Utf8(TagValue(Tags, "junction"));
		W.TrackType = Utf8(TagValue(Tags, "tracktype"));
		W.Smoothness = Utf8(TagValue(Tags, "smoothness"));
		W.bTunnel = OneOf(TagValue(Tags, "tunnel"), { "yes", "building_passage", "avalanche_protector" });
		W.bBridge = OneOf(TagValue(Tags, "bridge"), { "yes", "viaduct", "movable", "covered", "aqueduct" });
		const rapidjson::Value& Geom = GeomIt->value;
		const bool bHasIds = NodesIt != E.MemberEnd() && NodesIt->value.IsArray() && NodesIt->value.Size() == Geom.Size();
		W.LatLon.Reserve(Geom.Size());
		W.NodeIds.Reserve(Geom.Size());
		for (rapidjson::SizeType k = 0; k < Geom.Size(); ++k)
		{
			const rapidjson::Value& P = Geom[k];
			const auto LatIt = P.FindMember("lat");
			const auto LonIt = P.FindMember("lon");
			if (LatIt == P.MemberEnd() || LonIt == P.MemberEnd()) continue;            // a null entry (node outside the extract): skip the point
			W.LatLon.Add(FVector2d(LatIt->value.GetDouble(), LonIt->value.GetDouble()));
			W.NodeIds.Add(bHasIds ? NodesIt->value[k].GetInt64() : -static_cast<int64>(W.NodeIds.Num()) - 1);
		}
		if (W.LatLon.Num() < 2) continue;
		Out.HighwayWays.Add(MoveTemp(W));
	}
	Out.ReadSeconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("OSM: %d elements, %d highway ways read from %s in %.1f s"), Out.ElementCount, Out.HighwayWays.Num(), *File, Out.ReadSeconds);
	return true;
}
