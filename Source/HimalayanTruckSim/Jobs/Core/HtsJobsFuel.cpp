#include "Jobs/Core/HtsJobsFuel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Jobs/Core/HtsJobsPay.h"

namespace HtsJobs
{
	FuelTank::FuelTank(double CapacityLitres, double Litres)
	{
		Cap = (std::isfinite(CapacityLitres) && CapacityLitres > 0.0) ? CapacityLitres : 0.0;
		Amount = std::isfinite(Litres) ? std::clamp(Litres, 0.0, Cap) : 0.0;
	}

	double FuelTank::Add(double L)
	{
		if (!std::isfinite(L) || L <= 0.0) return 0.0;
		const double Taken = std::min(L, Cap - Amount);
		Amount += Taken;
		return Taken;
	}

	double FuelTank::Burn(double L)
	{
		if (!std::isfinite(L) || L <= 0.0) return 0.0;
		const double Burnt = std::min(L, Amount);
		Amount -= Burnt;
		return Burnt;
	}

	FuelTank::Level FuelTank::GetLevel() const
	{
		if (Amount <= 0.0) return Level::Empty;
		const double F = Fraction();
		if (F < 0.10) return Level::Critical;
		if (F < 0.20) return Level::Low;
		return Level::Ok;
	}

	double FuelTank::RangeKm(double LitresPerKm) const
	{
		return (std::isfinite(LitresPerKm) && LitresPerKm > 0.0) ? Amount / LitresPerKm : 0.0;
	}

	double StationPrice(const Economy& Eco, const Preset& P, std::string_view StationId, double AltitudeM, int Day)
	{
		// FNV-1a of the station and the day: the same station shows the same price all day, another price the next day
		uint64_t H = 1469598103934665603ull;
		for (const char C : StationId) { H ^= static_cast<unsigned char>(C); H *= 1099511628211ull; }
		for (int I = 0; I < 4; ++I) { H ^= static_cast<unsigned char>((static_cast<uint32_t>(Day) >> (8 * I)) & 0xFF); H *= 1099511628211ull; }
		const double U = static_cast<double>(H >> 11) / 9007199254740992.0 * 2.0 - 1.0;   // -1 .. 1
		const double Alt = std::isfinite(AltitudeM) ? std::clamp(AltitudeM, 0.0, 6000.0) : 0.0;
		const double Remote = Eco.StationMarkupRemote * std::clamp(Alt / 2000.0, 0.0, 1.5);
		const double Price = Eco.DieselRefPrice * (1.0 + Remote) * (1.0 + Eco.StationWobble * U) * P.FuelPrice;
		return std::clamp(Price, Eco.StationMinPrice, Eco.StationMaxPrice);
	}

	RefuelResult Refuel(FuelTank& Tank, double PricePerLitre, double Money, double WantedLitres)
	{
		RefuelResult R;
		if (!std::isfinite(PricePerLitre) || PricePerLitre <= 0.0) { R.bBadPrice = true; return R; }
		const double Cash = (std::isfinite(Money) && Money > 0.0) ? Money : 0.0;
		const double Room = Tank.Capacity() - Tank.Litres();
		double Wanted = (std::isfinite(WantedLitres) && WantedLitres >= 0.0) ? std::min(WantedLitres, Room) : Room;
		if (Wanted <= 1e-9)
		{
			R.bTankFull = Room <= 1e-9;
			return R;
		}
		const double Affordable = std::floor(Cash / PricePerLitre * 10.0) / 10.0;   // litres are sold in tenths
		double Litres = Wanted;
		if (Affordable < Wanted) { Litres = Affordable; R.bMoneyLimited = true; }
		auto CostOf = [&](double L) { return std::round(L * PricePerLitre * 100.0) / 100.0; };
		while (Litres > 0.0 && CostOf(Litres) > Cash) Litres = std::max(0.0, Litres - 0.1);   // never more than the money, whatever the rounding says
		R.Litres = Tank.Add(Litres);
		R.Cost = CostOf(R.Litres);
		R.bTankFull = Tank.Capacity() - Tank.Litres() <= 1e-9;
		return R;
	}
}
