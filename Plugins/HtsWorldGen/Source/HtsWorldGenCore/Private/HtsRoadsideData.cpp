// Roadside stage: the input files (graph v2, corridor route, carved ground, chainage) and the output files (instances, manifest, km-stone list). Plain C++.
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>

namespace HtsRoadside
{
	using HtsSigns::JValue;

	namespace
	{
		const double IoPi = 3.14159265358979323846;
		void RdNumbers(const JValue& V, std::vector<double>& Out)
		{
			Out.clear();
			if (V.K == JValue::Kind::Nums || V.K == JValue::Kind::Mat) { Out = V.V; return; }
			for (const JValue& E : V.A) if (E.IsNum()) Out.push_back(E.N);
		}
		std::string NoSpace(std::string S) { S.erase(std::remove(S.begin(), S.end(), ' '), S.end()); return S; }
	}

	void Graph::ToGrid(double Lat, double Lon, double& X, double& Y) const
	{
		// shortcut: local ellipsoidal plate carree about (Lat0, Lon0) with the grid's scale k0 (well under 1 m within 20 km of the centre, enough to put a town on a km);
		// use HtsGeodesy's transverse Mercator when the stage needs survey accuracy
		const double A = 6378137.0, F = 1.0 / 298.257223563, E2 = F * (2 - F);
		const double P = Lat0 * IoPi / 180.0, S2 = std::sin(P) * std::sin(P);
		const double Nr = A / std::sqrt(1 - E2 * S2), Mr = A * (1 - E2) / std::pow(1 - E2 * S2, 1.5);
		X = (Lon - Lon0) * IoPi / 180.0 * Nr * std::cos(P) * K0;
		Y = (Lat - Lat0) * IoPi / 180.0 * Mr * K0;
	}

	bool LoadPois(const std::string& JsonText, const Graph& G, std::vector<Poi>& Out, std::string& Error)
	{
		JValue Doc;
		if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), Doc, Error)) return false;
		const JValue* El = Doc.Get("elements");
		if (!El || El->K != JValue::Kind::Arr) { Error = "no elements (Overpass JSON)"; return false; }
		for (const JValue& E : El->A)
		{
			const JValue* T = E.Get("tags"); if (!T) continue;
			std::string Kind;
			const std::string Pl = T->Str("place");
			if (T->Str("highway") == "bus_stop") Kind = "bus_stop";
			else if (Pl == "village" || Pl == "hamlet" || Pl == "town" || Pl == "city" || Pl == "suburb" || Pl == "locality" || Pl == "isolated_dwelling") Kind = Pl;
			else if (T->Str("amenity") == "place_of_worship") Kind = "worship";
			else continue;
			const JValue* Ct = E.Get("center");
			const double Lat = Ct ? Ct->Num("lat", NAN) : E.Num("lat", NAN), Lon = Ct ? Ct->Num("lon", NAN) : E.Num("lon", NAN);
			if (!std::isfinite(Lat) || !std::isfinite(Lon)) continue;
			Poi P; P.Kind = Kind; P.Name = T->Str("name"); G.ToGrid(Lat, Lon, P.X, P.Y);
			Out.push_back(P);
		}
		return true;
	}

	bool LoadGraphV2(const std::string& JsonText, Graph& Out, std::string& Error)
	{
		JValue Doc;
		if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), Doc, Error)) return false;
		if (Doc.Num("schema", 0) != 2) { Error = "not a graph v2 (schema 2)"; return false; }
		Out = Graph();
		Out.Name = Doc.Str("name");
		if (const JValue* G = Doc.Get("grid")) { Out.Lat0 = G->Num("lat0", 0); Out.Lon0 = G->Num("lon0", 0); Out.K0 = G->Num("k0", 1); }
		const JValue* Roads = Doc.Get("roads");
		if (!Roads || Roads->K != JValue::Kind::Arr) { Error = "graph without roads"; return false; }
		for (const JValue& J : Roads->A)
		{
			Road R;
			R.Way = static_cast<int64_t>(J.Num("way", 0)); R.Highway = J.Str("highway");
			if (const JValue* T = J.Get("tags"))
			{
				R.Ref = T->Str("ref");
				// OSM maxspeed: "50" km/h, "30 mph"; words ("signals", "none", "IN:urban") are no number: not a limit we can sign
				const std::string Ms = T->Str("maxspeed");
				char* End = nullptr; const double V = Ms.empty() ? 0.0 : std::strtod(Ms.c_str(), &End);
				if (End && End != Ms.c_str() && V > 0.0) R.MaxSpeedKmh = Ms.find("mph") != std::string::npos ? V * 1.609344 : V;
			}
			R.Bridge = J.Flag("bridge"); R.Tunnel = J.Flag("tunnel"); R.OnRoute = J.Flag("on_route");
			if (const JValue* Sl = J.Get("shoulder_l")) if (Sl->K == JValue::Kind::Num) R.ShoulderL = Sl->N;   // null until the road generator writes them: the class table then
			if (const JValue* Sr = J.Get("shoulder_r")) if (Sr->K == JValue::Kind::Num) R.ShoulderR = Sr->N;
			const JValue* Sm = J.Get("samples");
			if (!Sm || Sm->K != JValue::Kind::Mat || Sm->Stride < 5) { Error = "road " + std::to_string(R.Way) + ": samples are not rows of [s, x, y, z, hw, ...]"; return false; }
			const size_t St = static_cast<size_t>(Sm->Stride);
			for (size_t i = 0; i + St <= Sm->V.size(); i += St)
			{
				const double* V = &Sm->V[i];
				Sample S; S.S = V[0]; S.X = V[1]; S.Y = V[2]; S.Z = V[3]; S.Hw = V[4]; S.Curv = St > 5 ? V[5] : 0.0;
				S.Ml = St > 6 ? V[6] : S.Hw; S.Mr = St > 7 ? V[7] : S.Hw;
				R.Smp.push_back(S);
			}
			for (int Side = 0; Side < 2; ++Side)
				if (const JValue* E = J.Get(Side ? "edge_r" : "edge_l"))
					for (const JValue& Run : E->A)
						if (Run.A.size() >= 3) (Side ? R.EdgeR : R.EdgeL).push_back({ Run.A[0].N, Run.A[1].N, Run.A[2].S, Run.A.size() > 3 ? Run.A[3].N : 0.0 });
			if (const JValue* H = J.Get("hairpins")) for (const JValue& Hp : H->A) R.Hairpins.push_back({ Hp.Num("s", 0), Hp.Num("radius_m", 0), Hp.Num("turn_deg", 0) });
			std::vector<std::pair<int64_t, double>> Vx;
			if (const JValue* Vv = J.Get("vertices"))
			{
				if (Vv->K == JValue::Kind::Mat && Vv->Stride >= 2) for (size_t i = 0; i + 1 < Vv->V.size(); i += static_cast<size_t>(Vv->Stride)) Vx.push_back({ static_cast<int64_t>(Vv->V[i]), Vv->V[i + 1] });
				else for (const JValue& P : Vv->A) { std::vector<double> N2; RdNumbers(P, N2); if (N2.size() >= 2) Vx.push_back({ static_cast<int64_t>(N2[0]), N2[1] }); }
			}
			Out.Roads.push_back(std::move(R)); Out.Vertices.push_back(std::move(Vx));
		}
		if (const JValue* Js = Doc.Get("junctions"))
			for (const JValue& J : Js->A)
			{
				Junction Jn; Jn.Node = static_cast<int64_t>(J.Num("node", 0)); Jn.X = J.Num("x", 0); Jn.Y = J.Num("y", 0);
				if (const JValue* Ar = J.Get("roads")) for (const JValue& A : Ar->A) Jn.Arms.push_back({ static_cast<int>(A.Num("road", -1)), A.Num("s", 0) });
				Out.Junctions.push_back(Jn);
			}
		return true;
	}

	std::vector<Zone> JunctionZones(const Graph& G)
	{
		// FHtsMesherOptions::FilletM by class NH, SH, MDR, ODR, VIL, TRK (road-real-scale's design values, the numbers the pads were built with)
		auto Fillet = [](const std::string& H) { if (H == "trunk" || H == "motorway" || H == "primary") return 5.0; if (H == "secondary") return 4.5; if (H == "tertiary") return 3.5; return 2.6; };
		std::vector<Zone> V;
		for (const Junction& J : G.Junctions)
		{
			// arms: a road ending at the node is one arm, a road passing through it two; fewer than 3 = two roads meeting end to end, no junction surface
			int Arms = 0;
			for (const auto& Arm : J.Arms)
			{
				if (Arm.first < 0 || static_cast<size_t>(Arm.first) >= G.Roads.size() || G.Roads[static_cast<size_t>(Arm.first)].Smp.size() < 2) continue;
				const Road& R = G.Roads[static_cast<size_t>(Arm.first)];
				Arms += (Arm.second <= R.Smp.front().S + 0.5 || Arm.second >= R.Smp.back().S - 0.5) ? 1 : 2;
			}
			if (Arms < 3) continue;
			double Hw = 0, Fl = 0;
			for (const auto& Arm : J.Arms)
			{
				const int r = Arm.first;
				if (r < 0 || static_cast<size_t>(r) >= G.Roads.size() || G.Roads[static_cast<size_t>(r)].Smp.empty()) continue;
				const Road& R = G.Roads[static_cast<size_t>(r)];
				Hw = std::max(Hw, R.Smp.front().Hw); Fl = std::max(Fl, Fillet(R.Highway));
			}
			const double Rad = Hw + Fl + 1.0;
			Zone Z; Z.Kind = "junction";
			for (int k = 0; k < 24; ++k) { Z.Xy.push_back(J.X + Rad * std::cos(2 * IoPi * k / 24)); Z.Xy.push_back(J.Y + Rad * std::sin(2 * IoPi * k / 24)); }
			V.push_back(Z);
		}
		return V;
	}

	bool LoadSurfaces(const std::string& JsonText, std::vector<Zone>& Out, std::string& Error)
	{
		JValue Doc;
		if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), Doc, Error)) return false;
		if (!Doc.IsObj()) { Error = "surfaces.json is not an object"; return false; }
		Out.clear();
		// the file names each list twice: a note (text), then the list itself: take the list
		for (const auto& [Key, Val] : Doc.O)
		{
			if ((Key != "junctions" && Key != "decks") || Val.K != JValue::Kind::Arr) continue;
			for (const JValue& Item : Val.A)
			{
				const JValue* Ol = Item.Get("outline");
				std::vector<double> V;
				if (Ol) { if (Ol->K == JValue::Kind::Mat) V = Ol->V; else for (const JValue& Pt : Ol->A) { std::vector<double> P; RdNumbers(Pt, P); V.insert(V.end(), P.begin(), P.end()); } }
				const size_t Stride = (Ol && Ol->K == JValue::Kind::Mat && Ol->Stride > 0) ? static_cast<size_t>(Ol->Stride) : 3;
				if (V.size() < 3 * Stride) { Error = Key + ": an outline with fewer than 3 points"; return false; }
				Zone Z; Z.Kind = Key == "junctions" ? "junction" : "deck";
				for (size_t i = 0; i + Stride <= V.size(); i += Stride) { Z.Xy.push_back(V[i]); Z.Xy.push_back(V[i + 1]); }
				Out.push_back(std::move(Z));
			}
		}
		return true;
	}

	bool LoadRoute(const std::string& CorridorJson, const Graph& G, std::vector<ChainLeg>& Out, std::string& Error)
	{
		JValue Doc;
		if (!HtsSigns::ParseJson(CorridorJson.data(), CorridorJson.size(), Doc, Error)) return false;
		const JValue* R = Doc.Get("route");
		if (!R) { Error = "corridor.json has no route"; return false; }
		Out.clear();
		for (const JValue& L : R->A)
		{
			const int Ri = static_cast<int>(L.Num("road", -1)), A = static_cast<int>(L.Num("from", -1)), B = static_cast<int>(L.Num("to", -1));
			if (Ri < 0 || static_cast<size_t>(Ri) >= G.Vertices.size()) { Error = "route leg to road " + std::to_string(Ri) + " outside the graph"; return false; }
			const auto& Vx = G.Vertices[static_cast<size_t>(Ri)];
			if (A < 0 || B < 0 || static_cast<size_t>(A) >= Vx.size() || static_cast<size_t>(B) >= Vx.size()) { Error = "route leg on road " + std::to_string(Ri) + ": vertex index outside its vertices"; return false; }
			Out.push_back({ Ri, Vx[static_cast<size_t>(A)].second, Vx[static_cast<size_t>(B)].second });
		}
		return true;
	}

	bool Ground16::Load(const std::string& TerrainJsonFile, std::string& Error)
	{
		std::string Text;
		if (!HtsSigns::ReadFile(TerrainJsonFile, Text)) { Error = "cannot read " + TerrainJsonFile; return false; }
		JValue J; if (!HtsSigns::ParseJson(Text.data(), Text.size(), J, Error)) return false;
		N = static_cast<int>(J.Num("verts", 0)); Quad = J.Num("quad_m", 0); X0 = J.Num("x0_m", 0); Y0 = J.Num("y0_m", 0); ActorZ = J.Num("actor_z_m", 0); ZScale = J.Num("z_scale", 0);
		if (N < 2 || Quad <= 0 || ZScale <= 0) { Error = TerrainJsonFile + ": verts / quad_m / z_scale missing"; return false; }
		if (TerrainJsonFile.size() < 6) { Error = "bad terrain file name"; return false; }
		const std::string R16 = TerrainJsonFile.substr(0, TerrainJsonFile.size() - 5) + ".r16";
		std::ifstream F(HtsSigns::Path8(R16), std::ios::binary);
		if (!F) { Error = "cannot open " + R16; return false; }
		V.resize(static_cast<size_t>(N) * static_cast<size_t>(N));
		F.read(reinterpret_cast<char*>(V.data()), static_cast<std::streamsize>(V.size() * 2));
		if (F.gcount() != static_cast<std::streamsize>(V.size() * 2)) { Error = R16 + ": shorter than verts^2 x 2 bytes"; return false; }
		return true;
	}

	double Ground16::At(double X, double Y) const
	{
		const double C = (X - X0) / Quad, R = (Y0 - Y) / Quad;
		if (!(C >= 0 && R >= 0 && C <= N - 1 && R <= N - 1)) return NAN;
		const int C0 = std::min(N - 2, static_cast<int>(C)), R0 = std::min(N - 2, static_cast<int>(R));
		const double Tc = C - C0, Tr = R - R0;
		auto H = [&](int Cc, int Rr) { return ActorZ + (static_cast<double>(V[static_cast<size_t>(Rr) * static_cast<size_t>(N) + static_cast<size_t>(Cc)]) - 32768.0) * ZScale / 12800.0; };
		return (1 - Tr) * ((1 - Tc) * H(C0, R0) + Tc * H(C0 + 1, R0)) + Tr * ((1 - Tc) * H(C0, R0 + 1) + Tc * H(C0 + 1, R0 + 1));
	}

	bool LoadChainage(const std::string& JsonText, ChainageSpec& Out, std::string& Error)
	{
		JValue J; if (!HtsSigns::ParseJson(JsonText.data(), JsonText.size(), J, Error)) return false;
		Out = ChainageSpec();
		Out.Ref = J.Str("ref"); Out.Cls = J.Str("cls"); Out.Status = J.Str("status"); Out.AccuracyKm = J.Num("accuracy_km", 0);
		const JValue* A = J.Get("anchor");
		if (Out.Ref.empty() || !A) { Error = "chainage file without ref or anchor"; return false; }
		Out.AnchorWay = static_cast<int64_t>(A->Num("osm_way", 0)); Out.AnchorKm = A->Num("km", NAN); Out.Source = A->Str("source");
		if (!Out.AnchorWay || !std::isfinite(Out.AnchorKm) || Out.Source.empty()) { Error = "anchor needs osm_way, km and source"; return false; }
		if (Out.Status != "sourced" && Out.Status != "anchored" && Out.Status != "estimated") { Error = "status must be sourced, anchored or estimated"; return false; }
		if (const JValue* Sr = J.Get("stone_route"))
		{
			Out.StoneRoute = Sr->Str("text"); Out.StoneRouteSource = Sr->Str("source");
			if (Out.StoneRoute.empty() || Out.StoneRouteSource.empty()) { Error = "stone_route needs text and source (a photo of a real stone of this road)"; return false; }
		}
		if (const JValue* Ps = J.Get("places"))
			for (const JValue& P : Ps->A)
			{
				ChainageSpec::PlaceIn Pl{ P.Str("name"), P.Str("hindi"), P.Num("lat", NAN), P.Num("lon", NAN), P.Num("km", NAN), false };
				Pl.bKm = std::isfinite(Pl.Km);
				if (Pl.bKm && P.Str("source").empty()) { Error = "place " + Pl.Name + ": a km without a source"; return false; }
				if (!Pl.bKm && !(std::isfinite(Pl.Lat) && std::isfinite(Pl.Lon))) { Error = "place " + Pl.Name + ": needs lat / lon or a sourced km"; return false; }
				Out.Places.push_back(Pl);
			}
		return true;
	}

	bool BuildChain(const ChainageSpec& Spec, const Graph& G, const std::vector<ChainLeg>* RouteLegs, Chain& Out, std::string& Why)
	{
		Out = Chain(); Out.Ref = Spec.Ref; Out.Cls = Spec.Cls; Out.StoneRoute = Spec.StoneRoute;
		int Anchor = -1;
		for (size_t r = 0; r < G.Roads.size(); ++r) if (G.Roads[r].Way == Spec.AnchorWay && G.Roads[r].Smp.size() >= 2) Anchor = static_cast<int>(r);
		if (Anchor < 0) { Why = "anchor way " + std::to_string(Spec.AnchorWay) + " is not in the graph"; return false; }
		if (RouteLegs) Out.Legs = *RouteLegs;
		else
		{
			// the roads that carry the ref, walked through the OSM nodes their ends share. The ref can be several pieces (an OSM gap, another section of the same NH in the square:
			// NH 109 is two on the corridor square, 31 Oct): the anchor's piece is the chain, walked from one of its free ends
			std::vector<int> Mine;
			for (size_t r = 0; r < G.Roads.size(); ++r) if (NoSpace(G.Roads[r].Ref) == NoSpace(Spec.Ref) && G.Roads[r].Smp.size() >= 2 && !G.Vertices[r].empty()) Mine.push_back(static_cast<int>(r));
			if (Mine.empty()) { Why = "no road carries " + Spec.Ref; return false; }
			if (std::find(Mine.begin(), Mine.end(), Anchor) == Mine.end()) { Why = "anchor way " + std::to_string(Spec.AnchorWay) + " does not carry " + Spec.Ref; return false; }
			auto EndNode = [&](int r, bool bStart) { const auto& V = G.Vertices[static_cast<size_t>(r)]; return bStart ? V.front().first : V.back().first; };
			std::map<int64_t, std::vector<int>> At;
			for (int r : Mine) { At[EndNode(r, true)].push_back(r); At[EndNode(r, false)].push_back(r); }
			std::set<int> Piece{ Anchor };
			for (std::vector<int> Stack{ Anchor }; !Stack.empty();)
			{
				const int r = Stack.back(); Stack.pop_back();
				for (int End = 0; End < 2; ++End) for (int q : At[EndNode(r, End == 0)]) if (Piece.insert(q).second) Stack.push_back(q);
			}
			int Start = Anchor; bool bFwd = true;
			for (int r : Mine)
			{
				if (!Piece.count(r)) continue;
				if (At[EndNode(r, true)].size() == 1) { Start = r; bFwd = true; break; }
				if (At[EndNode(r, false)].size() == 1) { Start = r; bFwd = false; break; }
			}
			std::vector<bool> Used(G.Roads.size(), false);
			for (int r = Start; r >= 0;)
			{
				Used[static_cast<size_t>(r)] = true;
				const Road& Rd = G.Roads[static_cast<size_t>(r)];
				Out.Legs.push_back({ r, bFwd ? Rd.Smp.front().S : Rd.Smp.back().S, bFwd ? Rd.Smp.back().S : Rd.Smp.front().S });
				const int64_t Node = EndNode(r, !bFwd);
				int Next = -1;
				for (int q : At[Node]) if (!Used[static_cast<size_t>(q)]) { Next = q; bFwd = EndNode(q, true) == Node; break; }
				r = Next;
			}
		}
		auto Finish = [&]() -> bool
		{
			auto DistOf = [&](int Ri, double S, double& D) -> bool
			{
				double D0 = 0;
				for (const ChainLeg& L : Out.Legs)
				{
					const double Lo = std::min(L.S0, L.S1), Hi = std::max(L.S0, L.S1);
					if (L.Road == Ri && S >= Lo - 1e-6 && S <= Hi + 1e-6) { D = D0 + std::fabs(S - L.S0); return true; }
					D0 += std::fabs(L.S1 - L.S0);
				}
				return false;
			};
			const Road& Ar = G.Roads[static_cast<size_t>(Anchor)];
			double Da = 0;
			if (!DistOf(Anchor, 0.5 * (Ar.Smp.front().S + Ar.Smp.back().S), Da)) { Why = "anchor way " + std::to_string(Spec.AnchorWay) + " is not on the chain"; return false; }
			Out.StartKm = Spec.AnchorKm - Da / 1000.0;
			Out.Estimated = Spec.Status == "estimated";
			char Buf[768];
			std::snprintf(Buf, sizeof(Buf), "%s: anchor OSM way %lld (its middle) = km %.3f [%s]; chainage measured along the chain from it; accuracy +-%.1f km", Spec.Status.c_str(), static_cast<long long>(Spec.AnchorWay), Spec.AnchorKm, Spec.Source.c_str(), Spec.AccuracyKm);
			Out.ChainageSource = Buf;
			Out.Places.clear();
			double Prev = -1e300;
			for (const ChainageSpec::PlaceIn& P : Spec.Places)
			{
				if (P.bKm)   // a place off the chain with its sourced km (a town behind the start, ahead of the end)
				{
					if (P.Km < Prev) { Why = "place " + P.Name + " lies before the place listed ahead of it"; return false; }
					Prev = P.Km; Out.Places.push_back({ P.Name + "|" + P.Hindi, P.Km });
					continue;
				}
				double Px, Py; G.ToGrid(P.Lat, P.Lon, Px, Py);
				double Best = 1e300, BestD = 0, D0 = 0;
				for (const ChainLeg& L : Out.Legs)
				{
					const Road& Rd = G.Roads[static_cast<size_t>(L.Road)];
					const double Lo = std::min(L.S0, L.S1), Hi = std::max(L.S0, L.S1);
					for (const Sample& Sm : Rd.Smp) if (Sm.S >= Lo && Sm.S <= Hi) { const double D = std::hypot(Sm.X - Px, Sm.Y - Py); if (D < Best) { Best = D; BestD = D0 + std::fabs(Sm.S - L.S0); } }
					D0 += std::fabs(L.S1 - L.S0);
				}
				if (Best > 3000.0) { Why = "place " + P.Name + " is " + std::to_string(static_cast<int>(Best)) + " m from the chain"; return false; }
				const double Km = Out.StartKm + BestD / 1000.0;
				if (Km < Prev) { Why = "place " + P.Name + " lies before the place listed ahead of it: the chain runs against the chainage"; return false; }
				Prev = Km;
				Out.Places.push_back({ P.Name + "|" + P.Hindi, Km });
			}
			return true;
		};
		if (Finish()) return true;
		if (RouteLegs || Why.find("runs against the chainage") == std::string::npos) return false;
		// walked from the end where the chainage is highest: turned round (the places are listed in rising chainage)
		std::reverse(Out.Legs.begin(), Out.Legs.end());
		for (ChainLeg& L : Out.Legs) std::swap(L.S0, L.S1);
		return Finish();
	}

	std::string InstancesJson(const std::vector<Placement>& P, const std::map<std::string, std::string>& MeshRename)
	{
		std::map<std::string, std::vector<const Placement*>> By;
		for (const Placement& Q : P)
		{
			auto It = MeshRename.find(Q.Rule + ":" + Q.Text);
			By[It != MeshRename.end() ? It->second : Q.Mesh].push_back(&Q);
		}
		std::string O = "{";
		bool bFirst = true;
		for (const auto& [M, V] : By)
		{
			O += bFirst ? "\n" : ",\n"; bFirst = false;
			HtsSigns::AppendString(O, M); O += ": [";
			for (size_t i = 0; i < V.size(); ++i)
			{
				const Placement& Q = *V[i];
				char Buf[200];
				// game frame of the corridor level (HtsCorridorLevel::GridToWorldCm): x, -y, z; the mirrored frame turns yaw the other way
				std::snprintf(Buf, sizeof(Buf), "%s[%.3f,%.3f,%.3f,%.2f,%g,%g,%g,%.2f]", i ? "," : "", Q.X, -Q.Y, Q.Z, std::remainder(-Q.Yaw, 360.0), Q.Sx, Q.Sy, Q.Sz, Q.Pitch);   // 8th: pitch (Unreal: + raises the +X end; the y mirror leaves it as it is)
				O += Buf;
			}
			O += "]";
		}
		O += "\n}\n";
		return O;
	}

	std::string ManifestJson(const Result& R, const std::vector<std::string>& AuditFails, const std::string& Header)
	{
		std::string O = "{" + Header + ",\n\"counts\": {";
		bool bF = true;
		for (const auto& [K, V] : R.Count) { O += bF ? "" : ", "; bF = false; HtsSigns::AppendString(O, K); O += ": " + std::to_string(V); }
		O += "},\n\"audit_failed\": " + std::to_string(AuditFails.size()) + ",\n\"audit\": [";
		for (size_t i = 0; i < AuditFails.size() && i < 200; ++i) { O += i ? ",\n " : "\n "; HtsSigns::AppendString(O, AuditFails[i]); }
		O += "],\n\"skips\": [";
		for (size_t i = 0; i < R.Skips.size(); ++i)
		{
			const Skip& K = R.Skips[i];
			char Buf[64]; std::snprintf(Buf, sizeof(Buf), ", \"road\": %d, \"s\": %.1f}", K.Road, K.S);
			O += i ? ",\n " : "\n "; O += "{\"rule\": "; HtsSigns::AppendString(O, K.Rule); O += ", \"why\": "; HtsSigns::AppendString(O, K.Why); O += Buf;
		}
		O += "],\n\"pieces\": [";
		for (size_t i = 0; i < R.P.size(); ++i)
		{
			const Placement& Q = R.P[i];
			char Buf[256];
			std::snprintf(Buf, sizeof(Buf), "{\"x\": %.3f, \"y\": %.3f, \"z\": %.3f, \"yaw\": %.2f, \"road\": %d, \"s\": %.2f, \"side\": \"%c\", \"short_m\": %.3f, \"estimated\": %s, ", Q.X, Q.Y, Q.Z, Q.Yaw, Q.Road, Q.S, Q.Side, Q.ShortM, Q.Estimated ? "true" : "false");
			O += i ? ",\n " : "\n "; O += Buf;
			O += "\"mesh\": "; HtsSigns::AppendString(O, Q.Mesh); O += ", \"rule\": "; HtsSigns::AppendString(O, Q.Rule);
			if (!Q.Text.empty()) { O += ", \"text\": "; HtsSigns::AppendString(O, Q.Text); }
			O += "}";
		}
		O += "]\n}\n";
		return O;
	}

	std::string KmStonesJson(const std::vector<Placement>& P, const std::vector<Chain>& Chains, std::map<std::string, std::string>& OutMeshOfStone)
	{
		std::string O = "{\n \"_note\": \"Placed km stones of the roadside stage. km = the route's chainage; its source per chain is in roadside_manifest.json (chains).\",\n \"stones\": [";
		bool bF = true;
		for (const Placement& Q : P)
		{
			if (Q.Rule != "K1") continue;
			// Text = "<route>|<next place> <km>|<k>"
			const size_t A = Q.Text.find('|'), B = Q.Text.rfind('|');
			if (A == std::string::npos || B == A) continue;
			const std::string Route = Q.Text.substr(0, A);
			const int K = std::atoi(Q.Text.c_str() + B + 1);
			const Chain* Ch = nullptr;
			for (const Chain& C : Chains) if (NoSpace(C.Ref) == NoSpace(Route)) Ch = &C;
			if (!Ch || Ch->Places.empty()) continue;
			// each face names the next place in its direction (IRC:8 cl.4), skipping a place within 0.5 km (the stone stands in it); with none listed that way the nearest
			// place the other way is used and the face is marked estimated
			const std::pair<std::string, double>* Fw = nullptr; const std::pair<std::string, double>* Bk = nullptr;
			for (const auto& Pl : Ch->Places) { if (Pl.second > K + 0.5 && !Fw) Fw = &Pl; if (Pl.second < K - 0.5) Bk = &Pl; }
			const bool bFwEst = !Fw, bBkEst = !Bk;
			if (!Fw) Fw = &Ch->Places.back();
			if (!Bk) Bk = &Ch->Places.front();
			auto Face = [](const std::pair<std::string, double>& Pl, int Kk, bool bEst)
			{
				const size_t Bar = Pl.first.find('|');
				char Buf[240];
				std::snprintf(Buf, sizeof(Buf), "{\"place\": \"%s\", \"hindi\": \"%s\", \"km\": %d%s}", Pl.first.substr(0, Bar).c_str(), Bar == std::string::npos ? "" : Pl.first.substr(Bar + 1).c_str(), static_cast<int>(std::lround(std::fabs(Pl.second - Kk))), bEst ? ", \"estimated\": true" : "");
				return std::string(Buf);
			};
			char IdBuf[64]; std::snprintf(IdBuf, sizeof(IdBuf), "%s_K%03d", NoSpace(Ch->Ref).c_str(), K);
			const std::string Id = IdBuf;
			const std::string Cls = Q.Mesh.find("_NH") != std::string::npos ? "NH" : Q.Mesh.find("_SH") != std::string::npos ? "SH" : Q.Mesh.find("_MDR") != std::string::npos ? "MDR" : "ODR";
			OutMeshOfStone["K1:" + Q.Text] = "SM_HTS_Rd_KmStone_" + Cls + "_" + Id;
			O += bF ? "\n  " : ",\n  "; bF = false;
			O += "{\"id\": \"" + Id + "\", \"cls\": \"" + Cls + "\", \"route\": \"" + (Ch->StoneRoute.empty() ? Route : Ch->StoneRoute) + "\", \"km\": " + std::to_string(K) + ", \"estimated\": " + (Ch->Estimated ? "true" : "false") + ", \"fwd\": " + Face(*Fw, K, bFwEst) + ", \"back\": " + Face(*Bk, K, bBkEst) + "}";
		}
		O += "\n ]\n}\n";
		return O;
	}
}
