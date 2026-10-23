#include "HtsFinalizePads.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace HtsFinalizePadsSelfTestImpl
{
#include "HtsFinalizePadsSelfTestData.inl"

	template <int32 N>
	FString Join(const char* const (&Chunks)[N])
	{
		FString S;
		for (int32 i = 0; i < N; ++i) S += FString(UTF8_TO_TCHAR(Chunks[i]));
		return S;
	}

	/** A .npy file (version 1.0) of a 129 x 129 float32 grid: z = 100 + column / 64 + row / 128, exact in binary. */
	bool WriteTerrain(const FString& File)
	{
		const int32 N = 129;
		FString Dict = FString::Printf(TEXT("{'descr': '<f4', 'fortran_order': False, 'shape': (%d, %d), }"), N, N);
		while ((10 + Dict.Len() + 1) % 64 != 0) Dict.AppendChar(' ');
		Dict.AppendChar('\n');
		TArray<uint8> B;
		const uint8 Magic[8] = { 0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0 };
		B.Append(Magic, 8);
		B.Add(static_cast<uint8>(Dict.Len() & 255)); B.Add(static_cast<uint8>(Dict.Len() >> 8));
		for (int32 i = 0; i < Dict.Len(); ++i) B.Add(static_cast<uint8>(Dict[i]));
		for (int32 r = 0; r < N; ++r)
		{
			for (int32 c = 0; c < N; ++c)
			{
				const float V = 100.0f + c * 0.015625f + r * 0.0078125f;
				B.Append(reinterpret_cast<const uint8*>(&V), 4);
			}
		}
		return FFileHelper::SaveArrayToFile(B, *File);
	}
}

bool HtsFinalizePadsTest::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	using namespace HtsFinalizePadsSelfTestImpl;
	IFileManager::Get().MakeDirectory(*WorkFolder, true);
	const FString Input = WorkFolder / TEXT("input.json"), Terrain = WorkFolder / TEXT("terrain.npy"), Dump = WorkFolder / TEXT("state.txt"), Dump3 = WorkFolder / TEXT("state3.txt");
	if (!FFileHelper::SaveStringToFile(Join(kPadsInput), *Input, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !WriteTerrain(Terrain)) { OutReport = TEXT("FAIL cannot write the test files"); return false; }
	FHtsFinalizePadsOptions O;
	O.RoadsFile = Input; O.TerrainFile = Terrain; O.DumpFile = Dump; O.Dump3File = Dump3; O.bPythonTags = true; O.LandscapeVerts = 129;
	FHtsFinalizePads Pads;
	FString Err;
	if (!Pads.Run(O, Err)) { OutReport = TEXT("FAIL the run: ") + Err; return false; }
	int32 Checks = 3, Failures = 0;
	FString Report;
	auto CompareText = [&](const TCHAR* Name, const FString& File, const FString& Expect)
	{
		FString Got;
		FFileHelper::LoadFileToString(Got, *File);
		if (Got == Expect) return;
		++Failures;
		TArray<FString> A, B;
		Got.ParseIntoArrayLines(A, false);
		Expect.ParseIntoArrayLines(B, false);
		for (int32 i = 0; i < FMath::Min(A.Num(), B.Num()); ++i)
		{
			if (A[i] != B[i]) { Report += FString::Printf(TEXT("FAIL %s: the state differs from the Python state in line %d:\n  C++    %s\n  Python %s\n"), Name, i + 1, *A[i].Left(300), *B[i].Left(300)); break; }
		}
		if (A.Num() != B.Num()) Report += FString::Printf(TEXT("FAIL %s: %d lines, the Python state has %d\n"), Name, A.Num(), B.Num());
	};
	CompareText(TEXT("pads, arms, trim and healing"), Dump, Join(kPadsExpect));
	CompareText(TEXT("heights and profiles"), Dump3, Join(kHeightsExpect));
	OutReport = Report + FString::Printf(TEXT("%d checks, %d failed"), Checks, Failures);
	return Failures == 0;
}
