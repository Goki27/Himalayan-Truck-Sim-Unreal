// The slip driveline of the vehicle core (Vehicle::StepSlipWheels): wheel angular velocities, engine inertia, clutch, differentials and slip-ratio tyres.
// Structure after Jolt's WheeledVehicleController (one implicit solve of engine + clutch + wheels per step, brake torque that can stop a wheel but not turn it round) and
// KinetiForge (slip ratio with a floor speed, relaxation of the slip angle, a patch anchor at low speed); tyre curve and numbers in HtsVehTyre.h (Chrono TMeasy truck set).
// Equations of one step (dt): engine   (Ie/dt + S) we - S G sum(w_k wk) = Ie we0/dt + Te
//                             wheel k  (Ik/dt + R ck)(wk - wk0) = Tk - Tb_k - Trr_k - R Fx0_k   with Tk = w_k G eta S (we - G sum(w_j wj)) (+ locked-differential couplings)
// where the tyre force is linearised as Fx = Fx0 + ck (wk - wk0). The clutch torque is clamped to its capacity (then it is a fixed torque and the system is solved again).
#include "Vehicle/Core/HtsVehVehicle.h"
#include "Vehicle/Core/HtsVehClutch.h"

namespace HtsVeh
{
	namespace
	{
		/** Solves A x = b (n x n, row-major) by Gaussian elimination with partial pivoting, the solution replaces b; false when singular. */
		bool SolveDense(std::vector<double>& A, std::vector<double>& B, int N)
		{
			for (int C = 0; C < N; ++C)
			{
				int Piv = C;
				for (int R = C + 1; R < N; ++R) if (std::fabs(A[R * N + C]) > std::fabs(A[Piv * N + C])) Piv = R;
				if (std::fabs(A[Piv * N + C]) < 1e-12) return false;
				if (Piv != C) { for (int K = 0; K < N; ++K) std::swap(A[C * N + K], A[Piv * N + K]); std::swap(B[C], B[Piv]); }
				for (int R = C + 1; R < N; ++R)
				{
					const double F = A[R * N + C] / A[C * N + C];
					if (F == 0.0) continue;
					for (int K = C; K < N; ++K) A[R * N + K] -= F * A[C * N + K];
					B[R] -= F * B[C];
				}
			}
			for (int R = N - 1; R >= 0; --R)
			{
				double Sum = B[R];
				for (int K = R + 1; K < N; ++K) Sum -= A[R * N + K] * B[K];
				B[R] = Sum / A[R * N + R];
			}
			return true;
		}
	}

	void Vehicle::StepSlipWheels(const BodyState& Body, const DriverInput& /*In: the locks are the dog clutches of Vehicle::Step*/, double Dt, const std::vector<Patch>& Patches, const std::vector<double>& BrakeForce,
		const EngineIn& Eng, ForceTorque& Acc, bool& bAnySpin, bool& bAnyLock, double& BrakeOut, double& DriveForceOut)
	{
		const int32_t NW = static_cast<int32_t>(Wheels.size());
		const V3 Com = Body.Com;

		// ---- the tyre at the current wheel speed, linearised for the implicit step: F = F0 + c (omega - omega0)
		struct Lin { double Fx0 = 0.0, C = 0.0, Tb = 0.0, Trr = 0.0, Vd = 1.0; bool bDriven = false; };
		std::vector<Lin> L(NW);
		int32_t NDrivenTotal = 0;
		for (int32_t i = 0; i < NW; ++i)
		{
			Wheel& Wh = Wheels[i];
			const AxleSpec& A = S.Axles[Wh.Axle];
			const Patch& P = Patches[i];
			Lin& Li = L[i];
			Li.bDriven = A.bDriven && S.bHasEngine;
			if (Li.bDriven) ++NDrivenTotal;
			Li.Tb = BrakeForce[i] * P.Radius;
			if (!P.bContact) continue;
			if (S.bABS && Li.Tb > 1.0)
			{
				// ABS: the brake torque falls once the slip passes the peak of the tyre curve (full at 1.1 x the peak slip, zero at 1.8 x)
				const double K0 = (Wh.Omega * P.Radius - P.VLong) / std::max(std::fabs(P.VLong), S.TyreSlipFloor);
				if (std::fabs(P.VLong) > 2.0 && K0 < 0.0)
				{
					const double Cut = Clamp01(1.0 - (-K0 - 1.1 * Tyre.PeakSlipLong) / (0.7 * Tyre.PeakSlipLong));
					if (Cut < 1.0) AbsTimer = 1.0;          // the ABS regulates: the exhaust brake and the retarder stay off for a second (Vehicle::Step)
					Li.Tb *= Cut;
				}
			}
			Li.Vd = std::max(std::fabs(P.VLong), S.TyreSlipFloor);
			const double Kappa = (Wh.Omega * P.Radius - P.VLong) / Li.Vd;
			const double TanRaw = P.VLat / Li.Vd;
			// lateral relaxation: the slip angle the tyre feels follows the real one over a rolling distance (implicit form)
			const double Rel = S.TyreRelaxation > 1e-3 ? Clamp(std::max(std::fabs(P.VLong), 0.5) * Dt / RelaxationAt(S.TyreRelaxation, P.Load / P.N0), 0.0, 1.0) : 1.0;      // the relaxation length grows with the load
			Wh.SlipLat = (Wh.SlipLat + Rel * TanRaw) / (1.0 + Rel);
			const TyreForce T = EvalTyre(Tyre, P.MuNx, P.MuN, Kappa, Wh.SlipLat);
			Li.Fx0 = T.Fx;
			const double KEff = std::max(T.DFxDKappa, 0.02 * P.MuNx / Tyre.PeakSlipLong);
			Li.C = KEff * P.Radius / Li.Vd;
			const double RimSpeed = std::fabs(Wh.Omega) * P.Radius;
			Li.Trr = S.RollingResistance * Wh.RollMul * (1.0 + S.RollingSpeedGain * std::min(9.0, (RimSpeed / 25.0) * (RimSpeed / 25.0))) * P.Load * P.Radius * std::tanh(Wh.Omega / 0.5);
			// the ABS modulator also stops the brake from taking the wheel past 1.5 x the peak slip within this step: at walking pace the full brake torque stops a rolling wheel in one step, faster than a
			// rule on the slip at the start of the step can answer (an empty truck on a wet road locked a front wheel at 3 m/s)
			if (S.bABS && Li.Tb > 1.0 && std::fabs(P.VLong) > 2.0 && Wh.Omega * P.VLong > 0.0)
			{
				const double OmegaMin = (1.0 - 1.5 * Tyre.PeakSlipLong) * std::fabs(P.VLong) / P.Radius;
				const double TbMax = Wh.Inertia * std::max(0.0, std::fabs(Wh.Omega) - OmegaMin) / Dt + std::max(0.0, -Sign(P.VLong) * Li.Fx0) * P.Radius;
				if (Li.Tb > TbMax) { Li.Tb = TbMax; AbsTimer = 1.0; }
			}
		}
		// the retarder (hydraulic or electric, on the gearbox output): a drag on the driven wheels that grows with the square of the speed to its full torque at RetarderRefRpm; it heats the coolant, not the drums
		if (S.RetarderMaxNm > 0.0 && RetarderLevelNow > 0.0 && NDrivenTotal > 0)
		{
			double Wm = 0.0;
			for (int32_t i = 0; i < NW; ++i) if (L[i].bDriven) Wm += std::fabs(Wheels[i].Omega);
			Wm /= NDrivenTotal;
			const double OutRatio = S.FinalDrive * ((bLowIn && S.TransferLow > 0.0) ? S.TransferLow : S.TransferHigh);       // the gearbox output turns at the wheels times the final drive and the transfer range
			const double Ratio = std::min(1.0, Wm * OutRatio / std::max(1.0, S.RetarderRefRpm * RpmToRad));
			const double TWheel = S.RetarderMaxNm * RetarderLevelNow * Ratio * Ratio * OutRatio * S.DrivetrainEfficiency / NDrivenTotal;
			for (int32_t i = 0; i < NW; ++i) if (L[i].bDriven && Patches[i].bContact) L[i].Tb += TWheel;
		}
		// the wheels' share of the shaft torque is fixed by the layout (every driven wheel 1 / N); a held wheel just absorbs its share in its brake
		const double W1 = NDrivenTotal > 0 ? 1.0 / NDrivenTotal : 0.0;
		const double G = Eng.Ratio;
		const double Eta = S.DrivetrainEfficiency;
		const double PeakT = std::max(1.0, S.PeakTorqueNm);
		const double ClutchS = S.bHasEngine && Eng.bInGear && G != 0.0 ? (S.ClutchStrength > 0.0 ? S.ClutchStrength : PeakT) : 0.0;
		// the clutch of an automated box: (1) the launch: the clutch control lets the engine run up to a launch speed that grows with the pedal (about the engage speed at a creep, 350 rpm above it
		// at full pedal) and closes the clutch around it (the old fixed curve held the engine near 850 rpm without boost at a full-pedal start); (2) once the wheels turn the box input above the idle in the direction of the gear
		// the clutch stays closed, whatever the engine speed (after an upshift that lands low, on a descent where the engine brakes the truck) and opens when the box input falls to the idle (rolling to a stop in gear: no creep
		// against the brake, no stall; the idle governor used to drive the truck through a half-pressed brake in the pull-away gear)
		// The box input of (2) is the slower of the driven wheels and the road under the truck: wheels that spin on a truck that stands still are a launch, not a drive (with the clutch closed by the
		// spinning wheels the idle held the rims at 0.6 m/s in first gear, the tyres slid at a standstill and the truck stood on 27 %: the editor drive of 2026-10-26); locked wheels at speed open it
		double WpNow = 0.0;
		for (int32_t i = 0; i < NW; ++i) if (L[i].bDriven) WpNow += W1 * Wheels[i].Omega;
		const double RoadOmega = Dot(Body.V, Body.R.Fwd) / std::max(0.1, S.DriveRadius);
		const double NLaunch = S.ClutchEngageRpm + 350.0 * Clamp01(Eng.LaunchFuel);
		const double Ce = std::max(SmoothStep01(S.IdleRpm + 50.0, NLaunch, EngineOmega / RpmToRad) * Clamp01(Eng.LaunchShare), SmoothStep01(1.05 * S.IdleRpm, 1.3 * S.IdleRpm, std::min(G * WpNow, G * RoadOmega) / RpmToRad));      // signed: a box that the wheels turn against the gear (rolling back in a forward gear) is a launch, not a drive
		// the driver's clutch (Eng.DriverClutch >= 0): its torque is the pedal's share of the clamp and nothing else: no launch control, it can drag the engine down and stall it
		const double TCap = S.bHasEngine && Eng.bInGear ? S.ClutchCapacity * PeakT * (Eng.DriverClutch >= 0.0 ? Eng.DriverClutch : Ce * ClutchRamp) : 0.0;
		const double KLock = 4.0 * (Wheels.empty() ? 22.0 : Wheels[0].Inertia) / Dt;       // stiff but implicit-stable coupling of a locked differential

		// brakes can stop a wheel, not turn it round: a wheel that comes to rest under its brake is held (its contact patch anchored)
		std::vector<char> Held(NW, 0);
		for (int32_t i = 0; i < NW; ++i)
			if (L[i].Tb > 1.0 && std::fabs(Wheels[i].Omega) < 0.3 && std::fabs(Patches[i].VLong) < 0.8) Held[i] = 1;

		std::vector<double> OmegaNew(NW, 0.0);
		double EngineNew = EngineOmega;
		double ClutchT = 0.0;
		bool bSliding = false;          // the clutch carries its capacity and slips (the locked coupling's small spring slip is not heat)
		for (int Pass = 0; Pass < 3; ++Pass)
		{
			// driven wheels that take part in the solve
			std::vector<int32_t> D;
			for (int32_t i = 0; i < NW; ++i) if (L[i].bDriven && !Held[i]) D.push_back(i);
			const int N = static_cast<int>(D.size()) + 1;
			auto SolveWith = [&](double Sc, bool bFixedTc, double TcFixed, std::vector<double>& X)
			{
				std::vector<double> A(static_cast<size_t>(N) * N, 0.0), B(N, 0.0);
				A[0] = EngineInertia / Dt + Sc;
				B[0] = EngineInertia * EngineOmega / Dt + Eng.Te - (bFixedTc ? TcFixed : 0.0);
				for (int K = 1; K < N; ++K)
				{
					const int32_t I = D[K - 1];
					const Wheel& Wh = Wheels[I];
					const double Diag = Wh.Inertia / Dt + Patches[I].Radius * L[I].C;
					A[K * N + K] += Diag;
					const double Sb = std::fabs(Wh.Omega) > 0.05 ? Sign(Wh.Omega) : Sign(Patches[I].VLong);
					B[K] = Diag * Wh.Omega - Sb * L[I].Tb - L[I].Trr - Patches[I].Radius * L[I].Fx0;
					if (bFixedTc) B[K] += W1 * G * Eta * TcFixed;
					else
					{
						A[K * N + 0] -= W1 * G * Eta * Sc;
						for (int J = 1; J < N; ++J) A[K * N + J] += W1 * G * Eta * Sc * G * W1;
						A[0 * N + K] -= Sc * G * W1;
					}
				}
				// locked differentials: stiff coupling of the two wheels of an axle (and of the two driven axles' wheels)
				auto Couple = [&](int KA, int KB, double Kc) { A[KA * N + KA] += Kc; A[KB * N + KB] += Kc; A[KA * N + KB] -= Kc; A[KB * N + KA] -= Kc; };
				if (bCrossLockIn)
				{
					for (int K = 1; K < N; ++K)
						for (int J = K + 1; J < N; ++J)
							if (Wheels[D[K - 1]].Axle == Wheels[D[J - 1]].Axle) Couple(K, J, KLock);
				}
				if (bInterLockIn)
				{
					for (int K = 1; K < N; ++K)
						for (int J = K + 1; J < N; ++J)
							if (Wheels[D[K - 1]].Axle != Wheels[D[J - 1]].Axle) Couple(K, J, KLock * 0.5);
				}
				X = B;
				return SolveDense(A, X, N);
			};
			std::vector<double> X;
			bool bOk = SolveWith(ClutchS, false, 0.0, X);
			if (bOk)
			{
				double Wp = 0.0;
				for (int K = 1; K < N; ++K) Wp += W1 * X[K];
				ClutchT = ClutchS * (X[0] - G * Wp);
				bSliding = std::fabs(ClutchT) > TCap;
				if (bSliding)
				{
					ClutchT = Sign(ClutchT) * TCap;
					bOk = SolveWith(0.0, true, ClutchT, X);
				}
			}
			if (!bOk)
			{
				// singular: leave the speeds as they are this step
				X.assign(N, 0.0);
				X[0] = EngineOmega;
				for (int K = 1; K < N; ++K) X[K] = Wheels[D[K - 1]].Omega;
				ClutchT = 0.0;
			}
			EngineNew = X[0];
			for (int K = 1; K < N; ++K) OmegaNew[D[K - 1]] = X[K];
			// the wheels outside the solve: free or braked, each on its own
			for (int32_t i = 0; i < NW; ++i)
			{
				if (L[i].bDriven && !Held[i]) continue;
				if (Held[i]) { OmegaNew[i] = 0.0; continue; }
				const Wheel& Wh = Wheels[i];
				const double Diag = Wh.Inertia / Dt + Patches[i].Radius * L[i].C;
				const double Sb = std::fabs(Wh.Omega) > 0.05 ? Sign(Wh.Omega) : Sign(Patches[i].VLong);
				OmegaNew[i] = (Diag * Wh.Omega - Sb * L[i].Tb - L[i].Trr - Patches[i].Radius * L[i].Fx0) / Diag;
			}
			// brake overshoot: a braked wheel that crossed zero is held; a held wheel is released when its drive share beats the brake
			// (strictly < 0: a held wheel starts from a speed of exactly 0 and has not crossed zero; with <= the drive released it and this caught it again, so no braked driven wheel could ever
			// turn: the play log of 2026-10-26 stood 4 s on 7 % with 104 kN of drive against 11 kN of hill-hold brake)
			bool bChanged = false;
			for (int32_t i = 0; i < NW; ++i)
			{
				const Wheel& Wh = Wheels[i];
				if (!Held[i])
				{
					if (L[i].Tb > 1.0 && Wh.Omega * OmegaNew[i] < 0.0 && std::fabs(Wh.Omega) < 2.0 && std::fabs(Patches[i].VLong) < 1.5) { Held[i] = 1; bChanged = true; }
				}
				else if (L[i].bDriven)
				{
					const double Share = W1 * G * Eta * ClutchT;
					if (std::fabs(Share) > L[i].Tb * 1.02) { Held[i] = 0; bChanged = true; }
				}
				else if (L[i].Tb < 1.0) { Held[i] = 0; bChanged = true; }
			}
			if (!bChanged) break;
		}

		// ---- apply: engine state, wheel speeds, forces at the patches
		EngineOmega = Eng.bMayTurnBack ? EngineNew : std::max(0.0, EngineNew);
		double Wp = 0.0;
		for (int32_t i = 0; i < NW; ++i) if (L[i].bDriven) Wp += W1 * OmegaNew[i];
		ClutchSlipRad = EngineOmega - G * Wp;
		// the slip's heat in the clutch's faces, the bell housing's air takes it away; above the glaze temperature the facing glazes for good (HtsVehClutch.h)
		ClutchSlipW = bSliding && std::isfinite(ClutchT * ClutchSlipRad) ? std::fabs(ClutchT * ClutchSlipRad) : 0.0;
		ClutchTemp += Dt * (ClutchSlipW - Clutch::CoolWK * (ClutchTemp - S.AmbientTemp)) / Clutch::HeatCapJK;
		if (ClutchTemp > Clutch::GlazeC) ClutchWear = std::min(1.0, ClutchWear + Dt * Clutch::GlazeRatePer100K * (ClutchTemp - Clutch::GlazeC) / 100.0);
		DriveForceOut = G != 0.0 ? ClutchT * G * Eta / S.DriveRadius : 0.0;
		bAnySpin = false;
		bAnyLock = false;
		double KappaSum = 0.0;                    // slip speeds of the driven wheels
		SelfAlignNm = 0.0;
		int32_t KappaN = 0;
		for (int32_t i = 0; i < NW; ++i)
		{
			Wheel& Wh = Wheels[i];
			const Patch& P = Patches[i];
			Wh.bHeld = Held[i] != 0;
			Wh.Omega = OmegaNew[i];
			if (!P.bContact)
			{
				Wh.bLocked = false; Wh.bSpinning = false; Wh.SlipAngle = 0.0;
				Wh.SpinAngle = std::fmod(Wh.SpinAngle + Wh.Omega * Dt, 1000.0 * TwoPi);
				continue;
			}
			const double Kappa = (Wh.Omega * P.Radius - P.VLong) / L[i].Vd;
			if (L[i].bDriven && !Wh.bHeld) { KappaSum += Wh.Omega * P.Radius - P.VLong; ++KappaN; }
			const TyreForce T = EvalTyre(Tyre, P.MuNx, P.MuN, Kappa, Wh.SlipLat);
			Wh.SlipAngle = std::atan2(P.VLat, std::max(std::fabs(P.VLong), 1.0));
			double LongF = T.Fx, LatF = T.Fy;

			// low speed: the contact patch sticks (spring + damper to an anchor): a parked truck neither creeps nor shimmers. Blended out between 0.5 and 1.5 m/s.
			const double Blend = SmoothStep01(0.5, 1.5, std::fabs(P.VLong));
			const double WheelMass = std::max(50.0, Wh.StaticLoad / Gravity);
			if (Blend < 1.0)
			{
				if (!Wh.bAnchor) { Wh.Anchor = Wh.Point; Wh.bAnchor = true; }
				const V3 Dd = ProjectOnPlane(Wh.Point - Wh.Anchor, P.N);
				double DLong = Dot(Dd, P.F), DLat = Dot(Dd, P.Rt);
				const double KAnchor = std::max(1000.0, P.Load) / 0.02;       // 2 cm of give at 1 g
				const double CAnchor = 2.0 * std::sqrt(KAnchor * WheelMass);
				const double HoldCap = Wh.bHeld ? std::min(BrakeForce[i] + 0.3 * S.RollingResistance * P.Load, P.MuNx) : 0.0;
				if (HoldCap <= 1.0) DLong = 0.0;
				double AL = -KAnchor * DLat - CAnchor * P.VLat;
				double AO = HoldCap > 1.0 ? (-KAnchor * DLong - CAnchor * P.VLong) : 0.0;
				if (std::fabs(AL) > P.MuN) { AL = Sign(AL) * P.MuN; DLat = -(AL + CAnchor * P.VLat) / KAnchor; }
				if (std::fabs(AO) > HoldCap) { AO = Sign(AO) * HoldCap; DLong = -(AO + CAnchor * P.VLong) / KAnchor; }
				Wh.Anchor = Wh.Point - P.F * DLong - P.Rt * DLat;
				LatF = Lerp(AL, T.Fy, Blend);
				if (Wh.bHeld) LongF = Lerp(AO, T.Fx, Blend);
			}
			else Wh.bAnchor = false;

			// the friction ellipse (the limit along the wheel and the one across it) caps the two together
			const double Use = std::sqrt((LongF / std::max(1.0, P.MuNx)) * (LongF / std::max(1.0, P.MuNx)) + (LatF / std::max(1.0, P.MuN)) * (LatF / std::max(1.0, P.MuN)));
			if (Use > 1.0 && std::fabs(LongF) + std::fabs(LatF) > 1.0) { LongF /= Use; LatF /= Use; }
			if (S.Axles[Wh.Axle].bSteered) SelfAlignNm -= LatF * S.PneumaticTrail * std::max(0.0, 1.0 - T.S);       // the lateral force acts behind the middle of the patch: it turns the wheel back
			const bool bSpin = L[i].bDriven && Kappa > 1.3 * Tyre.PeakSlipLong && !Wh.bHeld;
			const bool bLock = !L[i].bDriven && std::fabs(P.VLong) > 1.0 && std::fabs(Wh.Omega) < 0.05 * std::fabs(P.VLong) / P.Radius;
			Wh.bSpinning = bSpin;
			Wh.bLocked = bLock;
			bAnySpin |= bSpin;
			bAnyLock |= bLock;
			BrakeOut += std::min(BrakeForce[i], std::fabs(LongF));

			const V3 Total = P.N * Wh.NormalToBody + P.F * LongF + P.Rt * LatF;
			Acc.Force += Total;
			Acc.Torque += Cross(Wh.Point - Com, Total);
			Wh.SpinAngle = std::fmod(Wh.SpinAngle + Wh.Omega * Dt, 1000.0 * TwoPi);
		}
		DrivenSlipMean = KappaN > 0 ? KappaSum / KappaN : 0.0;
		// a driven wheel off the ground that spins (over a hole): the wheel-speed sensor of the ASR sees it too (the patches above only see the wheels in contact)
		DrivenSlipFree = 0.0;
		const double VBody = std::fabs(Dot(Body.V, Body.R.Fwd));
		for (int32_t i = 0; i < NW; ++i) if (L[i].bDriven && !Patches[i].bContact) DrivenSlipFree = std::max(DrivenSlipFree, std::fabs(Wheels[i].Omega) * S.Axles[Wheels[i].Axle].TyreRadius - VBody);
	}
}
