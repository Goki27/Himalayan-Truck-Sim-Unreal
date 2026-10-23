// UHtsWorldMapWidget: the world map screen as a user widget. It builds no widget tree and needs no Blueprint asset: RebuildWidget returns the Slate screen (SHtsWorldMapView) that paints the map.
// UHtsWorldMapSubsystem::ShowWorldMap creates and shows it; the player closes it with M, Esc or the button, or chooses a start area.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "World/HtsWorldMapSubsystem.h"
#include "HtsWorldMapWidget.generated.h"

class SHtsWorldMapView;

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsWorldMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call before the widget is added to the viewport. */
	void Setup(UHtsWorldMapSubsystem* InSubsystem, EHtsWorldMapMode InMode);
	EHtsWorldMapMode GetMode() const { return Mode; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UHtsWorldMapSubsystem> Subsystem;

	EHtsWorldMapMode Mode = EHtsWorldMapMode::View;
	TSharedPtr<SHtsWorldMapView> View;
};
