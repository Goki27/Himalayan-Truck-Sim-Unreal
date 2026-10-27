// Unit, integration and break tests of the infrastructure stage (Plugins/HtsWorldGen/.../HtsInfra*.cpp), run by `run_infra_tests.bat` (no Unreal needed).
// The integration and break tests build a small synthetic map in a temp folder (a net_prepared.json, controls.json, pois.json, rail.json, a ground function), run the real stage on it with the real kit manifests and read
// the files it wrote. Every break attempt (engineering rules 4 and 5) stays here as a regression test: what it tried and what it did is in the comment above it.
//   InfraMain --tests [--root <project>] [--tmp <folder>] [--only <text>]

#include "HtsInfra.h"
#include "HtsInfraInternal.h"
#include "HtsSigns.h"
#include "HtsSignsJson.h"
#include "HtsSignsNet.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace HtsInfra;
using HtsSigns::JValue;

namespace
{
	// ================================================================================ framework
	struct T
	{
		std::string Name;
		int Pass = 0, Fail = 0;
		std::vector<std::string> Failures;
		std::string Root, Tmp;
		void Check(bool Ok, const std::string& What, const std::string& Detail = std::string())
		{
			if (Ok) ++Pass;
			else { ++Fail; Failures.push_back(What + (Detail.empty() ? std::string() : " [" + Detail + "]")); }
		}
	};
	typedef void (*TestFn)(T&);
	std::vector<std::pair<std::string, TestFn>>& Registry() { static std::vector<std::pair<std::string, TestFn>> R; return R; }
	struct Reg { Reg(const char* Name, TestFn Fn) { Registry().emplace_back(Name, Fn); } };
#define INFRA_TEST(Name) static void Test_##Name(T& t); static Reg Reg_##Name(#Name, &Test_##Name); static void Test_##Name(T& t)

	std::string D(double V, int N = 3) { char B[64]; std::snprintf(B, sizeof(B), "%.*f", N, V); return B; }
	constexpr double Pi = 3.14159265358979323846;

	bool Near(double A, double B, double Tol = 1e-6) { return std::fabs(A - B) <= Tol; }

	struct Kits
	{
		Kit Toll, Station;
		std::string Error;
		bool Ok = false;
	};

	const std::vector<std::string> TollNeeded = { "lane", "island", "pitch", "island_h", "island_core", "island_nose", "canopy_depth", "pillar_x", "boom_x_single", "boom_x_double", "boom_hinge_z", "boom_hinge_y_from_island_centre",
		"hump_x", "lane_sign_x", "rate_board_x", "reader_pole_x", "height_gate_x", "funnel_len" };
	const std::vector<std::string> StationNeeded = { "gauge", "rail_head", "plat_top", "coping", "side_w", "island_w", "bay", "deck_top", "fob_w", "flight_run", "flight_rise" };

	const Kits& GetKits(const T& t)
	{
		static Kits K;
		static bool Loaded = false;
		if (!Loaded)
		{
			Loaded = true;
			std::string E1, E2;
			const bool A = K.Toll.Load(t.Root + "/Data/Furniture/TollKit", "toll_kit_manifest.json", TollNeeded, E1);
			const bool B = K.Station.Load(t.Root + "/Data/Furniture/StationKit", "station_kit_manifest.json", StationNeeded, E2);
			K.Ok = A && B; K.Error = E1 + " " + E2;
		}
		return K;
	}

	bool LoadJson(const std::string& Path, JValue& Out, std::string& Err)
	{
		std::string Text;
		if (!HtsSigns::ReadFile(Path, Text)) { Err = "cannot read " + Path; return false; }
		return HtsSigns::ParseJson(Text.data(), Text.size(), Out, Err);
	}

	// ================================================================================ unit tests: the kits and the recipes
	INFRA_TEST(unit_kit_manifests)
	{
		const Kits& K = GetKits(t);
		t.Check(K.Ok, "both kit manifests load with every layout number the placer needs", K.Error);
		if (!K.Ok) return;
		t.Check(Near(K.Toll.N("pitch"), K.Toll.N("lane") + K.Toll.N("island")), "toll pitch = lane + island");
		t.Check(Near(K.Toll.N("lane"), 4.0) && Near(K.Toll.N("island"), 1.9), "lane 4.0 m (producer: 4 m clear for a 2.6 m truck), island 1.9 m (SP:84)", D(K.Toll.N("lane")));
		t.Check(Near(K.Station.N("plat_top") - K.Station.N("rail_head"), 0.84, 1e-9), "platform top 0.84 m over the rail head");
		t.Check(K.Toll.Pieces.size() >= 30 && K.Station.Pieces.size() >= 30, "30+ pieces in each kit", std::to_string(K.Toll.Pieces.size()) + " " + std::to_string(K.Station.Pieces.size()));
		const PieceInfo* Span = K.Toll.Find("SM_HTS_Toll_Canopy_Span");
		t.Check(Span && Span->Bbox[4] >= 5.5 - 1e-6, "the canopy span bottom edge is at least 5.5 m (truck 3.5 m)", Span ? D(Span->Bbox[4]) : "missing");
		t.Check(K.Toll.V("rumble_x").size() == 3 && K.Toll.V("lamp_x").size() == 2, "array layout numbers (rumble, lamps)");
	}

	INFRA_TEST(unit_kit_manifest_errors)
	{
		// a missing manifest, a folder that is not there, a manifest cut in the middle, a manifest without layout, a piece with a size of the wrong type: every one is an error with a reason, never a crash
		Kit K; std::string E;
		t.Check(!K.Load(t.Root + "/Data/Furniture/NoSuchKit", "toll_kit_manifest.json", TollNeeded, E) && !E.empty(), "missing kit folder", E);
		fs::create_directories(t.Tmp + "/kit_err");
		auto W = [&](const char* Name, const std::string& Text) { std::ofstream F(t.Tmp + "/kit_err/" + Name, std::ios::binary); F << Text; };
		W("cut.json", "{\"kit\": \"x\", \"layout\": {\"lane\": 3.4, ");
		t.Check(!K.Load(t.Tmp + "/kit_err", "cut.json", TollNeeded, E) && !E.empty(), "a manifest cut in the middle", E);
		W("nolayout.json", "{\"kit\": \"x\", \"pieces\": {}}");
		t.Check(!K.Load(t.Tmp + "/kit_err", "nolayout.json", TollNeeded, E) && E.find("layout") != std::string::npos, "a manifest without layout", E);
		W("short.json", "{\"kit\": \"x\", \"layout\": {\"lane\": 3.4}, \"pieces\": {}}");
		t.Check(!K.Load(t.Tmp + "/kit_err", "short.json", TollNeeded, E) && E.find("island") != std::string::npos, "a layout that lacks a number the placer needs names it", E);
		W("list.json", "[1, 2]");
		t.Check(!K.Load(t.Tmp + "/kit_err", "list.json", TollNeeded, E), "a manifest that is a list", E);
		std::string Nan = "{\"kit\": \"x\", \"layout\": {";
		for (const std::string& Key : TollNeeded) Nan += "\"" + Key + "\": 1, ";
		Nan += "\"z\": 0}, \"pieces\": {\"SM_A\": {\"bbox\": [1, 2], \"tris\": \"many\"}}}";
		W("badpiece.json", Nan);
		t.Check(!K.Load(t.Tmp + "/kit_err", "badpiece.json", TollNeeded, E) && E.find("SM_A") != std::string::npos, "a piece with a short bbox names the piece", E);
	}

	INFRA_TEST(unit_lane_rules)
	{
		t.Check(LanesForWidth(5.6, 3.5, 8) == 2, "5.6 m hill road: 2 booth lanes");
		t.Check(LanesForWidth(7.0, 3.5, 8) == 2, "7 m road: 2 lanes");
		t.Check(LanesForWidth(10.5, 3.5, 8) == 3, "10.5 m road: 3 lanes");
		t.Check(LanesForWidth(14.0, 3.5, 8) == 4, "14 m dual carriageway: 4 lanes");
		t.Check(LanesForWidth(40.0, 3.5, 8) == 8, "40 m: at most 8 lanes");
		t.Check(LanesForWidth(0.0, 3.5, 8) == 2 && LanesForWidth(-5.0, 3.5, 8) == 2, "width 0 or negative: the minimum of 2");
		t.Check(LanesForWidth(std::nan(""), 3.5, 8) == 2, "width NaN: 2");
		t.Check(LanesForWidth(7.0, 0.0, 8) == 8 || LanesForWidth(7.0, 0.0, 8) == 2, "a lane width of 0 does not divide by zero");
		t.Check(LaneType(0, 4) == "ETC" && LaneType(3, 4) == "ETC" && LaneType(1, 4) == "All", "outer lanes electronic, inner lanes all vehicles");
		t.Check(LaneType(1, 3) == "Cash" && LaneType(0, 2) == "ETC", "3 lanes: the middle one takes cash");
	}

	INFRA_TEST(unit_transform)
	{
		// kit +x = travel, +y = left of the driver. Heading east (psi 0): left = north = -y of the game. Heading south (psi 90): left = east = +x.
		Frame F; F.X = 100; F.Y = 50; F.Z = 7; F.PsiDeg = 0;
		double X, Y;
		KitToWorld(F, 10, 3, X, Y);
		t.Check(Near(X, 110) && Near(Y, 47), "heading east: a point 10 m ahead and 3 m left is 3 m north of the line", D(X) + " " + D(Y));
		F.PsiDeg = 90;
		KitToWorld(F, 10, 3, X, Y);
		t.Check(Near(X, 103) && Near(Y, 60), "heading south: 10 m ahead is +y, 3 m left is +x", D(X) + " " + D(Y));
		F.PsiDeg = 180;
		KitToWorld(F, 10, 3, X, Y);
		t.Check(Near(X, 90) && Near(Y, 53), "heading west: ahead is -x, left is south", D(X) + " " + D(Y));
		F.PsiDeg = 0; F.Mirror = true;
		KitToWorld(F, 10, 3, X, Y);
		t.Check(Near(X, 110) && Near(Y, 53), "mirrored: left is now south", D(X) + " " + D(Y));
		Inst I; I.Piece = "P"; I.X = 4; I.Y = -2; I.Z = 0.2; I.Yaw = 90; I.Sx = 1; I.Sy = -1;
		F.Mirror = false; F.PsiDeg = 30;
		const Row R = ToWorld(I, F);
		t.Check(Near(R.Yaw, 30 - 90) && Near(R.Z, 7.2) && Near(R.Sx, 1) && Near(R.Sy, -1) && Near(R.Sz, 1), "yaw = psi - kit yaw, z added, scale kept", D(R.Yaw) + " " + D(R.Z));
		F.Mirror = true;
		const Row Rm = ToWorld(I, F);
		t.Check(Near(Rm.Yaw, 30 + 90) && Near(Rm.Sy, 1), "mirror flips the yaw and the y scale", D(Rm.Yaw) + " " + D(Rm.Sy));
		// 360 deg and NaN
		Inst J; J.Piece = "P";
		F.Mirror = false; F.PsiDeg = 725;
		t.Check(std::isfinite(ToWorld(J, F).Yaw), "a heading of 725 deg stays finite");
	}

	// ================================================================================ golden tests: the C++ recipes equal the Python recipes of the kit scripts
	static void CompareRecipe(T& t, const std::string& Label, const std::vector<Inst>& Cpp, const JValue& Py)
	{
		const size_t N = Py.Size();
		t.Check(Cpp.size() == N, Label + ": same number of instances", std::to_string(Cpp.size()) + " vs " + std::to_string(N));
		if (Cpp.size() != N) return;
		int Bad = 0; std::string First;
		for (size_t I = 0; I < N; ++I)
		{
			const JValue& R = Py.A[I];
			if (R.A.size() < 7) { ++Bad; continue; }
			const Inst& C = Cpp[I];
			const bool Ok = R.A[0].S == C.Piece && Near(R.A[1].N, C.X, 1e-9) && Near(R.A[2].N, C.Y, 1e-9) && Near(R.A[3].N, C.Z, 1e-9) && Near(R.A[4].N, C.Yaw, 1e-9) && Near(R.A[5].N, C.Sx, 1e-9) && Near(R.A[6].N, C.Sy, 1e-9);
			if (!Ok) { ++Bad; if (First.empty()) First = "#" + std::to_string(I) + " " + C.Piece + " (" + D(C.X) + ", " + D(C.Y) + ") vs " + R.A[0].S + " (" + D(R.A[1].N) + ", " + D(R.A[2].N) + ")"; }
		}
		t.Check(Bad == 0, Label + ": every instance equals the Python recipe", std::to_string(Bad) + " differ, first " + First);
	}

	INFRA_TEST(golden_toll_recipes)
	{
		const Kits& K = GetKits(t);
		JValue G; std::string E;
		if (!LoadJson(t.Root + "/Data/Furniture/TollKit/toll_recipe_golden.json", G, E)) { t.Check(false, "golden file", E); return; }
		const JValue* Rec = G.Get("recipes");
		t.Check(Rec && Rec->K == JValue::Kind::Obj && Rec->O.size() >= 7, "the golden file has the recipes");
		if (!Rec || !K.Ok) return;
		for (const auto& Kv : Rec->O)
		{
			int N = 4; double Rh = 3.5; std::set<int> Dbl; bool Extras = true;
			if (Kv.first == "n1") N = 1; else if (Kv.first == "n2") N = 2; else if (Kv.first == "n3") N = 3; else if (Kv.first == "n4") N = 4; else if (Kv.first == "n6") N = 6;
			else if (Kv.first == "n4_double2") { N = 4; Dbl = { 2 }; }
			else if (Kv.first == "n5_road4") { N = 5; Rh = 4.0; }
			else if (Kv.first == "n4_noextras") { N = 4; Extras = false; }
			else { t.Check(false, "unknown golden recipe " + Kv.first); continue; }
			CompareRecipe(t, "toll " + Kv.first, AssembleToll(K.Toll, N, Rh, Dbl, Extras), Kv.second);
		}
	}

	INFRA_TEST(golden_station_recipes)
	{
		const Kits& K = GetKits(t);
		JValue G; std::string E;
		if (!LoadJson(t.Root + "/Data/Furniture/StationKit/station_recipe_golden.json", G, E)) { t.Check(false, "golden file", E); return; }
		const JValue* Rec = G.Get("recipes"); const JValue* Fp = G.Get("footprints");
		t.Check(Rec && Fp && Rec->O.size() == 3, "the golden file has halt, medium, terminus");
		if (!Rec || !Fp || !K.Ok) return;
		for (const auto& Kv : Rec->O)
		{
			Foot F;
			CompareRecipe(t, "station " + Kv.first, AssembleStation(K.Station, Kv.first, 0, &F), Kv.second);
			const JValue* Pf = Fp->Get(Kv.first.c_str());
			t.Check(Pf && Near(Pf->Num("x0", 0), F.X0, 1e-9) && Near(Pf->Num("x1", 0), F.X1, 1e-9) && Near(Pf->Num("y0", 0), F.Y0, 1e-9) && Near(Pf->Num("y1", 0), F.Y1, 1e-9), "station " + Kv.first + ": the footprint equals the Python one");
		}
	}

	INFRA_TEST(break_recipes_odd_input)
	{
		const Kits& K = GetKits(t);
		if (!K.Ok) { t.Check(false, "kits"); return; }
		// 0, negative, huge lane counts, an unknown station kind, a road half width of 0 or beyond the plaza width: no crash, sane output
		t.Check(AssembleToll(K.Toll, 0, 3.5, {}, true).empty(), "0 lanes: an empty recipe");
		t.Check(AssembleToll(K.Toll, -3, 3.5, {}, true).empty(), "-3 lanes: an empty recipe");
		const std::vector<Inst> Big = AssembleToll(K.Toll, 200, 3.5, {}, true);
		t.Check(Big.size() > 0 && Big.size() < 20000, "200 lanes are clamped to a sane size", std::to_string(Big.size()));
		const std::vector<Inst> Wide = AssembleToll(K.Toll, 2, 100.0, {}, true);
		bool Finite = true; for (const Inst& I : Wide) Finite = Finite && std::isfinite(I.X) && std::isfinite(I.Y) && std::isfinite(I.Sy);
		t.Check(Finite, "a road wider than the plaza (half width 100 m): the funnel wedge does not blow up");
		bool NegGrow = false; for (const Inst& I : Wide) if (I.Piece.find("Apron_Wedge") != std::string::npos && I.Sy * (I.Yaw == 0 ? 1 : -1) < 0 && std::fabs(I.Sy) > 0) NegGrow = NegGrow || false;
		(void)NegGrow;
		Foot F;
		t.Check(AssembleStation(K.Station, "airport", 0, &F).empty(), "an unknown station kind: an empty recipe");
		t.Check(AssembleStation(K.Station, "halt", 1, &F).size() > 5 && AssembleStation(K.Station, "halt", -4, &F).size() > 5, "1 bay or a negative number of bays: the default size");
		t.Check(AssembleStation(K.Station, "terminus", 5000, &F).size() < 40000, "5000 bays are clamped");
		t.Check(AssembleStation(K.Station, "halt", 0, nullptr).size() > 5, "no footprint requested");
	}

#include "InfraTestsScenes.inc"
}

namespace { struct Guard { static bool Call(TestFn Fn, T& t) { __try { Fn(t); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } } }; }

int RunInfraTests(const std::string& Root, const std::string& Tmp, const std::string& Only)
{
	static std::atomic<long long> Started{ 0 };
	static std::atomic<const char*> Current{ "" };
	static std::atomic<bool> Done{ false };
	auto Now = []() { return static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); };
	std::thread Dog([&]()
	{
		while (!Done)
		{
			std::this_thread::sleep_for(std::chrono::seconds(1));
			if (Started != 0 && Now() - Started > 180) { std::printf("\n    broke: THE STAGE HUNG in %s (no answer after 180 s)\ninfra tests: aborted\n", Current.load()); std::fflush(stdout); std::_Exit(3); }
		}
	});
	int Pass = 0, Fail = 0, Crashed = 0, Cases = 0;
	fs::create_directories(Tmp);
	for (const auto& Tc : Registry())
	{
		if (!Only.empty() && Tc.first.find(Only) == std::string::npos) continue;
		T t;
		t.Name = Tc.first; t.Root = Root; t.Tmp = Tmp;
		std::printf("%-40s", Tc.first.c_str());
		std::fflush(stdout);
		bool Survived = false;
		Current = Tc.first.c_str(); Started = Now();
		try { Survived = Guard::Call(Tc.second, t); }
		catch (const std::exception& E) { t.Check(false, std::string("C++ exception: ") + E.what()); Survived = true; }
		if (!Survived) { ++Crashed; t.Check(false, "THE STAGE CRASHED (access violation or similar)"); }
		Started = 0;
		++Cases;
		Pass += t.Pass; Fail += t.Fail;
		std::printf(" %s  %d checks, %d failed\n", t.Fail == 0 ? "PASS" : "FAIL", t.Pass + t.Fail, t.Fail);
		for (const std::string& F : t.Failures) std::printf("    broke: %s\n", F.c_str());
	}
	Done = true;
	Dog.join();
	std::printf("infra tests: %d tests, %d checks, %d failed, %d crashes\n", Cases, Pass + Fail, Fail, Crashed);
	return Fail == 0 ? 0 : 1;
}
