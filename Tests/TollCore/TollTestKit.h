#pragma once

// Helpers of the toll core tests: a synthetic plaza, a wallet that records, and a kinematic truck that cannot pass a closed barrier arm.

#include <cmath>
#include <string>
#include <vector>

#include "HtsTest.h"
#include "Toll/Core/HtsTollController.h"
#include "Toll/Core/HtsTollFees.h"
#include "Toll/Core/HtsTollPlaza.h"

namespace TollTest
{
	using namespace HtsToll;
	constexpr double Pi = 3.14159265358979323846;

	/** A plaza of N lanes at (X, Y) heading PsiDeg, built the way the stage writes it: lane k has its centre at (k - (N-1)/2) * Pitch, lanes left of the centre line (v >= 0) go with the heading. */
	inline Plaza MakePlaza(int N = 4, double X = 100.0, double Y = -50.0, double PsiDeg = 33.0, double CarRs = 90.0)
	{
		Plaza P;
		P.Id = "TTEST"; P.Name = "Test plaza"; P.NameHi = "टेस्ट"; P.Ref = "NH 0";
		P.X = X; P.Y = Y; P.Z = 10.0; P.PsiDeg = PsiDeg; P.Pitch = 5.9; P.LaneClear = 4.0; P.Island = 1.9; P.CarRs = CarRs;
		for (int K = 0; K < N; ++K)
		{
			Lane L;
			L.Index = K;
			L.CentreV = (K - (N - 1) / 2.0) * P.Pitch;
			L.Dir = L.CentreV >= -1e-9 ? 1 : -1;
			L.Type = LaneType::Cash;
			L.StopS = -1.5;
			L.ArmS = 2.2;
			L.BarrierIndex = K;
			P.Lanes.push_back(L);
			Barrier B;
			B.Lane = K; B.XKit = L.Dir * L.ArmS; B.YKit = L.CentreV - L.Dir * 2.4; B.Z = P.Z + 1.2;
			P.Barriers.push_back(B);
		}
		return P;
	}

	inline FeeTable DefaultFees() { return FeeTable(); }

	struct Purse : Wallet
	{
		double Money = 0;
		bool bAccount = true, bRefuse = false;
		int Payments = 0;
		double Paid = 0;
		std::string LastMemo;
		bool HasAccount() const override { return bAccount; }
		double Balance() const override { return Money; }
		bool Pay(double Rs, const std::string& Memo) override
		{
			if (bRefuse || !(Rs > 0.0) || !std::isfinite(Rs) || Rs > Money) return false;
			Money -= Rs; Paid += Rs; ++Payments; LastMemo = Memo;
			return true;
		}
	};

	/** A lane point (s along the lane's driving direction, v lateral) in game metres: the inverse of ToPlaza. */
	inline void LaneToWorld(const Plaza& P, int Lane, double S, double VOff, double& Wx, double& Wy)
	{
		const HtsToll::Lane& L = P.Lanes[static_cast<size_t>(Lane)];
		const double U = L.Dir * S, V = L.CentreV + VOff, Yu = -V;
		const double R = P.PsiDeg * Pi / 180.0, C = std::cos(R), Sn = std::sin(R);
		Wx = P.X + U * C - Yu * Sn;
		Wy = P.Y + U * Sn + Yu * C;
	}

	/** A truck on one lane: front at FrontS (lane coordinate), driving along the lane, or reversing when Reverse is set (it still points along the lane). It accelerates toward the commanded speed and cannot pass a closed arm. */
	struct Truck
	{
		int Id = 1, Lane = 0;
		double FrontS = -60.0, Length = 12.0, Speed = 0.0, Cmd = 0.0, Width = 2.6, VOff = 0.0;
		VehicleClass Cls = VehicleClass::Truck3;
		double Accel = 2.0, Brake = 4.0;
		bool bFree = false;

		Vehicle Sample(const Plaza& P) const
		{
			Vehicle V;
			V.Id = Id; V.HalfWidth = Width / 2; V.Cls = Cls; V.SpeedMps = Speed; V.bFree = bFree;
			LaneToWorld(P, Lane, FrontS, VOff, V.Fx, V.Fy);
			LaneToWorld(P, Lane, FrontS - Length, VOff, V.Rx, V.Ry);
			return V;
		}

		/** Moves for Dt with the arm angle of its lane (the arm solid below 35 degrees: front limited to the arm line when moving forward, the rear when reversing). */
		void Move(double Dt, const Plaza& P, double ArmDeg)
		{
			const double A = Cmd > Speed ? Accel : Brake;
			Speed = Cmd > Speed ? std::min(Cmd, Speed + A * Dt) : std::max(Cmd, Speed - A * Dt);
			double Next = FrontS + Speed * Dt;
			const double Arm = P.Lanes[static_cast<size_t>(Lane)].ArmS;
			if (ArmDeg < 35.0)
			{
				if (FrontS <= Arm - 0.1 && Next > Arm - 0.1) { Next = Arm - 0.1; Speed = 0.0; }                          // front against the closed arm
				if (FrontS - Length >= Arm + 0.1 && Next - Length < Arm + 0.1) { Next = Arm + 0.1 + Length; Speed = 0.0; }  // rear against it (reversing in from the exit)
			}
			FrontS = Next;
		}
	};

	/** Runs the controller with the trucks for Seconds at 60 frames a second; Events collects everything. */
	inline void Run(Controller& C, std::vector<Truck>& Trucks, Wallet* W, double Seconds, std::vector<Event>& Events, double Clock = 8.0, double Dt = 1.0 / 60.0)
	{
		const Plaza& P = C.GetPlaza();
		for (double T = 0.0; T < Seconds; T += Dt)
		{
			std::vector<Vehicle> Vs;
			for (const Truck& Tr : Trucks) Vs.push_back(Tr.Sample(P));
			C.Update(Dt, Vs, W, Clock + T / 3600.0, Events);
			for (Truck& Tr : Trucks) Tr.Move(Dt, P, C.ArmDeg(Tr.Lane));
		}
	}

	inline int Count(const std::vector<Event>& E, Event::Kind K) { int N = 0; for (const Event& X : E) if (X.K == K) ++N; return N; }
}
