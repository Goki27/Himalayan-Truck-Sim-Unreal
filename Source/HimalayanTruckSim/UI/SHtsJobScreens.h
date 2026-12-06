// The working-life screens of the front end in Slate (Docs/UI_SYSTEM.md): the job board, the preparation of the truck, the fuel stop, the delivery statement and the garage with the company's money.
// They read the career through UHtsEconomySubsystem (Jobs/), draw, and send events to the screen flow; they never change the career in any way the economy does not offer.
#pragma once

#include "CoreMinimal.h"
#include "Jobs/Core/HtsJobsGen.h"
#include "UI/SHtsUiRoot.h"

class SBox;
class SEditableText;
class STextBlock;
class SVerticalBox;
class SHtsButton;

class SHtsJobBoard : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsJobBoard) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Esc inside the town filter must still go back (the text field would keep the key). */
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void RebuildList();
	void ShowDetail(const FString& JobId);


	FString Typed;
	int32 SortIndex = 0;
	int32 RegionIndex = 0;   // 0 all, 1..3 the altitude bands of HtsUi::JobMap::TerrainBand + 1
	int32 CargoIndex = 0;    // 0 all, then the cargoes the board holds
	std::vector<std::string> CargoIds;
	FString PlaceFilter;     // the pin the player clicked on the map
	TSharedPtr<class SHtsJobMap> Map;
	bool bUrgentOnly = false;
	FString FocusedId;
	std::vector<HtsJobs::Job> Shown;
	TSharedPtr<SVerticalBox> ListBox;
	TSharedPtr<SBox> DetailBox;
	TSharedPtr<STextBlock> CountText;
	TSharedPtr<SEditableText> FilterBox;
};

class SHtsPrep : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsPrep) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TSharedPtr<SHtsButton> StartButton;
	void Build();
	std::string BuiltFor;   // the id of the job the screen was drawn for: the job is taken by an effect that runs after the screen is made, so the screen draws again when the job arrives
};

class SHtsFuelStop : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsFuelStop) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

class SHtsDelivery : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsDelivery) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** The statement is read and the driver goes on with Enter, not with Esc: nothing here goes "back". */
	virtual bool WantsBack() const override { return false; }

private:
	void Build();
	std::string BuiltFor;   // the job of the statement on the screen: the settlement is made by an effect that runs after the screen is made
};

class SHtsGarage : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsGarage) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	TSharedPtr<SBox> DetailBox;
	FString FocusedTruck;
	bool bRebuild = false;
	void ShowTruck(const FString& TruckId);
};
