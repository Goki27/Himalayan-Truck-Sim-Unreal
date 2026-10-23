#include "Vehicle/HtsVehicleAudio.h"

#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "Sound/SoundWave.h"
#include "Vehicle/HtsVehicleSim.h"
#include "Vehicle/HtsVehicleSpec.h"

namespace
{
	const TCHAR* AudioDir = TEXT("/Game/HimalayanTruckSim/Audio/");
	const TCHAR* DropDir = TEXT("/Game/HimalayanTruckSim/Audio/ProducerDrop/");
	const TCHAR* RawDir = TEXT("/Game/HimalayanTruckSim/Audio/Raw/");
	TSoftObjectPtr<USoundBase> Asset(const TCHAR* Dir, const TCHAR* Name) { return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), Dir, Name, Name))); }

	/** 0 below A, 1 above B, smooth in between. */
	float Rise(float A, float B, float X) { return FMath::SmoothStep(A, B, X); }
}

UHtsVehicleAudio::UHtsVehicleAudio()
{
	PrimaryComponentTick.bCanEverTick = false;       // the pawn calls Update
	EngineIdle = Asset(AudioDir, TEXT("EngineIdle_Loop"));
	EngineMid = Asset(AudioDir, TEXT("EngineMid_Loop"));
	EngineRun = Asset(AudioDir, TEXT("EngineRun_Loop"));
	EngineLoad = Asset(AudioDir, TEXT("EngineLoad_Loop"));
	HornSound = Asset(AudioDir, TEXT("Horn_Truck"));
	AirPuff = Asset(AudioDir, TEXT("AirPuff"));
	AirRelease = Asset(AudioDir, TEXT("AirRelease"));
	ReverseBeeper = Asset(AudioDir, TEXT("ReverseBeeper_Loop"));
	// the producer's drop (fixed asset names of the importer; SW_PD_DieselIdle, SW_PD_TruckPassing and SW_PD_ReverseBeeper are not used here: the Unity idle layer and beeper stay, the passing truck is the traffic's)
	EngineStart = Asset(DropDir, TEXT("SW_PD_EngineStart"));
	StarterLoop = Asset(AudioDir, TEXT("Starter_PV3S_Loop"));
	EngineStall = Asset(DropDir, TEXT("SW_PD_EngineStall"));
	BrakeSqueal = Asset(DropDir, TEXT("SW_PD_BrakeSqueal"));
	ShiftClick = Asset(RawDir, TEXT("SW_gear_shift_qubodup_157451"));      // the loud clunk + hiss of the drop (SW_PD_ShiftClunkHiss) is not used any more: it was wrong on every shift
	ShiftGrind = Asset(DropDir, TEXT("SW_PD_ShiftGrind"));
	HornSoundB = Asset(DropDir, TEXT("SW_PD_HornA"));
	HornSoundC = Asset(DropDir, TEXT("SW_PD_HornB"));
}

UAudioComponent* UHtsVehicleAudio::MakeVoice(const TSoftObjectPtr<USoundBase>& Sound, const TCHAR* Name, bool bLoop)
{
	if (Sound.IsNull() || !GetOwner()) return nullptr;
	// a sound that is not imported (yet) is skipped quietly: one log line, no load error, no crash; the voice stays empty and the old sounds play on
	if (!FPackageName::DoesPackageExist(Sound.ToSoftObjectPath().GetLongPackageName()))
	{
		UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: %s not imported yet (%s), the voice stays silent"), Name, *Sound.ToSoftObjectPath().ToString());
		return nullptr;
	}
	USoundBase* S = Sound.LoadSynchronous();
	if (!S) return nullptr;
	if (USoundWave* W = Cast<USoundWave>(S)) W->bLooping = bLoop;
	UAudioComponent* C = NewObject<UAudioComponent>(GetOwner(), Name);
	C->SetSound(S);
	C->bAutoActivate = false;
	C->bAllowSpatialization = false;                 // a 2D voice: the truck is the listener
	C->SetupAttachment(GetOwner()->GetRootComponent());
	C->RegisterComponent();
	C->SetVolumeMultiplier(0.f);
	return C;
}

void UHtsVehicleAudio::PlayOnce(UAudioComponent* Voice, float Volume, float Pitch)
{
	if (!Voice) return;
	Voice->SetVolumeMultiplier(Volume * MasterVolume);
	Voice->SetPitchMultiplier(Pitch);
	Voice->Play();
}

void UHtsVehicleAudio::Setup(const UHtsVehicleSpec& Spec)
{
	IdleRpm = Spec.IdleRpm;
	RedlineRpm = FMath::Max(Spec.RedlineRpm, Spec.IdleRpm + 100.f);
	if (bReady || !GetOwner()) return;
	// the producer's drop has two naming schemes in play (SW_PD_* of the brief, SW_<file name> of the importer): the first one that exists is used
	auto UseAlt = [](TSoftObjectPtr<USoundBase>& Sound, const TCHAR* AltName)
	{
		if (FPackageName::DoesPackageExist(Sound.ToSoftObjectPath().GetLongPackageName())) return;
		const TSoftObjectPtr<USoundBase> Alt = Asset(DropDir, AltName);
		if (FPackageName::DoesPackageExist(Alt.ToSoftObjectPath().GetLongPackageName())) Sound = Alt;
	};
	UseAlt(EngineStart, TEXT("SW_freesound_community_truck_starting_83415"));
	UseAlt(EngineStall, TEXT("SW_freesound_community_oldtruckcutsoff_79844"));
	UseAlt(BrakeSqueal, TEXT("SW_freesound_community_truck_brakes_33606"));
	UseAlt(ShiftGrind, TEXT("SW_ElevenLabs_Grinding_manual_transmission_shift_harsh_metal_scrape_and_engine_stumble"));
	UseAlt(HornSoundB, TEXT("SW_audley_fergine_truck_horn_2_280800"));
	UseAlt(HornSoundC, TEXT("SW_universfield_truck_horn_153263"));
	Layer[0] = MakeVoice(EngineIdle, TEXT("EngineIdleVoice"), true);
	Layer[1] = MakeVoice(EngineMid, TEXT("EngineMidVoice"), true);
	Layer[2] = MakeVoice(EngineRun, TEXT("EngineRunVoice"), true);
	Layer[3] = MakeVoice(EngineLoad, TEXT("EngineLoadVoice"), true);
	HornVoice[0] = MakeVoice(HornSound, TEXT("HornVoice"), false);
	HornVoice[1] = MakeVoice(HornSoundB, TEXT("HornVoiceB"), false);
	HornVoice[2] = MakeVoice(HornSoundC, TEXT("HornVoiceC"), false);
	PuffVoice = MakeVoice(AirPuff, TEXT("AirPuffVoice"), false);
	ReleaseVoice = MakeVoice(AirRelease, TEXT("AirReleaseVoice"), false);
	BeeperVoice = MakeVoice(ReverseBeeper, TEXT("BeeperVoice"), true);
	StartVoice = MakeVoice(EngineStart, TEXT("EngineStartVoice"), false);
	StarterVoice = MakeVoice(StarterLoop, TEXT("StarterVoice"), true);
	StallVoice = MakeVoice(EngineStall, TEXT("EngineStallVoice"), false);
	ClickVoice = MakeVoice(ShiftClick, TEXT("ShiftClickVoice"), false);
	GrindVoice = MakeVoice(ShiftGrind, TEXT("ShiftGrindVoice"), false);
	SquealVoice = MakeVoice(BrakeSqueal, TEXT("BrakeSquealVoice"), true);
	for (UAudioComponent* L : Layer) { if (L) { L->Play(); bReady = true; } }
	if (!bReady)
	{
		UE_LOG(LogTemp, Warning, TEXT("HtsVehicleAudio: no engine sounds under %s (import assets/audio/unity_set first): the truck stays silent"), AudioDir);
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: voices started: engine idle %s mid %s run %s load %s | start %s stall %s click %s grind %s squeal %s | horns %s %s %s"),
		Layer[0] ? TEXT("yes") : TEXT("NO"), Layer[1] ? TEXT("yes") : TEXT("NO"), Layer[2] ? TEXT("yes") : TEXT("NO"), Layer[3] ? TEXT("yes") : TEXT("NO"),
		StartVoice ? TEXT("yes") : TEXT("NO"), StallVoice ? TEXT("yes") : TEXT("NO"), ClickVoice ? TEXT("yes") : TEXT("NO"), GrindVoice ? TEXT("yes") : TEXT("NO"), SquealVoice ? TEXT("yes") : TEXT("NO"),
		HornVoice[0] ? TEXT("yes") : TEXT("NO"), HornVoice[1] ? TEXT("yes") : TEXT("NO"), HornVoice[2] ? TEXT("yes") : TEXT("NO"));
}

void UHtsVehicleAudio::Horn()
{
	// the next horn that has a sound
	for (int32 i = 0; i < 3; ++i)
	{
		UAudioComponent* V = HornVoice[(HornNext + i) % 3];
		if (!V) continue;
		HornNext = (HornNext + i + 1) % 3;
		PlayOnce(V, 0.9f);
		return;
	}
}

void UHtsVehicleAudio::Fault()
{
	PlayOnce(GrindVoice, 0.55f, FMath::FRandRange(0.92f, 1.05f));
}

void UHtsVehicleAudio::SetPaused(bool bPaused)
{
	for (UAudioComponent* L : Layer) if (L) L->SetPaused(bPaused);
	for (UAudioComponent* V : { PuffVoice.Get(), ReleaseVoice.Get(), BeeperVoice.Get(), StartVoice.Get(), StarterVoice.Get(), StallVoice.Get(), ClickVoice.Get(), GrindVoice.Get(), SquealVoice.Get(), HornVoice[0].Get(), HornVoice[1].Get(), HornVoice[2].Get() })
		if (V) V->SetPaused(bPaused);
}

void UHtsVehicleAudio::Update(const FHtsVehicleOutput& O, float Throttle, bool bParkingBrake, bool bIgnition, bool bStarter, bool bAutoBox, float Dt, bool bCockpit)
{
	if (!bReady) return;
	const float Rn = FMath::Clamp((O.EngineRpm - IdleRpm) / (RedlineRpm - IdleRpm), 0.f, 1.f);
	if (bFirstUpdate)
	{
		RpmS = Rn; LoadS = Throttle; PrevBrake = O.BrakeApplied; bPrevParking = bParkingBrake; PrevGear = O.Gear;
		bPrevIgnition = false; bPrevStarter = false;
		RunFade = 0.f;
		bFirstUpdate = false;
	}
	// the rev blip of a shift (the main cue of a gear change): the note dips with an upshift and blips with a downshift, then settles
	BlipT = FMath::Max(0.f, BlipT - Dt);
	const float Blip = BlipDir * BlipAmp * FMath::Sin(PI * (1.f - BlipT / BlipLen));
	RpmS = FMath::FInterpTo(RpmS, Rn, Dt, 14.f);                                  // a gear change drops the rpm in a jump: the sound follows in a tenth of a second
	LoadS = FMath::FInterpTo(LoadS, FMath::Clamp(Throttle, 0.f, 1.f), Dt, 6.f);
	const float R = FMath::Clamp(RpmS + (BlipT > 0.f ? Blip : 0.f), 0.f, 1.f), Load = LoadS;

	// engine start: E starts the starter (the start sound, 1.5 s of cranking), then the fuel comes on, the start sound fades out and the engine layers come in; E again plays the stall sound and the engine goes out
	if (bStarter && !bPrevStarter) { PlayOnce(StarterVoice ? StarterVoice.Get() : StartVoice.Get(), 0.8f); SinceStart = 0.f; }
	if (!bStarter && bPrevStarter)
	{
		if (StarterVoice) StarterVoice->Stop(); else if (StartVoice) StartVoice->FadeOut(0.9f, 0.f);
		BlipT = BlipLen = 0.6f; BlipDir = 1.f; BlipAmp = 0.12f;                              // the engine catches: the note jumps above the idle (Unity: 1.25 x idle) and settles
	}
	if (!bIgnition && bPrevIgnition) { if (StartVoice) StartVoice->Stop(); PlayOnce(StallVoice, 0.8f); }
	bPrevStarter = bStarter;
	bPrevIgnition = bIgnition;
	SinceStart += Dt;
	const float RunTarget = bIgnition ? 1.f : 0.f;
	RunFade = FMath::FInterpConstantTo(RunFade, RunTarget, Dt, bIgnition ? 1.25f : 3.0f);

	// the four recordings cross-fade along the rpm; the load layer rides on top with the pedal
	LayerVolume[0] = 1.f - Rise(0.10f, 0.32f, R);
	LayerVolume[1] = Rise(0.06f, 0.30f, R) * (1.f - Rise(0.52f, 0.78f, R));
	LayerVolume[2] = Rise(0.42f, 0.78f, R);
	LayerVolume[3] = Load * Rise(0.05f, 0.35f, R) * 0.9f;
	LayerPitch[0] = 0.90f + 0.45f * R;
	LayerPitch[1] = 0.80f + 0.65f * R;
	LayerPitch[2] = 0.80f + 0.55f * R;
	LayerPitch[3] = LayerPitch[2];
	const float Level = (0.55f + 0.45f * (0.45f * Load + 0.55f * R)) * (bCockpit ? 0.8f : 1.f) * MasterVolume * RunFade;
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

	// brake squeal: a firm application at walking pace (the drums grab and sing), gone above jogging speed and when the truck stands
	const float Speed = FMath::Abs(O.SpeedMs);
	SquealVolume = Rise(0.45f, 0.85f, O.BrakeApplied) * Rise(0.8f, 2.5f, Speed) * (1.f - Rise(6.f, 12.f, Speed)) * 0.7f;
	if (SquealVoice)
	{
		SquealVoice->SetVolumeMultiplier(SquealVolume * MasterVolume);
		SquealVoice->SetPitchMultiplier(0.9f + 0.03f * Speed);
		if (SquealVolume > 0.02f && !SquealVoice->IsPlaying()) SquealVoice->Play();
		else if (SquealVolume <= 0.02f && SquealVoice->IsPlaying()) SquealVoice->Stop();
	}

	// gearbox: a short quiet click with a new pitch and volume every time (the driver's shift), only a soft transmission tone on an automatic shift; the engine note's dip / blip is the main cue
	if (O.Gear != PrevGear && bIgnition && PrevGear != 0 && O.Gear != 0)
	{
		const bool bManual = !bAutoBox;
		const float Moving = FMath::Clamp(0.6f + 0.04f * Speed, 0.6f, 1.f);
		PlayOnce(ClickVoice, (bManual ? 0.28f : 0.07f) * Moving * FMath::FRandRange(0.8f, 1.f), FMath::FRandRange(0.9f, 1.1f) * (bManual ? 1.f : 0.7f));
		BlipT = BlipLen = 0.30f; BlipAmp = 0.07f;
		BlipDir = O.Gear > PrevGear ? -1.f : 1.f;
	}
	PrevGear = O.Gear;

	// air: the puff of the service brake after a real application, the hiss of the parking brake valve
	if (PuffVoice && PrevBrake > 0.4f && O.BrakeApplied < 0.2f && Speed > 0.5f) PlayOnce(PuffVoice, 0.45f);
	if (ReleaseVoice && bParkingBrake != bPrevParking) PlayOnce(ReleaseVoice, 0.7f);
	PrevBrake = O.BrakeApplied;
	bPrevParking = bParkingBrake;
}
