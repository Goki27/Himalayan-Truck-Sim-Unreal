#pragma once

// Vehicle envelope and capability (directive 29 Oct, Part 3.1, 3.7, 3.9, 3.11): what a vehicle physically occupies and can do, as plain data, and the
// physics that follow from it. Everything the meeting negotiation, the reverse planner, the speed model and the route check ask about a vehicle
// comes from here, so they can never disagree about how wide a truck is on a bend.
//   - envelope: length, body width, width over the mirrors, height, wheelbase (to the middle of a tandem), overhangs, track, steering lock;
//   - mass empty / loaded and the axle loads that follow, brake capability, power, rolling resistance, CoG height;
//   - swept path on an arc (exact steady-state rigid-body geometry), turning radius, stopping distance on a grade, curve speed from grip,
//     climb speed from power and traction, and the class traversability check of a road edge.
// Numbers of the classes carry their source in Source; anything not from a data sheet, standard or textbook is marked "estimate".

#include "HtsCoreTypes.h"

#include <string>
#include <vector>

namespace Hts
{
	constexpr double Gravity = 9.81;
	/** Perception-reaction time of the stopping-sight-distance rule, IRC:66-1976 / IRC SP:23-1993 (2.5 s). */
	constexpr double DesignReactionTime = 2.5;
	/** Design side friction for horizontal curves, IRC:73-1980 / IRC:38 (0.15). */
	constexpr double DesignSideFriction = 0.15;

	enum class VehicleClass : uint8_t { Car, Suv, Motorbike, Scooter, ThreeWheeler, Lcv, Bus, RigidTruck, Tanker };
	HTSTRAFFICCORE_API const char* ToString(VehicleClass C);

	struct VehicleEnvelope
	{
		std::string Name = "Vehicle";
		VehicleClass Class = VehicleClass::Car;
		// geometry, metres. X forward from the front axle: the front bumper is FrontOverhang ahead of it, the rear bumper Wheelbase + RearOverhang behind.
		double Width = 1.7;          // body
		double MirrorWidth = 1.9;    // over the mirrors: what meets another vehicle's mirrors
		double Height = 1.5;
		double MirrorHeight = 0.95;  // bottom of the mirror glass above the ground: a mirror over a lower body cannot touch it
		double Wheelbase = 2.5;      // front axle to the rear axle (to the middle of a tandem: SAE J695 equivalent wheelbase)
		double FrontOverhang = 0.8;
		double RearOverhang = 0.7;
		double Track = 1.45;         // wheel centre to wheel centre, steered axle
		double MaxSteerDeg = 35.0;   // road wheel lock, inner wheel
		double SteerRateDegS = 30.0; // road wheel angle per second at parking speed
		// mass and loads
		double KerbKg = 1000.0;
		double MaxPayloadKg = 400.0;
		double Load = 0.0;           // 0 = empty, 1 = full payload
		double FrontShareEmpty = 0.6, FrontShareLoaded = 0.5; // share of the weight on the steered axle
		int RearAxles = 1;
		// performance
		double PowerKW = 50.0;
		double DriveEfficiency = 0.9;
		bool bFrontDriven = true;    // the steered axle drives (cars); else the rear axles do (traction on a climb follows their load)
		double RollingResistance = 0.012;
		double BrakeDecelAtGvw = 6.43; // service-brake deceleration the hardware gives at the gross mass, m/s2 (UNECE R13-H/R13 type-0 minima)
		double BrakeApplyTime = 0.2;   // s from pedal to full brake (air brakes ~0.45)
		double TyreMu = 0.8;           // peak tyre-road friction on dry asphalt
		double CogHeightEmpty = 0.55, CogHeightLoaded = 0.55;
		double MaxSpeedKmh = 70.0;     // legal ceiling outside towns, S.O. 1522(E) 2018
		bool bTwoWheeler = false;
		std::string Source = "estimate";

		double Length() const { return FrontOverhang + Wheelbase + RearOverhang; }
		double MassKg() const { return KerbKg + MaxPayloadKg * Clamp01(Load); }
		double GrossKg() const { return KerbKg + MaxPayloadKg; }
		double FrontShare() const { return Lerp(FrontShareEmpty, FrontShareLoaded, Clamp01(Load)); }
		double FrontAxleKg() const { return MassKg() * FrontShare(); }
		/** Load of the heaviest rear axle (a tandem shares equally). */
		double RearAxleKg() const { return MassKg() * (1.0 - FrontShare()) / static_cast<double>(RearAxles < 1 ? 1 : RearAxles); }
		double DrivenShare() const { return bFrontDriven ? FrontShare() : 1.0 - FrontShare(); }
		double CogHeight() const { return Lerp(CogHeightEmpty, CogHeightLoaded, Clamp01(Load)); }
		/** Static rollover threshold in g: half track over CoG height. */
		double RolloverThreshold() const { return CogHeight() > 0.01 ? 0.5 * Track / CogHeight() : 10.0; }
		/** Radius the middle of the front axle runs on at full lock. */
		double MinTurnRadius() const;
		/** Outer front wheel radius at full lock (the "turning circle" of a data sheet is twice this, kerb to kerb, plus the tyre). */
		double OuterWheelRadius() const;
		bool IsHeavy() const { return Class == VehicleClass::Bus || Class == VehicleClass::RigidTruck || Class == VehicleClass::Tanker; }
		/** Finite, positive where it must be, steering lock in (0, 60). False for anything a hostile file could hand in. */
		bool IsValid() const;
	};

	/** The band a vehicle sweeps when the middle of its front axle follows a circle of PathRadius at steady state (rigid body, no slip). */
	struct SweptBand
	{
		bool bFeasible = true; // false: the radius is tighter than the steering allows (a multi-point turn, which traffic never attempts)
		double Inner = 0.0;    // metres from the path towards the bend's centre
		double Outer = 0.0;    // metres from the path away from the centre
		double Width() const { return Inner + Outer; }
	};
	/** Exact steady-state swept band: rear axle radius sqrt(R^2 - L^2); inner edge at the rear axle's inner side, outer edge at the front outer
	 *  corner (or the rear outer corner when the rear overhang swings wider). Unlimited radius = straight. bMirrors uses the width over the mirrors. */
	HTSTRAFFICCORE_API SweptBand SweptOnArc(const VehicleEnvelope& E, double PathRadius, bool bMirrors = false);
	/** Half width that counts beside Other when passing it: the mirrors only when they sit lower than Other's roof (a truck's mirror passes over a car). */
	HTSTRAFFICCORE_API double PassingHalfWidth(const VehicleEnvelope& Me, const VehicleEnvelope& Other);
	/** Extra width over the straight-line width on a bend of this radius (Unlimited when infeasible). */
	HTSTRAFFICCORE_API double OffTracking(const VehicleEnvelope& E, double PathRadius, bool bMirrors = false);

	/** Braking deceleration available, m/s2, with the grade (rise over run along the travel, + uphill) and the tyre-road friction Mu (absolute).
	 *  Brake force is fixed by the hardware (sized for the gross mass), the tyres cap it at Mu g cos; gravity helps uphill and works against downhill.
	 *  Zero or less: the vehicle cannot stop on this slope. */
	HTSTRAFFICCORE_API double BrakingDecel(const VehicleEnvelope& E, double Grade, double Mu);
	/** Stopping distance from speed V (m/s): reaction + brake apply at constant speed, then braking. Unlimited when it cannot stop. */
	HTSTRAFFICCORE_API double StoppingDistance(const VehicleEnvelope& E, double V, double Grade, double Mu, double Reaction = DesignReactionTime);
	/** Highest speed that stops within Dist. */
	HTSTRAFFICCORE_API double SpeedToStopWithin(const VehicleEnvelope& E, double Dist, double Grade, double Mu, double Reaction = DesignReactionTime);
	/** Lateral acceleration a driver uses in a bend, in g: the design side friction, never more than half the grip (the other half stays for
	 *  braking in the bend: friction circle) or half the rollover threshold. Superelevation is not in the data, so it is taken as zero. */
	HTSTRAFFICCORE_API double CurveFriction(const VehicleEnvelope& E, double Mu);
	/** Speed for a bend of this radius (Unlimited on a straight). */
	HTSTRAFFICCORE_API double CurveSpeed(const VehicleEnvelope& E, double Radius, double Mu);
	/** Steady climb speed on a grade from power, rolling resistance and the grade; 0 when the driven wheels cannot hold the grade (traction),
	 *  Unlimited when gravity does the work. Altitude and gearing are left out (a known limitation, they lower it). */
	HTSTRAFFICCORE_API double ClimbSpeed(const VehicleEnvelope& E, double Grade, double Mu);

	/** The class presets, each with its source. */
	HTSTRAFFICCORE_API VehicleEnvelope ClassEnvelope(VehicleClass C);
	HTSTRAFFICCORE_API std::vector<VehicleEnvelope> AllClassEnvelopes();

	/** Numbers read from a catalogue "spec" (Data/Vehicles/catalogue.json): the axles, the boxes, the overall size, mass, engine and brakes. */
	struct CatalogueSpec
	{
		std::string Name;
		std::vector<double> AxleX, AxleHalfTrack, AxleSteerDeg;
		std::vector<bool> AxleDriven;
		double SizeX = 0.0, SizeY = 0.0, SizeZ = 0.0;               // size_m (mesh bounds, mirrors included)
		double BodyCentreX = 0.0, BodySizeX = 0.0, BodySizeY = 0.0; // BodyBox
		double CabCentreX = 0.0, CabSizeX = 0.0, CabSizeY = 0.0;    // CabBox
		double KerbTonnes = 0.0, MaxCargoTonnes = 0.0, CogEmpty = 0.0, CogLoaded = 0.0, CogXEmpty = 0.0, CogXLoaded = 0.0;
		double Horsepower = 0.0, DrivetrainEfficiency = 0.88, RollingResistance = 0.006, TyreGrip = 0.8, MaxBrakeDecelG = 0.5, BrakeApplyTime = 0.45, GovernorKmh = 80.0;
	};
	/** The envelope of a catalogue truck: wheelbase to the middle of the rear axles, rear bumper at the end of the boxes, front bumper the mesh length ahead (not
	 *  on the origin), body width from the boxes, mirror width from the mesh bounds, axle shares from the CoG position. False when the spec is unusable. */
	HTSTRAFFICCORE_API bool EnvelopeFromCatalogue(const CatalogueSpec& S, VehicleClass C, VehicleEnvelope& Out);

	// ---- traversability -------------------------------------------------------------------------------------------------------------

	enum class HgvAccess : uint8_t { Unknown, Yes, Designated, Destination, No };

	/** What a road edge allows, as the graph knows it. Unlimited / Unknown = no restriction recorded (missing data is not a restriction). */
	struct EdgeLimits
	{
		double MinWidth = Unlimited;    // narrowest carriageway (+ separately recorded passing places do not count here)
		double MinRadius = Unlimited;   // tightest centreline radius
		double MaxGrade = 0.0;          // steepest grade (rise over run, unsigned)
		double MaxHeight = Unlimited;   // maxheight, m
		double MaxWeightT = Unlimited;  // maxweight, t
		double MaxAxleLoadT = Unlimited;// maxaxleload, t
		HgvAccess Hgv = HgvAccess::Unknown;
		bool bMotorVehicleNo = false;   // access/motor_vehicle=no
		double Mu = 0.8;                // grip of the surface in the current weather
	};

	struct Traversal
	{
		bool bOk = true;
		std::vector<std::string> Reasons; // one line per failed rule
		double SweptWidth = 0.0;          // the vehicle's swept width at the tightest bend
		double Margin = 0.0;              // MinWidth - SweptWidth
	};

	/** Can this vehicle physically and legally drive this edge on its own (nobody coming)? EdgeMargin: wheels this far inside each edge. */
	HTSTRAFFICCORE_API Traversal CheckTraversable(const VehicleEnvelope& E, const EdgeLimits& L, double EdgeMargin = 0.15);
}
