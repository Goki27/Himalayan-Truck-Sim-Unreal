#ifdef _MSC_VER
#pragma float_control(precise, on)
#pragma fp_contract(off)
#endif

// The gantry stage: overhead boards that repeat the direction boards of the biggest junction approaches near the big cities. C++ port of Tools/roads/gen_gantries.py (the reference).

#include "HtsSigns.h"

#include "HtsSignsGantry.h"
#include "HtsSignsGraph.h"
#include "HtsSignsInput.h"
#include "HtsSignsJson.h"
#include "HtsSignsKit.h"
#include "HtsSignsNet.h"
#include "HtsSignsPlan.h"
#include "HtsSignsText.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace HtsSigns
{
	namespace
	{
		const char* const CORE_CITIES[] = { "dehradun", "haridwar", "rishikesh", "haldwani", "rudrapur", "kashipur", "roorkee", "kotdwar" };
		const char* const OTHER_CITIES[] = { "almora", "bageshwar", "champawat", "gopeshwar", "nainital", "new tehri", "pauri", "pithoragarh", "rudraprayag", "srinagar", "uttarkashi" };
		constexpr double BOARD_GAP = 0.8, EDGE_ROOM = 0.6, BACK_X = 0.59, CLAMP_INSET = 0.7, LEG_H0 = 14.0, BUILDING_CLEAR = 7.0;
		const double LEG_TOP = Gantry::TRUSS_H - 0.07;           // leg top above the bottom chord axis (just under the top chord)
		const char* const MESH_LEG = "SM_HTS_GantryLeg";
		const char* const MESH_CLAMP = "SM_HTS_GantryClamp";

		bool InList(const char* const* L, size_t N, const std::string& S) { for (size_t I = 0; I < N; ++I) if (S == L[I]) return true; return false; }

		std::string TrussMesh(double Span)
		{
			char B[64];
			std::snprintf(B, sizeof(B), "%g", Span);
			std::string S = B;
			for (char& C : S) if (C == '.') C = 'p';
			return "SM_HTS_GantryTruss_S" + S;
		}

		bool LeftSide(const std::string& Arrow) { return Arrow == "L" || Arrow == "UL"; }

		/** One line of a gantry board (the destination of an exit with the km counted from the gantry). */
		struct GLine
		{
			std::string Name, NameHi, Hi, Arrow;      // Hi: Hindi word key, empty = none
			int Km = 0, Imp = 0;
			double KmRoute = 0.0;
			bool Capped = false;
			int64_t Place = 0;
			int64_t ExitUid = 0; int ExitSide = 0;
			bool HaveNameHi = false;
		};

		struct Board
		{
			std::string Side, Plate;
			double Cu = 0, W = 0, H = 0;
			Rec R;
			std::vector<GLine> Dests;
		};

		/** plan_boards: the lines split into the left board (L, UL) and the right board (U, UR, R); each board = the kit layout of its lines, scaled by K, centred on y = C0, shrunk (K 1.5 -> 1.2) until they fit between the legs. */
		bool PlanBoards(Kit& K, const std::vector<GLine>& Dests, double Span, double C0, bool Bilingual, double& Kscale, std::vector<Board>& Out)
		{
			std::vector<GLine> Left, Right;
			for (const GLine& D : Dests) (LeftSide(D.Arrow) ? Left : Right).push_back(D);
			std::vector<std::pair<std::string, std::vector<GLine>>> Groups;
			if (!Left.empty() && !Right.empty()) { Groups.emplace_back("left", Left); Groups.emplace_back("right", Right); }
			else Groups.emplace_back("single", !Left.empty() ? Left : Right);
			std::vector<Board> Recs;
			for (auto& G : Groups)
			{
				std::vector<DirLine> Lines;
				for (const GLine& D : G.second) Lines.push_back({ D.Name, D.Km, D.Arrow, D.Hi });
				Board B;
				B.Side = G.first; B.Dests = G.second;
				if (!K.LayoutDir(Lines, Bilingual, 0.0, B.R)) return false;
				B.Plate = K.MeshName(B.R.Frame);
				const size_t P = B.Plate.find("_Frame_");
				if (P != std::string::npos) B.Plate.replace(P, 7, "_Plate_");
				bool Have = false;
				for (const KitFrame& Pl : K.Plates) if (Pl.Mesh == B.Plate) { Have = true; break; }
				if (!Have) return false;
				Recs.push_back(std::move(B));
			}
			double Kk = Kscale, W = 0.0;
			std::vector<double> Cus;
			while (true)
			{
				if (Recs.size() == 2)
				{
					W = (Recs[0].R.W + Recs[1].R.W) * Kk + BOARD_GAP;
					Cus = { C0 - W / 2 + Recs[0].R.W * Kk / 2, C0 + W / 2 - Recs[1].R.W * Kk / 2 };
				}
				else { W = Recs[0].R.W * Kk; Cus = { C0 }; }
				if (std::fabs(C0) + W / 2 <= Span / 2 - EDGE_ROOM || Kk <= 1.2 + 1e-9) break;
				Kk = RoundN(Kk - 0.05, 3);
			}
			if (std::fabs(C0) + W / 2 > Span / 2 - EDGE_ROOM) return false;
			for (size_t I = 0; I < Recs.size(); ++I)
			{
				Recs[I].Cu = RoundN(Cus[I], 3); Recs[I].W = RoundN(Recs[I].R.W * Kk, 3); Recs[I].H = RoundN(Recs[I].R.H * Kk, 3);
			}
			Kscale = Kk;
			Out = std::move(Recs);
			return true;
		}

		struct Found
		{
			int J = 0; Arm A; int City = 0; double Dc = 0.0;
			std::vector<Chosen> Lines0;
			int SignIdx = -1;
			Gantry::Spot Spot;
			std::vector<GLine> Lines;
			double Score = 0.0, Width = 0.0, Jsz = 0.0;
			bool Dual = false;
			std::string Ref;
		};

		using Row = std::array<double, 7>;
		struct Instances
		{
			std::vector<std::pair<std::string, std::vector<Row>>> Meshes;
			std::unordered_map<std::string, size_t> At;
			void Add(const std::string& Mesh, const Row& R)
			{
				auto It = At.find(Mesh);
				if (It == At.end()) { It = At.emplace(Mesh, Meshes.size()).first; Meshes.emplace_back(Mesh, std::vector<Row>()); }
				Meshes[It->second].second.push_back(R);
			}
		};

		Row MakeRow(double Yaw, double X, double Y, double Z, double Sx = 1.0, double Sy = 1.0, double Sz = 1.0)
		{
			return { RoundN(X, 3), RoundN(Y, 3), RoundN(Z, 3), RoundN(Yaw, 2), RoundN(Sx, 4), RoundN(Sy, 4), RoundN(Sz, 4) };
		}

		JValue DestJson(const GLine& L)
		{
			JValue D = JValue::Object();
			D.Add("name", JValue::Text(L.Name));
			D.Add("name_hi", L.HaveNameHi ? JValue::Text(L.NameHi) : JValue());
			D.Add("hi", L.Hi.empty() ? JValue() : JValue::Text(L.Hi));
			D.Add("km", JValue::Int(L.Km)); D.Add("arrow", JValue::Text(L.Arrow)); D.Add("imp", JValue::Int(L.Imp));
			D.Add("km_route", JValue::Dbl(L.KmRoute)); D.Add("capped", JValue::Bool(L.Capped)); D.Add("place", JValue::Int(L.Place));
			JValue Ex = JValue::Array(); Ex.Push(JValue::Int(L.ExitUid)); Ex.Push(JValue::Int(L.ExitSide));
			D.Add("exit", std::move(Ex));
			return D;
		}

		std::string LineText(const GLine& L) { return L.Name + " " + std::to_string(L.Km) + " km"; }
	}

	bool RunGantries(const GantryOptions& Go, GantryResult& Res, const LogFn& LogIn)
	{
		const auto T0 = std::chrono::steady_clock::now();
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});
		auto Fail = [&](const std::string& E) { Res.Error = E; Log("ERROR: " + E); return false; };
		Options Opt = Go.Base;
		Opt.MatchRefs = false;                         // the gantry stage reads the refs of the network (and inherits them), it does not match them against OSM
		const std::string Out = Opt.OutDir;
		if (Out.empty()) return Fail("no output folder");
		if (!(Go.Spacing > 0.0) || !(Go.K > 0.0) || !(Go.Radius > 0.0) || !(Go.RadiusOther > 0.0) || Go.Max < 0 || Go.PerCity < 0 || Go.PerJunction < 0) return Fail("invalid option: spacing, scale, radii must be above 0, counts not negative");
		{
			std::error_code Ec;
			std::filesystem::create_directories(Path8(Out), Ec);
			if (!std::filesystem::is_directory(Path8(Out), Ec)) return Fail("cannot make the output folder " + Out);
		}
		std::string Err;
		Context C;
		if (!Prepare(Opt, C, Log, Err)) return Fail(Err);
		Kit K;
		if (!K.Load(Opt.KitDir, Err)) return Fail(Err);
		const std::string ManifestFile = !Go.ManifestFile.empty() ? Go.ManifestFile : Out + "/signs_manifest.json";
		JValue Manifest;
		{
			std::string Text;
			if (!ReadFile(ManifestFile, Text)) return Fail("cannot read " + ManifestFile);
			if (!ParseJson(Text.data(), Text.size(), Manifest, Err)) return Fail(ManifestFile + ": " + Err);
		}
		const JValue* SignsV = Manifest.Get("signs");
		if (!SignsV || SignsV->K != JValue::Kind::Arr) return Fail(ManifestFile + ": no signs list");
		const Net& N = C.N;
		const Region& Rg = C.Rg;
		std::vector<Att>& At = C.At;
		const std::vector<Place>& Cand = C.Cand;
		// Hindi words: those the sign kit has a mesh for, then the ones of the cache (new: built into the gantry kit)
		JValue Cache = JValue::Object();
		{
			const std::string CachePath = !Opt.HindiCacheFile.empty() ? Opt.HindiCacheFile : Out + "/hindi_cache.json";
			std::string Text, E;
			JValue V;
			if (ReadFile(CachePath, Text) && ParseJson(Text.data(), Text.size(), V, E) && V.K == JValue::Kind::Obj) Cache = std::move(V);
		}
		const std::unordered_set<std::string> KitWords = K.WordKeys;
		for (Att& A : At)
		{
			const Place& P = Cand[static_cast<size_t>(A.Pi)];
			A.HiKey.clear();
			if (P.Hi.empty()) continue;
			const std::string Key = HindiKey(P.Name, P.Hi);
			const JValue* W = Cache.Get(Key.c_str());
			if (KitWords.count(Key)) A.HiKey = Key;
			else if (W) { KitWord Kw; if (KitWordFromCache(Key, *W, Kw)) { K.Words[Key] = Kw; A.HiKey = Key; } }
		}
		Planner Pn(C.N, At, Cand);
		Pn.Build();
		Pn.MinMain = 1;
		Pn.MaxTurnDeg = Opt.MaxTurnDeg;
		RoadGraphIndex Graph;
		bool HaveGraph = false;
		if (!Opt.GraphFile.empty())
		{
			std::string GErr;
			if (Graph.Load(Opt.GraphFile, GErr)) HaveGraph = true;
			else Log("WARNING: " + GErr);
		}
		std::vector<Gantry::SignPos> SignPositions;
		std::map<std::pair<int, int64_t>, int> SideOfRoad;                // (junction, road uid) -> the roadside direction board of that approach
		for (size_t I = 0; I < SignsV->A.size(); ++I)
		{
			const JValue& S = SignsV->A[I];
			SignPositions.push_back({ S.Num("x", 0.0), S.Num("y", 0.0), S.Str("type") != "route" ? S.Num("w", 1.0) * 0.5 : 0.4 });
			if (S.Str("type") == "dir") SideOfRoad[{ ToInt(S.Num("junction", -1.0)), ToInt64(S.Num("road", -1.0)) }] = static_cast<int>(I);
		}
		Gantry::Placer Gp(N, C.G, SignPositions, C.W);
		Gp.Spacing = Go.Spacing;
		Gp.BetweenR = Go.BetweenR > 0.0 ? Go.BetweenR : -1.0;
		std::vector<std::array<double, 2>> Bxy;                          // building centres (legs keep 7 m from them)
		bool HaveBxy = false;
		if (!Go.NoBuildings && !Go.VillagesFile.empty())
		{
			std::string Text, E;
			JValue V;
			std::error_code Ec;
			if (std::filesystem::exists(Path8(Go.VillagesFile), Ec) && ReadFile(Go.VillagesFile, Text) && ParseJson(Text.data(), Text.size(), V, E) && V.K == JValue::Kind::Obj)
			{
				for (const auto& M : V.O)
				{
					if (M.second.K == JValue::Kind::Mat) { for (size_t R = 0; R < M.second.Size(); ++R) Bxy.push_back({ M.second.V[R * static_cast<size_t>(M.second.Stride)], M.second.V[R * static_cast<size_t>(M.second.Stride) + 1] }); }
					else if (M.second.K == JValue::Kind::Arr) { for (const JValue& Row : M.second.A) if (Row.K == JValue::Kind::Nums && Row.V.size() >= 2) Bxy.push_back({ Row.V[0], Row.V[1] }); }
				}
				Gp.SetObstacles(Bxy, BUILDING_CLEAR);
				HaveBxy = true;
				Log("buildings: " + std::to_string(Bxy.size()) + " (legs keep " + Sprintf1("%.0f", BUILDING_CLEAR) + " m from their centres)");
			}
		}
		const double KmF = Rg.H / 1000.0 * Rg.KmScale;
		struct City { std::string Name; double X, Y; bool Core; };
		std::vector<City> Cities;
		for (const Place& P : C.Places)
		{
			const std::string F = Fold(P.Name);
			if (P.Importance == 1 && Rg.Inside(P.X, P.Y, 200.0) && (InList(CORE_CITIES, 8, F) || InList(OTHER_CITIES, 11, F))) Cities.push_back({ P.Name, P.X, P.Y, InList(CORE_CITIES, 8, F) });
		}
		{
			std::string Core;
			int NCore = 0;
			for (const City& Ct : Cities) if (Ct.Core) { Core += (Core.empty() ? "" : ", ") + Ct.Name; ++NCore; }
			Log("gantry cities: " + std::to_string(Cities.size()) + " (" + std::to_string(NCore) + " core: " + Core + ")");
		}
		FailCounter Stats;
		std::vector<Found> Cands;
		std::vector<float> Via;
		// candidates: the planned approaches on NH / SH of every junction near a city
		for (int J = 0; J < static_cast<int>(N.J.size()); ++J)
		{
			const Junction& Jn = N.J[static_cast<size_t>(J)];
			int NearCity = -1;
			double NearRatio = 0.0, NearD = 0.0;
			for (size_t Ci = 0; Ci < Cities.size(); ++Ci)
			{
				const double D = std::hypot(Jn.X - Cities[Ci].X, Jn.Y - Cities[Ci].Y);
				const double Ratio = D / (Cities[Ci].Core ? Go.Radius : Go.RadiusOther);
				if (NearCity < 0 || Ratio < NearRatio) { NearCity = static_cast<int>(Ci); NearRatio = Ratio; NearD = D; }
			}
			if (NearCity < 0 || !(NearRatio <= 1.0)) continue;
			const std::vector<Arm>& Arms = Jn.Arms;
			int N2 = 0, N1 = 0;
			for (const Arm& A : Arms) { const int Cl = N.Roads[static_cast<size_t>(A.Idx)].Cls; if (Cl <= 2) ++N2; if (Cl <= 1) ++N1; }
			if (Arms.size() < 3 || N2 == 0) continue;
			if (N1 == 0 && N2 < 3) continue;
			Pn.JunctionMatrix(J, Via);
			for (int Ia = 0; Ia < static_cast<int>(Arms.size()); ++Ia)
			{
				const Arm& A = Arms[static_cast<size_t>(Ia)];
				if (N.Roads[static_cast<size_t>(A.Idx)].Cls > 1) continue;
				if (!ArmOk(N, J, A)) { Stats.Add("junction arm far from its road end"); continue; }
				std::vector<Chosen> Lines = Pn.Plan(J, Ia, Via);
				Stats.Add("approaches considered");
				if (HaveGraph && !Lines.empty())
				{
					Lines.erase(std::remove_if(Lines.begin(), Lines.end(), [&](const Chosen& Ch) { return !GraphMovementOk(Graph, N, Jn, A, Ch.Exit, Ch.Arrow); }), Lines.end());
					std::set<std::pair<int, int>> Ex;
					for (const Chosen& Ch : Lines) Ex.insert({ Ch.Exit.Idx, Ch.Exit.Side });
					if (Ex.size() < 2) Lines.clear();
				}
				if (Lines.empty()) { Stats.Add("no plan"); continue; }
				Found F;
				F.J = J; F.A = A; F.City = NearCity; F.Dc = NearD; F.Lines0 = std::move(Lines);
				const auto It = SideOfRoad.find({ J, A.Uid });
				F.SignIdx = It == SideOfRoad.end() ? -1 : It->second;
				Cands.push_back(std::move(F));
			}
		}
		{
			int WithBoard = 0;
			for (const Found& F : Cands) if (F.SignIdx >= 0) ++WithBoard;
			Log("junction approaches near a city with a plan: " + std::to_string(Cands.size()) + " (" + std::to_string(WithBoard) + " have a roadside board)");
		}
		const Gantry::EndIndex Ends(N);
		std::vector<Found> Found_;
		for (size_t Ki = 0; Ki < Cands.size(); ++Ki)
		{
			Found& F = Cands[Ki];
			const Junction& Jn = N.J[static_cast<size_t>(F.J)];
			const Chain Ch = Gantry::BuildChain(N, Ends, F.J, F.A, 420.0);
			if (Ch.P.empty()) { Stats.Add("no chain"); continue; }
			const Gantry::XYChain G(Ch);
			Gp.Fail = FailCounter(); Gp.Placed.clear();
			Gantry::Spot Sp;
			if (!Gp.Search(G, Sp))
			{
				std::vector<std::pair<std::string, long long>> Top = Gp.Fail.Items;
				std::stable_sort(Top.begin(), Top.end(), [](const auto& A, const auto& B) { return A.second > B.second; });         // Counter.most_common: by count, ties in insertion order
				Stats.Add("no spot: " + (Top.empty() ? std::string("none") : Top[0].first));
				continue;
			}
			std::vector<GLine> Ls;
			for (const Chosen& D : F.Lines0)
			{
				double Gm = Sp.Before + D.Dist;
				const Place& Pp = Cand[static_cast<size_t>(At[static_cast<size_t>(D.Pi)].Pi)];
				const double Straight = std::hypot(Pp.X - Sp.X, Pp.Y - Sp.Y);
				const bool Capped = Gm > DETOUR_CAP * Straight && Straight > 20.0;
				if (Capped) Gm = DETOUR_CAP * Straight;
				const double Km = Gm * KmF;
				if (Km < MIN_LINE_KM) continue;
				GLine L;
				L.Name = D.Name; L.NameHi = Pp.Hi; L.HaveNameHi = !Pp.Hi.empty(); L.Hi = At[static_cast<size_t>(D.Pi)].HiKey;
				L.Km = std::max(1, static_cast<int>(std::nearbyint(Km))); L.Arrow = D.Arrow; L.Imp = D.Imp;
				L.KmRoute = RoundN((Sp.Before + D.Dist) * KmF, 1); L.Capped = Capped; L.Place = Pp.Id;
				L.ExitUid = N.Roads[static_cast<size_t>(D.Exit.Idx)].Uid; L.ExitSide = D.Exit.Side;
				Ls.push_back(std::move(L));
			}
			std::set<std::pair<int64_t, int>> Exits;
			for (const GLine& L : Ls) Exits.insert({ L.ExitUid, L.ExitSide });
			if (Exits.size() < 2) { Stats.Add("fewer than two exits at the gantry"); continue; }
			if (F.SignIdx >= 0)
			{
				const JValue* Dests = SignsV->A[static_cast<size_t>(F.SignIdx)].Get("dests");
				bool Same = Dests && Dests->A.size() == Ls.size();
				if (Same) for (size_t I = 0; I < Ls.size(); ++I) if (Dests->A[I].Str("name") != Ls[I].Name || Dests->A[I].Str("arrow") != Ls[I].Arrow) Same = false;
				Stats.Add(Same ? "lines equal to the roadside board" : "lines differ from the roadside board");
			}
			const Road& Rd = N.Roads[static_cast<size_t>(Sp.Uid >= 0 ? N.RoadOfUid(Sp.Uid) : 0)];
			F.Spot = Sp; F.Lines = std::move(Ls);
			F.Width = Rd.Width; F.Dual = Rd.Width >= 10.0; F.Jsz = Gantry::JunctionSize(N, F.J);
			int Imp1 = 0;
			for (const GLine& L : F.Lines) if (L.Imp == 1) ++Imp1;
			F.Score = 2.0 * Imp1 + 0.5 * static_cast<double>(F.Lines.size()) + F.Jsz + 0.12 * std::min(Jn.R, 25.0) + (F.Dual ? 1.5 : 0.0) + (Cities[static_cast<size_t>(F.City)].Core ? 3.0 : 0.0) - 0.004 * F.Dc;
			F.Ref = N.Roads[static_cast<size_t>(F.A.Idx)].Ref;
			Found_.push_back(F);
			if ((Ki + 1) % 100 == 0) Log("  " + std::to_string(Ki + 1) + " / " + std::to_string(Cands.size()) + " candidates searched, " + std::to_string(Found_.size()) + " with a spot");
		}
		Log("candidates with a valid gantry spot: " + std::to_string(Found_.size()) + " of " + std::to_string(Cands.size()));
		std::stable_sort(Found_.begin(), Found_.end(), [](const Found& A, const Found& B) { return -A.Score < -B.Score; });
		// selection
		std::vector<const Found*> Chosen_;
		std::map<std::string, int> PerCity;
		for (const Found& F : Found_)
		{
			if (static_cast<int>(Chosen_.size()) >= Go.Max) break;
			const City& Ct = Cities[static_cast<size_t>(F.City)];
			const int Cap = Ct.Core ? Go.PerCity : 1;
			if (PerCity[Ct.Name] >= Cap) continue;
			bool Near = false;
			for (const Found* G2 : Chosen_) if (std::hypot(F.Spot.X - G2->Spot.X, F.Spot.Y - G2->Spot.Y) < Go.Spacing) { Near = true; break; }
			if (Near) continue;
			int SameJ = 0;
			for (const Found* G2 : Chosen_) if (G2->J == F.J) ++SameJ;
			if (SameJ >= Go.PerJunction) continue;
			Chosen_.push_back(&F);
			++PerCity[Ct.Name];
		}
		Log("chosen: " + std::to_string(Chosen_.size()) + " gantries in " + std::to_string(PerCity.size()) + " cities");
		// the gantries: boards, legs, instances
		std::string GkText;
		double LegH0 = LEG_H0;
		if (ReadFile(Go.GantryKitDir + "/gantry_kit_manifest.json", GkText)) { JValue Gk; std::string E; if (ParseJson(GkText.data(), GkText.size(), Gk, E)) LegH0 = Gk.Num("leg_h0", LEG_H0); }
		JValue Gantries = JValue::Array();
		Instances Inst;
		struct Used { std::string Key; };
		std::set<std::string> UsedNew;
		std::set<double> Spans;
		std::map<std::string, int> CityCount;
		int Count = 0;
		for (const Found* Fp : Chosen_)
		{
			const Found& F = *Fp;
			const Gantry::Spot& Sp = F.Spot;
			int NHi = 0;
			for (const GLine& L : F.Lines) if (!L.Hi.empty()) ++NHi;
			bool Bil = NHi >= std::max(1, static_cast<int>(std::ceil(0.5 * static_cast<double>(F.Lines.size()))));
			const double C0 = F.Dual ? -F.Width / 4.0 : 0.0;
			double Kscale = Go.K;
			std::vector<Board> Boards;
			bool Ok = PlanBoards(K, F.Lines, Sp.S, C0, Bil, Kscale, Boards);
			if (!Ok && Bil) { Kscale = Go.K; Ok = PlanBoards(K, F.Lines, Sp.S, C0, false, Kscale, Boards); Bil = false; }
			if (!Ok) { Stats.Add("boards do not fit"); continue; }
			// legs: the ground at each leg centre
			const double Lx[2] = { Sp.PL[0], Sp.PR[0] }, Ly[2] = { Sp.PL[1], Sp.PR[1] };
			double Lz[2];
			for (int I = 0; I < 2; ++I) Lz[I] = C.G.At(Lx[I], Ly[I]);
			// instance rows (gantry_instances)
			const double Th = Sp.Yaw * (3.14159265358979323846 / 180.0);
			const double Cs = std::cos(Th), Sn = std::sin(Th);
			double Hmax = Boards[0].H;
			for (const Board& B : Boards) Hmax = std::max(Hmax, B.H);
			const double ZBt = Sp.Z + Gantry::BOARD_BOTTOM + Hmax;
			const double ZBc = ZBt + Gantry::HANG;
			size_t Rows = 0;
			for (int I = 0; I < 2; ++I) { const double Top = ZBc + LEG_TOP; Inst.Add(MESH_LEG, MakeRow(Sp.Yaw, Lx[I], Ly[I], Lz[I], 1.0, 1.0, (Top - Lz[I]) / LegH0)); ++Rows; }
			Inst.Add(TrussMesh(Sp.S), MakeRow(Sp.Yaw, Sp.X, Sp.Y, ZBc)); ++Rows;
			const double Xp = BACK_X - 0.085 * Kscale;
			for (const Board& B : Boards)
			{
				const double Zp = ZBt - B.H;
				const double Px = Sp.X + Xp * Cs + B.Cu * Sn, Py = Sp.Y + Xp * Sn - B.Cu * Cs;
				Inst.Add(B.Plate, MakeRow(Sp.Yaw, Px, Py, Zp, Kscale, Kscale, Kscale)); ++Rows;
				for (const Part& P : B.R.Parts)
				{
					const double U = P.U * Kscale, V = (P.V - B.R.Bottom) * Kscale;
					Inst.Add(K.MeshName(P.Mesh), MakeRow(Sp.Yaw, Px + K.Off * Kscale * Cs + U * Sn, Py + K.Off * Kscale * Sn - U * Cs, Zp + V, P.S * Kscale, P.S * Kscale, P.S * Kscale)); ++Rows;
				}
				std::vector<double> Ys;
				if (B.W <= 5.2) Ys = { B.Cu - B.W / 2 + CLAMP_INSET, B.Cu + B.W / 2 - CLAMP_INSET };
				else Ys = { B.Cu - B.W / 2 + CLAMP_INSET, B.Cu, B.Cu + B.W / 2 - CLAMP_INSET };
				for (const double Yc : Ys) { Inst.Add(MESH_CLAMP, MakeRow(Sp.Yaw, Sp.X + Yc * Sn, Sp.Y - Yc * Cs, ZBc)); ++Rows; }
			}
			char Id[16];
			std::snprintf(Id, sizeof(Id), "G%04d", static_cast<int>(Gantries.A.size()) + 1);
			JValue G = JValue::Object();
			G.Add("id", JValue::Text(Id)); G.Add("type", JValue::Text("gantry"));
			G.Add("x", JValue::Dbl(RoundN(Sp.X, 2))); G.Add("y", JValue::Dbl(RoundN(Sp.Y, 2))); G.Add("z", JValue::Dbl(RoundN(Sp.Z, 2))); G.Add("yaw_deg", JValue::Dbl(RoundN(Sp.Yaw, 2)));
			G.Add("span", JValue::Dbl(Sp.S)); G.Add("road", JValue::Int(Sp.Uid)); G.Add("approach_road", JValue::Int(F.A.Uid)); G.Add("ref", JValue::Text(F.Ref));
			G.Add("junction", JValue::Int(F.J)); G.Add("before_m", JValue::Dbl(RoundN(Sp.Before, 1))); G.Add("road_width", JValue::Dbl(F.Width)); G.Add("dual", JValue::Bool(F.Dual));
			G.Add("board_centre", JValue::Dbl(RoundN(C0, 2))); G.Add("board_scale", JValue::Dbl(Kscale)); G.Add("bilingual", JValue::Bool(Bil));
			G.Add("clear_m", JValue::Dbl(Gantry::BOARD_BOTTOM)); G.Add("clear_road_m", JValue::Dbl(RoundN(Gantry::BOARD_BOTTOM - Gantry::ROAD_SINK, 2)));
			G.Add("height_m", JValue::Dbl(RoundN(Gantry::BOARD_BOTTOM + Hmax + Gantry::HANG + Gantry::TRUSS_H + 0.07, 2)));
			G.Add("truss", JValue::Text(TrussMesh(Sp.S))); G.Add("truss_z", JValue::Dbl(RoundN(Sp.Z + Gantry::BOARD_BOTTOM + Hmax + Gantry::HANG, 3)));
			JValue Legs = JValue::Array();
			for (int I = 0; I < 2; ++I) { JValue L = JValue::Array(); L.Push(JValue::Dbl(RoundN(Lx[I], 3))); L.Push(JValue::Dbl(RoundN(Ly[I], 3))); L.Push(JValue::Dbl(RoundN(Lz[I], 3))); Legs.Push(std::move(L)); }
			G.Add("legs", std::move(Legs));
			G.Add("z_road", JValue::Dbl(RoundN(Sp.ZRoad, 2))); G.Add("turn_deg", JValue::Dbl(RoundN(Sp.Turn, 1)));
			const City& Ct = Cities[static_cast<size_t>(F.City)];
			G.Add("city", JValue::Text(Ct.Name)); G.Add("city_dist_m", JValue::Int(static_cast<long long>(std::nearbyint(F.Dc)))); G.Add("score", JValue::Dbl(RoundN(F.Score, 2)));
			if (F.SignIdx >= 0)
			{
				const JValue& S = SignsV->A[static_cast<size_t>(F.SignIdx)];
				G.Add("repeats", JValue::Text(S.Str("id")));
				const JValue* Ln = S.Get("lines");
				G.Add("repeats_lines", Ln ? *Ln : JValue());
			}
			else { G.Add("repeats", JValue()); G.Add("repeats_lines", JValue()); }
			JValue Lines = JValue::Array();
			for (const Board& B : Boards) for (const GLine& L : B.Dests) Lines.Push(JValue::Text(LineText(L)));
			G.Add("lines", std::move(Lines));
			JValue Dests = JValue::Array();
			for (const GLine& L : F.Lines) Dests.Push(DestJson(L));
			G.Add("dests", std::move(Dests));
			JValue Bj = JValue::Array();
			for (const Board& B : Boards)
			{
				JValue O = JValue::Object();
				O.Add("side", JValue::Text(B.Side)); O.Add("cu", JValue::Dbl(B.Cu)); O.Add("w", JValue::Dbl(B.W)); O.Add("h", JValue::Dbl(B.H)); O.Add("plate", JValue::Text(B.Plate));
				JValue Bl = JValue::Array();
				for (const GLine& L : B.Dests) Bl.Push(JValue::Text(LineText(L)));
				O.Add("lines", std::move(Bl));
				Bj.Push(std::move(O));
			}
			G.Add("boards", std::move(Bj));
			G.Add("instances", JValue::Int(static_cast<long long>(Rows)));
			Gantries.Push(std::move(G));
			Spans.insert(Sp.S);
			++CityCount[Ct.Name];
			for (const GLine& L : F.Lines) if (!L.Hi.empty() && !KitWords.count(L.Hi)) UsedNew.insert(L.Hi);
			++Count;
		}
		Res.Gantries = Count;
		long long TotalRows = 0;
		for (const auto& M : Inst.Meshes) TotalRows += static_cast<long long>(M.second.size());
		Res.Instances = TotalRows;
		Res.Candidates = static_cast<int>(Cands.size()); Res.WithSpot = static_cast<int>(Found_.size());
		std::vector<std::string> Missing;
		for (const auto& M : Inst.Meshes)
		{
			std::error_code Ec;
			const bool InGantryKit = M.first.compare(0, 12, "SM_HTS_Gantr") == 0;
			const std::string Dir = InGantryKit ? Go.GantryKitDir : Opt.KitDir;
			const bool InNewWords = UsedNew.count(M.first.size() > 19 ? M.first.substr(19) : std::string()) > 0 && M.first.compare(0, 19, "SM_HTS_SignWord_hi_") == 0;
			if (!std::filesystem::exists(Path8(Dir + "/" + M.first + ".fbx"), Ec) && !InNewWords) Missing.push_back(M.first);
		}
		Res.MissingMeshes = Missing;
		if (!Missing.empty()) Log("WARNING: " + std::to_string(Missing.size()) + " meshes used by the gantries have no FBX in the kits (first: " + Missing[0] + ")");
		// files
		std::vector<std::string> WriteErrors;
		auto Put = [&](const char* Name, const std::string& Text) { if (!WriteFile(Out + "/" + Name, Text)) WriteErrors.push_back(Name); };
		{
			JValue M = JValue::Object();
			M.Add("region", JValue::Text(Opt.Region));
			char When[48];
			{
				const std::time_t Now = std::time(nullptr);
				std::tm Tm;
#ifdef _WIN32
				localtime_s(&Tm, &Now);
#else
				localtime_r(&Now, &Tm);
#endif
				std::strftime(When, sizeof(When), "%Y-%m-%d %H:%M", &Tm);
			}
			M.Add("generated", JValue::Text(When)); M.Add("net", JValue::Text(Opt.NetFile)); M.Add("ground", JValue::Text(Opt.GroundFile));
			M.Add("kit", JValue::Text("SignKit")); M.Add("gantry_kit", JValue::Text("GantryKit")); M.Add("count", JValue::Int(Count));
			M.Add("gantries", std::move(Gantries));
			std::string Txt;
			Serialize(M, Txt, true);
			Put("gantry_manifest.json", Txt);
			// the acceptance tests of the result, on the network of now
			AuditReport Rep;
			AuditGantriesDoc(C, Pn, Manifest, M, HaveBxy ? &Bxy : nullptr, Go.BetweenR, Go.Spacing, Rep);
			Put("gantry_audit.json", AuditJson(Rep));
			Log("--- acceptance tests of the gantries");
			Log(AuditTable(Rep));
			Res.AuditFailed = Rep.Failed(); Res.AuditCritical = Rep.CriticalFailed();
		}
		{
			std::string Txt = "{";
			bool First = true;
			for (const auto& M : Inst.Meshes)
			{
				if (!First) Txt += ", ";
				First = false;
				AppendString(Txt, M.first); Txt += ": [";
				for (size_t I = 0; I < M.second.size(); ++I)
				{
					if (I) Txt += ", ";
					Txt.push_back('[');
					for (int J = 0; J < 7; ++J) { if (J) Txt += ", "; AppendDouble(Txt, M.second[I][static_cast<size_t>(J)]); }
					Txt.push_back(']');
				}
				Txt.push_back(']');
			}
			Txt.push_back('}');
			Put("gantry_instances.json", Txt);
		}
		{
			JValue W = JValue::Object();
			for (const std::string& Key : UsedNew) if (const JValue* V = Cache.Get(Key.c_str())) W.O.emplace_back(Key, *V);
			std::string Txt;
			Serialize(W, Txt, false);
			Put("gantry_hindi_words.json", Txt);
		}
		{
			JValue S = JValue::Object();
			JValue Sp = JValue::Array();
			for (const double V : Spans) Sp.Push(JValue::Dbl(V));
			S.Add("spans", std::move(Sp)); S.Add("truss_h", JValue::Dbl(Gantry::TRUSS_H)); S.Add("hang", JValue::Dbl(Gantry::HANG)); S.Add("leg_sink", JValue::Dbl(Gantry::LEG_SINK));
			S.Add("leg_h0", JValue::Dbl(LEG_H0)); S.Add("leg_top", JValue::Dbl(RoundN(LEG_TOP, 3))); S.Add("back_x", JValue::Dbl(BACK_X)); S.Add("clamp_inset", JValue::Dbl(CLAMP_INSET));
			std::string Txt;
			Serialize(S, Txt, true);
			Put("gantry_kit_spec.json", Txt);
		}
		Res.Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		{
			JValue R = JValue::Object();
			R.Add("region", JValue::Text(Opt.Region)); R.Add("gantries", JValue::Int(Count)); R.Add("hindi_words_new", JValue::Int(static_cast<long long>(UsedNew.size())));
			JValue Cc = JValue::Object();
			for (const auto& It : CityCount) Cc.Add(It.first.c_str(), JValue::Int(It.second));
			R.Add("cities", std::move(Cc));
			JValue Sp = JValue::Array();
			for (const double V : Spans) Sp.Push(JValue::Dbl(V));
			R.Add("spans", std::move(Sp)); R.Add("instances", JValue::Int(TotalRows)); R.Add("meshes", JValue::Int(static_cast<long long>(Inst.Meshes.size())));
			R.Add("candidates_with_spot", JValue::Int(static_cast<long long>(Found_.size())));
			JValue St = JValue::Object();
			for (const auto& It : Stats.Items) St.Add(It.first.c_str(), JValue::Int(It.second));
			R.Add("stats", std::move(St));
			R.Add("meshes_without_fbx", JValue::Array());
			for (const std::string& M : Missing) R.O.back().second.Push(JValue::Text(M));
			R.Add("seconds", JValue::Int(static_cast<long long>(std::llround(Res.Seconds))));
			std::string Txt;
			Serialize(R, Txt, false);
			Put("gantry_report.json", Txt);
			Log(Txt);
		}
		if (!WriteErrors.empty())
		{
			std::string L;
			for (const std::string& Nm : WriteErrors) L += (L.empty() ? "" : ", ") + Nm;
			return Fail("cannot write " + L + " into " + Out);
		}
		return true;
	}
}
