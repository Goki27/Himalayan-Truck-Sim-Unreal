// lane_report: the two reports that go with the lane drive-through (they replace a Python cross-check and a Python compare script).
//   lane_report cross <lanes.csv> <quality.json> [reach m = 15]   which failure places of a drive lie near a defect of the road audit (N12 tight bends, N23 / I98 low decks, steep stretches ...), and which
//                                                                  are unknown to the audit; and how many tight bends of the audit the truck really failed at
//   lane_report compare <old.csv> <new.csv> [radius m = 20]       failure places of an older and a newer drive: removed, new, unchanged (same place within the radius)
// The csv is the one written by lane_drive --csv (columns key, dir, fail_kind, fail_x, fail_y, max_grade_pct ...). The audit file is the quality.json of a road run (a list "defects" of objects with
// kind, x, y). The JSON is read with the reader of the traffic core (Plugins/HtsTraffic/Source/HtsTrafficCore, used read-only).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "HtsJson.h"

namespace
{
	struct Fail { std::string Key, Dir, Kind; double X = 0.0, Y = 0.0, Grade = 0.0; };

	std::vector<std::string> Split(const std::string& Line)
	{
		std::vector<std::string> Out;
		std::string Cur;
		for (const char C : Line) { if (C == ',') { Out.push_back(Cur); Cur.clear(); } else if (C != '\r') Cur += C; }
		Out.push_back(Cur);
		return Out;
	}

	bool LoadFails(const char* Path, std::vector<Fail>& Out)
	{
		std::ifstream In(Path);
		if (!In) { std::printf("cannot read %s\n", Path); return false; }
		std::string Line;
		std::getline(In, Line);
		const std::vector<std::string> Head = Split(Line);
		auto Col = [&](const char* Name) { for (size_t I = 0; I < Head.size(); ++I) if (Head[I] == Name) return static_cast<int>(I); return -1; };
		const int CKey = Col("key"), CDir = Col("dir"), CKind = Col("fail_kind"), CX = Col("fail_x"), CY = Col("fail_y"), CG = Col("max_grade_pct");
		if (CKey < 0 || CDir < 0 || CKind < 0 || CX < 0 || CY < 0) { std::printf("%s has no fail_kind / fail_x / fail_y columns (made by an older lane_drive)\n", Path); return false; }
		while (std::getline(In, Line))
		{
			const std::vector<std::string> F = Split(Line);
			if (static_cast<int>(F.size()) <= CY || F[CKind] == "-") continue;
			Fail R;
			R.Key = F[CKey]; R.Dir = F[CDir]; R.Kind = F[CKind]; R.X = std::atof(F[CX].c_str()); R.Y = std::atof(F[CY].c_str()); R.Grade = CG >= 0 && CG < static_cast<int>(F.size()) ? std::atof(F[CG].c_str()) : 0.0;
			Out.push_back(R);
		}
		return true;
	}

	bool Near(const Fail& P, const std::vector<Fail>& List, double Radius)
	{
		for (const Fail& Q : List) if (std::hypot(P.X - Q.X, P.Y - Q.Y) <= Radius) return true;
		return false;
	}

	int Compare(const char* OldPath, const char* NewPath, double Radius)
	{
		std::vector<Fail> A, B;
		if (!LoadFails(OldPath, A) || !LoadFails(NewPath, B)) return 1;
		std::vector<Fail> Gone, Fresh;
		size_t Kept = 0;
		for (const Fail& P : A) { if (Near(P, B, Radius)) ++Kept; else Gone.push_back(P); }
		for (const Fail& P : B) if (!Near(P, A, Radius)) Fresh.push_back(P);
		std::printf("before %zu failure places, after %zu: removed %zu, new %zu, unchanged %zu\n", A.size(), B.size(), Gone.size(), Fresh.size(), Kept);
		std::printf("removed:\n");
		for (size_t I = 0; I < Gone.size() && I < 40; ++I) std::printf("  %-26s dir%s %-8s (%8.1f, %8.1f)\n", Gone[I].Key.c_str(), Gone[I].Dir.c_str(), Gone[I].Kind.c_str(), Gone[I].X, Gone[I].Y);
		std::printf("new:\n");
		for (size_t I = 0; I < Fresh.size() && I < 40; ++I) std::printf("  %-26s dir%s %-8s (%8.1f, %8.1f)\n", Fresh[I].Key.c_str(), Fresh[I].Dir.c_str(), Fresh[I].Kind.c_str(), Fresh[I].X, Fresh[I].Y);
		return 0;
	}

	struct Defect { std::string Kind; double X = 0.0, Y = 0.0; };

	int Cross(const char* CsvPath, const char* JsonPath, double Reach)
	{
		std::vector<Fail> Rows;
		if (!LoadFails(CsvPath, Rows)) return 1;
		std::ifstream In(JsonPath, std::ios::binary);
		if (!In) { std::printf("cannot read %s\n", JsonPath); return 1; }
		const std::string Text((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
		Hts::Json::Document Doc;
		Hts::Json::ParseError Err;
		if (!Doc.Parse(Text, Err)) { std::printf("%s: %s\n", JsonPath, Err.ToString().c_str()); return 1; }
		const Hts::Json::Value* Arr = Doc.Find(Doc.Root, "defects");
		if (!Arr) { std::printf("%s has no list \"defects\"\n", JsonPath); return 1; }
		static const char* Kinds[] = { "tight_bend", "lane_blocked", "low_deck", "steep", "graph_overlap", "overlap", "lip", "spike", "crack", "gap", "tjoin", "pocket", "graph_sight", "free_end" };
		const std::set<std::string> Wanted(std::begin(Kinds), std::end(Kinds));
		const double Cell = 25.0;
		std::map<std::pair<int, int>, std::vector<Defect>> Grid;
		std::vector<Defect> Bends;
		for (size_t I = 0; I < Doc.Size(*Arr); ++I)
		{
			const Hts::Json::Value& D = Doc.Item(*Arr, I);
			const Hts::Json::Value *K = Doc.Find(D, "kind"), *X = Doc.Find(D, "x"), *Y = Doc.Find(D, "y");
			if (!K || !X || !Y) continue;
			Defect Df{ Doc.Text(*K), X->Num, Y->Num };
			if (!Wanted.count(Df.Kind)) continue;
			Grid[{ static_cast<int>(std::floor(Df.X / Cell)), static_cast<int>(std::floor(Df.Y / Cell)) }].push_back(Df);
			if (Df.Kind == "tight_bend") Bends.push_back(Df);
		}
		const int N = static_cast<int>(std::ceil(Reach / Cell));
		std::map<std::string, int> Count;
		int Main = 0;
		std::vector<std::pair<const Fail*, std::set<std::string>>> Unknown;
		for (const Fail& R : Rows)
		{
			std::set<std::string> Found;
			const int Cx = static_cast<int>(std::floor(R.X / Cell)), Cy = static_cast<int>(std::floor(R.Y / Cell));
			for (int Dx = -N; Dx <= N; ++Dx)
				for (int Dy = -N; Dy <= N; ++Dy)
				{
					const auto It = Grid.find({ Cx + Dx, Cy + Dy });
					if (It == Grid.end()) continue;
					for (const Defect& Df : It->second) if (std::hypot(Df.X - R.X, Df.Y - R.Y) <= Reach) Found.insert(Df.Kind);
				}
			for (const std::string& K : Found) ++Count[K];
			if (Found.count("tight_bend") || Found.count("lane_blocked") || Found.count("low_deck") || Found.count("steep")) ++Main; else Unknown.push_back({ &R, Found });
		}
		size_t BendsHit = 0;
		for (const Defect& B : Bends) for (const Fail& R : Rows) if (std::hypot(R.X - B.X, R.Y - B.Y) <= Reach) { ++BendsHit; break; }
		std::printf("Lane drive failures with a place: %zu lanes (within %.0f m of an audit defect):\n", Rows.size(), Reach);
		for (const char* K : Kinds) if (Count[K]) std::printf("  %-14s %6d  (%.0f %%)\n", K, Count[K], 100.0 * Count[K] / std::max<size_t>(Rows.size(), 1));
		std::printf("  at a tight bend, a low deck / blocked lane, or a steep stretch: %d (%.0f %%)\n", Main, 100.0 * Main / std::max<size_t>(Rows.size(), 1));
		std::printf("  unknown to the audit: %zu\n", Unknown.size());
		std::printf("Tight bends (N12) with a drive failure within reach: %zu of %zu\n\nFailure places unknown to the audit (first 40):\n", BendsHit, Bends.size());
		for (size_t I = 0; I < Unknown.size() && I < 40; ++I)
		{
			const Fail& R = *Unknown[I].first;
			std::string Near;
			for (const std::string& K : Unknown[I].second) Near += (Near.empty() ? "" : ", ") + K;
			std::printf("  %-28s dir%s at (%9.1f, %9.1f) grade %5.1f %%  near: %s\n", R.Key.c_str(), R.Dir.c_str(), R.X, R.Y, R.Grade, Near.empty() ? "-" : Near.c_str());
		}
		return 0;
	}
}

int main(int Argc, char** Argv)
{
	if (Argc >= 4 && std::string(Argv[1]) == "cross") return Cross(Argv[2], Argv[3], Argc > 4 ? std::atof(Argv[4]) : 15.0);
	if (Argc >= 4 && std::string(Argv[1]) == "compare") return Compare(Argv[2], Argv[3], Argc > 4 ? std::atof(Argv[4]) : 20.0);
	std::printf("usage: lane_report cross <lanes.csv> <quality.json> [reach m]\n       lane_report compare <old.csv> <new.csv> [radius m]\n");
	return 2;
}
