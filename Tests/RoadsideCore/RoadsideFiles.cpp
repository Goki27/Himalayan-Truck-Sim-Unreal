// A run of the roadside stage on real files (HtsRoadside::RunFiles, the same as -Task=Roadside in the editor):
//   hts_roadside --graph graph_v2.json [--corridor corridor.json] --terrain terrain.json --kit roadside_kit_manifest.json --standards <dir> --chainage <dir> --out <dir> [--country IN] [--verge 2.2] [--seed 1] [--tile 1 [--halo 2000]]
//   ... --verge-stats 1    only measures how far under the road the carved ground lies beside the lanes
// Prints the counts: per rule, per mesh, per km of the route, the shortfall under code height, the skips by reason, the audit.
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

using namespace HtsRoadside;

namespace
{
	int VergeStats(const std::string& GraphFile, const std::string& TerrainFile)
	{
		std::string Text, Err;
		Graph G; Ground16 Gr;
		if (!HtsSigns::ReadFile(GraphFile, Text) || !LoadGraphV2(Text, G, Err) || !Gr.Load(TerrainFile, Err)) { std::printf("%s\n", Err.c_str()); return 3; }
		// how far under the road the carved ground lies at the lane limit + d (every sample of every road): the real verge of the carve
		for (double D : { 0.3, 0.6, 1.0, 2.0, 2.6 })
		{
			std::vector<double> V;
			for (const Road& Rd : G.Roads)
			{
				if (Rd.Bridge || Rd.Tunnel) continue;
				for (size_t i = 0; i + 1 < Rd.Smp.size(); ++i)
				{
					const Sample& S = Rd.Smp[i]; const Sample& T = Rd.Smp[i + 1];
					const double Dx = T.X - S.X, Dy = T.Y - S.Y, L = std::hypot(Dx, Dy); if (L <= 0) continue;
					for (int Side = -1; Side <= 1; Side += 2)
					{
						const double Lat = Side * (Rd.LaneLimit(i, Side > 0) + D);
						const double Gz = Gr.At(S.X - Dy / L * Lat, S.Y + Dx / L * Lat);
						if (std::isfinite(Gz)) V.push_back(S.Z - Gz);
					}
				}
			}
			std::sort(V.begin(), V.end());
			auto Q = [&](double F) { return V.empty() ? NAN : V[static_cast<size_t>(F * (V.size() - 1))]; };
			std::printf("lane + %.1f m: road - ground  p5 %.2f  p25 %.2f  p50 %.2f  p75 %.2f  p95 %.2f  (n %zu)\n", D, Q(0.05), Q(0.25), Q(0.5), Q(0.75), Q(0.95), V.size());
		}
		return 0;
	}
}

namespace
{
	/** The seat of a corridor road build: "ground X m under the road" in roads/report.json beside the graph, plus one height step of the terrain (z_scale / 128 cm). */
	bool SeatAuto(const std::string& GraphFile, const std::string& TerrainFile, double& Out)
	{
		const size_t Sl = GraphFile.find_last_of("/\\");
		std::string Rep, Ter;
		if (!HtsSigns::ReadFile((Sl == std::string::npos ? std::string() : GraphFile.substr(0, Sl + 1)) + "roads/report.json", Rep) || !HtsSigns::ReadFile(TerrainFile, Ter)) return false;
		const size_t K = Rep.find(" m under the road"); if (K == std::string::npos) return false;
		size_t B = Rep.rfind("ground ", K); if (B == std::string::npos) return false;
		const double Depth = std::atof(Rep.c_str() + B + 7);
		const size_t Z = Ter.find("\"z_scale\":"); if (Z == std::string::npos) return false;
		const double ZScale = std::atof(Ter.c_str() + Z + 10);
		Out = Depth + ZScale / 12800.0;
		std::printf("seat: %.3f m under the road (report) + one height step %.4f m = %.4f m\n", Depth, ZScale / 12800.0, Out);
		return Depth > 0 && ZScale > 0;
	}
}

int RunRoadsideFiles(int Argc, char** Argv)
{
	std::map<std::string, std::string> A;
	for (int i = 1; i + 1 < Argc; i += 2) A[Argv[i]] = Argv[i + 1];
	auto Need = [&](const char* K) -> std::string { auto It = A.find(K); if (It == A.end()) { std::printf("missing %s\n", K); std::exit(2); } return It->second; };
	if (A.count("--verge-stats")) return VergeStats(Need("--graph"), Need("--terrain"));
	RunArgs Ra;
	Ra.Graph = Need("--graph"); Ra.Terrain = Need("--terrain"); Ra.Kit = Need("--kit"); Ra.Standards = Need("--standards"); Ra.Chainage = Need("--chainage"); Ra.Out = Need("--out");
	if (A.count("--corridor")) Ra.Corridor = A["--corridor"];
	if (A.count("--surfaces")) Ra.Surfaces = A["--surfaces"];
	if (A.count("--signs-root")) { Ra.SignsRoot = A["--signs-root"]; Ra.SignsOsm = A.count("--signs-osm") ? A["--signs-osm"] : std::string(); Ra.SignsOverrides = A.count("--signs-overrides") ? A["--signs-overrides"] : std::string(); }   // G1: the sign stage's boards too
	if (A.count("--pois")) { const std::string L = A["--pois"]; size_t i = 0; while (i < L.size()) { size_t j = L.find(';', i); if (j == std::string::npos) j = L.size(); if (j > i) Ra.Pois.push_back(L.substr(i, j - i)); i = j + 1; } }   // OSM pois.json;places.json
	// road R5: the road generator builds the parapets, W-beam and guard stones (P1-P3): left out unless --skip says otherwise ("none" or a list)
	Ra.Opt.SkipRules = { "P1", "P2", "P3" };
	if (A.count("--skip")) { Ra.Opt.SkipRules.clear(); std::string L = A["--skip"]; size_t i = 0; while (L != "none" && i < L.size()) { size_t j = L.find(',', i); if (j == std::string::npos) j = L.size(); if (j > i) Ra.Opt.SkipRules.insert(L.substr(i, j - i)); i = j + 1; } }
	// --seat <m> or auto: the road surface = the carved ground under the centre line + the seat; auto = roads/report.json's "ground X m under the road" + one height step of the terrain
	if (A.count("--seat"))
	{
		if (A["--seat"] != "auto") Ra.SeatM = std::atof(A["--seat"].c_str());
		else if (!SeatAuto(Ra.Graph, Ra.Terrain, Ra.SeatM)) { std::printf("--seat auto: no 'ground X m under the road' in roads/report.json beside the graph\n"); return 2; }
	}
	if (A.count("--country")) Ra.Opt.DefaultCountry = A["--country"];
	if (A.count("--verge")) Ra.Opt.VergeM = std::atof(A["--verge"].c_str());
	if (A.count("--seed")) Ra.Opt.Seed = static_cast<uint32_t>(std::atoi(A["--seed"].c_str()));
	if (A.count("--density")) Ra.Opt.Density = A["--density"];   // as_built (default) or code
	if (A.count("--tile")) Ra.bTile = A["--tile"] == "1";                 // the graph's folder is a region tile t_<i>_<j>: its neighbours' roads joined, its own square written
	if (A.count("--halo")) Ra.HaloM = std::atof(A["--halo"].c_str());
	if (A.count("--gantries")) Ra.Gantries = A["--gantries"];
	if (A.count("--parapet-paint")) Ra.Opt.ParapetPaint = A["--parapet-paint"];   // BW: white-black parapet blocks          // G2: the folder of real gantry files (Data/Furniture/RoadsideKit/gantries)
	RunOut Ro;
	if (!RunFiles(Ra, Ro)) { std::printf("roadside: %s\n", Ro.Error.c_str()); return 3; }
	for (const std::string& L : Ro.Log) std::printf("%s\n", L.c_str());
	const Input& In = Ro.In; const Result& R = Ro.R;

	double Km = 0; for (const Road& Rd : In.Roads) if (!Rd.Bridge && !Rd.Tunnel && Rd.Smp.size() >= 2) Km += (Rd.Smp.back().S - Rd.Smp.front().S) / 1000.0;
	std::printf("pieces %zu on %.1f km of road (%zu roads, %zu junction zones)\n", R.P.size(), Km, In.Roads.size(), In.Zones.size());
	std::map<std::string, int> ByMesh; for (const Placement& P : R.P) ++ByMesh[P.Mesh];
	for (const auto& [K, V] : R.Count) std::printf("  rule %-3s %6d\n", K.c_str(), V);
	for (const auto& [K, V] : ByMesh) std::printf("  %-36s %6d\n", K.c_str(), V);
	// the route only (graph v2 on_route): pieces per km, to set against the photo frequency table (GAP_LIST Appendix R)
	double RouteKm = 0; for (const Road& Rd : In.Roads) if (Rd.OnRoute && Rd.Smp.size() >= 2) RouteKm += (Rd.Smp.back().S - Rd.Smp.front().S) / 1000.0;
	std::map<std::string, int> OnRoute; double ParapetM = 0, RailM = 0;
	for (const Placement& P : R.P)
	{
		if (P.Road < 0 || !In.Roads[static_cast<size_t>(P.Road)].OnRoute) continue;
		++OnRoute[P.Rule + " " + P.Mesh];
		if (P.Rule == "P2") ParapetM += In.Kit.at(P.Mesh).Bbox[1] - In.Kit.at(P.Mesh).Bbox[0];
		if (P.Mesh == "SM_HTS_Rd_WBeam_L4") RailM += 4.0;
	}
	std::printf("route: %.1f km; parapet %.0f m (%.0f %% of one side), W-beam %.0f m (%.0f %%)\n", RouteKm, ParapetM, 100.0 * ParapetM / std::max(RouteKm * 1000.0, 1e-9), RailM, 100.0 * RailM / std::max(RouteKm * 1000.0, 1e-9));
	for (const auto& [K, V] : OnRoute) std::printf("  route %-44s %6d  %6.1f / km\n", K.c_str(), V, V / std::max(RouteKm, 1e-9));
	int NShort = 0; double MaxShort = 0, SumShort = 0;
	for (const Placement& P : R.P) if (P.ShortM > 0.01) { ++NShort; MaxShort = std::max(MaxShort, P.ShortM); SumShort += P.ShortM; }
	std::printf("short of code height: %d pieces, mean %.2f m, worst %.2f m\n", NShort, NShort ? SumShort / NShort : 0.0, MaxShort);
	std::map<std::string, int> Why;
	for (const Skip& K : R.Skips) { std::string W = K.Why; const size_t C = W.find(':'); if (C != std::string::npos && W.rfind("SM_", 0) == 0) W = W.substr(C + 2); const size_t Pn = W.find(" (the ground is"); if (Pn != std::string::npos) W = W.substr(0, Pn); if (W.size() > 60) W = W.substr(0, 60); ++Why[K.Rule + " " + W]; }
	std::vector<std::pair<int, std::string>> Wv; for (const auto& [K, V] : Why) Wv.push_back({ V, K });
	std::sort(Wv.rbegin(), Wv.rend());
	for (size_t i = 0; i < Wv.size() && i < 15; ++i) std::printf("  skip %5d  %s\n", Wv[i].first, Wv[i].second.c_str());
	std::printf("audit: %zu failed\n", Ro.Fails.size());
	for (size_t i = 0; i < Ro.Fails.size() && i < 10; ++i) std::printf("  %s\n", Ro.Fails[i].c_str());
	return Ro.Fails.empty() ? 0 : 1;
}
