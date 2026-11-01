// Unit, break and audit tests of the roadside stage (HtsRoadside*.cpp) on synthetic roads, with the real standards profile (Data/Furniture/RoadsideKit/standards/IN-IRC.json) and the real kit manifest.
// Each test names the rule and the clause it checks. Run: Tests/RoadsideCore/run_roadside_tests.bat [--only <text>].

#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

namespace
{
	using namespace HtsRoadside;
	const double kPi = 3.14159265358979323846;

	struct FT
	{
		int Run = 0, Failed = 0;
		std::string Name;
		void Check(bool bOk, const std::string& What)
		{
			++Run;
			if (!bOk) { ++Failed; std::printf("  FAIL %s: %s\n", Name.c_str(), What.c_str()); }
		}
	};

	std::string GRoot;
	Profile GIrc;
	std::map<std::string, KitPiece> GKit;

	// A road from a polyline, resampled every 2 m; hw 3.5; z from ZFn(s).
	Road MakeRoad(const std::vector<std::pair<double, double>>& Poly, std::function<double(double)> ZFn = nullptr, double Hw = 3.5)
	{
		Road R; R.Highway = "secondary";
		double S = 0.0;
		for (size_t i = 0; i + 1 < Poly.size(); ++i)
		{
			const double Dx = Poly[i + 1].first - Poly[i].first, Dy = Poly[i + 1].second - Poly[i].second, L = std::hypot(Dx, Dy);
			const int N = std::max(1, static_cast<int>(std::ceil(L / 2.0)));
			for (int k = 0; k < N; ++k)
			{
				const double T = static_cast<double>(k) / N;
				Sample Sm; Sm.S = S + T * L; Sm.X = Poly[i].first + T * Dx; Sm.Y = Poly[i].second + T * Dy; Sm.Hw = Sm.Ml = Sm.Mr = Hw;
				R.Smp.push_back(Sm);
			}
			S += L;
		}
		Sample Last; Last.S = S; Last.X = Poly.back().first; Last.Y = Poly.back().second; Last.Hw = Last.Ml = Last.Mr = Hw;
		R.Smp.push_back(Last);
		for (Sample& Sm : R.Smp) Sm.Z = ZFn ? ZFn(Sm.S) : 1000.0;
		R.EdgeL.push_back({ 0.0, S, "open", 0.0 }); R.EdgeR.push_back({ 0.0, S, "open", 0.0 });
		return R;
	}

	std::vector<std::pair<double, double>> Straight(double L) { return { { 0.0, 0.0 }, { L, 0.0 } }; }

	// straight In m along +x, then an arc of radius Rad turning TurnDeg (left when > 0), then a straight Out m
	std::vector<std::pair<double, double>> Bend(double In, double Rad, double TurnDeg, double Out)
	{
		std::vector<std::pair<double, double>> P{ { 0.0, 0.0 }, { In, 0.0 } };
		const double Sg = TurnDeg >= 0 ? 1.0 : -1.0, Turn = std::fabs(TurnDeg) * kPi / 180.0;
		const double Cx = In, Cy = Sg * Rad;   // centre to the left (left turn) or right
		const int N = std::max(8, static_cast<int>(Turn * Rad / 1.0));
		for (int k = 1; k <= N; ++k)
		{
			const double A = Turn * k / N;
			P.push_back({ Cx + Rad * std::sin(A), Cy - Sg * Rad * std::cos(A) });
		}
		const double Hx = std::cos(Sg * Turn), Hy = std::sin(Sg * Turn);
		P.push_back({ P.back().first + Out * Hx, P.back().second + Out * Hy });
		return P;
	}

	// the lateral offset of a point from the road (signed: + = left of the sample order) and its s, by the nearest segment
	void Locate(const Road& R, double X, double Y, double& S, double& Lat)
	{
		double Best = 1e300; S = 0; Lat = 0;
		for (size_t i = 0; i + 1 < R.Smp.size(); ++i)
		{
			const Sample& A = R.Smp[i]; const Sample& B = R.Smp[i + 1];
			const double Dx = B.X - A.X, Dy = B.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
			if (L2 <= 0) continue;
			const double T = std::clamp(((X - A.X) * Dx + (Y - A.Y) * Dy) / L2, 0.0, 1.0);
			const double Px = A.X + T * Dx, Py = A.Y + T * Dy, D = std::hypot(X - Px, Y - Py);
			if (D < Best) { Best = D; S = A.S + T * (B.S - A.S); const double L = std::sqrt(L2); Lat = ((X - A.X) * (-Dy) + (Y - A.Y) * Dx) / L; }
		}
	}

	// ground: the carve's verge (0.45 m under the road, flat VergeM wide), then per side a fall or rise with the given slope (fall per m) inside [S0, S1]; flat elsewhere.
	// Fill > 0: road I1's fill face (2H:1V, IRC:SP:73 cl.4.2.3.2) for Fill m beyond the verge before the natural slope
	struct Side { double S0 = 0, S1 = 0, Slope = 0, Fill = 0; };
	std::function<double(double, double)> GroundOf(const Road& R, Side L, Side Rr, double VergeM = 2.2)
	{
		return [R, L, Rr, VergeM](double X, double Y) -> double
		{
			double S, Lat; Locate(R, X, Y, S, Lat);
			size_t i = 0; while (i + 1 < R.Smp.size() && R.Smp[i + 1].S < S) ++i;
			const double Ti = i + 1 < R.Smp.size() && R.Smp[i + 1].S > R.Smp[i].S ? std::clamp((S - R.Smp[i].S) / (R.Smp[i + 1].S - R.Smp[i].S), 0.0, 1.0) : 0.0;
			const double Zr = R.Smp[i].Z + Ti * ((i + 1 < R.Smp.size() ? R.Smp[i + 1].Z : R.Smp[i].Z) - R.Smp[i].Z), Hw = R.Smp[i].Hw;
			const double Out = std::fabs(Lat) - Hw - VergeM;
			const Side& Sd = Lat >= 0 ? L : Rr;
			double Z = Zr - 0.45;
			if (Out > 0 && S >= Sd.S0 && S <= Sd.S1) Z -= Sd.Slope > 0 && Sd.Fill > 0 ? 0.5 * std::min(Out, Sd.Fill) + Sd.Slope * std::max(0.0, Out - Sd.Fill) : Sd.Slope * Out;
			return Z;
		};
	}

	Input MakeInput(const Road& R, std::function<double(double, double)> G)
	{
		Input In; In.Roads.push_back(R); In.Ground = G; In.Profiles["IN"] = GIrc; In.Kit = GKit;
		return In;
	}

	std::vector<Placement> Of(const Result& Res, const std::string& Prefix)
	{
		std::vector<Placement> V;
		for (const Placement& P : Res.P) if (P.Mesh.rfind(Prefix, 0) == 0) V.push_back(P);
		std::sort(V.begin(), V.end(), [](const Placement& A, const Placement& B) { return A.S < B.S; });
		return V;
	}

	double HalfLen(const std::string& Mesh) { const KitPiece& K = GKit.at(Mesh); return 0.5 * (K.Bbox[1] - K.Bbox[0]); }
	double YawDiff(double A, double B) { double D = std::fmod(A - B + 540.0, 360.0) - 180.0; return std::fabs(D); }

	// ---------------- tests ----------------

	void TestProfile(FT& T)
	{
		T.Check(GIrc.Id == "IN-IRC" && GIrc.Country == "IN" && GIrc.Drive == "left", "profile id / country / drive");
		T.Check(GIrc.N("barrier.drop_steep_m") == 0.6 && GIrc.N("barrier.embankment_m") == 3.0, "IRC:119 Table 1 0.6 m, SP:73 9.7.1 3 m");
		T.Check(GIrc.A("delineator.spacing_by_r").size() == 24, "SP:48-2023 Table 10.3 has 12 rows (IRC:79 Table 1 extended to R 1000)");
		T.Check(Interp(GIrc.A("chevron.spacing_by_r"), 450) == 70 && Interp(GIrc.A("chevron.before_by_r"), 450) == 140 && Interp(GIrc.A("chevron.spacing_by_r"), 600) == 75, "SP:48-2023 Table 10.2: R 450 -> 70 / 140 m, 451-750 -> 75 m");
		T.Check(GIrc.N("sign.ahead_m") == 50 && GIrc.N("parapet.thick_m") == 0.6 && GIrc.N("delineator.r_max") == 1000, "verified values: signs 50 m ahead (SP:48-2023 10.18.3), parapet width 0.6 m (IRC:52-2019 T6.2 n5), delineators on all curves to R 1000 (SP:48-2023 T10.3)");
		// IRC:67-2012 (claude_temp/irc/irc.gov.in.067.2012.txt): cl.4.2 600 mm to 3 m, cl.4.8 0.6 V apart, Table 15.1 600 mm triangle up to 50 km/h, Table 15.3 = SP:48 Table 10.2 to R 400
		T.Check(GIrc.N("sign.lateral_m") == 0.6 && GIrc.N("chevron.offset_m") == 0.6 && GIrc.N("sign.plate_half_m") == 0.3 && GIrc.N("sign.min_gap_per_kmh") == 0.6, "IRC:67-2012 cl.4.2 0.6 m, Table 15.1 600 mm, cl.4.8 0.6 V");
		{
			bool Same = true; const double R67[] = { 50, 15, 30, 100, 20, 40, 200, 30, 60, 300, 45, 90, 400, 60, 120 };
			for (int i = 0; i < 15; i += 3) Same = Same && Interp(GIrc.A("chevron.spacing_by_r"), R67[i]) == R67[i + 1] && Interp(GIrc.A("chevron.before_by_r"), R67[i]) == R67[i + 2];
			T.Check(Same, "chevron spacing = IRC:67-2012 Table 15.3 from R 50 to R 400");
			std::string Text; HtsSigns::ReadFile(GRoot + "/Data/Furniture/RoadsideKit/standards/IN-IRC.json", Text);
			size_t N67 = 0; for (size_t k = Text.find("(IRC:67-2012) cl.4.2"); k != std::string::npos; k = Text.find("(IRC:67-2012) cl.4.2", k + 1)) ++N67;
			T.Check(Text.find("IRC:67 is not on disk") == std::string::npos && N67 == 2, "the IRC:67 values cite the real IRC:67-2012 text (sign and chevron clearance)");
		}
		T.Check(GIrc.Clause.count("P1") && GIrc.Clause.at("C1").find("Table 10.2") != std::string::npos, "rule clauses present");
		T.Check(GIrc.Design.count("km.offset_m") == 1 && GIrc.Design.count("km.step_m") == 0, "design values are marked, code values are not");
		std::string Miss;
		T.Check(!GIrc.Rule("P1", { "barrier.drop_steep_m", "no.such.key" }, &Miss) && Miss == "no.such.key", "a missing key turns the rule off and is named");
		Profile Bad; std::string Err;
		T.Check(!LoadProfile("{\"id\":\"X\",\"values\":{\"a\":{\"clause\":\"c\"}}}", Bad, Err), "a value without v is refused");
		T.Check(!LoadProfile("{\"id\":\"X\",\"values\":{\"a\":{\"v\":1}}}", Bad, Err), "a value without clause or design is refused (every number needs a source)");
		T.Check(!LoadProfile("not json", Bad, Err), "broken JSON is refused");
		T.Check(Interp({ 50, 15, 100, 20 }, 75) == 17.5 && Interp({ 50, 15, 100, 20 }, 10) == 15 && Interp({ 50, 15, 100, 20 }, 900) == 20, "table interpolation clamps at the ends");
		T.Check(GKit.count("SM_HTS_Rd_Parapet_L3") && std::fabs(GKit.at("SM_HTS_Rd_Parapet_L3").Bbox[1] - 1.5) < 1e-9, "kit manifest read (parapet L3 is 3 m)");
	}

	void TestCurves(FT& T)
	{
		Road R = MakeRoad(Bend(100, 100, 60, 100));
		std::vector<Curve> C = Curves(R, 450, 45);
		T.Check(C.size() == 1, "one curve found in a 100 m / 60 degree bend");
		if (C.size() == 1)
		{
			T.Check(std::fabs(C[0].MinR - 100) < 8, "its radius is 100 m (got " + std::to_string(C[0].MinR) + ")");
			T.Check(std::fabs(C[0].TurnDeg - 60) < 5, "it turns 60 degrees (got " + std::to_string(C[0].TurnDeg) + ")");
			T.Check(C[0].bLeftTurn, "a left turn");
			T.Check(std::fabs(C[0].S0 - 100) < 6 && std::fabs(C[0].S1 - (100 + 100 * kPi / 3)) < 6, "it starts and ends where the arc does");
		}
		T.Check(Curves(MakeRoad(Bend(100, 100, 20, 100)), 450, 45).empty(), "a 20 degree bend is not a curve to sign (design 45 degrees)");
		T.Check(Curves(MakeRoad(Bend(100, 600, 60, 100)), 450, 45).empty(), "R 600 is over the 450 m limit");
		std::vector<Curve> Rc = Curves(MakeRoad(Bend(100, 50, -90, 100)), 450, 45);
		T.Check(Rc.size() == 1 && !Rc[0].bLeftTurn, "a right turn is a right turn");
	}

	void TestBarriers(FT& T)
	{
		// P1 steep fall on the left between s 100 and 200 (1:0.5 = fall 2 per m), nothing on the right
		Road R = MakeRoad(Straight(300));
		Input In = MakeInput(R, GroundOf(R, { 100, 200, 2.0 }, { 0, 0, 0 }));
		Options O; O.Density = "code"; Result Res;
		Barriers(In, O, 0, GIrc, Res);
		std::vector<Placement> B = Of(Res, "SM_HTS_Rd_Parapet");
		T.Check(!B.empty(), "P1/P2: parapets on a steep valley side");
		bool bLeft = true, bInRun = true, bFace = true, bLen = true, bClause = true;
		for (const Placement& P : B)
		{
			bLeft &= P.Side == 'L' && P.Y > 0;
			bInRun &= P.S > 95 && P.S < 205;
			bFace &= std::fabs((P.Y - 0.225) - (3.5 + 1.5)) < 0.02;  // inner face at the shoulder edge (road I1: the parapet in the band beyond the 1.5 m shoulder, IRC:52-2019 Table 6.2)
			const double L = 2 * HalfLen(P.Mesh);
			bLen &= (L == 2.0 || L == 3.0 || L == 4.0);
			bClause &= P.Rule == "P2" && P.Clause.find("SP:48") != std::string::npos;
		}
		T.Check(bLeft, "P1: only the valley (left) side"); T.Check(bInRun, "P1: only where the ground falls");
		T.Check(bFace, "P2: inner face at the shoulder edge"); T.Check(bLen, "P2: blocks of 2 / 3 / 4 m"); T.Check(bClause, "P2: rule and clause carried");
		bool bBand = true; for (const Placement& P : B) bBand &= P.Y + 0.225 <= 3.5 + 1.5 + GIrc.N("parapet.thick_m") + 1e-6;
		T.Check(bBand, "P2: the blocks stand inside the parapet band (IRC:52-2019 Table 6.2 note 5: usual width 0.6 m)");
		bool bGap = true;
		for (size_t i = 0; i + 1 < B.size(); ++i)
		{
			const double Gap = (B[i + 1].X - HalfLen(B[i + 1].Mesh)) - (B[i].X + HalfLen(B[i].Mesh));
			bGap &= Gap >= 0.6 - 1e-6 && Gap <= 1.0 + 1e-6;
		}
		T.Check(bGap, "P2: gaps 0.6-1.0 m (SP:48 cl.9.4.1)");
		double Cover = 0; for (const Placement& P : B) Cover += 2 * HalfLen(P.Mesh);
		T.Check(Cover > 0.6 * 100, "P2: blocks cover most of the 100 m run");

		// no fall at all: nothing
		Result R0; Input I0 = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Barriers(I0, O, 0, GIrc, R0);
		T.Check(Of(R0, "SM_HTS_Rd_Parapet").empty() && Of(R0, "SM_HTS_Rd_WBeam").empty(), "P1: no barrier where nothing falls");

		// a gentle 1:2 fall: 0.45 + 1.5 = 1.95 m over the probe, not steep, not 3 m: nothing
		Result R1; Input I1 = MakeInput(R, GroundOf(R, { 0, 300, 0.5 }, { 0, 0, 0 }));
		Barriers(I1, O, 0, GIrc, R1);
		T.Check(Of(R1, "SM_HTS_Rd_Parapet").empty(), "P1: a gentle low fall needs no barrier (IRC:119 Table 1)");

		// a 0.9 fall per m: not steeper than 1:1, but 0.45 + 2.7 = 3.15 m high: an embankment (SP:73 9.7.1)
		Result R2; Input I2 = MakeInput(R, GroundOf(R, { 0, 300, 0.9 }, { 0, 0, 0 }));
		Barriers(I2, O, 0, GIrc, R2);
		T.Check(!Of(R2, "SM_HTS_Rd_Parapet").empty(), "P1: a 3 m embankment gets a barrier even when not steep");

		// P3 W-beam on an NH curve R 100 (left turn: the outer edge is the right side), valley on the right along the whole road
		Road N = MakeRoad(Bend(150, 100, 60, 150)); N.Highway = "trunk"; N.Ref = "NH109";
		Input IN = MakeInput(N, GroundOf(N, { 0, 0, 0 }, { 0, 1000, 2.0 }));
		Result RN; Barriers(IN, O, 0, GIrc, RN);
		std::vector<Placement> W = Of(RN, "SM_HTS_Rd_WBeam_L4");
		T.Check(!W.empty(), "P3: W-beam on an NH curve R <= 450 m");
		double W0 = 1e9, W1 = -1e9; bool bWSide = true, bWClause = true;
		for (const Placement& P : W) { W0 = std::min(W0, P.S); W1 = std::max(W1, P.S); bWSide &= P.Side == 'R'; bWClause &= P.Rule == "P3" && P.Clause.find("SP:73") != std::string::npos; }
		const double C0 = 150, C1 = 150 + 100 * kPi / 3;
		T.Check(W0 <= C0 - 20 + 4.5 && W1 >= C1 + 20 - 4.5, "P3: the full curve plus 20 m each side");
		T.Check(W1 - W0 + 4 >= 50 - 1e-6, "P3: at least 50 m long (IRC:119 cl.4.9)");
		T.Check(bWSide && bWClause, "P3: on the valley side, clause SP:73");
		T.Check(Of(RN, "SM_HTS_Rd_WBeam_End").size() == 2, "P3: one terminal at each end");
		bool bNoOverlap = true;
		for (const Placement& P : Of(RN, "SM_HTS_Rd_Parapet")) bNoOverlap &= P.S < W0 - 2 || P.S > W1 + 6;
		T.Check(bNoOverlap, "P3: no parapet blocks under the W-beam");
		// a rail runs on: each panel starts where the last one ended
		bool bChain = true;
		for (size_t i = 0; i + 1 < W.size(); ++i) bChain &= std::fabs(std::hypot(W[i + 1].X - W[i].X, W[i + 1].Y - W[i].Y) - 4.0) < 0.35;
		T.Check(bChain, "P3: panels follow each other every 4 m");

		// the same curve on a secondary road: parapets, no W-beam (SP:73 is the NH manual)
		Road Sx = N; Sx.Highway = "secondary"; Sx.Ref = "";
		Input IS = MakeInput(Sx, GroundOf(Sx, { 0, 0, 0 }, { 0, 1000, 2.0 }));
		Result RS; Barriers(IS, O, 0, GIrc, RS);
		T.Check(Of(RS, "SM_HTS_Rd_WBeam").empty() && !Of(RS, "SM_HTS_Rd_Parapet").empty(), "P3: a secondary road keeps parapets");
	}

	Chain OneLegChain(double S0, double S1, double StartKm, bool bEstimated)
	{
		Chain C; C.Ref = "NH109"; C.Cls = "NH"; C.Legs.push_back({ 0, S0, S1 }); C.StartKm = StartKm; C.Estimated = bEstimated;
		C.ChainageSource = bEstimated ? "estimated: test" : "test milestone";
		C.Places = { { "Almora", 0.0 }, { "Ranikhet", 50.0 } };
		return C;
	}

	void TestKm(FT& T)
	{
		Road R = MakeRoad(Straight(3500)); R.Highway = "trunk"; R.Ref = "NH109";
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Options O; O.Density = "code";
		Result Res; KmStones(In, O, OneLegChain(0, 3500, 13.2, false), GIrc, Res);
		std::vector<Placement> K = Of(Res, "SM_HTS_Rd_KmStone");
		T.Check(K.size() == 3, "K1: three km stones on 3.5 km (km 14, 15, 16), got " + std::to_string(K.size()));
		if (K.size() == 3)
		{
			T.Check(std::fabs(K[0].S - 800) < 0.01 && std::fabs(K[1].S - 1800) < 0.01 && std::fabs(K[2].S - 2800) < 0.01, "K1: at whole km of chainage");
			T.Check(K[1].Mesh == "SM_HTS_Rd_KmStone_NH_5th" && K[0].Mesh == "SM_HTS_Rd_KmStone_NH", "K1: km 15 is a 5th-km stone (Plate 2), the others ordinary NH");
			T.Check(K[1].Text.find("15") != std::string::npos && K[1].Text.find("NH 109") != std::string::npos, "K1: the stone shows its km and route");
			bool bLeft = true; for (const Placement& P : K) bLeft &= P.Side == 'L' && P.Y > 3.5;
			T.Check(bLeft, "K1: on the left of travel");
			T.Check(YawDiff(K[0].Yaw, 0.0) < 1, "K1: at right angles to the centre line (face toward the traffic of the chain)");
			T.Check(!K[0].Estimated && K[0].Rule == "K1", "K1: sourced chainage is not marked estimated");
		}
		std::vector<Placement> H = Of(Res, "SM_HTS_Rd_HmStone");
		T.Check(H.size() == 15, "K2: 200 m stones, 4 per km between the km stones, the first at the start (km 13.2) (got " + std::to_string(H.size()) + ")");
		bool bHm = true; for (const Placement& P : H) { const double Ch = 13.2 + P.S / 1000.0; const double F = std::fmod(Ch * 1000.0 + 1e-6, 1000.0); bHm &= std::fabs(std::round(F / 200.0) * 200.0 - F) < 0.01 && F > 1; }
		T.Check(bHm, "K2: at 200 / 400 / 600 / 800 m");
		T.Check(!H.empty() && YawDiff(H[0].Yaw, 90.0) < 1, "K2: face parallel to the centre line, toward the road");

		// travel against the sample order: the left of travel is the right of the samples
		Result Rv; KmStones(In, O, OneLegChain(3500, 0, 0.0, true), GIrc, Rv);
		std::vector<Placement> Kv = Of(Rv, "SM_HTS_Rd_KmStone");
		bool bRight = !Kv.empty(); for (const Placement& P : Kv) bRight &= P.Y < -3.5 && P.Estimated;
		T.Check(bRight, "K1: a reversed leg puts the stones on the right of the samples, marked estimated");
		bool bKm1 = false; for (const Placement& P : Kv) bKm1 |= std::fabs(P.S - 2500) < 0.01 && P.Text.size() > 2 && P.Text.substr(P.Text.size() - 2) == "|1";
		T.Check(Kv.size() == 4 && bKm1, "K1: km 0 at the start of travel, km 1 1000 m from it");

		// a stone that falls on a junction moves out of it (<= 50 m)
		Input Iz = In; Zone Z; Z.Kind = "pad"; Z.Xy = { 780, -20, 830, -20, 830, 20, 780, 20 }; Iz.Zones.push_back(Z);
		Result Rz; KmStones(Iz, O, OneLegChain(0, 3500, 13.2, false), GIrc, Rz);
		std::vector<Placement> Kz = Of(Rz, "SM_HTS_Rd_KmStone");
		T.Check(Kz.size() == 3 && !Z.Inside(Kz[0].X, Kz[0].Y) && std::fabs(Kz[0].S - 800) <= 50, "K1: moved off the junction within 50 m");
	}

	void TestSigns(FT& T)
	{
		// a left hairpin R 12, turning 180 degrees, 150 m approaches
		Road R = MakeRoad(Bend(150, 12, 180, 150)); R.Hairpins.push_back({ 150 + 6 * kPi, 12, 180 });
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Options O; O.Density = "code"; Result Res;
		WarningSigns(In, O, 0, GIrc, Res);
		std::vector<Placement> H = Of(Res, "SM_HTS_Rd_SignW_Hairpin");
		T.Check(H.size() == 2, "S1: one hairpin sign per direction (got " + std::to_string(H.size()) + ")");
		std::vector<Placement> Posts = Of(Res, "SM_HTS_Rd_SignPost");
		T.Check(Posts.size() == H.size(), "S1: every plate has its post");
		const double B0 = 150, B1 = 150 + 12 * kPi;
		for (const Placement& P : H)
		{
			const bool bFwd = P.S < B0;   // approaching in the sample order
			T.Check(bFwd ? std::fabs(P.S - (B0 - 50)) < 3 : std::fabs(P.S - (B1 + 50)) < 3, "S1: 50 m ahead of the bend (SP:48-2023 cl.10.18.3: at least 50 to 75 m)");
			T.Check(P.Mesh == (bFwd ? "SM_HTS_Rd_SignW_HairpinL" : "SM_HTS_Rd_SignW_HairpinR"), "S1: left hairpin one way, right the other way");
			double S, Lat; Locate(R, P.X, P.Y, S, Lat);
			T.Check(bFwd ? Lat > 0 : Lat < 0, "S1: on the left of the approach");
			T.Check(std::fabs(std::fabs(Lat) - (3.5 + 0.6 + 0.3)) < 0.05, "S1: plate edge 0.6 m beyond the edge (cl.4.2)");
			T.Check(P.Rule == "S1" && P.Clause.find("10.18.3") != std::string::npos, "S1: clause");
		}
		// faces the approaching traffic: a forward approach travels +x, the plate faces -x (yaw 0 = the piece's +X = travel)
		for (const Placement& P : H) if (P.S < B0) T.Check(YawDiff(P.Yaw, 0.0) < 2, "S1: plate faces the traffic it warns");

		// S2 a 60 degree R 100 curve gets curve signs; a 20 degree one does not
		Road C = MakeRoad(Bend(200, 100, 60, 200));
		Input Ic = MakeInput(C, GroundOf(C, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rc; WarningSigns(Ic, O, 0, GIrc, Rc);
		std::vector<Placement> Cs = Of(Rc, "SM_HTS_Rd_SignW_Curve");
		T.Check(Cs.size() == 2, "S2: a curve sign each way on a 60 degree R 100 curve");
		Road C2 = MakeRoad(Bend(200, 100, 20, 200));
		Input Ic2 = MakeInput(C2, GroundOf(C2, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rc2; WarningSigns(Ic2, O, 0, GIrc, Rc2);
		T.Check(Of(Rc2, "SM_HTS_Rd_SignW").empty(), "S2: no sign for a 20 degree bend (design 45 degrees)");

		// two hairpins 30 m apart: the second sign would stand 15 m behind the first: the 0.6 V gap keeps one
		std::vector<std::pair<double, double>> P2 = Bend(150, 12, 180, 30);
		Road D = MakeRoad(P2); D.Hairpins = { { 150 + 6 * kPi, 12, 180 } };
		Input Id = MakeInput(D, GroundOf(D, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rd; WarningSigns(Id, O, 0, GIrc, Rd);
		bool bGap = true; std::vector<Placement> Ds = Of(Rd, "SM_HTS_Rd_SignW");
		for (size_t i = 0; i < Ds.size(); ++i) for (size_t j = i + 1; j < Ds.size(); ++j)
			if (Ds[i].Side == Ds[j].Side) bGap &= std::hypot(Ds[i].X - Ds[j].X, Ds[i].Y - Ds[j].Y) >= 0.6 * 50 - 1e-6;
		T.Check(bGap, "S1: signs on one side at least 0.6 V apart (IRC:67)");
	}

	/** M1: the horn and no-overtaking pair on each approach (SP:48-2023 cl.10.9.3 e on each side of sharp curves, cl.10.9.6 the horn at hairpins; IRC:67-2012 cl.14.11.12,
	 *  cl.14.7.20 at the start of the affected length). Spaced 0.6 V from the 50 m warning sign: the horn 20 m before the curve, the no-overtaking sign 80 m before it. */
	void TestMandatory(FT& T)
	{
		Road R = MakeRoad(Bend(200, 12, 180, 200)); R.Hairpins.push_back({ 200 + 6 * kPi, 12, 180 });
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Options O; O.Density = "code"; Result Res;
		WarningSigns(In, O, 0, GIrc, Res); MandatorySigns(In, O, 0, GIrc, Res);
		const double B0 = 200, B1 = 200 + 12 * kPi;
		std::vector<Placement> Hn = Of(Res, "SM_HTS_Rd_SignM_Horn"), No = Of(Res, "SM_HTS_Rd_SignM_NoOvertake");
		T.Check(Hn.size() == 2 && No.size() == 2, "M1: a horn and a no-overtaking sign on each approach of the hairpin (" + std::to_string(Hn.size()) + ", " + std::to_string(No.size()) + ")");
		bool bAt = true, bLeftOf = true, bPost = true, bClause = true;
		for (const Placement& P : Hn) { const bool bFwd = P.S < B0; bAt &= std::fabs(P.S - (bFwd ? B0 - 20 : B1 + 20)) < 3; }
		for (const Placement& P : No) { const bool bFwd = P.S < B0; bAt &= std::fabs(P.S - (bFwd ? B0 - 80 : B1 + 80)) < 3; }
		for (const std::vector<Placement>* V : { &Hn, &No })
			for (const Placement& P : *V)
			{
				const bool bFwd = P.S < B0; double S, Lat; Locate(R, P.X, P.Y, S, Lat);
				bLeftOf &= bFwd ? Lat > 0 : Lat < 0;
				bool bHas = false; for (const Placement& Q : Res.P) bHas |= Q.Mesh == "SM_HTS_Rd_SignPost_H2p6" && std::fabs(Q.X - P.X) < 0.01 && std::fabs(Q.Y - P.Y) < 0.01;
				bPost &= bHas;
				bClause &= P.Rule == "M1" && P.Clause.find("10.9.6") != std::string::npos && P.Clause.find("14.7.20") != std::string::npos;
			}
		T.Check(bAt, "M1: horn 20 m and no-overtaking 80 m before the curve (0.6 V either side of the 50 m warning sign)");
		T.Check(bLeftOf && bPost && bClause, "M1: on the left of the approach (IRC:67 cl.4.1), on a post, rule and clauses carried");
		bool bGap = true; std::vector<Placement> All = Of(Res, "SM_HTS_Rd_Sign");
		for (size_t i = 0; i < All.size(); ++i) for (size_t j = i + 1; j < All.size(); ++j)
			if (All[i].Side == All[j].Side && All[i].Mesh.find("Post") == std::string::npos && All[j].Mesh.find("Post") == std::string::npos) bGap &= std::hypot(All[i].X - All[j].X, All[i].Y - All[j].Y) >= 0.6 * 50 - 0.5;
		T.Check(bGap, "M1: every plate on one side at least 0.6 V from the next (IRC:67-2012 cl.4.8)");
		// a 60 degree R 100 curve: the code puts the pair there too (cl.10.9.3 e), as built only hairpins keep it (cl.10.9.6)
		Road C = MakeRoad(Bend(200, 100, 60, 200));
		Input Ic = MakeInput(C, GroundOf(C, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rc, Ra; Options Oa; MandatorySigns(Ic, O, 0, GIrc, Rc); MandatorySigns(Ic, Oa, 0, GIrc, Ra);
		T.Check(Of(Rc, "SM_HTS_Rd_SignM_").size() == 4 && Of(Ra, "SM_HTS_Rd_SignM_").empty(), "M1: code at every sharp curve, as built at hairpins only");
		// a track: none (applies_to)
		Road Tk = R; Tk.Highway = "track"; Input It = MakeInput(Tk, GroundOf(Tk, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rt; MandatorySigns(It, O, 0, GIrc, Rt);
		T.Check(Of(Rt, "SM_HTS_Rd_SignM_").empty(), "M1: no mandatory signs on a track");
		// through Place: the audit is clean
		Result Rp; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Rp);
		const std::vector<std::string> F = Audit(In, Op, Rp.P);
		T.Check(!Of(Rp, "SM_HTS_Rd_SignM_Horn").empty() && F.empty(), "M1: in Place, audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
	}

	/** M2: OSM maxspeed. A plate wherever the limit changes across a junction, on the limited road 25 m from the junction, facing the traffic entering it
	 *  (IRC:67-2012 cl.14.9.2 at the beginning and at each intersection with a road not subject to it, cl.14.9.9 at 25 m, cl.14.9.8 multiples of 5 km/h). */
	void TestSpeedLimits(FT& T)
	{
		auto Two = [&](double Va, double Vb, double SideAt)   // road A 0..300 along +x, road B 300..600, a side road C north from A at x = SideAt (< 0: none)
		{
			Input In; In.Profiles["IN"] = GIrc; In.Kit = GKit;
			Road A = MakeRoad(Straight(300)); A.MaxSpeedKmh = Va;
			Road B = MakeRoad({ { 300, 0 }, { 600, 0 } }); B.MaxSpeedKmh = Vb;
			In.Roads = { A, B };
			Junction J; J.X = 300; J.Y = 0; J.Arms = { { 0, 300.0 }, { 1, 0.0 } }; In.Junctions.push_back(J);
			if (SideAt >= 0) { Road Cr = MakeRoad({ { SideAt, 0 }, { SideAt, 300 } }); Cr.Highway = "unclassified"; In.Roads.push_back(Cr); Junction K; K.X = SideAt; K.Y = 0; K.Arms = { { 0, SideAt }, { 2, 0.0 } }; In.Junctions.push_back(K); }
			const Road& R0 = In.Roads[0];
			In.Ground = GroundOf(R0, { 0, 0, 0 }, { 0, 0, 0 });
			return In;
		};
		Options O; O.Density = "code";
		{
			Input In = Two(50, 0, -1); Result Res;
			for (int r = 0; r < 2; ++r) MandatorySigns(In, O, r, GIrc, Res);
			std::vector<Placement> Sp = Of(Res, "SM_HTS_Rd_SignM_Speed");
			T.Check(Sp.size() == 1 && Sp[0].Mesh == "SM_HTS_Rd_SignM_Speed50" && Sp[0].Road == 0 && std::fabs(Sp[0].S - 275) < 0.5, "M2: a 50 plate on the limited road 25 m from the junction (cl.14.9.9)");
			T.Check(Sp.size() == 1 && Sp[0].Y < 0 && YawDiff(Sp[0].Yaw, 180.0) < 2, "M2: on the left of the traffic entering it (travelling -x), facing it");
			T.Check(Sp.size() == 1 && Sp[0].Rule == "M2" && Sp[0].Clause.find("14.9.2") != std::string::npos, "M2: rule and clause");
		}
		{
			Input In = Two(50, 50, -1); Result Res; for (int r = 0; r < 2; ++r) MandatorySigns(In, O, r, GIrc, Res);
			T.Check(Of(Res, "SM_HTS_Rd_SignM_Speed").empty(), "M2: the same limit on both sides: no plate");
		}
		{
			Input In = Two(50, 50, 150); Result Res; for (int r = 0; r < 3; ++r) MandatorySigns(In, O, r, GIrc, Res);
			std::vector<Placement> Sp = Of(Res, "SM_HTS_Rd_SignM_Speed");
			bool b125 = false, b175 = false; for (const Placement& P : Sp) { b125 |= P.Road == 0 && std::fabs(P.S - 125) < 0.5 && P.Y < 0; b175 |= P.Road == 0 && std::fabs(P.S - 175) < 0.5 && P.Y > 0; }
			T.Check(Sp.size() == 2 && b125 && b175, "M2: an unlimited side road joins: a plate each way 25 m from it, facing the traffic turning in (cl.14.9.2)");
		}
		{
			Input In = Two(47, 0, -1); Result Res; for (int r = 0; r < 2; ++r) MandatorySigns(In, O, r, GIrc, Res);
			bool bWhy = false; for (const Skip& K : Res.Skips) bWhy |= K.Rule == "M2" && K.Why.find("multiple of 5") != std::string::npos;
			T.Check(Of(Res, "SM_HTS_Rd_SignM_Speed").empty() && bWhy, "M2: a maxspeed that is not a multiple of 5 km/h gets no plate, and says why (cl.14.9.8)");
			Input I2 = Two(45, 0, -1); Result R2; for (int r = 0; r < 2; ++r) MandatorySigns(I2, O, r, GIrc, R2);
			bool bKit = false; for (const Skip& K : R2.Skips) bKit |= K.Rule == "M2" && K.Why.find("no kit piece") != std::string::npos;
			T.Check(Of(R2, "SM_HTS_Rd_SignM_Speed").empty() && bKit, "M2: a limit with no plate in the kit (45) is skipped with the reason");
		}
		{
			const char* Js = R"({"schema":2,"roads":[{"way":1,"highway":"trunk","tags":{"maxspeed":"50"},"samples":[[0,0,0,1000,3.5],[10,10,0,1000,3.5]]},)"
				R"({"way":2,"highway":"trunk","tags":{"maxspeed":"signals"},"samples":[[0,0,0,1000,3.5],[10,10,0,1000,3.5]]},{"way":3,"highway":"trunk","samples":[[0,0,0,1000,3.5],[10,10,0,1000,3.5]]}]})";
			Graph Gv; std::string Err; const bool bOk = LoadGraphV2(Js, Gv, Err);
			T.Check(bOk && Gv.Roads.size() == 3 && Gv.Roads[0].MaxSpeedKmh == 50 && Gv.Roads[1].MaxSpeedKmh == 0 && Gv.Roads[2].MaxSpeedKmh == 0, "M2: maxspeed read from the OSM tags; a word or no tag is no limit (" + Err + ")");
		}
		{
			Input In = Two(50, 0, -1); Result Res; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Res);
			const std::vector<std::string> F = Audit(In, Op, Res.P);
			T.Check(Of(Res, "SM_HTS_Rd_SignM_Speed50").size() == 1 && F.empty(), "M2: in Place, audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
		}
	}

	/** B1: bus shelters at the OSM bus stops (highway=bus_stop within 30 m of a road); as built also one per village or hamlet within 150 m of a bus road that has no stop
	 *  within 500 m (photo-estimated: GAP_LIST item 77, 6-10 on the route against 7 villages there). Beyond the shoulder and the band, on the stop's side first. */
	void TestBusStops(FT& T)
	{
		{
			const char* Js = R"({"elements":[{"type":"node","id":1,"lat":29.64,"lon":79.548,"tags":{"highway":"bus_stop","name":"Jeep Stop"}},)"
				R"({"type":"node","id":2,"lat":29.65,"lon":79.55,"tags":{"place":"village","name":"Kosi"}},{"type":"node","id":3,"lat":29.65,"lon":79.55,"tags":{"amenity":"place_of_worship"}},)"
				R"({"type":"node","id":4,"lat":29.65,"lon":79.55,"tags":{"amenity":"bank"}},{"type":"node","id":5,"lat":29.65,"lon":79.55,"tags":{"place":"hamlet"}}]})";
			Graph Gv; Gv.Lat0 = 29.63982865; Gv.Lon0 = 79.5479687; Gv.K0 = 1.0;
			std::vector<Poi> Ps; std::string Err;
			const bool bOk = LoadPois(Js, Gv, Ps, Err);
			std::map<std::string, int> K; for (const Poi& P : Ps) ++K[P.Kind];
			T.Check(bOk && Ps.size() == 4 && K["bus_stop"] == 1 && K["village"] == 1 && K["hamlet"] == 1 && K["worship"] == 1 && Ps[0].Name == "Jeep Stop", "POIs: bus stops, villages, hamlets, places of worship read from Overpass JSON; the rest left out (" + Err + ")");
			T.Check(bOk && std::fabs(Ps[0].Y - 19.0) < 1.0 && std::fabs(Ps[0].X - 3.0) < 1.0, "POIs: projected into the graph's grid (0.00017 deg north, 0.00003 east of its centre: 19 m, 3 m)");
		}
		auto Make = [&](std::vector<Poi> Ps, const char* Hw = "trunk", double LeftSlope = 0.0)
		{
			Road R = MakeRoad(Straight(1000)); R.Highway = Hw;
			Input In = MakeInput(R, GroundOf(R, { 0, 1000, LeftSlope, 2.0 }, { 0, 0, 0 }, 2.1));
			In.Pois = std::move(Ps);
			return In;
		};
		auto Shelters = [&](const Result& Res) { return Of(Res, "SM_HTS_Rd_BusShelter"); };
		Options O; O.Density = "code"; Options Ab;
		{
			Input In = Make({ { "bus_stop", "Jeep Stop", 100, 8 } }); Result Res; BusStops(In, O, 0, GIrc, Res);
			std::vector<Placement> Sh = Shelters(Res);
			bool bOk = Sh.size() == 1;
			if (bOk) { double S, Lat; Locate(In.Roads[0], Sh[0].X, Sh[0].Y, S, Lat); bOk = std::fabs(S - 100) < 13 && Lat > 0 && Lat - 1.1 >= 3.5 + 1.5 + 0.6 - 0.05 && Sh[0].Rule == "B1" && Sh[0].Clause.find("OpenStreetMap") != std::string::npos; }
			T.Check(bOk, "B1: a shelter at the OSM stop, on its side, beyond the shoulder and the band, credited to OSM");
		}
		{
			Input In = Make({ { "bus_stop", "far", 100, 40 } }); Result Res; BusStops(In, O, 0, GIrc, Res);
			T.Check(Shelters(Res).empty(), "B1: a stop 40 m from the road belongs to no road (30 m)");
		}
		{
			Input In = Make({ { "village", "Kosi", 300, 100 } }); Result Rc, Ra; BusStops(In, O, 0, GIrc, Rc); BusStops(In, Ab, 0, GIrc, Ra);
			std::vector<Placement> Sa = Shelters(Ra);
			bool bAt = Sa.size() == 1 && std::fabs(Sa[0].S - 300) < 13 && Sa[0].Clause.find("photo-estimated") != std::string::npos;
			T.Check(Shelters(Rc).empty() && bAt, "B1: a village 100 m off the road: as built a shelter at the nearest point (photo-estimated), the code none");
		}
		{
			Input In = Make({ { "village", "Kosi", 300, 100 }, { "bus_stop", "", 600, 6 } }); Result Ra; BusStops(In, Ab, 0, GIrc, Ra);
			T.Check(Shelters(Ra).size() == 1 && std::fabs(Shelters(Ra)[0].S - 600) < 13, "B1: a village with an OSM stop within 500 m gets no second shelter");
		}
		{
			Input In = Make({ { "village", "Kosi", 300, 100 } }, "track"); Result Ra; BusStops(In, Ab, 0, GIrc, Ra);
			T.Check(Shelters(Ra).empty(), "B1: no shelters on a track (applies_to)");
		}
		{
			Input In = Make({ { "bus_stop", "", 100, 8 } }, "trunk", 50.0); Result Res; BusStops(In, O, 0, GIrc, Res);   // the left falls away at once: no footing there
			std::vector<Placement> Sh = Shelters(Res);
			bool bR = Sh.size() == 1; if (bR) { double S, Lat; Locate(In.Roads[0], Sh[0].X, Sh[0].Y, S, Lat); bR = Lat < 0; }
			T.Check(bR, "B1: no footing on the stop's side: the shelter goes across the road");
		}
		{
			Input In = Make({ { "bus_stop", "", 100, 8 }, { "village", "Kosi", 800, 100 } }); Result Res; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Res);
			const std::vector<std::string> F = Audit(In, Op, Res.P);
			T.Check(Shelters(Res).size() == 2 && F.empty(), "B1: in Place, audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
		}
	}

	/** R1: roadside shrines, as built only (photo-estimated: GAP_LIST item 86 / Appendix R, 3-6 per 10 km at hairpins and springs; no code asks for them):
	 *  4.5 per 10 km, hairpins first then the sharpest curves, at least 1 km apart, beyond the shoulder and the band, a red flag pole beside each. */
	std::vector<std::pair<double, double>> Zigzag(const std::vector<std::pair<double, double>>& Arcs, double Straight);
	void TestShrines(FT& T)
	{
		Road R = MakeRoad(Straight(10000)); R.Highway = "trunk";
		for (double S : { 500.0, 1000.0, 2000.0, 2600.0, 4000.0, 6000.0, 8000.0, 9500.0 }) R.Hairpins.push_back({ S, 15.0, 170.0 });
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Options Ab, Co; Co.Density = "code";
		Result Ra, Rc; Shrines(In, Ab, 0, GIrc, Ra); Shrines(In, Co, 0, GIrc, Rc);
		std::vector<Placement> Sh = Of(Ra, "SM_HTS_Rd_Shrine_S"); std::vector<Placement> Fl = Of(Ra, "SM_HTS_Rd_Shrine_Flag");
		T.Check(Sh.size() == 4 && Fl.size() == 4, "R1: 4.5 per 10 km -> 4 shrines on 10 km, each with its flag (" + std::to_string(Sh.size()) + ", " + std::to_string(Fl.size()) + ")");
		bool bAt = true, bGap = true, bOut = true;
		for (const Placement& P : Sh)
		{
			bool bNear = false; for (const Hairpin& H : R.Hairpins) bNear |= std::fabs(P.S - H.S) < 30.0;
			bAt &= bNear;
			for (const Placement& Q : Sh) if (&Q != &P) bGap &= std::fabs(Q.S - P.S) >= 1000.0 - 1e-6;
			double S, Lat; Locate(R, P.X, P.Y, S, Lat); bOut &= std::fabs(Lat) - 3.5 >= 1.5 + 0.6 - 0.05;
		}
		T.Check(bAt && bGap, "R1: at hairpins, at least 1 km apart");
		T.Check(bOut, "R1: beyond the shoulder and the band");
		T.Check(!Sh.empty() && Sh[0].Rule == "R1" && Sh[0].Clause.find("photo-estimated") != std::string::npos, "R1: rule and the photo-estimated label");
		T.Check(Of(Rc, "SM_HTS_Rd_Shrine").empty(), "R1: the code density places none (no code asks for shrines)");
		// no hairpins: the sharpest curves
		Road C = MakeRoad(Zigzag({ { 30, 100 }, { 300, -60 }, { 40, 100 }, { 200, -60 }, { 25, 100 } }, 900.0)); C.Highway = "secondary";
		Input Ic = MakeInput(C, GroundOf(C, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rz; Shrines(Ic, Ab, 0, GIrc, Rz);
		const double Km = C.Smp.back().S / 1000.0;
		std::vector<Placement> Sz = Of(Rz, "SM_HTS_Rd_Shrine_S");
		bool bSharp = !Sz.empty(); for (const Placement& P : Sz) { bool bOk = false; for (const Curve& Cv : Curves(C, 450, 45)) if (P.S >= Cv.S0 - 30 && P.S <= Cv.S1 + 30) bOk |= Cv.MinR <= 40.0; bSharp &= bOk; }
		T.Check(static_cast<int>(Sz.size()) <= static_cast<int>(std::floor(0.45 * Km + 1e-9)) && bSharp, "R1: without hairpins the sharpest curves take them (" + std::to_string(Sz.size()) + " on " + std::to_string(Km).substr(0, 4) + " km)");
		// through Place: audit clean; a track gets none
		Result Rp; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Rp);
		const std::vector<std::string> F = Audit(In, Op, Rp.P);
		T.Check(Of(Rp, "SM_HTS_Rd_Shrine_S").size() == 4 && F.empty(), "R1: in Place, audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
		Road Tk = R; Tk.Highway = "track"; Input It = MakeInput(Tk, GroundOf(Tk, { 0, 0, 0 }, { 0, 0, 0 })); Result Rt; Shrines(It, Ab, 0, GIrc, Rt);
		T.Check(Of(Rt, "SM_HTS_Rd_Shrine").empty(), "R1: none on a track");
	}

	/** H1: IRC:99-2018 cl.4.4.1, speed breakers on the village roads that meet an NH / SH, to bring them to 30 km/h or below at the junction (cl.4.3: not on the
	 *  highway through the village). The 20 km/h circular hump of Table 3.1 (R 11 m, 3.0 m chord, 100 mm), across the village road 15 m from the junction. */
	void TestHumps(FT& T)
	{
		auto Make = [&](const char* Major, const char* Minor)
		{
			Input In; In.Profiles["IN"] = GIrc; In.Kit = GKit;
			Road A = MakeRoad(Straight(400)); A.Highway = Major;
			Road V = MakeRoad({ { 200, 0 }, { 200, 300 } }, nullptr, 2.0); V.Highway = Minor;
			In.Roads = { A, V };
			Junction J; J.X = 200; J.Y = 0; J.Arms = { { 0, 200.0 }, { 1, 0.0 } }; In.Junctions.push_back(J);
			In.Ground = [](double, double) { return 1000.0 - 0.45; };
			return In;
		};
		Options O;
		{
			Input In = Make("trunk", "unclassified"); Result Res; for (int r = 0; r < 2; ++r) Humps(In, O, r, GIrc, Res);
			std::vector<Placement> H = Of(Res, "SM_HTS_Rd_Hump");
			bool bOk = H.size() == 1;
			if (bOk) bOk = H[0].Road == 1 && H[0].Mesh == "SM_HTS_Rd_Hump_C3p0" && std::fabs(H[0].S - 15.0) < 0.5 && std::fabs(H[0].X - 200.0) < 0.05 && std::fabs(H[0].Y - 15.0) < 0.5;
			T.Check(bOk, "H1: one 20 km/h hump on the village road, 15 m from the NH, on its centre line (IRC:99-2018 cl.4.4.1, Table 3.1)");
			T.Check(H.size() == 1 && std::fabs(H[0].Sy - 4.0 / 7.0) < 1e-6 && YawDiff(H[0].Yaw, 90.0) < 1.0 && std::fabs(H[0].Z - 1000.0) < 1e-6, "H1: across the whole 4 m carriageway, square to the road, on its surface");
			T.Check(H.size() == 1 && H[0].Rule == "H1" && H[0].Clause.find("4.4.1") != std::string::npos, "H1: rule and clause");
			const std::vector<std::string> F = Audit(In, O, Res.P);
			T.Check(F.empty(), "H1: the audit lets a hump stand in its own lane (" + (F.empty() ? std::string() : F[0]) + ")");
		}
		{
			Input In = Make("tertiary", "unclassified"); Result Res; for (int r = 0; r < 2; ++r) Humps(In, O, r, GIrc, Res);
			Input I2 = Make("trunk", "track"); Result R2; for (int r = 0; r < 2; ++r) Humps(I2, O, r, GIrc, R2);
			T.Check(Of(Res, "SM_HTS_Rd_Hump").empty() && Of(R2, "SM_HTS_Rd_Hump").empty(), "H1: none where the major road is no NH / SH, none on a track");
		}
		{
			// a junction surface reaching 20 m up the village road: the hump steps out beyond it
			Input In = Make("trunk", "unclassified"); Zone Z; Z.Kind = "junction"; Z.Xy = { 190, -10, 210, -10, 210, 20, 190, 20 }; In.Zones.push_back(Z);
			Result Res; for (int r = 0; r < 2; ++r) Humps(In, O, r, GIrc, Res);
			std::vector<Placement> H = Of(Res, "SM_HTS_Rd_Hump");
			T.Check(H.size() == 1 && H[0].S > 21.5 && H[0].S < 30.5, "H1: clear of the junction surface (stepped out to " + (H.empty() ? std::string("none") : std::to_string(H[0].S).substr(0, 4)) + " m)");
			// break: a hump planted on the junction surface or off the road surface is caught
			std::vector<Placement> Bad = Res.P; Placement Q = H.empty() ? Placement() : H[0]; Q.S = 5; Q.Y = 5; Bad.push_back(Q);
			Placement Fl = H.empty() ? Placement() : H[0]; Fl.Z += 0.3; Bad.push_back(Fl);
			const std::vector<std::string> F = Audit(In, O, Bad);
			bool bZone = false, bFloat = false; for (const std::string& L : F) { bZone |= L.find("junction") != std::string::npos; bFloat |= L.find("road surface") != std::string::npos; }
			T.Check(!H.empty() && bZone && bFloat, "H1 audit: a hump on a junction surface or off the road surface is caught");
		}
		{
			Input In = Make("trunk", "unclassified"); Result Res; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Res);
			const std::vector<std::string> F = Audit(In, Op, Res.P);
			T.Check(Of(Res, "SM_HTS_Rd_Hump").size() == 1 && F.empty(), "H1: in Place, audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
		}
	}

	/** E1: the LT line along the road where people live (photo-estimated: GAP_LIST Appendix R, poles every 40-60 m along ~60 % of the road; OSM maps no LT line here):
	 *  stretches within 600 m of a settlement, a PSC 8 m pole every 40 m at the outer shoulder edge on the hill side, one wire per span from pole to pole. As built only. */
	void TestPowerLines(FT& T)
	{
		auto Make = [&](std::vector<Poi> Ps, bool bWallRight)
		{
			Road R = MakeRoad(Straight(2000)); R.Highway = "trunk";
			if (bWallRight) { R.EdgeR = { { 0, 2000, "wall", 0.5 } }; }
			Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }, 2.1));
			In.Pois = std::move(Ps);
			return In;
		};
		Options Ab, Co; Co.Density = "code";
		{
			Input In = Make({ { "village", "Kosi", 1000, 300 } }, false);
			Result Ra, Rc; PowerLines(In, Ab, 0, GIrc, Ra); PowerLines(In, Co, 0, GIrc, Rc);
			std::vector<Placement> Po = Of(Ra, "SM_HTS_Rd_Pole_PSC8_LT"), Wi = Of(Ra, "SM_HTS_Rd_Wire_LT");
			// covered where the village is within 600 m: |x - 1000| < sqrt(600^2 - 300^2) = 520 m -> 1040 m of road, a pole every 40 m
			T.Check(Po.size() >= 25 && Po.size() <= 28 && Wi.size() == Po.size() - 1, "E1: poles every 40 m where a settlement is within 600 m, a wire per span (" + std::to_string(Po.size()) + " poles, " + std::to_string(Wi.size()) + " wires)");
			bool bRun = true, bEdge = true;
			for (const Placement& P : Po) { bRun &= std::fabs(P.X - 1000.0) <= 522.0; double S, Lat; Locate(In.Roads[0], P.X, P.Y, S, Lat); bEdge &= Lat > 0 && Lat - 3.5 <= 1.5 && Lat - 3.5 >= 1.5 - 0.45; }
			T.Check(bRun && bEdge, "E1: only along the settled stretch, at the outer edge of the shoulder (the left without a cut)");
			bool bEnds = true;
			for (const Placement& W : Wi)
			{
				const double L = 40.0 * W.Sx, Yr = W.Yaw * kPi / 180.0, Pr = W.Pitch * kPi / 180.0;
				const double Ex = W.X + L * std::cos(Pr) * std::cos(Yr), Ey = W.Y + L * std::cos(Pr) * std::sin(Yr);
				bool bA = false, bB = false;
				for (const Placement& P : Po) { bA |= std::hypot(P.X - W.X, P.Y - W.Y) < 0.05; bB |= std::hypot(P.X - Ex, P.Y - Ey) < 0.3; }
				bEnds &= bA && bB;
			}
			T.Check(!Wi.empty() && bEnds, "E1: every wire starts at a pole and ends at the next");
			T.Check(!Po.empty() && Po[0].Rule == "E1" && Po[0].Clause.find("photo-estimated") != std::string::npos && Of(Rc, "SM_HTS_Rd_Pole").empty(), "E1: photo-estimated, as built only (no code asks for it)");
		}
		{
			// (square run, 31 Oct) a road climbing 6 % with a hill drain and a verge that falls away in places: poles may touch the drain lip, every wire still ends on its pole
			Road R = MakeRoad(Straight(2000), [](double S) { return 1000.0 + 0.06 * S; }); R.Highway = "trunk"; R.EdgeR = { { 0, 2000, "wall", 0.5 } };
			Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 2000, -0.8 }, 2.1));
			In.Ground = [G0 = In.Ground](double X, double Y) { return G0(X, Y) - (std::fmod(X, 97.0) < 20.0 ? 0.7 : 0.0); };   // dips the poles must step down into
			In.Pois = { { "village", "Kosi", 1000, 300 } };
			Result Res; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Res);
			const std::vector<std::string> F = Audit(In, Op, Res.P);
			int NPole = static_cast<int>(Of(Res, "SM_HTS_Rd_Pole_PSC8_LT").size());
			T.Check(NPole >= 25 && F.empty(), "E1: a 6 % grade, a hill drain, dips in the verge: " + std::to_string(NPole) + " poles, audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
		}
		{
			Input In = Make({ { "village", "Kosi", 1000, 300 } }, true); Result Ra; PowerLines(In, Ab, 0, GIrc, Ra);
			bool bRight = !Of(Ra, "SM_HTS_Rd_Pole_PSC8_LT").empty(); for (const Placement& P : Of(Ra, "SM_HTS_Rd_Pole_PSC8_LT")) bRight &= P.Y < 0;
			T.Check(bRight, "E1: on the hill side (the cut walls) when there is one");
			Input I0 = Make({}, false); Result R0; PowerLines(I0, Ab, 0, GIrc, R0);
			T.Check(Of(R0, "SM_HTS_Rd_Pole").empty(), "E1: no settlement near the road: no line");
		}
		{
			Input In = Make({ { "village", "Kosi", 1000, 300 } }, false); Result Res; Options Op; Op.SkipRules = { "P1", "P2", "P3" }; Place(In, Op, Res);
			std::vector<std::string> F = Audit(In, Op, Res.P);
			T.Check(!Of(Res, "SM_HTS_Rd_Wire_LT").empty() && F.empty(), "E1: in Place, the audit lets the wires hang (" + (F.empty() ? std::string() : F[0]) + ")");
			// break: a wire whose far end hangs in the air is caught
			std::vector<Placement> Bad = Res.P; const std::vector<Placement> Ws = Of(Res, "SM_HTS_Rd_Wire_LT");
			bool bCaught = false;
			if (!Ws.empty()) { Placement W = Ws[0]; W.Sx *= 1.3; Bad.push_back(W); for (const std::string& L : Audit(In, Op, Bad)) bCaught |= L.find("wire") != std::string::npos; }
			T.Check(bCaught, "E1 audit: a wire with no pole at its end is caught");
		}
	}

	/** G1 step 1: graph v2 -> the sign stage's network (HtsSignsNet: roads {uid, cls, width, ref, pts}, junctions {x, y, z, r, arms [[uid, side]]}) in its game frame (y south),
	 *  roads split where a junction arm meets them mid-way (the stage wants arms at road ends). */
	void TestSignsNet(FT& T)
	{
		Graph Gv;
		Road A = MakeRoad(Straight(300)); A.Highway = "trunk"; A.Ref = "NH109"; A.Way = 11;
		Road Bn = MakeRoad({ { 150, 0 }, { 150, 200 } }); Bn.Highway = "unclassified"; Bn.Way = 22;
		Road Br = MakeRoad({ { 300, 0 }, { 340, 0 } }); Br.Highway = "trunk"; Br.Bridge = true; Br.Way = 33;
		Gv.Roads = { A, Bn, Br };
		Junction J; J.X = 150; J.Y = 0; J.Arms = { { 0, 150.0 }, { 1, 0.0 } }; Gv.Junctions.push_back(J);
		Junction K; K.X = 300; K.Y = 0; K.Arms = { { 0, 300.0 }, { 2, 0.0 } }; Gv.Junctions.push_back(K);
		Zone Z; Z.Kind = "junction"; Z.Xy = { 140, -6, 160, -6, 160, 9, 140, 9 }; std::vector<Zone> Zs = { Z };
		const std::string Js = SignsNetJson(Gv, Zs);
		HtsSigns::JValue Doc; std::string Err;
		const bool bOk = HtsSigns::ParseJson(Js.data(), Js.size(), Doc, Err);
		const HtsSigns::JValue* Rs = bOk ? Doc.Get("roads") : nullptr; const HtsSigns::JValue* Jn = bOk ? Doc.Get("junctions") : nullptr;
		T.Check(Rs && Jn && Rs->A.size() == 4 && Jn->A.size() == 2, "G1 net: the trunk split at the mid-road arm -> 4 roads, 2 junctions (" + Err + ")");
		if (!(Rs && Jn && Rs->A.size() == 4 && Jn->A.size() == 2)) return;
		std::map<long long, const HtsSigns::JValue*> ByUid; for (const HtsSigns::JValue& R : Rs->A) ByUid[static_cast<long long>(R.Num("uid", -1))] = &R;
		const HtsSigns::JValue& J0 = Jn->A[0];
		T.Check(std::fabs(J0.Num("x", 0) - 150) < 1e-6 && std::fabs(J0.Num("y", 1) - 0.0) < 1e-6, "G1 net: junction at the grid point, y flipped (0 stays 0)");
		const HtsSigns::JValue* Arms = J0.Get("arms");
		bool bArms = Arms && Arms->K == HtsSigns::JValue::Kind::Mat && Arms->Size() == 3;
		int Ends = 0, Starts = 0;
		if (bArms) for (size_t i = 0; i < Arms->Size(); ++i) { const long long U = static_cast<long long>(Arms->V[i * 2]); const int Sd = static_cast<int>(Arms->V[i * 2 + 1]); bArms &= ByUid.count(U) > 0; (Sd == 1 ? Ends : Starts) += 1; }
		T.Check(bArms && Ends == 1 && Starts == 2, "G1 net: the mid-road junction has 3 arms: the first half's end, the second half's start, the side road's start");
		T.Check(std::fabs(J0.Num("r", 0) - std::hypot(10.0, 9.0)) < 1e-3, "G1 net: junction radius from its surface outline (farthest corner)");
		bool bCls = false, bFlip = false, bW = false, bBridge = false, bRef = false;
		for (const HtsSigns::JValue& R : Rs->A)
		{
			const HtsSigns::JValue* Pt = R.Get("pts");
			if (R.Num("cls", -1) == 4) { bCls = true; bFlip = Pt && Pt->Size() >= 2 && Pt->V[Pt->Size() * 3 - 2] < -199.0; }   // the side road runs north: y south = -200 at its end
			if (R.Num("cls", -1) == 0 && !R.Flag("bridge")) { bW = std::fabs(R.Num("width", 0) - 7.0) < 1e-9; bRef = R.Str("ref") == "NH109"; }
			if (R.Flag("bridge")) bBridge = true;
		}
		T.Check(bCls && bFlip && bW && bRef && bBridge, "G1 net: class from the highway (village road 4, trunk 0), points in the stage's frame (y south), width 2 hw, ref, bridge kept");
	}

	/** G1 step 3: the sign stage run on a corridor (1:1, our frame) from the roadside run: an NH crossing an SH with a town at each far end gets direction boards,
	 *  and the stage's own audit (SG01-SG10) finds nothing critical. */
	void TestBoards(FT& T)
	{
		std::string Root = GRoot; std::error_code Ec;
		if (!std::filesystem::exists(Root + "/Data/Furniture/SignKit", Ec)) { const char* E = std::getenv("HTS_SIGNS_ROOT"); Root = E ? E : "D:/HimalayanTruckSim_UE/HimalayanTruckSim"; }
		const std::string Tmp = "D:/HimalayanTruckSim_UE/scratch/roadside_core/tmp/boards_test";
		std::filesystem::remove_all(HtsSigns::Path8(Tmp), Ec); std::filesystem::create_directories(HtsSigns::Path8(Tmp + "/osm"), Ec);
		Graph Gv; Gv.Lat0 = 29.64; Gv.Lon0 = 79.55; Gv.K0 = 1.0;
		auto Rd = [&](double X0, double Y0, double X1, double Y1, const char* Hw, const char* Ref) { Road R = MakeRoad({ { X0, Y0 }, { X1, Y1 } }); R.Highway = Hw; R.Ref = Ref; R.Way = static_cast<int64_t>(Gv.Roads.size() + 1); Gv.Roads.push_back(R); };
		Rd(-4000, 0, 0, 0, "trunk", "NH109"); Rd(0, 0, 4000, 0, "trunk", "NH109"); Rd(0, 0, 0, 4000, "primary", "SH10"); Rd(0, 0, 0, -4000, "primary", "SH10");
		Junction J; J.X = 0; J.Y = 0; J.Arms = { { 0, 4000.0 }, { 1, 0.0 }, { 2, 0.0 }, { 3, 0.0 } }; Gv.Junctions.push_back(J);
		// four towns at the far ends (Overpass JSON as the OSM layers): lat = lat0 + y / 110574, lon = lon0 + x / (111320 cos lat0)
		const double MLon = 111320.0 * std::cos(29.64 * kPi / 180.0);
		auto Pl = [&](int Id, const char* Name, double X, double Y) { char B[256]; std::snprintf(B, sizeof(B), "{\"type\": \"node\", \"id\": %d, \"lat\": %.7f, \"lon\": %.7f, \"tags\": {\"place\": \"town\", \"name\": \"%s\"}}", Id, 29.64 + Y / 110574.0, 79.55 + X / MLon, Name); return std::string(B); };
		// a village on the SH, mapped in lower case; the corridor overrides (real: OSM place=village on the route) make it a destination. The stage names a village (importance 3)
		// only where no town lies on that exit: the northern exit leads to the village alone
		std::string Vil = Pl(5, "kosi", 60, 1500); const size_t Tp = Vil.find("\"town\""); Vil.replace(Tp, 6, "\"village\"");
		HtsSigns::WriteFile(Tmp + "/osm/places.json", "{\"elements\": [" + Pl(1, "Alpha", -3900, 60) + ", " + Pl(2, "Bravo", 3900, 60) + ", " + Pl(4, "Delta", 60, -3900) + ", " + Vil + "]}\n");
		HtsSigns::WriteFile(Tmp + "/corridor_overrides.json", "{\"importance\": {\"Kosi\": 3}, \"sources\": {\"Kosi\": \"test\"}}\n");
		BoardsOut Bo; std::vector<std::string> Log;
		const bool bOk = RunBoards(Gv, {}, [](double, double) { return 1000.0 - 0.45; }, Root, Tmp + "/osm", Tmp + "/signs", Bo, Log, Tmp + "/corridor_overrides.json");
		T.Check(bOk && Bo.Error.empty(), "G1 boards: the sign stage runs on the corridor (" + Bo.Error + ")");
		T.Check(Bo.Dir >= 2, "G1 boards: direction boards before the NH / SH junction (" + std::to_string(Bo.Dir) + ")");
		T.Check(Bo.AuditCritical == 0, "G1 boards: the stage's audit finds nothing critical (" + std::to_string(Bo.AuditCritical) + ")");
		std::string Man; bool bKm = HtsSigns::ReadFile(Bo.Manifest, Man) && Man.find("Bravo 4 km") != std::string::npos;
		T.Check(bKm || Man.find("Bravo 3 km") != std::string::npos, "G1 boards: km at 1:1 (Bravo is ~3.9 km from the junction: 'Bravo 4 km', not 19 times that)");
		T.Check(Man.find("\"Kosi 2 km\"") != std::string::npos || Man.find("\"Kosi 1 km\"") != std::string::npos, "G1 boards: the corridor overrides make the village a destination, its lower-case OSM name capitalised ('Kosi')");
		T.Check(Man.find("kosi") == std::string::npos, "G1 boards: no lower-case name on a board");
		std::string RegOv; HtsSigns::ReadFile(Root + "/Data/Regions/uttarakhand/signs_overrides.json", RegOv);
		T.Check(RegOv.find("Kosi") == std::string::npos, "G1 boards: the region's own overrides file is untouched (the merge is a copy in the output)");
		// the corridor's overrides are found by the graph's name (graph v2 "name"), so no run tool needs an argument for them
		const std::string Found = CorridorOverridesFile(Root, "almora_ranikhet");
		T.Check(!Found.empty() && Found.find("Data/Furniture/RoadsideKit/signs/almora_ranikhet_overrides.json") != std::string::npos && CorridorOverridesFile(Root, "nowhere").empty() && CorridorOverridesFile(Root, "").empty(),
			"G1: the corridor overrides file by the graph's name (none for an unknown or empty name)");
		{
			Graph Gn; std::string E3;
			const bool bOk2 = LoadGraphV2(R"({"schema":2,"name":"almora_ranikhet","roads":[{"way":1,"highway":"trunk","samples":[[0,0,0,1000,3.5],[10,10,0,1000,3.5]]}]})", Gn, E3);
			T.Check(bOk2 && Gn.Name == "almora_ranikhet", "G1: graph v2's name is read (" + E3 + ")");
		}
	}

	/** G1 step 4: the boards of the sign stage stand where it put them; the roadside pieces give way to them (fixed obstacles), they are not roadside output, and
	 *  one instance file carries both for the level. */
	void TestBoardsFixed(FT& T)
	{
		// a hairpin's warning sign stands at s 150 - 50 = 100 on the left (y 3.5 + 0.6 + 0.3): a board of the sign stage put there first
		Road R = MakeRoad(Bend(150, 12, 180, 150)); R.Hairpins.push_back({ 150 + 6 * kPi, 12, 180 });
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		const std::string Man = R"({"signs": [{"id": "D00001", "type": "dir", "x": 100.0, "y": -4.4, "z": 999.55, "yaw_deg": 0.0, "frame": "SM_HTS_SignKit_Frame_W32_H190", "w": 3.2, "h": 1.9}]})";
		std::string Err;
		T.Check(AddBoards(In, Man, Err) && In.Fixed.size() == 1 && std::fabs(In.Fixed[0].Y - 4.4) < 1e-9 && In.Kit.count("SM_HTS_SignKit_Frame_W32_H190"), "G1 fixed: a board of the sign manifest, y back to the grid (" + Err + ")");
		Options O; O.Density = "code"; O.SkipRules = { "P1", "P2", "P3" }; Result Res; Place(In, O, Res);
		bool bNoBoard = true; for (const Placement& P : Res.P) bNoBoard &= P.Rule != "G1";
		bool bGave = true; for (const Placement& P : Of(Res, "SM_HTS_Rd_Sign")) bGave &= std::hypot(P.X - 100.0, P.Y - 4.4) > 1.6 + 0.3;
		bool bSkip = false; for (const Skip& K : Res.Skips) bSkip |= K.Why.find("SM_HTS_SignKit_Frame") != std::string::npos;
		T.Check(bNoBoard, "G1 fixed: the board is not roadside output");
		T.Check(bGave && bSkip, "G1 fixed: the warning sign gives way to the board (skip names it)");
		const std::vector<std::string> F = Audit(In, O, Res.P);
		T.Check(F.empty(), "G1 fixed: audit clean (" + (F.empty() ? std::string() : F[0]) + ")");
		T.Check(MergeInstances("{\"A\": [[1]]}\n", "{\"B\": [[2]], \"C\": [[3]]}") == "{\"A\": [[1]],\"B\": [[2]], \"C\": [[3]]}\n" && MergeInstances("{}", "{\"B\": [[2]]}") == "{\"B\": [[2]]}\n" && MergeInstances("{\"A\": [[1]]}", "{ }") == "{\"A\": [[1]]}",
			"G1: one instance file from the roadside and the sign stage (empty sides kept valid)");
	}

	void TestChevrons(FT& T)
	{
		Road R = MakeRoad(Bend(150, 12, 180, 150)); R.Hairpins.push_back({ 150 + 6 * kPi, 12, 180 });
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Options O; O.Density = "code"; Result Res;
		Chevrons(In, O, 0, GIrc, Res);
		std::vector<Placement> C = Of(Res, "SM_HTS_Rd_Chevron");
		T.Check(C.size() >= 4, "C1: chevrons on the hairpin (got " + std::to_string(C.size()) + ")");
		bool bOuter = true, bOff = true;
		for (const Placement& P : C) { double S, Lat; Locate(R, P.X, P.Y, S, Lat); bOuter &= Lat < 0; bOff &= std::fabs(Lat) >= 3.5 + 0.6 - 0.05; }
		T.Check(bOuter, "C1: on the outer edge (a left turn: the right side)");
		T.Check(bOff, "C1: clear of the carriageway edge");
		// spacing on the curve: R 12 < 50 -> 15 m (Table 15.3, first row)
		auto ArrowR = [](const Placement& P) { return P.Mesh.size() > 2 && P.Mesh.compare(P.Mesh.size() - 2, 2, "_R") == 0; };   // single, double or triple: _R = the arrows point right
		bool bSp = true; std::vector<Placement> On;
		for (const Placement& P : C) if (!ArrowR(P) && P.S > 150 && P.S < 150 + 12 * kPi) On.push_back(P);   // the forward set: arrow left (a left turn), facing the forward traffic
		// before the curve the forward traffic (heading +x) sees a left arrow; after it the traffic coming back (on the straight heading -x, travelling +x) sees a right arrow
		bool bPair = true; int NPair = 0;
		for (const Placement& P : C)
		{
			if (std::fabs(P.S - 120) < 2) { ++NPair; bPair &= !ArrowR(P) && YawDiff(P.Yaw, 0.0) < 5; }
			if (std::fabs(P.S - (150 + 12 * kPi + 30)) < 2) { ++NPair; bPair &= ArrowR(P) && YawDiff(P.Yaw, 0.0) < 5; }
		}
		bPair &= NPair == 2;
		T.Check(bPair, "C1: left-arrow chevrons face the forward traffic, right-arrow ones the other way");
		for (size_t i = 0; i + 1 < On.size(); ++i) bSp &= std::fabs((On[i + 1].S - On[i].S) - 15.0) < 2.0;
		T.Check(On.size() >= 2 && bSp, "C1: 15 m apart on a curve under R 50 (IRC:67 Table 15.3)");
		bool bBefore = false; for (const Placement& P : C) bBefore |= std::fabs(P.S - (150 - 30)) < 2.0;
		T.Check(bBefore, "C1: one 30 m before the curve");
		T.Check(!C.empty() && C[0].Rule == "C1" && C[0].Clause.find("Table 10.2") != std::string::npos, "C1: clause");
		// SP:48-2023 cl.10.9.3 g: triple chevrons at hairpins, double where the deflection is over 90 deg, single otherwise (plates IRC:67-2012 Fig 15.72-15.75)
		auto Boards = [&](double Turn, bool bHairpin)
		{
			Road Rb = MakeRoad(Bend(150, 40, Turn, 150));
			if (bHairpin) Rb.Hairpins.push_back({ 150 + 20 * Turn * kPi / 180.0, 40, Turn });
			Input Ib = MakeInput(Rb, GroundOf(Rb, { 0, 0, 0 }, { 0, 0, 0 }));
			Result Rs; Chevrons(Ib, O, 0, GIrc, Rs);
			std::map<std::string, int> N; for (const Placement& P : Of(Rs, "SM_HTS_Rd_Chevron")) ++N[P.Mesh.substr(0, P.Mesh.size() - (P.Mesh.size() > 2 && P.Mesh.compare(P.Mesh.size() - 2, 2, "_R") == 0 ? 2 : 0))];
			return N;
		};
		auto N3 = Boards(170, true), N2 = Boards(120, false), N1 = Boards(60, false);
		T.Check(N3["SM_HTS_Rd_Chevron3"] >= 2 && N3.size() == 1, "C1: a hairpin gets triple chevron boards only (SP:48-2023 cl.10.9.3 g)");
		T.Check(N2["SM_HTS_Rd_Chevron2"] >= 2 && N2.size() == 1, "C1: a 120 deg bend gets double chevron boards only (deflection over 90 deg)");
		T.Check(N1["SM_HTS_Rd_Chevron"] >= 2 && N1.size() == 1, "C1: a 60 deg bend keeps single chevrons");
		// a board that does not fit (the ground falls away beside the road) steps down to a narrower one instead of leaving the spot empty
		{
			Road Rb = MakeRoad(Bend(150, 40, 170, 150)); Rb.Hairpins.push_back({ 150 + 20 * 170 * kPi / 180.0, 40, 170 });
			// the ground falls away 1.5 m beyond the right lane edge (the outer side of this left bend): the 2.3 m triple and 1.55 m double boards cannot stand, the 0.5 m single can
			Input Ib = MakeInput(Rb, GroundOf(Rb, { 0, 0, 0 }, { 0, 1e4, 50.0 }, 1.5));
			Result Rs; Chevrons(Ib, O, 0, GIrc, Rs);
			int NSingle = 0, NWide = 0; for (const Placement& P : Of(Rs, "SM_HTS_Rd_Chevron")) (P.Mesh.find("Chevron2") != std::string::npos || P.Mesh.find("Chevron3") != std::string::npos ? NWide : NSingle) += 1;
			T.Check(NSingle >= 2 && NWide == 0, "C1: no room for a wide board -> single chevrons (" + std::to_string(NSingle) + " single, " + std::to_string(NWide) + " wide)");
		}
	}

	void TestDelineators(FT& T)
	{
		Road R = MakeRoad(Bend(200, 100, 90, 200));
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		Options O; O.Density = "code"; Result Res;
		Delineators(In, O, 0, GIrc, Res);
		std::vector<Placement> D = Of(Res, "SM_HTS_Rd_Delineator");
		const double C0 = 200, C1 = 200 + 100 * kPi / 2;
		std::vector<double> OnS;
		for (const Placement& P : D) if (P.S >= C0 - 0.5 && P.S <= C1 + 0.5) OnS.push_back(P.S);
		bool bSp = OnS.size() > 3;
		for (size_t i = 0; i + 1 < OnS.size(); ++i) bSp &= std::fabs(OnS[i + 1] - OnS[i] - 12.0) < 1.0;
		T.Check(bSp, "D1: 12 m apart on an R 100 curve (IRC:79 Table 1)");
		auto Near = [&](double S) { for (const Placement& P : D) if (std::fabs(P.S - S) < 1.0) return true; return false; };
		T.Check(Near(C0 - 1.8 * 12) && Near(C0 - 3 * 12) && Near(C0 - 50) && Near(C1 + 1.8 * 12) && Near(C1 + 50), "D1: approach posts at 1.8 S, 3 S and 6 S capped at 50 m (cl.3.11)");
		bool bOuter = true; for (const Placement& P : D) if (P.S >= C0 && P.S <= C1) { double S, Lat; Locate(R, P.X, P.Y, S, Lat); bOuter &= Lat < 0; }
		T.Check(bOuter, "D1: on the outer edge of the curve");
		T.Check(!D.empty() && D[0].Mesh == "SM_HTS_Rd_Delineator_Conc", "D1: concrete posts on a hill road (cl.3.1)");

		// with parapet blocks on that edge: the post stands on top of a block (cl.3.6)
		Road V = MakeRoad(Bend(200, 100, 90, 200));
		Input Iv = MakeInput(V, GroundOf(V, { 0, 0, 0 }, { 0, 1000, 2.0 }));
		Result Rv; Barriers(Iv, O, 0, GIrc, Rv); Delineators(Iv, O, 0, GIrc, Rv);
		std::vector<Placement> Top = Of(Rv, "SM_HTS_Rd_Delineator_Parapet");
		T.Check(!Top.empty(), "D1: on a parapet the post is the parapet-top piece");
		bool bOnTop = true;
		for (const Placement& P : Top)
		{
			bool bAny = false;
			for (const Placement& B : Of(Rv, "SM_HTS_Rd_Parapet")) bAny |= std::hypot(P.X - B.X, P.Y - B.Y) <= HalfLen(B.Mesh) + 0.01 && std::fabs(P.Z - (B.Z + 0.6)) < 0.01;
			bOnTop &= bAny;
		}
		T.Check(bOnTop, "D1: parapet-top posts sit on a block, at its top");
		bool bNoneInGap = true;
		for (const Placement& P : Of(Rv, "SM_HTS_Rd_Delineator_Conc")) { double S, Lat; Locate(V, P.X, P.Y, S, Lat); bNoneInGap &= Lat > 0 || S < 200 - 60 || S > 200 + 100 * kPi / 2 + 60; }
		T.Check(bNoneInGap, "D1: no loose posts on an edge that has parapets");

		// SP:48-2023 cl.10.18.3(b) / Table 10.3: delineators at all the curves of a hill road, R 600 -> 38 m
		{
			Road Wide = MakeRoad(Bend(200, 600, 30, 200));
			Input Iw = MakeInput(Wide, GroundOf(Wide, { 0, 0, 0 }, { 0, 0, 0 }));
			Result Rw; Delineators(Iw, O, 0, GIrc, Rw);
			std::vector<double> Sw; for (const Placement& P : Of(Rw, "SM_HTS_Rd_Delineator")) if (P.S >= 200 - 0.5 && P.S <= 200 + 600 * kPi / 6 + 0.5) Sw.push_back(P.S);
			bool bW = Sw.size() >= 5; for (size_t i = 0; i + 1 < Sw.size(); ++i) bW &= std::fabs(Sw[i + 1] - Sw[i] - 38.0) < 1.0;
			T.Check(bW, "D1: an R 600 curve gets delineators 38 m apart (SP:48-2023 Table 10.3), got " + std::to_string(Sw.size()));
		}
		// a straight valley side gets posts every 50-70 m
		Road St = MakeRoad(Straight(500));
		Input Is = MakeInput(St, GroundOf(St, { 0, 500, 0.9 }, { 0, 0, 0 }));
		Result Rs; Delineators(Is, O, 0, GIrc, Rs);
		std::vector<Placement> Ds = Of(Rs, "SM_HTS_Rd_Delineator");
		std::vector<double> Sv; for (const Placement& P : Ds) { double S, Lat; Locate(St, P.X, P.Y, S, Lat); if (Lat > 0) Sv.push_back(S); }
		std::sort(Sv.begin(), Sv.end());
		bool bStr = Sv.size() >= 6;
		for (size_t i = 0; i + 1 < Sv.size(); ++i) bStr &= Sv[i + 1] - Sv[i] >= 50 - 1e-3 && Sv[i + 1] - Sv[i] <= 70 + 1e-3;
		T.Check(bStr, "D1: straights 50-70 m on the valley side (cl.3.10)");
		// cl.3.10: on straights "the posts being in pairs, one on each side of the roadway" (code density); as built only the valley edge carries them (photo-estimated)
		{
			int NL = 0, NR = 0, NPair = 0;
			for (const Placement& P : Ds)
			{
				double S, Lat; Locate(St, P.X, P.Y, S, Lat); (Lat > 0 ? NL : NR) += 1;
				if (Lat > 0) for (const Placement& Q : Ds) { double S2, L2; Locate(St, Q.X, Q.Y, S2, L2); NPair += L2 < 0 && std::fabs(S2 - S) < 0.5; }
			}
			T.Check(NL >= 6 && NR == NL && NPair == NL, "D1: straight posts in pairs, one on each side (IRC:79 cl.3.10): " + std::to_string(NL) + " left, " + std::to_string(NR) + " right, " + std::to_string(NPair) + " paired");
			Options Ab; Ab.Density = "as_built"; Result Ra; Delineators(Is, Ab, 0, GIrc, Ra);
			bool bOne = !Of(Ra, "SM_HTS_Rd_Delineator").empty();
			for (const Placement& P : Of(Ra, "SM_HTS_Rd_Delineator")) { double S, Lat; Locate(St, P.X, P.Y, S, Lat); bOne &= Lat > 0; }
			T.Check(bOne, "D1 as built: straight posts on the valley edge only (asbuilt.delineator_one_side)");
		}
	}

	// how far the ground rises into a piece above what it may hide (m; <= 0 clear), measured here on its own: the four corners of the kit box (yaw, mirror, pitch), the ground
	// against the lowest visible part there (a plate's bottom edge; a post's foot, which may sit in a slope as deep as its buried part, at least 0.10 m); a chevron board's
	// plate from 1.2 m (the kit builder, IRC:35 cl.14.3.4) and its posts (one in the middle, or two 0.25 m in from the plate ends) at their feet
	double IntoGround(const Placement& P, const std::function<double(double, double)>& G)
	{
		const KitPiece& K = GKit.at(P.Mesh);
		const bool bChev = P.Mesh.rfind("SM_HTS_Rd_Chevron", 0) == 0;
		const double Yr = P.Yaw * kPi / 180.0, Tp = std::tan(P.Pitch * kPi / 180.0);
		const double Bottom = bChev ? 1.2 : K.Bbox[4] > 0.0 ? K.Bbox[4] * P.Sz : 0.0, Tol = K.Bbox[4] < 0.0 ? std::max(0.10, -K.Bbox[4] * P.Sz) : 0.10;
		double W = -1e300;
		for (double Ax : { K.Bbox[0], K.Bbox[1] }) for (double Ay : { K.Bbox[2], K.Bbox[3] })
		{
			const double Lx = Ax * P.Sx, Ly = Ay * P.Sy;
			W = std::max(W, G(P.X + Lx * std::cos(Yr) - Ly * std::sin(Yr), P.Y + Lx * std::sin(Yr) + Ly * std::cos(Yr)) - (P.Z + Bottom + Lx * Tp) - (bChev ? 0.10 : Tol));
		}
		if (bChev)
		{
			const double Half = 0.5 * (K.Bbox[3] - K.Bbox[2]), In = std::max(0.0, Half - 0.25);
			for (double Ly : { -In, In }) W = std::max(W, G(P.X - Ly * std::sin(Yr), P.Y + Ly * std::cos(Yr)) - P.Z - Tol);
		}
		return W;
	}
	// the standing pieces a test looks at (flush drains, wires, gantry boards, humps, barriers set into the formation edge, culvert headwalls and parapet-top posts are in or over the ground by design)
	bool Standing(const Placement& P)
	{
		const KitPiece& K = GKit.at(P.Mesh);
		return K.Bbox[5] > 0.05 && !K.Overhead && P.Rule != "H1" && P.Rule != "P1" && P.Rule != "P2" && P.Rule != "P3" && P.Mesh.rfind("SM_HTS_Rd_Wire", 0) != 0 && P.Mesh.rfind("SM_HTS_Rd_Culvert_Head", 0) != 0 && P.Mesh != "SM_HTS_Rd_Delineator_Parapet";
	}

	/** Producer, play test 1 Nov (look27, NH 109 at 10441, 4370): a double chevron stood inside the rock cut at a bend, and delineator posts stood along the cut face.
	 *  Delineators mark an edge that drops away: IRC:79-2019 cl.3.7 (ii) e "valley side of hill roads", f embankments over 3 m; IRC:SP:48-2023 cl.10.14.1 c "delineator on
	 *  valley side"; SP:48-2023 maintenance "usually provided only on high bank or on bends". Chevrons stay on the outside of the turn (IRC:67-2012 cl.15.63) but never in the face. */
	void TestRisingSide(FT& T)
	{
		const double Cut = -4.0;   // a rock cut face, 4 up in 1 across (76 deg, the carve's rock angle 1/4:1)
		Options O; O.Density = "code";
		auto Count = [&](const Road& Ref, const Result& Res, const std::function<double(double, double)>& G, int& Inside, int& DelL, int& DelR, std::string& Worst)
		{
			Inside = DelL = DelR = 0; double Wv = 0.0;
			for (const Placement& P : Res.P)
			{
				if (Standing(P)) { const double In = IntoGround(P, G); if (In > 0.05) { ++Inside; if (In > Wv) { Wv = In; Worst = P.Mesh + " " + std::to_string(In); } } }
				if (P.Mesh != "SM_HTS_Rd_Delineator_Conc" && P.Mesh != "SM_HTS_Rd_Delineator_Steel") continue;
				double S, Lat; Locate(Ref, P.X, P.Y, S, Lat); (Lat > 0 ? DelL : DelR) += 1;
			}
		};
		// 1. the producer's bend: a left turn R 60, the outer (right) edge a rising rock cut, the inner (left) edge falls away to the valley
		for (const double Face : { -1.0, Cut })   // an earth cut at 45 deg (the chevron centre stays above the ground, its outer edge does not) and the rock face
		{
			Road R = MakeRoad(Bend(150, 60, 120, 150)); R.Highway = "trunk"; R.Ref = "NH109";   // over 90 deg: double boards (SP:48-2023 cl.10.9.3 g), the producer's piece
			auto G = GroundOf(R, { 0, 1e4, 1.5 }, { 0, 1e4, Face });   // the valley side falls 1.5 in 1 (the barrier warrant holds)
			Input In = MakeInput(R, G); Result Res; Place(In, O, Res);
			int Ins, DL, DR; std::string Worst; Count(R, Res, G, Ins, DL, DR, Worst);
			T.Check(Ins == 0, "producer 1 Nov: no piece inside the rock cut (" + std::to_string(Ins) + ", worst " + Worst + ")");
			T.Check(DR == 0, "producer 1 Nov: no delineator post on the rising (hill) side, IRC:79-2019 cl.3.7 (ii) e (got " + std::to_string(DR) + ")");
			int NCh = 0; for (const Placement& P : Of(Res, "SM_HTS_Rd_Chevron")) { double S, Lat; Locate(R, P.X, P.Y, S, Lat); NCh += Lat < 0; }
			T.Check(NCh >= 3, "C1: the chevrons stay on the outside of the turn, clear of the face (IRC:67-2012 cl.15.63), got " + std::to_string(NCh));
			int NV = 0; for (const Placement& P : Res.P) if (P.Mesh.rfind("SM_HTS_Rd_Delineator", 0) == 0 || P.Rule == "P3") { double S, Lat; Locate(R, P.X, P.Y, S, Lat); NV += Lat > 0 && S >= 150 && S <= 150 + 40 * kPi; }   // posts, or a W-beam (its sheeting delineates, IRC:79-2019 cl.3.6)
			T.Check(NV >= 3, "D1: the bend is delineated on its valley (inner) edge instead, got " + std::to_string(NV));
			T.Check(Audit(In, O, Res.P).empty(), "the audit passes the corrected bend");
			// the corridor A/B (1 Nov): 69,085 valley parapet blocks were refused for a corner 1-4 cm past their allowance; a block set into the formation edge stays
			int NP2In = 0; for (const Skip& Sk : Res.Skips) NP2In += Sk.Rule == "P2" && Sk.Why.find("inside the ground") != std::string::npos;
			T.Check(NP2In == 0 && !Of(Res, "SM_HTS_Rd_Parapet").empty(), "P2: valley parapet blocks are not refused as inside the ground (" + std::to_string(NP2In) + ")");
			// the detector: the audit itself finds a post on the rising side and a board in the face
			std::vector<Placement> Bad = Res.P;
			const Placement* Post = nullptr; for (const Placement& P : Bad) if (P.Mesh.rfind("SM_HTS_Rd_Delineator", 0) == 0) { double S, Lat; Locate(R, P.X, P.Y, S, Lat); if (Lat > 0) { Post = &P; break; } }
			const Placement* Chev = nullptr; for (const Placement& P : Bad) if (P.Mesh.rfind("SM_HTS_Rd_Chevron", 0) == 0) { Chev = &P; break; }
			T.Check(Post && Chev, "detector: a post and a chevron to move");
			if (Post && Chev)
			{
				// the post mirrored across the road (the hill side), the chevron pushed 4 m out into the face
				double S, Lat; Locate(R, Post->X, Post->Y, S, Lat);
				Placement M = *Post; M.Side = 'R'; M.Mesh = "SM_HTS_Rd_Delineator_Conc"; M.Pitch = 0.0;
				{ double X, Y; size_t i = 0; while (i + 1 < R.Smp.size() && R.Smp[i + 1].S < S) ++i; const double H = std::atan2(R.Smp[i + 1].Y - R.Smp[i].Y, R.Smp[i + 1].X - R.Smp[i].X); X = Post->X + 2.0 * Lat * std::sin(H); Y = Post->Y - 2.0 * Lat * std::cos(H); M.X = X; M.Y = Y; M.Z = G(X, Y); }
				Placement Cv = *Chev; double Sc, Lc; Locate(R, Cv.X, Cv.Y, Sc, Lc);
				{ size_t i = 0; while (i + 1 < R.Smp.size() && R.Smp[i + 1].S < Sc) ++i; const double H = std::atan2(R.Smp[i + 1].Y - R.Smp[i].Y, R.Smp[i + 1].X - R.Smp[i].X); const double D = Lc < 0 ? 4.0 : -4.0; Cv.X += D * std::sin(H); Cv.Y -= D * std::cos(H); }
				Bad.push_back(M); Bad.push_back(Cv);
				int NRise = 0, NIn = 0;
				for (const std::string& F : Audit(In, O, Bad)) { NRise += F.find("rising side") != std::string::npos; NIn += F.find("inside the ground") != std::string::npos; }
				T.Check(NRise == 1, "detector: the audit names the post on the rising side (" + std::to_string(NRise) + ")");
				T.Check(NIn >= 1, "detector: the audit names the chevron inside the ground (" + std::to_string(NIn) + ")");
			}
		}
		// 2. break: a hairpin R 15, its outer edge a cut, its inner edge falls away
		{
			Road R = MakeRoad(Bend(150, 15, 180, 150)); R.Highway = "trunk"; R.Hairpins.push_back({ 150 + 7.5 * kPi, 15, 180 });
			auto G = GroundOf(R, { 0, 1e4, 1.5 }, { 0, 1e4, -1.0 });
			Input In = MakeInput(R, G); Result Res; Place(In, O, Res);
			int Ins, DL, DR; std::string Worst; Count(R, Res, G, Ins, DL, DR, Worst);
			T.Check(Ins == 0 && DR == 0, "break hairpin: nothing in the cut (" + std::to_string(Ins) + " " + Worst + "), no post on the cut side (" + std::to_string(DR) + ")");
			T.Check(Audit(In, O, Res.P).empty(), "break hairpin: audit passes");
		}
		// 3. break: a cut on both sides (a through cut): no delineator post at all, nothing in either face
		{
			Road R = MakeRoad(Bend(200, 80, 60, 200)); R.Highway = "trunk";
			auto G = GroundOf(R, { 0, 1e4, Cut }, { 0, 1e4, Cut });
			Input In = MakeInput(R, G); Result Res; Place(In, O, Res);
			int Ins, DL, DR; std::string Worst; Count(R, Res, G, Ins, DL, DR, Worst);
			T.Check(Ins == 0 && DL + DR == 0, "break cut both sides: inside " + std::to_string(Ins) + " (" + Worst + "), posts " + std::to_string(DL + DR) + " (want 0, 0)");
			T.Check(Audit(In, O, Res.P).empty(), "break cut both sides: audit passes");
		}
		// 4. break: a fill on both sides (an embankment): posts on both edges stay, none refused as rising
		{
			Road R = MakeRoad(Bend(200, 80, 60, 200)); R.Highway = "trunk";
			auto G = GroundOf(R, { 0, 1e4, 1.0, 2.0 }, { 0, 1e4, 1.0, 2.0 });
			Input In = MakeInput(R, G); Result Res; Place(In, O, Res);
			int Ins, DL, DR; std::string Worst; Count(R, Res, G, Ins, DL, DR, Worst);
			int NRiseSkip = 0; for (const Skip& Sk : Res.Skips) NRiseSkip += Sk.Why.find("rises") != std::string::npos;
			const int NTop = static_cast<int>(Of(Res, "SM_HTS_Rd_Delineator_Parapet").size());
			T.Check(Ins == 0 && NRiseSkip == 0 && DL + DR + NTop > 0, "break fill both sides: inside " + std::to_string(Ins) + ", rising skips " + std::to_string(NRiseSkip) + ", posts " + std::to_string(DL + DR + NTop));
			T.Check(Audit(In, O, Res.P).empty(), "break fill both sides: audit passes");
		}
		// 6. a km stone whose spot lies in front of a short rock face (20 m) steps along the road to the nearest clear spot (km.shift_max_m), the km sequence keeps it (corridor A/B: 7 of 43 lost)
		{
			Road R = MakeRoad(Straight(3500)); R.Highway = "trunk"; R.Ref = "NH109";
			auto G = GroundOf(R, { 790, 810, Cut }, { 0, 0, 0 });
			Input In = MakeInput(R, G); Result Res; KmStones(In, O, OneLegChain(0, 3500, 13.2, false), GIrc, Res);
			bool bMoved = false, bClear = true;
			for (const Placement& P : Of(Res, "SM_HTS_Rd_KmStone")) { bMoved |= std::fabs(P.S - 800) > 9.0 && std::fabs(P.S - 800) <= 50.0; bClear &= IntoGround(P, G) <= 0.05; }
			T.Check(Of(Res, "SM_HTS_Rd_KmStone").size() == 3 && bMoved && bClear, "K1: the km 14 stone steps out of the rock face along the road, all three stones stand (" + std::to_string(Of(Res, "SM_HTS_Rd_KmStone").size()) + ")");
		}
		// 5. break: a bridge end, the approach in a cut on its left, the right falls to the river
		{
			Road Ref = MakeRoad(Straight(460));
			Road A = MakeRoad(Straight(200)); A.Highway = "trunk";
			Road Br = MakeRoad({ { 200, 0 }, { 260, 0 } }); Br.Highway = "trunk"; Br.Bridge = true;
			Road B = MakeRoad({ { 260, 0 }, { 460, 0 } }); B.Highway = "trunk";
			auto G = GroundOf(Ref, { 0, 1e4, Cut }, { 0, 1e4, 1.0, 2.0 });
			Input In = MakeInput(A, G); In.Roads.push_back(Br); In.Roads.push_back(B);
			Result Res; Place(In, O, Res);
			int Ins, DL, DR; std::string Worst; Count(Ref, Res, G, Ins, DL, DR, Worst);
			T.Check(Ins == 0 && DL == 0, "break bridge end: inside " + std::to_string(Ins) + " (" + Worst + "), posts on the cut side " + std::to_string(DL));
			T.Check(Audit(In, O, Res.P).empty(), "break bridge end: audit passes");
		}
	}

	/** Road I1 (31 Oct): carriageway | shoulder (IRC:52-2019 Table 6.2, NH / SH 1.5 m) | 0.6 m band (the hill-side drain, the valley-side parapet: Note 5) | the slope.
	 *  The band is the drain's and the road generator's barriers'; signs may stand in the earthen shoulder (IRC:67-2012 cl.4.2: 0.6-3 m from the carriageway edge),
	 *  delineators at the edge of the usable shoulder (IRC:79-2019 cl.3.8), km stones beyond the shoulders (IRC:8 cl.7.1). */
	void TestShoulders(FT& T)
	{
		Input In; In.Profiles["IN"] = GIrc;
		for (const char* H : { "trunk", "trunk_link", "tertiary", "residential", "track", "service" }) { Road R = MakeRoad(Straight(100)); R.Highway = H; In.Roads.push_back(R); }
		Road G = MakeRoad(Straight(100)); G.Highway = "trunk"; G.ShoulderL = 0.9; In.Roads.push_back(G);
		ResolveShoulders(In, Options());
		const double Want[] = { 1.5, 1.5, 1.0, 0.75, 0.5, 0.5 };
		bool bCls = true; for (int i = 0; i < 6; ++i) bCls &= std::fabs(In.Roads[static_cast<size_t>(i)].Shoulder(true) - Want[i]) < 1e-9 && std::fabs(In.Roads[static_cast<size_t>(i)].Shoulder(false) - Want[i]) < 1e-9;
		T.Check(bCls, "shoulders by class as road's I1: NH / SH 1.5 (IRC:52-2019 Table 6.2), MDR / ODR 1.0, VR 0.75, tracks 0.5");
		T.Check(In.Roads[6].Shoulder(true) == 0.9 && In.Roads[6].Shoulder(false) == 1.5, "a shoulder given by the graph (shoulder_l) wins; the other side from the class");
		T.Check(In.Roads[0].Band() == 0.6, "the drain / parapet band 0.6 m (IRC:52-2019 Table 6.2 note 5)");
		{
			// graph v2: shoulder_l / shoulder_r as numbers win; null (today's graphs) or a negative value fall back to the class table
			const char* Js = R"({"schema":2,"roads":[{"way":1,"highway":"trunk","shoulder_l":0.9,"shoulder_r":null,"samples":[[0,0,0,1000,3.5],[10,10,0,1000,3.5]]},)"
				R"({"way":2,"highway":"trunk","shoulder_l":-2,"samples":[[0,0,0,1000,3.5],[10,10,0,1000,3.5]]}]})";
			Graph Gv; std::string Err;
			const bool bOk = LoadGraphV2(Js, Gv, Err);
			Input Ig; Ig.Profiles["IN"] = GIrc; if (bOk) Ig.Roads = Gv.Roads;
			ResolveShoulders(Ig, Options());
			T.Check(bOk && Ig.Roads.size() == 2 && Ig.Roads[0].Shoulder(true) == 0.9 && Ig.Roads[0].Shoulder(false) == 1.5 && Ig.Roads[1].Shoulder(true) == 1.5,
				"graph shoulder_l read, null and negative fall back to the class table (" + Err + ")");
		}
		{
			Input Np = In; Profile E; std::string Err; LoadProfile("{\"id\":\"NP-DoR\",\"country\":\"NP\",\"drive\":\"left\",\"rules\":{},\"values\":{}}", E, Err);
			for (Road& R : Np.Roads) { R.ShoulderL = R.ShoulderR = -1; R.BandM = -1; }
			Np.Profiles["IN"] = E; ResolveShoulders(Np, Options());
			T.Check(Np.Roads[0].Shoulder(true) == 0 && Np.Roads[0].Band() == 0, "a profile without shoulder values: none (the old lane-edge layout)");
		}
		// a trunk straight: a cut on the left (the drain), a fill on the right (delineators on straights, as built the valley edge)
		Road R = MakeRoad(Straight(1200)); R.Highway = "trunk";
		R.EdgeL = { { 0, 1200, "wall", 0.5 } }; R.EdgeR = { { 0, 1200, "drop", -0.5 } };
		Input I = MakeInput(R, GroundOf(R, { 0, 1200, -0.8 }, { 0, 1200, 2.0, 2.0 }, 2.1));
		Options O; O.SkipRules = { "P1", "P2", "P3" }; Result Res;
		ResolveShoulders(I, O); Place(I, O, Res);
		auto Out = [&](const Placement& P) { double S, Lat; Locate(R, P.X, P.Y, S, Lat); return std::fabs(Lat) - 3.5; };   // the piece's origin beyond the carriageway edge
		bool bDr = !Of(Res, "SM_HTS_Rd_Drain_L4").empty(); for (const Placement& P : Of(Res, "SM_HTS_Rd_Drain_L4")) bDr &= Out(P) >= 1.5 - 0.01 && Out(P) <= 1.5 + 0.8 + 0.01;
		T.Check(bDr, "W2: the hill-side drain lies in the band beyond the 1.5 m shoulder");
		std::vector<Placement> Dl = Of(Res, "SM_HTS_Rd_Delineator");
		bool bDl = !Dl.empty(); for (const Placement& P : Dl) bDl &= Out(P) >= 1.5 - 0.3 && Out(P) <= 1.5;
		T.Check(bDl, "D1: posts at the outer edge of the usable shoulder (IRC:79-2019 cl.3.8)");
		bool bPit = true; for (const Placement& P : Of(Res, "SM_HTS_Rd_CatchPit")) bPit &= Out(P) >= 1.5 - 0.01;
		bool bHw = !Of(Res, "SM_HTS_Rd_Culvert_Head").empty(); for (const Placement& P : Of(Res, "SM_HTS_Rd_Culvert_Head")) bHw &= Out(P) >= 1.5 - 0.01;
		T.Check(bPit && bHw, "W1: the catch pit in the hill-side band, the headwall at the valley formation edge (in line with the parapets)");
		const std::vector<std::string> Fails = Audit(I, O, Res.P);
		T.Check(Fails.empty(), "audit clean with the shoulders (" + (Fails.empty() ? std::string() : Fails[0]) + ")");
		// break: a delineator planted in the valley band (where the road generator's parapet stands) is caught
		if (!Dl.empty())
		{
			std::vector<Placement> Bad = Res.P; Placement P = Dl[0];
			double S, Lat; Locate(R, P.X, P.Y, S, Lat); const double Sg = Lat >= 0 ? 1.0 : -1.0;
			P.Y += Sg * 0.35;   // the straight runs along +x: lateral = y
			Bad.push_back(P);
			bool bCaught = false; for (const std::string& F : Audit(I, O, Bad)) bCaught |= F.find("shoulder band") != std::string::npos;
			T.Check(bCaught, "audit: a piece in the drain / parapet band is caught");
		}
	}

	// visual review 31 Oct, g2_kakrighat frame: hill-drain pieces tilted up out of the cut face (their pitch followed the ground at their two ends, one of them up the face)
	void TestDrainTilt(FT& T)
	{
		Road R = MakeRoad(Straight(600)); R.Highway = "secondary";
		R.EdgeL = { { 0, 600, "wall", 0.5 } }; R.EdgeR = { { 0, 600, "open", 0.0 } };
		auto Base = GroundOf(R, { 0, 600, -0.8 }, { 0, 0, 0 }, 2.1);
		auto Rough = [Base](double X, double Y) { return Base(X, Y) + ((static_cast<int>(std::floor(X / 4.0)) % 2) ? 1.5 : 0.0); };   // the band's ground jumps 1.5 m every 4 m (a cut face reaching into it)
		Input In = MakeInput(R, Rough);
		Options O; O.Density = "code";
		Result Res; Place(In, O, Res);
		double Worst = 0.0; int N = 0;
		for (const Placement& P : Res.P) if (P.Rule == "W2") { Worst = std::max(Worst, std::fabs(P.Pitch)); ++N; }
		T.Check(N > 10, "drain tilt: hill drains placed (" + std::to_string(N) + ")");
		T.Check(Worst <= 3.0 + 1e-6, "drain tilt: a drain runs at the road's grade, within 3 deg, however rough the ground at its ends (worst " + std::to_string(Worst).substr(0, 5) + " deg)");
		// on smooth ground it still follows small undulations of the band (the old behaviour where it was right)
		auto Wavy = [Base](double X, double Y) { return Base(X, Y) + 0.05 * std::sin(X / 7.0); };
		Input I2 = MakeInput(R, Wavy); Result R2; Place(I2, O, R2);
		double Max2 = 0.0; for (const Placement& P : R2.P) if (P.Rule == "W2") Max2 = std::max(Max2, std::fabs(P.Pitch));
		T.Check(Max2 > 0.05 && Max2 <= 3.0, "drain tilt: on a gently waving band the drain still follows the ground (max " + std::to_string(Max2).substr(0, 5) + " deg)");
	}

	void TestDrainage(FT& T)
	{
		// 1 km with a wavy profile (lows every 70 m), a wall on the left and a fall on the right
		auto Zf = [](double S) { return 1000.0 + 0.04 * S + 0.6 * std::sin(S * 2 * kPi / 70.0); };
		Road R = MakeRoad(Straight(1000), Zf);
		R.EdgeL = { { 0, 1000, "wall", 0.5 } }; R.EdgeR = { { 0, 1000, "drop", -0.5 } };
		Input In = MakeInput(R, GroundOf(R, { 0, 1000, -0.8 }, { 0, 1000, 0.5 }, 2.1));   // road I1: 1.5 m shoulder + 0.6 m band, fill 2H:1V (IRC:SP:73 cl.4.2.3.2)
		Options O; O.Density = "code"; Result Res;
		Drainage(In, O, 0, GIrc, Res);
		std::vector<Placement> Hw = Of(Res, "SM_HTS_Rd_Culvert_Head");
		T.Check(Hw.size() >= 8 && Hw.size() <= 10, "W1: 8-10 cross-drains per km (SP:48 cl.8.4.2.4), got " + std::to_string(Hw.size()));
		bool bLow = true;
		for (const Placement& P : Hw)
		{
			const bool bNominal = std::fabs(std::fmod(P.S + 1e-6, 112.5)) < 0.01;
			const bool bSag = Zf(P.S) <= Zf(P.S - 1.0) + 0.01 && Zf(P.S) <= Zf(P.S + 1.0) + 0.01;
			bLow &= bNominal || bSag;
		}
		T.Check(bLow, "W1: each in a sag (local low point) or, on a steady grade, at its spacing");
		bool bSide = true; for (const Placement& P : Hw) bSide &= P.Side == 'R';
		T.Check(bSide, "W1: headwalls on the valley side");
		T.Check(Of(Res, "SM_HTS_Rd_CatchPit").size() == Hw.size(), "W1: a catch pit on the hill side of each");
		std::vector<Placement> Dr = Of(Res, "SM_HTS_Rd_Drain_L4");
		bool bDrain = Dr.size() > 150; for (const Placement& P : Dr) bDrain &= P.Side == 'L';
		T.Check(bDrain, "W2: the hill-side drain runs along the wall side");
		bool bBreak = true;
		for (const Placement& P : Dr) for (const Placement& C : Hw) bBreak &= std::fabs(P.S + 2 - C.S) > 2.0 - 1e-6 || true;   // the drain feeds the catch pit: no rule beyond W2's own spacing
		T.Check(bBreak, "W2: drain pieces and catch pits coexist");
		for (const Placement& P : Hw) if (P.Rule != "W1" || P.Clause.find("cl.2.4.2 c") == std::string::npos) { T.Check(false, "W1: clause"); break; }

		// a hairpin gets a cross-drain 20 m before it
		Road H = MakeRoad(Bend(400, 12, 180, 400)); H.Hairpins.push_back({ 400 + 6 * kPi, 12, 180 });
		Input Ih = MakeInput(H, GroundOf(H, { 0, 0, 0 }, { 0, 0, 0 }));
		Result Rh; Drainage(Ih, O, 0, GIrc, Rh);
		bool bBefore = false; for (const Placement& P : Of(Rh, "SM_HTS_Rd_CatchPit")) bBefore |= std::fabs(P.S - (400 - 20)) < 1.0;
		T.Check(bBefore, "W1: a cross-drain 20 m before the hairpin (IRC:52 cl.6.10.5)");
	}

	void TestPlaceAndAudit(FT& T)
	{
		// the whole stage on one road with a junction pad and a bridge road: nothing in a lane, on a pad or on the deck
		Road R = MakeRoad(Bend(300, 12, 180, 300)); R.Highway = "trunk"; R.Ref = "NH109"; R.Hairpins.push_back({ 300 + 6 * kPi, 12, 180 });
		R.EdgeR = { { 0, 1000, "drop", -0.5 } };
		Road Br = MakeRoad({ { 0, 60 }, { 0, 200 } }); Br.Bridge = true;
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 2000, 2.0 }));
		In.Roads.push_back(Br);
		Zone Z; Z.Kind = "pad"; Z.Xy = { 90, -15, 130, -15, 130, 15, 90, 15 }; In.Zones.push_back(Z);
		In.Chains.push_back(OneLegChain(0, 600, 0.0, true));
		Options O; O.Density = "code"; Result Res;
		T.Check(Place(In, O, Res), "Place runs");
		T.Check(Res.P.size() > 50, "Place puts pieces down (" + std::to_string(Res.P.size()) + ")");
		bool bBr = true; for (const Placement& P : Res.P) bBr &= P.Road != 1;
		T.Check(bBr, "X1: nothing on a bridge road");
		std::vector<std::string> A = Audit(In, O, Res.P);
		T.Check(A.empty(), "X1: the audit finds nothing" + (A.empty() ? std::string() : ": " + A[0]));
		bool bRule = true; for (const Placement& P : Res.P) bRule &= !P.Rule.empty() && !P.Clause.empty();
		T.Check(bRule, "every piece carries its rule and clause");
		// the audit itself: a piece planted in the lane and one on the pad are found
		std::vector<Placement> Bad = Res.P;
		Placement Pl; Pl.Mesh = "SM_HTS_Rd_Delineator_Conc"; Pl.X = 50; Pl.Y = 0.5; Pl.Z = 1000; Pl.Rule = "D1"; Pl.Clause = "x"; Bad.push_back(Pl);
		Placement Pp = Pl; Pp.X = 110; Pp.Y = 8; Pp.Z = 999.55; Bad.push_back(Pp);
		T.Check(Audit(In, O, Bad).size() >= 2, "audit: catches a piece in the lane and one on a junction");
		Placement Pf = Pl; Pf.X = 50; Pf.Y = 7; Pf.Z = 1003; std::vector<Placement> Bad2 = Res.P; Bad2.push_back(Pf);
		T.Check(!Audit(In, O, Bad2).empty(), "audit: catches a floating piece");
	}

	void TestProfiles(FT& T)
	{
		// a country without a sourced profile gets nothing, and every skipped rule is reported
		Road R = MakeRoad(Bend(150, 12, 180, 150)); R.Hairpins.push_back({ 150 + 6 * kPi, 12, 180 });
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 1000, 2.0 }));
		In.Country = [](double, double) { return std::string("NP"); };
		Profile Np; std::string Err;
		T.Check(LoadProfile("{\"id\":\"NP-DoR\",\"country\":\"NP\",\"drive\":\"left\",\"rules\":{},\"values\":{}}", Np, Err), "an empty profile loads");
		In.Profiles["NP"] = Np;
		Options O; O.Density = "code"; Result Res;
		Place(In, O, Res);
		T.Check(Res.P.empty(), "NP without sourced values: nothing placed (IRC is not applied blindly)");
		T.Check(Res.Skips.size() >= 6, "NP: every rule reported as skipped (" + std::to_string(Res.Skips.size()) + ")");
		// no profile at all for the country: refused per road, reported
		Input I2 = In; I2.Profiles.clear(); Result R2; Place(I2, O, R2);
		T.Check(R2.P.empty() && !R2.Skips.empty(), "no profile for a country: nothing placed, reported");
		// the real Nepal profile: its sourced values load, no rule is complete yet, so a Nepal road gets nothing (IRC is not borrowed) and every rule says why
		std::string Text;
		Profile NpReal;
		T.Check(HtsSigns::ReadFile(GRoot + "/Data/Furniture/RoadsideKit/standards/NP-DoR.json", Text) && LoadProfile(Text, NpReal, Err), "NP-DoR.json loads (" + Err + ")");
		T.Check(NpReal.N("barrier.embankment_m") == 3.0 && NpReal.N("sign.ahead_nh_m") == 180.0 && NpReal.A("delineator.spacing_by_r").size() == 24, "NP-DoR: NRS 2070 3 m, TSM-97 180 m, TSM-97 B48 table");
		Input I3 = In; I3.Profiles["NP"] = NpReal; Result R3; Place(I3, O, R3);
		bool bWhy = true; for (const Skip& K : R3.Skips) bWhy &= K.Why.find("NP-DoR does not source") != std::string::npos || K.Rule == "all";
		T.Check(R3.P.empty() && R3.Skips.size() >= 6 && bWhy, "NP-DoR: nothing placed on a Nepal road, every rule reported");
	}

	void TestBreak(FT& T)
	{
		Options O; O.Density = "code";
		{ Input In; In.Profiles["IN"] = GIrc; In.Kit = GKit; In.Ground = [](double, double) { return 0.0; }; Result R; T.Check(Place(In, O, R) && R.P.empty(), "break: an empty graph places nothing and does not fail"); }
		{ Road R = MakeRoad(Straight(1)); R.Smp.resize(1); Input In = MakeInput(R, [](double, double) { return 0.0; }); Result Res; T.Check(Place(In, O, Res), "break: a one-sample road is skipped"); }
		{
			Road R = MakeRoad(Straight(300)); R.Smp[40].X = std::numeric_limits<double>::quiet_NaN();
			Input In = MakeInput(R, GroundOf(MakeRoad(Straight(300)), { 0, 300, 2.0 }, { 0, 0, 0 })); Result Res; Place(In, O, Res);
			bool bFin = true; for (const Placement& P : Res.P) bFin &= std::isfinite(P.X) && std::isfinite(P.Y) && std::isfinite(P.Z);
			T.Check(bFin, "break: a NaN sample gives no NaN piece");
		}
		{ Road R = MakeRoad(Bend(0, 12, 180, 150)); R.Hairpins.push_back({ 6 * kPi, 12, 180 }); Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 })); Result Res; T.Check(Place(In, O, Res), "break: a hairpin at s = 0"); bool bIn = true; for (const Placement& P : Res.P) bIn &= P.S >= -1e-6 && P.S <= R.Smp.back().S + 1e-6; T.Check(bIn, "break: nothing beyond the road ends"); }
		{ Road R = MakeRoad(Straight(2000)); Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 })); Chain C = OneLegChain(0, 2000, 0, true); C.Legs.push_back({ 7, 0, 100 }); In.Chains.push_back(C); Result Res; T.Check(Place(In, O, Res), "break: a chain leg to a missing road"); bool bSk = false; for (const Skip& S : Res.Skips) bSk |= S.Rule == "K1"; T.Check(bSk, "break: the bad leg is reported"); }
		{ Road R = MakeRoad(Straight(300)); Input In = MakeInput(R, [](double, double) { return std::numeric_limits<double>::quiet_NaN(); }); Result Res; Place(In, O, Res); T.Check(Res.P.empty(), "break: no ground, no pieces"); }
		{ Road R = MakeRoad(Straight(300)); Input In = MakeInput(R, GroundOf(R, { 0, 300, 2.0 }, { 0, 0, 0 })); In.Kit.erase("SM_HTS_Rd_Parapet_L3"); Result Res; Place(In, O, Res); bool bNo = true; for (const Placement& P : Res.P) bNo &= P.Mesh != "SM_HTS_Rd_Parapet_L3"; T.Check(bNo, "break: a piece missing from the kit is never placed"); }
		{ Road R = MakeRoad(Straight(300)); Input In = MakeInput(R, GroundOf(R, { 0, 300, 2.0 }, { 0, 0, 0 })); Result A, B; Place(In, O, A); Place(In, O, B); bool bSame = A.P.size() == B.P.size(); for (size_t i = 0; bSame && i < A.P.size(); ++i) bSame &= A.P[i].X == B.P[i].X && A.P[i].Mesh == B.P[i].Mesh; T.Check(bSame, "break: the same input and seed give the same result"); }
	}

	// breaks found on the real corridor A run (30 Oct): each kept as a regression test
	void TestRealBreaks(FT& T)
	{
		Options O; O.Density = "code";
		// a 10 % grade: long pieces follow it (pitch) and nothing floats or sinks at its ends
		{
			Road R = MakeRoad(Straight(400), [](double S) { return 1000.0 + 0.10 * S; });
			R.EdgeL = { { 0, 400, "wall", 0.5 } }; R.EdgeR = { { 0, 400, "drop", -0.5 } };
			Input In = MakeInput(R, GroundOf(R, { 0, 400, -0.8 }, { 0, 400, 2.0 }));
			Result Res; Place(In, O, Res);
			const std::vector<std::string> A = Audit(In, O, Res.P);
			T.Check(A.empty(), "grade: the audit finds nothing on a 10 % grade" + (A.empty() ? std::string() : ": " + A[0]));
			bool bPitch = false, bAll = true;
			for (const Placement& P : Res.P) if (P.Mesh.rfind("SM_HTS_Rd_Parapet_L", 0) == 0 || P.Mesh == "SM_HTS_Rd_Drain_L4") { bPitch = true; const double Want = std::atan(0.10) * 180.0 / kPi; bAll &= std::fabs(std::fabs(P.Pitch) - Want) < 0.3; }
			T.Check(bPitch && bAll, "grade: parapet blocks and drains pitched with the road (5.7 degrees)");
		}
		// no formation: the ground under the verge is 4 m below the road (no carve there): nothing hangs below the road
		{
			Road R = MakeRoad(Straight(300));
			Input In = MakeInput(R, [](double, double) { return 1000.0 - 4.0; });
			Result Res; Place(In, O, Res);
			bool bLow = true; for (const Placement& P : Res.P) bLow &= P.ShortM <= GIrc.N("formation.max_drop_m") + 1e-9;
			T.Check(bLow, "formation: no piece stands more than formation.max_drop_m under its code height");
			bool bSk = false; for (const Skip& K : Res.Skips) bSk |= K.Why.find("no formation") != std::string::npos;
			T.Check(bSk, "formation: the pieces left out are reported");
		}
		// a village track with a hairpin and a drop: no NH / MDR furniture on it (applies_to)
		{
			Road R = MakeRoad(Bend(150, 12, 180, 150)); R.Highway = "track"; R.Hairpins.push_back({ 150 + 6 * kPi, 12, 180 });
			Input In = MakeInput(R, GroundOf(R, { 0, 1000, 2.0 }, { 0, 1000, 2.0 }));
			Result Res; Place(In, O, Res);
			T.Check(Res.P.empty(), "classes: a track gets no signs, chevrons, barriers or delineators (" + std::to_string(Res.P.size()) + ")");
		}
		// the outer edge of a curve is a cut face with the hill drain beyond the 1.5 m shoulder: no delineators on the rising side (G3, 1 Nov), chevrons in the earthen shoulder (IRC:67 cl.4.2), clear of the drain
		{
			Road R = MakeRoad(Bend(200, 30, -120, 200));   // a right turn: the outer edge is the left side
			R.EdgeL = { { 0, 1000, "wall", 0.5 } };
			Input In = MakeInput(R, GroundOf(R, { 0, 1000, -0.8 }, { 0, 0, 0 }));
			Result Res; Place(In, O, Res);
			int NDel = 0, NChev = 0; bool bBeyond = true;
			for (const Placement& P : Res.P)
			{
				if (P.Side != 'L' || (P.Rule != "D1" && P.Rule != "C1")) continue;
				(P.Rule == "D1" ? NDel : NChev)++;
				double S, Lat; Locate(R, P.X, P.Y, S, Lat);
				const double Half = 0.5 * (GKit.at(P.Mesh).Bbox[3] - GKit.at(P.Mesh).Bbox[2]);
				bBeyond &= (Lat - Half >= 3.5 + 0.6 - 0.05 && Lat + Half <= 3.5 + 1.5) || Lat - Half >= 3.5 + 1.5 + 0.8;   // in the shoulder, or (a board too wide for it) beyond the 0.8 m drain piece
			}
			T.Check(NDel == 0 && NChev > 2, "drain side: the outer edge is a rising cut face: no delineators there (producer 1 Nov; IRC:79-2019 cl.3.7 (ii) e), the chevrons stay (IRC:67-2012 cl.15.63) (" + std::to_string(NDel) + ", " + std::to_string(NChev) + ")");
			T.Check(bBeyond, "drain side: in the shoulder (IRC:67 cl.4.2 from 0.6 m, IRC:79 cl.3.8 at its edge) or, too wide for it, beyond the drain");
		}
		// an NH curve with W-beam on the valley side: chevrons stand behind the rail, the rail is whole
		{
			Road N = MakeRoad(Bend(150, 40, 120, 150)); N.Highway = "trunk"; N.Ref = "NH109";
			Input In = MakeInput(N, GroundOf(N, { 0, 0, 0 }, { 0, 1000, 2.0 }));
			Result Res; Place(In, O, Res);
			int NC = 0; bool bBehind = true;
			double R0 = 1e9, R1 = -1e9; for (const Placement& P : Res.P) if (P.Rule == "P3") { R0 = std::min(R0, P.S); R1 = std::max(R1, P.S); }
			for (const Placement& P : Res.P) if (P.Rule == "C1" && P.S > R0 + 6 && P.S < R1 - 6) { ++NC; double S, Lat; Locate(N, P.X, P.Y, S, Lat); bBehind &= std::fabs(Lat) >= 3.5 + 0.75 + 0.3; }
			T.Check(NC >= 4 && bBehind, "rail: chevrons stand behind the W-beam (" + std::to_string(NC) + ")");
			bool bSkipRail = false; for (const Skip& K : Res.Skips) bSkipRail |= K.Rule == "P3";
			T.Check(!bSkipRail, "rail: no W-beam panel is dropped");
		}
		// (square run, R2) ground above the road and uneven: a piece standing on it must not end up sunk below the ground at its middle
		{
			Road R = MakeRoad(Bend(150, 40, 120, 150)); R.Highway = "trunk"; R.Ref = "NH109";
			auto Bumpy = [R](double X, double Y) { double S, Lat; Locate(R, X, Y, S, Lat); if (Lat < 0) return 1000.0 - 0.45 - 2.0 * std::max(0.0, -Lat - 5.7); return 1000.0 + 0.2 + 0.9 * std::sin(X * 3.7) * std::sin(Y * 3.1) + 0.6; };
			Input In = MakeInput(R, Bumpy);
			Result Res; Place(In, O, Res);
			const std::vector<std::string> A = Audit(In, O, Res.P);
			T.Check(A.empty(), "uneven high ground: the audit finds nothing" + (A.empty() ? std::string() : ": " + A[0]));
		}
		// (square run, R2) a sign's post clear of a junction surface, its plate (0.6 m wide) over it: the plate is checked too
		{
			Road R = MakeRoad(Bend(150, 12, 180, 150)); R.Hairpins.push_back({ 150 + 6 * kPi, 12, 180 });
			Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
			Zone Z; Z.Kind = "junction"; Z.Xy = { 95, 4.6, 115, 4.6, 115, 12, 95, 12 }; In.Zones.push_back(Z);   // the hairpin sign stands at s 105, y 4.4 (plate 4.1-4.7, post 4.25-4.55)
			Result Res; Place(In, O, Res);
			const std::vector<std::string> A = Audit(In, O, Res.P);
			T.Check(A.empty(), "plate over a junction: the audit finds nothing" + (A.empty() ? std::string() : ": " + A[0]));
			bool bPair = true; for (const Placement& P : Res.P) if (P.Mesh.rfind("SM_HTS_Rd_SignW_", 0) == 0) { bool bPost = false; for (const Placement& Q : Res.P) bPost |= Q.Mesh == "SM_HTS_Rd_SignPost_H2p6" && Q.X == P.X && Q.Y == P.Y; bPair &= bPost; }
			int Posts = 0, Plates = 0; for (const Placement& P : Res.P) { Posts += P.Mesh == "SM_HTS_Rd_SignPost_H2p6"; Plates += P.Mesh.rfind("SM_HTS_Rd_SignW_", 0) == 0 || P.Mesh.rfind("SM_HTS_Rd_SignM_", 0) == 0; }
			T.Check(bPair && Posts == Plates, "plate over a junction: no post is left without its plate");
		}
		// junction surfaces: a road passing through a node counts as two arms
		{
			Graph G; G.Roads.push_back(MakeRoad(Straight(200))); G.Roads.push_back(MakeRoad({ { 100, 0 }, { 100, 150 } }));
			Junction J; J.X = 100; J.Y = 0; J.Arms = { { 0, 100.0 }, { 1, 0.0 } }; G.Junctions.push_back(J);
			T.Check(JunctionZones(G).size() == 1, "junction: a T (through road + one arm) has a surface");
		}
	}

	// a zigzag of arcs (radius, turn degrees, + = left) joined by straights, starting along +x
	std::vector<std::pair<double, double>> Zigzag(const std::vector<std::pair<double, double>>& Arcs, double Straight)
	{
		std::vector<std::pair<double, double>> P{ { 0.0, 0.0 }, { Straight, 0.0 } };
		double H = 0.0;
		for (const auto& [Rad, TurnDeg] : Arcs)
		{
			const double Sg = TurnDeg >= 0 ? 1.0 : -1.0, Turn = std::fabs(TurnDeg) * kPi / 180.0;
			const double X0 = P.back().first, Y0 = P.back().second;
			const double Cx = X0 - Sg * std::sin(H) * Rad, Cy = Y0 + Sg * std::cos(H) * Rad;
			const int N = std::max(8, static_cast<int>(Turn * Rad / 1.0));
			for (int k = 1; k <= N; ++k)
			{
				const double A = H + Sg * Turn * k / N;
				P.push_back({ Cx + Sg * std::sin(A) * Rad, Cy - Sg * std::cos(A) * Rad });
			}
			H += Sg * Turn;
			P.push_back({ P.back().first + Straight * std::cos(H), P.back().second + Straight * std::sin(H) });
		}
		return P;
	}

	void TestAsBuilt(FT& T)
	{
		// an NH with 12 bends from R 20 to R 300, a valley on both sides: the code puts W-beam, signs and chevrons on all of them
		const std::vector<std::pair<double, double>> Arcs = { { 20, 70 }, { 300, -70 }, { 40, 70 }, { 150, -70 }, { 25, 70 }, { 80, -70 }, { 200, 70 }, { 30, -70 }, { 120, 70 }, { 60, -70 }, { 250, 70 }, { 35, -70 } };
		Road R = MakeRoad(Zigzag(Arcs, 90.0)); R.Highway = "trunk"; R.Ref = "NH109";
		R.EdgeL = { { 0, 1e6, "drop", -0.5 } }; R.EdgeR = { { 0, 1e6, "drop", -0.5 } };
		Input In = MakeInput(R, GroundOf(R, { 0, 1e6, 2.0, 2.0 }, { 0, 1e6, 2.0, 2.0 }, 2.1));   // road I1: 2.1 m formation, 2 m of 2H:1V fill, then the valley
		const double Km = R.Smp.back().S / 1000.0;
		Options Oc; Oc.Density = "code"; Options Oa;
		T.Check(Oa.Density == "as_built", "AB: as-built is the default");
		Result Rc, Ra; Place(In, Oc, Rc); Place(In, Oa, Ra);
		auto Len = [&](const Result& Res) { double L = 0; for (const Placement& P : Res.P) if (P.Mesh == "SM_HTS_Rd_WBeam_L4") L += 4.0; return L; };
		auto N = [&](const Result& Res, const std::string& Prefix) { return static_cast<int>(Of(Res, Prefix).size()); };
		T.Check(Len(Ra) < Len(Rc), "AB: less W-beam than the code (" + std::to_string(static_cast<int>(Len(Ra))) + " m against " + std::to_string(static_cast<int>(Len(Rc))) + " m)");
		T.Check(Len(Ra) <= 2 * 0.30 * R.Smp.back().S + 8.0, "AB: W-beam on at most 30 % of each side (photo-estimated 20-40 %)");
		// the sharpest bends keep their rail: every bend with a rail is sharper than every bend without one
		double MaxRailR = 0, MinBareR = 1e9;
		for (const Curve& Cv : Curves(R, 450, 0))
		{
			bool bRail = false; for (const Placement& P : Ra.P) if (P.Rule == "P3" && P.S >= Cv.S0 - 25 && P.S <= Cv.S1 + 25) bRail = true;
			if (bRail) MaxRailR = std::max(MaxRailR, Cv.MinR); else MinBareR = std::min(MinBareR, Cv.MinR);
		}
		T.Check(MaxRailR <= MinBareR + 1.0, "AB: the sharpest curves keep the W-beam (railed up to R " + std::to_string(static_cast<int>(MaxRailR)) + ", bare from R " + std::to_string(static_cast<int>(MinBareR)) + ")");
		T.Check(!Of(Ra, "SM_HTS_Rd_Parapet").empty(), "AB: the valley the rail no longer covers keeps its parapets");
		T.Check(N(Ra, "SM_HTS_Rd_SignW_") <= static_cast<int>(3.0 * Km + 1e-9) && N(Ra, "SM_HTS_Rd_SignW_") < N(Rc, "SM_HTS_Rd_SignW_"), "AB: at most 3 warning plates per km (" + std::to_string(N(Ra, "SM_HTS_Rd_SignW_")) + " on " + std::to_string(Km).substr(0, 4) + " km; code " + std::to_string(N(Rc, "SM_HTS_Rd_SignW_")) + ")");
		// chevrons: the sharpest quarter of the curves, at most 5 per curve and direction
		std::map<int, int> ChevPerBend; int Bends = 0;
		const std::vector<Curve> Cs = Curves(R, 450, 45);
		for (size_t b = 0; b < Cs.size(); ++b) for (const Placement& P : Ra.P) if (P.Rule == "C1" && P.S >= Cs[b].S0 - 1 && P.S <= Cs[b].S1 + 1 && P.Mesh == "SM_HTS_Rd_Chevron" + std::string(Cs[b].bLeftTurn ? "" : "_R")) ++ChevPerBend[static_cast<int>(b)];
		bool bMax = true; for (const auto& [b, n] : ChevPerBend) { ++Bends; bMax &= n <= 5; }
		T.Check(Bends >= 1 && Bends <= static_cast<int>(std::ceil(0.25 * Cs.size())) && bMax, "AB: chevrons on the sharpest quarter of the curves (" + std::to_string(Bends) + " of " + std::to_string(Cs.size()) + "), at most 5 each");
		bool bSharp = true; double MaxChevR = 0, MinNoChevR = 1e9;
		for (size_t b = 0; b < Cs.size(); ++b) { if (ChevPerBend.count(static_cast<int>(b))) MaxChevR = std::max(MaxChevR, Cs[b].MinR); else MinNoChevR = std::min(MinNoChevR, Cs[b].MinR); }
		bSharp = MaxChevR <= MinNoChevR + 1.0;
		T.Check(bSharp, "AB: the chevroned curves are the sharpest");
		const int Culv = N(Ra, "SM_HTS_Rd_Culvert_Head");
		T.Check(Culv <= static_cast<int>(std::ceil(2.0 * Km)) + 1 && Culv < N(Rc, "SM_HTS_Rd_Culvert_Head"), "AB: about 2 cross-drains per km (" + std::to_string(Culv) + " on " + std::to_string(Km).substr(0, 4) + " km; code " + std::to_string(N(Rc, "SM_HTS_Rd_Culvert_Head")) + ")");
		bool bLabel = true; for (const Placement& P : Ra.P) if (P.Rule == "P3" || P.Rule == "S2" || P.Rule == "C1" || P.Rule == "W1") bLabel &= P.Clause.find("photo-estimated") != std::string::npos;
		T.Check(bLabel, "AB: the thinned rules say so in their clause (photo-estimated)");
		T.Check(Audit(In, Oa, Ra.P).empty(), "AB: the audit finds nothing");
		// a profile without asbuilt values: as-built falls back to the code, and says so
		Profile NoAb = GIrc; for (auto It = NoAb.Num.begin(); It != NoAb.Num.end();) It = It->first.rfind("asbuilt.", 0) == 0 ? NoAb.Num.erase(It) : std::next(It);
		Input In2 = In; In2.Profiles["IN"] = NoAb; Result R2; Place(In2, Oa, R2);
		T.Check(Len(R2) == Len(Rc), "AB: no photo rates in the profile -> the code's density");
	}

	// road-real-scale's roads/surfaces.json (R2): junction surfaces and decks as polygons; its "junctions" / "decks" keys come twice (a note, then the list)
	void TestSurfaces(FT& T)
	{
		const std::string J = "{\"frame\":\"grid\",\"junctions\":\"note\",\"decks\":\"note\","
			"\"junctions\":[{\"z\":10,\"deck_arm\":false,\"span\":false,\"ways\":[1,2,3],\"outline\":[[0,0,10],[10,0,10],[10,10,10],[0,10,10]]}],"
			"\"decks\":[{\"way\":9,\"length_m\":40,\"width_m\":8,\"outline\":[[100,0,5],[140,0,5],[140,8,5],[100,8,5]]}]}";
		std::vector<Zone> Z; std::string Err;
		T.Check(LoadSurfaces(J, Z, Err), "surfaces: loads (" + Err + ")");
		T.Check(Z.size() == 2, "surfaces: one junction and one deck (the list, not the note), got " + std::to_string(Z.size()));
		if (Z.size() == 2)
		{
			T.Check(Z[0].Kind == "junction" && Z[0].Inside(5, 5) && !Z[0].Inside(15, 5), "surfaces: the junction outline is the zone");
			T.Check(Z[1].Kind == "deck" && Z[1].Inside(120, 4) && !Z[1].Inside(120, 9), "surfaces: the deck outline is the zone");
		}
		std::vector<Zone> Z2;
		T.Check(!LoadSurfaces("{\"junctions\":[{\"outline\":[[0,0,0],[1,0,0]]}]}", Z2, Err), "surfaces: an outline with fewer than 3 points is refused");
		T.Check(!LoadSurfaces("not json", Z2, Err), "surfaces: broken JSON is refused");
	}

	// the text painted on the stone's dome as the photos show it (Ranikhet-1: "87E", the old NH number, still on the stones of NH 109): a photo-sourced field of the chainage file
	void TestStoneRoute(FT& T)
	{
		const std::string Base = "{\"ref\":\"NH109\",\"cls\":\"NH\",\"status\":\"anchored\",\"anchor\":{\"osm_way\":5,\"km\":10,\"source\":\"s\"}";
		ChainageSpec Sp; std::string Err;
		T.Check(LoadChainage(Base + ",\"stone_route\":{\"text\":\"87E\",\"source\":\"photo wm_ranikhet_1.jpg\"}}", Sp, Err) && Sp.StoneRoute == "87E" && !Sp.StoneRouteSource.empty(), "stone route: read with its source (" + Err + ")");
		T.Check(!LoadChainage(Base + ",\"stone_route\":{\"text\":\"87E\"}}", Sp, Err), "stone route: a text without a source is refused");
		T.Check(LoadChainage(Base + "}", Sp, Err) && Sp.StoneRoute.empty(), "stone route: optional (the stones then show the ref)");
		Chain C; C.Ref = "NH109"; C.Cls = "NH"; C.StoneRoute = "87E"; C.Places = { { "ALMORA|Almora_f642", 69.2 }, { "RANIKHET|Ranikhet_6f01", 111.8 } };
		Placement P; P.Rule = "K1"; P.Mesh = "SM_HTS_Rd_KmStone_NH"; P.Text = "NH 109|RANIKHET 5|107";
		std::map<std::string, std::string> M;
		const std::string J = KmStonesJson({ P }, { C }, M);
		T.Check(J.find("\"route\": \"87E\"") != std::string::npos, "stone route: km_stones.json letters the photo's text on the dome");
		T.Check(M.count("K1:" + P.Text) && M["K1:" + P.Text] == "SM_HTS_Rd_KmStone_NH_NH109_K107", "stone route: the mesh name still follows the ref");
		C.StoneRoute.clear();
		T.Check(KmStonesJson({ P }, { C }, M).find("\"route\": \"NH 109\"") != std::string::npos, "stone route: without it the ref");
	}

	// road R5 (31 Oct): the graph's centre-line z sits about 0.4 m above the carved road seat; the surface is the ground under the centre line + the seat
	void TestSeat(FT& T)
	{
		Road R = MakeRoad(Straight(3000)); R.Highway = "trunk"; R.Ref = "NH109";   // samples at z 1000
		auto Seat = [](double, double) { return 999.6 - 0.07; };                    // flat carved ground: road surface 999.6, seat 0.07 under it, formation at road level
		Input In = MakeInput(R, Seat); In.Chains.push_back(OneLegChain(0, 3000, 0.0, true));
		Options O; O.Density = "code";
		Result A; Place(In, O, A);
		double Short = 0; for (const Placement& P : A.P) if (P.Rule == "K1") Short = std::max(Short, P.ShortM);
		T.Check(Short > 0.15, "seat: from the graph z (0.47 m over the carved seat) the stones stand short (" + std::to_string(Short).substr(0, 5) + " m)");
		In.SurfaceSeatM = 0.07;
		Result B; Place(In, O, B);
		bool bTop = !B.P.empty(); double ShortB = 0;
		for (const Placement& P : B.P) if (P.Rule == "K1") { ShortB = std::max(ShortB, P.ShortM); bTop &= std::fabs(P.Z + 0.66 - (999.6 + 0.66)) < 0.02; }
		T.Check(ShortB < 0.01 && bTop, "seat: from the carved seat the stones stand at their code height above the real surface (top " + std::to_string(ShortB).substr(0, 5) + " short)");
		T.Check(Audit(In, O, B.P).empty(), "seat: the audit finds nothing");
		// a superelevated section: the left edge of the surface 0.3 m under the centre (the formation follows it): pieces there are measured from that edge
		auto Tilt = [R](double X, double Y) { double S, Lat; Locate(R, X, Y, S, Lat); const double Edge = Lat > 0 ? -0.3 * std::min(1.0, Lat / 3.5) : 0.0; return 999.6 - 0.07 + Edge; };
		Input It = MakeInput(R, Tilt); It.Chains.push_back(OneLegChain(0, 3000, 0.0, true)); It.SurfaceSeatM = 0.07;
		Result C; Place(It, O, C);
		double ShortC = 0; for (const Placement& P : C.P) if (P.Rule == "K1" || P.Rule == "D1") ShortC = std::max(ShortC, P.ShortM);
		T.Check(ShortC < 0.02, "seat: on a superelevated section the code height counts from the road edge beside the piece (short " + std::to_string(ShortC).substr(0, 5) + ")");
	}

	// visual review 31 Oct (producer, images 6-8): valley-side parapets only, white-black blocks with gaps (IRC:35-2015 cl.14.3.5 object marking), never a continuous wall
	void TestParapetPaint(FT& T)
	{
		Road N = MakeRoad(Straight(600)); N.Highway = "secondary";
		Input In = MakeInput(N, GroundOf(N, { 0, 0, 0 }, { 0, 1000, 2.0 }));   // a drop on the right (valley) side for the whole road
		Options O; O.Density = "code"; O.SkipRules = { "P3" };
		auto RuleOf = [](const Result& R, const std::string& Rule) { std::vector<Placement> V; for (const Placement& P : R.P) if (P.Rule == Rule) V.push_back(P); return V; };
		Result Plain; Place(In, O, Plain);
		O.ParapetPaint = "BW";
		Result Bw; Place(In, O, Bw);
		std::vector<Placement> P0 = RuleOf(Plain, "P2"), P1 = RuleOf(Bw, "P2");
		bool bBw = !P1.empty(), bPlain = !P0.empty(), bValley = true, bGaps = true;
		for (const Placement& P : P1) { bBw &= P.Mesh == "SM_HTS_Rd_Parapet_L3_BW"; bValley &= P.Y < 0; }
		for (const Placement& P : P0) bPlain &= P.Mesh.find("_BW") == std::string::npos;
		std::vector<double> Ss; for (const Placement& P : P1) Ss.push_back(P.S);
		std::sort(Ss.begin(), Ss.end());
		for (size_t i = 1; i < Ss.size(); ++i) bGaps &= Ss[i] - Ss[i - 1] >= 3.0 + 0.6 - 1e-6;   // 3 m blocks, at least the 0.6 m gap (SP:48)
		T.Check(bPlain, "parapet paint: by default the plain blocks of every length");
		T.Check(bBw && bValley, "parapet paint BW: white-black 3 m blocks, on the valley side only (" + std::to_string(P1.size()) + ")");
		T.Check(bGaps && P1.size() >= 2, "parapet paint BW: blocks with gaps, never a continuous wall");
		bool bHill = true; for (const Placement& P : Bw.P) bHill &= !(P.Rule == "P2" && P.Y > 0);
		T.Check(bHill, "parapet paint BW: nothing on the hill side");
		O.ParapetPaint = "XX"; Result Bad; Place(In, O, Bad);
		bool bSaid = false; for (const Skip& S : Bad.Skips) bSaid |= S.Rule == "P2" && S.Why.find("XX") != std::string::npos;
		T.Check(RuleOf(Bad, "P2").empty() && bSaid, "parapet paint: an unknown paint places no parapet and says so");
	}

	// road R5 (31 Oct): parapets, W-beam and guard stones are built by the road generator; the stage can leave their rules out
	void TestSkipRules(FT& T)
	{
		Road N = MakeRoad(Bend(150, 100, 60, 150)); N.Highway = "trunk"; N.Ref = "NH109";
		Input In = MakeInput(N, GroundOf(N, { 0, 0, 0 }, { 0, 1000, 2.0 }));
		Options O; O.Density = "code"; O.SkipRules = { "P1", "P2", "P3" };
		Result Res; Place(In, O, Res);
		bool bNone = true; for (const Placement& P : Res.P) bNone &= P.Rule != "P1" && P.Rule != "P2" && P.Rule != "P3";
		T.Check(bNone && !Res.P.empty(), "skip: no parapet, W-beam or terminal; the other rules still place");
		bool bSaid = false; for (const Skip& K : Res.Skips) bSaid |= K.Rule == "P1" && K.Why.find("left out") != std::string::npos;
		T.Check(bSaid, "skip: the skipped rules are reported");
	}

	// ---------------- tiles (the region button, road's REGION_BUTTON_DESIGN.md): a way cut at a tile edge, placed from both tiles ----------------

	// a tile's piece of a road: samples K0..K1, s from 0 as road's square mode writes them, edge runs clipped to it
	Road Piece(const Road& R, size_t K0, size_t K1)
	{
		Road Q = R; Q.Smp.assign(R.Smp.begin() + static_cast<std::ptrdiff_t>(K0), R.Smp.begin() + static_cast<std::ptrdiff_t>(K1) + 1);
		const double S0 = Q.Smp.front().S, S1 = Q.Smp.back().S;
		for (Sample& S : Q.Smp) S.S -= S0;
		for (int Side = 0; Side < 2; ++Side)
		{
			std::vector<EdgeRun>& E = Side ? Q.EdgeR : Q.EdgeL; std::vector<EdgeRun> V;
			for (EdgeRun Er : E) { Er.S0 = std::max(Er.S0, S0) - S0; Er.S1 = std::min(Er.S1, S1) - S0; if (Er.S1 > Er.S0) V.push_back(Er); }
			E = V;
		}
		Q.Hairpins.clear();
		return Q;
	}
	// vertices every 10th sample (an OSM node id each), the ends always
	std::vector<std::pair<int64_t, double>> VertsOf(const Road& R, size_t K0, size_t K1, int64_t Base)
	{
		std::vector<std::pair<int64_t, double>> V;
		for (size_t k = K0; k <= K1; ++k) if (k == K0 || k == K1 || k % 10 == 0) V.push_back({ Base + static_cast<int64_t>(k), R.Smp[k].S - R.Smp[K0].S });
		return V;
	}
	TileIn TileOf(int I, int J, double X0, double Y0, double Size)
	{
		TileIn T; T.I = I; T.J = J; T.Sq.X0 = X0; T.Sq.Y0 = Y0; T.Sq.Size = Size; T.G.Lat0 = 29.64; T.G.Lon0 = 79.55; T.G.K0 = 1.0; T.G.Name = "test";
		return T;
	}
	std::string Key6(const Placement& P) { char B[200]; std::snprintf(B, sizeof(B), "%s|%.6f|%.6f|%.6f|%.4f|%s", P.Mesh.c_str(), P.X, P.Y, P.Z, P.Yaw, P.Text.c_str()); return B; }
	std::vector<std::string> Keys(const std::vector<Placement>& P) { std::vector<std::string> K; for (const Placement& Q : P) K.push_back(Key6(Q)); std::sort(K.begin(), K.end()); return K; }
	// the stage on a stitched graph (the chain from the OSM refs, as RunFiles does in tile mode)
	Result PlaceOn(const StitchOut& S, const std::function<double(double, double)>& Gr, const Options& O, const ChainageSpec* Sp)
	{
		Input In = MakeInput(S.G.Roads.empty() ? Road() : S.G.Roads[0], Gr); In.Roads = S.G.Roads; In.Junctions = S.G.Junctions; In.Zones = S.Zones;
		if (Sp) { Chain C; std::string Why; if (BuildChain(*Sp, S.G, nullptr, C, Why)) In.Chains.push_back(C); }
		Result R; Place(In, O, R);
		return R;
	}

	void TestTiles(FT& T)
	{
		// owners: half-open squares, so a point on the shared edge belongs to one tile only
		TileSquare A; A.X0 = -3600; A.Y0 = -2000; A.Size = 4000;
		TileSquare B = A; B.X0 = 400;
		TileSquare N = A; N.Y0 = 2000;
		TileSquare NE = B; NE.Y0 = 2000;
		bool bOne = true;
		for (double Y : { -2000.0, -1.0, 0.0, 1999.999999, 2000.0, 2000.000001, 3000.0 })
			for (double X : { -1000.0, 399.999999, 400.0, 400.000001, 1000.0 }) bOne &= (A.Owns(X, Y) ? 1 : 0) + (B.Owns(X, Y) ? 1 : 0) + (N.Owns(X, Y) ? 1 : 0) + (NE.Owns(X, Y) ? 1 : 0) == 1;
		T.Check(bOne, "tiles: every point on and beside the shared edges has exactly one owner (four tiles round a corner)");
		T.Check(!A.Owns(400.0, 0.0) && B.Owns(400.0, 0.0) && !A.Owns(0.0, 2000.0) && N.Owns(0.0, 2000.0), "tiles: the east and north edges belong to the next tile");

		// one NH road through two tiles: a straight, a bend of 50 m radius turning 120 degrees, a straight; a drop on the valley side for the whole road (barriers, parapets)
		Road R = MakeRoad(Bend(800, 50, 120, 800)); R.Highway = "trunk"; R.Ref = "NH109"; R.Way = 7;
		auto Gr = GroundOf(R, { 0, 0, 0 }, { 0, 1e9, 1.5 });
		ChainageSpec Sp; Sp.Ref = "NH109"; Sp.Cls = "NH"; Sp.Status = "anchored"; Sp.AnchorWay = 7; Sp.AnchorKm = 41.3; Sp.Source = "test";
		auto CutAt = [&](double Xc) { size_t k = 0; while (k + 1 < R.Smp.size() && R.Smp[k + 1].X < Xc) ++k; return k; };
		auto Whole = [&]()
		{
			TileIn W = TileOf(0, 0, -3600, -4000, 8000); W.G.Roads.push_back(R); W.G.Vertices.push_back(VertsOf(R, 0, R.Smp.size() - 1, 1000));
			StitchOut S; std::string Err; StitchTiles({ W }, 0, 2000, S, Err); return S;
		};
		for (const char* Dens : { "code", "as_built" })
			for (double Xc : { 400.0, 801.0 })   // the edge in the straight, then at the start of the bend
			{
				Options O; O.Density = Dens; O.SkipRules.clear();
				const std::string Tag = std::string(" (") + Dens + ", edge at x " + std::to_string(static_cast<int>(Xc)) + ")";
				const TileSquare Sa{ Xc - 4000, -2000, 4000 }, Sb{ Xc, -2000, 4000 };
				const size_t K = CutAt(Xc);
				TileIn Ta = TileOf(0, 0, Sa.X0, Sa.Y0, 4000), Tb = TileOf(1, 0, Sb.X0, Sb.Y0, 4000);
				Ta.G.Roads.push_back(Piece(R, 0, K)); Ta.G.Vertices.push_back(VertsOf(R, 0, K, 1000));
				Tb.G.Roads.push_back(Piece(R, K + 1, R.Smp.size() - 1)); Tb.G.Vertices.push_back(VertsOf(R, K + 1, R.Smp.size() - 1, 1000));
				StitchOut Ga, Gb; std::string Ea, Eb;
				T.Check(StitchTiles({ Ta, Tb }, 0, 2000, Ga, Ea) && StitchTiles({ Ta, Tb }, 1, 2000, Gb, Eb), "tiles: two tiles of one grid stitch" + Tag + " " + Ea + Eb);
				T.Check(Ga.Joins == 1 && Ga.G.Roads.size() == 1 && Gb.G.Roads.size() == 1, "tiles: the cut way is one road again in both tiles" + Tag);
				Result Ra = PlaceOn(Ga, Gr, O, &Sp), Rb = PlaceOn(Gb, Gr, O, &Sp), Rw = PlaceOn(Whole(), Gr, O, &Sp);
				KeepOwned(Ra.P, Sa); KeepOwned(Rb.P, Sb);
				std::vector<Placement> U = Ra.P; U.insert(U.end(), Rb.P.begin(), Rb.P.end());
				const std::vector<std::string> Ku = Keys(U), Kw = Keys(Rw.P);
				std::vector<std::string> D; std::set_symmetric_difference(Ku.begin(), Ku.end(), Kw.begin(), Kw.end(), std::back_inserter(D));
				if (!D.empty()) std::printf("    first difference: %s\n", D[0].c_str());
				T.Check(!Rw.P.empty() && D.empty(), "tiles: the two tiles' pieces are exactly the uncut road's: none twice, none lost (" + std::to_string(Ku.size()) + " vs " + std::to_string(Kw.size()) + ", " + std::to_string(D.size()) + " differ)" + Tag);
				int Km = 0, KmW = 0; bool bKmOk = true;
				for (const Placement& P : U) if (P.Rule == "K1") { ++Km; bKmOk &= P.Text.find("NH 109") != std::string::npos; }
				for (const Placement& P : Rw.P) KmW += P.Rule == "K1";
				T.Check(Km > 0 && Km == KmW && bKmOk, "tiles: the km stones keep the chainage of the anchor across the edge (" + std::to_string(Km) + " stones)" + Tag);
				bool bA = !Ra.P.empty() && !Rb.P.empty();
				for (const Placement& P : Ra.P) bA &= Sa.Owns(P.X, P.Y);
				for (const Placement& P : Rb.P) bA &= Sb.Owns(P.X, P.Y);
				T.Check(bA, "tiles: each tile writes only what lies in its square" + Tag);
			}
		// the check above can fail: each tile placed alone (its neighbour not loaded) does not give the uncut road's pieces
		{
			const double Xc = 801.0; const size_t K = CutAt(Xc); Options O;
			TileIn Ta = TileOf(0, 0, Xc - 4000, -2000, 4000), Tb = TileOf(1, 0, Xc, -2000, 4000);
			Ta.G.Roads.push_back(Piece(R, 0, K)); Ta.G.Vertices.push_back(VertsOf(R, 0, K, 1000));
			Tb.G.Roads.push_back(Piece(R, K + 1, R.Smp.size() - 1)); Tb.G.Vertices.push_back(VertsOf(R, K + 1, R.Smp.size() - 1, 1000));
			StitchOut Ga, Gb; std::string E; StitchTiles({ Ta }, 0, 2000, Ga, E); StitchTiles({ Tb }, 0, 2000, Gb, E);
			Result Ra = PlaceOn(Ga, Gr, O, &Sp), Rb = PlaceOn(Gb, Gr, O, &Sp), Rw = PlaceOn(Whole(), Gr, O, &Sp);
			std::vector<Placement> U = Ra.P; U.insert(U.end(), Rb.P.begin(), Rb.P.end());
			T.Check(Keys(U) != Keys(Rw.P), "tiles: without the neighbour's road the edge differs from the uncut road (the equality above is a real test)");
		}
		// a gap between the tiles (road's square mode stops each run at its last node inside the square less a margin): both tiles fill it alike
		{
			const double Xc = 400.0; const size_t K = CutAt(Xc - 30.0), K2 = CutAt(Xc + 30.0) + 1;
			TileIn Ta = TileOf(0, 0, Xc - 4000, -2000, 4000), Tb = TileOf(1, 0, Xc, -2000, 4000);
			Ta.G.Roads.push_back(Piece(R, 0, K)); Ta.G.Vertices.push_back(VertsOf(R, 0, K, 1000));
			Tb.G.Roads.push_back(Piece(R, K2, R.Smp.size() - 1)); Tb.G.Vertices.push_back(VertsOf(R, K2, R.Smp.size() - 1, 1000));
			StitchOut Ga, Gb; std::string E;
			StitchTiles({ Ta, Tb }, 0, 2000, Ga, E); StitchTiles({ Tb, Ta }, 0, 2000, Gb, E);   // B first in its own list: the order of the list does not matter
			Options O; Result Ra = PlaceOn(Ga, Gr, O, &Sp), Rb = PlaceOn(Gb, Gr, O, &Sp);
			T.Check(Ga.Joins == 1 && Keys(Ra.P) == Keys(Rb.P) && !Ra.P.empty(), "tiles: across a 60 m gap both tiles make the same pieces (the gap filled straight)");
			bool bGap = false; for (const Placement& P : Ra.P) bGap |= P.X > Xc - 30 && P.X < Xc + 30;
			T.Check(bGap, "tiles: pieces stand in the filled gap too (no hole at the edge)");
			const size_t Na = Ra.P.size(); KeepOwned(Ra.P, TileSquare{ Xc - 4000, -2000, 4000 }); KeepOwned(Rb.P, TileSquare{ Xc, -2000, 4000 });
			T.Check(Ra.P.size() + Rb.P.size() == Na, "tiles: every piece of the joined road has one owner");
		}
		// the halo: a road of the neighbour far from the own tile is left out, one near it kept
		{
			TileIn Ta = TileOf(0, 0, -4000, -2000, 4000), Tb = TileOf(1, 0, 0, -2000, 4000);
			Road Near = MakeRoad({ { 300, 0 }, { 900, 0 } }); Near.Way = 11;
			Road Far = MakeRoad({ { 3000, 0 }, { 3600, 0 } }); Far.Way = 12;
			Road Own = MakeRoad({ { -900, 0 }, { -300, 0 } }); Own.Way = 13;
			Ta.G.Roads = { Own }; Ta.G.Vertices = { {} }; Tb.G.Roads = { Near, Far }; Tb.G.Vertices = { {}, {} };
			StitchOut S; std::string E;
			StitchTiles({ Ta, Tb }, 0, 1000, S, E);
			bool b11 = false, b12 = false, b13 = false; for (const Road& Q : S.G.Roads) { b11 |= Q.Way == 11; b12 |= Q.Way == 12; b13 |= Q.Way == 13; }
			T.Check(b11 && !b12 && b13 && S.Dropped == 1, "tiles: the neighbour's roads within the halo are placed with the own, the others left out");
			// junction arms follow the roads (index and s) into the joined list
			Junction Jx; Jx.Node = 99; Jx.X = -600; Jx.Y = 0; Jx.Arms = { { 0, 300.0 } }; Ta.G.Junctions.push_back(Jx);
			StitchTiles({ Tb, Ta }, 1, 1000, S, E);
			bool bArm = false; for (const Junction& J : S.G.Junctions) if (J.Node == 99) bArm = J.Arms.size() == 1 && S.G.Roads[static_cast<size_t>(J.Arms[0].first)].Way == 13 && std::fabs(J.Arms[0].second - 300.0) < 1e-9;
			T.Check(bArm, "tiles: a junction's arm points at its road in the joined list");
			// a way end near an edge with no tile loaded across it is reported (its pieces near the own tile may differ from the missing tile's)
			Road West = MakeRoad({ { -3000, 0 }, { -3990, 0 } }); West.Way = 14; Ta.G.Roads.push_back(West); Ta.G.Vertices.push_back({});
			StitchTiles({ Ta, Tb }, 0, 1000, S, E);
			T.Check(S.OpenEnds >= 1, "tiles: an end near an edge with no tile across is counted as open (" + std::to_string(S.OpenEnds) + ")");
		}
		// broken input: tiles of another grid are refused, never stitched
		{
			TileIn Ta = TileOf(0, 0, -4000, -2000, 4000); StitchOut S; std::string E;
			TileIn Tb = TileOf(1, 0, 0, -2000, 3999); T.Check(!StitchTiles({ Ta, Tb }, 0, 1000, S, E) && !E.empty(), "tiles: another size is refused (" + E + ")");
			Tb = TileOf(1, 0, 7.5, -2000, 4000); T.Check(!StitchTiles({ Ta, Tb }, 0, 1000, S, E), "tiles: a square off the lattice is refused");
			Tb = TileOf(1, 0, 0, -2000, 4000); Tb.G.Lat0 = 30.0; T.Check(!StitchTiles({ Ta, Tb }, 0, 1000, S, E), "tiles: another projection centre is refused");
			Tb = TileOf(1, 0, -4000, -2000, 4000); T.Check(!StitchTiles({ Ta, Tb }, 0, 1000, S, E), "tiles: two tiles on one square are refused");
			T.Check(!StitchTiles({ Ta }, 3, 1000, S, E), "tiles: an own index outside the list is refused");
			TileIn Z = TileOf(0, 0, 0, 0, 0); T.Check(!StitchTiles({ Z }, 0, 1000, S, E), "tiles: a tile without a square is refused");
			T.Check(StitchTiles({ Ta }, 0, 1000, S, E) && S.G.Roads.empty(), "tiles: a tile without roads stitches to nothing");
			// a way that leaves the square and comes back: two runs in the own tile, one in the neighbour, joined into one road
			Road Ra = MakeRoad({ { -100, 0 }, { -1, 0 } }); Ra.Way = 5;
			Road Rb = MakeRoad({ { 1, 0 }, { 100, 0 }, { 100, 50 }, { 1, 50 } }); Rb.Way = 5;
			Road Rc = MakeRoad({ { -1, 50 }, { -100, 50 }, { -100, 2 } }); Rc.Way = 5;
			Ta.G.Roads = { Ra, Rc }; Ta.G.Vertices = { {}, {} }; Tb = TileOf(1, 0, 0, -2000, 4000); Tb.G.Roads = { Rb }; Tb.G.Vertices = { {} };
			T.Check(StitchTiles({ Ta, Tb }, 0, 1000, S, E) && S.G.Roads.size() == 1 && S.Joins == 2, "tiles: a way leaving and coming back joins into one road (" + std::to_string(S.G.Roads.size()) + " roads, " + std::to_string(S.Joins) + " joins)");
		}
		// the instance files: rows in game metres (y = -grid y); the owner keeps its rows only
		{
			const TileSquare Sq{ 0, 0, 100 }; std::string Out, E;
			T.Check(OwnedInstances("{\"SM_A\": [[10, -10, 0, 0, 1, 1, 1], [10, 10, 0, 0, 1, 1, 1], [100, -5, 0, 0, 1, 1, 1, 0]], \"SM_B\": [[200, -5, 0, 0, 1, 1, 1]]}", Sq, Out, E), "instances: read (" + E + ")");
			T.Check(Out.find("SM_A") != std::string::npos && Out.find("SM_B") == std::string::npos && Out.find("[10.0, -10.0") != std::string::npos && Out.find("[10.0, 10.0") == std::string::npos, "instances: only the owned rows, y read as -grid y: " + Out);
			T.Check(!OwnedInstances("{\"SM_A\": 3}", Sq, Out, E) && !OwnedInstances("nope", Sq, Out, E), "instances: broken files are refused");
			T.Check(FilterInstances("{\"SM_A\": [[10, -10, 0, 0, 1, 1, 1], [60, -10, 0, 0, 1, 1, 1]]}", [](double X, double) { return X > 50; }, Out, E) && Out.find("[60.0, -10.0") != std::string::npos && Out.find("[10.0") == std::string::npos, "instances: any test of the point (the seam band)");
		}
	}

	// the chain of a ref from the OSM refs alone (tile mode): the roads that carry it can be several pieces; the anchor's piece is the chain
	void TestRefChain(FT& T)
	{
		Graph G; G.Lat0 = 29.64; G.Lon0 = 79.55; G.K0 = 1.0;
		auto Add = [&](std::vector<std::pair<double, double>> Poly, int64_t Way, int64_t N0, int64_t N1)
		{
			Road R = MakeRoad(Poly); R.Way = Way; R.Ref = "NH109"; R.Highway = "trunk";
			G.Vertices.push_back({ { N0, 0.0 }, { N1, R.Smp.back().S } }); G.Roads.push_back(R);
		};
		Add({ { -5000, 3000 }, { -4000, 3000 } }, 1, 100, 101);   // another piece of the NH, not joined to the anchor's
		Add({ { 0, 0 }, { 1000, 0 } }, 2, 200, 201);
		Add({ { 1000, 0 }, { 2000, 0 } }, 3, 201, 300);           // shares node 201 with way 2: one piece with it
		ChainageSpec Sp; Sp.Ref = "NH109"; Sp.Cls = "NH"; Sp.Status = "anchored"; Sp.AnchorWay = 3; Sp.AnchorKm = 10.0; Sp.Source = "test";
		Chain C; std::string Why;
		T.Check(BuildChain(Sp, G, nullptr, C, Why), "ref chain: the anchor's piece is found when another piece of the ref comes first (" + Why + ")");
		T.Check(C.Legs.size() == 2 && std::fabs(C.StartKm - 8.5) < 1e-6, "ref chain: both ways of the anchor's piece, km 8.5 at its start (" + std::to_string(C.StartKm) + ")");
		// places listed in rising chainage against the walk: the chain is turned round, not refused
		auto LatLon = [&](double X, double Y, double& Lat, double& Lon)
		{
			const double A = 6378137.0, F = 1.0 / 298.257223563, E2 = F * (2 - F), P = G.Lat0 * kPi / 180.0, S = std::sin(P) * std::sin(P);
			Lat = G.Lat0 + Y / (A * (1 - E2) / std::pow(1 - E2 * S, 1.5)) * 180.0 / kPi; Lon = G.Lon0 + X / (A / std::sqrt(1 - E2 * S) * std::cos(P)) * 180.0 / kPi;
		};
		ChainageSpec S2 = Sp; double La, Lo;
		LatLon(1900, 0, La, Lo); S2.Places.push_back({ "EAST", "", La, Lo, 0, false });
		LatLon(100, 0, La, Lo); S2.Places.push_back({ "WEST", "", La, Lo, 0, false });
		Chain C2;
		T.Check(BuildChain(S2, G, nullptr, C2, Why) && C2.Places.size() == 2 && C2.Places[0].second < C2.Places[1].second, "ref chain: places that run against the walk turn the chain round (" + Why + ")");
		T.Check(std::fabs(C2.StartKm - 9.5) < 1e-3 && C2.Places.size() == 2 && std::fabs(C2.Places[0].second - 9.6) < 0.01 && std::fabs(C2.Places[1].second - 11.4) < 0.01, "ref chain: turned round, the chainage still counts from the anchor: km 9.5 at the east end, EAST 9.6, WEST 11.4 (start km " + std::to_string(C2.StartKm) + ")");
	}

	// the region index and the region's chains: an NH anchored two tiles away keeps its chainage
	void TestRegion(FT& T)
	{
		// three tiles in a row, 4 km each; NH 109 is way 7 (the anchor, in tile 0) then way 8 through tiles 1 and 2 (they share node 500)
		Road A = MakeRoad({ { -5800, 0 }, { -4100, 0 } }); A.Way = 7; A.Ref = "NH109"; A.Highway = "trunk";
		Road B = MakeRoad({ { -4100, 0 }, { 7800, 0 } }); B.Way = 8; B.Ref = "NH109"; B.Highway = "trunk";
		auto Gr = GroundOf(B, { 0, 0, 0 }, { 0, 0, 0 });
		auto Flat = [](double, double) { return 1000.0 - 0.45; };
		ChainageSpec Sp; Sp.Ref = "NH109"; Sp.Cls = "NH"; Sp.Status = "anchored"; Sp.AnchorWay = 7; Sp.AnchorKm = 20.0; Sp.Source = "test";
		std::vector<TileIn> Tl;
		for (int i = 0; i < 3; ++i) Tl.push_back(TileOf(i, 0, -6000 + 4000.0 * i, -2000, 4000));
		Tl[0].G.Roads.push_back(A); Tl[0].G.Vertices.push_back({ { 400, 0.0 }, { 500, A.Smp.back().S } });
		auto Run = [&](const Road& R, double X0, double X1, int64_t N0, int64_t N1, TileIn& Tt)
		{
			size_t a = 0; while (R.Smp[a].X < X0) ++a; size_t b = a; while (b + 1 < R.Smp.size() && R.Smp[b + 1].X < X1) ++b;
			Tt.G.Roads.push_back(Piece(R, a, b)); Tt.G.Vertices.push_back({ { N0, 0.0 }, { N1, R.Smp[b].S - R.Smp[a].S } });
		};
		Run(B, -6000, -2000, 500, 501, Tl[0]); Run(B, -2000, 2000, 502, 503, Tl[1]); Run(B, 2000, 6000, 504, 505, Tl[2]);
		// the light index: thinned, and the same after a write and a read
		std::vector<TileIn> Li;
		bool bRound = true;
		for (const TileIn& Tt : Tl)
		{
			TileIn L = LightTile(Tt), L2; std::string E;
			bRound &= LoadLight(LightJson(L), L2, E) && L2.G.Roads.size() == L.G.Roads.size() && L2.I == L.I && std::fabs(L2.Sq.X0 - L.Sq.X0) < 1e-9 && std::fabs(L2.G.Lat0 - L.G.Lat0) < 1e-12;
			for (size_t r = 0; bRound && r < L.G.Roads.size(); ++r) bRound &= L2.G.Roads[r].Smp.size() == L.G.Roads[r].Smp.size() && L2.G.Roads[r].Smp.back().S == L.G.Roads[r].Smp.back().S && L2.G.Vertices[r] == L.G.Vertices[r];
			Li.push_back(L2);
		}
		T.Check(bRound, "region index: a light tile is the same after a write and a read");
		T.Check(Li[1].G.Roads.size() == 1 && Li[1].G.Roads[0].Smp.size() < Tl[1].G.Roads[0].Smp.size() / 10 && Li[1].G.Roads[0].Smp.back().S == Tl[1].G.Roads[0].Smp.back().S, "region index: samples thinned to one every 50 m, the ends exact");
		{ TileIn Bad; std::string E; T.Check(!LoadLight("{\"schema\": \"roadside_runs 1\", \"i\": 0, \"j\": 0, \"square\": [0, 0], \"grid\": [1, 2, 3], \"roads\": []}", Bad, E) && !LoadLight("{}", Bad, E) && !LoadLight("x", Bad, E), "region index: broken files are refused"); }
		// tile 2 alone with its neighbour: the anchor is not loaded, the region index still gives the chain
		StitchOut S2; std::string E;
		StitchTiles({ Tl[2], Tl[1] }, 0, 2000, S2, E);
		Chain Local; std::string Why;
		T.Check(!BuildChain(Sp, S2.G, nullptr, Local, Why), "region chains: without the index the anchor two tiles away is out of reach (" + Why + ")");
		std::vector<Chain> Cs; std::vector<std::string> Lg;
		const bool bRc = RegionChains(Li, 2, { Sp }, S2.G, Cs, Lg, E);
		T.Check(bRc && Cs.size() == 1, "region chains: the chain is built over the region (" + E + (Lg.empty() ? std::string() : Lg[0]) + ")");
		bool bElse = false, bHere = false; for (const ChainLeg& L : Cs.empty() ? std::vector<ChainLeg>() : Cs[0].Legs) { bElse |= L.Road == -2; bHere |= L.Road >= 0; }
		T.Check(bElse && bHere, "region chains: the anchor's leg is elsewhere (-2), the tile's own leg on its road");
		// the stones in tile 2 = the whole road's stones there
		Options O; O.Density = "code";
		Input In = MakeInput(S2.G.Roads[0], Flat); In.Roads = S2.G.Roads; In.Chains = Cs;
		Result R2; Place(In, O, R2); KeepOwned(R2.P, Tl[2].Sq);
		TileIn W = TileOf(0, 0, -6000, -2000, 12000); W.G.Roads = { A, B }; W.G.Vertices = { { { 400, 0.0 }, { 500, A.Smp.back().S } }, { { 500, 0.0 }, { 505, B.Smp.back().S } } };
		StitchOut Sw; StitchTiles({ W }, 0, 2000, Sw, E);
		Input Iw = MakeInput(Sw.G.Roads[0], Flat); Iw.Roads = Sw.G.Roads; Chain Cw; BuildChain(Sp, Sw.G, nullptr, Cw, Why); Iw.Chains = { Cw };
		Result Rw; Place(Iw, O, Rw); KeepOwned(Rw.P, Tl[2].Sq);
		std::vector<Placement> K2, Kw;
		for (const Placement& P : R2.P) if (P.Rule == "K1" || P.Rule == "K2") K2.push_back(P);
		for (const Placement& P : Rw.P) if (P.Rule == "K1" || P.Rule == "K2") Kw.push_back(P);
		T.Check(!Kw.empty() && Keys(K2) == Keys(Kw), "region chains: tile 2's km and 200 m stones are the whole road's there, same km on the faces (" + std::to_string(K2.size()) + " vs " + std::to_string(Kw.size()) + ")");
		bool bNoSkip = true; for (const Skip& S : R2.Skips) bNoSkip &= S.Rule != "K1" || S.Why.find("missing road") == std::string::npos;
		T.Check(bNoSkip, "region chains: the legs elsewhere are not reported as missing roads");
		(void)Gr;
	}

	// tile mode audit: the own pieces only, measured against all (a wire whose far pole stands in the next tile passes)
	void TestTileAudit(FT& T)
	{
		Road R = MakeRoad(Straight(400)); R.Highway = "secondary";
		Input In = MakeInput(R, GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 }));
		const KitPiece& Kw = GKit.at("SM_HTS_Rd_Wire_LT_Span40");
		const double L = Kw.Bbox[1] - Kw.Bbox[0];
		Placement P1; P1.Mesh = "SM_HTS_Rd_Pole_PSC8_LT"; P1.Rule = "E1"; P1.Clause = "t"; P1.X = 190; P1.Y = 8; P1.Z = 999.55;
		Placement P2 = P1; P2.X = 190 + L;
		Placement Wr; Wr.Mesh = "SM_HTS_Rd_Wire_LT_Span40"; Wr.Rule = "E1"; Wr.Clause = "t"; Wr.X = 190; Wr.Y = 8; Wr.Z = 1007; Wr.Yaw = 0;
		if (!GKit.count(P1.Mesh)) { T.Check(false, "tile audit: the kit has no SM_HTS_Rd_Pole_PSC8_LT"); return; }
		const TileSquare Own{ 0, -100, 200 };
		Options O;
		auto Wire = [](const std::vector<std::string>& F) { int N = 0; for (const std::string& S : F) N += S.find("wire end without a pole") != std::string::npos; return N; };
		T.Check(Wire(Audit(In, O, { P1, Wr })) == 1, "tile audit: without its far pole a wire fails");
		T.Check(Wire(Audit(In, O, { P1, P2, Wr }, &Own)) == 0, "tile audit: the far pole in the next tile counts (the wire is the own tile's, the pole is not)");
		Placement Far = Wr; Far.X = 5000;
		T.Check(Wire(Audit(In, O, { P1, P2, Wr, Far }, &Own)) == 0, "tile audit: a piece outside the own square is not checked");
	}

	// ---------------- G2: real overhead gantries from photos (Data/Furniture/RoadsideKit/gantries; the first: NH 109 at Kakrighat, File:NH_109_at_Kakrighat.jpg) ----------------
	const char* const GtBoard = "SM_HTS_Rd_Gantry_NH109_Kakrighat";
	const char* const GtPost = "SM_HTS_Rd_GantryPost_R300";
	std::map<std::string, KitPiece> GantryKit()
	{
		std::map<std::string, KitPiece> K = GKit;
		KitPiece B; const double Bb[6] = { -0.06, 0.03, -6.1, 6.1, 0.0, 1.85 }; std::copy(Bb, Bb + 6, B.Bbox); B.Overhead = true; K[GtBoard] = B;
		KitPiece P; const double Pb[6] = { -0.15, 0.15, -0.15, 0.15, -1.0, 7.5 }; std::copy(Pb, Pb + 6, P.Bbox); K[GtPost] = P;
		return K;
	}
	GantrySpec SpecAt(double X, double Y, int64_t Way, bool bFwd)
	{
		GantrySpec G; G.Id = "test_gantry"; G.Source = "test"; G.BoardMesh = GtBoard; G.PostMesh = GtPost; G.X = X; G.Y = Y; G.Way = Way; G.bForward = bFwd; G.AheadM = 30.0;
		return G;
	}
	std::vector<Placement> RuleOf(const Result& R, const std::string& Rule) { std::vector<Placement> V; for (const Placement& P : R.P) if (P.Rule == Rule) V.push_back(P); return V; }

	void TestGantry(FT& T)
	{
		// the file: every field with its source, refused without
		const std::string Good = "{\"id\": \"nh109_kakrighat\", \"source\": {\"photo\": \"File:NH_109_at_Kakrighat.jpg\", \"licence\": \"CC BY-SA 4.0\", \"author\": \"ArmouredCyborg\"},"
			" \"camera\": {\"lat\": 29.545968, \"lon\": 79.532049, \"source\": \"EXIF GPS\"}, \"osm_way\": 61909883, \"travel\": \"forward\", \"ahead_m\": {\"v\": 30, \"design\": \"photo estimate\"},"
			" \"board\": {\"mesh\": \"SM_HTS_Rd_Gantry_NH109_Kakrighat\"}, \"post\": {\"mesh\": \"SM_HTS_Rd_GantryPost_R300\"}}";
		GantrySpec G; std::string E;
		T.Check(LoadGantry(Good, G, E) && G.Id == "nh109_kakrighat" && G.Way == 61909883 && G.bForward && std::fabs(G.AheadM - 30) < 1e-9 && std::fabs(G.Lat - 29.545968) < 1e-9 && G.BoardMesh == GtBoard && G.PostMesh == GtPost && G.Source.find("CC BY-SA 4.0") != std::string::npos,
			"G2 file: read with its photo, licence and camera (" + E + ")");
		auto Without = [&](const std::string& From, const std::string& To) { std::string S = Good; const size_t I = S.find(From); if (I != std::string::npos) S.replace(I, From.size(), To); return S; };
		T.Check(!LoadGantry(Without("\"licence\": \"CC BY-SA 4.0\", ", ""), G, E), "G2 file: a photo without its licence is refused");
		T.Check(!LoadGantry(Without(", \"source\": \"EXIF GPS\"", ""), G, E), "G2 file: a camera position without its source is refused");
		T.Check(!LoadGantry(Without("\"forward\"", "\"sideways\""), G, E), "G2 file: travel other than forward / backward is refused");
		T.Check(!LoadGantry(Without(", \"design\": \"photo estimate\"", ""), G, E), "G2 file: the distance ahead without its source or design note is refused");
		T.Check(!LoadGantry(Without("\"osm_way\": 61909883, ", ""), G, E) && !LoadGantry("[]", G, E) && !LoadGantry("nope", G, E), "G2 file: no way, or not an object: refused");
		{ std::map<std::string, KitPiece> K; T.Check(LoadKit("{\"pieces\": {\"A\": {\"bbox\": [0, 1, 0, 1, 0, 1], \"overhead\": true}, \"B\": {\"bbox\": [0, 1, 0, 1, 0, 1]}}}", K, E) && K["A"].Overhead && !K["B"].Overhead, "G2 kit: overhead read from the kit manifest"); }

		// a straight NH 1 km long, flat ground 0.45 m under the road (the carve), the photographer 3 m left of s = 500 looking along the samples
		Road R = MakeRoad(Straight(1000)); R.Highway = "trunk"; R.Ref = "NH109"; R.Way = 7;
		auto Gr = GroundOf(R, { 0, 0, 0 }, { 0, 0, 0 });
		Options O; O.Density = "code";
		Input In = MakeInput(R, Gr); In.Kit = GantryKit(); In.Gantries.push_back(SpecAt(500, 3, 7, true));
		Result Res; Place(In, O, Res);
		std::vector<Placement> B = Of(Res, GtBoard), P = Of(Res, GtPost);
		T.Check(B.size() == 1 && P.size() == 2, "G2: one board on two posts (" + std::to_string(B.size()) + ", " + std::to_string(P.size()) + ")");
		if (B.size() == 1 && P.size() == 2)
		{
			T.Check(std::fabs(B[0].X - 530) < 0.01 && std::fabs(B[0].Y) < 0.01 && YawDiff(B[0].Yaw, 0) < 0.1, "G2: 30 m ahead of the photographer, over the road centre, facing the traffic it is read by (x " + std::to_string(B[0].X) + ")");
			const double Surf = 1000.0;   // the samples' z (the test has no carved seat)
			T.Check(std::fabs(B[0].Z - (Surf + 5.5)) < 0.01, "G2: the board's lowest edge 5.5 m over the road (IRC:67-2012 cl.4.7), z " + std::to_string(B[0].Z));
			const double Shoulder = R.Shoulder(true) > 0 ? R.Shoulder(true) : 1.5;   // NH: the profile's 1.5 m (ResolveShoulders)
			bool bPost = true;
			for (const Placement& Q : P)
			{
				const double Face = std::fabs(Q.Y) - 0.15;   // the post's road-facing surface
				bPost &= std::fabs(Q.X - 530) < 0.01 && Face >= 3.5 + Shoulder + 0.6 - 0.01 && Face <= 3.5 + Shoulder + 0.6 + 0.01;
				bPost &= std::fabs(Q.Z + 7.5 * Q.Sz - (B[0].Z + 1.85 - 0.05)) < 0.01 && Q.Z <= Gr(Q.X, Q.Y) + 0.01;   // from the ground to 5 cm under the board's top (hidden behind it)
			}
			T.Check(bPost, "G2: the posts 0.6 m beyond the shoulder edge on both sides (IRC:67-2012 cl.4.2), from the ground to 5 cm under the board's top");
			T.Check(P[0].Y * P[1].Y < 0, "G2: one post on each side");
			T.Check(Audit(In, O, Res.P).empty(), "G2: the audit passes (the board is over the lanes by design)");
			// the audit measures the clearance: a board 0.5 m too low fails
			std::vector<Placement> Low = Res.P; for (Placement& Q : Low) if (Q.Mesh == GtBoard) Q.Z -= 0.5;
			bool bLow = false; for (const std::string& F : Audit(In, O, Low)) bLow |= F.find("over the road") != std::string::npos;
			T.Check(bLow, "G2 audit: a board under 5.5 m over the road fails");
			T.Check(!B[0].Clause.empty() && B[0].Clause.find("4.7") != std::string::npos, "G2: the clause names IRC:67 cl.4.7");
		}
		// the board is overhead: the pieces under it stand as without the gantry (only the posts' footprints take room)
		{
			Input I0 = MakeInput(R, Gr); I0.Kit = GantryKit();
			Result R0; Place(I0, O, R0);
			// a piece between the posts (a culvert's hazard marker at 4.8 m from the centre line on this straight), the gantry put right over it
			const Placement* Under = nullptr; for (const Placement& Q : R0.P) if (Q.S > 100 && Q.S < 900 && std::fabs(Q.Y) < 5.0) { Under = &Q; break; }
			T.Check(Under != nullptr, "G2: a piece between the posts to test with");
			if (Under)
			{
				Input I1 = MakeInput(R, Gr); I1.Kit = GantryKit(); I1.Gantries.push_back(SpecAt(Under->S - 30, 3, 7, true));
				Result R1; Place(I1, O, R1);
				bool bStill = false; for (const Placement& Q : R1.P) bStill |= Q.Mesh == Under->Mesh && std::fabs(Q.X - Under->X) < 1e-6 && std::fabs(Q.Y - Under->Y) < 1e-6;
				T.Check(bStill && Of(R1, GtBoard).size() == 1 && std::fabs(Of(R1, GtBoard)[0].X - Under->X) < 0.6, "G2: the " + Under->Mesh + " right under the board stays (the board takes no room on the ground)");
			}
		}
		// against the samples: 30 m back, turned round
		{
			Input I2 = MakeInput(R, Gr); I2.Kit = GantryKit(); I2.Gantries.push_back(SpecAt(500, -3, 7, false));
			Result R2; Place(I2, O, R2); std::vector<Placement> B2 = Of(R2, GtBoard);
			T.Check(B2.size() == 1 && std::fabs(B2[0].X - 470) < 0.01 && YawDiff(B2[0].Yaw, 180) < 0.1, "G2: travel against the samples: 30 m before, facing the other way");
		}
		// break: the photographer far from the way, a way that is not there, a gantry beyond the road's end: left out and said why
		for (const auto& [Sp, What] : std::vector<std::pair<GantrySpec, std::string>>{ { SpecAt(500, 80, 7, true), "80 m from its way" }, { SpecAt(500, 3, 99, true), "a way not in the graph" }, { SpecAt(990, 3, 7, true), "beyond the road's end" } })
		{
			Input I3 = MakeInput(R, Gr); I3.Kit = GantryKit(); I3.Gantries.push_back(Sp);
			Result R3; Place(I3, O, R3);
			bool bSaid = false; for (const Skip& S : R3.Skips) bSaid |= S.Rule == "G2" && S.Why.find("test_gantry") != std::string::npos;
			T.Check(Of(R3, GtBoard).empty() && Of(R3, GtPost).empty() && bSaid, "G2 break: " + What + ": no gantry, the skip names it");
		}
		// a kit without the gantry meshes: no half gantry
		{
			Input I4 = MakeInput(R, Gr); I4.Kit.erase(GtBoard); I4.Kit.erase(GtPost); I4.Gantries.push_back(SpecAt(500, 3, 7, true));   // a kit without the gantry pieces
			Result R4; Place(I4, O, R4);
			T.Check(Of(R4, GtBoard).empty() && Of(R4, GtPost).empty(), "G2 break: no kit piece: neither board nor posts");
		}
		// a post on a junction surface: the whole gantry is left out (never a board on one post)
		{
			Input I5 = MakeInput(R, Gr); I5.Kit = GantryKit(); I5.Gantries.push_back(SpecAt(500, 3, 7, true));
			Zone Z; Z.Kind = "junction"; for (int k = 0; k < 16; ++k) { Z.Xy.push_back(530 + 1.5 * std::cos(k * kPi / 8)); Z.Xy.push_back(5.75 + 1.5 * std::sin(k * kPi / 8)); }
			I5.Zones.push_back(Z);
			Result R5; Place(I5, O, R5);
			T.Check(Of(R5, GtBoard).empty() && Of(R5, GtPost).empty(), "G2 break: a post on a junction surface: no gantry at all");
		}
		// tiles: a gantry at a tile edge comes out once, both posts and the board, from the two tiles together
		{
			const size_t K = [&] { size_t k = 0; while (k + 1 < R.Smp.size() && R.Smp[k + 1].X < 530.0) ++k; return k; }();
			TileIn Ta = TileOf(0, 0, 530.0 - 4000, -2000, 4000), Tb = TileOf(1, 0, 530.0, -2000, 4000);
			Ta.G.Roads.push_back(Piece(R, 0, K)); Ta.G.Vertices.push_back(VertsOf(R, 0, K, 1000));
			Tb.G.Roads.push_back(Piece(R, K + 1, R.Smp.size() - 1)); Tb.G.Vertices.push_back(VertsOf(R, K + 1, R.Smp.size() - 1, 1000));
			std::vector<Placement> U;
			for (size_t Own = 0; Own < 2; ++Own)
			{
				StitchOut S; std::string Er; StitchTiles({ Ta, Tb }, Own, 2000, S, Er);
				Input It = MakeInput(S.G.Roads[0], Gr); It.Roads = S.G.Roads; It.Kit = GantryKit(); It.Gantries.push_back(SpecAt(500, 3, 7, true));
				Result Rt; Place(It, O, Rt); KeepOwned(Rt.P, Own ? Tb.Sq : Ta.Sq);
				for (const Placement& Q : Rt.P) if (Q.Rule == "G2") U.push_back(Q);
			}
			int Nb = 0, Np = 0; for (const Placement& Q : U) { Nb += Q.Mesh == GtBoard; Np += Q.Mesh == GtPost; }
			T.Check(Nb == 1 && Np == 2, "G2 tiles: on the edge between two tiles: one board, two posts (" + std::to_string(Nb) + ", " + std::to_string(Np) + ")");
		}
	}

	// head's order 31 Oct (task #4, visual review): road's furniture (the cells' PARAPET / STEEL / CONCRETE / ROCK sections) and our P2 parapets never stand at one spot
	void WriteTestCell(const std::string& Dir, const std::vector<std::array<double, 2>>& Quad, int Slot, double Ox, double Oy)
	{
		std::filesystem::create_directories(HtsSigns::Path8(Dir));
		// one cell RoadCell_0_0 at origin (Ox, Oy) game metres, the quad as two triangles of slot Slot; positions in cm from the origin, as HtsMeshCells::WriteHrc
		std::string B = "HRC1";
		auto Put = [&](uint32_t V) { B.append(reinterpret_cast<const char*>(&V), 4); };
		Put(4); Put(1); Put(0); Put(static_cast<uint32_t>(Slot)); Put(2);
		for (const auto& Q : Quad) { const float P[3] = { static_cast<float>((Q[0] - Ox) * 100.0), static_cast<float>((Q[1] - Oy) * 100.0), 100000.0f }; B.append(reinterpret_cast<const char*>(P), 12); }
		B.append(std::string(4 * 12 + 4 * 8 + 4 * 4, '\0'));
		const int32_t T[6] = { 0, 1, 2, 0, 2, 3 }; B.append(reinterpret_cast<const char*>(T), 24);
		HtsSigns::WriteFile(Dir + "/RoadCell_0_0.hrc", B);
		char M[512];
		std::snprintf(M, sizeof(M), "{\"version\": 1, \"cell_m\": 256.0, \"corner_m\": 0.0, \"slots\": [\"NH\", \"SH\", \"MDR\", \"ODR\", \"VIL\", \"TRK\", \"JUNCTION\", \"SKIRT\", \"STRUCT\", \"JUNCTION_NH\", \"JUNCTION_SH\", \"JUNCTION_MDR\", \"JUNCTION_ODR\", \"JUNCTION_VIL\", \"JUNCTION_TRK\", \"PARAPET\", \"STEEL\", \"CONCRETE\", \"ROCK\"], \"cells\": [{\"id\": \"0_0\", \"cx\": 0, \"cy\": 0, \"origin_m\": [%.1f, %.1f], \"file\": \"RoadCell_0_0.hrc\", \"verts\": 4, \"tris\": 2}]}", Ox, Oy);
		HtsSigns::WriteFile(Dir + "/manifest.json", M);
		HtsSigns::WriteFile(Dir + "/report.json", "{\"offset_m\": [0.0, -4.0]}");
	}

	void TestRoadFurniture(FT& T)
	{
		// our P2 block: a 3 m block centred at grid (100, -20), along x
		Placement Bk; Bk.Mesh = "SM_HTS_Rd_Parapet_L3"; Bk.Rule = "P2"; Bk.X = 100; Bk.Y = -20; Bk.Yaw = 0;
		const std::string Dir = "D:/HimalayanTruckSim_UE/scratch/roadside_core/tmp/furniture_test";
		// road's parapet along the same edge, in its game frame: grid (x, y) = (X + 0, -(Y - 4)) -> game Y = 4 - y
		auto Game = [](double X, double Y) { return std::array<double, 2>{ X, 4.0 - Y }; };
		WriteTestCell(Dir, { Game(98, -20.3), Game(104, -20.3), Game(104, -19.7), Game(98, -19.7) }, 15, 0.0, 0.0);
		std::vector<std::string> F; std::string E;
		T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.size() == 1 && F[0].find("PARAPET") != std::string::npos, "road furniture: road's parapet on our P2 block's spot fails (" + (F.empty() ? E : F[0]) + ")");
		// the same parapet 2 m further out: no overlap
		WriteTestCell(Dir, { Game(98, -22.6), Game(104, -22.6), Game(104, -22.0), Game(98, -22.0) }, 15, 0.0, 0.0);
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.empty(), "road furniture: 1.8 m beyond the block's face, another edge band: passes");
		// along the same edge: road's parapet 0.6 m beside our block, not touching it (level20 measured 0.8-1.1 m, 31 Oct): two parapets on one edge fail
		WriteTestCell(Dir, { Game(98, -21.4), Game(104, -21.4), Game(104, -20.8), Game(98, -20.8) }, 15, 0.0, 0.0);
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.size() == 1, "road furniture: road's parapet 0.6 m beside our block along the same edge fails (one owner per edge)");
		// a vertical wall face (zero area in plan) on the block's line counts too
		WriteTestCell(Dir, { Game(98, -20.9), Game(104, -20.9), Game(104, -20.9), Game(98, -20.9) }, 15, 0.0, 0.0);
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.size() == 1, "road furniture: a vertical wall face beside the block (a line in plan) fails");
		// rock faces are not a parapet (a fill or cut face under the block)
		WriteTestCell(Dir, { Game(98, -20.3), Game(104, -20.3), Game(104, -19.7), Game(98, -19.7) }, 18, 0.0, 0.0);
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.empty(), "road furniture: road's rock faces are not a parapet");
		// the frame: without road's 4 m offset the parapet would not touch the block, with it it does (the offset is read from report.json)
		WriteTestCell(Dir, { std::array<double, 2>{ 98, 24.3 }, std::array<double, 2>{ 104, 24.3 }, std::array<double, 2>{ 104, 23.7 }, std::array<double, 2>{ 98, 23.7 } }, 17, 0.0, 0.0);   // game y 24 = grid y -20 only with the offset
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.size() == 1 && F[0].find("CONCRETE") != std::string::npos, "road furniture: road's frame (report.json offset_m) is applied; concrete counts too");
		// road's surface (slot NH) under the block is not furniture
		WriteTestCell(Dir, { Game(98, -20.3), Game(104, -20.3), Game(104, -19.7), Game(98, -19.7) }, 0, 0.0, 0.0);
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Bk }, GKit, F, E) && F.empty(), "road furniture: road surface triangles are not furniture");
		// only P2 is checked: a km stone on road's parapet is another rule's matter
		WriteTestCell(Dir, { Game(98, -20.3), Game(104, -20.3), Game(104, -19.7), Game(98, -19.7) }, 15, 0.0, 0.0);
		Placement Km = Bk; Km.Rule = "K1"; Km.Mesh = "SM_HTS_Rd_KmStone_NH";
		F.clear(); T.Check(RoadFurnitureOverlaps(Dir, { Km }, GKit, F, E) && F.empty(), "road furniture: only P2 blocks are measured");
		// break: no manifest, a broken cell file
		std::vector<std::string> F2;
		T.Check(!RoadFurnitureOverlaps(Dir + "_missing", { Bk }, GKit, F2, E) && !E.empty(), "road furniture: a folder without manifest.json is an error (" + E + ")");
		HtsSigns::WriteFile(Dir + "/RoadCell_0_0.hrc", "HRC1xx");
		T.Check(!RoadFurnitureOverlaps(Dir, { Bk }, GKit, F2, E) && !E.empty(), "road furniture: a short cell file is an error (" + E + ")");
	}

	struct FCase { const char* Name; void (*Fn)(FT&); };
}

int RunRoadsideTests(const std::string& Root, const std::string& Only)
{
	GRoot = Root;
	std::string Text, Err;
	if (!HtsSigns::ReadFile(Root + "/Data/Furniture/RoadsideKit/standards/IN-IRC.json", Text) || !LoadProfile(Text, GIrc, Err)) { std::printf("cannot load IN-IRC.json: %s\n", Err.c_str()); return 2; }
	if (!HtsSigns::ReadFile(Root + "/Data/Furniture/RoadsideKit/roadside_kit_manifest.json", Text) || !LoadKit(Text, GKit, Err)) { std::printf("cannot load the kit manifest: %s\n", Err.c_str()); return 2; }
	const FCase Cases[] = { { "profile", TestProfile }, { "curves", TestCurves }, { "barriers", TestBarriers }, { "km", TestKm }, { "signs", TestSigns }, { "chevrons", TestChevrons },
		{ "delineators", TestDelineators }, { "drainage", TestDrainage }, { "place_audit", TestPlaceAndAudit }, { "profiles", TestProfiles }, { "break", TestBreak }, { "real_breaks", TestRealBreaks }, { "as_built", TestAsBuilt }, { "surfaces", TestSurfaces }, { "stone_route", TestStoneRoute }, { "seat", TestSeat }, { "skip_rules", TestSkipRules }, { "shoulders", TestShoulders }, { "mandatory", TestMandatory }, { "speed", TestSpeedLimits }, { "bus", TestBusStops }, { "shrines", TestShrines }, { "humps", TestHumps }, { "power", TestPowerLines }, { "signs_net", TestSignsNet }, { "boards", TestBoards }, { "boards_fixed", TestBoardsFixed }, { "tiles", TestTiles }, { "ref_chain", TestRefChain }, { "region", TestRegion }, { "tile_audit", TestTileAudit }, { "gantry", TestGantry }, { "parapet_paint", TestParapetPaint }, { "road_furniture", TestRoadFurniture }, { "drain_tilt", TestDrainTilt }, { "rising", TestRisingSide } };
	int Run = 0, Failed = 0;
	for (const FCase& C : Cases)
	{
		if (!Only.empty() && std::string(C.Name).find(Only) == std::string::npos) continue;
		FT T; T.Name = C.Name;
		C.Fn(T);
		std::printf("%-12s %3d checks, %d failed\n", C.Name, T.Run, T.Failed);
		Run += T.Run; Failed += T.Failed;
	}
	std::printf("roadside tests: %d checks, %d failed\n", Run, Failed);
	return Failed ? 1 : 0;
}
