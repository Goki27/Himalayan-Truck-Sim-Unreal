// The air-brake warnings of the HUD, decided in plain C++ (tested in Tests/VehicleCore, Test_AirAlert.cpp; the HUD only draws what is decided here, the pawn feeds the sim's outputs and passes the buzzer edge on).
//   LOW AIR           below 4.1 bar (60 psi): amber, the pressure in the text, flashing slowly (a buzzer hook for the audio side: Air::BuzzerEvent, one event on and one off)
//   SPRING BRAKES ON  red, steady: the sim's own output says the spring brakes hold because the AIR ran low (they come on between 3.1 and 1.4 bar, HtsVehVehicle.cpp). When the driver's own
//                     parking-brake switch holds them, the prompt "HANDBRAKE ON - press Space" says so and this line stays out (no message twice).
//   SPRING BRAKES nn %  amber, steady: the springs are coming on (the share the sim applies is between 0 and a half), a warning that the truck is about to hold itself.
// The pressure warning has hysteresis (a compressor and a brake pedal at once make the pressure wobble); the spring lines have it on the sim's share. The texts are keys of the UI string table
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
		constexpr double PartialOn = 0.05, PartialOff = 0.01;          // share of the spring-brake force: the amber line comes at 5 %, goes at 1 %
		constexpr double RedOff = 0.4;                                 // the red line (the sim: share over a half) goes when the share has fallen under this
		constexpr double FlashPeriodS = 1.2, FlashOnS = 0.8;           // slow: under 1 Hz, on for two thirds of each cycle
		constexpr const char* BuzzerEvent = "hts.alert.air_low_buzzer";        // the audio session plays the buzzer while it is on
		constexpr const char* LowKey = "hud.air.low";                  // "LOW AIR {0} bar"
		constexpr const char* SpringKey = "hud.air.spring";            // "SPRING BRAKES ON"
		constexpr const char* SpringPartKey = "hud.air.spring_part";   // "SPRING BRAKES {0} %"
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

	/** The spring-brake outputs of the sim (VehicleOut::SpringBrakeShare, bSpringBrakeOn, bParkingBrake). */
	struct SpringIn
	{
		double Share = 0.0;      // 0 .. 1, the share of the spring-brake force applied
		bool bOn = false;        // the springs hold (the switch, or the air ran low)
		bool bSwitch = false;    // the driver's parking-brake switch
	};

	class AirAlert
	{
	public:
		struct Out
		{
			bool bLow = false;               // LOW AIR
			bool bSpring = false;            // SPRING BRAKES ON (red): the air applied them
			bool bSpringPartial = false;     // SPRING BRAKES nn % (amber): coming on
			int SpringPercent = 0;
			bool bFlashOn = false;           // the visible half of the LOW AIR flash
			bool bBuzzer = false;            // the buzzer sounds while the air is low
			int BuzzerEdge = 0;              // +1 on the step the buzzer starts, -1 on the step it stops
		};

		/** One step: the tank pressure in bar, the time since the last step in seconds and the sim's spring-brake outputs. A number that is not a number holds that state; a bad time step counts as no time. */
		Out Update(double Bar, double Dt, const SpringIn& Spring = SpringIn())
		{
			const bool bWasLow = bLow;
			if (!std::isnan(Bar))
			{
				Bar = Bar < 0.0 ? 0.0 : (Bar > 100.0 ? 100.0 : Bar);
				if (!bLow && Bar < Air::LowOnBar) bLow = true;
				else if (bLow && Bar >= Air::LowOffBar) bLow = false;
			}
			if (std::isfinite(Spring.Share))
			{
				const double Share = Spring.Share < 0.0 ? 0.0 : (Spring.Share > 1.0 ? 1.0 : Spring.Share);
				if (Spring.bSwitch) { bRed = bPartial = false; }                                 // the driver's switch: "HANDBRAKE ON" says it
				else
				{
					if (Spring.bOn) bRed = true;
					else if (Share < Air::RedOff) bRed = false;
					if (bRed) bPartial = false;
					else if (!bPartial && Share > Air::PartialOn) bPartial = true;
					else if (bPartial && Share < Air::PartialOff) bPartial = false;
				}
				Percent = static_cast<int>(Share * 100.0 + 0.5);
			}
			if (!(Dt > 0.0)) Dt = 0.0;
			if (Dt > 1.0) Dt = 1.0;
			if (bLow && !bWasLow) FlashT = 0.0;
			if (bLow) FlashT = std::fmod(FlashT + Dt, Air::FlashPeriodS);
			Out O;
			O.bLow = bLow; O.bBuzzer = bLow;
			O.bSpring = bRed; O.bSpringPartial = bPartial; O.SpringPercent = Percent;
			O.bFlashOn = bLow && FlashT < Air::FlashOnS;
			O.BuzzerEdge = bLow == bWasLow ? 0 : (bLow ? 1 : -1);
			return O;
		}

		/** A new truck, a restart, a loaded game: the next step decides afresh (and a low tank alarms at once). */
		void Reset() { bLow = bRed = bPartial = false; FlashT = 0.0; Percent = 0; }

	private:
		bool bLow = false, bRed = false, bPartial = false;
		double FlashT = 0.0;
		int Percent = 0;
	};

	/** The lines to draw for a state, top to bottom: LOW AIR (amber, flashing), then SPRING BRAKES ON (red) or SPRING BRAKES nn % (amber), both steady. Bar is only for the number in the text. */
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
		else if (O.bSpringPartial)
		{
			const std::string P = std::to_string(O.SpringPercent);
			L.push_back(Alert{ Air::SpringPartKey, { P }, "SPRING BRAKES " + P + " %", AlertKind::Amber, false });
		}
		return L;
	}
}
