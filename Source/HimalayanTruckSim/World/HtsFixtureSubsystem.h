// Spawns the fixtures of the map at world begin from Data/Map/<Map>/fixtures.json (World/Core/HtsFixtures.h): kit fuel stations and breakable props. Nothing is written into the level.
// cvar hts.Fixtures 0 turns it off.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HtsFixtureSubsystem.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsFixtureSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	int32 SpawnedStations() const { return Stations; }
	int32 SpawnedProps() const { return Props; }

private:
	int32 Stations = 0, Props = 0;
};
