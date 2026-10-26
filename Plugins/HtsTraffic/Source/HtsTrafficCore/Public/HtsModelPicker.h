#pragma once

// Which catalogue model a simulated vehicle wears. The catalogue (Data/Vehicles/catalogue.json) gives every traffic model a role, a traffic
// role and a spawn weight; the core decides a vehicle's category, the picker draws a model of that category by weight, stable for the
// vehicle's whole life (a hash of its id, not its id modulo a count). A weight of 0 is never drawn (the sport bike carries maker names).

#include "HtsVehicle.h"

#include <string>
#include <vector>

namespace Hts
{
	struct CatalogueModel
	{
		std::string Id;
		std::string Role;        // "TrafficCar", "TrafficTruck", "TrafficVan", "TrafficBus", "ThreeWheeler", "TwoWheeler", "Tractor"
		std::string TrafficRole; // "car", "suv", "van", "minibus", "tempo", "truck", "bus", "auto_rickshaw", "two_wheeler"
		double Weight = 0.0;
	};

	/** The core's categories a model may stand for; false for a role that is no traffic (a player truck) or unknown (skipped, not guessed). */
	HTSTRAFFICCORE_API bool CategoriesOf(const CatalogueModel& Model, std::vector<VehicleCategory>& Out);

	class ModelPicker
	{
	public:
		HTSTRAFFICCORE_API void Build(const std::vector<CatalogueModel>& Models);
		/** The model a vehicle of this category and id wears, null when the category has none with a weight above 0. */
		HTSTRAFFICCORE_API const CatalogueModel* Pick(VehicleCategory Category, int VehicleId) const;
		bool Has(VehicleCategory Category) const { const size_t C = static_cast<size_t>(Category); return C < Total.size() && Total[C] > 0.0; }

	private:
		std::vector<CatalogueModel> Models;
		std::vector<std::vector<std::pair<double, int>>> Cumulative; // by category: (running weight, model index)
		std::vector<double> Total;                                   // by category
	};
}
