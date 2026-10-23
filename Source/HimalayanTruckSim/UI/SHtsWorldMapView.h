// SHtsWorldMapView: the world map screen in Slate (no Blueprint assets). It paints what HtsWorld::MapModel gives (the outline of India, the region squares, cities, start areas, the truck), forwards the mouse and keys
// to the model, and builds the side panel (what is selected, START HERE, BACK, CLOSE) from ordinary Slate widgets. Docs/WORLD_MAP.md.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/SCompoundWidget.h"
#include "World/HtsWorldMapSubsystem.h"

class APlayerController;
struct FSlateBrush;

class SHtsWorldMapView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsWorldMapView) : _Mode(EHtsWorldMapMode::View) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsWorldMapSubsystem>, Subsystem)
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Controller)
		SLATE_ARGUMENT(EHtsWorldMapMode, Mode)
		/** The player wants the map closed (key M, Esc at the whole of India, the close button). */
		SLATE_EVENT(FSimpleDelegate, OnCloseRequested)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& InMyGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	// what the player did
	void UpdateHover(const FVector2f& Local);
	void ClickAt(const FVector2f& Local);
	void ZoomOut();
	bool CanStart() const;
	void StartSelected();
	FReply OnStartClicked();
	FReply OnBackClicked();
	FReply OnCloseClicked();
	void RequestClose();

	// the texts of the screen
	FString HeaderTitle() const;
	FString HeaderHint() const;
	FString PanelKind() const;
	FString PanelTitle() const;
	FString PanelStatus(FSlateColor& OutColor) const;
	FString PanelBlurb() const;
	FString PanelDetails() const;
	FString StatsLine() const;
	TArray<FString> HoverLines(FLinearColor& OutStatusColor) const;

	UHtsWorldMapSubsystem* Sys() const { return Subsystem.Get(); }

	TWeakObjectPtr<UHtsWorldMapSubsystem> Subsystem;
	TWeakObjectPtr<APlayerController> Controller;
	EHtsWorldMapMode Mode = EHtsWorldMapMode::View;
	FSimpleDelegate OnCloseRequested;

	int32 SelectedRegion = -1;
	int32 SelectedArea = -1;
	HtsWorld::Hit Hover;
	FVector2f MouseLocal = FVector2f::ZeroVector;
	bool bMouseInside = false;
	bool bFocused = false;
	int32 FocusTries = 0;
	double Seconds = 0.0;

	// the truck, when there is one in a level that belongs to a region
	bool bPlayerValid = false;
	HtsWorld::LatLon PlayerPos;
	double PlayerBearing = 0.0;

	TArray<int32> CityOrder;   // cities by population, biggest first (the biggest get their label first)
	FSlateFontInfo FontSmall, FontNormal, FontBold, FontLabel;
	const FSlateBrush* White = nullptr;
};
