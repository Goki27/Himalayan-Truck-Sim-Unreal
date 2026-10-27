// The engine start of the driver (Vehicle/Core/HtsVehIgnition.h). Producer 2026-10-27: pressing E once must not start the engine; HOLD the start key for a few seconds, the starter cranks, then the engine
// catches (the Unity behaviour he liked); the clutch must be pressed on a manual gearbox; a cold engine needs a little longer and may need a second try below freezing; a tap on E while the engine runs does
// nothing, holding it for a second stops it (a key turn). Pure sequence logic, no Unreal: the rig below plays the pawn's part (it applies the actions and lets a crank end in a catch).
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehTypes.h"
#include "Vehicle/Core/HtsVehIgnition.h"

#include <cmath>
#include <type_traits>

using namespace HtsVeh;
using namespace HtsVeh::Ignition;

namespace
{
	const double Nan = std::nan("");

	/** The pawn's part: the engine state, a crank that ends in a catch after CrankNeededS (or never, when the sequence said it will fail). */
	struct Rig
	{
		Sequence S;
		EngineView State = EngineView::Off;
		double CrankT = 0.0, Needed = 0.0;
		bool bFail = false;
		double AmbientC = 20.0, Roll = 0.9;
		bool bClutchOk = true;
		Hint LastHint = Hint::None;
		double LastProgress = 0.0;
		int Cancels = 0, Stops = 0, Begins = 0;

		void Step(double Dt, bool bKey)
		{
			if (State == EngineView::Cranking) { CrankT += Dt; if (!bFail && CrankT >= Needed) State = EngineView::Running; }     // what Engine.Update does
			In I;
			I.Dt = Dt; I.bKeyDown = bKey; I.bClutchOk = bClutchOk; I.State = State; I.AmbientC = AmbientC; I.Roll = Roll;
			const Out O = S.Update(I);
			LastHint = O.Hint;
			LastProgress = O.HoldProgress;
			if (O.Action == Act::BeginCrank) { State = EngineView::Cranking; CrankT = 0.0; Needed = O.CrankNeededS; bFail = O.bWillFail; ++Begins; }
			else if (O.Action == Act::Cancel) { State = EngineView::Off; ++Cancels; }
			else if (O.Action == Act::Stop) { State = EngineView::Off; ++Stops; }
		}
		void Hold(double Seconds, bool bKey, double Hz = 60.0) { const int N = static_cast<int>(Seconds * Hz + 0.5); for (int I = 0; I < N; ++I) Step(1.0 / Hz, bKey); }
		/** Holds the key until the engine runs (or Max seconds); returns the time it took. */
		double HoldUntilRunning(double Max, double Hz = 60.0)
		{
			double T = 0.0;
			while (State != EngineView::Running && T < Max) { Step(1.0 / Hz, true); T += 1.0 / Hz; }
			return State == EngineView::Running ? T : -1.0;
		}
	};
}

HTS_TEST(Ignition_Holding_The_Key_Cranks_Then_The_Engine_Catches)
{
	Rig R;
	const double T = R.HoldUntilRunning(10.0);
	HTS_CHECK(T >= 1.5 && T <= 2.5);                                                   // the head's 1.5-2.5 s
	HTS_CHECK(R.Begins == 1);
	// the same at other frame rates
	Rig R144;
	const double T144 = R144.HoldUntilRunning(10.0, 144.0);
	HTS_CHECK_NEAR(T, T144, 0.03);
	// while it cranks the hint says so; before the key is touched it says to hold
	Rig R2;
	R2.Step(0.016, false);
	HTS_CHECK(R2.LastHint == Hint::HoldToStart);
	R2.Step(0.016, true);
	R2.Step(0.016, true);
	HTS_CHECK(R2.State == EngineView::Cranking && R2.LastHint == Hint::Cranking);
}

HTS_TEST(Ignition_A_Tap_Does_Not_Start_The_Engine_And_An_Early_Release_Stops_The_Starter)
{
	Rig R;
	R.Hold(0.12, true);                                                                // a tap: the starter turns for a moment
	R.Hold(1.0, false);
	HTS_CHECK(R.State == EngineView::Off);
	HTS_CHECK(R.Cancels == 1);
	// released at 1.0 s: no engine, and the next try needs the whole time again
	Rig Q;
	Q.Hold(1.0, true);
	HTS_CHECK(Q.State == EngineView::Cranking);
	Q.Hold(0.2, false);
	HTS_CHECK(Q.State == EngineView::Off);
	const double T = Q.HoldUntilRunning(10.0);
	HTS_CHECK(T >= 1.5 && T <= 2.5);
}

HTS_TEST(Ignition_A_Manual_Gearbox_Needs_The_Clutch)
{
	Rig R;
	R.bClutchOk = false;
	R.Hold(5.0, true);
	HTS_CHECK(R.State == EngineView::Off && R.Begins == 0);
	HTS_CHECK(R.LastHint == Hint::ClutchRequired);
	R.Hold(0.5, false);
	HTS_CHECK(R.LastHint == Hint::ClutchRequired);                                      // the prompt is there before the key is touched, so the driver knows
	R.bClutchOk = true;
	R.Hold(0.1, false);
	HTS_CHECK(R.LastHint == Hint::HoldToStart);
	HTS_CHECK(R.HoldUntilRunning(10.0) > 0.0);
	// letting go of the clutch during the crank does not stop it (the engine is already turning)
	Rig Q;
	Q.Hold(0.5, true);
	Q.bClutchOk = false;
	const double T = Q.HoldUntilRunning(10.0);
	HTS_CHECK(T > 0.0);
}

HTS_TEST(Ignition_Running_A_Tap_Is_Nothing_Holding_A_Second_Stops_It)
{
	Rig R;
	R.HoldUntilRunning(10.0);
	R.Hold(3.0, true);                                                                 // the key is still held after the catch: it does NOT stop the engine it just started
	HTS_CHECK(R.State == EngineView::Running && R.Stops == 0);
	R.Hold(0.2, false);
	R.Hold(0.25, true); R.Hold(0.2, false);                                            // a tap
	R.Hold(0.6, true); R.Hold(0.2, false);                                             // not yet a second
	HTS_CHECK(R.State == EngineView::Running && R.Stops == 0);
	double T = 0.0;
	while (R.State == EngineView::Running && T < 3.0) { R.Step(1.0 / 60.0, true); T += 1.0 / 60.0; }
	HTS_CHECK(R.State == EngineView::Off && R.Stops == 1);
	HTS_CHECK(T >= 0.95 && T <= 1.15);
	// the hint shows the progress of the hold
	Rig P;
	P.HoldUntilRunning(10.0); P.Hold(0.2, false);
	P.Hold(0.5, true);
	HTS_CHECK(P.LastProgress > 0.4 && P.LastProgress < 0.6);
	// and the key still held after the stop does not start it again
	Rig S;
	S.HoldUntilRunning(10.0); S.Hold(0.2, false);
	S.Hold(4.0, true);
	HTS_CHECK(S.State == EngineView::Off && S.Begins == 1);
	S.Hold(0.2, false);
	HTS_CHECK(S.HoldUntilRunning(10.0) > 0.0);
}

HTS_TEST(Ignition_A_Cold_Engine_Cranks_Longer_And_Below_Freezing_May_Need_A_Second_Try)
{
	Rig Warm;
	Warm.AmbientC = 25.0;
	const double TW = Warm.HoldUntilRunning(10.0);
	Rig Cool;
	Cool.AmbientC = 5.0;
	const double TC = Cool.HoldUntilRunning(10.0);
	Rig Frozen;
	Frozen.AmbientC = -10.0; Frozen.Roll = 0.9;
	const double TF = Frozen.HoldUntilRunning(10.0);
	HTS_CHECK(TW < TC && TC < TF);
	HTS_CHECK(TF <= 2.6 && TW >= 1.5);
	// below freezing with a bad roll: the starter turns for a few seconds, the engine does not catch, the hint says so; the key must be released and held again
	Rig R;
	R.AmbientC = -8.0; R.Roll = 0.1;
	R.Hold(6.0, true);
	HTS_CHECK(R.State == EngineView::Off && R.Begins == 1 && R.LastHint == Hint::DidNotCatch);
	R.Hold(0.3, false);
	R.Roll = 0.9;
	HTS_CHECK(R.HoldUntilRunning(10.0) > 0.0);                                           // the second try catches
	// above freezing a bad roll changes nothing
	Rig W;
	W.AmbientC = 12.0; W.Roll = 0.0;
	HTS_CHECK(W.HoldUntilRunning(10.0) > 0.0);
}

HTS_TEST(Ignition_The_Ready_To_Drive_Crank_Is_Not_Cancelled_By_A_Key_That_Is_Up)
{
	// StartReadyToDrive puts the engine into Cranking by itself: this sequence did not start it and must leave it alone
	Sequence S;
	In I;
	I.Dt = 0.016; I.bKeyDown = false; I.bClutchOk = true; I.State = EngineView::Cranking; I.AmbientC = 20.0; I.Roll = 0.9;
	for (int K = 0; K < 100; ++K) HTS_CHECK(S.Update(I).Action == Act::None);
	I.State = EngineView::Running;
	for (int K = 0; K < 100; ++K) HTS_CHECK(S.Update(I).Action == Act::None);
}

HTS_TEST(Ignition_Hostile_Input_Never_Breaks_The_Sequence)
{
	Rig R;
	R.Step(Nan, true);
	R.Step(-1.0, true);
	R.Step(1e9, true);                                                                 // a hitch: capped, one step
	HTS_CHECK(R.LastProgress >= 0.0 && R.LastProgress <= 1.0);
	// a key that bounces every frame never starts anything
	Rig B;
	for (int I = 0; I < 600; ++I) B.Step(1.0 / 60.0, I % 2 == 0);
	HTS_CHECK(B.State != EngineView::Running);
	// the state forced from outside (a script puts the engine to Running): the sequence copes, a hold of a second stops it as usual
	Rig F;
	F.State = EngineView::Running;
	F.Hold(0.3, false);
	double T = 0.0;
	while (F.State == EngineView::Running && T < 3.0) { F.Step(1.0 / 60.0, true); T += 1.0 / 60.0; }
	HTS_CHECK(F.State == EngineView::Off);
	// an ambient temperature or a roll that is not a number: treated as a mild day and a good roll
	Rig N;
	N.AmbientC = Nan; N.Roll = Nan;
	HTS_CHECK(N.HoldUntilRunning(10.0) > 0.0);
	// the progress stays in 0..1 whatever happens
	Rig P;
	for (int I = 0; I < 3000; ++I) { P.Step(1.0 / 60.0, (I / 70) % 3 != 0); HTS_CHECK(P.LastProgress >= 0.0 && P.LastProgress <= 1.0); }
}

// ---- the three transmission modes (producer 2026-10-27): Automatic, Manual (direct shifts, no clutch key) and Pure real (clutch Q + the gear keys, grinding without it) ----

HTS_TEST(Mode_T_Cycles_Automatic_Manual_Pure_Real_And_The_Index_Is_Safe)
{
	HTS_CHECK(NextMode(Mode::Automatic) == Mode::Manual);
	HTS_CHECK(NextMode(Mode::Manual) == Mode::PureReal);
	HTS_CHECK(NextMode(Mode::PureReal) == Mode::Automatic);
	Mode M = Mode::Automatic;
	for (int I = 0; I < 30; ++I) M = NextMode(M);
	HTS_CHECK(M == Mode::Automatic);                                                   // 30 presses = 10 rounds
	// the settings page stores an index: 0 automatic, 1 manual, 2 pure real; anything else is the default, manual
	HTS_CHECK(ModeFromIndex(0) == Mode::Automatic && ModeFromIndex(1) == Mode::Manual && ModeFromIndex(2) == Mode::PureReal);
	HTS_CHECK(ModeFromIndex(-1) == Mode::Manual && ModeFromIndex(3) == Mode::Manual && ModeFromIndex(1000000) == Mode::Manual);
	for (int I = 0; I < 3; ++I) HTS_CHECK(ModeIndex(ModeFromIndex(I)) == I);
}

HTS_TEST(Mode_The_Clutch_Is_Needed_To_Start_Only_In_Pure_Real)
{
	for (const bool bClutch : { false, true })
	{
		HTS_CHECK(StartClutchOk(Mode::Automatic, bClutch));
		HTS_CHECK(StartClutchOk(Mode::Manual, bClutch));                                // hold E alone: no clutch key
	}
	HTS_CHECK(!StartClutchOk(Mode::PureReal, false));
	HTS_CHECK(StartClutchOk(Mode::PureReal, true));
	// and through the sequence: Manual starts with E alone, Pure real says the clutch is required until it is pressed
	In I;
	I.Dt = 1.0 / 60.0; I.bKeyDown = true; I.State = EngineView::Off;
	I.bClutchOk = StartClutchOk(Mode::Manual, false);
	Sequence A;
	HTS_CHECK(A.Update(I).Action == Act::BeginCrank);
	I.bClutchOk = StartClutchOk(Mode::PureReal, false);
	Sequence B;
	const Out O = B.Update(I);
	HTS_CHECK(O.Action == Act::None && O.Hint == Hint::ClutchRequired);
}

HTS_TEST(Mode_Is_The_Cores_TransmissionMode)
{
	// one enum for the pawn, the HUD, the settings index and the sim (the physics core's HtsVeh::TransmissionMode); the clutch rule of a shift lives in the sim (GrindCount), not here
	static_assert(std::is_same<Mode, HtsVeh::TransmissionMode>::value, "the ignition's Mode is the core's TransmissionMode");
	HTS_CHECK(static_cast<int>(Mode::Automatic) == 0 && static_cast<int>(Mode::Manual) == 1 && static_cast<int>(Mode::PureReal) == 2);
	for (int I = 0; I < 3; ++I)
	{
		HtsVeh::DriverInput Drv;
		HtsVeh::ApplyTransmission(Drv, ModeFromIndex(I));
		HTS_CHECK(HtsVeh::TransmissionOf(Drv) == ModeFromIndex(I));                           // the core's round trip agrees with the settings index
		HTS_CHECK(Drv.bAutomatic == (I == 0) && Drv.bClutchPedal == (I == 2));
	}
}

HTS_TEST(Mode_The_Reverse_Toggle_Needs_The_Clutch_Only_In_Pure_Real)
{
	// R puts the box in reverse / first at a stop (ForceGear skips the sim's clutch rule), so Pure real asks for the pedal itself: no clutch, no toggle
	for (const bool bClutch : { false, true })
	{
		HTS_CHECK(ReverseToggleOk(Mode::Automatic, bClutch));
		HTS_CHECK(ReverseToggleOk(Mode::Manual, bClutch));
	}
	HTS_CHECK(!ReverseToggleOk(Mode::PureReal, false));
	HTS_CHECK(ReverseToggleOk(Mode::PureReal, true));
}

HTS_TEST(Mode_Names_For_The_Toast_And_The_Chip)
{
	std::string Keys[3], English[3], Chip[3];
	for (int I = 0; I < 3; ++I) { Keys[I] = ModeToastKey(ModeFromIndex(I)); English[I] = ModeToastEnglish(ModeFromIndex(I)); Chip[I] = ModeChipEnglish(ModeFromIndex(I)); }
	for (int I = 0; I < 3; ++I) for (int J = I + 1; J < 3; ++J) HTS_CHECK(Keys[I] != Keys[J] && English[I] != English[J] && Chip[I] != Chip[J]);      // each mode has its own words
	HTS_CHECK(English[0].find("AUTOMATIC") != std::string::npos);
	HTS_CHECK(English[1].find("MANUAL") != std::string::npos && English[1].find("clutch") == std::string::npos);        // the manual mode names no clutch key
	HTS_CHECK(English[2].find("PURE REAL") != std::string::npos && English[2].find("clutch") != std::string::npos);          // the real one says which key is the clutch
	for (int I = 0; I < 3; ++I) HTS_CHECK(Keys[I].rfind("hud.gearbox_", 0) == 0 && Chip[I].size() >= 4 && std::string(ModeChipKey(ModeFromIndex(I))).rfind("hud.gearbox_mode.", 0) == 0);
}
