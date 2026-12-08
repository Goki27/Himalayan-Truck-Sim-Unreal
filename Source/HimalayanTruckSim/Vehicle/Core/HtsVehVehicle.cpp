#include "Vehicle/Core/HtsVehVehicle.h"
#include "Vehicle/Core/HtsVehClutch.h"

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
		// the balance beams of the tandems: neighbouring unsteered axles closer than 2 m
		for (size_t A = 0; A + 1 < S.Axles.size(); ++A)
			if (!S.Axles[A].bSteered && !S.Axles[A + 1].bSteered && std::fabs(S.Axles[A].X - S.Axles[A + 1].X) < 2.0 && (A == 0 || BeamPairs.empty() || BeamPairs.back().second / 2 != static_cast<int32_t>(A)))
				for (int32_t Side = 0; Side < 2; ++Side) BeamPairs.emplace_back(static_cast<int32_t>(2 * A) + Side, static_cast<int32_t>(2 * (A + 1)) + Side);
		Out.Wheels.resize(Wheels.size());
		const int32_t NumGears = static_cast<int32_t>(S.GearRatios.size());
		Gear = S.bHasEngine ? std::clamp(S.StartGear, 1, std::max(1, NumGears)) : 0;
		EngineRpm = S.bHasEngine ? S.IdleRpm : 0.0;
		EngineOmega = EngineRpm * RpmToRad;
		// engine, flywheel and clutch: a heavy-truck diesel with its flywheel and pressure plate has 3.8 kg m2 and the clutch disc 0.15 more (Docs/Research/TRUCK_PHYSICS_REFERENCE.md: a 13 L class
		// engine of about 2300 N m; a 16 L engine alone 4.2), scaled here by the peak torque through 3.9 kg m2 at 2300 N m. The old value came from the free rev-up time (0.7 x peak torque x RevUpTime over
		// the speed range): 10.6 kg m2 for the Yak, three times too heavy; in first gear the engine alone then weighed like 116 t at the wheels and every launch and shift dragged
		EngineInertia = S.EngineInertia > 0.0 ? S.EngineInertia : 0.8 + S.PeakTorqueNm * (3.1 / 2300.0);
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
			W.bAnchor = false; W.bHeld = false; W.bGroundZ = false; W.SlipLat = 0.0; W.bContact = false; W.Load = 0.0; W.bHopInit = false; W.ArbN = 0.0; W.TyreLoad = 0.0; W.NormalToBody = 0.0;
			W.Omega = SpeedMs / std::max(0.1, S.Axles[W.Axle].TyreRadius);                    // the wheels turn with the road when the vehicle is thrown at speed (a test hook), not from rest
			W.Compression = S.Axles[W.Axle].Travel * 0.5;
		}
		LastVel = V3(); bLastVelValid = false; AccelSmoothLocal = V3();
		ShiftTimer = 0.0; SlipTimer = 0.0;
		LastShiftDir = 0; SinceShift = 10.0; ResistEst = 0.0; SpeedForEst = SpeedMs; AccelFilt = 0.0;
		bCrossLockIn = bInterLockIn = false; CrossLockFill = InterLockFill = 0.0;
		LastDriveN = 0.0;
		bHillHold = false; bHillArmed = true; HillHoldT = 0.0;
		StopTimer = 0.0; StopPresses = 0; bDirPedalDown = false; bDirPressAtStop = false;
		EscWExpF = 0.0;
		if (SpeedMs > 1.0 && S.bSlipDriveline && S.bHasEngine && S.DriveRadius > 0.0)
		{
			// thrown at speed in a forward gear: the gear that suits the speed (the tallest one that keeps the engine above the downshift speed), as the automated box would have it
			if (Gear > 0)
				for (int32_t G_ = static_cast<int32_t>(S.GearRatios.size()); G_ >= 1; --G_)
					if (SpeedMs / S.DriveRadius * Ratio(G_) / RpmToRad >= S.DownshiftRpm + 150.0 || G_ == 1) { Gear = G_; break; }
			const double GearTotal = Gear > 0 && Gear <= static_cast<int32_t>(S.GearRatios.size()) ? Ratio(Gear) : 0.0;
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
		const double Range = (bLowIn && S.TransferLow > 0.0) ? S.TransferLow : S.TransferHigh;
		if (G_ < 0) return -S.ReverseRatio * Range * S.FinalDrive;
		return S.GearRatios[std::clamp<size_t>(static_cast<size_t>(G_ - 1), 0, S.GearRatios.size() - 1)] * Range * S.FinalDrive;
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

	double Vehicle::PullAt(int32_t G_, double Rpm, double Boost) const
	{
		// what the engine can give: the full-load curve under the smoke limit of the boost (the current boost, or the one asked for) and the thin air
		const double B = Boost < 0.0 ? TurboBoost : Clamp01(Boost);
		return MaxTorque(std::max(Rpm, S.IdleRpm)) * (S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, B) : 1.0) * AltitudePowerNow * std::fabs(Ratio(G_)) * S.DrivetrainEfficiency / S.DriveRadius;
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

	void Vehicle::BeginShift(int32_t To, double SpeedMs, double Gap)
	{
		if (To == Gear) return;
		const int32_t From = Gear;
		Gear = To;
		AccelAvg = std::max(AccelAvg, 0.2);
		// into or out of neutral / reverse at a standstill the clutch is already open: only the gear goes in
		ShiftTimer = ((From <= 0 || To <= 0) && std::fabs(SpeedMs) < 1.0) ? 0.4 : Gap;
		LastShiftDir = (From > 0 && To > 0) ? (To > From ? 1 : -1) : 0;
		SinceShift = 0.0;
	}

	double Vehicle::MassEffective(int32_t G_, double MassKg) const
	{
		const double K = std::fabs(Ratio(G_)) / std::max(0.1, S.DriveRadius);
		double WheelI = 0.0;
		for (const Wheel& W : Wheels) WheelI += W.Inertia;
		return MassKg + EngineInertia * K * K * S.DrivetrainEfficiency + WheelI / std::max(0.01, S.DriveRadius * S.DriveRadius);
	}

	int32_t Vehicle::LaunchGear(double ResistN, double MassKg) const
	{
		// a real automated box picks its pull-away gear from the estimated mass and the slope: the tallest gear whose clutch is closed by LaunchClutchSpeed (longer slip burns the clutch) and that
		// still pulls the truck away at 0.5 m/s2 with the torque of the engine at the bite with half its boost built (the clutch slips while the turbo spools) in the thin air of the place. An empty truck on the flat starts in a middle gear, a laden one on a grade in the lowest
		const int32_t NumGears = static_cast<int32_t>(S.GearRatios.size());
		const double Bite = S.ClutchEngageRpm + 250.0;
		int32_t Best = 1;
		for (int32_t G_ = 2; G_ <= NumGears; ++G_)
		{
			const double VClose = Bite * RpmToRad / std::max(1e-3, std::fabs(Ratio(G_))) * S.DriveRadius;
			if (VClose > S.LaunchClutchSpeed || PullAt(G_, Bite, 0.5) < std::max(0.0, ResistN) + 0.5 * MassEffective(G_, MassKg)) break;
			Best = G_;
		}
		return Best;
	}

	void Vehicle::AutoShift(double Pedal, double Rpm, bool bEngaged, double ResistN, double MassKg, double SpeedMs, double BrakePedal)
	{
		// The shift map of an automated truck box (Volvo I-Shift / ZF TraXon style, numbers in Docs/Research/TRUCK_PHYSICS_REFERENCE.md):
		// - up when the engine passes the upshift speed of the pedal AND the next gear, entered after the torque gap (the truck slows by the load for the gap), lands the engine well above the
		//   downshift speed AND still accelerates the truck at full pedal (part pedal: still gives what the engine gives now, with reserve). A box that would have to come back down does not go up.
		// - down when the engine falls under the downshift speed of the pedal, when it nears a stall, on kickdown (full pedal, the gear cannot accelerate the truck, the lower one can) and while
		//   braking; it skips to the gear whose speed suits the load (the torque peak on a climb), never to one so high that the box would go back up at once.
		// - hysteresis in time: after an upshift a downshift waits 2 s (unless the engine nears a stall), after a downshift an upshift waits 3 s; the playtest box hunted 3-4-1-2-5-1 on a steady climb.
		const int32_t NumGears = static_cast<int32_t>(S.GearRatios.size());
		if (Gear <= 0 || ShiftTimer > 0.0) return;
		// standing with the pedal up the pull-away rule in Step owns the gear: the stall rule below read a dead engine as lugging and the two flipped 2-1-2 for as long as the truck stood
		if (std::fabs(SpeedMs) < 0.8 && (Pedal < 0.05 || (S.bSlipDriveline && !bEngineRunning))) return;       // and a dead engine lugs nothing, whatever the pedal
		const double P = Clamp01(FuelSmooth);
		const double Resist = ResistN;
		const double Gap = AutoGap();
		auto RpmIn = [&](int32_t G_) { return Rpm * Ratio(G_) / Ratio(Gear); };
		auto AccelIn = [&](int32_t G_, double N, double Pd, double Boost = -1.0) { return (PullAt(G_, N, Boost) * Pd - Resist) / MassEffective(G_, MassKg); };
		const double UpRpm = Lerp(S.UpshiftRpmLight, S.UpshiftRpm, P);
		const double DownRpm = Lerp(S.DownshiftRpm - 150.0, S.DownshiftRpm, P);
		// a climb (the road load the box estimates from the drive and the acceleration: over 4 % of the weight, a grade from about 3 %): a truck's box keeps the engine in its power band and goes up only
		// into a gear that holds the grade at the driver's pedal with a reserve, so it neither lugs in a tall gear after a lift nor hunts at part pedal (the head for the producer, 2026-10-28: "on a steep
		// climb a loaded truck must hold a LOW gear at high rpm and never upshift under load"; the tractive-force reserve of a shift map: Naunheimer et al., Automotive Transmissions, ch. 7). HoldRpm: the
		// engine speed the box keeps on a climb at this pedal, from the downshift speed at 40 % to 30 % of the way from the torque peak to the rated speed at full pedal (Tahr: 1500 rpm)
		const bool bClimb = Resist > 0.04 * MassKg * G && Pedal > 0.3;
		const double HoldRpm = Lerp(DownRpm, S.PeakTorqueRpm + 0.3 * (S.RatedRpm - S.PeakTorqueRpm), Clamp01((P - 0.4) / 0.45));
		const bool bClutchClosed = !S.bSlipDriveline || std::fabs(ClutchSlipRad) < 10.0;      // a launch (the clutch still slipping) is not lugging
		// rolling back with the pedal down in a forward gear (a start the gear could not hold): first gear at once
		if (SpeedMs < -0.3 && Pedal > 0.5 && Gear > 1 && SinceShift > 0.5) { BeginShift(1, SpeedMs, 0.3); return; }
		if (!bEngaged)
		{
			// the clutch keeps slipping in a gear too tall for the start (a steeper or heavier start than the pull-away gear was picked for): one down. Judged as the pull-away gear was picked (the full
			// pedal, the boost a launch builds while the clutch slips), with a smaller margin: at 80 % of the pedal this rule refused, a second into the start, the gear LaunchGear had just picked
			// (2nd for the empty truck on 44 %) and the shift's open clutch let the truck roll back (Test_StopStart.cpp)
			if (Gear > 1 && Pedal > 0.3 && SpeedMs < 2.0 && SinceShift > 1.0 && AccelIn(Gear, S.ClutchEngageRpm + 250.0, 1.0, std::max(TurboBoost, 0.5)) < 0.15) BeginShift(Gear - 1, SpeedMs, Gap);
			return;
		}
		// braking hard: no gear-by-gear walk down (each shift a torque gap); the engine runs down towards idle in the gear, then the box skips to a gear well up the rev range, and under 3 m/s it
		// puts in the pull-away gear (the clutch opens near idle)
		if (BrakePedal > 0.3)
		{
			if (SpeedMs < 3.0) { const int32_t L = LaunchGear(LaunchResist, MassKg); if (L != Gear && SinceShift > 0.5) BeginShift(L, SpeedMs, 0.3); return; }
			if (Gear > 1 && Rpm < S.IdleRpm * 1.3 && SinceShift > 0.5)
			{
				int32_t To = Gear - 1;
				while (To > 1 && RpmIn(To - 1) <= 0.5 * (S.PeakTorqueRpm + S.RatedRpm)) --To;
				BeginShift(To, SpeedMs, Gap);
			}
			return;
		}
		// a driven wheel that spins (a wheel in the air, ice): the output shaft runs ahead of the road, the box must not read that as speed (an automated box gets the wheel speeds from the brake system)
		double Spin = 0.0;
		for (const Wheel& W : Wheels) if (S.Axles[W.Axle].bDriven) Spin = std::max(Spin, W.Omega * S.Axles[W.Axle].TyreRadius - SpeedMs);
		const bool bSpin = S.bSlipDriveline && Spin > 1.0 + 0.1 * std::fabs(SpeedMs);
		// a tight turn (a hairpin at full lock): the box holds its gear, the scrub of the turn would take the next one back at once (the box reads the lateral acceleration of the brake system)
		const bool bTightTurn = LatAccelNow > 1.2 && std::fabs(SpeedMs) < 8.0;
		if (Gear < NumGears && Rpm > UpRpm && Pedal > 0.02 && bClutchClosed && !bSpin && SinceShift > (LastShiftDir < 0 ? 3.0 : 1.0) && !bTightTurn)
		{
			const double VAfter = SpeedMs - std::max(0.0, Resist) / std::max(1.0, MassKg) * (Gap + 0.15);
			const double NAfter = SpeedMs > 0.2 ? RpmIn(Gear + 1) * std::max(0.0, VAfter) / SpeedMs : 0.0;
			// the landing speed: well above the downshift speed, or (a low gear on a climb, where the gap costs a big share of the speed) low but with a brisk pull, so the engine comes up again at once
			const double ANext = AccelIn(Gear + 1, NAfter, 1.0);
			const double LandMin = ANext > 0.15 ? S.IdleRpm * 1.4 : std::max(DownRpm + 200.0, S.IdleRpm * 1.4);
			// a low gear on a steep climb at the full pedal: the gap costs so much of the speed that the next gear lands under the idle; its clutch then closes as in a pull-away (it slips until the box
			// catches the engine), which is right when the next gear is one the box would pull away in on this grade (the empty truck crawled at 7.5 km/h in first up 24 %, first gear at the redline:
			// the editor drive of 2026-10-26, Hero_Route). Not while the traction control cuts: then the tyres, not the engine, hold the truck back (an open-differential truck on leaning gravel
			// went up into second and crawled at 0.8 m/s, Drive_Gravel_Climb)
			// The load is the larger of this step's and the filtered one: over a crest the wheels' ground mixes the flat ahead with the ramp under the drive axles (a laden truck went up into second at the
			// top of a 30 % ramp and rolled back 3.8 m, StopStart_Break)
			const bool bRelaunch = NAfter < LandMin && P > 0.85 && VAfter > 0.3 && TcScale > 0.95 && Gear + 1 <= LaunchGear(std::max(LaunchResist, Resist), MassKg);
			bool bOk = NAfter >= LandMin || bRelaunch;
			if (bOk && !bRelaunch) bOk = P > 0.85 ? ANext > 0.05 : PullAt(Gear + 1, NAfter) * 0.9 >= std::max(PullAt(Gear, Rpm) * P, 1.1 * Resist);
			// on a climb: the next gear still pulls the truck up the grade at this pedal with a reserve of 0.05 m/s2 (half a per cent of grade), and it lands in the band this pedal keeps unless it pulls
			// briskly there (0.15 m/s2: a low gear on a steep grade, where the gap costs much of the speed, brings the engine up again at once); a gear in between is the one the floor's kickdown below
			// leaves (under the band and barely gaining), so the two rules cannot hunt
			if (bOk && !bRelaunch && bClimb)
			{
				const double ANextP = (PullAt(Gear + 1, NAfter) * P - Resist) / MassEffective(Gear + 1, MassKg);
				bOk = ANextP > 0.05 && (NAfter >= HoldRpm || ANextP >= 0.15);
				if (!bOk) GradeHoldT = 1.0;                                                      // the HUD's HOLD: the engine speed asked for the next gear, the grade said no
			}
			// on a descent with a light pedal the upshift must land clear of the band where a touch of the brake takes the box down again (bBrake below: DownRpm + 250), else it hunts 4-5-4 every
			// half minute down a 10 % road (the laden KrAZ, Hero_Route_Descent_Brakes_Stay_Cool): the gear that holds the engine up is the one a driver keeps for the engine brake
			if (bOk && P < 0.5 && Resist < -0.02 * MassKg * G && NAfter < DownRpm + 300.0) bOk = false;
			if (bOk) { BeginShift(Gear + 1, SpeedMs, Gap); return; }
		}
		if (Gear > 1 && bClutchClosed)
		{
			const double AHere = AccelIn(Gear, Rpm, 1.0);
			const bool bStall = Rpm < S.IdleRpm * 1.3 && SinceShift > 0.5;
			const bool bLow = Rpm < DownRpm && AHere < 0.08 && SinceShift > (LastShiftDir > 0 ? 2.0 : 1.0);      // a truck that still pulls away briskly at a low engine speed stays in the gear
			const bool bKick = P > 0.9 && SinceShift > (LastShiftDir > 0 ? 2.0 : 1.5) && AHere < 0.03 && RpmIn(Gear - 1) < S.RatedRpm && AccelIn(Gear - 1, RpmIn(Gear - 1), 1.0) > AHere + 0.08;
			const bool bBrake = BrakePedal > 0.1 && Rpm < DownRpm + 250.0 && SinceShift > 0.5;          // light braking / the exhaust brake on a descent: keep the engine up for the engine brake
			// losing speed at full pedal below the torque peak (a grade that steepens faster than the load estimates follow): the gear cannot hold, down now, not at the downshift speed
			const bool bLosing = P > 0.85 && AccelFilt < -0.3 && Rpm < S.PeakTorqueRpm && SinceShift > (LastShiftDir > 0 ? 1.5 : 1.0);
			// floored on a climb with the engine under the band it should hold (the floor after a lift for a hairpin, a grade that steepens): the kickdown of a truck's box, when the lower gear pulls a
			// tenth harder and lands under the rated speed. Not at a crawl (under 18 km/h a steep or loose start is the launch rules', which put the next gear in low on purpose: the two hunted 1-2-1 on gravel) and
			// not while the tyres are the limit (the traction control cuts, a wheel spins: a lower gear only spins them)
			const bool bHoldBand = bClimb && P > 0.85 && SpeedMs > 5.0 && TcScale > 0.95 && !bSpin && Rpm < HoldRpm - 100.0 && RpmIn(Gear - 1) <= S.RatedRpm + 100.0 && PullAt(Gear - 1, RpmIn(Gear - 1)) > 1.1 * PullAt(Gear, Rpm)
				&& SinceShift > (LastShiftDir > 0 ? 3.0 : 2.0);
			if (bStall || bLow || bKick || bBrake || bLosing || bHoldBand)
			{
				const double Target = bBrake ? DownRpm + 400.0 : bHoldBand ? HoldRpm + 200.0 : (P > 0.5 && Resist > 0.02 * MassKg * G) ? S.PeakTorqueRpm * 1.1 : DownRpm + 300.0;
				const double Ceiling = bHoldBand ? S.RatedRpm + 100.0 : std::min(UpRpm - 150.0, S.RedlineRpm * 0.92);
				int32_t To = Gear - 1;
				while (To > 1 && RpmIn(To) < Target && RpmIn(To - 1) <= Ceiling) --To;
				if (bKick || bHoldBand || bLosing) KickT = 1.0;
				BeginShift(To, SpeedMs, Gap);
			}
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
		In.Throttle = Sane(In.Throttle, 0.0, 1.0); In.Brake = Sane(In.Brake, 0.0, 1.0); In.Steer = Sane(In.Steer, -1.0, 1.0); In.AltitudeM = Sane(In.AltitudeM, -400.0, 9000.0); In.Clutch = Sane(In.Clutch, 0.0, 1.0);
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
		AltitudePowerNow = AltitudePower;
		AbsTimer = std::max(0.0, AbsTimer - Dt);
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
		std::vector<double> KArr(NW, 0.0), CritArr(NW, 0.0), CVelArr(NW, 0.0);       // per wheel: spring rate, critical damping, compression speed (the balance beam below works with them)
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
			int32_t SurfaceHit = -1;
			for (int32_t Kf = -1; Kf <= 1; ++Kf)
			{
				const V3 Off = Fwd * (Foot * Kf);
				GroundHit H3;
				if (Ground(Top + Up * Lead + Off, Top + Up * Lead - Up * Len + Off, H3) && std::isfinite(H3.Dist) && IsFinite(H3.Point) && IsFinite(H3.Normal) && H3.Normal.SizeSq() > 0.25 && std::isfinite(H3.Mu) && std::isfinite(H3.RollMul))      // a hit that is not a number (a broken query) is no hit
				{
					// a surface far above the top of the travel is a wall or a rock, not ground (the body shapes meet it): it must not push the wheel up. A truck that creeps cannot be thrown by a ledge and
					// must never be stranded: after a hard landing it can rest on its low body shapes with the wheels sunk into the road, and a ledge rule that rejects the road then takes the springs away for good.
					// A ledge is also a STEP up from the ground this wheel was on (a parapet top 0.8 m up): the same road under a body that pitched or rolled into it (a nose that came down after a bump at
					// 80 km/h on a class F road: its front axle'"'"'s road was rejected step after step and the truck dived through it) is still the road
					if (S.bImpactGuard && H3.Dist < Lead + A.TyreRadius - Margin && (!Wh.bGroundZ || H3.Point.Z > Wh.GroundZ + S.LedgeStep)) continue;
					DistSum += H3.Dist; ++NHit;
					PtSum += H3.Point; NrmSum += H3.Normal; MuSum += H3.Mu; RollSum += H3.RollMul;
					if (NHit == 1 || Kf == 0) SurfaceHit = H3.Surface;          // the middle trace's surface, else the first that hit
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
				Wh.GroundZ = Wh.Point.Z; Wh.bGroundZ = true;
				Wh.Normal = NrmSum.Normalized();
				Wh.Mu = MuSum / NHit;
				Wh.RollMul = RollSum / NHit;
				Wh.Surface = SurfaceHit;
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
			KArr[i] = K; CritArr[i] = Crit; CVelArr[i] = CVel;
			const double Zeta = CVel > 0.0 ? A.DampingBump : A.DampingRebound;
			double F = K * std::min(Wh.Compression, A.Travel) + Zeta * Crit * CVel;
			if (Wh.Compression > A.Travel) F += 10.0 * K * (Wh.Compression - A.Travel) + Crit * std::max(0.0, CVel);
			SpringN[i] = std::max(0.0, S.bImpactGuard ? std::min(F, S.SpringForceCap * Wh.StaticLoad) : F);
		}

		// the tandem's balance beam (TandemBeamTravel > 0): the two wheels of a side of two neighbouring unsteered axles hang from a beam that pivots in the middle under one spring (the springs of
		// both axles), so they share the load of the side equally while the beam can follow the ground (each wheel within TandemBeamTravel of the pivot); past that the beam is on its stop, it rests on
		// the higher wheel and the other one hangs. A real walking beam, trunnion bogie or pair of linked air springs (TRUCK_PHYSICS_REFERENCE.md); one spring per axle let a 0.1 m dip take 70 % of a wheel's
		// load. The bump stops stay per wheel. shortcut: not with wheel hop (UnsprungMassKg > 0, off in every spec): upgrade when the hop goes into a spec
		if (!bHop && S.TandemBeamTravel > 0.0)
		{
			for (const std::pair<int32_t, int32_t>& Pr : BeamPairs)
			{
				const int32_t Ia = Pr.first, Ib = Pr.second;
				if (!Wheels[Ia].bContact && !Wheels[Ib].bContact) continue;
				const double Dm = S.TandemBeamTravel;
				const double Ca = Wheels[Ia].bContact ? Wheels[Ia].Compression : -1e9, Cb = Wheels[Ib].bContact ? Wheels[Ib].Compression : -1e9;
				const bool bBoth = Wheels[Ia].bContact && Wheels[Ib].bContact && std::fabs(Ca - Cb) <= 2.0 * Dm;
				const int32_t IHi = Ca >= Cb ? Ia : Ib, ILo = Ca >= Cb ? Ib : Ia;
				const AxleSpec& Ax = S.Axles[Wheels[IHi].Axle];
				const double Cm = bBoth ? 0.5 * (Ca + Cb) : Wheels[IHi].Compression - Dm;          // the compression of the beam's pivot (the spring)
				const double CVm = bBoth ? 0.5 * (CVelArr[Ia] + CVelArr[Ib]) : CVelArr[IHi];
				const double Zeta = CVm > 0.0 ? Ax.DampingBump : Ax.DampingRebound;
				const double F = Cm > 0.0 ? std::max(0.0, (KArr[Ia] + KArr[Ib]) * std::min(Cm, Ax.Travel) + Zeta * (CritArr[Ia] + CritArr[Ib]) * CVm) : 0.0;
				auto Bump = [&](int32_t K_) { const Wheel& W = Wheels[K_]; const double T = S.Axles[W.Axle].Travel; return W.Compression > T ? 10.0 * KArr[K_] * (W.Compression - T) + CritArr[K_] * std::max(0.0, CVelArr[K_]) : 0.0; };
				auto Cap = [&](int32_t K_, double X) { return std::max(0.0, S.bImpactGuard ? std::min(X, S.SpringForceCap * Wheels[K_].StaticLoad) : X); };
				if (bBoth) { SpringN[Ia] = Cap(Ia, 0.5 * F + Bump(Ia)); SpringN[Ib] = Cap(Ib, 0.5 * F + Bump(Ib)); continue; }
				SpringN[IHi] = Cap(IHi, F + Bump(IHi));
				SpringN[ILo] = 0.0;
				Wheel& Lo = Wheels[ILo];
				if (Lo.bContact) { Lo.bContact = false; Lo.bAnchor = false; --Grounded; NormalSum -= Lo.Normal; }
				Lo.Compression = std::max(0.0, Cm - Dm);         // the hanging wheel at the end of the beam
			}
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
		LatAccelNow = std::fabs(Speed * Dot(Wv, GroundUp));
		double LoadSum = 0.0;
		for (int32_t i = 0; i < NW; ++i) { Wheels[i].NormalToBody = SpringN[i]; Wheels[i].Load = bHop ? (Wheels[i].bContact ? Wheels[i].TyreLoad : 0.0) : SpringN[i]; LoadSum += Wheels[i].Load; }       // wheel hop: the tyre load is what the ground feels, the spring force what the body feels
		// the load along the road at this step (rolling + gravity; no smoothing): the pull-away gear is picked from it at a standstill
		LaunchResist = S.RollingResistance * LoadSum + Dot(V3(0, 0, G), Along) * Mass;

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
			// the driver's clutch (the player's manual gearbox): a gear changes only with the pedal past the bite (else the gears clash: refused, counted for the sound); the synchroniser then
			// takes Clutch::SyncS and the engine is the driver's meanwhile. Reverse has no synchroniser: asked for while the truck rolls, it clashes
			const bool bPedalClutch = !In.bAutomatic && In.bClutchPedal;
			// Manual's automated clutch shifts like the automatic's AMT (the head: 0.3-0.5 s, rev-matched); ShiftTime is left for a stop's neutral and reverse
			const double ManualGap = bPedalClutch ? Clutch::SyncS : AutoGap();
			if (bPedalClutch && In.ShiftRequest != 0 && ShiftTimer <= 0.0 && In.Clutch < Clutch::FreeFrom) ++GrindCount;
			else if (In.ShiftRequest > 0 && ShiftTimer <= 0.0)
			{
				if (Gear < 0) { if (std::fabs(Speed) < 1.0) BeginShift(0, Speed, bPedalClutch ? ManualGap : S.ShiftTime); }
				else if (Gear < NumGears) BeginShift(Gear + 1, Speed, ManualGap);
			}
			else if (In.ShiftRequest < 0 && ShiftTimer <= 0.0)
			{
				// a downshift that would drive the engine past its redline is refused (an automated box ignores the request; the pawn plays the grinding). The driver's synchroniser lets it in: the
				// clutch let out then drives the engine past its redline (Clutch::DamageFraction)
				if (!bPedalClutch && Gear > 1 && std::fabs(Speed) / std::max(0.1, S.DriveRadius) * std::fabs(Ratio(Gear - 1)) / RpmToRad > 1.02 * S.RedlineRpm) {}
				else if (Gear > 0) BeginShift(Gear - 1, Speed, ManualGap);
				else if (Gear == 0 && std::fabs(Speed) < 1.0) BeginShift(-1, Speed, bPedalClutch ? ManualGap : S.ShiftTime);
				else if (Gear == 0 && bPedalClutch) ++GrindCount;
			}
			// the H-shifter (PureReal): the lever's gate. Out to neutral goes at once (pulling out of gear needs no synchroniser); into a gear needs the clutch, reverse a walking pace; a new gate
			// replaces a synchronisation still running (the lever passes neutral on its way)
			if (bPedalClutch && In.GearRequest != INT32_MIN)
			{
				const int32_t To = std::clamp(In.GearRequest, -1, NumGears);
				if (To == 0) { if (Gear != 0) { Gear = 0; ShiftTimer = 0.0; SinceShift = 0.0; } }
				else if (To != Gear)
				{
					if (In.Clutch < Clutch::FreeFrom || (To < 0 && std::fabs(Speed) >= 1.0)) ++GrindCount;
					else BeginShift(To, Speed, Clutch::SyncS);
				}
			}

			// the two-speed transfer box (KrAZ-250: high 1.23, low 2.28): it changes at a stop or a walking pace (TransferRange::ShiftMaxMs), the clutch open for a second. The driver's request (the
			// producer's key G toggles, the pad sets high or low) is taken there and refused above it (not kept for later: the HUD says STOP TO CHANGE RANGE); a request during the change is
			// ignored. With the automatic the box goes to low range by itself, at a standstill, for a start the high range cannot pull (first gear high at the bite with half the boost against the
			// load and 0.5 m/s2, the rule of LaunchGear) and back to high when first high pulls with a fifth to spare, unless the driver asked for low; a driver who asks for high at a stop keeps
			// the automatic out of it until the truck has moved off. The HUD says when the automatic chose it (VehicleOut::bLowRangeAuto)
			RangeRefusedT = std::max(0.0, RangeRefusedT - Dt);
			if (S.TransferLow > 0.0 && In.RangeRequest != TransferRange::None)
			{
				if (std::fabs(Speed) >= TransferRange::ShiftMaxMs) RangeRefusedT = TransferRange::RefusedHoldS;
				else if (ShiftTimer <= 0.0)
				{
					const bool bWant = In.RangeRequest == TransferRange::Toggle ? !bLowIn : In.RangeRequest == TransferRange::Low;
					bLowSel = bWant;
					bAutoHeld = !bWant;
					if (bWant != bLowIn) { bLowIn = bWant; ShiftTimer = std::max(ShiftTimer, 1.0); SinceShift = 0.0; }
					bLowAuto = false;
				}
			}
			if (std::fabs(Speed) > 1.0) bAutoHeld = false;
			if (S.TransferLow > 0.0 && In.bAutomatic && !bLowSel && !bAutoHeld && Gear >= 0 && std::fabs(Speed) < 0.15 && ShiftTimer <= 0.0)
			{
				const double KHigh = S.GearRatios[0] * S.TransferHigh * S.FinalDrive;
				double WheelI = 0.0;
				for (const Wheel& W : Wheels) WheelI += W.Inertia;
				const double Kr = KHigh / std::max(0.1, S.DriveRadius);
				const double MassEffHigh = Mass + EngineInertia * Kr * Kr * S.DrivetrainEfficiency + WheelI / std::max(0.01, S.DriveRadius * S.DriveRadius);
				const double PullHigh = MaxTorque(S.ClutchEngageRpm + 250.0) * (S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, 0.5) : 1.0) * AltitudePowerNow * KHigh * S.DrivetrainEfficiency / S.DriveRadius;
				const double Need = std::max(0.0, LaunchResist) + 0.5 * MassEffHigh;
				const bool bAuto = bLowAuto ? PullHigh < 1.2 * Need : PullHigh < Need;
				if (bAuto != bLowIn) { bLowIn = bAuto; ShiftTimer = std::max(ShiftTimer, 1.0); SinceShift = 0.0; }
				bLowAuto = bLowIn && bAuto;
			}
			Out.bLowRange = bLowIn; Out.bLowRangeAuto = bLowAuto; Out.bRangeRefused = RangeRefusedT > 0.0;

			// automatic: the pedals of the game's keys. S brakes; at a standstill a SECOND press of S (released at the stop and pressed again, held 0.4 s) selects reverse and the pedals swap (S drives back,
			// W brakes); in reverse a press of W that begins at the standstill selects the forward gear. A pedal held into the stop, or from rest, only brakes (the producer's keys: "from rest on a slope
			// the truck must stay"; the old rule "the brake held 0.4 s at a stop selects reverse" turned a held brake into a full reverse pedal, the editor drive reversed at 8 km/h with the brake down)
			if (In.bAutomatic)
			{
				const bool bStopped = std::fabs(Speed) < 0.4;
				const int32_t Start = LaunchGear(LaunchResist, Mass);
				const double DirPedal = Gear < 0 ? Accel : BrakePedal, OtherPedal = Gear < 0 ? BrakePedal : Accel;
				if (!bStopped) { bDirPedalDown = DirPedal > 0.05; StopPresses = bDirPedalDown ? 1 : 0; bDirPressAtStop = false; }
				else if (!bDirPedalDown && DirPedal > 0.5) { bDirPedalDown = true; ++StopPresses; bDirPressAtStop = true; }
				else if (bDirPedalDown && DirPedal < 0.05) { bDirPedalDown = false; bDirPressAtStop = false; }
				const bool bAsk = bStopped && bDirPedalDown && DirPedal > 0.5 && OtherPedal < 0.05 && (Gear > 0 ? StopPresses >= 2 : bDirPressAtStop);
				if (Gear > 0)
				{
					StopTimer = bAsk ? StopTimer + Dt : 0.0;
					if (StopTimer > 0.4) { BeginShift(-1, Speed, S.ShiftTime); StopTimer = 0.0; StopPresses = 0; bDirPedalDown = false; bDirPressAtStop = false; }
					// standing or creeping: the box puts in the pull-away gear for the load and the slope at once (the clutch is open), not one gear at a time. With the pedal down only when the gear
					// is well above it (the editor drives stood at 0 km/h in 5th with the pedal flat; one gear tall is still a start, a slipping clutch steps it down)
					else if (std::fabs(Speed) < 0.8 && ShiftTimer <= 0.0 && SinceShift > 0.5 && (Accel < 0.05 ? Gear != Start : Gear > Start + 1)) BeginShift(Start, Speed, 0.3);
				}
				else if (Gear < 0)
				{
					StopTimer = bAsk ? StopTimer + Dt : 0.0;
					if (StopTimer > 0.15) { BeginShift(Start, Speed, S.ShiftTime); StopTimer = 0.0; StopPresses = 0; bDirPedalDown = false; bDirPressAtStop = false; }
					std::swap(Accel, BrakePedal);
				}
				else if (Accel > 0.5) BeginShift(Start, Speed, S.ShiftTime);
			}

			if (ShiftTimer > 0.0) ShiftTimer -= Dt;
			SinceShift += Dt;
			GradeHoldT = std::max(0.0, GradeHoldT - Dt); KickT = std::max(0.0, KickT - Dt);
			const bool bShifting = ShiftTimer > 0.0;
			const double Kmh = std::fabs(Speed) * 3.6;
			const double Limit = Gear < 0 ? 12.0 : S.GovernorKmh;
			Fuel = Accel * Clamp((Limit + 1.5 - Kmh) / 2.5, 0.0, 1.0);
			// the launch and creep control of the automated clutch: at walking pace the brake pedal wins, the clutch does not close against a service brake held down (the torque request falls to nothing
			// between 20 % and 50 % of the pedal). There is no legal brake-override rule for heavy trucks (Docs/Research/TRUCK_PHYSICS_REFERENCE.md): above walking pace the brakes, sized for the laden truck, have
			// to win on their own. Two-foot hill starts are the hill-start hold's job
			if (BrakePedal > 0.2 && !bPedalClutch) Fuel *= 1.0 - Clamp01((BrakePedal - 0.2) / 0.3) * (1.0 - SmoothStep01(2.0, 3.0, std::fabs(Speed)));
			if (S.bSlipDriveline && S.bTractionControl)
			{
				// ASR: wheels that spin past the peak of the tyre curve are at the (lower) sliding force and the engine keeps them there; the engine's share is trimmed until the slip sits just past the
				// peak. The slip is measured against the slip of the peak at this speed (the peak slip ratio x the speed, never under the slip floor of the tyre): at a standstill the peak is at a rim
				// speed of 0.11 m/s, at 10 m/s at 1.1 m/s. The share is an integral of the slip error (cut by up to 4 a second, back by up to 1): the old proportional window in m/s (from 0.3 + 0.25 x
				// the speed, 1.8 m/s wide) settled with the wheels at 1.5 m/s at a standstill, the sliding force, and the empty truck stood on grades where its tyres could carry 1.4 x the load
				// (the editor drive of 2026-10-26 on 27 %; Test_StopStart.cpp); a narrow proportional window sawed the throttle down to its floor
				const double PeakSlipSpeed = Tyre.PeakSlipLong * std::max(std::fabs(Speed), S.TyreSlipFloor);
				const double E = std::max(DrivenSlipMean, 0.5 * DrivenSlipFree) / std::max(1e-3, PeakSlipSpeed) - S.TcSlipTarget;
				TcInteg = Clamp(TcInteg + Dt * (E > 0.0 ? -2.0 * std::min(E, 2.0) : std::min(-E, 1.0)), S.TcMinFuel, 1.0);
				// and a proportional cut on the excess (a wheel past the peak runs away by itself: the integral alone cycled the drive by +-20 % about the need on 50 %)
				TcScale = Clamp(TcInteg - 0.1 * std::max(0.0, E), S.TcMinFuel, 1.0);
				Fuel *= TcScale;
			}
			else TcScale = TcInteg = 1.0;
			Fuel *= 1.0 - RscCut;                                      // roll stability control: the engine is cut
			Fuel *= 1.0 - Clamp01(EscOver + 0.6 * EscUnder);              // yaw stability control: the engine is cut
			if (EngineRpm > S.RedlineRpm || (bShifting && !bPedalClutch) || (S.bSlipDriveline && !In.bIgnition)) Fuel = 0.0;       // the driver's own shift keeps the throttle
			if (Gear < 0 && EngineRpm > S.RedlineRpm + 50.0) BrakePedal = std::max(BrakePedal, Clamp((EngineRpm - S.RedlineRpm - 50.0) / 400.0, 0.0, 1.0));

			const double Rat = Ratio(Gear);
			const double WheelRpm = Speed / (TwoPi * S.DriveRadius) * 60.0;
			const double DrivenRpm = WheelRpm * Rat;
			// the clutch pedal of the manual gearbox down: not in gear, the fuel is NOT cut (the engine revs free). The automated clutch opens at the pedal's free point; the driver's carries the
			// share of its torque the pedal gives (Clutch::Engagement): open only past the bite
			const double PedalShare = Clutch::Engagement(In.Clutch);
			const bool bClutchOpen = !In.bAutomatic && (bPedalClutch ? PedalShare <= 0.0 : In.Clutch >= Clutch::FreeFrom);
			const bool bInGear = Gear != 0 && !bShifting && !bClutchOpen;
			if (S.bSlipDriveline) EngineRpm = std::max(0.0, EngineOmega) / RpmToRad;
			if (S.bSlipDriveline)
			{
				// the engine's life: it runs once it has caught on the ignition; with the driver's clutch a lugged engine under Clutch::StallRpm stalls and stays dead (no fuel, no governor) until
				// the starter turns it or the key goes off. The automated clutch opens before that
				if (!In.bIgnition || In.bStarter) bStalled = false;
				if (!In.bIgnition) bEngineRunning = false;
				else if (!bStalled && !bEngineRunning && EngineRpm >= 0.9 * S.IdleRpm) bEngineRunning = true;
				if (bPedalClutch && bEngineRunning && !In.bStarter && EngineRpm < Clutch::StallRpm(S.IdleRpm)) { bEngineRunning = false; bStalled = true; ++StallCount; }
				if (bStalled) Fuel = 0.0;
				// over-speed: the wheels drive the engine past its redline (the fuel is already cut); the valves float over Clutch::DamageFraction of it
				const double DamageRpm = Clutch::DamageFraction * S.RedlineRpm;
				const double Excess = (EngineRpm - DamageRpm) / DamageRpm;
				if (Excess > 0.0) EngineDamage = std::min(1.0, EngineDamage + Dt * Clutch::DamageRate * Excess * Excess);
			}
			// legacy: the clutch slips while the wheels turn the box slower than the engage rpm; slip driveline: the engaged clutch has kept slipping (25 rad/s) for 0.4 s
			// (the slip while it closes after a shift, ClutchRamp < 1, is not a reason to shift back)
			if (S.bSlipDriveline) SlipTimer = (bInGear && ClutchRamp >= 1.0 && std::fabs(ClutchSlipRad) >= 25.0) ? SlipTimer + Dt : 0.0;
			const bool bSlipping = S.bSlipDriveline ? (bInGear && SlipTimer > 0.4) : (bInGear && DrivenRpm < S.ClutchEngageRpm);
			const bool bEngaged = bInGear && !bSlipping;

			const double BoostTarget = Clamp(Fuel * 1.2, 0.0, 1.0) * Clamp((EngineRpm - S.IdleRpm) / 500.0, 0.0, 1.0);
			// the turbo spools up over TurboLag; it runs down more slowly (the rotor keeps turning): through a 0.5 s shift gap about 40 % of the boost is lost, not all of it (research: 30-50 %, then the smoke
			// limiter caps the torque until the boost is back)
			if (!S.bTurbo) TurboBoost = 1.0;
			else if (BoostTarget > TurboBoost) TurboBoost = MoveToward(TurboBoost, BoostTarget, Dt / std::max(0.05, S.TurboLag));
			else TurboBoost += (BoostTarget - TurboBoost) * Clamp01(Dt / 1.0);
			// the pedal asks for a share of the full-load torque; the smoke limiter caps it at what the boost allows (a part-load request needs no boost: the old product of pedal and boost gave 14 %
			// of the torque at a 35 % pedal before the turbo had spooled, and a laden truck at part throttle did not pull away)
			const double FullT = MaxTorque(EngineRpm) * AltitudePower;
			const double Combustion = std::min(FullT * Fuel, FullT * (S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, TurboBoost) : 1.0));
			const double RpmNorm = Clamp((EngineRpm - S.IdleRpm) / (S.RedlineRpm - S.IdleRpm), 0.0, 1.0);
			// engine overspeed protection (a truck rolling down a grade in gear turns its engine faster than the fuel cut can hold): above the redline the losses of the engine climb with the square of the excess speed,
			// and the engine control calls the exhaust brake in at full level, so a laden truck in a low gear settles near the redline speed of that gear instead of running away
			const double OverRpm = Clamp((EngineRpm - S.RedlineRpm) / (0.25 * S.RedlineRpm), 0.0, 2.0);
			const bool bOverspeed = bEngaged && EngineRpm > S.RedlineRpm + 30.0;
			// (the steep over-speed loss is the automated box's guard; behind the driver's clutch an engine driven past its redline only has its friction and the exhaust brake: it over-revs)
			const double Friction = S.PeakTorqueNm * (S.FrictionTorqueFraction * (0.25 + 0.75 * RpmNorm) * (1.0 - Fuel) + (bPedalClutch ? 0.0 : 3.0 * OverRpm * OverRpm));
			// while the ABS regulates a wheel the brake system switches the exhaust brake and the retarder off (they brake only the drive wheels and lock them on ice)
			const int32_t EBLevel = (S.bABS && AbsTimer > 0.0 && !bOverspeed) ? 0 : bOverspeed ? S.EngineBrakeLevels : (In.bAutoEngineBrake && BrakePedal > 0.1) ? S.EngineBrakeLevels : std::clamp(In.EngineBrakeLevel, 0, S.EngineBrakeLevels);
			bEngineBrake = bOverspeed || (EBLevel > 0 && bEngaged && Fuel < 0.05 && EngineRpm > S.IdleRpm + 150.0);
			const double Exhaust = bEngineBrake ? S.PeakTorqueNm * S.ExhaustBrakeTorqueFraction * EBLevel / std::max(1, S.EngineBrakeLevels) * Clamp(EngineRpm / S.RatedRpm, 0.0, 1.0) : 0.0;

			if (S.bSlipDriveline)
			{
				// the engine is a state with inertia (EngineOmega): its net torque goes into the implicit solve with the clutch, the differentials and the wheels (StepSlipWheels)
				// behind the driver's clutch the losses of a dead engine turned slowly (or backwards, by the wheels) act against its turning, not as a fixed torque that would spin it backwards
				const double DragSign = bPedalClutch ? std::tanh(EngineOmega / 2.0) : 1.0;
				double Te = Combustion - (Friction + Exhaust) * DragSign;
				const bool bFuelOn = In.bIgnition && !bStalled;
				if (bFuelOn && EngineRpm < S.IdleRpm + 30.0)        // idle governor: holds the idle against the friction and lifts a lugging engine
				{
					double Gov = Friction * Clamp((S.IdleRpm + 30.0 - EngineRpm) / 30.0, 0.0, 1.0) + Clamp((S.IdleRpm - EngineRpm) / 50.0, 0.0, 1.0) * 0.6 * S.PeakTorqueNm;
					// the governor's fuel stops at the full-load stop: a lugged engine behind the driver's clutch has no more than its full torque at that speed without the boost it has not built
					// (the automated clutch opens long before. shortcut: the automated path keeps the old unlimited lift; upgrade if an automated drive ever lugs the engine under idle)
					if (bPedalClutch) Gov = std::min(Gov, std::max(0.0, FullT * (S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, TurboBoost) : 1.0) - Combustion));
					Te += Gov;
				}
				if (!bFuelOn) Te -= 0.2 * S.PeakTorqueNm * Clamp(EngineRpm / S.IdleRpm, 0.0, 1.0) * DragSign;          // an engine without fuel pumps air through its cylinders: it stops in a few seconds
				// the starter turns a stopped engine up to about half the idle, from where the idle governor takes it (the catch); a stalled engine needs the starter again
				if (((bFuelOn && !(bPedalClutch && bEngineRunning)) || In.bStarter) && EngineRpm < S.IdleRpm * 0.55) Te += 0.45 * S.PeakTorqueNm;
				if (bShifting && Gear != 0 && !bPedalClutch && In.bIgnition)       // a switched-off engine cannot rev to match
				{
					// rev matching: while the clutch is open the engine control brings the engine to the speed the new gear needs, so that the clutch closes without a long slip
					double Wp = 0.0;
					int32_t ND = 0;
					for (const Wheel& W : Wheels) if (S.Axles[W.Axle].bDriven) { Wp += W.Omega; ++ND; }
					Wp = ND ? Wp / ND : 0.0;
					const double Target = std::max(S.IdleRpm * RpmToRad, Rat * Wp);      // signed: a box the wheels turn against the gear (rolling back in a forward gear) leaves the engine at idle (it was revved to the size of that speed: 1.3 x the redline, found by Test_GearboxBreak)
					Te = Clamp(EngineInertia / 0.15 * (Target - EngineOmega), -0.6 * S.PeakTorqueNm, 0.6 * S.PeakTorqueNm);
				}
				Eng.Te = Te; Eng.Ratio = Rat; Eng.bInGear = bInGear; Eng.Fuel = Fuel; Eng.LaunchFuel = Fuel / std::max(1e-3, TcScale); Eng.LaunchShare = TcScale;
				Eng.DriverClutch = bPedalClutch ? PedalShare * Clutch::FrictionShare(ClutchTemp, ClutchWear) : -1.0;
				Eng.bMayTurnBack = bPedalClutch && !bEngineRunning;
				ClutchRamp = (bShifting || bClutchOpen) ? 0.0 : std::min(1.0, ClutchRamp + Dt / 0.35);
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
			// the running resistance as an automated box estimates it: the drive force less what accelerated the truck and its wheels, filtered over a second. It sees what the model of the resistance
			// leaves out (the scrub of a full-lock hairpin, mud, a dragging brake): a box that trusted the model went up a gear in a hairpin and had to come down again. Not updated while the clutch
			// slips, a shift runs or the brakes are on (then it drifts back to the model)
			const double AccelNow = (Speed - SpeedForEst) / Dt;
			SpeedForEst = Speed;
			AccelFilt = Lerp(AccelFilt, AccelNow, Clamp01(Dt / 0.3));
			if (S.bSlipDriveline && bInGear && std::fabs(ClutchSlipRad) < 10.0 && BrakePedal < 0.05 && Grounded * 2 >= NW)
			{
				double WheelI = 0.0;
				for (const Wheel& Wi : Wheels) WheelI += Wi.Inertia;
				ResistEst = Lerp(ResistEst, LastDriveN - (Mass + WheelI / std::max(0.01, S.DriveRadius * S.DriveRadius)) * AccelNow, Clamp01(Dt / 1.0));
			}
			else ResistEst = Lerp(ResistEst, ResistSmooth, Clamp01(Dt / 2.0));
			if (In.bAutomatic && Gear > 0 && !bShifting) AutoShift(Accel, S.bSlipDriveline ? EngineRpm : (bEngaged ? DrivenRpm : 0.0), bEngaged, std::max(ResistSmooth, ResistEst), Mass, Speed, BrakePedal);
		}

		// ---------------------------------------------------------------- hill-start assist
		// the hill-start aid of a real truck: standing on a grade on the service or the parking brake arms it; when the driver lets go of the brake it keeps the brake on (just the force the drive still
		// misses) until the drive carries the load, at most 3 s (then the truck rolls, as a real one does); it lets go at once when the driver brakes again or
		// when gravity pulls the truck the way the gear goes. The drive force is the LAST step's: the slip driveline solves this step's after the brakes (the old hold read 0 here and let go only at
		// 1 m/s or after 4 s, fighting a drive that already carried the load). The direction follows the gear (the automatic's reverse swaps the pedals: Accel / BrakePedal are the swapped ones)
		if (S.bHillStartAssist && S.bHasEngine)
		{
			const double Dir = Gear < 0 ? -1.0 : 1.0;
			const double Load = Dir * LaunchResist;                        // this step's gravity + rolling (the smoothed resistance lags 0.5 s behind a stop)
			const double DriveNow = Dir * (S.bSlipDriveline ? LastDriveN : DriveN);
			const bool bStill = std::fabs(Speed) < 0.3;
			const bool bOnGrade = std::fabs(LaunchResist) > 0.04 * Mass * G;
			const bool bDriverBrakes = BrakePedal > 0.05 || In.bParkingBrake;
			if (bStill && bOnGrade && bDriverBrakes && Gear != 0) bHillArmed = true;
			if (std::fabs(Speed) > 1.0 || Gear == 0) { bHillArmed = false; bHillHold = false; }
			if (bHillArmed && !bHillHold && !bDriverBrakes && bStill) { bHillHold = true; bHillArmed = false; HillHoldT = 0.0; }
			// a shift on a grade through which the truck would come to a stand or roll back anyway (it stands, rolls back slowly, or the load takes its speed within the rest of the gap: the pull-away gear
			// going in, a start stepped down, first gear after a roll-back): the clutch is open, the brake system keeps the truck where it is (the box and the brakes work together; without it a start
			// stepped down on 44 % rolled back 2.8 m/s through the 0.5 s gap, and first gear put in at -0.5 m/s on a 30 % ramp let the truck roll back 3.8 m: Test_StopStart.cpp)
			const double VDir = Dir * Speed;
			if (ShiftTimer > 0.0 && bOnGrade && Gear != 0 && Load > 0.0 && !bDriverBrakes && !bHillHold && VDir > -1.0 && VDir < 0.3 + Load / std::max(1.0, Mass) * ShiftTimer) { bHillHold = true; bHillArmed = false; HillHoldT = 0.0; }
			if (bHillHold)
			{
				HillHoldT += Dt;
				const bool bGo = Accel > 0.05;
				if (bDriverBrakes || (bGo && (Load <= 0.0 || DriveNow > 1.05 * Load)) || HillHoldT > 3.0) bHillHold = false;          // real hill-start aids hold up to about 3 s (Volvo, Eaton)
				else
				{
					const double Cap = std::max(1.0, S.MaxBrakeDecelG * G * BrakeMass);
					BrakePedal = std::max(BrakePedal, Clamp((1.05 * std::fabs(Load) - std::max(0.0, DriveNow)) / Cap + 0.05, 0.0, 0.8));
					if (HillHoldT <= 1.5 * Dt) BrakeApplied = std::max(BrakeApplied, BrakePedal);        // the hold valve keeps the pressure that is there; from the parking brake the spring chambers hand over to it
				}
			}
		}

		// ---------------------------------------------------------------- brakes: air lag, load-shared service, parking
		// the air fills and empties the chambers as a first-order lag (an orifice flow: fast at first, easing into the pressure; the old straight ramp reached the full pressure in BrakeApplyTime).
		// Apply: tau = 0.55 x BrakeApplyTime (0.25 s for 0.45): 60 % in 0.23 s (FMVSS 121 S5.3.3: 60 psi of 100 within 0.45 s), 75 % in 0.34 s (UN R13: within 0.6 s), 90 % in 0.57 s. Release: tau
		// 0.15 s, 95 psi down to 5 psi in 0.44 s (FMVSS 121 S5.3.4: within 0.55 s). The 0.55 and 0.15 are design values inside those limits: Test_BrakeFeel.cpp
		const double AirTau = BrakePedal > BrakeApplied ? 0.55 * std::max(0.02, S.BrakeApplyTime) : 0.15;
		BrakeApplied += (BrakePedal - BrakeApplied) * (1.0 - std::exp(-Dt / AirTau));
		Out.BrakeDemand = Clamp01(BrakePedal);
		// air tank: the compressor fills it while the engine runs, every application drains it; a low tank weakens the brakes
		{
			if (S.bHasEngine) AirBar += S.AirCompressorBarPerSec * Clamp01((EngineRpm - 0.5 * S.IdleRpm) / (0.5 * S.IdleRpm)) * (0.6 + 0.8 * Clamp01((EngineRpm - S.IdleRpm) / std::max(1.0, S.RatedRpm - S.IdleRpm))) * Dt;       // the compressor is driven by the engine: a stopped engine pumps nothing
			else AirBar += S.AirCompressorBarPerSec * Dt;       // a trailer's tank is fed by the tractor's supply line. shortcut: as if the tractor's engine ran; upgrade when the trailer joint is in play (the tractor's tank feeds it)
			const double Applied = BrakePedal - LastPedalForAir;
			if (Applied > 0.002) AirBar -= Applied * S.AirPerApplication;
			AirBar = Clamp(AirBar, 0.0, S.AirMaxBar);
			LastPedalForAir = BrakePedal;
		}
		const double AirFactor = AirBar >= S.AirWeakBar ? 1.0 : 0.25 + 0.75 * (AirBar / std::max(0.1, S.AirWeakBar));
		const double ServiceTotal = BrakeApplied * S.MaxBrakeDecelG * G * BrakeMass * AirFactor;
		// the spring brakes are held off by the air: when the tank runs low they come on by themselves (US FMCSA: between about 45 and 20 psi, 3.1 to 1.4 bar). A brake pumped at a standstill emptied the tank,
		// the service brake fell to a quarter and the truck rolled 4.9 m down 12 % (StopStart_Break)
		// The force is fixed by the spring chambers, sized like the service brake for the laden truck (BrakeRefMass): an empty truck parks where its tyres are the limit (it was 0.3 g of the mass)
		const double SpringOn = In.bParkingBrake ? 1.0 : 1.0 - SmoothStep01(1.4, 3.1, AirBar);
		const double ParkingTotal = SpringOn * S.ParkingBrakeG * G * std::max(Mass, S.BrakeRefMass);
		Out.SpringBrakeShare = SpringOn; Out.bSpringBrakeOn = SpringOn > 0.5; Out.bParkingBrake = In.bParkingBrake;
		double ParkLoad = 0.0;
		int32_t NDrivenGrounded = 0;
		for (int32_t i = 0; i < NW; ++i)
		{
			if (!Wheels[i].bContact) continue;
			if (S.Axles[Wheels[i].Axle].bParkingBrake) ParkLoad += Wheels[i].Load;
			if (S.Axles[Wheels[i].Axle].bDriven) ++NDrivenGrounded;
		}

		// ---------------------------------------------------------------- differential locks: an air cylinder pushes a dog clutch in. It takes LockEngageTime, goes in only while the two sides it couples turn
		// within LockSyncRadS of each other (a wheel that spins away has to slow down first: the traction control or the driver's foot), and drops out above LockMaxSpeed (a lock at speed pushes the
		// truck straight on in a bend); the driver's request (In.bDiffLock / bInterAxleLock) is the switch
		{
			auto Sync = [&](bool bCross)
			{
				double Worst = 0.0;
				std::vector<double> AxleMean;
				for (size_t A = 0; A < S.Axles.size(); ++A)
				{
					if (!S.Axles[A].bDriven) continue;
					const double L = Wheels[2 * A].Omega, R_ = Wheels[2 * A + 1].Omega;
					Worst = std::max(Worst, std::fabs(L - R_));
					AxleMean.push_back(0.5 * (L + R_));
				}
				if (!bCross) { Worst = 0.0; for (size_t K = 1; K < AxleMean.size(); ++K) Worst = std::max(Worst, std::fabs(AxleMean[K] - AxleMean[0])); }
				return Worst < S.LockSyncRadS;
			};
			auto Lock = [&](bool bAsked, bool& bIn, double& Fill, bool bCross)
			{
				if (!bAsked || std::fabs(Speed) > S.LockMaxSpeed) { bIn = false; Fill = 0.0; return; }
				if (bIn) return;
				Fill += Dt;
				if (Fill >= S.LockEngageTime && Sync(bCross)) bIn = true;
			};
			Lock(In.bDiffLock, bCrossLockIn, CrossLockFill, true);
			Lock(In.bInterAxleLock, bInterLockIn, InterLockFill, false);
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
			Pa.MuN = GripAtLoad(S.TyreGrip * Wh.Mu, S.LoadSensitivity, Wh.Load, Pa.N0) * Wh.Load;              // across the wheel
			Pa.MuNx = GripAtLoad(S.TyreGrip * Wh.Mu, S.LoadSensitivityLong, Wh.Load, Pa.N0) * Wh.Load;         // along it: a truck tyre loses grip along faster with the load
			const double Eff = S.bSlipDriveline ? AxleEff[Wh.Axle] : 1.0;           // a hot drum brakes less (fade)
			BrakeForce[i] = (LoadSum > 0.0 ? ServiceTotal * Eff * Wh.Load / LoadSum : 0.0) + ((A.bParkingBrake && ParkLoad > 0.0) ? ParkingTotal * Wh.Load / ParkLoad : 0.0);
			// the yaw control brakes single wheels, never beyond what the tyre holds
			if (EscOver > 0.0 && A.bSteered && Wh.Side == -EscYawDir) BrakeForce[i] = std::max(BrakeForce[i], std::min(0.95 * Pa.MuNx, EscOver * 0.9 * Pa.MuNx));
			if (EscUnder > 0.0 && !A.bSteered && Wh.Side == EscTurnDir) BrakeForce[i] = std::max(BrakeForce[i], std::min(0.95 * Pa.MuNx, EscUnder * 0.6 * Pa.MuNx));
		}

		if (S.bSlipDriveline)
		{
			ForceTorque Acc;
			double DriveForce = 0.0;
			RetarderLevelNow = S.RetarderMaxNm > 0.0 && !(S.bABS && AbsTimer > 0.0) ? std::max(Clamp01(In.RetarderLevel), (In.bAutoEngineBrake && BrakePedal > 0.1) ? 1.0 : 0.0) : 0.0;       // the retarder lever, and with the pedal the retarder comes in by itself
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

		// brake heat: the work of the service brakes goes into the brakes of the axle, the airflow takes it away (per axle). The model of the FHWA Grade Severity Rating System (Myers et al.,
		// FHWA-RD-79-116, 1980, p. 44, measured on a 3-S2 with thermocouples in the linings): the cooling rate K1 = 1.23 + 0.0256 V(mph) per hour, so it grows as 1 + v / 21.5 m/s (BrakeCooling is
		// its value at a standstill); the temperature is the lining's (the fade limits are lining temperatures). The old Unity model cooled 6-18 x faster with a third of the heat capacity
		if (S.bSlipDriveline)
		{
			std::vector<double> Power(S.Axles.size(), 0.0);
			for (int32_t i = 0; i < NW; ++i) Power[Wheels[i].Axle] += (BrakeForce[i] * (LoadSum > 0.0 ? 1.0 : 0.0)) * std::fabs(Patches[i].VLong);
			const double CapJ = S.BrakeThermalMassKJ * 1000.0 / std::max<size_t>(1, S.Axles.size());
			const double Airflow = 1.0 + std::fabs(Speed) / 21.5;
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
		// after a reset or a teleport the velocity of the step before is not known: no acceleration (it was v / dt, 2000 m/s2 for a throw at 60 km/h)
		const V3 AccelW = bLastVelValid ? (V - LastVel) / Dt : V3();
		// the cab's acceleration smoothed on every step, 8 per second (Unity's TruckCameraRig.FixedUpdate): the game reads it once a frame, and the raw value of one step would alias the chatter of the
		// tyres and springs into the sway and the head (D-SMOOTH1, Test_SmoothMotion.cpp)
		AccelSmoothLocal = AccelSmoothLocal + (R.Unrotate(AccelW) - AccelSmoothLocal) * (1.0 - std::exp(-8.0 * Dt));
		LastVel = V;
		bLastVelValid = true;
		Out.Wheels.resize(NW);
		for (int32_t i = 0; i < NW; ++i)
		{
			const Wheel& Wh = Wheels[i];
			WheelOut& O = Out.Wheels[i];
			O.bContact = Wh.bContact; O.Compression = Wh.Compression; O.SteerRad = Wh.SteerRad; O.SpinAngle = Wh.SpinAngle;
			O.Load = Wh.Load; O.SlipAngle = Wh.SlipAngle; O.bLocked = Wh.bLocked; O.bSpinning = Wh.bSpinning;
			O.Surface = Wh.bContact ? Wh.Surface : -1;
		}
		Out.SpeedMs = Speed;
		Out.EngineRpm = EngineRpm;
		Out.Gear = Gear;
		Out.bShifting = ShiftTimer > 0.0;
		LastDriveN = DriveN;
		Out.DriveN = DriveN;
		Out.BrakeN = BrakeOut;
		Out.ResistN = ResistSmooth;
		Out.GradePct = GradePct;
		Out.BrakeApplied = BrakeApplied;
		Out.bWheelspin = bAnySpin;
		Out.bLocked = bAnyLock;
		Out.bEngineBrake = bEngineBrake;
		Out.bGradeHold = GradeHoldT > 0.0 && In.bAutomatic; Out.bKickdown = KickT > 0.0 && In.bAutomatic;
		Out.GroundedWheels = Grounded;
		Out.MassKg = Mass;
		Out.SimTime = SimTime;
		Out.LastDt = Dt;
		Out.Steps = Steps;
		Out.AngVelLocal = R.Unrotate(Wv);
		Out.AccelLocal = R.Unrotate(AccelW);
		Out.AccelLocalSmooth = AccelSmoothLocal;
		Out.ClutchSlipRpm = ClutchSlipRad / RpmToRad;
		Out.TractionControl = TcScale;
		Out.StabilityIntervention = std::max({ RscCut, EscOver, EscUnder }); Out.EscOver = EscOver; Out.EscUnder = EscUnder;
		Out.SelfAligningNm = SelfAlignNm;
		Out.DrivenSlip = DrivenSlipMean;
		Out.bHillHold = bHillHold;
		Out.bDiffLockIn = bCrossLockIn; Out.bInterAxleLockIn = bInterLockIn;
		Out.AirBar = AirBar;
		Out.BrakeTempMax = *std::max_element(AxleTemp.begin(), AxleTemp.end());
		Out.BrakeEffectiveness = *std::min_element(AxleEff.begin(), AxleEff.end());
		if (S.bSlipDriveline) Out.EngineRpm = std::max(0.0, EngineOmega) / RpmToRad;
		Out.bEngineRunning = bEngineRunning; Out.bStalled = bStalled; Out.StallCount = StallCount; Out.GrindCount = GrindCount;
		Out.bOverRev = Out.EngineRpm > S.RedlineRpm + Clutch::OverRevMarginRpm; Out.EngineDamage = EngineDamage;
		Out.ClutchTempC = ClutchTemp; Out.bClutchSmoke = ClutchTemp > Clutch::SmokeC; Out.ClutchWear = ClutchWear; Out.ClutchSlipKW = ClutchSlipW / 1000.0;

		Result.Force = ForceSum;
		Result.Torque = TorqueSum;
		return Result;
	}
}
