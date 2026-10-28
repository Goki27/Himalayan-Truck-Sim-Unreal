// The engine sound of each vehicle as data: Data/Audio/engine_sounds.json holds named engine profiles (cylinders, firing order, exhaust banks, turbo or not, formants, gearbox and transfer
// box teeth ...) and the profile of every vehicle id of the catalogue. Plain C++ (the world core's JSON reader), so the game and Tests/VehicleCore read the file with the same code.
// Bad data is refused with a message (the game then falls back to MakeHeavy6 / MakeMedium4 and logs it); numbers in range but odd are clamped by Sanitise.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Vehicle/Core/HtsAudGrain.h"
#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	struct EngineSounds
	{
		std::vector<std::string> ProfileIds;
		std::vector<EngineProfile> Profiles;          // parallel to ProfileIds
		std::vector<std::string> VehicleIds;
		std::vector<std::string> VehicleProfiles;     // parallel to VehicleIds
		std::string Default;
		std::vector<GrainSetSpec> GrainSets;          // "grain_sets": the recordings an engine body can be cut from
		std::vector<std::string> ProfileGrains;       // parallel to ProfileIds: the profile's grain set id, "" = all synthesised

		/** The profile of that id, or nullptr. */
		const EngineProfile* Find(std::string_view ProfileId) const;
		/** The vehicle's profile; a vehicle that is not listed gets the default; nullptr without either. */
		const EngineProfile* ForVehicle(std::string_view VehicleId) const;
		/** The grain set of that profile, or nullptr (none, or no such profile). */
		const GrainSetSpec* GrainsOf(std::string_view ProfileId) const;
	};

	/** Reads engine_sounds.json. False with Error = "where: what" for text that is not JSON, an unknown key (a typo must not pass silently), a wrong type, a firing order that is not each
	 *  cylinder once, a bank other than 0 / 1, a vehicle naming a missing profile, a repeated id, a grain set file that is not a plain .wav path under Data/Audio, a profile naming a
	 *  missing grain set. Out is then unspecified. */
	bool ParseEngineSounds(std::string_view Text, EngineSounds& Out, std::string& Error);

	/** Every number of a profile in a range the logic and the synthesiser can live with (a firing order that is not a permutation becomes 1, 2, 3 ...). */
	EngineProfile Sanitise(const EngineProfile& P);

	/** The 1-based cylinder that fires in slot Slot (0 .. Cylinders - 1) of a sanitised profile. */
	int FiringCylinder(const EngineProfile& P, int Slot);

	/** The engine numbers of a vehicle's spec that the sound follows (the physics session owns them: Data/Vehicles/catalogue.json "spec", UHtsVehicleSpec in the game). */
	struct VehicleSpecNumbers
	{
		double IdleRpm = 0.0;
		double RedlineRpm = 0.0;          // the governor cuts the fuel here
		double TurboLagS = 0.0;
		std::vector<double> GearRatios;
		bool bTurbo = true;
		double FinalDrive = 0.0, TransferHigh = 0.0, TransferLow = 0.0;   // 0 = not in the spec (the offline drives then use their own)
		double TyreRadiusM = 0.0;         // the driven axles' (the largest radius of the spec's axles)
		double PeakTorqueNm = 0.0, PeakTorqueRpm = 0.0, DrivetrainEfficiency = 0.0;   // 0 = not in the spec (the engine's load is then the pedal's)
	};

	/** The engine's share of its full torque at Rpm from the drive force at the wheels: DriveN x tyre radius / (gear x final drive x transfer x efficiency) over a diesel's full-load
	 *  torque (75 % of the peak at the idle, the peak from the peak-torque speed, 80 % at the redline: a judgement shape of the usual curve), 0..1. A negative force (the engine braking)
	 *  is 0. -1 when it cannot be known: neutral, reverse (no ratio in the numbers), a gear past the box, a broken number or a spec without the numbers. */
	double TractiveLoad(const VehicleSpecNumbers& S, double DriveN, int Gear, bool bLowRange, double Rpm);

	/** The spec block of a catalogue entry (catalogue.json text). False with Error when the text is not JSON or the vehicle or its spec is missing. */
	bool ReadCatalogueSpec(std::string_view CatalogueText, std::string_view VehicleId, VehicleSpecNumbers& Out, std::string& Error);

	/** The profile with the spec's numbers: idle, governor (the redline), the gears (top = their count, direct = the ratio within 2 % of 1.0, else the top) and the turbo lag; the turbo
	 *  only when both the profile and the spec have one. A number that is not usable keeps the profile's own. The one rule of the game and the tests. */
	EngineProfile ApplySpec(const EngineProfile& P, const VehicleSpecNumbers& S);
}
