// The map of the job board (Docs/UI_SYSTEM.md): the baked relief of the region as a painted base, a pin on every place that has a job, the faint roads of the other jobs, and the road of the chosen job as a glowing line
// that draws itself in, with the two ends named and their altitude. A click on a pin tells the board which place was picked. All geography comes from UI/Core/HtsUiJobMap (places, the baked road paths, real kilometres); this widget only paints.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "UI/Core/HtsUiJobMap.h"

class UHtsUiSubsystem;
struct FSlateBrush;

class SHtsJobMap : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnPlace, const FString&);

	SLATE_BEGIN_ARGS(SHtsJobMap) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
		SLATE_EVENT(FOnPlace, OnPlaceClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The jobs of the list: a pin on each place they touch and a faint line for each route. */
	void SetJobs(const std::vector<HtsJobs::Job>& Shown);
	/** The chosen job (its route glows and its two places are named); nullptr when there is none. */
	void SetSelected(const HtsJobs::Job* Job);
	/** The place the list is filtered to (ringed on the map); empty for none. */
	void SetFilterPlace(const FString& PlaceId) { FilterPlace = PlaceId; }
	/** The pin under a point of the widget (local pixels), as a place id; empty when none. For the mouse and for the tests. */
	FString PlaceAt(const FVector2f& Local) const;
	/** Where a place is on the widget right now (local pixels), for the tests and the frame capture. */
	bool PlaceScreenPos(const FString& PlaceId, FVector2f& Out) const;
	const FString& SelectedFrom() const { return SelFrom; }
	const FString& SelectedTo() const { return SelTo; }
	/** How far the route has drawn itself, 0 .. 1. */
	float RouteProgress() const { return Reveal; }
	/** The tilted relief with real heights (on by default) or the flat painted map; only possible when the heights could be fitted to the places of known altitude. */
	bool Is3D() const { return b3D && ZMax > 0.0; }
	void Set3D(bool bOn) { b3D = bOn; }
	/** Zoom (the wheel) and the 3D chip: for the mouse and for the tests. */
	void ZoomBy(double Notches);
	/** The 2D / 3D switch at the top right of the map: 0 = not on it, 2 = the 2D half, 3 = the 3D half. */
	int32 ChipAt(const FVector2f& Local) const;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	struct FPin
	{
		FString Id, Name;
		HtsUi::JobMap::LatLon At;
		double AltM = -1.0;   // real altitude of the place on the road (Data/Jobs/yards.json); negative when unknown
		int32 Jobs = 0;
	};
	struct FLine
	{
		TArray<HtsUi::JobMap::LatLon> Pts;
		bool bStraight = false;
	};
	struct FView
	{
		double Lat = 29.5, Lon = 79.5, SpanLat = 1.0;   // the centre and the height of what is shown, in degrees of latitude
	};

	void FitTargets(FView& Out) const;
	FVector2f ToScreen(const HtsUi::JobMap::LatLon& P, const FView& V, const FVector2f& Size) const;
	UHtsUiSubsystem* Sys() const { return Host.Get(); }
	double HeightM(const HtsUi::JobMap::LatLon& P) const;   // metres from the relief and the fitted ZMax; 0 when unknown
	void FitHeights();
	TArray<FVector2f> Project(const TArray<HtsUi::JobMap::LatLon>& L, const FView& V, const FVector2f& Size) const;

	TWeakObjectPtr<UHtsUiSubsystem> Host;
	FOnPlace OnPlaceClicked;
	TArray<FPin> Pins;
	TArray<FLine> OtherLines;
	TArray<HtsUi::JobMap::Label> Labels;   // the towns and peaks written on the map (Data/Ui/map_labels.json)
	FLine Chosen;
	FString SelFrom, SelTo, FilterPlace;
	FView Current, Target;
	bool bViewReady = false;
	float Reveal = 0.f;
	double Seconds = 0.0;
	int32 HoverPin = -1;
	bool b3D = true;
	double ZMax = -1.0;       // the height of byte 255 of the relief, fitted to the places of known altitude (FitHeights); negative until then
	double RefM = 0.0;        // the height of the view centre: the 3D lift is measured from it
	bool bFitted = false;
	bool bOverChip = false;
	bool bDown = false, bDragged = false;
	FVector2f DownAt = FVector2f::ZeroVector;
	FVector2f LastSize = FVector2f(1.f, 1.f);
	mutable FSlateBrush ViewBrush;
	FSlateFontInfo FontName, FontSmall;
};
