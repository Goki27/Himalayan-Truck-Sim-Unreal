// G1: the roadside stage's adapter to the sign stage (HtsSigns): graph v2 as its network file.
#include "HtsRoadside.h"
#include "HtsSigns.h"
#include "HtsSignsJson.h"

#include <filesystem>
#include <functional>
#include <map>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace HtsRoadside
{
	int SignsClass(const std::string& Highway)
	{
		// HtsRoadClasses.cpp's table (shortcut: duplicated as plain C++ for the engine-free core; keep the two in step)
		std::string H = Highway; const size_t L = H.find("_link"); if (L != std::string::npos) H.erase(L, 5);
		if (H == "trunk" || H == "motorway") return 0;
		if (H == "primary") return 1;
		if (H == "secondary") return 2;
		if (H == "tertiary") return 3;
		if (H == "unclassified" || H == "residential" || H == "living_street" || H == "road") return 4;
		if (H == "track" || H == "service") return 5;
		return -1;
	}

	namespace
	{
		void SnNum(std::string& O, double V) { char B[32]; std::snprintf(B, sizeof(B), "%.3f", V); O += B; }
		/** The point of road Rd at distance S along it (samples linear). */
		void SnAt(const Road& Rd, double S, double& X, double& Y, double& Z)
		{
			size_t i = 0; while (i + 2 < Rd.Smp.size() && Rd.Smp[i + 1].S < S) ++i;
			const Sample& A = Rd.Smp[i]; const Sample& B = Rd.Smp[i + 1];
			const double T = B.S > A.S ? std::clamp((S - A.S) / (B.S - A.S), 0.0, 1.0) : 0.0;
			X = A.X + T * (B.X - A.X); Y = A.Y + T * (B.Y - A.Y); Z = A.Z + T * (B.Z - A.Z);
		}
	}

	std::string SignsNetJson(const Graph& G, const std::vector<Zone>& Zones)
	{
		// every road cut where a junction arm meets it mid-way (more than 1 m from both ends)
		const size_t N = G.Roads.size();
		std::vector<std::vector<double>> Cuts(N);
		for (const Junction& J : G.Junctions)
			for (const auto& [Ri, S] : J.Arms)
				if (Ri >= 0 && static_cast<size_t>(Ri) < N && G.Roads[static_cast<size_t>(Ri)].Smp.size() >= 2)
				{
					const Road& Rd = G.Roads[static_cast<size_t>(Ri)];
					if (S > Rd.Smp.front().S + 1.0 && S < Rd.Smp.back().S - 1.0) Cuts[static_cast<size_t>(Ri)].push_back(S);
				}
		std::string O = "{\"note\": \"graph v2 as the sign stage's network (env-gap G1): game frame x east, y south, metres\", \"roads\": [";
		std::vector<std::vector<std::pair<double, int>>> Pieces(N);   // per road: (start s, uid) of each piece
		int Uid = 0; bool bFirst = true;
		for (size_t r = 0; r < N; ++r)
		{
			const Road& Rd = G.Roads[r];
			if (Rd.Smp.size() < 2) continue;
			std::vector<double>& C = Cuts[r]; std::sort(C.begin(), C.end()); C.erase(std::unique(C.begin(), C.end(), [](double A, double B) { return std::fabs(A - B) < 0.5; }), C.end());
			std::vector<double> Bounds = { Rd.Smp.front().S }; Bounds.insert(Bounds.end(), C.begin(), C.end()); Bounds.push_back(Rd.Smp.back().S);
			double Hw = 0; for (const Sample& Sm : Rd.Smp) Hw = std::max(Hw, Sm.Hw);
			for (size_t k = 0; k + 1 < Bounds.size(); ++k)
			{
				const double S0 = Bounds[k], S1 = Bounds[k + 1];
				Pieces[r].push_back({ S0, Uid });
				O += bFirst ? "\n" : ",\n"; bFirst = false;
				O += "{\"uid\": " + std::to_string(Uid) + ", \"way\": " + std::to_string(static_cast<long long>(Rd.Way)) + ", \"cls\": " + std::to_string(std::max(0, SignsClass(Rd.Highway)));
				O += ", \"width\": "; SnNum(O, 2.0 * Hw);
				O += ", \"ref\": "; HtsSigns::AppendString(O, Rd.Ref);
				if (Rd.Bridge) O += ", \"bridge\": true";
				if (Rd.Tunnel) O += ", \"tunnel\": true";
				O += ", \"pts\": [";
				double X, Y, Z; SnAt(Rd, S0, X, Y, Z);
				O += "["; SnNum(O, X); O += ", "; SnNum(O, -Y); O += ", "; SnNum(O, Z); O += "]";
				for (const Sample& Sm : Rd.Smp) if (Sm.S > S0 + 0.05 && Sm.S < S1 - 0.05) { O += ", ["; SnNum(O, Sm.X); O += ", "; SnNum(O, -Sm.Y); O += ", "; SnNum(O, Sm.Z); O += "]"; }
				SnAt(Rd, S1, X, Y, Z);
				O += ", ["; SnNum(O, X); O += ", "; SnNum(O, -Y); O += ", "; SnNum(O, Z); O += "]]}";
				++Uid;
			}
		}
		O += "\n], \"junctions\": [";
		bFirst = true;
		for (const Junction& J : G.Junctions)
		{
			std::vector<std::pair<int, int>> Arms;   // uid, side (0 start, 1 end)
			double MaxHw = 0, Z = 0;
			for (const auto& [Ri, S] : J.Arms)
			{
				if (Ri < 0 || static_cast<size_t>(Ri) >= N || Pieces[static_cast<size_t>(Ri)].empty()) continue;
				const Road& Rd = G.Roads[static_cast<size_t>(Ri)];
				const std::vector<std::pair<double, int>>& Pc = Pieces[static_cast<size_t>(Ri)];
				for (const Sample& Sm : Rd.Smp) MaxHw = std::max(MaxHw, Sm.Hw);
				double X, Y; SnAt(Rd, S, X, Y, Z);
				if (S <= Rd.Smp.front().S + 1.0) Arms.push_back({ Pc.front().second, 0 });
				else if (S >= Rd.Smp.back().S - 1.0) Arms.push_back({ Pc.back().second, 1 });
				else for (size_t k = 1; k < Pc.size(); ++k) if (std::fabs(Pc[k].first - S) < 0.5) { Arms.push_back({ Pc[k - 1].second, 1 }); Arms.push_back({ Pc[k].second, 0 }); }
			}
			if (Arms.empty()) continue;
			// the radius of the junction surface round it (its farthest outline point), else the widest arm + 3 m
			double R = MaxHw + 3.0;
			for (const Zone& Zn : Zones)
				if (Zn.Kind == "junction" && Zn.Inside(J.X, J.Y))
				{
					double Rm = 0; for (size_t i = 0; i + 1 < Zn.Xy.size(); i += 2) Rm = std::max(Rm, std::hypot(Zn.Xy[i] - J.X, Zn.Xy[i + 1] - J.Y));
					R = Rm; break;
				}
			O += bFirst ? "\n" : ",\n"; bFirst = false;
			O += "{\"node\": " + std::to_string(static_cast<long long>(J.Node)) + ", \"x\": "; SnNum(O, J.X); O += ", \"y\": "; SnNum(O, -J.Y); O += ", \"z\": "; SnNum(O, Z);
			O += ", \"r\": "; SnNum(O, R); O += ", \"core_r\": "; SnNum(O, MaxHw); O += ", \"arms\": [";
			for (size_t a = 0; a < Arms.size(); ++a) O += (a ? ", [" : "[") + std::to_string(Arms[a].first) + ", " + std::to_string(Arms[a].second) + "]";
			O += "]}";
		}
		O += "\n]}\n";
		return O;
	}

	namespace
	{
		/** An OSM name typed all in lower case ("kosi", "riyuni malli") as a board prints it: each word's first letter in capitals (formatting, not a new name). Mixed case stays. */
		std::string BdBoardName(const std::string& N)
		{
			bool bUpper = false; for (char Ch : N) if (Ch >= 'A' && Ch <= 'Z') bUpper = true;
			if (bUpper) return N;
			std::string O = N; bool bStart = true;
			for (char& Ch : O) { if (bStart && Ch >= 'a' && Ch <= 'z') Ch = static_cast<char>(Ch - 'a' + 'A'); bStart = Ch == ' ' || Ch == '-' || Ch == '('; }
			return O;
		}
		/** The region's overrides and the corridor's (Data/Furniture/RoadsideKit/signs/*_overrides.json: real places only, each with its source) as one file; the corridor's win. */
		bool BdMergeOverrides(const std::string& RegionFile, const std::string& CorridorFile, const std::string& OutFile, std::string& Error)
		{
			HtsSigns::JValue A, Bc; std::string Ta, Tb, E;
			if (!HtsSigns::ReadFile(RegionFile, Ta) || !HtsSigns::ParseJson(Ta.data(), Ta.size(), A, E)) A = HtsSigns::JValue::Object();
			if (!CorridorFile.empty() && (!HtsSigns::ReadFile(CorridorFile, Tb) || !HtsSigns::ParseJson(Tb.data(), Tb.size(), Bc, E))) { Error = "corridor overrides " + CorridorFile + ": " + E; return false; }
			std::string O = "{\"_note\": \"env-gap G1: the region's sign overrides and the corridor's (the corridor's win)\"";
			for (const char* Key : { "importance", "hindi" })
			{
				std::map<std::string, const HtsSigns::JValue*> M;
				if (const HtsSigns::JValue* V = A.Get(Key)) for (const auto& Kv : V->O) M[Kv.first] = &Kv.second;
				if (const HtsSigns::JValue* V = Bc.Get(Key)) for (const auto& Kv : V->O) M[Kv.first] = &Kv.second;
				O += std::string(", \"") + Key + "\": {"; bool bFirst = true;
				for (const auto& [K, V] : M) { O += bFirst ? "" : ", "; bFirst = false; HtsSigns::AppendString(O, K); O += ": "; if (V->K == HtsSigns::JValue::Kind::Num) O += std::to_string(static_cast<long long>(V->N)); else HtsSigns::AppendString(O, V->S); }
				O += "}";
			}
			O += ", \"skip\": [";
			bool bFirst = true;
			for (const HtsSigns::JValue* Src : { &A, &Bc }) if (const HtsSigns::JValue* V = Src->Get("skip")) for (const HtsSigns::JValue& N : V->A) { O += bFirst ? "" : ", "; bFirst = false; HtsSigns::AppendString(O, N.S); }
			O += "]}\n";
			if (!HtsSigns::WriteFile(OutFile, O)) { Error = "cannot write " + OutFile; return false; }
			return true;
		}
		/** places.json of the OSM folder with board spellings (BdBoardName), into the output's own OSM folder; the admin files beside it. */
		bool BdPlaces(const std::string& OsmDir, const std::string& OutOsm, std::string& Error)
		{
			std::error_code Ec; std::filesystem::create_directories(HtsSigns::Path8(OutOsm), Ec);
			std::string Text, E; HtsSigns::JValue Doc;
			if (!HtsSigns::ReadFile(OsmDir + "/places.json", Text) || !HtsSigns::ParseJson(Text.data(), Text.size(), Doc, E)) { Error = "places " + OsmDir + "/places.json: " + E; return false; }
			const HtsSigns::JValue* El = Doc.Get("elements");
			std::string O = "{\"elements\": [";
			bool bFirst = true;
			if (El) for (const HtsSigns::JValue& X : El->A)
			{
				const HtsSigns::JValue* Tg = X.Get("tags"); if (!Tg || Tg->Str("place").empty()) continue;
				char Ll[96]; std::snprintf(Ll, sizeof(Ll), "\"lat\": %.7f, \"lon\": %.7f", X.Num("lat", 0), X.Num("lon", 0));
				O += bFirst ? "\n" : ",\n"; bFirst = false;
				O += "{\"type\": \"node\", \"id\": " + std::to_string(static_cast<long long>(X.Num("id", 0))) + ", " + Ll + ", \"tags\": {";
				bool bT = true;
				for (const auto& [K, V] : Tg->O) { if (V.K != HtsSigns::JValue::Kind::Str) continue; O += bT ? "" : ", "; bT = false; HtsSigns::AppendString(O, K); O += ": "; HtsSigns::AppendString(O, K == "name" ? BdBoardName(V.S) : V.S); }
				O += "}}";
			}
			O += "\n]}\n";
			if (!HtsSigns::WriteFile(OutOsm + "/places.json", O)) { Error = "cannot write " + OutOsm + "/places.json"; return false; }
			for (const auto& De : std::filesystem::directory_iterator(HtsSigns::Path8(OsmDir), Ec))
			{
				const std::string Nm = HtsSigns::Utf8Of(De.path().filename());
				if (Nm.rfind("admin", 0) == 0 && Nm.size() > 5 && Nm.substr(Nm.size() - 5) == ".json") std::filesystem::copy_file(De.path(), HtsSigns::Path8(OutOsm + "/" + Nm), std::filesystem::copy_options::overwrite_existing, Ec);
			}
			return true;
		}
		/** The districts of the project's region (its regions.json entry): the sign stage takes a place named like its district as the district HQ. */
		std::string BdDistricts(const std::string& RegionsFile, const std::string& Region)
		{
			std::string Text, Err; HtsSigns::JValue Doc;
			std::string Out = "[]";
			if (!HtsSigns::ReadFile(RegionsFile, Text) || !HtsSigns::ParseJson(Text.data(), Text.size(), Doc, Err)) return Out;
			const HtsSigns::JValue* Rs = Doc.Get("regions"); const HtsSigns::JValue* Rg = Rs ? Rs->Get(Region.c_str()) : nullptr; const HtsSigns::JValue* D = Rg ? Rg->Get("districts") : nullptr;
			if (!D || D->K != HtsSigns::JValue::Kind::Arr) return Out;
			Out = "[";
			for (size_t i = 0; i < D->A.size(); ++i) { if (i) Out += ", "; HtsSigns::AppendString(Out, D->A[i].S); }
			return Out + "]";
		}
	}

	bool RunBoards(const Graph& G, const std::vector<Zone>& Zones, const std::function<double(double, double)>& GroundGrid, const std::string& Root, const std::string& OsmDir, const std::string& OutDir, BoardsOut& Out, std::vector<std::string>& Log, const std::string& CorridorOverrides)
	{
		Out = BoardsOut();
		std::error_code Ec;
		std::filesystem::create_directories(HtsSigns::Path8(OutDir), Ec);
		if (Ec) { Out.Error = "cannot make " + OutDir + ": " + Ec.message(); return false; }
		// the network in the stage's frame, and a region of this corridor at 1:1 (km on the boards = metres / 1000)
		const std::string NetFile = OutDir + "/net.json", RegFile = OutDir + "/regions.json";
		if (!HtsSigns::WriteFile(NetFile, SignsNetJson(G, Zones))) { Out.Error = "cannot write " + NetFile; return false; }
		double Half = 0;
		for (const Road& Rd : G.Roads) for (const Sample& Sm : Rd.Smp) Half = std::max(Half, std::max(std::fabs(Sm.X), std::fabs(Sm.Y)));
		Half += 2000.0;   // places a little beyond the last road still name the exits that lead there
		char Ctr[96]; std::snprintf(Ctr, sizeof(Ctr), "[%.9f, %.9f]", G.Lat0, G.Lon0);
		const std::string Reg = std::string("{\"note\": \"env-gap G1: the corridor at 1:1 for the sign stage\", \"h_scale\": 1.0, \"v_scale\": 1.0, \"regions\": {\"corridor\": {\"center\": ") + Ctr
			+ ", \"districts\": " + BdDistricts(Root + "/Data/Regions/regions.json", "uttarakhand") + "}}}\n";
		if (!HtsSigns::WriteFile(RegFile, Reg)) { Out.Error = "cannot write " + RegFile; return false; }
		// the Hindi word cache is copied: the stage adds words to it, and the project's own cache is not ours to write
		const std::string Cache = OutDir + "/hindi_cache.json";
		if (!std::filesystem::exists(HtsSigns::Path8(Cache))) std::filesystem::copy_file(HtsSigns::Path8(Root + "/Data/Regions/uttarakhand/hindi_cache.json"), HtsSigns::Path8(Cache), Ec);
		// the destinations: OSM places with their board spellings, the region's overrides plus the corridor's (real places only, each with its source)
		const std::string OsmOut = OutDir + "/osm", OvFile = OutDir + "/signs_overrides.json";
		if (!BdPlaces(OsmDir, OsmOut, Out.Error) || !BdMergeOverrides(Root + "/Data/Regions/uttarakhand/signs_overrides.json", CorridorOverrides, OvFile, Out.Error)) return false;
		HtsSigns::Options O;
		O.Region = "corridor"; O.RegionsJson = RegFile; O.NetFile = NetFile; O.OsmDir = OsmOut; O.OutDir = OutDir;
		O.KitDir = Root + "/Data/Furniture/SignKit"; O.OverridesFile = OvFile;
		O.HindiCacheFile = Cache; O.ShapeScript = Root + "/Tools/blender/hindi_outlines.ps1";
		O.GroundFn = [GroundGrid](double X, double Y) { return GroundGrid(X, -Y); };   // the stage's y runs south
		O.MatchRefs = false;   // the graph carries the OSM refs
		O.MapHalfM = Half;
		// the reassurance shields: the 1:19 maps put one every 1200 / 2000 game metres = 22.8 / 38 km of real road; at 1:1 the same real spacing (design value of the region maps)
		O.MarkerNH = 1200.0 * 19.0; O.MarkerSH = 2000.0 * 19.0;
		HtsSigns::Result Res;
		const bool bOk = HtsSigns::Run(O, Res, [&](const std::string& L) { Log.push_back("signs: " + L); });
		Out.Dir = Res.Dir; Out.Town = Res.Town; Out.Route = Res.Route; Out.Instances = Res.Instances; Out.Unplaced = Res.Unplaced;
		Out.AuditFailed = Res.AuditFailed; Out.AuditCritical = Res.AuditCritical; Out.Error = Res.Error;
		Out.Manifest = OutDir + "/signs_manifest.json"; Out.Instancesfile = OutDir + "/signs_instances.json";
		return bOk;
	}

	bool AddBoards(Input& In, const std::string& ManifestJson, std::string& Error)
	{
		HtsSigns::JValue Doc;
		if (!HtsSigns::ParseJson(ManifestJson.data(), ManifestJson.size(), Doc, Error)) return false;
		const HtsSigns::JValue* Ss = Doc.Get("signs");
		if (!Ss || Ss->K != HtsSigns::JValue::Kind::Arr) { Error = "no signs in the sign manifest"; return false; }
		for (const HtsSigns::JValue& Sg : Ss->A)
		{
			const std::string Frame = Sg.Str("frame");
			if (Frame.empty()) continue;
			// the footprint: a square of the board's width round its posts (the stage's frames face the traffic; a square holds every yaw), its height for the record
			const double W = std::max(0.5, Sg.Num("w", 1.0)), Hh = Sg.Num("h", 1.0);
			KitPiece K; K.Bbox[0] = -0.5 * W; K.Bbox[1] = 0.5 * W; K.Bbox[2] = -0.5 * W; K.Bbox[3] = 0.5 * W; K.Bbox[4] = -0.5; K.Bbox[5] = Hh + 2.0;
			In.Kit[Frame] = K;
			Placement P; P.Mesh = Frame; P.Rule = "G1"; P.Clause = "sign stage (HtsSigns): " + Sg.Str("type");
			P.X = Sg.Num("x", 0.0); P.Y = -Sg.Num("y", 0.0); P.Z = Sg.Num("z", 0.0); P.Yaw = -Sg.Num("yaw_deg", 0.0);   // the stage's game frame (y south) back to the grid
			In.Fixed.push_back(P);
		}
		return true;
	}

	std::string MergeInstances(const std::string& A, const std::string& Bj)
	{
		// two objects {mesh: [[...]], ...} with different meshes: one object
		const size_t Ae = A.find_last_of('}'), Bs = Bj.find('{');
		if (Ae == std::string::npos || Bs == std::string::npos) return A;
		std::string Inner = Bj.substr(Bs + 1); const size_t Be = Inner.find_last_of('}'); if (Be == std::string::npos) return A; Inner = Inner.substr(0, Be);
		bool bEmptyB = Inner.find_first_not_of(" \t\r\n") == std::string::npos;
		std::string Head = A.substr(0, Ae); const size_t Last = Head.find_last_not_of(" \t\r\n");
		const bool bEmptyA = Last != std::string::npos && Head[Last] == '{';
		if (bEmptyB) return A;
		return Head + (bEmptyA ? "" : ",") + Inner + "}\n";
	}

	std::string CorridorOverridesFile(const std::string& Root, const std::string& Name)
	{
		if (Name.empty() || Root.empty()) return std::string();
		const std::string F = Root + "/Data/Furniture/RoadsideKit/signs/" + Name + "_overrides.json";
		std::error_code Ec;
		return std::filesystem::exists(HtsSigns::Path8(F), Ec) ? F : std::string();
	}
}
