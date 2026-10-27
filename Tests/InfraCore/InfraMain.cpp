// Standalone driver of the infrastructure stage (Plugins/HtsWorldGen/.../HtsInfra*.cpp): plans toll plazas and railway stations, or runs the tests. Built by run_infra.bat (no Unreal needed).
//   InfraMain --net N --ground G --out DIR [--controls C] [--pois P] [--rail R] [--villages V] [--root <project>] [--region R] [--lat0 A --lon0 B] [--no-toll] [--no-station]
//   InfraMain --audit infra_manifest.json --net N --ground G [same inputs]       acceptance tests IN01-IN12 of an existing manifest
//   InfraMain --tests --root <project> --tmp <folder> [--only text]              unit, integration and break tests

#include "HtsInfra.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

int RunInfraTests(const std::string& Root, const std::string& Tmp, const std::string& Only);        // InfraTests.cpp

int main(int Argc, char** Argv)
{
	HtsInfra::Options O;
	std::string Root, AuditFile, TestRoot, TestTmp, TestOnly;
	bool Tests = false;
	for (int I = 1; I < Argc; ++I)
	{
		const std::string A = Argv[I];
		auto Next = [&]() -> std::string { return I + 1 < Argc ? std::string(Argv[++I]) : std::string(); };
		if (A == "--net") O.NetFile = Next();
		else if (A == "--ground") O.GroundFile = Next();
		else if (A == "--out") O.OutDir = Next();
		else if (A == "--controls") O.ControlsFile = Next();
		else if (A == "--pois") O.PoisFile = Next();
		else if (A == "--rail") O.RailFile = Next();
		else if (A == "--villages") O.VillagesFile = Next();
		else if (A == "--root") Root = Next();
		else if (A == "--region") O.Region = Next();
		else if (A == "--lat0") { O.Lat0 = std::atof(Next().c_str()); O.HaveCenter = true; }
		else if (A == "--lon0") { O.Lon0 = std::atof(Next().c_str()); O.HaveCenter = true; }
		else if (A == "--no-toll") O.DoToll = false;
		else if (A == "--no-station") O.DoStation = false;
		else if (A == "--audit") AuditFile = Next();
		else if (A == "--set")
		{
			const std::string Kv = Next();
			const size_t Eq = Kv.find('=');
			if (Eq == std::string::npos) { std::fprintf(stderr, "--set needs name=value\n"); return 2; }
			const std::string K = Kv.substr(0, Eq);
			const double V = std::atof(Kv.c_str() + Eq + 1);
			if (K == "max_bend") O.MaxBendDeg = V;
			else if (K == "max_dev") O.MaxDevM = V;
			else if (K == "max_grade") O.MaxGrade = V;
			else if (K == "planar") O.PlanarM = V;
			else if (K == "lip") O.LipM = V;
			else if (K == "other_road") O.OtherRoadM = V;
			else if (K == "house") O.HouseClearM = V;
			else if (K == "earthwork") O.MaxEarthworkM = V;
			else if (K == "search") O.SearchM = V;
			else if (K == "snap") O.SnapM = V;
			else if (K == "station_snap") O.StationSnapM = V;
			else if (K == "station_earthwork") O.StationEarthworkM = V;
			else if (K == "station_step") O.StationMaxStepM = V;
			else { std::fprintf(stderr, "unknown setting %s\n", K.c_str()); return 2; }
		}
		else if (A == "--tests") { Tests = true; }
		else if (A == "--tmp") TestTmp = Next();
		else if (A == "--only") TestOnly = Next();
		else { std::fprintf(stderr, "unknown argument %s\n", A.c_str()); return 2; }
	}
	if (Tests) return RunInfraTests(Root, TestTmp, TestOnly);
	const HtsInfra::LogFn Log = [](const std::string& S) { std::printf("%s\n", S.c_str()); std::fflush(stdout); };
	if (!Root.empty())
	{
		if (O.RegionsJson.empty()) O.RegionsJson = Root + "/Data/Regions/regions.json";
		if (O.TollKitDir.empty()) O.TollKitDir = Root + "/Data/Furniture/TollKit";
		if (O.StationKitDir.empty()) O.StationKitDir = Root + "/Data/Furniture/StationKit";
		if (O.SignKitDir.empty()) O.SignKitDir = Root + "/Data/Furniture/SignKit";
		if (O.VillagesFile.empty()) O.VillagesFile = Root + "/Data/Regions/" + O.Region + "/villages_instances.json";
		if (O.OverridesFile.empty()) O.OverridesFile = Root + "/Data/Regions/" + O.Region + "/infra_overrides.json";
		if (O.GeneratedDir.empty()) O.GeneratedDir = Root + "/Data/Generated";
	}
	if (!AuditFile.empty())
	{
		HtsSigns::AuditReport Rep;
		if (!HtsInfra::Audit(O, AuditFile, Rep, Log)) return 1;
		std::printf("%s", HtsSigns::AuditTable(Rep).c_str());
		return Rep.CriticalFailed() == 0 ? 0 : 5;
	}
	if (O.NetFile.empty() || O.GroundFile.empty() || O.OutDir.empty()) { std::fprintf(stderr, "needs --net --ground --out\n"); return 2; }
	HtsInfra::Result R;
	if (!HtsInfra::Run(O, R, Log)) { std::fprintf(stderr, "failed: %s\n", R.Error.c_str()); return 1; }
	std::printf("infra: %d toll sites (%d placed), %d stations (%d placed), %lld instances, %.1f s\n", R.TollSites, R.TollPlaced, R.StationNodes, R.StationsPlaced, R.Instances, R.Seconds);
	return R.AuditCritical > 0 ? 5 : 0;
}
