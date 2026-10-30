// Unit tests, integration tests and break tests of the sign stage (Plugins/HtsWorldGen/.../HtsSigns*.cpp), run by `run_sign_tests.bat` (no Unreal needed).
// The integration and break tests build a small synthetic map in a temp folder (a net_prepared.json, a places.json, a ground function), run the real stage on it with the real sign kit and read the files it writes.
// Every break attempt (engineering rules 4 and 5) stays here as a regression test: what it tried and what it did is in the comment above it.
//   SignsMain --tests [--root <project>] [--tmp <folder>] [--only <text>]

#include "HtsSigns.h"
#include "HtsSignsGantry.h"
#include "HtsSignsInput.h"
#include "HtsSignsJson.h"
#include "HtsSignsNet.h"
#include "HtsSignsText.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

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
using namespace HtsSigns;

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
#define SIGN_TEST(Name) static void Test_##Name(T& t); static Reg Reg_##Name(#Name, &Test_##Name); static void Test_##Name(T& t)

	std::string D(double V, int N = 3) { char B[64]; std::snprintf(B, sizeof(B), "%.*f", N, V); return B; }

	// ================================================================================ a synthetic map
	struct FRoad { int64_t Uid; int Cls; double Width; bool Bridge, Tunnel; std::string Ref; std::vector<std::array<double, 3>> Pts; };
	struct FJunction { double X, Y, Z, R; std::vector<std::array<int64_t, 2>> Arms; };
	struct FPlace { int64_t Id; std::string Name, Type, Hi, Ele; long long Pop; double X, Y; };

	struct Scene
	{
		std::vector<FRoad> Roads;
		std::vector<FJunction> Junctions;
		std::vector<FPlace> Places;
		std::function<double(double, double)> Ground = [](double, double) { return 100.0; };
		double Lat0 = 29.95, Lon0 = 79.3;

		/** A straight road with a point about every 5 m, 30 cm above the ground at 100 m. */
		void Line(int64_t Uid, int Cls, double Width, double X0, double Y0, double X1, double Y1, const std::string& Ref = std::string(), bool Bridge = false, bool Tunnel = false)
		{
			FRoad R{ Uid, Cls, Width, Bridge, Tunnel, Ref, {} };
			const double L = std::hypot(X1 - X0, Y1 - Y0);
			const int N = std::max(1, static_cast<int>(std::ceil(L / 5.0)));
			for (int I = 0; I <= N; ++I) { const double F = static_cast<double>(I) / N; R.Pts.push_back({ X0 + (X1 - X0) * F, Y0 + (Y1 - Y0) * F, 100.3 }); }
			Roads.push_back(std::move(R));
		}
		void Junction(double X, double Y, std::vector<std::array<int64_t, 2>> Arms, double R = 5.0) { Junctions.push_back({ X, Y, 100.3, R, std::move(Arms) }); }
		void Place(int64_t Id, const std::string& Name, const std::string& Type, double X, double Y, long long Pop = 0, const std::string& Hi = std::string()) { Places.push_back({ Id, Name, Type, Hi, std::string(), Pop, X, Y }); }

		std::string NetJson() const
		{
			std::string J = "{\"roads\": [";
			for (size_t I = 0; I < Roads.size(); ++I)
			{
				const FRoad& R = Roads[I];
				if (I) J += ", ";
				J += "{\"uid\": " + std::to_string(R.Uid) + ", \"cls\": " + std::to_string(R.Cls) + ", \"width\": " + D(R.Width) + ", \"bridge\": " + (R.Bridge ? "true" : "false") + ", \"tunnel\": " + (R.Tunnel ? "true" : "false") + ", \"ref\": \"" + R.Ref + "\", \"pts\": [";
				for (size_t K = 0; K < R.Pts.size(); ++K) { if (K) J += ", "; J += "[" + D(R.Pts[K][0]) + ", " + D(R.Pts[K][1]) + ", " + D(R.Pts[K][2]) + "]"; }
				J += "]}";
			}
			J += "], \"junctions\": [";
			for (size_t I = 0; I < Junctions.size(); ++I)
			{
				const FJunction& Jn = Junctions[I];
				if (I) J += ", ";
				J += "{\"x\": " + D(Jn.X) + ", \"y\": " + D(Jn.Y) + ", \"z\": " + D(Jn.Z) + ", \"r\": " + D(Jn.R) + ", \"core_r\": " + D(Jn.R) + ", \"arms\": [";
				for (size_t K = 0; K < Jn.Arms.size(); ++K) { if (K) J += ", "; J += "[" + std::to_string(Jn.Arms[K][0]) + ", " + std::to_string(Jn.Arms[K][1]) + "]"; }
				J += "]}";
			}
			return J + "]}";
		}

		static std::string Esc(const std::string& S)
		{
			std::string O;
			for (const char C : S)
			{
				if (C == '"') O += "\\\"";
				else if (C == '\\') O += "\\\\";
				else if (C == '\n') O += "\\n";
				else if (C == '\t') O += "\\t";
				else O.push_back(C);
			}
			return O;
		}

		std::string PlacesJson() const
		{
			const double MLat = 110574.0, MLon = 111320.0 * std::cos(Lat0 * (3.14159265358979323846 / 180.0));
			std::string J = "{\n \"version\": 0.6,\n \"elements\": [\n";
			for (size_t I = 0; I < Places.size(); ++I)
			{
				const FPlace& P = Places[I];
				const double Lat = Lat0 - P.Y * 19.0 / MLat, Lon = Lon0 + P.X * 19.0 / MLon;
				J += "{\"type\":\"node\",\"id\":" + std::to_string(P.Id) + ",\"lat\":" + D(Lat, 7) + ",\"lon\":" + D(Lon, 7) + ",\"tags\":{\"name\":\"" + Esc(P.Name) + "\",\"place\":\"" + P.Type + "\"";
				if (!P.Hi.empty()) J += ",\"name:hi\":\"" + Esc(P.Hi) + "\"";
				if (P.Pop > 0) J += ",\"population\":\"" + std::to_string(P.Pop) + "\"";
				if (!P.Ele.empty()) J += ",\"ele\":\"" + P.Ele + "\"";
				J += "}}";
				J += I + 1 < Places.size() ? ",\n" : "\n";
			}
			return J + " ]\n}\n";
		}
	};

	/** The T junction every test starts from: an NH along y = 0 (two roads, 1.5 km each), a district road leaving north at x = 0, a city at either end of the NH and a town at the end of the district road. */
	Scene Base()
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, 0, 0, "NH 9");
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Line(3, 2, 6.0, 0, 0, 0, -1200);
		S.Junction(0, 0, { { 1, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(101, "Eastville", "city", 1400, 12, 100000);
		S.Place(102, "Westville", "city", -1400, 12, 90000);
		S.Place(103, "Northtown", "town", 6, -1100, 20000);
		return S;
	}

	struct Out
	{
		bool Ok = false;
		Result Res;
		std::string Dir, Error, Log;
		JValue Manifest;
		bool HaveManifest = false;
		int Signs() const { const JValue* S = HaveManifest ? Manifest.Get("signs") : nullptr; return S ? static_cast<int>(S->A.size()) : -1; }
		int Count(const std::string& Type) const
		{
			int N = 0;
			if (const JValue* S = HaveManifest ? Manifest.Get("signs") : nullptr) for (const JValue& E : S->A) if (E.Str("type") == Type) ++N;
			return N;
		}
	};

	void WriteText(const fs::path& P, const std::string& Text) { fs::create_directories(P.parent_path()); std::ofstream F(P, std::ios::binary); F << Text; }

	Options OptionsFor(const T& t, const std::string& Case, const Scene& S)
	{
		const fs::path Dir = fs::path(t.Tmp) / Case;
		Options O;
		O.Region = "test"; O.HaveCenter = true; O.Lat0 = S.Lat0; O.Lon0 = S.Lon0;
		O.NetFile = (Dir / "net_prepared.json").string();
		O.OsmDir = (Dir / "osm").string();
		O.KitDir = (fs::path(t.Root) / "Data/Furniture/SignKit").string();
		O.OutDir = (Dir / "out").string();
		O.HindiCacheFile = (Dir / "out" / "hindi_cache.json").string();
		O.Hindi = false;
		O.GroundFn = S.Ground;
		return O;
	}

	/** Writes the scene, runs the stage (the options may be changed by Tweak) and reads the manifest. */
	Out RunScene(T& t, const std::string& Case, const Scene& S, const std::function<void(Options&)>& Tweak = nullptr, bool WriteNet = true, bool WritePlaces = true)
	{
		const fs::path Dir = fs::path(t.Tmp) / Case;
		std::error_code Ec;
		fs::remove_all(Dir, Ec);
		fs::create_directories(Dir / "osm", Ec);
		if (WriteNet) WriteText(Dir / "net_prepared.json", S.NetJson());
		if (WritePlaces) WriteText(Dir / "osm" / "places.json", S.PlacesJson());
		Options O = OptionsFor(t, Case, S);
		if (Tweak) Tweak(O);
		Out R;
		R.Dir = O.OutDir;
		R.Ok = HtsSigns::Run(O, R.Res, [&](const std::string& L) { R.Log += L + "\n"; });
		R.Error = R.Res.Error;
		std::string Text, E;
		if (ReadFile((fs::path(O.OutDir) / "signs_manifest.json").string(), Text)) R.HaveManifest = ParseJson(Text.data(), Text.size(), R.Manifest, E);
		return R;
	}

	/** The files of a run parse as JSON (an empty run still writes valid, empty files). */
	bool JsonFilesValid(const Out& R, std::string& Bad)
	{
		for (const char* F : { "signs_manifest.json", "signs_instances.json", "signs_cells.json", "hindi_words.json", "signs_unplaced.json", "signs_report.json", "signs_audit.json" })
		{
			std::string Text, E;
			JValue V;
			if (!ReadFile((fs::path(R.Dir) / F).string(), Text) || !ParseJson(Text.data(), Text.size(), V, E)) { Bad = F; return false; }
		}
		return true;
	}

	AuditReport AuditOf(const T& t, const std::string& Case, const Scene& S, const Out& R)
	{
		AuditReport A;
		const Options O = OptionsFor(t, Case, S);
		HtsSigns::Audit(O, (fs::path(R.Dir) / "signs_manifest.json").string(), A, nullptr);
		return A;
	}

	bool SameFile(const std::string& A, const std::string& B)
	{
		std::string X, Y;
		return ReadFile(A, X) && ReadFile(B, Y) && X == Y;
	}

	// ================================================================================ unit tests
	SIGN_TEST(unit_numbers)
	{
		// Python's floor division (the index cells of the reference): -0.5 // 64 = -1, 128 // 64 = 2, 63.9999 // 64 = 0
		t.Check(FloorDiv(-0.5, 64.0) == -1.0 && FloorDiv(128.0, 64.0) == 2.0 && FloorDiv(63.9999, 64.0) == 0.0 && FloorDiv(-64.0, 64.0) == -1.0, "FloorDiv follows Python");
		// np.interp: clamped at both ends, linear inside
		const std::vector<double> X = { 0.0, 10.0, 20.0 }, Y = { 0.0, 5.0, 25.0 };
		t.Check(Interp(-5.0, X, Y) == 0.0 && Interp(25.0, X, Y) == 25.0 && Interp(15.0, X, Y) == 15.0 && Interp(10.0, X, Y) == 5.0, "Interp clamps and interpolates");
		// Python's round(x, n): half to even on the exact binary value
		t.Check(RoundN(2.675, 2) == 2.67 && RoundN(0.125, 2) == 0.12 && RoundN(0.375, 2) == 0.38 && RoundN(-1.005, 2) == -1.0 && RoundN(123.456, 1) == 123.5, "RoundN follows Python");
		t.Check(std::string(ArrowOf(0)) == "U" && std::string(ArrowOf(21.9)) == "U" && std::string(ArrowOf(22)) == "UR" && std::string(ArrowOf(-61.9)) == "UL" && std::string(ArrowOf(62)) == "R" && std::string(ArrowOf(-179)) == "L" && std::string(ArrowOf(180)) == "R", "ArrowOf thresholds 22 / 62 deg");
		double V = 0.0;
		t.Check(ParseFloatStrict(" 1540 ", V) && V == 1540.0 && ParseFloatStrict("-3.5e1", V) && V == -35.0 && !ParseFloatStrict("1540 m", V) && !ParseFloatStrict("", V) && !ParseFloatStrict("nan x", V), "ParseFloatStrict accepts numbers only");
		t.Check(ParsePopulation("12000;13000") == 12000 && ParsePopulation("about 5") == 5 && ParsePopulation("none") == 0 && ParsePopulation("") == 0, "ParsePopulation takes the first number");
	}

	SIGN_TEST(unit_text)
	{
		t.Check(Sha1Hex4("abc") == "a999" && Sha1Hex4("") == "da39", "SHA-1 of abc and of the empty text", Sha1Hex4("abc"));
		t.Check(CleanBoardText("  Haldwani ") == "Haldwani" && CleanBoardText("Foo\"Bar") == "FooBar" && CleanBoardText("Ab-c (d)/e & f, g.") == "Ab-c (d)/e & f, g.", "CleanBoardText keeps the board alphabet");
		t.Check(CleanBoardText("\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80").empty(), "Devanagari is not Latin board text");
		t.Check(Fold("Nainital  Road!") == "nainital road" && Fold("  A--B ") == "a b" && Fold("") == "", "Fold lower-cases and collapses");
		t.Check(IsUpperAscii("NAINITAL") && !IsUpperAscii("Nainital") && TitleAscii("NEW TEHRI") == "New Tehri", "Python isupper / title for ASCII");
		t.Check(NormRef("NH109K") == "NH 109K" && NormRef("nh 09") == "NH 9" && NormRef("SH 5") == "SH 5" && NormRef("MDR 12").empty() && NormRef("").empty(), "NormRef", NormRef("nh 09"));
		t.Check(IsLatinText("Haldwani") && !IsLatinText("\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80"), "IsLatinText");
	}

	SIGN_TEST(unit_json)
	{
		JValue V;
		std::string E;
		const std::string Doc = "{\"a\": [1, 2.5, -3], \"b\": [[1, 2], [3, 4]], \"c\": \"x\\\"y\", \"d\": null, \"e\": true, \"f\": [], \"g\": 12.0}";
		t.Check(ParseJson(Doc.data(), Doc.size(), V, E), "a valid document parses", E);
		t.Check(V.Get("a") && V.Get("a")->K == JValue::Kind::Nums && V.Get("a")->V.size() == 3 && V.Get("b") && V.Get("b")->K == JValue::Kind::Mat && V.Get("b")->Stride == 2, "number lists are flat vectors, equal-length lists a matrix");
		t.Check(V.Str("c") == "x\"y" && V.Flag("e") && V.Get("d") && V.Get("d")->K == JValue::Kind::Null && V.Num("g", 0) == 12.0, "string escapes, bool, null, number");
		std::string Out;
		Serialize(V, Out, false);
		JValue Back;
		t.Check(ParseJson(Out.data(), Out.size(), Back, E) && Back.Str("c") == "x\"y" && Back.Get("b") && Back.Get("b")->Stride == 2, "a serialised document parses again", Out.substr(0, 80));
		for (const char* Bad : { "", "{", "{\"a\": }", "[1, 2", "{\"a\": 1,}", "nul", "{\"a\": \"x}" })
		{
			JValue X; std::string Er;
			t.Check(!ParseJson(Bad, std::strlen(Bad), X, Er), std::string("a broken document is refused: ") + Bad);
		}
		// lists that are not plain: a number list that goes on with other values, rows of different lengths, empty rows
		for (const char* Mixed : { "[1, \"a\", null]", "[1, [2]]", "[[1, 2], 3]", "[[1, 2], [3]]", "[[1, 2], [3, 4, 5]]", "[null, 1]", "[true, 2, false]", "[[], []]", "[1.5, {\"a\": 1}]" })
		{
			JValue X; std::string Er;
			t.Check(ParseJson(Mixed, std::strlen(Mixed), X, Er) && X.K == JValue::Kind::Arr, std::string("a mixed list parses as a list: ") + Mixed, Er);
		}
		std::string Big = "[";
		for (int I = 0; I < 200000; ++I) { if (I) Big += ","; Big += std::to_string(I) + ".5"; }
		Big += "]";
		JValue BigV; std::string BE;
		t.Check(ParseJson(Big.data(), Big.size(), BigV, BE) && BigV.K == JValue::Kind::Nums && BigV.V.size() == 200000, "200,000 numbers parse as one vector");
		std::string Deep(5000, '[');
		Deep += std::string(5000, ']');
		JValue DV; std::string DE;
		ParseJson(Deep.data(), Deep.size(), DV, DE);        // must return (true or false), not overflow the stack
		t.Check(true, "5,000 nested lists do not crash the parser");
	}

	// ================================================================================ integration: the stage on a small map
	SIGN_TEST(integration_base_map)
	{
		const Scene S = Base();
		const Out R = RunScene(t, "base", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "every output file is valid JSON", Bad);
		t.Check(R.Count("dir") >= 1, "the T junction gets a direction board", "dir " + std::to_string(R.Count("dir")) + ", town " + std::to_string(R.Count("town")) + ", route " + std::to_string(R.Count("route")));
		t.Check(R.Count("town") >= 2, "the cities at the ends get town boards", std::to_string(R.Count("town")));
		const AuditReport A = AuditOf(t, "base", S, R);
		t.Check(A.CriticalFailed() == 0 && A.Failed() == 0, "the acceptance tests SG01-SG12 pass on the result", AuditTable(A).substr(0, 600));
		t.Check(R.Res.AuditCritical == 0, "the run's own audit found nothing critical");
		// no sign stands on a road: the audit says it, here the plain geometry too: every board is more than 3 m from the NH centre line
		bool Clear = true;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) if (std::fabs(E.Num("y", 0.0)) < 3.0 + 3.6 && std::fabs(E.Num("x", 0.0)) < 1500.0 && E.Str("type") != "route") Clear = false;
		t.Check(Clear, "no board within 6.6 m of the NH centre line");
	}

	// BREAK: the same stage twice (and a third time into the same folder, over the old files): the output must be identical, byte for byte except the time stamp in the manifest.
	SIGN_TEST(break_twice_identical)
	{
		const Scene S = Base();
		const Out A = RunScene(t, "twice_a", S);
		const Out B = RunScene(t, "twice_b", S);
		t.Check(A.Ok && B.Ok, "both runs finish");
		for (const char* F : { "signs_instances.json", "signs_cells.json", "signs_unplaced.json", "hindi_words.json" })
			t.Check(SameFile(A.Dir + "/" + F, B.Dir + "/" + F), std::string(F) + " is identical");
		std::string MA, MB, E;
		ReadFile(A.Dir + "/signs_manifest.json", MA); ReadFile(B.Dir + "/signs_manifest.json", MB);
		auto Strip = [](std::string S2) { for (const char* Key : { "\"generated\"", "\"net\"", "\"ground\"", "\"osm\"" }) { const size_t P = S2.find(Key); if (P != std::string::npos) { const size_t Q = S2.find('\n', P); S2.erase(P, Q - P); } } return S2; };
		t.Check(!MA.empty() && Strip(MA) == Strip(MB), "signs_manifest.json is identical apart from the time stamp and the paths of the inputs");
		// the same folder again: the files are replaced, not appended to
		Scene S2 = Base();
		Options O = OptionsFor(t, "twice_a", S2);
		Result Res;
		const bool Ok = HtsSigns::Run(O, Res, nullptr);
		t.Check(Ok && SameFile(A.Dir + "/signs_instances.json", B.Dir + "/signs_instances.json"), "a run over the files of an earlier run gives the same instances");
	}

	// BREAK: a network without any junction (two roads that only touch, free ends everywhere): no direction board can exist, nothing may crash, the town boards may.
	SIGN_TEST(break_zero_junctions)
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, 0, 0, "NH 9");
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Place(101, "Eastville", "city", 1400, 12, 100000);
		S.Place(102, "Westville", "city", -1400, 12, 90000);
		const Out R = RunScene(t, "zero_junctions", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(R.Count("dir") == 0, "no direction board without a junction", std::to_string(R.Count("dir")));
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "the files are valid JSON", Bad);
		t.Check(AuditOf(t, "zero_junctions", S, R).CriticalFailed() == 0, "the audit is clean");
	}

	// BREAK: an empty network (no road, no junction, no place): the stage must say 0 signs and write valid empty files, not crash on an empty array.
	SIGN_TEST(break_empty_network)
	{
		const Scene S;
		const Out R = RunScene(t, "empty_net", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(R.Signs() == 0, "0 signs", std::to_string(R.Signs()));
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "the files are valid JSON", Bad);
		t.Check(R.Res.Dir == 0 && R.Res.Town == 0 && R.Res.Route == 0, "the counts are 0");
	}

	// BREAK: the whole NH is a tunnel (and the district road a bridge): a board on or beside a structure is wrong, so every spot of the direction boards must be refused for that reason.
	SIGN_TEST(break_tunnel_only)
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, 0, 0, "NH 9", false, true);
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9", false, true);
		S.Line(3, 2, 6.0, 0, 0, 0, -1200, "", true, false);
		S.Junction(0, 0, { { 1, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(101, "Eastville", "city", 1400, 12, 100000);
		S.Place(102, "Westville", "city", -1400, 12, 90000);
		S.Place(103, "Northtown", "town", 6, -1100, 20000);
		const Out R = RunScene(t, "tunnel_only", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(R.Count("dir") == 0 && R.Count("route") == 0, "no direction board and no shield on a tunnel or a deck", "dir " + std::to_string(R.Count("dir")) + " route " + std::to_string(R.Count("route")));
		t.Check(R.Count("town") == 0, "no town board on a tunnel or deck", std::to_string(R.Count("town")));
		t.Check(R.Log.find("bridge / tunnel") != std::string::npos, "the report names the reason: bridge / tunnel");
	}

	// BREAK: a bridge deck where the best spot of the approach lies (the NH is a deck from 60 to 400 m before the junction, 100 m is the preferred distance): the board has to move, not stand on the deck.
	SIGN_TEST(break_deck_where_the_spot_is)
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, -420, 0, "NH 9");
		S.Line(4, 0, 7.2, -420, 0, -60, 0, "NH 9", true, false);
		S.Line(5, 0, 7.2, -60, 0, 0, 0, "NH 9");
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Line(3, 2, 6.0, 0, 0, 0, -1200);
		S.Junction(-420, 0, { { 1, 1 }, { 4, 0 } });
		S.Junction(-60, 0, { { 4, 1 }, { 5, 0 } });
		S.Junction(0, 0, { { 5, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(101, "Eastville", "city", 1400, 12, 100000);
		S.Place(102, "Westville", "city", -1400, 12, 90000);
		S.Place(103, "Northtown", "town", 6, -1100, 20000);
		const Out R = RunScene(t, "deck_spot", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		bool OnDeck = false;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) { const double X = E.Num("x", 0.0), Y = E.Num("y", 0.0); if (X > -432 && X < -48 && std::fabs(Y) < 20.0) OnDeck = true; }
		t.Check(!OnDeck, "no board on or within 12 m of the deck");
		const AuditReport A = AuditOf(t, "deck_spot", S, R);
		t.Check(A.CriticalFailed() == 0, "SG03 / SG10: none on a deck, none within 12 m of its mouth", AuditTable(A).substr(0, 500));
	}

	// BREAK: a road that changes class half way (NH 7.2 m to MDR 6 m to ODR 5.6 m, each a road of its own meeting at 2-arm joints): the walk through the joints must not stop or crash and the boards stand beside the right road.
	SIGN_TEST(break_class_change)
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, -700, 0, "NH 9");
		S.Line(4, 2, 6.0, -700, 0, -300, 0);
		S.Line(5, 3, 5.6, -300, 0, 0, 0);
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Line(3, 2, 6.0, 0, 0, 0, -1200);
		S.Junction(-700, 0, { { 1, 1 }, { 4, 0 } });
		S.Junction(-300, 0, { { 4, 1 }, { 5, 0 } });
		S.Junction(0, 0, { { 5, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(101, "Eastville", "city", 1400, 12, 100000);
		S.Place(102, "Westville", "city", -1400, 12, 90000);
		S.Place(103, "Northtown", "town", 6, -1100, 20000);
		const Out R = RunScene(t, "class_change", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		const AuditReport A = AuditOf(t, "class_change", S, R);
		t.Check(A.CriticalFailed() == 0 && A.Failed() == 0, "the acceptance tests pass", AuditTable(A).substr(0, 500));
	}

	// BREAK: a place without a Hindi name, with the Hindi switch on and no cache and no shaping script: the board is English only, the stage does not fail.
	SIGN_TEST(break_place_without_hindi)
	{
		Scene S = Base();
		S.Places[0].Hi = "\xE0\xA4\xAA\xE0\xA5\x82\xE0\xA4\xB0\xE0\xA5\x8D\xE0\xA4\xB5";       // Eastville has a Hindi name, the others have none; nothing can shape it (no cache, no script)
		const Out R = RunScene(t, "no_hindi", S, [](Options& O) { O.Hindi = true; });
		t.Check(R.Ok, "the stage runs with the Hindi switch on and nothing to shape the words", R.Error);
		bool AnyBilingual = false;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) if (E.Flag("bilingual")) AnyBilingual = true;
		t.Check(!AnyBilingual && R.Count("dir") >= 1, "every board is English only", std::to_string(R.Count("dir")));
		t.Check(R.Log.find("WARNING") != std::string::npos || R.Log.find("Hindi words shaped: 0") != std::string::npos, "the log says that the word stays Latin");
	}

	// BREAK: two towns with the same name (20 km apart: both stay) and a third of that name 5 m from the first (a duplicate node: dropped): each real town gets its boards, the duplicate does not double them.
	SIGN_TEST(break_same_name_twice)
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, 0, 0, "NH 9");
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Line(3, 2, 6.0, 0, 0, 0, -1200);
		S.Junction(0, 0, { { 1, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(201, "Rampur", "town", 900, 10, 40000);
		S.Place(202, "Rampur", "town", -900, 10, 40000);
		S.Place(203, "Rampur", "town", 905, 12, 1000);           // 5 m from the first: the same place
		S.Place(204, "Eastville", "city", 1450, 12, 100000);
		const Out R = RunScene(t, "same_name", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		int Rampur = 0;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) if (E.Str("type") == "town" && E.Str("name") == "Rampur") ++Rampur;
		t.Check(Rampur >= 2 && Rampur <= 4, "the two towns of that name have boards, the duplicate node adds none (2 towns x at most 2 sides)", std::to_string(Rampur));
		std::set<std::string> Ids;
		bool UniqueIds = true;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) UniqueIds = Ids.insert(E.Str("id")).second && UniqueIds;
		t.Check(UniqueIds, "every sign has its own id");
	}

	// BREAK: no candidate spot at all: ground that is a saw tooth (the two posts of every board stand on ground that differs by metres): 100 % unplaced. The stage must finish, report why, and write empty valid files.
	SIGN_TEST(break_all_unplaced)
	{
		Scene S = Base();
		S.Ground = [](double X, double Y) { return 100.0 + 6.0 * std::sin(X * 1.7) + 6.0 * std::cos(Y * 2.3); };
		const Out R = RunScene(t, "all_unplaced", S, [](Options& O) { O.NoRouteMarkers = true; });       // a shield stands on one post: the saw tooth does not stop it, the markers are left out
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(R.Signs() == 0, "0 signs", std::to_string(R.Signs()));
		t.Check(R.Res.Unplaced > 0, "the unplaced approaches are listed", std::to_string(R.Res.Unplaced));
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "the files are valid JSON", Bad);
		std::string Inst;
		ReadFile(R.Dir + "/signs_instances.json", Inst);
		t.Check(Inst == "{}", "signs_instances.json is an empty object", Inst.substr(0, 40));
		const AuditReport A = AuditOf(t, "all_unplaced", S, R);
		t.Check(A.Signs == 0 && A.CriticalFailed() == 0, "the audit of an empty manifest is clean");
	}

	// BREAK: files that are not what they should be. The stage must answer with an error text, never crash and never write a half result (one test per case: a crash names its case).
	void BadNet(T& t, const char* Case, const std::string& NetText, const char* What)
	{
		const Scene S = Base();
		const fs::path Dir = fs::path(t.Tmp) / Case;
		std::error_code Ec; fs::remove_all(Dir, Ec); fs::create_directories(Dir / "osm", Ec);
		WriteText(Dir / "net_prepared.json", NetText);
		WriteText(Dir / "osm" / "places.json", S.PlacesJson());
		Options O = OptionsFor(t, Case, S);
		Result Res;
		const bool Ok = HtsSigns::Run(O, Res, nullptr);
		t.Check(!Ok && !Res.Error.empty(), std::string(What) + ": an error, not a crash", Res.Error);
	}
	SIGN_TEST(break_no_net_file) { const Scene S = Base(); const Out R = RunScene(t, "no_net_file", S, nullptr, false, true); t.Check(!R.Ok && !R.Error.empty(), "no network file: an error", R.Error); }
	SIGN_TEST(break_no_places_file) { const Scene S = Base(); const Out R = RunScene(t, "no_places_file", S, nullptr, true, false); t.Check(!R.Ok && !R.Error.empty(), "no places.json: an error", R.Error); }
	SIGN_TEST(break_net_cut_in_the_middle) { BadNet(t, "net_cut", "{\"roads\": [{\"uid\": 1, \"pts\": [[0, 0, ", "a network file cut in the middle"); }
	SIGN_TEST(break_net_is_a_list) { BadNet(t, "net_list", "[1, 2, 3]", "a network file that is a list"); }
	SIGN_TEST(break_net_is_empty) { BadNet(t, "net_empty", "", "an empty network file"); }
	SIGN_TEST(break_net_without_roads) { BadNet(t, "net_no_roads", "{\"junctions\": []}", "a network without a roads list"); }
	SIGN_TEST(break_net_wrong_types) { BadNet(t, "net_wrong_types", "{\"roads\": \"x\", \"junctions\": 5}", "roads and junctions of the wrong type"); }
	SIGN_TEST(break_no_kit)
	{
		const Scene S = Base();
		const fs::path Dir = fs::path(t.Tmp) / "no_kit";
		std::error_code Ec; fs::remove_all(Dir, Ec); fs::create_directories(Dir / "osm", Ec);
		WriteText(Dir / "net_prepared.json", S.NetJson()); WriteText(Dir / "osm" / "places.json", S.PlacesJson());
		Options O = OptionsFor(t, "no_kit", S);
		O.KitDir = (fs::path(t.Tmp) / "no_such_kit").string();
		Result Res;
		t.Check(!HtsSigns::Run(O, Res, nullptr) && !Res.Error.empty(), "no sign kit: an error", Res.Error);
	}
	SIGN_TEST(break_missing_manifest_and_compare)
	{
		const Scene S = Base();
		AuditReport A;
		const Options O = OptionsFor(t, "no_manifest", S);
		t.Check(!HtsSigns::Audit(O, (fs::path(t.Tmp) / "no_such_manifest.json").string(), A, nullptr), "the audit of a missing manifest says so");
		t.Check(HtsSigns::Compare((fs::path(t.Tmp) / "nope_a.json").string(), (fs::path(t.Tmp) / "nope_b.json").string(), 0.05, nullptr) < 0, "comparing two missing manifests answers -1");
	}

	// BREAK: the output folder cannot be made (its parent is a file). The stage used to answer true and write nothing: it must say that it could not write.
	SIGN_TEST(break_output_folder_blocked)
	{
		const Scene S = Base();
		const fs::path Block = fs::path(t.Tmp) / "blocked_out.txt";
		std::error_code Ec;
		fs::create_directories(t.Tmp, Ec);
		WriteText(Block, "a file where a folder should be");
		const Out R = RunScene(t, "blocked", S, [&](Options& O) { O.OutDir = (Block / "out").string(); O.HindiCacheFile = (Block / "out" / "cache.json").string(); });
		t.Check(!R.Ok && !R.Error.empty(), "an output folder that cannot be made is an error", R.Error);
	}

	// BREAK: odd roads in the network: a road of one point, a road of zero length, two roads with the same uid, an arm that names a road that does not exist, a road with NaN-like huge coordinates,
	// a junction with one arm. None of them may crash the stage.
	SIGN_TEST(break_odd_roads)
	{
		Scene S = Base();
		S.Roads.push_back({ 10, 0, 7.2, false, false, "NH 9", { { 50.0, 50.0, 100.3 } } });                       // one point
		S.Roads.push_back({ 11, 0, 7.2, false, false, "NH 9", { { 60.0, 60.0, 100.3 }, { 60.0, 60.0, 100.3 } } });  // zero length
		S.Roads.push_back({ 12, 2, 6.0, false, false, "", {} });                                                    // no points at all
		S.Roads.push_back({ 1, 0, 7.2, false, false, "NH 9", { { 700.0, 400.0, 100.3 }, { 800.0, 400.0, 100.3 } } });  // a second road with uid 1
		S.Roads.push_back({ 13, 2, 6.0, false, false, "", { { 5.0e4, 5.0e4, 0.0 }, { 5.0e4 + 10.0, 5.0e4, 0.0 } } }); // 50 km outside the map (still a possible number)
		S.Junction(300, 300, { { 999, 0 }, { 10, 0 } });                                                              // an arm that names no road, and a one-arm junction
		S.Junction(400, 400, { { 3, 1 } });
		const Out R = RunScene(t, "odd_roads", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "the files are valid JSON", Bad);
		t.Check(R.Count("dir") >= 0, "the manifest could be read");
	}

	// BREAK: hostile place names: quotes, backslashes, a newline, markup, a very long name, only non-Latin letters, an emoji, an empty name, a name of only punctuation.
	// The names go into JSON files read by the import: they must come out escaped or cleaned, and the files must stay valid.
	SIGN_TEST(break_hostile_names)
	{
		Scene S = Base();
		S.Places.clear();
		S.Place(101, "Eastville", "city", 1400, 12, 100000);
		S.Place(111, "Ev\"il\\ Town", "town", 1000, 12, 30000);
		S.Place(112, "Line\nBreak", "town", -1000, 12, 30000);
		S.Place(113, "<script>alert(1)</script>", "town", -700, 12, 30000);
		S.Place(114, std::string(300, 'A') + "bc", "town", 700, 12, 30000);
		S.Place(115, "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80", "town", -500, 12, 30000);
		S.Place(116, "\xF0\x9F\x98\x80 Smile", "town", 500, 12, 30000);
		S.Place(117, "", "town", 300, 12, 30000);
		S.Place(118, "...", "town", -300, 12, 30000);
		S.Place(119, "Caf\xC3\xA9 \xC3\x9C" "ber", "town", 200, 12, 30000);
		const Out R = RunScene(t, "hostile_names", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "every output file is valid JSON", Bad);
		bool Raw = false;
		if (const JValue* Ss = R.Manifest.Get("signs"))
			for (const JValue& E : Ss->A)
			{
				const std::string N = E.Str("name");
				if (N.find('"') != std::string::npos || N.find('\\') != std::string::npos || N.find('\n') != std::string::npos || N.find('<') != std::string::npos || N.size() > 120) Raw = true;
			}
		t.Check(!Raw, "no quote, backslash, newline, markup or 300-letter name reaches a sign");
	}

	// BREAK: places at the border of the map, at the limit of the inside margin and outside it, and a place exactly on a road end.
	SIGN_TEST(break_places_at_the_border)
	{
		Scene S = Base();
		S.Place(121, "Borderville", "city", 8100, 10, 100000);          // inside the 40 m margin of the +-8128 square: dropped
		S.Place(122, "Faraway", "city", 9000, 10, 100000);              // outside
		S.Place(123, "Cornerton", "city", -8090, -8090, 100000);
		S.Place(124, "OnTheRoad", "town", 700, 0, 30000);
		const Out R = RunScene(t, "border_places", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		bool Far = false;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) { const std::string N = E.Str("name"); if (N == "Borderville" || N == "Faraway") Far = true; }
		t.Check(!Far, "a place outside the map (or inside the 40 m margin) gets no board");
		t.Check(R.Log.find("places: 4 ") != std::string::npos, "the log counts the 4 places inside the map (three of the base map and the one on the road; the 3 outside the margin are left out)");
	}

	// BREAK: an NH without a ref and no OSM roads file to take it from: the shield / ref logic must cope (the road simply has no shield).
	SIGN_TEST(break_nh_without_ref)
	{
		Scene S = Base();
		for (FRoad& R : S.Roads) R.Ref.clear();
		const Out R = RunScene(t, "no_ref", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(R.Count("route") == 0, "no shield for a road without a ref", std::to_string(R.Count("route")));
		const AuditReport A = AuditOf(t, "no_ref", S, R);
		t.Check(A.CriticalFailed() == 0, "the audit is clean", AuditTable(A).substr(0, 400));
	}

	// BREAK: the overrides file and the Hindi cache are broken (not JSON, a list instead of an object, a number where a name should be): the stage goes on with defaults.
	SIGN_TEST(break_bad_side_files)
	{
		const Scene S = Base();
		const fs::path OvDir = fs::path(t.Tmp) / "side_files";
		std::error_code Ec; fs::create_directories(OvDir, Ec);
		const std::string Cases[] = { "not json at all", "[1, 2, 3]", "{\"importance\": [1], \"hindi\": 5, \"skip\": {\"a\": 1}}", "{\"importance\": {\"Eastville\": \"high\"}}" };
		int K = 0;
		for (const std::string& C : Cases)
		{
			const fs::path Ov = OvDir / ("overrides" + std::to_string(K++) + ".json");
			WriteText(Ov, C);
			const Out R = RunScene(t, "side_" + std::to_string(K), S, [&](Options& O) { O.OverridesFile = Ov.string(); O.Hindi = true; WriteText(O.HindiCacheFile, "{{{ broken"); });
			// RunScene wipes the case folder before it writes: the cache is written by the Tweak, after that, in the output folder
			t.Check(R.Ok, "overrides case " + std::to_string(K) + " (" + C.substr(0, 20) + "): the stage runs", R.Error);
		}
	}

	// BREAK: the bounding box that excludes everything, and a box of zero size.
	SIGN_TEST(break_bbox)
	{
		const Scene S = Base();
		Out R = RunScene(t, "bbox_none", S, [](Options& O) { O.HaveBBox = true; O.BBox[0] = 5000; O.BBox[1] = 5000; O.BBox[2] = 6000; O.BBox[3] = 6000; });
		t.Check(R.Ok && R.Count("dir") == 0, "a box with nothing in it: 0 direction boards", R.Error);
		R = RunScene(t, "bbox_point", S, [](Options& O) { O.HaveBBox = true; O.BBox[0] = 0; O.BBox[1] = 0; O.BBox[2] = 0; O.BBox[3] = 0; });
		t.Check(R.Ok, "a box of zero size: the stage runs", R.Error);
	}

	// BREAK: the audit on manifests that are not what the stage writes: no "signs", an empty list, signs without fields, a sign with huge numbers, a road number that does not exist.
	SIGN_TEST(break_audit_inputs)
	{
		const Scene S = Base();
		const Out R = RunScene(t, "audit_inputs", S);
		const std::string Cases[] = {
			"{}", "{\"signs\": []}", "{\"signs\": [{}]}", "{\"signs\": [{\"type\": \"dir\"}]}", "{\"signs\": [{\"type\": \"dir\", \"x\": 1e300, \"y\": -1e300, \"z\": 1e300, \"yaw_deg\": 1e300, \"w\": -5, \"road\": 1, \"junction\": 0, \"dests\": [{}, {\"exit\": [1]}, {\"exit\": \"x\"}]}]}",
			"{\"signs\": [{\"type\": \"town\", \"x\": 0, \"y\": 0, \"z\": 100, \"road\": 99999}]}", "{\"signs\": 5}", "{\"signs\": [1, \"a\", null]}" };
		int K = 0;
		for (const std::string& C : Cases)
		{
			const fs::path F = fs::path(t.Tmp) / "audit_inputs" / ("m" + std::to_string(K++) + ".json");
			WriteText(F, C);
			AuditReport A;
			const Options O = OptionsFor(t, "audit_inputs", S);
			const bool Ok = HtsSigns::Audit(O, F.string(), A, nullptr);
			t.Check(Ok, "the audit reads manifest case " + std::to_string(K) + " (" + C.substr(0, 30) + ")");
		}
		AuditReport B;
		std::string Err;
		AuditInputs In;
		In.NetJson = "not json";
		t.Check(!HtsSigns::AuditText(In, "{\"signs\": []}", B, Err) && !Err.empty(), "AuditText refuses a network that is not JSON", Err);
	}

	// BREAK: the rules that go beyond the Python: -MouthClear and -MaxTurn at their extremes (0, huge, negative) must not crash or hang.
	SIGN_TEST(break_rule_extremes)
	{
		const Scene S = Base();
		for (const double Mouth : { 0.0, -5.0, 1.0e6 })
		{
			const Out R = RunScene(t, "mouth_" + D(Mouth, 0), S, [&](Options& O) { O.MouthClear = Mouth; });
			t.Check(R.Ok, "MouthClear " + D(Mouth, 0) + ": the stage runs", R.Error);
		}
		for (const double Turn : { 0.0, 180.0, -1.0, 1.0e6 })
		{
			const Out R = RunScene(t, "turn_" + D(Turn, 0), S, [&](Options& O) { O.MaxTurnDeg = Turn; });
			t.Check(R.Ok, "MaxTurn " + D(Turn, 0) + ": the stage runs", R.Error);
		}
		const Out Z = RunScene(t, "turn_zero", S, [](Options& O) { O.MaxTurnDeg = 0.0; });
		t.Check(Z.Count("dir") == 0, "no exit is announced when none may turn at all", std::to_string(Z.Count("dir")));
		const Out C = RunScene(t, "cell_zero", S, [](Options& O) { O.CellM = 0.0; });
		t.Check(true, "a cell size of 0 does not crash the run");
		(void)C;
	}

	// ---------------------------------------------------------------- second round: harder attacks

	// BREAK: NaN / Infinity in the network (Python's json writes them as bare words, a C++ writer with a bad number could too): not valid JSON, so an error, never a road at NaN.
	SIGN_TEST(break_net_with_nan)
	{
		BadNet(t, "net_nan", "{\"roads\": [{\"uid\": 1, \"cls\": 0, \"width\": 7.2, \"pts\": [[0, 0, 100], [NaN, 5, 100]]}], \"junctions\": []}", "NaN in a coordinate");
		BadNet(t, "net_inf", "{\"roads\": [{\"uid\": 1, \"cls\": 0, \"width\": 7.2, \"pts\": [[0, 0, 100], [Infinity, 5, 100]]}], \"junctions\": []}", "Infinity in a coordinate");
	}

	// BREAK: a road whose points are not a clean list of [x, y, z] rows (rows of different lengths, strings, a single number). It used to become a road with no points, silently: data lost without a word. Now an error.
	SIGN_TEST(break_net_pts_not_rows)
	{
		BadNet(t, "net_rows_unequal", "{\"roads\": [{\"uid\": 1, \"cls\": 0, \"width\": 7.2, \"pts\": [[0, 0, 100], [5, 5]]}], \"junctions\": []}", "rows of different lengths");
		BadNet(t, "net_rows_strings", "{\"roads\": [{\"uid\": 1, \"cls\": 0, \"width\": 7.2, \"pts\": [[\"a\", \"b\"], [\"c\", \"d\"]]}], \"junctions\": []}", "rows of strings");
		BadNet(t, "net_far_coordinate", "{\"roads\": [{\"uid\": 1, \"cls\": 0, \"width\": 7.2, \"pts\": [[0, 0, 100], [1e9, 5, 100]]}], \"junctions\": []}", "a coordinate of 1e9 (a segment of that length filled the cell index of the whole plane)");
		BadNet(t, "net_pts_number", "{\"roads\": [{\"uid\": 1, \"cls\": 0, \"width\": 7.2, \"pts\": 5}], \"junctions\": []}", "points that are a number");
	}

	// BREAK: options that make no sense. A marker spacing of 0 made the marker loop run forever, a cell size of 0 divided by zero, a negative km scale printed negative km. Each is an error now, at the start, with a text.
	SIGN_TEST(break_invalid_options)
	{
		const Scene S = Base();
		struct Case { const char* What; std::function<void(Options&)> Tweak; };
		const Case Cases[] = {
			{ "MarkerNH 0", [](Options& O) { O.MarkerNH = 0.0; } },
			{ "MarkerSH -5", [](Options& O) { O.MarkerSH = -5.0; } },
			{ "MarkerNH 0.01", [](Options& O) { O.MarkerNH = 0.01; } },
			{ "CellM 0", [](Options& O) { O.CellM = 0.0; } },
			{ "CellM -1000", [](Options& O) { O.CellM = -1000.0; } },
			{ "KmScale 0", [](Options& O) { O.KmScale = 0.0; } },
			{ "KmScale -1", [](Options& O) { O.KmScale = -1.0; } },
			{ "MinMainExits -1", [](Options& O) { O.MinMainExits = -1; } },
		};
		int K = 0;
		for (const Case& C : Cases)
		{
			const Out R = RunScene(t, "bad_option_" + std::to_string(K++), S, C.Tweak);
			t.Check(!R.Ok && !R.Error.empty(), std::string("option ") + C.What + " is refused with a text", R.Error);
		}
	}

	// BREAK: a centre of the map that is not on Earth (latitude 90 makes the longitude scale 0; 1e308 and NaN are nonsense): the run must not crash or hang; places end up outside, so no boards.
	SIGN_TEST(break_bad_centre)
	{
		for (const double Lat : { 90.0, -90.0, 1.0e308, std::nan("") })
		{
			Scene S = Base();
			S.Lat0 = std::isfinite(Lat) && std::fabs(Lat) <= 90.0 ? Lat : 29.95;       // the scene needs a finite centre to write the places; the stage is told the bad one
			const Out R = RunScene(t, "bad_centre", S, [&](Options& O) { O.Lat0 = Lat; });
			t.Check(R.Ok || !R.Error.empty(), "latitude " + D(Lat, 1) + ": the stage answers", R.Error);
		}
	}

	// BREAK: a loop road (both ends at one junction, like the loop of a bus stand or a village ring) next to the T, and a junction with 120 arms (a fan of short roads): no crash, no hang.
	SIGN_TEST(break_loop_road_and_fan)
	{
		Scene S = Base();
		S.Line(20, 3, 5.6, 0, 0, 80, -40);                                  // a loop: out and back to the T
		S.Line(21, 3, 5.6, 80, -40, 0, 0);
		S.Junctions[0].Arms.push_back({ 20, 0 });
		S.Junctions[0].Arms.push_back({ 21, 1 });
		for (int K = 0; K < 120; ++K)
		{
			const double A = K * 3.14159265358979 * 2.0 / 120.0;
			S.Line(100 + K, 4, 3.0, 2000, 2000, 2000 + 60 * std::cos(A), 2000 + 60 * std::sin(A));
		}
		FJunction Fan{ 2000, 2000, 100.3, 12.0, {} };
		for (int K = 0; K < 120; ++K) Fan.Arms.push_back({ 100 + K, 0 });
		S.Junctions.push_back(Fan);
		const Out R = RunScene(t, "loop_fan", S);
		t.Check(R.Ok, "the stage runs", R.Error);
		const AuditReport A = AuditOf(t, "loop_fan", S, R);
		t.Check(A.CriticalFailed() == 0, "the audit is clean", AuditTable(A).substr(0, 400));
	}

	// BREAK: road widths that are 0, negative or the size of the map, and points without a height (two numbers per point).
	SIGN_TEST(break_odd_widths_and_2d_points)
	{
		Scene S = Base();
		S.Roads[0].Width = 0.0;
		S.Roads[1].Width = 1.0e9;
		S.Roads[2].Width = -4.0;
		Out R = RunScene(t, "odd_widths", S);
		t.Check(R.Ok, "widths 0 / 1e9 / -4: the stage runs", R.Error);
		std::string Bad;
		t.Check(JsonFilesValid(R, Bad), "the files are valid JSON", Bad);
		// two numbers per point
		const Scene B = Base();
		const fs::path Dir = fs::path(t.Tmp) / "points_2d";
		std::error_code Ec; fs::remove_all(Dir, Ec); fs::create_directories(Dir / "osm", Ec);
		std::string Net = B.NetJson();
		for (size_t P = Net.find(", 100.300]"); P != std::string::npos; P = Net.find(", 100.300]")) Net.replace(P, 10, "]");
		WriteText(Dir / "net_prepared.json", Net);
		WriteText(Dir / "osm" / "places.json", B.PlacesJson());
		Options O = OptionsFor(t, "points_2d", B);
		Result Res;
		const bool Ok = HtsSigns::Run(O, Res, nullptr);
		t.Check(Ok || !Res.Error.empty(), "points of two numbers: the stage runs or says why not", Res.Error);
	}

	// BREAK: a big input: 30,000 villages in the places file and a 20 km road with a point every 0.5 m. Not a speed test (the whole map has 16,000 places and 29,000 roads): it must finish in reasonable time.
	SIGN_TEST(break_many_places_and_a_dense_road)
	{
		Scene S = Base();
		unsigned Seed = 12345;
		auto Rnd = [&]() { Seed = Seed * 1664525u + 1013904223u; return static_cast<double>(Seed >> 8) / 16777216.0; };
		for (int K = 0; K < 30000; ++K) S.Place(1000 + K, "Village" + std::to_string(K), "village", -8000 + 16000 * Rnd(), -8000 + 16000 * Rnd(), 100 + static_cast<long long>(Rnd() * 4000));
		FRoad Long{ 50, 1, 6.6, false, false, "SH 5", {} };
		for (int K = 0; K <= 40000; ++K) Long.Pts.push_back({ -3000.0 + 0.5 * K, 2500.0, 100.3 });
		S.Roads.push_back(Long);
		const auto T0 = std::chrono::steady_clock::now();
		const Out R = RunScene(t, "big_input", S);
		const double Sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(Sec < 60.0, "it finishes in under a minute", D(Sec, 1) + " s");
	}

	// BREAK: a Hindi word from the cache, with the Hindi switch on: the board is bilingual, the word's mesh is named after the place and the hash of its Devanagari, hindi_words.json carries the outline, and the same run twice keeps the key.
	SIGN_TEST(integration_hindi_word_from_cache)
	{
		Scene S = Base();
		const std::string Hi = "\xE0\xA4\xAA\xE0\xA5\x82\xE0\xA4\xB0\xE0\xA5\x8D\xE0\xA4\xB5";
		for (FPlace& P : S.Places) if (P.Name == "Eastville" || P.Name == "Westville" || P.Name == "Northtown") P.Hi = Hi;
		const std::string Key = HindiKey("Eastville", Hi);
		const std::string Word = "{\"script\": \"hi\", \"width\": 300, \"height\": 100, \"baseline\": 80, \"loops\": [[[0, 0], [100, 0], [100, 50], [0, 50]]]}";
		const Out R = RunScene(t, "hindi_cache", S, [&](Options& O)
		{
			O.Hindi = true;
			const std::string Cache = "{\"" + Key + "\": " + Word + ", \"" + HindiKey("Westville", Hi) + "\": " + Word + ", \"" + HindiKey("Northtown", Hi) + "\": " + Word + "}";
			WriteText(O.HindiCacheFile, Cache);
		});
		t.Check(R.Ok, "the stage runs", R.Error);
		bool Bilingual = false;
		if (const JValue* Ss = R.Manifest.Get("signs")) for (const JValue& E : Ss->A) if (E.Flag("bilingual")) Bilingual = true;
		t.Check(Bilingual, "a board with Hindi words is bilingual");
		std::string Words, E;
		JValue WV;
		t.Check(ReadFile(R.Dir + "/hindi_words.json", Words) && ParseJson(Words.data(), Words.size(), WV, E) && WV.Get(Key.c_str()) != nullptr, "hindi_words.json holds the word", Key);
		std::string Inst;
		ReadFile(R.Dir + "/signs_instances.json", Inst);
		t.Check(Inst.find("SM_HTS_SignWord_hi_" + Key) != std::string::npos, "the instances use the word mesh named after the key");
	}

	// BREAK: a folder name with spaces and non-ASCII letters (a Windows user called José, a project in "Mein Projekt ü"): on Windows narrow file names are read as the ANSI code page, so UTF-8 names of the Editor were wrong. All file access goes through UTF-8 paths now.
	SIGN_TEST(break_unicode_and_space_paths)
	{
		const Scene S = Base();
		const std::string Odd = "Ein Ordner \xC3\xBC\xC3\xB6 \xE2\x82\xAC";
		const Out R = RunScene(t, "unicode_paths", S, [&](Options& O)
		{
			const fs::path Dir = fs::path(t.Tmp) / "unicode_paths";
			const std::string Base8 = Utf8Of(Dir) + "/" + Odd;
			// the folder is made with the real (wide) name by the test's own conversion, not the library's: only a library that opens files by their UTF-8 name finds it
			const fs::path Real = Dir / fs::path(std::u8string(reinterpret_cast<const char8_t*>(Odd.data()), Odd.size()));
			std::error_code Ec;
			fs::create_directories(Real / "osm", Ec);
			WriteText(Real / "net_prepared.json", S.NetJson());
			WriteText(Real / "osm" / "places.json", S.PlacesJson());
			O.NetFile = Base8 + "/net_prepared.json";
			O.OsmDir = Base8 + "/osm";
			O.OutDir = Base8 + "/out";
			O.HindiCacheFile = O.OutDir + "/hindi_cache.json";
		});
		t.Check(R.Ok, "a network, places and output folder with spaces and non-ASCII letters in their names", R.Error);
		t.Check(R.Res.Dir >= 1, "boards are made", std::to_string(R.Res.Dir));
	}

	// BREAK: four runs at the same time (threads, different folders): any global state would show as a difference from the serial run.
	SIGN_TEST(break_parallel_runs)
	{
		const Scene S = Base();
		const Out Serial = RunScene(t, "par_serial", S);
		std::vector<std::thread> Th;
		std::vector<Out> Outs(4);
		for (int K = 0; K < 4; ++K)
		{
			const std::string Case = "par_" + std::to_string(K);
			const fs::path Dir = fs::path(t.Tmp) / Case;
			std::error_code Ec; fs::remove_all(Dir, Ec); fs::create_directories(Dir / "osm", Ec);
			WriteText(Dir / "net_prepared.json", S.NetJson());
			WriteText(Dir / "osm" / "places.json", S.PlacesJson());
		}
		for (int K = 0; K < 4; ++K)
			Th.emplace_back([&, K]()
			{
				Options O = OptionsFor(t, "par_" + std::to_string(K), S);
				Outs[static_cast<size_t>(K)].Ok = HtsSigns::Run(O, Outs[static_cast<size_t>(K)].Res, nullptr);
				Outs[static_cast<size_t>(K)].Dir = O.OutDir;
			});
		for (std::thread& X : Th) X.join();
		for (int K = 0; K < 4; ++K)
			t.Check(Outs[static_cast<size_t>(K)].Ok && SameFile(Outs[static_cast<size_t>(K)].Dir + "/signs_instances.json", Serial.Dir + "/signs_instances.json"), "the run in thread " + std::to_string(K) + " equals the serial run");
	}


	// BREAK: the kit folder has the manifest but not the FBX files (the case of the Hindi word Pilibhit on the fin6 run: its mesh was not built, the import dropped it with one log line and the board came out without the word).
	// The stage must say which meshes the import will miss, in the result and in signs_report.json.
	SIGN_TEST(break_kit_without_fbx)
	{
		const Scene S = Base();
		const fs::path Kit = fs::path(t.Tmp) / "kit_without_fbx";
		std::error_code Ec; fs::remove_all(Kit, Ec); fs::create_directories(Kit, Ec);
		for (const char* F : { "kit_manifest.json", "words_manifest.json" }) fs::copy_file(fs::path(t.Root) / "Data/Furniture/SignKit" / F, Kit / F, fs::copy_options::overwrite_existing, Ec);
		const Out R = RunScene(t, "no_fbx", S, [&](Options& O) { O.KitDir = Kit.string(); });
		t.Check(R.Ok, "the stage runs", R.Error);
		t.Check(!R.Res.MissingMeshes.empty() && R.Log.find("have no FBX") != std::string::npos, "the missing meshes are named", std::to_string(R.Res.MissingMeshes.size()));
		std::string Rep, E;
		JValue RV;
		t.Check(ReadFile(R.Dir + "/signs_report.json", Rep) && ParseJson(Rep.data(), Rep.size(), RV, E) && RV.Get("meshes_without_fbx") && RV.Get("meshes_without_fbx")->Size() == R.Res.MissingMeshes.size(), "signs_report.json lists them");
		const Out Good = RunScene(t, "with_fbx", S);
		t.Check(Good.Ok && Good.Res.MissingMeshes.empty(), "with the real kit folder no mesh is missing", Good.Res.MissingMeshes.empty() ? std::string() : Good.Res.MissingMeshes[0]);
	}

	// ================================================================================ gantries
	SIGN_TEST(unit_gantry_numbers)
	{
		using namespace Gantry;
		// numpy's pairwise sum is not a plain loop: three vectors whose numpy sums are known (np.sum of the array)
		const double A9[9] = { 51.182, 95.046, 14.416, 94.865, 31.183, 42.333, 82.77, 40.92, 54.959 };
		const double A16[16] = { 2.756, 75.351, 53.814, 32.973, 78.843, 30.319, 45.35, 13.404, 40.311, 20.346, 26.231, 75.036, 28.041, 48.519, 98.074, 96.166 };
		const double A40[40] = { 72.479, 54.123, 27.689, 16.065, 96.993, 51.607, 11.587, 62.349, 77.668, 61.3, 91.73, 3.959, 52.859, 45.934, 6.235, 64.133, 85.263, 59.294, 26.01, 83.988, 50.95, 51.089, 75.303, 14.792, 81.963, 68.329, 78.71, 19.162, 80.236, 19.132, 8.155, 85.523, 86.128, 87.654, 47.191, 27.405, 0.709, 64.572, 71.991, 83.557 };
		t.Check(NpSum(A9, 9) == 507.67400000000004 && NpSum(A16, 16) == 765.534 && NpSum(A40, 40) == 2153.8160000000003, "NpSum gives numpy's numbers", D(NpSum(A9, 9), 14) + " " + D(NpSum(A16, 16), 14) + " " + D(NpSum(A40, 40), 14));
		t.Check(NpSum(A9, 0) == 0.0 && NpSum(A9, 1) == 51.182 && NpSum(A9, 2) == 51.182 + 95.046, "NpSum of 0, 1 and 2 numbers");
		t.Check(PyMod(-1.0, 360.0) == 359.0 && PyMod(370.0, 360.0) == 10.0 && PyMod(-370.0, 360.0) == 350.0 && PyMod(5.0, -3.0) == -1.0 && PyMod(0.0, 360.0) == 0.0, "PyMod takes the sign of the divisor");
		const std::vector<double> Ls = LinSpace(100.3 - 20, 100.3 + 20, 5);
		t.Check(Ls.size() == 5 && Ls[0] == 80.3 && Ls[1] == 90.3 && Ls[2] == 100.3 && Ls[3] == 110.3 && Ls[4] == 120.3, "LinSpace = numpy.linspace", D(Ls[1], 15));
		const std::vector<double> L7 = LinSpace(0.0, 1.0, 7);
		t.Check(L7[1] == 0.16666666666666666 && L7[2] == 0.3333333333333333 && L7[4] == 0.6666666666666666 && L7[5] == 0.8333333333333333 && L7[6] == 1.0, "LinSpace of 7 numbers");
		t.Check(LinSpace(0, 1, 1).size() == 1 && LinSpace(0, 1, 0).empty(), "LinSpace of 1 and 0 numbers");
		t.Check(SpanFor(5.1) == 17.5 && SpanFor(5.5) == 18.0 && SpanFor(4.8) == 17.0, "SpanFor rounds the leg axis distance up to 0.5 m", D(SpanFor(5.5), 2));
		const double P[2] = { 0, 0 }, Q[2] = { 10, 0 };
		const double A1[2] = { 5, -5 }, B1[2] = { 5, 5 }, A2[2] = { 0, 5 }, B2[2] = { 10, 5 }, A3[2] = { 20, 0 }, B3[2] = { 30, 0 }, A4[2] = { 10, 0 }, B4[2] = { 10, 8 };
		t.Check(SegSegDist(P, Q, A1, B1) == 0.0, "crossing segments are 0 apart");
		t.Check(SegSegDist(P, Q, A2, B2) == 5.0, "parallel segments 5 m apart");
		t.Check(SegSegDist(P, Q, A3, B3) == 10.0, "segments in line, 10 m between their ends");
		t.Check(SegSegDist(P, Q, A4, B4) == 0.0, "segments that touch at an end are 0 apart");
		t.Check(DistPtSeg(5, 3, P, Q) == 3.0 && DistPtSeg(-4, 3, P, Q) == 5.0 && DistPtSeg(5, 0, P, Q) == 0.0, "distance of a point to a segment (beside it, beyond its end, on it)");
		const double Dg[2] = { 3, 3 };
		t.Check(DistPtSeg(1, 1, Dg, Dg) < 3.0 && std::fabs(DistPtSeg(1, 1, Dg, Dg) - std::hypot(2.0, 2.0)) < 1e-9, "a segment of zero length is a point");
	}

	SIGN_TEST(unit_gantry_chain)
	{
		using namespace Gantry;
		// a straight road along x, 1 km, and a road that turns 90 degrees at x = 500
		Net Straight;
		{
			Scene S;
			S.Line(1, 0, 7.2, 0, 0, 1000, 0, "NH 9");
			std::string Text = S.NetJson(), E;
			t.Check(Straight.LoadText(Text, "straight", E), "the straight network loads", E);
			Straight.BuildIndex();
		}
		std::vector<Piece> Pieces = Walk(Straight, 0, 0, 1100.0);
		const Chain Ch = MakeChain(Pieces, nullptr);
		const XYChain G(Ch);
		const auto P = G.At(250.0);
		t.Check(std::fabs(P[0] - 250.0) < 1e-9 && std::fabs(P[1]) < 1e-9, "the chain is where the road is", D(P[0]));
		t.Check(TurnDeg(G, 500.0) == 0.0, "a straight road turns 0 degrees", D(TurnDeg(G, 500.0)));
		Net Bend;
		{
			Scene S;
			S.Line(1, 0, 7.2, 0, 0, 500, 0, "NH 9");
			S.Line(2, 0, 7.2, 500, 0, 500, 500, "NH 9");
			S.Junction(500, 0, { { 1, 1 }, { 2, 0 } });
			std::string Text = S.NetJson(), E;
			t.Check(Bend.LoadText(Text, "bend", E), "the network with a corner loads", E);
			Bend.BuildIndex();
		}
		const Chain Cb = MakeChain(Walk(Bend, 0, 0, 2000.0), nullptr);
		const XYChain Gb(Cb);
		t.Check(TurnDeg(Gb, 250.0) < 1.0, "far from the corner a road turns nothing", D(TurnDeg(Gb, 250.0)));
		t.Check(TurnDeg(Gb, 500.0) > 80.0 && TurnDeg(Gb, 500.0) <= 90.0 + 1e-9, "at a 90 degree corner the turn over 40 m is about 90 degrees", D(TurnDeg(Gb, 500.0)));
		// the chain carries the road number and class of every sample; the junction centre put in front has none
		const Pt3 Jc{ 0, 0, 0 };
		const Chain Cj = MakeChain(Pieces, &Jc);
		t.Check(Cj.Uid.front() == -1 && Cj.Uid.back() == 1 && Cj.Cls.back() == 0, "chain samples carry the road uid and class, the front point none");
		Net Tn;
		{
			Scene S = Base();
			std::string Text = S.NetJson(), E;
			Tn.LoadText(Text, "t", E);
			Tn.BuildIndex();
		}
		t.Check(JunctionSize(Tn, 0) == 3.0 + 3.0 + 1.0, "the T junction of two NH and an MDR weighs 3 + 3 + 1", D(JunctionSize(Tn, 0)));
		// the touching ends: two NH roads whose ends are 1.5 m apart and no junction between them are walked as one
		Net Touch;
		{
			Scene S;
			S.Line(1, 0, 7.2, 0, 0, 300, 0, "NH 9");
			S.Line(2, 0, 7.2, 301.5, 0, 700, 0, "NH 9");
			S.Line(3, 0, 7.2, -400, 0, 0, 0, "NH 9");
			S.Junction(0, 0, { { 1, 0 }, { 3, 1 } });
			std::string Text = S.NetJson(), E;
			Touch.LoadText(Text, "touch", E);
			Touch.BuildIndex();
		}
		const EndIndex Ends(Touch);
		const int Ri = Touch.RoadOfUid(1);
		Arm A; A.Uid = 1; A.Idx = Ri; A.Side = 0;
		const std::vector<Piece> Ext = ExtendedWalk(Touch, Ends, A, 600.0);
		bool Joined = false;
		for (const Piece& Pc : Ext) if (Pc.Uid == 2) Joined = true;
		t.Check(Joined, "a road end 1.5 m from the end of the chain continues it (no junction between them)");
		Scene Far;
		Far.Line(1, 0, 7.2, 0, 0, 300, 0, "NH 9");
		Far.Line(2, 0, 7.2, 306.0, 0, 700, 0, "NH 9");
		Net Apart;
		{ std::string Text = Far.NetJson(), E; Apart.LoadText(Text, "far", E); Apart.BuildIndex(); }
		const EndIndex Ends2(Apart);
		Arm A2; A2.Uid = 1; A2.Idx = Apart.RoadOfUid(1); A2.Side = 0;
		bool Joined2 = false;
		for (const Piece& Pc : ExtendedWalk(Apart, Ends2, A2, 600.0)) if (Pc.Uid == 2) Joined2 = true;
		t.Check(!Joined2, "a road end 6 m away does not");
	}

	// ---------------------------------------------------------------- the stage on a small map
	struct GOut
	{
		bool Ok = false;
		GantryResult Res;
		std::string Dir, Log, Error;
		JValue Manifest;
		bool Have = false;
		int Count() const { const JValue* G = Have ? Manifest.Get("gantries") : nullptr; return G ? static_cast<int>(G->A.size()) : -1; }
	};

	/** The base map with the cities the gantry stage looks for (importance 1, in its list of cities). */
	Scene GantryBase()
	{
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, 0, 0, "NH 9");
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Line(3, 2, 6.0, 0, 0, 0, -1200);
		S.Junction(0, 0, { { 1, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(101, "Haldwani", "city", 1400, 12, 100000);
		S.Place(102, "Rudrapur", "city", -1400, 12, 90000);
		S.Place(103, "Almora", "city", 6, -1100, 60000);
		return S;
	}

	/** Makes the signs of the scene, then the gantries; SignsJson (when not empty) replaces the manifest of the signs. */
	GOut RunGantryScene(T& t, const std::string& Case, const Scene& S, const std::function<void(GantryOptions&)>& Tweak = nullptr, const std::string& SignsJson = std::string(), bool RunSigns = true)
	{
		GOut R;
		const fs::path Dir = fs::path(t.Tmp) / Case;
		if (RunSigns)
		{
			Out Signs = RunScene(t, Case, S);        // wipes the folder, writes the scene, plans the signs into <case>/out
			if (!Signs.Ok) { R.Log = "the sign stage failed: " + Signs.Error; return R; }
		}
		else
		{
			std::error_code Ec; fs::remove_all(Dir, Ec); fs::create_directories(Dir / "osm", Ec);
			WriteText(Dir / "net_prepared.json", S.NetJson());
			WriteText(Dir / "osm" / "places.json", S.PlacesJson());
		}
		GantryOptions Go;
		Go.Base = OptionsFor(t, Case, S);
		Go.Base.OutDir = (Dir / "gout").string();
		Go.Base.HindiCacheFile = (Dir / "gout" / "hindi_cache.json").string();
		Go.ManifestFile = (Dir / "signs_for_gantries.json").string();
		Go.GantryKitDir = (fs::path(t.Root) / "Data/Furniture/GantryKit").string();
		Go.NoBuildings = true;
		if (SignsJson.empty()) { std::string Text; ReadFile((Dir / "out" / "signs_manifest.json").string(), Text); WriteText(Dir / "signs_for_gantries.json", Text.empty() ? std::string("{\"signs\": []}") : Text); }
		else WriteText(Dir / "signs_for_gantries.json", SignsJson);
		if (Tweak) Tweak(Go);
		R.Dir = Go.Base.OutDir;
		R.Ok = HtsSigns::RunGantries(Go, R.Res, [&](const std::string& L) { R.Log += L + "\n"; });
		R.Error = R.Res.Error;
		std::string Text, E;
		if (ReadFile((fs::path(R.Dir) / "gantry_manifest.json").string(), Text)) R.Have = ParseJson(Text.data(), Text.size(), R.Manifest, E);
		return R;
	}

	bool GJsonFilesValid(const GOut& R, std::string& Bad)
	{
		for (const char* F : { "gantry_manifest.json", "gantry_instances.json", "gantry_hindi_words.json", "gantry_kit_spec.json", "gantry_report.json", "gantry_audit.json" })
		{
			std::string Text, E;
			JValue V;
			if (!ReadFile((fs::path(R.Dir) / F).string(), Text) || !ParseJson(Text.data(), Text.size(), V, E)) { Bad = F; return false; }
		}
		return true;
	}

	SIGN_TEST(integration_gantry_base_map)
	{
		const Scene S = GantryBase();
		const GOut R = RunGantryScene(t, "g_base", S);
		t.Check(R.Ok, "the stage runs", R.Error + R.Log.substr(0, 300));
		t.Check(R.Count() >= 1, "the NH approaches of the T junction near a city get a gantry", std::to_string(R.Count()));
		std::string Bad;
		t.Check(GJsonFilesValid(R, Bad), "every output file is valid JSON", Bad);
		t.Check(R.Res.AuditCritical == 0 && R.Res.AuditFailed == 0, "the acceptance tests GT01-GT08 pass on the result", std::to_string(R.Res.AuditFailed));
		t.Check(R.Res.MissingMeshes.empty(), "every mesh the gantries use exists as an FBX", R.Res.MissingMeshes.empty() ? std::string() : R.Res.MissingMeshes[0]);
		bool Ok = true;
		if (const JValue* Gs = R.Manifest.Get("gantries"))
			for (const JValue& G : Gs->A)
			{
				const double B = G.Num("before_m", 0.0);
				if (B < 150.0 || B > 260.0 + 1e-6) Ok = false;
				if (G.Num("span", 0.0) < 16.0 || G.Num("clear_road_m", 0.0) < 5.5) Ok = false;
				if (!G.Get("legs") || G.Get("legs")->Size() != 2) Ok = false;
			}
		t.Check(Ok, "every gantry stands 150-260 m before its junction, spans the road and clears it by 5.5 m, with two legs");
	}

	// BREAK: the gantry stage on an empty network, with no signs list in the manifest, a garbage manifest, no manifest.
	SIGN_TEST(break_gantry_empty_and_bad_manifest)
	{
		const Scene Empty;
		GOut R = RunGantryScene(t, "g_empty", Empty);
		t.Check(R.Ok && R.Count() == 0, "an empty network: 0 gantries, no crash", R.Log.substr(0, 200));
		std::string Bad;
		t.Check(GJsonFilesValid(R, Bad), "the files of an empty run are valid JSON", Bad);
		const Scene S = GantryBase();
		R = RunGantryScene(t, "g_no_signs_key", S, nullptr, "{}");
		t.Check(!R.Ok && !R.Res.Error.empty(), "a manifest without a signs list is an error", R.Res.Error);
		R = RunGantryScene(t, "g_garbage_manifest", S, nullptr, "[[[ not json");
		t.Check(!R.Ok && !R.Res.Error.empty(), "a manifest that is not JSON is an error", R.Res.Error);
		R = RunGantryScene(t, "g_signs_not_list", S, nullptr, "{\"signs\": 5}");
		t.Check(!R.Ok && !R.Res.Error.empty(), "a signs member that is not a list is an error", R.Res.Error);
		R = RunGantryScene(t, "g_odd_signs", S, nullptr, "{\"signs\": [{}, {\"x\": 1e300, \"y\": -1e300, \"type\": \"dir\"}, 7, \"a\", null, {\"type\": \"dir\", \"junction\": -5, \"road\": 1e30}]}");
		t.Check(R.Ok, "signs with missing, huge or no fields: the stage runs", R.Error + R.Res.Error);
		GantryOptions Go;
		Go.Base = OptionsFor(t, "g_no_manifest_file", S);
		Go.Base.OutDir = (fs::path(t.Tmp) / "g_no_manifest_file" / "gout").string();
		Go.ManifestFile = (fs::path(t.Tmp) / "g_no_manifest_file" / "nope.json").string();
		GantryResult Res;
		t.Check(!HtsSigns::RunGantries(Go, Res, nullptr) && !Res.Error.empty(), "a manifest file that does not exist is an error", Res.Error);
	}

	// BREAK: roadside signs along the whole approach (every 10 m on the verge): no spot keeps 15 m from every sign, so no gantry. The stage says why and writes valid empty files.
	SIGN_TEST(break_gantry_signs_everywhere)
	{
		const Scene S = GantryBase();
		std::string Json = "{\"signs\": [";
		bool First = true;
		for (int X = -700; X <= 700; X += 10) { if (!First) Json += ", "; First = false; Json += "{\"type\": \"town\", \"x\": " + std::to_string(X) + ", \"y\": -11, \"w\": 3.2}"; }
		Json += "]}";
		const GOut R = RunGantryScene(t, "g_signs_everywhere", S, nullptr, Json);
		t.Check(R.Ok, "the stage runs", R.Error + R.Res.Error);
		t.Check(R.Count() == 0, "no gantry where signs stand every 10 m along the verge", std::to_string(R.Count()));
		std::string Rep;
		ReadFile(R.Dir + "/gantry_report.json", Rep);
		t.Check(Rep.find("other sign within 15 m") != std::string::npos, "the report names the reason: other sign within 15 m");
		std::string Inst;
		ReadFile(R.Dir + "/gantry_instances.json", Inst);
		t.Check(Inst == "{}", "gantry_instances.json is an empty object", Inst.substr(0, 30));
	}

	// BREAK: the NH is a tunnel; the NH is a bridge deck for 360 m before the junction (no gantry on it, none within 12 m of it).
	SIGN_TEST(break_gantry_tunnel_and_deck)
	{
		Scene Tun = GantryBase();
		Tun.Roads[0].Tunnel = true; Tun.Roads[1].Tunnel = true;
		GOut R = RunGantryScene(t, "g_tunnel", Tun);
		t.Check(R.Ok && R.Count() == 0, "a tunnel carries no gantry", std::to_string(R.Count()));
		Scene S;
		S.Line(1, 0, 7.2, -1500, 0, -420, 0, "NH 9");
		S.Line(4, 0, 7.2, -420, 0, -60, 0, "NH 9", true, false);
		S.Line(5, 0, 7.2, -60, 0, 0, 0, "NH 9");
		S.Line(2, 0, 7.2, 0, 0, 1500, 0, "NH 9");
		S.Line(3, 2, 6.0, 0, 0, 0, -1200);
		S.Junction(-420, 0, { { 1, 1 }, { 4, 0 } });
		S.Junction(-60, 0, { { 4, 1 }, { 5, 0 } });
		S.Junction(0, 0, { { 5, 1 }, { 2, 0 }, { 3, 0 } });
		S.Place(101, "Haldwani", "city", 1400, 12, 100000);
		S.Place(102, "Rudrapur", "city", -1400, 12, 90000);
		S.Place(103, "Almora", "city", 6, -1100, 60000);
		R = RunGantryScene(t, "g_deck", S);
		t.Check(R.Ok, "the stage runs", R.Error + R.Res.Error);
		bool Near = false;
		if (const JValue* Gs = R.Manifest.Get("gantries")) for (const JValue& G : Gs->A) { const double X = G.Num("x", 0.0); if (X > -432.0 && X < -48.0) Near = true; }
		t.Check(!Near, "no gantry on the deck or within 12 m of it");
		t.Check(R.Res.AuditCritical == 0, "the audit is clean", std::to_string(R.Res.AuditCritical));
	}

	// BREAK: 100 % unplaced (saw-tooth ground: the legs never stand on level ground), invalid options, a missing gantry kit, a garbage villages file.
	SIGN_TEST(break_gantry_unplaced_options_kit)
	{
		Scene Saw = GantryBase();
		Saw.Ground = [](double X, double Y) { return 100.0 + 6.0 * std::sin(X * 1.7) + 6.0 * std::cos(Y * 2.3); };
		GOut R = RunGantryScene(t, "g_sawtooth", Saw);
		t.Check(R.Ok && R.Count() == 0, "saw-tooth ground: 0 gantries, the stage says so", R.Error + std::to_string(R.Count()));
		std::string Bad;
		t.Check(GJsonFilesValid(R, Bad), "the files are valid JSON", Bad);
		const Scene S = GantryBase();
		struct Case { const char* What; std::function<void(GantryOptions&)> Tweak; };
		const Case Cases[] = {
			{ "Spacing 0", [](GantryOptions& G) { G.Spacing = 0.0; } }, { "Spacing -5", [](GantryOptions& G) { G.Spacing = -5.0; } }, { "K 0", [](GantryOptions& G) { G.K = 0.0; } },
			{ "Radius 0", [](GantryOptions& G) { G.Radius = 0.0; } }, { "RadiusOther -1", [](GantryOptions& G) { G.RadiusOther = -1.0; } }, { "Max -1", [](GantryOptions& G) { G.Max = -1; } },
			{ "PerCity -1", [](GantryOptions& G) { G.PerCity = -1; } },
		};
		int K = 0;
		for (const Case& C : Cases)
		{
			R = RunGantryScene(t, "g_bad_option_" + std::to_string(K++), S, C.Tweak);
			t.Check(!R.Ok && !R.Res.Error.empty(), std::string("option ") + C.What + " is refused with a text", R.Res.Error);
		}
		R = RunGantryScene(t, "g_no_gantry_kit", S, [&](GantryOptions& G) { G.GantryKitDir = (fs::path(t.Tmp) / "no_such_gantry_kit").string(); });
		t.Check(R.Ok && !R.Res.MissingMeshes.empty(), "a missing gantry kit: the run goes on and lists the meshes the import would miss", std::to_string(R.Res.MissingMeshes.size()));
		R = RunGantryScene(t, "g_garbage_villages", S, [&](GantryOptions& G) { G.NoBuildings = false; G.VillagesFile = (fs::path(t.Tmp) / "g_garbage_villages" / "villages.json").string(); WriteText(G.VillagesFile, "{{{ garbage"); });
		t.Check(R.Ok && R.Count() >= 1, "a villages file that is not JSON is ignored", R.Error + R.Res.Error);
		R = RunGantryScene(t, "g_max_zero", S, [](GantryOptions& G) { G.Max = 0; });
		t.Check(R.Ok && R.Count() == 0, "Max 0: no gantry, no crash", std::to_string(R.Count()));
	}

	// BREAK: a house where the gantry wants its leg: the legs keep 7 m from every house centre, so the gantry moves or does not come.
	std::vector<std::array<double, 2>> LegsOf(const GOut& R)
	{
		std::vector<std::array<double, 2>> L;
		if (const JValue* Gs = R.Have ? R.Manifest.Get("gantries") : nullptr)
			for (const JValue& G : Gs->A)
				if (const JValue* Lg = G.Get("legs"))
					if (Lg->K == JValue::Kind::Mat) for (size_t I = 0; I < Lg->Size(); ++I) L.push_back({ Lg->V[I * static_cast<size_t>(Lg->Stride)], Lg->V[I * static_cast<size_t>(Lg->Stride) + 1] });
		return L;
	}

	SIGN_TEST(break_gantry_houses_in_the_way)
	{
		const Scene S = GantryBase();
		const GOut Free = RunGantryScene(t, "g_no_houses", S);
		t.Check(Free.Ok && Free.Count() >= 1, "without houses the gantries come", std::to_string(Free.Count()));
		const std::vector<std::array<double, 2>> Spots = LegsOf(Free);
		std::string V = "{\"House\": [";
		for (size_t I = 0; I < Spots.size(); ++I) { if (I) V += ", "; V += "[" + D(Spots[I][0]) + ", " + D(Spots[I][1]) + ", 100, 0, 1, 1, 1]"; }
		V += "]}";
		const GOut Houses = RunGantryScene(t, "g_houses", S, [&](GantryOptions& G) { G.NoBuildings = false; G.VillagesFile = (fs::path(t.Tmp) / "g_houses" / "villages.json").string(); WriteText(G.VillagesFile, V); });
		t.Check(Houses.Ok, "the stage runs with houses", Houses.Error + Houses.Res.Error);
		bool OnHouse = false;
		for (const auto& L : LegsOf(Houses)) for (const auto& H : Spots) if (std::hypot(L[0] - H[0], L[1] - H[1]) < 7.0) OnHouse = true;
		t.Check(Houses.Count() >= 1, "the gantries come somewhere else (stations are 2 m apart, the range is 110 m)", std::to_string(Houses.Count()));
		t.Check(!OnHouse, "no leg stands within 7 m of a house centre");
		t.Check(Houses.Res.AuditCritical == 0, "the audit is clean", std::to_string(Houses.Res.AuditCritical));
	}

	// BREAK: the same stage twice and four at once: identical output. The gantries of a network that changed after they were made: the audit has to see it (the roads moved 30 m, the junction gone).
	SIGN_TEST(break_gantry_twice_parallel_and_stale)
	{
		const Scene S = GantryBase();
		const GOut A = RunGantryScene(t, "g_twice_a", S);
		const GOut B = RunGantryScene(t, "g_twice_b", S);
		t.Check(A.Ok && B.Ok && A.Count() >= 1, "both runs finish with gantries", std::to_string(A.Count()));
		for (const char* F : { "gantry_instances.json", "gantry_hindi_words.json", "gantry_kit_spec.json" }) t.Check(SameFile(A.Dir + "/" + F, B.Dir + "/" + F), std::string(F) + " is identical");
		std::string MA, MB;
		ReadFile(A.Dir + "/gantry_manifest.json", MA); ReadFile(B.Dir + "/gantry_manifest.json", MB);
		auto Strip = [](std::string S2) { for (const char* Key : { "\"generated\"", "\"net\"", "\"ground\"" }) { const size_t P = S2.find(Key); if (P != std::string::npos) { const size_t Q = S2.find('\n', P); S2.erase(P, Q - P); } } return S2; };
		t.Check(!MA.empty() && Strip(MA) == Strip(MB), "gantry_manifest.json is identical apart from the time stamp and the paths");
		std::vector<std::thread> Th;
		std::vector<GOut> Outs(3);
		for (int K = 0; K < 3; ++K)
		{
			const std::string Case = "g_par_" + std::to_string(K);
			const fs::path Dir = fs::path(t.Tmp) / Case;
			std::error_code Ec; fs::remove_all(Dir, Ec); fs::create_directories(Dir / "osm", Ec);
			WriteText(Dir / "net_prepared.json", S.NetJson());
			WriteText(Dir / "osm" / "places.json", S.PlacesJson());
			std::string Text;
			ReadFile(A.Dir + "/../signs_for_gantries.json", Text);
			WriteText(Dir / "signs_for_gantries.json", Text);
		}
		for (int K = 0; K < 3; ++K)
			Th.emplace_back([&, K]()
			{
				const std::string Case = "g_par_" + std::to_string(K);
				GantryOptions Go;
				Go.Base = OptionsFor(t, Case, S);
				Go.Base.OutDir = (fs::path(t.Tmp) / Case / "gout").string();
				Go.ManifestFile = (fs::path(t.Tmp) / Case / "signs_for_gantries.json").string();
				Go.GantryKitDir = (fs::path(t.Root) / "Data/Furniture/GantryKit").string();
				Go.NoBuildings = true;
				Outs[static_cast<size_t>(K)].Ok = HtsSigns::RunGantries(Go, Outs[static_cast<size_t>(K)].Res, nullptr);
				Outs[static_cast<size_t>(K)].Dir = Go.Base.OutDir;
			});
		for (std::thread& X : Th) X.join();
		for (int K = 0; K < 3; ++K) t.Check(Outs[static_cast<size_t>(K)].Ok && SameFile(Outs[static_cast<size_t>(K)].Dir + "/gantry_instances.json", A.Dir + "/gantry_instances.json"), "the gantry run in thread " + std::to_string(K) + " equals the serial run");
		// the roads moved 30 m north after the gantries were made
		Scene Moved = S;
		for (FRoad& R : Moved.Roads) for (auto& P : R.Pts) P[1] -= 30.0;
		for (FJunction& J : Moved.Junctions) J.Y -= 30.0;
		const fs::path MovedDir = fs::path(t.Tmp) / "g_stale";
		std::error_code Ec; fs::remove_all(MovedDir, Ec); fs::create_directories(MovedDir / "osm", Ec);
		WriteText(MovedDir / "net_prepared.json", Moved.NetJson());
		WriteText(MovedDir / "osm" / "places.json", Moved.PlacesJson());
		GantryOptions Go;
		Go.Base = OptionsFor(t, "g_stale", Moved);
		Go.ManifestFile = (fs::path(t.Tmp) / "g_twice_a" / "signs_for_gantries.json").string();
		Go.GantryKitDir = (fs::path(t.Root) / "Data/Furniture/GantryKit").string();
		Go.NoBuildings = true;
		AuditReport Stale;
		t.Check(HtsSigns::AuditGantries(Go, A.Dir + "/gantry_manifest.json", Stale, nullptr), "the audit of the old gantries on the moved network runs");
		t.Check(Stale.CriticalFailed() >= 1, "the audit fails on gantries made for roads that moved", AuditTable(Stale).substr(0, 500));
		bool GT06 = false, GT01 = false;
		for (const AuditTest& T2 : Stale.Tests) { if (T2.Id == "GT06" && !T2.Pass) GT06 = true; if ((T2.Id == "GT01" || T2.Id == "GT03") && !T2.Pass) GT01 = true; }
		t.Check(GT06 && GT01, "GT06 (a rule of the placer) and GT03 (the road is not under the gantry any more) see it");
		// and a network without the junction at all
		Scene NoJ = S;
		NoJ.Junctions.clear();
		const fs::path NoDir = fs::path(t.Tmp) / "g_stale2";
		fs::remove_all(NoDir, Ec); fs::create_directories(NoDir / "osm", Ec);
		WriteText(NoDir / "net_prepared.json", NoJ.NetJson());
		WriteText(NoDir / "osm" / "places.json", NoJ.PlacesJson());
		GantryOptions Go2 = Go;
		Go2.Base = OptionsFor(t, "g_stale2", NoJ);
		AuditReport Stale2;
		t.Check(HtsSigns::AuditGantries(Go2, A.Dir + "/gantry_manifest.json", Stale2, nullptr), "the audit on a network without the junction runs");
		t.Check(Stale2.CriticalFailed() >= 1, "and fails (the junction it announces is gone)", AuditTable(Stale2).substr(0, 300));
	}

	// BREAK: the gantry stage with UTF-8 file names (spaces, non-ASCII letters) for the output folder.
	SIGN_TEST(break_gantry_unicode_path)
	{
		const Scene S = GantryBase();
		const std::string Odd = "G\xC3\xA4ntry Ordner \xC3\xBC";
		const GOut R = RunGantryScene(t, "g_unicode", S, [&](GantryOptions& G)
		{
			const fs::path Dir = fs::path(t.Tmp) / "g_unicode";
			G.Base.OutDir = Utf8Of(Dir) + "/" + Odd;
			G.Base.HindiCacheFile = G.Base.OutDir + "/hindi_cache.json";
		});
		t.Check(R.Ok, "an output folder with spaces and non-ASCII letters", R.Error + R.Res.Error);
		std::string Text;
		t.Check(ReadFile(Utf8Of(fs::path(t.Tmp) / "g_unicode") + "/" + Odd + "/gantry_manifest.json", Text) && !Text.empty(), "the manifest is where the UTF-8 name says");
		const fs::path Real = fs::path(t.Tmp) / "g_unicode" / fs::path(std::u8string(reinterpret_cast<const char8_t*>(Odd.data()), Odd.size()));
		std::error_code Ec;
		t.Check(fs::exists(Real / "gantry_instances.json", Ec), "the folder has its real (wide) name");
	}

	SIGN_TEST(unit_to_int)
	{
		t.Check(ToInt64(5.9) == 5 && ToInt64(-3.2) == -3 && ToInt64(1e300) == -1 && ToInt64(-1e300) == -1 && ToInt64(std::nan("")) == -1 && ToInt64(9.1e15) == -1, "ToInt64 truncates and refuses what does not fit");
		t.Check(ToInt(5.9) == 5 && ToInt(2.5e9) == -1 && ToInt(std::nan("")) == -1 && ToInt(-7.0) == -7, "ToInt truncates and refuses what does not fit");
	}

	// BREAK: numbers in a manifest that no integer can hold (road 1e300, junction 1e300, place 1e300, an arm [1e300, NaN-like]): the audits read them as "no such road", they do not cast them blindly.
	SIGN_TEST(break_huge_numbers_in_manifests)
	{
		const Scene S = Base();
		const Out R = RunScene(t, "huge_numbers", S);
		const fs::path F = fs::path(t.Tmp) / "huge_numbers" / "huge.json";
		WriteText(F, "{\"signs\": [{\"type\": \"dir\", \"x\": 5, \"y\": 5, \"z\": 100, \"road\": 1e300, \"junction\": 1e300, \"before_m\": 1e300, \"lateral_m\": 1e300, \"dests\": [{\"place\": 1e300, \"exit\": [1e300, 1e300], \"arrow\": \"U\"}]}, {\"type\": \"town\", \"road\": -1e300, \"x\": 1e300, \"y\": 1e300}]}");
		AuditReport A;
		t.Check(HtsSigns::Audit(OptionsFor(t, "huge_numbers", S), F.string(), A, nullptr), "the sign audit reads a manifest with huge numbers");
		t.Check(A.CriticalFailed() >= 1, "and reports the signs that name no road (SG06)", AuditTable(A).substr(0, 200));
		(void)R;
	}

	// ================================================================================ runner
	struct Guard { static bool Call(TestFn Fn, T& t) { __try { Fn(t); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } } };
}

namespace
{
	// a 1:1 corridor square is wider than the 1:19 map: the half size of the map is an option (env-gap G1, 31 Oct); the default keeps the 8128 m of the region maps
	SIGN_TEST(map_half_size)
	{
		Region Def; Def.Lat0 = 29.64; Def.Lon0 = 79.55; Def.Update();
		t.Check(Def.Inside(8000.0, 0.0, 40.0) && !Def.Inside(11000.0, 0.0, 40.0), "default: the 8128 m map (a place 11 km out is off the map)");
		Options O; O.HaveCenter = true; O.Lat0 = 29.64; O.Lon0 = 79.55; O.MapHalfM = 20000.0;
		Region R; std::string Err;
		const bool bOk = LoadRegion(O, R, Err);
		t.Check(bOk && R.Inside(11000.0, -4000.0, 40.0) && !R.Inside(19990.0, 0.0, 40.0), "MapHalfM 20 km: Almora 11 km out is on the map, the margin still counts (" + Err + ")");
		for (double Bad : { 0.0, -5.0, std::nan("") })
		{
			Options B = O; B.MapHalfM = Bad; Region Rb; std::string E2;
			t.Check(!LoadRegion(B, Rb, E2) && !E2.empty(), "MapHalfM " + D(Bad) + " is refused with a reason");
		}
	}
}

int RunSignTests(const std::string& Root, const std::string& Tmp, const std::string& Only)
{
	// a test that does not come back (an endless loop in the stage is a break too): after 120 s the program says which and ends
	static std::atomic<long long> Started{ 0 };
	static std::atomic<const char*> Current{ "" };
	static std::atomic<bool> Done{ false };
	auto Now = []() { return static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); };
	std::thread Dog([&]()
	{
		while (!Done)
		{
			std::this_thread::sleep_for(std::chrono::seconds(1));
			if (Started != 0 && Now() - Started > 120) { std::printf("\n    broke: THE STAGE HUNG in %s (no answer after 120 s)\nsign tests: aborted\n", Current.load()); std::fflush(stdout); std::_Exit(3); }
		}
	});
	int Pass = 0, Fail = 0, Crashed = 0, Cases = 0;
	for (const auto& Tc : Registry())
	{
		if (!Only.empty() && Tc.first.find(Only) == std::string::npos) continue;
		T t;
		t.Name = Tc.first; t.Root = Root; t.Tmp = Tmp;
		std::printf("%-34s", Tc.first.c_str());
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
	std::printf("sign tests: %d tests, %d checks, %d failed, %d crashes\n", Cases, Pass + Fail, Fail, Crashed);
	return Fail == 0 ? 0 : 1;
}
