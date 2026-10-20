#include "HtsGenerate.h"

#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

FHtsGenerateOptions FHtsGenerator::DefaultOptions()
{
	FHtsGenerateOptions O;
	const FString Gen = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
	O.NetworkFile = Gen / TEXT("kumaon_roads.json");
	O.BaseFile = Gen / TEXT("kumaon_base.r16");
	O.InputsDir = Gen;
	O.OutR16 = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_cpp.r16"));
	return O;
}

void FHtsGenerator::ParseOptions(const FString& Params, FHtsGenerateOptions& O)
{
	auto Path = [&](const TCHAR* Key, FString& Dst) { FString V; if (FParse::Value(*Params, Key, V) && !V.IsEmpty()) Dst = FPaths::ConvertRelativePathToFull(V); };
	Path(TEXT("Network="), O.NetworkFile);
	Path(TEXT("Base="), O.BaseFile);
	Path(TEXT("Inputs="), O.InputsDir);
	Path(TEXT("OutR16="), O.OutR16);
	Path(TEXT("DumpNetwork="), O.DumpNetwork);
	Path(TEXT("AuditOut="), O.AuditFile);
	FParse::Value(*Params, TEXT("Soften="), O.SoftenPasses);
	FParse::Value(*Params, TEXT("SoftenMax="), O.SoftenMaxM);
	FParse::Value(*Params, TEXT("SuperSample="), O.SuperSample);
	O.bHeal = !FParse::Param(*Params, TEXT("NoHeal"));
	O.bAudit = FParse::Param(*Params, TEXT("Audit"));
	O.Mesher.bCondition = !FParse::Param(*Params, TEXT("NoCondition"));
	O.Mesher.bPads = !FParse::Param(*Params, TEXT("NoPads"));
	O.Mesher.Duplicates.bEnabled = !FParse::Param(*Params, TEXT("NoDuplicates"));
	O.Mesher.Snap.bEnabled = !FParse::Param(*Params, TEXT("NoSnap"));
	O.Mesher.Stubs.bEnabled = !FParse::Param(*Params, TEXT("NoStubs"));
	O.Mesher.Merge.bFillets = !FParse::Param(*Params, TEXT("NoFillets"));
	O.Mesher.Topology.bEnabled = !FParse::Param(*Params, TEXT("NoTopology"));
	O.Mesher.Collapse.bEnabled = !FParse::Param(*Params, TEXT("NoCollapse"));
	O.Mesher.Merge.bEnabled = !FParse::Param(*Params, TEXT("NoMerge"));
	O.Mesher.Link.bEnabled = !FParse::Param(*Params, TEXT("NoLink"));
	O.Mesher.Widen.bEnabled = !FParse::Param(*Params, TEXT("NoWiden"));
	O.Mesher.Stack.bEnabled = !FParse::Param(*Params, TEXT("NoStack"));
	O.Mesher.bDeadEnds = !FParse::Param(*Params, TEXT("NoDeadEnds"));
}

bool FHtsGenerator::Run(const FHtsGenerateOptions& Opt, FHtsGenerateResult& Out, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	const FHtsGeoRef Geo;
	FHtsRoadNetwork Net;
	if (!Net.LoadJson(Opt.NetworkFile, OutError)) return false;
	FHtsCarveInputs Inputs;
	if (!Inputs.LoadDirectory(Opt.InputsDir, OutError)) return false;
	TArray<float> BaseZ;
	if (!FHtsCarver::LoadR16(Opt.BaseFile, Geo, BaseZ, OutError)) return false;

	// 1. the network the mesh and the carve both use
	FHtsMesherOptions Prep = Opt.Mesher;
	FHtsMesherStats PrepStats;
	FHtsRoadMesher::PrepareNetwork(Net, Prep, Out.Prepared, &PrepStats);
	if (!Opt.DumpNetwork.IsEmpty())
	{
		FString Err;
		if (!Out.Prepared.SaveJson(Opt.DumpNetwork, Err)) UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: %s"), *Err);
	}

	// 2. a first mesh on the natural ground: only for the ground plans of the junction surfaces
	TArray<FHtsPadHull> Hulls;
	{
		FHtsMesherOptions First = Opt.Mesher;
		First.bSkipPreparation = true;
		First.bCondition = false;
		First.bStructures = false;
		FHtsHeightField Natural(Geo, TArray<float>(BaseZ));
		FHtsMeshCells Scratch(Geo);
		FHtsMesherStats S;
		FHtsRoadMesher::Build(Out.Prepared, Geo, &Natural, First, Scratch, S, nullptr, &Hulls);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d junction surfaces give the carve their ground plans"), Hulls.Num());
	}

	// 3. the terrain follows the roads and the junction surfaces that are built
	TArray<float> CarvedZ;
	{
		Inputs.PadHulls.Reset();
		for (const FHtsPadHull& H : Hulls) { FHtsCarvePadHull C; C.Pts = H.Pts; C.Z = H.Z; Inputs.PadHulls.Add(MoveTemp(C)); }
		Inputs.Ribbons.Reset();                                  // the pad ribbons of the Python run belong to its junction surfaces; ours come from the mesh run
		FHtsCarveOptions CO;
		CO.SoftenPasses = Opt.SoftenPasses;
		CO.SoftenMaxM = Opt.SoftenMaxM;
		CO.SuperSample = Opt.SuperSample;
		if (!FHtsCarver::Carve(Out.Prepared, Inputs, BaseZ, CarvedZ, Out.CarveStats, Geo, CO)) { OutError = TEXT("carve failed"); return false; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: carve %.2f s (super sample x%d), %lld face vertices softened (%d passes)"), Out.CarveStats.TotalSeconds, Opt.SuperSample, Out.CarveStats.VerticesSoftened, Opt.SoftenPasses);
	}
	if (!Opt.OutR16.IsEmpty())
	{
		TArray<uint16> U16;
		FHtsCarver::ToU16(CarvedZ, Geo, U16);
		if (!FHtsCarver::SaveR16(Opt.OutR16, U16, OutError)) return false;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: wrote the carved ground %s"), *Opt.OutR16);
	}

	// 4. the real mesh on the carved ground
	Out.Cells = MakeUnique<FHtsMeshCells>(Geo);
	{
		FHtsMesherOptions Second = Opt.Mesher;
		Second.bSkipPreparation = true;
		FHtsHeightField Ground(Geo, MoveTemp(CarvedZ));
		FHtsRoadMesher::Build(Out.Prepared, Geo, &Ground, Second, *Out.Cells, Out.MeshStats);
		Out.MeshStats.Duplicates = PrepStats.Duplicates;
		Out.MeshStats.Snapped = PrepStats.Snapped;
		Out.MeshStats.StubsDropped = PrepStats.StubsDropped;
		Out.MeshStats.Fillets = PrepStats.Fillets;
		Out.MeshStats.Bridged = PrepStats.Bridged;
		Out.MeshStats.Nodes = PrepStats.Nodes;
		Out.MeshStats.Contracted = PrepStats.Contracted;
		Out.MeshStats.Collapsed = PrepStats.Collapsed;
		Out.MeshStats.BendsMerged = PrepStats.BendsMerged;
	}
	if (Opt.bAudit)
	{
		FHtsAuditOptions AO;
		FHtsRoadAudit::Run(*Out.Cells, &Out.Prepared, AO, Out.Audit);
		TArray<FString> Lines;
		Out.Audit.Summary().ParseIntoArrayLines(Lines);
		UE_LOG(LogHtsWorldGen, Log, TEXT("---- audit before healing"));
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
		if (!Opt.AuditFile.IsEmpty()) Out.Audit.WriteJson(Opt.AuditFile);
	}
	if (Opt.bHeal)
	{
		FHtsRoadAudit::Heal(*Out.Cells, FHtsHealOptions(), Out.HealStats);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: heal: %s"), *Out.HealStats.ToString());
		if (Opt.bAudit)
		{
			FHtsAuditOptions AO;
			FHtsAuditReport After;
			FHtsRoadAudit::Run(*Out.Cells, &Out.Prepared, AO, After);
			TArray<FString> Lines;
			After.Summary().ParseIntoArrayLines(Lines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- audit after healing"));
			for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
			if (!Opt.AuditFile.IsEmpty()) After.WriteJson(Opt.AuditFile.Replace(TEXT(".json"), TEXT("_healed.json")));
		}
	}
	{
		const FHtsMesherStats& M = Out.MeshStats;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: road edges against the ground: %.0f km measured, buried %.2f km (%.2f %%), floating over 3 m %.2f km (%.2f %%)"), M.EdgeM / 1000.0, M.BuriedEdgeM / 1000.0, 100.0 * M.BuriedEdgeM / FMath::Max(M.EdgeM, 1.0), M.FloatingEdgeM / 1000.0, 100.0 * M.FloatingEdgeM / FMath::Max(M.EdgeM, 1.0));
		if (Opt.bAudit && !Opt.AuditFile.IsEmpty())
		{
			FString J = TEXT("[\n");
			for (int32 i = 0; i < M.GroundSpots.Num(); ++i)
			{
				const FHtsGroundCheck::FSpot& S = M.GroundSpots[i];
				J += FString::Printf(TEXT("%s{\"x\": %.1f, \"y\": %.1f, \"z\": %.2f, \"depth\": %.2f, \"road\": %d, \"kind\": \"%s\"}"), i ? TEXT(",\n") : TEXT(""), S.P.X, S.P.Y, S.P.Z, S.Depth, Out.Prepared.Roads.IsValidIndex(S.Road) ? Out.Prepared.Roads[S.Road].Uid : -1, S.bBuried ? TEXT("buried") : TEXT("floating"));
			}
			J += TEXT("\n]\n");
			FFileHelper::SaveStringToFile(J, *Opt.AuditFile.Replace(TEXT(".json"), TEXT("_ground.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}
	Out.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("generate: done in %.1f s: %s"), Out.Seconds, *Out.MeshStats.ToString());
	return true;
}

#include "HtsWorldGenCommandlet.h"

namespace
{
	/** -Task=Generate [-Network=..] [-Base=..] [-Inputs=..] [-OutR16=..] [-OutDir=<folder for the .hrc cells>] [-DumpNetwork=..] [-Soften=3] [-NoHeal] [-Audit [-AuditOut=..]] [-NoCondition] [-No<Stage>] */
	int32 GenerateMain(const FString& Params)
	{
		FHtsGenerateOptions Opt = FHtsGenerator::DefaultOptions();
		FHtsGenerator::ParseOptions(Params, Opt);
		FHtsGenerateResult R;
		FString Error;
		if (!FHtsGenerator::Run(Opt, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %s"), *Error); return 3; }
		FString OutDir;
		if (FParse::Value(*Params, TEXT("OutDir="), OutDir) && !OutDir.IsEmpty())
		{
			OutDir = FPaths::ConvertRelativePathToFull(OutDir);
			if (!R.Cells->WriteHrc(OutDir, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %s"), *Error); return 4; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d cells, %d triangles written to %s"), R.Cells->CellCount(), R.Cells->TriangleCount(), *OutDir);
		}
		return 0;
	}

	FHtsCommandRegistrar GGenerate(TEXT("Generate"), &GenerateMain);
}
