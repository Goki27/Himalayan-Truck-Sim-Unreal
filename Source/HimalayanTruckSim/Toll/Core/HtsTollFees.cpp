#include "Toll/Core/HtsTollFees.h"

#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsToll
{
	namespace
	{
		const char* const Names[static_cast<int>(VehicleClass::Count)] = { "car", "lcv", "truck2", "truck3", "multi", "oversize" };
	}

	const char* ClassName(VehicleClass C)
	{
		const int I = static_cast<int>(C);
		return (I >= 0 && I < static_cast<int>(VehicleClass::Count)) ? Names[I] : "car";
	}

	bool ParseClass(const std::string& Name, VehicleClass& Out)
	{
		for (int I = 0; I < static_cast<int>(VehicleClass::Count); ++I) if (Name == Names[I]) { Out = static_cast<VehicleClass>(I); return true; }
		return false;
	}

	VehicleClass Classify(const VehicleInfo& V)
	{
		const int Axles = V.Axles < 2 ? 2 : V.Axles;
		if (Axles >= 7) return VehicleClass::Oversize;
		if (Axles >= 4) return VehicleClass::Multi;
		if (Axles == 3) return VehicleClass::Truck3;
		const bool bWeightKnown = std::isfinite(V.GrossT) && V.GrossT >= 0.0;
		if (!bWeightKnown) return VehicleClass::Truck2;                                      // an unknown weight is never taken for a light vehicle
		if (!V.bCommercial && V.GrossT <= 3.5) return VehicleClass::Car;
		if (V.GrossT <= 7.5) return VehicleClass::Lcv;                                     // light commercial vehicles, mini buses, heavy vans: up to 7.5 t
		return VehicleClass::Truck2;
	}

	bool ParseFeeTable(const HtsWorld::Json& Root, FeeTable& Out, std::string& Error)
	{
		FeeTable T;
		if (!Root.IsObject()) { Error = "fees: the file is not an object"; return false; }
		const HtsWorld::Json* M = Root.Find("multipliers");
		if (!M || !M->IsObject()) { Error = "fees: no \"multipliers\" object"; return false; }
		double Prev = 0.0;
		for (int I = 0; I < static_cast<int>(VehicleClass::Count); ++I)
		{
			const HtsWorld::Json* V = M->Find(Names[I]);
			if (!V || !V->IsNumber() || !std::isfinite(V->Number) || V->Number < 1.0 || V->Number > 50.0) { Error = std::string("fees: multiplier \"") + Names[I] + "\" is missing or not a number from 1 to 50"; return false; }
			if (V->Number < Prev) { Error = std::string("fees: multiplier \"") + Names[I] + "\" is below the class before it (a heavier class never pays less)"; return false; }
			T.Mult[I] = Prev = V->Number;
		}
		if (std::fabs(T.Mult[0] - 1.0) > 1e-9) { Error = "fees: the car multiplier must be 1"; return false; }
		T.RoundToRs = Root.NumberOr("round_to_rs", T.RoundToRs);
		T.ReturnFactor = Root.NumberOr("return_factor", T.ReturnFactor);
		T.ReturnHours = Root.NumberOr("return_hours", T.ReturnHours);
		T.MaxCarRs = Root.NumberOr("max_car_rs", T.MaxCarRs);
		if (!std::isfinite(T.RoundToRs) || T.RoundToRs < 1.0) { Error = "fees: round_to_rs must be at least 1"; return false; }
		if (!std::isfinite(T.ReturnFactor) || T.ReturnFactor < 0.0 || T.ReturnFactor > 1.0) { Error = "fees: return_factor must be from 0 to 1"; return false; }
		if (!std::isfinite(T.ReturnHours) || T.ReturnHours < 0.0 || T.ReturnHours > 24.0 * 31) { Error = "fees: return_hours must be from 0 to 744"; return false; }
		if (!std::isfinite(T.MaxCarRs) || T.MaxCarRs < T.RoundToRs) { Error = "fees: max_car_rs must be at least the rounding step"; return false; }
		Out = T;
		return true;
	}

	namespace
	{
		double Round(const FeeTable& T, double Rs)
		{
			const double R = std::floor(Rs / T.RoundToRs + 0.5) * T.RoundToRs;
			return R < T.RoundToRs ? T.RoundToRs : R;
		}
	}

	double SingleFee(const FeeTable& T, double CarRs, VehicleClass C)
	{
		if (!std::isfinite(CarRs) || CarRs <= 0.0 || CarRs > T.MaxCarRs) return 0.0;
		const int I = static_cast<int>(C);
		const double M = (I >= 0 && I < static_cast<int>(VehicleClass::Count)) ? T.Mult[I] : T.Mult[static_cast<int>(VehicleClass::Count) - 1];
		return Round(T, CarRs * M);
	}

	double CrossingFee(const FeeTable& T, double CarRs, VehicleClass C, double LastPaidHoursAgo)
	{
		const double Single = SingleFee(T, CarRs, C);
		if (Single <= 0.0) return 0.0;
		const bool bReturn = std::isfinite(LastPaidHoursAgo) && LastPaidHoursAgo >= 0.0 && LastPaidHoursAgo <= T.ReturnHours;
		return bReturn ? Round(T, Single * T.ReturnFactor) : Single;
	}
}
