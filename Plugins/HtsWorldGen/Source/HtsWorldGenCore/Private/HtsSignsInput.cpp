#ifdef _MSC_VER
#pragma float_control(precise, on)
#pragma fp_contract(off)
#endif

#include "HtsSignsInput.h"

#include "HtsSignsText.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>

namespace HtsSigns
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;

		bool Contains(const char* B, size_t N, const char* Needle)
		{
			const size_t L = std::strlen(Needle);
			if (N < L) return false;
			return std::search(B, B + N, Needle, Needle + L) != B + N;
		}

		/** (tag value up to the first ';') trimmed, like Python's split(';')[0].strip(). */
		std::string SplitFirst(const std::string& S)
		{
			const size_t P = S.find(';');
			return Trim(P == std::string::npos ? S : S.substr(0, P));
		}

		bool LatinName(const JValue& Tags, std::string& Out)
		{
			static const char* Keys[] = { "name:en", "name", "int_name", "alt_name", "name:en-Latn" };
			for (const char* K : Keys)
			{
				const std::string V = SplitFirst(Tags.Str(K));
				if (!V.empty() && IsLatinText(V)) { Out = V; return true; }
			}
			return false;
		}

		int ImportanceOf(const Place& P)
		{
			if (P.Hq) return 1;
			if (P.Type == "city") return (P.Pop >= 30000 || P.Pop == 0) ? 1 : 2;
			if (P.Type == "town") return 2;
			if (P.Type == "village") return P.Pop >= 5000 ? 3 : 4;
			return 4;
		}

		int RankOf(const std::string& T) { return T == "city" ? 0 : T == "town" ? 1 : T == "suburb" ? 2 : T == "village" ? 3 : T == "hamlet" ? 4 : 9; }
	}

	std::string Sprintf1(const char* Format, double V)
	{
		char B[128];
		std::snprintf(B, sizeof(B), Format, V);
		return B;
	}

	// ================================================================================ region
	void Region::Update() { MLon = 111320.0 * std::cos(Lat0 * (kPi / 180.0)); }

	void Region::ToGame(double Lat, double Lon, double& X, double& Y) const
	{
		X = (Lon - Lon0) * MLon / H;
		Y = -(Lat - Lat0) * MLat / H;
	}

	bool LoadRegion(const Options& O, Region& R, std::string& Error)
	{
		R.Id = O.Region;
		JValue Doc;
		bool HaveDoc = false;
		if (!O.RegionsJson.empty())
		{
			std::string Text;
			if (ReadFile(O.RegionsJson, Text)) { std::string E; HaveDoc = ParseJson(Text.data(), Text.size(), Doc, E); }
		}
		R.H = HaveDoc ? Doc.Num("h_scale", 19.0) : 19.0;
		R.V = HaveDoc ? Doc.Num("v_scale", 10.0) : 10.0;
		bool HaveCentre = false;
		if (HaveDoc)
			if (const JValue* Rs = Doc.Get("regions"))
				if (const JValue* Rg = Rs->Get(O.Region.c_str()))
				{
					if (const JValue* C = Rg->Get("center"))
						if (C->K == JValue::Kind::Nums && C->V.size() >= 2) { R.Lat0 = C->V[0]; R.Lon0 = C->V[1]; HaveCentre = true; }
					if (const JValue* D = Rg->Get("districts"))
						if (D->K == JValue::Kind::Arr)
							for (const JValue& N : D->A)
							{
								std::string S = N.S;
								for (size_t P = S.find(" district"); P != std::string::npos; P = S.find(" district")) S.erase(P, 9);
								R.Districts.insert(Fold(S));
							}
				}
		if (O.HaveCenter) { R.Lat0 = O.Lat0; R.Lon0 = O.Lon0; HaveCentre = true; }
		if (HaveCentre && (!std::isfinite(R.Lat0) || !std::isfinite(R.Lon0) || std::fabs(R.Lat0) > 90.0 || std::fabs(R.Lon0) > 360.0)) { Error = "the centre of the map (" + std::to_string(R.Lat0) + ", " + std::to_string(R.Lon0) + ") is not a place on Earth"; return false; }
		if (!HaveCentre) { Error = "region " + O.Region + " not found in " + O.RegionsJson + " and no centre given"; return false; }
		R.KmScale = O.KmScale;
		if (!(O.MapHalfM > 0.0) || !std::isfinite(O.MapHalfM)) { Error = "invalid option: MapHalfM (half the map width) must be a number above 0"; return false; }
		R.Half = O.MapHalfM;
		R.Update();
		return true;
	}

	// ================================================================================ OSM element files
	bool ForEachElement(const std::string& Path, const std::function<bool(const char*, size_t)>& Prefilter, const std::function<void(const JValue&)>& Fn, std::string& Error)
	{
		std::string Text;
		if (!ReadFile(Path, Text)) { Error = "cannot read " + Path; return false; }
		// one element per line? the first line that starts an element must parse on its own
		bool OnePerLine = false;
		{
			size_t Pos = 0;
			for (int Lines = 0; Lines < 8 && Pos < Text.size(); ++Lines)
			{
				size_t End = Text.find('\n', Pos);
				if (End == std::string::npos) End = Text.size();
				if (Text.compare(Pos, 7, "{\"type\"") == 0)
				{
					size_t E = End;
					while (E > Pos && (Text[E - 1] == ',' || Text[E - 1] == '\r' || Text[E - 1] == ' ')) --E;
					JValue Probe; std::string Err;
					OnePerLine = ParseJson(Text.data() + Pos, E - Pos, Probe, Err);
					break;
				}
				Pos = End + 1;
			}
		}
		if (OnePerLine)
		{
			size_t Pos = 0;
			while (Pos < Text.size())
			{
				size_t End = Text.find('\n', Pos);
				if (End == std::string::npos) End = Text.size();
				if (Text.compare(Pos, 7, "{\"type\"") == 0)
				{
					size_t E = End;
					while (E > Pos && (Text[E - 1] == ',' || Text[E - 1] == '\r' || Text[E - 1] == ' ')) --E;
					if (!Prefilter || Prefilter(Text.data() + Pos, E - Pos))
					{
						JValue V; std::string Err;
						if (!ParseJson(Text.data() + Pos, E - Pos, V, Err)) { Error = Path + ": " + Err; return false; }
						Fn(V);
					}
				}
				Pos = End + 1;
			}
			return true;
		}
		JValue Doc;
		if (!ParseJson(Text.data(), Text.size(), Doc, Error)) { Error = Path + ": " + Error; return false; }
		const JValue* El = Doc.Get("elements");
		if (!El) { Error = Path + ": no elements"; return false; }
		for (const JValue& E : El->A) Fn(E);
		return true;
	}

	// ================================================================================ places
	void LoadOverrides(const std::string& File, Overrides& O)
	{
		std::string Text;
		if (File.empty() || !ReadFile(File, Text)) return;
		JValue Doc; std::string E;
		if (!ParseJson(Text.data(), Text.size(), Doc, E)) return;
		if (const JValue* I = Doc.Get("importance")) for (const auto& M : I->O) O.Imp[Fold(M.first)] = static_cast<int>(M.second.N);
		if (const JValue* H = Doc.Get("hindi")) for (const auto& M : H->O) O.Hindi[Fold(M.first)] = M.second.S;
		if (const JValue* S = Doc.Get("skip")) for (const JValue& N : S->A) O.Skip.insert(Fold(N.S));
	}

	bool LoadPlaces(const Options& Opt, const Region& Rg, const Overrides& Ov, std::vector<Place>& Out, std::string& Error)
	{
		// district HQ from admin_centre members (the extract of this project has none: then the place named like its district is the HQ)
		std::unordered_set<int64_t> HqIds;
		{
			std::error_code Ec;
			if (std::filesystem::is_directory(Path8(Opt.OsmDir), Ec))
				for (const auto& De : std::filesystem::directory_iterator(Path8(Opt.OsmDir), Ec))
				{
					std::string Low = Utf8Of(De.path().filename());
					for (char& C : Low) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
					if (Low.compare(0, 5, "admin") != 0 || Low.size() < 10 || Low.substr(Low.size() - 5) != ".json") continue;
					std::string Err;
					ForEachElement(Utf8Of(De.path()), [](const char* B, size_t N) { return Contains(B, N, "admin_centre"); }, [&](const JValue& E)
					{
						if (E.Str("type") != "relation") return;
						const JValue* Tags = E.Get("tags");
						const std::string Lvl = Tags ? Tags->Str("admin_level") : std::string();
						if (Lvl != "4" && Lvl != "5" && Lvl != "6") return;
						const JValue* Mem = E.Get("members");
						if (!Mem || Mem->K != JValue::Kind::Arr) return;
						for (const JValue& M : Mem->A)
							if (M.Str("role") == "admin_centre" && M.Str("type") == "node") HqIds.insert(static_cast<int64_t>(M.Num("ref", 0.0)));
					}, Err);
				}
		}
		std::vector<Place> Raw;
		if (!ForEachElement(Opt.OsmDir + "/places.json", [](const char* B, size_t N) { return Contains(B, N, "\"node\"") && Contains(B, N, "\"place\""); }, [&](const JValue& E)
		{
			if (E.Str("type") != "node") return;
			const JValue* Tags = E.Get("tags");
			if (!Tags) return;
			const std::string Pt = Tags->Str("place");
			if (Pt != "city" && Pt != "town" && Pt != "village" && Pt != "hamlet" && Pt != "suburb") return;
			std::string Nm;
			if (!LatinName(*Tags, Nm)) return;
			Nm = CleanBoardText(Nm);
			if (IsUpperAscii(Nm) && Nm.size() > 3) Nm = TitleAscii(Nm);
			if (Nm.empty() || Ov.Skip.count(Fold(Nm))) return;
			double X, Y;
			Rg.ToGame(E.Num("lat", 0.0), E.Num("lon", 0.0), X, Y);
			if (!Rg.Inside(X, Y, 40.0)) return;
			Place P;
			P.Id = static_cast<int64_t>(E.Num("id", 0.0));
			P.Name = Nm; P.Type = Pt; P.X = X; P.Y = Y;
			P.Pop = ParsePopulation(Tags->Str("population"));
			if (P.Pop > 3000000) P.Pop = 0;
			std::string Hi = SplitFirst(Tags->Str("name:hi"));
			if (Hi.empty()) Hi = SplitFirst(Tags->Str("name:ne"));
			P.Hi = Hi;
			P.Ele = Tags->Str("ele");
			P.HaveEle = !P.Ele.empty();
			P.Hq = HqIds.count(P.Id) > 0 || ((Pt == "city" || Pt == "town") && Rg.Districts.count(Fold(Nm)) > 0);
			Raw.push_back(std::move(P));
		}, Error)) return false;
		// an override applies to THE place of that name (the most important one), not to every hamlet that carries the same name
		std::unordered_set<std::string> Keys;
		for (const auto& M : Ov.Imp) Keys.insert(M.first);
		for (const auto& M : Ov.Hindi) Keys.insert(M.first);
		struct BestOf { int Imp, Rank; long long NegPop; size_t Index; };
		std::unordered_map<std::string, BestOf> Best;
		for (size_t I = 0; I < Raw.size(); ++I)
		{
			Raw[I].Importance = ImportanceOf(Raw[I]);
			const std::string K = Fold(Raw[I].Name);
			if (!Keys.count(K)) continue;
			const BestOf Sk{ Raw[I].Importance, RankOf(Raw[I].Type), -Raw[I].Pop, I };
			const auto It = Best.find(K);
			const bool Less = It == Best.end() || Sk.Imp < It->second.Imp || (Sk.Imp == It->second.Imp && (Sk.Rank < It->second.Rank || (Sk.Rank == It->second.Rank && Sk.NegPop < It->second.NegPop)));
			if (Less) Best[K] = Sk;
		}
		for (const auto& B : Best)
		{
			Place& P = Raw[B.second.Index];
			const auto Ii = Ov.Imp.find(B.first);
			if (Ii != Ov.Imp.end()) P.Importance = Ii->second;
			const auto Hi = Ov.Hindi.find(B.first);
			if (Hi != Ov.Hindi.end()) P.Hi = Hi->second;
		}
		// one place per name within 3 km: the most important one
		std::stable_sort(Raw.begin(), Raw.end(), [](const Place& A, const Place& B) { return A.Importance < B.Importance || (A.Importance == B.Importance && -A.Pop < -B.Pop); });
		std::unordered_map<std::string, std::vector<std::array<double, 2>>> Seen;
		Out.clear();
		for (const Place& P : Raw)
		{
			auto& L = Seen[Fold(P.Name)];
			bool Dup = false;
			for (const auto& Q : L) if (std::hypot(P.X - Q[0], P.Y - Q[1]) < 3000.0 / Rg.H) { Dup = true; break; }
			if (Dup) continue;
			L.push_back({ P.X, P.Y });
			Out.push_back(P);
		}
		return true;
	}

	// ================================================================================ Hindi words
	std::string HindiKey(const std::string& Latin, const std::string& Hindi)
	{
		std::string S = Slug(Latin);
		if (S.size() > 20) S = S.substr(0, 20);
		return S + "_" + Sha1Hex4(NormalizeNFC(Hindi));
	}

	void ShapeMissing(const std::vector<std::pair<std::string, std::string>>& Texts, const std::string& CachePath, const std::string& Script, JValue& Cache, const LogFn& Log)
	{
		std::vector<std::pair<std::string, std::string>> Need;
		for (const auto& T : Texts) if (!Cache.Get(T.first.c_str())) Need.push_back(T);
		if (Need.empty()) return;
		std::error_code Ec;
		if (Script.empty() || !std::filesystem::exists(Path8(Script), Ec)) { Log("WARNING: hindi_outlines.ps1 not found: " + std::to_string(Need.size()) + " words stay Latin only"); return; }
		const std::string In = CachePath + ".in.json", Out = CachePath + ".out.json";
		JValue Arr = JValue::Array();
		for (const auto& T : Need) { JValue O = JValue::Object(); O.Add("key", JValue::Text(T.first)); O.Add("text", JValue::Text(T.second)); Arr.Push(std::move(O)); }
		std::string Json;
		Serialize(Arr, Json, false);
		WriteFile(In, Json);
		std::filesystem::remove(Path8(Out), Ec);
		const std::string Cmd = "powershell -NoProfile -ExecutionPolicy Bypass -File \"" + Script + "\" \"" + In + "\" \"" + Out + "\"";
#ifdef _WIN32
		const int Rc = _wsystem(Path8(Cmd).wstring().c_str());      // UTF-8 command line: the narrow system() reads the ANSI code page
#else
		const int Rc = std::system(Cmd.c_str());
#endif
		std::string Text;
		if (Rc == 0 && ReadFile(Out, Text))
		{
			JValue Shaped; std::string E;
			if (ParseJson(Text.data(), Text.size(), Shaped, E) && Shaped.K == JValue::Kind::Obj)
				for (auto& M : Shaped.O) Cache.O.emplace_back(M.first, std::move(M.second));
			else Log("WARNING: Hindi shaping gave no readable result: " + E);
		}
		else Log("WARNING: Hindi shaping failed (exit " + std::to_string(Rc) + "): those words stay Latin only");
		std::filesystem::remove(Path8(In), Ec); std::filesystem::remove(Path8(Out), Ec);
		std::string Dump;
		Serialize(Cache, Dump, false);
		WriteFile(CachePath, Dump);
	}

	// ================================================================================ OSM road refs -> prepared roads
	void MatchRefs(const Options& Opt, const Region& Rg, Net& N, const LogFn& Log)
	{
		const auto T0 = std::chrono::steady_clock::now();
		struct RefWay { std::string Ref, Name; };
		std::vector<RefWay> Ways;
		std::vector<double> Ax, Ay, Bx, By;
		std::vector<int> Wi;
		std::string Error;
		ForEachElement(Opt.OsmDir + "/roads.json", [](const char* B, size_t L) { return Contains(B, L, "\"highway\"") && (Contains(B, L, "\"ref\"") || Contains(B, L, "\"name\"")); }, [&](const JValue& E)
		{
			if (E.Str("type") != "way") return;
			const JValue* Tags = E.Get("tags");
			if (!Tags || !Tags->Get("highway")) return;
			const std::string Ref = Tags->Str("ref"), Name = Tags->Str("name");
			if (Ref.empty() && Name.empty()) return;
			const JValue* G = E.Get("geometry");
			if (!G || G->K != JValue::Kind::Arr || G->A.size() < 2) return;
			const int W = static_cast<int>(Ways.size());
			Ways.push_back({ NormRef(Ref), Trim(Name) });
			double Px = 0, Py = 0;
			for (size_t I = 0; I < G->A.size(); ++I)
			{
				double X, Y;
				Rg.ToGame(G->A[I].Num("lat", 0.0), G->A[I].Num("lon", 0.0), X, Y);
				if (I > 0) { Ax.push_back(Px); Ay.push_back(Py); Bx.push_back(X); By.push_back(Y); Wi.push_back(W); }
				Px = X; Py = Y;
			}
		}, Error);
		if (!Error.empty()) Log("WARNING: road refs from OSM: " + Error);
		const double Cell = 64.0;
		std::unordered_map<int64_t, std::vector<int>> Cells;
		for (size_t K = 0; K < Ax.size(); ++K)
		{
			const double X0 = std::min(Ax[K], Bx[K]), X1 = std::max(Ax[K], Bx[K]), Y0 = std::min(Ay[K], By[K]), Y1 = std::max(Ay[K], By[K]);
			for (int Gx = static_cast<int>(FloorDiv(X0 - 12, Cell)); Gx <= static_cast<int>(FloorDiv(X1 + 12, Cell)); ++Gx)
				for (int Gy = static_cast<int>(FloorDiv(Y0 - 12, Cell)); Gy <= static_cast<int>(FloorDiv(Y1 + 12, Cell)); ++Gy) Cells[Net::CellKey(Gx, Gy)].push_back(static_cast<int>(K));
		}
		Log("OSM ways with a ref or name: " + std::to_string(Ways.size()) + " (" + std::to_string(Ax.size()) + " segments)");
		int NRef = 0;
		for (Road& R : N.Roads)
		{
			if (R.Cls > 2 && R.Ref.empty()) continue;
			const double L = R.Len;
			const double Step = std::max(25.0, L / 20.0);
			std::vector<double> Ss;
			if (L > 0)
			{
				const int Count = static_cast<int>(std::ceil((L + 1e-6) / Step));
				for (int I = 0; I < Count; ++I) Ss.push_back(static_cast<double>(I) * ((0.0 + Step) - 0.0));
			}
			else Ss.push_back(0.0);
			std::vector<double> Px(R.P.size()), Py(R.P.size());
			for (size_t I = 0; I < R.P.size(); ++I) { Px[I] = R.P[I].X; Py[I] = R.P[I].Y; }
			std::vector<std::pair<std::pair<std::string, std::string>, int>> Votes;     // in the order the keys first got a vote
			int Nv = 0;
			for (const double S : Ss)
			{
				if (R.P.empty()) break;
				const double X = Interp(S, R.Cum, Px), Y = Interp(S, R.Cum, Py);
				const auto It = Cells.find(Net::CellKey(static_cast<int>(FloorDiv(X, Cell)), static_cast<int>(FloorDiv(Y, Cell))));
				if (It == Cells.end()) continue;
				double Bd = std::numeric_limits<double>::infinity();
				int Bk = -1;
				for (const int K : It->second)
				{
					const size_t Ki = static_cast<size_t>(K);
					const double Abx = Bx[Ki] - Ax[Ki], Aby = By[Ki] - Ay[Ki];
					const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
					const double T = std::min(1.0, std::max(0.0, ((X - Ax[Ki]) * Abx + (Y - Ay[Ki]) * Aby) / L2));
					const double D = std::hypot(X - (Ax[Ki] + T * Abx), Y - (Ay[Ki] + T * Aby));
					if (D < Bd) { Bd = D; Bk = K; }
				}
				if (Bk >= 0 && Bd <= 14.0)
				{
					const RefWay& W = Ways[static_cast<size_t>(Wi[static_cast<size_t>(Bk)])];
					const auto Key = std::make_pair(W.Ref, W.Name);
					bool Found = false;
					for (auto& V : Votes) if (V.first == Key) { ++V.second; Found = true; break; }
					if (!Found) Votes.emplace_back(Key, 1);
					++Nv;
				}
			}
			if (!Nv) continue;
			size_t Best = 0;
			for (size_t I = 1; I < Votes.size(); ++I) if (Votes[I].second > Votes[Best].second) Best = I;
			if (static_cast<double>(Votes[Best].second) >= 0.4 * static_cast<double>(Ss.size()))
			{
				if (R.Ref.empty() && !Votes[Best].first.first.empty()) { R.Ref = Votes[Best].first.first; ++NRef; }
				if (R.Name.empty() && !Votes[Best].first.second.empty()) R.Name = Votes[Best].first.second;
			}
		}
		const double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		Log("refs set from OSM ways: " + std::to_string(NRef) + " roads (" + Sprintf1("%.1f", Secs) + " s)");
	}
}
