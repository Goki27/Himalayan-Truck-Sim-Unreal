#include "World/HtsStorySubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundWaveProcedural.h"
#include "Vehicle/HtsTruckPawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsStory, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarStory(TEXT("hts.Story"), 0, TEXT("1 = the story in the cab (Ustad's lines with recorded voice and subtitles); 0 = off (default: the story mode has no missions yet)"), ECVF_Default);
	constexpr float StorySubtitleMinS = 2.5f;

	FString StoryFromUtf8(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	FAutoConsoleCommandWithWorldAndArgs GHtsStoryStart(TEXT("hts.Story.Start"), TEXT("Turns on the story's opening mission: Ustad in the cab, his lines spoken as the truck starts and moves."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
		{
			if (UHtsStorySubsystem* S = UHtsStorySubsystem::Get(W)) S->StartOpening();
		}));
}

UHtsStorySubsystem* UHtsStorySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UHtsStorySubsystem>() : nullptr;
}

bool UHtsStorySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UHtsStorySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString Text;
	std::vector<std::string> Problems;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Story/dialogue_opening.json"))) && Player.Load(TCHAR_TO_UTF8(*Text), Problems)) bLoaded = true;
	for (const std::string& P : Problems) UE_LOG(LogHtsStory, Warning, TEXT("story: %s"), *StoryFromUtf8(P));
	if (bLoaded) UE_LOG(LogHtsStory, Log, TEXT("story: %d lines loaded (hts.Story %d)"), static_cast<int32>(Player.Count()), CVarStory.GetValueOnGameThread());
	Watcher.SpeedUp = { 15.0, 30.0 };
	if (CVarStory.GetValueOnGameThread() != 0) StartOpening();
}

void UHtsStorySubsystem::StartOpening()
{
	if (!bLoaded) return;
	bActive = true;
	State.Truths = { "mission:M01:active", "passenger:ustad", "gearbox:manual" };
	Player.ResetPlayed();
	Watcher.NewJob();
	UE_LOG(LogHtsStory, Log, TEXT("story: opening mission on"));
}

bool UHtsStorySubsystem::GetSubtitle(FString& OutSpeaker, FString& OutEn, FString& OutHi) const
{
	if (SubLeft <= 0.f) return false;
	OutSpeaker = SubSpeaker; OutEn = SubEn; OutHi = SubHi;
	return true;
}

USoundWaveProcedural* UHtsStorySubsystem::LoadVoice(const FString& Id)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectDir() / TEXT("Data/AudioVoice") / (Id + TEXT(".wav"))), FILEREAD_Silent)) return nullptr;
	FWaveModInfo Info;
	if (!Info.ReadWaveInfo(Bytes.GetData(), Bytes.Num()) || !Info.SampleDataStart || Info.SampleDataSize <= 0 || *Info.pBitsPerSample != 16) return nullptr;
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(static_cast<int32>(*Info.pSamplesPerSec));
	Wave->NumChannels = *Info.pChannels;
	Wave->Duration = static_cast<float>(Info.SampleDataSize) / (2.f * *Info.pChannels * *Info.pSamplesPerSec);
	Wave->SoundGroup = SOUNDGROUP_Voice;
	Wave->bLooping = false;
	Wave->QueueAudio(Info.SampleDataStart, Info.SampleDataSize);
	return Wave;
}

void UHtsStorySubsystem::Speak(const HtsStory::Entry& E)
{
	UE_LOG(LogHtsStory, Log, TEXT("story: %s [%s] %s"), *StoryFromUtf8(E.Id), *StoryFromUtf8(E.Speaker), *StoryFromUtf8(E.TextEn));
	if (E.Channel == "hint") return;                       // the HUD has its own prompts for the engine, the handbrake and the bends: only the voices speak here
	SubSpeaker = StoryFromUtf8(E.Speaker); SubEn = StoryFromUtf8(E.TextEn); SubHi = StoryFromUtf8(E.TextHi);
	SubLeft = StorySubtitleMinS;
	if (USoundWaveProcedural* Wave = LoadVoice(StoryFromUtf8(E.Id)))
	{
		SubLeft = FMath::Max(StorySubtitleMinS, Wave->Duration + 0.8f);
		UGameplayStatics::PlaySound2D(GetWorld(), Wave);
	}
}

void UHtsStorySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	SubLeft = FMath::Max(0.f, SubLeft - DeltaTime);
	if (!bActive || !bLoaded) return;
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
	if (!Truck || Truck->IsPaused()) return;
	Player.Tick(DeltaTime);
	HtsStory::Sample S;
	S.bEngineOn = Truck->IsEngineRunning(); S.bCranking = Truck->IsEngineCranking(); S.bParkBrake = Truck->IsParkingBrakeOn();
	S.SpeedKmh = Truck->GetOutput().SpeedMs * 3.6; S.Gear = Truck->GetOutput().Gear; S.HornBlasts = Truck->GetSignals().HornBlasts;
	State.SpeedKmh = S.SpeedKmh;
	State.Truths.erase("gearbox:manual"); State.Truths.erase("gearbox:auto"); State.Truths.insert(Truck->IsAutomatic() ? "gearbox:auto" : "gearbox:manual");
	for (const HtsStory::Event& Ev : Watcher.Update(S))
		for (const HtsStory::Entry* E : Player.OnEvent(Ev, State)) Speak(*E);
}
