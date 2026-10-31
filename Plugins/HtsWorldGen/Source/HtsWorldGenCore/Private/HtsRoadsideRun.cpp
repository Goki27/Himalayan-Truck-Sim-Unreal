// Roadside stage: one run on files (shared by -Task=Roadside and the standalone runner of Tests/RoadsideCore).
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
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
		const bool bRoute = !A.Corridor.empty() && !A.bTile;   // tile mode: the chains from the OSM refs (a tile's corridor route is its own numbering, not the region's)
		if (A.bTile && !A.Corridor.empty()) O.Log.push_back("tile mode: the corridor route legs are not used, the chains come from the OSM refs");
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
		// tile mode: the neighbours' roads joined to the own (HtsRoadsideTiles.cpp), their ground and junction surfaces; only the own square's pieces are written
		TileSquare OwnSq;
		std::vector<TileIn> Lights; size_t OwnLight = 0;   // the region index (every tile's edge and ref'd runs): whole ways and the region's chains
		if (A.bTile)
		{
			auto TileName = [](const std::string& Tn, int& I, int& J)
			{
				char* E1 = nullptr; char* E2 = nullptr;
				const long Li = Tn.rfind("t_", 0) == 0 ? std::strtol(Tn.c_str() + 2, &E1, 10) : 0;
				const long Lj = E1 && E1 != Tn.c_str() + 2 && *E1 == '_' ? std::strtol(E1 + 1, &E2, 10) : 0;
				if (!E2 || E2 == E1 + 1 || *E2 || Li < -100000 || Li > 100000 || Lj < -100000 || Lj > 100000) return false;
				I = static_cast<int>(Li); J = static_cast<int>(Lj); return true;
			};
			const std::filesystem::path Dir = HtsSigns::Path8(A.Graph).parent_path(), Region = Dir.parent_path();
			int Ti = 0, Tj = 0;
			if (!TileName(HtsSigns::Utf8Of(Dir.filename()), Ti, Tj)) return Fail("tile mode: the graph's folder " + HtsSigns::Utf8Of(Dir) + " is not a tile t_<i>_<j>");
			std::vector<TileIn> Tiles(1);
			Tiles[0].I = Ti; Tiles[0].J = Tj; Tiles[0].G = G; Tiles[0].Zones = In.Zones; Tiles[0].Sq = OwnSq = SquareOf(*Gr);
			auto Norm = [](const std::filesystem::path& P) { std::filesystem::path Q = P.lexically_normal(); Q.make_preferred(); return HtsSigns::Utf8Of(Q); };   // one spelling of a file name ('/' or '\')
			Tiles[0].Source = Norm(Dir / "graph_v2.json");
			struct Lazy { std::string File; TileSquare Sq; std::shared_ptr<Ground16> G; bool bTried = false; };
			auto Lz = std::make_shared<std::vector<Lazy>>();
			// a tile of the region from its folder: graph, junction surfaces (else the discs), the square from the terrain's header (its heights only when a rule asks)
			auto LoadTile = [&](const std::filesystem::path& Nd, int I, int J, TileIn& T) -> bool
			{
				const std::string Ng = HtsSigns::Utf8Of(Nd / "graph_v2.json"), Nt = HtsSigns::Utf8Of(Nd / "terrain.json"), Ns = HtsSigns::Utf8Of(Nd / "roads" / "surfaces.json");
				std::error_code Ec2;
				T = TileIn(); T.I = I; T.J = J; T.Source = Norm(Nd / "graph_v2.json");
				if (!HtsSigns::ReadFile(Ng, Text) || !LoadGraphV2(Text, T.G, Err)) return Fail("tile graph " + Ng);
				if (std::filesystem::exists(HtsSigns::Path8(Ns), Ec2)) { if (!HtsSigns::ReadFile(Ns, Text) || !LoadSurfaces(Text, T.Zones, Err)) return Fail("tile surfaces " + Ns); }
				else T.Zones = JunctionZones(T.G);
				HtsSigns::JValue Th;
				if (!HtsSigns::ReadFile(Nt, Text) || !HtsSigns::ParseJson(Text.data(), Text.size(), Th, Err)) return Fail("tile terrain " + Nt);
				Ground16 Hd; Hd.N = static_cast<int>(Th.Num("verts", 0)); Hd.Quad = Th.Num("quad_m", 0); Hd.X0 = Th.Num("x0_m", 0); Hd.Y0 = Th.Num("y0_m", 0);
				if (Hd.N < 2 || !(Hd.Quad > 0)) { Err.clear(); return Fail("tile terrain " + Nt + ": verts / quad_m missing"); }
				T.Sq = SquareOf(Hd);
				Lz->push_back({ Nt, T.Sq, nullptr, false });
				return true;
			};
			for (int Dj = -1; Dj <= 1; ++Dj) for (int Di = -1; Di <= 1; ++Di)
			{
				if (!Di && !Dj) continue;
				const std::filesystem::path Nd = Region / HtsSigns::Path8("t_" + std::to_string(Ti + Di) + "_" + std::to_string(Tj + Dj));
				std::error_code Ec2;
				if (!std::filesystem::exists(Nd / "graph_v2.json", Ec2)) continue;
				TileIn T; if (!LoadTile(Nd, Ti + Di, Tj + Dj, T)) return false;
				Tiles.push_back(std::move(T));
			}
			// the region index: every tile's light runs, cached in <Out>/../runs/t_<i>_<j>.json (rebuilt when its graph is newer); road's frozen folders stay untouched
			const std::filesystem::path Cache = HtsSigns::Path8(A.Out).parent_path() / "runs";
			std::error_code Ec2;
			std::filesystem::create_directories(Cache, Ec2);
			std::vector<std::filesystem::path> Folders;
			for (const auto& E : std::filesystem::directory_iterator(Region, Ec2)) { int I, J; if (E.is_directory() && TileName(HtsSigns::Utf8Of(E.path().filename()), I, J) && std::filesystem::exists(E.path() / "graph_v2.json")) Folders.push_back(E.path()); }
			std::sort(Folders.begin(), Folders.end());
			std::map<std::pair<int, int>, size_t> LoadedAt;
			for (size_t t = 0; t < Tiles.size(); ++t) LoadedAt[{ Tiles[t].I, Tiles[t].J }] = t;
			for (const std::filesystem::path& F : Folders)
			{
				int I, J; TileName(HtsSigns::Utf8Of(F.filename()), I, J);
				const std::filesystem::path C = Cache / (F.filename().string() + ".json");
				std::error_code Ec3;
				const bool bFresh = std::filesystem::exists(C, Ec3) && std::filesystem::last_write_time(C, Ec3) >= std::filesystem::last_write_time(F / "graph_v2.json", Ec3)
					&& std::filesystem::last_write_time(C, Ec3) >= std::filesystem::last_write_time(F / "terrain.json", Ec3);
				TileIn L;
				// a cache is used only for the graph it was made from (two regions under one output folder share the tile names)
				if (bFresh && HtsSigns::ReadFile(HtsSigns::Utf8Of(C), Text) && LoadLight(Text, L, Err) && L.I == I && L.J == J && L.Source == Norm(F / "graph_v2.json")) { Lights.push_back(std::move(L)); continue; }
				auto It = LoadedAt.find({ I, J });
				if (It != LoadedAt.end()) L = LightTile(Tiles[It->second]);
				else { TileIn T; const size_t NLz = Lz->size(); if (!LoadTile(F, I, J, T)) return false; Lz->resize(NLz); L = LightTile(T); }
				const std::string Tmp = HtsSigns::Utf8Of(C) + ".tmp";
				if (HtsSigns::WriteFile(Tmp, LightJson(L))) { std::filesystem::rename(HtsSigns::Path8(Tmp), C, Ec3); }   // another tile's run may write it at the same time: the rename is whole
				Lights.push_back(std::move(L));
			}
			for (size_t l = 0; l < Lights.size(); ++l) if (Lights[l].I == Ti && Lights[l].J == Tj) OwnLight = l;
			StitchOut St;
			if (!StitchTiles(Tiles, 0, A.HaloM, St, Err)) return Fail("tile mode");
			// whole ways: every tile that holds a run of a kept way is read too (only those ways), so a long way starts where it starts in every tile: the same pieces at the edges
			std::set<int64_t> Kept; for (const Road& R : St.G.Roads) Kept.insert(R.Way);
			int Extra = 0;
			for (const TileIn& L : Lights)
			{
				if (LoadedAt.count({ L.I, L.J })) continue;
				bool bNeed = false; for (const Road& R : L.G.Roads) bNeed |= Kept.count(R.Way) > 0;
				if (!bNeed) continue;
				TileIn T; if (!LoadTile(Region / HtsSigns::Path8("t_" + std::to_string(L.I) + "_" + std::to_string(L.J)), L.I, L.J, T)) return false;
				std::vector<int> NewIdx(T.G.Roads.size(), -1);
				Graph Gk; Gk.Name = T.G.Name; Gk.Lat0 = T.G.Lat0; Gk.Lon0 = T.G.Lon0; Gk.K0 = T.G.K0;
				for (size_t r = 0; r < T.G.Roads.size(); ++r) if (Kept.count(T.G.Roads[r].Way)) { NewIdx[r] = static_cast<int>(Gk.Roads.size()); Gk.Roads.push_back(T.G.Roads[r]); Gk.Vertices.push_back(T.G.Vertices[r]); }
				for (Junction Jn : T.G.Junctions)
				{
					std::vector<std::pair<int, double>> Arms;
					for (const auto& [Ri, S] : Jn.Arms) if (Ri >= 0 && static_cast<size_t>(Ri) < NewIdx.size() && NewIdx[static_cast<size_t>(Ri)] >= 0) Arms.push_back({ NewIdx[static_cast<size_t>(Ri)], S });
					if (!Arms.empty()) { Jn.Arms = Arms; Gk.Junctions.push_back(Jn); }
				}
				T.G = std::move(Gk);
				LoadedAt[{ T.I, T.J }] = Tiles.size(); Tiles.push_back(std::move(T)); ++Extra;
			}
			if (Extra && !StitchTiles(Tiles, 0, A.HaloM, St, Err)) return Fail("tile mode (whole ways)");
			for (const std::string& L : St.Log) O.Log.push_back(L);
			O.Log.push_back("tile mode: " + std::to_string(Lights.size()) + " tiles in the region index, " + std::to_string(Extra) + " more read for the whole ways");
			G = std::move(St.G);
			In.Roads = G.Roads; In.Junctions = G.Junctions; In.Zones = std::move(St.Zones);
			auto Own = OwnSq;
			In.Ground = [Gr, Lz, Own](double X, double Y)
			{
				if (Own.Owns(X, Y)) return Gr->At(X, Y);
				for (Lazy& L : *Lz)
				{
					if (!L.Sq.Owns(X, Y)) continue;
					if (!L.bTried) { L.bTried = true; auto P = std::make_shared<Ground16>(); std::string E; if (P->Load(L.File, E)) L.G = P; }
					return L.G ? L.G->At(X, Y) : NAN;
				}
				return Gr->At(X, Y);   // outside every loaded square: the own terrain's (NaN beyond it)
			};
		}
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
		std::vector<ChainageSpec> Specs;
		for (const auto& E : std::filesystem::directory_iterator(HtsSigns::Path8(A.Chainage), Ec))
		{
			if (E.path().extension() != ".json") continue;
			const std::string F = HtsSigns::Utf8Of(E.path());
			ChainageSpec Sp; Chain C; std::string Why;
			if (!HtsSigns::ReadFile(F, Text) || !LoadChainage(Text, Sp, Err)) return Fail("chainage " + F);
			if (A.bTile) { Specs.push_back(Sp); continue; }   // tile mode: the region's chains below
			if (!BuildChain(Sp, G, bRoute ? &Route : nullptr, C, Why)) { O.Log.push_back("chain " + Sp.Ref + " not used here: " + Why); continue; }
			O.Log.push_back("chain " + C.Ref + " starts at km " + std::to_string(C.StartKm) + ": " + C.ChainageSource);
			std::string Js; HtsSigns::AppendString(Js, C.ChainageSource);
			ChainNotes += (ChainNotes.empty() ? "" : ", ") + std::string("{\"ref\": \"") + C.Ref + "\", \"start_km\": " + std::to_string(C.StartKm) + ", \"source\": " + Js + "}";
			In.Chains.push_back(C);
		}
		if (Ec) { Err = Ec.message(); return Fail("chainage folder " + A.Chainage); }
		if (A.bTile)
		{
			// the chain of a numbered route over the whole region index (its anchor can be many tiles away), its legs on this tile's joined roads
			std::vector<Chain> Cs; std::vector<std::string> Lg;
			if (!RegionChains(Lights, OwnLight, Specs, G, Cs, Lg, Err)) return Fail("region chains");
			for (const std::string& L : Lg) O.Log.push_back(L);
			for (const Chain& C : Cs)
			{
				std::string Js; HtsSigns::AppendString(Js, C.ChainageSource);
				ChainNotes += (ChainNotes.empty() ? "" : ", ") + std::string("{\"ref\": \"") + C.Ref + "\", \"start_km\": " + std::to_string(C.StartKm) + ", \"source\": " + Js + "}";
				In.Chains.push_back(C);
			}
		}

		Place(In, A.Opt, O.R);
		O.Fails = Audit(In, A.Opt, O.R.P, A.bTile ? &OwnSq : nullptr);   // tile mode: the own pieces, measured against all (a wire's far pole, a plate's post in the next tile)
		std::string SeamInst;
		if (A.bTile)
		{
			// the seam check's file: what this tile made just beyond its square (within SeamM, design value), for comparing with what the next tile writes there
			const double SeamM = 300.0;
			std::vector<Placement> Seam;
			for (const Placement& P : O.R.P) if (!OwnSq.Owns(P.X, P.Y) && OwnSq.Dist(P.X, P.Y) <= SeamM) Seam.push_back(P);
			std::map<std::string, std::string> SeamMesh; KmStonesJson(Seam, In.Chains, SeamMesh);
			SeamInst = InstancesJson(Seam, SeamMesh);
			const size_t All = O.R.P.size();
			KeepOwned(O.R.P, OwnSq);
			O.Log.push_back("tile mode: " + std::to_string(All) + " pieces placed on the joined roads, " + std::to_string(O.R.P.size()) + " in the own square written");
		}
		std::map<std::string, std::string> StoneMesh;
		const std::string Stones = KmStonesJson(O.R.P, In.Chains, StoneMesh);
		std::string Gj; HtsSigns::AppendString(Gj, A.Graph);
		const std::string Head = "\n\"graph\": " + Gj + ",\n\"profiles\": \"" + ProfIds + "\",\n\"verge_m\": " + std::to_string(A.Opt.VergeM) + ", \"seed\": " + std::to_string(A.Opt.Seed)
			+ ",\n\"frame\": \"pieces: grid of the graph (x east, y north); roadside_instances.json: game metres x, -y, z, yaw mirrored, pitch\",\n\"chains\": [" + ChainNotes + "]";
		std::filesystem::create_directories(HtsSigns::Path8(A.Out), Ec);
		std::string Inst = InstancesJson(O.R.P, StoneMesh), SignInst;
		if (!A.SignsRoot.empty() && HtsSigns::ReadFile(O.Boards.Instancesfile, SignInst))
		{
			if (A.bTile) { std::string Own2; if (!OwnedInstances(SignInst, OwnSq, Own2, Err)) return Fail("signs instances " + O.Boards.Instancesfile); SignInst = Own2; }   // tile mode: the board rows in the own square
			Inst = MergeInstances(Inst, SignInst);
		}   // G1: the boards spawn with the roadside pieces (one level step)
		if (!HtsSigns::WriteFile(A.Out + "/roadside_instances.json", Inst) || !HtsSigns::WriteFile(A.Out + "/roadside_manifest.json", ManifestJson(O.R, O.Fails, Head))
			|| !HtsSigns::WriteFile(A.Out + "/km_stones.json", Stones) || (A.bTile && !HtsSigns::WriteFile(A.Out + "/seam_pieces.json", SeamInst)))
			return Fail("cannot write into " + A.Out);
		return true;
	}
}
