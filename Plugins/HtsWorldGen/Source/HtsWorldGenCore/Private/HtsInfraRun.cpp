#include "HtsInfraInternal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>

// The run of the infrastructure stage: reads the inputs, plans the plazas and stations, writes infra_manifest.json, infra_instances.json (mesh -> rows of x, y, z, yaw, sx, sy, sz in game metres and degrees: the
// format of signs_instances.json), infra_pads.json (flat discs for the terrain carve, forest, rocks and houses: the format of landmark_placements.json), infra_report.json, infra_audit.json.

namespace HtsInfra
{
	namespace
	{
		namespace fs = std::filesystem;
		double Round(double V, int Digits) { const double F = std::pow(10.0, Digits); return std::round(V * F) / F; }

		bool Writable(const std::string& Dir, std::string& Error)
		{
			std::error_code Ec;
			fs::create_directories(HtsSigns::Path8(Dir), Ec);
			if (Ec) { Error = "cannot create " + Dir + ": " + Ec.message(); return false; }
			return true;
		}

		/** The black glyphs of the sign kit (kit_manifest.json) for the lettering of the name boards. */
		struct GlyphKit
		{
			std::map<char, std::pair<std::string, double>> G;      // char -> (mesh, advance at cap height 1 m)
			double Space = 0.35;
			bool Ok = false;
			bool Load(const std::string& Dir)
			{
				G.clear(); Ok = false;
				if (Dir.empty()) return false;
				std::string Text, E;
				JValue D;
				if (!HtsSigns::ReadFile(Dir + "/kit_manifest.json", Text) || !HtsSigns::ParseJson(Text.data(), Text.size(), D, E)) return false;
				const JValue* Gl = D.Get("glyphs");
				if (!Gl || !Gl->IsObj()) return false;
				for (const auto& Kv : Gl->O)
				{
					if (Kv.first.size() != 1) continue;
					const std::string Mesh = Kv.second.Str("mesh_black");
					if (Mesh.empty()) continue;
					G[Kv.first[0]] = { Mesh, Kv.second.Num("advance", 0.6) };
				}
				Space = D.Num("space_advance", 0.35);
				Ok = !G.empty();
				return Ok;
			}
		};

		std::string BoardText(const std::string& Name)
		{
			std::string S;
			for (const char C : Name) S.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(C))));
			for (const char* Cut : { " RAILWAY STATION", " RAILWAY STN", " STATION" })
			{
				const size_t P = S.find(Cut);
				if (P != std::string::npos && P > 0) S.erase(P);
			}
			const size_t J = S.find(" JUNCTION");
			if (J != std::string::npos) S.replace(J, 9, " JN");
			std::string Out;
			for (const char C : S) if ((C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == ' ') Out.push_back(C);
			return Out;
		}

		/** The letters of a station name on a name board (kit frame instances of the sign kit glyphs). */
		void AddBoardLetters(const GlyphKit& Gk, const Kit& K, const Inst& Board, const std::string& Name, std::vector<Inst>& Out)
		{
			if (!Gk.Ok) return;
			const std::string T = BoardText(Name);
			if (T.empty()) return;
			double W = 0.0;
			for (const char C : T) { if (C == ' ') W += Gk.Space; else { const auto It = Gk.G.find(C); if (It != Gk.G.end()) W += It->second.second; } }
			if (!(W > 0.0)) return;
			const double Cap = std::min(0.36, 2.6 / W), Z0 = K.N("plat_top") + 2.2 + (0.9 - Cap) / 2.0 + 0.04;
			const bool Back = std::fabs(std::fmod(std::fabs(Board.Yaw), 360.0) - 180.0) < 1.0;        // yaw 180: the face looks to +y and the text reads toward -x
			const double Dir = Back ? -1.0 : 1.0;
			double U = -W * Cap / 2.0;
			for (const char C : T)
			{
				if (C == ' ') { U += Gk.Space * Cap; continue; }
				const auto It = Gk.G.find(C);
				if (It == Gk.G.end()) continue;
				Inst I;
				I.Piece = It->second.first;
				I.X = Board.X + Dir * U; I.Y = Board.Y + (Back ? 0.036 : -0.036); I.Z = Z0;
				I.Yaw = Back ? 90.0 : -90.0;
				I.Sx = I.Sy = I.Sz = Cap;
				Out.push_back(I);
				U += It->second.second * Cap;
			}
		}

		struct Rows { std::map<std::string, std::vector<double>> M; long long N = 0; };
		void AddRows(Rows& R, const std::vector<Inst>& Recipe, const Frame& F, const Kit& K, const char* SkipPiece = nullptr)
		{
			for (const Inst& I : Recipe)
			{
				if (SkipPiece && I.Piece.find(SkipPiece) != std::string::npos) continue;                           // the boom arms move: the game spawns them from the manifest ('barriers'), not from the instance file
				const Row W = ToWorld(I, F);
				const PieceInfo* Pi = K.Find(I.Piece);
				for (const std::string* Name : { &I.Piece, Pi && !Pi->Glass.empty() ? &Pi->Glass : nullptr })     // the piece and the mesh with its glass
				{
					if (!Name) continue;
					std::vector<double>& V = R.M[*Name];
					V.push_back(Round(W.X, 3)); V.push_back(Round(W.Y, 3)); V.push_back(Round(W.Z, 3)); V.push_back(Round(W.Yaw, 2));
					V.push_back(Round(W.Sx, 4)); V.push_back(Round(W.Sy, 4)); V.push_back(Round(W.Sz, 4));
					++R.N;
				}
			}
		}

		JValue Num(double V, int D = 3) { return JValue::Dbl(Round(V, D)); }

		JValue FootJson(const Foot& F)
		{
			JValue O = JValue::Object();
			O.Add("x0", Num(F.X0)); O.Add("x1", Num(F.X1)); O.Add("y0", Num(F.Y0)); O.Add("y1", Num(F.Y1));
			return O;
		}

		std::string Today() { std::time_t T = std::time(nullptr); char B[32]; std::tm Tm{}; localtime_s(&Tm, &T); std::strftime(B, sizeof(B), "%Y-%m-%d %H:%M", &Tm); return B; }
	}

	std::string CheckOptions(const Options& O)
	{
		struct R { const char* Name; double V, Lo, Hi; };
		const R Rules[] = { { "SnapM", O.SnapM, 1, 500 }, { "ClusterM", O.ClusterM, 0, 500 }, { "SearchM", O.SearchM, 0, 3000 }, { "StepM", O.StepM, 1, 50 }, { "MaxBendDeg", O.MaxBendDeg, 0, 90 }, { "MaxDevM", O.MaxDevM, 0.1, 20 },
			{ "MaxGrade", O.MaxGrade, 0, 0.5 }, { "PlanarM", O.PlanarM, 0.05, 5 }, { "LipM", O.LipM, 0.0, 5 }, { "OtherRoadM", O.OtherRoadM, 0, 100 }, { "WaterM", O.WaterM, 0, 100 }, { "HouseClearM", O.HouseClearM, 0, 100 }, { "MaxEarthworkM", O.MaxEarthworkM, 0.1, 50 },
			{ "StationEarthworkM", O.StationEarthworkM, 0.1, 50 }, { "StationMaxStepM", O.StationMaxStepM, 0.1, 50 }, { "StationSnapM", O.StationSnapM, 1, 1000 }, { "MinLaneM", O.MinLaneM, 2, 10 }, { "MaxLanes", static_cast<double>(O.MaxLanes), 2, 24 } };
		for (const R& Rule : Rules)
			if (!(Rule.V >= Rule.Lo && Rule.V <= Rule.Hi)) { char B[160]; std::snprintf(B, sizeof(B), "option %s = %g is outside %g .. %g", Rule.Name, Rule.V, Rule.Lo, Rule.Hi); return B; }
		return std::string();
	}

	bool Run(const Options& O, Result& Res, const LogFn& LogIn)
	{
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});
		const auto T0 = std::chrono::steady_clock::now();
		Res = Result();
		if (O.OutDir.empty()) { Res.Error = "no output folder"; return false; }
		{ const std::string Bad = CheckOptions(O); if (!Bad.empty()) { Res.Error = Bad; return false; } }
		if (!Writable(O.OutDir, Res.Error)) return false;
		World W;
		if (!LoadWorld(O, W, Res.Error, Log)) return false;
		Log("network: " + std::to_string(W.Net.Roads.size()) + " roads, " + std::to_string(W.Net.J.size()) + " junctions");
		Kit TollKit, StationKit;
		const bool WantToll = O.DoToll && !O.ControlsFile.empty(), WantStation = O.DoStation && !O.PoisFile.empty();
		static const std::vector<std::string> TollNeeded = { "lane", "island", "pitch", "island_h", "island_core", "island_nose", "canopy_depth", "pillar_x", "boom_x_single", "boom_x_double", "boom_hinge_z",
			"boom_hinge_y_from_island_centre", "hump_x", "lane_sign_x", "rate_board_x", "reader_pole_x", "height_gate_x", "funnel_len" };
		static const std::vector<std::string> StationNeeded = { "gauge", "rail_head", "plat_top", "coping", "side_w", "island_w", "bay", "deck_top", "fob_w", "flight_run", "flight_rise" };
		if (WantToll && !TollKit.Load(O.TollKitDir, "toll_kit_manifest.json", TollNeeded, Res.Error)) return false;
		if (WantStation && !StationKit.Load(O.StationKitDir, "station_kit_manifest.json", StationNeeded, Res.Error)) return false;

		Rows Rw;
		JValue TollJ = JValue::Array(), StationJ = JValue::Array(), UnplacedJ = JValue::Array(), Pads = JValue::Array();
		std::vector<TollPlaza> Plazas;
		std::vector<Station> Stations;
		std::vector<Unplaced> Un;
		std::set<std::string> Used;

		// ------------------------------------------------------------------ tolls
		if (WantToll)
		{
			std::vector<TollNode> Nodes;
			int Outside = 0, Invalid = 0;
			if (!ReadTollNodes(O.ControlsFile, W.Region, Nodes, Outside, Invalid, Res.Error)) return false;
			std::set<long long> Skip;
			if (!O.OverridesFile.empty())
			{
				std::string Text, E; JValue Ov;
				if (HtsSigns::ReadFile(O.OverridesFile, Text) && HtsSigns::ParseJson(Text.data(), Text.size(), Ov, E))
					if (const JValue* S = Ov.Get("skip_tolls")) { if (S->K == JValue::Kind::Nums) for (const double V : S->V) Skip.insert(HtsSigns::ToInt64(V)); }
			}
			std::vector<TollNode> Kept;
			for (const TollNode& N : Nodes) { if (Skip.count(N.Id)) continue; if (O.HaveBBox && (N.X < O.BBox[0] || N.Y < O.BBox[1] || N.X > O.BBox[2] || N.Y > O.BBox[3])) continue; Kept.push_back(N); }
			Res.TollNodes = static_cast<int>(Kept.size());
			const std::vector<TollSite> Sites = ClusterTolls(Kept, O.ClusterM);
			Res.TollSites = static_cast<int>(Sites.size());
			Log("toll nodes: " + std::to_string(Kept.size()) + " (" + std::to_string(Outside) + " outside the landscape, " + std::to_string(Invalid) + " without a position), " + std::to_string(Sites.size()) + " sites");
			for (const TollSite& S : Sites)
			{
				TollPlaza P;
				std::string Reason;
				if (!PlanToll(W, TollKit, O, S, P, Reason))
				{
					Un.push_back({ "toll", S.Id, S.Name, S.X, S.Y, Reason });
					++Res.TollUnplaced;
					Log("toll " + S.Id + ": not placed: " + Reason);
					continue;
				}
				bool Close = false;
				for (const TollPlaza& Q : Plazas) if (std::hypot(Q.X - P.X, Q.Y - P.Y) < 150.0) { Close = true; Un.push_back({ "toll", S.Id, S.Name, S.X, S.Y, "within 150 m of plaza " + Q.Id }); break; }
				if (Close) { ++Res.TollUnplaced; continue; }
				Plazas.push_back(std::move(P));
			}
			for (const TollPlaza& P : Plazas)
			{
				Frame F; F.X = P.X; F.Y = P.Y; F.Z = P.Z; F.PsiDeg = P.PsiDeg;
				AddRows(Rw, P.Recipe, F, TollKit, "Boom_Arm");
				for (const Inst& I : P.Recipe) { Used.insert(I.Piece); if (const PieceInfo* Pi = TollKit.Find(I.Piece)) if (!Pi->Glass.empty()) Used.insert(Pi->Glass); }
				const double Half = P.Lanes * TollKit.N("pitch") / 2.0;
				for (const double Xk : { -12.0, 0.0, 12.0 })
				{
					double X, Y;
					KitToWorld(F, Xk, 0.0, X, Y);
					JValue Pd = JValue::Object();
					Pd.Add("name", JValue::Text("Toll " + P.Id)); Pd.Add("model", JValue::Text("INFRA_TOLL")); Pd.Add("x", Num(X, 2)); Pd.Add("y", Num(Y, 2)); Pd.Add("z", Num(P.Z, 2)); Pd.Add("yaw", Num(P.PsiDeg, 1));
					Pd.Add("r", Num(Half + 1.0, 1)); Pd.Add("road", JValue::Text(P.Ref)); Pd.Add("road_dist", Num(0.0, 1));
					Pads.Push(std::move(Pd));
				}
				JValue J = JValue::Object();
				J.Add("id", JValue::Text(P.Id)); J.Add("name", JValue::Text(P.Name));
				JValue Ids = JValue::Array(); for (const long long Id : P.NodeIds) Ids.Push(JValue::Int(Id));
				J.Add("nodes", std::move(Ids));
				J.Add("x", Num(P.X)); J.Add("y", Num(P.Y)); J.Add("z", Num(P.Z)); J.Add("psi", Num(P.PsiDeg, 3));
				J.Add("road", JValue::Int(P.RoadUid)); J.Add("ref", JValue::Text(P.Ref)); J.Add("cls", JValue::Int(P.Cls)); J.Add("road_width", Num(P.RoadWidth, 2));
				J.Add("lanes", JValue::Int(P.Lanes));
				JValue Db = JValue::Array(); for (const int D : P.Doubles) Db.Push(JValue::Int(D));
				J.Add("double_islands", std::move(Db));
				J.Add("width", Num(P.Width, 2)); J.Add("node_dist", Num(P.NodeDist, 1)); J.Add("earthwork", Num(P.Earthwork, 2)); J.Add("grade_pct", Num(P.GradePct, 2)); J.Add("bend_deg", Num(P.BendDeg, 2));
				J.Add("instances", JValue::Int(static_cast<long long>(P.Recipe.size())));
				J.Add("funnel_len", Num(P.FunnelM, 1));
				{
					// what the game needs to run the plaza (toll gameplay): the lane geometry of the kit and the boom arms with their hinge position and closed heading
					const double Pitch = TollKit.N("pitch");
					J.Add("pitch", Num(Pitch, 3)); J.Add("lane_clear", Num(TollKit.N("lane"), 3)); J.Add("island", Num(TollKit.N("island"), 3));
					J.Add("boom_length", Num(TollKit.N("boom_length"), 3)); J.Add("boom_x_single", Num(TollKit.N("boom_x_single"), 3)); J.Add("boom_x_double", Num(TollKit.N("boom_x_double"), 3));
					JValue Bj = JValue::Array();
					for (const Inst& I : P.Recipe)
					{
						if (I.Piece.find("Boom_Arm") == std::string::npos) continue;
						int Lane = 0; double Best = 1e18;
						for (int Kk = 0; Kk < P.Lanes; ++Kk) { const double D = std::fabs((Kk - (P.Lanes - 1) / 2.0) * Pitch - I.Y); if (D < Best) { Best = D; Lane = Kk; } }
						const Row Wr = ToWorld(I, F);
						JValue B = JValue::Object();
						B.Add("lane", JValue::Int(Lane)); B.Add("piece", JValue::Text(I.Piece)); B.Add("x", Num(Wr.X)); B.Add("y", Num(Wr.Y)); B.Add("z", Num(Wr.Z)); B.Add("yaw", Num(Wr.Yaw, 2));
						B.Add("x_kit", Num(I.X, 3)); B.Add("y_kit", Num(I.Y, 3));
						Bj.Push(std::move(B));
					}
					J.Add("barriers", std::move(Bj));
				}
				JValue Lp = JValue::Array();
				for (const LanePath& L : P.LanePaths)
				{
					JValue Lj = JValue::Object();
					Lj.Add("id", JValue::Int(L.Id)); Lj.Add("dir", JValue::Int(L.Dir)); Lj.Add("type", JValue::Text(L.Type)); Lj.Add("speed_kmh", Num(L.SpeedKmh, 1)); Lj.Add("stop_index", JValue::Int(0));
					JValue Pts = JValue::Array();
					for (const auto& Pt : L.Pts)
					{
						double X, Y;
						KitToWorld(F, Pt[0], Pt[1], X, Y);
						JValue Pj; Pj.K = JValue::Kind::Nums; Pj.V = { Round(X, 2), Round(Y, 2), Round(P.Z, 2) };
						Pts.Push(std::move(Pj));
					}
					Lj.Add("pts", std::move(Pts));
					Lp.Push(std::move(Lj));
				}
				J.Add("lane_paths", std::move(Lp));
				TollJ.Push(std::move(J));
			}
			Res.TollPlaced = static_cast<int>(Plazas.size());
		}

		// ------------------------------------------------------------------ stations
		if (WantStation)
		{
			std::vector<StationNode> Nodes;
			int Outside = 0;
			if (!ReadStations(O.PoisFile, W.Region, Nodes, Outside, Res.Error)) return false;
			std::vector<RailLine> Rails;
			if (!O.RailFile.empty())
			{
				std::string E;
				if (!ReadRails(O.RailFile, W.Region, Rails, E)) Log("WARNING: " + E + " (no railway lines)");
			}
			StationRules Rules;
			if (!O.OverridesFile.empty())
			{
				std::string Text, E; JValue Ov;
				if (HtsSigns::ReadFile(O.OverridesFile, Text) && HtsSigns::ParseJson(Text.data(), Text.size(), Ov, E))
				{
					if (const JValue* St = Ov.Get("stations")) if (St->IsObj()) for (const auto& Kv : St->O) Rules.Kind[Kv.first] = Kv.second.Str("kind");
					if (const JValue* Sk = Ov.Get("skip_stations")) if (Sk->K == JValue::Kind::Arr) for (const JValue& V : Sk->A) Rules.Skip.insert(V.S);
				}
			}
			std::sort(Nodes.begin(), Nodes.end(), [](const StationNode& A, const StationNode& B) { return A.Id < B.Id; });
			// one station per place: nodes within 250 m of an earlier one (a station and its halt / the same name twice) are dropped; a node with a bigger kind wins
			std::vector<StationNode> Kept;
			for (const StationNode& N : Nodes)
			{
				if (Rules.Skip.count(N.Name)) continue;
				if (O.HaveBBox && (N.X < O.BBox[0] || N.Y < O.BBox[1] || N.X > O.BBox[2] || N.Y > O.BBox[3])) continue;
				bool Dup = false;
				for (StationNode& Q : Kept)
					if (std::hypot(Q.X - N.X, Q.Y - N.Y) < 250.0)
					{
						Dup = true;
						auto Rank = [&](const StationNode& S) { const std::string K = StationKind(S, Rules); return K == "terminus" ? 3 : K == "medium" ? 2 : 1; };
						if (Rank(N) > Rank(Q)) Q = N;
						break;
					}
				if (!Dup) Kept.push_back(N);
			}
			Res.StationNodes = static_cast<int>(Kept.size());
			Log("stations: " + std::to_string(Nodes.size()) + " nodes in the landscape (" + std::to_string(Outside) + " outside), " + std::to_string(Kept.size()) + " places, " + std::to_string(Rails.size()) + " rail lines");
			GlyphKit Gk;
			if (!Gk.Load(O.SignKitDir)) Log("WARNING: no sign kit glyphs: the name boards stay blank");
			for (const StationNode& N : Kept)
			{
				Station S;
				std::string Reason;
				const std::string Kind = StationKind(N, Rules);
				// a big station in a town finds no room for its building: the next smaller recipe is better than no station at all
				bool Planned = PlanStation(W, StationKit, O, Rails, N, Kind, S, Reason);
				for (const std::string Smaller : { std::string("medium"), std::string("halt") })
				{
					if (Planned || (Kind != "terminus" && Kind != "medium") || (Smaller == "medium" && Kind != "terminus")) continue;
					std::string Why2;
					Planned = PlanStation(W, StationKit, O, Rails, N, Smaller, S, Why2);
					if (!Planned) Reason += "; the " + Smaller + " recipe: " + Why2;
				}
				if (!Planned)
				{
					Un.push_back({ "station", "S" + std::to_string(N.Id), N.Name, N.X, N.Y, Reason });
					++Res.StationsUnplaced;
					Log("station " + N.Name + " (" + Kind + "): not placed: " + Reason);
					continue;
				}
				bool Close = false;
				for (const Station& Q : Stations) if (std::hypot(Q.X - S.X, Q.Y - S.Y) < 100.0) { Close = true; break; }
				if (Close) { Un.push_back({ "station", S.Id, S.Name, N.X, N.Y, "within 100 m of another station" }); ++Res.StationsUnplaced; continue; }
				const std::vector<Inst> Base = S.Recipe;
				for (const Inst& I : Base) if (I.Piece == "SM_HTS_Stn_NameBoard_L30") AddBoardLetters(Gk, StationKit, I, S.Name, S.Recipe);
				Stations.push_back(std::move(S));
			}
			for (const Station& S : Stations)
			{
				Frame F; F.X = S.X; F.Y = S.Y; F.Z = S.Z; F.PsiDeg = S.PsiDeg; F.Mirror = S.Mirror;
				AddRows(Rw, S.Recipe, F, StationKit);
				for (const Inst& I : S.Recipe) { Used.insert(I.Piece); if (const PieceInfo* Pi = StationKit.Find(I.Piece)) if (!Pi->Glass.empty()) Used.insert(Pi->Glass); }
				const double Len = S.Fp.X1 - S.Fp.X0;
				for (double Xk = S.Fp.X0 + 12.0; Xk <= S.Fp.X1 - 8.0; Xk += 20.0)
				{
					double X, Y;
					KitToWorld(F, Xk, (S.Fp.Y0 + S.Fp.Y1) / 2.0, X, Y);
					JValue Pd = JValue::Object();
					Pd.Add("name", JValue::Text("Station " + S.Name)); Pd.Add("model", JValue::Text("INFRA_STATION")); Pd.Add("x", Num(X, 2)); Pd.Add("y", Num(Y, 2)); Pd.Add("z", Num(S.Z + 0.45, 2)); Pd.Add("yaw", Num(S.PsiDeg, 1));
					Pd.Add("r", Num(std::max(9.0, (S.Fp.Y1 - S.Fp.Y0) * 0.5), 1)); Pd.Add("road", JValue::Text("")); Pd.Add("road_dist", Num(0.0, 1));
					Pads.Push(std::move(Pd));
				}
				(void)Len;
				JValue J = JValue::Object();
				J.Add("id", JValue::Text(S.Id)); J.Add("name", JValue::Text(S.Name)); J.Add("name_hi", JValue::Text(S.NameHi)); J.Add("kind", JValue::Text(S.Kind)); J.Add("node", JValue::Int(S.NodeId));
				J.Add("x", Num(S.X)); J.Add("y", Num(S.Y)); J.Add("z", Num(S.Z)); J.Add("psi", Num(S.PsiDeg, 3)); J.Add("mirror", JValue::Bool(S.Mirror)); J.Add("bays", JValue::Int(S.Bays));
				J.Add("node_dist", Num(S.NodeDist, 1)); J.Add("earthwork", Num(S.Earthwork, 2)); J.Add("max_step", Num(S.MaxStep, 2)); J.Add("footprint", FootJson(S.Fp)); J.Add("solid", FootJson(S.Solid));
				J.Add("instances", JValue::Int(static_cast<long long>(S.Recipe.size())));
				StationJ.Push(std::move(J));
			}
			Res.StationsPlaced = static_cast<int>(Stations.size());
		}

		// ------------------------------------------------------------------ files
		for (const Unplaced& U : Un)
		{
			JValue J = JValue::Object();
			J.Add("kind", JValue::Text(U.Kind)); J.Add("id", JValue::Text(U.Id)); J.Add("name", JValue::Text(U.Name)); J.Add("x", Num(U.X, 1)); J.Add("y", Num(U.Y, 1)); J.Add("reason", JValue::Text(U.Reason));
			UnplacedJ.Push(std::move(J));
		}
		JValue Doc = JValue::Object();
		Doc.Add("generated", JValue::Text(Today())); Doc.Add("region", JValue::Text(O.Region));
		Doc.Add("toll", std::move(TollJ)); Doc.Add("stations", std::move(StationJ)); Doc.Add("unplaced", std::move(UnplacedJ));
		std::string Out;
		HtsSigns::Serialize(Doc, Out, false);
		if (!HtsSigns::WriteFile(O.OutDir + "/infra_manifest.json", Out)) { Res.Error = "cannot write " + O.OutDir + "/infra_manifest.json"; return false; }
		JValue Inst = JValue::Object();
		for (const auto& Kv : Rw.M)
		{
			JValue Mat; Mat.K = JValue::Kind::Mat; Mat.Stride = 7; Mat.V = Kv.second;
			Inst.Add(Kv.first.c_str(), std::move(Mat));
		}
		Out.clear(); HtsSigns::Serialize(Inst, Out, true);
		if (!HtsSigns::WriteFile(O.OutDir + "/infra_instances.json", Out)) { Res.Error = "cannot write infra_instances.json"; return false; }
		Out.clear(); HtsSigns::Serialize(Pads, Out, true);
		if (!HtsSigns::WriteFile(O.OutDir + "/infra_pads.json", Out)) { Res.Error = "cannot write infra_pads.json"; return false; }
		Res.Instances = Rw.N;
		// meshes the instances use that have no FBX
		for (const std::string& M : Used)
		{
			const std::string Dir = M.rfind("SM_HTS_Toll_", 0) == 0 ? O.TollKitDir : (M.rfind("SM_HTS_Stn_", 0) == 0 ? O.StationKitDir : O.SignKitDir);
			std::error_code Ec;
			if (!fs::exists(HtsSigns::Path8(Dir + "/" + M + ".fbx"), Ec)) Res.MissingMeshes.push_back(M);
		}
		Res.Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		JValue Rep = JValue::Object();
		Rep.Add("toll_nodes", JValue::Int(Res.TollNodes)); Rep.Add("toll_sites", JValue::Int(Res.TollSites)); Rep.Add("toll_placed", JValue::Int(Res.TollPlaced)); Rep.Add("toll_unplaced", JValue::Int(Res.TollUnplaced));
		Rep.Add("station_places", JValue::Int(Res.StationNodes)); Rep.Add("stations_placed", JValue::Int(Res.StationsPlaced)); Rep.Add("stations_unplaced", JValue::Int(Res.StationsUnplaced));
		Rep.Add("instances", JValue::Int(Res.Instances)); Rep.Add("meshes", JValue::Int(static_cast<long long>(Rw.M.size()))); Rep.Add("seconds", Num(Res.Seconds, 2));
		JValue Miss = JValue::Array(); for (const std::string& M : Res.MissingMeshes) Miss.Push(JValue::Text(M));
		Rep.Add("missing_meshes", std::move(Miss));
		Out.clear(); HtsSigns::Serialize(Rep, Out, false);
		HtsSigns::WriteFile(O.OutDir + "/infra_report.json", Out);
		Log("written: " + std::to_string(Res.TollPlaced) + " plazas, " + std::to_string(Res.StationsPlaced) + " stations, " + std::to_string(Res.Instances) + " instances of " + std::to_string(Rw.M.size()) + " meshes");
		if (!O.NoAudit)
		{
			HtsSigns::AuditReport Rep2;
			if (Audit(O, O.OutDir + "/infra_manifest.json", Rep2, Log))
			{
				Res.AuditFailed = Rep2.Failed(); Res.AuditCritical = Rep2.CriticalFailed();
				const std::string AJ = HtsSigns::AuditJson(Rep2);
				HtsSigns::WriteFile(O.OutDir + "/infra_audit.json", AJ);
				Log(HtsSigns::AuditTable(Rep2));
			}
		}
		return true;
	}
}
