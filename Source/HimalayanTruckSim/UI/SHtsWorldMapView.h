// SHtsWorldMapView: the world map screen in Slate (no Blueprint assets). It shows the whole of India, opened slightly zoomed in on Uttarakhand, and the map can be moved (drag) and zoomed (wheel, buttons).
// The start areas are pins in the style of the city choice of Euro Truck Simulator 2: a dot on the town, a card with its name, the altitude of the start and what you drive there; a click selects, START HERE confirms.
// It paints what HtsWorld::MapModel gives (the land of India and its neighbours, the region squares, cities, pins, the truck), forwards the mouse and keys to the model, and builds the side panel and the zoom buttons from ordinary Slate widgets.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Rendering/RenderingCommon.h"
#include "Widgets/SCompoundWidget.h"
#include "World/HtsWorldMapSubsystem.h"

class APlayerController;
class SHtsButton;
struct FSlateBrush;

class SHtsWorldMapView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsWorldMapView) : _Mode(EHtsWorldMapMode::View) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsWorldMapSubsystem>, Subsystem)
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Controller)
		SLATE_ARGUMENT(EHtsWorldMapMode, Mode)
		/** The player wants the map closed (key M, Esc at the home view, the close button). */
		SLATE_EVENT(FSimpleDelegate, OnCloseRequested)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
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
	/** The keyboard and the gamepad pick the start towns one after the other (Dir +1 / -1). */
	void CycleArea(int32 Dir);
	/** A text of the front end's table (Hindi or English), or the fallback when the table is not there. */
	FString MapT(const char* Key, const TCHAR* Fallback) const;
	void GoHome();
	void GoWorld();
	void ZoomBy(double Factor);
	bool CanStart() const;
	void StartSelected();
	FReply OnStartClicked();
	FReply OnZoomInClicked();
	FReply OnZoomOutClicked();
	FReply OnHomeClicked();
	FReply OnWorldClicked();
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
	/** The two lines of a pin card of a start area: its name, and "Start at <altitude of the start> m" with what you drive there (or why the area is locked). */
	void CardLines(int32 AreaIndex, FString& OutName, FString& OutInfo, bool& bOutOpen) const;
	TArray<FString> HoverLines(FLinearColor& OutStatusColor) const;
	FVector2f MeasureCard() const;

	UHtsWorldMapSubsystem* Sys() const { return Subsystem.Get(); }

	TWeakObjectPtr<UHtsWorldMapSubsystem> Subsystem;
	TWeakObjectPtr<APlayerController> Controller;
	EHtsWorldMapMode Mode = EHtsWorldMapMode::View;
	FSimpleDelegate OnCloseRequested;

	int32 SelectedRegion = -1;
	int32 SelectedArea = -1;
	HtsWorld::Hit Hover;
	FVector2f MouseLocal = FVector2f::ZeroVector;
	FVector2f DragStart = FVector2f::ZeroVector;
	FVector2f DragLast = FVector2f::ZeroVector;
	bool bMouseInside = false;
	bool bLeftDown = false;
	bool bDragging = false;
	bool bFocused = false;
	bool bCenteredOnPlayer = false;
	TSharedPtr<SHtsButton> StartButton;
	bool bOpened = false;      // the opening zoom has been started
	int32 FocusTries = 0;
	double Seconds = 0.0;

	// the truck, when there is one in a level that belongs to a region
	bool bPlayerValid = false;
	HtsWorld::LatLon PlayerPos;
	double PlayerBearing = 0.0;

	TArray<int32> CityOrder;   // cities by population, biggest first (the biggest get their label first)
	TSet<int32> PinTowns;      // cities that a pin stands on (the pin names them)
	FVector2f LastMapSize = FVector2f::ZeroVector;
	FSlateFontInfo FontSmall, FontNormal, FontBold, FontLabel, FontCard;
	const FSlateBrush* White = nullptr;
	mutable TArray<TArray<TArray<SlateIndex>>> IndexCache;   // per ring and level: the triangles of the fill in the index type of Slate, made when first drawn
};
