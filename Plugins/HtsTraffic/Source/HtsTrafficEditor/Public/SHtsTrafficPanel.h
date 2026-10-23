#pragma once

#include "CoreMinimal.h"
#include "HtsSpawn.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UHtsTrafficSubsystem;

/**
 * The dockable "HTS Traffic" panel (Window > Tools > Cargo Craft Traffic): load a road graph, pick the quality level and
 * density by road class, spawn the population around the viewport camera, watch tier counts and step cost, pause/resume/
 * clear, and optionally draw the lane graph near the camera. Feeds the subsystem's live ObserverPos from the active
 * viewport every frame, so traffic follows wherever the tester is looking instead of sitting at one fixed point.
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
	FText AssetErrorText() const;
	FSlateColor AssetErrorColor() const;
	FText PauseLabel() const;
	float GetDensity(int32 ClassIndex) const;
	void SetDensity(float Value, int32 ClassIndex);

	/** The active viewport camera in game metres (x east, y south), or unset if there is none right now. */
	static TOptional<FVector2D> GetCameraPosM();

	EActiveTimerReturnType TickSim(double InCurrentTime, float InDeltaTime);
	ECheckBoxState GetDrawLaneGraph() const { return bDrawLaneGraph ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; }
	void OnDrawLaneGraphChanged(ECheckBoxState NewState) { bDrawLaneGraph = NewState == ECheckBoxState::Checked; }
	/** DrawDebugLine for every road within DrawRadiusM of the subsystem's current observer (game metres, converted to UE cm). */
	void DrawLaneGraph() const;

	FString GraphPath = TEXT("D:\\HimalayanTruckSim_UE\\scratch\\uk_out\\fin4\\road_graph.json");
	FString LastError;
	bool bDrawLaneGraph = false;
	float DrawRadiusM = 500.0f;
};
