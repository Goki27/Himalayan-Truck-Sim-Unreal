// The transfer-range indicator of the HUD, decided in plain C++ (Tests/VehicleCore, Test_Range.cpp): the letter H / L next to the gear (amber when L), the message LOW RANGE when the automatic
// gearbox selects the low range by itself for a steep start, and the refusal message when the driver asks for a change while the truck rolls (a transfer case changes range at a stop).
// The logic does not read the sim: the pawn passes in the range the sim reports. Texts are keys of the UI string table (English + Hindi) with the English text as the fallback.
#pragma once

#include <cmath>

namespace HtsVeh
{
	namespace Range
	{
		constexpr double StopSpeedMs = 0.5;        // a range change is allowed under this speed (either direction)
		constexpr double MessageS = 3.0;           // LOW RANGE (by itself) stays this long
		constexpr double RefuseS = 2.0;            // the refusal stays this long after the last refused request
		constexpr double DebounceS = 0.15;         // the letter follows a report that has been stable this long
		constexpr const char* LabelKey = "hud.range";                    // "RANGE"
		constexpr const char* HighKey = "hud.range.high";                // "H"
		constexpr const char* LowKey = "hud.range.low";                  // "L"
		constexpr const char* AutoKey = "hud.range.low_auto";            // "LOW RANGE"
		constexpr const char* RefusedKey = "hud.range.stop_first";       // "STOP TO CHANGE RANGE"
		constexpr const char* AutoEnglish = "LOW RANGE";
		constexpr const char* RefusedEnglish = "STOP TO CHANGE RANGE";
	}

	class RangeIndicator
	{
	public:
		struct Out
		{
			bool bLow = false;               // the range shown
			char Letter = 'H';
			bool bAmber = false;             // low range is shown in amber
			bool bAutoMessage = false;       // LOW RANGE (the box chose it)
			bool bRefusedMessage = false;    // STOP TO CHANGE RANGE
		};

		/** One step: the range the sim reports, whether the automatic box chose the low range, and the time since the last step. A bad time step counts as no time. */
		Out Update(bool bLowReported, bool bAutoChosen, double Dt, bool bRefusedBySim = false)
		{
			if (!(Dt > 0.0)) Dt = 0.0;
			if (Dt > 1.0) Dt = 1.0;
			if (bRefusedBySim) RefuseT = Range::RefuseS;                                          // the sim refused a request (VehicleOut::bRangeRefused): the message stays 2 s after the last true
			if (!bPrimed) { bPrimed = true; bShownLow = bLowReported; }                      // the first reading is shown at once
			if (bLowReported != bShownLow)
			{
				Stable += Dt;
				if (Stable >= Range::DebounceS) { bShownLow = bLowReported; Stable = 0.0; }
			}
			else Stable = 0.0;
			const bool bAutoNow = bLowReported && bAutoChosen;
			bool bStarted = false;
			if (bAutoNow && !bAutoWas && MessageT <= 0.0) { MessageT = Range::MessageS; bStarted = true; }
			bAutoWas = bAutoNow;
			Out O;
			O.bLow = bShownLow; O.Letter = bShownLow ? 'L' : 'H'; O.bAmber = bShownLow;
			O.bAutoMessage = MessageT > 0.0;
			O.bRefusedMessage = RefuseT > 0.0;
			if (!bStarted && MessageT > 0.0) MessageT -= Dt;
			if (RefuseT > 0.0) RefuseT -= Dt;
			return O;
		}

		/** True when a range change is allowed at this speed in m/s (signed; a number that is not a number is not a stop). */
		static bool MayToggle(double SpeedMs) { return std::fabs(SpeedMs) < Range::StopSpeedMs; }

		/** The driver asked for a change: true = pass it on to the sim; false = refused, the message is shown for two seconds (a held key keeps it up). */
		bool Request(double SpeedMs)
		{
			if (MayToggle(SpeedMs)) { RefuseT = 0.0; return true; }
			RefuseT = Range::RefuseS;
			return false;
		}

		void Reset() { *this = RangeIndicator(); }

	private:
		bool bPrimed = false, bShownLow = false, bAutoWas = false;
		double Stable = 0.0, MessageT = 0.0, RefuseT = 0.0;
	};
}
