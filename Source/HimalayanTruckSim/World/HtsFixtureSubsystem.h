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
	/** Takes the roadside posts, signs and stones the level has on a station's forecourt away; runs while the player is near, as cells stream in. */
	void ClearForecourts(const FVector& PlayerM);
	TArray<HtsFixtures::Site> Forecourts;
	/** The price boards' slots: filled and kept up to date from the economy. */
	struct FPriceSlot { TWeakObjectPtr<class UTextRenderComponent> Text; FVector2D At; double Factor; };
	TArray<FPriceSlot> Prices;
	/** The stations' lights: on when a driver needs headlights there (dusk, night, fog, heavy rain). */
	TArray<TWeakObjectPtr<class USpotLightComponent>> Lamps;
	void SwitchLamps();
	void WritePrices();
	/** Sites wait here until the player is near and the ground under them is loaded: props then stand on the ground, not in a cut bank (a trace decides). */
	TArray<HtsFixtures::Site> Pending;
	HtsFixtures::Kit Kit;
	TSet<FString> Done;   // groups that have their prop
	float Clock = 0.f;
	int32 Stations = 0, Props = 0, Rejected = 0;
};
