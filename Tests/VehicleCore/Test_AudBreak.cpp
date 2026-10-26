// Trying to break the vehicle sound logic: NaN and infinite inputs, negative rpm, a gear from -1 to 12 in one frame, hitches, zero and negative frame times, too many wheels, a fuzz of
// everything at once, and the cost of one frame against the budget (0.1 ms on the game thread per vehicle).
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudTraffic.h"

#include <vector>

#include <chrono>
#include <cmath>
#include <cstdint>

using namespace HtsAud;

namespace
{
	bool Sane(const AudioOut& O)
	{
		const SynthParams& S = O.Synth;
		const float Gains[] = { S.Fire, S.Fuel, S.Rough, S.EngineGain, S.EngineBrake, S.Boost, S.GearWhineGain, S.RetarderGain, S.StarterGain, S.Skid, S.Wind, S.Rain, S.Rattle, S.Creak, S.Squeal,
			S.Interior, S.DistanceGain, S.JingleGain, O.StarterLoopGain, O.BeeperGain, O.SquealGain, O.SampleGain, O.LoopGain[0], O.LoopGain[1], O.LoopGain[2], O.LoopGain[3],
			S.Tyre[0], S.Tyre[1], S.Tyre[2], S.Tyre[3], S.Tyre[4], S.AirHissGain, S.ThumpGain, S.ThunderGain };
		for (float G : Gains) if (!std::isfinite(G) || G < 0.f || G > 1.5f) return false;
		const float Freqs[] = { S.Rpm, S.GearWhineHz, S.RetarderHz, S.StarterHz, S.TyreHz, S.SkidHz, S.WindHz, S.CreakHz, S.SquealHz, S.AirLowpassHz, O.SampleLowpassHz, S.ThunderLowpassHz,
			O.LoopPitch[0], O.LoopPitch[1], O.LoopPitch[2], O.LoopPitch[3], O.SquealPitch, S.Master, S.AirHissSeconds };
		for (float F : Freqs) if (!std::isfinite(F) || F < 0.f || F > 25000.f) return false;
		for (float P : O.LoopPitch) if (P < 0.1f || P > 4.f) return false;
		return std::isfinite(O.Load) && O.Load >= 0.0 && O.Load <= 1.0;
	}

	uint64_t Mix(uint64_t& S) { S += 0x9E3779B97F4A7C15ull; uint64_t Z = S; Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull; Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull; return Z ^ (Z >> 31); }
	double Wild(uint64_t& S)
	{
		const uint64_t R = Mix(S);
		switch (R % 9)
		{
		case 0: return std::nan("");
		case 1: return INFINITY;
		case 2: return -INFINITY;
		case 3: return -1e12;
		case 4: return 1e12;
		case 5: return 0.0;
		default: return (static_cast<double>(R >> 11) / 9007199254740992.0) * 6000.0 - 1000.0;
		}
	}
}

HTS_TEST(AudBreak_NaN_And_Infinite_Inputs)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true;
	const double Bad[] = { std::nan(""), INFINITY, -INFINITY, -1e300, 1e300 };
	for (double B : Bad)
	{
		In.Rpm = B; In.Throttle = B; In.SpeedMs = B; In.Brake = B; In.BrakeTempC = B; In.AirBar = B; In.AirMaxBar = B; In.ClutchSlipRpm = B; In.AccelZ = B; In.RollRate = B; In.PitchRate = B;
		In.CargoFraction = B; In.RetarderLevel = B; In.RainMmH = B; In.Wetness = B; In.Puddle = B; In.SnowCover = B; In.WindMs = B;
		In.NumWheels = 6;
		for (int I = 0; I < 6; ++I) { In.Wheels[I].bContact = true; In.Wheels[I].SlipAngle = B; In.Wheels[I].Compression = B; }
		for (int K = 0; K < 30; ++K) HTS_REQUIRE(Sane(L.Update(In, 1.0 / 60.0)));
	}
	// and afterwards it works again
	AudioIn Ok;
	Ok.bIgnition = true; Ok.Rpm = 900.0; Ok.Throttle = 0.5;
	for (int K = 0; K < 120; ++K) L.Update(Ok, 1.0 / 60.0);
	HTS_CHECK(L.Out().bEngineRunning);
	HTS_CHECK_NEAR(L.Out().Synth.Rpm, 900.0, 5.0);
}

HTS_TEST(AudBreak_Negative_Rpm_Is_A_Stopped_Engine)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true; In.Rpm = -800.0; In.Throttle = 1.0;
	for (int K = 0; K < 120; ++K) HTS_REQUIRE(Sane(L.Update(In, 1.0 / 60.0)));
	HTS_CHECK(L.Out().Synth.Rpm >= 0.f);
	HTS_CHECK(!L.Out().bEngineRunning);
}

HTS_TEST(AudBreak_Wild_Gears_And_Wheel_Counts)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true; In.Rpm = 1200.0; In.SpeedMs = 10.0;
	const int Gears[] = { -1, 12, 0, -7, 99, INT32_MIN, INT32_MAX, 3 };
	for (int G : Gears) { In.Gear = G; for (int K = 0; K < 10; ++K) HTS_REQUIRE(Sane(L.Update(In, 1.0 / 60.0))); }
	In.NumWheels = 1000;                                     // more than the array: clamped
	HTS_REQUIRE(Sane(L.Update(In, 1.0 / 60.0)));
	In.NumWheels = -5;
	HTS_REQUIRE(Sane(L.Update(In, 1.0 / 60.0)));
	In.NumWheels = 4;
	for (int I = 0; I < 4; ++I) { In.Wheels[I].bContact = true; In.Wheels[I].Sound = static_cast<TyreSound>(77); }   // a bad enum
	HTS_REQUIRE(Sane(L.Update(In, 1.0 / 60.0)));
	EngineProfile P = MakeHeavy6();
	P.TopGear = 0; P.Cylinders = 0; P.GovernorRpm = 0.0; P.IdleRpm = -5.0; P.GearTeeth = std::nan("");   // a broken profile
	VehicleAudioLogic B(P);
	for (int K = 0; K < 60; ++K) HTS_REQUIRE(Sane(B.Update(In, 1.0 / 60.0)));
}

HTS_TEST(AudBreak_Frame_Times)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true; In.Rpm = 1000.0; In.Throttle = 0.5;
	for (int K = 0; K < 60; ++K) L.Update(In, 1.0 / 60.0);
	const AudioOut Before = L.Out();
	const double Dts[] = { 0.0, -1.0, std::nan(""), INFINITY, 1e-12, 1e9, 30.0 };
	for (double D : Dts) HTS_REQUIRE(Sane(L.Update(In, D)));
	// a zero or broken dt changes no smoothing
	VehicleAudioLogic Z(MakeHeavy6());
	for (int K = 0; K < 60; ++K) Z.Update(In, 1.0 / 60.0);
	const float G = Z.Out().Synth.EngineGain;
	AudioIn Off = In; Off.bIgnition = false; Off.Rpm = 0.0;
	for (int K = 0; K < 10; ++K) Z.Update(Off, 0.0);
	HTS_CHECK_NEAR(Z.Out().Synth.EngineGain, G, 1e-6);
	(void)Before;
}

HTS_TEST(AudBreak_Fuzz_Everything)
{
	uint64_t S = HtsTest::G.Seed;
	const int Runs = 20 * HtsTest::G.Scale;
	for (int R = 0; R < Runs; ++R)
	{
		VehicleAudioLogic L(R & 1 ? MakeHeavy6() : MakeMedium4());
		for (int F = 0; F < 300; ++F)
		{
			AudioIn In;
			In.Rpm = Wild(S); In.Throttle = Wild(S); In.SpeedMs = Wild(S); In.Gear = static_cast<int32_t>(Mix(S) % 15) - 3;
			In.bShifting = Mix(S) & 1; In.bAutoBox = Mix(S) & 1; In.bIgnition = Mix(S) & 1; In.bStarter = (Mix(S) % 5) == 0; In.bEngineBrake = Mix(S) & 1;
			In.RetarderLevel = Wild(S); In.Brake = Wild(S); In.bParkingBrake = Mix(S) & 1; In.BrakeTempC = Wild(S); In.AirBar = Wild(S); In.ClutchSlipRpm = Wild(S);
			In.AccelZ = Wild(S); In.RollRate = Wild(S); In.PitchRate = Wild(S); In.CargoFraction = Wild(S);
			In.NumWheels = static_cast<int>(Mix(S) % 30) - 2;
			for (WheelIn& W : In.Wheels) { W.bContact = Mix(S) & 1; W.Sound = static_cast<TyreSound>(Mix(S) % 8); W.SlipAngle = Wild(S); W.bLocked = Mix(S) & 1; W.bSpinning = Mix(S) & 1; W.Compression = Wild(S); }
			In.RainMmH = Wild(S); In.Wetness = Wild(S); In.Puddle = Wild(S); In.SnowCover = Wild(S); In.WindMs = Wild(S); In.bCovered = Mix(S) & 1;
			In.View = static_cast<int>(Mix(S) % 12) - 2;
			if ((Mix(S) % 50) == 0) L.Thunder(Wild(S));
			if ((Mix(S) % 80) == 0) L.Hold(Wild(S), Wild(S));
			const double Dt = (Mix(S) % 10) == 0 ? Wild(S) : 1.0 / 60.0;
			if (!Sane(L.Update(In, Dt))) { HTS_FAIL("insane output at run " + std::to_string(R) + " frame " + std::to_string(F)); return; }
		}
	}
}

HTS_TEST(AudBreak_Cost_Of_One_Frame)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true; In.Rpm = 1500.0; In.Throttle = 0.7; In.Gear = 4; In.SpeedMs = 12.0; In.NumWheels = 18; In.RainMmH = 10.0; In.Wetness = 0.6; In.View = 1;
	for (int I = 0; I < 18; ++I) { In.Wheels[I].bContact = true; In.Wheels[I].Sound = static_cast<TyreSound>(I % 5); In.Wheels[I].SlipAngle = 0.05; }
	const int N = 20000;
	double Best = 1e9;
	for (int Rep = 0; Rep < 3; ++Rep)
	{
		const auto T0 = std::chrono::steady_clock::now();
		for (int I = 0; I < N; ++I) { In.Gear = 3 + (I / 200) % 3; In.AccelZ = (I & 3) - 1.5; L.Update(In, 1.0 / 60.0); }
		Best = std::min(Best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / N);
	}
	std::printf("    sound logic: %.5f ms a frame per vehicle (budget 0.1 ms)\n", Best);
#if !defined(__SANITIZE_ADDRESS__)
	HTS_CHECK(Best < 0.02);
#endif
}

HTS_TEST(AudBreak_Synth_Odd_Rates_Profiles_And_Buffers)
{
	// sample rates the audio device may run at (and two it never should), engines of 1 and 12 cylinders, a profile full of garbage, empty and null buffers, an absurd rpm
	EngineProfile Bad = MakeHeavy6();
	Bad.Cylinders = 99; Bad.ExhaustFormantHz[0] = std::nan(""); Bad.ExhaustFormantHz[1] = -5.0; Bad.ExhaustFormantHz[2] = 1e9; Bad.ClatterHz = INFINITY; Bad.CabBoomHz = 0.0;
	Bad.TurboWhineHz = -1.0; Bad.Seed = 0;
	EngineProfile One = TrafficProfile(TrafficKind::Bike), Twelve = MakeHeavy6();
	Twelve.Cylinders = 12;
	const float Rates[] = { 8000.f, 22050.f, 44100.f, 48000.f, 96000.f, 192000.f, 0.f, -1.f, std::nanf("") };
	std::vector<float> Buf(2 * 1000);
	for (const EngineProfile* P : { &Bad, &One, &Twelve })
		for (float Rate : Rates)
			for (bool bLight : { false, true })
			{
				VehicleSynth S(*P, Rate, bLight);
				SynthParams Q;
				Q.Rpm = 11000.f; Q.Fuel = 1.f; Q.Fire = 1.f; Q.EngineGain = 1.f; Q.Master = 2.f; Q.DistanceGain = 1.f; Q.Boost = 1.f; Q.Interior = 0.5f;
				for (float& G : Q.Tyre) G = 1.f;
				Q.Wind = 1.f; Q.WindHz = 30000.f; Q.SkidHz = 30000.f; Q.Skid = 1.f; Q.GearWhineGain = 1.f; Q.GearWhineHz = 1e6f;
				bool bOk = true;
				for (int K = 0; K < 20; ++K)
				{
					S.Render(Buf.data(), 1000, Q);
					for (float V : Buf) bOk = bOk && std::isfinite(V) && std::fabs(V) <= 1.f;
				}
				S.Render(Buf.data(), 0, Q);              // nothing to do
				S.Render(nullptr, 1000, Q);              // no buffer: ignored, no crash
				S.Render(Buf.data(), -5, Q);
				HTS_CHECK_MSG(bOk, "finite and in range at " + std::to_string(Rate) + " Hz, " + std::to_string(P->Cylinders) + " cyl" + (bLight ? " light" : ""));
			}
}

HTS_TEST(AudBreak_Logic_Recovers_From_Every_View_And_Thunder_Storm)
{
	// a camera that flips view every frame, a thousand flashes at once, the debug hold toggled every frame: the output stays sane and the blend never jumps more than one frame's share
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true; In.Rpm = 1200.0; In.SpeedMs = 10.0;
	float Prev = 0.f;
	for (int F = 0; F < 600; ++F)
	{
		In.View = 1 + (F % 7);
		for (int K = 0; K < 1000 && F == 100; ++K) L.Thunder(10.0 * K);
		L.Hold((F & 1) ? 1500.0 : 0.0, 0.5);
		const AudioOut& O = L.Update(In, 1.0 / 60.0);
		HTS_REQUIRE(Sane(O));
		if (F > 0) HTS_CHECK(std::fabs(O.Synth.Interior - Prev) <= 1.0f / 60.0f / 0.3f + 1e-4f);      // the first frame takes the view as it is
		Prev = O.Synth.Interior;
	}
}
