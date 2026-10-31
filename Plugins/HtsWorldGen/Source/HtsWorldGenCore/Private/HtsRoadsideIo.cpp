// Roadside stage: the standards profile and the kit manifest (plain C++, the JSON DOM of the sign stage).
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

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

	bool RoadFurnitureOverlaps(const std::string& RoadsDir, const std::vector<Placement>& P, const std::map<std::string, KitPiece>& Kit, std::vector<std::string>& Fails, std::string& Error)
	{
		// our blocks: footprints in the grid, by 8 m cell, grown across the road by SameEdgeM each side: road's parapet BESIDE ours on the same edge is a second parapet there too
		// (level20, 31 Oct: road's parapets stood 0.8-1.1 m from our block centres, touching none of them). Design value: road's parapet band is 0.6 m beyond the shoulder
		const double SameEdgeM = 1.0;
		struct Blk { double X[4], Y[4], X0, X1, Y0, Y1; const Placement* Q; bool bHit = false; };
		std::vector<Blk> Bs;
		for (const Placement& Q : P)
		{
			if (Q.Rule != "P2") continue;
			auto It = Kit.find(Q.Mesh); if (It == Kit.end()) continue;
			const double* Bb = It->second.Bbox; const double C = std::cos(Q.Yaw * 3.14159265358979323846 / 180.0), S = std::sin(Q.Yaw * 3.14159265358979323846 / 180.0);
			const double Y0 = std::min(Bb[2] * Q.Sy, Bb[3] * Q.Sy) - SameEdgeM, Y1 = std::max(Bb[2] * Q.Sy, Bb[3] * Q.Sy) + SameEdgeM;
			const double Lx[4] = { Bb[0] * Q.Sx, Bb[1] * Q.Sx, Bb[1] * Q.Sx, Bb[0] * Q.Sx }, Ly[4] = { Y0, Y0, Y1, Y1 };
			Blk B; B.Q = &Q; B.X0 = B.Y0 = 1e300; B.X1 = B.Y1 = -1e300;
			for (int k = 0; k < 4; ++k) { B.X[k] = Q.X + Lx[k] * C - Ly[k] * S; B.Y[k] = Q.Y + Lx[k] * S + Ly[k] * C; B.X0 = std::min(B.X0, B.X[k]); B.X1 = std::max(B.X1, B.X[k]); B.Y0 = std::min(B.Y0, B.Y[k]); B.Y1 = std::max(B.Y1, B.Y[k]); }
			Bs.push_back(B);
		}
		std::string Text;
		if (!HtsSigns::ReadFile(RoadsDir + "/manifest.json", Text)) { Error = "cannot read " + RoadsDir + "/manifest.json"; return false; }
		JValue Man; if (!HtsSigns::ParseJson(Text.data(), Text.size(), Man, Error)) return false;
		double Ox = 0.0, Oy = 0.0;
		{ std::string R; JValue Rep; if (HtsSigns::ReadFile(RoadsDir + "/report.json", R) && HtsSigns::ParseJson(R.data(), R.size(), Rep, Error)) { std::vector<double> Off; if (const JValue* O = Rep.Get("offset_m")) Numbers(*O, Off); if (Off.size() == 2) { Ox = Off[0]; Oy = Off[1]; } } Error.clear(); }
		const JValue* Slots = Man.Get("slots"); const JValue* Cells = Man.Get("cells");
		if (!Slots || !Cells || Cells->K != JValue::Kind::Arr) { Error = RoadsDir + "/manifest.json has no slots or cells"; return false; }
		std::map<uint32_t, std::string> Furn;
		for (size_t i = 0; i < Slots->A.size(); ++i) { const std::string N = Slots->A[i].S; if (N == "PARAPET" || N == "STEEL" || N == "CONCRETE") Furn[static_cast<uint32_t>(i)] = N; }
		if (Bs.empty()) return true;
		const double GridM = 8.0;
		auto Key = [](int I, int J) { return (static_cast<int64_t>(I) << 32) ^ static_cast<uint32_t>(J); };
		std::unordered_map<int64_t, std::vector<size_t>> Grid;
		double Gx0 = 1e300, Gx1 = -1e300, Gy0 = 1e300, Gy1 = -1e300;
		for (size_t b = 0; b < Bs.size(); ++b)
		{
			const Blk& B = Bs[b];
			Gx0 = std::min(Gx0, B.X0); Gx1 = std::max(Gx1, B.X1); Gy0 = std::min(Gy0, B.Y0); Gy1 = std::max(Gy1, B.Y1);
			for (int i = static_cast<int>(std::floor(B.X0 / GridM)); i <= static_cast<int>(std::floor(B.X1 / GridM)); ++i)
				for (int j = static_cast<int>(std::floor(B.Y0 / GridM)); j <= static_cast<int>(std::floor(B.Y1 / GridM)); ++j) Grid[Key(i, j)].push_back(b);
		}
		// separating axes of two convex polygons; overlapping = more than Tol deep on every axis
		const double Tol = 0.01;
		auto Overlap = [&](const double* Ax, const double* Ay, int Na, const double* Bx, const double* By, int Nb)
		{
			for (int Pass = 0; Pass < 2; ++Pass)
			{
				const double* Px = Pass ? Bx : Ax; const double* Py = Pass ? By : Ay; const int N = Pass ? Nb : Na;
				for (int e = 0; e < N; ++e)
				{
					const double Nx = -(Py[(e + 1) % N] - Py[e]), Ny = Px[(e + 1) % N] - Px[e], L = std::hypot(Nx, Ny);
					if (L < 1e-9) continue;
					double A0 = 1e300, A1 = -1e300, B0 = 1e300, B1 = -1e300;
					for (int k = 0; k < Na; ++k) { const double D = (Ax[k] * Nx + Ay[k] * Ny) / L; A0 = std::min(A0, D); A1 = std::max(A1, D); }
					for (int k = 0; k < Nb; ++k) { const double D = (Bx[k] * Nx + By[k] * Ny) / L; B0 = std::min(B0, D); B1 = std::max(B1, D); }
					if (A1 < B0 + Tol || B1 < A0 + Tol) return false;
				}
			}
			return true;
		};
		const double CellSize = Man.Num("cell_m", 256.0);
		for (const JValue& Cv : Cells->A)
		{
			std::vector<double> Org; if (const JValue* O = Cv.Get("origin_m")) Numbers(*O, Org);
			if (Org.size() != 2) { Error = RoadsDir + "/manifest.json: a cell without origin_m"; return false; }
			// the cell in the grid: x = X + Ox, y = -(Y + Oy)
			const double Cx0 = Org[0] + Ox, Cx1 = Cx0 + CellSize, Cy1 = -(Org[1] + Oy), Cy0 = Cy1 - CellSize;
			if (Cx1 < Gx0 || Cx0 > Gx1 || Cy1 < Gy0 || Cy0 > Gy1) continue;
			const std::string F = RoadsDir + "/" + Cv.Str("file");
			std::string Bt;
			if (!HtsSigns::ReadFile(F, Bt)) { Error = "cannot read " + F; return false; }
			auto Get32 = [&](size_t At) { uint32_t V = 0; std::memcpy(&V, Bt.data() + At, 4); return V; };
			if (Bt.size() < 16 || Bt.compare(0, 4, "HRC1") != 0) { Error = F + " is not a cell file"; return false; }
			const size_t Nv = Get32(4), Ns = Get32(8);
			size_t Pos = 16;
			if (Pos + Ns * 8 > Bt.size()) { Error = F + " is short (slots)"; return false; }
			std::vector<std::pair<uint32_t, uint32_t>> Sl;
			for (size_t s = 0; s < Ns; ++s) Sl.push_back({ Get32(Pos + 8 * s), Get32(Pos + 8 * s + 4) });
			Pos += Ns * 8;
			const size_t PosP = Pos; Pos += Nv * (12 + 12 + 8 + 4);
			size_t NTri = 0; for (const auto& Sv : Sl) NTri += Sv.second;
			if (Pos + NTri * 12 > Bt.size()) { Error = F + " is short (vertices or triangles)"; return false; }
			auto Vert = [&](uint32_t I, double& X, double& Y) { float V[3]; std::memcpy(V, Bt.data() + PosP + static_cast<size_t>(I) * 12, 12); X = Org[0] + V[0] / 100.0 + Ox; Y = -(Org[1] + V[1] / 100.0 + Oy); };
			for (const auto& [Slot, Nt] : Sl)
			{
				const size_t T0 = Pos; Pos += static_cast<size_t>(Nt) * 12;
				auto Fu = Furn.find(Slot); if (Fu == Furn.end()) continue;
				for (uint32_t t = 0; t < Nt; ++t)
				{
					int32_t Ix[3]; std::memcpy(Ix, Bt.data() + T0 + static_cast<size_t>(t) * 12, 12);
					double Tx[3], Ty[3]; bool bOk = true;
					for (int k = 0; k < 3; ++k) { if (Ix[k] < 0 || static_cast<size_t>(Ix[k]) >= Nv) bOk = false; else Vert(static_cast<uint32_t>(Ix[k]), Tx[k], Ty[k]); }
					if (!bOk) { Error = F + ": a triangle index outside its vertices"; return false; }
					const double X0 = std::min({ Tx[0], Tx[1], Tx[2] }), X1 = std::max({ Tx[0], Tx[1], Tx[2] }), Y0 = std::min({ Ty[0], Ty[1], Ty[2] }), Y1 = std::max({ Ty[0], Ty[1], Ty[2] });
					if (X1 < Gx0 || X0 > Gx1 || Y1 < Gy0 || Y0 > Gy1) continue;
					for (int i = static_cast<int>(std::floor(X0 / GridM)); i <= static_cast<int>(std::floor(X1 / GridM)); ++i)
						for (int j = static_cast<int>(std::floor(Y0 / GridM)); j <= static_cast<int>(std::floor(Y1 / GridM)); ++j)
						{
							auto G = Grid.find(Key(i, j)); if (G == Grid.end()) continue;
							for (size_t b : G->second)
							{
								Blk& B = Bs[b];
								if (B.bHit || X1 < B.X0 || X0 > B.X1 || Y1 < B.Y0 || Y0 > B.Y1) continue;
								if (!Overlap(B.X, B.Y, 4, Tx, Ty, 3)) continue;
								B.bHit = true;
								char Buf[256]; std::snprintf(Buf, sizeof(Buf), "P2 block %s at (%.2f, %.2f) overlaps road's %s furniture (%s)", B.Q->Mesh.c_str(), B.Q->X, B.Q->Y, Fu->second.c_str(), Cv.Str("file").c_str());
								Fails.push_back(Buf);
							}
						}
				}
			}
		}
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
