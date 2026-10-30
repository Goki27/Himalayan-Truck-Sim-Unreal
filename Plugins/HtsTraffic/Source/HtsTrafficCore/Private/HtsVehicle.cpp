#include "HtsVehicle.h"

namespace Hts
{
	std::vector<Personality> DefaultPersonalities()
	{
		std::vector<Personality> Out;
		Personality Careful;
		Careful.Name = "Careful";
		Careful.Weight = 3.0;
		Careful.SpeedFactor = Range(0.75, 0.9);
		Careful.TimeHeadway = Range(1.8, 2.4);
		Careful.ReactionTime = Range(0.9, 1.3);
		Careful.OvertakeSafety = 1.4;
		Careful.Patience = Range(20.0, 45.0);
		Careful.Cornering = 0.85;
		Careful.HornAtBends = 0.35;
		Careful.Impatience = 0.1;
		Careful.Courtesy = 0.9;
		Careful.Wander = 0.05;
		Out.push_back(Careful);

		Personality Normal;
		Normal.Name = "Normal";
		Normal.Weight = 5.0;
		Normal.RuleBreaking = 0.06;
		Out.push_back(Normal);

		Personality Rash;
		Rash.Name = "Rash";
		Rash.Weight = 1.5;
		Rash.SpeedFactor = Range(1.0, 1.15);
		Rash.TimeHeadway = Range(0.7, 1.0);
		Rash.ReactionTime = Range(0.5, 0.8);
		Rash.OvertakeSafety = 0.6;
		Rash.Patience = Range(3.0, 7.0);
		Rash.Cornering = 1.3;
		Rash.HornAtBends = 0.3;
		Rash.Impatience = 0.9;
		Rash.Courtesy = 0.2;
		Rash.Wander = 0.12;
		Rash.RuleBreaking = 0.4;
		Out.push_back(Rash);

		Personality Sleepy;
		Sleepy.Name = "Sleepy";
		Sleepy.Weight = 0.5;
		Sleepy.SpeedFactor = Range(0.8, 0.95);
		Sleepy.TimeHeadway = Range(1.5, 2.0);
		Sleepy.ReactionTime = Range(1.5, 2.2);
		Sleepy.OvertakeSafety = 1.1;
		Sleepy.Patience = Range(25.0, 60.0);
		Sleepy.Cornering = 0.9;
		Sleepy.HornAtBends = 0.05;
		Sleepy.Impatience = 0.05;
		Sleepy.Courtesy = 0.4;
		Sleepy.Wander = 0.35;
		Sleepy.RuleBreaking = 0.03;
		Out.push_back(Sleepy);
		return Out;
	}

	std::vector<VehicleType> DefaultVehicleTypes()
	{
		struct Row
		{
			const char* Name;
			VehicleCategory Cat;
			double Len, Wid, Hei, VMax, Acc, CBr, MBr, PW, Mass, Lat;
			bool bHeavy, bTwo;
			double Day, Night;
		};
		// Mass, W/kg and top speed from Docs/Research/TRAFFIC_VEHICLE_REFERENCE.md (2026-10-27): the real vehicle each mesh comes from, as it
		// drives (kerb plus people or part of the load); the top speed is MoRTH S.O. 1522(E) for the class on other roads (cars 70, buses and
		// goods 60, three-wheelers 50, two-wheelers 60) where the vehicle could go faster. Tests/Test_Driver.cpp names the source of every row.
		// The day weights are the producer's mix for the hill highway (D74, 2026-10-27, a design value): cars 45 %, two-wheelers 20 %, goods
		// vehicles of every size 20 %, buses 10 %, the rest 5 %; they sum to 100. The night weights keep the night's own character (trucks up).
		static const Row Rows[] = {
			{ "Hatchback", VehicleCategory::Hatchback, 3.8, 1.7, 1.5, 70, 2.4, 2.6, 7.5, 55, 900, 2.8, false, false, 18.0, 1.0 },
			{ "Sedan", VehicleCategory::Hatchback, 4.5, 1.8, 1.45, 70, 2.4, 2.6, 7.5, 60, 1200, 2.8, false, false, 7.0, 0.4 },
			{ "Tourist car", VehicleCategory::Hatchback, 4.6, 1.85, 1.5, 70, 2.8, 2.6, 7.5, 80, 1400, 3.0, false, false, 4.0, 0.1 },
			{ "SUV", VehicleCategory::Suv, 4.6, 1.85, 1.75, 70, 2.2, 2.6, 7.5, 55, 1600, 2.6, false, false, 6.0, 0.4 },
			{ "Hill taxi", VehicleCategory::Suv, 4.4, 1.8, 1.8, 70, 2.1, 2.6, 7.5, 45, 1800, 2.6, false, false, 7.0, 0.6 },
			{ "Pickup", VehicleCategory::Pickup, 5.2, 1.9, 1.8, 60, 1.8, 2.6, 7.5, 28, 2600, 2.3, false, false, 3.0, 0.4 },
			{ "Van", VehicleCategory::MiniTruck, 4.6, 1.8, 1.8, 60, 1.6, 2.6, 7.5, 40, 1200, 2.2, false, false, 2.5, 0.3 },
			{ "Shared van", VehicleCategory::MiniTruck, 5.0, 1.9, 2.1, 60, 1.6, 2.6, 7.5, 25, 3500, 2.2, false, false, 2.0, 0.2 },
			{ "Mini truck", VehicleCategory::MiniTruck, 5.8, 2.0, 2.0, 55, 1.0, 2.6, 7.5, 9, 1670, 2.2, false, false, 3.5, 0.8 },
			{ "Medium truck", VehicleCategory::Truck, 7.2, 2.4, 2.7, 50, 0.8, 2.0, 5.5, 10, 10000, 1.5, true, false, 3.0, 2.5 },
			{ "Goods truck", VehicleCategory::Truck, 8.0, 2.5, 3.6, 50, 0.8, 2.0, 5.5, 10, 11000, 1.5, true, false, 2.0, 2.0 },
			{ "Army truck", VehicleCategory::Truck, 6.6, 2.4, 2.7, 45, 0.8, 2.0, 5.5, 10, 10500, 1.5, true, false, 0.5, 0.15 },
			{ "Lorry", VehicleCategory::Truck, 7.6, 2.5, 3.2, 55, 0.9, 2.0, 5.5, 9, 9000, 1.6, true, false, 1.0, 0.8 },
			{ "Hill bus", VehicleCategory::Bus, 11.0, 2.5, 3.0, 60, 0.9, 2.0, 5.5, 8.5, 13000, 1.6, true, false, 7.5, 0.25 },
			{ "Old bus", VehicleCategory::Bus, 10.5, 2.5, 3.1, 50, 0.8, 2.0, 5.5, 9, 11000, 1.5, true, false, 2.5, 0.1 },
			{ "Fuel tanker", VehicleCategory::Tanker, 8.5, 2.5, 3.2, 45, 0.7, 2.0, 5.5, 5.3, 25000, 1.4, true, false, 0.5, 0.5 },
			// the one sport-bike mesh has lettering in its textures; a commuter bike (190 kg, 32 W/kg) gets its own row when it has a mesh, not before (two rows of one category share the mesh)
			{ "Motorbike", VehicleCategory::Motorbike, 2.0, 0.8, 1.2, 60, 3.0, 2.6, 7.5, 420, 340, 3.0, false, true, 13.0, 0.6 },
			{ "Scooter", VehicleCategory::Scooter, 1.8, 0.7, 1.4, 55, 2.5, 2.6, 7.5, 32, 180, 2.8, false, true, 7.0, 0.2 },
			{ "Road roller", VehicleCategory::Tractor, 4.5, 2.3, 3.0, 12, 0.6, 2.0, 5.5, 10, 9600, 1.2, true, false, 0.2, 0.0 },
			// added for the producer's rigged Indian traffic (2026-10-24): auto-rickshaw, people carrier, panel van
			{ "Auto-rickshaw", VehicleCategory::ThreeWheeler, 2.6, 1.4, 1.7, 50, 1.2, 2.4, 6.5, 11, 700, 2.2, false, false, 4.8, 1.0 },
			{ "People carrier", VehicleCategory::Mpv, 4.8, 1.85, 1.7, 70, 2.0, 2.6, 7.5, 50, 1900, 2.5, false, false, 3.0, 0.3 },
			{ "Panel van", VehicleCategory::Van, 5.0, 1.9, 2.0, 60, 1.6, 2.6, 7.5, 34, 2800, 2.2, false, false, 2.0, 0.5 },
		};
		std::vector<VehicleType> Out;
		for (const Row& R : Rows)
		{
			VehicleType T;
			T.Name = R.Name;
			T.Category = R.Cat;
			T.Length = R.Len;
			T.Width = R.Wid;
			T.Height = R.Hei;
			T.MaxSpeedKmh = R.VMax;
			T.Acceleration = R.Acc;
			T.ComfortBrake = R.CBr;
			T.MaxBrake = R.MBr;
			T.PowerToWeight = R.PW;
			T.MassKg = R.Mass;
			T.ComfortLateral = R.Lat;
			T.bHeavy = R.bHeavy;
			T.bTwoWheeler = R.bTwo;
			T.DayWeight = R.Day;
			T.NightWeight = R.Night;
			Out.push_back(T);
		}
		return Out;
	}

	namespace
	{
		/** How much more (or less) likely a personality is for a kind of vehicle, producer 2026-10-24: "a patient bus
		 *  driver, an aggressive taxi, a timid scooter, a truck that lugs uphill and crawls downhill" -- temperament by
		 *  vehicle kind, not pure chance. Matched by name against DefaultPersonalities(); an unmatched or custom
		 *  personality (a name this does not recognise) is left at 1.0, unbiased. */
		double PersonalityBiasFor(const VehicleType& T, const Personality& P)
		{
			if (T.bTwoWheeler) return P.Name == "Careful" ? 2.0 : P.Name == "Sleepy" ? 1.5 : P.Name == "Rash" ? 0.4 : 1.0; // timid scooter/motorbike
			if (T.Category == VehicleCategory::Bus) return P.Name == "Careful" ? 2.5 : P.Name == "Rash" ? 0.3 : 1.0;       // patient bus driver
			if (T.bHeavy) return P.Name == "Careful" ? 1.8 : P.Name == "Rash" ? 0.5 : 1.0;                                 // truck/tanker: mindful of the load and the climb
			if (T.Category == VehicleCategory::Hatchback || T.Category == VehicleCategory::Suv) return P.Name == "Rash" ? 1.6 : P.Name == "Careful" ? 0.7 : 1.0; // ordinary cars and taxis: the ones weaving through
			return 1.0;
		}
	}

	const char* ToString(Quirk Q)
	{
		static const char* const Names[] = { "None", "NoYield", "Tailgater", "BendPasser" };
		const size_t I = static_cast<size_t>(Q);
		return I < sizeof(Names) / sizeof(Names[0]) ? Names[I] : "?";
	}

	Quirk PickQuirk(const VehicleType& T, const Personality& P, Rng& R, double Scale)
	{
		if (!(Scale > 0.0) || !(P.RuleBreaking > 0.0) || !IsFinite(Scale)) return Quirk::None;
		// who breaks the rules: ordinary cars and taxis most (the outside-plate car, the hurried taxi), two-wheelers push in, a bus driver with
		// 40 people behind him and a loaded truck least
		const double Kind = T.bTwoWheeler ? 1.3 : T.Category == VehicleCategory::Bus ? 0.5 : T.bHeavy ? 0.4 : (T.Category == VehicleCategory::Hatchback || T.Category == VehicleCategory::Suv) ? 1.4 : 1.0;
		if (!R.Chance(Min(1.0, P.RuleBreaking * Kind * Scale))) return Quirk::None;
		// which habit: a heavy vehicle never passes on a bend (it could not get back in), the rest is a share
		const double WNoYield = 0.4, WTail = 0.35, WBend = T.bHeavy ? 0.0 : 0.25;
		const double X = R.NextDouble() * (WNoYield + WTail + WBend);
		return X < WNoYield ? Quirk::NoYield : X < WNoYield + WTail ? Quirk::Tailgater : Quirk::BendPasser;
	}

	const Personality* PickPersonality(const std::vector<Personality>& Table, Rng& R, const VehicleType* ForType)
	{
		if (Table.empty()) return nullptr;
		const auto Share = [&](const Personality& P) { return Max(0.0, P.Weight) * (ForType != nullptr ? PersonalityBiasFor(*ForType, P) : 1.0); };
		double Total = 0.0;
		for (const Personality& P : Table) Total += Share(P);
		double X = R.NextDouble() * Total;
		for (const Personality& P : Table)
		{
			X -= Share(P);
			if (X <= 0.0) return &P;
		}
		return &Table.back();
	}

	const VehicleType* PickVehicle(const std::vector<VehicleType>& Table, Rng& R, bool bNight, bool bSingleLane)
	{
		double Total = 0.0;
		for (const VehicleType& V : Table)
			if (!(bSingleLane && V.bAvoidSingleLane)) Total += Max(0.0, bNight ? V.NightWeight : V.DayWeight);
		if (!(Total > 0.0)) return nullptr;
		double X = R.NextDouble() * Total;
		const VehicleType* Last = nullptr;
		for (const VehicleType& V : Table)
		{
			if (bSingleLane && V.bAvoidSingleLane) continue;
			const double W = Max(0.0, bNight ? V.NightWeight : V.DayWeight);
			if (W <= 0.0) continue;
			Last = &V;
			X -= W;
			if (X <= 0.0) return &V;
		}
		return Last;
	}
}

namespace Hts
{
	VehicleEnvelope EnvelopeOf(const VehicleType& T)
	{
		VehicleClass C = VehicleClass::Car;
		switch (T.Category)
		{
		case VehicleCategory::Hatchback: C = VehicleClass::Car; break;
		case VehicleCategory::Suv: case VehicleCategory::Mpv: C = VehicleClass::Suv; break;
		case VehicleCategory::Pickup: case VehicleCategory::MiniTruck: case VehicleCategory::Van: case VehicleCategory::Tractor: C = VehicleClass::Lcv; break;
		case VehicleCategory::Bus: C = VehicleClass::Bus; break;
		case VehicleCategory::Truck: C = VehicleClass::RigidTruck; break;
		case VehicleCategory::Tanker: C = VehicleClass::Tanker; break;
		case VehicleCategory::Motorbike: C = VehicleClass::Motorbike; break;
		case VehicleCategory::Scooter: C = VehicleClass::Scooter; break;
		case VehicleCategory::ThreeWheeler: C = VehicleClass::ThreeWheeler; break;
		}
		VehicleEnvelope E = ClassEnvelope(C);
		if (T.Length > 0.5 && T.Width > 0.2 && std::isfinite(T.Length) && std::isfinite(T.Width))
		{
			const double K = T.Length / E.Length();
			E.Wheelbase *= K;
			E.FrontOverhang *= K;
			E.RearOverhang *= K;
			E.MirrorWidth = T.Width + (E.MirrorWidth - E.Width);
			E.Track *= T.Width / E.Width;
			E.Width = T.Width;
		}
		if (T.Height > 0.5 && std::isfinite(T.Height)) E.Height = T.Height;
		if (T.MassKg > 10.0 && std::isfinite(T.MassKg)) E.KerbKg = T.MassKg;
		if (T.MaxSpeedKmh > 1.0 && std::isfinite(T.MaxSpeedKmh)) E.MaxSpeedKmh = Min(E.MaxSpeedKmh, T.MaxSpeedKmh);
		E.Name = T.Name;
		E.Source = std::string("class preset (") + ToString(C) + ") scaled to the vehicle type";
		if (!E.IsValid()) E = ClassEnvelope(C);
		return E;
	}
}
