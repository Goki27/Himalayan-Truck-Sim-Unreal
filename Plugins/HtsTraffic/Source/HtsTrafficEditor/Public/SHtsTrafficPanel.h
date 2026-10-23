#pragma once

#include "CoreMinimal.h"
#include "HtsSpawn.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UHtsTrafficSubsystem;

/**
 * The dockable "HTS Traffic" panel (Window > Tools > Cargo Craft Traffic): load a road graph, pick the quality level and
 * density by road class, spawn the population around a point, watch tier counts and step cost, pause/resume/clear.
 * First version: counts and timings from the real HtsTrafficCore simulation; no vehicle actors in the viewport yet.
 */
class SHtsTrafficPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsTrafficPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static const FName TabId;
	static void RegisterTab();
	static void UnregisterTab();
	static void OpenTab();

private:
	UHtsTrafficSubsystem* Subsystem() const;

	FReply OnLoadGraph();
	FReply OnSpawnHeroRoad();
	FReply OnClear();
	FReply OnTogglePause();
	FReply OnSetQuality(Hts::QualityLevel Level);

	FText StatusText() const;
	FText CountersText() const;
	FText PauseLabel() const;
	float GetDensity(int32 ClassIndex) const;
	void SetDensity(float Value, int32 ClassIndex);

	EActiveTimerReturnType TickSim(double InCurrentTime, float InDeltaTime);

	FString GraphPath = TEXT("D:\\HimalayanTruckSim_UE\\scratch\\uk_out\\fin4\\road_graph.json");
	FVector2D HeroRoadObserver = FVector2D(1237.0, 4006.0); // NH109 chain, Kathgodam end (1237,4006) z50 up to Nainital (796,3255) z195, confirmed by the main session 2026-10-23
	FString LastError;
};
