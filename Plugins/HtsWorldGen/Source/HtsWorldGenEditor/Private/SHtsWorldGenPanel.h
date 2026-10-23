#pragma once

#include "CoreMinimal.h"
#include "HtsBuildingGenerate.h"
#include "HtsGenerate.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class IDetailsView;
class SWidgetSwitcher;
class FHtsLogCapture;
class FHtsProjectZip;

/**
 * The dockable "HTS World Generator" panel (Window > Tools > HTS World Generator): generate the roads of a map, see how healthy they are, jump to every defect, import the result into the level.
 *  - Generate runs the real generator on a worker thread; the stages report their progress, Cancel stops at the next stage.
 *  - Overview / Tests / Defects show the result of the run: the acceptance tests with their values, the defect register (where, which stage, why) with a filter; a double click flies the viewport to the defect.
 *  - Settings holds the options (Project Settings > Plugins > HTS World Generator): inputs, the road width slider, the carriageway table.
 *  - Log shows what the plugin writes while it works.
 */
class SHtsWorldGenPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsWorldGenPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SHtsWorldGenPanel() override;

	static const FName TabId;
	static void RegisterTab();
	static void UnregisterTab();
	static void OpenTab();

	/** Saves a picture of the open panel as a PNG (the editor window is not needed on screen): documentation, product page, automated UI checks. False when the panel is not open. */
	static bool CaptureToFile(const FString& File);

private:
	static TWeakPtr<SHtsWorldGenPanel> Live;
	struct FJob;
	struct FBuildJob;
	using FDefectPtr = TSharedPtr<FHtsDefect>;
	using FTestPtr = TSharedPtr<FHtsTestResult>;

	// the work
	void StartGenerate();
	void Cancel();
	void ImportIntoLevel();
	void RunSelfTest();
	void StartBuildings();
	void ImportBuildings();
	void AdoptBuildings();
	void RefreshLists();
	bool IsBuilding() const;
	bool HasBuildings() const;
	void OpenReportFolder();
	void StartZip();
	void CancelZip();
	void OpenZipFolder();
	bool IsZipping() const;
	void ShowMarkers(bool bShow);
	void GoTo(const FHtsDefect& D);
	void AdoptResult();
	EActiveTimerReturnType Poll(double InCurrentTime, float InDeltaTime);

	// what the widgets show
	FText StatusText() const;
	FText OverviewText() const;
	TOptional<float> ProgressValue() const;
	bool IsRunning() const;
	bool HasResult() const;
	void RebuildDefectList();
	void SetTab(int32 Index);
	TSharedRef<SWidget> MakeOverview();
	TSharedRef<SWidget> MakeDefects();
	TSharedRef<SWidget> MakeTests();
	TSharedRef<SWidget> MakeLog();
	TSharedRef<ITableRow> OnGenerateDefectRow(FDefectPtr Item, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<ITableRow> OnGenerateTestRow(FTestPtr Item, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<ITableRow> OnGenerateLogRow(TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& Owner);
	void OnDefectDoubleClick(FDefectPtr Item);
	void OnSearchChanged(const FText& Text);

	TSharedPtr<FHtsProjectZip> Zip;                 // "Create project zip": the whole project as one zip with a progress bar
	FString ZipFolderUsed;
	TSharedPtr<FJob> Job;
	TSharedPtr<FHtsGenerateResult> Result;
	FString LastError;
	FString Stage;
	double Fraction = 0.0;
	double StartedAt = 0.0, FinishedAt = 0.0;
	bool bSelfTestRunning = false;

	// the buildings stage: its own job, result and options (the files the import reads)
	TSharedPtr<FBuildJob> BJob;
	TSharedPtr<FHtsBuildingGenerateResult> BResult;
	FHtsBuildingGenerateOptions BOptions;
	FString BStage, BError;
	double BFraction = 0.0, BStartedAt = 0.0, BFinishedAt = 0.0;

	TArray<FTestPtr> Tests;
	TArray<FDefectPtr> AllDefects, Shown;
	TArray<TSharedPtr<FString>> LogLines;
	int32 LogVersion = -1;
	FString Filter;
	bool bShowBroken = true, bShowVisible = true, bShowMinor = false, bShowNotes = false;

	TSharedPtr<SListView<FDefectPtr>> DefectList;
	TSharedPtr<SListView<FTestPtr>> TestList;
	TSharedPtr<SListView<TSharedPtr<FString>>> LogList;
	TSharedPtr<SWidgetSwitcher> Tabs;
	TSharedPtr<IDetailsView> SettingsView;
	TSharedPtr<FHtsLogCapture> Capture;
	int32 TabIndex = 0;
};
