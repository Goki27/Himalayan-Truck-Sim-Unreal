#include "Jobs/Core/HtsJobsData.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsJobs
{
	namespace
	{
		using JobsJson = HtsWorld::Json;

		bool JobsParseRoot(std::string_view Text, const char* Array, JobsJson& Root, const JobsJson*& Items, std::string& Error)
		{
			if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
			Items = Root.IsObject() ? Root.Find(Array) : nullptr;
			if (!Items || !Items->IsArray() || Items->Items.empty())
			{
				Error = std::string("the file needs a non-empty \"") + Array + "\" array";
				return false;
			}
			return true;
		}

		bool JobsLoc(const JobsJson& J, const char* Key, LocText& Out, const std::string& Where, std::string& Error)
		{
			const JobsJson* N = J.Find(Key);
			if (!N || !N->IsObject()) { Error = Where + ": no \"" + Key + "\" with en and hi"; return false; }
			Out.En = N->StringOr("en");
			Out.Hi = N->StringOr("hi");
			if (Out.En.empty() || Out.Hi.empty()) { Error = Where + ": the " + Key + " needs an English and a Hindi text"; return false; }
			return true;
		}

		bool JobsNum(const JobsJson& J, const char* Key, double Lo, double Hi, double& Out, const std::string& Where, std::string& Error, bool bRequired = true)
		{
			const JobsJson* V = J.Find(Key);
			if (!V) { if (bRequired) { Error = Where + ": \"" + Key + "\" is missing"; return false; } return true; }
			if (!V->IsNumber() || !std::isfinite(V->Number) || V->Number < Lo || V->Number > Hi)
			{
				Error = Where + ": \"" + Key + "\" must be a number from " + std::to_string(Lo) + " to " + std::to_string(Hi);
				return false;
			}
			Out = V->Number;
			return true;
		}

		std::string JobsRouteKey(const std::string& A, const std::string& B)
		{
			return A < B ? A + "|" + B : B + "|" + A;
		}
	}

	bool JobData::LoadCargo(std::string_view Text, std::string& Error)
	{
		CargoItems.clear();
		JobsJson Root;
		const JobsJson* Items = nullptr;
		if (!JobsParseRoot(Text, "cargo", Root, Items, Error)) return false;
		std::vector<Cargo> Out;
		std::set<std::string> Seen;
		for (size_t I = 0; I < Items->Items.size(); ++I)
		{
			const JobsJson& E = Items->Items[I];
			const std::string Where = "cargo[" + std::to_string(I) + "]";
			Cargo C;
			C.Id = E.StringOr("id");
			if (C.Id.empty() || !Seen.insert(C.Id).second) { Error = Where + ": the id is empty or repeated"; return false; }
			if (!JobsLoc(E, "name", C.Name, Where, Error)) return false;
			C.Class = E.StringOr("class");
			if (C.Class.empty()) { Error = Where + ": no class"; return false; }
			const JobsJson* Body = E.Find("body");
			if (!Body || !Body->IsArray() || Body->Items.empty()) { Error = Where + ": \"body\" must list at least one truck body"; return false; }
			for (const JobsJson& B : Body->Items) { if (!B.IsString() || B.Text.empty()) { Error = Where + ": a body is not a name"; return false; } C.Body.push_back(B.Text); }
			if (!JobsNum(E, "min_t", 0.1, 100.0, C.MinT, Where, Error) || !JobsNum(E, "max_t", 0.1, 100.0, C.MaxT, Where, Error)) return false;
			if (C.MaxT < C.MinT) { Error = Where + ": max_t is below min_t"; return false; }
			if (!JobsNum(E, "fragile", 0.0, 1.0, C.Fragile, Where, Error, false) || !JobsNum(E, "load_min", 0.0, 600.0, C.LoadMin, Where, Error, false) || !JobsNum(E, "premium", 0.1, 5.0, C.Premium, Where, Error, false)) return false;
			double Licence = 1.0;
			if (!JobsNum(E, "licence", 1.0, 3.0, Licence, Where, Error, false)) return false;
			C.Licence = static_cast<int>(Licence);
			C.bHazard = E.BoolOr("hazard", false);
			Out.push_back(std::move(C));
		}
		CargoItems = std::move(Out);
		return true;
	}

	bool JobData::LoadPlaces(std::string_view Text, std::string& Error)
	{
		PlaceItems.clear();
		JobsJson Root;
		const JobsJson* Items = nullptr;
		if (!JobsParseRoot(Text, "places", Root, Items, Error)) return false;
		std::vector<Place> Out;
		std::set<std::string> Seen;
		for (size_t I = 0; I < Items->Items.size(); ++I)
		{
			const JobsJson& E = Items->Items[I];
			const std::string Where = "places[" + std::to_string(I) + "]";
			Place P;
			P.Id = E.StringOr("id");
			if (P.Id.empty() || !Seen.insert(P.Id).second) { Error = Where + ": the id is empty or repeated"; return false; }
			if (!JobsLoc(E, "name", P.Name, Where, Error)) return false;
			double Size = 1.0;
			if (!JobsNum(E, "lat", -90.0, 90.0, P.Lat, Where, Error) || !JobsNum(E, "lon", -180.0, 180.0, P.Lon, Where, Error) || !JobsNum(E, "size", 1.0, 3.0, Size, Where, Error, false)) return false;
			P.Size = static_cast<int>(Size);
			P.bFuel = E.BoolOr("fuel", false);
			P.StartArea = E.StringOr("start_area", "");
			for (const char* Which : { "produces", "wants" })
			{
				const JobsJson* M = E.Find(Which);
				if (!M) continue;
				if (!M->IsObject()) { Error = Where + ": \"" + Which + "\" must be an object of cargo ids"; return false; }
				for (size_t K = 0; K < M->Keys.size() && K < M->Items.size(); ++K)
				{
					if (!M->Items[K].IsNumber() || M->Items[K].Number < 1.0 || M->Items[K].Number > 100.0) { Error = Where + ": the weight of " + M->Keys[K] + " must be 1 to 100"; return false; }
					(Which[0] == 'p' ? P.Produces : P.Wants)[M->Keys[K]] = static_cast<int>(M->Items[K].Number);
				}
			}
			Out.push_back(std::move(P));
		}
		PlaceItems = std::move(Out);
		return true;
	}

	bool JobData::LoadTrucks(std::string_view Text, std::string& Error)
	{
		TruckItems.clear();
		JobsJson Root;
		const JobsJson* Items = nullptr;
		if (!JobsParseRoot(Text, "trucks", Root, Items, Error)) return false;
		std::vector<TruckDef> Out;
		std::set<std::string> Seen;
		for (size_t I = 0; I < Items->Items.size(); ++I)
		{
			const JobsJson& E = Items->Items[I];
			const std::string Where = "trucks[" + std::to_string(I) + "]";
			TruckDef T;
			T.Id = E.StringOr("id");
			if (T.Id.empty() || !Seen.insert(T.Id).second) { Error = Where + ": the id is empty or repeated"; return false; }
			if (!JobsLoc(E, "name", T.Name, Where, Error)) return false;
			T.Body = E.StringOr("body");
			if (T.Body.empty()) { Error = Where + ": no body"; return false; }
			double Licence = 1.0;
			if (!JobsNum(E, "kerb_t", 0.5, 100.0, T.KerbT, Where, Error) || !JobsNum(E, "max_t", 0.1, 100.0, T.MaxT, Where, Error) || !JobsNum(E, "tank_l", 10.0, 2000.0, T.TankL, Where, Error)
				|| !JobsNum(E, "bsfc", 100.0, 500.0, T.Bsfc, Where, Error) || !JobsNum(E, "cda", 0.5, 30.0, T.Cda, Where, Error) || !JobsNum(E, "crr", 0.001, 0.1, T.Crr, Where, Error)
				|| !JobsNum(E, "price", 0.0, 1e9, T.Price, Where, Error, false) || !JobsNum(E, "licence", 1.0, 3.0, Licence, Where, Error, false)) return false;
			T.Licence = static_cast<int>(Licence);
			Out.push_back(std::move(T));
		}
		TruckItems = std::move(Out);
		return true;
	}

	bool JobData::LoadEconomy(std::string_view Text, std::string& Error)
	{
		Eco_ = Economy();
		JobsJson Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		if (!Root.IsObject()) { Error = "the file is not an object"; return false; }
		Economy E;
		const std::string W = "economy";
		auto Section = [&](const char* Name) -> const JobsJson* { const JobsJson* S = Root.Find(Name); return (S && S->IsObject()) ? S : nullptr; };
		if (!JobsNum(Root, "clock_scale", 1.0, 1000.0, E.ClockScale, W, Error, false)) return false;
		if (const JobsJson* S = Section("diesel"))
			if (!JobsNum(*S, "reference_price", 10.0, 1000.0, E.DieselRefPrice, "diesel", Error, false) || !JobsNum(*S, "density_kg_per_l", 0.5, 1.2, E.DieselDensity, "diesel", Error, false)
				|| !JobsNum(*S, "driveline_efficiency", 0.2, 1.0, E.DrivelineEfficiency, "diesel", Error, false) || !JobsNum(*S, "air_density", 0.5, 2.0, E.AirDensity, "diesel", Error, false)) return false;
		if (const JobsJson* S = Section("cost"))
			if (!JobsNum(*S, "wear_per_km", 0.0, 1000.0, E.WearPerKm, "cost", Error, false) || !JobsNum(*S, "wage_per_hour", 0.0, 10000.0, E.WagePerHour, "cost", Error, false) || !JobsNum(*S, "flat_speed_kmh", 5.0, 200.0, E.FlatSpeedKmh, "cost", Error, false)
				|| !JobsNum(*S, "hill_speed_kmh", 3.0, 200.0, E.HillSpeedKmh, "cost", Error, false) || !JobsNum(*S, "hill_full_climb_per_km", 1.0, 500.0, E.HillFullClimbPerKm, "cost", Error, false)
				|| !JobsNum(*S, "cruise_ms", 3.0, 40.0, E.CruiseMs, "cost", Error, false) || !JobsNum(*S, "min_price", 0.0, 1e7, E.MinPrice, "cost", Error, false)) return false;
		if (const JobsJson* S = Section("margin"))
			for (size_t I = 0; I < S->Keys.size() && I < S->Items.size(); ++I)
			{
				if (!S->Items[I].IsNumber() || S->Items[I].Number < 1.0 || S->Items[I].Number > 10.0) { Error = "margin." + S->Keys[I] + " must be 1 to 10"; return false; }
				E.Margin[S->Keys[I]] = S->Items[I].Number;
			}
		if (const JobsJson* S = Section("driver_share"))
			if (!JobsNum(*S, "company", 0.01, 1.0, E.ShareCompany, "driver_share", Error, false) || !JobsNum(*S, "own", 0.01, 1.0, E.ShareOwn, "driver_share", Error, false)) return false;
		if (const JobsJson* S = Section("deadline"))
			if (!JobsNum(*S, "slack", 1.0, 10.0, E.DeadlineSlack, "deadline", Error, false) || !JobsNum(*S, "extra_minutes", 0.0, 600.0, E.DeadlineExtraMin, "deadline", Error, false)
				|| !JobsNum(*S, "urgent_slack", 1.0, 10.0, E.UrgentSlack, "deadline", Error, false) || !JobsNum(*S, "urgent_premium", 0.0, 2.0, E.UrgentPremium, "deadline", Error, false)) return false;
		if (const JobsJson* S = Section("early"))
			if (!JobsNum(*S, "left_fraction", 0.0, 0.9, E.EarlyLeftFraction, "early", Error, false) || !JobsNum(*S, "bonus", 0.0, 1.0, E.EarlyBonus, "early", Error, false)) return false;
		if (const JobsJson* S = Section("late"))
			if (!JobsNum(*S, "step_minutes", 0.5, 600.0, E.LateStepMin, "late", Error, false) || !JobsNum(*S, "per_step", 0.0, 1.0, E.LatePerStep, "late", Error, false) || !JobsNum(*S, "cap", 0.0, 1.0, E.LateCap, "late", Error, false)) return false;
		if (const JobsJson* S = Section("damage"))
			if (!JobsNum(*S, "pay_loss_per_unit", 0.0, 10.0, E.DamagePayLoss, "damage", Error, false) || !JobsNum(*S, "base_sensitivity", 0.0, 10.0, E.DamageBase, "damage", Error, false)) return false;
		if (const JobsJson* S = Section("fines"))
			if (!JobsNum(*S, "speeding", 0.0, 1e6, E.FineSpeeding, "fines", Error, false) || !JobsNum(*S, "overload_per_tonne", 0.0, 1e6, E.FineOverloadPerTonne, "fines", Error, false)
				|| !JobsNum(*S, "red_light", 0.0, 1e6, E.FineRedLight, "fines", Error, false) || !JobsNum(*S, "wrong_side", 0.0, 1e6, E.FineWrongSide, "fines", Error, false)) return false;
		if (!JobsNum(Root, "abandon_fee_fraction", 0.0, 1.0, E.AbandonFeeFraction, W, Error, false)) return false;
		if (const JobsJson* S = Section("fuel_station"))
			if (!JobsNum(*S, "markup_remote", 0.0, 1.0, E.StationMarkupRemote, "fuel_station", Error, false) || !JobsNum(*S, "daily_wobble", 0.0, 0.5, E.StationWobble, "fuel_station", Error, false)
				|| !JobsNum(*S, "min_price", 1.0, 1000.0, E.StationMinPrice, "fuel_station", Error, false) || !JobsNum(*S, "max_price", 1.0, 1000.0, E.StationMaxPrice, "fuel_station", Error, false)) return false;
		if (E.StationMaxPrice < E.StationMinPrice) { Error = "fuel_station: max_price is below min_price"; return false; }
		if (const JobsJson* S = Section("tow"))
			if (!JobsNum(*S, "base", 0.0, 1e6, E.TowBase, "tow", Error, false) || !JobsNum(*S, "per_km", 0.0, 1e5, E.TowPerKm, "tow", Error, false)) return false;
		if (const JobsJson* S = Section("loan"))
			if (!JobsNum(*S, "max_debt", 0.0, 1e9, E.MaxDebt, "loan", Error, false)) return false;
		if (const JobsJson* S = Section("licence"))
			if (!JobsNum(*S, "level2_reputation", 0.0, 1e6, E.Licence2Rep, "licence", Error, false) || !JobsNum(*S, "level3_reputation", 0.0, 1e6, E.Licence3Rep, "licence", Error, false)) return false;
		if (const JobsJson* S = Section("reputation"))
			if (!JobsNum(*S, "per_10_km", -100.0, 100.0, E.RepPer10Km, "reputation", Error, false) || !JobsNum(*S, "on_time", -100.0, 100.0, E.RepOnTime, "reputation", Error, false) || !JobsNum(*S, "early", -100.0, 100.0, E.RepEarly, "reputation", Error, false)
				|| !JobsNum(*S, "late", -100.0, 100.0, E.RepLate, "reputation", Error, false) || !JobsNum(*S, "failed", -100.0, 100.0, E.RepFailed, "reputation", Error, false)) return false;
		const JobsJson* P = Root.Find("presets");
		if (!P || !P->IsArray() || P->Items.empty()) { Error = "the file needs a non-empty \"presets\" array (relaxed, normal, hard)"; return false; }
		std::set<std::string> Ids;
		for (size_t I = 0; I < P->Items.size(); ++I)
		{
			const JobsJson& J = P->Items[I];
			const std::string Where = "presets[" + std::to_string(I) + "]";
			Preset Pr;
			Pr.Id = J.StringOr("id");
			if (Pr.Id.empty() || !Ids.insert(Pr.Id).second) { Error = Where + ": the id is empty or repeated"; return false; }
			if (!JobsNum(J, "pay", 0.1, 10.0, Pr.Pay, Where, Error) || !JobsNum(J, "fines", 0.0, 10.0, Pr.Fines, Where, Error) || !JobsNum(J, "fuel_price", 0.1, 10.0, Pr.FuelPrice, Where, Error)
				|| !JobsNum(J, "deadline_slack", 0.1, 10.0, Pr.DeadlineSlack, Where, Error) || !JobsNum(J, "damage", 0.0, 10.0, Pr.Damage, Where, Error)
				|| !JobsNum(J, "start_money", 0.0, 1e9, Pr.StartMoney, Where, Error, false)) return false;
			E.Presets.push_back(Pr);
		}
		Eco_ = std::move(E);
		return true;
	}

	bool JobData::AddFullScale(std::string_view Text, std::string& Error)
	{
		JobData Add;
		if (!Add.LoadPlaces(Text, Error) || !Add.LoadYards(Text, Error) || !Add.LoadRoutes(Text, Error)) return false;
		for (const Place& P : Add.PlaceItems)
		{
			if (FindPlace(P.Id)) { Error = "place " + P.Id + " exists already"; return false; }
			if (!Add.FindYard(P.Id)) { Error = "place " + P.Id + " has no yard"; return false; }
		}
		for (const Route& R : Add.RouteItems)
			if (!Add.FindPlace(R.A) || !Add.FindPlace(R.B)) { Error = "route " + R.A + " - " + R.B + " leaves its level"; return false; }
		for (Place& P : Add.PlaceItems) { P.bFullScale = true; PlaceItems.push_back(std::move(P)); }
		for (Yard& Y : Add.YardItems) YardItems.push_back(std::move(Y));
		for (const auto& [Key, I] : Add.RouteIndex) RouteIndex[Key] = I + RouteItems.size();
		for (Route& R : Add.RouteItems) RouteItems.push_back(std::move(R));
		return true;
	}

	std::string JobData::PlaceForStart(const std::string& SavedPlace, std::string_view AreaId) const
	{
		const Place* Saved = FindPlace(SavedPlace);
		const Place* Start = FindPlaceForArea(AreaId);
		return Saved && Start && Saved->bFullScale != Start->bFullScale ? Start->Id : SavedPlace;
	}

	bool JobData::LoadRoutes(std::string_view Text, std::string& Error)
	{
		RouteItems.clear();
		RouteIndex.clear();
		JobsJson Root;
		const JobsJson* Items = nullptr;
		if (!JobsParseRoot(Text, "routes", Root, Items, Error)) return false;
		std::vector<Route> Out;
		std::map<std::string, size_t> Index;
		for (size_t I = 0; I < Items->Items.size(); ++I)
		{
			const JobsJson& E = Items->Items[I];
			const std::string Where = "routes[" + std::to_string(I) + "]";
			Route R;
			R.A = E.StringOr("a");
			R.B = E.StringOr("b");
			if (R.A.empty() || R.B.empty() || R.A == R.B) { Error = Where + ": a route needs two different places"; return false; }
			if (!JobsNum(E, "km", 0.01, 5000.0, R.Km, Where, Error) || !JobsNum(E, "climb_up_m", 0.0, 20000.0, R.ClimbUpM, Where, Error, false) || !JobsNum(E, "climb_down_m", 0.0, 20000.0, R.ClimbDownM, Where, Error, false)
				|| !JobsNum(E, "max_grade_pct", 0.0, 100.0, R.MaxGradePct, Where, Error, false)) return false;
			if (R.B < R.A) { std::swap(R.A, R.B); std::swap(R.ClimbUpM, R.ClimbDownM); }   // stored with A < B
			const std::string Key = R.A + "|" + R.B;
			if (Index.count(Key)) { Error = Where + ": the route is listed twice"; return false; }
			Index[Key] = Out.size();
			Out.push_back(std::move(R));
		}
		RouteItems = std::move(Out);
		RouteIndex = std::move(Index);
		return true;
	}

	bool JobData::LoadYards(std::string_view Text, std::string& Error)
	{
		YardItems.clear();
		JobsJson Root;
		const JobsJson* Items = nullptr;
		if (!JobsParseRoot(Text, "yards", Root, Items, Error)) return false;
		std::vector<Yard> Out;
		std::set<std::string> Seen;
		for (size_t I = 0; I < Items->Items.size(); ++I)
		{
			const JobsJson& E = Items->Items[I];
			const std::string Where = "yards[" + std::to_string(I) + "]";
			Yard Y;
			Y.Id = E.StringOr("id");
			if (Y.Id.empty() || !Seen.insert(Y.Id).second) { Error = Where + ": the id is empty or repeated"; return false; }
			if (!JobsNum(E, "x", -1e6, 1e6, Y.X, Where, Error) || !JobsNum(E, "y", -1e6, 1e6, Y.Y, Where, Error) || !JobsNum(E, "z", -1e5, 1e5, Y.Z, Where, Error) || !JobsNum(E, "alt_m", -500.0, 9000.0, Y.AltM, Where, Error, false) || !JobsNum(E, "road_dist_m", 0.0, 1e6, Y.RoadDistM, Where, Error, false)) return false;
			Out.push_back(std::move(Y));
		}
		YardItems = std::move(Out);
		return true;
	}

	const Cargo* JobData::FindCargo(std::string_view Id) const
	{
		for (const Cargo& C : CargoItems) if (C.Id == Id) return &C;
		return nullptr;
	}

	const Place* JobData::FindPlace(std::string_view Id) const
	{
		for (const Place& P : PlaceItems) if (P.Id == Id) return &P;
		return nullptr;
	}

	const TruckDef* JobData::FindTruck(std::string_view Id) const
	{
		for (const TruckDef& T : TruckItems) if (T.Id == Id) return &T;
		return nullptr;
	}

	const Preset* JobData::FindPreset(std::string_view Id) const
	{
		for (const Preset& P : Eco_.Presets) if (P.Id == Id) return &P;
		return nullptr;
	}

	const Place* JobData::FindPlaceForArea(std::string_view AreaId) const
	{
		if (AreaId.empty()) return nullptr;
		for (auto It = PlaceItems.rbegin(); It != PlaceItems.rend(); ++It) if (It->StartArea == AreaId) return &*It;   // the last one: a 1:1 level takes a start over
		return nullptr;
	}

	const Yard* JobData::FindYard(std::string_view Id) const
	{
		for (const Yard& Y : YardItems) if (Y.Id == Id) return &Y;
		return nullptr;
	}

	bool JobData::FindRoute(std::string_view From, std::string_view To, Route& Out) const
	{
		if (From == To) return false;
		const auto It = RouteIndex.find(JobsRouteKey(std::string(From), std::string(To)));
		if (It == RouteIndex.end()) return false;
		Out = RouteItems[It->second];
		if (Out.A != From) { std::swap(Out.A, Out.B); std::swap(Out.ClimbUpM, Out.ClimbDownM); }
		return true;
	}

	std::vector<std::string> JobData::Problems() const
	{
		std::vector<std::string> Out;
		std::set<std::string> KnownBodies = { "box", "reefer", "fuel_tanker" };   // bodies that come with the trailers
		std::set<std::string> TruckBodies;
		for (const TruckDef& T : TruckItems) { KnownBodies.insert(T.Body); TruckBodies.insert(T.Body); }
		std::set<std::string> UsedBodies;
		for (const Cargo& C : CargoItems)
		{
			if (!Eco_.Margin.count(C.Class)) Out.push_back("cargo " + C.Id + ": the class " + C.Class + " has no margin in economy.json");
			bool bKnown = false;
			for (const std::string& B : C.Body) { UsedBodies.insert(B); if (KnownBodies.count(B)) bKnown = true; }
			if (!bKnown) Out.push_back("cargo " + C.Id + ": no truck body of the game or of the planned trailers can carry it");
		}
		for (const std::string& B : TruckBodies) if (!UsedBodies.count(B)) Out.push_back("truck body " + B + " carries no cargo of cargo.json");
		for (const Place& P : PlaceItems)
			for (const auto* Map : { &P.Produces, &P.Wants })
				for (const auto& [Id, W] : *Map) if (!FindCargo(Id)) Out.push_back("place " + P.Id + ": the cargo " + Id + " does not exist");
		// a cargo that leaves a place must be wanted somewhere else, and a cargo that is wanted must leave from somewhere: otherwise a job can never be made of it
		std::set<std::string> Produced, Wanted;
		for (const Place& P : PlaceItems) { for (const auto& [Id, W] : P.Produces) Produced.insert(Id); for (const auto& [Id, W] : P.Wants) Wanted.insert(Id); }
		for (const std::string& Id : Produced) if (!Wanted.count(Id)) Out.push_back("cargo " + Id + ": produced at a place but wanted nowhere");
		for (const std::string& Id : Wanted) if (!Produced.count(Id)) Out.push_back("cargo " + Id + ": wanted at a place but produced nowhere");
		for (const Yard& Y : YardItems) if (!FindPlace(Y.Id)) Out.push_back("yard " + Y.Id + ": no such place");
		for (const Route& R : RouteItems)
		{
			if (!FindPlace(R.A)) Out.push_back("route " + R.A + " - " + R.B + ": unknown place " + R.A);
			if (!FindPlace(R.B)) Out.push_back("route " + R.A + " - " + R.B + ": unknown place " + R.B);
			if (!(R.Km > 0.0)) Out.push_back("route " + R.A + " - " + R.B + ": the distance is not positive");
		}
		return Out;
	}
}
