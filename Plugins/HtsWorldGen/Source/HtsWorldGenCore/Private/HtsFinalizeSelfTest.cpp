#include "HtsFinalizeRepair.h"

#include "HtsRoadBuildIo.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace HtsFinalizeSelfTestImpl
{
#include "HtsFinalizeSelfTestData.inl"

	template <int32 N>
	FString Join(const char* const (&Chunks)[N])
	{
		FString S;
		for (int32 i = 0; i < N; ++i) S += FString(UTF8_TO_TCHAR(Chunks[i]));
		return S;
	}
}

bool HtsFinalize::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	using namespace HtsFinalizeSelfTestImpl;
	FString Report;
	int32 Checks = 0, Failures = 0;
	const FString Exp = WorkFolder / TEXT("expected"), Res = WorkFolder / TEXT("result");
	IFileManager::Get().MakeDirectory(*Exp, true);
	IFileManager::Get().MakeDirectory(*Res, true);
	const FString InputFile = WorkFolder / TEXT("input.json");
	++Checks;
	if (!FFileHelper::SaveStringToFile(Join(kFinInput), *InputFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutReport = TEXT("cannot write the input"); return false; }
	const FString Expected[5] = { Join(kFinStep1), Join(kFinStep2), Join(kFinStep3), Join(kFinStep4), Join(kFinStep5) };
	for (int32 i = 0; i < 5; ++i) FFileHelper::SaveStringToFile(Expected[i], *(Exp / FString::Printf(TEXT("%d.json"), i + 1)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	TArray<FHtsBuiltRoad> Roads;
	FString Err;
	if (!HtsRoadBuildIo::ReadRawNetwork(InputFile, Roads, Err)) { OutReport = Err; return false; }
	int64 Dropped = 0, Bridged = 0, Crossings = 0, Snapped[6] = {};
	double Km = 0.0;
	static const TCHAR* const Names[5] = { TEXT("thin_dense"), TEXT("bridge_gaps"), TEXT("repair_network"), TEXT("drop_micro_stubs"), TEXT("thin_side_roads") };
	for (int32 Step = 0; Step < 5; ++Step)
	{
		switch (Step)
		{
		case 0: HtsFinalize::ThinDense(Roads, Dropped, Km); break;
		case 1: HtsFinalize::BridgeGaps(Roads, 3, true, Bridged); break;
		case 2: HtsFinalize::RepairNetwork(Roads, true, Crossings, Snapped); break;
		case 3: HtsFinalize::DropMicroStubs(Roads, Dropped); break;
		default: HtsFinalize::ThinSideRoads(Roads, Dropped, Km); break;
		}
		const FString Out = Res / FString::Printf(TEXT("%d.json"), Step + 1);
		++Checks;
		if (!HtsRoadBuildIo::WriteRawNetwork(Out, Roads, true, 5.0, Err)) { ++Failures; Report += FString::Printf(TEXT("FAIL %s: cannot write: %s\n"), Names[Step], *Err); continue; }
		HtsRoadBuild::FCompareResult C;
		++Checks;
		if (!HtsRoadBuild::CompareNetworks(Exp / FString::Printf(TEXT("%d.json"), Step + 1), Out, C, Err, true) || !C.IsSame(0.0))
		{
			++Failures;
			Report += FString::Printf(TEXT("FAIL %s: %s\n"), Names[Step], *C.ToString(0.0));
		}
	}
	// the numbers the Python functions printed for this network
	++Checks;
	if (Snapped[3] != 2 || Snapped[4] != 11 || Crossings != 1) { ++Failures; Report += FString::Printf(TEXT("FAIL repair_network counted %lld crossings, joins by class 3: %lld, 4: %lld (expected 1, 2, 11)\n"), Crossings, Snapped[3], Snapped[4]); }
	OutReport = Report + FString::Printf(TEXT("%d checks, %d failed"), Checks, Failures);
	return Failures == 0;
}
