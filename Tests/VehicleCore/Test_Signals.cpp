// The player's signals to the other road users (horn, headlight flash, high beam, indicators, hazards): the rules the traffic relies on, and what breaks them.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehSignals.h"

using namespace HtsVeh;

namespace
{
	constexpr double Dt = 1.0 / 60.0;

	/** Hold the keys for Seconds of game time; returns the time after. */
	double Hold(SignalState& S, const SignalKeys& K, double Seconds, double T0, bool bEngine = true)
	{
		double T = T0;
		for (double X = 0.0; X < Seconds - 1e-9; X += Dt) { T += Dt; S.Update(K, Dt, T, bEngine); }
		return T;
	}

	SignalKeys Horn() { SignalKeys K; K.bHornDown = true; return K; }
	SignalKeys Beam() { SignalKeys K; K.bHighBeamDown = true; return K; }
	SignalKeys None() { return SignalKeys(); }
}

HTS_TEST(Signals_Horn_Blasts_Are_Counted_By_Key_Down)
{
	SignalState S;
	double T = Hold(S, None(), 1.0, 0.0);
	HTS_CHECK_EQ(S.Get().HornBlasts, 0);
	T = Hold(S, Horn(), 1.5, T);                       // one long blast
	HTS_CHECK_EQ(S.Get().HornBlasts, 1);
	HTS_CHECK_NEAR(S.Get().HornHeldSeconds, 1.5, 0.05);
	const double First = S.Get().LastHornTime;
	T = Hold(S, None(), 0.3, T);
	HTS_CHECK_NEAR(S.Get().HornHeldSeconds, 0.0, 1e-9);
	T = Hold(S, Horn(), 0.1, T); T = Hold(S, None(), 0.1, T); T = Hold(S, Horn(), 0.1, T);      // two taps
	HTS_CHECK_EQ(S.Get().HornBlasts, 3);
	HTS_CHECK(S.Get().LastHornTime > First);
}

HTS_TEST(Signals_A_Tap_Of_The_High_Beam_Is_A_Flash_A_Hold_Is_Not)
{
	SignalState S;
	double T = Hold(S, None(), 0.5, 0.0);
	T = Hold(S, Beam(), 0.25, T);
	HTS_CHECK_EQ(S.Get().Headlights, 2);               // while it is down the beam is high
	T = Hold(S, None(), 0.1, T);
	HTS_CHECK_EQ(S.Get().Flashes, 1);
	HTS_CHECK_EQ(S.Get().Headlights, 0);
	HTS_CHECK(S.Get().LastFlashTime > 0.0);
	T = Hold(S, Beam(), 1.2, T);                       // held: a high beam, not a flash
	T = Hold(S, None(), 0.1, T);
	HTS_CHECK_EQ(S.Get().Flashes, 1);
	T = Hold(S, Beam(), 0.55, T); T = Hold(S, None(), 0.1, T);       // the limit is 0.6 s
	HTS_CHECK_EQ(S.Get().Flashes, 2);
	T = Hold(S, Beam(), 0.75, T); T = Hold(S, None(), 0.1, T);
	HTS_CHECK_EQ(S.Get().Flashes, 2);
	// the low beam is a toggle and the flash returns to it
	SignalKeys L; L.bHeadlightsPressed = true;
	S.Update(L, Dt, T += Dt, true);
	HTS_CHECK_EQ(S.Get().Headlights, 1);
	T = Hold(S, Beam(), 0.2, T);
	HTS_CHECK_EQ(S.Get().Headlights, 2);
	T = Hold(S, None(), 0.1, T);
	HTS_CHECK_EQ(S.Get().Headlights, 1);
	S.Update(L, Dt, T += Dt, true);
	HTS_CHECK_EQ(S.Get().Headlights, 0);
}

HTS_TEST(Signals_Indicators_Toggle_And_Cancel_Each_Other_Hazards_Are_Separate)
{
	SignalState S;
	double T = 0.0;
	SignalKeys Left, Right, Haz;
	Left.bIndicatorLeftPressed = true; Right.bIndicatorRightPressed = true; Haz.bHazardsPressed = true;
	S.Update(Left, Dt, T += Dt, true);  HTS_CHECK_EQ(S.Get().Indicator, -1);
	S.Update(Right, Dt, T += Dt, true); HTS_CHECK_EQ(S.Get().Indicator, 1);
	S.Update(Right, Dt, T += Dt, true); HTS_CHECK_EQ(S.Get().Indicator, 0);
	S.Update(Left, Dt, T += Dt, true);  S.Update(Left, Dt, T += Dt, true); HTS_CHECK_EQ(S.Get().Indicator, 0);
	S.Update(Haz, Dt, T += Dt, true);   HTS_CHECK(S.Get().bHazards);
	S.Update(Right, Dt, T += Dt, true); HTS_CHECK(S.Get().bHazards && S.Get().Indicator == 1);
	S.Update(Haz, Dt, T += Dt, true);   HTS_CHECK(!S.Get().bHazards);
	// both pressed in one tick: the right wins the second assignment, the state is still one of the three
	SignalKeys Both; Both.bIndicatorLeftPressed = Both.bIndicatorRightPressed = true;
	S.Update(Both, Dt, T += Dt, true);
	HTS_CHECK(S.Get().Indicator >= -1 && S.Get().Indicator <= 1);
	// the engine flag follows the caller
	S.Update(None(), Dt, T += Dt, false);
	HTS_CHECK(!S.Get().bEngineRunning);
}

HTS_TEST(Signals_Break_Key_Spam_Odd_Time_And_A_Paused_Game)
{
	// ten thousand random ticks of random keys: the counters only grow, the states stay inside their ranges
	SignalState S;
	unsigned Seed = 99;
	auto Rnd = [&Seed]() { Seed = Seed * 1664525u + 1013904223u; return static_cast<double>(Seed >> 8) / static_cast<double>(1u << 24); };
	int PrevHorn = 0, PrevFlash = 0;
	double T = 0.0;
	for (int I = 0; I < 10000; ++I)
	{
		SignalKeys K;
		K.bHornDown = Rnd() < 0.3; K.bHighBeamDown = Rnd() < 0.3; K.bHeadlightsPressed = Rnd() < 0.05;
		K.bIndicatorLeftPressed = Rnd() < 0.05; K.bIndicatorRightPressed = Rnd() < 0.05; K.bHazardsPressed = Rnd() < 0.05;
		S.Update(K, Dt, T += Dt, Rnd() < 0.5);
		const PlayerSignals& P = S.Get();
		if (P.HornBlasts < PrevHorn || P.Flashes < PrevFlash || P.Headlights < 0 || P.Headlights > 2 || P.Indicator < -1 || P.Indicator > 1 || !std::isfinite(P.HornHeldSeconds)) { HTS_FAIL("a signal state left its range at tick " + HtsTest::Show(I)); return; }
		PrevHorn = P.HornBlasts; PrevFlash = P.Flashes;
	}
	// a paused game (Dt 0) or broken time (negative, NaN, infinite) changes nothing, a key held through the pause is not counted again
	SignalState Q;
	double T2 = Hold(Q, Horn(), 0.5, 0.0);
	const PlayerSignals Before = Q.Get();
	for (const double BadDt : { 0.0, -1.0, std::nan(""), std::numeric_limits<double>::infinity() })
	{
		Q.Update(None(), BadDt, T2 + 1.0, false);
		Q.Update(Horn(), BadDt, T2 + 2.0, true);
	}
	HTS_CHECK_EQ(Q.Get().HornBlasts, Before.HornBlasts);
	HTS_CHECK_NEAR(Q.Get().HornHeldSeconds, Before.HornHeldSeconds, 1e-12);
	HTS_CHECK(Q.Get().bEngineRunning == Before.bEngineRunning);
	// the game time goes backwards (a level restart): the counters do not
	Q.Update(Horn(), Dt, 0.0, true);
	HTS_CHECK(Q.Get().HornBlasts >= Before.HornBlasts);
	// NaN game time is ignored
	Q.Update(None(), Dt, std::nan(""), true);
	HTS_CHECK(std::isfinite(Q.Get().LastHornTime));
}
