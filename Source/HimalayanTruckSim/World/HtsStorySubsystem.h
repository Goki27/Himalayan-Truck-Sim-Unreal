#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/Core/HtsStoryPlayer.h"
#include "World/Core/HtsStoryWatcher.h"

#include "HtsStorySubsystem.generated.h"

class USoundWaveProcedural;

/** The story in the cab (Docs/Story): samples the player's truck, turns it into trigger events (HtsStory::Watcher), asks HtsStory::Player which lines to speak, plays the recorded voice
 *  (Data/AudioVoice/<id>.wav) and keeps the subtitle for the HUD. Off by default (cvar hts.Story 0): the story mode has no mission system yet, "hts.Story.Start" turns on mission M01 with Ustad in the cab. */
UCLASS()
class HIMALAYANTRUCKSIM_API UHtsStorySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { return GetStatID(); }

	/** The line on screen now (false when none): the speaker id and the text in English and Hindi. */
	bool GetSubtitle(FString& OutSpeaker, FString& OutEn, FString& OutHi) const;
	/** Turns the opening mission on (dev command and the story mode): M01 active, Ustad in the cab. */
	void StartOpening();
	bool IsActive() const { return bActive; }
	static UHtsStorySubsystem* Get(const UObject* WorldContext);

private:
	void Speak(const HtsStory::Entry& E);
	USoundWaveProcedural* LoadVoice(const FString& Id);

	HtsStory::Player Player;
	HtsStory::Watcher Watcher;
	HtsStory::State State;
	bool bActive = false, bLoaded = false;
	FString SubSpeaker, SubEn, SubHi;
	float SubLeft = 0.f;
	int32 HornSeen = 0;
};
