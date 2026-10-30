#pragma once

// Vehicle types and driver personalities as plain data (the editor wraps them in data assets). The numbers of the default tables
// are the ones the first brain was tuned with; names are fictional and brand-free.

#include "HtsCoreTypes.h"
#include "HtsEnvelope.h"
#include "HtsRandom.h"

#include <string>

namespace Hts
{
	// ThreeWheeler, Mpv and Van appended 2026-10-24 for the producer's rigged Indian traffic (auto-rickshaw, Carens/Carnival,
	// Eeco/Carry/Transit/Savana/Crafter) — appended, not inserted, so no existing value's number changes.
	enum class VehicleCategory : uint8_t { Hatchback, Suv, Pickup, MiniTruck, Bus, Truck, Tanker, Motorbike, Scooter, Tractor, ThreeWheeler, Mpv, Van };

	struct VehicleType
	{
		std::string Name = "Vehicle";
		VehicleCategory Category = VehicleCategory::Hatchback;
		// size (metres): spacing, passing and the collision shape
		double Length = 4.0, Width = 1.7, Height = 1.5;
		// performance
		double MaxSpeedKmh = 70.0;
		double Acceleration = 2.2;   // gentle full acceleration, m/s2
		double ComfortBrake = 2.5;   // comfortable braking, m/s2
		double MaxBrake = 7.0;       // hardest braking, m/s2
		double PowerToWeight = 40.0; // engine power per kg of loaded weight (W/kg): decides the uphill crawl speed (car ~45, bus ~10, loaded truck ~7)
		double MassKg = 1200.0;
		double ComfortLateral = 2.4; // sideways grip drivers are comfortable using in bends, m/s2
		bool bHeavy = false;         // heavy vehicles crawl down steep descents in a low gear
		bool bTwoWheeler = false;    // lean into bends, filter past slow traffic, squeeze past anything
		// spawning: relative share by day and by night
		double DayWeight = 1.0, NightWeight = 0.3;
		bool bAvoidSingleLane = false;
		bool bHasHorn = true;

		bool IsBus() const { return Category == VehicleCategory::Bus; }
	};

	struct Range
	{
		double Lo = 0.0, Hi = 0.0;
		Range() = default;
		Range(double InLo, double InHi) : Lo(InLo), Hi(InHi) {}
		double Pick(Rng& R) const { return Lerp(Lo, Hi, R.NextDouble()); }
	};

	/** The weird driver (producer, 2026-10-26: "sometimes some weird driver doesn't stop"): one habit that breaks the rules of the hill road, at
	 *  most one per driver, drawn once from the driver's own seed by the personality's share and the kind of vehicle, so a recorded run replays
	 *  exactly. Every habit has a stored reason (Driver::HabitWhy) so the player can read what he sees. */
	enum class Quirk : uint8_t
	{
		None,
		NoYield,    // does not give way on a narrow road, whatever the law says: pushes through with the horn, and the other one makes room
		Tailgater,  // sits half a second behind the vehicle in front and leans on the horn at a quarter of his patience
		BendPasser, // overtakes with a quarter of the sight the book wants (never on a hairpin, and still aborts for a vehicle he sees)
	};
	const char* ToString(Quirk Q);

	struct Personality
	{
		std::string Name = "Normal";
		double Weight = 1.0;                  // share of drivers with this personality
		double RuleBreaking = 0.0;            // share of drivers of this personality with a Quirk (times the vehicle kind's bias and WorldParams::RuleBreakerScale)
		Range SpeedFactor{ 0.9, 1.0 };        // multiplies the vehicle's top speed
		Range TimeHeadway{ 1.4, 1.8 };        // gap kept to the vehicle in front, seconds
		Range ReactionTime{ 0.8, 1.2 };       // seconds before reacting to something new
		double OvertakeSafety = 1.0;          // how much of the sight distance must be clear before overtaking (1 = by the book, 0.6 = risky)
		Range Patience{ 8.0, 20.0 };          // seconds stuck behind slow traffic before trying to overtake
		double Cornering = 1.0;               // multiplies the bend comfort grip
		double HornAtBends = 0.25;            // chance of honking before a blind bend
		double Impatience = 0.3;              // how quickly they lean on the horn when held up
		double Courtesy = 0.6;                // chance to make room when someone honks behind them
		double Wander = 0.1;                  // lateral drift while driving, metres
		Range StartDelay{ 0.4, 0.8 };         // seconds between the way clearing and pulling away after a stop
		Range StandstillGap{ 1.8, 2.6 };      // gap left to the vehicle in front when stopped in a queue, metres
		Range AccelFactor{ 0.9, 1.05 };       // multiplies the vehicle's acceleration
		Range LaneBias{ -0.15, 0.15 };        // where in the lane this driver sits, metres from the lane line: + towards the road centre
	};

	/** Careful, Normal, Rash and Sleepy drivers with the shares and numbers of the first brain. */
	HTSTRAFFICCORE_API std::vector<Personality> DefaultPersonalities();
	/** The default vehicle table (fictional, brand-free placeholders; the producer's look decisions are pending). */
	HTSTRAFFICCORE_API std::vector<VehicleType> DefaultVehicleTypes();
	/** The envelope of a vehicle type: the class preset of its category, stretched to its length and width, with its height, mass and top speed. */
	HTSTRAFFICCORE_API VehicleEnvelope EnvelopeOf(const VehicleType& T);

	/** Weighted pick; never returns null when the table is not empty. With a vehicle type, the weights are biased by
	 *  its driving temperament (producer, 2026-10-24: a patient bus driver, a timid scooter, a car or taxi more often
	 *  driven rash) -- the same personalities throughout, just not equally likely for every kind of vehicle. */
	const Personality* PickPersonality(const std::vector<Personality>& Table, Rng& R, const VehicleType* ForType = nullptr);
	/** The quirk of one driver, or None: by the personality's share, the kind of vehicle (cars and taxis more often, buses and trucks less, two-wheelers
	 *  push in but trucks never pass on bends) and the producer's dial Scale (0 = everybody obeys). Draws from R only; the caller gives it a stream
	 *  of its own so the other draws of the driver do not move. */
	Quirk PickQuirk(const VehicleType& T, const Personality& P, Rng& R, double Scale);
	/** Weighted pick by day or night, skipping types that avoid single lanes when asked; null when no type qualifies. */
	const VehicleType* PickVehicle(const std::vector<VehicleType>& Table, Rng& R, bool bNight, bool bSingleLane);
}
