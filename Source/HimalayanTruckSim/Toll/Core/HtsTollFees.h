// The toll fee of a vehicle at a plaza, plain C++ (Docs/TOLL_SYSTEM.md): the NHAI vehicle classes, the fee table (multipliers of the car fee from the notified per-km base rates), the rounding and the return rule.
// No Unreal types: the game (UHtsTollSubsystem) and the standalone tests (Tests/TollCore) run the same code.
#pragma once

#include <string>

namespace HtsWorld { class Json; }

namespace HtsToll
{
	/** The classes of the National Highways fee rules: car / jeep / van, light commercial, bus or truck of two axles, three axles, four to six axles (multi-axle, earth moving, heavy construction), seven or more (oversized). */
	enum class VehicleClass : int { Car, Lcv, Truck2, Truck3, Multi, Oversize, Count };

	const char* ClassName(VehicleClass C);
	bool ParseClass(const std::string& Name, VehicleClass& Out);

	struct VehicleInfo
	{
		int Axles = 2;             // all axles on the road: a trailer counts
		double GrossT = 0.0;       // gross vehicle weight in tonnes, load included
		bool bCommercial = true;   // a goods vehicle or a bus; a private car, jeep or van is false
	};

	/** The class of a vehicle. Non finite or negative numbers give the heaviest class that its axles allow (never a cheaper one by accident); fewer than two axles count as two. */
	VehicleClass Classify(const VehicleInfo& V);

	struct FeeTable
	{
		double Mult[static_cast<int>(VehicleClass::Count)] = { 1.0, 1.62, 3.38, 3.69, 5.31, 6.46 };   // multiples of the car fee: the base rates per km 0.65 / 1.05 / 2.20 / 2.40 / 3.45 / 4.20
		double RoundToRs = 5.0;                 // fees are rounded to the nearest 5 rupees
		double ReturnFactor = 0.5;              // the second crossing of the same plaza within ReturnHours pays this share of the single fee (a return pair is 1.5 times)
		double ReturnHours = 24.0;
		double MaxCarRs = 5000.0;               // a car fee above this in a data file is a mistake, not a toll
	};

	/** The table of Data/Toll/fees.json; false (Out unchanged) with a message for text that is not usable: a multiplier below 1 or falling with the class, a rounding below 1, a factor outside 0 .. 1. */
	bool ParseFeeTable(const HtsWorld::Json& Root, FeeTable& Out, std::string& Error);

	/** The single-crossing fee in rupees: the car fee of the plaza times the class multiplier, rounded to the nearest RoundToRs, never below one step. 0 for a car fee that is not finite or not positive. */
	double SingleFee(const FeeTable& T, double CarRs, VehicleClass C);

	/** The fee for this crossing: the single fee, or the return share when the same plaza was paid LastPaidHoursAgo hours ago (negative = never). Rounded like the single fee. */
	double CrossingFee(const FeeTable& T, double CarRs, VehicleClass C, double LastPaidHoursAgo);
}
