#include "HtsOsmExtract.h"

#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

FString FHtsOsmCompareResult::ToString() const
{
	FString S = FString::Printf(TEXT("reference %lld ways, candidate %lld ways, in both %lld; only in the candidate %lld, only in the reference (with a node in the box) %lld; tag differences %lld, geometry differences %lld, order differences %lld; ways with tags the reference has no key for %lld -> %s"),
		ReferenceWays, CandidateWays, Common, OnlyInCandidate, OnlyInReference, TagDiffs, GeometryDiffs, OrderDiffs, ExtraTagKeys, IsSame() ? TEXT("SAME") : TEXT("DIFFERENT"));
	for (const FString& E : Examples) S += TEXT("\n  ") + E;
	return S;
}

namespace
{
	/** A parsed roads.json: the "elements" array in place. */
	struct FRoadsFile
	{
		TArray<uint8> Bytes;
		rapidjson::Document Doc;
		const rapidjson::Value* Elements = nullptr;

		bool Load(const FString& File, FString& Err)
		{
			if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
			Bytes.Add(0);
			Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
			if (Doc.HasParseError() || !Doc.IsObject()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset())); return false; }
			const auto It = Doc.FindMember("elements");
			if (It == Doc.MemberEnd() || !It->value.IsArray()) { Err = FString::Printf(TEXT("%s: no elements array"), *File); return false; }
			Elements = &It->value;
			return true;
		}
	};

	int64 IdOf(const rapidjson::Value& E)
	{
		const auto It = E.FindMember("id");
		return (It != E.MemberEnd() && It->value.IsInt64()) ? It->value.GetInt64() : 0;
	}

	/** The nodes of a way inside the box, in order. */
	void PointsInBox(const rapidjson::Value& E, double S, double W, double N, double Ee, TArray<FVector2d>& Out)
	{
		Out.Reset();
		const auto It = E.FindMember("geometry");
		if (It == E.MemberEnd() || !It->value.IsArray()) return;
		for (const rapidjson::Value& P : It->value.GetArray())
		{
			const auto La = P.FindMember("lat"), Lo = P.FindMember("lon");
			if (La == P.MemberEnd() || Lo == P.MemberEnd()) continue;
			const double Lat = La->value.GetDouble(), Lon = Lo->value.GetDouble();
			if (Lat >= S && Lat <= N && Lon >= W && Lon <= Ee) Out.Add(FVector2d(Lat, Lon));
		}
	}

	void Tags(const rapidjson::Value& E, TArray<TPair<FString, FString>>& Out)
	{
		Out.Reset();
		const auto It = E.FindMember("tags");
		if (It == E.MemberEnd() || !It->value.IsObject()) return;
		for (auto M = It->value.MemberBegin(); M != It->value.MemberEnd(); ++M)
		{
			if (!M->name.IsString() || !M->value.IsString()) continue;
			Out.Add(TPair<FString, FString>(FString(UTF8_TO_TCHAR(M->name.GetString())), FString(UTF8_TO_TCHAR(M->value.GetString()))));
		}
	}
}

bool HtsOsm::CompareRoads(const FString& Reference, const FString& Candidate, double South, double West, double North, double East, FHtsOsmCompareResult& Out, FString& OutError)
{
	Out = FHtsOsmCompareResult();
	FRoadsFile Ref, Cand;
	if (!Ref.Load(Reference, OutError) || !Cand.Load(Candidate, OutError)) return false;
	Out.ReferenceWays = Ref.Elements->Size();
	Out.CandidateWays = Cand.Elements->Size();
	TMap<int64, int32> RefIndex;
	RefIndex.Reserve(Ref.Elements->Size());
	for (rapidjson::SizeType i = 0; i < Ref.Elements->Size(); ++i) RefIndex.Add(IdOf((*Ref.Elements)[i]), static_cast<int32>(i));
	TSet<int64> InCandidate;
	InCandidate.Reserve(Cand.Elements->Size());
	auto Note = [&](const FString& S) { if (Out.Examples.Num() < 12) Out.Examples.Add(S); };
	int32 LastRef = -1;
	TArray<FVector2d> A, B;
	TArray<TPair<FString, FString>> TagsA, TagsB;
	for (rapidjson::SizeType c = 0; c < Cand.Elements->Size(); ++c)
	{
		const rapidjson::Value& CE = (*Cand.Elements)[c];
		const int64 Id = IdOf(CE);
		InCandidate.Add(Id);
		const int32* Ri = RefIndex.Find(Id);
		if (!Ri) { ++Out.OnlyInCandidate; Note(FString::Printf(TEXT("way %lld is only in the candidate"), Id)); continue; }
		++Out.Common;
		if (*Ri < LastRef) { ++Out.OrderDiffs; Note(FString::Printf(TEXT("way %lld comes in another order"), Id)); } else LastRef = *Ri;
		const rapidjson::Value& RE = (*Ref.Elements)[static_cast<rapidjson::SizeType>(*Ri)];
		// tags: every tag of the reference, in its order, with its value; the candidate may have more keys
		Tags(RE, TagsA);
		Tags(CE, TagsB);
		TSet<FString> RefKeys;
		for (const TPair<FString, FString>& T : TagsA) RefKeys.Add(T.Key);
		TArray<TPair<FString, FString>> Filtered;
		bool bExtra = false;
		for (const TPair<FString, FString>& T : TagsB) { if (RefKeys.Contains(T.Key)) Filtered.Add(T); else bExtra = true; }
		if (bExtra) ++Out.ExtraTagKeys;
		bool bTagsSame = Filtered.Num() == TagsA.Num();
		for (int32 i = 0; bTagsSame && i < TagsA.Num(); ++i) bTagsSame = TagsA[i].Key == Filtered[i].Key && TagsA[i].Value == Filtered[i].Value;
		if (!bTagsSame) { ++Out.TagDiffs; Note(FString::Printf(TEXT("way %lld: the tags differ"), Id)); }
		// geometry: the nodes inside the box
		PointsInBox(RE, South, West, North, East, A);
		PointsInBox(CE, South, West, North, East, B);
		bool bGeom = A.Num() == B.Num();
		for (int32 i = 0; bGeom && i < A.Num(); ++i) bGeom = A[i].X == B[i].X && A[i].Y == B[i].Y;
		if (!bGeom) { ++Out.GeometryDiffs; Note(FString::Printf(TEXT("way %lld: %d nodes inside the box in the reference, %d in the candidate"), Id, A.Num(), B.Num())); }
	}
	for (rapidjson::SizeType i = 0; i < Ref.Elements->Size(); ++i)
	{
		const rapidjson::Value& RE = (*Ref.Elements)[i];
		const int64 Id = IdOf(RE);
		if (InCandidate.Contains(Id)) continue;
		PointsInBox(RE, South, West, North, East, A);
		if (A.Num() > 0) { ++Out.OnlyInReference; Note(FString::Printf(TEXT("way %lld has %d nodes inside the box and is not in the candidate"), Id, A.Num())); }
	}
	return true;
}
