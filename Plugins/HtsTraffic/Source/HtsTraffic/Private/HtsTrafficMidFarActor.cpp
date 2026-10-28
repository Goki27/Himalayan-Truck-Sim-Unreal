#include "HtsTrafficMidFarActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AHtsTrafficMidFarActor::AHtsTrafficMidFarActor()
{
	PrimaryActorTick.bCanEverTick = false; // instances are pushed by the subsystem's own clock, not this actor's tick
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SedanISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SedanISM"));
	SuvISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SuvISM"));
	BoxTruckISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BoxTruckISM"));
	CampervanISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CampervanISM"));
	for (UInstancedStaticMeshComponent* Comp : { SedanISM.Get(), SuvISM.Get(), BoxTruckISM.Get(), CampervanISM.Get() })
	{
		Comp->SetupAttachment(Root);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetRemoveSwap(); // RemoveInstance moves the last instance into the gap (the subsystem's bookkeeping); the default shifts every later one
	}
}

UInstancedStaticMeshComponent* AHtsTrafficMidFarActor::ComponentForCategory(Hts::VehicleCategory Category) const
{
	using namespace Hts;
	switch (Category)
	{
	case VehicleCategory::Suv:
	case VehicleCategory::Pickup:
		return SuvISM;
	case VehicleCategory::MiniTruck:
	case VehicleCategory::Truck:
	case VehicleCategory::Tanker:
	case VehicleCategory::Bus:
		return BoxTruckISM;
	case VehicleCategory::Tractor:
		return CampervanISM;
	case VehicleCategory::Hatchback:
	case VehicleCategory::Motorbike:
	case VehicleCategory::Scooter:
	default:
		return SedanISM;
	}
}

UInstancedStaticMeshComponent* AHtsTrafficMidFarActor::GetOrCreateComponent(const FString& Key, UStaticMesh* Mesh)
{
	if (TObjectPtr<UInstancedStaticMeshComponent>* Existing = DynamicComponents.Find(Key)) return Existing->Get();
	if (!Mesh) return nullptr;

	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Comp->SetupAttachment(GetRootComponent());
	Comp->SetRemoveSwap();
	Comp->RegisterComponent();
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(Mesh);
	DynamicComponents.Add(Key, Comp);
	return Comp;
}

void AHtsTrafficMidFarActor::ClearAllInstances()
{
	for (UInstancedStaticMeshComponent* Comp : { SedanISM.Get(), SuvISM.Get(), BoxTruckISM.Get(), CampervanISM.Get() })
		if (Comp) Comp->ClearInstances();
	for (const TPair<FString, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : DynamicComponents)
		if (Pair.Value) Pair.Value->ClearInstances();
}
