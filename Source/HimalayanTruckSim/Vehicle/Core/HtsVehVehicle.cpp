#include "Vehicle/Core/HtsVehVehicle.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace HtsVeh
{
	namespace
	{
		constexpr double G = Gravity;

		bool IsFinite(const V3& V) { return std::isfinite(V.X) && std::isfinite(V.Y) && std::isfinite(V.Z); }
		bool IsFinite(const BodyState& B) { return IsFinite(B.Origin) && IsFinite(B.Com) && IsFinite(B.V) && IsFinite(B.W) && IsFinite(B.R.Fwd) && IsFinite(B.R.Right) && IsFinite(B.R.Up) && std::isfinite(B.Mass); }
	}

	Vehicle::Vehicle(const Spec& InSpec) : S(InSpec)
	{
		for (size_t A = 0; A < S.Axles.size(); ++A)
		{
			for (int32_t Side = 0; Side < 2; ++Side)
			{
				Wheel W;
				W.Axle = static_cast<int32_t>(A);
				W.Side = Side == 0 ? -1.0 : 1.0;
				W.Compression = S.Axles[A].Travel * 0.5;
				Wheels.push_back(W);
			}
		}
		for (const AxleSpec& A : S.Axles)
		{
			if (A.bDriven) { S.DriveRadius = A.TyreRadius; break; }
		}
		Out.Wheels.resize(Wheels.size());
		const int32_t NumGears = static_cast<int32_t>(S.GearRatios.size());
		Gear = S.bHasEngine ? std::clamp(S.StartGear, 1, std::max(1, NumGears)) : 0;
		EngineRpm = S.bHasEngine ? S.IdleRpm : 0.0;
		EngineOmega = EngineRpm * RpmToRad;
		// engine inertia from the free rev-up: full fuel takes the engine from idle to 95 % of the redline in RevUpTime at about 70 % of the peak torque
		EngineInertia = S.EngineInertia > 0.0 ? S.EngineInertia
			: std::max(1.0, 0.7 * S.PeakTorqueNm * std::max(0.1, S.RevUpTime) / std::max(10.0, (0.95 * S.RedlineRpm - S.IdleRpm) * RpmToRad));
		for (Wheel& W : Wheels)
		{
			const AxleSpec& A = S.Axles[W.Axle];
			W.Inertia = S.WheelInertia * (A.TyreWidth > 0.5 ? 2.0 : 1.0);
		}
		AxleTemp.assign(S.Axles.size(), S.AmbientTemp);
		AxleEff.assign(S.Axles.size(), 1.0);
		AirBar = S.AirMaxBar;
		Tyre.PeakSlipLong = S.TyrePeakSlipLong; Tyre.PeakSlipLat = S.TyrePeakSlipLat; Tyre.CLong = S.TyreCLong; Tyre.CLat = S.TyreCLat;
	}

	void Vehicle::SetMassLayout(double MassKg, const V3& CogLocal)
	{
		LayoutMass = std::max(100.0, MassKg);
		LayoutCog = CogLocal;
		bLoadsDirty = true;
	}

	void Vehicle::OnTeleport(double SpeedMsIn)
	{
		const double SpeedMs = std::isfinite(SpeedMsIn) ? std::clamp(SpeedMsIn, -150.0, 150.0) : 0.0;
		for (Wheel& W : Wheels)
		{
			W.bAnchor = false; W.bHeld = false; W.SlipLat = 0.0; W.bContact = false; W.Load = 0.0; W.bHopInit = false; W.ArbN = 0.0; W.TyreLoad = 0.0; W.NormalToBody = 0.0;
			W.Omega = SpeedMs / std::max(0.1, S.Axles[W.Axle].TyreRadius);                    // the wheels turn with the road when the vehicle is thrown at speed (a test hook), not from rest
			W.Compression = S.Axles[W.Axle].Travel * 0.5;
		}
		LastVel = V3();
		ShiftTimer = 0.0; SlipTimer = 0.0;
		bHillHold = false; bHillArmed = true; HillHoldT = 0.0;
		EscWExpF = 0.0;
		if (SpeedMs > 1.0 && S.bSlipDriveline && S.bHasEngine && S.DriveRadius > 0.0)
		{
			const double GearTotal = Gear > 0 && Gear <= static_cast<int32_t>(S.GearRatios.size()) ? S.GearRatios[Gear - 1] * S.FinalDrive : 0.0;
			if (GearTotal > 0.0) EngineOmega = std::clamp(SpeedMs / S.DriveRadius * GearTotal, S.IdleRpm * RpmToRad, S.RedlineRpm * RpmToRad);
		}
	}

	void Vehicle::SetExternalLoad(double Newtons, double XLocal)
	{
		ExternalLoadN = std::max(0.0, Newtons);
		ExternalLoadX = XLocal;
		bLoadsDirty = true;
	}

	V3 Vehicle::HubRestLocal(int32_t Wheel) const
	{
		const Vehicle::Wheel& W = Wheels[Wheel];
		const AxleSpec& A = S.Axles[W.Axle];
		return V3(A.X, W.Side * A.HalfTrack, A.TyreRadius);
	}

	double Vehicle::WheelRadius(int32_t Wheel) const { return S.Axles[Wheels[Wheel].Axle].TyreRadius; }

	double Vehicle::Ratio(int32_t G_) const
	{
		if (G_ == 0 || S.GearRatios.empty()) return 0.0;
		if (G_ < 0) return -S.ReverseRatio * S.FinalDrive;
		return S.GearRatios[std::clamp<size_t>(static_cast<size_t>(G_ - 1), 0, S.GearRatios.size() - 1)] * S.FinalDrive;
	}

	double Vehicle::MaxTorque(double Rpm) const
	{
		// rises from idle to the peak, held until rated power caps it, then droops to the redline (Unity TruckController)
		const double PowerW = S.Horsepower * 745.7;
		double T = 1.0;
		if (Rpm <= S.PeakTorqueRpm)
		{
			const double X = Clamp((Rpm - S.IdleRpm * 0.8) / std::max(1.0, S.PeakTorqueRpm - S.IdleRpm * 0.8), 0.0, 1.0);
			T = Lerp(S.IdleTorqueFraction, 1.0, X * X * (3.0 - 2.0 * X));
		}
		double Torque = S.PeakTorqueNm * T;
		Torque = std::min(Torque, PowerW / (std::max(Rpm, 1.0) * RpmToRad));
		if (Rpm > S.RatedRpm) Torque *= Clamp(1.0 - (Rpm - S.RatedRpm) / (S.RedlineRpm - S.RatedRpm + 1.0), 0.0, 1.0);
		return Torque;
	}

	double Vehicle::PullAt(int32_t G_, double Rpm) const
	{
		return MaxTorque(std::max(Rpm, S.IdleRpm)) * std::fabs(Ratio(G_)) * S.DrivetrainEfficiency / S.DriveRadius;
	}

	void Vehicle::ComputeStaticLoads()
	{
		// Two support groups and the lever rule: a truck's steer axles vs the rest; a trailer's kingpin vs its axles.
		const double Weight = std::max(100.0, LayoutMass - UnsprungTotalKg(S)) * G;       // the springs carry the sprung part; the unsprung part (wheel hop) stands on the tyres
		const bool bTrailer = S.Kingpin.SizeSq() > 1e-6;
		double XA = 0.0, XB = 0.0;
		int32_t NA = 0, NB = 0;
		for (const AxleSpec& A : S.Axles)
		{
			if (!bTrailer && A.bSteered) { XA += A.X; ++NA; }
			else { XB += A.X; ++NB; }
		}
		if (bTrailer) { XA = S.Kingpin.X; NA = 0; }
		else XA = NA > 0 ? XA / NA : LayoutCog.X + 1.0;
		XB = NB > 0 ? XB / NB : LayoutCog.X - 1.0;
		// load carried by group B (moments about group A), then A gets the rest
		double LoadB = (Weight * (XA - LayoutCog.X) + ExternalLoadN * (XA - ExternalLoadX)) / (XA - XB);
		LoadB = Clamp(LoadB, 0.05 * Weight, Weight + ExternalLoadN);
		const double LoadA = Weight + ExternalLoadN - LoadB;
		for (Wheel& W : Wheels)
		{
			const AxleSpec& A = S.Axles[W.Axle];
			const bool bInA = !bTrailer && A.bSteered;
			W.StaticLoad = bInA ? LoadA / std::max(1, NA * 2) : LoadB / std::max(1, NB * 2);
		}
	}

	void Vehicle::BeginShift(int32_t To, double SpeedMs)
	{
		if (To == Gear) return;
		const int32_t From = Gear;
		Gear = To;
		AccelAvg = std::max(AccelAvg, 0.2);
		ShiftTimer = ((From <= 0 || To <= 0) && std::fabs(SpeedMs) < 1.0) ? 0.4 : S.ShiftTime;
		SinceShift = 0.0;
	}

	void Vehicle::AutoShift(double Fuel, double Rpm, bool bEngaged, double ResistN, double MassKg, double SpeedMs, double BrakePedal)
	{
		// A first, simple port of the Unity AutoShift: upshift when the next gear can still pull the load at the driver's pedal, downshift on low rpm,
		// never upshift on a slipping clutch, pre-select while braking.
		const int32_t NumGears = static_cast<int32_t>(S.GearRatios.size());
		if (Gear <= 0 || ShiftTimer > 0.0 || SinceShift < 0.7) return;
		const bool bInterlock = SinceShift < 1.5;                         // upshifts wait 1.5 s after a shift, a downshift on a lugging engine only 0.7 s
		const int32_t Start = std::clamp(S.StartGear, 1, NumGears);
		const double Resist = std::max(0.0, ResistN);
		if (!bEngaged)
		{
			// clutch slipping: a gear too tall for the speed drops back towards the start gear when the driver pulls
			if (Gear > Start && Fuel > 0.3) BeginShift(std::max(Start, Gear - 1), SpeedMs);
			return;
		}
		const double UpRpm = Lerp(S.UpshiftRpmLight, S.UpshiftRpm, Clamp(FuelSmooth, 0.0, 1.0));
		if (!bInterlock && Gear < NumGears && Rpm > UpRpm && Fuel > 0.05)
		{
			const double NextRpm = Rpm * Ratio(Gear + 1) / Ratio(Gear);
			// no torque flows during the shift: on a climb the truck slows by Resist / mass for the whole shift time. The upshift is only taken when the speed that is left after the
			// gap still keeps the engine above the downshift rpm and the next gear can pull the load from there (a 30 % climb in first gear used to upshift at 5 km/h, roll back
			// during the gap, downshift, and repeat for ever)
			const double LossMs = Resist / std::max(1.0, MassKg) * S.ShiftTime;
			const double SpeedAfter = SpeedMs - LossMs;
			const double NextRpmAfter = SpeedMs > 0.2 ? NextRpm * std::max(0.0, SpeedAfter) / SpeedMs : 0.0;
			const double NextPull = PullAt(Gear + 1, NextRpmAfter) * std::max(FuelSmooth, 0.35);
			if (NextRpmAfter > S.IdleRpm * 1.1 && NextPull > 1.12 * Resist + 0.015 * MassKg * G)           // headroom: it must still accelerate after the gap
			{
				BeginShift(Gear + 1, SpeedMs);
				return;
			}
		}
		// lugging: the engine is low on revs AND cannot pull the load (a truck that is still accelerating at 970 rpm in a fresh upshift stays in the gear)
		const bool bCanPull = PullAt(Gear, std::max(Rpm, S.IdleRpm)) * std::max(FuelSmooth, 0.35) > 1.15 * Resist + 0.02 * MassKg * G;
		const bool bLugging = Rpm < S.DownshiftRpm && Gear > 1 && (!bCanPull || Rpm < S.IdleRpm * 1.25);
		const bool bBrakeDown = BrakePedal > 0.1 && Rpm < S.DownshiftRpm + 200.0 && Gear > Start;
		if (bLugging || bBrakeDown)
		{
			// on a climb skip to the gear whose rpm lands near the torque peak
			int32_t To = Gear - 1;
			if (Resist > 0.03 * MassKg * G)
			{
				while (To > 1 && Rpm * Ratio(To) / Ratio(Gear) < S.PeakTorqueRpm * 1.05) --To;
				while (To < Gear - 1 && Rpm * Ratio(To) / Ratio(Gear) > S.RatedRpm) ++To;
			}
			BeginShift(std::max(1, To), SpeedMs);
		}
	}

	ForceTorque Vehicle::Step(const BodyState& BodyIn, const DriverInput& InRaw, const GroundFn& Ground, double DtRaw)
	{
		ForceTorque Result;
		// a broken call (a body the physics engine blew up, NaN in the input, a frame time of zero, NaN or longer than a second) answers with no force and leaves the state of the truck as it was; what is
		// merely odd (a huge frame time, a mass of zero, input out of range) is brought into range, so that nothing non-finite can get into the state of the engine, the clutch or the wheels
		if (!(DtRaw > 0.0) || !std::isfinite(DtRaw) || !IsFinite(BodyIn)) return Result;
		const double Dt = std::min(DtRaw, 1.0 / 30.0);
		BodyState Body = BodyIn;
		Body.Mass = Clamp(Body.Mass, 100.0, 1.0e6);
		DriverInput In = InRaw;
		auto Sane = [](double X, double Lo, double Hi) { return std::isnan(X) ? 0.0 : Clamp(X, Lo, Hi); };
		In.Throttle = Sane(In.Throttle, 0.0, 1.0); In.Brake = Sane(In.Brake, 0.0, 1.0); In.Steer = Sane(In.Steer, -1.0, 1.0); In.AltitudeM = Sane(In.AltitudeM, -400.0, 9000.0);
		if (bLoadsDirty) { ComputeStaticLoads(); bLoadsDirty = false; }

		// ---------------------------------------------------------------- body state
		const Mat3& R = Body.R;
		const V3 Xm = Body.Origin;
		const V3 V = Body.V;
		const V3 Wv = Body.W;
		const double Mass = Body.Mass;
		// the brake hardware is sized for the laden truck (BrakeRefMass); the load-sensing valve gives an empty one part of the difference
		const double BrakeMass = S.BrakeRefMass > Mass ? Mass + (1.0 - Clamp01(S.BrakeLoadSensing)) * (S.BrakeRefMass - Mass) : Mass;
		// thin air: the density of the standard atmosphere at the real altitude thins the drag, and the engine loses power above the altitude it is rated for (a turbo without altitude compensation)
		const double AltM = In.AltitudeM;
		const double AirRho = AirDensity * std::pow(1.0 - 2.2558e-5 * AltM, 4.2559);
		const double AltitudePower = Clamp(1.0 - S.AltitudePowerLossPerKm * std::max(0.0, (AltM - S.AltitudeFullPowerM) / 1000.0), 0.4, 1.0);
		const V3 Com = Body.Com;
		const V3 Up = R.Up, Fwd = R.Fwd, Right = R.Right;

		V3 ForceSum, TorqueSum;
		auto AddForceAt = [&](const V3& F, const V3& P)
		{
			ForceSum += F;
			TorqueSum += Cross(P - Com, F);
		};

		// ---------------------------------------------------------------- suspension: trace, spring, damper, bump stop
		const int32_t NW = static_cast<int32_t>(Wheels.size());
		std::vector<double> SpringN(NW, 0.0);
		int32_t Grounded = 0;
		V3 NormalSum;
		const double Margin = S.BumpMargin + (S.BumpMarginSlow - S.BumpMargin) * (1.0 - Clamp01((V.Size() - 2.0) / 4.0));      // wide below 2 m/s, the normal margin from 6 m/s
		const bool bHop = S.UnsprungMassKg > 0.0 && S.bSlipDriveline;       // wheel hop: an unsprung mass per wheel
		for (int32_t i = 0; i < NW; ++i)
		{
			Wheel& Wh = Wheels[i];
			const AxleSpec& A = S.Axles[Wh.Axle];
			const V3 TopLocal(A.X, Wh.Side * A.HalfTrack, A.TyreRadius + A.Travel * 0.5);
			const V3 Top = Xm + R.Rotate(TopLocal);
			// the trace starts 0.3 m above the top of travel, so a wheel pushed into the ground still finds it (bump stop)
			constexpr double Lead = 0.3;
			const double Len = Lead + A.Travel + A.TyreRadius + 0.05;
			// a tyre does not feel a hole shorter than its contact patch: three traces along the wheel (the patch is about 0.6 m long) and their mean height
			constexpr double Foot = 0.3;
			double DistSum = 0.0;
			int32_t NHit = 0;
			V3 PtSum, NrmSum;
			double MuSum = 0.0, RollSum = 0.0;
			for (int32_t Kf = -1; Kf <= 1; ++Kf)
			{
				const V3 Off = Fwd * (Foot * Kf);
				GroundHit H3;
				if (Ground(Top + Up * Lead + Off, Top + Up * Lead - Up * Len + Off, H3) && std::isfinite(H3.Dist) && IsFinite(H3.Point) && IsFinite(H3.Normal) && H3.Normal.SizeSq() > 0.25 && std::isfinite(H3.Mu) && std::isfinite(H3.RollMul))      // a hit that is not a number (a broken query) is no hit
				{
					// a surface far above the top of the travel is a wall or a rock, not ground (the body shapes meet it): it must not push the wheel up. A truck that creeps cannot be thrown by a ledge and
					// must never be stranded: after a hard landing it can rest on its low body shapes with the wheels sunk into the road, and a ledge rule that rejects the road then takes the springs away for good
					if (S.bImpactGuard && H3.Dist < Lead + A.TyreRadius - Margin) continue;
					DistSum += H3.Dist; ++NHit;
					PtSum += H3.Point; NrmSum += H3.Normal; MuSum += H3.Mu; RollSum += H3.RollMul;
				}
			}
			const bool bHit = NHit > 0;
			const double HitDist = bHit ? DistSum / NHit : 0.0;
			const double PrevC = Wh.Compression;
			const bool bWasContact = Wh.bContact;
			const bool bRay = bHit && HitDist - Lead <= A.Travel + A.TyreRadius;       // the ground is within the reach of the wheel
			if (bRay)
			{
				const double Dist = HitDist - Lead;
				Wh.Compression = A.Travel - (Dist - A.TyreRadius);      // > Travel: on the bump stop
				Wh.bContact = true;
				Wh.Point = PtSum / static_cast<double>(NHit);
				Wh.Normal = NrmSum.Normalized();
				Wh.Mu = MuSum / NHit;
				Wh.RollMul = RollSum / NHit;
				++Grounded;
				NormalSum += Wh.Normal;
			}
			else if (!bHop)
			{
				Wh.Compression = 0.0;
				Wh.bContact = false;
				Wh.bAnchor = false;
				Wh.Load = 0.0;
				continue;
			}
			else { Wh.bContact = false; Wh.bAnchor = false; }       // wheel hop: the wheel hangs from the suspension, the state below droops it

			// spring sized so the static load sits at half travel; dampers by ratio of critical for the corner mass
			const double K = Wh.StaticLoad / std::max(0.01, A.Travel * 0.5);
			const double CornerMass = Wh.StaticLoad / G;
			const double Crit = 2.0 * std::sqrt(std::max(1.0, K * CornerMass));

			if (bHop)
			{
				// ---- wheel hop: the wheel is a mass on the spring of the suspension (HopC = its compression, HopV its speed) standing on the tyre spring; the ground pushes the tyre up to Cg (the compression the
				// ground implies, as the massless wheel took it, raised by the static squash of the tyre so that the ride height at rest stays what it was). The tyre force is the load the ground feels (friction, braking);
				// the spring force is what the body feels. The dampers are treated implicitly (a stiff small mass on a strong damper must not blow up). shortcut: a wheel that hangs in the air pulls nothing on the body,
				// its weight (a few kN per wheel) is not carried by the body; upgrade when a test needs a truck that hangs from its axles.
				const bool bDual = A.TyreWidth > 0.5;
				const double Mw = WheelUnsprungKg(S, A);
				const double Kt = S.TyreStiffnessNpm * (bDual ? 2.0 : 1.0);
				const double Ct = 2.0 * S.TyreDampingRatio * std::sqrt(Kt * Mw);
				const double DeltaStatic = (Wh.StaticLoad + Mw * G) / Kt;
				const double Cg = bRay ? Wh.Compression + DeltaStatic : -1.0;
				if (!Wh.bHopInit) { Wh.bHopInit = true; Wh.HopC = std::clamp(bRay ? Wh.Compression : 0.5 * A.Travel, 0.0, A.Travel + 0.1); Wh.HopV = 0.0; Wh.PrevCg = Cg; }
				double CgDot = (Cg - Wh.PrevCg) / Dt;
				if (Cg < 0.0 || Wh.PrevCg < 0.0) CgDot = 0.0;
				CgDot = Clamp(CgDot, -6.0, 6.0);
				Wh.PrevCg = Cg;
				const double Zeta = Wh.HopV > 0.0 ? A.DampingBump : A.DampingRebound;
				const double Cs = Zeta * Crit;
				const double Delta0 = Cg - Wh.HopC;
				const bool bTyre = Cg >= 0.0 && Delta0 > 0.0;
				const double A0 = ((bTyre ? Kt * Delta0 + Ct * CgDot : 0.0) - K * std::min(Wh.HopC, A.Travel) - (Wh.HopC > A.Travel ? 10.0 * K * (Wh.HopC - A.Travel) : 0.0) - Wh.ArbN - Mw * G) / Mw;
				const double Damp = ((bTyre ? Ct : 0.0) + Cs) / Mw;
				Wh.HopV = Clamp((Wh.HopV + Dt * A0) / (1.0 + Dt * Damp), -6.0, 6.0);
				Wh.HopC += Wh.HopV * Dt;
				if (Wh.HopC < 0.0) { Wh.HopC = 0.0; Wh.HopV = std::max(Wh.HopV, 0.0); }            // the rebound stop
				const double CMax = A.Travel + 0.12;
				if (Wh.HopC > CMax) { Wh.HopC = CMax; Wh.HopV = std::min(Wh.HopV, 0.0); }          // the bump stop's end
				const double Delta = Cg - Wh.HopC;
				const double Ft = (Cg >= 0.0 && Delta > 0.0) ? std::max(0.0, Kt * Delta + Ct * (CgDot - Wh.HopV)) : 0.0;
				double Fs = K * std::min(Wh.HopC, A.Travel) + Cs * Wh.HopV;
				if (Wh.HopC > A.Travel) Fs += 10.0 * K * (Wh.HopC - A.Travel);
				const double CapS = S.bImpactGuard ? S.SpringForceCap * Wh.StaticLoad : 1e30, CapT = S.bImpactGuard ? S.SpringForceCap * (Wh.StaticLoad + Mw * G) : 1e30;
				SpringN[i] = std::max(0.0, std::min(Fs, CapS));
				Wh.TyreLoad = std::min(Ft, CapT);
				Wh.Compression = Wh.HopC;
				continue;
			}

			double CVel;
			if (bWasContact) CVel = (Wh.Compression - PrevC) / Dt;
			else
			{
				const V3 PV = V + Cross(Wv, Wh.Point - Com);
				CVel = -Dot(PV, Up);
			}
			CVel = Clamp(CVel, -5.0, 5.0);
			const double Zeta = CVel > 0.0 ? A.DampingBump : A.DampingRebound;
			double F = K * std::min(Wh.Compression, A.Travel) + Zeta * Crit * CVel;
			if (Wh.Compression > A.Travel) F += 10.0 * K * (Wh.Compression - A.Travel) + Crit * std::max(0.0, CVel);
			SpringN[i] = std::max(0.0, S.bImpactGuard ? std::min(F, S.SpringForceCap * Wh.StaticLoad) : F);
		}

		// anti-roll bars: each axle's left/right compression difference
		for (size_t a = 0; a < S.Axles.size(); ++a)
		{
			const size_t L = a * 2, Rr = a * 2 + 1;
			Wheels[L].ArbN = 0.0; Wheels[Rr].ArbN = 0.0;
			if (!Wheels[L].bContact || !Wheels[Rr].bContact) continue;
			const double K = Wheels[L].StaticLoad / std::max(0.01, S.Axles[a].Travel * 0.5);
			const double D = S.Axles[a].AntiRoll * K * (Wheels[L].Compression - Wheels[Rr].Compression);
			SpringN[L] = std::max(0.0, SpringN[L] + D);
			SpringN[Rr] = std::max(0.0, SpringN[Rr] - D);
			Wheels[L].ArbN = D; Wheels[Rr].ArbN = -D;       // the hub feels the bar too (wheel hop)
		}

		const V3 GroundUp = Grounded > 0 ? NormalSum.Normalized() : Up;
		const V3 Along = ProjectOnPlane(Fwd, GroundUp).Normalized();
		const double Speed = Dot(V, Along);
		const double Horiz = std::sqrt(Along.X * Along.X + Along.Y * Along.Y);
		const double GradePct = Horiz > 0.01 ? Along.Z / Horiz * 100.0 : 0.0;
		double LoadSum = 0.0;
		for (int32_t i = 0; i < NW; ++i) { Wheels[i].NormalToBody = SpringN[i]; Wheels[i].Load = bHop ? (Wheels[i].bContact ? Wheels[i].TyreLoad : 0.0) : SpringN[i]; LoadSum += Wheels[i].Load; }       // wheel hop: the tyre load is what the ground feels, the spring force what the body feels

		// ---------------------------------------------------------------- drivetrain (Unity TruckController, simplified)
		double DriveN = 0.0;
		double Fuel = 0.0;
		bool bEngineBrake = false;
		EngineIn Eng;
		// roll stability control (a modern truck has it): the lateral acceleration of the bend (speed x yaw rate) against the threshold below the rollover, 0.8 x 0.75 x half track / cog height of the layout
		// (the 0.75 is the compliance of tyres and springs: the measured thresholds are 0.7-0.8 of the rigid-body value); over it the engine is cut and the service brake comes on, in full 0.06 g above
		double RscCut = 0.0;
		if (S.bStabilityControl && Grounded > 0)
		{
			double Thr = S.RscLatG;
			if (Thr <= 0.0)
			{
				double HalfTrack = 0.0;
				for (const AxleSpec& Ax : S.Axles) HalfTrack = std::max(HalfTrack, Ax.HalfTrack);
				Thr = Clamp(0.8 * 0.75 * HalfTrack / std::max(0.5, LayoutCog.Z), 0.1, 0.6);
			}
			RscCut = Clamp((std::fabs(Speed * Dot(Wv, GroundUp)) / G - Thr) / 0.06, 0.0, 1.0);
		}
		double Accel = Clamp(In.Throttle, 0.0, 1.0);
		double BrakePedal = Clamp(In.Brake, 0.0, 1.0);
		BrakePedal = std::max(BrakePedal, 0.5 * RscCut);
		// yaw stability control (ESC): two signs of a truck that is leaving its line. (1) the sideslip angle (where the truck points against where it goes): a rear that slides out gives a few degrees long before
		// the yaw rate is far off; (2) the yaw rate against the one the steering asks for (v tan(delta) / L, limited to what the grip allows, lagged by 0.35 s as the truck needs a moment to turn). Oversteer: the outer front wheel
		// is braked and the engine cut; far less rotation than asked (understeer): the inner wheels of the non-steered axles are braked and the engine cut. The thresholds grow with the demand: a bend is left alone.
		double EscOver = 0.0, EscUnder = 0.0, EscYawDir = 0.0, EscTurnDir = 0.0;
		if (S.bYawControl && Grounded >= 3 && Speed > 6.0)
		{
			double MaxSteer = 0.0;
			for (const AxleSpec& Ax : S.Axles) if (Ax.bSteered) MaxSteer = std::max(MaxSteer, Deg2Rad(Ax.MaxSteerDeg));
			double MuSum = 0.0; int32_t Nc = 0;
			for (const Wheel& Wc : Wheels) if (Wc.bContact) { MuSum += Wc.Mu; ++Nc; }
			const double MuRoad = S.TyreGrip * (Nc > 0 ? MuSum / Nc : 1.0);
			const double WLim = 0.9 * MuRoad * G / Speed;
			const double WExpNow = Clamp(Speed * std::tan(In.Steer * MaxSteer) / std::max(1.0, S.SteerWheelbase), -WLim, WLim);
			EscWExpF += (WExpNow - EscWExpF) * Clamp01(Dt / 0.35);
			const double WExp = EscWExpF;
			const double W = Dot(Wv, GroundUp);
			const double BetaDeg = Rad2Deg(std::atan2(Dot(V, Right), std::max(1.0, Dot(V, Fwd))));        // + = the truck moves to the right of where it points
			// oversteer: more rotation than asked, or the nose pointing further into the bend than the path (sideslip against the yaw)
			const double YawDir = std::fabs(W) > 0.03 ? Sign(W) : -Sign(BetaDeg);
			const double OverYaw = Clamp((Sign(W) * (W - WExp) - (0.05 + 0.15 * std::fabs(WExp)) ) / 0.08, 0.0, 1.0);
			const double OverBeta = Clamp((-YawDir * BetaDeg - 3.0) / 4.0, 0.0, 1.0);
			EscOver = std::max(OverYaw, OverBeta);
			EscYawDir = YawDir;
			if (EscOver <= 0.0 && std::fabs(WExp) > 0.08)
			{
				const double UnderErr = Sign(WExp) * (WExp - W);
				const double ThrUnder = 0.35 * std::fabs(WExp) + 0.04;
				EscUnder = Clamp((UnderErr - ThrUnder) / 0.10, 0.0, 1.0);
				EscTurnDir = Sign(WExp);
			}
		}
		const int32_t NumGears = static_cast<int32_t>(S.GearRatios.size());
		if (S.bHasEngine && NumGears > 0)
		{
			if (In.ForceGear != INT32_MIN) { Gear = std::clamp(In.ForceGear, -1, NumGears); ShiftTimer = 0.0; SinceShift = 10.0; }
			if (In.ShiftRequest > 0 && ShiftTimer <= 0.0)
			{
				if (Gear < 0) { if (std::fabs(Speed) < 1.0) BeginShift(0, Speed); }
				else if (Gear < NumGears) BeginShift(Gear + 1, Speed);
			}
			else if (In.ShiftRequest < 0 && ShiftTimer <= 0.0)
			{
				if (Gear > 0) BeginShift(Gear - 1, Speed);
				else if (Gear == 0 && std::fabs(Speed) < 1.0) BeginShift(-1, Speed);
			}

			// automatic: holding the brake at a stop selects reverse and the pedals swap (S drives back)
			if (In.bAutomatic)
			{
				const bool bStopped = std::fabs(Speed) < 0.4;
				const int32_t Start = std::clamp(S.StartGear, 1, NumGears);
				if (Gear > 0)
				{
					StopTimer = (bStopped && BrakePedal > 0.5 && Accel < 0.05) ? StopTimer + Dt : 0.0;
					if (StopTimer > 0.4) { BeginShift(-1, Speed); StopTimer = 0.0; }
				}
				else if (Gear < 0)
				{
					StopTimer = (bStopped && Accel > 0.5 && BrakePedal < 0.05) ? StopTimer + Dt : 0.0;
					if (StopTimer > 0.15) { BeginShift(Start, Speed); StopTimer = 0.0; }
					std::swap(Accel, BrakePedal);
				}
				else if (Accel > 0.5) BeginShift(Start, Speed);
			}

			if (ShiftTimer > 0.0) ShiftTimer -= Dt;
			SinceShift += Dt;
			const bool bShifting = ShiftTimer > 0.0;
			const double Kmh = std::fabs(Speed) * 3.6;
			const double Limit = Gear < 0 ? 12.0 : S.GovernorKmh;
			Fuel = Accel * Clamp((Limit + 1.5 - Kmh) / 2.5, 0.0, 1.0);
			if (S.bSlipDriveline && S.bTractionControl)
			{
				// ASR: wheels that spin well past the peak of the tyre curve are at the (lower) sliding force and the engine keeps them there; the throttle is cut until they bite again
				const double SlipFrom = S.TcSlipStart + S.TcSlipPerSpeed * std::fabs(Speed);
				const double Target = 1.0 - SmoothStep01(SlipFrom, SlipFrom + S.TcSlipRange, DrivenSlipMean) * (1.0 - S.TcMinFuel);
				TcScale = MoveToward(TcScale, Target, Dt * (Target < TcScale ? 8.0 : 1.5));
				Fuel *= TcScale;
			}
			else TcScale = 1.0;
			Fuel *= 1.0 - RscCut;                                       // roll stability control: the engine is cut
			Fuel *= 1.0 - Clamp01(EscOver + 0.6 * EscUnder);              // yaw stability control: the engine is cut
			if (EngineRpm > S.RedlineRpm || bShifting || (S.bSlipDriveline && !In.bIgnition)) Fuel = 0.0;
			if (Gear < 0 && EngineRpm > S.RedlineRpm + 50.0) BrakePedal = std::max(BrakePedal, Clamp((EngineRpm - S.RedlineRpm - 50.0) / 400.0, 0.0, 1.0));

			const double Rat = Ratio(Gear);
			const double WheelRpm = Speed / (TwoPi * S.DriveRadius) * 60.0;
			const double DrivenRpm = WheelRpm * Rat;
			const bool bInGear = Gear != 0 && !bShifting;
			if (S.bSlipDriveline) EngineRpm = EngineOmega / RpmToRad;
			// legacy: the clutch slips while the wheels turn the box slower than the engage rpm; slip driveline: the engaged clutch has kept slipping (25 rad/s) for 0.4 s
			// (the slip while it closes after a shift, ClutchRamp < 1, is not a reason to shift back)
			if (S.bSlipDriveline) SlipTimer = (bInGear && ClutchRamp >= 1.0 && std::fabs(ClutchSlipRad) >= 25.0) ? SlipTimer + Dt : 0.0;
			const bool bSlipping = S.bSlipDriveline ? (bInGear && SlipTimer > 0.4) : (bInGear && DrivenRpm < S.ClutchEngageRpm);
			const bool bEngaged = bInGear && !bSlipping;

			const double BoostTarget = Clamp(Fuel * 1.2, 0.0, 1.0) * Clamp((EngineRpm - S.IdleRpm) / 500.0, 0.0, 1.0);
			TurboBoost = S.bTurbo ? MoveToward(TurboBoost, BoostTarget, Dt / std::max(0.05, S.TurboLag)) : 1.0;
			const double MaxT = MaxTorque(EngineRpm) * (S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, TurboBoost) : 1.0) * AltitudePower;
			const double Combustion = MaxT * Fuel;
			const double RpmNorm = Clamp((EngineRpm - S.IdleRpm) / (S.RedlineRpm - S.IdleRpm), 0.0, 1.0);
			// engine overspeed protection (a truck rolling down a grade in gear turns its engine faster than the fuel cut can hold): above the redline the losses of the engine climb with the square of the excess speed,
			// and the engine control calls the exhaust brake in at full level, so a laden truck in a low gear settles near the redline speed of that gear instead of running away
			const double OverRpm = Clamp((EngineRpm - S.RedlineRpm) / (0.25 * S.RedlineRpm), 0.0, 2.0);
			const bool bOverspeed = bEngaged && EngineRpm > S.RedlineRpm + 30.0;
			const double Friction = S.PeakTorqueNm * (S.FrictionTorqueFraction * (0.25 + 0.75 * RpmNorm) * (1.0 - Fuel) + 3.0 * OverRpm * OverRpm);
			const int32_t EBLevel = bOverspeed ? S.EngineBrakeLevels : (In.bAutoEngineBrake && BrakePedal > 0.1) ? S.EngineBrakeLevels : std::clamp(In.EngineBrakeLevel, 0, S.EngineBrakeLevels);
			bEngineBrake = bOverspeed || (EBLevel > 0 && bEngaged && Fuel < 0.05 && EngineRpm > S.IdleRpm + 150.0);
			const double Exhaust = bEngineBrake ? S.PeakTorqueNm * S.ExhaustBrakeTorqueFraction * EBLevel / std::max(1, S.EngineBrakeLevels) * Clamp(EngineRpm / S.RatedRpm, 0.0, 1.0) : 0.0;

			if (S.bSlipDriveline)
			{
				// the engine is a state with inertia (EngineOmega): its net torque goes into the implicit solve with the clutch, the differentials and the wheels (StepSlipWheels)
				double Te = Combustion - Friction - Exhaust;
				if (In.bIgnition && EngineRpm < S.IdleRpm + 30.0)        // idle governor: holds the idle against the friction and lifts a lugging engine
					Te += Friction * Clamp((S.IdleRpm + 30.0 - EngineRpm) / 30.0, 0.0, 1.0) + Clamp((S.IdleRpm - EngineRpm) / 50.0, 0.0, 1.0) * 0.6 * S.PeakTorqueNm;
				if (!In.bIgnition) Te -= 0.2 * S.PeakTorqueNm * Clamp(EngineRpm / S.IdleRpm, 0.0, 1.0);          // an engine without fuel pumps air through its cylinders: it stops in a few seconds
				if ((In.bIgnition || In.bStarter) && EngineRpm < S.IdleRpm * 0.55) Te += 0.45 * S.PeakTorqueNm;        // the starter turns a stopped engine up to about half the idle, from where the idle governor takes it
				if (bShifting && Gear != 0)
				{
					// rev matching: while the clutch is open the engine control brings the engine to the speed the new gear needs, so that the clutch closes without a long slip
					double Wp = 0.0;
					int32_t ND = 0;
					for (const Wheel& W : Wheels) if (S.Axles[W.Axle].bDriven) { Wp += W.Omega; ++ND; }
					Wp = ND ? Wp / ND : 0.0;
					const double Target = std::max(S.IdleRpm * RpmToRad, std::fabs(Rat * Wp));
					Te = Clamp(EngineInertia / 0.15 * (Target - EngineOmega), -0.6 * S.PeakTorqueNm, 0.6 * S.PeakTorqueNm);
				}
				Eng.Te = Te; Eng.Ratio = Rat; Eng.bInGear = bInGear; Eng.Fuel = Fuel;
				ClutchRamp = bShifting ? 0.0 : std::min(1.0, ClutchRamp + Dt / 0.35);
			}
			else
			{
				double Crank = 0.0;
				if (bEngaged)
				{
					EngineRpm = std::max(DrivenRpm, S.IdleRpm * 0.9);
					Crank = Combustion - Friction - Exhaust;
				}
				else
				{
					const double Target = bSlipping ? Lerp(S.IdleRpm, S.ClutchEngageRpm + 250.0, Fuel)
						: (bShifting && Gear != 0) ? Clamp(DrivenRpm, S.IdleRpm, S.RedlineRpm)
						: Lerp(S.IdleRpm, S.RedlineRpm * 0.95, Fuel);
					const double Rate = (S.RedlineRpm - S.IdleRpm) / std::max(0.1, S.RevUpTime);
					EngineRpm = MoveToward(EngineRpm, Target, Dt * Rate * (Target > EngineRpm ? 1.0 : 0.7));
					Crank = bSlipping ? Combustion : 0.0;
				}
				DriveN = bInGear ? Crank * Rat * S.DrivetrainEfficiency / S.DriveRadius : 0.0;
			}

			// shift decisions see the driver's intent, filtered (Unity: 0.6 s pedal, 0.5 s resistance)
			const double GravityAlong = Dot(V3(0, 0, -G), Along) * Mass;
			const double RollingN = S.RollingResistance * (1.0 + S.RollingSpeedGain * std::min(9.0, (Speed / 25.0) * (Speed / 25.0))) * LoadSum;
			const double AeroN = 0.5 * AirRho * S.DragArea * Speed * Speed;
			FuelSmooth = Lerp(FuelSmooth, Accel, Clamp(Dt / 0.6, 0.0, 1.0));
			ResistSmooth = Lerp(ResistSmooth, RollingN + AeroN - GravityAlong, Clamp(Dt / 0.5, 0.0, 1.0));
			if (In.bAutomatic && Gear > 0 && !bShifting) AutoShift(Accel, S.bSlipDriveline ? EngineRpm : (bEngaged ? DrivenRpm : 0.0), bEngaged, ResistSmooth, Mass, Speed, BrakePedal);
		}

		// ---------------------------------------------------------------- hill-start assist
		// on a grade the service brake stays on while the truck is stopped and the driver pulls away, until the drive force carries the load with a margin (or 4 s have passed: a truck that
		// cannot pull the grade is not held for ever); it arms again when the pedal is lifted or the truck rolls above 1 m/s
		if (S.bHillStartAssist && S.bHasEngine)
		{
			const bool bWantsGo = Gear > 0 && In.Throttle > 0.05 && In.Brake < 0.05 && !In.bParkingBrake;
			if (!bWantsGo || Speed > 1.0) { bHillHold = false; bHillArmed = true; HillHoldT = 0.0; }
			else if (bHillArmed && Speed < 0.5 && ResistSmooth > 0.04 * Mass * G) bHillHold = true;
			if (bHillHold)
			{
				HillHoldT += Dt;
				if (DriveN > 1.08 * ResistSmooth || HillHoldT > 4.0) { bHillHold = false; bHillArmed = false; }
				else
				{
					// just the force the drive still misses (a full hold kept the wheels from turning although the clutch already delivered more than the load: the truck sat 2.5 s after a restart)
					const double Cap = std::max(1.0, S.MaxBrakeDecelG * G * BrakeMass);
					BrakePedal = std::max(BrakePedal, Clamp((1.05 * ResistSmooth - DriveN) / Cap + 0.05, 0.0, 0.8));
				}
			}
		}

		// ---------------------------------------------------------------- brakes: air lag, load-shared service, parking
		const double ApplyRate = 1.0 / std::max(0.02, S.BrakeApplyTime);
		BrakeApplied = MoveToward(BrakeApplied, BrakePedal, Dt * (BrakePedal > BrakeApplied ? ApplyRate : ApplyRate * 1.6));
		// air tank: the compressor fills it while the engine runs, every application drains it; a low tank weakens the brakes
		{
			if (S.bHasEngine) AirBar += S.AirCompressorBarPerSec * Clamp01((EngineRpm - 0.5 * S.IdleRpm) / (0.5 * S.IdleRpm)) * (0.6 + 0.8 * Clamp01((EngineRpm - S.IdleRpm) / std::max(1.0, S.RatedRpm - S.IdleRpm))) * Dt;       // the compressor is driven by the engine: a stopped engine pumps nothing
			const double Applied = BrakePedal - LastPedalForAir;
			if (Applied > 0.002) AirBar -= Applied * S.AirPerApplication;
			AirBar = Clamp(AirBar, 0.0, S.AirMaxBar);
			LastPedalForAir = BrakePedal;
		}
		const double AirFactor = AirBar >= S.AirWeakBar ? 1.0 : 0.25 + 0.75 * (AirBar / std::max(0.1, S.AirWeakBar));
		const double ServiceTotal = BrakeApplied * S.MaxBrakeDecelG * G * BrakeMass * AirFactor;
		const double ParkingTotal = In.bParkingBrake ? S.ParkingBrakeG * G * Mass : 0.0;
		double ParkLoad = 0.0;
		int32_t NDrivenGrounded = 0;
		for (int32_t i = 0; i < NW; ++i)
		{
			if (!Wheels[i].bContact) continue;
			if (S.Axles[Wheels[i].Axle].bParkingBrake) ParkLoad += Wheels[i].Load;
			if (S.Axles[Wheels[i].Axle].bDriven) ++NDrivenGrounded;
		}

		// ---------------------------------------------------------------- contact patches (both tyre models use them)
		const double SteerIn = Clamp(In.Steer, -1.0, 1.0);
		double BrakeOut = 0.0;
		bool bAnySpin = false, bAnyLock = false;
		std::vector<Patch> Patches(NW);
		std::vector<double> BrakeForce(NW, 0.0);
		for (int32_t i = 0; i < NW; ++i)
		{
			Wheel& Wh = Wheels[i];
			const AxleSpec& A = S.Axles[Wh.Axle];
			Patch& Pa = Patches[i];
			Pa.Radius = A.TyreRadius;
			// steering with Ackermann: the inner wheel turns more
			Wh.SteerRad = 0.0;
			if (A.bSteered && std::fabs(SteerIn) > 1e-3)
			{
				const double Delta = Deg2Rad(A.MaxSteerDeg) * SteerIn;
				const double Rt = S.SteerWheelbase / std::tan(std::fabs(Delta));
				const bool bInner = (Delta > 0.0) == (Wh.Side > 0.0);
				Wh.SteerRad = Sign(Delta) * std::atan(S.SteerWheelbase / std::max(0.5, Rt + (bInner ? -A.HalfTrack : A.HalfTrack)));
			}
			if (!Wh.bContact) continue;
			Pa.bContact = true;
			Pa.N = Wh.Normal;
			const V3 HeadBody = Fwd * std::cos(Wh.SteerRad) + Right * std::sin(Wh.SteerRad);
			Pa.F = ProjectOnPlane(HeadBody, Pa.N).Normalized();
			Pa.Rt = Cross(Pa.N, Pa.F);
			const V3 PV = V + Cross(Wv, Wh.Point - Com);
			Pa.VLong = Dot(PV, Pa.F);
			Pa.VLat = Dot(PV, Pa.Rt);
			Pa.Load = Wh.Load;
			Pa.N0 = std::max(1.0, Wh.StaticLoad + WheelUnsprungKg(S, A) * G);       // the load of the tyre at rest, the unsprung weight included
			Pa.MuN = S.TyreGrip * Wh.Mu * Clamp(1.0 - S.LoadSensitivity * (Wh.Load / Pa.N0 - 1.0), 0.5, 1.3) * Wh.Load;
			const double Eff = S.bSlipDriveline ? AxleEff[Wh.Axle] : 1.0;           // a hot drum brakes less (fade)
			BrakeForce[i] = (LoadSum > 0.0 ? ServiceTotal * Eff * Wh.Load / LoadSum : 0.0) + ((A.bParkingBrake && ParkLoad > 0.0) ? ParkingTotal * Wh.Load / ParkLoad : 0.0);
			// the yaw control brakes single wheels, never beyond what the tyre holds
			if (EscOver > 0.0 && A.bSteered && Wh.Side == -EscYawDir) BrakeForce[i] = std::max(BrakeForce[i], std::min(0.95 * Pa.MuN, EscOver * 0.9 * Pa.MuN));
			if (EscUnder > 0.0 && !A.bSteered && Wh.Side == EscTurnDir) BrakeForce[i] = std::max(BrakeForce[i], std::min(0.95 * Pa.MuN, EscUnder * 0.6 * Pa.MuN));
		}

		if (S.bSlipDriveline)
		{
			ForceTorque Acc;
			double DriveForce = 0.0;
			RetarderLevelNow = S.RetarderMaxNm > 0.0 ? std::max(Clamp01(In.RetarderLevel), (In.bAutoEngineBrake && BrakePedal > 0.1) ? 1.0 : 0.0) : 0.0;       // the retarder lever, and with the pedal the retarder comes in by itself
			StepSlipWheels(Body, In, Dt, Patches, BrakeForce, Eng, Acc, bAnySpin, bAnyLock, BrakeOut, DriveForce);
			ForceSum += Acc.Force;
			TorqueSum += Acc.Torque;
			DriveN = DriveForce;
		}
		else
		{
			// the drive torque goes where the grip is (a locked differential, as the off-road trucks have it): shared by grip, not equally
			double GripSumDriven = 0.0;
			for (int32_t i = 0; i < NW; ++i)
			{
				const Wheel& Wd = Wheels[i];
				if (!Wd.bContact || !S.Axles[Wd.Axle].bDriven) continue;
				const double N0d = std::max(1.0, Wd.StaticLoad);
				GripSumDriven += S.TyreGrip * Wd.Mu * Clamp(1.0 - S.LoadSensitivity * (Wd.Load / N0d - 1.0), 0.5, 1.3) * Wd.Load;
			}
			for (int32_t i = 0; i < NW; ++i)
			{
				Wheel& Wh = Wheels[i];
				const AxleSpec& A = S.Axles[Wh.Axle];

				// steering with Ackermann: the inner wheel turns more
				Wh.SteerRad = 0.0;
				if (A.bSteered && std::fabs(SteerIn) > 1e-3)
				{
					const double Delta = Deg2Rad(A.MaxSteerDeg) * SteerIn;
					const double Rt = S.SteerWheelbase / std::tan(std::fabs(Delta));
					const bool bInner = (Delta > 0.0) == (Wh.Side > 0.0);
					Wh.SteerRad = Sign(Delta) * std::atan(S.SteerWheelbase / std::max(0.5, Rt + (bInner ? -A.HalfTrack : A.HalfTrack)));
				}

				const double Radius = A.TyreRadius;
				if (!Wh.bContact)
				{
					Wh.bLocked = false; Wh.bSpinning = false; Wh.SlipAngle = 0.0;
					Wh.SpinAngle += Dot(V, Fwd) / Radius * Dt;
					continue;
				}

				const V3 N = Wh.Normal;
				const V3 HeadBody = Fwd * std::cos(Wh.SteerRad) + Right * std::sin(Wh.SteerRad);
				const V3 F = ProjectOnPlane(HeadBody, N).Normalized();
				const V3 Rt = Cross(N, F);
				const V3 PV = V + Cross(Wv, Wh.Point - Com);
				const double VLong = Dot(PV, F);
				const double VLat = Dot(PV, Rt);
				const double Load = Wh.Load;
				const double N0 = std::max(1.0, Wh.StaticLoad);
				const double Mu = S.TyreGrip * Wh.Mu * Clamp(1.0 - S.LoadSensitivity * (Load / N0 - 1.0), 0.5, 1.3);
				const double MuN = Mu * Load;
				const double WheelMass = std::max(50.0, Wh.StaticLoad / G);

				// longitudinal demands
				double DriveF = 0.0;
				if (A.bDriven && NDrivenGrounded > 0) DriveF = GripSumDriven > 1.0 ? DriveN * MuN / GripSumDriven : DriveN / NDrivenGrounded;
				double BrakeCap = LoadSum > 0.0 ? ServiceTotal * Load / LoadSum : 0.0;
				if (A.bParkingBrake && ParkLoad > 0.0) BrakeCap += ParkingTotal * Load / ParkLoad;
				const double RollF = S.RollingResistance * Wh.RollMul * (1.0 + S.RollingSpeedGain * std::min(9.0, (VLong / 25.0) * (VLong / 25.0))) * Load;
				bool bLocked = false;
				if (S.bABS) BrakeCap = std::min(BrakeCap, 0.95 * MuN);
				else if (BrakeCap > 0.95 * MuN && std::fabs(VLong) > 1.0) bLocked = true;

				// side force: slip curve at speed
				const double Alpha = std::atan2(VLat, std::max(std::fabs(VLong), 1.0));
				Wh.SlipAngle = Alpha;
				double LatSlip = -MuN * std::sin(S.SlipC * std::atan(S.SlipB * Alpha));
				if (bLocked) LatSlip *= 0.25;

				double LongMove;
				if (bLocked) LongMove = -Sign(VLong) * 0.75 * MuN;
				else
				{
					const double Hold = BrakeCap + RollF;
					LongMove = DriveF - Sign(VLong) * std::min(Hold, WheelMass * std::fabs(VLong) / Dt);
				}

				// low speed: the contact patch sticks (spring + damper to an anchor), so a parked truck neither creeps nor shimmers; blended out between 0.5 and 1.5 m/s
				const double Blend = SmoothStep01(0.5, 1.5, std::fabs(VLong));
				double LatF = LatSlip, LongF = LongMove;
				if (Blend < 1.0)
				{
					if (!Wh.bAnchor) { Wh.Anchor = Wh.Point; Wh.bAnchor = true; }
					V3 D = ProjectOnPlane(Wh.Point - Wh.Anchor, N);
					double DLong = Dot(D, F), DLat = Dot(D, Rt);
					const double KAnchor = std::max(1000.0, Load) / 0.02;       // 2 cm of give at 1 g
					const double CAnchor = 2.0 * std::sqrt(KAnchor * WheelMass);
					const double HoldCap = std::min(BrakeCap + 0.3 * RollF, MuN);
					if (HoldCap <= 1.0) DLong = 0.0;                               // free-rolling wheel: no longitudinal anchor
					double AL = -KAnchor * DLat - CAnchor * VLat;
					double AO = HoldCap > 1.0 ? (-KAnchor * DLong - CAnchor * VLong) : 0.0;
					if (std::fabs(AL) > MuN) { AL = Sign(AL) * MuN; DLat = -(AL + CAnchor * VLat) / KAnchor; }
					if (std::fabs(AO) > HoldCap) { AO = Sign(AO) * HoldCap; DLong = -(AO + CAnchor * VLong) / KAnchor; }
					Wh.Anchor = Wh.Point - F * DLong - Rt * DLat;
					LatF = Lerp(AL, LatSlip, Blend);
					const double LongStick = DriveF + AO - (HoldCap > 1.0 ? 0.0 : Sign(VLong) * std::min(RollF, WheelMass * std::fabs(VLong) / Dt));
					LongF = Lerp(LongStick, LongMove, Blend);
				}
				else Wh.bAnchor = false;

				// friction circle; a drive force over the grip spins the wheel
				const double Tot = std::sqrt(LongF * LongF + LatF * LatF);
				bool bSpin = false;
				if (Tot > MuN && Tot > 1.0)
				{
					bSpin = std::fabs(DriveF) > 0.5 * MuN && std::fabs(LongF) > 0.5 * Tot && !bLocked;
					const double Sc = MuN / Tot;
					LongF *= Sc; LatF *= Sc;
				}
				Wh.bLocked = bLocked; Wh.bSpinning = bSpin;
				bAnySpin |= bSpin; bAnyLock |= bLocked;
				BrakeOut += std::min(BrakeCap, std::fabs(LongF - DriveF));

				const V3 Total = Up * Wh.Load + F * LongF + Rt * LatF;
				AddForceAt(Total, Wh.Point);

				// wheel spin for the visuals
				double Omega = VLong / Radius;
				if (bLocked) Omega = 0.0;
				else if (bSpin && S.bHasEngine && Gear != 0) Omega = Sign(DriveF) * std::max(std::fabs(Omega), EngineRpm * RpmToRad / std::max(0.1, std::fabs(Ratio(Gear))));
				Wh.SpinAngle = std::fmod(Wh.SpinAngle + Omega * Dt, 1000.0 * TwoPi);
			}

		}

		// brake heat: the work of the service brakes goes into the drums of the axle, the airflow takes it away (Unity BrakeThermalModel, per axle)
		if (S.bSlipDriveline)
		{
			std::vector<double> Power(S.Axles.size(), 0.0);
			for (int32_t i = 0; i < NW; ++i) Power[Wheels[i].Axle] += (BrakeForce[i] * (LoadSum > 0.0 ? 1.0 : 0.0)) * std::fabs(Patches[i].VLong);
			const double CapJ = S.BrakeThermalMassKJ * 1000.0 / std::max<size_t>(1, S.Axles.size());
			const double Airflow = std::min(0.3 + std::fabs(Speed) / (50.0 / 3.6), 3.0);
			for (size_t a = 0; a < S.Axles.size(); ++a)
			{
				const double Heat = Power[a] * S.BrakeHeatScale / CapJ;
				const double Cool = S.BrakeCooling * Airflow * (AxleTemp[a] - S.AmbientTemp);
				AxleTemp[a] = std::max(S.AmbientTemp, AxleTemp[a] + (Heat - Cool) * Dt);
				const double Fade = S.FadeFullTemp <= S.FadeStartTemp ? 0.0 : Clamp01((AxleTemp[a] - S.FadeStartTemp) / (S.FadeFullTemp - S.FadeStartTemp));
				AxleEff[a] = 1.0 - Fade * (1.0 - S.MinBrakeEffectiveness);
			}
		}

		// aerodynamic drag at the centre of mass
		if (S.DragArea > 0.0)
		{
			const double Vs = V.Size();
			if (Vs > 0.1) ForceSum += V * (-0.5 * AirRho * S.DragArea * Vs);
		}

		// the wind: the air that moves past the body is the body speed minus the wind. The isotropic drag above stays as it was (no wind = the same numbers as before); with wind the change of the anisotropic force
		// (the drag area along the body, the side drag area across it, 0.5 rho A |u| u) is added, at the height of the centre of the side area: a gale on a pass pushes a truck and rolls it about its roll axis
		// shortcut: the wind is horizontal and the same over the whole body, the side force has no yaw-angle dependence (a box has a peak at 30 degrees), upgrade when a wind field exists in the game
		if (S.SideDragArea > 0.0 && In.Wind.SizeSq() > 1e-9)
		{
			auto Aero = [&](const V3& U)
			{
				const double Uf = Dot(U, Fwd), Us = Dot(U, Right);
				return (Fwd * (S.DragArea * Uf) + Right * (S.SideDragArea * Us)) * (-0.5 * AirRho * std::sqrt(Uf * Uf + Us * Us));
			};
			const V3 Delta = Aero(V - In.Wind) - Aero(V);
			AddForceAt(Delta, Xm + R.Rotate(V3(LayoutCog.X, 0.0, S.SideAreaHeight)));
		}

		// the launch guard: whatever pushed the body up (a contact the shapes resolved, a ray on a ledge), a truck with wheels on the ground does not leave it faster than LaunchSpeedCap
		if (S.bImpactGuard && Grounded > 0)
		{
			const double Vn = Dot(V, GroundUp);
			if (Vn > S.LaunchSpeedCap) ForceSum -= GroundUp * std::min(Mass * (Vn - S.LaunchSpeedCap) / Dt, 4.0 * Mass * G);
		}

		// ---------------------------------------------------------------- output
		SimTime += Dt;
		++Steps;
		const V3 AccelW = (V - LastVel) / Dt;
		LastVel = V;
		Out.Wheels.resize(NW);
		for (int32_t i = 0; i < NW; ++i)
		{
			const Wheel& Wh = Wheels[i];
			WheelOut& O = Out.Wheels[i];
			O.bContact = Wh.bContact; O.Compression = Wh.Compression; O.SteerRad = Wh.SteerRad; O.SpinAngle = Wh.SpinAngle;
			O.Load = Wh.Load; O.SlipAngle = Wh.SlipAngle; O.bLocked = Wh.bLocked; O.bSpinning = Wh.bSpinning;
		}
		Out.SpeedMs = Speed;
		Out.EngineRpm = EngineRpm;
		Out.Gear = Gear;
		Out.bShifting = ShiftTimer > 0.0;
		Out.DriveN = DriveN;
		Out.BrakeN = BrakeOut;
		Out.ResistN = ResistSmooth;
		Out.GradePct = GradePct;
		Out.BrakeApplied = BrakeApplied;
		Out.bWheelspin = bAnySpin;
		Out.bLocked = bAnyLock;
		Out.bEngineBrake = bEngineBrake;
		Out.GroundedWheels = Grounded;
		Out.MassKg = Mass;
		Out.SimTime = SimTime;
		Out.LastDt = Dt;
		Out.Steps = Steps;
		Out.AngVelLocal = R.Unrotate(Wv);
		Out.AccelLocal = R.Unrotate(AccelW);
		Out.ClutchSlipRpm = ClutchSlipRad / RpmToRad;
		Out.TractionControl = TcScale;
		Out.StabilityIntervention = std::max({ RscCut, EscOver, EscUnder }); Out.EscOver = EscOver; Out.EscUnder = EscUnder;
		Out.SelfAligningNm = SelfAlignNm;
		Out.DrivenSlip = DrivenSlipMean;
		Out.AirBar = AirBar;
		Out.BrakeTempMax = *std::max_element(AxleTemp.begin(), AxleTemp.end());
		Out.BrakeEffectiveness = *std::min_element(AxleEff.begin(), AxleEff.end());
		if (S.bSlipDriveline) Out.EngineRpm = EngineOmega / RpmToRad;

		Result.Force = ForceSum;
		Result.Torque = TorqueSum;
		return Result;
	}
}
