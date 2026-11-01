// The career flow of the game, in two classes that need no asset.
//  AHtsCareerPlayerController: shows the world map when the game starts without a start area (the player chooses one), shows it again on key M (the whole of India, where the truck is), and lets the truck appear
//    when a start area is chosen. It also remembers the truck's last position for the progress save.
//  AHtsCareerGameMode: the drive game mode (AHtsDriveGameMode) that holds the truck back until the player has chosen a start area and then puts it on the road of that area (UHtsWorldMapSubsystem::GetSpawnTransform).
// Set AHtsCareerGameMode as the game mode of the map (World Settings) or as the project default; without it the old game mode starts the truck at the spot of Data/Generated/ue_drive_args.json as before.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Vehicle/HtsDriveGameMode.h"
#include "HtsCareerGameMode.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsCareerPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

	/** Key M: opens the world map, or closes it again (not while the start area is still to be chosen). */
	void ToggleWorldMap();

private:
	UFUNCTION()
	void OnStartSelected(FName AreaId);
	void ReportPosition();
};

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsCareerGameMode : public AHtsDriveGameMode
{
	GENERATED_BODY()

public:
	AHtsCareerGameMode();

	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

private:
	/** The spawn spot of the career on the ground of this level; false when there is none (the old spawn of the drive game mode is used then). */
	bool MakeCareerSpawn(FTransform& OutTransform) const;
	/** The level was opened by the developer's jump menu for a spot (never in Shipping): the drive game mode's start, no menu, no start choice. */
	bool DevSpotStart() const;
};
