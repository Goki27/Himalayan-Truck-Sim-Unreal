#include "World/Core/HtsFixtures.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsFixtures
{
	bool LoadKit(const std::string& Text, Kit& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problem = "fuel_kit.json: " + Error; return false; }
		const HtsWorld::Json* V = Root.Find("variants");
		if (!V || !V->IsObject()) { Problem = "fuel_kit.json: no \"variants\""; return false; }
		Kit Fresh;
		for (size_t I = 0; I < V->Items.size(); ++I)
		{
			const HtsWorld::Json* P = V->Items[I].Find("pieces");
			if (!P || !P->IsArray() || P->Size() == 0) { Problem = "variant " + V->Keys[I] + ": no pieces"; return false; }
			std::vector<KitPiece> L;
			for (size_t K = 0; K < P->Size(); ++K)
			{
				const HtsWorld::Json& J = P->At(K);
				KitPiece C; C.Mesh = J.StringOr("piece");
				C.X = J.NumberOr("x", NAN); C.Y = J.NumberOr("y", NAN); C.Z = J.NumberOr("z", 0.0); C.Yaw = J.NumberOr("yaw", 0.0);
				if (C.Mesh.empty() || !std::isfinite(C.X) || !std::isfinite(C.Y) || !std::isfinite(C.Z) || !std::isfinite(C.Yaw)) { Problem = "variant " + V->Keys[I] + ": piece " + std::to_string(K) + " has no name or position"; return false; }
				L.push_back(std::move(C));
			}
			Fresh[V->Keys[I]] = std::move(L);
		}
		Out = std::move(Fresh);
		return true;
	}

	bool LoadInstances(const std::string& Text, std::vector<Placed>& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error) || !Root.IsObject()) { Problem = "instances: " + (Error.empty() ? std::string("not an object") : Error); return false; }
		std::vector<Placed> Fresh;
		for (size_t I = 0; I < Root.Items.size(); ++I)
		{
			const HtsWorld::Json& Rows = Root.Items[I];
			if (!Rows.IsArray()) { Problem = "instances: " + Root.Keys[I] + " is not a list"; return false; }
			for (size_t R = 0; R < Rows.Size(); ++R)
			{
				const HtsWorld::Json& Row = Rows.At(R);
				double V[8] = {};
				bool bOk = Row.IsArray() && (Row.Size() == 7 || Row.Size() == 8);
				for (size_t K = 0; bOk && K < Row.Size(); ++K) { V[K] = Row.NumberAt(K, NAN); bOk = std::isfinite(V[K]); }
				if (!bOk) { Problem = "instances: " + Root.Keys[I] + " row " + std::to_string(R) + " is not seven numbers"; return false; }
				Fresh.push_back(Placed{ Root.Keys[I], V[0], V[1], V[2], V[3], V[4], V[5], V[6], V[7] });
			}
		}
		Out = std::move(Fresh);
		return true;
	}

	bool LoadSites(const std::string& Text, std::vector<Site>& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problem = "fixtures.json: " + Error; return false; }
		const HtsWorld::Json* L = Root.Find("sites");
		if (!L || !L->IsArray()) { Problem = "fixtures.json: no \"sites\" list"; return false; }
		std::vector<Site> Fresh; std::set<std::string> Ids;
		for (size_t I = 0; I < L->Size(); ++I)
		{
			const HtsWorld::Json& J = L->At(I);
			Site S;
			S.Kind = J.StringOr("kind"); S.Id = J.StringOr("id"); S.Name = J.StringOr("name"); S.Variant = J.StringOr("variant"); S.Group = J.StringOr("group");
			S.X = J.NumberOr("x", NAN); S.Y = J.NumberOr("y", NAN); S.Z = J.NumberOr("z", NAN); S.Yaw = J.NumberOr("yaw", NAN);
			S.RoadDistM = J.NumberOr("road_dist_m", 0.0); S.GapM = J.NumberOr("gap_m", 0.0);
			S.FillM = J.NumberOr("fill_m", 0.0);
			if (const HtsWorld::Json* Pad = J.Find("pad_m"); Pad && Pad->IsArray() && Pad->Size() == 2) { S.PadX = Pad->NumberAt(0, 0.0); S.PadY = Pad->NumberAt(1, 0.0); }
			if (const HtsWorld::Json* D = J.Find("drive"); D && D->IsArray())
				for (size_t R = 0; R < D->Size(); ++R)
				{
					const HtsWorld::Json& Row = D->At(R);
					if (!Row.IsArray() || Row.Size() != 6) { S.Drive.clear(); break; }
					std::array<double, 6> V;
					for (size_t K = 0; K < 6; ++K) V[K] = Row.NumberAt(K, NAN);
					S.Drive.push_back(V);
				}
			const std::string Where = "fixtures.json site " + std::to_string(I) + " (" + S.Id + "): ";
			if (S.Id.empty() || S.Variant.empty()) { Problem = Where + "no id or variant"; return false; }
			if (S.Kind != "fuel" && S.Kind != "prop") { Problem = Where + "kind must be fuel or prop"; return false; }
			if (!std::isfinite(S.X) || !std::isfinite(S.Y) || !std::isfinite(S.Z) || !std::isfinite(S.Yaw)) { Problem = Where + "x, y, z and yaw must be numbers"; return false; }
			if (!Ids.insert(S.Id).second) { Problem = Where + "the id is used twice"; return false; }
			Fresh.push_back(std::move(S));
		}
		Out = std::move(Fresh);
		return true;
	}

	std::vector<Placed> Platform(const Site& S)
	{
		std::vector<Placed> Out;
		if (!(S.FillM > 0.1 && S.FillM < 12.0 && S.PadX >= 3.0 && S.PadX <= 100.0 && S.PadY >= 3.0 && S.PadY <= 100.0)) return Out;
		const double Rad = S.Yaw * 3.14159265358979323846 / 180.0, C = std::cos(Rad), Sn = std::sin(Rad);
		const double High = S.FillM + 0.3, Foot = S.Z - 0.02 - High;                       // 0.3 m into the ground, the top just under the slab
		for (int Edge = 0; Edge < 4; ++Edge)
		{
			const bool bAlongX = Edge < 2;
			const double Side = Edge % 2 ? -1.0 : 1.0, Len = bAlongX ? S.PadX : S.PadY, Half = 0.5 * (bAlongX ? S.PadY : S.PadX);
			const int N = static_cast<int>(std::ceil(Len / 3.0 - 1e-9));
			for (int I = 0; I < N; ++I)
			{
				const double Along = -0.5 * Len + (I + 0.5) * Len / N;
				const double Lx = bAlongX ? Along : Side * Half, Ly = bAlongX ? Side * Half : Along;
				const double Nx = bAlongX ? 0.0 : Side, Ny = bAlongX ? Side : 0.0;                   // outward, pad frame
				const double Wx = Nx * C - Ny * Sn, Wy = Nx * Sn + Ny * C;
				Out.push_back(Placed{ "SM_HTS_Rd_BreastWall_L3_H1p5", S.X + Lx * C - Ly * Sn, S.Y + Lx * Sn + Ly * C, Foot, std::atan2(-Wx, Wy) * 180.0 / 3.14159265358979323846, Len / N / 3.0, 1.0, High / 1.5 });
			}
		}
		return Out;
	}

	Ramp Driveway(const Site& S)
	{
		Ramp Out;
		const size_t N = S.Drive.size();
		if (N < 2 || N > 64) return Out;
		double Mx = 0, My = 0;
		for (const auto& R : S.Drive)
		{
			for (double V : R) if (!std::isfinite(V)) return Out;
			if (std::hypot(R[3] - R[0], R[4] - R[1]) > 40.0) return Out;
			Mx += R[0] + R[3]; My += R[1] + R[4];
		}
		Mx /= 2.0 * N; My /= 2.0 * N;
		const auto Vert = [&Out](double X, double Y, double Z, double U, double V)
		{
			Out.Pos.insert(Out.Pos.end(), { X, Y, Z }); Out.Uv.insert(Out.Uv.end(), { U, V });
			return static_cast<int>(Out.Uv.size() / 2) - 1;
		};
		// a quad a b c d (a-b one edge, d-c the other); wound so Unreal's front face (c - a) x (b - a) looks along (Ox, Oy, Oz)
		const auto Quad = [&Out](int A, int B, int C, int D, double Ox, double Oy, double Oz)
		{
			for (const std::array<int, 3>& T : { std::array<int, 3>{ A, B, C }, std::array<int, 3>{ A, C, D } })
			{
				const double* P = &Out.Pos[T[0] * 3]; const double* Q = &Out.Pos[T[1] * 3]; const double* R = &Out.Pos[T[2] * 3];
				const double Ux = R[0] - P[0], Uy = R[1] - P[1], Uz = R[2] - P[2], Vx = Q[0] - P[0], Vy = Q[1] - P[1], Vz = Q[2] - P[2];
				const bool bRight = (Uy * Vz - Uz * Vy) * Ox + (Uz * Vx - Ux * Vz) * Oy + (Ux * Vy - Uy * Vx) * Oz >= 0.0;
				Out.Index.insert(Out.Index.end(), { T[0], bRight ? T[1] : T[2], bRight ? T[2] : T[1] });
			}
		};
		double Along = 0;
		for (size_t I = 0; I + 1 < N; ++I)
		{
			const auto& A = S.Drive[I]; const auto& B = S.Drive[I + 1];
			const double Next = Along + std::hypot(B[3] - A[3], B[4] - A[4]);
			const double La = std::hypot(A[3] - A[0], A[4] - A[1]), Lb = std::hypot(B[3] - B[0], B[4] - B[1]);
			Quad(Vert(A[0], A[1], A[2], Along / 4, 0), Vert(B[0], B[1], B[2], Next / 4, 0), Vert(B[3], B[4], B[5], Next / 4, Lb / 4), Vert(A[3], A[4], A[5], Along / 4, La / 4), 0, 0, 1);
			Along = Next;
		}
		const double Deep = (S.FillM > 0.0 && S.FillM < 12.0 ? S.FillM : 0.0) + 0.6;
		for (size_t I : { size_t(0), N - 1 })
		{
			const auto& R = S.Drive[I];
			const double Ox = 0.5 * (R[0] + R[3]) - Mx, Oy = 0.5 * (R[1] + R[4]) - My, Len = std::hypot(R[3] - R[0], R[4] - R[1]);
			double Nx = -(R[4] - R[1]), Ny = R[3] - R[0];                     // square to the row, outwards
			if (Nx * Ox + Ny * Oy < 0.0) { Nx = -Nx; Ny = -Ny; }
			const double L = std::hypot(Nx, Ny);
			if (L < 1e-6) continue;
			const double Sx = Nx / L * 2.0 * Deep, Sy = Ny / L * 2.0 * Deep;       // a bank of 1 in 2 (design value)
			Quad(Vert(R[0], R[1], R[2], 0, 0), Vert(R[3], R[4], R[5], Len / 4, 0), Vert(R[3] + Sx, R[4] + Sy, R[5] - Deep, Len / 4, Deep / 2), Vert(R[0] + Sx, R[1] + Sy, R[2] - Deep, 0, Deep / 2), Nx, Ny, 0.5 * L);
		}
		return Out;
	}

	std::vector<Light> NightLights(const Site& S, const std::vector<KitPiece>& Pieces)
	{
		// canopy sizes and the lamp head as in make_fuel_station_kit.py (piece_canopy, piece_lamp_post): name, span, clear height
		struct Roof { const char* Name; double Span, Clear; };
		static const Roof Roofs[] = { { "FS_Canopy_", 12.0, 5.2 }, { "FS_CanopyHwy_", 15.0, 6.0 }, { "FS_CanopyHill_", 8.0, 5.0 } };
		std::vector<Light> Out;
		const auto Add = [&](const KitPiece& P, double Ox, double Oy, double Oz, double Lumens)
		{
			const double R = P.Yaw * 3.14159265358979323846 / 180.0;
			const Placed W = Layout(S, { KitPiece{ P.Mesh, P.X + Ox * std::cos(R) - Oy * std::sin(R), P.Y + Ox * std::sin(R) + Oy * std::cos(R), P.Z + Oz, 0 } })[0];
			Out.push_back(Light{ W.X, W.Y, W.Z, Lumens });
		};
		for (const KitPiece& P : Pieces)
		{
			if (P.Mesh == "FS_LampPost") Add(P, 0.0, 1.0, 7.15, 3000.0);               // lumens here and below: design values, about half of a real forecourt (EN 12464-2 pump area 150 lx): the night exposure window clips the pad white above this
			for (const Roof& R : Roofs)
			{
				const std::string Name = R.Name;
				if (P.Mesh.size() != Name.size() + 1 || P.Mesh.compare(0, Name.size(), Name) != 0) continue;
				const int Bays = P.Mesh.back() - '0';
				if (Bays < 1 || Bays > 9) continue;
				for (int B = 0; B < Bays; ++B) for (double Side : { -1.0, 1.0 }) Add(P, -3.0 * Bays + 3.0 + 6.0 * B, Side * R.Span / 4.0, R.Clear - 0.15, 3500.0);
			}
		}
		return Out;
	}

	bool OnForecourt(const Site& S, double X, double Y)
	{
		if (!std::isfinite(X) || !std::isfinite(Y)) return false;
		const double Rad = S.Yaw * 3.14159265358979323846 / 180.0, C = std::cos(Rad), Sn = std::sin(Rad), Dx = X - S.X, Dy = Y - S.Y;
		if (std::fabs(Dx * C + Dy * Sn) <= 0.5 * S.PadX && std::fabs(-Dx * Sn + Dy * C) <= 0.5 * S.PadY) return true;
		if (Driveway(S).Index.empty()) return false;
		for (size_t I = 0; I + 1 < S.Drive.size(); ++I)
		{
			const auto& A = S.Drive[I]; const auto& B = S.Drive[I + 1];
			const double Q[4][2] = { { A[0], A[1] }, { B[0], B[1] }, { B[3], B[4] }, { A[3], A[4] } };
			bool bIn = false;                                                       // even-odd rule
			for (int K = 0, J = 3; K < 4; J = K++)
				if ((Q[K][1] > Y) != (Q[J][1] > Y) && X < (Q[J][0] - Q[K][0]) * (Y - Q[K][1]) / (Q[J][1] - Q[K][1]) + Q[K][0]) bIn = !bIn;
			if (bIn) return true;
		}
		return false;
	}

	Area Cleared(const Site& S, double MarginM)
	{
		const double Rad = S.Yaw * 3.14159265358979323846 / 180.0, C = std::fabs(std::cos(Rad)), Sn = std::fabs(std::sin(Rad));
		const double Px = S.PadX > 0.0 && S.PadX <= 100.0 ? S.PadX : 24.0, Py = S.PadY > 0.0 && S.PadY <= 100.0 ? S.PadY : 24.0;
		const double Hx = 0.5 * (Px * C + Py * Sn), Hy = 0.5 * (Px * Sn + Py * C);
		Area A{ S.X - Hx, S.Y - Hy, S.X + Hx, S.Y + Hy };
		if (!Driveway(S).Index.empty())
			for (const auto& R : S.Drive)
				for (int K : { 0, 3 })
				{
					A.X0 = std::min(A.X0, R[K]); A.X1 = std::max(A.X1, R[K]);
					A.Y0 = std::min(A.Y0, R[K + 1]); A.Y1 = std::max(A.Y1, R[K + 1]);
				}
		A.X0 -= MarginM; A.Y0 -= MarginM; A.X1 += MarginM; A.Y1 += MarginM;
		return A;
	}

	std::vector<Placed> Layout(const Site& S, const std::vector<KitPiece>& Pieces)
	{
		std::vector<Placed> Out;
		const double Rad = S.Yaw * 3.14159265358979323846 / 180.0, C = std::cos(Rad), Sn = std::sin(Rad);
		for (const KitPiece& P : Pieces)
		{
			const double Lx = P.X, Ly = -P.Y;
			Placed W;
			W.Mesh = P.Mesh;
			W.X = S.X + Lx * C - Ly * Sn; W.Y = S.Y + Lx * Sn + Ly * C; W.Z = S.Z + P.Z; W.Yaw = S.Yaw - P.Yaw;
			Out.push_back(std::move(W));
		}
		return Out;
	}
}
