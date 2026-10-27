// The engine start of the driver: hold the start key, the starter cranks, the engine catches; the clutch must be pressed on a manual gearbox; a cold engine cranks longer and below freezing may not catch the
// first time; a tap on the key while the engine runs does nothing, holding it for a second stops it. Plain C++ (no Unreal), tests in Tests/VehicleCore/Test_Ignition.cpp. The pawn feeds it the key, the clutch
// and the engine's state every frame and carries out the action it returns (EngineStarter keeps the state and lets a crank that was begun end in a catch).
#pragma once

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsVehStartTypes.h"

namespace HtsVeh
{
	namespace Ignition
	{
		constexpr double BaseCrankS = 1.6;       // the starter turns this long on a mild day before the engine catches (the head: 1.5-2.5 s)
		constexpr double ColdExtraS = 0.9;       // ... and this much longer at 0 degrees C or below, scaled in between from 10 degrees
		constexpr double ColdFromC = 10.0, ColdFullC = 0.0;
		constexpr double FailBelowC = 0.0;       // below this a first try may not catch ...
		constexpr double FailChance = 0.4;       // ... with this chance (the caller's Roll is below it): the starter turns FailCrankS and stops, the key must be let go and held again
		constexpr double FailCrankS = 3.0;
		constexpr double StopHoldS = 1.0;        // holding the key this long with the engine running turns it off, like a key turn

		enum class Act { None, BeginCrank, Cancel, Stop };

		struct In
		{
			double Dt = 0.0;
			bool bKeyDown = false;
			bool bClutchOk = true;               // the clutch is pressed, or the gearbox is automatic
			EngineView State = EngineView::Off;
			double AmbientC = 20.0;
			double Roll = 0.9;                   // 0..1, a fresh random number for every try (the pawn counts)
		};

		struct Out
		{
			Act Action = Act::None;
			double CrankNeededS = 0.0;           // with BeginCrank: how long the crank lasts until the catch
			bool bWillFail = false;              // with BeginCrank: it will not catch, the sequence cancels it after FailCrankS
			Hint Hint = Hint::None;
			double HoldProgress = 0.0;           // running: how far the hold to stop is, 0..1
		};

		/** How long the starter turns before the engine catches: 1.6 s on a mild day, 2.5 s at 0 degrees C or below; a temperature that is not a number is a mild day. */
		inline double CrankNeededS(double AmbientC)
		{
			if (!std::isfinite(AmbientC)) return BaseCrankS;
			return BaseCrankS + ColdExtraS * std::clamp((ColdFromC - AmbientC) / (ColdFromC - ColdFullC), 0.0, 1.0);
		}

		/** The transmission modes (producer 2026-10-27): Automatic; Manual (the driver picks the gear with two keys, the clutch is automated: no clutch key); Pure real (the clutch pedal Q is worked by the driver:
		 *  needed to start the engine and to change gear, the gearbox grinds without it). T cycles them; the settings page stores the index 0 / 1 / 2 (anything else: Manual, the default). */
		enum class Mode { Automatic, Manual, PureReal };
		inline Mode NextMode(Mode M) { return M == Mode::Automatic ? Mode::Manual : (M == Mode::Manual ? Mode::PureReal : Mode::Automatic); }
		inline Mode ModeFromIndex(int Index) { return Index == 0 ? Mode::Automatic : (Index == 2 ? Mode::PureReal : Mode::Manual); }
		inline int ModeIndex(Mode M) { return M == Mode::Automatic ? 0 : (M == Mode::PureReal ? 2 : 1); }

		/** May the starter engage: in Pure real only with the clutch pedal down, in the other two modes the start key alone is enough. */
		inline bool StartClutchOk(Mode M, bool bClutchDown) { return M != Mode::PureReal || bClutchDown; }

		/** What the gear keys do: Automatic: nothing (refused, silently); Manual: the shift goes, no clutch needed; Pure real: the shift goes with the clutch down, without it it is refused and the gearbox grinds.
		 *  No request is nothing to refuse. */
		struct ShiftDecision { bool bAllowed = true; bool bGrind = false; };
		inline ShiftDecision DecideShift(Mode M, bool bClutchDown, int Request)
		{
			ShiftDecision D;
			if (Request == 0) return D;
			if (M == Mode::Automatic) D.bAllowed = false;
			else if (M == Mode::PureReal && !bClutchDown) { D.bAllowed = false; D.bGrind = true; }
			return D;
		}

		/** The words of the mode: the toast after T (the UI string key and the English fallback; {0} = the clutch key) and the label of the HUD chip (key and English fallback, the UI session's texts). */
		inline const char* ModeToastKey(Mode M) { return M == Mode::Automatic ? "hud.gearbox_auto" : (M == Mode::PureReal ? "hud.gearbox_pure" : "hud.gearbox_manual"); }
		inline const char* ModeToastEnglish(Mode M) { return M == Mode::Automatic ? "AUTOMATIC GEARBOX" : (M == Mode::PureReal ? "PURE REAL GEARBOX - clutch: {0}" : "MANUAL GEARBOX"); }
		inline const char* ModeChipKey(Mode M) { return M == Mode::Automatic ? "hud.gearbox_mode.auto" : (M == Mode::PureReal ? "hud.gearbox_mode.pure" : "hud.gearbox_mode.manual"); }
		inline const char* ModeChipEnglish(Mode M) { return M == Mode::Automatic ? "AUTOMATIC" : (M == Mode::PureReal ? "PURE REAL" : "MANUAL"); }

		class Sequence
		{
		public:
			Out Update(const In& I)
			{
				Out O;
				if (!std::isfinite(I.Dt) || !(I.Dt > 0.0)) { O.Hint = LastHint; O.HoldProgress = LastProgress; return O; }
				const double Dt = std::min(I.Dt, 0.25);
				const double Temp = std::isfinite(I.AmbientC) ? I.AmbientC : 20.0;
				const double Roll = std::isfinite(I.Roll) ? I.Roll : 0.9;
				// the engine caught under our crank: the key is still down, it must be let go before a hold can stop the engine
				if (bOwnCrank && PrevState == EngineView::Cranking && I.State == EngineView::Running) { bOwnCrank = false; bLatch = true; }
				if (bOwnCrank && I.State != EngineView::Cranking && I.State != EngineView::Running) bOwnCrank = false;      // something else ended the crank
				PrevState = I.State;
				if (!I.bKeyDown)
				{
					Hold = 0.0; bLatch = false; bFailed = false;
					if (bOwnCrank && I.State == EngineView::Cranking) { O.Action = Act::Cancel; bOwnCrank = false; }          // let go before the engine caught: the starter stops
				}
				else if (I.State == EngineView::Off)
				{
					if (!bLatch && I.bClutchOk && !bOwnCrank)
					{
						bOwnCrank = true; OwnCrankT = 0.0; bFailed = false;
						bWillFail = Temp < FailBelowC && Roll < FailChance;
						O.Action = Act::BeginCrank; O.bWillFail = bWillFail; O.CrankNeededS = bWillFail ? FailCrankS : CrankNeededS(Temp);
					}
				}
				else if (I.State == EngineView::Cranking)
				{
					if (bOwnCrank)
					{
						OwnCrankT += Dt;
						if (bWillFail && OwnCrankT >= FailCrankS) { O.Action = Act::Cancel; bOwnCrank = false; bLatch = true; bFailed = true; }
					}
				}
				else   // running
				{
					if (!bLatch)
					{
						Hold += Dt;
						if (Hold >= StopHoldS) { O.Action = Act::Stop; bLatch = true; Hold = 0.0; }
					}
				}
				// the hint
				if (O.Action == Act::BeginCrank || (I.State == EngineView::Cranking && bOwnCrank)) O.Hint = Hint::Cranking;
				else if (I.State == EngineView::Cranking) O.Hint = Hint::Cranking;
				else if (I.State == EngineView::Running) O.Hint = Hint::None;
				else if (bFailed) O.Hint = Hint::DidNotCatch;
				else O.Hint = I.bClutchOk ? Hint::HoldToStart : Hint::ClutchRequired;
				O.HoldProgress = (I.State == EngineView::Running && !bLatch && I.bKeyDown) ? std::clamp(Hold / StopHoldS, 0.0, 1.0) : 0.0;
				LastHint = O.Hint; LastProgress = O.HoldProgress;
				return O;
			}
		private:
			double Hold = 0.0, OwnCrankT = 0.0, LastProgress = 0.0;
			bool bLatch = false, bOwnCrank = false, bWillFail = false, bFailed = false;
			EngineView PrevState = EngineView::Off;
			Hint LastHint = Hint::None;
		};
	}
}
