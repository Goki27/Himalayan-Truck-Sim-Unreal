// The air-brake warnings of the HUD, decided in plain C++ (tested in Tests/VehicleCore, Test_AirAlert.cpp; the HUD only draws what is decided here, the pawn feeds the pressure and passes the buzzer edge on).
//   LOW AIR           below 4.1 bar (60 psi): amber, the pressure in the text, flashing slowly (a buzzer hook for the audio side: Air::BuzzerEvent, one event on and one off)
//   SPRING BRAKES ON  below 3.1 bar (45 psi): red, steady. The spring brakes of the truck come on in the physics between 3.1 and 1.4 bar (HtsVehVehicle.cpp, "SpringOn"); the sim output carries the
//                     air pressure only, so the indicator is derived from it with the same 3.1 bar threshold.
// Both come on at their threshold and go off a little higher (hysteresis: a compressor and a brake pedal at once make the pressure wobble). The texts are keys of the UI string table
// (Data/Ui/strings.json, English + Hindi) with the English text as the fallback, so the screen is Hindi-ready without this file knowing Hindi.
#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsVehView.h"

namespace HtsVeh
{
	namespace Air
	{
		constexpr double LowOnBar = 4.1, LowOffBar = 4.5;             // 60 psi on, 65 psi off
		constexpr double SpringOnBar = 3.1, SpringOffBar = 3.5;        // 45 psi on, 51 psi off
		constexpr double FlashPeriodS = 1.2, FlashOnS = 0.8;           // slow: under 1 Hz, on for two thirds of each cycle
		constexpr const char* BuzzerEvent = "hts.alert.air_low_buzzer";        // the audio session plays the buzzer while it is on
		constexpr const char* LowKey = "hud.air.low";                  // "LOW AIR {0} bar"
		constexpr const char* SpringKey = "hud.air.spring";            // "SPRING BRAKES ON"
	}

	enum class AlertKind { Amber, Red };

	struct Alert
	{
		std::string Key;                 // key of the UI string table
		std::vector<std::string> Args;   // its {0} ...
		std::string English;             // the text when the table has no such key
		AlertKind Kind = AlertKind::Amber;
		bool bFlashes = false;
	};

	class AirAlert
	{
	public:
		struct Out
		{
			bool bLow = false, bSpring = false;
			bool bFlashOn = false;           // the visible half of the LOW AIR flash
			bool bSpringVisible = false;     // steady
			bool bBuzzer = false;            // the buzzer sounds while the air is low
			int BuzzerEdge = 0;              // +1 on the step the buzzer starts, -1 on the step it stops
		};

		/** One step: the tank pressure in bar and the time since the last step in seconds. A pressure that is not a number holds the state; a bad time step counts as no time. */
		Out Update(double Bar, double Dt)
		{
			const bool bWasLow = bLow;
			if (!std::isnan(Bar))
			{
				Bar = Bar < 0.0 ? 0.0 : (Bar > 100.0 ? 100.0 : Bar);
				if (!bLow && Bar < Air::LowOnBar) bLow = true;
				else if (bLow && Bar >= Air::LowOffBar) bLow = false;
				if (!bSpring && Bar < Air::SpringOnBar) bSpring = true;
				else if (bSpring && Bar >= Air::SpringOffBar) bSpring = false;
			}
			if (!(Dt > 0.0)) Dt = 0.0;
			if (Dt > 1.0) Dt = 1.0;
			if (bLow && !bWasLow) FlashT = 0.0;
			if (bLow) FlashT = std::fmod(FlashT + Dt, Air::FlashPeriodS);
			Out O;
			O.bLow = bLow; O.bSpring = bSpring; O.bBuzzer = bLow; O.bSpringVisible = bSpring;
			O.bFlashOn = bLow && FlashT < Air::FlashOnS;
			O.BuzzerEdge = bLow == bWasLow ? 0 : (bLow ? 1 : -1);
			return O;
		}

		/** A new truck, a restart, a loaded game: the next step decides afresh (and a low tank alarms at once). */
		void Reset() { bLow = bSpring = false; FlashT = 0.0; }

	private:
		bool bLow = false, bSpring = false;
		double FlashT = 0.0;
	};

	/** The lines to draw for a state, in the order top to bottom: LOW AIR (amber, flashing) then SPRING BRAKES ON (red, steady). Bar is only for the number in the text. */
	inline std::vector<Alert> AirLines(const AirAlert::Out& O, double Bar)
	{
		std::vector<Alert> L;
		std::string Num = "?";
		if (std::isfinite(Bar))
		{
			char Buf[32];
			std::snprintf(Buf, sizeof(Buf), "%.1f", Bar < 0.0 ? 0.0 : (Bar > 99.9 ? 99.9 : Bar));
			Num = Buf;
		}
		if (O.bLow) L.push_back(Alert{ Air::LowKey, { Num }, "LOW AIR " + Num + " bar", AlertKind::Amber, true });
		if (O.bSpring) L.push_back(Alert{ Air::SpringKey, {}, "SPRING BRAKES ON", AlertKind::Red, false });
		return L;
	}
}
