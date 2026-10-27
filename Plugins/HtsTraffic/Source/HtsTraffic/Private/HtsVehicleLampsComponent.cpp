#include "HtsVehicleLampsComponent.h"

#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHtsLampsPlayer(TEXT("hts.Lamps.Player"), 0,
		TEXT("The player's vehicle lamps: 1 = lit as the switches, the light and the brake say; 0 = always dark (default since the white night picture of 27 Oct 2026)."));

	// R6 / R7 colours: amber and red (the white of the headlamps comes from their colour temperature)
	const FLinearColor GAmber(1.0f, 0.45f, 0.05f), GRed(1.0f, 0.04f, 0.02f), GHeadWhite(1.0f, 0.9f, 0.75f);
	// the cylinder of the engine's basic shapes (1 m across, 1 m tall, axis Z) flattened into a lens disc; the FBX phong material every imported
	// vehicle material derives from (so it is cooked), black with an emissive colour
	const TCHAR* GLensMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* GLensMaterial = TEXT("/InterchangeAssets/Materials/FBXLegacyPhongSurfaceMaterial.FBXLegacyPhongSurfaceMaterial");
	constexpr double LightAheadCm = 10.0;      // the lights sit this far out of the lens, so the lamp's own housing does not shadow them
	constexpr double SignalDownDeg = 10.0;     // signal lamps face out of the vehicle, a little down: their glow lands on the road, not the sky
	constexpr float SignalOuterDeg = 60.0f, SignalInnerDeg = 20.0f; // R7 / R6: full intensity near the axis, seen to well past 45 deg (design)
	FVector OutAndDown(const FVector& Out, double DownDeg)
	{
		return Out * FMath::Cos(FMath::DegreesToRadians(DownDeg)) - FVector::UpVector * FMath::Sin(FMath::DegreesToRadians(DownDeg));
	}
}

bool UHtsVehicleLampsComponent::LampsEnabled()
{
	return CVarHtsLampsPlayer.GetValueOnGameThread() != 0;
}

USpotLightComponent* UHtsVehicleLampsComponent::MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, const Hts::SignalLampLight& Light)
{
	USpotLightComponent* L = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
	L->SetupAttachment(this);
	L->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Out * LightAheadCm);
	L->SetRelativeRotation(FRotationMatrix::MakeFromX(OutAndDown(Out, SignalDownDeg)).Rotator());
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(static_cast<float>(Light.Candela));
	L->SetLightColor(Colour);
	L->SetAttenuationRadius(static_cast<float>(Light.RangeM * 100.0));
	L->SetOuterConeAngle(SignalOuterDeg);
	L->SetInnerConeAngle(SignalInnerDeg);
	L->SetVolumetricScatteringIntensity(0.0f);
	L->SetCastShadows(false);
	L->SetVisibility(false);
	L->RegisterComponent();
	return L;
}

UStaticMeshComponent* UHtsVehicleLampsComponent::MakeLens(const double* At, const FVector& Out, double DiameterCm)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, GLensMesh);
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, GLensMaterial);
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetupAttachment(this);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCastShadow(false);
	const double D = FMath::Max(DiameterCm, 1.0);
	C->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Out * 1.0);
	C->SetRelativeRotation(FRotationMatrix::MakeFromZ(Out).Rotator());
	C->SetRelativeScale3D(FVector(D / 100.0, D / 100.0, 0.01));
	UMaterialInstanceDynamic* Mid = Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("DiffuseColor"), FLinearColor::Black);
		C->SetMaterial(0, Mid);
	}
	C->SetVisibility(false);
	C->RegisterComponent();
	Lens.Add(C);
	LensMaterial.Add(Mid);
	return C;
}

void UHtsVehicleLampsComponent::Setup(UStaticMeshComponent* Body, const Hts::LampLayout& L)
{
	if (bMade || !Body) return;
	bMade = true;
	AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	if (!IsRegistered()) RegisterComponent();
	Forward = FVector(L.Forward[0], L.Forward[1], L.Forward[2]).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = FVector::ForwardVector;
	HeadHeightM = 0.005 * (L.HeadL[2] + L.HeadR[2]);

	for (const double* At : { L.HeadL, L.HeadR })
	{
		USpotLightComponent* H = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		H->SetupAttachment(this);
		H->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Forward * LightAheadCm);
		H->SetIntensityUnits(ELightUnits::Candelas);
		H->SetUseTemperature(true);
		H->SetTemperature(static_cast<float>(Hts::MainBeam().Kelvin));
		H->SetSourceRadius(static_cast<float>(0.5 * L.HeadLensCm));
		H->SetVolumetricScatteringIntensity(0.0f); // the rain fog would glow round the truck
		H->SetCastShadows(true);
		H->SetVisibility(false);
		H->RegisterComponent();
		Head.Add(H);
	}
	Rear = { MakeSignal(L.TailL, -Forward, GRed, Hts::SignalLampOf(Hts::SignalLampKind::Position)), MakeSignal(L.TailR, -Forward, GRed, Hts::SignalLampOf(Hts::SignalLampKind::Position)) };
	const Hts::SignalLampLight Front = Hts::SignalLampOf(Hts::SignalLampKind::FrontIndicator), Back = Hts::SignalLampOf(Hts::SignalLampKind::RearIndicator);
	Indicator = { MakeSignal(L.IndFL, Forward, GAmber, Front), MakeSignal(L.IndFR, Forward, GAmber, Front), MakeSignal(L.IndRL, -Forward, GAmber, Back), MakeSignal(L.IndRR, -Forward, GAmber, Back) };

	MakeLens(L.HeadL, Forward, L.HeadLensCm); MakeLens(L.HeadR, Forward, L.HeadLensCm);
	MakeLens(L.TailL, -Forward, L.TailLensCm); MakeLens(L.TailR, -Forward, L.TailLensCm);
	// an indicator that shares its spot with a tail lamp (one combination lamp) sits a hair further out, so the two discs do not fight
	auto IndAt = [&](const double* At, const FVector& Out, double* Tmp) { for (int k = 0; k < 3; ++k) Tmp[k] = At[k] + Out[k] * 0.5; return Tmp; };
	double T[3];
	MakeLens(IndAt(L.IndFL, Forward, T), Forward, L.IndicatorLensCm); MakeLens(IndAt(L.IndFR, Forward, T), Forward, L.IndicatorLensCm);
	MakeLens(IndAt(L.IndRL, -Forward, T), -Forward, L.IndicatorLensCm); MakeLens(IndAt(L.IndRR, -Forward, T), -Forward, L.IndicatorLensCm);
	Shown = Hts::LampState();
	const Hts::SpotBeam D = Hts::DippedSpot(HeadHeightM);
	UE_LOG(LogTemp, Log, TEXT("LAMPLUX %.1f lux at 10 m (road, one dipped lamp %.2f m up: %.0f cd, cone %.1f deg pitched %.1f down), %.1f lux at 7.5 m, %s"),
		Hts::RoadLux(D, HeadHeightM, 10.0), HeadHeightM, D.Candela, D.OuterHalfDeg, D.PitchDownDeg, Hts::RoadLux(D, HeadHeightM, 7.5), LampsEnabled() ? TEXT("lamps on (hts.Lamps.Player 1)") : TEXT("lamps OFF (hts.Lamps.Player 0)"));
}

void UHtsVehicleLampsComponent::ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela)
{
	if (!Lens.IsValidIndex(I) || !Lens[I]) return;
	Lens[I]->SetVisibility(bOn);
	if (bOn && LensMaterial[I]) LensMaterial[I]->SetVectorParameterValue(TEXT("EmissiveColor"), Colour * static_cast<float>(Hts::LensNits(Candela)));
}

void UHtsVehicleLampsComponent::SetState(const Hts::LampState& Wanted)
{
	if (!bMade) return;
	const Hts::LampState S = LampsEnabled() ? Wanted : Hts::LampState();
	const bool bHeadChange = S.bDipped != Shown.bDipped || S.bMain != Shown.bMain;
	const bool bRearChange = S.bPosition != Shown.bPosition || S.bStop != Shown.bStop;
	const bool bIndChange = S.bIndicatorLeft != Shown.bIndicatorLeft || S.bIndicatorRight != Shown.bIndicatorRight;
	if (bHeadChange)
	{
		const bool bOn = S.bDipped || S.bMain;
		const Hts::SpotBeam B = S.bMain ? Hts::MainSpot() : Hts::DippedSpot(HeadHeightM);
		for (USpotLightComponent* H : Head)
		{
			if (!H) continue;
			if (bOn)
			{
				H->SetRelativeRotation(FRotationMatrix::MakeFromX(OutAndDown(Forward, B.PitchDownDeg)).Rotator());
				H->SetIntensity(static_cast<float>(B.Candela));
				H->SetOuterConeAngle(static_cast<float>(B.OuterHalfDeg));
				H->SetInnerConeAngle(static_cast<float>(B.InnerHalfDeg));
				H->SetAttenuationRadius(static_cast<float>(B.RangeM * 100.0));
			}
			H->SetVisibility(bOn);
		}
		for (int32 I = 0; I < 2; ++I) ShowLens(I, bOn, GHeadWhite, B.Candela);
	}
	if (bRearChange)
	{
		const bool bOn = S.bPosition || S.bStop;
		const Hts::SignalLampLight Light = Hts::SignalLampOf(S.bStop ? Hts::SignalLampKind::Stop : Hts::SignalLampKind::Position);
		for (USpotLightComponent* R : Rear)
			if (R) { R->SetIntensity(static_cast<float>(Light.Candela)); R->SetAttenuationRadius(static_cast<float>(Light.RangeM * 100.0)); R->SetVisibility(bOn); }
		for (int32 I = 2; I < 4; ++I) ShowLens(I, bOn, GRed, Light.Candela);
	}
	if (bIndChange)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			const bool bOn = (I % 2 == 0) ? S.bIndicatorLeft : S.bIndicatorRight;
			if (Indicator.IsValidIndex(I) && Indicator[I]) Indicator[I]->SetVisibility(bOn);
			ShowLens(4 + I, bOn, GAmber, Hts::SignalLampOf(I < 2 ? Hts::SignalLampKind::FrontIndicator : Hts::SignalLampKind::RearIndicator).Candela);
		}
	}
	Shown = S;
}
