#include "HtsInfraInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

// Acceptance tests IN01-IN14 of the infrastructure stage. They read infra_manifest.json and infra_instances.json (what the level gets) and measure them against the network, ground, rivers, houses and rail lines of
// the run: not against what the planner believed.
//   IN01 a plaza stands on its road          IN02 plaza heading = road heading        IN03 the road is straight through the plaza   IN04 the road is level through the plaza
//   IN05 no other road within reach          IN06 no river or lake                    IN07 no house in the footprint                IN08 the lane count follows the road width
//   IN09 nothing solid in a booth lane       IN10 lane paths join the road            IN11 platform parallel to the rail line      IN12 no road in the station
//   IN13 the ground under a station is level IN14 every mesh has its FBX, every row is finite and inside the landscape       IN15 spacing

namespace HtsInfra
{
	namespace
	{
		namespace fs = std::filesystem;
		constexpr double Pi = 3.14159265358979323846;

		struct Offenders
		{
			std::vector<std::string> L;
			void Add(const std::string& S) { L.push_back(S); }
		};

		void AddTest(HtsSigns::AuditReport& R, const char* Id, const char* Name, const char* Unit, bool Critical, const Offenders& O)
		{
			HtsSigns::AuditTest T;
			T.Id = Id; T.Name = Name; T.Unit = Unit; T.Critical = Critical;
			T.Value = static_cast<double>(O.L.size()); T.Limit = 0.0; T.Pass = O.L.empty();
			for (size_t I = 0; I < O.L.size() && I < 200; ++I) T.Offenders.push_back(O.L[I]);
			for (size_t I = 0; I < O.L.size() && I < 4; ++I) T.Examples += (I ? "; " : "") + O.L[I];
			R.Tests.push_back(std::move(T));
		}

		std::string Where(const std::string& Id, double X, double Y) { char B[96]; std::snprintf(B, sizeof(B), " (%.0f, %.0f)", X, Y); return Id + B; }
		double AngleDiff180(double A, double B) { double D = std::fmod(std::fabs(A - B), 180.0); return D > 90.0 ? 180.0 - D : D; }

		struct Box { double X0, X1, Y0, Y1, Z0, Z1; };
		bool Overlap(const Box& A, const Box& B) { const double T = 1e-3; return A.X0 < B.X1 - T && B.X0 < A.X1 - T && A.Y0 < B.Y1 - T && B.Y0 < A.Y1 - T && A.Z0 < B.Z1 - T && B.Z0 < A.Z1 - T; }
	}

	bool Audit(const Options& O, const std::string& ManifestFile, HtsSigns::AuditReport& Rep, const LogFn& LogIn)
	{
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});
		Rep = HtsSigns::AuditReport();
		std::string Text, E;
		JValue M;
		if (!HtsSigns::ReadFile(ManifestFile, Text) || !HtsSigns::ParseJson(Text.data(), Text.size(), M, E)) { Log("ERROR: cannot read " + ManifestFile + " " + E); return false; }
		World W;
		std::string Err;
		if (!LoadWorld(O, W, Err, Log)) { Log("ERROR: " + Err); return false; }
		Kit TK, SK;
		static const std::vector<std::string> None;
		const bool HaveToll = !O.TollKitDir.empty() && TK.Load(O.TollKitDir, "toll_kit_manifest.json", None, Err);
		if (!O.StationKitDir.empty()) SK.Load(O.StationKitDir, "station_kit_manifest.json", None, Err);
		const JValue* Tolls = M.Get("toll"); const JValue* Sts = M.Get("stations");
		const size_t NT = Tolls ? Tolls->Size() : 0, NS = Sts ? Sts->Size() : 0;
		Rep.Signs = static_cast<int>(NT + NS);
		Offenders In01, In02, In03, In04, In05, In06, In07, In08, In09, In10, In11, In12, In13, In14, In15;
		struct Pos { std::string Id; double X, Y; };
		std::vector<Pos> TollPos, StPos;
				for (size_t Ti = 0; Ti < NT; ++Ti)
		{
			const JValue& P = Tolls->A[Ti];
			const std::string Id = P.Str("id");
			const double X = P.Num("x", 0), Y = P.Num("y", 0), Z = P.Num("z", 0), Psi = P.Num("psi", 0);
			const int Lanes = HtsSigns::ToInt(P.Num("lanes", 0));
			const long long Uid = HtsSigns::ToInt64(P.Num("road", -1));
			TollPos.push_back({ Id, X, Y });
			const int Ri = W.Net.RoadOfUid(Uid);
			if (Ri < 0) { In01.Add(Where(Id, X, Y) + ": the road " + std::to_string(Uid) + " is not in the network"); continue; }
			const HtsSigns::Road& R = W.Net.Roads[static_cast<size_t>(Ri)];
			double Arc, Dist;
			NearestOnRoad(R, X, Y, Arc, Dist);
			if (Dist > 1.0) In01.Add(Where(Id, X, Y) + ": " + std::to_string(Dist) + " m from the road");
			const double FlM = P.Num("funnel_len", 40.0), Lc = 18.0 + FlM + 16.0;
			RoadChain Rc;
			if (!BuildRoadChain(W.Net, Ri, Arc, 800.0, Rc)) { In01.Add(Where(Id, X, Y) + ": the road has no usable shape"); continue; }
			double Uc = Arc, Dc = 0.0;
			Rc.P.Nearest(X, Y, Uc, Dc);
			double Rx, Ry, Rz, Tx, Ty;
			Rc.P.At(Uc, Rx, Ry, Rz, Tx, Ty);
			double X1, Y1, Z1, X2, Y2, Z2, Ux, Uy;
			Rc.P.At(Uc - 9.0, X1, Y1, Z1, Ux, Uy); Rc.P.At(Uc + 9.0, X2, Y2, Z2, Ux, Uy);
			const double Head = std::atan2(Y2 - Y1, X2 - X1) * 180.0 / Pi;
			if (AngleDiff180(Head, Psi) > 3.0) In02.Add(Where(Id, X, Y) + ": heading " + std::to_string(Psi) + " against the road " + std::to_string(Head));
			const double C = std::cos(Psi * Pi / 180.0), S = std::sin(Psi * Pi / 180.0);
			double Dev = 0.0;
			for (double Sp = Uc - (Lc - 12.0); Sp <= Uc + (Lc - 12.0); Sp += 3.0)
			{
				double Xp, Yp, Zp;
				Rc.P.At(Sp, Xp, Yp, Zp, Ux, Uy);
				Dev = std::max(Dev, std::fabs(-(Xp - X) * S + (Yp - Y) * C));
			}
			if (Dev > O.MaxDevM * 1.15) In03.Add(Where(Id, X, Y) + ": the road leaves the straight line by " + std::to_string(Dev) + " m");
			double Xa, Ya, Za, Xb, Yb, Zb;
			Rc.P.At(Uc - 18.0, Xa, Ya, Za, Ux, Uy); Rc.P.At(Uc + 18.0, Xb, Yb, Zb, Ux, Uy);
			const double Grade = std::fabs(Zb - Za) / 36.0;
			if (Grade > O.MaxGrade * 1.1 || std::fabs(Rz - Z) > 0.6) In04.Add(Where(Id, X, Y) + ": grade " + std::to_string(Grade * 100.0) + " %, plaza z " + std::to_string(Z) + " against road z " + std::to_string(Rz));
			const double Fl = FlM, Width = P.Num("width", 0.0), Half = Lanes * (HaveToll ? TK.N("pitch") : 5.3) / 2.0, RoadHalf = R.Width / 2.0;
			std::vector<std::array<double, 2>> Pts = RectGrid(X, Y, Psi, -24.0, 24.0, -(Half + 3.0), Half + 3.0, 4.0);
			for (double Xk = 24.0; Xk <= 18.0 + Fl + 1e-9; Xk += 6.0)
				for (const double Sg : { -1.0, 1.0 })
				{
					const double Ed = RoadHalf + (Half - RoadHalf) * std::min(1.0, std::max(0.0, (-Xk + 18.0 + Fl) / Fl)) + 3.0;
					for (const double Sd : { -1.0, 1.0 }) Pts.push_back({ X + Sg * Xk * C - (-Sd * Ed) * S, Y + Sg * Xk * S + (-Sd * Ed) * C });
				}
			const double Clr = OtherRoadClearance(W.Net, Pts, Rc);
			if (Clr < O.OtherRoadM - 0.5) In05.Add(Where(Id, X, Y) + ": another road or junction " + std::to_string(Clr) + " m from the footprint");
			if (W.HaveRivers && (W.Water.RiverClearanceBelow(Pts, O.WaterM - 0.5) || W.Water.InLake(Pts))) In06.Add(Where(Id, X, Y) + ": river or lake in the footprint");
			if (W.Houses.NearRect(X, Y, Psi, -18.0 - Fl, 18.0 + Fl, -(Half + 3.0), Half + 3.0, O.HouseClearM - 0.5)) In07.Add(Where(Id, X, Y) + ": a house within " + std::to_string(O.HouseClearM) + " m");
			if (Lanes != LanesForWidth(R.Width, O.MinLaneM, O.MaxLanes)) In08.Add(Where(Id, X, Y) + ": " + std::to_string(Lanes) + " lanes for a road " + std::to_string(R.Width) + " m wide");
			if (HaveToll && Lanes >= 1 && Lanes <= 24)
			{
				std::set<int> Dbl;
				if (const JValue* Db = P.Get("double_islands")) { if (Db->K == JValue::Kind::Nums) for (const double D : Db->V) Dbl.insert(static_cast<int>(D)); }
				const std::vector<Inst> Recipe = AssembleToll(TK, Lanes, RoadHalf, Dbl, true, Fl);
				static const char* Free[] = { "Apron_5p9x12", "Apron_Wedge", "RumbleStrip", "SpeedHump", "Boom_Arm" };
				const double Pitch = TK.N("pitch"), Lane = TK.N("lane");
				for (int K = 0; K < Lanes; ++K)
				{
					const double Yc = (K - (Lanes - 1) / 2.0) * Pitch;
					const Box LaneBox{ -18.0, 20.0, Yc - Lane / 2 + 0.05, Yc + Lane / 2 - 0.05, 0.05, 4.5 };
					for (const Inst& I : Recipe)
					{
						bool Skip = false;
						for (const char* F : Free) if (I.Piece.find(F) != std::string::npos) Skip = true;
						if (Skip) continue;
						const PieceInfo* Pi2 = TK.Find(I.Piece);
						if (!Pi2) continue;
						const double Sx = I.Sx, Sy = I.Sy, Rr = I.Yaw * Pi / 180.0, Cs = std::cos(Rr), Sn = std::sin(Rr);
						double Mnx = 1e9, Mxx = -1e9, Mny = 1e9, Mxy = -1e9;
						for (const double Bx : { Pi2->Bbox[0] * Sx, Pi2->Bbox[1] * Sx })
							for (const double By : { Pi2->Bbox[2] * Sy, Pi2->Bbox[3] * Sy })
							{
								const double Wx = I.X + Bx * Cs - By * Sn, Wy = I.Y + Bx * Sn + By * Cs;
								Mnx = std::min(Mnx, Wx); Mxx = std::max(Mxx, Wx); Mny = std::min(Mny, Wy); Mxy = std::max(Mxy, Wy);
							}
						if (Overlap(LaneBox, Box{ Mnx, Mxx, Mny, Mxy, I.Z + Pi2->Bbox[4], I.Z + Pi2->Bbox[5] })) In09.Add(Where(Id, X, Y) + ": " + I.Piece + " in lane " + std::to_string(K));
					}
				}
			}
			if (const JValue* Lp = P.Get("lane_paths"))
				for (const JValue& L : Lp->A)
				{
					const JValue* Pts2 = L.Get("pts");
					if (!Pts2 || Pts2->Size() < 2) { In10.Add(Where(Id, X, Y) + ": a lane path without points"); continue; }
					auto PtAt = [&](size_t I, double& Px, double& Py)
					{
						Px = Py = 0.0;
						if (Pts2->K == JValue::Kind::Mat && Pts2->Stride >= 2) { Px = Pts2->V[I * static_cast<size_t>(Pts2->Stride)]; Py = Pts2->V[I * static_cast<size_t>(Pts2->Stride) + 1]; }
						else if (Pts2->K == JValue::Kind::Arr && I < Pts2->A.size() && Pts2->A[I].V.size() >= 2) { Px = Pts2->A[I].V[0]; Py = Pts2->A[I].V[1]; }
					};
					const double Dir = L.Num("dir", 1);
					for (const size_t I : { static_cast<size_t>(0), Pts2->Size() - 1 })
					{
						double Px, Py;
						PtAt(I, Px, Py);
						double A2, D2;
						Rc.P.Nearest(Px, Py, A2, D2);
						if (D2 > R.Width / 2.0 + 0.6) In10.Add(Where(Id, X, Y) + ": lane " + std::to_string(HtsSigns::ToInt(L.Num("id", 0))) + " leaves the road " + std::to_string(D2) + " m from its centre line at an end");
					}
					(void)Dir;
				}
			(void)Width;
		}
		// ---- stations
		std::vector<RailLine> Rails;
		if (!O.RailFile.empty()) { std::string Re; ReadRails(O.RailFile, W.Region, Rails, Re); }
		for (size_t Si = 0; Si < NS; ++Si)
		{
			const JValue& S = Sts->A[Si];
			const std::string Id = S.Str("id");
			const double X = S.Num("x", 0), Y = S.Num("y", 0), Z = S.Num("z", 0), Psi = S.Num("psi", 0);
			const bool Mir = S.Flag("mirror");
			StPos.push_back({ Id, X, Y });
			const JValue* Fp = S.Get("footprint");
			if (!Fp) { In12.Add(Where(Id, X, Y) + ": no footprint"); continue; }
			const double Fx0 = Fp->Num("x0", 0), Fx1 = Fp->Num("x1", 0), Fy0 = Fp->Num("y0", 0), Fy1 = Fp->Num("y1", 0);
			if (!Rails.empty())
			{
				double Best = 1e18, Bt = 0.0;
				for (const RailLine& L : Rails)
					for (size_t K = 0; K + 1 < L.P.size(); ++K)
					{
						const double Abx = L.P[K + 1][0] - L.P[K][0], Aby = L.P[K + 1][1] - L.P[K][1], L2 = Abx * Abx + Aby * Aby;
						if (L2 < 1e-12) continue;
						const double T = std::min(1.0, std::max(0.0, ((X - L.P[K][0]) * Abx + (Y - L.P[K][1]) * Aby) / L2));
						const double D = std::hypot(X - (L.P[K][0] + T * Abx), Y - (L.P[K][1] + T * Aby));
						if (D < Best) { Best = D; Bt = std::atan2(Aby, Abx) * 180.0 / Pi; }
					}
				if (Best > 2.0) In11.Add(Where(Id, X, Y) + ": the track axis is " + std::to_string(Best) + " m from the rail line");
				else if (AngleDiff180(Bt, Psi) > 3.0) In11.Add(Where(Id, X, Y) + ": heading " + std::to_string(Psi) + " against the rail " + std::to_string(Bt));
			}
			const double Sx0 = -24.0 + 24.0 - 6.0 + 0.0, Sx1 = 0.0;
			(void)Sx0; (void)Sx1;
			// solid part of the footprint: the platforms and buildings, not the track extensions (the planner writes it; the audit measures roads and ground in it)
			const JValue* So = S.Get("solid");
			const double Px0 = So ? So->Num("x0", -30.0) : -30.0, Px1 = So ? So->Num("x1", 30.0) : 30.0, Qy0 = So ? So->Num("y0", Fy0) : Fy0, Qy1 = So ? So->Num("y1", Fy1) : Fy1;
			const std::vector<std::array<double, 2>> Grid = RectGrid(X, Y, Psi, Px0, Px1, Mir ? -Qy1 : Qy0, Mir ? -Qy0 : Qy1, 6.0);
			if (OtherRoadClearance(W.Net, Grid, -1) < 2.5) In12.Add(Where(Id, X, Y) + ": a road in the station");
			double Mx = 0.0;
			for (const auto& P : Grid) Mx = std::max(Mx, std::fabs(W.Ground.At(P[0], P[1]) - Z));
			if (Mx > O.StationMaxStepM + 0.5) In13.Add(Where(Id, X, Y) + ": the ground is " + std::to_string(Mx) + " m off the platform level");
			(void)Fx0; (void)Fx1;
		}
		// ---- rows: finite, inside the landscape, FBX present
		{
			std::string IText, IE; JValue Inst;
			if (HtsSigns::ReadFile(std::string(ManifestFile).substr(0, ManifestFile.find_last_of("/\\")) + "/infra_instances.json", IText) && HtsSigns::ParseJson(IText.data(), IText.size(), Inst, IE) && Inst.IsObj())
			{
				for (const auto& Kv : Inst.O)
				{
					const std::string& Mesh = Kv.first;
					const std::string Dir = Mesh.rfind("SM_HTS_Toll_", 0) == 0 ? O.TollKitDir : (Mesh.rfind("SM_HTS_Stn_", 0) == 0 ? O.StationKitDir : O.SignKitDir);
					std::error_code Ec;
					if (!Dir.empty() && !fs::exists(HtsSigns::Path8(Dir + "/" + Mesh + ".fbx"), Ec)) In14.Add(Mesh + ": no FBX in " + Dir);
					const JValue& V = Kv.second;
					if (V.K != JValue::Kind::Mat || V.Stride != 7) { In14.Add(Mesh + ": rows are not 7 numbers"); continue; }
					for (size_t R = 0; R < V.Size(); ++R)
					{
						const double* Row = &V.V[R * 7];
						bool Ok = true;
						for (int K = 0; K < 7; ++K) Ok = Ok && std::isfinite(Row[K]);
						if (!Ok || std::fabs(Row[0]) > 8200.0 || std::fabs(Row[1]) > 8200.0 || std::fabs(Row[2]) > 5000.0) { In14.Add(Mesh + ": row " + std::to_string(R) + " is not finite or outside the landscape"); break; }
					}
				}
			}
			else In14.Add("infra_instances.json cannot be read next to the manifest");
		}
		for (size_t I = 0; I < TollPos.size(); ++I)
			for (size_t J = I + 1; J < TollPos.size(); ++J)
				if (std::hypot(TollPos[I].X - TollPos[J].X, TollPos[I].Y - TollPos[J].Y) < 140.0) In15.Add(TollPos[I].Id + " and " + TollPos[J].Id + " closer than 140 m");
		for (size_t I = 0; I < StPos.size(); ++I)
			for (size_t J = I + 1; J < StPos.size(); ++J)
				if (std::hypot(StPos[I].X - StPos[J].X, StPos[I].Y - StPos[J].Y) < 90.0) In15.Add(StPos[I].Id + " and " + StPos[J].Id + " closer than 90 m");
		AddTest(Rep, "IN01", "plaza stands on its road", "plazas", true, In01);
		AddTest(Rep, "IN02", "plaza heading equals the road heading", "plazas", true, In02);
		AddTest(Rep, "IN03", "the road is straight through the plaza and its funnel", "plazas", true, In03);
		AddTest(Rep, "IN04", "the road is level through the plaza", "plazas", true, In04);
		AddTest(Rep, "IN05", "no other road or junction within reach of the plaza", "plazas", true, In05);
		AddTest(Rep, "IN06", "no river or lake in the plaza", "plazas", true, In06);
		AddTest(Rep, "IN07", "no house in the plaza", "plazas", true, In07);
		AddTest(Rep, "IN08", "the lane count follows the road width", "plazas", false, In08);
		AddTest(Rep, "IN09", "nothing solid in a booth lane (3.4 x 4.5 m)", "pieces", true, In09);
		AddTest(Rep, "IN10", "the lane paths join the road at both ends", "paths", true, In10);
		AddTest(Rep, "IN11", "station platform parallel to the rail line, track on it", "stations", true, In11);
		AddTest(Rep, "IN12", "no road in the platforms and buildings of a station", "stations", true, In12);
		AddTest(Rep, "IN13", "the ground under a station is level", "stations", false, In13);
		AddTest(Rep, "IN14", "every mesh has its FBX, every row is finite and inside the landscape", "meshes", true, In14);
		AddTest(Rep, "IN15", "spacing between plazas and between stations", "pairs", false, In15);
		Rep.Metrics.emplace_back("toll plazas", static_cast<double>(NT));
		Rep.Metrics.emplace_back("stations", static_cast<double>(NS));
		return true;
	}
}
