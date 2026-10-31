#pragma once

// The lamps of the player's vehicle as lights (Hts::StepPlayerLamps says which burn; HtsLamps.h has the regulations and the guards):
// - each headlamp is ONE spot light that casts shadows, shaped by a light profile made at start from Hts::BeamProfile (31 Oct; it replaced 2 + 7
//   round spots): the UMTRI-2003-37 median low beam under R112 / AIS-010's cut-off for left-hand traffic, zone IV and the sign light, the main
//   beam's lobe on the horizon; the lights scatter in the volumetric fog by hts.Lamps.Scatter;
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
class UTextureLightProfile;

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
	/** The headlamp lights that burn now (visible, with a candela): logged as a LAMPSTATE line at every change, which the night camera scripts check at each capture. */
	int32 HeadLitCount() const;

	const Hts::LampState& GetState() const { return Shown; }
	USpotLightComponent* GetHeadLight(int32 Side) const { return Head.IsValidIndex(Side) ? Head[Side].Get() : nullptr; } // 0 left, 1 right: the whole beam
	/** The light profile of the dipped (false) or the main beam, and its peak in candela (the light's intensity). */
	UTextureLightProfile* GetProfile(bool bMain) const { return bMain ? MainProfile.Get() : DippedProfile.Get(); }
	double GetProfilePeak(bool bMain) const { return bMain ? MainPeak : DippedPeak; }
	USpotLightComponent* GetRearLight(int32 Side) const { return Rear.IsValidIndex(Side) ? Rear[Side].Get() : nullptr; }
	USpotLightComponent* GetIndicatorLight(int32 I) const { return Indicator.IsValidIndex(I) ? Indicator[I].Get() : nullptr; } // FL, FR, RL, RR
	UStaticMeshComponent* GetLens(int32 I) const { return Lens.IsValidIndex(I) ? Lens[I].Get() : nullptr; } // head L, R, tail L, R, ind FL, FR, RL, RR
	double GetLampHeightM() const { return HeadHeightM; }
	/** A run-time light profile of Hts::BeamProfile (no asset, works cooked) for a spot in Hts::ProfileFrame; OutPeak = the light's intensity (cd). */
	static UTextureLightProfile* MakeBeamProfile(UObject* Outer, bool bMain, double CutoffDownDeg, double& OutPeak);
	/** The rotation, in its vehicle's space, of a spot that draws a beam profile (Hts::ProfileAxisDownDeg under Forward, its up in the vertical plane). */
	static FRotator ProfileFrame(const FVector& Forward);
	/** Makes the atlas of Unreal's light profiles at least Hts::ProfileSize, so a profile is not blurred (the cut-off stays a line). */
	static void EnsureProfileAtlas();

private:
	USpotLightComponent* MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, Hts::SignalLampKind Kind);
	UStaticMeshComponent* MakeLens(const double* At, const FVector& Out, double DiameterCm);
	void ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela);

	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Head;
	UPROPERTY() TObjectPtr<UTextureLightProfile> DippedProfile;
	UPROPERTY() TObjectPtr<UTextureLightProfile> MainProfile;
	double DippedPeak = 0.0, MainPeak = 0.0;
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
