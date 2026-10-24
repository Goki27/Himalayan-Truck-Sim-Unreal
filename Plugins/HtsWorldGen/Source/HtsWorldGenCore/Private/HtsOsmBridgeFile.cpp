#include "HtsOsmBridgeFile.h"

#include "HtsEnvJson.h"
#include "HtsJsonText.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "RapidJsonIncludes.h"

#include <cmath>

// the lengths are summed and compared the way numpy does: every float operation rounds as written
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

namespace
{
	const rapidjson::Value* Member(const rapidjson::Value& V, const char* Key)
	{
		if (!V.IsObject()) return nullptr;
		const auto It = V.FindMember(Key);
		return It == V.MemberEnd() ? nullptr : &It->value;
	}

	FString TagText(const rapidjson::Value* Tags, const char* Key)
	{
		const rapidjson::Value* V = Tags ? Member(*Tags, Key) : nullptr;
		return V && V->IsString() ? FString(UTF8_TO_TCHAR(V->GetString())) : FString();
	}

	/** shortcut: no underscores like Python's int("1_0"), and a layer clamps at 1,000,000; upgrade if a map ever tags that. int(text) of Python for a layer tag: optional blanks and sign, digits; anything else (a list "1;2", "yes") is the ValueError that osm_bridges.py turns into 0. */
	int32 LayerOf(const FString& Text)
	{
		const FString T = Text.TrimStartAndEnd();
		if (T.IsEmpty()) return 0;
		int32 At = (T[0] == TEXT('-') || T[0] == TEXT('+')) ? 1 : 0;
		if (At >= T.Len()) return 0;
		int64 V = 0;
		for (int32 I = At; I < T.Len(); ++I)
		{
			if (T[I] < TEXT('0') || T[I] > TEXT('9')) return 0;
			V = FMath::Min<int64>(V * 10 + (T[I] - TEXT('0')), 1000000);                     // no layer is that high; keeps the number in range
		}
		return static_cast<int32>(T[0] == TEXT('-') ? -V : V);
	}
}

bool FHtsOsmBridgeFile::Extract(const FString& RoadsFile, const FHtsGeoRef& Geo, TArray<FHtsOsmBridgeWay>& Out, TArray<FString>& OutSkipped, FString& Err)
{
	using namespace HtsEnv;
	Out.Reset();
	OutSkipped.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document D;
	if (!ParseFile(RoadsFile, Bytes, D, Err)) return false;
	const rapidjson::Value* Elements = Member(D, "elements");
	if (!Elements || !Elements->IsArray()) { Err = FString::Printf(TEXT("%s has no list \"elements\""), *RoadsFile); return false; }
	const double Limit = (Geo.LandscapeVerts - 1) * Geo.LandscapeQuadM * 0.5 - 3.0;           // the landscape square around the map centre, less a margin
	TSet<int64> Seen;
	int32 NotRoad = 0, NoGeometry = 0, TooShort = 0, Outside = 0;
	for (const rapidjson::Value& E : Elements->GetArray())
	{
		const rapidjson::Value* TypeV = Member(E, "type");
		const rapidjson::Value* Tags = Member(E, "tags");
		if (!TypeV || !TypeV->IsString() || FCStringAnsi::Strcmp(TypeV->GetString(), "way") != 0 || !Tags || !Tags->IsObject()) continue;
		const FString Kind = TagText(Tags, "bridge");
		if (Kind.IsEmpty() || Kind.Equals(TEXT("no"), ESearchCase::CaseSensitive)) continue;
		const FString Highway = TagText(Tags, "highway");
		const int32 Cls = Highway.Equals(Highway.ToLower(), ESearchCase::CaseSensitive) ? FHtsRoadClasses::FromHighway(Highway) : -1;          // (FromHighway ignores the case, osm_bridges.py did not: "Primary" is no highway value)
		if (Cls < 0) { ++NotRoad; continue; }
		const rapidjson::Value* G = Member(E, "geometry");
		const rapidjson::Value* IdV = Member(E, "id");
		if (!G || !G->IsArray() || G->Size() < 2 || !IdV || !IdV->IsInt64() || Seen.Contains(IdV->GetInt64())) { ++NoGeometry; continue; }
		TArray<FVector2d> Real;
		bool bNumbers = true;
		for (const rapidjson::Value& P : G->GetArray())
		{
			const rapidjson::Value* La = Member(P, "lat");
			const rapidjson::Value* Lo = Member(P, "lon");
			if (!La || !Lo || !La->IsNumber() || !Lo->IsNumber()) { bNumbers = false; break; }
			Real.Add(Geo.LatLonToReal(La->GetDouble(), Lo->GetDouble()));
		}
		if (!bNumbers) { ++NoGeometry; continue; }
		Seen.Add(IdV->GetInt64());
		TArray<double> Steps;
		for (int32 I = 1; I < Real.Num(); ++I) Steps.Add(std::hypot(Real[I].X - Real[I - 1].X, Real[I].Y - Real[I - 1].Y));
		const double Length = HtsRoadBuildMath::NpSum(Steps.GetData(), Steps.Num());
		if (Length < 1.0) { ++TooShort; continue; }
		FHtsOsmBridgeWay B;
		B.Pts.Reserve(Real.Num());
		for (const FVector2d& R : Real) B.Pts.Add(FVector2d(R.X / Geo.HScale, -R.Y / Geo.HScale));
		const FVector2d& Mid = B.Pts[B.Pts.Num() / 2];
		if (std::fabs(Mid.X) > Limit || std::fabs(Mid.Y) > Limit) { ++Outside; continue; }
		B.Id = IdV->GetInt64();
		B.Cls = Cls;
		B.Highway = Highway;
		B.Real = Length;
		const FString NameEn = TagText(Tags, "name:en");
		B.Name = !NameEn.IsEmpty() ? NameEn : TagText(Tags, "name");
		B.Ref = TagText(Tags, "ref");
		B.Layer = LayerOf(TagText(Tags, "layer"));
		B.Kind = Kind;
		Out.Add(MoveTemp(B));
	}
	Out.Sort([](const FHtsOsmBridgeWay& A, const FHtsOsmBridgeWay& B) { return A.Id < B.Id; });
	if (NotRoad) OutSkipped.Add(FString::Printf(TEXT("not a road of the game: %d"), NotRoad));
	if (NoGeometry) OutSkipped.Add(FString::Printf(TEXT("no geometry or a repeat: %d"), NoGeometry));
	if (TooShort) OutSkipped.Add(FString::Printf(TEXT("shorter than 1 m: %d"), TooShort));
	if (Outside) OutSkipped.Add(FString::Printf(TEXT("outside the landscape: %d"), Outside));
	return true;
}

bool FHtsOsmBridgeFile::Write(const FString& File, const FString& Region, const FHtsGeoRef& Geo, const TArray<FHtsOsmBridgeWay>& Bridges, FString& Err)
{
	using namespace HtsEnv;
	using HtsRoadBuildIoImpl::Put;
	TArray<char> J;
	Put(J, "{\"region\":");
	PutPyString(J, Region);
	Put(J, ",\"h_scale\":");
	PutPyFloat(J, Geo.HScale);
	Put(J, ",\"count\":");
	HtsRoadBuildIoImpl::PutInt(J, Bridges.Num());
	Put(J, ",\"bridges\":[");
	for (int32 I = 0; I < Bridges.Num(); ++I)
	{
		const FHtsOsmBridgeWay& B = Bridges[I];
		if (I) Put(J, ",");
		Put(J, "{\"id\":"); HtsRoadBuildIoImpl::PutInt(J, B.Id);
		Put(J, ",\"cls\":"); HtsRoadBuildIoImpl::PutInt(J, B.Cls);
		Put(J, ",\"hw\":"); PutPyString(J, B.Highway);
		Put(J, ",\"real\":"); HtsRoadBuildIoImpl::PutDouble(J, B.Real, 1);
		Put(J, ",\"name\":"); PutPyString(J, B.Name);
		Put(J, ",\"ref\":"); PutPyString(J, B.Ref);
		Put(J, ",\"layer\":"); HtsRoadBuildIoImpl::PutInt(J, B.Layer);
		Put(J, ",\"kind\":"); PutPyString(J, B.Kind);
		Put(J, ",\"pts\":[");
		for (int32 K = 0; K < B.Pts.Num(); ++K)
		{
			if (K) Put(J, ",");
			Put(J, "["); HtsRoadBuildIoImpl::PutDouble(J, B.Pts[K].X, 2); Put(J, ","); HtsRoadBuildIoImpl::PutDouble(J, B.Pts[K].Y, 2); Put(J, "]");
		}
		Put(J, "]}");
	}
	Put(J, "]}");
	return WriteBytes(File, J, Err);
}
