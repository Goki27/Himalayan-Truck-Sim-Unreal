#include "HtsVehicleLampsComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureLightProfile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"

namespace
{
	// R6 / R7 colours: amber and red (the white of the headlamps comes from their colour temperature)
	const FLinearColor GAmber(1.0f, 0.45f, 0.05f), GRed(1.0f, 0.04f, 0.02f), GHeadWhite(1.0f, 0.9f, 0.75f);
	// the cylinder of the engine's basic shapes (1 m across, 1 m tall, axis Z) flattened into a lens disc; the FBX phong material every imported
	// vehicle material derives from (so it is cooked), black with an emissive colour
	const TCHAR* GLensMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* GLensMaterial = TEXT("/InterchangeAssets/Materials/FBXLegacyPhongSurfaceMaterial.FBXLegacyPhongSurfaceMaterial");
	constexpr double LightAheadCm = 10.0;      // the lights sit this far out of the lens, so the lamp's own housing does not shadow them
	constexpr double SignalDownDeg = 10.0;     // signal lamps face out of the vehicle, a little down: their glow lands on the road, not the sky
	constexpr float SignalOuterDeg = 60.0f, SignalInnerDeg = 20.0f; // R7 / R6: full intensity near the axis, seen to well past 45 deg (design)
}

USpotLightComponent* UHtsVehicleLampsComponent::MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, const Hts::SignalLampLight& Light)
{
	USpotLightComponent* L = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
	L->SetupAttachment(this);
	L->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Out * LightAheadCm);
	L->SetRelativeRotation(FRotationMatrix::MakeFromX(Out * FMath::Cos(FMath::DegreesToRadians(SignalDownDeg)) - FVector::UpVector * FMath::Sin(FMath::DegreesToRadians(SignalDownDeg))).Rotator());
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(static_cast<float>(Light.Candela));
	L->SetLightColor(Colour);
	L->SetAttenuationRadius(static_cast<float>(Light.RangeM * 100.0));
	L->SetOuterConeAngle(SignalOuterDeg);
	L->SetInnerConeAngle(SignalInnerDeg);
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

UTextureLightProfile* UHtsVehicleLampsComponent::MakeProfile(bool bMain, double& OutPeak)
{
	// the editor's IES import makes the same texture (256 x 256 RGBA16F, clamped, no mips); built here like UTexture2D::CreateTransient, so it
	// needs no asset and works in a cooked game
	const int32 S = Hts::ProfileSize;
	TArray<float> Share;
	Share.SetNumUninitialized(S * S);
	OutPeak = Hts::BeamProfile(bMain, CutoffDownDeg, Share.GetData());
	UTextureLightProfile* T = NewObject<UTextureLightProfile>(this, NAME_None, RF_Transient);
	FTexturePlatformData* Data = new FTexturePlatformData();
	Data->SizeX = S;
	Data->SizeY = S;
	Data->SetNumSlices(1);
	Data->PixelFormat = PF_FloatRGBA;
	FTexture2DMipMap* Mip = new FTexture2DMipMap(S, S, 1);
	Data->Mips.Add(Mip);
	Mip->BulkData.Lock(LOCK_READ_WRITE);
	FFloat16Color* Px = reinterpret_cast<FFloat16Color*>(Mip->BulkData.Realloc(static_cast<int64>(S) * S * sizeof(FFloat16Color)));
	for (int32 I = 0; I < S * S; ++I)
	{
		const FFloat16 V(Share[I]);
		Px[I].R = V; Px[I].G = V; Px[I].B = V; Px[I].A = V;
	}
	Mip->BulkData.Unlock();
	T->SetPlatformData(Data);
	T->bNotOfflineProcessed = true;
	T->SRGB = false;
	T->CompressionSettings = TC_HDR;
	T->Filter = TF_Bilinear;
	T->AddressX = TA_Clamp;
	T->AddressY = TA_Clamp;
	T->Brightness = -1.0f;       // a shape only: the light's own intensity (the beam's peak in candela) sets the brightness
	T->TextureMultiplier = 1.0f; // ULightComponent::ComputeLightBrightness multiplies by it
	T->UpdateResource();
	return T;
}

void UHtsVehicleLampsComponent::Setup(UStaticMeshComponent* Body, const Hts::LampLayout& L)
{
	if (bMade || !Body) return;
	bMade = true;
	AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	if (!IsRegistered()) RegisterComponent();
	Forward = FVector(L.Forward[0], L.Forward[1], L.Forward[2]).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = FVector::ForwardVector;
	CutoffDownDeg = Hts::DippedBeam(0.005 * (L.HeadL[2] + L.HeadR[2])).AimDownDeg;
	DippedProfile = MakeProfile(false, DippedPeak);
	MainProfile = MakeProfile(true, MainPeak);

	// the headlamps: pointing straight down, up axis along the nose (the frame Hts::BeamProfile is written for)
	const FRotator Down = FRotationMatrix::MakeFromXZ(-FVector::UpVector, Forward).Rotator();
	for (const double* At : { L.HeadL, L.HeadR })
	{
		UPointLightComponent* H = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		H->SetupAttachment(this);
		H->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Forward * LightAheadCm);
		H->SetRelativeRotation(Down);
		H->SetIntensityUnits(ELightUnits::Candelas);
		H->SetUseTemperature(true);
		H->SetTemperature(static_cast<float>(Hts::MainBeam().Kelvin));
		H->SetSourceRadius(static_cast<float>(0.5 * L.HeadLensCm));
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
		const Hts::BeamShape B = S.bMain ? Hts::MainBeam() : Hts::DippedBeam(1.0);
		for (UPointLightComponent* H : Head)
		{
			if (!H) continue;
			if (bOn)
			{
				H->SetIESTexture(GetProfile(S.bMain));
				H->SetIntensity(static_cast<float>(GetBeamPeak(S.bMain)));
				H->SetAttenuationRadius(static_cast<float>(B.RangeM * 100.0));
			}
			H->SetVisibility(bOn);
		}
		for (int32 I = 0; I < 2; ++I) ShowLens(I, bOn, GHeadWhite, Hts::LensCandela(S.bMain, CutoffDownDeg));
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
