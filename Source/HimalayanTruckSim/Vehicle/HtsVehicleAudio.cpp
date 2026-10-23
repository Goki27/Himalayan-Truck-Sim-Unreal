#include "Vehicle/HtsVehicleAudio.h"

#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWave.h"
#include "Vehicle/HtsVehicleSim.h"
#include "Vehicle/HtsVehicleSpec.h"

namespace
{
	const TCHAR* AudioDir = TEXT("/Game/HimalayanTruckSim/Audio/");
	TSoftObjectPtr<USoundBase> Asset(const TCHAR* Name) { return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), AudioDir, Name, Name))); }

	/** 0 below A, 1 above B, smooth in between. */
	float Rise(float A, float B, float X) { return FMath::SmoothStep(A, B, X); }
}

UHtsVehicleAudio::UHtsVehicleAudio()
{
	PrimaryComponentTick.bCanEverTick = false;       // the pawn calls Update
	EngineIdle = Asset(TEXT("EngineIdle_Loop"));
	EngineMid = Asset(TEXT("EngineMid_Loop"));
	EngineRun = Asset(TEXT("EngineRun_Loop"));
	EngineLoad = Asset(TEXT("EngineLoad_Loop"));
	HornSound = Asset(TEXT("Horn_Truck"));
	AirPuff = Asset(TEXT("AirPuff"));
	AirRelease = Asset(TEXT("AirRelease"));
	ReverseBeeper = Asset(TEXT("ReverseBeeper_Loop"));
}

UAudioComponent* UHtsVehicleAudio::MakeVoice(const TSoftObjectPtr<USoundBase>& Sound, const TCHAR* Name, bool bLoop)
{
	USoundBase* S = Sound.IsNull() ? nullptr : Sound.LoadSynchronous();
	if (!S || !GetOwner()) return nullptr;
	if (bLoop) { if (USoundWave* W = Cast<USoundWave>(S)) W->bLooping = true; }
	UAudioComponent* C = NewObject<UAudioComponent>(GetOwner(), Name);
	C->SetSound(S);
	C->bAutoActivate = false;
	C->bAllowSpatialization = false;                 // a 2D voice: the truck is the listener
	C->SetupAttachment(GetOwner()->GetRootComponent());
	C->RegisterComponent();
	C->SetVolumeMultiplier(0.f);
	return C;
}

void UHtsVehicleAudio::Setup(const UHtsVehicleSpec& Spec)
{
	IdleRpm = Spec.IdleRpm;
	RedlineRpm = FMath::Max(Spec.RedlineRpm, Spec.IdleRpm + 100.f);
	if (bReady || !GetOwner()) return;
	Layer[0] = MakeVoice(EngineIdle, TEXT("EngineIdleVoice"), true);
	Layer[1] = MakeVoice(EngineMid, TEXT("EngineMidVoice"), true);
	Layer[2] = MakeVoice(EngineRun, TEXT("EngineRunVoice"), true);
	Layer[3] = MakeVoice(EngineLoad, TEXT("EngineLoadVoice"), true);
	HornVoice = MakeVoice(HornSound, TEXT("HornVoice"), false);
	PuffVoice = MakeVoice(AirPuff, TEXT("AirPuffVoice"), false);
	ReleaseVoice = MakeVoice(AirRelease, TEXT("AirReleaseVoice"), false);
	BeeperVoice = MakeVoice(ReverseBeeper, TEXT("BeeperVoice"), true);
	for (UAudioComponent* L : Layer) { if (L) { L->Play(); bReady = true; } }
	if (!bReady)
	{
		UE_LOG(LogTemp, Warning, TEXT("HtsVehicleAudio: no engine sounds under %s (import assets/audio/unity_set first): the truck stays silent"), AudioDir);
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: engine voices started (idle %s mid %s run %s load %s)"), Layer[0] ? TEXT("yes") : TEXT("NO"), Layer[1] ? TEXT("yes") : TEXT("NO"), Layer[2] ? TEXT("yes") : TEXT("NO"), Layer[3] ? TEXT("yes") : TEXT("NO"));
}

void UHtsVehicleAudio::Horn()
{
	if (HornVoice) { HornVoice->SetVolumeMultiplier(0.9f * MasterVolume); HornVoice->Play(); }
}

void UHtsVehicleAudio::Update(const FHtsVehicleOutput& O, float Throttle, bool bParkingBrake, float Dt, bool bCockpit)
{
	if (!bReady) return;
	const float Rn = FMath::Clamp((O.EngineRpm - IdleRpm) / (RedlineRpm - IdleRpm), 0.f, 1.f);
	if (bFirstUpdate) { RpmS = Rn; LoadS = Throttle; PrevBrake = O.BrakeApplied; bPrevParking = bParkingBrake; bFirstUpdate = false; }
	RpmS = FMath::FInterpTo(RpmS, Rn, Dt, 14.f);                                  // a gear change drops the rpm in a jump: the sound follows in a tenth of a second
	LoadS = FMath::FInterpTo(LoadS, FMath::Clamp(Throttle, 0.f, 1.f), Dt, 6.f);
	const float R = RpmS, Load = LoadS;

	// the four recordings cross-fade along the rpm; the load layer rides on top with the pedal
	LayerVolume[0] = 1.f - Rise(0.10f, 0.32f, R);
	LayerVolume[1] = Rise(0.06f, 0.30f, R) * (1.f - Rise(0.52f, 0.78f, R));
	LayerVolume[2] = Rise(0.42f, 0.78f, R);
	LayerVolume[3] = Load * Rise(0.05f, 0.35f, R) * 0.9f;
	LayerPitch[0] = 0.90f + 0.45f * R;
	LayerPitch[1] = 0.80f + 0.65f * R;
	LayerPitch[2] = 0.80f + 0.55f * R;
	LayerPitch[3] = LayerPitch[2];
	const float Level = (0.55f + 0.45f * (0.45f * Load + 0.55f * R)) * (bCockpit ? 0.8f : 1.f) * MasterVolume;
	for (int32 i = 0; i < 4; ++i)
	{
		if (!Layer[i]) continue;
		Layer[i]->SetVolumeMultiplier(LayerVolume[i] * Level);
		Layer[i]->SetPitchMultiplier(LayerPitch[i]);
		// inside the cab the sound is duller and the highs of the exhaust stay outside
		Layer[i]->SetLowPassFilterEnabled(bCockpit);
		Layer[i]->SetLowPassFilterFrequency(2400.f);
	}

	// reverse beeper
	if (BeeperVoice)
	{
		const bool bReverse = O.Gear < 0;
		BeeperVoice->SetVolumeMultiplier(bReverse ? 0.5f * MasterVolume : 0.f);
		if (bReverse && !BeeperVoice->IsPlaying()) BeeperVoice->Play();
		else if (!bReverse && BeeperVoice->IsPlaying()) BeeperVoice->Stop();
	}

	// air: the puff of the service brake after a real application, the hiss of the parking brake valve
	if (PuffVoice && PrevBrake > 0.4f && O.BrakeApplied < 0.2f && FMath::Abs(O.SpeedMs) > 0.5f) { PuffVoice->SetVolumeMultiplier(0.45f * MasterVolume); PuffVoice->Play(); }
	if (ReleaseVoice && bParkingBrake != bPrevParking) { ReleaseVoice->SetVolumeMultiplier(0.7f * MasterVolume); ReleaseVoice->Play(); }
	PrevBrake = O.BrakeApplied;
	bPrevParking = bParkingBrake;
}
