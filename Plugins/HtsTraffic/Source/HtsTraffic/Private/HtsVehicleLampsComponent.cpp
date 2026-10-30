#include "HtsVehicleLampsComponent.h"

#include "Components/SpotLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHtsLampsPlayer(TEXT("hts.Lamps.Player"), -1,
		TEXT("The player's vehicle lamps: -1 = automatic (default: the dipped beam by the sky's light, R48 Annex 13; the switches, the brake and the indicators as they are); 0 = always dark; 1 = headlamps and position lamps always on."));

	// R6 / R7 colours: amber and red (the white of the headlamps comes from their colour temperature)
	const FLinearColor GAmber(1.0f, 0.45f, 0.05f), GRed(1.0f, 0.04f, 0.02f), GHeadWhite(1.0f, 0.9f, 0.75f);
	// the most a headlamp face is drawn at (cd/m2): a real face is 1e5 .. 1e6, but the scene colour is a half float after the exposure's scale, so
	// the engine's cap is found on screen (the B0 ramp of the night A/B: 500 -> 5,000 -> 50,000 looking for NaN squares in the bloom)
	TAutoConsoleVariable<float> CVarHtsLampsScatter(TEXT("hts.Lamps.Scatter"), 0.f,
		TEXT("The headlamps' scatter in the volumetric fog (the lights' VolumetricScatteringIntensity): 0 = none (default since the rain fog glowed round the truck on 28 Oct); try 0.15-0.5 together with hts.wx.fogphase 0.7."));
	TAutoConsoleVariable<float> CVarHtsLampsLensMaxNits(TEXT("hts.Lamps.LensMaxNits"), 20000.f,
		TEXT("The most a lit headlamp face is drawn at, cd/m2 (a real one shows 100,000 .. 1,000,000). Raise until the bloom shows NaN squares, then back."));
	// the cylinder of the engine's basic shapes (1 m across, 1 m tall, axis Z) flattened into a lens disc; the FBX phong material every imported
	// vehicle material derives from (so it is cooked), black with an emissive colour
	const TCHAR* GLensMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* GLensMaterial = TEXT("/InterchangeAssets/Materials/FBXLegacyPhongSurfaceMaterial.FBXLegacyPhongSurfaceMaterial");
	constexpr double LightAheadCm = 10.0;      // the lights sit this far out of the lens, so the lamp's own housing does not shadow them
	FVector OutAndDown(const FVector& Out, double DownDeg)
	{
		return Out * FMath::Cos(FMath::DegreesToRadians(DownDeg)) - FVector::UpVector * FMath::Sin(FMath::DegreesToRadians(DownDeg));
	}
	/** A beam spot's axis in the body's space: ElevDeg up and HeadingDeg to the right of the vehicle's forward (the right is up x forward). */
	FVector SpotAxis(const FVector& Fwd, const Hts::BeamSpot& S)
	{
		const double E = FMath::DegreesToRadians(S.ElevDeg), H = FMath::DegreesToRadians(S.HeadingDeg);
		return Fwd * (FMath::Cos(E) * FMath::Cos(H)) + FVector::CrossProduct(FVector::UpVector, Fwd) * (FMath::Cos(E) * FMath::Sin(H)) + FVector::UpVector * FMath::Sin(E);
	}
	void AimSpot(USpotLightComponent* L, const FVector& Fwd, const Hts::BeamSpot& S, double Scale)
	{
		L->SetRelativeRotation(FRotationMatrix::MakeFromX(SpotAxis(Fwd, S)).Rotator());
		L->SetIntensity(static_cast<float>(S.Candela * Scale));
		L->SetOuterConeAngle(static_cast<float>(S.OuterHalfDeg));
		L->SetInnerConeAngle(static_cast<float>(S.InnerHalfDeg));
		L->SetAttenuationRadius(static_cast<float>(S.RangeM * 100.0));
	}
}

UHtsVehicleLampsComponent::UHtsVehicleLampsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // on only while a headlamp burns
}

void UHtsVehicleLampsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bOn = Shown.bDipped || Shown.bMain;
	// the headlamps' light in the fog and rain (30 Oct A/B): 0 as before; the lights' scatter intensity follows the cvar while a lamp burns
	const float Scatter = CVarHtsLampsScatter.GetValueOnGameThread();
	if (bOn && Scatter != AppliedScatter)
	{
		AppliedScatter = Scatter;
		for (USpotLightComponent* H : Head) if (H) H->SetVolumetricScatteringIntensity(Scatter);
		for (USpotLightComponent* W : Wide) if (W) W->SetVolumetricScatteringIntensity(Scatter);
	}
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!bOn || !PC || !PC->PlayerCameraManager) return;
	// the camera's direction from each lamp in the lamp's own frame (elevation up, heading right of the vehicle's forward; right = up x forward)
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const double Cutoff = Hts::DippedBeam(HeadHeightM).AimDownDeg, Max = CVarHtsLampsLensMaxNits.GetValueOnGameThread();
	const FVector Camera = GetComponentTransform().InverseTransformPositionNoScale(PC->PlayerCameraManager->GetCameraLocation());
	for (int32 I = 0; I < 2 && I < Lens.Num(); ++I)
	{
		if (!Lens[I] || !LensMaterial[I]) continue;
		const FVector Local = Camera - Lens[I]->GetRelativeLocation();       // lens discs hang on this component, so their relative location is in its space
		const double Len = Local.Size();
		if (Len < 1.0) continue;
		const double ElevDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Local.Z / Len, -1.0, 1.0)));
		const double HeadingDeg = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Local, Right), FVector::DotProduct(Local, Forward)));
		LensMaterial[I]->SetVectorParameterValue(TEXT("EmissiveColor"), GHeadWhite * static_cast<float>(Hts::HeadlampNits(Shown.bMain, Cutoff, ElevDeg, HeadingDeg, HeadLensCm, Max)));
	}
}

int32 UHtsVehicleLampsComponent::LampMode()
{
	return CVarHtsLampsPlayer.GetValueOnGameThread();
}

USpotLightComponent* UHtsVehicleLampsComponent::MakeSignal(const double* At, const FVector& Out, const FLinearColor& Colour, Hts::SignalLampKind Kind)
{
	const Hts::SpotBeam B = Hts::SignalSpot(Kind);
	USpotLightComponent* L = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
	L->SetupAttachment(this);
	L->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Out * LightAheadCm);
	L->SetRelativeRotation(FRotationMatrix::MakeFromX(OutAndDown(Out, B.PitchDownDeg)).Rotator());
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(static_cast<float>(B.Candela));
	L->SetLightColor(Colour);
	L->SetAttenuationRadius(static_cast<float>(B.RangeM * 100.0));
	L->SetOuterConeAngle(static_cast<float>(B.OuterHalfDeg));
	L->SetInnerConeAngle(static_cast<float>(B.InnerHalfDeg));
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
	HeadLensCm = L.HeadLensCm;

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
	// the beam's wide spots: once, between the two lamps, with both lamps' light (they are two metres apart: from a few metres off the two
	// lights look like one), no shadows
	const FVector Middle = 0.5 * (FVector(L.HeadL[0], L.HeadL[1], L.HeadL[2]) + FVector(L.HeadR[0], L.HeadR[1], L.HeadR[2])) + Forward * LightAheadCm;
	for (int32 I = 1; I < Hts::MaxBeamSpots; ++I)
	{
		Hts::BeamSpot Probe[Hts::MaxBeamSpots];
		if (I >= Hts::HeadlampSpots(false, 1.0, Probe)) break;
		USpotLightComponent* W = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		W->SetupAttachment(this);
		W->SetRelativeLocation(Middle);
		W->SetIntensityUnits(ELightUnits::Candelas);
		W->SetUseTemperature(true);
		W->SetTemperature(static_cast<float>(Hts::MainBeam().Kelvin));
		W->SetSourceRadius(static_cast<float>(0.5 * L.HeadLensCm));
		W->SetVolumetricScatteringIntensity(0.0f);
		W->SetCastShadows(false);
		W->SetVisibility(false);
		W->RegisterComponent();
		Wide.Add(W);
	}
	Rear = { MakeSignal(L.TailL, -Forward, GRed, Hts::SignalLampKind::Position), MakeSignal(L.TailR, -Forward, GRed, Hts::SignalLampKind::Position) };
	Indicator = { MakeSignal(L.IndFL, Forward, GAmber, Hts::SignalLampKind::FrontIndicator), MakeSignal(L.IndFR, Forward, GAmber, Hts::SignalLampKind::FrontIndicator),
		MakeSignal(L.IndRL, -Forward, GAmber, Hts::SignalLampKind::RearIndicator), MakeSignal(L.IndRR, -Forward, GAmber, Hts::SignalLampKind::RearIndicator) };

	MakeLens(L.HeadL, Forward, L.HeadLensCm); MakeLens(L.HeadR, Forward, L.HeadLensCm);
	MakeLens(L.TailL, -Forward, L.TailLensCm); MakeLens(L.TailR, -Forward, L.TailLensCm);
	// an indicator that shares its spot with a tail lamp (one combination lamp) sits a hair further out, so the two discs do not fight
	auto IndAt = [&](const double* At, const FVector& Out, double* Tmp) { for (int k = 0; k < 3; ++k) Tmp[k] = At[k] + Out[k] * 0.5; return Tmp; };
	double T[3];
	MakeLens(IndAt(L.IndFL, Forward, T), Forward, L.IndicatorLensCm); MakeLens(IndAt(L.IndFR, Forward, T), Forward, L.IndicatorLensCm);
	MakeLens(IndAt(L.IndRL, -Forward, T), -Forward, L.IndicatorLensCm); MakeLens(IndAt(L.IndRR, -Forward, T), -Forward, L.IndicatorLensCm);
	Shown = Hts::LampState();
	Hts::BeamSpot D[Hts::MaxBeamSpots];
	const int32 ND = Hts::HeadlampSpots(false, Hts::DippedBeam(HeadHeightM).AimDownDeg, D);
	const auto Lux = [&](double Ahead, double Side) { return 2.0 * Hts::SpotsRoadLux(D, ND, HeadHeightM, Ahead, Side); }; // both lamps
	UE_LOG(LogTemp, Log, TEXT("LAMPLUX dipped beam, %d spots a lamp %.2f m up (hot spot %.0f cd): road %.1f lux at 10 m, %.1f at 20 m, %.2f at 50 m, verges 5 m aside at 15 m %.2f / %.2f lux, %d lights; %s"),
		ND, HeadHeightM, D[0].Candela, Lux(10.0, 0.0), Lux(20.0, 0.0), Lux(50.0, -1.0), Lux(15.0, -5.0), Lux(15.0, 5.0), Head.Num() + Wide.Num(),
		LampMode() == 0 ? TEXT("lamps OFF (hts.Lamps.Player 0)") : LampMode() == 1 ? TEXT("lamps forced on (hts.Lamps.Player 1)") : TEXT("lamps automatic (hts.Lamps.Player -1)"));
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
	const Hts::LampState S = Hts::LampOverride(Wanted, LampMode());
	const bool bHeadChange = S.bDipped != Shown.bDipped || S.bMain != Shown.bMain;
	const bool bRearChange = S.bPosition != Shown.bPosition || S.bStop != Shown.bStop;
	const bool bIndChange = S.bIndicatorLeft != Shown.bIndicatorLeft || S.bIndicatorRight != Shown.bIndicatorRight;
	if (bHeadChange)
	{
		const bool bOn = S.bDipped || S.bMain;
		Hts::BeamSpot Spots[Hts::MaxBeamSpots];
		const int32 N = Hts::HeadlampSpots(S.bMain, Hts::DippedBeam(HeadHeightM).AimDownDeg, Spots);
		for (USpotLightComponent* H : Head)
		{
			if (!H) continue;
			if (bOn) AimSpot(H, Forward, Spots[0], 1.0);
			H->SetVisibility(bOn);
		}
		for (int32 I = 0; I < Wide.Num(); ++I)
		{
			if (!Wide[I]) continue;
			const bool bThis = bOn && I + 1 < N;
			if (bThis) AimSpot(Wide[I], Forward, Spots[I + 1], 2.0);
			Wide[I]->SetVisibility(bThis);
		}
		for (int32 I = 0; I < 2; ++I)
		{
			if (!Lens.IsValidIndex(I) || !Lens[I]) continue;
			Lens[I]->SetVisibility(bOn);
			// the glow follows the camera (TickComponent); until its first tick the lamp is seen from straight ahead
			if (bOn && LensMaterial[I])
				LensMaterial[I]->SetVectorParameterValue(TEXT("EmissiveColor"), GHeadWhite * static_cast<float>(Hts::HeadlampNits(S.bMain, Hts::DippedBeam(HeadHeightM).AimDownDeg, 0.0, 0.0, HeadLensCm, CVarHtsLampsLensMaxNits.GetValueOnGameThread())));
		}
		SetComponentTickEnabled(bOn);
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
