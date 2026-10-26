#include "Jobs/Core/HtsJobsPay.h"

#include <algorithm>
#include <cmath>

namespace HtsJobs
{
	namespace
	{
		/** A number that is finite and at least 0; anything else counts as 0. */
		double JobsPayNonNeg(double V)
		{
			return (std::isfinite(V) && V > 0.0) ? V : 0.0;
		}
	}

	double FuelLitres(const TruckDef& Truck, const Economy& Eco, double CargoT, double Km, double ClimbUpM)
	{
		const double Cargo = JobsPayNonNeg(CargoT), Dist = JobsPayNonNeg(Km), Climb = JobsPayNonNeg(ClimbUpM);
		if (Dist <= 0.0 && Climb <= 0.0) return 0.0;
		const double MassKg = (Truck.KerbT + Cargo) * 1000.0;
		const double Metres = Dist * 1000.0;
		const double Rolling = MassKg * 9.81 * Truck.Crr * Metres;                              // joules
		const double Drag = 0.5 * Eco.AirDensity * Truck.Cda * Eco.CruiseMs * Eco.CruiseMs * Metres;
		const double Lift = MassKg * 9.81 * Climb;
		const double Joules = (Rolling + Drag + Lift) / std::max(0.05, Eco.DrivelineEfficiency);
		const double KWh = Joules / 3.6e6;
		const double Kg = KWh * Truck.Bsfc / 1000.0;
		return Kg / std::max(0.1, Eco.DieselDensity);
	}

	double DriveMinutes(const Economy& Eco, double Km, double ClimbUpM)
	{
		const double Dist = JobsPayNonNeg(Km);
		if (Dist <= 0.0) return 0.0;
		const double PerKm = JobsPayNonNeg(ClimbUpM) / Dist;
		const double T = std::clamp(PerKm / std::max(1.0, Eco.HillFullClimbPerKm), 0.0, 1.0);
		const double Speed = std::max(3.0, Eco.FlatSpeedKmh + (Eco.HillSpeedKmh - Eco.FlatSpeedKmh) * T);
		return Dist / Speed * 60.0;
	}

	double HaulCost(const TruckDef& Truck, const Economy& Eco, double CargoT, double Km, double ClimbUpM)
	{
		return FuelLitres(Truck, Eco, CargoT, Km, ClimbUpM) * Eco.DieselRefPrice + Eco.WearPerKm * JobsPayNonNeg(Km) + Eco.WagePerHour * DriveMinutes(Eco, Km, ClimbUpM) / 60.0;
	}

	double FreightPrice(const TruckDef& Truck, const Economy& Eco, const Cargo& C, double CargoT, double Km, double ClimbUpM, bool bUrgent)
	{
		const auto M = Eco.Margin.find(C.Class);
		const double Margin = M != Eco.Margin.end() ? M->second : 1.4;
		double Price = HaulCost(Truck, Eco, CargoT, Km, ClimbUpM) * Margin * C.Premium * (bUrgent ? 1.0 + Eco.UrgentPremium : 1.0);
		Price = std::max(Eco.MinPrice, Price);
		return std::ceil(Price / 10.0 - 1e-9) * 10.0;   // whole tens of rupees, rounded up so the margin is never lost
	}

	double DriverPay(const Economy& Eco, const Preset& P, JobKind Kind, double Price)
	{
		const double Share = Kind == JobKind::Company ? Eco.ShareCompany : Eco.ShareOwn;
		return std::round(JobsPayNonNeg(Price) * Share * P.Pay);
	}

	double DeadlineGameMinutes(const Economy& Eco, const Preset& P, double LoadMin, double Km, double ClimbUpM, bool bUrgent)
	{
		const double Drive = DriveMinutes(Eco, Km, ClimbUpM);
		return Drive * (bUrgent ? Eco.UrgentSlack : Eco.DeadlineSlack) * P.DeadlineSlack + JobsPayNonNeg(LoadMin) + Eco.DeadlineExtraMin;
	}

	double LateFraction(const Economy& Eco, double LateMinutes)
	{
		const double Late = JobsPayNonNeg(LateMinutes);
		if (Late <= 0.0) return 0.0;
		const double Steps = std::ceil(Late / std::max(0.5, Eco.LateStepMin) - 1e-9);
		return std::min(Eco.LateCap, Steps * Eco.LatePerStep);
	}

	double FineAmount(const Economy& Eco, const Preset& P, const std::string& Kind, double Amount)
	{
		const double N = JobsPayNonNeg(Amount);
		double Base = 0.0;
		if (Kind == "speeding") Base = Eco.FineSpeeding * (N > 0.0 ? 1.0 : 0.0);
		else if (Kind == "overload") Base = Eco.FineOverloadPerTonne * N;
		else if (Kind == "red_light") Base = Eco.FineRedLight * (N > 0.0 ? 1.0 : 0.0);
		else if (Kind == "wrong_side") Base = Eco.FineWrongSide * (N > 0.0 ? 1.0 : 0.0);
		return Base * P.Fines;
	}

	double AbandonFee(const Economy& Eco, const Preset& P, double Pay)
	{
		(void)P;
		return std::round(JobsPayNonNeg(Pay) * Eco.AbandonFeeFraction);
	}

	double TowCost(const Economy& Eco, double Km)
	{
		return Eco.TowBase + Eco.TowPerKm * JobsPayNonNeg(Km);
	}

	Settlement Settle(const Economy& Eco, const Preset& P, const Cargo& C, JobKind Kind, double OfferedPay, double DeadlineMin, const DeliveryResult& R)
	{
		Settlement S;
		S.Base = JobsPayNonNeg(OfferedPay);
		const double Deadline = JobsPayNonNeg(DeadlineMin);
		const double Arrival = JobsPayNonNeg(R.ArrivalMin);
		const double Damage = std::clamp(JobsPayNonNeg(R.Damage), 0.0, 1.0);
		S.LateMinutes = std::max(0.0, Arrival - Deadline);
		for (const double F : R.Fines) S.Fines += JobsPayNonNeg(F);
		S.FuelCost = JobsPayNonNeg(R.FuelUsedL) * JobsPayNonNeg(R.FuelPricePaid);
		if (R.bFailed)
		{
			S.Fee = AbandonFee(Eco, P, S.Base);
			S.Income = 0.0;
		}
		else
		{
			S.bEarly = S.LateMinutes <= 0.0 && Arrival <= Deadline * (1.0 - Eco.EarlyLeftFraction);
			if (S.bEarly) S.EarlyBonus = std::round(S.Base * Eco.EarlyBonus);
			S.LatePenalty = std::round(S.Base * LateFraction(Eco, S.LateMinutes));
			S.DamageLoss = std::round(S.Base * std::clamp(Damage * (Eco.DamageBase + C.Fragile) * Eco.DamagePayLoss * P.Damage, 0.0, 1.0));
			S.Income = std::max(0.0, S.Base + S.EarlyBonus - S.LatePenalty - S.DamageLoss);
		}
		S.Profit = S.Income - S.Fines - S.Fee - (Kind == JobKind::Own ? S.FuelCost : 0.0);
		return S;
	}
}
