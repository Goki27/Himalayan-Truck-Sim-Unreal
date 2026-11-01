// Steering feel (producer 2026-10-24 night): the keys and the stick turn into a steering that answers like a heavy truck's (SteeringFeel in Vehicle/Core/HtsVehFeel.h, used by the pawn), the road pulls the wheels back
// (self-aligning torque of the steered tyres, VehicleOut::SelfAligningNm), and the truck itself answers a step of the steering in a time and with a gain that a real 6x4 shows, without oscillation hands-off at 90 km/h.
// Plain C++, no Unreal.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehCockpit.h"
#include "Vehicle/Core/HtsVehFeel.h"

using namespace HtsVeh;

#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-78s %9.3f   band %.3f .. %.3f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	constexpr double Wb = 5.65, Max = 0.628;           // the Yak: steered axle to the middle of the tandem, 36 degrees

	double Run(SteeringFeel& F, double Seconds, double Axis, bool bPad, double Speed, double SA = 0.0, double Dt = 1.0 / 120.0)
	{
		double Out = 0.0;
		for (double T = 0.0; T < Seconds - 1e-9; T += Dt) Out = F.Update(Dt, Axis, bPad, Speed, SA, Wb, Max);
		return Out;
	}

	/** Seconds for the steering to come back from 0.8 of a lock to 0.1 after the key is released at Speed with SA of self-aligning torque (the lock was built up at walking pace). */
	double ReturnTime(double Speed, double SA)
	{
		SteeringFeel F;
		Run(F, 1.2, 1.0, false, 1.0, 0.0);
		double T = 0.0;
		double Prev = F.SmoothValue();
		for (; T < 6.0; T += 1.0 / 120.0)
		{
			F.Update(1.0 / 120.0, 0.0, false, Speed, SA, Wb, Max);
			const double V = F.LaggedValue();
			if (V < -1e-9) return -1.0;                                              // an overshoot through the centre: not allowed
			if (T > 0.5 && V > Prev + 1e-12) return -2.0;                          // a rise after the lag has settled: not allowed
			Prev = V;
			if (F.SmoothValue() < 0.1) break;
		}
		return T;
	}
}

HTS_TEST(Steering_Feel_Key_Ramp_Lag_And_Pad)
{
	SteeringFeel F;
	Run(F, 0.5, 1.0, false, 2.0);
	HTS_CHECK_NEAR(F.SmoothValue(), 0.5 / F.PressS, 0.02);                // a steady hand (D-STEER4): a straight ramp, the whole lock in PressS
	Run(F, 2.5, 1.0, false, 2.0);
	HTS_CHECK_NEAR(F.SmoothValue(), 1.0, 1e-9);                           // full lock at walking pace
	HTS_CHECK(F.LaggedValue() > 0.97);
	// the road wheels follow the steering with a lag of 0.2 s
	SteeringFeel G;
	Run(G, 2.0, 1.0, true, 2.0);                                          // the stick: a step
	SteeringFeel H;
	H.Update(1.0 / 120.0, 1.0, true, 2.0, 0.0, Wb, Max);
	double T63 = -1.0;
	for (int I = 1; I < 600 && T63 < 0.0; ++I) { const double V = H.Update(1.0 / 120.0, 1.0, true, 2.0, 0.0, Wb, Max); if (V >= 0.63 * H.SmoothValue()) T63 = I / 120.0; }
	HTS_BAND("the stick: time for the road wheels to follow a step to 63 % (lag, s)", T63, 0.05, 0.35);
	// the lock the speed allows: about 4 degrees (D-STEER5, 0.6 g) of the road wheels at 80 km/h
	SteeringFeel S;
	Run(S, 3.0, 1.0, false, 22.2);
	HTS_BAND("held key at 80 km/h: the lock (fraction)", S.LaggedValue(), 0.05, 0.15);          // D-STEER5: the 0.6 g bend (was 0.35 g: 0.03 .. 0.09)
	// bad numbers
	SteeringFeel B;
	const double Bad[] = { std::nan(""), std::numeric_limits<double>::infinity(), -1e300 };
	for (const double X : Bad) { B.Update(1.0 / 120.0, X, false, X, X, Wb, Max); HTS_CHECK(std::isfinite(B.LaggedValue()) && std::fabs(B.LaggedValue()) <= 1.0 + 1e-9); }
	const double Before = B.LaggedValue();
	B.Update(0.0, 1.0, false, 5.0, 0.0, Wb, Max); B.Update(-1.0, 1.0, false, 5.0, 0.0, Wb, Max); B.Update(std::nan(""), 1.0, false, 5.0, 0.0, Wb, Max);
	HTS_CHECK_NEAR(B.LaggedValue(), Before, 1e-12);
}

HTS_TEST(Steering_Feel_Hands_Off_Returns_To_Centre_Faster_In_A_Bend_At_Speed)
{
	const double Stand = ReturnTime(1.0, 0.0), Fast = ReturnTime(25.0, 0.0), FastBend = ReturnTime(25.0, 2000.0);
	std::printf("    return to centre (to 0.1 of a lock): standing %.2f s, 90 km/h straight %.2f s, 90 km/h in a bend (2000 N m) %.2f s\n", Stand, Fast, FastBend);
	HTS_CHECK_MSG(Stand > 0.0 && Fast > 0.0 && FastBend > 0.0, "no overshoot and no rise on the way back");
	HTS_BAND("standing: seconds to come back (to 0.1 of the lock)", Stand, 0.15, 1.0);
	HTS_CHECK_MSG(FastBend < Fast && Fast < Stand, "the return is quicker with the speed and with the pull of the road");
	HTS_BAND("the pull at speed in a bend: standing time / bend time", Stand / std::max(0.01, FastBend), 1.2, 3.0);
}

HTS_TEST(Steering_Self_Aligning_Torque_Of_The_Road)
{
	// the lateral force of the steered tyres acts behind the middle of the patch (pneumatic trail 0.05-0.12 m for truck tyres, memory: Wong, Gillespie) and turns the wheel back: it opposes the steering, grows with
	// the lateral acceleration, and falls away towards the limit of the tyre (the steering goes light). On a wet road (mu 0.6): there the tyres reach their limit before the laden truck reaches its rollover
	// threshold; on dry asphalt a laden truck rolls before its tyres slide (the truck tyre keeps its cornering grip under load: TMeasy truck set), so "light at the limit" is a wet-road feel
	const Spec S0 = MakeYakSpec(true);
	Spec S = S0;
	ApplyFeel(S, FeelProfile());
	Terrain G = FlatGround();
	G.Mu = [](double, double) { return 0.6; };
	Rig R;
	R.Init(S, YakMassKg(YakCargoT), YakCog(S, YakCargoT), G, 0.0, 0.0, 0.0);
	R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
	constexpr double Radius = 45.0;
	const double Steer = std::atan(S.SteerWheelbase / Radius) / Deg2Rad(S.Axles[0].MaxSteerDeg);
	R.B.V = V3(5.0, 0.0, 0.0); R.Veh->OnTeleport(5.0);
	double PeakSa = 0.0, PeakAtG = 0.0, SaAtLimit = 0.0, LastG = 0.0, SaLow = 0.0;
	double MinSign = 0.0;
	for (int I = 0; I < 120 * 200; ++I)
	{
		const double Target = std::min(30.0, 5.0 + 0.06 * I / 120.0);
		R.In.Throttle = Clamp(0.4 + 0.5 * (Target - R.SpeedMs()), 0.0, 1.0);
		R.In.Steer = I > 120 * 4 ? Steer : 0.0;
		R.Step();
		if (R.SpeedMs() > 3.0 && R.SpeedMs() < Target) { const double K = Target / R.SpeedMs(); R.B.V.X *= K; R.B.V.Y *= K; }
		if (I < 120 * 15) continue;
		const double LatG = R.SpeedMs() * std::fabs(R.B.W.Z) / Gravity;
		const double Sa = R.Veh->Output().SelfAligningNm;
		MinSign = std::min(MinSign, -Sa * 0.0);
		if (-Sa > PeakSa) { PeakSa = -Sa; PeakAtG = LatG; }
		if (LatG > 0.14 && SaLow == 0.0) SaLow = -Sa;
		SaAtLimit = -Sa; LastG = LatG;
		if (LatG > 0.80) break;          // on to the limit: without the drive force (the test pushes the truck round) the laden tyres hold about 0.6-0.7 g on mu 1
	}
	std::printf("    right turn on a 45 m circle, laden: self-aligning torque peaks at %.0f N m at %.2f g; at %.2f g (the end) %.0f N m; at 0.14 g %.0f N m\n", PeakSa, PeakAtG, LastG, SaAtLimit, SaLow);
	HTS_CHECK_MSG(PeakSa > 0.0, "a right turn gives a negative torque: the road pulls the wheels back towards the left");
	HTS_BAND("peak self-aligning torque of the two front tyres (N m)", PeakSa, 400.0, 5000.0);
	HTS_BAND("the lateral acceleration where it peaks (g)", PeakAtG, 0.15, 0.65);
	HTS_BAND("torque at the end of the ramp / the peak (the steering goes light at the limit)", SaAtLimit / std::max(1.0, PeakSa), 0.0, 0.85);
	// straight ahead: no torque (and the sign flips with the steering)
	Rig Q;
	Q.Init(S, YakMassKg(YakCargoT), YakCog(S, YakCargoT), G, 0.0, 0.0, 0.0);
	Q.B.V = V3(10.0, 0.0, 0.0); Q.Veh->OnTeleport(10.0);
	Q.In.Throttle = 0.3;
	Q.Run(4.0);
	HTS_BAND("driving straight: self-aligning torque (N m)", std::fabs(Q.Veh->Output().SelfAligningNm), 0.0, 60.0);
	Q.In.Steer = -0.1; Q.Run(3.0);
	HTS_CHECK_MSG(Q.Veh->Output().SelfAligningNm > 0.0, "a left turn gives a positive torque");
}

namespace
{
	struct YakTruck { Spec S; double Mass = YakMassKg(); V3 Cog; };

	struct Step { double Gain = 0.0, Rise90 = 0.0, Overshoot = 0.0, Settled = 0.0; };

	/** A step of the road wheels (the steering input, no lag) at Kmh on dry asphalt, the speed held: the yaw rate response. Gain in rad/s per rad of the front wheel angle. */
	Step StepSteer(const YakTruck& T, double Kmh, double Steer, double TyreRelaxation = -1.0)
	{
		Spec S = T.S;
		if (TyreRelaxation >= 0.0) S.TyreRelaxation = TyreRelaxation;
		Terrain G = FlatGround();
		Rig R;
		R.Init(S, T.Mass, T.Cog, G, 0.0, 0.0, 0.0);
		R.B.V = V3(Kmh / 3.6, 0.0, 0.0); R.Veh->OnTeleport(Kmh / 3.6);
		R.In.bAutomatic = false; R.In.ForceGear = Kmh > 50.0 ? 11 : 7;
		const int Warm = 120 * 3;
		std::vector<double> W;
		for (int I = 0; I < 120 * 10; ++I)
		{
			R.In.Throttle = Clamp(0.3 + 0.6 * (Kmh / 3.6 - R.SpeedMs()), 0.0, 1.0);
			R.In.Steer = I >= Warm ? Steer : 0.0;
			R.Step();
			if (I >= Warm) W.push_back(R.B.W.Z);
		}
		Step Out;
		const double Delta = Steer * Deg2Rad(S.Axles[0].MaxSteerDeg);
		double Final = 0.0;
		for (size_t I = W.size() - 120; I < W.size(); ++I) Final += W[I] / 120.0;
		Out.Gain = Final / Delta;
		double Peak = 0.0;
		for (size_t I = 0; I < W.size(); ++I) { Peak = std::max(Peak, W[I] * Sign(Final)); if (Out.Rise90 == 0.0 && W[I] * Sign(Final) >= 0.9 * std::fabs(Final)) Out.Rise90 = I / 120.0; }
		Out.Overshoot = Peak / std::fabs(Final) - 1.0;
		for (size_t I = W.size(); I-- > 0;) if (std::fabs(W[I] - Final) > 0.05 * std::fabs(Final)) { Out.Settled = (I + 1) / 120.0; break; }
		return Out;
	}

	YakTruck TruckFor(bool bLaden)
	{
		YakTruck T;
		T.S = MakeYakSpec(true);
		ApplyFeel(T.S, FeelProfile());
		T.S.bABS = true;
		T.Cog = YakCog(T.S);
		T.Mass = YakMassKg();
		if (bLaden) { T.Cog = (T.Cog * YakKerbT + YakCargoAt() * YakCargoT) / (YakKerbT + YakCargoT); T.Mass = YakMassKg(YakCargoT); }
		return T;
	}
}

HTS_TEST(Steering_Step_Response_Of_A_6x4)
{
	// a step of the steering at 50-68 km/h (the KrAZ's range: its top speed is 68-75 km/h): the yaw rate settles at V / (L + K V^2 / g) (Gillespie, Fundamentals of Vehicle Dynamics, the understeer gradient K of a heavy truck 1-4 degrees per g: memory, not
	// confirmed by a search) in 0.3-1.2 s (a heavy truck needs longer than a car: its yaw inertia), without more than 15 % overshoot
	for (const bool bLaden : { false, true })
		for (const double Kmh : { 50.0, 60.0, 68.0 })
		{
			const Step S = StepSteer(TruckFor(bLaden), Kmh, 0.04);
			const double V = Kmh / 3.6, L = 5.65;
			const double KDegPerG = Rad2Deg((V / S.Gain - L) * Gravity / (V * V));
			char Label[160];
			std::snprintf(Label, sizeof(Label), "%s %.0f km/h: understeer gradient from the yaw gain (deg per g)", bLaden ? "laden" : "empty", Kmh);
			HTS_BAND(Label, KDegPerG, 0.4, 4.0);
			std::snprintf(Label, sizeof(Label), "%s %.0f km/h: time to 90 %% of the yaw rate (s)", bLaden ? "laden" : "empty", Kmh);
			HTS_BAND(Label, S.Rise90, 0.3, 1.2);
			std::snprintf(Label, sizeof(Label), "%s %.0f km/h: overshoot of the yaw rate", bLaden ? "laden" : "empty", Kmh);
			HTS_BAND(Label, S.Overshoot, -0.02, 0.15);
		}
	// slower at speed (the yaw response of a vehicle slows with the speed) and slower laden
	HTS_CHECK(StepSteer(TruckFor(false), 68.0, 0.04).Rise90 > StepSteer(TruckFor(false), 30.0, 0.04).Rise90);
	HTS_CHECK(StepSteer(TruckFor(true), 60.0, 0.04).Rise90 > StepSteer(TruckFor(false), 60.0, 0.04).Rise90);
}

HTS_TEST(Steering_Hands_Off_At_Top_Speed_Does_Not_Oscillate)
{
	// a kick of the steering at the top speed (68 km/h), then the hands come off: the yaw rate dies away without swinging (a stable truck: no more than one change of sign, nearly nothing after 5 s)
	for (const bool bLaden : { false, true })
	{
		const YakTruck T = TruckFor(bLaden);
		Terrain G = FlatGround();
		Rig R;
		R.Init(T.S, T.Mass, T.Cog, G, 0.0, 0.0, 0.0);
		R.B.V = V3(19.0, 0.0, 0.0); R.Veh->OnTeleport(19.0);
		R.In.bAutomatic = false; R.In.ForceGear = 11;
		double Peak = 0.0;
		int Crossings = 0;
		double Prev = 0.0, YawAt5 = 0.0;
		for (int I = 0; I < 120 * 14; ++I)
		{
			const double Tm = I / 120.0;
			R.In.Throttle = Clamp(0.3 + 0.6 * (19.0 - R.SpeedMs()), 0.0, 1.0);
			R.In.Steer = (Tm > 3.0 && Tm < 3.5) ? 0.03 : 0.0;
			R.Step();
			if (Tm > 3.5)
			{
				const double W = R.B.W.Z;
				Peak = std::max(Peak, std::fabs(W));
				if (std::fabs(Prev) > 0.002 && std::fabs(W) > 0.002 && Prev * W < 0.0) ++Crossings;
				if (std::fabs(W) > 0.002) Prev = W;
				if (Tm > 8.5 && Tm < 8.52) YawAt5 = std::fabs(W);
			}
		}
		const double Left = std::fabs(R.B.W.Z);
		std::printf("    %s at 68 km/h: kick of 0.5 s, yaw rate peak %.3f rad/s, sign changes after %d, 5 s after the release %.4f, end %.4f\n", bLaden ? "laden" : "empty", Peak, Crossings, YawAt5, Left);
		HTS_BAND(bLaden ? "laden: sign changes of the yaw rate after the kick" : "empty: sign changes of the yaw rate after the kick", Crossings, 0, 1);
		HTS_BAND(bLaden ? "laden: yaw rate 5 s after the release / peak" : "empty: yaw rate 5 s after the release / peak", YawAt5 / std::max(1e-6, Peak), 0.0, 0.10);
	}
}

HTS_TEST(Steering_Tyre_Relaxation_Length)
{
	// the lateral force of a rolling tyre builds up over a rolling distance (relaxation length 0.5-1.5 m for truck tyres: memory, Pacejka): at walking pace the yaw response to a step of the steering is slower
	// for it, at the top speed it hardly matters (0.5 m is 26 ms at 68 km/h)
	const YakTruck T = TruckFor(true);
	HTS_BAND("relaxation length of the spec (m)", T.S.TyreRelaxation, 0.4, 1.5);
	const Step None = StepSteer(T, 11.0, 0.15, 0.0), Half = StepSteer(T, 11.0, 0.15, 0.5), Long = StepSteer(T, 11.0, 0.15, 1.5);
	std::printf("    at 11 km/h: 90 %% rise %.2f s without relaxation, %.2f s with 0.5 m, %.2f s with 1.5 m\n", None.Rise90, Half.Rise90, Long.Rise90);
	HTS_CHECK_MSG(Half.Rise90 >= None.Rise90 && Long.Rise90 > Half.Rise90, "a longer relaxation length makes the response slower at walking pace");
	HTS_BAND("relaxation 1.5 m / none: the slowing at 11 km/h", Long.Rise90 / std::max(0.01, None.Rise90), 1.05, 3.0);
	const Step F0 = StepSteer(T, 68.0, 0.04, 0.0), F1 = StepSteer(T, 68.0, 0.04, 0.5);
	HTS_BAND("at 68 km/h: 0.5 m of relaxation changes the rise time by (s)", std::fabs(F1.Rise90 - F0.Rise90), 0.0, 0.08);
}

// ---------------------------------------------------------------- the producer, 2026-10-28 11:40: "the steering is still moving very fast". The table the head asked for: the road-wheel angle (the bicycle angle,
// degrees) against the time a steering key is held at 5, 20, 40 and 60 km/h, and the time back to under 1 degree after the key is let go. The Tahr: 44 degrees of lock, its wheelbase to the tandem's middle

namespace
{
	struct KeyTable { double At[7] = {}; double Back = -1.0; };
	KeyTable KeyPressTable(double Kmh)
	{
		const Spec S = MakeTahrSpec(true);
		const double Lock = Deg2Rad(S.Axles[0].MaxSteerDeg), V = Kmh / 3.6;
		const double Times[7] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0 };
		SteeringFeel F;
		KeyTable Out;
		double T = 0.0;
		int K = 0;
		const double Dt = 1.0 / 120.0;
		while (K < 7) { F.Update(Dt, 1.0, false, V, 0.0, S.SteerWheelbase, Lock); T += Dt; if (T >= Times[K] - 1e-9) Out.At[K++] = Rad2Deg(F.LaggedValue() * Lock); }
		for (double R = 0.0; R < 6.0; R += Dt) { F.Update(Dt, 0.0, false, V, 0.0, S.SteerWheelbase, Lock); if (std::fabs(Rad2Deg(F.LaggedValue() * Lock)) < 1.0) { Out.Back = R + Dt; break; } }
		return Out;
	}
}

HTS_TEST(Steering_Key_Press_Table_By_Speed)
{
	std::printf("    key held (road-wheel degrees)   0.25 s  0.5 s 0.75 s  1.0 s  1.5 s  2.0 s  3.0 s | let go: back under 1 deg\n");
	for (const double Kmh : { 5.0, 20.0, 40.0, 60.0 })
	{
		const KeyTable K = KeyPressTable(Kmh);
		std::printf("    %4.0f km/h                       %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f | %.2f s\n", Kmh, K.At[0], K.At[1], K.At[2], K.At[3], K.At[4], K.At[5], K.At[6], K.Back);
	}
}

// UN R79 Rev. 4, Table 2 (N3 trucks): the steering must take the truck into a 12 m circle within 4 s at 10 km/h; and released at half lock at 10 km/h or more, the circle must not get tighter (§6.2.2)
HTS_TEST(Steering_Key_Meets_UN_R79_Turn_In_And_Self_Centring)
{
	const Spec S = MakeTahrSpec(true);
	const double Lock = Deg2Rad(S.Axles[0].MaxSteerDeg), L = S.SteerWheelbase, Dt = 1.0 / 120.0, V = 10.0 / 3.6;
	const double Need = std::atan(L / 12.0);
	SteeringFeel F;
	double T = 0.0;
	while (F.LaggedValue() * Lock < Need && T < 10.0) { F.Update(Dt, 1.0, false, V, 0.0, L, Lock); T += Dt; }
	HTS_BAND("10 km/h: into a 12 m circle after (s), R79 at most 4", T, 0.3, 4.0);
	SteeringFeel H;
	while (H.LaggedValue() < 0.5) H.Update(Dt, 1.0, false, V, 0.0, L, Lock);
	double Prev = H.LaggedValue();
	const double Held = H.SmoothValue();                                              // the hands' angle at the release: the 0.2 s lag of the road wheels may still carry them up to it
	for (int I = 0; I < 120 * 3; ++I) { H.Update(Dt, 0.0, false, V, 300.0, L, Lock); HTS_CHECK(H.LaggedValue() <= Held + 1e-12); if (I > 30) HTS_CHECK(H.LaggedValue() <= Prev + 1e-12); Prev = H.LaggedValue(); }
	HTS_CHECK(Prev < 0.05);
}

// break it: a lock, a wheelbase or a frame that are not numbers, a lock of nothing, a huge frame: the steering stays a number within -1..1 and a key still turns the wheels the right way
HTS_TEST(Steering_Key_Hostile_Inputs)
{
	const double Nan = std::nan(""), Inf = std::numeric_limits<double>::infinity();
	const double Locks[] = { Nan, 0.0, -0.7, Inf, 1e-9 }, Wbs[] = { Nan, 0.0, -5.0, Inf };
	for (const double Lk : Locks)
		for (const double W : Wbs)
		{
			SteeringFeel F;
			for (int I = 0; I < 240; ++I) { const double V = F.Update(I % 50 == 0 ? 0.25 : 1.0 / 120.0, 1.0, false, I % 7 == 0 ? Nan : 5.0, I % 11 == 0 ? Inf : 0.0, W, Lk); HTS_CHECK(std::isfinite(V) && std::fabs(V) <= 1.0 + 1e-9); }
			HTS_CHECK(F.LaggedValue() >= 0.0);
			HTS_CHECK(std::isfinite(F.LockFor(Nan, W, Lk)) && F.LockFor(Nan, W, Lk) >= 0.0 && F.LockFor(Nan, W, Lk) <= 1.0);
		}
}

// the producer, 2026-10-28 evening: "left / right is too slow and not responsive now" (D-STEER1 had slowed the key to a hand on a truck wheel); the head: an ETS-like key (D-STEER2): about 35 % of the
// wanted angle in the first 0.25 s, the whole lock at a walking pace in 1.0-1.2 s, back to the centre in about 0.5 s, the whole lock there for a hairpin at 20 km/h, the comfortable bend kept at speed
HTS_TEST(Steering_Key_ETS_Like_Ramp)
{
	const Spec S = MakeTahrSpec(true);
	const double Lock = Deg2Rad(S.Axles[0].MaxSteerDeg), L = S.SteerWheelbase, Dt = 1.0 / 120.0;
	SteeringFeel F;
	double T = 0.0, At025 = -1.0, Full = -1.0;
	while (T < 3.0) { F.Update(Dt, 1.0, false, 1.4, 0.0, L, Lock); T += Dt; if (At025 < 0.0 && T >= 0.25 - 1e-9) At025 = F.LaggedValue(); if (Full < 0.0 && F.LaggedValue() >= 0.97) Full = T; }
	// D-STEER4 (2026-11-01, "the steering spins so fast"): a steady hand instead of D-STEER2's burst (0.33 of the lock in 0.25 s, about 700 deg/s at the cab wheel)
	HTS_BAND("5 km/h: the road wheels after 0.25 s (share of the lock), a steady hand", At025, 0.06, 0.20);
	HTS_BAND("5 km/h: 97 % of the whole lock after (s)", Full, 1.3, 1.7);
	// the hairpin: at 20 km/h the whole lock is there (a 12 m hairpin needs atan(L / 12) = 23 deg, the Tahr's tightest turn 44)
	SteeringFeel H;
	for (int I = 0; I < 120 * 3; ++I) H.Update(Dt, 1.0, false, 20.0 / 3.6, 0.0, L, Lock);
	HTS_CHECK(H.LaggedValue() > 0.99);
	// 40 and 60 km/h: the comfortable bend, a few degrees, there within a second; held 3 s the lock has widened to the truck's limit (D-STEER3, Steering_Key_Held_Tightens_To_The_Truck_Limit_At_Speed)
	for (const double Kmh : { 40.0, 60.0 })
	{
		SteeringFeel G;
		const double V = Kmh / 3.6;
		double Reach = -1.0;
		for (int I = 0; I < 120 * 3; ++I) { G.Update(Dt, 1.0, false, V, 0.0, L, Lock); if (Reach < 0.0 && G.LaggedValue() >= 0.95 * G.LockFor(V, L, Lock)) Reach = (I + 1) * Dt; }
		const double Deg = Rad2Deg(G.LaggedValue() * Lock), LatG = V * V * std::tan(G.LaggedValue() * Lock) / L / Gravity;
		std::printf("    held key at %.0f km/h: %.1f deg of the road wheels (95 %% after %.2f s), a bend of %.2f g (comfort %.2f g)\n", Kmh, Deg, Reach, LatG, ComfortLatMs2(V) / Gravity);
		HTS_CHECK(Deg < 20.0 && Reach > 0.0 && Reach < 1.0);
		HTS_CHECK_NEAR(LatG, G.LimitLatMs2 / Gravity, 0.03);
	}
	// let go after the whole lock at a walking pace: back under 1 degree in about 0.5 s; quicker at speed in a bend
	auto Back = [&](double Kmh, double Sa)
	{
		SteeringFeel B;
		for (int I = 0; I < 120 * 3; ++I) B.Update(Dt, 1.0, false, Kmh / 3.6, Sa, L, Lock);
		for (double R = 0.0; R < 6.0; R += Dt) { B.Update(Dt, 0.0, false, Kmh / 3.6, Sa, L, Lock); if (B.LaggedValue() < -1e-9) return -1.0; if (Rad2Deg(B.LaggedValue() * Lock) < 1.0) return R + Dt; }
		return 99.0;
	};
	const double Back5 = Back(5.0, 0.0), Back60 = Back(60.0, 800.0);
	HTS_BAND("let go after the whole lock at 5 km/h: back under 1 deg (s), the head's ~0.5", Back5, 0.35, 0.75);
	HTS_CHECK(Back60 > 0.0 && Back60 < Back5);
}

// a steering wheel (an absolute device) drove meanwhile: the keys take over from the wheel's angle (SteeringFeel::Hold), not from where they left the road wheels; bad values are the centre
HTS_TEST(Steering_Keys_Take_Over_From_A_Steering_Wheel)
{
	SteeringFeel F;
	for (int I = 0; I < 120; ++I) F.Update(1.0 / 120.0, -1.0, false, 2.0, 0.0, Wb, Max);       // the keys left the wheels at a left lock
	F.Hold(0.6);                                                                                 // the steering wheel turned right meanwhile
	HTS_CHECK_NEAR(F.LaggedValue(), 0.6, 1e-12);
	const double First = F.Update(1.0 / 120.0, 0.0, false, 2.0, 0.0, Wb, Max);
	HTS_CHECK(First > 0.55 && First <= 0.6);                                                     // let go: it comes back from 0.6, no jump to the old left lock
	F.Hold(std::nan("")); HTS_CHECK_NEAR(F.LaggedValue(), 0.0, 1e-12);
	F.Hold(7.0); HTS_CHECK_NEAR(F.LaggedValue(), 1.0, 1e-12);
}

// producer 2026-10-30: "I tried the steering left right but the response is very late". The chain a held key runs through, as the pawn runs it: SteeringFeel (the key ramp and the power-steering lag)
// -> the road wheels -> the truck's yaw; and the cab picture, WheelFollower of the steering-wheel angle. Prints the latency budget; the picture shows the steering, so it must not trail it.
HTS_TEST(Steering_Latency_Budget_Key_To_Road_Wheels_Yaw_And_Cab_Picture)
{
	const YakTruck T = TruckFor(false);
	const double Lock = Deg2Rad(T.S.Axles[0].MaxSteerDeg), Dt = 1.0 / 120.0;
	auto TimeTo = [Dt](const std::vector<double>& V, double Share)
	{
		const double Final = std::fabs(V.back());
		for (size_t I = 0; I < V.size(); ++I) if (std::fabs(V[I]) >= Share * Final) return (I + 1) * Dt;
		return 99.0;
	};
	for (const double Kmh : { 10.0, 30.0 })
	{
		Terrain G = FlatGround();
		Rig R;
		R.Init(T.S, T.Mass, T.Cog, G, 0.0, 0.0, 0.0);
		R.B.V = V3(Kmh / 3.6, 0.0, 0.0); R.Veh->OnTeleport(Kmh / 3.6);
		SteeringFeel Feel;
		WheelFollower Picture;
		const int Warm = 120 * 2;
		std::vector<double> Road, Pic, Yaw;
		for (int I = 0; I < 120 * 6; ++I)
		{
			R.In.Throttle = Clamp(0.3 + 0.6 * (Kmh / 3.6 - R.SpeedMs()), 0.0, 1.0);
			const double Steer = Feel.Update(Dt, I >= Warm ? 1.0 : 0.0, false, R.SpeedMs(), R.Veh->Output().SelfAligningNm, T.S.SteerWheelbase, Lock);
			R.In.Steer = Steer;
			R.Step();
			const double Wheel = SteeringWheelAngle(Steer * Lock);
			const double Shown = Picture.Update(Wheel, Dt);
			if (I < Warm) continue;
			Road.push_back(Wheel); Pic.push_back(Shown); Yaw.push_back(R.B.W.Z);
		}
		char Label[160];
		for (const double Share : { 0.1, 0.5, 0.9 })
		{
			const double TRoad = TimeTo(Road, Share), TPic = TimeTo(Pic, Share), TYaw = TimeTo(Yaw, Share);
			std::printf("    %.0f km/h, key held: %3.0f %% of the final value: road wheels %.2f s, yaw rate %.2f s, cab picture %.2f s\n", Kmh, Share * 100.0, TRoad, TYaw, TPic);
			std::snprintf(Label, sizeof(Label), "%.0f km/h: the cab picture trails the steering at %.0f %% by (s)", Kmh, Share * 100.0);
			HTS_BAND(Label, TPic - TRoad, -0.02, 0.10);
		}
	}
}

// the producer, 2026-11-01, on the 1:1 corridor, after D-STEER3: "when I press D the steering spins so fast, and when I have speed and press D it moves very little". D-STEER4: the key is
// a hand turning the wheel at a steady rate, no burst: the whole lock at walking pace in PressS (a straight ramp), and at speed it goes straight for the bend at the laden truck's static
// rollover threshold (0.35 g, FHWA / UMTRI; no comfortable-bend stage), reached in AtSpeedS from 40 km/h; a short press gives its share of it.
// D-STEER5 (the producer, 2026-11-01 evening: "the response is very late; at speed I have to brake to turn"): 0.35 g allowed no bend under 56 m at 50 km/h (the corridor has 30-50 m
// bends on 17 % of the route) and took 0.7 s: the key now goes for 0.6 g (the empty truck's grip / rollover range; past it the truck physics rolls or slides) in 0.45 s.
HTS_TEST(Steering_Key_Steady_Hand_And_The_Truck_Limit_At_Speed)
{
	const Spec S = MakeTahrSpec(true);
	const double Lock = Deg2Rad(S.Axles[0].MaxSteerDeg), L = S.SteerWheelbase, Dt = 1.0 / 120.0, LimitG = 0.6;
	auto LatG = [&](double Share, double V) { return V * V * std::tan(Share * Lock) / L / Gravity; };
	// walking pace: the cab wheel turns like a brisk hand (about one turn a second), never a spin; the whole lock in about 1.5 s
	{
		SteeringFeel F;
		double Prev = 0.0, MaxRate = 0.0, Full = -1.0, T = 0.0;
		while (T < 3.0)
		{
			F.Update(Dt, 1.0, false, 1.4, 0.0, L, Lock); T += Dt;
			const double W = std::fabs(SteeringWheelAngle(F.LaggedValue() * Lock));
			MaxRate = std::max(MaxRate, (W - Prev) / Dt); Prev = W;
			if (Full < 0.0 && F.LaggedValue() >= 0.97) Full = T;
		}
		HTS_BAND("5 km/h: fastest turn of the cab steering wheel (deg/s), a brisk hand", Rad2Deg(MaxRate), 300.0, 420.0);
		HTS_BAND("5 km/h: 97 % of the whole lock after (s)", Full, 1.3, 1.7);
	}
	for (const double Kmh : { 40.0, 60.0, 80.0 })
	{
		const double V = Kmh / 3.6;
		SteeringFeel F;
		const double Limit = F.LockFor(V, L, Lock);
		double T = 0.0;
		for (; T < 0.3 - 1e-9; T += Dt) F.Update(Dt, 1.0, false, V, 0.0, L, Lock);
		const double Short = F.LaggedValue() / Limit;
		for (; T < 1.0 - 1e-9; T += Dt) F.Update(Dt, 1.0, false, V, 0.0, L, Lock);
		const double At1 = LatG(F.LaggedValue(), V);
		double Peak = 0.0;
		for (; T < 3.0; T += Dt) { F.Update(Dt, 1.0, false, V, 0.0, L, Lock); Peak = std::max(Peak, LatG(F.LaggedValue(), V)); }
		std::printf("    %.0f km/h: a 0.3 s press gives %.0f %% of the limit; held 1 s %.2f g, 3 s %.1f deg = a %.0f m bend at %.2f g (limit %.2f g)\n", Kmh, Short * 100.0, At1,
			Rad2Deg(F.LaggedValue() * Lock), L / std::max(1e-6, std::tan(F.LaggedValue() * Lock)), LatG(F.LaggedValue(), V), LimitG);
		HTS_CHECK(Short >= 0.25);                                                                    // a short press already steers
		HTS_CHECK_NEAR(At1, LimitG, 0.03);                                                           // held a second: the truck's limit
		HTS_CHECK(Peak <= LimitG + 0.03);                                                            // never past it
	}
	// a hill road's bend at 40 km/h: a 40 m radius needs 0.31 g: within a second
	{
		const double V = 40.0 / 3.6, Need = std::atan(L / 40.0) / Lock;
		SteeringFeel F;
		double T = 0.0;
		while (F.LaggedValue() < Need && T < 5.0) { F.Update(Dt, 1.0, false, V, 0.0, L, Lock); T += Dt; }
		HTS_BAND("40 km/h: into a 40 m bend with the key held after (s)", T, 0.15, 0.6);
	}
	// D-STEER5: at 50 km/h a 40 m hill bend (0.49 g) without braking, the key held: within 0.6 s
	{
		const double V = 50.0 / 3.6, Need = std::atan(L / 40.0) / Lock;
		SteeringFeel F;
		double T = 0.0;
		while (F.LaggedValue() < Need && T < 5.0) { F.Update(Dt, 1.0, false, V, 0.0, L, Lock); T += Dt; }
		HTS_BAND("50 km/h: into a 40 m bend with the key held after (s)", T, 0.2, 0.6);
	}
	// the other side: from the left limit to the right limit at 40 km/h within two ramps and the lag
	{
		const double V = 40.0 / 3.6;
		SteeringFeel F;
		for (int I = 0; I < 120 * 2; ++I) F.Update(Dt, -1.0, false, V, 0.0, L, Lock);
		HTS_CHECK_NEAR(LatG(-F.LaggedValue(), V), LimitG, 0.03);
		double T = 0.0;
		while (F.LaggedValue() < 0.95 * F.LockFor(V, L, Lock) && T < 5.0) { F.Update(Dt, 1.0, false, V, 0.0, L, Lock); T += Dt; }
		HTS_BAND("40 km/h: left limit to right limit (s)", T, 0.4, 1.5);
	}
}
