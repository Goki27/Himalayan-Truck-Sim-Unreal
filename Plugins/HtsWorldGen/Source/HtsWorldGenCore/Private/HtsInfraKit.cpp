#include "HtsInfraInternal.h"

#include <algorithm>
#include <cmath>

// The kits of the infrastructure stage: the manifests the Blender scripts write (single source of every dimension) and the kit-frame recipes of a plaza and a station.
// AssembleToll / AssembleStation are the C++ twin of assemble() in Tools/blender/make_toll_kit.py / make_station_kit.py: the order of the instances and every number are the same (golden test of Tests/InfraCore).

namespace HtsInfra
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr int MaxLanesInRecipe = 24;
		constexpr int MaxBays = 40;

		bool Number(const JValue& V, double& Out) { if (!V.IsNum() || !std::isfinite(V.N)) return false; Out = V.N; return true; }

		/** The values of a JSON array of numbers, whichever of the array kinds the parser made of it. */
		bool NumberArray(const JValue& V, std::vector<double>& Out)
		{
			Out.clear();
			if (V.K == JValue::Kind::Nums) { Out = V.V; return true; }
			if (V.K == JValue::Kind::Arr) { for (const JValue& E : V.A) { double D; if (!Number(E, D)) return false; Out.push_back(D); } return true; }
			return false;
		}
	}

	bool Kit::Load(const std::string& Dir, const std::string& ManifestFile, const std::vector<std::string>& RequiredNumbers, std::string& Error)
	{
		L.clear(); LV.clear(); Pieces.clear(); Name.clear();
		const std::string Path = Dir + "/" + ManifestFile;
		std::string Text;
		if (!HtsSigns::ReadFile(Path, Text)) { Error = "cannot read the kit manifest " + Path; return false; }
		JValue Doc;
		std::string E;
		if (!HtsSigns::ParseJson(Text.data(), Text.size(), Doc, E)) { Error = Path + ": " + E; return false; }
		if (!Doc.IsObj()) { Error = Path + ": not an object"; return false; }
		Name = Doc.Str("kit");
		const JValue* Lay = Doc.Get("layout");
		if (!Lay || !Lay->IsObj()) { Error = Path + ": no layout"; return false; }
		for (const auto& Kv : Lay->O)
		{
			double D;
			std::vector<double> Arr;
			if (Number(Kv.second, D)) L[Kv.first] = D;
			else if (NumberArray(Kv.second, Arr)) LV[Kv.first] = Arr;
		}
		for (const std::string& Key : RequiredNumbers)
			if (L.find(Key) == L.end()) { Error = Path + ": the layout lacks the number '" + Key + "'"; return false; }
		const JValue* Ps = Doc.Get("pieces");
		if (!Ps || !Ps->IsObj()) { Error = Path + ": no pieces"; return false; }
		for (const auto& Kv : Ps->O)
		{
			PieceInfo P;
			std::vector<double> Bb;
			const JValue* B = Kv.second.Get("bbox");
			if (!B || !NumberArray(*B, Bb) || Bb.size() != 6) { Error = Path + ": piece " + Kv.first + ": bbox is not 6 numbers"; return false; }
			for (int I = 0; I < 6; ++I) P.Bbox[static_cast<size_t>(I)] = Bb[static_cast<size_t>(I)];
			P.Size = { Bb[1] - Bb[0], Bb[3] - Bb[2], Bb[5] - Bb[4] };
			const double Tr = Kv.second.Num("tris", -1.0), Co = Kv.second.Num("collision_boxes", 0.0);
			if (!(Tr >= 0.0)) { Error = Path + ": piece " + Kv.first + ": tris is not a number"; return false; }
			P.Tris = static_cast<int>(Tr); P.Cols = static_cast<int>(Co);
			P.Group = Kv.second.Str("group"); P.Glass = Kv.second.Str("glass_companion");
			Pieces[Kv.first] = P;
		}
		return true;
	}

	int LanesForWidth(double Width, double MinLaneM, int MaxLanes)
	{
		const int Hi = std::max(2, MaxLanes);
		if (!(Width > 0.0) || !(MinLaneM > 0.0)) return 2;
		const double N = std::floor(Width / MinLaneM + 0.5);
		if (!(N < 1.0e6)) return Hi;
		return std::min(Hi, std::max(2, static_cast<int>(N)));
	}

	std::string LaneType(int K, int N)
	{
		if (N >= 3 && K == N / 2) return "Cash";
		if (K == 0 || K == N - 1) return "ETC";
		return "All";
	}

	// ================================================================================ the toll recipe
	std::vector<Inst> AssembleToll(const Kit& K, int N, double RoadHalf, const std::set<int>& Doubles, bool Extras, double FunnelM)
	{
		std::vector<Inst> Out;
		if (N < 1) return Out;
		N = std::min(N, MaxLanesInRecipe);
		const double P = K.N("pitch"), Isl = K.N("island"), IslH = K.N("island_h"), Core = K.N("island_core");
		const double PillarX = K.N("pillar_x");
		auto A = [&](const char* Piece, double X, double Y, double Z = 0.0, double Yaw = 0.0, double Sx = 1.0, double Sy = 1.0)
		{
			Inst I; I.Piece = std::string("SM_HTS_Toll_") + Piece; I.X = X; I.Y = Y; I.Z = Z; I.Yaw = Yaw; I.Sx = Sx; I.Sy = Sy; Out.push_back(I);
		};
		for (int Kk = 0; Kk <= N; ++Kk)
		{
			const double Yi = (Kk - N / 2.0) * P;
			A("Island_Core_L12", 0, Yi); A("Island_Nose_L3", -Core / 2, Yi, 0.0, 180.0); A("Island_Nose_L3", Core / 2, Yi);
			A("Canopy_Pillar", PillarX, Yi, IslH);
			if (Kk == 0 || Kk == N) A("Canopy_EndCap", 0, Yi);
			if ((Kk >= 1 && Kk <= N - 1) || (N == 1 && Kk == 0)) A(Doubles.count(Kk) ? "Booth_Double" : "Booth_Single", 0, Yi, 0.0);
		}
		const std::vector<double>& RumbleX = K.V("rumble_x");
		for (int Kk = 0; Kk < N; ++Kk)
		{
			const double Yc = (Kk - (N - 1) / 2.0) * P, Yi = (Kk - N / 2.0) * P;
			const bool Rev = Yc < -1e-9;                           // lanes right of the centre line serve the opposite direction: their furniture is turned 180 degrees about the lane centre
			auto R = [&](const std::string& Piece, double X, double Y, double Z = 0.0, double Yaw = 0.0)
			{
				Inst I; I.Piece = "SM_HTS_Toll_" + Piece; I.Z = Z;
				if (Rev) { I.X = -X; I.Y = 2 * Yc - Y; I.Yaw = Yaw + 180.0; } else { I.X = X; I.Y = Y; I.Yaw = Yaw; }
				Out.push_back(I);
			};
			A("Canopy_Span", 0, Yc);
			R("LaneSign_" + LaneType(Kk, N), K.N("lane_sign_x"), Yc);
			for (const double Xa : { -12.0, 0.0, 12.0 }) A("Apron_5p9x12", Xa, Yc);
			for (const double Xr : RumbleX) R("RumbleStrip_W4p0", Xr, Yc);
			R("SpeedHump_W4p0", K.N("hump_x"), Yc);
			const double Bx = (Doubles.count(Kk) || Doubles.count(Kk + 1)) ? K.N("boom_x_double") : K.N("boom_x_single");
			const double Hy = Yi + Isl / 2 - 0.4;
			R("Boom_Housing", Bx, Hy + 0.0, IslH);
			R("Boom_Arm_L4p4", Bx, Hy, IslH + K.N("boom_hinge_z"));
			R("Signal_Post", Bx + 0.6, Yi - 0.45 + Isl / 2, IslH, 180.0);
		}
		const double Half = N * P / 2.0;
		if (Extras)
		{
			const double Fl = FunnelM >= 0.0 ? FunnelM : K.N("funnel_len"), Xe = 18.0;
			const double Shift = K.N("funnel_len") - Fl;                      // the approach furniture follows the start of the funnel
			const double Grow = Half - RoadHalf;
			if (Fl > 0.5)
				for (const int Sgn : { 1, -1 })
				{
					A("Apron_Wedge_L10", -Xe - Fl, Sgn * RoadHalf, 0.0, 0.0, Fl / 10.0, Sgn * Grow);
					A("Apron_Wedge_L10", Xe + Fl, Sgn * RoadHalf, 0.0, 180.0, Fl / 10.0, -Sgn * Grow);
				}
			for (const int Sgn : { 1, -1 })
			{
				for (int I = -6; I <= 6; ++I) A("Fence_Seg3", I * 3.0 - 1.5, Sgn * (Half + 1.5));
				for (const double Xl : K.V("lamp_x")) A("LampPost_H10", Xl, Sgn * (Half + 2.5), 0.0, Sgn > 0 ? 0.0 : 180.0);
			}
			A("Office_Small", 24.0, Half + 9.0, 0.0, 180.0);
			auto Edge = [&](double X) { return Fl > 0.5 ? RoadHalf + (Half - RoadHalf) * std::min(1.0, std::max(0.0, (X + 18.0 + Fl) / Fl)) : RoadHalf; };
			for (const int Sgn : { 1, -1 })
			{
				const double Xr = std::min(K.N("rate_board_x") + Shift, -27.0), Xp = std::min(K.N("reader_pole_x") + Shift, -22.0), Xh = std::min(K.N("height_gate_x") + Shift, -32.0);   // never inside the plaza (x > -21)
				A("RateBoard", Sgn * Xr, Sgn * (Edge(Xr) + 2.0), 0.0, Sgn > 0 ? 0.0 : 180.0);
				A("Reader_Pole", Sgn * Xp, Sgn * (Edge(Xp) + 1.2), 0.0, Sgn > 0 ? 0.0 : 180.0);
				A("HeightGate_S8", Sgn * Xh, RoadHalf > 4.5 ? Sgn * RoadHalf / 2.0 : 0.0, 0.0, Sgn > 0 ? 0.0 : 180.0);   // over the carriageway of its own direction: on a dual road its posts (4.0 m off its middle) would stand in the middle of the lanes (centre line to centre line 3.5 m)
			}
		}
		return Out;
	}

	// ================================================================================ the station recipe
	std::vector<Inst> AssembleStation(const Kit& K, const std::string& Kind, int Bays, Foot* Fp)
	{
		std::vector<Inst> Out;
		if (Kind != "halt" && Kind != "medium" && Kind != "terminus") return Out;
		const double Bay = K.N("bay"), Coping = K.N("coping"), SideW = K.N("side_w"), IslW = K.N("island_w"), PlatTop = K.N("plat_top"), DeckTop = K.N("deck_top");
		const double Run = K.N("flight_run");
		auto A = [&](const std::string& Piece, double X, double Y, double Z = 0.0, double Yaw = 0.0, double Sx = 1.0, double Sy = 1.0)
		{
			Inst I; I.Piece = "SM_HTS_Stn_" + Piece; I.X = X; I.Y = Y; I.Z = Z; I.Yaw = Yaw; I.Sx = Sx; I.Sy = Sy; Out.push_back(I);
		};
		int Nb = Bays > 1 ? Bays : (Kind == "halt" ? 8 : Kind == "medium" ? 14 : 18);
		Nb = std::min(Nb, MaxBays);
		const double L = Nb * Bay, X0 = -L / 2, X1 = L / 2;
		const double Yb = Coping + SideW;
		const double Pitch = 2 * Coping + IslW;
		std::vector<double> Tracks, Islands;
		if (Kind == "halt") Tracks = { 0.0 };
		else if (Kind == "medium") { Tracks = { 0.0, -Pitch }; Islands = { -(Coping + IslW / 2) }; }
		else { Tracks = { 0.0, -Pitch, -2 * Pitch }; Islands = { -(Coping + IslW / 2), -(Coping + IslW / 2) - Pitch }; }
		const bool Term = Kind == "terminus";
		const double Rx0 = X0 - 24.0, Rx1 = X1 + (Term ? 0.0 : 24.0);
		const int NTrk = static_cast<int>(std::ceil((Rx1 - Rx0) / 6.0));
		for (const double Ty : Tracks)
		{
			for (int I = 0; I < NTrk; ++I) A("Track_Stub_L6", Rx0 + 3.0 + I * 6.0, Ty);
			if (Term) A("Track_Buffer_Stop", Rx0 + NTrk * 6.0, Ty);
		}
		for (int I = 0; I < Nb; ++I)
		{
			const double X = X0 + Bay / 2 + I * Bay;
			A("Platform_Side_L6", X, 0.0);
			if (Kind != "halt") A("Shed_Side_Bay_L6", X, 0.0);
			for (const double Yi : Islands) { A("Platform_Island_L6", X, Yi); A("Shed_Island_Bay_L6", X, Yi); }
		}
		A("Platform_Side_Ramp_L6", X0 - Bay / 2, 0.0, 0.0, 0.0, -1.0, 1.0);
		for (const double Yi : Islands) A("Platform_Island_Ramp_L6", X0 - Bay / 2, Yi, 0.0, 180.0);
		if (!Term)
		{
			A("Platform_Side_Ramp_L6", X1 + Bay / 2, 0.0);
			for (const double Yi : Islands) A("Platform_Island_Ramp_L6", X1 + Bay / 2, Yi);
		}
		if (Kind == "halt")
		{
			A("Shelter_Gable_6x3", X0 + L * 0.30, Yb - 1.9); A("Ticket_Hut_4p5x3", X0 + L * 0.72, Yb);
			for (int Xf = static_cast<int>(X0) - 3; Xf < static_cast<int>(X1) + 6; Xf += 3) A("Fence_Seg3", static_cast<double>(Xf), Yb + 0.4);
		}
		else if (Kind == "medium") { A("Building_Medium", X0 + L * 0.34, Yb); A("Kiosk_3x3", X0 + L * 0.80, Yb - 1.9); }
		else { A("Building_Terminus", X0 + L * 0.5, Yb); A("Goods_Shed", X0 + L * 0.5, Yb + 20.0); A("Water_Column", X1 - 16.0, 3.0); }
		double Bld0, Bld1;
		if (Kind == "halt") { Bld0 = X0 + L * 0.72 - 2.9; Bld1 = X0 + L * 0.72 + 2.9; }
		else if (Kind == "medium") { Bld0 = X0 + L * 0.34 - 13.0; Bld1 = X0 + L * 0.34 + 13.0; }
		else { Bld0 = X0 + L * 0.5 - 21.0; Bld1 = X0 + L * 0.5 + 21.0; }
		const bool HasKiosk = Kind == "medium";
		const double Kio = X0 + L * 0.80;
		auto Under = [&](double X, double W = 1.0) { return (Bld0 - W < X && X < Bld1 + W) || (HasKiosk && std::fabs(X - Kio) < 2.8 + W); };
		struct RowT { bool Side; double Ya; };
		std::vector<RowT> Rows; Rows.push_back({ true, 0.0 });
		for (const double Yi : Islands) Rows.push_back({ false, Yi });
		for (size_t Ki = 0; Ki < Rows.size(); ++Ki)
		{
			const bool Side = Rows[Ki].Side; const double Ya = Rows[Ki].Ya;
			const double Yfurn = Side ? (Yb - 0.35) : Ya + 1.7;
			const double Ylamp = Side ? (Coping + 1.5) : Ya - 1.6;
			for (const double Xn : { X0 + 9.0, X1 - 9.0 })
			{
				if (Side) A("NameBoard_L30", Xn, Yb - 0.6);
				else { A("NameBoard_L30", Xn, Ya + 0.4); A("NameBoard_L30", Xn, Ya - 0.4, 0.0, 180.0); }
			}
			for (int J = 1; J < Nb; J += 2)
			{
				const double Xx = X0 + J * Bay;
				if (!Side || !Under(Xx - 1.5, 0.3)) A("Bench_Steel_L2", Xx - 1.5, Yfurn);
				if (!Under(Xx + 1.5)) A("Lamp_Post_H4p5", Xx + 1.5, Ylamp);
				if (J % 4 == 1 && !Under(Xx + 2.8)) A("Bin", Xx + 2.8, Yfurn);
			}
			const double Xclk = !Under(X0 + L * 0.45) ? X0 + L * 0.45 : X0 + L * 0.9;
			A("Clock_Post", Xclk, Side ? (Coping + 1.2) : Ya);
			if (Kind != "halt")
			{
				for (const double Xp : { X0 + L * 0.2, X0 + L * 0.8 })
					if (!Under(Xp)) A("PlatformNo_" + std::to_string(std::min(static_cast<int>(Ki) + 1, 3)), Xp, Side ? (Coping + 2.7) : Ya);
			}
		}
		for (const double Ty : Tracks) A("Signal_Post", X0 - 20.0, Ty + 2.6, 0.0, 180.0);
		if (!Term) for (const double Ty : Tracks) A("Signal_Post", X1 + 20.0, Ty - 2.6, 0.0, 0.0);
		if (Kind == "medium")
		{
			const double Xf = X0 + L * 0.55, Ys = Coping + 2.4, Yi = Islands[0];
			const double Span = (Ys - 1.5) - (Yi + 1.5);
			A("Fob_Deck_L6", Xf, (Ys - 1.5 + Yi + 1.5) / 2.0, 0.0, 0.0, 1.0, Span / 6.0);
			const double Zmid = PlatTop + (DeckTop - PlatTop) / 2;
			for (const double Yy : { Ys, Yi })
			{
				A("Fob_Landing_3x3", Xf, Yy, DeckTop);
				for (const double Dx : { -1.1, 1.1 }) A("Fob_Column", Xf + Dx, Yy, PlatTop);
				const double Xb1 = Xf + 1.5 + Run;
				A("Fob_Stair_Flight_H3", Xb1, Yy, Zmid);
				const double Xm = Xb1 + 1.5;
				A("Fob_Landing_3x3", Xm, Yy, Zmid);
				for (const double Dx : { -1.1, 1.1 }) A("Fob_Column", Xm + Dx, Yy, PlatTop, 0.0, 1.0, 1.0);
				A("Fob_Stair_Flight_H3", Xm + 1.5 + Run, Yy, PlatTop);
			}
		}
		if (!Term)
		{
			const double Xc = X1 + 14.0;
			for (const double Ty : Tracks) A("Crossing_Panel_L6", Xc, Ty);
			const double MinT = *std::min_element(Tracks.begin(), Tracks.end());
			const struct { int Sy; double Yy; } Ends[2] = { { 1, 3.0 }, { -1, MinT - 3.0 } };
			for (const auto& E : Ends)
			{
				for (const int Sx : { 1, -1 })
				{
					A("Crossing_Housing", Xc + Sx * 3.4, E.Yy + E.Sy * 0.3);
					A("Crossing_Arm_L4p5", Xc + Sx * 3.4, E.Yy + E.Sy * 0.3, 1.0, Sx > 0 ? 90.0 : -90.0);
				}
				A("Crossing_Cross_Sign", Xc + 3.4, E.Yy + E.Sy * 1.5, 0.0, E.Sy > 0 ? 0.0 : 180.0);
			}
		}
		if (Fp)
		{
			const double MinT = *std::min_element(Tracks.begin(), Tracks.end());
			Fp->X0 = X0 - 24.0; Fp->X1 = Term ? X1 + 8.0 : X1 + 40.0;
			Fp->Y0 = MinT - (Kind != "halt" ? (IslW + Coping + 3.0) : 6.0);
			Fp->Y1 = Yb + (Term ? 32.0 : Kind == "halt" ? 8.0 : 10.0);
		}
		return Out;
	}

	// ================================================================================ frames
	void KitToWorld(const Frame& F, double Xk, double Yk, double& Xw, double& Yw)
	{
		const double Yu = F.Mirror ? Yk : -Yk;                            // the FBX import turns Blender y into -y; a mirrored plaza flips it back
		const double R = F.PsiDeg * (Pi / 180.0), C = std::cos(R), S = std::sin(R);
		Xw = F.X + Xk * C - Yu * S;
		Yw = F.Y + Xk * S + Yu * C;
	}

	Row ToWorld(const Inst& I, const Frame& F)
	{
		Row R;
		KitToWorld(F, I.X, I.Y, R.X, R.Y);
		R.Z = F.Z + I.Z;
		R.Yaw = F.Mirror ? F.PsiDeg + I.Yaw : F.PsiDeg - I.Yaw;
		R.Sx = I.Sx; R.Sy = F.Mirror ? -I.Sy : I.Sy; R.Sz = I.Sz;
		return R;
	}
}
