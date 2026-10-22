#include "HtsRoadGraph.h"

#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

using namespace HtsGraph;

// ============================================================================================================================================================ the writer
namespace
{
	/** The file text: UTF-8 bytes, plain ASCII (every character above 0x7E is a \u escape), always the same key order and the same number format. */
	struct FOut
	{
		TArray<uint8> B;

		void Raw(const char* S) { B.Append(reinterpret_cast<const uint8*>(S), FCStringAnsi::Strlen(S)); }
		void Ch(char C) { B.Add(static_cast<uint8>(C)); }

		void Int(int64 V)
		{
			char Buf[24];
			int32 N = 0;
			const bool bNeg = V < 0;
			uint64 U = bNeg ? static_cast<uint64>(-(V + 1)) + 1ull : static_cast<uint64>(V);
			do { Buf[N++] = static_cast<char>('0' + (U % 10ull)); U /= 10ull; } while (U);
			if (bNeg) Ch('-');
			while (N) Ch(Buf[--N]);
		}

		/** A number with at most Dec decimals (trailing zeros are left out); the same rounding on every machine (no locale, no printf). */
		void Num(double V, int32 Dec)
		{
			static const double Pow[] = { 1.0, 10.0, 100.0, 1000.0, 10000.0, 100000.0, 1000000.0, 10000000.0 };
			static const int64 PowI[] = { 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000 };
			if (!FMath::IsFinite(V)) V = 0.0;
			const int64 Scaled = static_cast<int64>(FMath::RoundToDouble(V * Pow[Dec]));
			const bool bNeg = Scaled < 0;
			const uint64 U = bNeg ? static_cast<uint64>(-Scaled) : static_cast<uint64>(Scaled);
			if (U == 0) { Ch('0'); return; }
			if (bNeg) Ch('-');
			Int(static_cast<int64>(U / static_cast<uint64>(PowI[Dec])));
			uint64 Frac = U % static_cast<uint64>(PowI[Dec]);
			if (Frac == 0) return;
			Ch('.');
			char Digits[8];
			for (int32 i = Dec - 1; i >= 0; --i) { Digits[i] = static_cast<char>('0' + (Frac % 10ull)); Frac /= 10ull; }
			int32 Last = Dec - 1;
			while (Last > 0 && Digits[Last] == '0') --Last;
			for (int32 i = 0; i <= Last; ++i) Ch(Digits[i]);
		}

		void Str(const FString& S)
		{
			Ch('"');
			for (const TCHAR C : S)
			{
				const uint32 U = static_cast<uint32>(C);
				if (C == TEXT('"')) Raw("\\\"");
				else if (C == TEXT('\\')) Raw("\\\\");
				else if (C == TEXT('\n')) Raw("\\n");
				else if (C == TEXT('\r')) Raw("\\r");
				else if (C == TEXT('\t')) Raw("\\t");
				else if (U < 0x20 || U > 0x7E)
				{
					static const char Hex[] = "0123456789abcdef";
					Raw("\\u");
					Ch(Hex[(U >> 12) & 15]); Ch(Hex[(U >> 8) & 15]); Ch(Hex[(U >> 4) & 15]); Ch(Hex[U & 15]);
				}
				else Ch(static_cast<char>(U));
			}
			Ch('"');
		}

		void Key(const char* K) { Ch('"'); Raw(K); Raw("\":"); }
		void Bool(bool V) { Raw(V ? "true" : "false"); }

		void NumArr(const TArray<double>& A, int32 Dec)
		{
			Ch('[');
			for (int32 i = 0; i < A.Num(); ++i) { if (i) Ch(','); Num(A[i], Dec); }
			Ch(']');
		}
		void IntArr(const TArray<uint8>& A)
		{
			Ch('[');
			for (int32 i = 0; i < A.Num(); ++i) { if (i) Ch(','); Int(A[i]); }
			Ch(']');
		}
		void IntArr(const TArray<int32>& A)
		{
			Ch('[');
			for (int32 i = 0; i < A.Num(); ++i) { if (i) Ch(','); Int(A[i]); }
			Ch(']');
		}
	};

	FString HexOf(uint64 V) { return FString::Printf(TEXT("%016llx"), V); }

}

uint64 HtsRoadGraphIo::Fnv1a(const uint8* Data, int64 Num, uint64 Seed)
{
	uint64 H = Seed;
	for (int64 i = 0; i < Num; ++i) { H ^= static_cast<uint64>(Data[i]); H *= 1099511628211ull; }
	return H;
}

void HtsRoadGraphIo::WriteJson(const FHtsRoadGraph& G, TArray<uint8>& OutBytes, FString* OutHash)
{
	FOut O;
	{
		int64 Est = 4096;
		for (const FHtsGraphRoad& R : G.Roads) Est += 700ll + 125ll * R.Stations();
		Est += 320ll * G.Connectors.Num() + 200ll * G.Junctions.Num() + 150ll * G.Places.Num() + 60ll * G.Components.Num();
		O.B.Reserve(static_cast<int32>(FMath::Min<int64>(2000000000ll, Est)));
	}
	O.Raw("{\"format\":\"hts_road_graph\",\"version\":1,\"region\":"); O.Str(G.Region);
	O.Raw(",\"run\":"); O.Str(G.Run);
	O.Raw(",\"drive_side\":"); O.Str(G.DriveSide);
	O.Raw(",\"counts\":{\"roads\":"); O.Int(G.Roads.Num());
	O.Raw(",\"junctions\":"); O.Int(G.Junctions.Num());
	O.Raw(",\"connectors\":"); O.Int(G.Connectors.Num());
	O.Raw(",\"places\":"); O.Int(G.Places.Num());
	O.Raw(",\"signals\":"); O.Int(G.Signals.Num());
	O.Raw(",\"components\":"); O.Int(G.Components.Num());
	O.Raw("},\n\"hash\":\"");
	const int64 HashAt = O.B.Num();
	O.Raw("0000000000000000\",\n");

	O.Raw("\"roads\":[\n");
	for (int32 i = 0; i < G.Roads.Num(); ++i)
	{
		const FHtsGraphRoad& R = G.Roads[i];
		O.Raw("{\"uid\":"); O.Int(R.Uid);
		O.Raw(",\"key\":"); O.Str(R.Key);
		O.Raw(",\"cls\":"); O.Int(R.Cls);
		O.Raw(",\"ref\":"); O.Str(R.Ref);
		O.Raw(",\"name\":"); O.Str(R.Name);
		O.Raw(",\"width\":"); O.Num(R.Width, 3);
		O.Raw(",\"structure\":\""); O.Raw(HtsGraph::Name(R.Structure)); O.Ch('"');
		O.Raw(",\"dual\":"); O.Bool(R.bDual);
		O.Raw(",\"roundabout\":"); O.Bool(R.bRoundabout);
		O.Raw(",\"oneway\":"); O.Int(R.OneWay);
		O.Raw(",\"lanes_fwd\":"); O.Int(R.LanesFwd);
		O.Raw(",\"lanes_bwd\":"); O.Int(R.LanesBwd);
		O.Raw(",\"speed_kmh\":"); O.Num(R.SpeedKmh, 1);
		if (R.Access != 0) { O.Raw(",\"access\":"); O.Int(R.Access); }                 // schema 1.1: optional, only where the data restricts the road (a reader of version 1 ignores the key)
		O.Raw(",\"from_j\":"); O.Int(R.FromJ);
		O.Raw(",\"to_j\":"); O.Int(R.ToJ);
		O.Raw(",\"comp\":"); O.Int(R.Comp);
		O.Raw(",\"n\":"); O.Int(R.Stations());
		O.Raw(",\"s\":"); O.NumArr(R.S, 3);
		O.Raw(",\"x\":"); O.NumArr(R.X, 3);
		O.Raw(",\"y\":"); O.NumArr(R.Y, 3);
		O.Raw(",\"z\":"); O.NumArr(R.Z, 3);
		O.Raw(",\"hdg\":"); O.NumArr(R.Hdg, 6);
		O.Raw(",\"curv\":"); O.NumArr(R.Curv, 5);
		O.Raw(",\"grade\":"); O.NumArr(R.Grade, 5);
		O.Raw(",\"hw\":"); O.NumArr(R.Hw, 3);
		O.Raw(",\"el\":"); O.NumArr(R.El, 3);
		O.Raw(",\"er\":"); O.NumArr(R.Er, 3);
		O.Raw(",\"vl\":"); O.NumArr(R.Vl, 3);
		O.Raw(",\"vr\":"); O.NumArr(R.Vr, 3);
		O.Raw(",\"bl\":"); O.IntArr(R.Bl);
		O.Raw(",\"br\":"); O.IntArr(R.Br);
		O.Raw(",\"dl\":"); O.NumArr(R.Dl, 3);
		O.Raw(",\"dr\":"); O.NumArr(R.Dr, 3);
		O.Raw(",\"sf\":"); O.NumArr(R.Sf, 3);
		O.Raw(",\"sb\":"); O.NumArr(R.Sb, 3);
		O.Raw(i + 1 < G.Roads.Num() ? "},\n" : "}\n");
	}
	O.Raw("],\n\"junctions\":[\n");
	for (int32 i = 0; i < G.Junctions.Num(); ++i)
	{
		const FHtsGraphJunction& J = G.Junctions[i];
		O.Raw("{\"x\":"); O.Num(J.X, 3);
		O.Raw(",\"y\":"); O.Num(J.Y, 3);
		O.Raw(",\"z\":"); O.Num(J.Z, 3);
		O.Raw(",\"r\":"); O.Num(J.R, 3);
		O.Raw(",\"kind\":\""); O.Raw(HtsGraph::Name(J.Kind));
		O.Raw("\",\"control\":\""); O.Raw(HtsGraph::Name(J.Control));
		O.Raw("\",\"signal\":"); O.Int(J.Signal);
		O.Raw(",\"outline\":[");
		for (int32 k = 0; k < J.Outline.Num(); ++k) { if (k) O.Ch(','); O.Ch('['); O.Num(J.Outline[k].X, 3); O.Ch(','); O.Num(J.Outline[k].Y, 3); O.Ch(']'); }
		O.Raw("],\"arms\":[");
		for (int32 k = 0; k < J.Arms.Num(); ++k)
		{
			const FHtsGraphArm& A = J.Arms[k];
			if (k) O.Ch(',');
			O.Raw("{\"road\":"); O.Int(A.Road);
			O.Raw(",\"end\":"); O.Int(A.End);
			O.Raw(",\"width\":"); O.Num(A.Width, 3);
			O.Raw(",\"rank\":"); O.Int(A.Rank);
			O.Raw(",\"control\":\""); O.Raw(HtsGraph::Name(A.Control));
			O.Raw("\",\"hdg\":"); O.Num(A.Hdg, 6);
			O.Ch('}');
		}
		O.Raw("]");
		if (J.bThrough) O.Raw(",\"through\":true");                                  // optional, only on joints that are plain continuations (a reader that does not know the key ignores it)
		O.Raw(i + 1 < G.Junctions.Num() ? "},\n" : "}\n");
	}
	O.Raw("],\n\"connectors\":[\n");
	for (int32 i = 0; i < G.Connectors.Num(); ++i)
	{
		const FHtsGraphConnector& C = G.Connectors[i];
		O.Raw("{\"j\":"); O.Int(C.J);
		O.Raw(",\"from_road\":"); O.Int(C.FromRoad);
		O.Raw(",\"from_end\":"); O.Int(C.FromEnd);
		O.Raw(",\"from_lane\":"); O.Int(C.FromLane);
		O.Raw(",\"to_road\":"); O.Int(C.ToRoad);
		O.Raw(",\"to_end\":"); O.Int(C.ToEnd);
		O.Raw(",\"to_lane\":"); O.Int(C.ToLane);
		O.Raw(",\"kind\":\""); O.Raw(HtsGraph::Name(C.Kind));
		O.Raw("\",\"bez\":[");
		for (int32 k = 0; k < 12; ++k) { if (k) O.Ch(','); O.Num(C.Bez[k], 3); }
		O.Raw("],\"len\":"); O.Num(C.Len, 3);
		O.Raw(",\"vmax_kmh\":"); O.Num(C.VmaxKmh, 1);
		O.Raw(",\"rank\":"); O.Int(C.Rank);
		O.Raw(",\"conflicts\":[");
		for (int32 k = 0; k < C.Conflicts.Num(); ++k)
		{
			const FHtsGraphConflict& F = C.Conflicts[k];
			if (k) O.Ch(',');
			O.Raw("{\"other\":"); O.Int(F.Other);
			O.Raw(",\"s\":"); O.Num(F.S, 3);
			O.Raw(",\"so\":"); O.Num(F.So, 3);
			O.Raw(",\"kind\":\""); O.Raw(HtsGraph::Name(F.Kind));
			O.Raw("\"}");
		}
		O.Raw(i + 1 < G.Connectors.Num() ? "]},\n" : "]}\n");
	}
	O.Raw("],\n\"places\":[\n");
	for (int32 i = 0; i < G.Places.Num(); ++i)
	{
		const FHtsGraphPlace& P = G.Places[i];
		O.Raw("{\"kind\":\""); O.Raw(HtsGraph::Name(P.Kind));
		O.Raw("\",\"road\":"); O.Int(P.Road);
		O.Raw(",\"s\":"); O.Num(P.S, 3);
		O.Raw(",\"len\":"); O.Num(P.Len, 3);
		O.Raw(",\"side\":\""); O.Ch(P.Side);
		O.Raw("\",\"width\":"); O.Num(P.Width, 3);
		O.Raw(",\"x\":"); O.Num(P.X, 3);
		O.Raw(",\"y\":"); O.Num(P.Y, 3);
		O.Raw(",\"z\":"); O.Num(P.Z, 3);
		O.Raw(i + 1 < G.Places.Num() ? "},\n" : "}\n");
	}
	O.Raw("],\n\"signals\":[\n");
	for (int32 i = 0; i < G.Signals.Num(); ++i)
	{
		const FHtsGraphSignal& S = G.Signals[i];
		O.Raw("{\"junction\":"); O.Int(S.Junction);
		O.Raw(",\"cycle\":"); O.Num(S.Cycle, 3);
		O.Raw(",\"phases\":[");
		for (int32 k = 0; k < S.Phases.Num(); ++k)
		{
			const FHtsGraphSignalPhase& P = S.Phases[k];
			if (k) O.Ch(',');
			O.Raw("{\"start\":"); O.Num(P.Start, 3);
			O.Raw(",\"green\":"); O.Num(P.Green, 3);
			O.Raw(",\"amber\":"); O.Num(P.Amber, 3);
			O.Raw(",\"connectors\":"); O.IntArr(P.Connectors);
			O.Ch('}');
		}
		O.Raw(i + 1 < G.Signals.Num() ? "]},\n" : "]}\n");
	}
	O.Raw("],\n\"components\":[\n");
	for (int32 i = 0; i < G.Components.Num(); ++i)
	{
		const FHtsGraphComponent& C = G.Components[i];
		O.Raw("{\"roads\":"); O.IntArr(C.Roads);
		O.Raw(",\"length\":"); O.Num(C.Length, 3);
		O.Raw(",\"spawn\":"); O.Bool(C.bSpawn);
		O.Raw(i + 1 < G.Components.Num() ? "},\n" : "}\n");
	}
	O.Raw("]}\n");

	// the hash of the text with the value of "hash" replaced by 16 zeros (it is that already), then written into the header
	const uint64 H = HtsRoadGraphIo::Fnv1a(O.B.GetData(), O.B.Num());
	const FString Hex = HexOf(H);
	for (int32 i = 0; i < 16; ++i) O.B[static_cast<int32>(HashAt) + i] = static_cast<uint8>(Hex[i]);
	if (OutHash) *OutHash = Hex;
	OutBytes = MoveTemp(O.B);
}

bool HtsRoadGraphIo::SaveJson(FHtsRoadGraph& G, const FString& File, FString& OutError)
{
	TArray<uint8> Bytes;
	WriteJson(G, Bytes, &G.Hash);
	if (!FFileHelper::SaveArrayToFile(Bytes, *File)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

// ============================================================================================================================================================ the reader
namespace
{
	struct FFaults
	{
		TArray<FString>& List;
		explicit FFaults(TArray<FString>& InList) : List(InList) {}
		void Add(const FString& S) { if (List.Num() < 200) List.Add(S); else if (List.Num() == 200) List.Add(TEXT("... more faults left out")); }
	};

	const rapidjson::Value* Member(const rapidjson::Value& O, const char* K)
	{
		if (!O.IsObject()) return nullptr;
		const auto It = O.FindMember(K);
		return It == O.MemberEnd() ? nullptr : &It->value;
	}

	bool Number(const rapidjson::Value& O, const char* K, double& Out, FFaults& F, const FString& Where)
	{
		const rapidjson::Value* V = Member(O, K);
		if (!V || !V->IsNumber()) { F.Add(FString::Printf(TEXT("%s: \"%s\" is missing or not a number"), *Where, UTF8_TO_TCHAR(K))); return false; }
		Out = V->GetDouble();
		if (!FMath::IsFinite(Out)) { F.Add(FString::Printf(TEXT("%s: \"%s\" is not finite"), *Where, UTF8_TO_TCHAR(K))); Out = 0.0; return false; }
		return true;
	}

	bool IntValue(const rapidjson::Value& O, const char* K, int32& Out, FFaults& F, const FString& Where)
	{
		double D = 0.0;
		if (!Number(O, K, D, F, Where)) return false;
		if (D != FMath::RoundToDouble(D) || FMath::Abs(D) > 2.0e9) { F.Add(FString::Printf(TEXT("%s: \"%s\" is not an integer"), *Where, UTF8_TO_TCHAR(K))); return false; }
		Out = static_cast<int32>(D);
		return true;
	}

	bool Boolean(const rapidjson::Value& O, const char* K, bool& Out, FFaults& F, const FString& Where)
	{
		const rapidjson::Value* V = Member(O, K);
		if (!V || !V->IsBool()) { F.Add(FString::Printf(TEXT("%s: \"%s\" is missing or not true / false"), *Where, UTF8_TO_TCHAR(K))); return false; }
		Out = V->GetBool();
		return true;
	}

	bool Text(const rapidjson::Value& O, const char* K, FString& Out, FFaults& F, const FString& Where, bool bRequired = true)
	{
		const rapidjson::Value* V = Member(O, K);
		if (!V || !V->IsString()) { if (bRequired) F.Add(FString::Printf(TEXT("%s: \"%s\" is missing or not a string"), *Where, UTF8_TO_TCHAR(K))); return false; }
		Out = FString(UTF8_TO_TCHAR(V->GetString()));
		return true;
	}

	bool Numbers(const rapidjson::Value& O, const char* K, int32 N, TArray<double>& Out, FFaults& F, const FString& Where)
	{
		const rapidjson::Value* V = Member(O, K);
		if (!V || !V->IsArray()) { F.Add(FString::Printf(TEXT("%s: \"%s\" is missing or not an array"), *Where, UTF8_TO_TCHAR(K))); return false; }
		if (static_cast<int32>(V->Size()) != N) { F.Add(FString::Printf(TEXT("%s: \"%s\" has %d entries, n is %d"), *Where, UTF8_TO_TCHAR(K), static_cast<int32>(V->Size()), N)); return false; }
		Out.SetNumUninitialized(N);
		bool bOk = true;
		for (int32 i = 0; i < N; ++i)
		{
			const rapidjson::Value& E = (*V)[static_cast<rapidjson::SizeType>(i)];
			if (!E.IsNumber()) { Out[i] = 0.0; bOk = false; continue; }
			Out[i] = E.GetDouble();
			if (!FMath::IsFinite(Out[i])) { Out[i] = 0.0; bOk = false; }
		}
		if (!bOk) F.Add(FString::Printf(TEXT("%s: \"%s\" holds a value that is not a finite number"), *Where, UTF8_TO_TCHAR(K)));
		return bOk;
	}

	bool Bytes01(const rapidjson::Value& O, const char* K, int32 N, int32 MaxValue, TArray<uint8>& Out, FFaults& F, const FString& Where)
	{
		TArray<double> Tmp;
		if (!Numbers(O, K, N, Tmp, F, Where)) return false;
		Out.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i)
		{
			if (Tmp[i] < 0.0 || Tmp[i] > MaxValue || Tmp[i] != FMath::RoundToDouble(Tmp[i])) { F.Add(FString::Printf(TEXT("%s: \"%s\" holds %g, allowed 0..%d"), *Where, UTF8_TO_TCHAR(K), Tmp[i], MaxValue)); return false; }
			Out[i] = static_cast<uint8>(Tmp[i]);
		}
		return true;
	}

	template <typename E>
	bool EnumValue(const rapidjson::Value& O, const char* K, E& Out, FFaults& F, const FString& Where)
	{
		const rapidjson::Value* V = Member(O, K);
		if (!V || !V->IsString() || !HtsGraph::FromName(V->GetString(), Out)) { F.Add(FString::Printf(TEXT("%s: \"%s\" is missing or not a known name"), *Where, UTF8_TO_TCHAR(K))); return false; }
		return true;
	}
}

namespace
{
	/** Offset of the 16 digits of the hash: the value of "hash" within the first 4 KB, spaces, tabs and line breaks allowed around the colon (as the traffic plugin's loader finds it); -1 when there is none. */
	int32 FindHashValue(const TArray<uint8>& B)
	{
		static const char Key[] = "\"hash\"";
		const int32 KL = static_cast<int32>(sizeof(Key)) - 1;
		const int32 Limit = FMath::Min(B.Num(), 4096);
		auto Ws = [](uint8 C) { return C == ' ' || C == '\t' || C == '\n' || C == '\r'; };
		auto Hex = [](uint8 C) { return (C >= '0' && C <= '9') || (C >= 'a' && C <= 'f') || (C >= 'A' && C <= 'F'); };
		for (int32 At = 0; At + KL <= Limit; ++At)
		{
			if (FMemory::Memcmp(B.GetData() + At, Key, KL) != 0) continue;
			int32 Q = At + KL;
			while (Q < B.Num() && Ws(B[Q])) ++Q;
			if (Q >= B.Num() || B[Q] != ':') continue;
			++Q;
			while (Q < B.Num() && Ws(B[Q])) ++Q;
			if (Q + 17 < B.Num() && B[Q] == '"' && B[Q + 17] == '"')
			{
				bool bHex = true;
				for (int32 i = 1; i <= 16; ++i) { if (!Hex(B[Q + i])) bHex = false; }
				if (bHex) return Q + 1;
			}
		}
		return -1;
	}
}

bool HtsRoadGraphIo::ParseJson(TArray<uint8>& Bytes, FHtsRoadGraph& G, TArray<FString>& OutFaults)
{
	G = FHtsRoadGraph();
	OutFaults.Reset();
	FFaults F(OutFaults);
	if (Bytes.Num() < 16) { F.Add(TEXT("the file is empty")); return false; }
	// the hash first, while the text is still untouched: FNV-1a of the text with the 16 digits of "hash" taken as zeros
	FString StoredHash;
	{
		const int32 At = FindHashValue(Bytes);
		if (At < 0) F.Add(TEXT("the header has no \"hash\""));
		else
		{
			for (int32 i = 0; i < 16; ++i) StoredHash.AppendChar(static_cast<TCHAR>(Bytes[At + i]));
			static const uint8 Zeros[16] = { '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0' };
			uint64 H = HtsRoadGraphIo::Fnv1a(Bytes.GetData(), At);
			H = HtsRoadGraphIo::Fnv1a(Zeros, 16, H);
			H = HtsRoadGraphIo::Fnv1a(Bytes.GetData() + At + 16, Bytes.Num() - At - 16, H);
			if (HexOf(H) != StoredHash.ToLower()) F.Add(FString::Printf(TEXT("the hash of the text is %s, the header says %s"), *HexOf(H), *StoredHash));
		}
	}
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject()) { F.Add(FString::Printf(TEXT("JSON error at byte %d"), static_cast<int32>(Doc.GetErrorOffset()))); return false; }
	G.Hash = StoredHash;
	FString Format;
	int32 Version = 0;
	Text(Doc, "format", Format, F, TEXT("header"));
	IntValue(Doc, "version", Version, F, TEXT("header"));
	if (Format != TEXT("hts_road_graph")) F.Add(FString::Printf(TEXT("header: format is \"%s\""), *Format));
	if (Version != 1) F.Add(FString::Printf(TEXT("header: version %d (this reader knows version 1)"), Version));
	Text(Doc, "region", G.Region, F, TEXT("header"));
	Text(Doc, "run", G.Run, F, TEXT("header"));
	Text(Doc, "drive_side", G.DriveSide, F, TEXT("header"));
	if (G.DriveSide != TEXT("left") && G.DriveSide != TEXT("right")) F.Add(FString::Printf(TEXT("header: drive_side \"%s\""), *G.DriveSide));
	int32 CountOf[6] = { 0, 0, 0, 0, 0, 0 };
	static const char* const CountKeys[6] = { "roads", "junctions", "connectors", "places", "signals", "components" };
	if (const rapidjson::Value* Counts = Member(Doc, "counts")) { for (int32 i = 0; i < 6; ++i) IntValue(*Counts, CountKeys[i], CountOf[i], F, TEXT("counts")); }
	else F.Add(TEXT("header: no counts"));
	const rapidjson::Value* Blocks[6];
	for (int32 i = 0; i < 6; ++i)
	{
		Blocks[i] = Member(Doc, CountKeys[i]);
		if (!Blocks[i] || !Blocks[i]->IsArray()) { F.Add(FString::Printf(TEXT("no \"%s\" array"), UTF8_TO_TCHAR(CountKeys[i]))); Blocks[i] = nullptr; }
		else if (static_cast<int32>(Blocks[i]->Size()) != CountOf[i]) F.Add(FString::Printf(TEXT("counts say %d %s, the array holds %d"), CountOf[i], UTF8_TO_TCHAR(CountKeys[i]), static_cast<int32>(Blocks[i]->Size())));
	}
	for (int32 i = 0; i < 6; ++i) { if (!Blocks[i]) return false; }
	const int32 NR = static_cast<int32>(Blocks[0]->Size()), NJ = static_cast<int32>(Blocks[1]->Size()), NC = static_cast<int32>(Blocks[2]->Size()), NK = static_cast<int32>(Blocks[5]->Size());

	G.Roads.SetNum(NR);
	for (int32 i = 0; i < NR; ++i)
	{
		const rapidjson::Value& E = (*Blocks[0])[static_cast<rapidjson::SizeType>(i)];
		const FString W = FString::Printf(TEXT("roads[%d]"), i);
		FHtsGraphRoad& R = G.Roads[i];
		int32 N = 0;
		IntValue(E, "uid", R.Uid, F, W);
		Text(E, "key", R.Key, F, W);
		IntValue(E, "cls", R.Cls, F, W);
		Text(E, "ref", R.Ref, F, W);
		Text(E, "name", R.Name, F, W);
		Number(E, "width", R.Width, F, W);
		EnumValue(E, "structure", R.Structure, F, W);
		Boolean(E, "dual", R.bDual, F, W);
		Boolean(E, "roundabout", R.bRoundabout, F, W);
		IntValue(E, "oneway", R.OneWay, F, W);
		IntValue(E, "lanes_fwd", R.LanesFwd, F, W);
		IntValue(E, "lanes_bwd", R.LanesBwd, F, W);
		Number(E, "speed_kmh", R.SpeedKmh, F, W);
		if (Member(E, "access"))                                                      // optional (schema 1.1): bits 1 no motor vehicles, 2 no goods vehicles, 4 destination only
		{
			int32 Bits = 0;
			if (IntValue(E, "access", Bits, F, W)) { if (Bits < 0 || Bits > 255) F.Add(FString::Printf(TEXT("%s: access %d (allowed 0..255)"), *W, Bits)); else R.Access = static_cast<uint8>(Bits); }
		}
		IntValue(E, "from_j", R.FromJ, F, W);
		IntValue(E, "to_j", R.ToJ, F, W);
		IntValue(E, "comp", R.Comp, F, W);
		if (!IntValue(E, "n", N, F, W)) continue;
		if (N < 2) { F.Add(FString::Printf(TEXT("%s: n is %d, at least 2"), *W, N)); continue; }
		if (R.Cls < 0 || R.Cls > 5) F.Add(FString::Printf(TEXT("%s: cls %d"), *W, R.Cls));
		if (R.FromJ < -1 || R.FromJ >= NJ || R.ToJ < -1 || R.ToJ >= NJ) F.Add(FString::Printf(TEXT("%s: from_j %d / to_j %d outside 0..%d"), *W, R.FromJ, R.ToJ, NJ - 1));
		if (R.Comp < 0 || R.Comp >= NK) F.Add(FString::Printf(TEXT("%s: comp %d outside 0..%d"), *W, R.Comp, NK - 1));
		if (R.OneWay < -1 || R.OneWay > 1) F.Add(FString::Printf(TEXT("%s: oneway %d"), *W, R.OneWay));
		if (R.LanesFwd < 0 || R.LanesBwd < 0 || R.LanesFwd > 16 || R.LanesBwd > 16 || R.LanesFwd + R.LanesBwd < 1 || (R.OneWay == 0 && (R.LanesFwd < 1 || R.LanesBwd < 1))) F.Add(FString::Printf(TEXT("%s: lanes %d / %d with oneway %d"), *W, R.LanesFwd, R.LanesBwd, R.OneWay));
		if (R.Width < 0.0 || R.Width > 100.0 || R.SpeedKmh < 1.0 || R.SpeedKmh > 200.0) F.Add(FString::Printf(TEXT("%s: width %g, speed %g km/h (allowed 0 to 100 m, 1 to 200 km/h)"), *W, R.Width, R.SpeedKmh));
		if (R.Key.IsEmpty()) F.Add(FString::Printf(TEXT("%s: the road has no key"), *W));
		const bool bOk = Numbers(E, "s", N, R.S, F, W) & Numbers(E, "x", N, R.X, F, W) & Numbers(E, "y", N, R.Y, F, W) & Numbers(E, "z", N, R.Z, F, W) & Numbers(E, "hdg", N, R.Hdg, F, W)
			& Numbers(E, "curv", N, R.Curv, F, W) & Numbers(E, "grade", N, R.Grade, F, W) & Numbers(E, "hw", N, R.Hw, F, W) & Numbers(E, "el", N, R.El, F, W) & Numbers(E, "er", N, R.Er, F, W) & Numbers(E, "vl", N, R.Vl, F, W)
			& Numbers(E, "vr", N, R.Vr, F, W) & Bytes01(E, "bl", N, 3, R.Bl, F, W) & Bytes01(E, "br", N, 3, R.Br, F, W) & Numbers(E, "dl", N, R.Dl, F, W) & Numbers(E, "dr", N, R.Dr, F, W)
			& Numbers(E, "sf", N, R.Sf, F, W) & Numbers(E, "sb", N, R.Sb, F, W);
		if (bOk)
		{
			if (FMath::Abs(R.S[0]) > 1e-9) F.Add(FString::Printf(TEXT("%s: s starts at %g, not 0"), *W, R.S[0]));
			for (int32 k = 1; k < N; ++k) { if (!(R.S[k] > R.S[k - 1])) { F.Add(FString::Printf(TEXT("%s: s does not increase at station %d"), *W, k)); break; } }
			// the limits the reader of the traffic plugin applies (Plugins/HtsTraffic HtsGraphLoader.cpp): a file outside them is refused there
			auto Within = [&](const TArray<double>& A, const TCHAR* What, double Lo, double Hi) { for (int32 k = 0; k < A.Num(); ++k) { if (!(A[k] >= Lo && A[k] <= Hi)) { F.Add(FString::Printf(TEXT("%s: %s[%d] is %g, allowed %g to %g"), *W, What, k, A[k], Lo, Hi)); return; } } };
			Within(R.Hw, TEXT("hw"), 0.25, 25.0); Within(R.El, TEXT("el"), 0.25, 60.0); Within(R.Er, TEXT("er"), 0.25, 60.0);
			Within(R.Curv, TEXT("curv"), -5.0, 5.0); Within(R.Grade, TEXT("grade"), -1.5, 1.5); Within(R.Vl, TEXT("vl"), 0.0, 100.0); Within(R.Vr, TEXT("vr"), 0.0, 100.0);
			Within(R.Dl, TEXT("dl"), 0.0, 5000.0); Within(R.Dr, TEXT("dr"), 0.0, 5000.0); Within(R.Sf, TEXT("sf"), 0.0, 20000.0); Within(R.Sb, TEXT("sb"), 0.0, 20000.0);
			for (int32 k = 0; k < N; ++k)
			{
				if (R.El[k] < R.Hw[k] - 1e-3 || R.Er[k] < R.Hw[k] - 1e-3) { F.Add(FString::Printf(TEXT("%s: station %d has hw %g, el %g, er %g (the drivable edges lie at least at the lane edges)"), *W, k, R.Hw[k], R.El[k], R.Er[k])); break; }
			}
		}
	}
	G.Junctions.SetNum(NJ);
	for (int32 i = 0; i < NJ; ++i)
	{
		const rapidjson::Value& E = (*Blocks[1])[static_cast<rapidjson::SizeType>(i)];
		const FString W = FString::Printf(TEXT("junctions[%d]"), i);
		FHtsGraphJunction& J = G.Junctions[i];
		Number(E, "x", J.X, F, W); Number(E, "y", J.Y, F, W); Number(E, "z", J.Z, F, W); Number(E, "r", J.R, F, W);
		EnumValue(E, "kind", J.Kind, F, W);
		EnumValue(E, "control", J.Control, F, W);
		IntValue(E, "signal", J.Signal, F, W);
		if (J.Signal < -1 || J.Signal >= static_cast<int32>(Blocks[4]->Size())) F.Add(FString::Printf(TEXT("%s: signal %d"), *W, J.Signal));
		if (const rapidjson::Value* Ol = Member(E, "outline"))
		{
			if (!Ol->IsArray()) F.Add(FString::Printf(TEXT("%s: outline is not an array"), *W));
			else for (const rapidjson::Value& P : Ol->GetArray())
			{
				if (!P.IsArray() || P.Size() != 2 || !P[0].IsNumber() || !P[1].IsNumber()) { F.Add(FString::Printf(TEXT("%s: an outline point is not [x, y]"), *W)); break; }
				J.Outline.Add(FVector2d(P[0].GetDouble(), P[1].GetDouble()));
			}
		}
		else F.Add(FString::Printf(TEXT("%s: no outline"), *W));
		if (const rapidjson::Value* Am = Member(E, "arms"))
		{
			if (!Am->IsArray()) F.Add(FString::Printf(TEXT("%s: arms is not an array"), *W));
			else for (const rapidjson::Value& A : Am->GetArray())
			{
				FHtsGraphArm Arm;
				const FString Wa = W + TEXT(" arm");
				IntValue(A, "road", Arm.Road, F, Wa); IntValue(A, "end", Arm.End, F, Wa); Number(A, "width", Arm.Width, F, Wa); IntValue(A, "rank", Arm.Rank, F, Wa);
				EnumValue(A, "control", Arm.Control, F, Wa); Number(A, "hdg", Arm.Hdg, F, Wa);
				if (Arm.Road < 0 || Arm.Road >= NR) F.Add(FString::Printf(TEXT("%s: arm names road %d outside 0..%d"), *W, Arm.Road, NR - 1));
				if (Arm.End < 0 || Arm.End > 1) F.Add(FString::Printf(TEXT("%s: arm end %d"), *W, Arm.End));
				J.Arms.Add(Arm);
			}
		}
		else F.Add(FString::Printf(TEXT("%s: no arms"), *W));
		if (const rapidjson::Value* Tv = Member(E, "through")) { if (Tv->IsBool()) J.bThrough = Tv->GetBool(); else F.Add(FString::Printf(TEXT("%s: through is not a boolean"), *W)); }
	}
	G.Connectors.SetNum(NC);
	for (int32 i = 0; i < NC; ++i)
	{
		const rapidjson::Value& E = (*Blocks[2])[static_cast<rapidjson::SizeType>(i)];
		const FString W = FString::Printf(TEXT("connectors[%d]"), i);
		FHtsGraphConnector& C = G.Connectors[i];
		IntValue(E, "j", C.J, F, W);
		IntValue(E, "from_road", C.FromRoad, F, W); IntValue(E, "from_end", C.FromEnd, F, W); IntValue(E, "from_lane", C.FromLane, F, W);
		IntValue(E, "to_road", C.ToRoad, F, W); IntValue(E, "to_end", C.ToEnd, F, W); IntValue(E, "to_lane", C.ToLane, F, W);
		EnumValue(E, "kind", C.Kind, F, W);
		Number(E, "len", C.Len, F, W); Number(E, "vmax_kmh", C.VmaxKmh, F, W); IntValue(E, "rank", C.Rank, F, W);
		if (C.J < 0 || C.J >= NJ) F.Add(FString::Printf(TEXT("%s: junction %d outside 0..%d"), *W, C.J, NJ - 1));
		if (C.FromRoad < 0 || C.FromRoad >= NR || C.ToRoad < 0 || C.ToRoad >= NR) F.Add(FString::Printf(TEXT("%s: road %d -> %d outside 0..%d"), *W, C.FromRoad, C.ToRoad, NR - 1));
		if (C.FromEnd < 0 || C.FromEnd > 1 || C.ToEnd < 0 || C.ToEnd > 1 || C.FromLane < 0 || C.ToLane < 0) F.Add(FString::Printf(TEXT("%s: end / lane out of range"), *W));
		if (C.Len < 0.01 || C.Len > 10000.0 || C.VmaxKmh < 1.0 || C.VmaxKmh > 200.0 || C.Rank < 0 || C.Rank > 100 || C.FromLane > 15 || C.ToLane > 15) F.Add(FString::Printf(TEXT("%s: length %g, vmax %g km/h, rank %d, lanes %d / %d (allowed length 0.01 to 10000 m, 1 to 200 km/h, rank 0 to 100, lane 0 to 15)"), *W, C.Len, C.VmaxKmh, C.Rank, C.FromLane, C.ToLane));
		TArray<double> Bz;
		if (Numbers(E, "bez", 12, Bz, F, W)) { for (int32 k = 0; k < 12; ++k) C.Bez[k] = Bz[k]; }
		if (const rapidjson::Value* Cf = Member(E, "conflicts"))
		{
			if (!Cf->IsArray()) F.Add(FString::Printf(TEXT("%s: conflicts is not an array"), *W));
			else for (const rapidjson::Value& K : Cf->GetArray())
			{
				FHtsGraphConflict X;
				const FString Wc = W + TEXT(" conflict");
				IntValue(K, "other", X.Other, F, Wc); Number(K, "s", X.S, F, Wc); Number(K, "so", X.So, F, Wc); EnumValue(K, "kind", X.Kind, F, Wc);
				if (X.Other < 0 || X.Other >= NC || X.Other == i) F.Add(FString::Printf(TEXT("%s: conflict with connector %d outside 0..%d"), *W, X.Other, NC - 1));
				C.Conflicts.Add(X);
			}
		}
		else F.Add(FString::Printf(TEXT("%s: no conflicts array"), *W));
	}
	G.Places.SetNum(static_cast<int32>(Blocks[3]->Size()));
	for (int32 i = 0; i < G.Places.Num(); ++i)
	{
		const rapidjson::Value& E = (*Blocks[3])[static_cast<rapidjson::SizeType>(i)];
		const FString W = FString::Printf(TEXT("places[%d]"), i);
		FHtsGraphPlace& P = G.Places[i];
		FString Side;
		EnumValue(E, "kind", P.Kind, F, W); IntValue(E, "road", P.Road, F, W);
		Number(E, "s", P.S, F, W); Number(E, "len", P.Len, F, W); Number(E, "width", P.Width, F, W);
		Number(E, "x", P.X, F, W); Number(E, "y", P.Y, F, W); Number(E, "z", P.Z, F, W);
		if (Text(E, "side", Side, F, W)) { if (Side.Len() == 1 && (Side[0] == TEXT('L') || Side[0] == TEXT('R') || Side[0] == TEXT('B'))) P.Side = static_cast<char>(Side[0]); else F.Add(FString::Printf(TEXT("%s: side \"%s\""), *W, *Side)); }
		if (P.Road < 0 || P.Road >= NR) F.Add(FString::Printf(TEXT("%s: road %d outside 0..%d"), *W, P.Road, NR - 1));
	}
	G.Signals.SetNum(static_cast<int32>(Blocks[4]->Size()));
	for (int32 i = 0; i < G.Signals.Num(); ++i)
	{
		const rapidjson::Value& E = (*Blocks[4])[static_cast<rapidjson::SizeType>(i)];
		const FString W = FString::Printf(TEXT("signals[%d]"), i);
		FHtsGraphSignal& S = G.Signals[i];
		IntValue(E, "junction", S.Junction, F, W); Number(E, "cycle", S.Cycle, F, W);
		if (S.Junction < 0 || S.Junction >= NJ) F.Add(FString::Printf(TEXT("%s: junction %d"), *W, S.Junction));
		if (const rapidjson::Value* Ph = Member(E, "phases"))
		{
			if (Ph->IsArray()) for (const rapidjson::Value& P : Ph->GetArray())
			{
				FHtsGraphSignalPhase Phase;
				Number(P, "start", Phase.Start, F, W); Number(P, "green", Phase.Green, F, W); Number(P, "amber", Phase.Amber, F, W);
				if (const rapidjson::Value* Cs = Member(P, "connectors")) { if (Cs->IsArray()) for (const rapidjson::Value& V : Cs->GetArray()) { if (V.IsInt() && V.GetInt() >= 0 && V.GetInt() < NC) Phase.Connectors.Add(V.GetInt()); else F.Add(FString::Printf(TEXT("%s: a phase names a connector outside 0..%d"), *W, NC - 1)); } }
				S.Phases.Add(Phase);
			}
		}
		else F.Add(FString::Printf(TEXT("%s: no phases"), *W));
	}
	G.Components.SetNum(NK);
	for (int32 i = 0; i < NK; ++i)
	{
		const rapidjson::Value& E = (*Blocks[5])[static_cast<rapidjson::SizeType>(i)];
		const FString W = FString::Printf(TEXT("components[%d]"), i);
		FHtsGraphComponent& C = G.Components[i];
		Number(E, "length", C.Length, F, W);
		Boolean(E, "spawn", C.bSpawn, F, W);
		if (const rapidjson::Value* Rs = Member(E, "roads"))
		{
			if (Rs->IsArray()) for (const rapidjson::Value& V : Rs->GetArray()) { if (V.IsInt() && V.GetInt() >= 0 && V.GetInt() < NR) C.Roads.Add(V.GetInt()); else { F.Add(FString::Printf(TEXT("%s: a road index outside 0..%d"), *W, NR - 1)); break; } }
			else F.Add(FString::Printf(TEXT("%s: roads is not an array"), *W));
		}
		else F.Add(FString::Printf(TEXT("%s: no roads"), *W));
	}
	// the junction ranges of the connectors (they are written in junction order)
	for (int32 i = 0; i < NC; ++i)
	{
		const int32 J = G.Connectors[i].J;
		if (J < 0 || J >= NJ) continue;
		FHtsGraphJunction& Jn = G.Junctions[J];
		if (Jn.NumConnectors == 0) Jn.FirstConnector = i;
		Jn.NumConnectors++;
	}
	return OutFaults.Num() == 0;
}

bool HtsRoadGraphIo::LoadJson(const FString& File, FHtsRoadGraph& Out, TArray<FString>& OutFaults)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { OutFaults.Reset(); OutFaults.Add(FString::Printf(TEXT("cannot read %s"), *File)); return false; }
	return ParseJson(Bytes, Out, OutFaults);
}
