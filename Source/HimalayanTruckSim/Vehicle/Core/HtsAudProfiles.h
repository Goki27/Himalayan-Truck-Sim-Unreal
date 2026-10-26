// The engine sound of each vehicle as data: Data/Audio/engine_sounds.json holds named engine profiles (cylinders, firing order, exhaust banks, turbo or not, formants, gearbox and transfer
// box teeth ...) and the profile of every vehicle id of the catalogue. Plain C++ (the world core's JSON reader), so the game and Tests/VehicleCore read the file with the same code.
// Bad data is refused with a message (the game then falls back to MakeHeavy6 / MakeMedium4 and logs it); numbers in range but odd are clamped by Sanitise.
#pragma once

#include <string>
#include <string_view>
#include <vector>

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

		/** The profile of that id, or nullptr. */
		const EngineProfile* Find(std::string_view ProfileId) const;
		/** The vehicle's profile; a vehicle that is not listed gets the default; nullptr without either. */
		const EngineProfile* ForVehicle(std::string_view VehicleId) const;
	};

	/** Reads engine_sounds.json. False with Error = "where: what" for text that is not JSON, an unknown key (a typo must not pass silently), a wrong type, a firing order that is not each
	 *  cylinder once, a bank other than 0 / 1, a vehicle naming a missing profile, a repeated id. Out is then unspecified. */
	bool ParseEngineSounds(std::string_view Text, EngineSounds& Out, std::string& Error);

	/** Every number of a profile in a range the logic and the synthesiser can live with (a firing order that is not a permutation becomes 1, 2, 3 ...). */
	EngineProfile Sanitise(const EngineProfile& P);

	/** The 1-based cylinder that fires in slot Slot (0 .. Cylinders - 1) of a sanitised profile. */
	int FiringCylinder(const EngineProfile& P, int Slot);
}
