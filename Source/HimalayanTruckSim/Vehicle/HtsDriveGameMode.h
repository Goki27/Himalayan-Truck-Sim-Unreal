// AHtsDriveGameMode: puts the player into the KrAZ on a road of the Kumaon map (spawn spot from Data/Generated/ue_drive_args.json: x, y in game metres, yaw in degrees, "cargo" in tonnes)
// and shows the driving HUD. Set it as the game mode of the map (World Settings) or as the project default.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Vehicle/Core/HtsVehCluster.h"
#include "Vehicle/Core/HtsVehMapStyle.h"
#include "Vehicle/Core/HtsVehMiniMap.h"
#include "Vehicle/Core/HtsVehRange.h"
#include "Vehicle/Core/HtsVehTollHud.h"
#include "Toll/Core/HtsTollController.h"
#include "HtsDriveGameMode.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsDriveHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** The plaza's events of the toll subsystem (it tells the player truck's lane only): the toll messages of the HUD follow them. */
	void OnTollEvent(const HtsToll::Event& E);

private:
	// the state of the instrument cluster between frames (Vehicle/HtsDriveHud.cpp): the needles follow the sim smoothed, the range indicator debounces, the key help counts from the first drivable moment
	HtsVeh::Cluster::NeedleFilter SpeedNeedle{ 16.0 }, RpmNeedle{ 22.0 }, AirNeedle{ 10.0 }, TempNeedle{ 4.0 };
	HtsVeh::RangeIndicator RangeState;
	bool bNeedlesInit = false;
	double LastDrawTime = -1.0, DriveStartTime = -1.0;
	// the mini map (Vehicle/HtsDriveHud.cpp, logic in Core/HtsVehMiniMap.h): the road file read once, the key, the zoom, the roads near the truck (re-queried when it moved), the route of the job
	TSharedPtr<HtsVeh::MiniMap::Data> MapData;
	bool bMapLoadTried = false, bMapZoomInit = false;
	HtsVeh::MiniMap::MapKey MapKeyState;
	HtsVeh::MiniMap::ZoomFilter MapZoom;
	std::vector<int> MapVisible;
	std::vector<int> MapBuckets[6];
	double MapQx = 1e18, MapQy = 1e18, MapQr = 0.0;
	HtsVeh::MiniMap::RouteResult MapRoute;
	FString MapRouteKey;
	HtsVeh::MapStyle::HeadingFilter MapHeading;
	bool bMapHeadingInit = false;
	float MapChevronPhase = 0.f;
	double MapMsAcc = 0.0;
	int32 MapFrames = 0, MapSegments = 0;
	// the toll messages (Core/HtsVehTollHud.h): fed by the toll subsystem's event, bound when the subsystem exists
	HtsVeh::TollHud::Banner TollBanner;
	TWeakObjectPtr<class UHtsTollSubsystem> TollBoundTo;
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

#if !UE_BUILD_SHIPPING
	/** The level was opened by the developer's jump menu for a spot of this map (option ?HtsDevSpot=<id>, UI/HtsDevSpotMenu.h): the truck starts there, without the front end or the start choice. */
	bool IsDevSpotStart() const;
	/** That spot (game cm, z 0: the truck waits for the ground) and its yaw; false when there is none. */
	bool ReadDevSpot(FVector& OutCm, float& OutYaw) const;
#endif

private:
	bool ReadSpawn(FVector& OutCm, float& OutYaw, float& OutCargo) const;
	FTransform MakeSpawn(float& OutCargo) const;
};
