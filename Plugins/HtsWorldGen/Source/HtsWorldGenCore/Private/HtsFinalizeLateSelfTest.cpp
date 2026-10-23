#include "HtsFinalizePads.h"

#include "HtsRoadBuildIo.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace HtsFinalizeLateSelfTestImpl
{
#include "HtsFinalizeLateSelfTestData.inl"

	template <int32 N>
	FString Join(const char* const (&Chunks)[N])
	{
		FString S;
		for (int32 i = 0; i < N; ++i) S += FString(UTF8_TO_TCHAR(Chunks[i]));
		return S;
	}

	bool SameJunction(const HtsFinalizeState::FJunction& A, const HtsFinalizeState::FJunction& B)
	{
		if (A.X != B.X || A.Y != B.Y || A.Z != B.Z || A.R != B.R || A.W != B.W || A.N != B.N || A.Cls != B.Cls || A.CoreR != B.CoreR) return false;
		if (A.Arms.Num() != B.Arms.Num() || A.Ends.Num() != B.Ends.Num() || A.Curves.Num() != B.Curves.Num()) return false;
		for (int32 i = 0; i < A.Arms.Num(); ++i) { if (A.Arms[i].Key != B.Arms[i].Key || A.Arms[i].Value != B.Arms[i].Value) return false; }
		for (int32 i = 0; i < A.Ends.Num(); ++i) { if (A.Ends[i] != B.Ends[i]) return false; }
		for (int32 i = 0; i < A.Curves.Num(); ++i)
		{
			if (A.Curves[i].Num() != B.Curves[i].Num()) return false;
			for (int32 k = 0; k < A.Curves[i].Num(); ++k) { if (A.Curves[i][k] != B.Curves[i][k]) return false; }
		}
		return true;
	}

	bool SameRoad(const FHtsBuiltRoad& A, const FHtsBuiltRoad& B)
	{
		if (A.Uid != B.Uid || A.Cls != B.Cls || A.Ref != B.Ref || A.Width != B.Width || A.RealM != B.RealM || A.bBridge != B.bBridge || A.bTunnel != B.bTunnel || A.bBridgedGap != B.bBridgedGap) return false;
		if (A.KeyA[0] != B.KeyA[0] || A.KeyA[1] != B.KeyA[1] || A.KeyB[0] != B.KeyB[0] || A.KeyB[1] != B.KeyB[1]) return false;
		if (A.Way != B.Way || A.WayOff != B.WayOff || A.OneWayDir != B.OneWayDir || A.MaxCut != B.MaxCut || A.MaxFill != B.MaxFill) return false;
		if (A.Pts.Num() != B.Pts.Num()) return false;
		for (int32 i = 0; i < A.Pts.Num(); ++i) { if (A.Pts[i] != B.Pts[i]) return false; }
		return true;
	}
}

bool HtsFinalizeLate::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	using namespace HtsFinalizeLateSelfTestImpl;
	IFileManager::Get().MakeDirectory(*WorkFolder, true);
	const FString Input = WorkFolder / TEXT("late_input.json"), Prefix = WorkFolder / TEXT("late"), Files = WorkFolder / TEXT("late_files"), ExpectPre = WorkFolder / TEXT("late_expected_pre.json");
	if (!FFileHelper::SaveStringToFile(Join(kLateInput), *Input, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutReport = TEXT("FAIL cannot write the test files"); return false; }
	FHtsFinalizeLateOptions O;
	O.StateFile = Input; O.Dump4Prefix = Prefix; O.OutFolder = Files; O.bPythonTags = true;
	FString Err;
	if (!HtsFinalizeLate::Run(O, Err)) { OutReport = TEXT("FAIL the run: ") + Err; return false; }
	int32 Checks = 0, Failures = 0;
	FString Report;
	auto CompareText = [&](const FString& Name, const FString& File, const FString& Expect)
	{
		++Checks;
		FString Got;
		FFileHelper::LoadFileToString(Got, *File);
		if (Got == Expect) return;
		++Failures;
		TArray<FString> A, B;
		Got.ParseIntoArrayLines(A, false);
		Expect.ParseIntoArrayLines(B, false);
		for (int32 i = 0; i < FMath::Min(A.Num(), B.Num()); ++i)
		{
			if (A[i] != B[i]) { Report += FString::Printf(TEXT("FAIL %s: the state differs from the Python state in line %d:\n  C++    %s\n  Python %s\n"), *Name, i + 1, *A[i].Left(300), *B[i].Left(300)); break; }
		}
		if (A.Num() != B.Num()) Report += FString::Printf(TEXT("FAIL %s: %d lines, the Python state has %d\n"), *Name, A.Num(), B.Num());
	};
	CompareText(TEXT("clearance"), Prefix + TEXT("_1_clearance.txt"), Join(kLateExpect1));
	CompareText(TEXT("overlap and stubs"), Prefix + TEXT("_2_overlap_stubs.txt"), Join(kLateExpect2));
	CompareText(TEXT("late repair 1"), Prefix + TEXT("_3_late_repair_1.txt"), Join(kLateExpect3));
	CompareText(TEXT("dead branches and late repair 2"), Prefix + TEXT("_4_dead_branches_late_repair_2.txt"), Join(kLateExpect4));
	CompareText(TEXT("merge, nudge, pin"), Prefix + TEXT("_5_merge_nudge_pin.txt"), Join(kLateExpect5));
	CompareText(TEXT("loops, stubs, islands, collapsed"), Prefix + TEXT("_6_loops_stubs_islands_collapsed.txt"), Join(kLateExpect6));
	CompareText(TEXT("kumaon_roads_lost.json"), Files / TEXT("kumaon_roads_lost.json"), Join(kLateLost));

	// kumaon_roads_pre.json: the roads and pads, number for number (the text layout of the two writers differs)
	++Checks;
	if (!FFileHelper::SaveStringToFile(Join(kLatePre), *ExpectPre, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutReport = TEXT("FAIL cannot write the expected file"); return false; }
	TArray<FHtsBuiltRoad> RoadsGot, RoadsWant;
	TArray<HtsFinalizeState::FJunction> PadsGot, PadsWant;
	FString E1, E2, E3, E4;
	if (!HtsRoadBuildIo::ReadRawNetwork(Files / TEXT("kumaon_roads_pre.json"), RoadsGot, E1) || !HtsRoadBuildIo::ReadRawNetwork(ExpectPre, RoadsWant, E2)
		|| !HtsRoadBuildIo::ReadJunctions(Files / TEXT("kumaon_roads_pre.json"), PadsGot, E3) || !HtsRoadBuildIo::ReadJunctions(ExpectPre, PadsWant, E4))
	{
		Report += TEXT("FAIL cannot read kumaon_roads_pre.json: ") + E1 + E2 + E3 + E4 + TEXT("\n");
		++Failures;
	}
	else
	{
		bool bSame = RoadsGot.Num() == RoadsWant.Num() && PadsGot.Num() == PadsWant.Num();
		if (!bSame) Report += FString::Printf(TEXT("FAIL kumaon_roads_pre.json: %d roads and %d pads, the Python file has %d and %d\n"), RoadsGot.Num(), PadsGot.Num(), RoadsWant.Num(), PadsWant.Num());
		for (int32 i = 0; bSame && i < RoadsGot.Num(); ++i)
		{
			if (!SameRoad(RoadsGot[i], RoadsWant[i])) { bSame = false; Report += FString::Printf(TEXT("FAIL kumaon_roads_pre.json: road %d (uid %d) differs from the Python file\n"), i, RoadsGot[i].Uid); }
		}
		for (int32 i = 0; bSame && i < PadsGot.Num(); ++i)
		{
			if (!SameJunction(PadsGot[i], PadsWant[i])) { bSame = false; Report += FString::Printf(TEXT("FAIL kumaon_roads_pre.json: pad %d differs from the Python file\n"), i); }
		}
		if (!bSame) ++Failures;
	}
	OutReport = Report + FString::Printf(TEXT("%d checks, %d failed"), Checks, Failures);
	return Failures == 0;
}
