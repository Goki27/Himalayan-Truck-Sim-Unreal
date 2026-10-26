// The fuel tank, the pump price and refuelling, plain C++ (Docs/UI_SYSTEM.md, section economy). The estimate of a haul's fuel is in HtsJobsPay.h; this is what happens at the pump and in the tank while driving.
#pragma once

#include <string>
#include <string_view>

#include "Jobs/Core/HtsJobsData.h"

namespace HtsJobs
{
	class FuelTank
	{
	public:
		enum class Level : int { Ok, Low, Critical, Empty };

		explicit FuelTank(double CapacityLitres = 300.0, double Litres = 0.0);
		double Capacity() const { return Cap; }
		double Litres() const { return Amount; }
		double Fraction() const { return Cap > 0.0 ? Amount / Cap : 0.0; }
		/** Puts fuel in; returns what the tank took (never more than the room; negative or non-finite amounts take nothing). */
		double Add(double L);
		/** Burns fuel; returns what was burnt (at most what is there). */
		double Burn(double L);
		bool IsEmpty() const { return Amount <= 0.0; }
		/** Empty, critical (under 10 %), low (under 20 %) or ok: the HUD and the notifications follow it. */
		Level GetLevel() const;
		/** How far the fuel goes at a consumption in litres per kilometre (0 when the consumption is not positive). */
		double RangeKm(double LitresPerKm) const;

	private:
		double Cap = 300.0, Amount = 0.0;
	};

	/** Pump price in rupees per litre: the reference price, a markup for stations high in the hills, a small deterministic wobble per station and day, the difficulty's factor, kept inside the limits of the economy. */
	double StationPrice(const Economy& Eco, const Preset& P, std::string_view StationId, double AltitudeM, int Day);

	struct RefuelResult
	{
		double Litres = 0.0;
		double Cost = 0.0;
		bool bTankFull = false;       // the tank is full now
		bool bMoneyLimited = false;   // the money ended before the wish
		bool bBadPrice = false;       // the price was not a usable number: nothing was bought
	};

	/** Buys fuel: Wanted < 0 means "fill up". The amount is limited by the room in the tank and by the money (whole paise are not sold: the cost is rounded up to a whole rupee per purchase, the litres follow it down). Never charges more than Money. */
	RefuelResult Refuel(FuelTank& Tank, double PricePerLitre, double Money, double WantedLitres);
}
