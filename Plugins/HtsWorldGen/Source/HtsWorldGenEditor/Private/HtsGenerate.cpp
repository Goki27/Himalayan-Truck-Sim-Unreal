#include "HtsGenerate.h"

#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

FHtsGenerateOptions FHtsGenerator::DefaultOptions()
{
	FHtsGenerateOptions O;
	const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
	const FString Gen = Settings ? Settings->GeneratedFolder() : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
	O.NetworkFile = Gen / TEXT("kumaon_roads.json");
	O.BaseFile = Gen / TEXT("kumaon_base.r16");
	O.InputsDir = Gen;
	O.QualityFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/quality.json"));
	O.OutR16 = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_cpp.r16"));
	if (Settings)
	{
		Settings->ApplyTo(O.Mesher.Widen);                                                                                 // the width slider of Project Settings
		if (!Settings->NetworkFile.FilePath.IsEmpty()) O.NetworkFile = FPaths::ConvertRelativePathToFull(Settings->NetworkFile.FilePath);
		if (!Settings->BaseHeightmap.FilePath.IsEmpty()) O.BaseFile = FPaths::ConvertRelativePathToFull(Settings->BaseHeightmap.FilePath);
		if (!Settings->InputsDirectory.Path.IsEmpty()) O.InputsDir = FPaths::ConvertRelativePathToFull(Settings->InputsDirectory.Path);
		double Lat = 0.0, Lon = 0.0;
		if (Settings->RegionCentre(Lat, Lon)) { O.Geo.Lat0 = Lat; O.Geo.Lon0 = Lon; O.Geo.Update(); }
	}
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
	Path(TEXT("QualityOut="), O.QualityFile);
	O.bRepair = !FParse::Param(*Params, TEXT("NoRepair"));
	O.Fill.bEnabled = !FParse::Param(*Params, TEXT("NoFillBridges"));
	FParse::Value(*Params, TEXT("FillM="), O.Fill.FillM);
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
	O.Mesher.RefLink.bEnabled = !FParse::Param(*Params, TEXT("NoRefLink"));
	if (FParse::Param(*Params, TEXT("NoRefRelax"))) { O.Mesher.Link.RefReachM = 0.0; O.Mesher.Link.RefMaxGrade = 0.0; }     // a highway end takes the plain reach and grade of its class, whatever road it joins
	FParse::Value(*Params, TEXT("RefLinkGrade="), O.Mesher.RefLink.MaxGrade);
	O.Mesher.Widen.bEnabled = !FParse::Param(*Params, TEXT("NoWiden"));
	O.Mesher.bTrueArmAngle = !FParse::Param(*Params, TEXT("OldArmAngle"));
	{ int32 ME = 0; if (FParse::Value(*Params, TEXT("MaxExamples="), ME)) FHtsAcceptance::SetMaxExamples(ME); }
	FParse::Value(*Params, TEXT("WidthScale="), O.Mesher.Widen.Scale);
	FParse::Value(*Params, TEXT("WidthExtra="), O.Mesher.Widen.ExtraM);
	FParse::Value(*Params, TEXT("TruckWidth="), O.Mesher.Widen.TruckM);
	FParse::Value(*Params, TEXT("PassGap="), O.Mesher.Widen.PassGapM);
	O.Mesher.Stack.bEnabled = !FParse::Param(*Params, TEXT("NoStack"));
	O.Mesher.bDeadEnds = !FParse::Param(*Params, TEXT("NoDeadEnds"));
}

bool FHtsGenerator::Run(const FHtsGenerateOptions& Opt, FHtsGenerateResult& Out, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	const FHtsGeoRef Geo = Opt.Geo;
	// the stage boundaries report their progress (the editor panel shows it) and are where a cancel takes effect
	auto Stage = [&](const TCHAR* Name, double Fraction) -> bool
	{
		if (Opt.OnProgress) Opt.OnProgress(Name, Fraction);
		if (Opt.Cancel && Opt.Cancel->load()) { OutError = TEXT("cancelled"); return false; }
		return true;
	};
	if (!Stage(TEXT("Reading the data"), 0.0)) return false;
	FHtsRoadNetwork Net;
	if (Opt.NetworkIn) Net = *Opt.NetworkIn;
	else if (!Net.LoadJson(Opt.NetworkFile, OutError)) return false;
	FHtsCarveInputs Inputs;
	if (Opt.InputsIn) Inputs = *Opt.InputsIn;
	else if (!Inputs.LoadDirectory(Opt.InputsDir, OutError)) return false;
	TArray<float> BaseZ;
	if (Opt.BaseIn) BaseZ = *Opt.BaseIn;
	else if (!FHtsCarver::LoadR16(Opt.BaseFile, Geo, BaseZ, OutError)) return false;
	// the natural ground is never modified: the carve daylights against it, the audit and the register compare the carved ground with it
	const FHtsHeightField NaturalField(Geo, MoveTemp(BaseZ));
	FHtsMesherOptions MesherOpt = Opt.Mesher;
	MesherOpt.Water = &Inputs;
	MesherOpt.Sanity.MinXY = Geo.LandscapeCornerM() + 1.0;                    // a road that leaves the landscape is cut at its border
	MesherOpt.Sanity.MaxXY = Geo.LandscapeCornerM() + Geo.LandscapeExtentM() - 1.0;
	MesherOpt.Link.Ground = &NaturalField;
	MesherOpt.RefLink.Ground = &NaturalField;

	if (!Stage(TEXT("Preparing the road network"), 0.10)) return false;
	// 1. the network the mesh and the carve both use
	FHtsMesherOptions Prep = MesherOpt;
	FHtsMesherStats PrepStats;
	FHtsRoadMesher::PrepareNetwork(Net, Prep, Out.Prepared, &PrepStats);
	{
		// a road that stands on a deep embankment becomes a viaduct before anything is carved (the ground stays under it)
		FHtsRoadNetwork Bridged;
		FHtsFillStats FS;
		HtsNetworkOps::BridgeDeepFills(Out.Prepared, NaturalField, Opt.Fill, Bridged, FS);
		if (FS.Decks > 0 || FS.TailsCut > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Bridged, Opt.Mesher.Topology, Rep, TS);          // the nodes where a deck starts and ends get their junction records
			Out.Prepared = MoveTemp(Rep);
		}
	}

	// 2. a first mesh on the natural ground (only for the ground plans of the junction surfaces), 3. the terrain follows the roads and the junction surfaces that are built
	TArray<float> CarvedZ;
	auto HullsAndCarve = [&]() -> bool
	{
		TArray<FHtsPadHull> Hulls;
		{
			FHtsMesherOptions First = MesherOpt;
			First.bSkipPreparation = true;
			First.bCondition = false;
			First.bStructures = false;
			// (the natural ground is NaturalField)
			FHtsMeshCells Scratch(Geo);
			FHtsMesherStats S;
			FHtsRoadMesher::Build(Out.Prepared, Geo, &NaturalField, First, Scratch, S, nullptr, &Hulls);
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d junction surfaces give the carve their ground plans"), Hulls.Num());
		}
		const int32 NSpan = FHtsRoadMesher::FlagSpanPads(Out.Prepared, Hulls);
		if (NSpan > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d junction surfaces lie over a lower road and span instead of filling"), NSpan);
		Inputs.PadHulls.Reset();
		for (const FHtsPadHull& H : Hulls) { FHtsCarvePadHull C; C.bSpan = H.bSpan; C.Pts = H.Pts; C.Z = H.Z; C.GridX0 = H.GridX0; C.GridY0 = H.GridY0; C.GridStep = H.GridStep; C.GridNx = H.GridNx; C.GridNy = H.GridNy; C.GridZ = H.GridZ; Inputs.PadHulls.Add(MoveTemp(C)); }
		Inputs.Ribbons.Reset();                                  // the pad ribbons of the Python run belong to its junction surfaces; ours come from the mesh run
		{
			// debugging aid: HTS_DEBUG_HULLS=x,y,radius logs the ground plans of the junction surfaces near a spot (what the carve shapes the terrain to)
			TArray<FString> Dbg;
			FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_HULLS")).ParseIntoArray(Dbg, TEXT(","), true);
			if (Dbg.Num() == 3)
			{
				const FVector2d Spot(FCString::Atod(*Dbg[0]), FCString::Atod(*Dbg[1]));
				const double Rad = FCString::Atod(*Dbg[2]);
				for (const FHtsCarvePadHull& C : Inputs.PadHulls)
				{
					double MinD = 1e30, MaxD = 0.0;
					FVector2d Mid = FVector2d::ZeroVector;
					for (const FVector2d& V : C.Pts) { Mid += V; MinD = FMath::Min(MinD, FVector2d::Distance(V, Spot)); MaxD = FMath::Max(MaxD, FVector2d::Distance(V, Spot)); }
					if (C.Pts.Num() == 0 || MinD > Rad) continue;
					Mid /= C.Pts.Num();
					double Ext = 0.0;
					for (const FVector2d& A : C.Pts) for (const FVector2d& B : C.Pts) Ext = FMath::Max(Ext, FVector2d::Distance(A, B));
					UE_LOG(LogHtsWorldGen, Log, TEXT("HULLDBG hull at (%.1f, %.1f) z %.1f: %d vertices, longest chord %.1f m"), Mid.X, Mid.Y, C.Z, C.Pts.Num(), Ext);
				}
			}
		}
		FHtsCarveOptions CO;
		CO.SoftenPasses = Opt.SoftenPasses;
		CO.SoftenMaxM = Opt.SoftenMaxM;
		CO.SuperSample = Opt.SuperSample;
		CarvedZ.Reset();
		if (!FHtsCarver::Carve(Out.Prepared, Inputs, NaturalField.Raw(), CarvedZ, Out.CarveStats, Geo, CO)) { OutError = TEXT("carve failed"); return false; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: carve %.2f s (super sample x%d), %lld face vertices softened (%d passes)"), Out.CarveStats.TotalSeconds, Opt.SuperSample, Out.CarveStats.VerticesSoftened, Opt.SoftenPasses);
		return true;
	};
	if (!Stage(TEXT("Carving the terrain to the roads"), 0.30)) return false;
	if (!HullsAndCarve()) return false;
	// the plugin checks its own work: a road that floats over the carved ground is repaired (viaduct deck, dead-end tail cut) and the terrain is carved again for the changed network
	if (!Stage(TEXT("Checking that every road lies on the ground"), 0.55)) return false;
	if (Opt.bRepair)
	{
		FHtsHeightField First(Geo, TArray<float>(CarvedZ));
		FHtsRoadNetwork Fixed;
		HtsNetworkOps::RepairGroundConflicts(Out.Prepared, First, Opt.Repair, Fixed, Out.Repair);
		if (Out.Repair.Decks > 0 || Out.Repair.Trimmed > 0 || Out.Repair.Dropped > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Fixed, Opt.Mesher.Topology, Rep, TS);          // the new nodes where a deck starts and ends get their junction records
			Out.Prepared = MoveTemp(Rep);
			if (!HullsAndCarve()) return false;
		}
	}
	if (!Opt.DumpNetwork.IsEmpty())
	{
		FString Err;
		if (!Out.Prepared.SaveJson(Opt.DumpNetwork, Err)) { UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: %s"), *Err); }
		else { UE_LOG(LogHtsWorldGen, Log, TEXT("generate: prepared network written to %s"), *Opt.DumpNetwork); }
	}
	if (!Opt.OutR16.IsEmpty())
	{
		TArray<uint16> U16;
		FHtsCarver::ToU16(CarvedZ, Geo, U16);
		if (!FHtsCarver::SaveR16(Opt.OutR16, U16, OutError)) return false;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: wrote the carved ground %s"), *Opt.OutR16);
	}

	if (!Stage(TEXT("Building the road meshes"), 0.65)) return false;
	// 4. the real mesh on the carved ground
	Out.Cells = MakeUnique<FHtsMeshCells>(Geo);
	FHtsHeightField Ground(Geo, MoveTemp(CarvedZ));
	{
		FHtsMesherOptions Second = MesherOpt;
		Second.bSkipPreparation = true;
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
		Out.MeshStats.Linked = PrepStats.Linked;
		Out.MeshStats.Widened = PrepStats.Widened;
		Out.MeshStats.StackDecks = PrepStats.StackDecks;
			Out.MeshStats.WaterDecks = PrepStats.WaterDecks;
			Out.MeshStats.Crossings = PrepStats.Crossings;
			Out.MeshStats.Input = PrepStats.Input;
		Out.MeshStats.Link = PrepStats.Link;
		Out.MeshStats.RefLink = PrepStats.RefLink;
	}
	if (!Stage(TEXT("Healing the seams and auditing the mesh"), 0.80)) return false;
	const bool bReport = !Opt.QualityFile.IsEmpty() || Opt.bCheck;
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
	FHtsAuditReport Final;
	bool bHaveFinal = false;
	if (Opt.bHeal)
	{
		FHtsRoadAudit::Heal(*Out.Cells, FHtsHealOptions(), Out.HealStats);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: heal: %s"), *Out.HealStats.ToString());
	}
	if (Opt.bAudit && Opt.bHeal || bReport)
	{
		FHtsAuditOptions AO;
		FHtsRoadAudit::Run(*Out.Cells, &Out.Prepared, AO, Final);
		bHaveFinal = true;
		if (Opt.bAudit)
		{
			TArray<FString> Lines;
			Final.Summary().ParseIntoArrayLines(Lines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- audit %s"), Opt.bHeal ? TEXT("after healing") : TEXT("(final)"));
			for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
			if (!Opt.AuditFile.IsEmpty() && Opt.bHeal) Final.WriteJson(Opt.AuditFile.Replace(TEXT(".json"), TEXT("_healed.json")));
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
	if (!Stage(TEXT("Running the acceptance tests"), 0.92)) return false;
	// 5. the defect register: where, which stage, why
	if (bReport)
	{
		const FHtsHeightField& Natural = NaturalField;
		FHtsQualityReport& Q = Out.Quality;
		Q = FHtsQualityReport();
		Q.Header = FString::Printf(TEXT("Stages: %d roads widened to the class minimum; %d viaduct decks over stacked legs; %d decks over rivers and lakes; %s; free ends: %s; %d dead-end turning areas. %s"),
			PrepStats.Widened, PrepStats.StackDecks, PrepStats.WaterDecks, *Out.Repair.ToString(), *PrepStats.Link.ToString(), Out.MeshStats.DeadEndPads, bHaveFinal ? *Final.Summary().Replace(TEXT("\n"), TEXT("; ")) : TEXT(""));
		{
			FHtsAcceptanceInputs AI;
			AI.Net = &Out.Prepared; AI.Carve = &Inputs; AI.Ground = &Ground; AI.Natural = &Natural; AI.Mesh = &Out.MeshStats; AI.Audit = bHaveFinal ? &Final : nullptr;
			AI.Cells = Out.Cells.Get(); AI.CarveStats = &Out.CarveStats; AI.Repair = &Out.Repair; AI.Stack = &Opt.Mesher.Stack; AI.Widths = &Opt.Mesher.Widen;
			FHtsAcceptance::Run(AI, Out.Acceptance, &Q);
			TArray<FString> TLines;
			Out.Acceptance.Table().ParseIntoArrayLines(TLines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- acceptance tests"));
			for (const FString& L : TLines) { UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L); }
			if (!Opt.QualityFile.IsEmpty())
			{
				Out.Acceptance.WriteJson(FPaths::ChangeExtension(Opt.QualityFile, TEXT("tests.json")));
				Out.Acceptance.WriteMarkdown(FPaths::ChangeExtension(Opt.QualityFile, TEXT("tests.md")));
			}
		}
		HtsQuality::ExplainInput(PrepStats.Input, Q);
		HtsQuality::ExplainNetwork(PrepStats.Link, Out.MeshStats, Out.Repair, Q);
		HtsQuality::ExplainGround(Out.Prepared, Natural, Ground, Out.MeshStats.GroundSpots, Q);
		if (bHaveFinal) HtsQuality::ExplainAudit(Out.Prepared, Final, Q);
		Q.SortWorstFirst();
		Q.Geo = Geo;
		if (!Opt.QualityFile.IsEmpty())
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Opt.QualityFile), true);
			if (Q.WriteJson(Opt.QualityFile) && Q.WriteMarkdown(FPaths::ChangeExtension(Opt.QualityFile, TEXT("md")))) UE_LOG(LogHtsWorldGen, Log, TEXT("generate: defect register written to %s (and .md)"), *Opt.QualityFile);
		}
		TArray<FString> Lines;
		Q.Summary().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
	}
	if (Opt.bKeepGround) Out.Carved = MakeUnique<FHtsHeightField>(MoveTemp(Ground));
	Stage(TEXT("Done"), 1.0);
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
		if (FParse::Param(*Params, TEXT("Gate")) && R.Acceptance.CriticalFailed() > 0) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %d critical acceptance tests failed (gate)"), R.Acceptance.CriticalFailed()); return 5; }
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
