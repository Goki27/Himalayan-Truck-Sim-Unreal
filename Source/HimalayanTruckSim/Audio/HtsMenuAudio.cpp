#include "Audio/HtsMenuAudio.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeLock.h"
#include "UI/HtsUiSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsMenuAudio, Log, All);

namespace
{
	/** The screens of the front end proper: music and the valley play under them (not under the drive, its pause menu, the loading screen or the in-drive screens). */
	bool MenuAudScene(HtsUi::Screen S)
	{
		switch (S)
		{
		case HtsUi::Screen::Boot: case HtsUi::Screen::MainMenu: case HtsUi::Screen::Settings: case HtsUi::Screen::Credits: case HtsUi::Screen::ProfileSelect:
		case HtsUi::Screen::ProfileCreate: case HtsUi::Screen::WorldMap: case HtsUi::Screen::Hub: case HtsUi::Screen::JobBoard: case HtsUi::Screen::Prep: case HtsUi::Screen::Garage:
			return true;
		default:
			return false;
		}
	}

	/** The engine applies master itself (FApp volume) except in the editor while hts.Ui.ApplyInEditor is 0 (UHtsUiSubsystem::ApplyAudio): then the menu's own gains carry it. */
	bool MenuAudMasterByEngine()
	{
		if (!GIsEditor) return true;
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("hts.Ui.ApplyInEditor"));
		return V && V->GetInt() != 0;
	}
}

void HtsReadBusVolumes(const UWorld* World, float& Engine, float& WorldBus, float* Music, float* Ui)
{
	Engine = WorldBus = 1.f;
	if (Music) *Music = 1.f;
	if (Ui) *Ui = 1.f;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const UHtsUiSubsystem* Sub = GI ? GI->GetSubsystem<UHtsUiSubsystem>() : nullptr;
	if (!Sub) return;
	const HtsUi::AudioSettings& A = Sub->GetSettings().Audio;
	const bool bByEngine = MenuAudMasterByEngine();
	Engine = HtsAud::BusGain(A.Master, A.Engine, bByEngine);
	WorldBus = HtsAud::BusGain(A.Master, A.World, bByEngine);
	if (Music) *Music = HtsAud::BusGain(A.Master, A.Music, bByEngine);
	if (Ui) *Ui = HtsAud::BusGain(A.Master, A.Ui, bByEngine);
}

// ------------------------------------------------------------------------------------------------ the voice

UHtsMenuSynthComponent::UHtsMenuSynthComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	NumChannels = 2;
	PreferredBufferLength = 512;
	bAllowSpatialization = false;
	bIsUISound = true;              // keeps playing while the game is paused
}

UHtsMenuSynthComponent::~UHtsMenuSynthComponent() = default;

void UHtsMenuSynthComponent::PushMix(const HtsAud::MenuMixIn& Mix)
{
	FScopeLock L(&Lock);
	Pending = Mix;
}

void UHtsMenuSynthComponent::QueueSound(HtsAud::UiSound Sound)
{
	FScopeLock L(&Lock);
	if (Queued.Num() < 32) Queued.Add(Sound);
}

bool UHtsMenuSynthComponent::Init(int32& SampleRate)
{
	NumChannels = 2;
	Synth = MakeUnique<HtsAud::MenuSynth>(SampleRate > 0 ? static_cast<float>(SampleRate) : 48000.f, 1u);
	Taken.Reserve(32);
	return true;
}

int32 UHtsMenuSynthComponent::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Synth.IsValid() || NumSamples <= 0)
	{
		if (NumSamples > 0) FMemory::Memzero(OutAudio, sizeof(float) * NumSamples);
		return FMath::Max(0, NumSamples);
	}
	HtsAud::MenuMixIn Mix;
	{
		FScopeLock L(&Lock);
		Mix = Pending;
		Taken.Reset();
		Taken.Append(Queued);
		Queued.Reset();
	}
	for (HtsAud::UiSound S : Taken) Synth->Play(S);
	Synth->Render(OutAudio, NumSamples / 2, Mix);
	return NumSamples;
}

// ------------------------------------------------------------------------------------------------ the subsystem

bool UHtsMenuAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UHtsMenuAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Host = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!Host) return;
	Voice = NewObject<UHtsMenuSynthComponent>(Host, TEXT("HtsMenuVoice"));
	Voice->RegisterComponent();
	Voice->Start();
	const UGameInstance* GI = InWorld.GetGameInstance();
	if (UHtsUiSubsystem* Ui = GI ? GI->GetSubsystem<UHtsUiSubsystem>() : nullptr)
	{
		CueSource = Ui;
		CueHandle = Ui->OnUiCue.AddUObject(this, &UHtsMenuAudioSubsystem::OnCue);
	}
}

void UHtsMenuAudioSubsystem::OnCue(HtsUi::Cue C, HtsUi::Screen S)
{
	switch (C)
	{
	case HtsUi::Cue::ScreenShown:
		if (S != HtsUi::Screen::Drive && S != HtsUi::Screen::Loading && S != HtsUi::Screen::Boot) PlayUiSound(HtsAud::UiSound::Transition);   // the drive appearing makes no whoosh
		break;
	case HtsUi::Cue::FocusMoved: PlayUiSound(HtsAud::UiSound::Move); break;
	case HtsUi::Cue::Confirmed: PlayUiSound(HtsAud::UiSound::Confirm); break;
	case HtsUi::Cue::Back: PlayUiSound(HtsAud::UiSound::Back); break;
	case HtsUi::Cue::Refused: PlayUiSound(HtsAud::UiSound::Refused); break;
	case HtsUi::Cue::ValueChanged: PlayUiSound(HtsAud::UiSound::ValueTick); break;
	case HtsUi::Cue::JobTaken: PlayUiSound(HtsAud::UiSound::JobTaken); break;
	default: break;
	}
}

void UHtsMenuAudioSubsystem::Deinitialize()
{
	if (UHtsUiSubsystem* Ui = CueSource.Get()) Ui->OnUiCue.Remove(CueHandle);
	CueSource = nullptr;
	if (Voice) Voice->Stop();
	Voice = nullptr;
	Host = nullptr;
	Super::Deinitialize();
}

TStatId UHtsMenuAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsMenuAudioSubsystem, STATGROUP_Tickables);
}

void UHtsMenuAudioSubsystem::PlayUiSound(HtsAud::UiSound Sound)
{
	if (Voice) Voice->QueueSound(Sound);
}

void UHtsMenuAudioSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Voice) return;
	const UWorld* W = GetWorld();
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	UHtsUiSubsystem* Ui = GI ? GI->GetSubsystem<UHtsUiSubsystem>() : nullptr;
	HtsAud::MenuMixIn Mix;
	float Engine = 1.f, WorldBus = 1.f, Music = 1.f;
	HtsReadBusVolumes(W, Engine, WorldBus, &Music, &Mix.Ui);
	if (Ui)
	{
		const bool bScene = Ui->IsFrontEndActive() && MenuAudScene(Ui->CurrentScreen()) && !Ui->IsPauseMenuShown();
		Mix.Music = bScene ? Music : 0.f;
		Mix.Ambience = bScene ? WorldBus : 0.f;
		if (!bLoggedStart && bScene)
		{
			bLoggedStart = true;
			UE_LOG(LogHtsMenuAudio, Display, TEXT("Menu audio: music %.2f, ambience %.2f, ui %.2f (synthesised: tanpura, flute, pad, wind, birds, far horn, ui sounds)"), Mix.Music, Mix.Ambience, Mix.Ui);
		}
	}
	Voice->PushMix(Mix);
}
