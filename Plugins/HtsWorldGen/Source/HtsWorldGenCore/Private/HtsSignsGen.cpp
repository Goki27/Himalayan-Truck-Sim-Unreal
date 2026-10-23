#ifdef _MSC_VER
#pragma float_control(precise, on)
#pragma fp_contract(off)
#endif

// The sign stage: destinations of a junction, direction boards, town boards, route shields and the output files. C++ port of the second half of Tools/roads/gen_sign_manifest.py (the reference).

#include "HtsSigns.h"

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
#include <limits>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace HtsSigns
{
	namespace
	{

		// ================================================================================ output records
		struct SignOut
		{
			std::string Type;
			double X = 0, Y = 0, Z = 0, Yaw = 0;       // rounded like the reference writes them
			Rec R;
			JValue Rest;                                // the type specific members, in the order of the reference
		};

		std::string FindGenerated(const std::string& GenDir, const std::string& Region, const std::string& Suffix)
		{
			std::vector<std::string> Dirs;
			if (!GenDir.empty())
			{
				Dirs.push_back(GenDir + "/" + Region);
				if (Region.compare(0, 6, "kumaon") == 0) Dirs.push_back(GenDir);
			}
			for (const std::string& D : Dirs)
			{
				std::error_code Ec;
				if (!std::filesystem::is_directory(Path8(D), Ec)) continue;
				std::vector<std::string> Hits;
				for (const auto& De : std::filesystem::directory_iterator(Path8(D), Ec))
				{
					const std::string Fn = Utf8Of(De.path().filename());
					if (Fn.size() >= Suffix.size() && Fn.compare(Fn.size() - Suffix.size(), Suffix.size(), Suffix) == 0) Hits.push_back(Utf8Of(De.path()));
				}
				std::sort(Hits.begin(), Hits.end());
				if (!Hits.empty()) return Hits[0];
			}
			return std::string();
		}

		bool EnsureDir(const std::string& D) { std::error_code Ec; std::filesystem::create_directories(Path8(D), Ec); return std::filesystem::is_directory(Path8(D), Ec); }

		std::string Dirname(const std::string& P)
		{
			const size_t S = P.find_last_of("/\\");
			return S == std::string::npos ? std::string(".") : P.substr(0, S);
		}

		JValue StrArray(const std::vector<std::string>& V) { JValue A = JValue::Array(); for (const std::string& S : V) A.Push(JValue::Text(S)); return A; }

		void RowText(const std::array<double, 7>& V, std::string& Out)
		{
			Out.push_back('[');
			for (int I = 0; I < 7; ++I) { if (I) Out += ", "; AppendDouble(Out, V[static_cast<size_t>(I)]); }
			Out.push_back(']');
		}
	}

	// ================================================================================ the inputs
	bool Prepare(const Options& Opt, Context& C, const LogFn& Log, std::string& Err)
	{
		if (!LoadRegion(Opt, C.Rg, Err)) return false;
		const std::string OvFile = !Opt.OverridesFile.empty() ? Opt.OverridesFile : (Opt.RegionsJson.empty() ? std::string() : Dirname(Opt.RegionsJson) + "/" + Opt.Region + "/signs_overrides.json");
		{
			std::error_code Ec;
			if (!OvFile.empty() && std::filesystem::exists(Path8(OvFile), Ec)) { LoadOverrides(OvFile, C.Ov); Log("overrides: " + OvFile); }
		}
		if (!LoadPlaces(Opt, C.Rg, C.Ov, C.Places, Err)) return false;
		{
			int Cnt[5] = { 0, 0, 0, 0, 0 };
			for (const Place& P : C.Places) ++Cnt[std::min(std::max(P.Importance, 0), 4)];
			Log("places: " + std::to_string(C.Places.size()) + " with a Latin name inside the map, importance 1: " + std::to_string(Cnt[1]) + ", 2: " + std::to_string(Cnt[2]) + ", 3: " + std::to_string(Cnt[3]) + ", 4: " + std::to_string(Cnt[4]));
		}
		Net& N = C.N;
		if (!N.Load(Opt.NetFile, Err)) return false;
		N.BuildIndex();
		if (N.Clamped) Log("WARNING: " + std::to_string(N.Clamped) + " road widths / pad radii of the network were out of range (0-100 m, 0-300 m) and were set to the nearest allowed value");
		Log("network: " + std::to_string(N.Roads.size()) + " roads, " + std::to_string(N.J.size()) + " junctions, " + std::to_string(N.Free.size()) + " free ends");
		int Missing = 0;
		for (const Road& R : N.Roads) if (R.Cls <= 1 && R.Ref.empty()) ++Missing;
		if (Missing) MatchRefs(Opt, C.Rg, N, Log);
		int Miss0 = 0;
		const int Miss1 = N.InheritRefs(Miss0);
		Log("NH/SH pieces without a ref: " + std::to_string(Miss0) + " -> " + std::to_string(Miss1) + " after inheriting from neighbours");
		N.BridgeGaps(90.0, 2);
		Log("routing: " + std::to_string(N.NVirt) + " free road ends bridged (virtual edges, <= 90 m)");
		// places on the network; only importance <= 3 are destinations
		for (const Place& P : C.Places) if (P.Importance <= 3) C.Cand.push_back(P);
		Stamp St(N.Ax.size());
		C.At = AttachPlaces(N, St, C.Cand, 160.0);
		Log("places attached to the network: " + std::to_string(C.At.size()) + " of " + std::to_string(C.Cand.size()) + " (importance <= 3)");
		for (const Att& A : C.At) if (A.Delta <= 100.0) ++C.Near100;
		if (Opt.GroundFn) C.G.SetFunction(Opt.GroundFn);
		else if (!C.G.Load(Opt.GroundFile, Err)) return false;
		{
			const std::string Rv = !Opt.RiversFile.empty() ? Opt.RiversFile : FindGenerated(Opt.GeneratedDir, Opt.Region, "_rivers.json");
			const std::string Lk = !Opt.LakesFile.empty() ? Opt.LakesFile : FindGenerated(Opt.GeneratedDir, Opt.Region, "_lakes.json");
			if (!C.W.Load(Rv, Lk, Err)) return false;
			Log("water: " + (Rv.empty() ? std::string("no rivers file") : Rv) + " (" + std::to_string(C.W.RiverSegments()) + " segments), " + (Lk.empty() ? std::string("no lakes file") : Lk) + " (" + std::to_string(C.W.LakeCount()) + " lakes)");
		}
		return true;
	}

	// ================================================================================ the stage
	bool Run(const Options& Opt, Result& Res, const LogFn& LogIn)
	{
		const auto T0 = std::chrono::steady_clock::now();
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});
		auto Fail = [&](const std::string& E) { Res.Error = E; Log("ERROR: " + E); return false; };
		if (!(Opt.CellM > 0.0) || !std::isfinite(Opt.CellM)) return Fail("invalid option: CellM must be a number above 0");
		if (!(Opt.KmScale > 0.0) || !std::isfinite(Opt.KmScale)) return Fail("invalid option: KmScale must be a number above 0");
		if (!(Opt.MarkerNH >= 10.0) || !(Opt.MarkerSH >= 10.0) || !std::isfinite(Opt.MarkerNH) || !std::isfinite(Opt.MarkerSH)) return Fail("invalid option: the spacing of the route markers must be at least 10 m");
		if (Opt.MinMainExits < 0) return Fail("invalid option: MinMainExits must not be negative");
		if (!std::isfinite(Opt.MouthClear) || !std::isfinite(Opt.MaxTurnDeg)) return Fail("invalid option: MouthClear and MaxTurn must be numbers");
		std::vector<std::string> WriteErrors;                        // the files that could not be written: the run is not "done" then
		auto Put = [&](const char* Name, const std::string& Text) { if (!WriteFile(Opt.OutDir + "/" + Name, Text)) WriteErrors.push_back(Name); };
		if (!EnsureDir(Opt.OutDir)) return Fail("cannot make the output folder " + Opt.OutDir);       // before the work, not after it
		std::string Err;
		Context Ctx;
		if (!Prepare(Opt, Ctx, Log, Err)) return Fail(Err);
		Kit K;
		if (!K.Load(Opt.KitDir, Err)) return Fail(Err);
		const Region& Rg = Ctx.Rg;
		Net& N = Ctx.N;
		const std::vector<Place>& Cand = Ctx.Cand;
		std::vector<Att>& At = Ctx.At;
		const Ground& G = Ctx.G;
		const Water& W = Ctx.W;
		const int Near100 = Ctx.Near100;
		Stamp St(N.Ax.size());
		// Hindi words of every destination place
		JValue Cache = JValue::Object();
		std::vector<std::pair<std::string, std::string>> Texts;
		std::unordered_map<std::string, size_t> TextAt;
		std::vector<std::string> HindiOrder;
		if (Opt.Hindi)
		{
			for (const Att& A : At)
			{
				const Place& P = Cand[static_cast<size_t>(A.Pi)];
				if (P.Hi.empty()) continue;
				const std::string Key = HindiKey(P.Name, P.Hi);
				const std::string Nfc = NormalizeNFC(P.Hi);
				const auto It = TextAt.find(Key);
				if (It != TextAt.end()) Texts[It->second].second = Nfc;
				else { TextAt[Key] = Texts.size(); Texts.emplace_back(Key, Nfc); }
			}
			const std::string CachePath = !Opt.HindiCacheFile.empty() ? Opt.HindiCacheFile : Opt.OutDir + "/hindi_cache.json";
			EnsureDir(Dirname(CachePath));
			{
				std::string Text;
				if (ReadFile(CachePath, Text))
				{
					std::string E;
					if (!ParseJson(Text.data(), Text.size(), Cache, E) || Cache.K != JValue::Kind::Obj) { Cache = JValue::Object(); Log("WARNING: unreadable Hindi cache " + CachePath); }
				}
			}
			ShapeMissing(Texts, CachePath, Opt.ShapeScript, Cache, Log);
			int Have = 0;
			for (const auto& T : Texts)
			{
				const JValue* Wd = Cache.Get(T.first.c_str());
				if (!Wd) continue;
				++Have;
				HindiOrder.push_back(T.first);
				double Mn = kInf, Mx = -kInf;
				bool Any = false;
				auto Scan = [&](const JValue& L)
				{
					if (L.K != JValue::Kind::Mat) return;
					for (size_t I = 0; I < L.Size(); ++I) { const double X = L.V[I * static_cast<size_t>(L.Stride)]; Mn = std::min(Mn, X); Mx = std::max(Mx, X); Any = true; }
				};
				if (const JValue* Loops = Wd->Get("loops"))
				{
					if (Loops->K == JValue::Kind::Mat) Scan(*Loops);
					else for (const JValue& L : Loops->A) Scan(L);
				}
				KitWord Kw;
				Kw.Mesh = "SM_HTS_SignWord_hi_" + T.first;
				Kw.InkL = Any ? RoundN(Mn / 100.0, 4) : 0.0; Kw.InkR = Any ? RoundN(Mx / 100.0, 4) : 0.0;
				K.Words[T.first] = Kw;
			}
			Log("Hindi words shaped: " + std::to_string(Have) + " of " + std::to_string(Texts.size()));
		}
		for (Att& A : At)
		{
			const Place& P = Cand[static_cast<size_t>(A.Pi)];
			if (P.Hi.empty() || !Opt.Hindi) continue;
			const std::string Key = HindiKey(P.Name, P.Hi);
			if (K.Words.count(Key)) A.HiKey = Key;
		}
		Placer Pl(N, G, W);
		Pl.SetMouthClear(Opt.MouthClear);
		Planner Pn(N, At, Cand);
		Pn.Build();
		Pn.MinMain = Opt.MinMainExits;
		Pn.MaxTurnDeg = Opt.MaxTurnDeg;
		RoadGraphIndex Graph;                      // the lane graph of the run, when given: a line whose arm the graph does not let a vehicle enter (or turns the other way than the arrow) is dropped
		bool HaveGraph = false;
		if (!Opt.GraphFile.empty())
		{
			std::string GErr;
			if (Graph.Load(Opt.GraphFile, GErr)) { HaveGraph = true; Log("lane graph: " + std::to_string(Graph.JunctionCount()) + " junctions, " + std::to_string(Graph.ConnectorCount()) + " connectors"); }
			else Log("WARNING: " + GErr);
		}
		auto InBox = [&](double X, double Y) { return !Opt.HaveBBox || (Opt.BBox[0] <= X && X <= Opt.BBox[2] && Opt.BBox[1] <= Y && Y <= Opt.BBox[3]); };
		const double KmF = Rg.H / 1000.0 * Rg.KmScale;
		std::vector<SignOut> Signs;
		FailCounter Stats;
		JValue Unplaced = JValue::Array();

		// ---------------------------------------------------------------- direction boards
		Log("--- direction boards");
		struct Job { int J; Arm A; std::vector<Chosen> Lines; };
		std::vector<Job> Jobs;
		std::vector<float> Via;
		for (int J = 0; J < static_cast<int>(N.J.size()); ++J)
		{
			const Junction& Jn = N.J[static_cast<size_t>(J)];
			if (!InBox(Jn.X, Jn.Y)) continue;
			const std::vector<Arm>& Arms = Jn.Arms;
			if (Arms.size() < 3) continue;
			int N2 = 0, N1 = 0;
			for (const Arm& A : Arms) { const int C = N.Roads[static_cast<size_t>(A.Idx)].Cls; if (C <= 2) ++N2; if (C <= 1) ++N1; }
			if (N2 == 0) continue;
			if (N1 == 0 && N2 < 3) continue;                                 // an MDR needs company
			Pn.JunctionMatrix(J, Via);
			for (int Ia = 0; Ia < static_cast<int>(Arms.size()); ++Ia)
			{
				const Arm& A = Arms[static_cast<size_t>(Ia)];
				const int Cls = N.Roads[static_cast<size_t>(A.Idx)].Cls;
				if (Cls > 2 || (Cls == 2 && !(N1 > 0 || N2 >= 3))) continue;
				if (!ArmOk(N, J, A)) { Stats.Add("dir: junction arm far from its road end"); continue; }
				std::vector<Chosen> Lines = Pn.Plan(J, Ia, Via);
				Stats.Add("dir approaches considered");
				if (HaveGraph && !Lines.empty())
				{
					const size_t Before = Lines.size();
					Lines.erase(std::remove_if(Lines.begin(), Lines.end(), [&](const Chosen& Ch) { return !GraphMovementOk(Graph, N, Jn, A, Ch.Exit, Ch.Arrow); }), Lines.end());
					Stats.Add("dir lines dropped: the lane graph has no such movement", static_cast<long long>(Before - Lines.size()));
					std::vector<std::pair<int, int>> Ex;
					for (const Chosen& Ch : Lines) { const auto E = std::make_pair(Ch.Exit.Idx, Ch.Exit.Side); if (std::find(Ex.begin(), Ex.end(), E) == Ex.end()) Ex.push_back(E); }
					if (Ex.size() < 2) { Lines.clear(); Pn.Why = "the lane graph allows fewer than two of the exits"; }
				}
				if (!Lines.empty()) Jobs.push_back({ J, A, std::move(Lines) });
				else Stats.Add("dir no plan: " + Pn.Why);
			}
		}
		Log("junction approaches with a usable board: " + std::to_string(Jobs.size()));
		std::stable_sort(Jobs.begin(), Jobs.end(), [](const Job& A, const Job& B)
		{
			int Sa = 0, Sb = 0;
			for (const Chosen& C : A.Lines) Sa += C.Imp;
			for (const Chosen& C : B.Lines) Sb += C.Imp;
			return Sa < Sb || (Sa == Sb && -static_cast<int>(A.Lines.size()) < -static_cast<int>(B.Lines.size()));
		});
		struct Placed { double X, Y, Yaw; };
		std::vector<Placed> DirPlaced;
		std::map<std::pair<long long, long long>, int> CellCount;
		const std::function<bool(const Spot&)> DirOk = [&](const Spot& Sp) -> bool
		{
			const auto Key = std::make_pair(static_cast<long long>(FloorDiv(Sp.X, 500.0)), static_cast<long long>(FloorDiv(Sp.Y, 500.0)));
			const auto It = CellCount.find(Key);
			if (It != CellCount.end() && It->second >= DIR_CELL_MAX) return false;
			for (const Placed& P : DirPlaced)
				if (std::hypot(P.X - Sp.X, P.Y - Sp.Y) < DIR_SPACING && std::fabs(FloorDiv(Sp.YawDeg - P.Yaw + 180.0, 360.0) * -360.0 + (Sp.YawDeg - P.Yaw + 180.0) - 180.0) < 110.0) return false;
			return true;
		};
		auto HiFlag = [&](const std::vector<Chosen>& Lines)
		{
			int NHi = 0;
			for (const Chosen& C : Lines) if (!At[static_cast<size_t>(C.Pi)].HiKey.empty()) ++NHi;
			return Opt.Hindi && NHi >= std::max(1, static_cast<int>(std::ceil(0.67 * static_cast<double>(Lines.size()))));
		};
		for (const Job& Jb : Jobs)
		{
			const Junction& Jn = N.J[static_cast<size_t>(Jb.J)];
			const std::vector<Piece> Pieces = Walk(N, Jb.A.Idx, Jb.A.Side, 320.0);
			if (Pieces.empty()) { Stats.Add("dir: no road"); continue; }
			const Pt3 Jc{ Jn.X, Jn.Y, Jn.Z };
			const Chain Ch = ReverseChain(MakeChain(Pieces, &Jc));
			const bool Bil = HiFlag(Jb.Lines);
			std::vector<DirLine> Probe;
			for (const Chosen& C : Jb.Lines) Probe.push_back({ C.Name, 999, C.Arrow, At[static_cast<size_t>(C.Pi)].HiKey });
			Rec Rec0;
			if (!K.LayoutDir(Probe, Bil, 0.0, Rec0)) { Stats.Add("dir: text does not fit a board"); continue; }
			const FailCounter F0 = Pl.Fail;
			Spot Sp;
			if (!Pl.Search(Ch, Ch.U.back(), -1, DIR_RANGE_LO, DIR_RANGE_HI, DIR_RANGE2_LO, DIR_RANGE2_HI, DIR_PREF, Rec0.W, 2, &DirOk, Sp))
			{
				const std::string Why = TopReason(Pl.Fail, F0);
				Stats.Add("dir: no valid verge spot"); Stats.Add("unplaced dir: " + Why);
				JValue U = JValue::Object();
				U.Add("type", JValue::Text("dir")); U.Add("junction", JValue::Int(Jb.J)); U.Add("road", JValue::Int(N.Roads[static_cast<size_t>(Jb.A.Idx)].Uid));
				U.Add("x", JValue::Dbl(RoundN(Jn.X, 1))); U.Add("y", JValue::Dbl(RoundN(Jn.Y, 1)));
				std::vector<std::string> Names;
				for (const Chosen& C : Jb.Lines) Names.push_back(C.Name);
				U.Add("lines", StrArray(Names)); U.Add("chain_m", JValue::Dbl(RoundN(Ch.U.back(), 1))); U.Add("why", JValue::Text(Why));
				Unplaced.Push(std::move(U));
				continue;
			}
			const double SDist = Sp.S;
			struct Line { const Chosen* C; int Km; double KmRoute; bool Capped; };
			std::vector<Line> Ls;
			for (const Chosen& C : Jb.Lines)
			{
				double Gm = SDist + C.Dist;
				const Place& Pp = Cand[static_cast<size_t>(At[static_cast<size_t>(C.Pi)].Pi)];
				const double Straight = std::hypot(Pp.X - Sp.X, Pp.Y - Sp.Y);
				const bool Capped = Gm > DETOUR_CAP * Straight && Straight > 20.0;
				if (Capped) Gm = DETOUR_CAP * Straight;
				const double Km = Gm * KmF;
				if (Km < MIN_LINE_KM) continue;
				Ls.push_back({ &C, std::max(1, static_cast<int>(std::nearbyint(Km))), RoundN((SDist + C.Dist) * KmF, 1), Capped });
				Stats.Add("dir lines capped", Capped ? 1 : 0); Stats.Add("dir lines");
			}
			std::vector<std::pair<int, int>> Exits;
			for (const Line& L : Ls) { const auto E = std::make_pair(L.C->Exit.Idx, L.C->Exit.Side); if (std::find(Exits.begin(), Exits.end(), E) == Exits.end()) Exits.push_back(E); }
			if (Exits.size() < 2) { Stats.Add("dir: fewer than two lines after dropping tiny distances"); continue; }
			std::vector<DirLine> Dl;
			for (const Line& L : Ls) Dl.push_back({ L.C->Name, L.Km, L.C->Arrow, At[static_cast<size_t>(L.C->Pi)].HiKey });
			Rec Rc;
			if (!K.LayoutDir(Dl, Bil, Rec0.W, Rc)) { Stats.Add("dir: text does not fit a board"); continue; }
			Pl.Add(Sp.X, Sp.Y); DirPlaced.push_back({ Sp.X, Sp.Y, Sp.YawDeg });
			++CellCount[std::make_pair(static_cast<long long>(FloorDiv(Sp.X, 500.0)), static_cast<long long>(FloorDiv(Sp.Y, 500.0)))];
			SignOut S;
			S.Type = "dir"; S.X = RoundN(Sp.X, 2); S.Y = RoundN(Sp.Y, 2); S.Z = RoundN(Sp.Z, 2); S.Yaw = RoundN(Sp.YawDeg, 1); S.R = Rc;
			JValue Dests = JValue::Array();
			int Score = 0;
			for (const Line& L : Ls)
			{
				const Place& Pp = Cand[static_cast<size_t>(At[static_cast<size_t>(L.C->Pi)].Pi)];
				JValue D = JValue::Object();
				D.Add("name", JValue::Text(L.C->Name));
				D.Add("name_hi", Pp.Hi.empty() ? JValue() : JValue::Text(Pp.Hi));
				D.Add("hi", At[static_cast<size_t>(L.C->Pi)].HiKey.empty() ? JValue() : JValue::Text(At[static_cast<size_t>(L.C->Pi)].HiKey));
				D.Add("km", JValue::Int(L.Km)); D.Add("arrow", JValue::Text(L.C->Arrow)); D.Add("imp", JValue::Int(L.C->Imp));
				D.Add("km_route", JValue::Dbl(L.KmRoute)); D.Add("capped", JValue::Bool(L.Capped)); D.Add("place", JValue::Int(Pp.Id));
				JValue Ex = JValue::Array();
				Ex.Push(JValue::Int(N.Roads[static_cast<size_t>(L.C->Exit.Idx)].Uid)); Ex.Push(JValue::Int(L.C->Exit.Side));
				D.Add("exit", std::move(Ex));
				Dests.Push(std::move(D));
				Score += 4 - L.C->Imp;
			}
			const Road& Rd = N.Roads[static_cast<size_t>(Jb.A.Idx)];
			S.Rest = JValue::Object();
			S.Rest.Add("dests", std::move(Dests)); S.Rest.Add("frame", JValue::Text(K.MeshName(Rc.Frame))); S.Rest.Add("w", JValue::Dbl(Rc.W)); S.Rest.Add("h", JValue::Dbl(Rc.H)); S.Rest.Add("bilingual", JValue::Bool(Rc.Bilingual));
			S.Rest.Add("junction", JValue::Int(Jb.J)); S.Rest.Add("road", JValue::Int(Rd.Uid)); S.Rest.Add("ref", Rd.Ref.empty() ? JValue() : JValue::Text(Rd.Ref));
			S.Rest.Add("before_m", JValue::Dbl(RoundN(SDist, 1))); S.Rest.Add("lateral_m", JValue::Dbl(RoundN(Sp.L, 2))); S.Rest.Add("score", JValue::Int(Score));
			Signs.push_back(std::move(S));
			Stats.Add("dir placed");
		}
		Stats.Add("dir exits not announced: the arm turns back (> " + std::to_string(static_cast<int>(Opt.MaxTurnDeg)) + " deg)", Pn.TurnedBack);

		// ---------------------------------------------------------------- town entry boards
		Log("--- town boards");
		{
			std::vector<size_t> Order(At.size());
			for (size_t I = 0; I < Order.size(); ++I) Order[I] = I;
			std::stable_sort(Order.begin(), Order.end(), [&](size_t A, size_t B)
			{
				const Place& Pa = Cand[static_cast<size_t>(At[A].Pi)];
				const Place& Pb = Cand[static_cast<size_t>(At[B].Pi)];
				return At[A].Imp < At[B].Imp || (At[A].Imp == At[B].Imp && Pa.Name < Pb.Name);
			});
			for (const size_t Ai : Order)
			{
				const Att& A = At[Ai];
				const Place& P = Cand[static_cast<size_t>(A.Pi)];
				if ((P.Type != "city" && P.Type != "town") || A.Imp > 3 || !InBox(P.X, P.Y)) continue;
				Near Hit = NearestOnRoads(N, St, P.X, P.Y, A.Imp == 1 ? 120.0 : 70.0, 2);
				if (!Hit.Ok) Hit = NearestOnRoads(N, St, P.X, P.Y, 50.0, 3);              // a town off the numbered roads: the district road through it
				if (!Hit.Ok) { Stats.Add("town: no road through the town"); continue; }
				const Road& R = N.Roads[static_cast<size_t>(Hit.Road)];
				double Alt = 0.0;
				const bool HaveEleV = P.HaveEle && ParseFloatStrict(P.Ele, Alt);
				if (!HaveEleV) Alt = G.At(P.X, P.Y) * Rg.V;
				Alt = std::nearbyint(Alt / 5.0) * 5.0;
				const bool Bil = Opt.Hindi && !A.HiKey.empty();
				Rec Rec0;
				if (!K.LayoutTown(P.Name, true, Alt, A.HiKey, Bil, Rec0)) continue;
				for (int Side = 0; Side < 2; ++Side)
				{
					const int CurSide = 1 - Side;
					const std::vector<Piece> Pieces = Walk(N, Hit.Road, CurSide, 520.0, CurSide == 0 ? Hit.Arc : R.Len - Hit.Arc);
					if (Pieces.empty()) continue;
					const Chain Ch = ReverseChain(MakeChain(Pieces, nullptr));
					const double Pref = A.Imp == 1 ? 170.0 : (A.Imp == 2 ? 130.0 : 100.0);
					const FailCounter F0 = Pl.Fail;
					Spot Sp;
					if (!Pl.Search(Ch, Ch.U.back(), -1, Pref - 35, Pref + 35, 45.0, 330.0, Pref, Rec0.W, 2, nullptr, Sp))
					{
						const std::string Why = TopReason(Pl.Fail, F0);
						Stats.Add("town: no valid verge spot"); Stats.Add("unplaced town: " + Why);
						JValue U = JValue::Object();
						U.Add("type", JValue::Text("town")); U.Add("place", JValue::Text(P.Name)); U.Add("road", JValue::Int(R.Uid)); U.Add("side", JValue::Int(Side)); U.Add("why", JValue::Text(Why));
						Unplaced.Push(std::move(U));
						continue;
					}
					Pl.Add(Sp.X, Sp.Y);
					SignOut S;
					S.Type = "town"; S.X = RoundN(Sp.X, 2); S.Y = RoundN(Sp.Y, 2); S.Z = RoundN(Sp.Z, 2); S.Yaw = RoundN(Sp.YawDeg, 1); S.R = Rec0;
					S.Rest = JValue::Object();
					S.Rest.Add("place", JValue::Int(P.Id)); S.Rest.Add("name", JValue::Text(P.Name)); S.Rest.Add("name_hi", P.Hi.empty() ? JValue() : JValue::Text(P.Hi)); S.Rest.Add("alt_m", JValue::Dbl(Alt));
					S.Rest.Add("frame", JValue::Text(K.MeshName(Rec0.Frame))); S.Rest.Add("w", JValue::Dbl(Rec0.W)); S.Rest.Add("h", JValue::Dbl(Rec0.H)); S.Rest.Add("bilingual", JValue::Bool(Rec0.Bilingual));
					S.Rest.Add("road", JValue::Int(R.Uid)); S.Rest.Add("ref", R.Ref.empty() ? JValue() : JValue::Text(R.Ref));
					S.Rest.Add("before_m", JValue::Dbl(RoundN(Sp.S, 1))); S.Rest.Add("lateral_m", JValue::Dbl(RoundN(Sp.L, 2)));
					Signs.push_back(std::move(S));
					Stats.Add("town placed");
				}
			}
		}

		// ---------------------------------------------------------------- route shields: after junctions where two numbered routes meet, then every 1.2 km (NH) / 2 km (SH)
		Log("--- route shields");
		std::unordered_map<std::string, Rec> ShieldCache;
		auto ShieldOf = [&](const std::string& Ref) -> const Rec*
		{
			auto It = ShieldCache.find(Ref);
			if (It == ShieldCache.end()) { Rec R; if (!K.LayoutRoute(Ref, R)) return nullptr; It = ShieldCache.emplace(Ref, std::move(R)).first; }
			return &It->second;
		};
		auto PlaceShield = [&](const Chain& Ch, double URef, int Dir, double Lo, double Hi, double Lo2, double Hi2, double Pref, const std::string& Ref, bool JunctionMarker, int J, const Road& R) -> bool
		{
			const Rec* Rc = ShieldOf(Ref);
			if (!Rc) return false;
			const FailCounter F0 = Pl.Fail;
			Spot Sp;
			if (!Pl.Search(Ch, URef, Dir, Lo, Hi, Lo2, Hi2, Pref, Rc->W, 1, nullptr, Sp)) { Stats.Add("unplaced route: " + TopReason(Pl.Fail, F0)); return false; }
			Pl.Add(Sp.X, Sp.Y);
			SignOut S;
			S.Type = "route"; S.X = RoundN(Sp.X, 2); S.Y = RoundN(Sp.Y, 2); S.Z = RoundN(Sp.Z, 2); S.Yaw = RoundN(Sp.YawDeg, 1); S.R = *Rc;
			S.Rest = JValue::Object();
			S.Rest.Add("ref", JValue::Text(Ref)); S.Rest.Add("frame", JValue::Text(K.MeshName(Rc->Frame))); S.Rest.Add("w", JValue::Dbl(Rc->W)); S.Rest.Add("h", JValue::Dbl(Rc->H));
			S.Rest.Add("lateral_m", JValue::Dbl(RoundN(Sp.L, 2)));
			S.Rest.Add("junction", J >= 0 ? JValue::Int(J) : JValue()); S.Rest.Add("road", JValue::Int(R.Uid)); S.Rest.Add("after_m", JValue()); S.Rest.Add("marker", JValue::Text(JunctionMarker ? "junction" : "route"));
			Signs.push_back(std::move(S));
			return true;
		};
		{
			std::vector<int> DirJunctions;
			for (const SignOut& S : Signs) if (S.Type == "dir") DirJunctions.push_back(static_cast<int>(S.Rest.Num("junction", -1.0)));
			std::sort(DirJunctions.begin(), DirJunctions.end());
			DirJunctions.erase(std::unique(DirJunctions.begin(), DirJunctions.end()), DirJunctions.end());
			for (const int J : DirJunctions)
			{
				const Junction& Jn = N.J[static_cast<size_t>(J)];
				std::map<std::string, std::vector<Arm>> ByRef;
				for (const Arm& A : Jn.Arms) { const Road& R = N.Roads[static_cast<size_t>(A.Idx)]; if (R.Cls <= 1 && !R.Ref.empty()) ByRef[R.Ref].push_back(A); }
				if (ByRef.size() < 2) continue;
				for (auto& Kv : ByRef)
				{
					std::vector<Arm>& Arms = Kv.second;
					std::stable_sort(Arms.begin(), Arms.end(), [&](const Arm& A, const Arm& B) { return -N.Roads[static_cast<size_t>(A.Idx)].Len < -N.Roads[static_cast<size_t>(B.Idx)].Len; });
					for (size_t Ai = 0; Ai < Arms.size() && Ai < 2; ++Ai)
					{
						const Arm& A = Arms[Ai];
						const Road& R = N.Roads[static_cast<size_t>(A.Idx)];
						if (R.Len < 90.0) continue;
						if (!ArmOk(N, J, A)) { Stats.Add("route: junction arm far from its road end"); continue; }
						const std::vector<Piece> Pieces = Walk(N, A.Idx, A.Side, 260.0);
						if (Pieces.empty()) continue;
						const Pt3 Jc{ Jn.X, Jn.Y, Jn.Z };
						const Chain Ch = MakeChain(Pieces, &Jc);
						if (PlaceShield(Ch, 0.0, +1, ROUTE_RANGE_LO, ROUTE_RANGE_HI, ROUTE_RANGE2_LO, ROUTE_RANGE2_HI, ROUTE_PREF, Kv.first, true, J, R)) { Stats.Add("route placed (junction)"); break; }
						Stats.Add("route: no valid verge spot");
					}
				}
			}
		}
		if (!Opt.NoRouteMarkers)
		{
			for (size_t U = 0; U < N.Roads.size(); ++U)
			{
				const Road& R = N.Roads[U];
				if (R.Cls > 1 || R.Ref.empty() || R.Struct || R.Len < 450.0 || R.P.empty() || !InBox(R.P[0].X, R.P[0].Y)) continue;
				const double SpM = R.Ref.compare(0, 2, "NH") == 0 ? Opt.MarkerNH : (R.Ref.compare(0, 2, "SH") == 0 ? Opt.MarkerSH : 2000.0);
				for (int Side = 0; Side < 2; ++Side)                   // traffic leaving end `Side`: markers every SpM, the two directions staggered by half a spacing
				{
					const std::vector<Piece> Pieces = Walk(N, static_cast<int>(U), Side, R.Len + 5.0);
					if (Pieces.empty()) continue;
					const Chain Ch = MakeChain(Pieces, nullptr);
					double Sk = SpM * (0.5 + 0.5 * Side);
					while (Sk < R.Len - 60.0)
					{
						if (PlaceShield(Ch, 0.0, +1, Sk - 30.0, Sk + 30.0, Sk - 60.0, Sk + 60.0, Sk, R.Ref, false, -1, R)) Stats.Add("route placed (marker)");
						Sk += SpM;
					}
				}
			}
		}

		// ---------------------------------------------------------------- write
		std::stable_sort(Signs.begin(), Signs.end(), [](const SignOut& A, const SignOut& B)
		{
			if (A.Type != B.Type) return A.Type < B.Type;
			if (A.X != B.X) return A.X < B.X;
			return A.Y < B.Y;
		});
		FailCounter Cnt;
		std::vector<std::string> Ids;
		for (const SignOut& S : Signs)
		{
			Cnt.Add(S.Type);
			char Id[32];
			std::snprintf(Id, sizeof(Id), "%c%05lld", S.Type == "dir" ? 'D' : (S.Type == "town" ? 'T' : 'R'), Cnt.Get(S.Type));
			Ids.push_back(Id);
		}
		// the instances, per mesh in the order of first use, and per cell (all parts of a sign in the cell of its pivot)
		std::vector<std::vector<std::array<double, 7>>> Inst(K.MeshCount());
		std::vector<int> InstOrder;
		struct CellData { std::vector<int> Order; std::unordered_map<int, std::vector<std::array<double, 7>>> Rows; int Signs = 0; double Zmin = kInf; long long Count = 0; };
		std::map<std::pair<long long, long long>, CellData> Cells;
		long long TotalRows = 0;
		std::vector<Row> Tmp;
		for (const SignOut& S : Signs)
		{
			const auto Ck = std::make_pair(static_cast<long long>(std::floor(S.X / Opt.CellM)), static_cast<long long>(std::floor(S.Y / Opt.CellM)));
			CellData& Cd = Cells[Ck];
			++Cd.Signs;
			Tmp.clear();
			InstancesOf(K, S.R, S.X, S.Y, S.Z, S.Yaw, Tmp);
			for (const Row& Rw : Tmp)
			{
				if (Inst[static_cast<size_t>(Rw.Mesh)].empty()) InstOrder.push_back(Rw.Mesh);
				Inst[static_cast<size_t>(Rw.Mesh)].push_back(Rw.V);
				if (!Cd.Rows.count(Rw.Mesh)) Cd.Order.push_back(Rw.Mesh);
				Cd.Rows[Rw.Mesh].push_back(Rw.V);
				Cd.Zmin = std::min(Cd.Zmin, Rw.V[2]); ++Cd.Count; ++TotalRows;
			}
		}
		{
			std::string Out = "{";
			bool First = true;
			for (const int M : InstOrder)
			{
				if (!First) Out += ", ";
				First = false;
				AppendString(Out, K.MeshName(M)); Out += ": [";
				const auto& Rows = Inst[static_cast<size_t>(M)];
				for (size_t I = 0; I < Rows.size(); ++I) { if (I) Out += ", "; RowText(Rows[I], Out); }
				Out.push_back(']');
			}
			Out.push_back('}');
			Put("signs_instances.json", Out);
		}
		{
			std::string Out = "{\"region\": ";
			AppendString(Out, Opt.Region); Out += ", \"cell_m\": "; AppendDouble(Out, Opt.CellM); Out += ", \"cells\": [";
			bool First = true;
			for (const auto& Ce : Cells)
			{
				if (!First) Out += ", ";
				First = false;
				const CellData& Cd = Ce.second;
				Out += "{\"cx\": " + std::to_string(Ce.first.first) + ", \"cy\": " + std::to_string(Ce.first.second) + ", \"x\": ";
				AppendDouble(Out, (static_cast<double>(Ce.first.first) + 0.5) * Opt.CellM); Out += ", \"y\": ";
				AppendDouble(Out, (static_cast<double>(Ce.first.second) + 0.5) * Opt.CellM); Out += ", \"z\": ";
				AppendDouble(Out, RoundN(Cd.Zmin, 2)); Out += ", \"signs\": " + std::to_string(Cd.Signs) + ", \"instances\": " + std::to_string(Cd.Count) + ", \"meshes\": {";
				bool FirstM = true;
				for (const int M : Cd.Order)
				{
					if (!FirstM) Out += ", ";
					FirstM = false;
					AppendString(Out, K.MeshName(M)); Out += ": [";
					const auto& Rows = Cd.Rows.at(M);
					for (size_t I = 0; I < Rows.size(); ++I) { if (I) Out += ", "; RowText(Rows[I], Out); }
					Out.push_back(']');
				}
				Out += "}}";
			}
			Out += "]}";
			Put("signs_cells.json", Out);
		}
		{
			JValue M = JValue::Object();
			M.Add("region", JValue::Text(Opt.Region));
			JValue Centre = JValue::Array(); Centre.Push(JValue::Dbl(Rg.Lat0)); Centre.Push(JValue::Dbl(Rg.Lon0));
			M.Add("center", std::move(Centre)); M.Add("h_scale", JValue::Dbl(Rg.H)); M.Add("km_scale", JValue::Dbl(Rg.KmScale));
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
			std::string KitName = Opt.KitDir;
			while (!KitName.empty() && (KitName.back() == '/' || KitName.back() == '\\')) KitName.pop_back();
			const size_t Sl = KitName.find_last_of("/\\");
			if (Sl != std::string::npos) KitName = KitName.substr(Sl + 1);
			M.Add("generated", JValue::Text(When)); M.Add("kit", JValue::Text(KitName)); M.Add("net", JValue::Text(Opt.NetFile)); M.Add("ground", JValue::Text(Opt.GroundFile)); M.Add("osm", JValue::Text(Opt.OsmDir));
			JValue Count = JValue::Object();
			for (const auto& It : Cnt.Items) Count.Add(It.first.c_str(), JValue::Int(It.second));
			M.Add("count", std::move(Count));
			JValue Arr = JValue::Array();
			for (size_t I = 0; I < Signs.size(); ++I)
			{
				const SignOut& S = Signs[I];
				JValue O = JValue::Object();
				O.Add("type", JValue::Text(S.Type)); O.Add("x", JValue::Dbl(S.X)); O.Add("y", JValue::Dbl(S.Y)); O.Add("z", JValue::Dbl(S.Z)); O.Add("yaw_deg", JValue::Dbl(S.Yaw));
				O.Add("lines", StrArray(S.R.Lines));
				for (const auto& Kv : S.Rest.O) O.O.emplace_back(Kv.first, Kv.second);
				if (Opt.WithParts)
				{
					JValue Parts = JValue::Array();
					for (const Part& P : S.R.Parts)
					{
						JValue Pj = JValue::Object();
						Pj.Add("mesh", JValue::Text(K.MeshName(P.Mesh))); Pj.Add("u", JValue::Dbl(P.U)); Pj.Add("v", JValue::Dbl(P.V)); Pj.Add("s", JValue::Dbl(P.S));
						Parts.Push(std::move(Pj));
					}
					O.Add("parts", std::move(Parts));
				}
				O.Add("id", JValue::Text(Ids[I]));
				Arr.Push(std::move(O));
			}
			M.Add("signs", std::move(Arr));
			std::string Out;
			Serialize(M, Out, true);
			Put("signs_manifest.json", Out);
			if (!Opt.NoAudit)
			{
				AuditReport Rep;
				AuditSigns(Ctx, Pn, M, Rep, HaveGraph ? &Graph : nullptr);
				Put("signs_audit.json", AuditJson(Rep));
				Log("--- acceptance tests of the signs");
				Log(AuditTable(Rep));
				Res.AuditFailed = Rep.Failed(); Res.AuditCritical = Rep.CriticalFailed();
			}
		}
		// the Hindi words that boards use (outlines, input of the Blender word builder)
		int WordsUsed = 0;
		{
			std::unordered_set<std::string> UsedMesh;
			for (const int M : InstOrder) UsedMesh.insert(K.MeshName(M));
			JValue Words = JValue::Object();
			for (const std::string& Key : HindiOrder)
				if (UsedMesh.count("SM_HTS_SignWord_hi_" + Key)) { Words.O.emplace_back(Key, *Cache.Get(Key.c_str())); ++WordsUsed; }
			std::string Out;
			Serialize(Words, Out, false);
			Put("hindi_words.json", Out);
		}
		{
			std::string Out;
			Serialize(Unplaced, Out, false);
			Put("signs_unplaced.json", Out);
		}
		int NoRef = 0;
		for (const Road& R : N.Roads) if (R.Cls <= 1 && R.Ref.empty()) ++NoRef;
		std::set<std::string> NoHindi;
		{
			std::unordered_set<std::string> InDests;
			for (const SignOut& S : Signs) if (const JValue* D = S.Rest.Get("dests")) for (const JValue& Dv : D->A) InDests.insert(Dv.Str("name"));
			for (const Att& A : At) { const std::string& Nm = Cand[static_cast<size_t>(A.Pi)].Name; if (A.HiKey.empty() && InDests.count(Nm)) NoHindi.insert(Nm); }
		}
		Res.Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		for (const int M : InstOrder)                                                     // every mesh the instances use must exist as an FBX of the kit, or the import drops it with a log line
		{
			std::error_code Ec;
			if (!std::filesystem::exists(Path8(Opt.KitDir + "/" + K.MeshName(M) + ".fbx"), Ec)) Res.MissingMeshes.push_back(K.MeshName(M));
		}
		if (!Res.MissingMeshes.empty()) Log("WARNING: " + std::to_string(Res.MissingMeshes.size()) + " kit meshes used by the signs have no FBX in " + Opt.KitDir + " (first: " + Res.MissingMeshes[0] + "): the level import skips them. Hindi words are built with Tools/blender/make_sign_kit.py build_words(hindi_words.json)");
		{
			JValue Rep = JValue::Object();
			Rep.Add("region", JValue::Text(Opt.Region)); Rep.Add("signs", JValue::Int(static_cast<long long>(Signs.size())));
			JValue By = JValue::Object();
			for (const auto& It : Cnt.Items) By.Add(It.first.c_str(), JValue::Int(It.second));
			Rep.Add("by_type", std::move(By));
			Rep.Add("kit_meshes_used", JValue::Int(static_cast<long long>(InstOrder.size()))); Rep.Add("instances", JValue::Int(TotalRows)); Rep.Add("hindi_words_used", JValue::Int(WordsUsed));
			JValue St2 = JValue::Object();
			for (const auto& It : Stats.Items) St2.Add(It.first.c_str(), JValue::Int(It.second));
			Rep.Add("stats", std::move(St2));
			JValue Fl = JValue::Object();
			for (const auto& It : Pl.Fail.Items) Fl.Add(It.first.c_str(), JValue::Int(It.second));
			Rep.Add("failures", std::move(Fl));
			Rep.Add("places_attached", JValue::Int(static_cast<long long>(At.size()))); Rep.Add("places_within_100m_of_a_road", JValue::Int(Near100)); Rep.Add("free_ends_bridged", JValue::Int(N.NVirt));
			Rep.Add("unplaced", JValue::Int(static_cast<long long>(Unplaced.A.size()))); Rep.Add("nh_sh_pieces_without_ref", JValue::Int(NoRef)); Rep.Add("seconds", JValue::Int(static_cast<long long>(std::llround(Res.Seconds))));
			JValue Nh = JValue::Array();
			for (const std::string& S : NoHindi) Nh.Push(JValue::Text(S));
			Rep.Add("used_places_without_hindi", std::move(Nh));
			Rep.Add("meshes_without_fbx", StrArray(Res.MissingMeshes));
			std::string Out;
			Serialize(Rep, Out, false);
			Put("signs_report.json", Out);
			Log(Out);
		}
		Res.Dir = static_cast<int>(Cnt.Get("dir")); Res.Town = static_cast<int>(Cnt.Get("town")); Res.Route = static_cast<int>(Cnt.Get("route"));
		Res.Instances = TotalRows; Res.Unplaced = static_cast<int>(Unplaced.A.size());
		if (!WriteErrors.empty())
		{
			std::string L;
			for (const std::string& Nm : WriteErrors) L += (L.empty() ? "" : ", ") + Nm;
			return Fail("cannot write " + L + " into " + Opt.OutDir);
		}
		return true;
	}

	int Compare(const std::string& FileA, const std::string& FileB, double Tolerance, const LogFn& LogIn)
	{
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});          // a null log function is allowed, like in Run and Audit
		auto Load = [&](const std::string& F, JValue& Doc) -> bool
		{
			std::string Text, E;
			if (!ReadFile(F, Text) || !ParseJson(Text.data(), Text.size(), Doc, E)) { Log("cannot read " + F + " " + E); return false; }
			return true;
		};
		JValue A, B;
		if (!Load(FileA, A) || !Load(FileB, B)) return -1;
		const JValue* Sa = A.Get("signs");
		const JValue* Sb = B.Get("signs");
		if (!Sa || !Sb) return -1;
		auto LinesOf = [](const JValue& S) { std::string T; if (const JValue* L = S.Get("lines")) for (const JValue& E : L->A) { T += E.S; T += '|'; } return T; };
		std::vector<char> UsedB(Sb->A.size(), 0);
		int OnlyA = 0, OnlyB = 0, Moved = 0, TextDiff = 0, Same = 0;
		double MaxD = 0.0;
		for (const JValue& Ea : Sa->A)
		{
			int Best = -1;
			double Bd = 1e18;
			for (size_t I = 0; I < Sb->A.size(); ++I)
			{
				const JValue& Eb = Sb->A[I];
				if (UsedB[I] || Eb.Str("type") != Ea.Str("type")) continue;
				const double D = std::hypot(Eb.Num("x", 0) - Ea.Num("x", 0), Eb.Num("y", 0) - Ea.Num("y", 0));
				if (D < Bd) { Bd = D; Best = static_cast<int>(I); }
			}
			if (Best < 0 || Bd > 25.0) { ++OnlyA; Log("only in A: " + Ea.Str("id") + " " + Ea.Str("type") + " " + LinesOf(Ea)); continue; }
			UsedB[static_cast<size_t>(Best)] = 1;
			const JValue& Eb = Sb->A[static_cast<size_t>(Best)];
			MaxD = std::max(MaxD, Bd);
			if (Bd > Tolerance) { ++Moved; Log("moved " + Sprintf1("%.3f", Bd) + " m: " + Ea.Str("id") + " " + LinesOf(Ea)); }
			else if (LinesOf(Ea) != LinesOf(Eb)) { ++TextDiff; Log("text differs at " + Ea.Str("id") + ": " + LinesOf(Ea) + " vs " + LinesOf(Eb)); }
			else ++Same;
		}
		for (size_t I = 0; I < Sb->A.size(); ++I) if (!UsedB[I]) { ++OnlyB; Log("only in B: " + Sb->A[I].Str("id") + " " + Sb->A[I].Str("type") + " " + LinesOf(Sb->A[I])); }
		Log("compare: A " + std::to_string(Sa->A.size()) + " signs, B " + std::to_string(Sb->A.size()) + " | same " + std::to_string(Same) + ", moved over tolerance " + std::to_string(Moved) + ", text differs " + std::to_string(TextDiff) +
			", only A " + std::to_string(OnlyA) + ", only B " + std::to_string(OnlyB) + " | largest distance of a pair " + Sprintf1("%.3f", MaxD) + " m");
		return Moved + TextDiff + OnlyA + OnlyB;
	}
}
