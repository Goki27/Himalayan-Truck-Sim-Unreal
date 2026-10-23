// Acceptance tests of the gantries (GT01-GT08): every gantry of a gantry_manifest.json measured against the network, ground, water and roadside signs that are there NOW.
// GT01-GT05 are written here from the manifest (they do not use the placer's search); GT06 asks the placer's own rules about the spot once more (it names the rule that fails when the roads changed after the gantry was made).

#include "HtsSigns.h"

#include "HtsSignsGantry.h"
#include "HtsSignsInput.h"
#include "HtsSignsJson.h"
#include "HtsSignsNet.h"
#include "HtsSignsPlan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <unordered_set>

namespace HtsSigns
{
	void AuditGantriesDoc(const Context& C, Planner& Pn, const JValue& SignsDoc, const JValue& GDoc, const std::vector<std::array<double, 2>>* Obstacles, double BetweenR, double Spacing, AuditReport& R)
	{
		const Net& N = C.N;
		R = AuditReport();
		const JValue* Gs = GDoc.Get("gantries");
		if (!Gs) return;
		R.Signs = static_cast<int>(Gs->A.size());
		auto Add = [&](const char* Id, const char* Name, long long Count, bool Critical, const std::vector<std::string>& Off)
		{
			AuditTest T;
			T.Id = Id; T.Name = Name; T.Unit = "gantries"; T.Value = static_cast<double>(Count); T.Limit = 0.0; T.Critical = Critical; T.Pass = Count == 0;
			if (!T.Pass) { for (size_t I = 0; I < Off.size() && I < 5; ++I) T.Examples += (I ? "; " : "") + Off[I]; T.Offenders = Off; if (T.Offenders.size() > 200) T.Offenders.resize(200); }
			R.Tests.push_back(std::move(T));
		};
		std::vector<Gantry::SignPos> SignPositions;
		if (const JValue* Ss = SignsDoc.Get("signs"))
			for (const JValue& S : Ss->A) SignPositions.push_back({ S.Num("x", 0.0), S.Num("y", 0.0), S.Str("type") != "route" ? S.Num("w", 1.0) * 0.5 : 0.4 });
		Gantry::Placer Gp(N, C.G, SignPositions, C.W);
		Gp.BetweenR = BetweenR > 0.0 ? BetweenR : -1.0;
		if (Obstacles) Gp.SetObstacles(*Obstacles, 7.0);
		const Gantry::EndIndex Ends(N);
		std::vector<std::string> Legs, Struct, Height, Ground, Water, Placer, Apart;
		JValue Pseudo = JValue::Object();
		JValue PseudoSigns = JValue::Array();
		std::vector<std::array<double, 2>> Centres;
		auto Where = [](const JValue& G) { char B[96]; std::snprintf(B, sizeof(B), " (%.0f, %.0f)", G.Num("x", 0), G.Num("y", 0)); return G.Str("id") + B; };
		for (const JValue& G : Gs->A)
		{
			const double X = G.Num("x", 0.0), Y = G.Num("y", 0.0), Z = G.Num("z", 0.0), Yaw = G.Num("yaw_deg", 0.0), Span = G.Num("span", 0.0);
			const double Fx = std::cos(Yaw * (3.14159265358979323846 / 180.0)), Fy = std::sin(Yaw * (3.14159265358979323846 / 180.0));
			const double T[2] = { -Fx, -Fy }, Left[2] = { -Fy, Fx };
			double Lx[2] = { X + Left[0] * Span / 2, X - Left[0] * Span / 2 }, Ly[2] = { Y + Left[1] * Span / 2, Y - Left[1] * Span / 2 }, Lz[2] = { 0.0, 0.0 };
			if (const JValue* Lg = G.Get("legs"))                         // a parsed file holds the two rows as a matrix, a document made by the stage as lists of values
				for (int I = 0; I < 2; ++I)
				{
					double Row[3] = { 0.0, 0.0, 0.0 };
					bool Ok = false;
					if (Lg->K == JValue::Kind::Mat && Lg->Size() >= 2 && Lg->Stride >= 3) { for (int K = 0; K < 3; ++K) Row[K] = Lg->V[static_cast<size_t>(I * Lg->Stride + K)]; Ok = true; }
					else if (Lg->K == JValue::Kind::Arr && Lg->A.size() >= 2) { const JValue& R2 = Lg->A[static_cast<size_t>(I)]; if (R2.K == JValue::Kind::Nums && R2.V.size() >= 3) { for (int K = 0; K < 3; ++K) Row[K] = R2.V[static_cast<size_t>(K)]; Ok = true; } else if (R2.K == JValue::Kind::Arr && R2.A.size() >= 3) { for (int K = 0; K < 3; ++K) Row[K] = R2.A[static_cast<size_t>(K)].N; Ok = true; } }
					if (Ok) { Lx[I] = Row[0]; Ly[I] = Row[1]; Lz[I] = Row[2]; }
				}
			std::vector<std::array<double, 2>> Foot[2];
			for (int I = 0; I < 2; ++I)
				for (int Sx = -1; Sx <= 1; ++Sx)
					for (int Sy = -1; Sy <= 1; ++Sy) Foot[I].push_back({ Lx[I] + Sx * Gantry::LEG_HALF * T[0] + Sy * Gantry::LEG_HALF * Left[0], Ly[I] + Sx * Gantry::LEG_HALF * T[1] + Sy * Gantry::LEG_HALF * Left[1] });
			Centres.push_back({ X, Y });
			// GT01: both leg footprints keep 3 m from the edge of every road and every pad
			{
				std::vector<std::array<double, 2>> Both = Foot[0];
				Both.insert(Both.end(), Foot[1].begin(), Foot[1].end());
				if (N.ClearanceBelow(Both, Gantry::CLEAR_EDGE_LEG - 0.01)) Legs.push_back(Where(G) + " a leg stands closer than 3 m to a road edge or a pad");
			}
			// GT02: the span keeps 12 m from every bridge and tunnel
			{
				const double P0[2] = { Lx[0], Ly[0] }, P1[2] = { Lx[1], Ly[1] };
				const double Cx = 0.5 * (P0[0] + P1[0]), Cy = 0.5 * (P0[1] + P1[1]);
				const int Gx = static_cast<int>(FloorDiv(Cx, Net::Cell)), Gy = static_cast<int>(FloorDiv(Cy, Net::Cell));
				const int Rr = static_cast<int>(FloorDiv(Span / 2 + Gantry::STRUCT_CLEAR + 30.0, Net::Cell)) + 1;
				double Best = std::numeric_limits<double>::infinity();
				for (int A = -Rr; A <= Rr; ++A)
					for (int B = -Rr; B <= Rr; ++B)
					{
						const std::vector<int>* V = N.CellAt(Gx + A, Gy + B);
						if (!V) continue;
						for (const int K : *V)
						{
							const int U = N.Su[static_cast<size_t>(K)];
							if (U < 0 || !N.Roads[static_cast<size_t>(U)].Struct) continue;
							const double Sa[2] = { N.Ax[static_cast<size_t>(K)], N.Ay[static_cast<size_t>(K)] }, Sb[2] = { N.Bx[static_cast<size_t>(K)], N.By[static_cast<size_t>(K)] };
							Best = std::min(Best, Gantry::SegSegDist(P0, P1, Sa, Sb));
						}
					}
				if (Best < Gantry::STRUCT_CLEAR - 0.01) Struct.push_back(Where(G) + " the span is " + std::to_string(Best).substr(0, 5) + " m from a bridge or tunnel");
			}
			// GT03: the lowest board edge over the road surface that is there now (the road may have been raised after the gantry was made)
			{
				const int Ri = N.RoadOfUid(ToInt64(G.Num("road", -1.0)));
				double ZRoad = 0.0;
				bool Have = false;
				if (Ri >= 0)
				{
					const Road& Rd = N.Roads[static_cast<size_t>(Ri)];
					double Bd = std::numeric_limits<double>::infinity();
					for (size_t K = 0; K + 1 < Rd.P.size(); ++K)
					{
						const double Dx = Rd.P[K + 1].X - Rd.P[K].X, Dy = Rd.P[K + 1].Y - Rd.P[K].Y, L2 = std::max(Dx * Dx + Dy * Dy, 1e-12);
						const double Tt = std::min(1.0, std::max(0.0, ((X - Rd.P[K].X) * Dx + (Y - Rd.P[K].Y) * Dy) / L2));
						const double D = std::hypot(X - (Rd.P[K].X + Tt * Dx), Y - (Rd.P[K].Y + Tt * Dy));
						if (D < Bd) { Bd = D; ZRoad = Rd.P[K].Z + Tt * (Rd.P[K + 1].Z - Rd.P[K].Z); Have = true; }
					}
					if (Bd > 1.0) Have = false;
				}
				if (!Have) Height.push_back(Where(G) + " the road it stands on is not under it any more");
				else if ((Z + Gantry::BOARD_BOTTOM) - ZRoad < 5.5 - 0.01) Height.push_back(Where(G) + " the lowest board edge is " + std::to_string((Z + Gantry::BOARD_BOTTOM) - ZRoad).substr(0, 5) + " m over the road");
			}
			// GT04: the legs stand on the ground that is there now (leg z = ground at the leg axis), the pivot on the ground at the road centre
			{
				bool Bad = false;
				std::string What;
				for (int I = 0; I < 2; ++I) { const double D = Lz[I] - C.G.At(Lx[I], Ly[I]); if (std::fabs(D) > 0.05) { Bad = true; What = "leg " + std::to_string(I) + " is " + std::to_string(D).substr(0, 6) + " m off the ground"; } }
				const double Dp = Z - C.G.At(X, Y);
				if (std::fabs(Dp) > 0.05) { Bad = true; What = "the pivot is " + std::to_string(Dp).substr(0, 6) + " m off the ground"; }
				if (Bad) Ground.push_back(Where(G) + " " + What);
			}
			// GT05: no leg in a river (3.5 m clear of its edge unless the road itself is in the river band) or a lake
			{
				const std::vector<std::array<double, 2>> One = { { X, Y } };
				const double Rr = C.W.RiverClearance(One);
				const double Rv = std::min(C.W.RiverClearance(Foot[0]), C.W.RiverClearance(Foot[1]));
				if (Rv < std::min(WATER_CLEAR, Rr + 0.5) - 0.01) Water.push_back(Where(G) + " a leg stands in or at a river");
				else if (C.W.InLake(Foot[0]) || C.W.InLake(Foot[1])) Water.push_back(Where(G) + " a leg stands in a lake");
			}
			// GT06: the rules of the placer, asked once more of this spot on the network, ground and signs of now
			{
				const int64_t Au = ToInt64(G.Num("approach_road", -1.0));
				const int J = ToInt(G.Num("junction", -1.0));
				if (J < 0 || J >= static_cast<int>(N.J.size())) Placer.push_back(Where(G) + " junction " + std::to_string(J) + " does not exist");
				else
				{
					bool Tested = false;
					std::string Reason;
					for (const Arm& A : N.J[static_cast<size_t>(J)].Arms)
					{
						if (A.Uid != Au) continue;
						const Chain Ch = Gantry::BuildChain(N, Ends, J, A, 420.0);
						if (Ch.P.empty()) continue;
						const Gantry::XYChain XC(Ch);
						size_t Best = 0;
						double Bd = std::numeric_limits<double>::infinity();
						for (size_t K = 0; K < Ch.P.size(); ++K) { const double D = std::hypot(Ch.P[K].X - X, Ch.P[K].Y - Y); if (D < Bd) { Bd = D; Best = K; } }
						if (Bd > 1.5) continue;                                          // this arm's chain does not pass the pivot (a loop road has two arms)
						Gp.Fail = FailCounter();
						Gantry::Spot Sp;
						Tested = true;
						if (Gp.Eval(XC, static_cast<int>(Best), Sp)) { Reason.clear(); break; }
						Reason = Gp.Fail.Items.empty() ? std::string("a rule of the placer") : Gp.Fail.Items.back().first;
					}
					if (!Tested) Placer.push_back(Where(G) + " no road chain of that junction arm passes the pivot");
					else if (!Reason.empty()) Placer.push_back(Where(G) + " breaks a rule of the placer: " + Reason);
				}
			}
			// GT07: the lines: the gantry as a direction board of its approach (arm exists, shortest way, arrow, no U-turn line, faces the traffic)
			{
				JValue S = JValue::Object();
				S.Add("type", JValue::Text("dir")); S.Add("id", JValue::Text(G.Str("id"))); S.Add("x", JValue::Dbl(X)); S.Add("y", JValue::Dbl(Y)); S.Add("z", JValue::Dbl(Z)); S.Add("yaw_deg", JValue::Dbl(Yaw));
				S.Add("w", JValue::Dbl(1.0)); S.Add("road", JValue::Int(ToInt64(G.Num("approach_road", -1.0)))); S.Add("junction", JValue::Int(ToInt(G.Num("junction", -1.0))));
				S.Add("before_m", JValue::Dbl(G.Num("before_m", 0.0))); S.Add("lateral_m", JValue::Dbl(0.0));
				const JValue* Ds = G.Get("dests");
				S.Add("dests", Ds ? *Ds : JValue::Array());
				PseudoSigns.Push(std::move(S));
			}
		}
		// GT08: two gantries keep the spacing
		for (size_t A = 0; A < Centres.size(); ++A)
			for (size_t B = A + 1; B < Centres.size(); ++B)
				if (std::hypot(Centres[A][0] - Centres[B][0], Centres[A][1] - Centres[B][1]) < Spacing - 0.01) Apart.push_back(Gs->A[A].Str("id") + " and " + Gs->A[B].Str("id") + " are closer than " + std::to_string(static_cast<int>(Spacing)) + " m");
		Pseudo.Add("signs", std::move(PseudoSigns));
		AuditReport Lines;
		AuditSigns(C, Pn, Pseudo, Lines);
		std::vector<std::string> LineOff;
		long long LineCount = 0;
		for (const AuditTest& T : Lines.Tests)
			if (T.Id == "SG08" || T.Id == "SG09" || T.Id == "SG12") { LineCount += static_cast<long long>(T.Value); for (const std::string& O : T.Offenders) LineOff.push_back(T.Id + " " + O); }
		Add("GT01", "no leg stands closer than 3 m to a road edge or a junction pad", static_cast<long long>(Legs.size()), true, Legs);
		Add("GT02", "the span keeps 12 m from every bridge and tunnel", static_cast<long long>(Struct.size()), true, Struct);
		Add("GT03", "the lowest board edge is at least 5.5 m over the road surface", static_cast<long long>(Height.size()), true, Height);
		Add("GT04", "the legs and the pivot stand on the ground that is there now", static_cast<long long>(Ground.size()), true, Ground);
		Add("GT05", "no leg stands in a river or a lake", static_cast<long long>(Water.size()), true, Water);
		Add("GT06", "every rule of the placer still holds for the spot (other roads, pads and signs 15 m, straight road, sight, buildings ...)", static_cast<long long>(Placer.size()), true, Placer);
		Add("GT07", "every line names an arm along which its place is reached by the shortest way, with its arrow, and none turns back (U-turn)", LineCount, true, LineOff);
		Add("GT08", "two gantries keep the spacing", static_cast<long long>(Apart.size()), false, Apart);
		R.Metrics.emplace_back("gantries", static_cast<double>(Gs->A.size()));
	}

	bool AuditGantries(const GantryOptions& Go, const std::string& GantryManifestFile, AuditReport& Out, const LogFn& LogIn)
	{
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});
		Options Opt = Go.Base;
		Opt.MatchRefs = false;
		std::string Text, Err;
		JValue GDoc, SDoc;
		if (!ReadFile(GantryManifestFile, Text) || !ParseJson(Text.data(), Text.size(), GDoc, Err)) { Log("ERROR: cannot read " + GantryManifestFile + " " + Err); return false; }
		const std::string SignsFile = !Go.ManifestFile.empty() ? Go.ManifestFile : Opt.OutDir + "/signs_manifest.json";
		if (!ReadFile(SignsFile, Text) || !ParseJson(Text.data(), Text.size(), SDoc, Err)) { Log("ERROR: cannot read " + SignsFile + " " + Err); return false; }
		Context C;
		if (!Prepare(Opt, C, Log, Err)) { Log("ERROR: " + Err); return false; }
		Planner Pn(C.N, C.At, C.Cand);
		Pn.Build();
		std::vector<std::array<double, 2>> Bxy;
		bool HaveObst = false;
		if (!Go.NoBuildings && !Go.VillagesFile.empty() && ReadFile(Go.VillagesFile, Text))
		{
			JValue V;
			if (ParseJson(Text.data(), Text.size(), V, Err) && V.K == JValue::Kind::Obj)
			{
				for (const auto& M : V.O)
					if (M.second.K == JValue::Kind::Mat) { for (size_t R = 0; R < M.second.Size(); ++R) Bxy.push_back({ M.second.V[R * static_cast<size_t>(M.second.Stride)], M.second.V[R * static_cast<size_t>(M.second.Stride) + 1] }); }
				HaveObst = true;
			}
		}
		AuditGantriesDoc(C, Pn, SDoc, GDoc, HaveObst ? &Bxy : nullptr, Go.BetweenR, Go.Spacing, Out);
		return true;
	}
}
