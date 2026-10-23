#include "HtsDataStructures.h"

#include "HtsRoadBuildIo.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace HtsDataStructuresSelfTestImpl
{
#include "HtsDataStructuresSelfTestData.inl"

	template <int32 N>
	FString Join(const char* const (&Chunks)[N])
	{
		FString S;
		for (int32 i = 0; i < N; ++i) S += FString(UTF8_TO_TCHAR(Chunks[i]));
		return S;
	}

	/** A .npy file (version 1.0) of a 129 x 129 float32 grid: z = 100 + column / 64 + row / 128, exact in binary (the plane the Python side of the data uses). */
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

	bool SameRoad(const FHtsBuiltRoad& A, const FHtsBuiltRoad& B)
	{
		if (A.Uid != B.Uid || A.Cls != B.Cls || A.Ref != B.Ref || A.Width != B.Width || A.RealM != B.RealM || A.bBridge != B.bBridge || A.bTunnel != B.bTunnel || A.bBridgedGap != B.bBridgedGap) return false;
		if (A.bHasStructure != B.bHasStructure || A.Structure != B.Structure) return false;
		if (A.KeyA[0] != B.KeyA[0] || A.KeyA[1] != B.KeyA[1] || A.KeyB[0] != B.KeyB[0] || A.KeyB[1] != B.KeyB[1]) return false;
		if (A.Way != B.Way || A.WayOff != B.WayOff || A.OneWayDir != B.OneWayDir || A.MaxCut != B.MaxCut || A.MaxFill != B.MaxFill) return false;
		if (A.Pts.Num() != B.Pts.Num()) return false;
		for (int32 i = 0; i < A.Pts.Num(); ++i) { if (A.Pts[i] != B.Pts[i]) return false; }
		return true;
	}
}

bool HtsDataStructuresTest::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	using namespace HtsDataStructuresSelfTestImpl;
	IFileManager::Get().MakeDirectory(*WorkFolder, true);
	const FString Pre = WorkFolder / TEXT("structures_pre.json"), Rivers = WorkFolder / TEXT("structures_rivers.json"), Terrain = WorkFolder / TEXT("structures_terrain.npy");
	const FString Files = WorkFolder / TEXT("structures_files"), ExpectFile = WorkFolder / TEXT("structures_expected.json");
	if (!FFileHelper::SaveStringToFile(Join(kStructInput), *Pre, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !FFileHelper::SaveStringToFile(Join(kStructRivers), *Rivers, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !FFileHelper::SaveStringToFile(Join(kStructExpect), *ExpectFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !WriteTerrain(Terrain)) { OutReport = TEXT("FAIL cannot write the test files"); return false; }
	FHtsDataStructuresOptions O;
	O.RoadsFile = Pre; O.TerrainFile = Terrain; O.RiversFile = Rivers; O.OutFolder = Files; O.bPythonTags = true; O.LandscapeVerts = 129;
	FHtsDataStructures S;
	FString Err;
	if (!S.Run(O, Err)) { OutReport = TEXT("FAIL the run: ") + Err; return false; }
	int32 Checks = 0, Failures = 0;
	FString Report;
	// the counts the Python code prints
	++Checks;
	const FHtsDataStructuresStats& St = S.Stats;
	if (St.RoadsIn != 13 || St.RoadsOut != 31 || St.StackStretches != 1 || St.Viaducts != 2 || St.Tunnels != 2 || St.Rivers != 6 || St.Osm != 1 || St.Unflagged != 3)
	{
		++Failures;
		Report += FString::Printf(TEXT("FAIL counts: %lld -> %lld roads, %lld stacks, viaduct %lld, tunnel %lld, river %lld, osm %lld, %lld flags dropped (Python: 13 -> 31, 1, 2, 2, 6, 1, 3)\n"), St.RoadsIn, St.RoadsOut, St.StackStretches, St.Viaducts, St.Tunnels, St.Rivers, St.Osm, St.Unflagged);
	}
	// kumaon_roads.json: the roads and pads, number for number
	++Checks;
	TArray<FHtsBuiltRoad> RoadsGot, RoadsWant;
	TArray<HtsFinalizeState::FJunction> PadsGot, PadsWant;
	FString E1, E2, E3, E4;
	if (!HtsRoadBuildIo::ReadRawNetwork(Files / TEXT("kumaon_roads.json"), RoadsGot, E1) || !HtsRoadBuildIo::ReadRawNetwork(ExpectFile, RoadsWant, E2)
		|| !HtsRoadBuildIo::ReadJunctions(Files / TEXT("kumaon_roads.json"), PadsGot, E3) || !HtsRoadBuildIo::ReadJunctions(ExpectFile, PadsWant, E4))
	{
		++Failures;
		Report += TEXT("FAIL cannot read kumaon_roads.json: ") + E1 + E2 + E3 + E4 + TEXT("\n");
	}
	else
	{
		bool bSame = RoadsGot.Num() == RoadsWant.Num() && PadsGot.Num() == PadsWant.Num();
		if (!bSame) Report += FString::Printf(TEXT("FAIL kumaon_roads.json: %d roads and %d pads, the Python file has %d and %d\n"), RoadsGot.Num(), PadsGot.Num(), RoadsWant.Num(), PadsWant.Num());
		for (int32 i = 0; bSame && i < RoadsGot.Num(); ++i)
		{
			if (!SameRoad(RoadsGot[i], RoadsWant[i])) { bSame = false; Report += FString::Printf(TEXT("FAIL kumaon_roads.json: road %d (uid %d, structure '%s') differs from the Python file\n"), i, RoadsGot[i].Uid, *RoadsGot[i].Structure); }
		}
		for (int32 i = 0; bSame && i < PadsGot.Num(); ++i)
		{
			if (PadsGot[i].Arms.Num() != PadsWant[i].Arms.Num()) bSame = false;
			for (int32 k = 0; bSame && k < PadsGot[i].Arms.Num(); ++k) { if (PadsGot[i].Arms[k].Key != PadsWant[i].Arms[k].Key || PadsGot[i].Arms[k].Value != PadsWant[i].Arms[k].Value) bSame = false; }
			if (PadsGot[i].X != PadsWant[i].X || PadsGot[i].Y != PadsWant[i].Y || PadsGot[i].R != PadsWant[i].R || PadsGot[i].CoreR != PadsWant[i].CoreR || PadsGot[i].Ends.Num() != PadsWant[i].Ends.Num()) bSame = false;
			if (!bSame) Report += FString::Printf(TEXT("FAIL kumaon_roads.json: pad %d differs from the Python file\n"), i);
		}
		if (!bSame) ++Failures;
	}
	OutReport = Report + FString::Printf(TEXT("%d checks, %d failed"), Checks, Failures);
	return Failures == 0;
}
