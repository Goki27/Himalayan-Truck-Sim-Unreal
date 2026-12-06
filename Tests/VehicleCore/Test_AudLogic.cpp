// The vehicle sound logic (Vehicle/Core/HtsAudLogic.h): what the truck does -> what every layer of the sound does. Start, stall, load, engine brake, turbo, shifts, air, tyres per
// surface, wind, rattle, the camera views and the weather hooks.
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudLogic.h"

#include <cmath>

using namespace HtsAud;

namespace
{
	constexpr double Dt = 1.0 / 60.0;

	AudioIn Running(double Rpm, double Throttle = 0.0, int Gear = 1, double Speed = 0.0)
	{
		AudioIn In;
		In.bIgnition = true; In.Rpm = Rpm; In.Throttle = Throttle; In.Gear = Gear; In.SpeedMs = Speed; In.bParkingBrake = false;
		In.NumWheels = 6;
		for (int I = 0; I < 6; ++I) { In.Wheels[I].bContact = true; In.Wheels[I].Sound = TyreSound::Asphalt; }
		return In;
	}

	const AudioOut& Run(VehicleAudioLogic& L, const AudioIn& In, double Seconds)
	{
		for (double T = 0.0; T < Seconds - 1e-9; T += Dt) L.Update(In, Dt);
		return L.Out();
	}

	/** Runs Seconds and counts the frames on which the event F fired. */
	template <class Fn>
	int CountEvents(VehicleAudioLogic& L, const AudioIn& In, double Seconds, Fn F)
	{
		int N = 0;
		for (double T = 0.0; T < Seconds - 1e-9; T += Dt) if (F(L.Update(In, Dt).Events)) ++N;
		return N;
	}
}

HTS_TEST(Aud_Silent_With_The_Engine_Off)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;                                            // ignition off, rpm 0, standing
	const AudioOut& O = Run(L, In, 2.0);
	HTS_CHECK(O.Synth.EngineGain < 1e-3f);
	HTS_CHECK(O.Synth.Fire < 1e-3f);
	for (float G : O.LoopGain) HTS_CHECK(G < 1e-3f);
	HTS_CHECK(!O.bEngineRunning);
	HTS_CHECK(O.Synth.Tyre[0] < 1e-3f);
}

HTS_TEST(Aud_Start_Cranks_Then_Catches_Once)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	Run(L, In, 0.5);
	In.bStarter = true; In.bIgnition = true; In.Rpm = 180.0;  // the starter turns the engine, below the catch rpm
	int StarterOn = 0, Catch = 0;
	for (int I = 0; I < 60; ++I) { const AudioOut& O = L.Update(In, Dt); StarterOn += O.Events.StarterOn; Catch += O.Events.Catch; }
	HTS_CHECK_EQ(StarterOn, 1);
	HTS_CHECK_EQ(Catch, 0);
	HTS_CHECK(L.Out().Synth.Fire < 0.2f);                 // cranking: compression pulses, no firing
	HTS_CHECK(L.Out().Synth.EngineGain > 0.05f);          // but the engine is heard turning
	HTS_CHECK(L.Out().Synth.StarterGain > 0.2f);
	HTS_CHECK(L.Out().StarterLoopGain > 0.2f);
	In.Rpm = 450.0;                                         // it fires: the rpm runs up past the catch rpm
	for (int I = 0; I < 30; ++I) Catch += L.Update(In, Dt).Events.Catch;
	In.bStarter = false; In.Rpm = 700.0;
	int Off = 0;
	for (int I = 0; I < 120; ++I) { const AudioOut& O = L.Update(In, Dt); Catch += O.Events.Catch; Off += O.Events.StarterOff; }
	HTS_CHECK_EQ(Catch, 1);
	HTS_CHECK_EQ(Off, 1);
	HTS_CHECK(L.Out().bEngineRunning);
	HTS_CHECK(L.Out().Synth.Fire > 0.9f);
	HTS_CHECK(L.Out().StarterLoopGain < 0.05f);
	HTS_CHECK(L.Out().Synth.Rough < 0.2f);                // the catch is rough for a moment, then it settles
}

HTS_TEST(Aud_Key_Off_Stalls_Once_And_Fades)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(650.0, 0.0, 0);
	Run(L, In, 2.0);
	HTS_CHECK(L.Out().bEngineRunning);
	In.bIgnition = false;
	int Stall = 0;
	for (int I = 0; I < 240; ++I)
	{
		In.Rpm = std::max(0.0, 650.0 - 250.0 * I * Dt);      // the engine runs down
		Stall += L.Update(In, Dt).Events.Stall;
	}
	HTS_CHECK_EQ(Stall, 1);
	HTS_CHECK(L.Out().Synth.Fire < 0.05f);
	HTS_CHECK(L.Out().Synth.EngineGain < 0.02f);
	HTS_CHECK(!L.Out().bEngineRunning);
}

HTS_TEST(Aud_Stall_Below_The_Idle_With_The_Key_On)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(650.0, 0.0, 1);
	Run(L, In, 1.0);
	int Stall = 0;
	for (int I = 0; I < 120; ++I) { In.Rpm = std::max(0.0, 650.0 - 600.0 * I * Dt); Stall += L.Update(In, Dt).Events.Stall; }   // lugged to a stop in gear
	HTS_CHECK_EQ(Stall, 1);
	HTS_CHECK(!L.Out().bEngineRunning);
}

HTS_TEST(Aud_Starter_Key_Spam_Is_Bounded)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;
	In.bIgnition = true; In.Rpm = 150.0;
	int On = 0, Off = 0;
	for (int I = 0; I < 600; ++I)                          // the key toggled every frame for 10 s
	{
		In.bStarter = (I & 1) != 0;
		const AudioOut& O = L.Update(In, Dt);
		On += O.Events.StarterOn; Off += O.Events.StarterOff;
		HTS_REQUIRE(std::isfinite(O.Synth.EngineGain) && O.Synth.EngineGain <= 1.5f);
	}
	HTS_CHECK(On <= 40);                                   // at most about 4 a second: the starter motor cannot re-engage faster
	HTS_CHECK(On >= 5);
	HTS_CHECK(Off <= On);
}

HTS_TEST(Aud_Fuel_Follows_The_Load_And_Cuts_On_Overrun_And_At_The_Governor)
{
	const EngineProfile P = MakeHeavy6();
	{
		VehicleAudioLogic L(P);
		const AudioOut& O = Run(L, Running(P.IdleRpm, 0.0, 0), 2.0);
		HTS_CHECK(O.Synth.Fuel > 0.05f && O.Synth.Fuel < 0.35f);     // the idle governor's small fuel
		HTS_CHECK(O.Synth.Fire > 0.9f);
	}
	{
		VehicleAudioLogic L(P);
		const AudioOut& O = Run(L, Running(1600.0, 1.0, 4, 10.0), 2.0);
		HTS_CHECK(O.Synth.Fuel > 0.9f);
		HTS_CHECK(O.Load > 0.9);
	}
	{
		VehicleAudioLogic L(P);
		const AudioOut& O = Run(L, Running(1600.0, 0.0, 4, 10.0), 2.0);  // coasting in gear: the fuel is cut
		HTS_CHECK(O.Synth.Fuel < 0.05f);
		HTS_CHECK(O.Synth.Fire < 0.1f);
		HTS_CHECK(O.Synth.EngineGain > 0.1f);                          // still heard: the compression pulses
	}
	{
		VehicleAudioLogic L(P);
		const AudioOut& O = Run(L, Running(P.GovernorRpm + 150.0, 1.0, 4, 20.0), 2.0);   // over the governor: the fuel goes
		HTS_CHECK(O.Synth.Fuel < 0.3f);
	}
	{
		VehicleAudioLogic L(P);
		AudioIn In = Running(1500.0, 1.0, 4, 10.0);
		In.bShifting = true;                                           // the torque gap of a shift: no load
		const AudioOut& O = Run(L, In, 1.0);
		HTS_CHECK(O.Synth.Fuel < 0.2f);
	}
}

HTS_TEST(Aud_Load_Raises_Level_And_Brightness_Of_The_Recorded_Layers)
{
	VehicleAudioLogic A(MakeHeavy6()), B(MakeHeavy6());
	const AudioOut& Light = Run(A, Running(900.0, 0.1, 4, 10.0), 2.0);        // the load loop was recorded lugging at about 640 rpm: it is heard up to about 1100
	const AudioOut& Heavy = Run(B, Running(900.0, 1.0, 4, 10.0), 2.0);
	HTS_CHECK(Heavy.LoopGain[3] > Light.LoopGain[3] + 0.2f);
	HTS_CHECK(Heavy.Synth.EngineGain > Light.Synth.EngineGain);
}

HTS_TEST(Aud_Recorded_Loops_Crossfade_With_Equal_Power_And_Follow_The_Rpm)
{
	const EngineProfile P = MakeHeavy6();
	double PrevPitch = 0.0;
	for (double R = P.IdleRpm; R <= P.GovernorRpm; R += 50.0)
	{
		VehicleAudioLogic L(P);
		const AudioOut& O = Run(L, Running(R, 0.0, 3, 8.0), 1.5);
		HTS_REQUIRE(O.LoopLevel > 0.f);
		double Power = 0.0;
		for (int I = 0; I < 3; ++I) Power += static_cast<double>(O.LoopGain[I] / O.LoopLevel) * (O.LoopGain[I] / O.LoopLevel);
		HTS_CHECK_MSG(Power < 1.03, "a crossfade never bumps the level at " + std::to_string(R) + ": " + std::to_string(Power));
		// between the idle and the run loop's recorded rpm the two cross-fade at equal power
		if (R >= L.LoopNativeRpm[0] && R <= L.LoopNativeRpm[2]) HTS_CHECK_MSG(Power > 0.97, "equal power at " + std::to_string(R) + ": " + std::to_string(Power));
		// a loop is never heard pitched beyond its window (the synthesised engine carries the rest)
		for (int I = 0; I < 4; ++I) if (O.LoopGain[I] > 0.3f * O.LoopLevel) HTS_CHECK_MSG(O.LoopPitch[I] > 0.45f && O.LoopPitch[I] < 2.0f, "loop " + std::to_string(I) + " pitch " + std::to_string(O.LoopPitch[I]));
		const double Ratio = O.LoopPitch[0] / R;
		if (PrevPitch > 0.0) HTS_CHECK_NEAR(Ratio, PrevPitch, 1e-6);  // every loop's pitch is proportional to the rpm
		PrevPitch = Ratio;
	}
}

HTS_TEST(Aud_Engine_Brake_Is_Heard_Only_Without_Throttle)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1900.0, 0.0, 5, 15.0);
	In.bEngineBrake = true;
	const AudioOut& O = Run(L, In, 1.5);
	HTS_CHECK(O.Synth.EngineBrake > 0.6f);
	HTS_CHECK(O.Synth.Fuel < 0.05f);
	VehicleAudioLogic L2(MakeHeavy6());
	AudioIn Low = In; Low.Rpm = 900.0;
	HTS_CHECK(Run(L2, Low, 1.5).Synth.EngineBrake < O.Synth.EngineBrake);   // the brake gets louder with the rpm
	In.Throttle = 0.6;
	HTS_CHECK(Run(L, In, 1.5).Synth.EngineBrake < 0.05f);
}

HTS_TEST(Aud_Turbo_Spools_With_Lag_And_Dumps_When_Lifting)
{
	EngineProfile P = MakeHeavy6();
	P.bBlowOff = true;
	VehicleAudioLogic L(P);
	AudioIn In = Running(1500.0, 1.0, 4, 10.0);
	L.Update(In, Dt);
	const float B1 = L.Update(In, Dt).Synth.Boost;
	const float B05 = Run(L, In, 0.4).Synth.Boost;
	const float B3 = Run(L, In, 3.0).Synth.Boost;
	HTS_CHECK(B1 < 0.1f);
	HTS_CHECK(B05 > B1 && B05 < 0.75f);
	HTS_CHECK(B3 > 0.85f);
	In.Throttle = 0.0;
	int Dumps = CountEvents(L, In, 1.0, [](const AudioEvents& E) { return E.BlowOff; });
	HTS_CHECK_EQ(Dumps, 1);
	HTS_CHECK(L.Out().Synth.BlowOffCount == 1u);
	// a lift at low boost does not dump
	In.Throttle = 0.25;
	Run(L, In, 3.0);
	In.Throttle = 0.0;
	HTS_CHECK_EQ(CountEvents(L, In, 1.0, [](const AudioEvents& E) { return E.BlowOff; }), 0);
	// a profile without a dump valve never dumps
	VehicleAudioLogic N(MakeHeavy6());
	AudioIn Full = Running(1500.0, 1.0, 4, 10.0);
	Run(N, Full, 3.0);
	Full.Throttle = 0.0;
	HTS_CHECK_EQ(CountEvents(N, Full, 1.0, [](const AudioEvents& E) { return E.BlowOff; }), 0);
}

HTS_TEST(Aud_Shift_Clunks_Once_Per_Gear_Change_And_Spam_Is_Bounded)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1500.0, 0.5, 2, 6.0);
	Run(L, In, 1.0);
	In.Gear = 3;
	int Shifts = CountEvents(L, In, 1.0, [](const AudioEvents& E) { return E.Shift; });
	HTS_CHECK_EQ(Shifts, 1);
	HTS_CHECK(L.Out().SampleGain > 0.f);
	// a gear change every frame (a broken box or a test): a clunk at most every 0.12 s
	int Spam = 0;
	for (int I = 0; I < 120; ++I) { In.Gear = 2 + (I & 1); Spam += L.Update(In, Dt).Events.Shift; }
	HTS_CHECK(Spam <= 18);
	HTS_CHECK(Spam >= 4);
	// the manual box's clunk is louder than the automated one's
	VehicleAudioLogic A(MakeHeavy6()), M(MakeHeavy6());
	AudioIn Ia = Running(1500.0, 0.5, 2, 6.0), Im = Ia;
	Im.bAutoBox = false;
	Run(A, Ia, 1.0); Run(M, Im, 1.0);
	Ia.Gear = Im.Gear = 3;
	double Ca = 0.0, Cm = 0.0;
	for (int I = 0; I < 30; ++I) { const AudioEvents Ea = A.Update(Ia, Dt).Events; if (Ea.Shift) Ca = Ea.Clunk; const AudioEvents Em = M.Update(Im, Dt).Events; if (Em.Shift) Cm = Em.Clunk; }
	HTS_CHECK(Cm > Ca * 1.5);
	HTS_CHECK(Ca > 0.0);
}

HTS_TEST(Aud_Gear_Whine_Follows_The_Countershaft_And_The_Direct_Gear_Is_Quiet)
{
	const EngineProfile P = MakeHeavy6();
	VehicleAudioLogic L2(P), L4(P), Ld(P);
	const AudioOut& O2 = Run(L2, Running(1500.0, 0.8, 2, 4.0), 1.5);
	const double Hz2 = O2.Synth.GearWhineHz;
	HTS_CHECK_NEAR(Hz2, 1500.0 / 60.0 * P.GearTeeth, 1.0);
	HTS_CHECK(O2.Synth.GearWhineGain > 0.f);
	const AudioOut& O4 = Run(L4, Running(1800.0, 0.8, 2, 4.0), 1.5);
	HTS_CHECK(O4.Synth.GearWhineHz > Hz2);
	const AudioOut& Od = Run(Ld, Running(1500.0, 0.8, P.TopGear, 20.0), 1.5);
	HTS_CHECK(Od.Synth.GearWhineGain < 0.25f * O2.Synth.GearWhineGain);
}

HTS_TEST(Aud_Air_Brake_Puff_After_An_Application_And_Parking_Valve)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(800.0, 0.0, 3, 5.0);
	In.Brake = 0.7;
	Run(L, In, 1.0);
	In.Brake = 0.0;
	HTS_CHECK_EQ(CountEvents(L, In, 1.0, [](const AudioEvents& E) { return E.BrakePuff; }), 1);
	HTS_CHECK(L.Out().Synth.AirHissCount >= 1u);
	// a light touch does not puff
	In.Brake = 0.15; Run(L, In, 1.0); In.Brake = 0.0;
	HTS_CHECK_EQ(CountEvents(L, In, 1.0, [](const AudioEvents& E) { return E.BrakePuff; }), 0);
	// the hand valve
	In.SpeedMs = 0.0;
	In.bParkingBrake = true;
	HTS_CHECK_EQ(CountEvents(L, In, 0.5, [](const AudioEvents& E) { return E.ParkingOn; }), 1);
	In.bParkingBrake = false;
	HTS_CHECK_EQ(CountEvents(L, In, 0.5, [](const AudioEvents& E) { return E.ParkingOff; }), 1);
}

HTS_TEST(Aud_Compressor_Unloads_When_The_Tank_Is_Full)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(700.0, 0.0, 0);
	In.AirBar = 7.0;
	Run(L, In, 0.5);
	int Unload = 0;
	for (int I = 0; I < 120; ++I) { In.AirBar = std::min(8.0, 7.0 + 0.02 * I); Unload += L.Update(In, Dt).Events.CompressorUnload; }
	HTS_CHECK_EQ(Unload, 1);
	// a full tank that stays full does not purge again
	HTS_CHECK_EQ(CountEvents(L, In, 3.0, [](const AudioEvents& E) { return E.CompressorUnload; }), 0);
}

HTS_TEST(Aud_Tyres_Sound_Per_Surface_And_Only_When_Rolling)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1000.0, 0.3, 3, 0.0);
	HTS_CHECK(Run(L, In, 1.0).Synth.Tyre[0] < 1e-3f);
	In.SpeedMs = 15.0;
	const AudioOut O = Run(L, In, 2.0);                    // a copy: the logic's output is overwritten below
	HTS_CHECK(O.Synth.Tyre[static_cast<int>(TyreSound::Asphalt)] > 0.1f);
	HTS_CHECK(O.Synth.Tyre[static_cast<int>(TyreSound::Gravel)] < 1e-3f);
	// half the wheels on gravel: both sounds
	for (int I = 0; I < 3; ++I) In.Wheels[I].Sound = TyreSound::Gravel;
	const AudioOut& G = Run(L, In, 2.0);
	HTS_CHECK(G.Synth.Tyre[static_cast<int>(TyreSound::Gravel)] > 0.05f);
	HTS_CHECK(G.Synth.Tyre[static_cast<int>(TyreSound::Asphalt)] > 0.05f);
	HTS_CHECK(G.Synth.Tyre[static_cast<int>(TyreSound::Asphalt)] < O.Synth.Tyre[static_cast<int>(TyreSound::Asphalt)]);
	// faster is louder
	VehicleAudioLogic S(MakeHeavy6()), F(MakeHeavy6());
	AudioIn Slow = Running(1000.0, 0.3, 3, 5.0), Fast = Running(1000.0, 0.3, 3, 22.0);
	HTS_CHECK(Run(F, Fast, 2.0).Synth.Tyre[0] > Run(S, Slow, 2.0).Synth.Tyre[0]);
	// wheels in the air are silent
	VehicleAudioLogic A(MakeHeavy6());
	AudioIn Air = Running(1000.0, 0.3, 3, 15.0);
	for (int I = 0; I < 6; ++I) Air.Wheels[I].bContact = false;
	HTS_CHECK(Run(A, Air, 2.0).Synth.Tyre[0] < 1e-3f);
}

HTS_TEST(Aud_A_Wet_Road_Hisses_From_The_Weather_Or_The_Surface)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1200.0, 0.3, 4, 18.0);
	HTS_CHECK(Run(L, In, 2.0).Synth.Tyre[static_cast<int>(TyreSound::Wet)] < 1e-3f);
	In.Wetness = 1.0;
	HTS_CHECK(Run(L, In, 2.0).Synth.Tyre[static_cast<int>(TyreSound::Wet)] > 0.1f);
	VehicleAudioLogic W(MakeHeavy6());
	AudioIn S = Running(1200.0, 0.3, 4, 18.0);
	for (int I = 0; I < 6; ++I) S.Wheels[I].Sound = TyreSound::Wet;
	HTS_CHECK(Run(W, S, 2.0).Synth.Tyre[static_cast<int>(TyreSound::Wet)] > 0.1f);
}

HTS_TEST(Aud_Skid_From_Slip_Locked_Or_Spinning_Wheels)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1200.0, 0.3, 4, 12.0);
	HTS_CHECK(Run(L, In, 1.0).Synth.Skid < 1e-3f);
	for (int I = 0; I < 6; ++I) In.Wheels[I].SlipAngle = 0.25;
	HTS_CHECK(Run(L, In, 1.0).Synth.Skid > 0.2f);
	VehicleAudioLogic K(MakeHeavy6());
	AudioIn Lk = Running(1200.0, 0.0, 4, 12.0);
	for (int I = 0; I < 6; ++I) Lk.Wheels[I].bLocked = true;
	HTS_CHECK(Run(K, Lk, 1.0).Synth.Skid > 0.3f);
	// gravel scrubs more quietly than asphalt squeals
	VehicleAudioLogic G(MakeHeavy6());
	AudioIn Gr = Lk;
	for (int I = 0; I < 6; ++I) Gr.Wheels[I].Sound = TyreSound::Gravel;
	HTS_CHECK(Run(G, Gr, 1.0).Synth.Skid < K.Out().Synth.Skid);
}

HTS_TEST(Aud_Wind_Grows_With_Speed_And_The_Cab_Shuts_It_Out)
{
	VehicleAudioLogic A(MakeHeavy6()), B(MakeHeavy6()), C(MakeHeavy6());
	const float Slow = Run(A, Running(1000.0, 0.3, 3, 5.0), 2.0).Synth.Wind;
	AudioIn Fast = Running(1500.0, 0.3, 6, 22.0);
	const float Out = Run(B, Fast, 2.0).Synth.Wind;
	Fast.View = 1;
	const float In = Run(C, Fast, 2.0).Synth.Wind;
	HTS_CHECK(Out > Slow + 0.1f);
	HTS_CHECK(In < Out * 0.6f);
	HTS_CHECK(B.Out().Synth.WindHz > A.Out().Synth.WindHz);
}

HTS_TEST(Aud_The_Driver_View_Is_Inside_The_Cab_And_The_Change_Is_Smooth)
{
	HTS_CHECK(ViewMixOf(1).bInterior);
	for (int V = 2; V <= 7; ++V) HTS_CHECK(!ViewMixOf(V).bInterior);
	HTS_CHECK(ViewMixOf(3).DistanceM > ViewMixOf(2).DistanceM);
	HTS_CHECK(!ViewMixOf(0).bInterior && !ViewMixOf(99).bInterior);
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1200.0, 0.5, 4, 10.0);
	Run(L, In, 1.0);
	HTS_CHECK(L.Out().Synth.Interior < 0.01f);
	HTS_CHECK(L.Out().SampleLowpassHz > 15000.f);
	In.View = 1;
	const float First = L.Update(In, Dt).Synth.Interior;
	HTS_CHECK(First > 0.f && First < 0.5f);                // blends, no cut
	Run(L, In, 1.0);
	HTS_CHECK(L.Out().Synth.Interior > 0.99f);
	HTS_CHECK(L.Out().SampleLowpassHz < 4000.f);
	HTS_CHECK(L.Out().Synth.DistanceGain > 0.99f);
	// a far view is quieter and duller than a near one
	VehicleAudioLogic N(MakeHeavy6()), F(MakeHeavy6());
	AudioIn Near = Running(1200.0, 0.5, 4, 10.0), Far = Near;
	Near.View = 2; Far.View = 3;
	Run(N, Near, 1.5); Run(F, Far, 1.5);
	HTS_CHECK(F.Out().Synth.DistanceGain < N.Out().Synth.DistanceGain);
}

HTS_TEST(Aud_Rough_Road_Rattles_An_Empty_Body_More_And_Thumps_Are_Bounded)
{
	auto Rough = [](double Cargo) {
		VehicleAudioLogic L(MakeHeavy6());
		AudioIn In = Running(1200.0, 0.4, 3, 8.0);
		In.CargoFraction = Cargo;
		for (int I = 0; I < 180; ++I) { In.AccelZ = (I % 4 < 2 ? 3.0 : -3.0); L.Update(In, Dt); }
		return L.Out().Synth.Rattle;
	};
	const float Empty = Rough(0.0), Laden = Rough(1.0);
	HTS_CHECK(Empty > 0.2f);
	HTS_CHECK(Laden < Empty);
	VehicleAudioLogic S(MakeHeavy6());
	AudioIn Smooth = Running(1200.0, 0.4, 3, 8.0);
	HTS_CHECK(Run(S, Smooth, 3.0).Synth.Rattle < 0.02f);
	// a pothole every frame: a thump at most every 0.15 s
	VehicleAudioLogic T(MakeHeavy6());
	AudioIn In = Running(1200.0, 0.4, 3, 8.0);
	int Thumps = 0;
	for (int I = 0; I < 120; ++I) { In.AccelZ = (I & 1) ? 25.0 : -25.0; Thumps += T.Update(In, Dt).Events.BodyThump; }
	HTS_CHECK(Thumps >= 3 && Thumps <= 15);
}

HTS_TEST(Aud_Reverse_Alert_Plays_Only_In_Reverse_With_The_Engine_On)
{
	EngineProfile P = MakeHeavy6();
	P.Reverse = ReverseAlert::Beeper;
	VehicleAudioLogic B(P);
	AudioIn In = Running(700.0, 0.2, -1, -1.0);
	HTS_CHECK(Run(B, In, 0.5).BeeperGain > 0.2f);
	HTS_CHECK(B.Out().Synth.JingleGain < 1e-3f);
	In.Gear = 1;
	HTS_CHECK(Run(B, In, 0.5).BeeperGain < 1e-3f);
	P.Reverse = ReverseAlert::Jingle;
	VehicleAudioLogic J(P);
	AudioIn R = Running(700.0, 0.2, -1, -1.0);
	HTS_CHECK(Run(J, R, 1.0).Synth.JingleGain > 0.2f);
	HTS_CHECK(J.Out().BeeperGain < 1e-3f);
	R.bIgnition = false; R.Rpm = 0.0;
	HTS_CHECK(Run(J, R, 3.0).Synth.JingleGain < 1e-3f);
}

HTS_TEST(Aud_Brake_Squeal_At_Walking_Pace_And_Hot_Brakes_Squeal_Higher)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(800.0, 0.0, 2, 1.8);
	In.Brake = 0.8;
	const AudioOut& O = Run(L, In, 1.0);
	HTS_CHECK(O.SquealGain > 0.1f);
	In.SpeedMs = 20.0;
	HTS_CHECK(Run(L, In, 2.0).SquealGain < 0.02f);
	VehicleAudioLogic C(MakeHeavy6()), H(MakeHeavy6());
	AudioIn Cold = Running(800.0, 0.0, 2, 1.8), Hot = Cold;
	Cold.Brake = Hot.Brake = 0.8;
	Hot.BrakeTempC = 400.0;
	HTS_CHECK(Run(H, Hot, 1.0).SquealPitch > Run(C, Cold, 1.0).SquealPitch);
}

HTS_TEST(Aud_Retarder_Whine_With_Level_And_Speed)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(1500.0, 0.0, 6, 18.0);
	HTS_CHECK(Run(L, In, 1.0).Synth.RetarderGain < 1e-3f);
	In.RetarderLevel = 1.0;
	const AudioOut& O = Run(L, In, 1.0);
	HTS_CHECK(O.Synth.RetarderGain > 0.1f);
	const float Hz = O.Synth.RetarderHz;
	In.SpeedMs = 9.0;
	HTS_CHECK(Run(L, In, 1.0).Synth.RetarderHz < Hz);
}

HTS_TEST(Aud_Weather_Hooks_Rain_And_Delayed_Thunder)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In = Running(700.0, 0.0, 0);
	HTS_CHECK(Run(L, In, 1.0).Synth.Rain < 1e-3f);
	In.RainMmH = 20.0;
	const float Out = Run(L, In, 2.0).Synth.Rain;
	HTS_CHECK(Out > 0.2f);
	In.bCovered = true;
	HTS_CHECK(Run(L, In, 2.0).Synth.Rain < Out * 0.3f);
	// thunder 1,715 m away arrives after 5 s
	VehicleAudioLogic T(MakeHeavy6());
	AudioIn Q = Running(700.0, 0.0, 0);
	T.Thunder(1715.0);
	Run(T, Q, 4.8);
	HTS_CHECK_EQ(T.Out().Synth.ThunderCount, 0u);
	Run(T, Q, 0.5);
	HTS_CHECK_EQ(T.Out().Synth.ThunderCount, 1u);
	HTS_CHECK(T.Out().Synth.ThunderGain > 0.f && T.Out().Synth.ThunderGain <= 1.f);
	HTS_CHECK(T.Out().Synth.ThunderLowpassHz < 14000.f);
	T.Thunder(std::nan(""));                               // a broken distance is ignored
	T.Thunder(-50.0);                                      // a flash on top of us: no delay
	Run(T, Q, 0.1);
	HTS_CHECK_EQ(T.Out().Synth.ThunderCount, 2u);
}

HTS_TEST(Aud_Debug_Hold_Pins_The_Engine)
{
	VehicleAudioLogic L(MakeHeavy6());
	AudioIn In;                                            // the truck is off
	L.Hold(1800.0, 0.8);
	const AudioOut& O = Run(L, In, 2.0);
	HTS_CHECK_NEAR(O.Synth.Rpm, 1800.0, 1.0);
	HTS_CHECK(O.Synth.Fuel > 0.7f);
	HTS_CHECK(O.Synth.EngineGain > 0.1f);
	L.Hold(0.0, 0.0);
	HTS_CHECK(Run(L, In, 3.0).Synth.EngineGain < 0.02f);
}

HTS_TEST(Aud_Surface_Map_And_Doppler_And_Distance)
{
	HTS_CHECK(TyreSoundOfSurface(0) == TyreSound::Asphalt);
	HTS_CHECK(TyreSoundOfSurface(1) == TyreSound::Wet);
	HTS_CHECK(TyreSoundOfSurface(4) == TyreSound::Gravel);
	HTS_CHECK(TyreSoundOfSurface(5) == TyreSound::Dirt);
	HTS_CHECK(TyreSoundOfSurface(6) == TyreSound::Mud);
	HTS_CHECK(TyreSoundOfSurface(10) == TyreSound::Mud);
	HTS_CHECK(TyreSoundOfSurface(-3) == TyreSound::Asphalt);
	HTS_CHECK(TyreSoundOfSurface(999) == TyreSound::Asphalt);
	HTS_CHECK_NEAR(DopplerFactor(0.0, 20.0), 343.0 / 323.0, 1e-9);
	HTS_CHECK_NEAR(DopplerFactor(0.0, -20.0), 343.0 / 363.0, 1e-9);
	HTS_CHECK_NEAR(DopplerFactor(10.0, 0.0), 353.0 / 343.0, 1e-9);
	HTS_CHECK(DopplerFactor(0.0, 1000.0) <= 2.0);
	HTS_CHECK(DopplerFactor(std::nan(""), 0.0) == 1.0);
	HTS_CHECK_NEAR(DistanceGain(5.0, 10.0, 200.0), 1.0, 1e-9);
	HTS_CHECK_NEAR(DistanceGain(20.0, 10.0, 200.0), 0.5, 1e-9);
	HTS_CHECK(DistanceGain(250.0, 10.0, 200.0) == 0.0);
	HTS_CHECK(DistanceGain(std::nan(""), 10.0, 200.0) == 0.0);
	HTS_CHECK(AirLowpassHz(1.0) > 15000.0);
	HTS_CHECK(AirLowpassHz(300.0) < 6000.0);
	HTS_CHECK(AirLowpassHz(300.0) > 2000.0);
}

HTS_TEST(Aud_Profiles_Are_Sane)
{
	for (const EngineProfile& P : { MakeHeavy6(), MakeMedium4() })
	{
		HTS_CHECK(P.Cylinders == 4 || P.Cylinders == 6);
		HTS_CHECK(P.IdleRpm > 450.0 && P.IdleRpm < 900.0);
		HTS_CHECK(P.GovernorRpm > P.IdleRpm * 2.5);
		for (double F : P.ExhaustFormantHz) HTS_CHECK(F > 30.0 && F < 2000.0);
	}
	HTS_CHECK(MakeMedium4().GovernorRpm > MakeHeavy6().GovernorRpm);
}

HTS_TEST(Aud_Unity_Mix_Is_Silent_With_The_Engine_Off_Standing)
{
	// the producer heard a loop before the truck was started: with the Unity mix every layer, roar, wind, turbo and jake gain must be zero at the key-off standstill
	VehicleAudioLogic L(MakeHeavy6());
	L.bUnityStyle = true;
	AudioIn In;                                            // ignition off, rpm 0, standing
	const AudioOut& O = Run(L, In, 3.0);
	const UnityParams& U = O.Synth.Unity;
	for (int I = 0; I < UnityMaxLayers; ++I) HTS_CHECK_MSG(U.LayerGain[I] < 1e-3f, "layer " + std::to_string(I) + " " + std::to_string(U.LayerGain[I]));
	HTS_CHECK_MSG(U.Roar < 1e-3f, "roar " + std::to_string(U.Roar));
	HTS_CHECK_MSG(U.Wind < 1e-3f, "wind " + std::to_string(U.Wind));
	HTS_CHECK_MSG(U.Turbo < 1e-3f, "turbo " + std::to_string(U.Turbo));
	HTS_CHECK_MSG(U.Jake < 1e-3f, "jake " + std::to_string(U.Jake));
	HTS_CHECK(U.StarterGain < 1e-3f && U.BeeperGain < 1e-3f);
}
