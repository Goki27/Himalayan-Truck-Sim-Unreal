#include "Vehicle/HtsVehicleAudio.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "HtsTrafficPartVehicleActor.h"
#include "HtsTrafficSubsystem.h"
#include "HtsTrafficVehicleActor.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundWave.h"
#include "Audio/HtsMenuAudio.h"
#include "Vehicle/Core/HtsAudOffline.h"
#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudWav.h"
#include "Vehicle/Core/HtsVehGrip.h"
#include "Vehicle/HtsTruckPawn.h"
#include "Vehicle/HtsVehicleDef.h"
#include "Vehicle/HtsVehicleSim.h"
#include "Vehicle/HtsVehicleSpec.h"
#include "Vehicle/HtsVehicleSynthComponent.h"
#include "Vehicle/HtsRainVoiceComponent.h"
#include "Vehicle/HtsSfxVoiceComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/OverlapResult.h"
#include "World/HtsVillageTier.h"
#include "World/Core/HtsEnvState.h"
#include "World/HtsWorldStateSubsystem.h"

namespace
{
	const TCHAR* AudioDir = TEXT("/Game/HimalayanTruckSim/Audio/");
	const TCHAR* DropDir = TEXT("/Game/HimalayanTruckSim/Audio/ProducerDrop/");
	const TCHAR* RawDir = TEXT("/Game/HimalayanTruckSim/Audio/Raw/");
	TSoftObjectPtr<USoundBase> Asset(const TCHAR* Dir, const TCHAR* Name) { return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), Dir, Name, Name))); }

	/** Data/Audio/engine_sounds.json (Vehicle/Core/HtsAudProfiles.h); false with a warning when it is missing or refused (the caller falls back to the code profiles). */
	bool LoadEngineSounds(HtsAud::EngineSounds& Out)
	{
		const FString Path = FPaths::ProjectDir() / TEXT("Data/Audio/engine_sounds.json");
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogTemp, Warning, TEXT("HtsVehicleAudio: %s cannot be read: the code engine profiles are used"), *Path); return false; }
		const FTCHARToUTF8 Utf8(*Text);
		std::string Error;
		if (HtsAud::ParseEngineSounds(std::string_view(Utf8.Get(), Utf8.Length()), Out, Error)) return true;
		UE_LOG(LogTemp, Error, TEXT("HtsVehicleAudio: %s refused (%s): the code engine profiles are used"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		return false;
	}

	/** The recorded firings of a grain set (Data/Audio/<file>), cut once per set and kept for every truck that uses it (game thread). Null with a warning when a file is missing or refused:
	 *  that truck's engine is then all synthesised. */
	std::shared_ptr<const HtsAud::GrainSet> LoadGrainsCached(const HtsAud::GrainSetSpec& Spec)
	{
		static TMap<FString, std::shared_ptr<const HtsAud::GrainSet>> Cache;
		const FString Id = UTF8_TO_TCHAR(Spec.Id.c_str());
		if (const std::shared_ptr<const HtsAud::GrainSet>* Have = Cache.Find(Id)) return *Have;
		const double T0 = FPlatformTime::Seconds();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Audio"));
		std::shared_ptr<HtsAud::GrainSet> Set;
		std::string Why;
		if (HtsAud::LoadGrainSet(Spec, std::string(TCHAR_TO_UTF8(*Dir)), Set, Why))
		{
			UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: grain set %s: %d recordings cut in %.0f ms"), *Id, static_cast<int32>(Set->Banks.size()), 1000.0 * (FPlatformTime::Seconds() - T0));
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("HtsVehicleAudio: grain set refused (%s): the engine is synthesised"), UTF8_TO_TCHAR(Why.c_str()));
		}
		Cache.Add(Id, Set);
		return Set;
	}

	/** The Unity project's recordings (Data/Audio/unity), read once and kept for every truck (game thread). Null with a warning when the engine loops or the starter are missing. */
	std::shared_ptr<const HtsAud::UnityRecordings> LoadUnityCached()
	{
		static bool bTried = false;
		static std::shared_ptr<const HtsAud::UnityRecordings> Cache;
		if (bTried) return Cache;
		bTried = true;
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Audio/unity"));
		std::shared_ptr<HtsAud::UnityRecordings> Rec;
		std::string Why;
		const bool bOk = HtsAud::LoadUnityRecordings(std::string(TCHAR_TO_UTF8(*Dir)), Rec, Why);
		if (bOk)
		{
			const FString Missing = UTF8_TO_TCHAR(Why.c_str());
			UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: the Unity truck mix's recordings read from %s (silent: %s)"), *Dir, Missing.IsEmpty() ? TEXT("none") : *Missing);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("HtsVehicleAudio: the Unity truck mix cannot play (%s): the truck falls back to the recorded firings or the synthesiser"), UTF8_TO_TCHAR(Why.c_str()));
		}
		Cache = Rec;
		return Cache;
	}

	/** Data/Vehicles/catalogue.json: the package of each vehicle's body mesh -> its id (a traffic actor wears that body). */
	void LoadBodyMap(TMap<FString, FString>& Out)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Vehicles/catalogue.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()
			|| !Root->TryGetArrayField(TEXT("vehicles"), List))
		{
			UE_LOG(LogTemp, Warning, TEXT("HtsVehicleAudio: Data/Vehicles/catalogue.json unreadable: the traffic sounds like its kind of vehicle"));
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			FString Id, Body;
			if (V.IsValid() && V->TryGetObject(O) && (*O)->TryGetStringField(TEXT("id"), Id) && (*O)->TryGetStringField(TEXT("body"), Body)) Out.Add(Body, Id);
		}
	}

	/** The core surface of a physical material by its name (PM_HTS_<Kind> or any landscape layer material that names its kind); unknown = asphalt. */
	int32 SurfaceOfMaterialName(const FString& N)
	{
		return static_cast<int32>(HtsVeh::SurfaceOfMaterialName(TCHAR_TO_UTF8(*N)));       // the one mapper of the grip core (Core/HtsVehGrip.h): the wheels use it too
	}

	/** A traffic vehicle's kind from the length of its body: a bike under 2.6 m, a car under 6.5 m, a bus or a truck above (a bus when it is tall and long). */
	int32 KindOfActor(const AActor* A)
	{
		FVector Origin, Extent;
		A->GetActorBounds(true, Origin, Extent);
		const double Len = 2.0 * FMath::Max(Extent.X, Extent.Y) / 100.0, Height = 2.0 * Extent.Z / 100.0;
		if (Len < 2.6) return static_cast<int32>(HtsAud::TrafficKind::Bike);
		if (Len < 6.5) return static_cast<int32>(HtsAud::TrafficKind::Car);
		return static_cast<int32>(Len > 9.0 && Height > 3.0 ? HtsAud::TrafficKind::Bus : HtsAud::TrafficKind::Truck);
	}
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

UHtsVehicleAudio::~UHtsVehicleAudio() = default;

const HtsAud::AudioOut* UHtsVehicleAudio::LastOut() const { return Logic.IsValid() ? &Logic->Out() : nullptr; }

float UHtsVehicleAudio::SynthMsPerSecond() const { return EngineVoice ? EngineVoice->RenderMsPerSecond() : 0.f; }

UAudioComponent* UHtsVehicleAudio::MakeVoice(const TSoftObjectPtr<USoundBase>& Sound, const TCHAR* Name, bool bLoop)
{
	if (Sound.IsNull() || !GetOwner()) return nullptr;
	// a sound that is not imported (yet) is skipped quietly: one log line, no load error, no crash; the voice stays empty and the synthesiser plays on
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
	C->SetLowPassFilterEnabled(true);
	C->SetLowPassFilterFrequency(20000.f);
	return C;
}

void UHtsVehicleAudio::PlayOnce(UAudioComponent* Voice, float Volume, float Pitch)
{
	if (!Voice) return;
	const HtsAud::AudioOut* O = LastOut();
	Voice->SetVolumeMultiplier(Volume * MasterVolume * BusEngine * (O ? O->SampleGain : 1.f));
	Voice->SetPitchMultiplier(Pitch);
	if (O) Voice->SetLowPassFilterFrequency(O->SampleLowpassHz);
	Voice->Play();
}

void UHtsVehicleAudio::ApplyFilter(UAudioComponent* Voice, float Hz)
{
	if (Voice) Voice->SetLowPassFilterFrequency(Hz);
}

void UHtsVehicleAudio::Setup(const UHtsVehicleSpec& Spec)
{
	// the engine's character: the vehicle's profile of Data/Audio/engine_sounds.json (the Yak's old V8, the modern sixes ...); without the file the 6-cylinder heavy diesel for the big
	// trucks, the 4-cylinder for the medium ones. Idle, governor and the gears from the spec; a spec without a turbo never whistles
	const AHtsTruckPawn* Pawn = Cast<AHtsTruckPawn>(GetOwner());
	const FName VehicleId = Pawn && Pawn->LoadedDef ? Pawn->LoadedDef->VehicleId : FName(TEXT("heavy_yak"));
	TrafficSeen.Reset(); Traffic.Reset(); BodyToVehicle.Reset();             // the traffic's profile pointers point into Sounds: forget them before it is read again
	Sounds = HtsAud::EngineSounds();
	const bool bSounds = LoadEngineSounds(Sounds);
	if (bSounds) LoadBodyMap(BodyToVehicle);
	const HtsAud::EngineProfile* FromData = bSounds ? Sounds.ForVehicle(TCHAR_TO_UTF8(*VehicleId.ToString())) : nullptr;
	HtsAud::EngineProfile P = FromData ? *FromData : (Spec.Horsepower >= 220.f ? HtsAud::MakeHeavy6() : HtsAud::MakeMedium4());
	ProfileName = FromData ? UTF8_TO_TCHAR(Sounds.ProfileIds[FromData - Sounds.Profiles.data()].c_str()) : (Spec.Horsepower >= 220.f ? TEXT("code heavy6") : TEXT("code medium4"));
	{
		// the rpm band, the gears and the turbo are the spec's (the physics session's numbers): the same rule as the tests (HtsAud::ApplySpec)
		HtsAud::VehicleSpecNumbers Numbers;
		Numbers.IdleRpm = Spec.IdleRpm; Numbers.RedlineRpm = Spec.RedlineRpm; Numbers.TurboLagS = Spec.TurboLag; Numbers.bTurbo = Spec.bTurbo;
		for (float R : Spec.GearRatios) Numbers.GearRatios.push_back(R);
		P = HtsAud::ApplySpec(P, Numbers);
		// the gearing and the torque: the engine's load from the drive force (HtsAud::TractiveLoad)
		Numbers.FinalDrive = Spec.FinalDrive; Numbers.TransferHigh = Spec.TransferHigh; Numbers.TransferLow = Spec.TransferLow;
		Numbers.PeakTorqueNm = Spec.PeakTorqueNm; Numbers.PeakTorqueRpm = Spec.PeakTorqueRpm; Numbers.DrivetrainEfficiency = Spec.DrivetrainEfficiency;
		for (const FHtsAxle& A : Spec.Axles) if (A.bDriven) { Numbers.TyreRadiusM = A.TyreRadius; break; }      // the sim's drive radius: the first driven axle's
		SpecNumbers = Numbers;
	}
	GearRatios = Spec.GearRatios;
	KerbTonnes = Spec.KerbTonnes; MaxCargoTonnes = FMath::Max(0.1f, Spec.MaxCargoTonnes); AirMaxBar = Spec.AirMaxBar;
	Logic = MakeUnique<HtsAud::VehicleAudioLogic>(P);
	// the sound of the truck, in this order (EngineStyle, hts.audio.style): the Unity project's mix with its own recordings (Data/Audio/unity, Vehicle/Core/HtsAudUnity.h, the producer's
	// bar); else the profile's recorded firings (engine_sounds.json "grain_sets", HtsAudGrain.h); else the synthesiser's own engine with the pitched loops
	VoiceProfile = P;
	GrainSet.reset();
	if (FromData)
		if (const HtsAud::GrainSetSpec* G = Sounds.GrainsOf(TCHAR_TO_UTF8(*ProfileName))) GrainSet = LoadGrainsCached(*G);
	UnitySet = LoadUnityCached();
	ApplyStyle();                                                                 // a second Setup (another spec) reconfigures the running voice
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
	for (UAudioComponent* L : Layer) if (L) L->Play();

	// the synthesised engine and everything around it: one 2D synth voice on the truck
	EngineVoice = NewObject<UHtsVehicleSynthComponent>(GetOwner(), TEXT("EngineSynthVoice"));
	EngineVoice->bAllowSpatialization = false;
	EngineVoice->SetupAttachment(GetOwner()->GetRootComponent());
	ApplyStyle();
	EngineVoice->RegisterComponent();
	EngineVoice->Start();
	// the recorded rain and storm (Data/AudioWeather, Vehicle/Core/HtsAudRain.h): its own 2D voice on the world bus; without the files the synthesiser keeps the rain and the thunder
	if (RainVoice) { RainVoice->DestroyComponent(); RainVoice = nullptr; }
	Rain.Reset();
	RainSet = UHtsRainVoiceComponent::LoadBankCached();
	if (RainSet)
	{
		Rain = MakeUnique<HtsAud::RainLogic>(RainSet, 0x2610u);
		RainVoice = NewObject<UHtsRainVoiceComponent>(GetOwner(), TEXT("RainVoice"));
		RainVoice->SetBank(RainSet);
		RainVoice->SetupAttachment(GetOwner()->GetRootComponent());
		RainVoice->RegisterComponent();
		RainVoice->Start();
	}
	// the generated sound beds (Data/AudioSfx, Vehicle/Core/HtsAudSfx.h): wind, tyres, squeal, cab, wildlife, village
	if (SfxVoice) { SfxVoice->DestroyComponent(); SfxVoice = nullptr; }
	if (std::shared_ptr<const HtsAud::SfxBank> Sfx = UHtsSfxVoiceComponent::LoadBankCached())
	{
		SfxVoice = NewObject<UHtsSfxVoiceComponent>(GetOwner(), TEXT("SfxVoice"));
		SfxVoice->SetBank(Sfx);
		SfxVoice->SetupAttachment(GetOwner()->GetRootComponent());
		SfxVoice->RegisterComponent();
		SfxVoice->Start();
	}
	bReady = true;
#if !UE_BUILD_SHIPPING
	{
		// a recorded editor run cannot type console commands: "audio_stats": true in the drive arguments logs LogStats every 10 s
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
			Root->TryGetBoolField(TEXT("audio_stats"), bStatsLog);
		const TArray<TSharedPtr<FJsonValue>>* RainRows = nullptr;
		RainSchedule.Reset();
		if (Root.IsValid() && Root->TryGetArrayField(TEXT("rain_schedule"), RainRows))
			for (const TSharedPtr<FJsonValue>& Row : *RainRows)
				if (Row->AsArray().Num() >= 2) RainSchedule.Add(FVector2D(Row->AsArray()[0]->AsNumber(), Row->AsArray()[1]->AsNumber()));
		if (RainSchedule.Num()) UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: rain_schedule with %d steps (the world's rain overridden)"), RainSchedule.Num());
		if (bStatsLog) UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: audio_stats on, a stats line every 10 s"));
	}
#endif

	// the weather's lightning: the thunder follows (the logic delays it by the distance)
	if (UWorld* W = GetWorld())
		if (UHtsWorldStateSubsystem* Env = W->GetSubsystem<UHtsWorldStateSubsystem>())
			EnvEventHandle = Env->OnEvent.AddUObject(this, &UHtsVehicleAudio::OnEnvEvent);

	UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: voices started: synth engine %s (profile %s: %d cyl, %s, idle %.0f, governor %.0f, top gear %d, body %s) | loops idle %s mid %s run %s load %s | start %s stall %s click %s grind %s squeal %s | horns %s %s %s | traffic voices %d"),
		EngineVoice ? TEXT("yes") : TEXT("NO"), *ProfileName, P.Cylinders, P.bTurbo ? TEXT("turbo") : TEXT("no turbo"), P.IdleRpm, P.GovernorRpm, P.TopGear, Logic->bUnityStyle ? TEXT("the Unity mix") : (bGrainEngine ? TEXT("recorded firings") : TEXT("synthesised")),
		Layer[0] ? TEXT("yes") : TEXT("NO"), Layer[1] ? TEXT("yes") : TEXT("NO"), Layer[2] ? TEXT("yes") : TEXT("NO"), Layer[3] ? TEXT("yes") : TEXT("NO"),
		StartVoice ? TEXT("yes") : TEXT("NO"), StallVoice ? TEXT("yes") : TEXT("NO"), ClickVoice ? TEXT("yes") : TEXT("NO"), GrindVoice ? TEXT("yes") : TEXT("NO"), SquealVoice ? TEXT("yes") : TEXT("NO"),
		HornVoice[0] ? TEXT("yes") : TEXT("NO"), HornVoice[1] ? TEXT("yes") : TEXT("NO"), HornVoice[2] ? TEXT("yes") : TEXT("NO"), TrafficVoices);
}

void UHtsVehicleAudio::ApplyStyle()
{
	if (!Logic) return;
	const bool bUnity = EngineStyle == 0 && UnitySet != nullptr;
	bGrainEngine = !bUnity && EngineStyle != 2 && GrainSet != nullptr;
	Logic->bUnityStyle = bUnity;
	RecordedMix = (bUnity || bGrainEngine) ? 0.f : 0.35f;                  // the pitched loops only under the synthesiser's own engine
	if (EngineVoice) EngineVoice->Configure(VoiceProfile, false, bGrainEngine ? GrainSet : nullptr, bUnity ? UnitySet : nullptr);
}

void UHtsVehicleAudio::SetEngineStyle(int32 Style)
{
	EngineStyle = FMath::Clamp(Style, 0, 2);
	ApplyStyle();
	UE_LOG(LogTemp, Log, TEXT("HtsVehicleAudio: the truck's sound is %s"), Logic && Logic->bUnityStyle ? TEXT("the Unity mix") : (bGrainEngine ? TEXT("the recorded firings") : TEXT("the synthesiser")));
}

void UHtsVehicleAudio::Horn()
{
	// the Unity mix plays its own air horn
	if (Logic && Logic->bUnityStyle) { Logic->Horn(); return; }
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
	// the clash is an event cue (set over the engine bed); the sim's GrindCount of the same refusal plays it once
	if (Logic) Logic->Grind();
}

void UHtsVehicleAudio::LogCues(const HtsAud::SynthParams& Sp)
{
	// CUE <name> t=<s> level=<dB over the bed> bed=<dB> view: what the main chat's Play reads for the producer (the level the bus aims at, the bed it measured on the audio thread)
	const HtsAud::CueParams& C = Sp.Cues;
	if (!bCueSeen) { bCueSeen = true; for (int32 K = 0; K < HtsAud::CueKinds; ++K) CueSeen[K] = C.Count[K]; }
#if !UE_BUILD_SHIPPING
	const double T = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const float BedDb = EngineVoice ? EngineVoice->CueBedDb() : -200.f;
	const TCHAR* View = Sp.Interior >= 0.5f ? TEXT("cab") : TEXT("outside");
	for (int32 K = 0; K < HtsAud::CueKinds; ++K)
	{
		if (C.Count[K] == CueSeen[K]) continue;
		const HtsAud::CueKind Kind = static_cast<HtsAud::CueKind>(K);
		const bool bRec = Kind == HtsAud::CueKind::Release || Kind == HtsAud::CueKind::Horn || Kind == HtsAud::CueKind::Puff;
		const float Db = HtsAud::CueTargetDb(Kind) + (FMath::IsFinite(C.TrimDb[K]) ? C.TrimDb[K] : 0.f);
		UE_LOG(LogTemp, Log, TEXT("CUE %s t=%.2f level=%+.1f dB over the bed (bed %.1f dB, %s)%s"), UTF8_TO_TCHAR(HtsAud::CueName(Kind)), T, Db, BedDb, View,
			bRec && !C.bRecorded ? TEXT(" [sample voice: not the Unity style]") : TEXT(""));
	}
	const bool bCrank = C.Starter > 0.5f;
	if (bCrank && !bStarterLogged)
		UE_LOG(LogTemp, Log, TEXT("CUE starter t=%.2f level=%+.1f dB over the idle floor (bed %.1f dB, %s)%s"), T, 7.f, BedDb, View, C.bRecorded ? TEXT("") : TEXT(" [sample voice]"));
	bStarterLogged = bCrank;
#endif
	for (int32 K = 0; K < HtsAud::CueKinds; ++K) CueSeen[K] = C.Count[K];
}

void UHtsVehicleAudio::SetPaused(bool bInPaused)
{
	bPaused = bInPaused;
	for (UAudioComponent* L : Layer) if (L) L->SetPaused(bPaused);
	for (UAudioComponent* V : { PuffVoice.Get(), ReleaseVoice.Get(), BeeperVoice.Get(), StartVoice.Get(), StarterVoice.Get(), StallVoice.Get(), ClickVoice.Get(), GrindVoice.Get(), SquealVoice.Get(), HornVoice[0].Get(), HornVoice[1].Get(), HornVoice[2].Get() })
		if (V) V->SetPaused(bPaused);
	if (EngineVoice) EngineVoice->SetVolumeMultiplier(bPaused ? 0.f : 1.f);
	for (UHtsVehicleSynthComponent* T : TrafficVoice) if (T) T->SetVolumeMultiplier(bPaused ? 0.f : 1.f);
	if (RainVoice) RainVoice->SetVolumeMultiplier(bPaused ? 0.f : 1.f);
	if (SfxVoice) SfxVoice->SetVolumeMultiplier(bPaused ? 0.f : 1.f);
}

void UHtsVehicleAudio::SetWeather(float RainMmH, float Wetness, float Puddle, float SnowCover, float WindMs, bool bCovered)
{
	In.RainMmH = RainMmH; In.Wetness = Wetness; In.Puddle = Puddle; In.SnowCover = SnowCover; In.WindMs = WindMs; In.bCovered = bCovered;
	WeatherPushAge = 0.f;
}

void UHtsVehicleAudio::SetWeatherSample(const HtsEnv::Sample& S, bool bCovered)
{
	SetWeather(static_cast<float>(S.RainMmH), static_cast<float>(S.Wetness), static_cast<float>(S.Puddle), static_cast<float>(S.SnowCover01), static_cast<float>(S.WindSpeedMs), bCovered);
}

namespace
{
	TAutoConsoleVariable<int32> CVarHtsRainWipers(TEXT("hts.audio.wipers"), 1, TEXT("Wipers of the recorded rain: 0 off, 1 auto (a rain sensor: intermittent / low / high by the WMO rain classes), 2 intermittent, 3 low, 4 high."));
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarHtsSfxReplace(TEXT("hts.audio.sfxreplace"), 1, TEXT("1: the generated sound beds replace the synthesiser's tyre, skid, wind and squeal noise (0: both play, to compare)."));
	TAutoConsoleVariable<int32> CVarHtsRainLog(TEXT("hts.audio.rainlog"), 0, TEXT("1: a RAIN line every 2 s and a RAINSHOT line per one-shot (wipers, splash, pass-by, thunder) in the log."));
#endif

	/** A tree's mesh by its name (the forest of the world generator and the producer's trees: SM_Trees60_*, CO_Pine_*, CO_Deodar_*, CO_Hemlock_* ...). */
	bool HtsRainIsTreeMesh(const FString& N)
	{
		for (const TCHAR* K : { TEXT("Tree"), TEXT("Pine"), TEXT("Deodar"), TEXT("Hemlock"), TEXT("Cedar"), TEXT("Oak"), TEXT("Rhodo"), TEXT("Spruce"), TEXT("Banj"), TEXT("Chir") })
			if (N.Contains(K)) return true;
		return false;
	}
}

void UHtsVehicleAudio::Thunder(float DistanceM)
{
	if (Rain) Rain->Thunder(DistanceM);                 // the recordings replace the synthesised thunder (the logic delays it by c(T))
	else if (Logic) Logic->Thunder(DistanceM);
}

void UHtsVehicleAudio::OnEnvEvent(const HtsEnv::Event& E)
{
	if (E.What != HtsEnv::Event::Kind::Lightning) return;
	if (!Rain) { Thunder(static_cast<float>(E.Value)); return; }
	// its direction against the camera (game axes: yaw 0 = +X, 90 = +Y = to the right)
	double Yaw = GetOwner() ? GetOwner()->GetActorRotation().Yaw : 0.0;
	if (APlayerCameraManager* Cam = GetWorld() ? UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0) : nullptr) Yaw = Cam->GetCameraRotation().Yaw;
	Rain->Thunder(E.Value, E.Azimuth - Yaw);
#if !UE_BUILD_SHIPPING
	if (CVarHtsRainLog.GetValueOnGameThread() > 0 || bStatsLog)
		UE_LOG(LogTemp, Log, TEXT("RAINFLASH t=%.2f distance=%.0f m azimuth=%.0f (%.0f against the camera) temperature=%.1f C: the thunder is due in %.2f s (%.1f m/s)"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0,
			E.Value, E.Azimuth, FMath::UnwindDegrees(E.Azimuth - Yaw), RainTempC, E.Value / HtsAud::RainPhys::SoundSpeedMs(RainTempC), HtsAud::RainPhys::SoundSpeedMs(RainTempC));
#endif
}

void UHtsVehicleAudio::SetWheelSurface(int32 Wheel, int32 Surface)
{
	if (Wheel < 0 || Wheel >= HtsAud::MaxWheels) return;
	if (WheelSurface.Num() <= Wheel) WheelSurface.Init(-1, HtsAud::MaxWheels);
	WheelSurface[Wheel] = Surface;
}

void UHtsVehicleAudio::PullWeather(float Dt)
{
	// the sky-weather session may push its numbers (SetWeather); else the world state at the truck, four times a second
	WeatherPushAge += Dt;
	WeatherPullT -= Dt;
	if (WeatherPushAge < 2.f || WeatherPullT > 0.f || !GetOwner()) return;
	WeatherPullT = 0.25f;
	if (UWorld* W = GetWorld())
		if (UHtsWorldStateSubsystem* Env = W->GetSubsystem<UHtsWorldStateSubsystem>())
		{
			const HtsEnv::Sample S = Env->SampleAt(GetOwner()->GetActorLocation());
			In.RainMmH = S.RainMmH; In.Wetness = S.Wetness; In.Puddle = S.Puddle; In.SnowCover = S.SnowCover01; In.WindMs = S.WindSpeedMs;
			RainTempC = static_cast<float>(S.TempC);
			Darkness01 = static_cast<float>(S.Darkness01);
		}
}

void UHtsVehicleAudio::ProbeSurface(float Dt)
{
	// one trace under the middle of the truck five times a second: the physical material names the surface (the physics core reports none yet)
	ProbeT -= Dt;
	if (ProbeT > 0.f || !GetOwner() || !GetWorld()) return;
	ProbeT = 0.2f;
	const FVector From = GetOwner()->GetActorLocation() + FVector(0, 0, 100);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsAudioSurface), false, GetOwner());
	Q.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	ProbedSurface = 0;
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 400), ECC_Visibility, Q) && Hit.PhysMaterial.IsValid())
		ProbedSurface = SurfaceOfMaterialName(Hit.PhysMaterial->GetName());
}

void UHtsVehicleAudio::Update(const FHtsVehicleOutput& O, float Throttle, bool bParkingBrake, bool bIgnition, bool bStarter, bool bAutoBox, float Dt, bool bCockpit)
{
	if (!bReady || !Logic || bPaused) return;
	HtsReadBusVolumes(GetWorld(), BusEngine, BusWorld);   // the settings screen's engine and world sliders
	const uint64 C0 = FPlatformTime::Cycles64();
	PullWeather(Dt);
	ProbeSurface(Dt);

	// ---------------------------------------------------------------- what the truck does, for the logic
	In.Rpm = O.EngineRpm;
	In.Throttle = Throttle * O.TractionControl;
	In.EngineLoad = HtsAud::TractiveLoad(SpecNumbers, O.DriveN, O.Gear, O.bLowRange, O.EngineRpm);      // what the engine gives, not the pedal (a climb labours)
	In.GradePct = O.GradePct;
	In.SpeedMs = O.SpeedMs;
	In.Gear = O.Gear;
	In.GearRatio = O.Gear >= 1 && O.Gear <= GearRatios.Num() ? GearRatios[O.Gear - 1] : 0.f;
	In.bLowRange = bLowRange;
	In.bShifting = O.bShifting;
	In.bAutoBox = bAutoBox;
	In.bIgnition = bIgnition;
	In.bStarter = bStarter;
	In.bEngineBrake = O.bEngineBrake;
	In.RetarderLevel = RetarderLevel;
	In.Brake = O.BrakeApplied;
	In.bParkingBrake = bParkingBrake;
	In.BrakeTempC = O.BrakeTempMax;
	In.AirMaxBar = AirMaxBar;
	In.AirBar = O.AirBar > 0.f ? O.AirBar : AirMaxBar;          // a model without an air tank: always full
	In.ClutchSlipRpm = O.ClutchSlipRpm;
	In.StallCount = O.StallCount;
	In.GrindCount = O.GrindCount;
	In.AccelZ = O.AccelLocal.Z;
	In.RollRate = O.AngVelLocal.X;
	In.PitchRate = O.AngVelLocal.Y;
	In.CargoFraction = FMath::Clamp((O.MassKg / 1000.f - KerbTonnes) / MaxCargoTonnes, 0.f, 1.f);
	In.NumWheels = FMath::Min(O.Wheels.Num(), HtsAud::MaxWheels);
	for (int32 i = 0; i < In.NumWheels; ++i)
	{
		const FHtsWheelOutput& W = O.Wheels[i];
		HtsAud::WheelIn& Wi = In.Wheels[i];
		Wi.bContact = W.bContact; Wi.SlipAngle = W.SlipAngle; Wi.bLocked = W.bLocked; Wi.bSpinning = W.bSpinning; Wi.Compression = W.Compression;
		const int32 Surf = (WheelSurface.IsValidIndex(i) && WheelSurface[i] >= 0) ? WheelSurface[i] : ProbedSurface;
		Wi.Sound = HtsAud::TyreSoundOfSurface(Surf);
	}
	const AHtsTruckPawn* Pawn = Cast<AHtsTruckPawn>(GetOwner());
	In.View = Pawn ? Pawn->GetViewIndex() : (bCockpit ? 1 : 2);
	if (Pawn) { In.Indicator = Pawn->GetSignals().Indicator; In.bHazards = Pawn->GetSignals().bHazards; In.ClutchPedal = Pawn->GetClutchPedal(); }

	Logic->MasterVolume = 1.0;                                    // the master goes on the voices' volume
	Logic->TurboVolume = TurboVolume;
	Logic->SynthMix = SynthMix;
	Logic->RecordedMix = RecordedMix;
	const double RainMmH = In.RainMmH;
	if (Rain) In.RainMmH = 0.0;                                  // the recorded rain plays instead of the synthesiser's
	const HtsAud::AudioOut& A = Logic->Update(In, Dt);
	In.RainMmH = RainMmH;
	const HtsAud::AudioEvents& E = A.Events;

	// ---------------------------------------------------------------- the synthesiser
	if (EngineVoice)
	{
		HtsAud::SynthParams Sp = A.Synth;
		if (SfxVoice && CVarHtsSfxReplace.GetValueOnGameThread() > 0)   // the generated beds stand in for the synthesiser's own tyre, skid, wind and squeal noise (else both would play)
		{
			for (float& T : Sp.Tyre) T = 0.f;
			Sp.Skid = 0.f; Sp.Wind = 0.f; Sp.Squeal = 0.f;
		}
		Sp.Master = A.Synth.Master * MasterVolume * BusEngine;
		EngineVoice->PushParams(Sp);
	}
	LogCues(A.Synth);
#if !UE_BUILD_SHIPPING
	if (E.Shift && A.Synth.Unity.bOn)      // the Unity mix's gear change is its voice's recording (Unity's level against the engine), not a bus cue
		UE_LOG(LogTemp, Log, TEXT("CUE shift_unity t=%.2f gain=%.2f x the Unity engine scale (into gear %d, Unity's level against the engine, %s)"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0,
			A.Synth.Unity.ShiftGain, In.Gear, A.Synth.Interior >= 0.5f ? TEXT("cab") : TEXT("outside"));
#endif

	// ---------------------------------------------------------------- the recordings (the Unity mix plays its own inside the synth voice: these then stay silent)
	const bool bUnityMix = Logic->bUnityStyle;
	const float Vol = bUnityMix ? 0.f : MasterVolume * BusEngine * A.SampleGain;
	const bool bFilter = FMath::Abs(A.SampleLowpassHz - LastSampleLowpass) > 0.02f * LastSampleLowpass;
	for (int32 i = 0; i < 4; ++i)
	{
		LayerVolume[i] = A.LoopGain[i];
		LayerPitch[i] = A.LoopPitch[i];
		if (!Layer[i]) continue;
		Layer[i]->SetVolumeMultiplier(A.LoopGain[i] * Vol);
		Layer[i]->SetPitchMultiplier(A.LoopPitch[i]);
		if (bFilter) ApplyFilter(Layer[i], A.SampleLowpassHz);
	}
	if (StarterVoice)
	{
		if (E.StarterOn && !bUnityMix) PlayOnce(StarterVoice, A.StarterLoopGain);
		StarterVoice->SetVolumeMultiplier(A.StarterLoopGain * Vol);
		if ((A.StarterLoopGain < 0.01f || bUnityMix) && StarterVoice->IsPlaying()) StarterVoice->Stop();
	}
	else if (E.StarterOn && !bUnityMix) PlayOnce(StartVoice, 0.8f);                // no starter loop: the producer's start recording (crank and catch)
	if (!bUnityMix)
	{
		if (E.Stall) { if (StartVoice) StartVoice->Stop(); if (!bGrainEngine) PlayOnce(StallVoice, 0.5f); }
		if (E.BrakePuff) PlayOnce(PuffVoice, static_cast<float>(E.PuffGain) * 0.6f, FMath::FRandRange(0.94f, 1.06f));
		if (E.ParkingOn) PlayOnce(ReleaseVoice, 0.6f);
		if (E.ParkingOff) PlayOnce(ReleaseVoice, 0.3f, 1.15f);
	}
	if (BeeperVoice)
	{
		BeeperVoice->SetVolumeMultiplier(A.BeeperGain * Vol);
		if (A.BeeperGain > 0.01f && !BeeperVoice->IsPlaying()) BeeperVoice->Play();
		else if (A.BeeperGain <= 0.01f && BeeperVoice->IsPlaying()) BeeperVoice->Stop();
	}
	SquealVolume = A.SquealGain;
	if (SquealVoice)
	{
		SquealVoice->SetVolumeMultiplier(A.SquealGain * Vol);
		SquealVoice->SetPitchMultiplier(A.SquealPitch);
		if (A.SquealGain > 0.02f && !SquealVoice->IsPlaying()) SquealVoice->Play();
		else if (A.SquealGain <= 0.02f && SquealVoice->IsPlaying()) SquealVoice->Stop();
	}
	if (bFilter)
	{
		for (UAudioComponent* V : { PuffVoice.Get(), ReleaseVoice.Get(), BeeperVoice.Get(), StartVoice.Get(), StarterVoice.Get(), StallVoice.Get(), ClickVoice.Get(), GrindVoice.Get(), SquealVoice.Get(), HornVoice[0].Get(), HornVoice[1].Get(), HornVoice[2].Get() })
			ApplyFilter(V, A.SampleLowpassHz);
		LastSampleLowpass = A.SampleLowpassHz;
	}

	UpdateTraffic(Dt);
	UpdateRain(A, Dt);
	UpdateSfx(A);
	LastUpdateMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - C0));
#if !UE_BUILD_SHIPPING
	StatsT += Dt;
	if (bStatsLog && StatsT >= 10.f) { StatsT = 0.f; LogStats(); }
#endif
}

void UHtsVehicleAudio::UpdateTraffic(float Dt)
{
	// the traffic's engines on a few shared voices: the tier-A actors near the camera, gathered ten times a second, ranked by the pool (HtsAudTraffic.h)
	UWorld* W = GetWorld();
	if (TrafficVoices <= 0 || !W || !GetOwner()) return;
	UHtsTrafficSubsystem* Sub = W->GetSubsystem<UHtsTrafficSubsystem>();
	if (!Sub) return;
	if (!Traffic.IsValid() || static_cast<int32>(Traffic->Voices().size()) != TrafficVoices)
	{
		for (UHtsVehicleSynthComponent* V : TrafficVoice) if (V) V->DestroyComponent();
		TrafficVoice.Reset();
		Traffic = MakeUnique<HtsAud::TrafficVoicePool>(TrafficVoices, 180.0);
		TrafficSlotCar.Init(-1, TrafficVoices);
		for (int32 i = 0; i < TrafficVoices; ++i)
		{
			UHtsVehicleSynthComponent* V = NewObject<UHtsVehicleSynthComponent>(GetOwner(), *FString::Printf(TEXT("TrafficEngineVoice%d"), i));
			V->bAllowSpatialization = true;                           // panned by the engine; the level, the air and the doppler are the pool's
			V->bOverrideAttenuation = true;
			V->AttenuationOverrides.bAttenuate = false;
			V->AttenuationOverrides.bSpatialize = true;
			V->SetUsingAbsoluteLocation(true);
			V->Configure(HtsAud::TrafficProfile(HtsAud::TrafficKind::Car), true);
			V->RegisterComponent();
			TrafficVoice.Add(V);
		}
	}
	FVector ListenerPos = GetOwner()->GetActorLocation();
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(W, 0)) ListenerPos = Cam->GetCameraLocation();
	const FVector ListenerVel = GetOwner()->GetVelocity();
	const double Now = W->GetTimeSeconds();

	TrafficGatherT -= Dt;
	if (TrafficGatherT <= 0.f)
	{
		TrafficGatherT = 0.1f;
		std::vector<HtsAud::TrafficCar> Cars;
		TSet<int32> Seen;
		// a traffic model is known by its body mesh (catalogue "body"): its own engine sound; an unknown one (the old pack actors) sounds like its kind
		auto ProfileOf = [&](const AActor* A) -> const HtsAud::EngineProfile*
		{
			const AHtsTrafficPartVehicleActor* Part = Cast<AHtsTrafficPartVehicleActor>(A);
			const UStaticMesh* Mesh = Part && Part->Body ? Part->Body->GetStaticMesh() : nullptr;
			const FString* Id = Mesh ? BodyToVehicle.Find(Mesh->GetPackage()->GetName()) : nullptr;
			return Id ? Sounds.ForVehicle(TCHAR_TO_UTF8(**Id)) : nullptr;
		};
		auto Gather = [&](AActor* A)
		{
			const int32 Id = Sub->VehicleIdOf(A);
			if (Id == INDEX_NONE) return;
			const FVector Pos = A->GetActorLocation();
			if (FVector::DistSquared(Pos, ListenerPos) > FMath::Square(200.0 * 100.0)) return;
			FTrafficSeen& S = TrafficSeen.FindOrAdd(Id);
			if (S.Time > 0.0 && Now > S.Time) S.Vel = (Pos - S.Pos) / (Now - S.Time);
			else { S.Kind = KindOfActor(A); S.Profile = ProfileOf(A); }
			S.Pos = Pos; S.Time = Now;
			Seen.Add(Id);
			HtsAud::TrafficCar C;
			C.Id = Id;
			C.Pos[0] = Pos.X / 100.0; C.Pos[1] = Pos.Y / 100.0; C.Pos[2] = Pos.Z / 100.0;
			C.Vel[0] = S.Vel.X / 100.0; C.Vel[1] = S.Vel.Y / 100.0; C.Vel[2] = S.Vel.Z / 100.0;
			C.Kind = static_cast<HtsAud::TrafficKind>(S.Kind);
			C.Throttle = -1.0;                                            // the pool reads the load from the acceleration
			C.Profile = S.Profile;
			Cars.push_back(C);
		};
		for (TActorIterator<AHtsTrafficPartVehicleActor> It(W); It; ++It) Gather(*It);
		for (TActorIterator<AHtsTrafficVehicleActor> It(W); It; ++It) Gather(*It);
		for (auto It = TrafficSeen.CreateIterator(); It; ++It) if (!Seen.Contains(It.Key())) It.RemoveCurrent();
		HtsAud::TrafficListener L;
		L.Pos[0] = ListenerPos.X / 100.0; L.Pos[1] = ListenerPos.Y / 100.0; L.Pos[2] = ListenerPos.Z / 100.0;
		L.Vel[0] = ListenerVel.X / 100.0; L.Vel[1] = ListenerVel.Y / 100.0; L.Vel[2] = ListenerVel.Z / 100.0;
		Traffic->Update(Cars, L, 0.1);
	}

	// every frame: each voice at its car's place (moved on by its speed between the gathers), the pool's params with the doppler on the rpm
	const std::vector<HtsAud::TrafficVoice>& Voices = Traffic->Voices();
	for (int32 i = 0; i < TrafficVoice.Num() && i < static_cast<int32>(Voices.size()); ++i)
	{
		UHtsVehicleSynthComponent* V = TrafficVoice[i];
		const HtsAud::TrafficVoice& Tv = Voices[static_cast<size_t>(i)];
		if (!V) continue;
		if (Tv.CarId < 0)
		{
			if (TrafficSlotCar[i] >= 0) { V->Stop(); TrafficSlotCar[i] = -1; }
			continue;
		}
		if (Tv.CarId != TrafficSlotCar[i])
		{
			V->Configure(Tv.Profile, true);
			if (!V->IsActive()) V->Start();
			TrafficSlotCar[i] = Tv.CarId;
		}
		const FTrafficSeen* S = TrafficSeen.Find(static_cast<int32>(Tv.CarId));
		if (S) V->SetWorldLocation(S->Pos + S->Vel * (Now - S->Time));
		HtsAud::SynthParams Q = Tv.Params;
		Q.Rpm *= Tv.Pitch; Q.TyreHz *= Tv.Pitch;
		Q.Master = MasterVolume * BusWorld;
		V->PushParams(Q);
	}
}

void UHtsVehicleAudio::ProbeRainPlace(float Dt)
{
	// once a second: tree and house instances within 40 m and how near running water is. The forest's instances have no collision (a million physics bodies would be too many,
	// HtsTreeAssetsCommand), so they are counted from the instanced meshes themselves; the meshes and the rivers are gathered again every 20 s as World Partition streams them
	RainProbeT -= Dt;
	RainRiversT -= Dt;
	UWorld* W = GetWorld();
	if (RainProbeT > 0.f || !W || !GetOwner()) return;
	RainProbeT = 1.f;
	const FVector C = GetOwner()->GetActorLocation();
	if (RainRiversT <= 0.f)
	{
		RainRiversT = 20.f;
		const double T0 = FPlatformTime::Seconds();
		RainRivers.Reset();
		RainIsms.Reset();
		int32 NumIsm = 0, NumEmpty = 0, NumTree = 0, NumHouse = 0;
		TMap<FString, int32> Unmatched;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			// the Water plugin's rivers (class WaterBodyRiver, known by name: no module dependency)
			if (It->GetClass()->GetName().Contains(TEXT("WaterBodyRiver")))
				if (USplineComponent* Sp = It->FindComponentByClass<USplineComponent>()) RainRivers.Add(FRainRiver{ Sp, It->GetComponentsBoundingBox(true) });
			TInlineComponentArray<UInstancedStaticMeshComponent*> Isms(*It);
			for (UInstancedStaticMeshComponent* I : Isms)
			{
				if (!I) continue;
				++NumIsm;
				if (I->GetInstanceCount() == 0) { ++NumEmpty; continue; }
				const bool bHouse = I->IsA<UHtsVillageTierHISM>();
				const bool bTree = !bHouse && I->GetStaticMesh() && HtsRainIsTreeMesh(I->GetStaticMesh()->GetName());
				if (bHouse || bTree) { RainIsms.Add(FRainIsm{ I, I->Bounds.GetBox(), bHouse }); ++(bHouse ? NumHouse : NumTree); }
				else if (I->GetStaticMesh() && Unmatched.Num() < 8) Unmatched.FindOrAdd(I->GetStaticMesh()->GetName())++;
			}
		}
		RainCacheMs = static_cast<float>((FPlatformTime::Seconds() - T0) * 1000.0);
#if !UE_BUILD_SHIPPING
		if (CVarHtsRainLog.GetValueOnGameThread() > 0 || bStatsLog)
		{
			FString Names;
			for (const TPair<FString, int32>& U : Unmatched) Names += FString::Printf(TEXT(" %s"), *U.Key);
			UE_LOG(LogTemp, Log, TEXT("RAINPLACE cache %.2f ms: %d instanced meshes (%d empty), %d tree sets, %d house sets, %d rivers; others e.g.%s"), RainCacheMs, NumIsm, NumEmpty, NumTree, NumHouse, RainRivers.Num(), *Names);
		}
#endif
	}
	// trees: every tree within 150 m adds its rain by spherical spreading (HtsAud::RainPhys::FoliageTreePower: the forest stands 80-100 m back from many cut roads, run E);
	// houses: the gutters of the houses within 40 m (four = full: design value)
	int32 Trees = 0, Houses = 0;
	double TreePower = 0.0, NearestTreeM = 1e9;
	FTransform InstanceT;
	for (const FRainIsm& M : RainIsms)
	{
		const UInstancedStaticMeshComponent* I = M.Ism.Get();
		if (!I || !M.Box.ExpandBy(M.bHouse ? 4000.0 : HtsAud::RainPhys::FoliageMaxM * 100.0).IsInside(C)) continue;
		for (int32 K = 0, N = I->GetInstanceCount(); K < N; ++K)
		{
			if (!I->GetInstanceTransform(K, InstanceT, true)) continue;
			const double D = FVector::Dist(InstanceT.GetLocation(), C) / 100.0;
			if (M.bHouse) { Houses += D <= 40.0 ? 1 : 0; continue; }
			NearestTreeM = FMath::Min(NearestTreeM, D);
			Trees += D <= HtsAud::RainPhys::FoliageMaxM ? 1 : 0;
			TreePower += HtsAud::RainPhys::FoliageTreePower(D);
		}
	}
	Foliage01 = static_cast<float>(HtsAud::RainPhys::Foliage01(TreePower));
	Village01 = FMath::Clamp(Houses / 4.f, 0.f, 1.f);
#if !UE_BUILD_SHIPPING
	if (RainRiversT >= 19.5f && (CVarHtsRainLog.GetValueOnGameThread() > 0 || bStatsLog))      // once per gather (every 20 s)
		UE_LOG(LogTemp, Log, TEXT("RAINPLACE near: %d trees within %.0f m (nearest %.0f m) -> foliage %.2f, %d houses within 40 m"), Trees, HtsAud::RainPhys::FoliageMaxM, NearestTreeM, Foliage01, Houses);
#endif
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(W, 0);
	const FVector Ear = Cam ? Cam->GetCameraLocation() : C;
	double NearestSq = TNumericLimits<double>::Max();
	NearRiver = nullptr;
	RiverPointT = 0.f;
	for (const FRainRiver& R : RainRivers)
	{
		USplineComponent* Sp = R.Spline.Get();
		if (!Sp || !R.Box.ExpandBy(HtsAud::RainPhys::StreamGoneM * 100.0 + 5000.0).IsInside(Ear)) continue;      // 50 m more than it is heard: the second until the next look
		const double Sq = FVector::DistSquared(Sp->FindLocationClosestToWorldLocation(Ear, ESplineCoordinateSpace::World), Ear);
		if (Sq < NearestSq) { NearestSq = Sq; NearRiver = Sp; }
	}
}

void UHtsVehicleAudio::UpdateSfx(const HtsAud::AudioOut& A)
{
	static TAutoConsoleVariable<float> CVarHtsSfx(TEXT("hts.audio.sfx"), 1.f, TEXT("Level of the generated sound beds (wind, tyres, squeal, cab, wildlife, village); 0 mutes them."));
	if (!SfxVoice || !GetOwner()) return;
	HtsAud::SfxIn S;
	S.SpeedMs = FMath::Abs(In.SpeedMs);
	int Contact = 0, Loose = 0;
	double Slip = 0.0;
	for (int i = 0; i < In.NumWheels; ++i)
	{
		const HtsAud::WheelIn& W = In.Wheels[i];
		if (!W.bContact) continue;
		++Contact;
		if (W.Sound == HtsAud::TyreSound::Gravel || W.Sound == HtsAud::TyreSound::Dirt || W.Sound == HtsAud::TyreSound::Mud) ++Loose;
		Slip = FMath::Max(Slip, W.bLocked ? 1.0 : FMath::Clamp((FMath::Abs(W.SlipAngle) - 0.1) / 0.2, 0.0, 1.0));   // design: a tyre starts to howl past ~6 deg of slip angle
	}
	S.Gravel01 = Contact ? static_cast<double>(Loose) / Contact : 0.0;
	if (!Contact) S.SpeedMs = 0.0;                                // a truck in the air has no road noise
	S.Wet01 = In.Wetness; S.Slip01 = Slip; S.Brake01 = In.Brake;
	S.ExhaustBrake01 = (In.bEngineBrake ? 1.0 : 0.0) * FMath::Max(In.RetarderLevel, 0.6);
	S.Interior01 = A.Synth.Interior;
	S.AltitudeM = GetOwner()->GetActorLocation().Z / 100.0;
	S.Night01 = Darkness01; S.Village01 = Village01;
	SfxVoice->PushGains(HtsAud::ComputeSfxGains(S), MasterVolume * BusWorld * CVarHtsSfx.GetValueOnGameThread());
}

void UHtsVehicleAudio::UpdateRain(const HtsAud::AudioOut& A, float Dt)
{
	if (!Rain || !RainVoice || !GetOwner()) return;
	ProbeRainPlace(Dt);
	HtsAud::RainIn R;
	R.Dt = Dt;
	R.RainMmH = In.RainMmH; R.Wetness = In.Wetness; R.Puddle = In.Puddle; R.TempC = RainTempC;
	R.SpeedMs = In.SpeedMs;
	R.Interior01 = A.Synth.Interior;                              // the logic's smoothed blend of the cab view
	R.bCovered = In.bCovered;
	R.bTarp = In.CargoFraction > 0.05f;                           // a loaded truck goes under a tarpaulin in the monsoon (design)
	R.Foliage01 = Foliage01; R.Village01 = Village01;
	R.Wipers = static_cast<HtsAud::RainPhys::WiperMode>(FMath::Clamp(CVarHtsRainWipers.GetValueOnGameThread(), 0, 4));
#if !UE_BUILD_SHIPPING
	if (RainSchedule.Num() && GetWorld())
	{
		if (RainScheduleT0 < 0.0) RainScheduleT0 = GetWorld()->GetTimeSeconds();
		const double Ts = GetWorld()->GetTimeSeconds() - RainScheduleT0;
		for (const FVector2D& S : RainSchedule) if (Ts >= S.X) R.RainMmH = S.Y;
		if (R.RainMmH > 0.0) { R.Wetness = 1.0; R.Puddle = FMath::Max(R.Puddle, R.RainMmH > 10.0 ? 0.6 : 0.0); }
	}
#endif
	// the traffic the engine voices gathered (TrafficSeen), moved on by its speed, in the camera's frame: X ahead, Y right
	std::vector<HtsAud::RainCar> Cars;
	if (UWorld* W = GetWorld())
	{
		FVector L = GetOwner()->GetActorLocation();
		double Yaw = GetOwner()->GetActorRotation().Yaw;
		if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(W, 0)) { L = Cam->GetCameraLocation(); Yaw = Cam->GetCameraRotation().Yaw; }
		const FVector Lv = GetOwner()->GetVelocity();
		const double Now = W->GetTimeSeconds(), Cy = FMath::Cos(FMath::DegreesToRadians(Yaw)), Sy = FMath::Sin(FMath::DegreesToRadians(Yaw));
		for (const TPair<int32, FTrafficSeen>& T : TrafficSeen)
		{
			const FVector P = T.Value.Pos + T.Value.Vel * (Now - T.Value.Time) - L, V = T.Value.Vel - Lv;
			Cars.push_back(HtsAud::RainCar{ T.Key, (P.X * Cy + P.Y * Sy) / 100.0, (-P.X * Sy + P.Y * Cy) / 100.0, (V.X * Cy + V.Y * Sy) / 100.0, (-V.X * Sy + V.Y * Cy) / 100.0 });
		}
		if (const USplineComponent* Sp = NearRiver.Get())       // the river is heard from its point nearest to the camera
		{
			RiverPointT -= Dt;
			if (RiverPointT <= 0.f) { RiverPointT = 0.2f; RiverPoint = Sp->FindLocationClosestToWorldLocation(L, ESplineCoordinateSpace::World); }
			const FVector P = RiverPoint - L;
			R.StreamM = P.Size() / 100.0;
			R.StreamAzDeg = FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X)) - Yaw;
		}
	}
	HtsAud::RainParams P = Rain->Update(R, Cars);
	P.Master = MasterVolume * BusWorld;
	RainVoice->PushParams(P);
#if !UE_BUILD_SHIPPING
	if (CVarHtsRainLog.GetValueOnGameThread() > 0 || bStatsLog)
	{
		static const TCHAR* Names[HtsAud::RainClipCount] = { TEXT("ext_light"), TEXT("ext_steady"), TEXT("ext_downpour"), TEXT("cab_roof"), TEXT("windscreen"), TEXT("tarp"), TEXT("leaves_light"),
			TEXT("leaves_heavy"), TEXT("puddles"), TEXT("gutter"), TEXT("stream"), TEXT("spray"), TEXT("wiper_1"), TEXT("wiper_2"), TEXT("wiper_3"), TEXT("splash"), TEXT("pass_1"), TEXT("pass_2"),
			TEXT("pass_3"), TEXT("crack_1"), TEXT("crack_2"), TEXT("crack_3"), TEXT("rumble_1"), TEXT("rumble_2"), TEXT("rumble_3") };
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		for (uint32 S = FMath::Max(RainShotsLogged, P.LastSerial > HtsAud::RainShotRing ? P.LastSerial - HtsAud::RainShotRing : 0u) + 1; S <= P.LastSerial; ++S)
		{
			const HtsAud::RainShot& Sh = P.Shots[(S - 1) % HtsAud::RainShotRing];
			if (Sh.Serial == S && Sh.Clip >= 0 && Sh.Clip < HtsAud::RainClipCount)
				UE_LOG(LogTemp, Log, TEXT("RAINSHOT t=%.2f %s gain=%.3f (%.1f dB) pan=%.2f lp=%.0f rate=%.2f %s"), Now, Names[Sh.Clip], Sh.Gain, 20.f * FMath::LogX(10.f, FMath::Max(Sh.Gain, 1e-6f)), Sh.Pan, Sh.LowpassHz, Sh.Rate, Sh.bInterior ? TEXT("cab") : TEXT("outside"));
		}
		RainShotsLogged = P.LastSerial;
		RainLogT -= Dt;
		if (RainLogT <= 0.f)
		{
			RainLogT = 2.f;
			FString Loops;
			for (int32 I = 0; I < HtsAud::RainLoopCount; ++I) if (P.Loop[I] > 1e-4f) Loops += FString::Printf(TEXT(" %s=%.3f"), Names[I], P.Loop[I]);
			UE_LOG(LogTemp, Log, TEXT("RAIN t=%.2f mm/h=%.1f wet=%.2f puddle=%.2f T=%.0fC speed=%.1f interior=%.2f covered=%d tarp=%d foliage=%.2f village=%.2f river=%.0f m pan=%.2f (cache %.1f ms, %d meshes) ext_lp=%.0f master=%.2f | wipes=%d splashes=%d passes=%d thunder_pending=%d | voice peak=%.2f %.3f ms/s |%s"),
				Now, R.RainMmH, R.Wetness, R.Puddle, R.TempC, R.SpeedMs, R.Interior01, R.bCovered ? 1 : 0, R.bTarp ? 1 : 0, Foliage01, Village01, FMath::Min(R.StreamM, 9999.0), P.StreamPan, RainCacheMs, RainIsms.Num(), P.ExtLowpassHz, P.Master,
				Rain->WiperCycles(), Rain->Splashes(), Rain->PassBys(), Rain->PendingThunders(), RainVoice->LastPeak(), RainVoice->RenderMsPerSecond(), *Loops);
		}
	}
#endif
}

#if !UE_BUILD_SHIPPING
void UHtsVehicleAudio::DebugHold(float Rpm, float Load)
{
	if (Logic) Logic->Hold(Rpm, Load);
}

void UHtsVehicleAudio::LogStats() const
{
	const HtsAud::AudioOut* O = LastOut();
	if (!O) { UE_LOG(LogTemp, Warning, TEXT("hts.audio.stats: no sound yet")); return; }
	UE_LOG(LogTemp, Log, TEXT("hts.audio.stats: game thread %.4f ms a frame, synth %.2f ms per s of audio, synth peak %.2f | running %d rpm %.0f fuel %.2f fire %.2f boost %.2f ebrake %.2f | profile %s low range %d transfer whine %.2f | view %d interior %.2f dist gain %.2f sample lp %.0f Hz | tyres %.2f %.2f %.2f %.2f %.2f skid %.2f wind %.2f rain %.2f rattle %.2f | loops %.2f %.2f %.2f %.2f | traffic voices %d"),
		LastUpdateMs, SynthMsPerSecond(), EngineVoice ? EngineVoice->LastPeak() : 0.f, O->bEngineRunning ? 1 : 0, O->Synth.Rpm, O->Synth.Fuel, O->Synth.Fire, O->Synth.Boost, O->Synth.EngineBrake, *ProfileName, bLowRange ? 1 : 0, O->Synth.TransferWhineGain,
		In.View, O->Synth.Interior, O->Synth.DistanceGain, O->SampleLowpassHz,
		O->Synth.Tyre[0], O->Synth.Tyre[1], O->Synth.Tyre[2], O->Synth.Tyre[3], O->Synth.Tyre[4], O->Synth.Skid, O->Synth.Wind, O->Synth.Rain, O->Synth.Rattle,
		O->LoopGain[0], O->LoopGain[1], O->LoopGain[2], O->LoopGain[3], Traffic.IsValid() ? Traffic->ActiveVoices() : 0);
}

namespace
{
	UHtsVehicleAudio* PlayerAudio(UWorld* World)
	{
		if (!World) return nullptr;
		APlayerController* Pc = World->GetFirstPlayerController();
		APawn* Pawn = Pc ? Pc->GetPawn() : nullptr;
		return Pawn ? Pawn->FindComponentByClass<UHtsVehicleAudio>() : nullptr;
	}

	FString AudioOutDir()
	{
		// the studio's scratch folder next to the project (D:\HimalayanTruckSim_UE\claude_temp\out\aud), never the project or C:
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("claude_temp"), TEXT("out"), TEXT("aud")));
	}

	FAutoConsoleCommandWithWorldAndArgs GHtsAudioHold(TEXT("hts.audio.hold"), TEXT("hts.audio.hold <rpm> <load 0..1>: holds the player truck's engine sound at this rpm and load (debug, not shipped); hts.audio.hold 0 lets go."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsVehicleAudio* A = PlayerAudio(World);
			if (!A) { UE_LOG(LogTemp, Warning, TEXT("hts.audio.hold: no player truck")); return; }
			const float Rpm = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f, Load = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.5f;
			A->DebugHold(Rpm, Load);
			UE_LOG(LogTemp, Log, TEXT("hts.audio.hold: %s"), Rpm > 0.f ? *FString::Printf(TEXT("%.0f rpm, load %.2f"), Rpm, Load) : TEXT("released"));
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsAudioMix(TEXT("hts.audio.mix"), TEXT("hts.audio.mix <synth 0..1> <recorded 0..1> [turbo 0..1] [master 0..2]: the mix of the player truck's sound."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsVehicleAudio* A = PlayerAudio(World);
			if (!A) return;
			if (Args.Num() > 0) A->SynthMix = FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 1.f);
			if (Args.Num() > 1) A->RecordedMix = FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 1.f);
			if (Args.Num() > 2) A->TurboVolume = FMath::Clamp(FCString::Atof(*Args[2]), 0.f, 1.f);
			if (Args.Num() > 3) A->MasterVolume = FMath::Clamp(FCString::Atof(*Args[3]), 0.f, 2.f);
			UE_LOG(LogTemp, Log, TEXT("hts.audio.mix: synth %.2f recorded %.2f turbo %.2f master %.2f"), A->SynthMix, A->RecordedMix, A->TurboVolume, A->MasterVolume);
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsAudioStyle(TEXT("hts.audio.style"), TEXT("hts.audio.style <unity|grains|synth>: the player truck's sound: the Unity project's mix (the default), the recorded firings, or the synthesiser (debug, not shipped)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsVehicleAudio* A = PlayerAudio(World);
			if (!A) { UE_LOG(LogTemp, Warning, TEXT("hts.audio.style: no player truck")); return; }
			const FString S = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("unity"));
			A->SetEngineStyle(S == TEXT("synth") ? 2 : (S == TEXT("grains") ? 1 : 0));
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsAudioStats(TEXT("hts.audio.stats"), TEXT("hts.audio.stats: the player truck's sound numbers and costs to the log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			UHtsVehicleAudio* A = PlayerAudio(World);
			if (!A) { UE_LOG(LogTemp, Warning, TEXT("hts.audio.stats: no player truck sound")); return; }
			A->LogStats();
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsAudioStatsLog(TEXT("hts.audio.statslog"), TEXT("hts.audio.statslog <0|1>: the player truck's stats line every 10 s (also \"audio_stats\": true in Data/Generated/ue_drive_args.json)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UHtsVehicleAudio* A = PlayerAudio(World)) A->bStatsLog = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsAudioRender(TEXT("hts.audio.render"),
		TEXT("hts.audio.render <sweep|drive|hold|highlight> [heavy|medium|<profile of engine_sounds.json>] [rpm] [load] [view]: renders the engine offline (no audio device) to a WAV in claude_temp/out/aud next to the project (debug, not shipped)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const FString What = Args.Num() > 0 ? Args[0].ToLower() : TEXT("sweep");
			const FString Name = Args.Num() > 1 ? Args[1] : FString(TEXT("heavy"));
			HtsAud::EngineSounds Sounds;
			const HtsAud::EngineProfile* FromData = LoadEngineSounds(Sounds) ? Sounds.Find(TCHAR_TO_UTF8(*Name)) : nullptr;
			const HtsAud::EngineProfile P = FromData ? *FromData : (Name.ToLower() == TEXT("medium") ? HtsAud::MakeMedium4() : HtsAud::MakeHeavy6());
			std::vector<float> S;
			if (What == TEXT("drive")) S = HtsAud::RenderDrive(P, 48000.f);
			else if (What == TEXT("highlight")) S = HtsAud::RenderHighlight(P, 48000.f, nullptr, P.TransferTeeth > 0.0 ? HtsAud::HighlightScript::Yak : HtsAud::HighlightScript::Heavy);
			else if (What == TEXT("hold")) S = HtsAud::RenderHold(P, Args.Num() > 2 ? FCString::Atof(*Args[2]) : 1500.0, Args.Num() > 3 ? FCString::Atof(*Args[3]) : 1.0, 6.0, 48000.f, Args.Num() > 4 ? FCString::Atoi(*Args[4]) : 2);
			else S = HtsAud::RenderSweep(P, 12.0, 48000.f);
			const FString Dir = AudioOutDir();
			IFileManager::Get().MakeDirectory(*Dir, true);
			const FString Path = FPaths::Combine(Dir, FString::Printf(TEXT("ue_%s_%s.wav"), *What, *Name));
			const bool bOk = HtsAud::WriteWav16(std::string(TCHAR_TO_UTF8(*Path)), S, 48000, 2);
			UE_LOG(LogTemp, Log, TEXT("hts.audio.render: %s %s (%.1f s)"), bOk ? TEXT("wrote") : TEXT("could NOT write"), *Path, S.size() / 96000.0);
		}));
}
#endif
