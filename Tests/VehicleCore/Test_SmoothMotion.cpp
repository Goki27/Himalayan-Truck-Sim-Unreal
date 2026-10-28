// D-SMOOTH1 (the head, 2026-10-28 18:40; the producer: "in Unity the driving was so smooth: the interior/cockpit driving view, everything, no issues"). The game reads the vehicle's output once a
// frame while the physics takes two or three steps of 1/120 s per frame (Chaos substepping, Config/DefaultEngine.ini). The cab sway and the driver's head (HtsTruckPawn::UpdateFeel) follow the body's
// acceleration. The acceleration of one step carries the chatter of the tyres and the springs (10-25 Hz on a rough road); one sample a frame folds it into a slow random wobble of the picture
// (aliasing). Unity's camera rig smoothed the acceleration on every physics step (TruckCameraRig.FixedUpdate, 8 per second: "differencing it per rendered frame ... read as jitter", 2026-10-17);
// VehicleOut::AccelLocalSmooth does the same here. Every feel number of Unity against ours: Docs/DRIVING_FEEL_UNITY_VS_UE.md.
#include "HtsTest.h"
#include "Harness.h"
#include "RoughRoad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace HtsVeh;

namespace
{
	double SmP95(std::vector<double> V)
	{
		if (V.empty()) return 0.0;
		std::sort(V.begin(), V.end());
		return V[static_cast<size_t>(0.95 * static_cast<double>(V.size() - 1))];
	}

	double SmMean(const std::vector<double>& V)
	{
		double S = 0.0;
		for (const double X : V) S += X;
		return V.empty() ? 0.0 : S / static_cast<double>(V.size());
	}

	std::vector<double> SmFrameChange(const std::vector<double>& A)
	{
		std::vector<double> D;
		for (size_t I = 1; I < A.size(); ++I) D.push_back(std::fabs(A[I] - A[I - 1]));
		return D;
	}

	void SmBand(const char* What, double Value, double Lo, double Hi)
	{
		const bool bOk = std::isfinite(Value) && Value >= Lo && Value <= Hi;
		std::printf("    %-96s %9.4f  [%g .. %g] %s\n", What, Value, Lo, Hi, bOk ? "ok" : "OUT");
		HTS_CHECK_MSG(bOk, What);
	}

	struct SmFrames { std::vector<double> RawLong, RawLat, SmoothLong, SmoothLat; };

	/** The laden Tahr thrown at Kmh and held there on the ground, read once a frame of 2 or 3 steps (a game at 40-60 frames a second), the way the pawn reads it; the first 2 s settle. */
	SmFrames SmDriveAndRead(const Terrain& G, double Kmh, double Seconds)
	{
		Rig R;
		InitGameTahr(R, G, TahrCargoT);
		R.In.bParkingBrake = false;
		R.In.bAutomatic = true;
		R.B.V = R.B.R.Fwd * (Kmh / 3.6);
		R.Veh->OnTeleport(Kmh / 3.6);
		SmFrames F;
		static constexpr int Pattern[5] = { 2, 3, 2, 2, 3 };
		for (int K = 0; R.Time < Seconds; ++K)
		{
			for (int I = 0; I < Pattern[K % 5]; ++I)
			{
				R.In.Throttle = std::clamp(0.3 + 0.4 * (Kmh / 3.6 - R.SpeedMs()), 0.0, 1.0);
				R.Step();
			}
			if (R.Time < 2.0) continue;
			const VehicleOut& O = R.Veh->Output();
			F.RawLong.push_back(O.AccelLocal.X); F.RawLat.push_back(O.AccelLocal.Y);
			F.SmoothLong.push_back(O.AccelLocalSmooth.X); F.SmoothLat.push_back(O.AccelLocalSmooth.Y);
		}
		return F;
	}
}

HTS_TEST(Smooth_Cab_Acceleration_Read_Once_A_Frame_Has_No_Step_Chatter)
{
	// a class C road (ISO 8608, an average road) at 40 km/h laden: what the pawn reads frame after frame. The raw value jumps with the chatter of the last step; the smoothed one moves like the body.
	const RoughProfile P(Iso8608Gd('C'));
	const Terrain G = MakeRoughTerrain(P);
	const SmFrames F = SmDriveAndRead(G, 40.0, 14.0);
	HTS_CHECK(F.RawLong.size() > 400);
	const double RawL = SmP95(SmFrameChange(F.RawLong)), RawY = SmP95(SmFrameChange(F.RawLat));
	const double SmL = SmP95(SmFrameChange(F.SmoothLong)), SmY = SmP95(SmFrameChange(F.SmoothLat));
	std::printf("    class C 40 km/h laden, change from one frame to the next (p95): raw long %.3f lat %.3f m/s2, smoothed long %.3f lat %.3f m/s2; the pawn's sway: %.3f / %.3f deg of pitch a frame\n",
		RawL, RawY, SmL, SmY, 0.8 * RawL, 0.8 * SmL);
	// the sway pitches 0.8 deg per m/s2 (HtsTruckPawn.h SwayPitchGain): 0.05 m/s2 a frame is 0.04 deg, under what an eye sees as a jump at 60 frames a second; the head bobs 4 mm per m/s2
	SmBand("smoothed: frame-to-frame change of the longitudinal acceleration, p95 (m/s2)", SmL, 0.0, 0.05);
	SmBand("smoothed: frame-to-frame change of the lateral acceleration, p95 (m/s2)", SmY, 0.0, 0.05);
	SmBand("smoothed long / raw long frame change (the chatter it takes out)", SmL / std::max(1e-6, RawL), 0.0, 0.25);
	// it smooths, it does not shift: the mean is the body's mean
	SmBand("mean longitudinal acceleration, smoothed minus raw (m/s2)", SmMean(F.SmoothLong) - SmMean(F.RawLong), -0.05, 0.05);
	SmBand("mean lateral acceleration, smoothed minus raw (m/s2)", SmMean(F.SmoothLat) - SmMean(F.RawLat), -0.05, 0.05);

	// a broken mountain road (class E) at 25 km/h: the chatter is many times larger, the smoothed value still moves like the body
	const RoughProfile PE(Iso8608Gd('E'));
	const Terrain GE = MakeRoughTerrain(PE);
	const SmFrames E = SmDriveAndRead(GE, 25.0, 14.0);
	const double ERawL = SmP95(SmFrameChange(E.RawLong)), ESmL = SmP95(SmFrameChange(E.SmoothLong)), ESmY = SmP95(SmFrameChange(E.SmoothLat));
	std::printf("    class E 25 km/h laden, frame-to-frame change (p95): raw long %.3f lat %.3f m/s2, smoothed long %.3f lat %.3f m/s2\n", ERawL, SmP95(SmFrameChange(E.RawLat)), ESmL, ESmY);
	SmBand("class E: smoothed frame-to-frame change of the longitudinal acceleration, p95 (m/s2)", ESmL, 0.0, 0.15);
	SmBand("class E: smoothed frame-to-frame change of the lateral acceleration, p95 (m/s2)", ESmY, 0.0, 0.15);
	SmBand("class E: smoothed long / raw long frame change", ESmL / std::max(1e-6, ERawL), 0.0, 0.25);
}

HTS_TEST(Smooth_Cab_Acceleration_Follows_A_Full_Brake_Within_A_Fifth_Of_A_Second)
{
	// the cab must still dive when the driver brakes: from 50 km/h on a flat road the full pedal; the smoothed acceleration reaches 63 % of the settled deceleration at most 0.2 s after the raw one
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	R.In.bParkingBrake = false;
	R.In.bAutomatic = true;
	R.B.V = R.B.R.Fwd * (50.0 / 3.6);
	R.Veh->OnTeleport(50.0 / 3.6);
	R.In.Throttle = 0.0;
	R.Run(1.5);
	std::vector<double> T, Raw, Sm;
	R.In.Brake = 1.0;
	const double T0 = R.Time;
	while (R.Time < T0 + 2.0 && R.SpeedMs() > 2.0)
	{
		R.Step();
		T.push_back(R.Time - T0); Raw.push_back(R.Veh->Output().AccelLocal.X); Sm.push_back(R.Veh->Output().AccelLocalSmooth.X);
	}
	HTS_CHECK(T.size() > 150);
	// the settled deceleration: the raw mean over 0.9-1.2 s after the pedal (the air is in the chambers by 0.6 s)
	double Settled = 0.0; int N = 0;
	for (size_t I = 0; I < T.size(); ++I) if (T[I] >= 0.9 && T[I] <= 1.2) { Settled += Raw[I]; ++N; }
	Settled /= std::max(1, N);
	auto Cross = [&](const std::vector<double>& A)
	{
		for (size_t I = 0; I < A.size(); ++I)
		{
			double M = 0.0; int C = 0;
			for (size_t J = I >= 5 ? I - 5 : 0; J <= I; ++J) { M += A[J]; ++C; }          // a 0.05 s mean: the raw one chatters a little
			if (M / C <= 0.63 * Settled) return T[I];
		}
		return 99.0;
	};
	const double TRaw = Cross(Raw), TSm = Cross(Sm);
	double SmSettled = 0.0; N = 0;
	for (size_t I = 0; I < T.size(); ++I) if (T[I] >= 0.9 && T[I] <= 1.2) { SmSettled += Sm[I]; ++N; }
	SmSettled /= std::max(1, N);
	std::printf("    full brake from 50 km/h laden: settled %.2f m/s2 (smoothed %.2f); 63 %% reached by the raw at %.3f s, the smoothed at %.3f s\n", Settled, SmSettled, TRaw, TSm);
	SmBand("settled deceleration of the full brake (m/s2, negative)", Settled, -7.0, -4.0);
	SmBand("the smoothed acceleration reaches 63 % of it later than the raw by (s)", TSm - TRaw, 0.0, 0.2);
	SmBand("settled: smoothed / raw", SmSettled / Settled, 0.95, 1.05);
}

HTS_TEST(Smooth_Cab_Acceleration_Has_No_Spike_After_A_Teleport)
{
	// a spawn or a recovery throws the truck at a speed: the velocity of the step before is not known, so there is no acceleration to report (before D-SMOOTH1 the first step reported v / dt,
	// 2000 m/s2 at 60 km/h, and the cab sway slammed to its limit after every recovery)
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	R.In.bParkingBrake = false;
	R.In.bAutomatic = true;
	double MaxRaw = 0.0, MaxSm = 0.0;
	for (int Throw = 0; Throw < 2; ++Throw)
	{
		R.B.V = R.B.R.Fwd * (60.0 / 3.6);
		R.Veh->OnTeleport(60.0 / 3.6);
		for (int I = 0; I < 120; ++I)
		{
			R.In.Throttle = 0.4;
			R.Step();
			const VehicleOut& O = R.Veh->Output();
			MaxRaw = std::max({ MaxRaw, std::fabs(O.AccelLocal.X), std::fabs(O.AccelLocal.Y) });
			MaxSm = std::max({ MaxSm, std::fabs(O.AccelLocalSmooth.X), std::fabs(O.AccelLocalSmooth.Y) });
		}
	}
	std::printf("    the first second after a throw at 60 km/h (twice): largest |a| long or lat, raw %.2f m/s2, smoothed %.2f m/s2\n", MaxRaw, MaxSm);
	SmBand("largest longitudinal or lateral acceleration after a throw, raw (m/s2)", MaxRaw, 0.0, 15.0);
	SmBand("largest longitudinal or lateral acceleration after a throw, smoothed (m/s2)", MaxSm, 0.0, 3.0);
	HTS_CHECK(std::isfinite(MaxSm));
}
