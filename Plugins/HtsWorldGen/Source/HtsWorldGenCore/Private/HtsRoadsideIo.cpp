// Roadside stage: the standards profile and the kit manifest (plain C++, the JSON DOM of the sign stage).
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace HtsRoadside
{
	using HtsSigns::JValue;

	double Profile::N(const std::string& Key) const
	{
		auto It = Num.find(Key);
		if (It == Num.end()) throw std::out_of_range("profile " + Id + " has no value " + Key);
		return It->second;
	}

	const std::vector<double>& Profile::A(const std::string& Key) const
	{
		auto It = Arr.find(Key);
		if (It == Arr.end()) throw std::out_of_range("profile " + Id + " has no table " + Key);
		return It->second;
	}

	bool Profile::Applies(const std::string& RuleId, const std::string& Highway) const
	{
		auto It = Classes.find(RuleId);
		return It == Classes.end() || std::find(It->second.begin(), It->second.end(), Highway) != It->second.end();
	}

	bool Profile::Rule(const std::string& RuleId, const std::vector<std::string>& Keys, std::string* Missing) const
	{
		if (!Clause.count(RuleId)) { if (Missing) *Missing = "rule " + RuleId; return false; }
		for (const std::string& K : Keys) if (!Has(K)) { if (Missing) *Missing = K; return false; }
		return true;
	}

	static void Numbers(const JValue& V, std::vector<double>& Out)
	{
		Out.clear();
		if (V.K == JValue::Kind::Nums || V.K == JValue::Kind::Mat) { Out = V.V; return; }
		for (const JValue& E : V.A) if (E.IsNum()) Out.push_back(E.N);
	}

	bool LoadProfile(const std::string& JsonText, Profile& Out, std::string& Error)
	{
		JValue Doc;
		if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), Doc, Error)) return false;
		if (!Doc.IsObj()) { Error = "a profile is a JSON object"; return false; }
		Out = Profile();
		Out.Id = Doc.Str("id"); Out.Country = Doc.Str("country"); Out.Drive = Doc.Str("drive");
		if (Out.Id.empty()) { Error = "profile without id"; return false; }
		if (const JValue* R = Doc.Get("rules"))
			for (const auto& [K, V] : R->O) if (V.IsStr() && !V.S.empty()) Out.Clause[K] = V.S;
		if (const JValue* Ap = Doc.Get("applies_to"))
			for (const auto& [K, V] : Ap->O)
			{
				std::vector<std::string>& L = Out.Classes[K];
				for (const JValue& E : V.A) if (E.IsStr()) L.push_back(E.S);
				if (L.empty()) { Error = "applies_to." + K + " is not a list of highway classes"; return false; }
			}
		if (const JValue* Vals = Doc.Get("values"))
			for (const auto& [K, V] : Vals->O)
			{
				const JValue* Val = V.Get("v");
				if (!Val) { Error = "value " + K + " has no v"; return false; }
				const std::string Cl = V.Str("clause"), De = V.Str("design");
				if (Cl.empty() && De.empty()) { Error = "value " + K + " has neither a clause nor a design reason: every number needs a source"; return false; }
				if (!De.empty()) Out.Design[K] = De;
				if (Val->IsNum()) Out.Num[K] = Val->N;
				else
				{
					std::vector<double> A; Numbers(*Val, A);
					if (A.empty()) { Error = "value " + K + " is neither a number nor a list of numbers"; return false; }
					Out.Arr[K] = A;
				}
			}
		return true;
	}

	bool LoadKit(const std::string& JsonText, std::map<std::string, KitPiece>& Out, std::string& Error)
	{
		JValue Doc;
		if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), Doc, Error)) return false;
		const JValue* Pieces = Doc.Get("pieces");
		if (!Pieces || !Pieces->IsObj()) { Error = "kit manifest without pieces"; return false; }
		Out.clear();
		for (const auto& [Name, P] : Pieces->O)
		{
			const JValue* B = P.Get("bbox");
			std::vector<double> V; if (B) Numbers(*B, V);
			if (V.size() != 6) { Error = Name + ": bbox is not 6 numbers"; return false; }
			KitPiece K; std::copy(V.begin(), V.end(), K.Bbox);
			K.Overhead = P.Flag("overhead");
			Out[Name] = K;
		}
		return true;
	}

	bool LoadGantry(const std::string& JsonText, GantrySpec& Out, std::string& Error)
	{
		JValue D;
		if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), D, Error)) return false;
		if (!D.IsObj()) { Error = "a gantry file is an object"; return false; }
		Out = GantrySpec(); Out.Id = D.Str("id");
		if (Out.Id.empty()) { Error = "gantry without an id"; return false; }
		auto Fail = [&](const std::string& W) { Error = Out.Id + ": " + W; return false; };
		// a real gantry: the photo it is built from, with its licence (the producer's rule: real data, every number sourced)
		const JValue* Src = D.Get("source");
		if (!Src || Src->Str("photo").empty() || Src->Str("licence").empty()) return Fail("source needs the photo and its licence");
		Out.Source = Src->Str("photo") + " (" + Src->Str("licence") + (Src->Str("author").empty() ? std::string() : ", " + Src->Str("author")) + ")";
		const JValue* Cam = D.Get("camera");
		if (!Cam || !std::isfinite(Cam->Num("lat", NAN)) || !std::isfinite(Cam->Num("lon", NAN)) || Cam->Str("source").empty()) return Fail("camera needs lat, lon and source");
		Out.Lat = Cam->Num("lat", NAN); Out.Lon = Cam->Num("lon", NAN);
		Out.Way = static_cast<int64_t>(D.Num("osm_way", 0));
		if (Out.Way <= 0) return Fail("osm_way missing");
		const std::string Tr = D.Str("travel");
		if (Tr != "forward" && Tr != "backward") return Fail("travel must be forward or backward (along the way's node order)");
		Out.bForward = Tr == "forward";
		const JValue* Ah = D.Get("ahead_m");
		if (!Ah || !std::isfinite(Ah->Num("v", NAN)) || Ah->Num("v", NAN) < 0.0 || (Ah->Str("clause").empty() && Ah->Str("design").empty())) return Fail("ahead_m needs v and a clause or a design note");
		Out.AheadM = Ah->Num("v", NAN);
		const JValue* Bd = D.Get("board"); const JValue* Po = D.Get("post");
		if (!Bd || Bd->Str("mesh").empty() || !Po || Po->Str("mesh").empty()) return Fail("board and post need their mesh");
		Out.BoardMesh = Bd->Str("mesh"); Out.PostMesh = Po->Str("mesh");
		return true;
	}

	double Interp(const std::vector<double>& Pairs, double X)
	{
		const size_t N = Pairs.size() / 2;
		if (N == 0) return 0.0;
		if (X <= Pairs[0]) return Pairs[1];
		for (size_t i = 0; i + 1 < N; ++i)
		{
			const double X0 = Pairs[2 * i], X1 = Pairs[2 * i + 2];
			if (X <= X1) return Pairs[2 * i + 1] + (Pairs[2 * i + 3] - Pairs[2 * i + 1]) * (X - X0) / (X1 - X0);
		}
		return Pairs[2 * N - 1];
	}
}
