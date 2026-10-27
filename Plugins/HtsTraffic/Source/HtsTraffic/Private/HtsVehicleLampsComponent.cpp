#include "HtsVehicleLampsComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// R6 / R7 colours: amber and red (the white of the headlamps comes from their colour temperature)
	const FLinearColor GAmber(1.0f, 0.45f, 0.05f), GRed(1.0f, 0.04f, 0.02f), GHeadWhite(1.0f, 0.9f, 0.75f);
	// the cylinder of the engine's basic shapes (1 m across, 1 m tall, axis Z) flattened into a lens disc; the FBX phong material every imported
	// vehicle material derives from (so it is cooked), black with an emissive colour
	const TCHAR* GLensMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* GLensMaterial = TEXT("/InterchangeAssets/Materials/FBXLegacyPhongSurfaceMaterial.FBXLegacyPhongSurfaceMaterial");
	constexpr double LightAheadCm = 10.0; // the lights sit this far out of the lens, so the lamp's own housing does not shadow them
}

UPointLightComponent* UHtsVehicleLampsComponent::MakePoint(const double* At, const FLinearColor& Colour, const Hts::SignalLampLight& Light)
{
	UPointLightComponent* L = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	L->SetupAttachment(this);
	L->SetRelativeLocation(FVector(At[0], At[1], At[2]));
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(static_cast<float>(Light.Candela));
	L->SetLightColor(Colour);
	L->SetAttenuationRadius(static_cast<float>(Light.RangeM * 100.0));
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
	LensAreaM2.Add(PI * 0.25 * D * D * 1e-4);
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
		USpotLightComponent* S = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		S->SetupAttachment(this);
		S->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Forward * LightAheadCm);
		S->SetIntensityUnits(ELightUnits::Candelas);
		S->SetUseTemperature(true);
		S->SetTemperature(static_cast<float>(Hts::MainBeam().Kelvin));
		S->SetSourceRadius(static_cast<float>(0.5 * L.HeadLensCm));
		S->SetCastShadows(true);
		S->SetVisibility(false);
		S->RegisterComponent();
		Head.Add(S);
	}
	Rear = { MakePoint(L.TailL, GRed, Hts::SignalLampOf(Hts::SignalLampKind::Stop)), MakePoint(L.TailR, GRed, Hts::SignalLampOf(Hts::SignalLampKind::Stop)) };
	for (UPointLightComponent* P : Rear) P->AddRelativeLocation(-Forward * LightAheadCm);
	const Hts::SignalLampLight Front = Hts::SignalLampOf(Hts::SignalLampKind::FrontIndicator), Back = Hts::SignalLampOf(Hts::SignalLampKind::RearIndicator);
	Indicator = { MakePoint(L.IndFL, GAmber, Front), MakePoint(L.IndFR, GAmber, Front), MakePoint(L.IndRL, GAmber, Back), MakePoint(L.IndRR, GAmber, Back) };
	for (int32 I = 0; I < 4; ++I) Indicator[I]->AddRelativeLocation((I < 2 ? Forward : -Forward) * LightAheadCm);

	MakeLens(L.HeadL, Forward, L.HeadLensCm); MakeLens(L.HeadR, Forward, L.HeadLensCm);
	MakeLens(L.TailL, -Forward, L.TailLensCm); MakeLens(L.TailR, -Forward, L.TailLensCm);
	// an indicator that shares its spot with a tail lamp (one combination lamp) sits a hair further out, so the two discs do not fight
	auto IndAt = [&](const double* At, const FVector& Out, double* Tmp) { for (int k = 0; k < 3; ++k) Tmp[k] = At[k] + Out[k] * 0.5; return Tmp; };
	double T[3];
	MakeLens(IndAt(L.IndFL, Forward, T), Forward, L.IndicatorLensCm); MakeLens(IndAt(L.IndFR, Forward, T), Forward, L.IndicatorLensCm);
	MakeLens(IndAt(L.IndRL, -Forward, T), -Forward, L.IndicatorLensCm); MakeLens(IndAt(L.IndRR, -Forward, T), -Forward, L.IndicatorLensCm);
	Shown = Hts::LampState();
}

void UHtsVehicleLampsComponent::ShowLens(int32 I, bool bOn, const FLinearColor& Colour, double Candela)
{
	if (!Lens.IsValidIndex(I) || !Lens[I]) return;
	Lens[I]->SetVisibility(bOn);
	if (bOn && LensMaterial[I]) LensMaterial[I]->SetVectorParameterValue(TEXT("EmissiveColor"), Colour * static_cast<float>(Candela / FMath::Max(LensAreaM2[I], 1e-6)));
}

void UHtsVehicleLampsComponent::SetState(const Hts::LampState& S)
{
	if (!bMade) return;
	const bool bHeadChange = S.bDipped != Shown.bDipped || S.bMain != Shown.bMain;
	const bool bRearChange = S.bPosition != Shown.bPosition || S.bStop != Shown.bStop;
	const bool bIndChange = S.bIndicatorLeft != Shown.bIndicatorLeft || S.bIndicatorRight != Shown.bIndicatorRight;
	if (bHeadChange)
	{
		const bool bOn = S.bDipped || S.bMain;
		const Hts::BeamShape B = S.bMain ? Hts::MainBeam() : Hts::DippedBeam(HeadHeightM);
		const FRotator Aim = Forward.Rotation() + FRotator(-B.AimDownDeg, 0.0, 0.0);
		for (USpotLightComponent* H : Head)
		{
			if (!H) continue;
			if (bOn)
			{
				H->SetRelativeRotation(Aim);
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
		const double Cd = Hts::SignalLampOf(S.bStop ? Hts::SignalLampKind::Stop : Hts::SignalLampKind::Position).Candela;
		for (UPointLightComponent* R : Rear) if (R) { R->SetIntensity(static_cast<float>(Cd)); R->SetVisibility(bOn); }
		for (int32 I = 2; I < 4; ++I) ShowLens(I, bOn, GRed, Cd);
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
