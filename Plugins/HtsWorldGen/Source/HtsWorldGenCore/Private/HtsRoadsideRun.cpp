// Roadside stage: one run on files (shared by -Task=Roadside and the standalone runner of Tests/RoadsideCore).
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <filesystem>
#include <memory>
#include <string>

namespace HtsRoadside
{
	bool RunFiles(const RunArgs& A, RunOut& O)
	{
		O = RunOut();
		std::string Text, Err;
		auto Fail = [&](const std::string& What) { O.Error = What + (Err.empty() ? std::string() : ": " + Err); return false; };
		Graph G;
		if (!HtsSigns::ReadFile(A.Graph, Text) || !LoadGraphV2(Text, G, Err)) return Fail("graph " + A.Graph);
		std::vector<ChainLeg> Route;
		const bool bRoute = !A.Corridor.empty();
		if (bRoute && (!HtsSigns::ReadFile(A.Corridor, Text) || !LoadRoute(Text, G, Route, Err))) return Fail("corridor " + A.Corridor);
		auto Gr = std::make_shared<Ground16>();
		if (!Gr->Load(A.Terrain, Err)) return Fail("terrain");
		Input& In = O.In;
		In.Roads = G.Roads; In.Junctions = G.Junctions;
		// the junction surfaces and decks as the road build made them (roads/surfaces.json, R2); without it the discs estimated from the graph
		if (!A.Surfaces.empty())
		{
			if (!HtsSigns::ReadFile(A.Surfaces, Text) || !LoadSurfaces(Text, In.Zones, Err)) return Fail("surfaces " + A.Surfaces);
			O.Log.push_back("zones: " + std::to_string(In.Zones.size()) + " junction surfaces and decks from " + A.Surfaces);
		}
		else { In.Zones = JunctionZones(G); O.Log.push_back("zones: " + std::to_string(In.Zones.size()) + " junction discs estimated from the graph (no surfaces.json)"); }
		In.Ground = [Gr](double X, double Y) { return Gr->At(X, Y); };
		// OSM points of interest (bus stops, villages, places of worship): (c) OpenStreetMap contributors, ODbL
		for (const std::string& F : A.Pois)
		{
			if (!HtsSigns::ReadFile(F, Text) || !LoadPois(Text, G, In.Pois, Err)) return Fail("pois " + F);
		}
		if (!A.Pois.empty()) O.Log.push_back("pois: " + std::to_string(In.Pois.size()) + " from " + std::to_string(A.Pois.size()) + " file(s) (OpenStreetMap)");
		// G1: the direction boards, town entry boards and route shields of the sign stage, on the corridor at 1:1 (into <Out>/signs)
		if (!A.SignsRoot.empty())
		{
			// the corridor's real destinations: the given file, else <root>/Data/Furniture/RoadsideKit/signs/<graph name>_overrides.json
			const std::string Ov = !A.SignsOverrides.empty() ? A.SignsOverrides : CorridorOverridesFile(A.SignsRoot, G.Name);
			if (!Ov.empty()) O.Log.push_back("signs: corridor overrides " + Ov);
			if (!RunBoards(G, In.Zones, In.Ground, A.SignsRoot, A.SignsOsm, A.Out + "/signs", O.Boards, O.Log, Ov)) return Fail("signs: " + O.Boards.Error);
			{ std::string Man, E2; if (!HtsSigns::ReadFile(O.Boards.Manifest, Man) || !AddBoards(In, Man, E2)) return Fail("signs manifest " + O.Boards.Manifest + ": " + E2); }
			O.Log.push_back("signs: " + std::to_string(O.Boards.Dir) + " direction, " + std::to_string(O.Boards.Town) + " town, " + std::to_string(O.Boards.Route) + " route boards, " + std::to_string(O.Boards.Unplaced)
				+ " unplaced, audit " + std::to_string(O.Boards.AuditFailed) + " failed (" + std::to_string(O.Boards.AuditCritical) + " critical)");
		}
		// the road surface: the carved seat + its depth (road R5: the graph's z sits above the built surface), or the graph's z
		In.SurfaceSeatM = A.SeatM;
		if (In.SurfaceSeatM >= 0.0) O.Log.push_back("road surface: the carved ground under the centre line + " + std::to_string(In.SurfaceSeatM) + " m");
		if (!HtsSigns::ReadFile(A.Kit, Text) || !LoadKit(Text, In.Kit, Err)) return Fail("kit " + A.Kit);
		std::error_code Ec;
		std::string ProfIds;
		for (const auto& E : std::filesystem::directory_iterator(HtsSigns::Path8(A.Standards), Ec))
		{
			if (E.path().extension() != ".json") continue;
			Profile P;
			const std::string F = HtsSigns::Utf8Of(E.path());
			if (!HtsSigns::ReadFile(F, Text) || !LoadProfile(Text, P, Err)) return Fail("profile " + F);
			ProfIds += (ProfIds.empty() ? "" : ", ") + P.Id;
			In.Profiles[P.Country] = P;
		}
		if (Ec) { Err = Ec.message(); return Fail("standards folder " + A.Standards); }
		if (In.Profiles.empty()) return Fail("no profile in " + A.Standards);
		std::string ChainNotes;
		for (const auto& E : std::filesystem::directory_iterator(HtsSigns::Path8(A.Chainage), Ec))
		{
			if (E.path().extension() != ".json") continue;
			const std::string F = HtsSigns::Utf8Of(E.path());
			ChainageSpec Sp; Chain C; std::string Why;
			if (!HtsSigns::ReadFile(F, Text) || !LoadChainage(Text, Sp, Err)) return Fail("chainage " + F);
			if (!BuildChain(Sp, G, bRoute ? &Route : nullptr, C, Why)) { O.Log.push_back("chain " + Sp.Ref + " not used here: " + Why); continue; }
			O.Log.push_back("chain " + C.Ref + " starts at km " + std::to_string(C.StartKm) + ": " + C.ChainageSource);
			std::string Js; HtsSigns::AppendString(Js, C.ChainageSource);
			ChainNotes += (ChainNotes.empty() ? "" : ", ") + std::string("{\"ref\": \"") + C.Ref + "\", \"start_km\": " + std::to_string(C.StartKm) + ", \"source\": " + Js + "}";
			In.Chains.push_back(C);
		}
		if (Ec) { Err = Ec.message(); return Fail("chainage folder " + A.Chainage); }

		Place(In, A.Opt, O.R);
		O.Fails = Audit(In, A.Opt, O.R.P);
		std::map<std::string, std::string> StoneMesh;
		const std::string Stones = KmStonesJson(O.R.P, In.Chains, StoneMesh);
		std::string Gj; HtsSigns::AppendString(Gj, A.Graph);
		const std::string Head = "\n\"graph\": " + Gj + ",\n\"profiles\": \"" + ProfIds + "\",\n\"verge_m\": " + std::to_string(A.Opt.VergeM) + ", \"seed\": " + std::to_string(A.Opt.Seed)
			+ ",\n\"frame\": \"pieces: grid of the graph (x east, y north); roadside_instances.json: game metres x, -y, z, yaw mirrored, pitch\",\n\"chains\": [" + ChainNotes + "]";
		std::filesystem::create_directories(HtsSigns::Path8(A.Out), Ec);
		std::string Inst = InstancesJson(O.R.P, StoneMesh), SignInst;
		if (!A.SignsRoot.empty() && HtsSigns::ReadFile(O.Boards.Instancesfile, SignInst)) Inst = MergeInstances(Inst, SignInst);   // G1: the boards spawn with the roadside pieces (one level step)
		if (!HtsSigns::WriteFile(A.Out + "/roadside_instances.json", Inst) || !HtsSigns::WriteFile(A.Out + "/roadside_manifest.json", ManifestJson(O.R, O.Fails, Head))
			|| !HtsSigns::WriteFile(A.Out + "/km_stones.json", Stones))
			return Fail("cannot write into " + A.Out);
		return true;
	}
}
