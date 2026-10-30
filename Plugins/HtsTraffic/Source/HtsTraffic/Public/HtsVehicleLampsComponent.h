#pragma once

// The lamps of the player's vehicle as lights (Hts::StepPlayerLamps says which burn; HtsLamps.h has the regulations and the guards):
// - the beam is Hts::HeadlampSpots: each headlamp's hot spot (the main beam's lobe) a spot light that casts shadows, the wide spots once between
//   the lamps at both lamps' intensity without shadows (R112 class B for left-hand traffic at its test points, +-20 deg of spread), no fog
//   scattering;
// - a small level spot sits at each rear lamp and indicator (Hts::SignalSpot: the R7 / R6 intensity toward the driver behind or ahead, a 20 deg
//   cone, 3.5 m), so the road under it gets only a faint glow and nothing lights the cargo body;
// - each lens gets a small glowing disc, shown only while the lamp burns: the signal lamps' at a few hundred cd/m2 (Hts::LensNits), a headlamp's at
//   what a real lamp face shows to the camera (Hts::HeadlampNits, I / A seen from the camera, capped by hts.Lamps.LensMaxNits), updated each frame
//   while a headlamp burns.
// Everything is attached to the body mesh, so the lamps sway with the cab; components are touched only when a lamp changes. The console
// variable hts.Lamps.Player overrides (Hts::LampOverride): -1 automatic (the default: lit at night by the sky's light, dark by day), 0 all
// dark, 1 headlamps always on. The traffic still uses UHtsTrafficLampsComponent (estimated corners, no lenses).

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
	UHtsVehicleLampsComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** Makes the lights at the layout's lamps (mesh space) and attaches them to Body; call once, after Body is registered. */
	void Setup(UStaticMeshComponent* Body, const Hts::LampLayout& Layout);
	/** Shows State under the hts.Lamps.Player override (Hts::LampOverride). */
	void SetState(const Hts::LampState& State);
	/** hts.Lamps.Player: -1 automatic (default), 0 always dark, 1 headlamps always on. */
	static int32 LampMode();

	const Hts::LampState& GetState() const { return Shown; }
	USpotLightComponent* GetHeadLight(int32 Side) const { return Head.IsValidIndex(Side) ? Head[Side].Get() : nullptr; } // 0 left, 1 right: the hot spot (main: the lobe)
	/** The beam's wide spots (Hts::HeadlampSpots 1..), once between the two lamps at both lamps' intensity, no shadow. */
	USpotLightComponent* GetWideLight(int32 I) const { return Wide.IsValidIndex(I) ? Wide[I].Get() : nullptr; }
	int32 GetWideLightCount() const { return Wide.Num(); }
	USpotLightComponent* GetRearLight(int32 Side) const { return Rear.IsValidIndex(Side) ? Rear[Side].Get() : nullptr; }
	USpotLightComponent* GetIndicatorLight(int32 I) const { return Indicator.IsValidIndex(I) ? Indicator[I].Get() : nullptr; } // FL, FR, RL, RR
	UStaticMeshComponent* GetLens(int32 I) const { return Lens.IsValidIndex(I) ? Lens[I].Get() : nullptr; } // head L, R, tail L, R, ind FL, FR, RL, RR
	double GetLampHeightM() const { return HeadHeightM; }

private:
	USpotLightComponent* MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, Hts::SignalLampKind Kind);
	UStaticMeshComponent* MakeLens(const double* At, const FVector& Out, double DiameterCm);
	void ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela);

	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Head;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Wide;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Rear;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Indicator;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lens;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> LensMaterial;
	FVector Forward = FVector::ForwardVector; // the vehicle's forward in the body mesh
	double HeadHeightM = 1.0;
	double HeadLensCm = 14.0;
	float AppliedScatter = 0.f;
	Hts::LampState Shown;
	bool bMade = false;
};
