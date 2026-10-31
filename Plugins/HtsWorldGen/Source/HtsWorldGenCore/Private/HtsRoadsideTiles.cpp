// Roadside stage on the tiles of the region button (road's claude_temp/r1to1/REGION_BUTTON_DESIGN.md: 32,512 m squares of one grid per region, frozen as out/<region>/t_<i>_<j>).
// A tile is placed with the roads of its neighbours joined to its own: every OSM way cut at a tile edge is one road again, so the rules near a shared edge see the same road
// from both sides and make the same pieces; the half-open squares then give each piece exactly one owner (no piece twice, none lost at the edge).
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace HtsRoadside
{
	namespace
	{
		// design value: the farthest the end of a way's run in one tile may lie from the start of its run in the next. Road's square mode keeps the OSM nodes inside the square
		// less its margin, so the gap is twice the margin plus one OSM segment (the 4-tile test measures it); a join also needs both ends near their squares' edges
		const double TileJoinM = 3000.0;
		const double TileGapStepM = 2.0;    // the gap is filled straight with samples this far apart (the graph's own step: 1.9 m mean on the corridor, 31 Oct)
		const double LightStepM = 50.0;     // the region index keeps a sample this often (the chains: a place is put on the chain at its nearest sample)
	}

	bool TileSquare::Owns(double X, double Y) const { return X >= X0 && X < X0 + Size && Y >= Y0 && Y < Y0 + Size; }

	double TileSquare::Dist(double X, double Y) const
	{
		const double Dx = std::max({ X0 - X, 0.0, X - (X0 + Size) }), Dy = std::max({ Y0 - Y, 0.0, Y - (Y0 + Size) });
		return std::hypot(Dx, Dy);
	}

	double TileSquare::Inside(double X, double Y) const { return std::min({ X - X0, X0 + Size - X, Y - Y0, Y0 + Size - Y }); }

	TileSquare SquareOf(const Ground16& T) { TileSquare S; S.Size = (T.N - 1) * T.Quad; S.X0 = T.X0; S.Y0 = T.Y0 - S.Size; return S; }

	bool StitchTiles(const std::vector<TileIn>& Tiles, size_t Own, double HaloM, StitchOut& Out, std::string& Error)
	{
		Out = StitchOut();
		if (Own >= Tiles.size()) { Error = "the own tile is not in the list"; return false; }
		const TileIn& Me = Tiles[Own];
		if (!(Me.Sq.Size > 0)) { Error = "the own tile has no square"; return false; }
		auto Name = [&](size_t t) { return "t_" + std::to_string(Tiles[t].I) + "_" + std::to_string(Tiles[t].J); };
		// one grid: the same projection, squares of one size on one lattice (road's design: neighbouring tiles share one grid, tile (i, j) = anchor + (i, j) x the size)
		for (size_t t = 0; t < Tiles.size(); ++t)
		{
			const TileIn& Tt = Tiles[t];
			if (std::fabs(Tt.G.Lat0 - Me.G.Lat0) > 1e-9 || std::fabs(Tt.G.Lon0 - Me.G.Lon0) > 1e-9 || std::fabs(Tt.G.K0 - Me.G.K0) > 1e-12)
			{ Error = Name(t) + " has another grid (lat0 / lon0 / k0) than " + Name(Own) + ": the tiles of a region must share one grid"; return false; }
			if (std::fabs(Tt.Sq.Size - Me.Sq.Size) > 0.01) { Error = Name(t) + " is " + std::to_string(Tt.Sq.Size) + " m wide, " + Name(Own) + " " + std::to_string(Me.Sq.Size) + " m"; return false; }
			const double Di = (Tt.Sq.X0 - Me.Sq.X0) / Me.Sq.Size, Dj = (Tt.Sq.Y0 - Me.Sq.Y0) / Me.Sq.Size;
			const double Off = std::max(std::fabs(Di - std::round(Di)), std::fabs(Dj - std::round(Dj))) * Me.Sq.Size;
			if (Off > 0.01) { Error = Name(t) + " is not on the lattice of " + Name(Own) + " (its corner is " + std::to_string(Off) + " m off)"; return false; }
			if (t != Own && std::round(Di) == 0 && std::round(Dj) == 0) { Error = Name(t) + " covers the square of " + Name(Own); return false; }
		}
		// the runs of every way, by way
		struct RunRef { size_t T = 0; int R = 0; };
		std::map<int64_t, std::vector<RunRef>> ByWay;
		for (size_t t = 0; t < Tiles.size(); ++t)
			for (size_t r = 0; r < Tiles[t].G.Roads.size(); ++r)
				if (Tiles[t].G.Roads[r].Smp.size() >= 2) ByWay[Tiles[t].G.Roads[r].Way].push_back({ t, static_cast<int>(r) });
		auto RoadOf = [&](const RunRef& A) -> const Road& { return Tiles[A.T].G.Roads[static_cast<size_t>(A.R)]; };
		auto NearEdge = [&](const RunRef& A, const Sample& S) { return Tiles[A.T].Sq.Inside(S.X, S.Y) <= TileJoinM; };
		std::vector<Road> Roads; std::vector<std::vector<std::pair<int64_t, double>>> Verts;
		std::map<std::pair<size_t, int>, std::pair<size_t, double>> Map;   // (tile, road) -> (stitched road, s offset)
		for (auto& [Way, Rs] : ByWay)
		{
			// joins: the end of a run in one tile to the start of a run of the same way in another (OSM order: a way never runs backwards), nearest first, each end once
			struct Cand { double D; size_t A, B; };
			std::vector<Cand> Cs;
			for (size_t a = 0; a < Rs.size(); ++a)
				for (size_t b = 0; b < Rs.size(); ++b)
				{
					if (a == b || Rs[a].T == Rs[b].T) continue;
					const Road& Ra = RoadOf(Rs[a]); const Road& Rb = RoadOf(Rs[b]);
					const Sample& E = Ra.Smp.back(); const Sample& S = Rb.Smp.front();
					const double D = std::hypot(S.X - E.X, S.Y - E.Y);
					if (D > TileJoinM || !NearEdge(Rs[a], E) || !NearEdge(Rs[b], S)) continue;
					// the gap leaves forward: along the last segment of the one, into the first of the other
					const Sample& E0 = Ra.Smp[Ra.Smp.size() - 2]; const Sample& S1 = Rb.Smp[1];
					if (D > 1.0 && ((S.X - E.X) * (E.X - E0.X) + (S.Y - E.Y) * (E.Y - E0.Y) <= 0.0 || (S.X - E.X) * (S1.X - S.X) + (S.Y - E.Y) * (S1.Y - S.Y) <= 0.0)) continue;
					Cs.push_back({ D, a, b });
				}
			std::sort(Cs.begin(), Cs.end(), [](const Cand& L, const Cand& R) { return L.D < R.D || (L.D == R.D && (L.A < R.A || (L.A == R.A && L.B < R.B))); });
			std::vector<int> Next(Rs.size(), -1), Prev(Rs.size(), -1);
			for (const Cand& C : Cs)
			{
				if (Next[C.A] >= 0 || Prev[C.B] >= 0) continue;
				int k = static_cast<int>(C.B); while (k >= 0 && k != static_cast<int>(C.A)) k = Next[static_cast<size_t>(k)];
				if (k == static_cast<int>(C.A)) continue;   // a ring: the join would close it
				Next[C.A] = static_cast<int>(C.B); Prev[C.B] = static_cast<int>(C.A); ++Out.Joins;
			}
			// the chains of runs; a chain is kept when it is in the own tile or reaches within the halo of it
			for (size_t h = 0; h < Rs.size(); ++h)
			{
				if (Prev[h] >= 0) continue;
				std::vector<size_t> Ch; for (int k = static_cast<int>(h); k >= 0; k = Next[static_cast<size_t>(k)]) Ch.push_back(static_cast<size_t>(k));
				bool bKeep = false;
				for (size_t k : Ch)
				{
					if (Rs[k].T == Own) { bKeep = true; break; }
					for (const Sample& S : RoadOf(Rs[k]).Smp) if (Me.Sq.Dist(S.X, S.Y) <= HaloM) { bKeep = true; break; }
					if (bKeep) break;
				}
				if (!bKeep) { ++Out.Dropped; continue; }
				// an end of the chain near a tile edge with no tile loaded across it: the way may go on there, so its pieces near the own tile may differ from that tile's
				for (int End = 0; End < 2; ++End)
				{
					const RunRef& Rr = Rs[End ? Ch.back() : Ch.front()];
					const Sample& S = End ? RoadOf(Rr).Smp.back() : RoadOf(Rr).Smp.front();
					const TileSquare& Q = Tiles[Rr.T].Sq;
					if (Q.Inside(S.X, S.Y) > TileJoinM) continue;
					const double Cx[4] = { Q.X0 - 1.0, Q.X0 + Q.Size + 1.0, S.X, S.X }, Cy[4] = { S.Y, S.Y, Q.Y0 - 1.0, Q.Y0 + Q.Size + 1.0 };
					const double Dd[4] = { S.X - Q.X0, Q.X0 + Q.Size - S.X, S.Y - Q.Y0, Q.Y0 + Q.Size - S.Y };
					for (int e = 0; e < 4; ++e)
					{
						if (Dd[e] > TileJoinM) continue;
						bool bLoaded = false; for (const TileIn& Tt : Tiles) bLoaded |= Tt.Sq.Owns(Cx[e], Cy[e]);
						if (!bLoaded) { ++Out.OpenEnds; if (Out.OpenEnds <= 10) Out.Log.push_back("way " + std::to_string(Way) + " ends " + std::to_string(static_cast<int>(Dd[e])) + " m from the edge of t_" + std::to_string(Tiles[Rr.T].I) + "_" + std::to_string(Tiles[Rr.T].J) + " with no tile loaded across it"); break; }
					}
				}
				Road R = RoadOf(Rs[Ch.front()]);
				R.Smp.clear(); R.EdgeL.clear(); R.EdgeR.clear(); R.Hairpins.clear();
				std::vector<std::pair<int64_t, double>> Vx;
				const size_t Idx = Roads.size();
				for (size_t n = 0; n < Ch.size(); ++n)
				{
					const RunRef& Rr = Rs[Ch[n]];
					const Road& Q = RoadOf(Rr);
					size_t First = 0; double Off = -Q.Smp.front().S, Mid = 0.0;
					if (n > 0)
					{
						const Sample A = R.Smp.back(); const Sample& B = Q.Smp.front();
						const double Gap = std::hypot(B.X - A.X, B.Y - A.Y);
						if (Gap < 1e-3) { First = 1; Off = A.S - Q.Smp.front().S; Mid = A.S; }   // the same point twice: a zero-length segment has no heading
						else
						{
							const int Ns = std::max(1, static_cast<int>(std::ceil(Gap / TileGapStepM)));
							for (int k = 1; k < Ns; ++k)
							{
								const double Tk = static_cast<double>(k) / Ns;
								Sample M = A; M.S = A.S + Tk * Gap; M.X = A.X + Tk * (B.X - A.X); M.Y = A.Y + Tk * (B.Y - A.Y); M.Z = A.Z + Tk * (B.Z - A.Z);
								M.Hw = A.Hw + Tk * (B.Hw - A.Hw); M.Ml = A.Ml + Tk * (B.Ml - A.Ml); M.Mr = A.Mr + Tk * (B.Mr - A.Mr); M.Curv = 0.0;
								R.Smp.push_back(M);
							}
							Off = A.S + Gap - Q.Smp.front().S; Mid = A.S + 0.5 * Gap;
						}
					}
					for (size_t i = First; i < Q.Smp.size(); ++i) { Sample S = Q.Smp[i]; S.S += Off; R.Smp.push_back(S); }
					// the edge kinds: the run before reaches to the middle of the gap, this one starts there; the same kind on both sides is one run
					for (int Side = 0; Side < 2; ++Side)
					{
						std::vector<EdgeRun>& Dst = Side ? R.EdgeR : R.EdgeL;
						const std::vector<EdgeRun>& Src = Side ? Q.EdgeR : Q.EdgeL;
						if (n > 0 && !Dst.empty()) Dst.back().S1 = Mid;
						for (size_t e = 0; e < Src.size(); ++e)
						{
							EdgeRun E = Src[e]; E.S0 += Off; E.S1 += Off;
							if (n > 0 && e == 0) E.S0 = Mid;
							if (!Dst.empty() && Dst.back().Kind == E.Kind && std::fabs(Dst.back().S1 - E.S0) < 1e-6) Dst.back().S1 = E.S1; else Dst.push_back(E);
						}
					}
					for (Hairpin H : Q.Hairpins) { H.S += Off; R.Hairpins.push_back(H); }
					for (const auto& [Node, S] : Tiles[Rr.T].G.Vertices[static_cast<size_t>(Rr.R)]) Vx.push_back({ Node, S + Off });
					Map[{ Rr.T, Rr.R }] = { Idx, Off };
				}
				// a seed of the road that every tile computes alike (its first point), not its index in this tile's list
				R.SeedKey = static_cast<int64_t>((static_cast<uint64_t>(std::llround(R.Smp.front().X * 10.0)) * 73856093ull ^ static_cast<uint64_t>(std::llround(R.Smp.front().Y * 10.0)) * 19349663ull) & 0x7fffffffull);
				Roads.push_back(std::move(R)); Verts.push_back(std::move(Vx));
				++Out.Kept;
			}
		}
		// one order in every tile (the rules give way to the pieces placed before theirs): by way, then by the first point
		std::vector<size_t> Order(Roads.size());
		for (size_t i = 0; i < Order.size(); ++i) Order[i] = i;
		std::sort(Order.begin(), Order.end(), [&](size_t L, size_t R)
		{
			const Road& A = Roads[L]; const Road& B = Roads[R];
			if (A.Way != B.Way) return A.Way < B.Way;
			if (A.Smp.front().X != B.Smp.front().X) return A.Smp.front().X < B.Smp.front().X;
			return A.Smp.front().Y < B.Smp.front().Y;
		});
		std::vector<size_t> Rank(Roads.size());
		for (size_t i = 0; i < Order.size(); ++i) Rank[Order[i]] = i;
		Out.G.Name = Me.G.Name; Out.G.Lat0 = Me.G.Lat0; Out.G.Lon0 = Me.G.Lon0; Out.G.K0 = Me.G.K0;
		for (size_t i : Order) { Out.G.Roads.push_back(std::move(Roads[i])); Out.G.Vertices.push_back(std::move(Verts[i])); }
		// the junctions of every tile with their arms on the joined roads (a junction node lies inside one square: no junction twice)
		for (size_t t = 0; t < Tiles.size(); ++t)
			for (const Junction& J : Tiles[t].G.Junctions)
			{
				Junction Jn = J; Jn.Arms.clear();
				for (const auto& [Ri, S] : J.Arms)
				{
					auto It = Map.find({ t, Ri });
					if (It != Map.end()) Jn.Arms.push_back({ static_cast<int>(Rank[It->second.first]), S + It->second.second });
				}
				if (!Jn.Arms.empty()) Out.G.Junctions.push_back(std::move(Jn));
			}
		for (const TileIn& Tt : Tiles) Out.Zones.insert(Out.Zones.end(), Tt.Zones.begin(), Tt.Zones.end());
		char Buf[256];
		std::snprintf(Buf, sizeof(Buf), "tiles: %zu loaded round %s; %d ways joined across edges, %d roads kept (%d beyond the %.0f m halo dropped), %d open ends", Tiles.size(), Name(Own).c_str(), Out.Joins, Out.Kept, Out.Dropped, HaloM, Out.OpenEnds);
		Out.Log.insert(Out.Log.begin(), Buf);
		return true;
	}

	TileIn LightTile(const TileIn& T)
	{
		TileIn L; L.I = T.I; L.J = T.J; L.Sq = T.Sq; L.Source = T.Source; L.G.Name = T.G.Name; L.G.Lat0 = T.G.Lat0; L.G.Lon0 = T.G.Lon0; L.G.K0 = T.G.K0;
		for (size_t r = 0; r < T.G.Roads.size(); ++r)
		{
			const Road& R = T.G.Roads[r];
			if (R.Smp.size() < 2) continue;
			const bool bEdge = T.Sq.Inside(R.Smp.front().X, R.Smp.front().Y) <= TileJoinM || T.Sq.Inside(R.Smp.back().X, R.Smp.back().Y) <= TileJoinM;
			if (!bEdge && R.Ref.empty()) continue;
			Road Q; Q.Way = R.Way; Q.Ref = R.Ref; Q.Highway = R.Highway;
			// one sample every LightStepM; the two at each end stay (a join reads the end and its neighbour), so the joined S is the full graph's
			const size_t N = R.Smp.size();
			double Last = -1e300;
			for (size_t i = 0; i < N; ++i)
			{
				if (i > 1 && i + 2 < N && R.Smp[i].S - Last < LightStepM) continue;
				Sample S = R.Smp[i]; S.Ml = S.Mr = S.Hw; S.Curv = 0.0;
				Q.Smp.push_back(S); Last = S.S;
			}
			std::vector<std::pair<int64_t, double>> V;
			const auto& Tv = r < T.G.Vertices.size() ? T.G.Vertices[r] : std::vector<std::pair<int64_t, double>>();
			if (!Tv.empty()) { V.push_back(Tv.front()); if (Tv.size() > 1) V.push_back(Tv.back()); }
			L.G.Roads.push_back(std::move(Q)); L.G.Vertices.push_back(std::move(V));
		}
		return L;
	}

	std::string LightJson(const TileIn& L)
	{
		std::string O = "{\"schema\": \"roadside_runs 1\", \"i\": " + std::to_string(L.I) + ", \"j\": " + std::to_string(L.J) + ", \"source\": ";
		HtsSigns::AppendString(O, L.Source);
		O += ", \"name\": ";
		HtsSigns::AppendString(O, L.G.Name);
		O += ", \"square\": ["; HtsSigns::AppendDouble(O, L.Sq.X0); O += ", "; HtsSigns::AppendDouble(O, L.Sq.Y0); O += ", "; HtsSigns::AppendDouble(O, L.Sq.Size);
		O += "], \"grid\": ["; HtsSigns::AppendDouble(O, L.G.Lat0); O += ", "; HtsSigns::AppendDouble(O, L.G.Lon0); O += ", "; HtsSigns::AppendDouble(O, L.G.K0); O += "],\n\"roads\": [";
		for (size_t r = 0; r < L.G.Roads.size(); ++r)
		{
			const Road& R = L.G.Roads[r];
			O += r ? ",\n{\"way\": " : "\n{\"way\": "; HtsSigns::AppendInt(O, R.Way);
			O += ", \"ref\": "; HtsSigns::AppendString(O, R.Ref); O += ", \"highway\": "; HtsSigns::AppendString(O, R.Highway);
			O += ", \"vertices\": [";
			for (size_t k = 0; k < L.G.Vertices[r].size(); ++k) { O += k ? ", [" : "["; HtsSigns::AppendInt(O, L.G.Vertices[r][k].first); O += ", "; HtsSigns::AppendDouble(O, L.G.Vertices[r][k].second); O += "]"; }
			O += "], \"samples\": [";
			for (size_t k = 0; k < R.Smp.size(); ++k)
			{
				const Sample& S = R.Smp[k];
				O += k ? ", [" : "[";
				const double Vs[5] = { S.S, S.X, S.Y, S.Z, S.Hw };
				for (int v = 0; v < 5; ++v) { if (v) O += ", "; HtsSigns::AppendDouble(O, Vs[v]); }
				O += "]";
			}
			O += "]}";
		}
		O += "\n]}\n";
		return O;
	}

	bool LoadLight(const std::string& Json, TileIn& Out, std::string& Error)
	{
		HtsSigns::JValue D;
		if (!HtsSigns::ParseJson(Json.data(), Json.size(), D, Error)) return false;
		if (D.Str("schema") != "roadside_runs 1") { Error = "not a roadside_runs 1 file"; return false; }
		Out = TileIn(); Out.I = static_cast<int>(D.Num("i", 0)); Out.J = static_cast<int>(D.Num("j", 0)); Out.G.Name = D.Str("name"); Out.Source = D.Str("source");
		std::vector<double> Sq, Gr;
		auto Nums = [](const HtsSigns::JValue* V, std::vector<double>& O2) { O2.clear(); if (!V) return; if (V->K == HtsSigns::JValue::Kind::Nums) O2 = V->V; else for (const HtsSigns::JValue& E : V->A) O2.push_back(E.N); };
		Nums(D.Get("square"), Sq); Nums(D.Get("grid"), Gr);
		if (Sq.size() != 3 || Gr.size() != 3) { Error = "square / grid missing"; return false; }
		Out.Sq.X0 = Sq[0]; Out.Sq.Y0 = Sq[1]; Out.Sq.Size = Sq[2]; Out.G.Lat0 = Gr[0]; Out.G.Lon0 = Gr[1]; Out.G.K0 = Gr[2];
		const HtsSigns::JValue* Rs = D.Get("roads");
		if (!Rs || Rs->K != HtsSigns::JValue::Kind::Arr) { Error = "no roads"; return false; }
		for (const HtsSigns::JValue& J : Rs->A)
		{
			Road R; R.Way = static_cast<int64_t>(J.Num("way", 0)); R.Ref = J.Str("ref"); R.Highway = J.Str("highway");
			const HtsSigns::JValue* Sm = J.Get("samples");
			std::vector<double> Flat; size_t St = 5;
			if (Sm && Sm->K == HtsSigns::JValue::Kind::Mat) { Flat = Sm->V; St = static_cast<size_t>(Sm->Stride); }
			else if (Sm) for (const HtsSigns::JValue& P : Sm->A) { if (P.K == HtsSigns::JValue::Kind::Nums) Flat.insert(Flat.end(), P.V.begin(), P.V.end()); }
			if (St != 5 || Flat.size() < 10 || Flat.size() % 5) { Error = "road " + std::to_string(R.Way) + ": samples are not rows of [s, x, y, z, hw]"; return false; }
			for (size_t i = 0; i + 5 <= Flat.size(); i += 5) { Sample S; S.S = Flat[i]; S.X = Flat[i + 1]; S.Y = Flat[i + 2]; S.Z = Flat[i + 3]; S.Hw = S.Ml = S.Mr = Flat[i + 4]; R.Smp.push_back(S); }
			std::vector<std::pair<int64_t, double>> V;
			if (const HtsSigns::JValue* Vv = J.Get("vertices"))
			{
				if (Vv->K == HtsSigns::JValue::Kind::Mat && Vv->Stride == 2) for (size_t i = 0; i + 2 <= Vv->V.size(); i += 2) V.push_back({ static_cast<int64_t>(Vv->V[i]), Vv->V[i + 1] });
				else for (const HtsSigns::JValue& P : Vv->A) if (P.K == HtsSigns::JValue::Kind::Nums && P.V.size() == 2) V.push_back({ static_cast<int64_t>(P.V[0]), P.V[1] });
			}
			Out.G.Roads.push_back(std::move(R)); Out.G.Vertices.push_back(std::move(V));
		}
		return true;
	}

	bool RegionChains(const std::vector<TileIn>& Light, size_t Own, const std::vector<ChainageSpec>& Specs, const Graph& G, std::vector<Chain>& Out, std::vector<std::string>& Log, std::string& Error)
	{
		Out.clear();
		StitchOut L;
		if (!StitchTiles(Light, Own, 1e12, L, Error)) return false;
		std::multimap<int64_t, int> ByWay;
		for (size_t r = 0; r < G.Roads.size(); ++r) if (!G.Roads[r].Smp.empty()) ByWay.insert({ G.Roads[r].Way, static_cast<int>(r) });
		for (const ChainageSpec& Sp : Specs)
		{
			Chain C; std::string Why;
			if (!BuildChain(Sp, L.G, nullptr, C, Why)) { Log.push_back("chain " + Sp.Ref + " not used in the region: " + Why); continue; }
			// each leg onto the tile's roads of the same way: a tile road starts at the first point of one of the way's runs, which the region road keeps, so its s there is the
			// offset; the parts of a leg on no tile road stay elsewhere in the region (-2) with their length
			std::vector<ChainLeg> Legs;
			int Here = 0;
			for (const ChainLeg& Lg : C.Legs)
			{
				const Road& R = L.G.Roads[static_cast<size_t>(Lg.Road)];
				struct Span { int Ri; double A, B; };
				std::vector<Span> Sp2;
				for (auto It = ByWay.lower_bound(R.Way); It != ByWay.end() && It->first == R.Way; ++It)
				{
					const Road& Q = G.Roads[static_cast<size_t>(It->second)];
					for (const Sample& S : R.Smp)
						if (std::fabs(S.X - Q.Smp.front().X) < 0.01 && std::fabs(S.Y - Q.Smp.front().Y) < 0.01) { Sp2.push_back({ It->second, S.S, S.S + (Q.Smp.back().S - Q.Smp.front().S) }); break; }
				}
				const bool bFwd = Lg.S1 >= Lg.S0;
				std::sort(Sp2.begin(), Sp2.end(), [&](const Span& X, const Span& Y) { return bFwd ? X.A < Y.A : X.A > Y.A; });
				double At = Lg.S0;
				auto Emit = [&](int Ri, double S0, double S1) { if (std::fabs(S1 - S0) > 1e-9) Legs.push_back({ Ri, S0, S1 }); };
				for (const Span& Q : Sp2)
				{
					const double Lo = std::max(std::min(Lg.S0, Lg.S1), Q.A), Hi = std::min(std::max(Lg.S0, Lg.S1), Q.B);
					if (Hi <= Lo) continue;
					const double In0 = bFwd ? Lo : Hi, In1 = bFwd ? Hi : Lo;
					Emit(-2, At, In0);
					const double Off = Q.A - G.Roads[static_cast<size_t>(Q.Ri)].Smp.front().S;
					Emit(Q.Ri, In0 - Off, In1 - Off); ++Here;
					At = In1;
				}
				Emit(-2, At, Lg.S1);
			}
			C.Legs = Legs;
			if (!Here) { Log.push_back("chain " + Sp.Ref + ": no leg near this tile"); continue; }
			Log.push_back("chain " + C.Ref + " (region, " + std::to_string(C.Legs.size()) + " legs, " + std::to_string(Here) + " here) starts at km " + std::to_string(C.StartKm) + ": " + C.ChainageSource);
			Out.push_back(std::move(C));
		}
		return true;
	}

	void KeepOwned(std::vector<Placement>& P, const TileSquare& Sq)
	{
		P.erase(std::remove_if(P.begin(), P.end(), [&](const Placement& Q) { return !Sq.Owns(Q.X, Q.Y); }), P.end());
	}

	bool OwnedInstances(const std::string& Json, const TileSquare& Sq, std::string& Out, std::string& Error)
	{
		return FilterInstances(Json, [&](double X, double Y) { return Sq.Owns(X, Y); }, Out, Error);
	}

	bool FilterInstances(const std::string& Json, const std::function<bool(double, double)>& Keep, std::string& Out, std::string& Error)
	{
		HtsSigns::JValue Doc;
		if (!HtsSigns::ParseJson(Json.data(), Json.size(), Doc, Error)) return false;
		if (!Doc.IsObj()) { Error = "an instance file is not an object"; return false; }
		Out = "{";
		bool bFirst = true;
		for (const auto& [Mesh, Rows] : Doc.O)
		{
			// rows [x, y, z, yaw, sx, sy, sz(, pitch)] in game metres: y = -grid y
			std::vector<std::vector<double>> Rows2;
			auto Row = [&](const double* V, size_t N) { if (N >= 2 && Keep(V[0], -V[1])) Rows2.emplace_back(V, V + N); };
			if (Rows.K == HtsSigns::JValue::Kind::Mat) { const size_t St = static_cast<size_t>(Rows.Stride); for (size_t i = 0; St && i + St <= Rows.V.size(); i += St) Row(&Rows.V[i], St); }
			else if (Rows.K == HtsSigns::JValue::Kind::Nums) Row(Rows.V.data(), Rows.V.size());   // one row: [[...]] of one row reads as a matrix, a bare [...] as numbers
			else if (Rows.K == HtsSigns::JValue::Kind::Arr) for (const HtsSigns::JValue& R : Rows.A) { std::vector<double> V; for (const HtsSigns::JValue& E : R.A) V.push_back(E.N); if (R.K == HtsSigns::JValue::Kind::Nums) V = R.V; Row(V.data(), V.size()); }
			else { Error = Mesh + ": rows are not lists of numbers"; return false; }
			if (Rows2.empty()) continue;
			Out += bFirst ? "\n" : ",\n"; bFirst = false;
			HtsSigns::AppendString(Out, Mesh); Out += ": [";
			for (size_t i = 0; i < Rows2.size(); ++i)
			{
				Out += i ? ", [" : "[";
				for (size_t k = 0; k < Rows2[i].size(); ++k) { if (k) Out += ", "; HtsSigns::AppendDouble(Out, Rows2[i][k]); }
				Out += "]";
			}
			Out += "]";
		}
		Out += "\n}\n";
		return true;
	}
}
