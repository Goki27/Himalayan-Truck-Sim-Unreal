#pragma once

// The lamps of the player's vehicle as lights (Hts::StepPlayerLamps says which burn; HtsLamps.h has the regulations): two spot lights at the
// headlamps that cast shadows (dipped or main beam, in candela), a red light at each rear lamp (position or stop), four amber indicator
// lights, and a small glowing disc on every lens at the lamp's real luminance (intensity / lens area, the engine's emissive is cd/m2), shown
// only while it burns. Attached to the body mesh, so the lamps sway with the cab. Components are touched only when a lamp changes.
// The traffic still uses UHtsTrafficLampsComponent (estimated corners, no lenses).

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HtsLamps.h"
#include "HtsVehicleLampsComponent.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = "Hts Traffic")
class HTSTRAFFIC_API UHtsVehicleLampsComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Makes the lights at the layout's lamps (mesh space) and attaches them to Body; call once, after Body is registered. */
	void Setup(UStaticMeshComponent* Body, const Hts::LampLayout& Layout);
	void SetState(const Hts::LampState& State);

	const Hts::LampState& GetState() const { return Shown; }
	USpotLightComponent* GetHeadLight(int32 Side) const { return Head.IsValidIndex(Side) ? Head[Side].Get() : nullptr; } // 0 left, 1 right
	UPointLightComponent* GetRearLight(int32 Side) const { return Rear.IsValidIndex(Side) ? Rear[Side].Get() : nullptr; }
	UPointLightComponent* GetIndicatorLight(int32 I) const { return Indicator.IsValidIndex(I) ? Indicator[I].Get() : nullptr; } // FL, FR, RL, RR
	UStaticMeshComponent* GetLens(int32 I) const { return Lens.IsValidIndex(I) ? Lens[I].Get() : nullptr; } // head L, R, tail L, R, ind FL, FR, RL, RR

private:
	UPointLightComponent* MakePoint(const double* At, const FLinearColor& Colour, const Hts::SignalLampLight& Light);
	UStaticMeshComponent* MakeLens(const double* At, const FVector& Out, double DiameterCm);
	void ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela);

	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Head;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Rear;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Indicator;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lens;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> LensMaterial;
	TArray<double> LensAreaM2;
	FVector Forward = FVector::ForwardVector; // the vehicle's forward in the body mesh
	double HeadHeightM = 1.0;
	Hts::LampState Shown;
	bool bMade = false;
};
