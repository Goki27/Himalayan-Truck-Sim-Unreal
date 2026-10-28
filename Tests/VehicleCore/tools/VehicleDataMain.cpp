// vehicle_data: builds Data/Vehicles/catalogue.json from the Unity truck exports (rig reports, TruckSpec assets, TruckCatalog) and the prepared Indian vehicles (Docs/Research/AssetOriginals/manifest.json),
// and writes Docs/VEHICLE_CATALOGUE.md from it. C++ port of Tools/vehicles/build_vehicle_data.py and make_catalogue_doc.py (the output is character for character the same as the Python one, which
// is why the JSON writer reproduces Python's json.dump(indent=1): key order, float repr, \uXXXX escapes).
// The JSON is the readable source of the vehicle data assets: the UHtsVehicleSpec / UHtsVehicleDef / UHtsVehicleCatalogue assets are made from it in the editor (Tools/vehicles/ue_make_vehicle_assets.py
// for now, to be ported with the other Unreal automation scripts).
// Usage: vehicle_data catalogue     (writes Data/Vehicles/catalogue.json)
//        vehicle_data doc           (writes Docs/VEHICLE_CATALOGUE.md from the catalogue)
// Conventions: vehicle space X forward, Y right, Z up, metres, origin on the ground. The Unity reports are Unity space (x right, y up, z forward).
// Numbers that differ from the Unity game on purpose are marked 'UE:' (real engine / axle numbers of the proof sprint, centre of gravity from the front axle share).
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdarg>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{
	const std::string UNITY = "D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim";
	const std::string ROOT = "D:/HimalayanTruckSim_UE/HimalayanTruckSim";
	const std::string RHD = "D:/HimalayanTruckSim_UE/assets/trucks_rhd";      // the right-hand-drive cabs (Tools/blender/make_rhd_cabs.py): <folder>/<folder>_report.json is the Unity report with the interior's numbers mirrored
	const std::string OUT = ROOT + "/Data/Vehicles/catalogue.json";
	const std::string INDIAN = ROOT + "/Docs/Research/AssetOriginals";   // names.json, manifest.json, Rigged/: the original names live outside Data/ (nothing real ships)

	// ------------------------------------------------------------------------------------------------ a JSON value that keeps the order of the keys and the difference between int and float
	struct Jv
	{
		enum Kind { Null, Bool, Int, Float, Str, Arr, Obj } K = Null;
		bool B = false;
		long long I = 0;
		double D = 0.0;
		std::string S;
		std::vector<Jv> A;
		std::vector<std::pair<std::string, Jv>> O;

		Jv() = default;
		static Jv Boolean(bool V) { Jv J; J.K = Bool; J.B = V; return J; }
		static Jv Integer(long long V) { Jv J; J.K = Int; J.I = V; return J; }
		static Jv Real(double V) { Jv J; J.K = Float; J.D = V; return J; }
		static Jv Text(const std::string& V) { Jv J; J.K = Str; J.S = V; return J; }
		static Jv Array() { Jv J; J.K = Arr; return J; }
		static Jv Object() { Jv J; J.K = Obj; return J; }
		static Jv Reals(std::initializer_list<double> L) { Jv J = Array(); for (double V : L) J.A.push_back(Real(V)); return J; }

		/** Python dict assignment: replaces the value of a key in place, appends a new key. */
		Jv& Set(const std::string& Key, Jv V)
		{
			for (auto& KV : O) if (KV.first == Key) { KV.second = std::move(V); return KV.second; }
			O.emplace_back(Key, std::move(V));
			return O.back().second;
		}
		const Jv* Get(const std::string& Key) const { for (const auto& KV : O) if (KV.first == Key) return &KV.second; return nullptr; }
		const Jv& At(const std::string& Key) const { const Jv* V = Get(Key); if (!V) { std::fprintf(stderr, "missing key %s\n", Key.c_str()); std::exit(3); } return *V; }
		double Num() const { return K == Int ? static_cast<double>(I) : D; }
		bool Truthy() const { switch (K) { case Null: return false; case Bool: return B; case Int: return I != 0; case Float: return D != 0.0; case Str: return !S.empty(); case Arr: return !A.empty(); default: return !O.empty(); } }
	};

	// ---- the number text of Python's repr(float)
	std::string PyRepr(double X)
	{
		if (std::isnan(X)) return "NaN";
		if (std::isinf(X)) return X > 0 ? "Infinity" : "-Infinity";
		if (X == 0.0) return std::signbit(X) ? "-0.0" : "0.0";
		char Buf[64];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), X, std::chars_format::scientific);
		const std::string Sci(Buf, R.ptr);
		const bool bNeg = Sci[0] == '-';
		const size_t Epos = Sci.find('e');
		std::string Mant = Sci.substr(bNeg ? 1 : 0, Epos - (bNeg ? 1 : 0));
		const int Exp = std::atoi(Sci.c_str() + Epos + 1);
		std::string Digits;
		for (char C : Mant) if (C != '.') Digits += C;
		const int DecPt = Exp + 1;
		std::string Out;
		if (Exp >= -4 && Exp < 16)
		{
			if (DecPt <= 0) Out = "0." + std::string(-DecPt, '0') + Digits;
			else if (DecPt >= static_cast<int>(Digits.size())) Out = Digits + std::string(DecPt - Digits.size(), '0') + ".0";
			else Out = Digits.substr(0, DecPt) + "." + Digits.substr(DecPt);
		}
		else
		{
			Out = Digits.substr(0, 1) + (Digits.size() > 1 ? "." + Digits.substr(1) : "") + "e" + (Exp < 0 ? "-" : "+");
			const int AE = std::abs(Exp);
			if (AE < 10) Out += "0";
			Out += std::to_string(AE);
		}
		return (bNeg ? "-" : "") + Out;
	}

	/** Python round(x, n) for n digits: the correctly rounded decimal of the exact binary value. */
	double PyRound(double X, int Digits)
	{
		char Buf[64];
		std::snprintf(Buf, sizeof(Buf), "%.*f", Digits, X);
		return std::strtod(Buf, nullptr);
	}

	// ---- json.dump(..., indent=1) with ensure_ascii
	void DumpString(std::string& Out, const std::string& S)
	{
		Out += '"';
		for (size_t I = 0; I < S.size();)
		{
			const unsigned char C = static_cast<unsigned char>(S[I]);
			uint32_t Cp = C;
			size_t Len = 1;
			if (C >= 0xF0) { Cp = C & 0x07; Len = 4; } else if (C >= 0xE0) { Cp = C & 0x0F; Len = 3; } else if (C >= 0xC0) { Cp = C & 0x1F; Len = 2; }
			for (size_t K = 1; K < Len && I + K < S.size(); ++K) Cp = (Cp << 6) | (static_cast<unsigned char>(S[I + K]) & 0x3F);
			I += Len;
			char Esc[16];
			if (Cp == '"') Out += "\\\"";
			else if (Cp == '\\') Out += "\\\\";
			else if (Cp == '\n') Out += "\\n";
			else if (Cp == '\r') Out += "\\r";
			else if (Cp == '\t') Out += "\\t";
			else if (Cp == '\b') Out += "\\b";
			else if (Cp == '\f') Out += "\\f";
			else if (Cp >= 0x20 && Cp <= 0x7E) Out += static_cast<char>(Cp);
			else if (Cp < 0x10000) { std::snprintf(Esc, sizeof(Esc), "\\u%04x", Cp); Out += Esc; }
			else { const uint32_t V = Cp - 0x10000; std::snprintf(Esc, sizeof(Esc), "\\u%04x\\u%04x", 0xD800 + (V >> 10), 0xDC00 + (V & 0x3FF)); Out += Esc; }
		}
		Out += '"';
	}

	void Dump(std::string& Out, const Jv& V, int Depth)
	{
		const std::string Pad(static_cast<size_t>(Depth + 1), ' '), PadEnd(static_cast<size_t>(Depth), ' ');
		switch (V.K)
		{
		case Jv::Null: Out += "null"; break;
		case Jv::Bool: Out += V.B ? "true" : "false"; break;
		case Jv::Int: Out += std::to_string(V.I); break;
		case Jv::Float: Out += PyRepr(V.D); break;
		case Jv::Str: DumpString(Out, V.S); break;
		case Jv::Arr:
			if (V.A.empty()) { Out += "[]"; break; }
			Out += "[\n";
			for (size_t I = 0; I < V.A.size(); ++I) { Out += Pad; Dump(Out, V.A[I], Depth + 1); Out += I + 1 < V.A.size() ? ",\n" : "\n"; }
			Out += PadEnd + "]";
			break;
		case Jv::Obj:
			if (V.O.empty()) { Out += "{}"; break; }
			Out += "{\n";
			for (size_t I = 0; I < V.O.size(); ++I) { Out += Pad; DumpString(Out, V.O[I].first); Out += ": "; Dump(Out, V.O[I].second, Depth + 1); Out += I + 1 < V.O.size() ? ",\n" : "\n"; }
			Out += PadEnd + "}";
			break;
		}
	}

	// ---- a strict JSON reader (the Unity reports and the manifest)
	struct Reader
	{
		const std::string& T;
		size_t P = 0;
		bool bFail = false;
		explicit Reader(const std::string& Text) : T(Text) {}
		void Ws() { while (P < T.size() && (T[P] == ' ' || T[P] == '\n' || T[P] == '\r' || T[P] == '\t')) ++P; }
		static void Utf8(std::string& S, uint32_t Cp)
		{
			if (Cp < 0x80) S += static_cast<char>(Cp);
			else if (Cp < 0x800) { S += static_cast<char>(0xC0 | (Cp >> 6)); S += static_cast<char>(0x80 | (Cp & 0x3F)); }
			else if (Cp < 0x10000) { S += static_cast<char>(0xE0 | (Cp >> 12)); S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F)); S += static_cast<char>(0x80 | (Cp & 0x3F)); }
			else { S += static_cast<char>(0xF0 | (Cp >> 18)); S += static_cast<char>(0x80 | ((Cp >> 12) & 0x3F)); S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F)); S += static_cast<char>(0x80 | (Cp & 0x3F)); }
		}
		std::string Str()
		{
			std::string S;
			++P;                                       // the opening quote
			while (P < T.size() && T[P] != '"')
			{
				if (T[P] != '\\') { S += T[P++]; continue; }
				++P;
				const char E = T[P++];
				switch (E)
				{
				case 'n': S += '\n'; break; case 'r': S += '\r'; break; case 't': S += '\t'; break; case 'b': S += '\b'; break; case 'f': S += '\f'; break;
				case 'u':
				{
					uint32_t Cp = static_cast<uint32_t>(std::strtoul(T.substr(P, 4).c_str(), nullptr, 16));
					P += 4;
					if (Cp >= 0xD800 && Cp < 0xDC00 && T.compare(P, 2, "\\u") == 0) { const uint32_t Lo = static_cast<uint32_t>(std::strtoul(T.substr(P + 2, 4).c_str(), nullptr, 16)); P += 6; Cp = 0x10000 + ((Cp - 0xD800) << 10) + (Lo - 0xDC00); }
					Utf8(S, Cp);
					break;
				}
				default: S += E; break;
				}
			}
			++P;                                       // the closing quote
			return S;
		}
		Jv Value()
		{
			Ws();
			if (P >= T.size()) { bFail = true; return Jv(); }
			const char C = T[P];
			if (C == '{')
			{
				Jv V = Jv::Object();
				++P; Ws();
				if (T[P] == '}') { ++P; return V; }
				while (true)
				{
					Ws();
					std::string Key = Str();
					Ws(); ++P;                         // the colon
					V.Set(Key, Value());
					Ws();
					if (T[P] == ',') { ++P; continue; }
					++P; break;
				}
				return V;
			}
			if (C == '[')
			{
				Jv V = Jv::Array();
				++P; Ws();
				if (T[P] == ']') { ++P; return V; }
				while (true)
				{
					V.A.push_back(Value());
					Ws();
					if (T[P] == ',') { ++P; continue; }
					++P; break;
				}
				return V;
			}
			if (C == '"') return Jv::Text(Str());
			if (T.compare(P, 4, "true") == 0) { P += 4; return Jv::Boolean(true); }
			if (T.compare(P, 5, "false") == 0) { P += 5; return Jv::Boolean(false); }
			if (T.compare(P, 4, "null") == 0) { P += 4; return Jv(); }
			const size_t Start = P;
			bool bFloat = false;
			while (P < T.size() && (std::isdigit(static_cast<unsigned char>(T[P])) || T[P] == '-' || T[P] == '+' || T[P] == '.' || T[P] == 'e' || T[P] == 'E')) { if (T[P] == '.' || T[P] == 'e' || T[P] == 'E') bFloat = true; ++P; }
			const std::string N = T.substr(Start, P - Start);
			if (N.empty()) { bFail = true; return Jv(); }
			return bFloat ? Jv::Real(std::strtod(N.c_str(), nullptr)) : Jv::Integer(std::strtoll(N.c_str(), nullptr, 10));
		}
	};

	bool ReadFile(const std::string& Path, std::string& Out)
	{
		std::ifstream In(Path, std::ios::binary);
		if (!In) { std::fprintf(stderr, "cannot read %s\n", Path.c_str()); return false; }
		Out.assign((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
		if (Out.size() >= 3 && static_cast<unsigned char>(Out[0]) == 0xEF && static_cast<unsigned char>(Out[1]) == 0xBB && static_cast<unsigned char>(Out[2]) == 0xBF) Out.erase(0, 3);
		return true;
	}

	bool ReadJson(const std::string& Path, Jv& Out)
	{
		std::string Text;
		if (!ReadFile(Path, Text)) return false;
		Reader R(Text);
		Out = R.Value();
		if (R.bFail) { std::fprintf(stderr, "%s is not valid JSON\n", Path.c_str()); return false; }
		return true;
	}

	std::vector<std::string> Lines(const std::string& Text)
	{
		std::vector<std::string> L;
		std::string Cur;
		for (char C : Text) { if (C == '\n') { if (!Cur.empty() && Cur.back() == '\r') Cur.pop_back(); L.push_back(Cur); Cur.clear(); } else Cur += C; }
		if (!Cur.empty()) { if (Cur.back() == '\r') Cur.pop_back(); L.push_back(Cur); }
		return L;
	}

	bool IsWord(char C) { return std::isalnum(static_cast<unsigned char>(C)) || C == '_'; }

	// ------------------------------------------------------------------------------------------------ the Unity assets: flat 'key: value' lists plus the list gearRatios
	struct Flat
	{
		std::map<std::string, std::string> V;
		std::map<std::string, std::vector<double>> List;
		bool Has(const std::string& K) const { return V.count(K) > 0 || List.count(K) > 0; }
	};

	Flat ParseYamlFlat(const std::string& Text)
	{
		Flat F;
		std::string Key;
		bool bListKey = false;
		for (const std::string& Line : Lines(Text))
		{
			// '^  (\w+):\s*(.*)$'
			if (Line.size() > 2 && Line.compare(0, 2, "  ") == 0 && IsWord(Line[2]))
			{
				size_t E = 2;
				while (E < Line.size() && IsWord(Line[E])) ++E;
				if (E < Line.size() && Line[E] == ':')
				{
					Key = Line.substr(2, E - 2);
					size_t S = E + 1;
					while (S < Line.size() && std::isspace(static_cast<unsigned char>(Line[S]))) ++S;
					std::string V = Line.substr(S);
					while (!V.empty() && std::isspace(static_cast<unsigned char>(V.back()))) V.pop_back();        // Python: .strip()
					if (V.empty()) { bListKey = true; F.List[Key]; F.V.erase(Key); }
					else { bListKey = false; F.V[Key] = V; F.List.erase(Key); }
					continue;
				}
			}
			// '^  - (.*)$'
			if (Line.compare(0, 4, "  - ") == 0 && !Key.empty() && bListKey) F.List[Key].push_back(std::strtod(Line.substr(4).c_str(), nullptr));
		}
		return F;
	}

	double Num(const Flat& F, const std::string& K, double Default = 0.0)
	{
		const auto It = F.V.find(K);
		if (It == F.V.end()) return Default;
		char* End = nullptr;
		const double V = std::strtod(It->second.c_str(), &End);
		return End == It->second.c_str() ? Default : V;
	}

	std::map<std::string, std::map<std::string, std::string>> Catalog()
	{
		std::string T;
		ReadFile(UNITY + "/Resources/Content/TruckCatalog.asset", T);
		std::map<std::string, std::map<std::string, std::string>> Out;
		std::string Id;
		for (const std::string& L : Lines(T))
		{
			if (L.compare(0, 8, "  - id: ") == 0)
			{
				size_t E = 8;
				while (E < L.size() && IsWord(L[E])) ++E;
				Id = L.substr(8, E - 8);
				Out[Id];
				continue;
			}
			if (L.compare(0, 4, "    ") == 0 && !Id.empty())
			{
				size_t E = 4;
				while (E < L.size() && IsWord(L[E])) ++E;
				if (E > 4 && E + 1 < L.size() && L[E] == ':' && L[E + 1] == ' ') Out[Id][L.substr(4, E - 4)] = L.substr(E + 2);
				continue;
			}
			Id.clear();                                            // a line that is not indented four spaces ends the block
		}
		return Out;
	}

	std::string StripQuotes(const std::string& S)
	{
		size_t A = 0, B = S.size();
		while (A < B && S[A] == '\'') ++A;
		while (B > A && S[B - 1] == '\'') --B;
		return S.substr(A, B - A);
	}

	// ------------------------------------------------------------------------------------------------ the trucks
	// Spec: the Unity export the numbers come from (its own file name: the tool never ships, D-BRAND1 keeps the real names in the sources)
	struct Truck { const char *Id, *Folder, *Spec; double Kerb, Cargo, Front, CargoX, CargoZ, CogZ0, CogZ1; };
	const Truck TRUCKS[] = {
		{ "heavy_tahr", "Kraz250", "heavy_kraz250", 9.5, 18.5, 0.45, -1.764, 2.0, 1.2, 1.7 },               // the player's first truck (D-TRUCK1) on the Yak flatbed: a modern 28 t Indian 6x4 rigid, kerb and front share design values
		{ "heavy_yak", "Kraz250", "heavy_kraz250", 11.2, 12.8, 0.436, -1.764, 2.0, 1.25, 1.65 },          // the KrAZ-250: chassis 9.2 t + the flatbed about 2 t, gross 24 t with 25 % on the front axle (AutoKrAZ catalogue)
		{ "heavy_yak_dump", "Kraz250Dump", "heavy_kraz250_dump", 10.85, 12.5, 0.38, -1.487, 2.2, 1.25, 1.7 },          // the KrAZ-256B1 dump truck (AutoKrAZ): kerb 10,850 kg, 12,500 kg, 4,570 kg on the front axle at the gross
		{ "heavy_yak_tanker", "Kraz250Tanker", "heavy_kraz250_tanker", 12.9, 11.1, 0.36, -1.9, 2.1, 1.25, 1.65 },
		{ "heavy_yak_cement", "Kraz250Cement", "heavy_kraz250_cement", 13.4, 10.6, 0.36, -1.9, 2.3, 1.3, 1.8 },
		{ "heavy_yak_mixer", "Kraz250Mixer", "heavy_kraz250_mixer", 14.0, 10.0, 0.38, -1.3, 2.4, 1.4, 1.9 },
		{ "heavy_markhor", "Magirus290", "heavy_magirus290", 7.57, 14.5, 0.40, -1.76, 2.1, 1.2, 1.65 },         // Magirus-Deutz 290 D 26 K: 7,565 kg, 14.5 t (secondary sources); the front share is a design value
		{ "artic_monal", "CT680", "artic_ct680", 9.1, 0.0, 0.60, 0.0, 1.0, 1.15, 1.15 },
	};

	struct Axle { double X, HalfTrack, TyreRadius, TyreWidth; };
	struct Hub { std::string Mesh; Jv Pos; };            // art hub in vehicle space (as the Unity numbers are, copied)

	Jv BoxSizeJ(double A, double B, double C) { return Jv::Reals({ A, B, C }); }

	Jv BuildTruck(const Truck& T, const std::map<std::string, std::map<std::string, std::string>>& Cat)
	{
		Jv Rep;
		const std::string RhdPath = RHD + "/" + T.Folder + "/" + T.Folder + "_report.json";
		const bool bRhd = std::ifstream(RhdPath).good();        // India drives on the left: the driver sits on the right; a rebuilt cab has its own report
		ReadJson(bRhd ? RhdPath : UNITY + "/Art/Trucks/" + T.Folder + "/" + T.Folder + "_report.json", Rep);
		std::string SpecText;
		ReadFile(UNITY + "/Data/Specs/" + T.Spec + ".asset", SpecText);
		const Flat Us = ParseYamlFlat(SpecText);
		const std::map<std::string, std::string>& Ce = Cat.at(T.Spec);          // the Unity catalogue keeps the Unity ids
		const std::string Id = T.Id;

		// hubs_to_axles: sim wheel order: axle 0 left, axle 0 right, axle 1 left ..., axles from the front
		struct W { std::string Name; double Ux, Uy, Uz, Radius, Width; Jv RawUx, RawUy, RawUz; };         // the raw JSON values are copied to the art hub as they are
		std::map<double, std::vector<W>> ByX;
		for (const auto& KV : Rep.At("hubs").O)
		{
			const Jv& U = KV.second.At("unity");
			const double Uz = U.A[2].Num();
			ByX[PyRound(Uz, 1)].push_back({ KV.first, U.A[0].Num(), U.A[1].Num(), Uz, KV.second.At("radius").Num(), KV.second.At("width").Num(), U.A[0], U.A[1], U.A[2] });
		}
		std::vector<Axle> Axles;
		std::vector<std::pair<std::string, Jv>> Art;       // mesh, hub
		for (auto It = ByX.rbegin(); It != ByX.rend(); ++It)            // sorted(by_x, reverse=True)
		{
			std::vector<W> Wheels = It->second;
			std::stable_sort(Wheels.begin(), Wheels.end(), [](const W& A, const W& B) { return A.Ux < B.Ux; });          // left (negative unity x) first
			if (Wheels.size() != 2) { std::fprintf(stderr, "%s: an axle with %zu wheels\n", T.Id, Wheels.size()); std::exit(3); }
			const W &L = Wheels[0], &Rw = Wheels[1];
			Axles.push_back({ PyRound((L.Uz + Rw.Uz) / 2, 4), PyRound((std::fabs(L.Ux) + std::fabs(Rw.Ux)) / 2, 4), PyRound((L.Radius + Rw.Radius) / 2, 4), PyRound((L.Width + Rw.Width) / 2, 3) });
			auto Hub = [](const W& X) { Jv H = Jv::Array(); H.A = { X.RawUz, X.RawUx, X.RawUy }; return H; };
			Art.push_back({ L.Name, Hub(L) });
			Art.push_back({ Rw.Name, Hub(Rw) });
		}
		// colliders (Unity centre x right, y up, z forward) -> vehicle space (centre, size)
		std::map<std::string, std::pair<std::vector<double>, std::vector<double>>> Cols;
		for (const Jv& C : Rep.At("colliders").A)
		{
			const Jv &Ce_ = C.At("centre"), &Sz = C.At("size");
			Cols[C.At("name").S] = { { Ce_.A[2].Num(), Ce_.A[0].Num(), Ce_.A[1].Num() }, { Sz.A[2].Num(), Sz.A[0].Num(), Sz.A[1].Num() } };
		}
		const bool bTractor = Id.rfind("artic", 0) == 0;
		const bool bKraz = Id.rfind("heavy_yak", 0) == 0;      // the Yak family (the real truck: Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 6)

		Jv Spec = Jv::Object();
		Spec.Set("DisplayName", Jv::Text(Ce.at("displayName")));
		Spec.Set("bHasEngine", Jv::Boolean(true));
		Spec.Set("KerbTonnes", Jv::Real(T.Kerb)); Spec.Set("MaxCargoTonnes", Jv::Real(T.Cargo));
		Spec.Set("CogHeightEmpty", Jv::Real(T.CogZ0)); Spec.Set("CogHeightLoaded", Jv::Real(T.CogZ1));
		// centre of gravity along the truck from the share of the weight on the steer axle (lever rule over the steer axle and the mean of the others)
		const double Xa = Axles[0].X;
		double SumB = 0.0;
		for (size_t I = 1; I < Axles.size(); ++I) SumB += Axles[I].X;
		const double Xb = SumB / static_cast<double>(Axles.size() - 1);
		const double CogE = Xb + T.Front * (Xa - Xb);
		double CogL = CogE;
		if (T.Cargo > 0)
		{
			CogL = (T.Kerb * CogE + T.Cargo * T.CargoX) / (T.Kerb + T.Cargo);
			const double CogZl = (T.Kerb * T.CogZ0 + T.Cargo * T.CargoZ) / (T.Kerb + T.Cargo);
			Spec.Set("CogHeightLoaded", Jv::Real(PyRound(std::max(T.CogZ1, CogZl), 3)));
		}
		Spec.Set("CogXEmpty", Jv::Real(PyRound(CogE, 3))); Spec.Set("CogXLoaded", Jv::Real(PyRound(CogL, 3)));
		if (bTractor)
		{
			Spec.Set("BodyBoxCentre", Jv::Reals({ -0.25, 0.0, 0.85 })); Spec.Set("BodyBoxSize", Jv::Reals({ 8.3, 2.5, 0.7 }));         // proof-sprint boxes (frame and tanks, floored 0.5 m over the road)
			Spec.Set("CabBoxCentre", Jv::Reals({ 1.9, 0.0, 1.85 })); Spec.Set("CabBoxSize", Jv::Reals({ 4.0, 2.5, 2.3 }));
			const Jv& Fw = Rep.At("lamps").At("Loc_FifthWheel");
			Jv Fwj = Jv::Array();
			Fwj.A = { Fw.A[2], Fw.A[0], Fw.A[1] };
			Spec.Set("FifthWheel", Fwj);
		}
		else
		{
			const auto& Body = Cols.at("Collider_Body");
			Jv BC = Jv::Array(), BS = Jv::Array();
			for (double V : Body.first) BC.A.push_back(Jv::Real(PyRound(V, 3)));
			for (double V : Body.second) BS.A.push_back(Jv::Real(PyRound(V, 3)));
			Spec.Set("BodyBoxCentre", BC); Spec.Set("BodyBoxSize", BS);
			// union of the cab and bonnet boxes
			const auto& Cab = Cols.at("Collider_Cab"); const auto& Bon = Cols.at("Collider_Bonnet");
			Jv CC = Jv::Array(), CS = Jv::Array();
			for (int I = 0; I < 3; ++I)
			{
				const double Lo = std::min(Cab.first[I] - Cab.second[I] / 2, Bon.first[I] - Bon.second[I] / 2), Hi = std::max(Cab.first[I] + Cab.second[I] / 2, Bon.first[I] + Bon.second[I] / 2);
				CC.A.push_back(Jv::Real(PyRound((Lo + Hi) / 2, 3))); CS.A.push_back(Jv::Real(PyRound(Hi - Lo, 3)));
			}
			Spec.Set("CabBoxCentre", CC); Spec.Set("CabBoxSize", CS);
		}
		// axles: steer front axle, driven tandem
		Jv AxJ = Jv::Array();
		for (size_t I = 0; I < Axles.size(); ++I)
		{
			Jv A = Jv::Object();
			A.Set("X", Jv::Real(Axles[I].X)); A.Set("HalfTrack", Jv::Real(Axles[I].HalfTrack)); A.Set("TyreRadius", Jv::Real(Axles[I].TyreRadius)); A.Set("TyreWidth", Jv::Real(Axles[I].TyreWidth));
			A.Set("bSteered", Jv::Boolean(I == 0)); A.Set("bDriven", Jv::Boolean(I > 0)); A.Set("bParkingBrake", Jv::Boolean(I > 0));
			A.Set("MaxSteerDeg", Jv::Real(I != 0 ? 0.0 : bTractor ? 38.0 : bKraz ? 30.7 : Id == "heavy_tahr" ? 44.0 : 36.0));          // the KrAZ-250: the 12 m turning radius of the catalogue; the Tahr: the 2828C's 15.5 m turning circle at 4275 mm (inner wheel, derived)
			A.Set("Travel", Jv::Real(I == 0 ? 0.22 : 0.24));
			A.Set("DampingBump", Jv::Real(0.25)); A.Set("DampingRebound", Jv::Real(0.4));
			A.Set("AntiRoll", Jv::Real(I == 0 ? 0.8 : 0.6));
			AxJ.A.push_back(A);
		}
		Spec.Set("Axles", AxJ);
		Spec.Set("TyreGrip", Jv::Real(Num(Us, "tyreGrip", 0.8))); Spec.Set("RollingResistance", Jv::Real(Num(Us, "rollingResistance", 0.008))); Spec.Set("DragArea", Jv::Real(Num(Us, "dragArea", 7.6)));
		auto GearJ = [](const std::vector<double>& G) { Jv A = Jv::Array(); for (double V : G) A.A.push_back(Jv::Real(V)); return A; };
		if (bKraz)
		{
			// the real KrAZ-250 (AutoKrAZ catalogue, 2026-10-27; Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 6): YaMZ-238M2 naturally aspirated, 240 hp at 2100, 883 Nm at 1250-1450; YaMZ-236N
			// 5-speed, transfer 1.23 / 2.28, final drive 8.21; 75 km/h; brakes to R13's 5.0 m/s2 (the catalogue's 17.2 m from 40 km/h); an exhaust flap; the 700 m coast-down from 50 km/h
			Spec.Set("PeakTorqueNm", Jv::Real(883.0)); Spec.Set("Horsepower", Jv::Real(240.0)); Spec.Set("bTurbo", Jv::Boolean(false));
			Spec.Set("IdleRpm", Jv::Real(600.0)); Spec.Set("PeakTorqueRpm", Jv::Real(1250.0)); Spec.Set("RatedRpm", Jv::Real(2100.0)); Spec.Set("RedlineRpm", Jv::Real(2275.0));
			Spec.Set("GearRatios", GearJ({ 5.26, 2.90, 1.52, 1.00, 0.66 }));
			Spec.Set("ReverseRatio", Jv::Real(5.48)); Spec.Set("FinalDrive", Jv::Real(8.21)); Spec.Set("TransferHigh", Jv::Real(1.23)); Spec.Set("TransferLow", Jv::Real(2.28));
			Spec.Set("DrivetrainEfficiency", Jv::Real(0.85)); Spec.Set("ShiftTime", Jv::Real(0.6)); Spec.Set("UpshiftRpm", Jv::Real(1950.0)); Spec.Set("UpshiftRpmLight", Jv::Real(1500.0));
			Spec.Set("DownshiftRpm", Jv::Real(1100.0)); Spec.Set("ClutchEngageRpm", Jv::Real(850.0)); Spec.Set("StartGear", Jv::Integer(1));
			// India's speed governors (CMVR Rule 118, G.S.R. 290(E) 2015): 60 km/h for dumpers and tankers (the cement bulker is a tanker of powder); the flatbed and the mixer 80, over what the KrAZ reaches
			const bool bSixty = Id == "heavy_yak_dump" || Id == "heavy_yak_tanker" || Id == "heavy_yak_cement";
			Spec.Set("GovernorKmh", Jv::Real(bSixty ? 60.0 : 75.0)); Spec.Set("MaxBrakeDecelG", Jv::Real(0.52)); Spec.Set("BrakeApplyTime", Jv::Real(0.45)); Spec.Set("ExhaustBrakeTorqueFraction", Jv::Real(0.36));
			Spec.Set("EngineBrakeLevels", Jv::Integer(1)); Spec.Set("BrakeLoadSensing", Jv::Real(0.0)); Spec.Set("EngineInertia", Jv::Real(3.8));
			Spec.Set("AltitudeFullPowerM", Jv::Real(0.0)); Spec.Set("AltitudePowerLossPerKm", Jv::Real(0.1));
			Spec.Set("FrictionTorqueFraction", Jv::Real(0.3));       // motoring drag: FHWA GSRS 73 hp at 1900 rpm for the engines of 1980 = 274 Nm
			Spec.Set("RollingResistance", Jv::Real(0.012)); Spec.Set("DragArea", Jv::Real(6.0));
		}
		else
		{
			Spec.Set("PeakTorqueNm", Jv::Real(std::strtod(Ce.at("torqueNm").c_str(), nullptr))); Spec.Set("Horsepower", Jv::Real(std::strtod(Ce.at("horsepower").c_str(), nullptr)));
			Spec.Set("bTurbo", Jv::Boolean(Ce.count("turbo") ? Ce.at("turbo") == "1" : false));
			Spec.Set("IdleRpm", Jv::Real(Num(Us, "idleRpm"))); Spec.Set("PeakTorqueRpm", Jv::Real(Num(Us, "peakTorqueRpm"))); Spec.Set("RatedRpm", Jv::Real(Num(Us, "ratedRpm"))); Spec.Set("RedlineRpm", Jv::Real(Num(Us, "redlineRpm")));
			Spec.Set("IdleTorqueFraction", Jv::Real(Num(Us, "idleTorqueFraction"))); Spec.Set("FrictionTorqueFraction", Jv::Real(Num(Us, "frictionTorqueFraction"))); Spec.Set("RevUpTime", Jv::Real(Num(Us, "revUpTime")));
			Spec.Set("TurboLag", Jv::Real(Num(Us, "turboLag"))); Spec.Set("TurboOffTorque", Jv::Real(0.4));      // not the Unity truck's 0.65: a turbo diesel without boost gives 0.35-0.45 of its peak torque (Docs/Research/TRUCK_PHYSICS_REFERENCE.md)
			Spec.Set("GearRatios", GearJ(Us.List.at("gearRatios"))); Spec.Set("ReverseRatio", Jv::Real(Num(Us, "reverseRatio")));
			Spec.Set("FinalDrive", Jv::Real(Num(Us, "finalDrive"))); Spec.Set("DrivetrainEfficiency", Jv::Real(Num(Us, "drivetrainEfficiency"))); Spec.Set("ShiftTime", Jv::Real(Num(Us, "shiftTime")));
			Spec.Set("UpshiftRpm", Jv::Real(Num(Us, "upshiftRpm"))); Spec.Set("UpshiftRpmLight", Jv::Real(Num(Us, "upshiftRpmLight"))); Spec.Set("DownshiftRpm", Jv::Real(Num(Us, "downshiftRpm"))); Spec.Set("ClutchEngageRpm", Jv::Real(Num(Us, "clutchEngageRpm")));
			Spec.Set("StartGear", Jv::Integer(static_cast<long long>(Num(Us, "startGear")))); Spec.Set("GovernorKmh", Jv::Real(Num(Us, "governorKmh"))); Spec.Set("MaxBrakeDecelG", Jv::Real(Num(Us, "maxBrakeDecelG"))); Spec.Set("BrakeApplyTime", Jv::Real(Num(Us, "brakeApplyTime")));
			Spec.Set("EngineBrakeLevels", Jv::Integer(static_cast<long long>(Num(Us, "engineBrakeLevels")))); Spec.Set("ExhaustBrakeTorqueFraction", Jv::Real(Num(Us, "exhaustBrakeTorqueFraction"))); Spec.Set("ParkingBrakeG", Jv::Real(Num(Us, "parkingBrakeG")));
		}
		if (Id == "heavy_markhor")
		{
			// the real Magirus-Deutz 290 D 26 K (no maker data sheet found; the secondary sources that agree, Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 7): the air-cooled F10L413 V10, 14.1 L,
			// 290 PS at 2650 rpm, 809 Nm at 1200-1600 rpm; 73 km/h; the final drive derived from it (2650 rpm in the direct top gear on the 0.578 m tyre); the gear ratios are design values.
			// Brakes to R13 type-0 (5.0 m/s2) as the Yak, drums, no ABS; an exhaust flap; the engine drag of FHWA GSRS
			Spec.Set("PeakTorqueNm", Jv::Real(809.0)); Spec.Set("PeakTorqueRpm", Jv::Real(1400.0)); Spec.Set("RatedRpm", Jv::Real(2650.0)); Spec.Set("RedlineRpm", Jv::Real(2800.0));
			Spec.Set("FrictionTorqueFraction", Jv::Real(0.3)); Spec.Set("FinalDrive", Jv::Real(7.9));
			Spec.Set("UpshiftRpm", Jv::Real(2450.0)); Spec.Set("UpshiftRpmLight", Jv::Real(1900.0)); Spec.Set("DownshiftRpm", Jv::Real(1350.0));
			Spec.Set("GovernorKmh", Jv::Real(73.0)); Spec.Set("MaxBrakeDecelG", Jv::Real(0.52)); Spec.Set("EngineBrakeLevels", Jv::Integer(1)); Spec.Set("ExhaustBrakeTorqueFraction", Jv::Real(0.36));
			Spec.Set("AltitudeFullPowerM", Jv::Real(0.0)); Spec.Set("AltitudePowerLossPerKm", Jv::Real(0.1));
		}
		if (Id == "artic_monal")
		{
			// the Cat CT680's CT13 (Cat's product page): 475 hp at 1700 rpm, 2304 Nm at 1000 rpm
			Spec.Set("PeakTorqueRpm", Jv::Real(1000.0)); Spec.Set("RatedRpm", Jv::Real(1700.0));
		}
		if (Id == "heavy_tahr")
		{
			// the player's first truck (D-TRUCK1; Harness.h MakeTahrSpec, claude_temp/out/sources_fleet.md): BharatBenz 2832CM's OM 926, 236 kW at 2200 rpm, 1250 Nm at 1200-1600, 9 gears,
			// 28,000 kg (S38); the 2828C's 5.375 axle and ABS (S18); ZF 9 S 1310 TO's 9.48-0.75, R 8.97 (S40), spaced evenly (derived); governed at 80 (CMVR 118). Design values: the turbo's
			// 0.35 s, the engine's 2.1 kg m2 and 15 % drag, the automated shift of 0.35 s and its launch at 1100 rpm (the torque plateau), the brakes' 0.55 g
			Spec.Set("DisplayName", Jv::Text("Tahr 6x4 Flatbed"));
			Spec.Set("PeakTorqueNm", Jv::Real(1250.0)); Spec.Set("Horsepower", Jv::Real(236.0 / 0.7457)); Spec.Set("bTurbo", Jv::Boolean(true));
			Spec.Set("IdleRpm", Jv::Real(600.0)); Spec.Set("PeakTorqueRpm", Jv::Real(1200.0)); Spec.Set("RatedRpm", Jv::Real(2200.0)); Spec.Set("RedlineRpm", Jv::Real(2400.0));
			Spec.Set("IdleTorqueFraction", Jv::Real(0.72)); Spec.Set("FrictionTorqueFraction", Jv::Real(0.15)); Spec.Set("RevUpTime", Jv::Real(1.0));
			Spec.Set("TurboLag", Jv::Real(0.35)); Spec.Set("TurboOffTorque", Jv::Real(0.4)); Spec.Set("EngineInertia", Jv::Real(2.1));
			Spec.Set("GearRatios", GearJ({ 9.48, 6.90, 5.03, 3.66, 2.67, 1.94, 1.41, 1.03, 0.75 }));
			Spec.Set("ReverseRatio", Jv::Real(8.97)); Spec.Set("FinalDrive", Jv::Real(5.375)); Spec.Set("TransferHigh", Jv::Real(1.0)); Spec.Set("TransferLow", Jv::Real(0.0));
			Spec.Set("DrivetrainEfficiency", Jv::Real(0.88)); Spec.Set("ShiftTime", Jv::Real(0.6)); Spec.Set("AutoShiftTime", Jv::Real(0.35));
			Spec.Set("UpshiftRpm", Jv::Real(1900.0)); Spec.Set("UpshiftRpmLight", Jv::Real(1400.0)); Spec.Set("DownshiftRpm", Jv::Real(1100.0)); Spec.Set("ClutchEngageRpm", Jv::Real(1100.0));
			Spec.Set("StartGear", Jv::Integer(2)); Spec.Set("GovernorKmh", Jv::Real(80.0));
			Spec.Set("MaxBrakeDecelG", Jv::Real(0.55)); Spec.Set("BrakeApplyTime", Jv::Real(0.45)); Spec.Set("ParkingBrakeG", Jv::Real(0.3)); Spec.Set("BrakeLoadSensing", Jv::Real(0.5));
			Spec.Set("EngineBrakeLevels", Jv::Integer(2)); Spec.Set("ExhaustBrakeTorqueFraction", Jv::Real(0.45));
			Spec.Set("AltitudeFullPowerM", Jv::Real(1000.0)); Spec.Set("AltitudePowerLossPerKm", Jv::Real(0.05));
			Spec.Set("TyreGrip", Jv::Real(0.8)); Spec.Set("RollingResistance", Jv::Real(0.006)); Spec.Set("DragArea", Jv::Real(6.0));     // Wong 0.006-0.010, a modern radial: 8.2 kg/t at 80 km/h (EU C3 cap 8.0; the B3 coast-down)
		}
		Spec.Set("bABS", Jv::Boolean(Id == "artic_monal" || Id == "heavy_tahr"));       // the CT680 (2011-16): ABS on every truck tractor under FMVSS 121 and on N3 under UN R13 (5.2.1.22); the KrAZ and the Magirus predate it
		Spec.Set("LoadSensitivity", Jv::Real(0.043));       // across the wheel (cornering): TMeasy truck set, -4.3 % of the peak per doubling of the load; along it UHtsVehicleSpec::LoadSensitivityLong 0.136
		// the Unity-only numbers kept for the brake / air / fuel models
		Jv Un = Jv::Object();
		for (const char* K : { "brakeThermalMassKJ", "brakeCooling", "ambientTemperature", "warningTemperature", "fadeStartTemperature", "fadeFullTemperature", "minBrakeEffectiveness",
			"airMaxBar", "airCompressorBarPerSec", "airPerApplication", "airWarningBar", "airWeakBar", "bsfc", "idleFuelLitresPerHour", "drivenLoadShare" })
			if (Us.V.count(K)) Un.Set(K, Jv::Text(Us.V.at(K)));
		Spec.Set("_unity", Un);

		Jv Parts = Jv::Array();
		for (const char* P : { "Steering_Wheel", "Mirror_L", "Mirror_R" }) Parts.A.push_back(Jv::Text(P));
		for (const auto& O : Rep.At("lods").At("Lv0").At("objects").O) if (O.first.rfind("Gauge_", 0) == 0) Parts.A.push_back(Jv::Text(O.first));       // "objects" maps a mesh name to its triangles
		const Jv& Sz = Rep.At("size_unity");
		const Jv& Lamps = Rep.At("lamps");
		const std::string Base = std::string("/Game/HimalayanTruckSim/Vehicles/") + T.Folder;
		Jv D = Jv::Object();
		D.Set("id", Jv::Text(Id)); D.Set("folder", Jv::Text(T.Folder)); D.Set("name", Jv::Text(Ce.at("displayName"))); D.Set("role", Jv::Text(bTractor ? "Tractor" : "PlayerTruck"));
		D.Set("tier", Jv::Integer(static_cast<long long>(std::strtod(Ce.at("tier").c_str(), nullptr))));
		D.Set("description", Jv::Text(Ce.count("description") ? StripQuotes(Ce.at("description")) : ""));
		if (Id == "heavy_tahr")
		{
			D.Set("name", Jv::Text("Tahr 6x4 Flatbed"));
			D.Set("description", Jv::Text("A modern 6x4 flatbed, the hill haulier's workhorse: a turbo-diesel six, nine gears, ABS. Max 18.5 t of cargo."));
		}
		D.Set("drivable", Jv::Boolean(true));
		D.Set("body", Jv::Text(Base + "/Body")); D.Set("body_lod1", Jv::Text(Base + "/Body__Lv1")); D.Set("body_lod2", Jv::Text(Base + "/Body__Lv2"));
		D.Set("art_yaw", Jv::Real(-90.0)); D.Set("art_dir", Jv::Text(Base + "/"));
		Jv Wh = Jv::Array();
		for (const auto& A : Art)
		{
			Jv W = Jv::Object();
			W.Set("mesh", Jv::Text(A.first));
			W.Set("hub", A.second);
			Wh.A.push_back(W);
		}
		D.Set("wheels", Wh); D.Set("parts", Parts);
		auto Loc = [&](const char* Name) { const Jv& L = Lamps.At(Name); Jv R = Jv::Array(); R.A = { L.A[2], L.A[0], L.A[1] }; return R; };
		D.Set("camera_eye", Loc("Loc_CamEye")); D.Set("camera_hood", Loc("Loc_CamHood"));
		{ Jv M = Jv::Array(); M.A = { Sz.At("length_z"), Sz.At("width_x"), Sz.At("height_y") }; D.Set("size_m", M); }
		D.Set("tris_lod0", Rep.At("lods").At("Lv0").At("tris"));
		// the maker, the licence and the pack of the model stay in Docs/Research/VEHICLE_PROVENANCE.md (it does not ship): nothing under Data/ names a maker (producer, 2026-10-27)
		D.Set("source", Jv::Text("A purchased model pack: its maker, licence and files are in Docs/Research/VEHICLE_PROVENANCE.md (not shipped)."));
		const std::string Exported = Rep.Get("exported") ? Rep.At("exported").S : "";
		std::string Notes = "Unity export " + Exported + (bRhd ? "; right-hand drive: the interior was mirrored (Tools/blender/make_rhd_cabs.py, 2026-10-28)." : "; LHD as modelled.") + " Public name is fictional (never the maker).";
		if (Id == "artic_monal") Notes += " OPEN: the maker badge on the grille of the FBX body is still there (the Unity game swapped in badge-free body meshes, 171/42/13 triangles cut): cut it before any public shot.";
		D.Set("notes", Jv::Text(Notes));
		D.Set("spec", Spec);
		return D;
	}

	// ------------------------------------------------------------------------------------------------ the traffic vehicles
	const std::map<std::string, std::string> VEH_ROLES = { { "Car_Hatch_A", "TrafficCar" }, { "Car_Hatch_B", "TrafficCar" }, { "Car_Hatch_C", "TrafficCar" }, { "Car_SUV_A", "TrafficCar" }, { "Car_SUV_B", "TrafficCar" }, { "Car_SUV_C", "TrafficCar" },
		{ "Car_MPV_A", "TrafficCar" }, { "Car_MPV_B", "TrafficCar" }, { "Van_Cargo_A", "TrafficVan" }, { "Van_Mini_A", "TrafficVan" }, { "Van_Panel_A", "TrafficVan" }, { "Van_Panel_B", "TrafficVan" },
		{ "Van_Panel_C", "TrafficVan" }, { "AutoRickshaw_A", "ThreeWheeler" }, { "Bike_Sport_A", "TwoWheeler" },
		{ "Bus_Hill_A", "TrafficBus" }, { "Van_Ambulance_A", "TrafficVan" }, { "Truck_Army_A", "TrafficTruck" }, { "Truck_Medium_A", "TrafficTruck" }, { "Truck_Goods_A", "TrafficTruck" },
		{ "Truck_Goods_B", "TrafficTruck" }, { "Roller_Road_A", "TrafficTruck" },
		{ "Truck_Lorry_Open_A", "TrafficTruck" }, { "Truck_Lorry_Box_A", "TrafficTruck" }, { "Bus_City_A", "TrafficBus" }, { "Van_Traveller_A", "TrafficVan" }, { "Truck_Tempo_A", "TrafficTruck" },
		{ "Bike_Commuter_A", "TwoWheeler" }, { "Scooter_A", "TwoWheeler" } };
	// what the traffic spawner uses: the kind (car, mpv, suv, van, minibus, bus, truck, tempo, auto_rickshaw, two_wheeler, tractor, roller) and the relative frequency in normal traffic (0 = never).
	// Bike_Sport_A stays 0: it is a real maker's sport bike (name on tank and fairing, not Indian traffic); the own commuter bike and scooter carry the two-wheeler traffic. Weights are the first estimate of the 2026-10-26 vehicle pass (hill roads: hatchbacks and SUVs most, shared vans, buses, a few lorries; the army / ambulance / roller are rare).
	const std::map<std::string, std::pair<std::string, double>> VEH_TRAFFIC = {
		{ "Car_Hatch_A", { "car", 3.0 } }, { "Car_Hatch_B", { "car", 3.0 } }, { "Car_Hatch_C", { "car", 3.0 } }, { "Car_SUV_A", { "suv", 1.5 } }, { "Car_SUV_B", { "suv", 2.0 } }, { "Car_SUV_C", { "suv", 2.5 } },
		{ "Car_MPV_A", { "mpv", 1.5 } }, { "Car_MPV_B", { "mpv", 0.7 } }, { "Van_Cargo_A", { "tempo", 2.0 } }, { "Van_Mini_A", { "van", 2.5 } }, { "Van_Panel_A", { "van", 0.6 } }, { "Van_Panel_B", { "van", 0.4 } },
		{ "Van_Panel_C", { "minibus", 1.0 } }, { "AutoRickshaw_A", { "auto_rickshaw", 3.5 } }, { "Bike_Sport_A", { "two_wheeler", 0.0 } },
		{ "Bus_Hill_A", { "bus", 3.0 } }, { "Van_Ambulance_A", { "van", 0.3 } }, { "Truck_Army_A", { "truck", 0.8 } }, { "Truck_Medium_A", { "truck", 1.5 } }, { "Truck_Goods_A", { "truck", 0.0 } },
		{ "Truck_Goods_B", { "truck", 0.0 } }, { "Roller_Road_A", { "roller", 0.1 } },
		{ "Truck_Lorry_Open_A", { "truck", 3.0 } }, { "Truck_Lorry_Box_A", { "truck", 2.0 } }, { "Bus_City_A", { "bus", 2.5 } }, { "Van_Traveller_A", { "minibus", 2.0 } }, { "Truck_Tempo_A", { "tempo", 3.0 } },
		{ "Bike_Commuter_A", { "two_wheeler", 4.0 } }, { "Scooter_A", { "two_wheeler", 3.0 } } };
	// facing found in the showroom (Maps/Showroom, 2026-10-22): these meshes have the nose on -X after the Blender prep
	const std::map<std::string, double> ART_YAW = { { "Van_Cargo_A", 180.0 }, { "Van_Panel_A", 180.0 }, { "Van_Panel_B", 180.0 }, { "Bike_Sport_A", 180.0 } };
	// open issues seen in the showroom
	const std::map<std::string, std::string> VEH_ISSUES = {
		{ "Car_Hatch_A", "Lime paint; windows are opaque grey (glass material not transparent); 604k triangles / 50 materials: too heavy for traffic as is." },
		{ "Car_Hatch_C", "Lime paint; windows opaque grey; 634k triangles." },
		{ "Car_SUV_B", "Maker logo and model name are in the textures (badge, plate lettering): remove before any public shot." },
		{ "Car_SUV_C", "Maker logo and model name are in the textures: remove before any public shot." },
		{ "Car_MPV_A", "Maker logo and model name are in the textures: remove before any public shot." },
		{ "Car_MPV_B", "Maker logo and model name are in the textures: remove before any public shot; windows black." },
		{ "Van_Panel_C", "Maker name on the plate and bonnet; 1.0 M triangles." },
		{ "Van_Mini_A", "942k triangles." },
		{ "Truck_Goods_A", "Retired from traffic (weight 0): 1,000 triangles, flat blue, oval tyres; the own detailed Open / Box lorries replace it." },
		{ "Truck_Goods_B", "Retired from traffic (weight 0): the cargo box is 4.2 m wide and 4.3 m high (wrong scale in the source); the own detailed Open / Box lorries replace it." } };
	const std::map<std::string, std::string> VEH_NAMES = { { "Car_Hatch_A", "Small hatchback A" }, { "Car_Hatch_B", "Small hatchback B" }, { "Car_Hatch_C", "Small hatchback C" }, { "Car_SUV_A", "SUV A" }, { "Car_SUV_B", "SUV B" },
		{ "Car_SUV_C", "Compact SUV" }, { "Car_MPV_A", "People carrier A" }, { "Car_MPV_B", "People carrier B" }, { "Van_Cargo_A", "Mini cargo van" }, { "Van_Mini_A", "Minibus van" }, { "Van_Panel_A", "Panel van A" },
		{ "Van_Panel_B", "Panel van B" }, { "Van_Panel_C", "Passenger van" }, { "AutoRickshaw_A", "Auto-rickshaw" }, { "Bike_Sport_A", "Sport motorbike" },
		{ "Bus_Hill_A", "Hill bus" }, { "Van_Ambulance_A", "Field ambulance" }, { "Truck_Army_A", "Army lorry" }, { "Truck_Medium_A", "Medium lorry 6x6" }, { "Truck_Goods_A", "Box lorry" },
		{ "Truck_Goods_B", "Cab-over goods lorry" }, { "Roller_Road_A", "Road roller" },
		{ "Truck_Lorry_Open_A", "Open lorry" }, { "Truck_Lorry_Box_A", "Box lorry" }, { "Bus_City_A", "City bus" }, { "Van_Traveller_A", "Minibus" }, { "Truck_Tempo_A", "Tempo" }, { "Bike_Commuter_A", "Commuter motorbike" }, { "Scooter_A", "Scooter" } };

	std::string Lower(std::string S) { for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return S; }

	std::vector<Jv> BuildIndian()
	{
		Jv Man;
		ReadJson(INDIAN + "/manifest.json", Man);
		std::vector<const std::pair<std::string, Jv>*> Items;
		for (const auto& KV : Man.O) Items.push_back(&KV);
		auto NameOf = [](const std::pair<std::string, Jv>* P) { const Jv* N = P->second.Get("name"); return N && N->K == Jv::Str ? N->S : std::string(); };
		std::stable_sort(Items.begin(), Items.end(), [&](const auto* A, const auto* B) { return NameOf(A) < NameOf(B); });
		std::vector<Jv> Out;
		for (const auto* P : Items)
		{
			const Jv& Rec = P->second;
			const std::string N = NameOf(P);
			const Jv* Cat = Rec.Get("category");
			if (!Cat || Cat->S != "Vehicles" || !VEH_ROLES.count(N)) continue;
			const Jv* Dims = Rec.Get("dims_m");
			Jv DimsJ = (Dims && Dims->Truthy()) ? *Dims : Jv::Array();
			if (!(Dims && Dims->Truthy())) { for (int I = 0; I < 3; ++I) DimsJ.A.push_back(Jv::Integer(0)); }
			const Jv* Tris = Rec.Get("tris"); const Jv* Mats = Rec.Get("materials"); const Jv* Notes = Rec.Get("notes");
			Jv D = Jv::Object();
			D.Set("id", Jv::Text("traffic_" + Lower(N))); D.Set("folder", Jv::Text(N)); D.Set("name", Jv::Text(VEH_NAMES.at(N))); D.Set("role", Jv::Text(VEH_ROLES.at(N)));
			D.Set("tier", Jv::Integer(0)); D.Set("description", Jv::Text("")); D.Set("drivable", Jv::Boolean(false));
				D.Set("traffic_role", Jv::Text(VEH_TRAFFIC.at(N).first)); D.Set("traffic_weight", Jv::Real(VEH_TRAFFIC.at(N).second));
			// a car rigged by Tools/blender/rig_vehicle.py has a report in Docs/Research/AssetOriginals/Rigged/<Name>.json (hubs in vehicle space X forward / Y right / Z up, size, triangles, LODs)
			Jv Rig;
			const std::string RigPath = INDIAN + "/Rigged/" + N + ".json";
			const bool bRig = std::ifstream(RigPath).good() && ReadJson(RigPath, Rig);
			const std::string RigDir = "/Game/HimalayanTruckSim/Vehicles/Indian/" + N + "/";
			D.Set("body", Jv::Text(bRig ? RigDir + "Body" : "/Game/HimalayanTruckSim/Indian/Vehicles/" + N + "/SM_IN_" + N));
			if (bRig && Rig.At("lods").Truthy()) { D.Set("body_lod1", Jv::Text(RigDir + "Body__Lv1")); D.Set("body_lod2", Jv::Text(RigDir + "Body__Lv2")); }
			D.Set("art_yaw", Jv::Real(bRig ? Rig.At("art_yaw").Num() : (ART_YAW.count(N) ? ART_YAW.at(N) : 0.0)));
			if (bRig) D.Set("art_dir", Jv::Text(RigDir));
			Jv Wheels = Jv::Array();
			if (bRig) for (const Jv& W : Rig.At("wheels").A) { Jv E = Jv::Object(); E.Set("mesh", W.At("mesh")); E.Set("hub", W.At("hub")); Wheels.A.push_back(E); }
			D.Set("wheels", Wheels); D.Set("parts", Jv::Array());
			D.Set("size_m", bRig ? Rig.At("size_m") : DimsJ);
			D.Set("tris_lod0", bRig ? Rig.At("tris").At("total_lod0") : ((Tris && Tris->Truthy()) ? *Tris : Jv::Integer(0)));
			D.Set("materials", bRig ? Rig.At("materials") : ((Mats && Mats->Truthy()) ? *Mats : Jv::Integer(0)));
			// the original name of a producer model stays in Docs/Research/AssetOriginals: nothing under Data/ names a maker
			D.Set("source", Jv::Text(bRig ? "Producer-supplied model, rigged by Tools/blender/rig_vehicle.py (real size, nose on +X, Body + wheels at the hubs, maker marks cut from the geometry)"
				: "Producer-supplied model, prepared by Tools/blender/prepare_assets.py (units to metres, one mesh, nose on +X, brand marks removed)"));
			std::string NotesText = bRig ? "Rigged: Body + Tyre_xx, geometry at the hub, pivot at the model origin (like the trucks); ground z 0, origin mid-wheelbase. " : "One mesh (wheels not separate). ";
			if (bRig) { const Jv& RN = Rig.At("notes"); for (size_t I = 0; I < RN.A.size(); ++I) NotesText += (I ? "; " : "") + RN.A[I].S; NotesText += ". Textures not checked for maker marks."; }
			else if (Notes && Notes->K == Jv::Arr) for (size_t I = 0; I < Notes->A.size(); ++I) NotesText += (I ? "; " : "") + Notes->A[I].S;
			if (!bRig && VEH_ISSUES.count(N)) NotesText += " " + VEH_ISSUES.at(N);
			D.Set("notes", Jv::Text(NotesText));
			D.Set("spec", Jv());
			D.Set("broken", Jv::Boolean(false));
			Out.push_back(D);
		}
		return Out;
	}

	int BuildCatalogue()
	{
		const auto Cat = Catalog();
		Jv Vehicles = Jv::Array();
		for (const Truck& T : TRUCKS) Vehicles.A.push_back(BuildTruck(T, Cat));
		for (Jv& V : BuildIndian()) Vehicles.A.push_back(std::move(V));
		Jv Root = Jv::Object();
		Root.Set("vehicles", Vehicles);
		std::string Text;
		Dump(Text, Root, 0);
		std::ofstream Out(OUT, std::ios::binary);
		if (!Out) { std::fprintf(stderr, "cannot write %s\n", OUT.c_str()); return 1; }
		Out << Text;                                                    // json.dump writes no trailing newline
		for (const Jv& V : Vehicles.A)
		{
			const Jv* S = V.Get("spec");
			const Jv& Sz = V.At("size_m");
			char Line[512];
			int N = std::snprintf(Line, sizeof(Line), "%-24s %-12s %5.1f x %4.1f x %4.1f m  tris %7lld  ", V.At("id").S.c_str(), V.At("role").S.c_str(), Sz.A[0].Num(), Sz.A[1].Num(), Sz.A[2].Num(), static_cast<long long>(V.At("tris_lod0").Num()));
			if (S && S->K == Jv::Obj) std::snprintf(Line + N, sizeof(Line) - N, "kerb %.1f t cargo %.1f t cogX %.2f/%.2f axles %zu", S->At("KerbTonnes").Num(), S->At("MaxCargoTonnes").Num(), S->At("CogXEmpty").Num(), S->At("CogXLoaded").Num(), S->At("Axles").A.size());
			std::printf("%s\n", Line);
		}
		std::printf("wrote %s\n", OUT.c_str());
		return 0;
	}

	// ------------------------------------------------------------------------------------------------ Docs/VEHICLE_CATALOGUE.md
	std::string Commas(long long V)
	{
		std::string S = std::to_string(V), Out;
		int C = 0;
		for (size_t I = S.size(); I-- > 0;) { Out += S[I]; if (++C % 3 == 0 && I > 0 && S[I - 1] != '-') Out += ','; }
		std::reverse(Out.begin(), Out.end());
		return Out;
	}

	std::string Fmt(const char* F, ...)
	{
		char Buf[2048];
		va_list Ap;
		va_start(Ap, F);
		std::vsnprintf(Buf, sizeof(Buf), F, Ap);
		va_end(Ap);
		return Buf;
	}

	std::string Strip(const std::string& S)
	{
		size_t A = 0, B = S.size();
		while (A < B && std::isspace(static_cast<unsigned char>(S[A]))) ++A;
		while (B > A && std::isspace(static_cast<unsigned char>(S[B - 1]))) --B;
		return S.substr(A, B - A);
	}

	int BuildDoc()
	{
		Jv Root;
		if (!ReadJson(OUT, Root)) return 1;
		const std::vector<Jv>& D = Root.At("vehicles").A;
		std::vector<std::string> L;
		L.push_back("# Vehicle catalogue (generated by vehicle_data doc (Tests/VehicleCore) from Data/Vehicles/catalogue.json, 2026-10-22)\n");
		L.push_back("Every vehicle is a `UHtsVehicleDef` data asset (`/Game/HimalayanTruckSim/Vehicles/Defs/DA_<id>`) listed in the `UHtsVehicleCatalogue` (`/Game/HimalayanTruckSim/Vehicles/VehicleCatalogue`); trucks also have a `UHtsVehicleSpec` (`/Game/HimalayanTruckSim/Vehicles/Specs/DS_<id>`). "
			"The drive pawn builds itself from a def: put `\"vehicle\": \"<id>\"` into `Data/Generated/ue_drive_args.json` (default `heavy_yak`). Traffic reads the same defs (role, size, mesh, yaw, weight). Re-run `vehicle_data catalogue`, then the editor tool `CreateVehicleAssets` (UHtsLevelTools, `Docs/LEVEL_TOOLS.md`: dry run first; create-once, existing assets are kept unless Force).\n");
		L.push_back("Player-visible names are fictional; the model sources are never named in anything public. Art frame: the Unity-export trucks face +Y in their mesh (art yaw -90); the prepared Indian vehicles face +X (art yaw 0) except those marked 180. "
			"Check any new vehicle in `Maps/Showroom` (`scratch/ue_showroom_build.py`, `scratch/showroom_shots.py`).\n");
		L.push_back("## Player trucks and the tractor (rigged: Body + Tyre_xx at the hubs + steering wheel + mirrors + gauges, 3 LODs)\n");
		L.push_back("| id | name | role | kerb / cargo t | axles | engine | box | size L x W x H m | tris LOD0 | notes |");
		L.push_back("|---|---|---|---|---|---|---|---|---|---|");
		for (const Jv& V : D)
		{
			const Jv* S = V.Get("spec");
			if (!S || S->K != Jv::Obj) continue;
			const Jv& Sz = V.At("size_m");
			const std::string Notes = V.At("notes").S;
			const size_t Open = Notes.find(" OPEN: ");
			// split(' OPEN: ')[1]: the text between the first and the second occurrence
			std::string After;
			if (Open != std::string::npos) { const size_t Start = Open + 7; const size_t Next = Notes.find(" OPEN: ", Start); After = Strip(Notes.substr(Start, Next == std::string::npos ? std::string::npos : Next - Start)); }
			L.push_back(Fmt("| `%s` | %s | %s | %.1f / %.1f | %zu (%s) | %.0f hp, %.0f Nm | %zu-speed | %.1f x %.1f x %.1f | %s | %s |", V.At("id").S.c_str(), V.At("name").S.c_str(), V.At("role").S.c_str(),
				S->At("KerbTonnes").Num(), S->At("MaxCargoTonnes").Num(), S->At("Axles").A.size(), "steer + driven tandem", S->At("Horsepower").Num(), S->At("PeakTorqueNm").Num(), S->At("GearRatios").A.size(),
				Sz.A[0].Num(), Sz.A[1].Num(), Sz.A[2].Num(), Commas(static_cast<long long>(V.At("tris_lod0").Num())).c_str(), After.c_str()));
		}
		L.push_back("\nOpen: the Monal (artic_monal) still wears the maker badge on the grille and radiator in the FBX body (the Unity game swapped in `CT680_Body*_NoBadge` meshes): cut it before any public shot. "
			"The Unity-exported truck meshes carried up to three UV sets; they were merged into set 0 once (the cab, planks and tarp used to sample one corner of their texture: charcoal instead of cream / teal / canvas); a new Unity-export mesh needs the same fix.\n");
		L.push_back("## Traffic vehicles (no sim spec; the rigged ones are Body + Tyre_xx at the hubs (art dir, hubs in the catalogue), the others one mesh; Nanite where over 50k triangles)\n");
		L.push_back("| id | name | role | traffic kind / weight | size L x W x H m | tris | art yaw | issues |");
		L.push_back("|---|---|---|---|---|---|---|---|");
		for (const Jv& V : D)
		{
			const Jv* S = V.Get("spec");
			if (S && S->K == Jv::Obj) continue;
			const Jv& Sz = V.At("size_m");
			const Jv* Broken = V.Get("broken");
			L.push_back(Fmt("| `%s` | %s | %s | %s %.1f | %.1f x %.1f x %.1f | %s | %d | %s |", V.At("id").S.c_str(), V.At("name").S.c_str(), V.At("role").S.c_str(), V.At("traffic_role").S.c_str(), V.At("traffic_weight").Num(), Sz.A[0].Num(), Sz.A[1].Num(), Sz.A[2].Num(),
				Commas(static_cast<long long>(V.At("tris_lod0").Num())).c_str(), static_cast<int>(V.At("art_yaw").Num()), ((Broken && Broken->B ? std::string("BROKEN: ") : std::string()) + V.At("notes").S).c_str()));
		}
		L.push_back("\nTraffic kind and weight (`traffic_role`, `traffic_weight` in the catalogue json, `TrafficWeight` of the def): the relative frequency in normal traffic, 0 = never; a first estimate of the 2026-10-26 vehicle pass, the traffic session tunes it. "
			"Not rigged / not in the catalogue: the armoured army jeep (turret, dozer blade: not a road vehicle) and the five Unity trailers (`Docs/VEHICLE_RIGGING.md`).\n");
		std::string Text;
		for (size_t I = 0; I < L.size(); ++I) Text += L[I] + (I + 1 < L.size() ? "\n" : "");
		Text += "\n";
		const std::string Path = ROOT + "/Docs/VEHICLE_CATALOGUE.md";
		std::ofstream Out(Path, std::ios::binary);
		if (!Out) { std::fprintf(stderr, "cannot write %s\n", Path.c_str()); return 1; }
		Out << Text;
		std::printf("wrote Docs/VEHICLE_CATALOGUE.md %zu lines\n", L.size());
		return 0;
	}

	// ------------------------------------------------------------------------------------------------ vehicle_data check: numeric asset check of the catalogue against the rig reports
	// Every rigged Indian / traffic vehicle: unique id, the wheel count of its class, every hub at its radius height (it stands on the ground), left wheels at -Y,
	// the length of the model equal to the real length of names.json (1 %), a role and a traffic weight (>= 0; the catalogue carries the weight for the spawner).
	int BuildCheck()
	{
		Jv Root, Names;
		if (!ReadJson(OUT, Root) || !ReadJson(INDIAN + "/names.json", Names)) return 1;
		std::map<std::string, double> RealLength;
		for (const auto& KV : Names.O)
			if (KV.second.K == Jv::Obj && KV.second.Get("name") && KV.second.Get("size") && KV.second.At("size").A.size() == 2 && KV.second.At("size").A[0].S == "L")
				RealLength[KV.second.At("name").S] = KV.second.At("size").A[1].Num();
		static const std::map<std::string, size_t> WheelsOfRole = { { "TrafficCar", 4 }, { "TrafficVan", 4 }, { "ThreeWheeler", 3 }, { "TwoWheeler", 2 } };
		std::set<std::string> Ids;
		int Fails = 0, Checked = 0;
		auto Fail = [&](const std::string& Id, const std::string& What) { std::printf("FAIL %-26s %s\n", Id.c_str(), What.c_str()); ++Fails; };
		for (const Jv& V : Root.At("vehicles").A)
		{
			const std::string Id = V.At("id").S, Role = V.At("role").S;
			if (!Ids.insert(Id).second) Fail(Id, "duplicate id");
			if (Role == "PlayerTruck" || Role == "Tractor") continue;
			++Checked;
			const Jv* W = V.Get("traffic_weight");
			if (!W || W->Num() < 0.0) Fail(Id, "no traffic_weight (>= 0)");
			const Jv* Rr = V.Get("traffic_role");
			if (!Rr || Rr->S.empty()) Fail(Id, "no traffic_role");
			const std::string Folder = V.At("folder").S;
			const std::string RigPath = INDIAN + "/Rigged/" + Folder + ".json";
			Jv Rig;
			if (!std::ifstream(RigPath).good() || !ReadJson(RigPath, Rig)) { Fail(Id, "no rig report " + RigPath); continue; }
			const auto& Wh = V.At("wheels").A;
			const auto Need = WheelsOfRole.find(Role);
			if (Need != WheelsOfRole.end() && Wh.size() != Need->second) Fail(Id, "wheel count " + std::to_string(Wh.size()) + " for role " + Role);
			if (Wh.size() < 2) Fail(Id, "fewer than 2 wheels");
			for (size_t I = 0; I < Wh.size() && I < Rig.At("wheels").A.size(); ++I)
			{
				const Jv& H = Wh[I].At("hub"); const Jv& R = Rig.At("wheels").A[I];
				if (std::fabs(H.A[2].Num() - R.At("radius").Num()) > 0.002) Fail(Id, Wh[I].At("mesh").S + " hub height != radius");
				const std::string M = Wh[I].At("mesh").S;
				if (M.size() >= 2 && M.back() == 'L' && H.A[1].Num() >= 0.0) Fail(Id, M + " is on the right side (y >= 0)");
				if (M.size() >= 2 && M.back() == 'R' && M != "Tyre_R" && H.A[1].Num() <= 0.0) Fail(Id, M + " is on the left side (y <= 0)");
			}
			const auto L = RealLength.find(Folder);
			if (L == RealLength.end()) Fail(Id, "no real length in names.json");
			else if (std::fabs(V.At("size_m").A[0].Num() - L->second) > 0.01 * L->second) Fail(Id, "length " + std::to_string(V.At("size_m").A[0].Num()) + " != real " + std::to_string(L->second));
		}
		std::printf("vehicle_data check: %d vehicles checked, %d failures\n", Checked, Fails);
		return Fails ? 1 : 0;
	}

	// ------------------------------------------------------------------------------------------------ vehicle_data audit: nothing real ships
	// Pre-ship audit of the names (producer, 2026-10-27: "make sure all truck names are changed"). A word of the brand list (Tests/VehicleCore/data/brand_words.txt, the list Test_Brands.cpp reads too:
	// one word per line, '#' comments, "pending:" lines are texts the data test allows for a while and are no words here)
	// matches a whole token of: a file or folder name under Content/HimalayanTruckSim and Data, the text of the JSON / text files under Data/Vehicles, Data/Assets, Data/Jobs, Data/Audio, and the
	// the names (length-prefixed strings) in the first MB of every .uasset / .umap: asset, material, mesh, socket and package names. Tokens split at non-letters (digits too) and at camelCase
	// (M_Kraz_Body, kraz250, KiaSportage); "KrAZ" is also kept whole. The scan reads only inside the two roots it is given.
	namespace fs = std::filesystem;

	std::set<std::string> TokensOf(const std::string& Text)
	{
		std::set<std::string> Out;
		auto Flush = [&](std::string& T) { if (T.size() >= 2) Out.insert(Lower(T)); T.clear(); };
		std::string Whole, Camel;
		for (size_t I = 0; I <= Text.size(); ++I)
		{
			const unsigned char C = I < Text.size() ? static_cast<unsigned char>(Text[I]) : 0;
			if (std::isalpha(C))
			{
				if (std::isupper(C) && !Camel.empty() && std::islower(static_cast<unsigned char>(Camel.back()))) Flush(Camel);
				Camel += static_cast<char>(C); Whole += static_cast<char>(C);
			}
			else { Flush(Camel); Flush(Whole); }
		}
		return Out;
	}

	std::set<std::string> ReadWords(const std::string& Path)
	{
		std::set<std::string> W;
		std::ifstream In(Path);
		for (std::string Line; std::getline(In, Line);)
		{
			while (!Line.empty() && (Line.back() == '\r' || Line.back() == ' ')) Line.pop_back();
			if (!Line.empty() && Line[0] != '#' && Line.rfind("pending:", 0) != 0) W.insert(Lower(Line));
		}
		return W;
	}

	std::string ReadHead(const fs::path& P, size_t Max)
	{
		std::ifstream In(P, std::ios::binary);
		std::string S(Max, '\0');
		In.read(S.data(), static_cast<std::streamsize>(Max));
		S.resize(static_cast<size_t>(In.gcount()));
		return S;
	}

	/** The names of a package: every FString (int32 length incl. the NUL, printable ASCII, NUL) of the header, joined by '\n'. Bytes that merely look like letters (audio, mesh data) have no such frame. */
	std::string FStringsOf(const std::string& B)
	{
		std::string Out;
		for (size_t I = 0; I + 8 <= B.size(); ++I)
		{
			const int32_t L = static_cast<int32_t>(static_cast<uint8_t>(B[I]) | (static_cast<uint8_t>(B[I + 1]) << 8) | (static_cast<uint8_t>(B[I + 2]) << 16) | (static_cast<uint8_t>(B[I + 3]) << 24));
			if (L < 3 || L > 512 || I + 4 + static_cast<size_t>(L) > B.size() || B[I + 3 + L] != '\0') continue;
			bool bText = true;
			for (int K = 0; K < L - 1 && bText; ++K) { const unsigned char C = static_cast<unsigned char>(B[I + 4 + K]); bText = C >= 0x20 && C < 0x7f; }
			if (bText) { Out.append(B, I + 4, static_cast<size_t>(L) - 1); Out += '\n'; I += 3 + static_cast<size_t>(L); }
		}
		return Out;
	}

	/** Hits as "<root>/<relative path>: <word> (name|text|names)". Content: the asset names; Data: file names everywhere, text only inside TextDirs. */
	std::vector<std::string> BrandHits(const std::set<std::string>& Words, const fs::path& ContentRoot, const fs::path& DataRoot, const std::vector<std::string>& TextDirs)
	{
		std::vector<std::string> Hits;
		auto Check = [&](const std::string& Text, const std::string& Where, const char* Kind)
		{
			for (const std::string& T : TokensOf(Text)) if (Words.count(T)) Hits.push_back(Where + ": " + T + " (" + Kind + ")");
		};
		auto InTextDirs = [&](const std::string& Rel) { for (const std::string& D : TextDirs) if (Rel.rfind(D + "/", 0) == 0) return true; return false; };
		auto Walk = [&](const fs::path& Root, bool bData)
		{
			std::error_code Ec;
			if (!fs::exists(Root, Ec)) return;
			for (fs::recursive_directory_iterator It(Root, fs::directory_options::skip_permission_denied, Ec), End; It != End; It.increment(Ec))
			{
				if (Ec) break;
				const std::string Rel = fs::relative(It->path(), Root, Ec).generic_string();
				const std::string Where = (Root.filename() / Rel).generic_string();
				Check(It->path().filename().generic_string(), Where, "name");
				if (!It->is_regular_file()) continue;
				const std::string Ext = Lower(It->path().extension().generic_string());
				if (bData && InTextDirs(Rel) && (Ext == ".json" || Ext == ".txt" || Ext == ".csv" || Ext == ".md")) Check(ReadHead(It->path(), 64u << 20), Where, "text");
				else if (!bData && (Ext == ".uasset" || Ext == ".umap")) Check(FStringsOf(ReadHead(It->path(), 1u << 20)), Where, "names");
			}
		};
		Walk(ContentRoot, false);
		Walk(DataRoot, true);
		return Hits;
	}

	int BuildAudit(const std::string& WordsPath)
	{
		const std::set<std::string> Words = ReadWords(WordsPath);
		if (Words.empty()) { std::printf("FAIL no brand words in %s\n", WordsPath.c_str()); return 1; }
		const auto Hits = BrandHits(Words, ROOT + "/Content/HimalayanTruckSim", ROOT + "/Data", { "Vehicles", "Assets", "Jobs", "Audio" });
		std::map<std::string, int> PerWord;
		for (const std::string& H : Hits)
		{
			std::printf("HIT %s\n", H.c_str());
			const size_t A = H.find(": ") + 2;
			++PerWord[H.substr(A, H.find(" (", A) - A)];
		}
		for (const auto& KV : PerWord) std::printf("  %-12s %d\n", KV.first.c_str(), KV.second);
		std::printf("brand audit: %zu words, %zu hits\n", Words.size(), Hits.size());
		return Hits.empty() ? 0 : 1;
	}

	// The audit's own test on a scratch tree: clean names pass; a brand in a file name, folder, JSON text or uasset name table is found; near-misses and raw text are not.
	int BuildAuditSelfTest()
	{
		const fs::path T = fs::path(std::getenv("TEMP") ? std::getenv("TEMP") : ".") / "hts_brand_audit_test";
		std::error_code Ec; fs::remove_all(T, Ec);
		fs::create_directories(T / "Content" / "Kraz250"); fs::create_directories(T / "Content" / "Clean_A"); fs::create_directories(T / "Data" / "Vehicles"); fs::create_directories(T / "Data" / "Raw");
		auto Put = [&](const fs::path& P, const std::string& S) { std::ofstream(P, std::ios::binary) << S; };
		auto Fs = [](const std::string& S) { std::string O(4, '\0'); const int32_t L = static_cast<int32_t>(S.size()) + 1; std::memcpy(O.data(), &L, 4); return O + S + std::string(1, '\0') + "\001\002\003\004"; };   // an FString and its two hashes
		Put(T / "Content" / "Clean_A" / "Body.uasset", Fs("HTS_Clean_A") + Fs("Skia") + Fs("Tatar") + Fs("Lamps"));
		Put(T / "Content" / "Clean_A" / "M_Body_Kia.uasset", "x");
		Put(T / "Content" / "Clean_A" / "Mesh.uasset", Fs("/Game/Vehicles/KiaSportage_Body"));
		Put(T / "Content" / "Clean_A" / "Mat.uasset", "\005\006" + Fs("M_KrAZ_Glass"));
		Put(T / "Content" / "Clean_A" / "Noise.uasset", "\001\002xx kia kraz tata ford \003kia\004kraz");   // letters without a frame (audio, mesh data) are not names
		Put(T / "Data" / "Vehicles" / "ok.json", "{\"name\": \"Hill bus\", \"note\": \"Tatar and Skia are not makers\"}");
		Put(T / "Data" / "Vehicles" / "bad.json", "{\"original\": \"2016-maruti-suzuki-alto-k10\"}");
		Put(T / "Data" / "Raw" / "osm.json", "{\"name\": \"Ford Road\"}");   // raw OSM text is not scanned, only its file names
		Put(T / "Data" / "Raw" / "honda_note.json", "{}");
		const std::set<std::string> W = { "kia", "kraz", "tata", "maruti", "suzuki", "alto", "honda", "ford" };
		const auto Hits = BrandHits(W, T / "Content", T / "Data", { "Vehicles" });
		auto Has = [&](const std::string& S) { for (const std::string& H : Hits) if (H.find(S) != std::string::npos) return true; return false; };
		int Fails = 0;
		auto Expect = [&](bool Ok, const char* What) { if (!Ok) { std::printf("FAIL %s\n", What); ++Fails; } };
		Expect(Has("Kraz250: kraz (name)"), "folder name");
		Expect(Has("M_Body_Kia.uasset: kia (name)"), "asset file name");
		Expect(Has("Mesh.uasset: kia (names)"), "camelCase in a name table");
		Expect(Has("Mat.uasset: kraz (names)"), "KrAZ kept whole in a name table");
		Expect(Has("bad.json: maruti (text)") && Has("bad.json: suzuki (text)") && Has("bad.json: alto (text)"), "JSON text");
		Expect(Has("honda_note.json: honda (name)"), "file name in a raw folder");
		Expect(!Has("ok.json") && !Has("Body.uasset") && !Has("Clean_A: "), "near-misses (Tatar, Skia) and clean names stay clear");
		Expect(!Has("osm.json"), "raw OSM text is not read");
		Expect(!Has("Noise.uasset"), "letters outside a name frame are not names");
		Expect(TokensOf("KiaSportage_kraz250 x").count("kia") == 1 && TokensOf("KiaSportage_kraz250").count("kraz") == 1, "tokenizer");
		fs::remove_all(T, Ec);
		std::printf("brand audit self test: %d failures\n", Fails);
		return Fails ? 1 : 0;
	}
}

int main(int Argc, char** Argv)
{
	if (Argc >= 2 && std::strcmp(Argv[1], "check") == 0) return BuildCheck();
	if (Argc >= 2 && std::strcmp(Argv[1], "catalogue") == 0) return BuildCatalogue();
	if (Argc >= 2 && std::strcmp(Argv[1], "doc") == 0) return BuildDoc();
	if (Argc >= 2 && std::strcmp(Argv[1], "audit-selftest") == 0) return BuildAuditSelfTest();
	if (Argc >= 2 && std::strcmp(Argv[1], "audit") == 0) return BuildAudit(Argc >= 3 ? Argv[2] : ROOT + "/Tests/VehicleCore/data/brand_words.txt");
	std::printf("usage: vehicle_data catalogue | doc | check | audit [words file] | audit-selftest\n");
	return 2;
}
