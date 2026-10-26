// Steering feel (producer 2026-10-24 night): the keys and the stick turn into a steering that answers like a heavy truck's (SteeringFeel in Vehicle/Core/HtsVehFeel.h, used by the pawn), the road pulls the wheels back
// (self-aligning torque of the steered tyres, VehicleOut::SelfAligningNm), and the truck itself answers a step of the steering in a time and with a gain that a real 6x4 shows, without oscillation hands-off at 90 km/h.
// Plain C++, no Unreal.
#include "HtsTest.h"
#include "Harness.h"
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
	HTS_CHECK_NEAR(F.SmoothValue(), 0.45, 0.02);                          // the key ramps at 0.9 per second
	Run(F, 1.0, 1.0, false, 2.0);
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
	// the lock the speed allows: 2 degrees of the road wheels at 80 km/h
	SteeringFeel S;
	Run(S, 3.0, 1.0, false, 22.2);
	HTS_BAND("held key at 80 km/h: the lock (fraction)", S.LaggedValue(), 0.03, 0.09);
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
	HTS_BAND("standing: seconds to come back", Stand, 0.5, 2.5);
	HTS_CHECK_MSG(FastBend < Fast && Fast < Stand, "the return is quicker with the speed and with the pull of the road");
	HTS_BAND("the pull at speed in a bend: standing time / bend time", Stand / std::max(0.01, FastBend), 1.2, 3.0);
}

HTS_TEST(Steering_Self_Aligning_Torque_Of_The_Road)
{
	// the lateral force of the steered tyres acts behind the middle of the patch (pneumatic trail 0.05-0.12 m for truck tyres, memory: Wong, Gillespie) and turns the wheel back: it opposes the steering, grows with
	// the lateral acceleration, and falls away towards the limit of the tyre (the steering goes light). On a wet road (mu 0.6): there the tyres reach their limit before the laden truck reaches its rollover
	// threshold; on dry asphalt a laden truck rolls before its tyres slide (the truck tyre keeps its cornering grip under load: TMeasy truck set), so "light at the limit" is a wet-road feel
	const Spec S0 = MakeKrazSpec(true);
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
		T.S = MakeKrazSpec(true);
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
