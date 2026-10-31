#include "HtsTrafficLampsComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/TextureLightProfile.h"
#include "HAL/IConsoleManager.h"
#include "HtsLamps.h"
#include "HtsVehicleLampsComponent.h"

namespace
{
	/** The traffic beams' light profiles, one per beam kind and aim (the subsystem's aim is one constant, so two in all), made on first use and
	 *  shared by every traffic vehicle for the session (rooted: never collected). */
	UTextureLightProfile* TrafficProfile(bool bMain, double CutoffDownDeg, double& OutPeak)
	{
		struct FMade { bool bMain; double Cutoff; double Peak; TWeakObjectPtr<UTextureLightProfile> Tex; };
		static TArray<FMade> Made;
		for (const FMade& M : Made)
			if (M.bMain == bMain && M.Cutoff == CutoffDownDeg && M.Tex.IsValid()) { OutPeak = M.Peak; return M.Tex.Get(); }
		UHtsVehicleLampsComponent::EnsureProfileAtlas();
		UTextureLightProfile* T = UHtsVehicleLampsComponent::MakeBeamProfile(nullptr, bMain, CutoffDownDeg, OutPeak);
		T->AddToRoot();
		Made.Add(FMade{ bMain, CutoffDownDeg, OutPeak, T });
		return T;
	}
}

void UHtsTrafficLampsComponent::SetBeam(bool bOn, bool bMain, double CutoffDownDeg)
{
	bOn = bOn && bHeadOn; // a beam only with the headlights
	if (bOn == bBeamOn && (!bOn || bMain == bBeamMain)) return; // nothing changes: no component is touched
	if (bOn && Beam.Num() == 0)
	{
		// 31 Oct: ONE spot at the middle of the front face at the lamps' height with both lamps' light, shaped by the same light profile as the
		// player's lamps (the UMTRI median under R112 / AIS-010's cut-off; it replaced two round spots that drew discs on the rock); no shadows
		USpotLightComponent* S = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		S->SetupAttachment(this);
		S->SetRelativeLocation(FVector(HalfSize.X + 5.0, 0.0, -0.2 * HalfSize.Z));
		S->SetRelativeRotation(UHtsVehicleLampsComponent::ProfileFrame(FVector::ForwardVector));   // the component's +X is the vehicle's nose
		S->SetOuterConeAngle(static_cast<float>(Hts::ProfileConeHalfDeg));
		S->SetInnerConeAngle(static_cast<float>(Hts::ProfileConeHalfDeg - 1.0));
		S->bUseIESBrightness = false;
		S->SetIntensityUnits(ELightUnits::Candelas);
		S->SetUseTemperature(true);
		S->SetTemperature(static_cast<float>(Hts::MainBeam().Kelvin));
		S->SetCastShadows(false);
		S->SetVisibility(false);
		S->RegisterComponent();
		Beam.Add(S);
	}
	for (USpotLightComponent* S : Beam)
	{
		if (!S) continue;
		if (bOn)
		{
			double Peak = 0.0;
			S->SetIESTexture(TrafficProfile(bMain, CutoffDownDeg, Peak));
			S->SetIntensity(static_cast<float>(2.0 * Peak));                            // both lamps
			S->SetAttenuationRadius(static_cast<float>((bMain ? Hts::MainBeam().RangeM : Hts::DippedBeam(0.8).RangeM) * 100.0));
			if (const IConsoleVariable* Scatter = IConsoleManager::Get().FindConsoleVariable(TEXT("hts.Lamps.Scatter"))) S->SetVolumetricScatteringIntensity(Scatter->GetFloat());
		}
		S->SetVisibility(bOn);
	}
	bBeamOn = bOn;
	bBeamMain = bMain;
}

void UHtsTrafficLampsComponent::FitTo(const FVector& HalfSizeCm)
{
	if (HalfSizeCm.ContainsNaN() || HalfSizeCm.GetMin() < 1.0) return;
	HalfSize = HalfSizeCm;
}

UPointLightComponent* UHtsTrafficLampsComponent::MakeLamp(const FVector& At, const FLinearColor& Colour, float Intensity, float Radius)
{
	UPointLightComponent* L = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	L->SetupAttachment(this);
	L->SetRelativeLocation(At);
	L->SetLightColor(Colour);
	L->SetIntensity(Intensity);
	L->SetAttenuationRadius(Radius);
	L->SetVolumetricScatteringIntensity(0.0f);   // an omni stand-in for the lamp's glow, not its light: in rain fog it made a veil (31 Oct); the beam spot scatters
	L->SetCastShadows(false);
	L->SetVisibility(false);
	L->RegisterComponent();
	return L;
}

void UHtsTrafficLampsComponent::Make()
{
	if (Head.Num() > 0) return;
	// at the corners of the body box, a little in from its faces, at about two thirds of its half height above the centre's floor
	const double X = HalfSize.X - 10.0, Y = HalfSize.Y - 20.0, Z = -0.2 * HalfSize.Z;
	const FLinearColor White(1.0f, 0.95f, 0.85f), Amber(1.0f, 0.45f, 0.05f);
	Head = { MakeLamp(FVector(X, -Y, Z), White, 2500.0f, 1500.0f), MakeLamp(FVector(X, Y, Z), White, 2500.0f, 1500.0f) };
	Indicator = { MakeLamp(FVector(X, -Y - 8.0, Z), Amber, 400.0f, 300.0f), MakeLamp(FVector(-X, -Y - 8.0, Z), Amber, 400.0f, 300.0f),
		MakeLamp(FVector(X, Y + 8.0, Z), Amber, 400.0f, 300.0f), MakeLamp(FVector(-X, Y + 8.0, Z), Amber, 400.0f, 300.0f) };
	const FLinearColor Red(1.0f, 0.04f, 0.02f);
	Brake = { MakeLamp(FVector(-X, -Y, Z), Red, 600.0f, 400.0f), MakeLamp(FVector(-X, Y, Z), Red, 600.0f, 400.0f) };
}

void UHtsTrafficLampsComponent::SetState(bool bHeadlights, int32 IndicatorSide, bool bBlinkOn, bool bBrake)
{
	const int32 Side = IndicatorSide < 0 ? -1 : (IndicatorSide > 0 ? 1 : 0);
	const int32 Lit = bBlinkOn ? Side : 0;
	if (bHeadlights == bHeadOn && Lit == LitSide && bBrake == bBrakeOn) return; // nothing changes: no component is touched
	if (Head.Num() == 0 && !bHeadlights && Lit == 0 && !bBrake) return; // never made, nothing to show
	Make();
	for (UPointLightComponent* L : Head) if (L) L->SetVisibility(bHeadlights);
	for (UPointLightComponent* L : Brake) if (L) L->SetVisibility(bBrake);
	bBrakeOn = bBrake;
	for (int32 I = 0; I < Indicator.Num(); ++I)
		if (Indicator[I]) Indicator[I]->SetVisibility(Lit != 0 && (I < 2 ? Lit < 0 : Lit > 0));
	bHeadOn = bHeadlights;
	LitSide = Lit;
	if (!bHeadOn && bBeamOn) SetBeam(false, false, 0.0); // the beam goes with the headlights
}
