#include "HtsVehicleLampsComponent.h"

#include "Components/SpotLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureLightProfile.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/Package.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHtsLampsPlayer(TEXT("hts.Lamps.Player"), -1,
		TEXT("The player's vehicle lamps: -1 = automatic (default: the dipped beam by the sky's light, R48 Annex 13; the switches, the brake and the indicators as they are); 0 = always dark; 1 = headlamps and position lamps always on."));

	// R6 / R7 colours: amber and red (the white of the headlamps comes from their colour temperature)
	const FLinearColor GAmber(1.0f, 0.45f, 0.05f), GRed(1.0f, 0.04f, 0.02f), GHeadWhite(1.0f, 0.9f, 0.75f);
	// the most a headlamp face is drawn at (cd/m2): a real face is 1e5 .. 1e6, but the scene colour is a half float after the exposure's scale, so
	// the engine's cap is found on screen (the B0 ramp of the night A/B: 500 -> 5,000 -> 50,000 looking for NaN squares in the bloom)
	TAutoConsoleVariable<float> CVarHtsLampsScatter(TEXT("hts.Lamps.Scatter"), 1.f,
		TEXT("The headlamps' scatter in the volumetric fog (the lights' VolumetricScatteringIntensity): 1 = physical (default since 31 Oct: the profiled beam sends light only where a real lamp does, so the fog round the truck stays dark; the 28 Oct glow came from lights that shone all round), 0 = none."));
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
}

FRotator UHtsVehicleLampsComponent::ProfileFrame(const FVector& Fwd)
{
	// the frame Hts::BeamProfile is written for: X pitched ProfileAxisDownDeg under the vehicle's forward, Z (the light's up) in the vertical plane,
	// so the light's Y (Z x X) is the vehicle's right (up x forward)
	const double P = FMath::DegreesToRadians(Hts::ProfileAxisDownDeg);
	return FRotationMatrix::MakeFromXZ(Fwd * FMath::Cos(P) - FVector::UpVector * FMath::Sin(P), Fwd * FMath::Sin(P) + FVector::UpVector * FMath::Cos(P)).Rotator();
}

void UHtsVehicleLampsComponent::EnsureProfileAtlas()
{
	// the atlas resamples every profile to its own size (256 by default): a 512 profile would lose its cut-off (Lamps_TheCutOffMeetsTheRoadWhereR48AimsIt)
	if (IConsoleVariable* Atlas = IConsoleManager::Get().FindConsoleVariable(TEXT("r.IESAtlas.Resolution")))
		if (Atlas->GetInt() < Hts::ProfileSize) Atlas->Set(Hts::ProfileSize, ECVF_SetByCode);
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
	// the headlamps' light in the fog and rain: the lights' scatter intensity follows the cvar while a lamp burns
	const float Scatter = CVarHtsLampsScatter.GetValueOnGameThread();
	if (bOn && Scatter != AppliedScatter)
	{
		AppliedScatter = Scatter;
		for (USpotLightComponent* H : Head) if (H) H->SetVolumetricScatteringIntensity(Scatter);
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

int32 UHtsVehicleLampsComponent::HeadLitCount() const
{
	int32 Lit = 0;
	for (const USpotLightComponent* H : Head) if (H && H->IsVisible() && H->Intensity > 0.f) ++Lit;
	return Lit;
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

UTextureLightProfile* UHtsVehicleLampsComponent::MakeBeamProfile(UObject* Outer, bool bMain, double CutoffDownDeg, double& OutPeak)
{
	// the editor's IES import makes the same kind of texture (RGBA16F, clamped, no mips); built here like UTexture2D::CreateTransient, so it needs
	// no asset and works in a cooked game (27 Oct)
	const int32 S = Hts::ProfileSize;
	TArray<float> Share;
	Share.SetNumUninitialized(S * S);
	OutPeak = Hts::BeamProfile(bMain, CutoffDownDeg, Hts::ProfileAxisDownDeg, Share.GetData());
	UTextureLightProfile* T = NewObject<UTextureLightProfile>(Outer ? Outer : GetTransientPackage(), NAME_None, RF_Transient);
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

	EnsureProfileAtlas();
	const double Cutoff = Hts::DippedBeam(HeadHeightM).AimDownDeg;
	DippedProfile = MakeBeamProfile(this, false, Cutoff, DippedPeak);
	MainProfile = MakeBeamProfile(this, true, Cutoff, MainPeak);
	for (const double* At : { L.HeadL, L.HeadR })
	{
		USpotLightComponent* H = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		H->SetupAttachment(this);
		H->SetRelativeLocation(FVector(At[0], At[1], At[2]) + Forward * LightAheadCm);
		H->SetRelativeRotation(ProfileFrame(Forward));
		H->SetOuterConeAngle(static_cast<float>(Hts::ProfileConeHalfDeg));
		H->SetInnerConeAngle(static_cast<float>(Hts::ProfileConeHalfDeg - 1.0));
		H->SetIESTexture(DippedProfile);
		H->bUseIESBrightness = false;              // the profile is a shape; the intensity is the peak in candela
		H->SetIntensityUnits(ELightUnits::Candelas);
		H->SetIntensity(static_cast<float>(DippedPeak));
		H->SetAttenuationRadius(static_cast<float>(Hts::DippedBeam(HeadHeightM).RangeM * 100.0));
		H->SetUseTemperature(true);
		H->SetTemperature(static_cast<float>(Hts::MainBeam().Kelvin));
		H->SetSourceRadius(static_cast<float>(0.5 * L.HeadLensCm));
		H->SetVolumetricScatteringIntensity(CVarHtsLampsScatter.GetValueOnGameThread());
		AppliedScatter = CVarHtsLampsScatter.GetValueOnGameThread();
		H->SetCastShadows(true);
		// the engine injects a light that casts a volumetric shadow into the fog by a separate pass that has no light profile (VolumetricFog.usf,
		// InjectShadowedLocalLightPS): the whole 80 deg cone lit the rain white (31 Oct, L1). Without it the fog takes the beam through MegaLights'
		// volume, which draws the profile (MegaLightsVolume.ush, r.MegaLights.IESProfiles)
		H->SetCastVolumetricShadow(false);
		H->SetVisibility(false);
		H->RegisterComponent();
		Head.Add(H);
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
	// the road under both lamps from the shape the profile draws (lux on the level road, AheadM in front, SideM to the right of the middle)
	const auto Lux = [&](double Ahead, double Side) {
		const double Flat = FMath::Sqrt(Ahead * Ahead + Side * Side), Dist = FMath::Sqrt(Flat * Flat + HeadHeightM * HeadHeightM);
		const double Cd = Hts::DippedBeam(HeadHeightM).Candela * Hts::DippedBeamShare(-FMath::RadiansToDegrees(FMath::Atan2(HeadHeightM, Flat)), FMath::RadiansToDegrees(FMath::Atan2(Side, Ahead)), Cutoff);
		return 2.0 * Cd * (HeadHeightM / Dist) / (Dist * Dist); };
	UE_LOG(LogTemp, Log, TEXT("LAMPLUX dipped beam, a profiled spot a lamp %.2f m up (peak %.0f cd, %d px profile): road %.1f lux at 10 m, %.1f at 20 m, %.2f at 50 m, verges 5 m aside at 15 m %.2f / %.2f lux, the cut-off meets the road %.0f m ahead, %d lights; %s"),
		HeadHeightM, DippedPeak, Hts::ProfileSize, Lux(10.0, 0.0), Lux(20.0, 0.0), Lux(50.0, -1.0), Lux(15.0, -5.0), Lux(15.0, 5.0), HeadHeightM / FMath::Tan(FMath::DegreesToRadians(Cutoff)), Head.Num(),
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
		for (USpotLightComponent* H : Head)
		{
			if (!H) continue;
			if (bOn)
			{
				H->SetIESTexture(GetProfile(S.bMain));
				H->SetIntensity(static_cast<float>(GetProfilePeak(S.bMain)));
				H->SetAttenuationRadius(static_cast<float>((S.bMain ? Hts::MainBeam().RangeM : Hts::DippedBeam(HeadHeightM).RangeM) * 100.0));
			}
			H->SetVisibility(bOn);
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
		// one line at every change: a night capture meant with the beam on must come after "lit 2 of 2" (31 Oct: the corridor frames were shot with the lamps off)
		UE_LOG(LogTemp, Log, TEXT("LAMPSTATE headlamps lit %d of %d, %s beam, %.0f cd, hts.Lamps.Player %d"), HeadLitCount(), Head.Num(), S.bMain ? TEXT("main") : TEXT("dipped"),
			Head.Num() > 0 && Head[0] ? Head[0]->Intensity : 0.f, LampMode());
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
