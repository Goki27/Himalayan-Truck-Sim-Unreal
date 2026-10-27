#pragma once

// The lamps of the player's vehicle as lights (Hts::StepPlayerLamps says which burn; HtsLamps.h has the regulations and the guards):
// - each headlamp is a spot light that casts shadows, pitched so its top edge sits at the horizon (Hts::DippedSpot / MainSpot: about 25 lux
//   on the road 10 m ahead, at most 100 lux anywhere), with no fog scattering;
// - a small spot sits at each rear lamp and indicator, facing out of the vehicle, so nothing lights the cargo body;
// - each lens gets a small glowing disc of a few hundred cd/m2 (Hts::LensNits), shown only while the lamp burns.
// Everything is attached to the body mesh, so the lamps sway with the cab; components are touched only when a lamp changes. The console
// variable hts.Lamps.Player (0 = all dark) switches the lights off. It defaults to 0 since the night picture of 27 Oct went white: the
// lamps come back on with "hts.Lamps.Player 1". The traffic still uses UHtsTrafficLampsComponent (estimated corners, no lenses).

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HtsLamps.h"
#include "HtsVehicleLampsComponent.generated.h"

class UMaterialInstanceDynamic;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = "Hts Traffic")
class HTSTRAFFIC_API UHtsVehicleLampsComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Makes the lights at the layout's lamps (mesh space) and attaches them to Body; call once, after Body is registered. */
	void Setup(UStaticMeshComponent* Body, const Hts::LampLayout& Layout);
	/** Shows State, or nothing while hts.Lamps.Player is 0. */
	void SetState(const Hts::LampState& State);
	/** hts.Lamps.Player: false = the player's lamps stay dark whatever burns. */
	static bool LampsEnabled();

	const Hts::LampState& GetState() const { return Shown; }
	USpotLightComponent* GetHeadLight(int32 Side) const { return Head.IsValidIndex(Side) ? Head[Side].Get() : nullptr; } // 0 left, 1 right
	USpotLightComponent* GetRearLight(int32 Side) const { return Rear.IsValidIndex(Side) ? Rear[Side].Get() : nullptr; }
	USpotLightComponent* GetIndicatorLight(int32 I) const { return Indicator.IsValidIndex(I) ? Indicator[I].Get() : nullptr; } // FL, FR, RL, RR
	UStaticMeshComponent* GetLens(int32 I) const { return Lens.IsValidIndex(I) ? Lens[I].Get() : nullptr; } // head L, R, tail L, R, ind FL, FR, RL, RR
	double GetLampHeightM() const { return HeadHeightM; }

private:
	USpotLightComponent* MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, const Hts::SignalLampLight& Light);
	UStaticMeshComponent* MakeLens(const double* At, const FVector& Out, double DiameterCm);
	void ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela);

	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Head;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Rear;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Indicator;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lens;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> LensMaterial;
	FVector Forward = FVector::ForwardVector; // the vehicle's forward in the body mesh
	double HeadHeightM = 1.0;
	Hts::LampState Shown;
	bool bMade = false;
};
