// The pay of a job and what happens to it on delivery, plain C++ (Docs/UI_SYSTEM.md, section economy).
//   The price of a job is what the haul costs (fuel by the engine model of the truck, wear, the driver's real driving hours) times the margin of the cargo class: so the pay always follows the road (a climb costs fuel) and the weight,
//   an efficient driver keeps more of it, and nobody has to invent a rate per kilometre. The first numbers are in Data/Jobs/economy.json; the producer sets the scale.
//   The deadline is in game minutes (the game clock is 19 times the real one, like the map scale: the minutes of the real trip).
//   Settlement: on time, early (a bonus), late (a penalty in steps, capped), damaged cargo, fines; a failed or abandoned job pays nothing and costs a fee.
#pragma once

#include <string>
#include <vector>

#include "Jobs/Core/HtsJobsData.h"

namespace HtsJobs
{
	enum class JobKind : int { Company = 0, Own = 1 };

	/** Litres of diesel for a haul at the cruise speed of the economy: rolling resistance and drag over the distance, the lift of the climb, through the efficiency of the driveline and the bsfc of the engine. Negative or non-finite inputs count as 0. */
	double FuelLitres(const TruckDef& Truck, const Economy& Eco, double CargoT, double Km, double ClimbUpM);
	/** Real-world minutes of driving: the speed falls from the flat speed to the hill speed as the climb per kilometre grows. */
	double DriveMinutes(const Economy& Eco, double Km, double ClimbUpM);
	/** The cost of the haul at the reference price of diesel: fuel, wear and the driver's hours. */
	double HaulCost(const TruckDef& Truck, const Economy& Eco, double CargoT, double Km, double ClimbUpM);
	/** The freight price: the haul cost times the margin of the cargo class times its premium (urgent jobs pay more), at least the minimum price, in whole tens of rupees. */
	double FreightPrice(const TruckDef& Truck, const Economy& Eco, const Cargo& C, double CargoT, double Km, double ClimbUpM, bool bUrgent);
	/** What the driver is offered: the price times his share (company truck: a share, own truck: all of it) times the pay factor of the difficulty. */
	double DriverPay(const Economy& Eco, const Preset& P, JobKind Kind, double Price);
	/** The time allowed, in game minutes: the real driving time times the slack, plus the loading and a margin. */
	double DeadlineGameMinutes(const Economy& Eco, const Preset& P, double LoadMin, double Km, double ClimbUpM, bool bUrgent);
	/** Share of the pay that is lost for being late (0 .. cap): steps of LateStepMin minutes, every started step counts. */
	double LateFraction(const Economy& Eco, double LateMinutes);
	/** A fine in rupees: kind is "speeding", "overload" (Amount = tonnes over), "red_light" or "wrong_side", scaled by the difficulty; unknown kinds cost 0. */
	double FineAmount(const Economy& Eco, const Preset& P, const std::string& Kind, double Amount = 1.0);
	double AbandonFee(const Economy& Eco, const Preset& P, double Pay);
	/** Cost of a tow for this many kilometres. */
	double TowCost(const Economy& Eco, double Km);

	struct DeliveryResult
	{
		double ArrivalMin = 0.0;      // game minutes from the acceptance of the job to the arrival
		double Damage = 0.0;          // 0 .. 1 of the cargo
		double FuelUsedL = 0.0;
		double FuelPricePaid = 0.0;   // rupees per litre at the pump
		std::vector<double> Fines;    // each fine already scaled (FineAmount)
		bool bFailed = false;         // the truck was lost or the job was given up on the road
	};

	struct Settlement
	{
		double Base = 0.0;
		double EarlyBonus = 0.0;
		double LatePenalty = 0.0;
		double DamageLoss = 0.0;
		double Income = 0.0;          // what is credited: Base + EarlyBonus - LatePenalty - DamageLoss, never below 0, 0 when failed
		double Fines = 0.0;
		double Fee = 0.0;             // the abandon fee of a failed job
		double FuelCost = 0.0;        // the fuel of the trip at the price paid (information; an own truck paid it at the pump)
		double Profit = 0.0;          // Income - Fines - Fee - FuelCost of an own truck
		double LateMinutes = 0.0;
		bool bEarly = false;
	};

	Settlement Settle(const Economy& Eco, const Preset& P, const Cargo& C, JobKind Kind, double OfferedPay, double DeadlineMin, const DeliveryResult& R);
}
