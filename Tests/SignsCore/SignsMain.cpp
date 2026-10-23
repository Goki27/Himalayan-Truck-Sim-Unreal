// Standalone driver of the sign stage (Plugins/HtsWorldGen/.../HtsSigns*.cpp): runs it on a prepared network or compares two manifests. Built by run_signs.bat (no Unreal needed).
//   SignsMain --net N --ground G --out DIR [--region R] [--regions regions.json] [--lat0 A --lon0 B] [--osm DIR] [--kit DIR] [--generated DIR] [--overrides F] [--hindi-cache F] [--shape-script F]
//             [--no-hindi] [--no-markers] [--parts] [--mouth-clear 12.5] [--max-turn 150]      (--mouth-clear 0 --max-turn 180: the Python reference's rules, byte for byte the same output)
//   SignsMain --compare A.json B.json [--tol 0.05]       exit code 0 when equal
//   SignsMain --tests --root <project> --tmp <folder> [--only text]      unit, integration and break tests of the stage (run_sign_tests.bat)
//   SignsMain --audit manifest.json --net N --ground G [same inputs as a run]      acceptance tests SG01-SG10 of an existing manifest on that network (exit code 0: no critical test failed)

#include "HtsSigns.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

int RunSignTests(const std::string& Root, const std::string& Tmp, const std::string& Only);        // SignsTests.cpp

int main(int Argc, char** Argv)
{
	HtsSigns::Options O;
	std::string CompA, CompB, AuditFile, TestRoot, TestTmp, TestOnly;
	bool Tests = false;
	double Tol = 0.05;
	for (int I = 1; I < Argc; ++I)
	{
		const std::string A = Argv[I];
		auto Next = [&]() -> std::string { return I + 1 < Argc ? std::string(Argv[++I]) : std::string(); };
		if (A == "--net") O.NetFile = Next();
		else if (A == "--ground") O.GroundFile = Next();
		else if (A == "--out") O.OutDir = Next();
		else if (A == "--region") O.Region = Next();
		else if (A == "--regions") O.RegionsJson = Next();
		else if (A == "--lat0") { O.Lat0 = std::atof(Next().c_str()); O.HaveCenter = true; }
		else if (A == "--lon0") { O.Lon0 = std::atof(Next().c_str()); O.HaveCenter = true; }
		else if (A == "--osm") O.OsmDir = Next();
		else if (A == "--kit") O.KitDir = Next();
		else if (A == "--generated") O.GeneratedDir = Next();
		else if (A == "--overrides") O.OverridesFile = Next();
		else if (A == "--hindi-cache") O.HindiCacheFile = Next();
		else if (A == "--shape-script") O.ShapeScript = Next();
		else if (A == "--no-hindi") O.Hindi = false;
		else if (A == "--no-markers") O.NoRouteMarkers = true;
		else if (A == "--parts") O.WithParts = true;
		else if (A == "--tol") Tol = std::atof(Next().c_str());
		else if (A == "--mouth-clear") O.MouthClear = std::atof(Next().c_str());
		else if (A == "--max-turn") O.MaxTurnDeg = std::atof(Next().c_str());
		else if (A == "--graph") O.GraphFile = Next();
		else if (A == "--compare") { CompA = Next(); CompB = Next(); }
		else if (A == "--audit") AuditFile = Next();
		else if (A == "--tests") Tests = true;
		else if (A == "--root") TestRoot = Next();
		else if (A == "--tmp") TestTmp = Next();
		else if (A == "--only") TestOnly = Next();
		else { std::fprintf(stderr, "unknown argument %s\n", A.c_str()); return 2; }
	}
	const HtsSigns::LogFn Log = [](const std::string& S) { std::printf("%s\n", S.c_str()); std::fflush(stdout); };
	if (Tests) return RunSignTests(TestRoot, TestTmp, TestOnly);
	if (!CompA.empty())
	{
		const int D = HtsSigns::Compare(CompA, CompB, Tol, Log);
		return D == 0 ? 0 : 1;
	}
	if (!AuditFile.empty())
	{
		HtsSigns::AuditReport Rep;
		if (!HtsSigns::Audit(O, AuditFile, Rep, Log)) return 1;
		std::printf("%s", HtsSigns::AuditTable(Rep).c_str());
		if (!O.OutDir.empty()) { std::string J = HtsSigns::AuditJson(Rep); std::FILE* F = std::fopen((O.OutDir + "/signs_audit.json").c_str(), "wb"); if (F) { std::fwrite(J.data(), 1, J.size(), F); std::fclose(F); } }
		return Rep.CriticalFailed() == 0 ? 0 : 5;
	}
	if (O.NetFile.empty() || O.GroundFile.empty() || O.OutDir.empty()) { std::fprintf(stderr, "needs --net --ground --out\n"); return 2; }
	HtsSigns::Result R;
	if (!HtsSigns::Run(O, R, Log)) return 1;
	std::printf("signs: dir %d, town %d, route %d, instances %lld, unplaced %d, %.1f s\n", R.Dir, R.Town, R.Route, R.Instances, R.Unplaced, R.Seconds);
	return 0;
}
