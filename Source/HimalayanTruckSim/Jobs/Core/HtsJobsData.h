// The data of the job market, plain C++ (no Unreal types), loaded from Data/Jobs: the cargo, the freight places, the trucks as the economy sees them, the numbers of the economy and the measured road distances between the places (routes.json,
// made from the generated road network by the tool Debug_BuildRoutes of Tests/UiCore). Everything a job is made of comes from here; nothing about cargo, places or money is written into the code. Docs/UI_SYSTEM.md, sections jobs and economy.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "UI/Core/HtsUiStrings.h"

namespace HtsJobs
{
	struct LocText
	{
		std::string En, Hi;
		/** The text in a language; Hindi falls back to English when it is empty. */
		const std::string& Get(HtsUi::Lang L) const { return (L == HtsUi::Lang::Hi && !Hi.empty()) ? Hi : En; }
	};

	struct Cargo
	{
		std::string Id;
		LocText Name;
		std::string Class;                 // bulk, general, heavy, perishable, liquid, fragile, hazard
		std::vector<std::string> Body;     // truck bodies that can carry it
		double MinT = 1.0, MaxT = 10.0;    // tonnes of one job
		double Fragile = 0.0;              // 0 .. 1, how much damage costs
		bool bHazard = false;
		int Licence = 1;
		double LoadMin = 20.0;             // minutes of loading
		double Premium = 1.0;              // multiplier on the margin of its class
	};

	struct Place
	{
		std::string Id;
		LocText Name;
		double Lat = 0.0, Lon = 0.0;
		int Size = 1;                      // 1 .. 3
		bool bFuel = false;                // there is a fuel pump at this place
		std::string StartArea;             // the start area of the world map (Data/World/world_map.json) whose truck begins here; empty = not a start
		std::map<std::string, int> Produces, Wants;   // cargo id -> weight
		bool bFullScale = false;           // on a 1:1 level (Data/Jobs/corridor.json): game clock and distances are real ones
	};

	struct TruckDef
	{
		std::string Id;
		LocText Name;
		std::string Body;
		double KerbT = 12.0, MaxT = 12.0, TankL = 300.0, Bsfc = 215.0, Cda = 7.2, Crr = 0.009, Price = 0.0;
		int Licence = 1;
	};

	struct Preset
	{
		std::string Id;
		double Pay = 1.0, Fines = 1.0, FuelPrice = 1.0, DeadlineSlack = 1.0, Damage = 1.0;
		double StartMoney = 25000.0;       // the balance of a new career
	};

	struct Economy
	{
		double ClockScale = 19.0;
		double DieselRefPrice = 90.5, DieselDensity = 0.835, DrivelineEfficiency = 0.85, AirDensity = 1.2;
		double WearPerKm = 9.0, WagePerHour = 180.0, FlatSpeedKmh = 50.0, HillSpeedKmh = 26.0, HillFullClimbPerKm = 60.0, CruiseMs = 14.0, MinPrice = 900.0;
		std::map<std::string, double> Margin;   // by cargo class
		double ShareCompany = 0.30, ShareOwn = 1.0;
		double DeadlineSlack = 1.4, DeadlineExtraMin = 20.0, UrgentSlack = 1.15, UrgentPremium = 0.20;
		double EarlyLeftFraction = 0.25, EarlyBonus = 0.10;
		double LateStepMin = 10.0, LatePerStep = 0.08, LateCap = 0.5;
		double DamagePayLoss = 1.0, DamageBase = 0.5;
		double FineSpeeding = 500.0, FineOverloadPerTonne = 800.0, FineRedLight = 700.0, FineWrongSide = 400.0;
		double AbandonFeeFraction = 0.15;
		double StationMarkupRemote = 0.03, StationWobble = 0.025, StationMinPrice = 70.0, StationMaxPrice = 130.0;
		double TowBase = 1500.0, TowPerKm = 40.0;
		double MaxDebt = 50000.0;
		double Licence2Rep = 150.0, Licence3Rep = 400.0;   // the reputation that earns licence level 2 and 3
		double RepPer10Km = 1.0, RepOnTime = 1.0, RepEarly = 2.0, RepLate = -5.0, RepFailed = -10.0;
		std::vector<Preset> Presets;
	};

	/** Where a place is on the road of the game map: the road point nearest to it (game metres, x east, y south, z up) and the real altitude and distance from the place. */
	struct Yard
	{
		std::string Id;
		double X = 0.0, Y = 0.0, Z = 0.0;
		double AltM = 0.0;          // real metres (the height of the game map times its vertical scale)
		double RoadDistM = 0.0;     // real metres between the place and its road point
	};

	/** A measured road between two places, in real kilometres of the real (1:19) map. */
	struct Route
	{
		std::string A, B;
		double Km = 0.0;
		double ClimbUpM = 0.0, ClimbDownM = 0.0;   // from A to B, in real metres
		double MaxGradePct = 0.0;
	};

	class JobData
	{
	public:
		/** Each loader returns false with Error (the JSON position or the first faulty entry) and leaves the part empty. */
		bool LoadCargo(std::string_view Text, std::string& Error);
		bool LoadPlaces(std::string_view Text, std::string& Error);
		bool LoadTrucks(std::string_view Text, std::string& Error);
		bool LoadEconomy(std::string_view Text, std::string& Error);
		bool LoadRoutes(std::string_view Text, std::string& Error);
		bool LoadYards(std::string_view Text, std::string& Error);
		/** Adds the places, yards and routes of a 1:1 level; all or nothing. A start area named there is that place's from then on. */
		bool AddFullScale(std::string_view Text, std::string& Error);
		/** Where a saved career stands, given the world map's chosen start: a place of the other scale is replaced by the start's own place. */
		std::string PlaceForStart(const std::string& SavedPlace, std::string_view AreaId) const;

		const std::vector<Cargo>& CargoList() const { return CargoItems; }
		const std::vector<Place>& Places() const { return PlaceItems; }
		const std::vector<TruckDef>& Trucks() const { return TruckItems; }
		const Economy& Eco() const { return Eco_; }
		const std::vector<Route>& Routes() const { return RouteItems; }
		const std::vector<Yard>& Yards() const { return YardItems; }
		const Yard* FindYard(std::string_view Id) const;

		const Cargo* FindCargo(std::string_view Id) const;
		const Place* FindPlace(std::string_view Id) const;
		const Place* FindPlaceForArea(std::string_view AreaId) const;
		const TruckDef* FindTruck(std::string_view Id) const;
		const Preset* FindPreset(std::string_view Id) const;
		/** The route between two places in either direction (the climb and the descent swap when it is asked the other way round); nullptr when the places are not joined on the road network. */
		bool FindRoute(std::string_view From, std::string_view To, Route& Out) const;

		/** Faults of the data as a whole: a place that produces or wants an unknown cargo, a route between unknown places or with a distance that is not positive, a cargo no truck can carry, a cargo without a margin, a truck body no cargo uses. Empty = fine. */
		std::vector<std::string> Problems() const;

	private:
		std::vector<Cargo> CargoItems;
		std::vector<Place> PlaceItems;
		std::vector<TruckDef> TruckItems;
		Economy Eco_;
		std::vector<Route> RouteItems;
		std::map<std::string, size_t> RouteIndex;   // "a|b" with a < b
		std::vector<Yard> YardItems;
	};
}
