#include "HtsModelPicker.h"

#include <algorithm>
#include <cmath>

namespace Hts
{
	namespace
	{
		constexpr size_t CategoryCount = static_cast<size_t>(VehicleCategory::Van) + 1;

		/** A well-mixed number in [0, 1) from a vehicle id (splitmix64): consecutive ids land anywhere. */
		double Unit(int VehicleId)
		{
			uint64_t Z = static_cast<uint64_t>(static_cast<int64_t>(VehicleId)) + 0x9E3779B97F4A7C15ull;
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			Z ^= Z >> 31;
			return static_cast<double>(Z >> 11) * (1.0 / 9007199254740992.0);
		}
	}

	bool CategoriesOf(const CatalogueModel& Model, std::vector<VehicleCategory>& Out)
	{
		using C = VehicleCategory;
		Out.clear();
		// only the traffic role decides: the catalogue's own role "Tractor" is an articulated tractor unit (a truck), not a farm or road tractor
		if (Model.TrafficRole == "roller" || Model.TrafficRole == "tractor") Out = { C::Tractor }; // the core's road roller is a Tractor
		else if (Model.TrafficRole == "car") Out = { C::Hatchback };          // a hatchback type is only ever drawn with a hatchback body (3.4 to 3.5 m), a people carrier type with an mpv body: sizes differ by a metre and a half
		else if (Model.TrafficRole == "mpv") Out = { C::Mpv };
		else if (Model.TrafficRole == "suv") Out = { C::Suv, C::Pickup };
		else if (Model.TrafficRole == "van" || Model.TrafficRole == "minibus") Out = { C::Van };
		else if (Model.TrafficRole == "tempo") Out = { C::MiniTruck, C::Pickup };
		else if (Model.TrafficRole == "truck") Out = { C::Truck, C::Tanker };
		else if (Model.TrafficRole == "bus") Out = { C::Bus };
		else if (Model.TrafficRole == "auto_rickshaw") Out = { C::ThreeWheeler };
		else if (Model.TrafficRole == "two_wheeler") Out = { C::Motorbike, C::Scooter };
		return !Out.empty();
	}

	void ModelPicker::Build(const std::vector<CatalogueModel>& InModels)
	{
		Models = InModels;
		Cumulative.assign(CategoryCount, {});
		Total.assign(CategoryCount, 0.0);
		std::vector<VehicleCategory> Cats;
		for (size_t I = 0; I < Models.size(); ++I)
		{
			const double W = Models[I].Weight;
			if (!IsFinite(W) || W <= 0.0 || !CategoriesOf(Models[I], Cats)) continue;
			for (const VehicleCategory C : Cats)
			{
				const size_t K = static_cast<size_t>(C);
				Total[K] += W;
				Cumulative[K].emplace_back(Total[K], static_cast<int>(I));
			}
		}
	}

	const CatalogueModel* ModelPicker::Pick(VehicleCategory Category, int VehicleId) const
	{
		const size_t K = static_cast<size_t>(Category);
		if (K >= Total.size() || !(Total[K] > 0.0)) return nullptr;
		const double At = Unit(VehicleId) * Total[K];
		const auto& Run = Cumulative[K];
		const auto It = std::upper_bound(Run.begin(), Run.end(), At, [](double V, const std::pair<double, int>& E) { return V < E.first; });
		return &Models[static_cast<size_t>((It != Run.end() ? *It : Run.back()).second)];
	}
}
