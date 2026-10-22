#include "Vehicle/HtsVehicleDef.h"

#include "Vehicle/HtsVehicleSpec.h"

UHtsVehicleSpec* UHtsVehicleDef::LoadSpec() const
{
	return Spec.IsNull() ? nullptr : Spec.LoadSynchronous();
}

UHtsVehicleDef* UHtsVehicleCatalogue::Find(FName VehicleId) const
{
	for (const TSoftObjectPtr<UHtsVehicleDef>& Soft : Vehicles)
	{
		if (Soft.IsNull()) continue;
		// the id is the asset name tail by convention (DA_<id>), but the data decides: load and compare
		if (UHtsVehicleDef* Def = Soft.LoadSynchronous())
		{
			if (Def->VehicleId == VehicleId) return Def;
		}
	}
	return nullptr;
}

TArray<UHtsVehicleDef*> UHtsVehicleCatalogue::FindByRole(EHtsVehicleRole Role) const
{
	TArray<UHtsVehicleDef*> Out;
	for (const TSoftObjectPtr<UHtsVehicleDef>& Soft : Vehicles)
	{
		if (Soft.IsNull()) continue;
		if (UHtsVehicleDef* Def = Soft.LoadSynchronous())
		{
			if (Def->Role == Role) Out.Add(Def);
		}
	}
	return Out;
}

UHtsVehicleCatalogue* UHtsVehicleCatalogue::Get()
{
	static const FSoftObjectPath Path(TEXT("/Game/HimalayanTruckSim/Vehicles/VehicleCatalogue.VehicleCatalogue"));
	return Cast<UHtsVehicleCatalogue>(Path.TryLoad());
}
