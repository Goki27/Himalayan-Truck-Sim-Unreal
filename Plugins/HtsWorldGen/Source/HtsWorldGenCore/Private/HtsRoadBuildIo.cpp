#include "HtsRoadBuildIo.h"

#include "HtsJsonText.h"
#include "HtsRoadBuildMath.h"
#include "HtsWorldGenCore.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

#include <cmath>

using namespace HtsRoadBuildMath;

using namespace HtsRoadBuildIoImpl;

bool HtsRoadBuildIo::WriteRawNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, bool bTags, double StepM, FString& OutError)
{
	const int32 Block = 256;
	const int32 Blocks = (Roads.Num() + Block - 1) / Block;
	TArray<TArray<char>> Chunks;
	Chunks.SetNum(Blocks + 2);
	Put(Chunks[0], "{\"roads\": [\n");
	ParallelFor(Blocks, [&](int32 Bi)
	{
		TArray<char>& B = Chunks[Bi + 1];
		B.Reserve(Block * 4096);
		for (int32 ri = Bi * Block; ri < FMath::Min(Roads.Num(), (Bi + 1) * Block); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			Put(B, ri == 0 ? "" : ",\n");
			Put(B, "{\"cls\": "); PutInt(B, R.Cls);
			Put(B, ", \"ref\": "); PutString(B, R.Ref);
			Put(B, ", \"name\": "); PutString(B, R.Name);
			Put(B, ", \"dual\": "); PutBool(B, R.bDual);
			Put(B, ", \"width\": "); PutDouble(B, R.Width, 2);
			Put(B, ", \"real_m\": "); PutRounded(B, R.RealM, 1);
			Put(B, ", \"needs_switchbacks\": "); PutBool(B, R.bNeedsSwitchbacks);
			Put(B, ", \"a\": "); PutKey(B, R.KeyA);
			Put(B, ", \"b\": "); PutKey(B, R.KeyB);
			Put(B, ", \"surface\": "); PutString(B, R.Surface);
			Put(B, ", \"lanes\": "); PutString(B, R.Lanes);
			Put(B, ", \"tunnel\": "); PutBool(B, R.bTunnel);
			Put(B, ", \"bridge\": "); PutBool(B, R.bBridge);
			Put(B, ", \"roundabout\": "); PutBool(B, R.bRoundabout);
			Put(B, ", \"tracktype\": "); PutString(B, R.TrackType);
			Put(B, ", \"smoothness\": "); PutString(B, R.Smoothness);
			if (bTags)
			{
				if (R.Way != 0)
				{
					Put(B, ", \"way\": "); PutInt(B, R.Way);
					Put(B, ", \"way_off\": "); PutDouble(B, R.WayOff, 2);
					if (R.WayDir < 0) Put(B, ", \"way_dir\": -1");
				}
				if (R.MaxSpeed != 0) { Put(B, ", \"maxspeed\": "); PutInt(B, R.MaxSpeed); }
				if (R.OneWayDir != 0) { Put(B, ", \"oneway_dir\": "); PutInt(B, R.OneWayDir); }
				if (R.Access != 0) { Put(B, ", \"access\": "); PutInt(B, R.Access); }
				if (R.MaxWeight != 0.0) { Put(B, ", \"maxweight\": "); PutDouble(B, R.MaxWeight, 2); }
				if (R.MaxHeight != 0.0) { Put(B, ", \"maxheight\": "); PutDouble(B, R.MaxHeight, 2); }
			}
			Put(B, ", \"pts\": [");
			for (int32 k = 0; k < R.Pts.Num(); ++k)
			{
				Put(B, k == 0 ? "[" : ", [");
				PutRounded(B, R.Pts[k].X, 2); Put(B, ", ");
				PutRounded(B, R.Pts[k].Y, 2); Put(B, ", ");
				PutRounded(B, R.Pts[k].Z, 2);
				Put(B, "]");
			}
			Put(B, "], \"max_cut\": "); PutRounded(B, R.MaxCut, 2);
			Put(B, ", \"max_fill\": "); PutRounded(B, R.MaxFill, 2);
			if (R.bBridgedGap) Put(B, ", \"bridged_gap\": true");
			if (R.bTight) Put(B, ", \"tight\": true");
			if (R.Routed >= 0) Put(B, R.Routed ? ", \"routed\": true" : ", \"routed\": false");
			Put(B, "}");
		}
	});
	TArray<char>& Tail = Chunks.Last();
	Put(Tail, "], \"junctions\": [], \"step_m\": ");
	PutDouble(Tail, StepM, 2);
	Put(Tail, ", \"note\": \"game metres; x east, y south, z road surface\"}");
	return WriteChunks(File, Chunks, OutError);
}

bool HtsRoadBuildIo::WriteNumberedNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, double StepM, FString& OutError)
{
	TArray<TArray<char>> Chunks;
	Chunks.SetNum(2);
	TArray<char>& B = Chunks[0];
	Put(B, "{\"roads\": [\n");
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		Put(B, ri == 0 ? "" : ",\n");
		Put(B, "{\"uid\": "); PutInt(B, ri);
		Put(B, ", \"cls\": "); PutInt(B, R.Cls);
		Put(B, ", \"ref\": "); PutString(B, R.Ref);
		Put(B, ", \"name\": "); PutString(B, R.Name);
		Put(B, ", \"dual\": "); PutBool(B, R.bDual);
		Put(B, ", \"width\": "); PutDouble(B, R.Width, 2);
		Put(B, ", \"real_m\": "); PutRounded(B, R.RealM, 1);
		Put(B, ", \"a\": "); PutKey(B, R.KeyA);
		Put(B, ", \"b\": "); PutKey(B, R.KeyB);
		Put(B, ", \"surface\": "); PutString(B, R.Surface);
		Put(B, ", \"lanes\": "); PutString(B, R.Lanes);
		Put(B, ", \"tunnel\": "); PutBool(B, R.bTunnel);
		Put(B, ", \"bridge\": "); PutBool(B, R.bBridge);
		Put(B, ", \"roundabout\": "); PutBool(B, R.bRoundabout);
		Put(B, ", \"tracktype\": "); PutString(B, R.TrackType);
		Put(B, ", \"smoothness\": "); PutString(B, R.Smoothness);
		Put(B, ", \"link\": "); PutBool(B, R.Surface.EndsWith(TEXT("|link"), ESearchCase::CaseSensitive));
		Put(B, ", \"pts\": [");
		for (int32 k = 0; k < R.Pts.Num(); ++k)
		{
			Put(B, k == 0 ? "[" : ", [");
			PutRounded(B, R.Pts[k].X, 2); Put(B, ", ");
			PutRounded(B, R.Pts[k].Y, 2); Put(B, ", ");
			PutRounded(B, R.Pts[k].Z, 2);
			Put(B, "]");
		}
		Put(B, "]}");
	}
	TArray<char>& Tail = Chunks[1];
	Put(Tail, "], \"junctions\": [], \"step_m\": ");
	PutDouble(Tail, StepM, 2);
	Put(Tail, ", \"note\": \"game metres; x east, y south, z road surface; the numbered-road skeleton, no overlap removal\"}");
	return WriteChunks(File, Chunks, OutError);
}

bool HtsRoadBuildIo::WriteDropped(const FString& File, const TArray<FHtsDroppedRoad>& Dropped, FString& OutError)
{
	TArray<TArray<char>> Chunks;
	Chunks.SetNum(1);
	TArray<char>& B = Chunks[0];
	Put(B, "[");
	for (int32 i = 0; i < Dropped.Num(); ++i)
	{
		const FHtsDroppedRoad& D = Dropped[i];
		Put(B, i == 0 ? "" : ", ");
		Put(B, "{\"cls\": "); PutInt(B, D.Cls);
		Put(B, ", \"ref\": "); PutString(B, D.Ref);
		Put(B, ", \"frac\": "); PutRounded(B, D.Frac, 2);
		Put(B, ", \"len_m\": "); PutRounded(B, D.LenM, 1);
		Put(B, ", \"a\": "); PutKey(B, D.KeyA);
		Put(B, ", \"b\": "); PutKey(B, D.KeyB);
		Put(B, ", \"pts\": [");
		for (int32 k = 0; k < D.Pts.Num(); ++k)
		{
			Put(B, k == 0 ? "[" : ", [");
			PutRounded(B, D.Pts[k].X, 1); Put(B, ", ");
			PutRounded(B, D.Pts[k].Y, 1);
			Put(B, "]");
		}
		Put(B, "]}");
	}
	Put(B, "]");
	return WriteChunks(File, Chunks, OutError);
}

// ---- reading and comparing ---------------------------------------------------------------------------------------------------------------------------------

namespace HtsRoadBuildIoImpl
{
	struct FJsonFile
	{
		TArray<uint8> Bytes;
		rapidjson::Document Doc;

		bool Load(const FString& File, FString& Err)
		{
			if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
			Bytes.Add(0);
			Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
			if (Doc.HasParseError()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset())); return false; }
			return true;
		}
	};

	FString Str(const rapidjson::Value& O, const char* Key)
	{
		const auto It = O.FindMember(Key);
		return (It != O.MemberEnd() && It->value.IsString()) ? FString(UTF8_TO_TCHAR(It->value.GetString())) : FString();
	}
	double Num(const rapidjson::Value& O, const char* Key, double Default = 0.0)
	{
		const auto It = O.FindMember(Key);
		return (It != O.MemberEnd() && It->value.IsNumber()) ? It->value.GetDouble() : Default;
	}
	bool Flag(const rapidjson::Value& O, const char* Key)
	{
		const auto It = O.FindMember(Key);
		return It != O.MemberEnd() && It->value.IsBool() && It->value.GetBool();
	}
	void ReadKey(const rapidjson::Value& O, const char* Key, int64* Out)
	{
		const auto It = O.FindMember(Key);
		Out[0] = Out[1] = 0;
		if (It == O.MemberEnd() || !It->value.IsArray() || It->value.Size() < 2) return;
		Out[0] = static_cast<int64>(std::llround(It->value[0].GetDouble() * 1.0e7));
		Out[1] = static_cast<int64>(std::llround(It->value[1].GetDouble() * 1.0e7));
	}
	bool IsFake(const int64* K) { return K[0] < -100000000000LL; }

	bool LoadNetwork(const FString& File, TArray<FHtsBuiltRoad>& Roads, FString& Err)
	{
		FJsonFile J;
		if (!J.Load(File, Err)) return false;
		const auto It = J.Doc.IsObject() ? J.Doc.FindMember("roads") : J.Doc.MemberEnd();
		if (!J.Doc.IsObject() || It == J.Doc.MemberEnd() || !It->value.IsArray()) { Err = FString::Printf(TEXT("%s: no roads array"), *File); return false; }
		const rapidjson::Value& A = It->value;
		Roads.SetNum(A.Size());
		ParallelFor(static_cast<int32>(A.Size()), [&](int32 i)
		{
			const rapidjson::Value& E = A[static_cast<rapidjson::SizeType>(i)];
			FHtsBuiltRoad& R = Roads[i];
			R.Cls = static_cast<int32>(Num(E, "cls"));
			R.Ref = Str(E, "ref"); R.Name = Str(E, "name");
			R.bDual = Flag(E, "dual");
			R.Width = Num(E, "width");
			R.RealM = Num(E, "real_m");
			R.bNeedsSwitchbacks = Flag(E, "needs_switchbacks");
			ReadKey(E, "a", R.KeyA); ReadKey(E, "b", R.KeyB);
			R.Surface = Str(E, "surface"); R.Lanes = Str(E, "lanes");
			R.bTunnel = Flag(E, "tunnel"); R.bBridge = Flag(E, "bridge"); R.bRoundabout = Flag(E, "roundabout");
			R.TrackType = Str(E, "tracktype"); R.Smoothness = Str(E, "smoothness");
			R.MaxCut = Num(E, "max_cut"); R.MaxFill = Num(E, "max_fill");
			R.bBridgedGap = Flag(E, "bridged_gap");
			R.Uid = static_cast<int32>(Num(E, "uid", -1.0));
			{ const auto St = E.FindMember("structure"); if (St != E.MemberEnd() && St->value.IsString()) { R.bHasStructure = true; R.Structure = FString(UTF8_TO_TCHAR(St->value.GetString())); } }
			R.bTight = Flag(E, "tight");
			{ const auto Ro = E.FindMember("routed"); R.Routed = (Ro != E.MemberEnd() && Ro->value.IsBool()) ? (Ro->value.GetBool() ? 1 : 0) : -1; }
			R.Way = static_cast<int64>(Num(E, "way")); R.WayOff = Num(E, "way_off"); R.WayDir = static_cast<int32>(Num(E, "way_dir", 1.0));
			R.MaxSpeed = static_cast<int32>(Num(E, "maxspeed")); R.OneWayDir = static_cast<int32>(Num(E, "oneway_dir")); R.Access = static_cast<int32>(Num(E, "access"));
			R.MaxWeight = Num(E, "maxweight"); R.MaxHeight = Num(E, "maxheight");
			const auto P = E.FindMember("pts");
			if (P != E.MemberEnd() && P->value.IsArray())
			{
				R.Pts.SetNumUninitialized(P->value.Size());
				for (rapidjson::SizeType k = 0; k < P->value.Size(); ++k)
				{
					const rapidjson::Value& Pt = P->value[k];
					R.Pts[k] = FVector3d(Pt[0].GetDouble(), Pt[1].GetDouble(), Pt[2].GetDouble());
				}
			}
		});
		return true;
	}

	struct FDroppedRead { int32 Cls = 0; FString Ref; double Frac = 0, LenM = 0; int64 A[2] = {}, B[2] = {}; int32 Points = 0; };

	bool LoadDropped(const FString& File, TArray<FDroppedRead>& Out, FString& Err)
	{
		FJsonFile J;
		if (!J.Load(File, Err)) return false;
		if (!J.Doc.IsArray()) { Err = FString::Printf(TEXT("%s: not a list"), *File); return false; }
		for (const rapidjson::Value& E : J.Doc.GetArray())
		{
			FDroppedRead D;
			D.Cls = static_cast<int32>(Num(E, "cls")); D.Ref = Str(E, "ref"); D.Frac = Num(E, "frac"); D.LenM = Num(E, "len_m");
			ReadKey(E, "a", D.A); ReadKey(E, "b", D.B);
			const auto P = E.FindMember("pts");
			D.Points = (P != E.MemberEnd() && P->value.IsArray()) ? static_cast<int32>(P->value.Size()) : 0;
			Out.Add(MoveTemp(D));
		}
		return true;
	}

	struct FCand { int32 Index; bool bUsed = false; };
}

FString HtsRoadBuild::FCompareResult::ToString(double PointTolerance) const
{
	FString S = FString::Printf(TEXT("reference %lld roads, candidate %lld roads, matched %lld, only in the reference %lld, only in the candidate %lld, other order %lld; field differences %lld, point count differences %lld; points: largest difference %.4f m, over 0.011 m %lld roads, over 0.05 m %lld, over 0.5 m %lld, over 5 m %lld; max_cut difference %.3f, max_fill difference %.3f; dropped lists %lld / %lld, differences %lld; tags checked %lld, mismatches %lld, cut pieces %lld of which %lld start within 12 m of their way -> %s"),
		ReferenceRoads, CandidateRoads, Matched, OnlyInReference, OnlyInCandidate, OrderDiffs, FieldDiffs, PointCountDiffs, MaxPointDiff, PointsOver[0], PointsOver[1], PointsOver[2], PointsOver[3], MaxCutDiff, MaxFillDiff,
		DroppedReference, DroppedCandidate, DroppedDiffs, TagsChecked, TagMismatches, CutPieces, CutPiecesNear, IsSame(PointTolerance) ? TEXT("SAME") : TEXT("DIFFERENT"));
	for (const FString& E : Examples) S += TEXT("\n  ") + E;
	return S;
}

bool HtsRoadBuildIo::ReadRawNetwork(const FString& File, TArray<FHtsBuiltRoad>& Roads, FString& OutError)
{
	return HtsRoadBuildIoImpl::LoadNetwork(File, Roads, OutError);
}

bool HtsRoadBuildIo::ReadJunctions(const FString& File, TArray<HtsFinalizeState::FJunction>& Out, FString& OutError)
{
	using namespace HtsRoadBuildIoImpl;
	FJsonFile J;
	if (!J.Load(File, OutError)) return false;
	Out.Reset();
	const auto It = J.Doc.IsObject() ? J.Doc.FindMember("junctions") : J.Doc.MemberEnd();
	if (It == J.Doc.MemberEnd() || !It->value.IsArray()) return true;
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		HtsFinalizeState::FJunction Jn;
		Jn.X = Num(E, "x"); Jn.Y = Num(E, "y"); Jn.Z = Num(E, "z"); Jn.R = Num(E, "r"); Jn.W = Num(E, "w");
		Jn.N = static_cast<int32>(Num(E, "n")); Jn.Cls = static_cast<int32>(Num(E, "cls"));
		const auto Arms = E.FindMember("arms");
		if (Arms != E.MemberEnd() && Arms->value.IsArray())
		{
			for (const rapidjson::Value& A : Arms->value.GetArray()) Jn.Arms.Emplace(static_cast<int32>(A[0].GetInt()), static_cast<int32>(A[1].GetInt()));
		}
		Jn.CoreR = Num(E, "core_r");
		const auto Ends = E.FindMember("ends");
		if (Ends != E.MemberEnd() && Ends->value.IsArray())
		{
			for (const rapidjson::Value& A : Ends->value.GetArray()) Jn.Ends.Add(FVector4d(A[0].GetDouble(), A[1].GetDouble(), A[2].GetDouble(), A[3].GetDouble()));
		}
		const auto Curves = E.FindMember("curves");
		if (Curves != E.MemberEnd() && Curves->value.IsArray())
		{
			for (const rapidjson::Value& C : Curves->value.GetArray())
			{
				TArray<FVector3d>& Line = Jn.Curves.AddDefaulted_GetRef();
				for (const rapidjson::Value& P : C.GetArray()) Line.Add(FVector3d(P[0].GetDouble(), P[1].GetDouble(), P[2].GetDouble()));
			}
		}
		Out.Add(MoveTemp(Jn));
	}
	return true;
}

bool HtsRoadBuild::CompareNetworks(const FString& ReferenceFile, const FString& CandidateFile, FCompareResult& Out, FString& OutError, bool bExactKeys)
{
	Out = FCompareResult();
	TArray<FHtsBuiltRoad> Ref, Cand;
	if (!LoadNetwork(ReferenceFile, Ref, OutError) || !LoadNetwork(CandidateFile, Cand, OutError)) return false;
	Out.ReferenceRoads = Ref.Num();
	Out.CandidateRoads = Cand.Num();
	auto Note = [&](const FString& S) { if (Out.Examples.Num() < 16) Out.Examples.Add(S); };

	// candidate lists by (class, end nodes); a cut end has a fake node, which only says "cut"
	auto KeyOf = [bExactKeys](const FHtsBuiltRoad& R)
	{
		const bool Fa = IsFake(R.KeyA) && !bExactKeys, Fb = IsFake(R.KeyB) && !bExactKeys;
		return FString::Printf(TEXT("%d|%lld,%lld|%lld,%lld"), R.Cls, Fa ? 0LL : R.KeyA[0], Fa ? 0LL : R.KeyA[1], Fb ? 0LL : R.KeyB[0], Fb ? 0LL : R.KeyB[1]);
	};
	TMap<FString, TArray<FCand, TInlineAllocator<2>>> ByKey;
	ByKey.Reserve(Cand.Num());
	for (int32 i = 0; i < Cand.Num(); ++i) ByKey.FindOrAdd(KeyOf(Cand[i])).Add(FCand{ i, false });
	TBitArray<> CandMatched(false, Cand.Num());
	int32 LastCand = -1;
	for (int32 ri = 0; ri < Ref.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Ref[ri];
		TArray<FCand, TInlineAllocator<2>>* List = ByKey.Find(KeyOf(R));
		FCand* Best = nullptr;
		double BestD = 1.0e30;
		if (List)
		{
			for (FCand& C : *List)
			{
				if (C.bUsed) continue;
				const FHtsBuiltRoad& Cd = Cand[C.Index];
				if (R.Pts.Num() == 0 || Cd.Pts.Num() == 0) { if (!Best) Best = &C; continue; }
				const double D = FMath::Abs(Cd.Pts[0].X - R.Pts[0].X) + FMath::Abs(Cd.Pts[0].Y - R.Pts[0].Y) + FMath::Abs(Cd.Pts.Last().X - R.Pts.Last().X) + FMath::Abs(Cd.Pts.Last().Y - R.Pts.Last().Y);
				if (D < BestD) { BestD = D; Best = &C; }
			}
		}
		if (!Best || (BestD < 1.0e29 && BestD > 8.0))
		{
			++Out.OnlyInReference;
			Note(FString::Printf(TEXT("reference road %d (class %d, %.1f m) has no match in the candidate"), ri, R.Cls, R.RealM));
			continue;
		}
		Best->bUsed = true;
		CandMatched[Best->Index] = true;
		const FHtsBuiltRoad& C = Cand[Best->Index];
		++Out.Matched;
		if (Best->Index < LastCand) ++Out.OrderDiffs; else LastCand = Best->Index;
		bool bFields = R.bDual == C.bDual && R.Width == C.Width && R.bNeedsSwitchbacks == C.bNeedsSwitchbacks && R.Ref == C.Ref && R.Name == C.Name && R.Surface == C.Surface && R.Lanes == C.Lanes
			&& R.bTunnel == C.bTunnel && R.bBridge == C.bBridge && R.bRoundabout == C.bRoundabout && R.bTight == C.bTight && R.bBridgedGap == C.bBridgedGap && R.Routed == C.Routed && R.TrackType == C.TrackType && R.Smoothness == C.Smoothness && FMath::Abs(R.RealM - C.RealM) <= 0.1001;
		if (bExactKeys || (!IsFake(R.KeyA) && !IsFake(C.KeyA))) bFields = bFields && R.KeyA[0] == C.KeyA[0] && R.KeyA[1] == C.KeyA[1];
		if (bExactKeys || (!IsFake(R.KeyB) && !IsFake(C.KeyB))) bFields = bFields && R.KeyB[0] == C.KeyB[0] && R.KeyB[1] == C.KeyB[1];
		bFields = bFields && IsFake(R.KeyA) == IsFake(C.KeyA) && IsFake(R.KeyB) == IsFake(C.KeyB);
		if (!bFields) { ++Out.FieldDiffs; Note(FString::Printf(TEXT("road %d (class %d, %.1f m / %.1f m): a field differs"), ri, R.Cls, R.RealM, C.RealM)); }
		Out.MaxCutDiff = FMath::Max(Out.MaxCutDiff, FMath::Abs(R.MaxCut - C.MaxCut));
		Out.MaxFillDiff = FMath::Max(Out.MaxFillDiff, FMath::Abs(R.MaxFill - C.MaxFill));
		if (R.Pts.Num() != C.Pts.Num())
		{
			++Out.PointCountDiffs;
			Note(FString::Printf(TEXT("road %d (class %d, %.1f m): %d points in the reference, %d in the candidate"), ri, R.Cls, R.RealM, R.Pts.Num(), C.Pts.Num()));
			continue;
		}
		double Max = 0.0;
		for (int32 k = 0; k < R.Pts.Num(); ++k)
		{
			Max = FMath::Max(Max, FMath::Max3(FMath::Abs(R.Pts[k].X - C.Pts[k].X), FMath::Abs(R.Pts[k].Y - C.Pts[k].Y), FMath::Abs(R.Pts[k].Z - C.Pts[k].Z)));
		}
		Out.MaxPointDiff = FMath::Max(Out.MaxPointDiff, Max);
		if (Max > 0.011) ++Out.PointsOver[0];
		if (Max > 0.05) ++Out.PointsOver[1];
		if (Max > 0.5) { ++Out.PointsOver[2]; Note(FString::Printf(TEXT("road %d (class %d, %.1f m): points differ by %.3f m"), ri, R.Cls, R.RealM, Max)); }
		if (Max > 5.0) ++Out.PointsOver[3];
	}
	for (int32 ci = 0; ci < Cand.Num(); ++ci)
	{
		if (!CandMatched[ci]) { ++Out.OnlyInCandidate; Note(FString::Printf(TEXT("candidate road %d (class %d, %.1f m) has no match in the reference"), ci, Cand[ci].Cls, Cand[ci].RealM)); }
	}

	// the dropped lists next to the network files
	const FString RefDropped = FPaths::GetPath(ReferenceFile) / TEXT("kumaon_roads_dropped.json");
	const FString CandDropped = FPaths::GetPath(CandidateFile) / TEXT("kumaon_roads_dropped.json");
	if (IFileManager::Get().FileExists(*RefDropped) && IFileManager::Get().FileExists(*CandDropped))
	{
		TArray<FDroppedRead> A, B;
		if (!LoadDropped(RefDropped, A, OutError) || !LoadDropped(CandDropped, B, OutError)) return false;
		Out.DroppedReference = A.Num();
		Out.DroppedCandidate = B.Num();
		for (int32 i = 0; i < FMath::Min(A.Num(), B.Num()); ++i)
		{
			const bool bSame = A[i].Cls == B[i].Cls && A[i].Ref == B[i].Ref && FMath::Abs(A[i].Frac - B[i].Frac) < 0.0101 && FMath::Abs(A[i].LenM - B[i].LenM) <= 0.1001
				&& A[i].A[0] == B[i].A[0] && A[i].A[1] == B[i].A[1] && A[i].B[0] == B[i].B[0] && A[i].B[1] == B[i].B[1] && A[i].Points == B[i].Points;
			if (!bSame) { ++Out.DroppedDiffs; Note(FString::Printf(TEXT("dropped road %d differs (class %d, %.1f m / %.1f m, fraction %.2f / %.2f)"), i, A[i].Cls, A[i].LenM, B[i].LenM, A[i].Frac, B[i].Frac)); }
		}
	}
	return true;
}

bool HtsRoadBuild::CheckTags(const FString& NetworkFile, const FString& RoadsFile, const FHtsGeoRef& Geo, FCompareResult& InOut, FString& OutError)
{
	TArray<FHtsBuiltRoad> Net;
	if (!LoadNetwork(NetworkFile, Net, OutError)) return false;
	FJsonFile J;
	if (!J.Load(RoadsFile, OutError)) return false;
	const auto It = J.Doc.IsObject() ? J.Doc.FindMember("elements") : J.Doc.MemberEnd();
	if (!J.Doc.IsObject() || It == J.Doc.MemberEnd() || !It->value.IsArray()) { OutError = FString::Printf(TEXT("%s: no elements array"), *RoadsFile); return false; }
	TMap<int64, const rapidjson::Value*> ById;
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		const auto Id = E.FindMember("id");
		if (Id != E.MemberEnd() && Id->value.IsInt64()) ById.Add(Id->value.GetInt64(), &E);
	}
	auto Note = [&](const FString& S) { if (InOut.Examples.Num() < 16) InOut.Examples.Add(S); };
	auto TagStr = [](const rapidjson::Value& T, const char* K) { return Str(T, K); };
	for (int32 ri = 0; ri < Net.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Net[ri];
		if (R.Way == 0) continue;
		const rapidjson::Value* const* Found = ById.Find(R.Way);
		if (!Found) { ++InOut.TagMismatches; Note(FString::Printf(TEXT("road %d names way %lld, which is not in roads.json"), ri, R.Way)); continue; }
		const rapidjson::Value& E = **Found;
		const auto TagsIt = E.FindMember("tags");
		const auto GeomIt = E.FindMember("geometry");
		if (TagsIt == E.MemberEnd() || GeomIt == E.MemberEnd() || !GeomIt->value.IsArray() || GeomIt->value.Size() < 2) continue;
		const rapidjson::Value& T = TagsIt->value;
		++InOut.TagsChecked;
		// the tags of the way, read again from its text
		const FString Oneway = TagStr(T, "oneway");
		int32 Flow = 0;
		if (Oneway == TEXT("yes") || Oneway == TEXT("1") || Oneway == TEXT("true")) Flow = 1;
		else if (Oneway == TEXT("-1") || Oneway == TEXT("reverse")) Flow = -1;
		else if (Oneway.IsEmpty() && TagStr(T, "junction") == TEXT("roundabout")) Flow = 1;
		const int32 Expect = R.bDual ? 0 : Flow * R.WayDir;
		bool bOk = true;
		if (R.OneWayDir != Expect) { bOk = false; Note(FString::Printf(TEXT("road %d (way %lld): one-way direction %d, expected %d"), ri, R.Way, R.OneWayDir, Expect)); }
		int32 Speed = HtsRoadBuild::ParseMaxSpeed(TagStr(T, "maxspeed"));
		if (Speed == 0)
		{
			const int32 Fwd = HtsRoadBuild::ParseMaxSpeed(TagStr(T, "maxspeed:forward")), Bwd = HtsRoadBuild::ParseMaxSpeed(TagStr(T, "maxspeed:backward"));
			Speed = (Fwd > 0 && Bwd > 0) ? FMath::Min(Fwd, Bwd) : FMath::Max(Fwd, Bwd);
		}
		if (R.MaxSpeed != Speed) { bOk = false; Note(FString::Printf(TEXT("road %d (way %lld): speed %d, expected %d"), ri, R.Way, R.MaxSpeed, Speed)); }
		const double Weight = HtsRoadBuild::ParseMaxWeight(TagStr(T, "maxweight")), Height = HtsRoadBuild::ParseMaxHeight(TagStr(T, "maxheight"));
		if (Weight > 0.0 && (R.MaxWeight <= 0.0 || R.MaxWeight > Weight + 0.01)) { bOk = false; Note(FString::Printf(TEXT("road %d (way %lld): weight limit %.2f, the way says %.2f"), ri, R.Way, R.MaxWeight, Weight)); }
		if (Height > 0.0 && (R.MaxHeight <= 0.0 || R.MaxHeight > Height + 0.01)) { bOk = false; Note(FString::Printf(TEXT("road %d (way %lld): height limit %.2f, the way says %.2f"), ri, R.Way, R.MaxHeight, Height)); }

		// the offset: the point of the way at that offset is the first point of the road (exact for a road that was not cut by the overlap removal)
		const rapidjson::Value& G = GeomIt->value;
		const int32 N = static_cast<int32>(G.Size());
		double Cum = 0.0;
		FVector2d Prev = Geo.LatLonToReal(G[0]["lat"].GetDouble(), G[0]["lon"].GetDouble());
		FVector2d At = Prev;
		if (R.WayOff > 0.0)
		{
			bool bFoundAt = false;
			for (int32 k = 1; k < N && !bFoundAt; ++k)
			{
				const FVector2d P = Geo.LatLonToReal(G[k]["lat"].GetDouble(), G[k]["lon"].GetDouble());
				const double Seg = std::hypot(P.X - Prev.X, P.Y - Prev.Y);
				if (Cum + Seg >= R.WayOff) { const double F = Seg > 0.0 ? (R.WayOff - Cum) / Seg : 0.0; At = FVector2d(Prev.X + (P.X - Prev.X) * F, Prev.Y + (P.Y - Prev.Y) * F); bFoundAt = true; }
				Cum += Seg; Prev = P;
				if (k == N - 1 && !bFoundAt) At = P;
			}
		}
		const FVector2d Game(At.X / Geo.HScale, -At.Y / Geo.HScale);
		if (R.Pts.Num() > 0)
		{
			const double Dist = std::hypot(R.Pts[0].X - Game.X, R.Pts[0].Y - Game.Y);
			if (IsFake(R.KeyA))
			{
				// a piece cut by the overlap removal starts on the smoothed line, not on a node: its offset is placed by projection, so it is only near
				++InOut.CutPieces;
				if (Dist <= 12.0) ++InOut.CutPiecesNear;
			}
			else if (Dist > 0.05) { bOk = false; Note(FString::Printf(TEXT("road %d (way %lld): the way at offset %.1f m is %.3f game m from the first point of the road"), ri, R.Way, R.WayOff, Dist)); }
		}
		if (!bOk) ++InOut.TagMismatches;
	}
	return true;
}
