#pragma once

// Project-wide traffic settings (Project Settings > Game > HTS Traffic): what UHtsTrafficSubsystem's auto-start (world
// begin play) reads, so the game needs no panel, no click — "the plugin tab was for others" (producer, 2026-10-23).

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "HtsTrafficSettings.generated.h"

/** Mirrors Hts::QualityLevel (Low=0..Epic=3): that enum is plain C++, not reflectable, so a project setting needs this copy. */
UENUM(BlueprintType)
enum class EHtsTrafficQualityLevel : uint8
{
	Low,
	Medium,
	High,
	Epic
};

UCLASS(config = Game, defaultconfig, meta = (DisplayName = "HTS Traffic"))
class HTSTRAFFIC_API UHtsTrafficSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, config, Category = "Hts Traffic")
	bool bTrafficEnabled = true;

	/** Project-relative path to the road graph the game loads automatically. 185 MB JSON today; a compact binary later (the path only changes, not this setting). */
	UPROPERTY(EditAnywhere, config, Category = "Hts Traffic")
	FString GraphPath = TEXT("Data/Generated/uttarakhand/road_graph.json");

	UPROPERTY(EditAnywhere, config, Category = "Hts Traffic")
	EHtsTrafficQualityLevel QualityLevel = EHtsTrafficQualityLevel::High;

	/** Multiplies the core's own per-km numbers. Producer, 2026-10-23: those are "the minimum", about 2.5x reads right for a main road
	 *  while staying tunable without a recompile. 1.0 since 2026-10-27 (D65): at 2.5 the hero-road Play cost 4.3-5.2 ms a frame against the
	 *  1.2 ms budget, and the game-thread cost is the tier-A actors, which scale with this. Since D74 (2026-10-27 evening) the table itself is
	 *  the hill highway (NH 15 a km both ways, one vehicle every 130 m a way) and the budget is 2.0 ms: 1.0 is the table, the Play's
	 *  Hts.Traffic.Cost lines decide whether 1.5 fits. They did (D74 result, 2026-10-27 night): 1.5 / 300 m stayed at 1.08-1.61 ms over the
	 *  Haldwani start, 1.0 / 400 m at 1.10-1.66, so 1.5 is the default; Config/DefaultGame.ini carries the same value. */
	UPROPERTY(EditAnywhere, config, Category = "Hts Traffic", meta = (ClampMin = "0.25", ClampMax = "3.0"))
	float DensityScale = 1.5f;

	/** Tier-A (real actor, full detail) radius around the player, metres. 300 m with density 1.0 (D66, 2026-10-27): tier-A
	 *  drawing is about 30 us an actor and the producer's 500 m only "if the frame cost allows"; 400 m since the D74 result (the Play's
	 *  Hts.Traffic.Cost lines stayed under 2.0 ms of the traffic's own time); back to 350 if the 1.5 / 400 m gate shows a line over 1.9 ms. */
	UPROPERTY(EditAnywhere, config, Category = "Hts Traffic")
	float TierAActorRadius = 400.0f;

	/** Half-angle (degrees) of a cheap "roughly in the camera's forward view" cone, used to keep a spawn or despawn out of
	 *  sight in the game (a full view-frustum test needs a live FSceneView; this dot-product check is the stand-in — see
	 *  UHtsTrafficSubsystem::MakeCameraVisibilityCheck). Wider than the camera's real FOV on purpose, so a vehicle already
	 *  just outside the true frustum is not caught mid-despawn as the player turns toward it. */
	UPROPERTY(EditAnywhere, config, Category = "Hts Traffic", meta = (ClampMin = "10.0", ClampMax = "90.0"))
	float ViewConeHalfAngleDeg = 50.0f;
};
