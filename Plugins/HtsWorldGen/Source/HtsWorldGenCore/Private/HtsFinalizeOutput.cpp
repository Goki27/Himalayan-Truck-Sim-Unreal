#include "HtsFinalizePart4.h"

#include "HtsFinalizePads.h"
#include "HtsRoadBuildIo.h"

#include "HtsJsonText.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;
using namespace HtsRoadBuildIoImpl;

namespace HtsFinalizePadsImpl
{
	uint32 Crc32(const void* Data, int64 Len);
	FString Dbl(double V);
	FString Q(double V);
}

namespace HtsFinalizeOutputImpl
{
	/** padgeom.core_radius */
	double CoreRadius(double HalfMax) { return FMath::Min(FMath::Max(0.9 * HalfMax, 2.5), 7.0); }

	/** padgeom.connector: the centre line of the connector from the road end E (heading D into the junction) to the core around C0; false when the road already ends at the core. */
	bool Connector(const FVector2d& E, const FVector2d& D, const FVector2d& C0, double CoreR, TArray<FVector2d>& OutC, TArray<double>& OutT)
	{
		const double Vx = C0.X - E.X, Vy = C0.Y - E.Y;
		const double Dist = std::hypot(Vx, Vy);
		if (Dist <= CoreR + 0.8) return false;
		const double Ux = Vx / Dist, Uy = Vy / Dist;
		const double Tx = C0.X - Ux * CoreR, Ty = C0.Y - Uy * CoreR;
		const double L = std::hypot(Tx - E.X, Ty - E.Y);
		const double Reach = (D.X * Ux + D.Y * Uy) > 0.3 ? 0.5 * L : 0.3 * L;
		const double P1x = E.X + D.X * Reach, P1y = E.Y + D.Y * Reach;
		const int32 N = FMath::Max(3, static_cast<int32>(std::ceil(L / 2.0)) + 1);
		NpLinspace(1.0, N, OutT);
		OutC.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i)
		{
			const double t = OutT[i];
			const double A = (1.0 - t) * (1.0 - t), B = (2.0 * t) * (1.0 - t), C = t * t;
			OutC[i] = FVector2d((A * E.X + B * P1x) + C * Tx, (A * E.Y + B * P1y) + C * Ty);
		}
		return true;
	}

	double Ease(double T) { return T * T * (3.0 - 2.0 * T); }

	/** json.dumps of a string (ensure_ascii). */
	FString JsonStr(const FString& S)
	{
		FString Out = TEXT("\"");
		for (int32 i = 0; i < S.Len(); ++i)
		{
			const uint32 C = static_cast<uint32>(S[i]);
			switch (C)
			{
			case '"': Out += TEXT("\\\""); break;
			case '\\': Out += TEXT("\\\\"); break;
			case '\n': Out += TEXT("\\n"); break;
			case '\r': Out += TEXT("\\r"); break;
			case '\t': Out += TEXT("\\t"); break;
			case '\b': Out += TEXT("\\b"); break;
			case '\f': Out += TEXT("\\f"); break;
			default:
				if (C >= 0x20 && C <= 0x7e) Out.AppendChar(static_cast<TCHAR>(C));
				else Out += FString::Printf(TEXT("\\u%04x"), C & 0xffff);
			}
		}
		Out += TEXT("\"");
		return Out;
	}

	/** The state after a section as text, the same lines finalize_part4_lib.dump_part4 writes. */
	FString DumpState(const FState& St)
	{
		using namespace HtsFinalizePadsImpl;
		FString Text;
		Text.Reserve(64 * 1024 * 1024);
		Text += FString::Printf(TEXT("{\"out\": %d,\n"), St.Out.Num());
		for (const FHtsBuiltRoad& R : St.Out)
		{
			const uint32 Crc = Crc32(R.Pts.GetData(), static_cast<int64>(R.Pts.Num()) * 24);
			Text += FString::Printf(TEXT("[%d, %d, %s, %lld, %lld, %lld, %lld, %d, %u, %lld, %s, %d, %s, %s, %s, %d, %d, %d]\n"), R.Uid, R.Cls, *Q(R.Width), R.KeyA[0], R.KeyA[1], R.KeyB[0], R.KeyB[1], R.Pts.Num(), Crc,
				R.Way, *Q(R.WayOff), R.OneWayDir, *Q(R.RealM), *Q(R.MaxCut), *Q(R.MaxFill), R.bBridge ? 1 : 0, R.bTunnel ? 1 : 0, R.bBridgedGap ? 1 : 0);
		}
		Text += FString::Printf(TEXT("\"junctions\": %d\n"), St.Junctions.Num());
		for (const FJunction& J : St.Junctions)
		{
			Text += FString::Printf(TEXT("[%s, %s, %s, %s, %d, %s, %d, ["), *Q(J.X), *Q(J.Y), *Q(J.Z), *Q(J.R), J.N, *Q(J.W), J.Cls);
			for (int32 i = 0; i < J.Arms.Num(); ++i) Text += FString::Printf(TEXT("%s[%d, %d]"), i ? TEXT(", ") : TEXT(""), J.Arms[i].Key, J.Arms[i].Value);
			Text += TEXT("], [\"arms\", \"cls\", \"n\", \"r\", \"w\", \"x\", \"y\", \"z\"]]\n");
		}
		TArray<FString> Stages;
		St.Loss.GetKeys(Stages);
		Stages.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
		Text += TEXT("\"loss\": {");
		for (int32 s = 0; s < Stages.Num(); ++s)
		{
			TArray<int32> Cl;
			St.Loss[Stages[s]].GetKeys(Cl);
			Cl.Sort();
			Text += FString::Printf(TEXT("%s\"%s\": {"), s ? TEXT(", ") : TEXT(""), *Stages[s]);
			for (int32 i = 0; i < Cl.Num(); ++i) Text += FString::Printf(TEXT("%s\"%d\": %lld"), i ? TEXT(", ") : TEXT(""), Cl[i], St.Loss[Stages[s]][Cl[i]]);
			Text += TEXT("}");
		}
		Text += TEXT("}\n");
		Text += FString::Printf(TEXT("\"lost\": %d\n"), St.Lost.Num());
		for (const FLostNote& N : St.Lost)
		{
			Text += FString::Printf(TEXT("[%s, %d, %d, %s, %s, %s, %s, %s, %s, %s, %s]\n"), *JsonStr(N.Stage), N.Cls, N.Uid, *JsonStr(N.Ref), *Q(N.Len), *Q(N.A[0]), *Q(N.A[1]), *Q(N.A[2]), *Q(N.B[0]), *Q(N.B[1]), *Q(N.B[2]));
		}
		Text += TEXT("}\n");
		return Text;
	}

	/** A double as the shortest text that reads back to the same number (Python's repr). */
	void PutShortest(TArray<char>& B, double V)
	{
		char Buf[40];
		for (int32 Prec = 1; Prec <= 17; ++Prec)
		{
			FCStringAnsi::Snprintf(Buf, sizeof(Buf), "%.*g", Prec, V);
			if (FCStringAnsi::Atod(Buf) == V) break;
		}
		Put(B, Buf);
		bool bPlain = true;
		for (const char* P = Buf; *P; ++P) { if (*P == '.' || *P == 'e' || *P == 'E' || *P == 'n' || *P == 'i') bPlain = false; }
		if (bPlain) Put(B, ".0");
	}

	bool WriteNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, FString& OutError)
	{
		TArray<char> B;
		B.Reserve(96 * 1024 * 1024);
		Put(B, "{\"roads\": [\n");
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			Put(B, ri == 0 ? "" : ",\n");
			Put(B, "{\"cls\": "); PutInt(B, R.Cls);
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
			Put(B, ", \"uid\": "); PutInt(B, R.Uid);
			if (R.bHasStructure) { Put(B, ", \"structure\": "); PutString(B, R.Structure); }
			Put(B, "}");
		}
		Put(B, "], \"junctions\": [\n");
		for (int32 ji = 0; ji < Juncs.Num(); ++ji)
		{
			const FJunction& J = Juncs[ji];
			Put(B, ji == 0 ? "" : ",\n");
			Put(B, "{\"x\": "); PutRounded(B, J.X, 2);
			Put(B, ", \"y\": "); PutRounded(B, J.Y, 2);
			Put(B, ", \"z\": "); PutRounded(B, J.Z, 2);
			Put(B, ", \"r\": "); PutRounded(B, J.R, 2);
			Put(B, ", \"n\": "); PutInt(B, J.N);
			Put(B, ", \"w\": "); PutRounded(B, J.W, 2);
			Put(B, ", \"cls\": "); PutInt(B, J.Cls);
			Put(B, ", \"arms\": [");
			for (int32 k = 0; k < J.Arms.Num(); ++k) { Put(B, k ? ", [" : "["); PutInt(B, J.Arms[k].Key); Put(B, ", "); PutInt(B, J.Arms[k].Value); Put(B, "]"); }
			Put(B, "], \"ends\": [");
			for (int32 k = 0; k < J.Ends.Num(); ++k)
			{
				Put(B, k ? ", [" : "[");
				PutRounded(B, J.Ends[k].X, 2); Put(B, ", "); PutRounded(B, J.Ends[k].Y, 2); Put(B, ", "); PutShortest(B, J.Ends[k].Z); Put(B, ", "); PutInt(B, static_cast<int64>(J.Ends[k].W));
				Put(B, "]");
			}
			Put(B, "], \"core_r\": "); PutRounded(B, J.CoreR, 2);
			Put(B, ", \"curves\": [");
			for (int32 k = 0; k < J.Curves.Num(); ++k)
			{
				Put(B, k ? ", [" : "[");
				for (int32 m = 0; m < J.Curves[k].Num(); ++m)
				{
					Put(B, m ? ", [" : "[");
					PutRounded(B, J.Curves[k][m].X, 2); Put(B, ", "); PutRounded(B, J.Curves[k][m].Y, 2); Put(B, ", "); PutRounded(B, J.Curves[k][m].Z, 2);
					Put(B, "]");
				}
				Put(B, "]");
			}
			Put(B, "]}");
		}
		Put(B, "], \"step_m\": 5.0, \"note\": \"game metres; x east, y south, z road surface\"}");
		TArray<TArray<char>> Chunks;
		Chunks.Add(MoveTemp(B));
		return WriteChunks(File, Chunks, OutError);
	}

	bool WriteLost(const FString& File, const FState& St, FString& OutError)
	{
		TArray<char> B;
		Put(B, "[");
		for (int32 i = 0; i < St.Lost.Num(); ++i)
		{
			const FLostNote& N = St.Lost[i];
			Put(B, i ? ", " : "");
			Put(B, "{\"stage\": "); PutString(B, N.Stage);
			Put(B, ", \"cls\": "); PutInt(B, N.Cls);
			Put(B, ", \"uid\": "); PutInt(B, N.Uid);
			Put(B, ", \"ref\": "); PutString(B, N.Ref);
			Put(B, ", \"len\": "); PutRounded(B, N.Len, 1);
			Put(B, ", \"a\": ["); PutRounded(B, N.A[0], 1); Put(B, ", "); PutRounded(B, N.A[1], 1); Put(B, ", "); PutRounded(B, N.A[2], 1);
			Put(B, "], \"b\": ["); PutRounded(B, N.B[0], 1); Put(B, ", "); PutRounded(B, N.B[1], 1); Put(B, ", "); PutRounded(B, N.B[2], 1);
			Put(B, "]}");
		}
		Put(B, "]");
		TArray<TArray<char>> Chunks;
		Chunks.Add(MoveTemp(B));
		return WriteChunks(File, Chunks, OutError);
	}
}

void HtsFinalizePart4::FinishJunctions(FState& St)
{
	using namespace HtsFinalizeOutputImpl;
	TMap<int32, int32> Alive;
	for (int32 i = 0; i < St.Out.Num(); ++i) Alive.Add(St.Out[i].Uid, i);
	for (FJunction& J : St.Junctions)
	{
		TArray<TPair<int32, int32>> Arms;
		for (const TPair<int32, int32>& A : J.Arms) { if (Alive.Contains(A.Key)) Arms.Add(A); }
		J.Arms = MoveTemp(Arms);
		J.N = J.Arms.Num();
		J.Ends.Reset(); J.Curves.Reset(); J.CoreR = 0.0;
		if (J.Arms.Num() < 2) continue;                                          // every road of this pad was dropped: the pad goes with them
		double HalfMax = 0.0;
		for (int32 k = 0; k < J.Arms.Num(); ++k)
		{
			const FHtsBuiltRoad& R = St.Out[Alive[J.Arms[k].Key]];
			const FVector3d& E = J.Arms[k].Value == 0 ? R.Pts[0] : R.Pts.Last();
			J.Ends.Add(FVector4d(RoundPy(E.X, 2), RoundPy(E.Y, 2), R.Width, R.Cls));
			const double Half = R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder;
			HalfMax = k == 0 ? Half : FMath::Max(HalfMax, Half);
		}
		J.CoreR = RoundPy(CoreRadius(HalfMax), 2);                               // the connector curve of every arm: the terrain carve flattens the ground under these
		for (const TPair<int32, int32>& A : J.Arms)
		{
			const FHtsBuiltRoad& R = St.Out[Alive[A.Key]];
			const FVector3d& E = A.Value == 0 ? R.Pts[0] : R.Pts.Last();
			const FVector2d H = HtsBridgeGapsImpl::Heading(R.Pts, A.Value == 0, 4.0);
			TArray<FVector2d> C;
			TArray<double> T;
			TArray<FVector3d>& Curve = J.Curves.AddDefaulted_GetRef();
			if (!Connector(FVector2d(E.X, E.Y), H, FVector2d(J.X, J.Y), J.CoreR, C, T)) continue;
			for (int32 i = 0; i < C.Num(); ++i) Curve.Add(FVector3d(RoundPy(C[i].X, 2), RoundPy(C[i].Y, 2), RoundPy(E.Z + (J.Z - E.Z) * Ease(T[i]), 2)));
		}
	}
	TArray<FJunction> Keep;
	for (FJunction& J : St.Junctions) { if (J.Arms.Num() >= 2) Keep.Add(MoveTemp(J)); }
	St.Junctions = MoveTemp(Keep);
}

bool HtsFinalizePart4::Run(FState& St, const FRunOptions& O, FRunStats& OutStats, FString& OutError)
{
	using namespace HtsFinalizeOutputImpl;
	const double T0 = FPlatformTime::Seconds();
	auto Section = [&](const TCHAR* Name) -> bool
	{
		if (O.DumpPrefix.IsEmpty()) return true;
		const FString File = FString::Printf(TEXT("%s_%s.txt"), *O.DumpPrefix, Name);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveStringToFile(DumpState(St), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
		return true;
	};
	double T = FPlatformTime::Seconds();
	auto Lap = [&]() { const double Now = FPlatformTime::Seconds(); const double D = Now - T; T = Now; return D; };

	const FClearanceResult Clr = Clearance(St);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level clearance: %lld conflicts between roads at different heights; %lld road ends trimmed, %lld roads dropped, %lld main-road conflicts in mid-road left (%.1f s)"), Clr.Conflicts, Clr.Trimmed, Clr.Dropped, Clr.Left, Lap());
	if (!Section(TEXT("1_clearance"))) return false;
	T = FPlatformTime::Seconds();

	int64 Stacks = 0;
	const int64 NOverlap = OverlapPasses(St, Stacks);
	const int64 NStubs1 = DropStubs(St);
	UE_LOG(LogHtsWorldGen, Log, TEXT("overlap passes: %lld roads dropped, %lld stacks spared; %lld stubs dropped after their neighbour was dropped (%.1f s)"), NOverlap, Stacks, NStubs1, Lap());
	if (!Section(TEXT("2_overlap_stubs"))) return false;
	T = FPlatformTime::Seconds();

	const FLateRepairResult L1 = LateRepair(St, O.bPythonTags);
	UE_LOG(LogHtsWorldGen, Log, TEXT("late repair 1: %lld late gaps closed, %lld short links, %lld loose ends joined to a pad, %lld T-joins, %lld pad arms carried on (%.1f s)"), L1.Late, L1.Short, L1.Pad, L1.TJoins, L1.Extended, Lap());
	if (!Section(TEXT("3_late_repair_1"))) return false;
	T = FPlatformTime::Seconds();

	int64 NBranches = 0, NLanes = 0;
	for (int32 It = 0; It < 3; ++It) { const int64 N = DropDeadBranches(St, 170.0, 2); NBranches += N; if (!N) break; }
	for (int32 It = 0; It < 3; ++It) { const int64 N = DropDeadBranches(St, 80.0, 4); NLanes += N; if (!N) break; }
	const FLateRepairResult L2 = LateRepair(St, O.bPythonTags);
	UE_LOG(LogHtsWorldGen, Log, TEXT("dead branches: %lld highway, %lld lane; late repair 2: %lld late gaps, %lld short links, %lld pad joins, %lld T-joins, %lld extended (%.1f s)"), NBranches, NLanes, L2.Late, L2.Short, L2.Pad, L2.TJoins, L2.Extended, Lap());
	if (!Section(TEXT("4_dead_branches_late_repair_2"))) return false;
	T = FPlatformTime::Seconds();

	const int64 NMerge = MergeHeights(St);
	const int64 NNudge = NudgeApart(St);
	const int64 NPin = PinJoints(St);
	UE_LOG(LogHtsWorldGen, Log, TEXT("%lld pairs merged to one height, %lld roads nudged sideways, %lld joints pinned (%.1f s)"), NMerge, NNudge, NPin, Lap());
	if (!Section(TEXT("5_merge_nudge_pin"))) return false;
	T = FPlatformTime::Seconds();

	const int64 NLoops = DropPadLoops(St);
	const int64 NStubs2 = DropStubs(St);
	int64 NIslands = 0;
	double IslandKm = 0.0;
	const int64 NIslandRoads = DropIslands(St, NIslands, IslandKm);
	const int64 NFlat = DropCollapsed(St);
	UE_LOG(LogHtsWorldGen, Log, TEXT("%lld pad loops, %lld stubs, %lld islands (%lld roads, %.1f km), %lld collapsed roads dropped (%.1f s)"), NLoops, NStubs2, NIslands, NIslandRoads, IslandKm, NFlat, Lap());
	if (!Section(TEXT("6_loops_stubs_islands_collapsed"))) return false;
	T = FPlatformTime::Seconds();

	FinishJunctions(St);
	OutStats.Roads = St.Out.Num();
	OutStats.Junctions = St.Junctions.Num();
	const double TWrite = FPlatformTime::Seconds();
	if (!O.OutFolder.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*O.OutFolder, true);
		if (!WriteLost(O.OutFolder / TEXT("kumaon_roads_lost.json"), St, OutError)) return false;
		if (!WriteNetwork(O.OutFolder / TEXT("kumaon_roads_pre.json"), St.Out, St.Junctions, OutError)) return false;
	}
	OutStats.SecondsWrite = FPlatformTime::Seconds() - TWrite;
	OutStats.SecondsTotal = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("part 4: %lld roads, %lld pads written (%.1f s, %.1f s of it the files)"), OutStats.Roads, OutStats.Junctions, OutStats.SecondsTotal, OutStats.SecondsWrite);
	return true;
}

bool HtsFinalizePart4::WriteNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, FString& OutError)
{
	return HtsFinalizeOutputImpl::WriteNetwork(File, Roads, Juncs, OutError);
}

bool HtsFinalizeLate::Run(const FHtsFinalizeLateOptions& Options, FString& OutError, FHtsFinalizePadsStats* OutStats)
{
	FState St;
	if (!HtsRoadBuildIo::ReadRawNetwork(Options.StateFile, St.Roads, OutError)) return false;
	if (!HtsRoadBuildIo::ReadJunctions(Options.StateFile, St.Junctions, OutError)) return false;
	St.Out = MoveTemp(St.Roads);
	HtsFinalizePart4::FRunOptions O;
	O.DumpPrefix = Options.Dump4Prefix; O.OutFolder = Options.OutFolder; O.bPythonTags = Options.bPythonTags;
	HtsFinalizePart4::FRunStats S;
	const double T = FPlatformTime::Seconds();
	if (!HtsFinalizePart4::Run(St, O, S, OutError)) return false;
	if (OutStats) { OutStats->Part4Roads = S.Roads; OutStats->Part4Junctions = S.Junctions; OutStats->SecondsPart4 = FPlatformTime::Seconds() - T; }
	return true;
}
