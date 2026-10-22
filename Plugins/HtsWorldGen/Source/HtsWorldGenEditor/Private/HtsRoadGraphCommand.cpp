#include "HtsGenerate.h"
#include "HtsRoadGraph.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	FString JsonEscape(const FString& S)
	{
		FString R;
		for (const TCHAR C : S)
		{
			if (C == TEXT('"')) R += TEXT("\\\"");
			else if (C == TEXT('\\')) R += TEXT("\\\\");
			else if (C < 32) R += TEXT(" ");
			else R.AppendChar(C);
		}
		return R;
	}

	/**
	 * -Task=ExportRoadGraph -Network=<roads json> -Base=<r16> -Inputs=<folder> -Out=<road_graph.json> [-Region=<id>] [-RunTag=<tag>] [-NoGraphDeterminism] [-NoGraphRoundTrip] [-NoGraphSight] [-Heal] [-Audit] [-MaxExamples=N] [-Gate]
	 * Runs the generator pass (prepare, carve, mesh, carve again, mesh) on the network, draws the lanes (stage N14) from the final strips and pad surfaces and the carved ground, runs the acceptance tests
	 * (T01-T17 of the graph among them), and writes road_graph.json, <Out>.tests.md / .tests.json (the graph tests), <Out>.offenders.csv (every offender of a failed graph test with x, y, latitude, longitude) and <Out>.stats.json (the counts and the time of the stage).
	 * The meshes are not written and the seams are not healed unless asked (-Heal): the graph reads the strips, not the healed cells.
	 */
	int32 ExportRoadGraphMain(const FString& Params)
	{
		FHtsGenerateOptions Opt = FHtsGenerator::DefaultOptions();
		FHtsGenerator::ParseOptions(Params, Opt);
		{ int32 ME = 0; if (!FParse::Value(*Params, TEXT("MaxExamples="), ME)) FHtsAcceptance::SetMaxExamples(100000); }      // this task keeps every offender of a failed test
		Opt.bRoadGraph = true;
		Opt.bCheck = true;
		{
			// -Controls=<controls.json>: the traffic control nodes of the data (signals, stop and give-way signs, crossings, toll booths, gates, level crossings, calming) in game metres; without it the graph has no signal plans
			FString ControlsFile;
			if (FParse::Value(*Params, TEXT("Controls="), ControlsFile) && !ControlsFile.IsEmpty())
			{
				int32 Skipped = 0;
				FString Err;
				if (!HtsRoadGraphControls::Load(FPaths::ConvertRelativePathToFull(ControlsFile), Opt.Graph.Controls, Skipped, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("road graph export: %s"), *Err); return 3; }
				UE_LOG(LogHtsWorldGen, Log, TEXT("road graph export: %d traffic controls read from %s (%d entries skipped: no usable position or kind)"), Opt.Graph.Controls.Num(), *ControlsFile, Skipped);
			}
			Opt.Graph.bLevelCrossingPlaces = FParse::Param(*Params, TEXT("GraphLevelCrossings"));     // level crossings as places of kind levelcrossing: only once the traffic plugin's reader knows the kind
		}
		{ FString Q; if (!FParse::Value(*Params, TEXT("QualityOut="), Q)) Opt.QualityFile.Empty(); }
		if (!FParse::Param(*Params, TEXT("Heal"))) Opt.bHeal = false;
		FString OutFile;
		FParse::Value(*Params, TEXT("Out="), OutFile);
		if (OutFile.IsEmpty()) OutFile = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/road_graph.json");
		OutFile = FPaths::ConvertRelativePathToFull(OutFile);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutFile), true);

		const double T0 = FPlatformTime::Seconds();
		FHtsGenerateResult R;
		FString Error;
		if (!FHtsGenerator::Run(Opt, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("road graph export: %s"), *Error); return 3; }
		if (!R.Graph.IsValid()) { UE_LOG(LogHtsWorldGen, Error, TEXT("road graph export: the pass made no graph")); return 3; }
		const double T1 = FPlatformTime::Seconds();
		if (!HtsRoadGraphIo::SaveJson(*R.Graph, OutFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("road graph export: %s"), *Error); return 4; }
		const double T2 = FPlatformTime::Seconds();
		const int64 Bytes = IFileManager::Get().FileSize(*OutFile);
		UE_LOG(LogHtsWorldGen, Log, TEXT("road graph export: %s written (%lld bytes, hash %s) in %.1f s; the pass took %.1f s"), *OutFile, Bytes, *R.Graph->Hash, T2 - T1, T1 - T0);

		// the tests of the graph
		FHtsAcceptanceReport Sub;
		for (const FHtsTestResult& T : R.Acceptance.Tests) { if (T.Group == TEXT("graph")) Sub.Tests.Add(T); }
		TArray<FString> Lines;
		Sub.Table().ParseIntoArrayLines(Lines);
		UE_LOG(LogHtsWorldGen, Log, TEXT("---- road graph tests"));
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
		Sub.WriteMarkdown(FPaths::ChangeExtension(OutFile, TEXT("tests.md")));
		Sub.WriteJson(FPaths::ChangeExtension(OutFile, TEXT("tests.json")));

		// every offender of the failed graph tests, one line each: test, kind, severity, x, y, z (game metres), latitude, longitude, uid of the road, what
		{
			FString Csv = TEXT("test,kind,severity,x,y,z,lat,lon,road_uid,what\n");
			int32 NumOffenders = 0;
			for (const FHtsDefect& D : R.Quality.Defects)
			{
				if (!D.Kind.StartsWith(TEXT("graph_"))) continue;
				FString Id;
				int32 Open = INDEX_NONE, Close = INDEX_NONE;
				if (D.Reason.FindChar(TEXT('['), Open) && D.Reason.FindChar(TEXT(']'), Close) && Close > Open) Id = D.Reason.Mid(Open + 1, Close - Open - 1);
				FString Where = TEXT(",");
				if (R.Quality.Geo.IsSet()) { const FVector2d LL = R.Quality.Geo->GameToLatLon(FVector2d(D.At.X, D.At.Y)); Where = FString::Printf(TEXT("%.6f,%.6f"), LL.X, LL.Y); }
				FString What = D.Reason;
				What.ReplaceInline(TEXT("\""), TEXT("\"\""));
				Csv += FString::Printf(TEXT("%s,%s,%d,%.2f,%.2f,%.2f,%s,%d,\"%s\"\n"), *Id, *D.Kind, D.Severity, D.At.X, D.At.Y, D.At.Z, *Where, D.Road, *What);
				++NumOffenders;
			}
			const FString OffFile = FPaths::ChangeExtension(OutFile, TEXT("offenders.csv"));
			FFileHelper::SaveStringToFile(Csv, *OffFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogHtsWorldGen, Log, TEXT("road graph export: %d offenders of failed graph tests written to %s"), NumOffenders, *OffFile);
		}

		// what became of every traffic control node of -Controls: placed on a junction, an arm or a road, or listed with the reason
		if (R.Graph->ControlNotes.Num() > 0)
		{
			FString Csv = TEXT("index,kind,x,y,placed,junction,arm,road_uid,dist_m,why\n");
			for (const FHtsGraphControlNote& N : R.Graph->ControlNotes)
			{
				FString Why = N.Why;
				Why.ReplaceInline(TEXT("\""), TEXT("\"\""));
				Csv += FString::Printf(TEXT("%d,%s,%.2f,%.2f,%d,%d,%d,%d,%.2f,\"%s\"\n"), N.Index, UTF8_TO_TCHAR(HtsGraph::Name(N.Kind)), N.X, N.Y, N.bPlaced ? 1 : 0, N.Junction, N.Arm, R.Graph->Roads.IsValidIndex(N.Road) ? R.Graph->Roads[N.Road].Uid : -1, N.DistM, *Why);
			}
			const FString CtlFile = FPaths::ChangeExtension(OutFile, TEXT("controls.csv"));
			FFileHelper::SaveStringToFile(Csv, *CtlFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogHtsWorldGen, Log, TEXT("road graph export: %d traffic controls: %d placed, %d listed, %d signal plans; the report is %s"), R.GraphStats.ControlsIn, R.GraphStats.ControlsPlaced, R.GraphStats.ControlsListed, R.GraphStats.SignalsMade, *CtlFile);
		}

		// the counts, for the comparison with the offline estimate
		const FHtsRoadGraphStats& S = R.GraphStats;
		FString J = FString::Printf(TEXT("{\"region\": \"%s\", \"run\": \"%s\", \"hash\": \"%s\", \"bytes\": %lld,\n"), *JsonEscape(R.Graph->Region), *JsonEscape(R.Graph->Run), *R.Graph->Hash, Bytes);
		J += FString::Printf(TEXT(" \"roads\": %d, \"roads_without_strip\": %d, \"stations\": %d, \"road_km\": %.3f, \"lane_km\": %.3f, \"lane_stations\": %lld,\n"), S.Roads, S.RoadsSkipped, S.Stations, S.RoadKm, S.LaneKm, S.LaneStations);
		J += FString::Printf(TEXT(" \"junctions\": %d, \"junctions_from_network\": %d, \"joints_made\": %d, \"dead_ends\": %d, \"free_road_ends\": %d, \"arms_dropped\": %d, \"arm_pairs\": %d,\n"), S.Junctions, S.JunctionsFromNet, S.JointsMade, S.DeadEnds, S.FreeEnds, S.ArmsDropped, S.ArmPairs);
		J += FString::Printf(TEXT(" \"junctions_by_kind\": {\"T\": %d, \"X\": %d, \"Y\": %d, \"N\": %d, \"roundabout\": %d, \"merge\": %d, \"joint\": %d, \"deadend\": %d},\n"), S.JunctionsByKind[0], S.JunctionsByKind[1], S.JunctionsByKind[2], S.JunctionsByKind[3], S.JunctionsByKind[4], S.JunctionsByKind[5], S.JunctionsByKind[6], S.JunctionsByKind[7]);
		J += FString::Printf(TEXT(" \"connectors\": %d, \"connectors_by_kind\": {\"straight\": %d, \"left\": %d, \"right\": %d, \"uturn\": %d, \"merge\": %d, \"diverge\": %d}, \"conflict_entries\": %d,\n"), S.Connectors, S.ConnectorsByKind[0], S.ConnectorsByKind[1], S.ConnectorsByKind[2], S.ConnectorsByKind[3], S.ConnectorsByKind[4], S.ConnectorsByKind[5], S.Conflicts);
		J += FString::Printf(TEXT(" \"places\": %d, \"passing\": %d, \"turn_areas\": %d, \"narrow_roads_without_place\": %d, \"narrow_km\": %.3f,\n"), S.Places, S.PlacesByKind[0], S.PlacesByKind[6], S.NarrowRoadsWithoutPlace, S.NarrowKm);
		J += FString::Printf(TEXT(" \"through_joints\": %d, \"loop_roads\": %d, \"sight_extended_stations\": %d,\n"), S.ThroughJoints, S.LoopRoads, S.SightExtended);
		J += FString::Printf(TEXT(" \"components\": %d, \"spawn_components\": %d, \"spawn_km\": %.3f,\n"), S.Components, S.SpawnComponents, S.SpawnKm);
		J += FString::Printf(TEXT(" \"one_way_roads\": %d, \"roads_with_speed_limit\": %d, \"roads_with_access\": %d, \"controls\": %d, \"controls_placed\": %d, \"controls_listed\": %d, \"signals\": %d,\n"), S.OneWayRoads, S.RoadsWithSpeedLimit, S.RoadsWithAccess, S.ControlsIn, S.ControlsPlaced, S.ControlsListed, S.SignalsMade);
		J += FString::Printf(TEXT(" \"seconds\": {\"stations\": %.2f, \"junctions\": %.2f, \"places\": %.2f, \"other\": %.2f, \"stage_total\": %.2f, \"whole_pass\": %.2f, \"file_write\": %.2f},\n"), S.SecondsStations, S.SecondsJunctions, S.SecondsPlaces, S.SecondsMisc, S.SecondsTotal, T1 - T0, T2 - T1);
		J += FString::Printf(TEXT(" \"graph_tests_failed\": %d, \"graph_tests_critical_failed\": %d}\n"), Sub.Failed(), Sub.CriticalFailed());
		FFileHelper::SaveStringToFile(J, *FPaths::ChangeExtension(OutFile, TEXT("stats.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

		if (FParse::Param(*Params, TEXT("Gate")) && Sub.CriticalFailed() > 0) { UE_LOG(LogHtsWorldGen, Error, TEXT("road graph export: %d critical graph tests failed (gate)"), Sub.CriticalFailed()); return 5; }
		return 0;
	}

	FHtsCommandRegistrar GExportRoadGraph(TEXT("ExportRoadGraph"), &ExportRoadGraphMain);

	/** Removes the layout (spaces, tabs, line breaks outside strings) and the 16 digits of the hash: what is left is the key order, the number formats and the escapes of a road graph file. */
	void StripLayout(const TArray<uint8>& In, TArray<uint8>& Out)
	{
		Out.Reset(In.Num());
		bool bString = false, bEscape = false;
		for (const uint8 C : In)
		{
			if (bString)
			{
				Out.Add(C);
				if (bEscape) bEscape = false;
				else if (C == '\\') bEscape = true;
				else if (C == '"') bString = false;
			}
			else if (C == '"') { bString = true; Out.Add(C); }
			else if (C != ' ' && C != '\t' && C != '\r' && C != '\n') Out.Add(C);
		}
		static const char Key[] = "\"hash\":\"";
		const int32 KeyLen = static_cast<int32>(sizeof(Key)) - 1;
		for (int32 i = 0; i + KeyLen + 16 <= Out.Num() && i < 4096; ++i)
		{
			if (FMemory::Memcmp(Out.GetData() + i, Key, KeyLen) == 0) { for (int32 k = 0; k < 16; ++k) Out[i + KeyLen + k] = '0'; break; }
		}
	}

	/**
	 * -Task=CheckRoadGraph -In=<road_graph.json> [-Rewrite=<file>]
	 * Reads a road graph file with the strict reader of the stage (every array length, index and number, the limits of the traffic plugin's loader) and prints its faults. Then writes the graph again with the writer of the stage and
	 * compares key order, number formats and escapes with the input (layout and hash digits left out): the golden file of the traffic plugin (Plugins/HtsTraffic/Tests/data/mini_graph.json) and every file this writer made come back equal.
	 * Exit code 0 equal, 2 no -In, 3 file not readable, 4 refused by the reader, 5 differs.
	 */
	int32 CheckRoadGraphMain(const FString& Params)
	{
		FString InFile, RewriteFile;
		if (!FParse::Value(*Params, TEXT("In="), InFile) || InFile.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("check road graph: -In=<road_graph.json> is missing")); return 2; }
		FParse::Value(*Params, TEXT("Rewrite="), RewriteFile);
		TArray<uint8> Original;
		if (!FFileHelper::LoadFileToArray(Original, *InFile)) { UE_LOG(LogHtsWorldGen, Error, TEXT("check road graph: cannot read %s"), *InFile); return 3; }
		TArray<uint8> Work = Original;
		FHtsRoadGraph G;
		TArray<FString> Faults;
		const bool bOk = HtsRoadGraphIo::ParseJson(Work, G, Faults);
		for (const FString& F : Faults) UE_LOG(LogHtsWorldGen, Log, TEXT("check road graph: %s"), *F);
		UE_LOG(LogHtsWorldGen, Log, TEXT("check road graph: %s %s: %d roads, %d junctions, %d connectors, %d places, %d signals, %d components, hash %s"), *InFile, bOk ? TEXT("read") : TEXT("REFUSED"),
			G.Roads.Num(), G.Junctions.Num(), G.Connectors.Num(), G.Places.Num(), G.Signals.Num(), G.Components.Num(), *G.Hash);
		if (!bOk) return 4;
		TArray<uint8> Written;
		FString Hash;
		HtsRoadGraphIo::WriteJson(G, Written, &Hash);
		if (!RewriteFile.IsEmpty()) FFileHelper::SaveArrayToFile(Written, *RewriteFile);
		TArray<uint8> A, B;
		StripLayout(Original, A);
		StripLayout(Written, B);
		if (A == B)
		{
			UE_LOG(LogHtsWorldGen, Log, TEXT("check road graph: EQUAL: the writer of the stage writes the same key order, number formats and escapes (%d bytes without layout); hash of the rewritten file %s"), A.Num(), *Hash);
			return 0;
		}
		int32 At = 0;
		while (At < A.Num() && At < B.Num() && A[At] == B[At]) ++At;
		auto Snippet = [At](const TArray<uint8>& T) { const int32 From = FMath::Max(0, At - 60); FString R; for (int32 i = From; i < FMath::Min(T.Num(), At + 60); ++i) R.AppendChar(static_cast<TCHAR>(T[i])); return R; };
		UE_LOG(LogHtsWorldGen, Error, TEXT("check road graph: DIFFERS at byte %d without layout (%d / %d bytes)\n  file  : %s\n  writer: %s"), At, A.Num(), B.Num(), *Snippet(A), *Snippet(B));
		return 5;
	}

	FHtsCommandRegistrar GCheckRoadGraph(TEXT("CheckRoadGraph"), &CheckRoadGraphMain);
}
