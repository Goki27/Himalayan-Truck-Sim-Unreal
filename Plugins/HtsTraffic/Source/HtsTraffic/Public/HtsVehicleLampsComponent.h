#pragma once

// The lamps of the player's vehicle as lights (Hts::StepPlayerLamps says which burn; HtsLamps.h has the regulations). Each headlamp is a
// point light that casts shadows, shaped by a light profile made at run time from the R112 beam (Hts::BeamProfile: the dipped beam's cut-off,
// left-hand traffic), one profile for the dipped and one for the main beam. The light points straight down with its up axis along the nose,
// so the horizon ahead falls across the middle of the profile at its full resolution. A small spot light sits at each rear lamp and
// indicator, facing out of the vehicle, so nothing lights the cargo body. Each lens gets a small glowing disc at the luminance seen from
// outside the beam, shown only while the lamp burns. Everything is attached to the body mesh, so the lamps sway with the cab, and components
// are touched only when a lamp changes. The traffic still uses UHtsTrafficLampsComponent (estimated corners, no lenses).

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HtsLamps.h"
#include "HtsVehicleLampsComponent.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UTextureLightProfile;

UCLASS(ClassGroup = "Hts Traffic")
class HTSTRAFFIC_API UHtsVehicleLampsComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Makes the lights at the layout's lamps (mesh space) and attaches them to Body; call once, after Body is registered. */
	void Setup(UStaticMeshComponent* Body, const Hts::LampLayout& Layout);
	void SetState(const Hts::LampState& State);

	const Hts::LampState& GetState() const { return Shown; }
	UPointLightComponent* GetHeadLight(int32 Side) const { return Head.IsValidIndex(Side) ? Head[Side].Get() : nullptr; } // 0 left, 1 right
	USpotLightComponent* GetRearLight(int32 Side) const { return Rear.IsValidIndex(Side) ? Rear[Side].Get() : nullptr; }
	USpotLightComponent* GetIndicatorLight(int32 I) const { return Indicator.IsValidIndex(I) ? Indicator[I].Get() : nullptr; } // FL, FR, RL, RR
	UStaticMeshComponent* GetLens(int32 I) const { return Lens.IsValidIndex(I) ? Lens[I].Get() : nullptr; } // head L, R, tail L, R, ind FL, FR, RL, RR
	UTextureLightProfile* GetProfile(bool bMain) const { return bMain ? MainProfile.Get() : DippedProfile.Get(); }
	double GetBeamPeak(bool bMain) const { return bMain ? MainPeak : DippedPeak; }
	double GetCutoffDownDeg() const { return CutoffDownDeg; }

private:
	USpotLightComponent* MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, const Hts::SignalLampLight& Light);
	UStaticMeshComponent* MakeLens(const double* At, const FVector& Out, double DiameterCm);
	UTextureLightProfile* MakeProfile(bool bMain, double& OutPeak);
	void ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela);

	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Head;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Rear;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Indicator;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lens;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> LensMaterial;
	UPROPERTY() TObjectPtr<UTextureLightProfile> DippedProfile;
	UPROPERTY() TObjectPtr<UTextureLightProfile> MainProfile;
	TArray<double> LensAreaM2;
	FVector Forward = FVector::ForwardVector; // the vehicle's forward in the body mesh
	double CutoffDownDeg = 1.0, DippedPeak = 0.0, MainPeak = 0.0;
	Hts::LampState Shown;
	bool bMade = false;
};
