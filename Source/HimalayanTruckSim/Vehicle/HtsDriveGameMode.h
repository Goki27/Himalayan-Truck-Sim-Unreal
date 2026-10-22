// AHtsDriveGameMode: puts the player into the KrAZ on a road of the Kumaon map (spawn spot from Data/Generated/ue_drive_args.json: x, y in game metres, yaw in degrees, "cargo" in tonnes)
// and shows the driving HUD. Set it as the game mode of the map (World Settings) or as the project default.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "HtsDriveGameMode.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsDriveHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsDriveGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHtsDriveGameMode();

	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

private:
	bool ReadSpawn(FVector& OutCm, float& OutYaw, float& OutCargo) const;
	FTransform MakeSpawn(float& OutCargo) const;
};
