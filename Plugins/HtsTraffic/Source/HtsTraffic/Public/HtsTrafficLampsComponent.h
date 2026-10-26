#pragma once

// The lamps a traffic vehicle signals with: the headlights (by the light, or for a flash), the indicators of one side blinking, the brake
// lamps (from the brain's braking, Hts::BrakeLampOn). Made by the subsystem only
// for a near vehicle that signals (most vehicles never get one), attached to its shell (UHtsTrafficShellComponent), whose box gives the
// corners; the light components are made on first use and only switched on and off afterwards. No shadows, small radii: cheap.

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HtsTrafficLampsComponent.generated.h"

class UPointLightComponent;

UCLASS(ClassGroup = "Hts Traffic")
class HTSTRAFFIC_API UHtsTrafficLampsComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Puts the lamps at the corners of a box of this half size (cm) centred on the parent; call once after attaching. */
	void FitTo(const FVector& HalfSizeCm);
	/** bHeadlights: the front lamps on (the light, or a flash). IndicatorSide: -1 left, +1 right, 0 none; bBlinkOn: its lamp in the on half of
	 *  the blink. bBrake: the brake lamps. */
	void SetState(bool bHeadlights, int32 IndicatorSide, bool bBlinkOn, bool bBrake = false);
	bool BrakeLampsOn() const { return bBrakeOn; }

	bool HeadlightsOn() const { return bHeadOn; }
	/** The side whose indicator lamps are lit right now (-1, +1), 0 when none is. */
	int32 LitIndicator() const { return LitSide; }

private:
	void Make();
	UPointLightComponent* MakeLamp(const FVector& At, const FLinearColor& Colour, float Intensity, float Radius);

	FVector HalfSize = FVector(200.0, 85.0, 75.0);
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Head;      // left, right
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Indicator; // front left, rear left, front right, rear right
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Brake;     // left, right (rear)
	bool bHeadOn = false;
	bool bBrakeOn = false;
	int32 LitSide = 0;
};
