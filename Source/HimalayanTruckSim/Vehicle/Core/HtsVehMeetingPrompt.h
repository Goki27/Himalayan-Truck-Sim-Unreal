// The HUD's prompt for a narrow-road meeting only the player can end, decided in plain C++ (Tests/VehicleCore, Test_MeetingPrompt.cpp; traffic Phase 3,
// head order 31 Oct 2026). The traffic's hint (UHtsTrafficSubsystem::GetMeetingHint: back up or pull ahead to a passing place, or wait while the other side
// makes room) becomes "REVERSE 60 m TO THE PASSING PLACE" with an arrow, or "WAIT: ONCOMING TRUCK". The distance is rounded to 5 m (a driver judges
// that, not the metre). Texts are keys of the UI string table with the English text as the fallback (Data/Ui/strings.json hud.meeting.*; Test_Strings checks every one).
#pragma once

#include <cmath>
#include <string>

namespace HtsVeh
{
	namespace MeetingPrompt
	{
		enum class Kind { None, Reverse, PullAhead, Wait, Blocked };
		enum class Other { Vehicle, Car, Truck, Bus, Bike };

		constexpr const char* ReverseKey = "hud.meeting.reverse";      // "REVERSE {0} m TO THE PASSING PLACE"
		constexpr const char* PullAheadKey = "hud.meeting.pull_ahead"; // "PULL AHEAD {0} m TO THE PASSING PLACE"
		constexpr const char* BlockedKey = "hud.meeting.blocked";      // nobody can pass and no passing place is in reach: the player is told so, never left waiting in silence

		struct In
		{
			Kind K = Kind::None;
			double Metres = 0.0; // to the spot, along the road (Reverse / PullAhead)
			Other O = Other::Vehicle;
		};

		struct Out
		{
			bool bShow = false;
			std::string Key, Arg, English;
			int Arrow = 0; // -1 backwards, +1 ahead, 0 none
		};

		/** What the other vehicle is called on the prompt, from what the traffic knows of it. */
		inline Other OtherOf(bool bHeavy, bool bBus, bool bTwoWheeler)
		{
			if (bTwoWheeler) return Other::Bike;
			if (bBus) return Other::Bus;
			return bHeavy ? Other::Truck : Other::Car;
		}

		/** Metres rounded to the nearest 5, never under 5 and never a runaway number (a broken distance shows 995 at most). */
		inline int RoundMetres(double M)
		{
			if (!std::isfinite(M) || M < 2.5) return 5;
			const int R = static_cast<int>(std::lround(M / 5.0)) * 5;
			return R < 5 ? 5 : (R > 995 ? 995 : R);
		}

		inline const char* OtherWord(Other O)
		{
			switch (O)
			{
			case Other::Car: return "CAR";
			case Other::Truck: return "TRUCK";
			case Other::Bus: return "BUS";
			case Other::Bike: return "BIKE";
			default: return "VEHICLE";
			}
		}

		/** One key per kind of vehicle: the Hindi names the other in its own word order, not as an argument. */
		inline const char* WaitKeyOf(Other O)
		{
			switch (O)
			{
			case Other::Car: return "hud.meeting.wait_car";
			case Other::Truck: return "hud.meeting.wait_truck";
			case Other::Bus: return "hud.meeting.wait_bus";
			case Other::Bike: return "hud.meeting.wait_bike";
			default: return "hud.meeting.wait_vehicle";
			}
		}

		inline Out Make(const In& I)
		{
			Out O;
			switch (I.K)
			{
			case Kind::Reverse:
			case Kind::PullAhead:
			{
				O.bShow = true;
				O.Arg = std::to_string(RoundMetres(I.Metres));
				const bool bBack = I.K == Kind::Reverse;
				O.Key = bBack ? ReverseKey : PullAheadKey;
				O.English = std::string(bBack ? "REVERSE " : "PULL AHEAD ") + O.Arg + " m TO THE PASSING PLACE";
				O.Arrow = bBack ? -1 : 1;
				break;
			}
			case Kind::Blocked:
				O.bShow = true;
				O.Key = BlockedKey;
				O.English = "NO ROOM TO PASS: BACK UP TO A WIDER PLACE";
				O.Arrow = -1;
				break;
			case Kind::Wait:
				O.bShow = true;
				O.Key = WaitKeyOf(I.O);
				O.English = std::string("WAIT: ONCOMING ") + OtherWord(I.O);
				break;
			default:
				break;
			}
			return O;
		}
	}
}
