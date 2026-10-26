#include "HtsInfraInternal.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

// Geometry helpers and the inputs of the infrastructure stage: the network, the ground, rivers and lakes, the house centres.

namespace HtsInfra
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double Cell = HtsSigns::Net::Cell;
		long long HKey(int Gx, int Gy) { return (static_cast<long long>(Gx) << 32) ^ static_cast<long long>(static_cast<unsigned int>(Gy)); }
		int CellOf(double V) { return static_cast<int>(std::floor(V / 64.0)); }
	}

	// ================================================================================ the road network
	double OtherRoadClearance(const HtsSigns::Net& N, double X, double Y, int ExcludeRoad)
	{
		double Best = 1e9;
		const int Gx = static_cast<int>(std::floor(X / Cell)), Gy = static_cast<int>(std::floor(Y / Cell));
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
				if (!C) continue;
				for (const int K : *C)
				{
					const size_t Ki = static_cast<size_t>(K);
					if (N.Su[Ki] >= 0 && N.Su[Ki] == ExcludeRoad) continue;
					const double Abx = N.Bx[Ki] - N.Ax[Ki], Aby = N.By[Ki] - N.Ay[Ki];
					const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
					const double T = std::min(1.0, std::max(0.0, ((X - N.Ax[Ki]) * Abx + (Y - N.Ay[Ki]) * Aby) / L2));
					const double D = std::hypot(X - (N.Ax[Ki] + T * Abx), Y - (N.Ay[Ki] + T * Aby)) - N.Hh[Ki];
					if (D < Best) Best = D;
				}
			}
		return Best;
	}

	double OtherRoadClearance(const HtsSigns::Net& N, const std::vector<std::array<double, 2>>& Pts, int ExcludeRoad)
	{
		double Best = 1e9;
		for (const auto& P : Pts) Best = std::min(Best, OtherRoadClearance(N, P[0], P[1], ExcludeRoad));
		return Best;
	}

	bool NearestOnRoad(const HtsSigns::Road& R, double X, double Y, double& Arc, double& Dist)
	{
		if (R.P.size() < 2) return false;
		double Best = 1e300, BestArc = 0.0;
		for (size_t K = 0; K + 1 < R.P.size(); ++K)
		{
			const double Ax = R.P[K].X, Ay = R.P[K].Y, Bx = R.P[K + 1].X, By = R.P[K + 1].Y;
			const double Abx = Bx - Ax, Aby = By - Ay, L2 = Abx * Abx + Aby * Aby;
			const double T = L2 > 1e-12 ? std::min(1.0, std::max(0.0, ((X - Ax) * Abx + (Y - Ay) * Aby) / L2)) : 0.0;
			const double D = std::hypot(X - (Ax + T * Abx), Y - (Ay + T * Aby));
			if (D < Best) { Best = D; BestArc = R.Cum[K] + T * (R.Cum[K + 1] - R.Cum[K]); }
		}
		Arc = BestArc; Dist = Best;
		return true;
	}

	void RoadAt(const HtsSigns::Road& R, double S, double& X, double& Y, double& Z, double& Tx, double& Ty)
	{
		Tx = 1.0; Ty = 0.0; X = Y = Z = 0.0;
		if (R.P.empty()) return;
		if (R.P.size() == 1) { X = R.P[0].X; Y = R.P[0].Y; Z = R.P[0].Z; return; }
		S = std::min(std::max(S, 0.0), R.Len);
		size_t K = static_cast<size_t>(std::upper_bound(R.Cum.begin(), R.Cum.end(), S) - R.Cum.begin());
		K = K == 0 ? 0 : K - 1;
		K = std::min(K, R.P.size() - 2);
		const double Seg = R.Cum[K + 1] - R.Cum[K];
		const double T = Seg > 1e-12 ? (S - R.Cum[K]) / Seg : 0.0;
		X = R.P[K].X + T * (R.P[K + 1].X - R.P[K].X);
		Y = R.P[K].Y + T * (R.P[K + 1].Y - R.P[K].Y);
		Z = R.P[K].Z + T * (R.P[K + 1].Z - R.P[K].Z);
		const double Dx = R.P[K + 1].X - R.P[K].X, Dy = R.P[K + 1].Y - R.P[K].Y, L = std::hypot(Dx, Dy);
		if (L > 1e-9) { Tx = Dx / L; Ty = Dy / L; }
	}

	std::vector<std::array<double, 2>> RectGrid(double Cx, double Cy, double PsiDeg, double X0, double X1, double Y0, double Y1, double Step)
	{
		std::vector<std::array<double, 2>> Out;
		if (!(Step > 0.1) || !(X1 >= X0) || !(Y1 >= Y0)) return Out;
		const double R = PsiDeg * (Pi / 180.0), C = std::cos(R), S = std::sin(R);
		const int Nx = std::max(1, static_cast<int>(std::ceil((X1 - X0) / Step))), Ny = std::max(1, static_cast<int>(std::ceil((Y1 - Y0) / Step)));
		if (static_cast<long long>(Nx + 1) * (Ny + 1) > 400000) return Out;
		for (int I = 0; I <= Nx; ++I)
			for (int J = 0; J <= Ny; ++J)
			{
				const double Xk = X0 + (X1 - X0) * I / Nx, Yk = -(Y0 + (Y1 - Y0) * J / Ny);        // kit y is left, world y is mirrored (see HtsInfraInternal.h)
				Out.push_back({ Cx + Xk * C - Yk * S, Cy + Xk * S + Yk * C });
			}
		return Out;
	}

	// ================================================================================ the corridor of a plaza
	void Poly::At(double S, double& Px, double& Py, double& Pz, double& Tx, double& Ty) const
	{
		Tx = 1.0; Ty = 0.0; Px = Py = Pz = 0.0;
		if (U.empty()) return;
		if (U.size() == 1) { Px = X[0]; Py = Y[0]; Pz = Z[0]; return; }
		S = std::min(std::max(S, 0.0), U.back());
		size_t K = static_cast<size_t>(std::upper_bound(U.begin(), U.end(), S) - U.begin());
		K = K == 0 ? 0 : K - 1;
		K = std::min(K, U.size() - 2);
		const double Seg = U[K + 1] - U[K], T = Seg > 1e-12 ? (S - U[K]) / Seg : 0.0;
		Px = X[K] + T * (X[K + 1] - X[K]); Py = Y[K] + T * (Y[K + 1] - Y[K]); Pz = Z[K] + T * (Z[K + 1] - Z[K]);
		const double Dx = X[K + 1] - X[K], Dy = Y[K + 1] - Y[K], L = std::hypot(Dx, Dy);
		if (L > 1e-9) { Tx = Dx / L; Ty = Dy / L; }
	}

	bool Poly::Nearest(double Qx, double Qy, double& Arc, double& Dist) const
	{
		if (U.size() < 2) return false;
		double Best = 1e300, BestArc = 0.0;
		for (size_t K = 0; K + 1 < U.size(); ++K)
		{
			const double Abx = X[K + 1] - X[K], Aby = Y[K + 1] - Y[K], L2 = Abx * Abx + Aby * Aby;
			const double T = L2 > 1e-12 ? std::min(1.0, std::max(0.0, ((Qx - X[K]) * Abx + (Qy - Y[K]) * Aby) / L2)) : 0.0;
			const double D = std::hypot(Qx - (X[K] + T * Abx), Qy - (Y[K] + T * Aby));
			if (D < Best) { Best = D; BestArc = U[K] + T * (U[K + 1] - U[K]); }
		}
		Arc = BestArc; Dist = Best;
		return true;
	}

	bool BuildRoadChain(const HtsSigns::Net& N, int RoadIdx, double Arc, double MaxLen, RoadChain& Out)
	{
		Out = RoadChain();
		if (RoadIdx < 0 || RoadIdx >= static_cast<int>(N.Roads.size())) return false;
		const HtsSigns::Road& R = N.Roads[static_cast<size_t>(RoadIdx)];
		if (R.P.size() < 2) return false;
		Arc = std::min(std::max(Arc, std::min(1.0, R.Len / 2.0)), std::max(R.Len - 1.0, R.Len / 2.0));          // the walk of the sign stage needs a piece with a direction: not exactly at an end
		std::vector<HtsSigns::Piece> Fwd = HtsSigns::Walk(N, RoadIdx, 0, MaxLen, Arc);
		std::vector<HtsSigns::Piece> Back = HtsSigns::Walk(N, RoadIdx, 1, MaxLen, R.Len - Arc);
		std::vector<HtsSigns::Piece> All;
		for (size_t I = Back.size(); I-- > 0;) { HtsSigns::Piece Pc = Back[I]; std::reverse(Pc.P.begin(), Pc.P.end()); All.push_back(std::move(Pc)); }
		for (const HtsSigns::Piece& Pc : Fwd) All.push_back(Pc);
		const HtsSigns::Chain Ch = HtsSigns::MakeChain(All, nullptr);
		if (Ch.P.size() < 2) return false;
		for (size_t I = 0; I < Ch.P.size(); ++I)
		{
			Out.P.U.push_back(Ch.U[I]); Out.P.X.push_back(Ch.P[I].X); Out.P.Y.push_back(Ch.P[I].Y); Out.P.Z.push_back(Ch.P[I].Z);
			Out.P.Struct.push_back(Ch.Struct[I]);
			Out.P.Road.push_back(N.RoadOfUid(Ch.Uid[I]));
		}
		for (const HtsSigns::Piece& Pc : All) Out.Roads.insert(Pc.Road);
		Out.Roads.insert(RoadIdx);
		for (size_t J = 0; J < N.J.size(); ++J)
		{
			const auto& Arms = N.J[J].Arms;
			if (Arms.empty() || Arms.size() > 2) continue;
			bool AllOwn = true;
			for (const HtsSigns::Arm& A : Arms) AllOwn = AllOwn && Out.Roads.count(A.Idx) > 0;
			if (AllOwn) Out.Junc.insert(static_cast<int>(J));
		}
		{
			double Px, Py, Pz, Tx, Ty;
			RoadAt(R, Arc, Px, Py, Pz, Tx, Ty);
			double A1, D1;
			Out.U0 = Out.P.Nearest(Px, Py, A1, D1) ? A1 : 0.0;
		}
		return true;
	}

	double OtherRoadClearance(const HtsSigns::Net& N, double X, double Y, const RoadChain& Own)
	{
		double Best = 1e9;
		const int Gx = static_cast<int>(std::floor(X / Cell)), Gy = static_cast<int>(std::floor(Y / Cell));
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
				if (!C) continue;
				for (const int K : *C)
				{
					const size_t Ki = static_cast<size_t>(K);
					const int Su = N.Su[Ki];
					if (Su >= 0 && Own.Roads.count(Su)) continue;
					if (Su < 0 && Own.Junc.count(-1 - Su)) continue;
					const double Abx = N.Bx[Ki] - N.Ax[Ki], Aby = N.By[Ki] - N.Ay[Ki];
					const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
					const double T = std::min(1.0, std::max(0.0, ((X - N.Ax[Ki]) * Abx + (Y - N.Ay[Ki]) * Aby) / L2));
					const double D = std::hypot(X - (N.Ax[Ki] + T * Abx), Y - (N.Ay[Ki] + T * Aby)) - N.Hh[Ki];
					if (D < Best) Best = D;
				}
			}
		return Best;
	}

	double OtherRoadClearance(const HtsSigns::Net& N, const std::vector<std::array<double, 2>>& Pts, const RoadChain& Own)
	{
		double Best = 1e9;
		for (const auto& P : Pts) Best = std::min(Best, OtherRoadClearance(N, P[0], P[1], Own));
		return Best;
	}

	// ================================================================================ houses
	void HouseGrid::Build()
	{
		Cells.clear();
		for (size_t I = 0; I < P.size(); ++I) Cells[HKey(CellOf(P[I][0]), CellOf(P[I][1]))].push_back(static_cast<int>(I));
	}

	bool HouseGrid::NearRect(double Cx, double Cy, double PsiDeg, double X0, double X1, double Y0, double Y1, double M) const
	{
		if (P.empty()) return false;
		const double R = PsiDeg * (Pi / 180.0), C = std::cos(R), S = std::sin(R);
		const double Reach = std::hypot(std::max(std::fabs(X0), std::fabs(X1)), std::max(std::fabs(Y0), std::fabs(Y1))) + M + 1.0;
		const int G0x = CellOf(Cx - Reach), G1x = CellOf(Cx + Reach), G0y = CellOf(Cy - Reach), G1y = CellOf(Cy + Reach);
		if (static_cast<long long>(G1x - G0x + 1) * (G1y - G0y + 1) > 4000) return false;
		for (int Gx = G0x; Gx <= G1x; ++Gx)
			for (int Gy = G0y; Gy <= G1y; ++Gy)
			{
				const auto It = Cells.find(HKey(Gx, Gy));
				if (It == Cells.end()) continue;
				for (const int I : It->second)
				{
					const double Dx = P[static_cast<size_t>(I)][0] - Cx, Dy = P[static_cast<size_t>(I)][1] - Cy;
					const double Xk = Dx * C + Dy * S, Yw = -Dx * S + Dy * C, Yk = -Yw;       // into the kit frame (x ahead, y left)
					if (Xk >= X0 - M && Xk <= X1 + M && Yk >= Y0 - M && Yk <= Y1 + M) return true;
				}
			}
		return false;
	}

	// ================================================================================ the inputs of a run
	bool LoadWorld(const Options& O, World& W, std::string& Error, const LogFn& Log)
	{
		HtsSigns::Options So;
		So.Region = O.Region; So.RegionsJson = O.RegionsJson; So.HaveCenter = O.HaveCenter; So.Lat0 = O.Lat0; So.Lon0 = O.Lon0;
		if (!HtsSigns::LoadRegion(So, W.Region, Error)) return false;
		if (O.NetFile.empty()) { Error = "no road network file"; return false; }
		if (!W.Net.Load(O.NetFile, Error)) return false;
		W.Net.BuildIndex();
		if (O.GroundFn) W.Ground.SetFunction(O.GroundFn);
		else if (O.GroundFile.empty()) { Error = "no ground file"; return false; }
		else if (!W.Ground.Load(O.GroundFile, Error)) return false;
		std::string Rivers = O.RiversFile, Lakes = O.LakesFile;
		std::error_code Ec;
		auto Find = [&](const char* Suffix) -> std::string
		{
			if (O.GeneratedDir.empty()) return std::string();
			const std::string P = O.GeneratedDir + "/" + O.Region + "/kumaon" + Suffix;
			return std::filesystem::exists(HtsSigns::Path8(P), Ec) ? P : std::string();
		};
		if (Rivers.empty()) Rivers = Find("_rivers.json");
		if (Lakes.empty()) Lakes = Find("_lakes.json");
		std::string WErr;
		if (!W.Water.Load(Rivers, Lakes, WErr)) { Log("WARNING: " + WErr + " (no rivers and lakes)"); }
		else W.HaveRivers = !Rivers.empty() || !Lakes.empty();
		if (!O.VillagesFile.empty() && std::filesystem::exists(HtsSigns::Path8(O.VillagesFile), Ec))
		{
			std::string Text, E;
			HtsSigns::JValue V;
			if (HtsSigns::ReadFile(O.VillagesFile, Text) && HtsSigns::ParseJson(Text.data(), Text.size(), V, E) && V.IsObj())
			{
				for (const auto& M : V.O)
				{
					if (M.second.K == HtsSigns::JValue::Kind::Mat && M.second.Stride >= 2)
						for (size_t R = 0; R < M.second.Size(); ++R) W.Houses.P.push_back({ M.second.V[R * static_cast<size_t>(M.second.Stride)], M.second.V[R * static_cast<size_t>(M.second.Stride) + 1] });
					else if (M.second.K == HtsSigns::JValue::Kind::Arr)
						for (const auto& Row : M.second.A) if (Row.K == HtsSigns::JValue::Kind::Nums && Row.V.size() >= 2) W.Houses.P.push_back({ Row.V[0], Row.V[1] });
				}
				Log("houses: " + std::to_string(W.Houses.P.size()));
			}
			else Log("WARNING: " + O.VillagesFile + " cannot be read: " + E + " (no houses)");
		}
		W.Houses.Build();
		return true;
	}
}
