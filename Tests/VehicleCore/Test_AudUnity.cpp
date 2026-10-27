// The Unity project's truck sound, ported (Vehicle/Core/HtsAudUnity.h): the layer crossfade, pitch and low-pass maths of TruckAudio.cs with the numbers of TruckSound_Diesel6.asset
// (every expected value below is worked out by hand from those two files), the start (starter loop, catch from 0.55 s, the layers fading in behind), the key-off (stop recording,
// 1.25 s fade), the one-shots (air puff on a shift between forward gears and on the turbo dump, the release hiss, the horn, the beeper), the procedural layers' levels, hostile input.
// The voice with the real recordings: Test_AudUnityMix.cpp.
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudUnity.h"

#include <cmath>
#include <limits>
#include <string>

using namespace HtsAud;

namespace
{
	UnityFrameIn UnFrame(float Rpm, float Throttle, float Load, bool bRunning = true, bool bInGear = true)
	{
		UnityFrameIn F; F.Dt = 1.f / 60.f; F.Rpm = Rpm; F.Throttle = Throttle; F.EngineLoad = Load; F.bRunning = bRunning; F.bInGear = bInGear; F.Gear = bInGear ? 2 : 0;
		return F;
	}

	/** Runs Seconds of the same frame. */
	const UnityParams& UnHold(UnityState& S, UnityFrameIn F, float Seconds)
	{
		for (int I = 0; I < static_cast<int>(Seconds * 60.f); ++I) S.Update(F);
		return S.Out();
	}
}

HTS_TEST(AudUnity_Diesel6_Is_The_Unity_Asset)
{
	const UnityProfile P = UnityDiesel6();
	HTS_REQUIRE(P.NumLayers == 4);
	// idle: EngineIdle_Loop 0.9, out 900-1300, recorded 650, pitch 0.55-2, load 0.5
	HTS_CHECK(P.LayerClip[0] == UnityClip::Idle && P.Layer[0].Volume == 0.9f && P.Layer[0].FadeOut0 == 900.f && P.Layer[0].FadeOut1 == 1300.f && P.Layer[0].RecordedRpm == 650.f && P.Layer[0].Load == 0.5f);
	// coast: EngineRun_Loop 0.6, in 800-1100, 1500, load 0.15
	HTS_CHECK(P.LayerClip[1] == UnityClip::Run && P.Layer[1].Volume == 0.6f && P.Layer[1].FadeIn0 == 800.f && P.Layer[1].FadeIn1 == 1100.f && P.Layer[1].RecordedRpm == 1500.f && P.Layer[1].Load == 0.15f);
	// load low: EngineLoad_Loop 1.0, in 700-1050, out 1700-2100, 1300, load 0.85
	HTS_CHECK(P.LayerClip[2] == UnityClip::Load && P.Layer[2].Volume == 1.f && P.Layer[2].FadeIn1 == 1050.f && P.Layer[2].FadeOut0 == 1700.f && P.Layer[2].RecordedRpm == 1300.f && P.Layer[2].Load == 0.85f);
	// load high: EngineMid_Loop 0.9, in 1300-1750, 1800, load 0.7
	HTS_CHECK(P.LayerClip[3] == UnityClip::Mid && P.Layer[3].Volume == 0.9f && P.Layer[3].FadeIn0 == 1300.f && P.Layer[3].FadeIn1 == 1750.f && P.Layer[3].RecordedRpm == 1800.f && P.Layer[3].Load == 0.7f);
	for (int K = 0; K < 4; ++K) HTS_CHECK(P.Layer[K].PitchMin == 0.55f && P.Layer[K].PitchMax == 2.f);
	HTS_CHECK(P.LowPassClosed == 900.f && P.LowPassOpen == 4500.f && P.CatchSeconds == 0.55f);
	HTS_CHECK(P.TurboWhistle == 0.25f && P.ExhaustBrake == 0.6f && P.RoadRoar == 0.15f && P.Wind == 0.12f);
}

HTS_TEST(AudUnity_Layer_Gains_As_TruckAudio_Computes_Them)
{
	const UnityProfile P = UnityDiesel6();
	auto G = [&](int K, float Rpm, float Load) { return UnityLayerGain(P.Layer[K], Rpm, Load); };
	// 650 rpm: only the idle, whatever the load (load 0.5 = always)
	HTS_CHECK_NEAR(G(0, 650.f, 0.f), 0.9f, 1e-5f); HTS_CHECK_NEAR(G(0, 650.f, 1.f), 0.9f, 1e-5f);
	HTS_CHECK_NEAR(G(1, 650.f, 0.f), 0.f, 1e-6f); HTS_CHECK_NEAR(G(2, 650.f, 1.f), 0.f, 1e-6f); HTS_CHECK_NEAR(G(3, 650.f, 1.f), 0.f, 1e-6f);
	// 1100 rpm: the idle half out (1 - 200/400), coast fully in; load low (700-1050) fully in
	HTS_CHECK_NEAR(G(0, 1100.f, 0.f), 0.45f, 1e-5f);
	// 1500 rpm full load: coast 0.6 x lerp(0.15, 1, lerp(1, 0, 0.7)) = 0.6 x 0.405; load low 1.0; load high 0.9 x (200/450) x 1
	HTS_CHECK_NEAR(G(1, 1500.f, 1.f), 0.6f * 0.405f, 1e-5f);
	HTS_CHECK_NEAR(G(2, 1500.f, 1.f), 1.f, 1e-5f);
	HTS_CHECK_NEAR(G(3, 1500.f, 1.f), 0.9f * 200.f / 450.f, 1e-5f);
	// 1500 rpm coasting: coast 0.6 x 1, load low 1 x lerp(0.15, 1, lerp(1, 0, 0.7)) = 0.405, load high 0.4 x lerp(0.15, 1, lerp(1, 0, 0.4) = 0.6) = 0.4 x 0.66
	HTS_CHECK_NEAR(G(1, 1500.f, 0.f), 0.6f, 1e-5f);
	HTS_CHECK_NEAR(G(2, 1500.f, 0.f), 0.405f, 1e-5f);
	HTS_CHECK_NEAR(G(3, 1500.f, 0.f), 0.9f * 200.f / 450.f * 0.66f, 1e-5f);
	// 1900 rpm: load low half out (1700-2100)
	HTS_CHECK_NEAR(G(2, 1900.f, 1.f), 0.5f, 1e-5f);
	// a step layer: fade-in band of zero width switches on at its rpm
	UnityLayer Step; Step.FadeIn0 = 1000.f; Step.FadeIn1 = 1000.f;
	HTS_CHECK(UnityLayerGain(Step, 999.f, 0.5f) == 0.f && UnityLayerGain(Step, 1000.f, 0.5f) == 1.f);
}

HTS_TEST(AudUnity_Pitch_And_Low_Pass)
{
	const UnityProfile P = UnityDiesel6();
	HTS_CHECK_NEAR(UnityLayerPitch(P.Layer[0], 650.f), 1.f, 1e-6f);
	HTS_CHECK_NEAR(UnityLayerPitch(P.Layer[0], 975.f), 1.5f, 1e-6f);
	HTS_CHECK_NEAR(UnityLayerPitch(P.Layer[0], 2600.f), 2.f, 1e-6f);        // clamp
	HTS_CHECK_NEAR(UnityLayerPitch(P.Layer[3], 600.f), 0.55f, 1e-6f);       // clamp below
	HTS_CHECK_NEAR(UnityLayerPitch(P.Layer[2], 1950.f), 1.5f, 1e-6f);
	HTS_CHECK_NEAR(UnityLowPassHz(P, 0.f, 0.f), 900.f, 1e-3f);
	HTS_CHECK_NEAR(UnityLowPassHz(P, 1.f, 0.f), 4500.f, 1e-3f);
	HTS_CHECK_NEAR(UnityLowPassHz(P, 0.2f, 1.f), 900.f + 3600.f * 0.6f, 1e-3f);   // max(load, throttle x 0.6)
}

HTS_TEST(AudUnity_Smoothing_Of_Rpm_And_Load)
{
	UnityState S;
	S.Update(UnFrame(650.f, 0.f, 0.f));
	HTS_CHECK_NEAR(S.RpmSmooth(), 650.f, 1e-3f);                           // the first frame takes the rpm as it is
	// a step to 1650: after 0.08 s (the smoothing) 63 % of the way, as Lerp with 1 - exp(-dt / 0.08)
	for (int I = 0; I < 5; ++I) S.Update(UnFrame(1650.f, 1.f, 1.f));      // 5 frames = 0.0833 s
	HTS_CHECK_NEAR(S.RpmSmooth(), 650.f + 1000.f * (1.f - std::exp(-5.f / 60.f / 0.08f)), 1.f);
	// the load: k x 0.6
	HTS_CHECK_NEAR(S.LoadSmooth(), 1.f - std::pow(1.f - 0.6f * (1.f - std::exp(-1.f / 60.f / 0.08f)), 5.f), 1e-3f);
	// out of gear the load is the pedal x 0.4
	UnityState N;
	UnHold(N, UnFrame(900.f, 1.f, 1.f, true, false), 3.f);
	HTS_CHECK_NEAR(N.LoadSmooth(), 0.4f, 1e-3f);
}

HTS_TEST(AudUnity_The_Start_Starter_Catch_And_The_Layers_Behind)
{
	UnityState S;
	UnityFrameIn Off = UnFrame(0.f, 0.f, 0.f, false, false);
	UnHold(S, Off, 0.5f);
	HTS_CHECK(S.Out().StarterGain == 0.f && S.Out().LayerGain[0] == 0.f);
	// the key turned: the starter loop at 0.8 x Sfx
	UnityFrameIn Crank = Off; Crank.bStarter = true; Crank.Rpm = 230.f;
	S.Update(Crank);
	HTS_CHECK_NEAR(S.Out().StarterGain, 0.8f * UnitySfx, 1e-6f);
	const uint32_t Catch0 = S.Out().CatchCount;
	UnHold(S, Crank, 1.2f);
	HTS_CHECK_NEAR(S.Out().StarterGain, 0.8f * UnitySfx, 1e-6f);
	// it fires: the starter stops, the start recording plays from its catch point, the layers come in behind at 0.8 a second from -0.5 (silent for 0.625 s after the crank)
	UnityFrameIn Run = UnFrame(812.f, 0.f, 0.f, true, false); Run.bStarter = true;
	S.Update(Run);
	HTS_CHECK_EQ(S.Out().CatchCount, Catch0 + 1u);
	HTS_CHECK_NEAR(S.Out().CatchSeconds, 0.55f, 1e-6f);
	HTS_CHECK(S.Out().StarterGain == 0.f);
	// cranking, the fade went from -0.5 up to 0 and waited there (its target is the running engine); from the catch it rises 0.8 a second: one frame in, 0.013
	HTS_CHECK_NEAR(S.Run(), 0.8f / 60.f, 1e-4f);
	Run.bStarter = false;
	UnHold(S, Run, 0.6f);
	HTS_CHECK_NEAR(S.Run(), 0.8f * (0.6f + 1.f / 60.f), 0.02f);
	UnHold(S, Run, 0.7f);
	HTS_CHECK_NEAR(S.Run(), 1.f, 1e-6f);
	HTS_CHECK(S.Out().LayerGain[0] > 0.5f);
}

HTS_TEST(AudUnity_A_Tap_On_The_Key_Is_A_Tap)
{
	// let go after 0.1 s: the starter still runs to 0.35 s, then stops; the engine never fires: no catch, the layers stay silent
	UnityState S;
	UnityFrameIn Off = UnFrame(0.f, 0.f, 0.f, false, false);
	S.Update(Off);
	UnityFrameIn Crank = Off; Crank.bStarter = true;
	UnHold(S, Crank, 0.1f);
	UnHold(S, Off, 0.2f);
	HTS_CHECK_MSG(S.Out().StarterGain > 0.f, "stopped before 0.35 s");
	UnHold(S, Off, 0.1f);
	HTS_CHECK(S.Out().StarterGain == 0.f);
	HTS_CHECK_EQ(S.Out().CatchCount, 0u);
	HTS_CHECK(S.Out().LayerGain[0] == 0.f);
}

HTS_TEST(AudUnity_Key_Off_Plays_The_Stop_And_Fades_In_1_25_s)
{
	UnityState S;
	UnHold(S, UnFrame(650.f, 0.f, 0.f), 3.f);
	const float Idle = S.Out().LayerGain[0];
	HTS_CHECK_NEAR(Idle, 0.9f * UnityEngineVol, 1e-4f);
	const uint32_t Stop0 = S.Out().StopCount;
	UnityFrameIn Off = UnFrame(400.f, 0.f, 0.f, false, false);
	S.Update(Off);
	HTS_CHECK_EQ(S.Out().StopCount, Stop0 + 1u);
	UnHold(S, Off, 0.6f);
	HTS_CHECK_MSG(S.Out().LayerGain[0] > 0.2f * Idle && S.Out().LayerGain[0] < 0.6f * Idle, "half way through the fade: " + std::to_string(S.Out().LayerGain[0]));
	UnHold(S, Off, 0.7f);
	HTS_CHECK(S.Out().LayerGain[0] == 0.f);
	HTS_CHECK_EQ(S.Out().StopCount, Stop0 + 1u);       // once
}

HTS_TEST(AudUnity_One_Shots_Puff_Release_Horn_Beeper)
{
	UnityState S;
	UnityFrameIn F = UnFrame(1500.f, 1.f, 1.f);
	UnHold(S, F, 1.f);
	// a shift 2 -> 3: the air puff at 0.35 x Sfx; into neutral or reverse: none
	UnityFrameIn Shift = F; Shift.bShift = true; Shift.ShiftFrom = 2; Shift.ShiftTo = 3;
	uint32_t P0 = S.Out().PuffCount;
	S.Update(Shift);
	HTS_CHECK_EQ(S.Out().PuffCount, P0 + 1u);
	HTS_CHECK_NEAR(S.Out().PuffGain, 0.35f * UnitySfx, 1e-6f);
	Shift.ShiftTo = 0; P0 = S.Out().PuffCount;
	S.Update(Shift);
	HTS_CHECK_EQ(S.Out().PuffCount, P0);
	// the turbo dump: boost above 0.6, the pedal comes off: a puff at 0.25 x Sfx (a turbo only)
	UnityFrameIn T = F; T.bHasTurbo = true; T.TurboBoost = 0.8f;
	S.Update(T);
	T.Throttle = 0.f; P0 = S.Out().PuffCount;
	S.Update(T);
	HTS_CHECK_EQ(S.Out().PuffCount, P0 + 1u);
	HTS_CHECK_NEAR(S.Out().PuffGain, 0.25f * UnitySfx, 1e-6f);
	S.Update(T);
	HTS_CHECK_EQ(S.Out().PuffCount, P0 + 1u);          // once per lift
	// the brakes let go: the release hiss; the horn; reverse: the beeper at 0.5 x Sfx
	UnityFrameIn B = F; B.bBrakeReleased = true;
	const uint32_t R0 = S.Out().ReleaseCount;
	S.Update(B);
	HTS_CHECK_EQ(S.Out().ReleaseCount, R0 + 1u);
	UnityFrameIn H = F; H.bHorn = true;
	const uint32_t H0 = S.Out().HornCount;
	S.Update(H);
	HTS_CHECK_EQ(S.Out().HornCount, H0 + 1u);
	UnityFrameIn R = F; R.Gear = -1;
	S.Update(R);
	HTS_CHECK_NEAR(S.Out().BeeperGain, 0.5f * UnitySfx, 1e-6f);
	S.Update(F);
	HTS_CHECK(S.Out().BeeperGain == 0.f);
}

HTS_TEST(AudUnity_Procedural_Levels)
{
	UnityState S;
	UnityFrameIn F = UnFrame(1500.f, 1.f, 1.f);
	F.SpeedKmh = 40.f; F.bHasTurbo = true; F.TurboBoost = 0.5f;
	UnHold(S, F, 2.f);
	// roar 0.15 x speed01 (40 / 80) x Sfx; wind 0.12 x 0.5^2 x Sfx; turbo 0.25 x boost^2 x run x EngineVol, pitch 0.5 + boost
	HTS_CHECK_NEAR(S.Out().Roar, 0.15f * 0.5f * UnitySfx, 1e-5f);
	HTS_CHECK_NEAR(S.Out().Wind, 0.12f * 0.25f * UnitySfx, 1e-5f);
	HTS_CHECK_NEAR(S.Out().Turbo, 0.25f * 0.25f * UnityEngineVol, 1e-5f);
	HTS_CHECK_NEAR(S.Out().TurboPitch, 1.f, 1e-6f);
	F.bRoughSurface = true; S.Update(F);
	HTS_CHECK_NEAR(S.Out().Roar, 0.15f * 0.5f * 1.4f * UnitySfx, 1e-5f);
	// the exhaust brake: 0.6 x clamp(rpm / 1800) x EngineVol, only while it acts
	F.bEngineBrake = true; F.Throttle = 0.f; S.Update(F);
	HTS_CHECK_NEAR(S.Out().Jake, 0.6f * (1500.f / 1800.f) * UnityEngineVol, 1e-5f);
	F.bEngineBrake = false; S.Update(F);
	HTS_CHECK(S.Out().Jake == 0.f);
	F.SpeedKmh = 200.f; S.Update(F);
	HTS_CHECK_NEAR(S.Out().Wind, 0.12f * UnitySfx, 1e-5f);      // speed01 is clamped
}

HTS_TEST(AudUnity_Hostile_Frames)
{
	UnityState S;
	UnHold(S, UnFrame(650.f, 0.f, 0.f), 1.f);
	const float Nan = std::numeric_limits<float>::quiet_NaN(), Inf = std::numeric_limits<float>::infinity();
	for (float V : { Nan, Inf, -Inf, -500.f, 1e9f })
	{
		UnityFrameIn F = UnFrame(V, V, V); F.Dt = 1.f / 60.f; F.TurboBoost = V; F.SpeedKmh = V;
		S.Update(F);
		const UnityParams& O = S.Out();
		for (int K = 0; K < 4; ++K) HTS_CHECK(std::isfinite(O.LayerGain[K]) && O.LayerGain[K] >= 0.f && O.LayerGain[K] <= 2.f && std::isfinite(O.LayerPitch[K]) && O.LayerPitch[K] >= 0.5f && O.LayerPitch[K] <= 2.2f);
		HTS_CHECK(std::isfinite(O.LowPassHz) && O.LowPassHz >= 100.f && O.LowPassHz <= 20000.f);
		HTS_CHECK(std::isfinite(O.Roar) && std::isfinite(O.Wind) && std::isfinite(O.Turbo) && std::isfinite(O.Jake) && std::isfinite(O.TurboPitch));
	}
	for (float Dt : { Nan, -1.f, 0.f })
	{
		UnityFrameIn F = UnFrame(1200.f, 1.f, 1.f); F.Dt = Dt;
		const float Before = S.RpmSmooth();
		S.Update(F);
		HTS_CHECK(S.RpmSmooth() == Before || !std::isfinite(Before));
	}
	UnityFrameIn Long = UnFrame(1200.f, 1.f, 1.f); Long.Dt = 30.f;        // a hitch: taken as 0.25 s, so it moves towards 1200 without landing there in one frame
	const float Before = S.RpmSmooth();
	HTS_CHECK(Before <= 10000.f);                                           // the 1e9 rpm frames were clamped
	S.Update(Long);
	HTS_CHECK(std::isfinite(S.RpmSmooth()) && S.RpmSmooth() < Before && S.RpmSmooth() > 1200.f);
}
