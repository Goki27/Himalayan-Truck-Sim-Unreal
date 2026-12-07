// Spawns the fixtures of the map at world begin from Data/Map/<Map>/fixtures.json (World/Core/HtsFixtures.h): kit fuel stations and breakable props. Nothing is written into the level.
// cvar hts.Fixtures 0 turns it off.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/Core/HtsFixtures.h"
#include "HtsFixtureSubsystem.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsFixtureSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return Pending.Num() > 0; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsFixtureSubsystem, STATGROUP_Tickables); }
	int32 SpawnedStations() const { return Stations; }
	int32 SpawnedProps() const { return Props; }

public:
	/** Writes the fees (one row per vehicle class) on the plaza rate boards within 150 m of Near (Unreal units); each board once. */
	void WriteRates(const FVector& Near, const TArray<FString>& Rows);

private:
	TArray<FTransform> RateBoards;          // still blank
	void SpawnPlaza(UWorld& InWorld, const FString& File);
	bool SpawnSite(const HtsFixtures::Site& S);
	/** Sites wait here until the player is near and the ground under them is loaded: props then stand on the ground, not in a cut bank (a trace decides). */
	TArray<HtsFixtures::Site> Pending;
	HtsFixtures::Kit Kit;
	TSet<FString> Done;   // groups that have their prop
	float Clock = 0.f;
	int32 Stations = 0, Props = 0, Rejected = 0;
};
