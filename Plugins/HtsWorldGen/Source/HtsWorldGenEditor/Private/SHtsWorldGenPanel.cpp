#include "SHtsWorldGenPanel.h"

#include <atomic>

#include "Async/Async.h"
#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "HtsBuildingLibrary.h"
#include "HtsCellImport.h"
#include "HtsProjectZip.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "IDetailsView.h"
#include "LevelEditorViewport.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "PropertyEditorModule.h"
#include "Styling/AppStyle.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "HtsWorldGenPanel"

const FName SHtsWorldGenPanel::TabId(TEXT("HtsWorldGenPanel"));

// ================================================================================================================================================================ the log of the plugin
class FHtsLogCapture : public FOutputDevice
{
public:
	virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Category != TEXT("LogHtsWorldGen")) return;
		FScopeLock L(&Lock);
		Lines.Add(MakeShared<FString>(FString::Printf(TEXT("%s %s"), Verbosity <= ELogVerbosity::Warning ? ::ToString(Verbosity) : TEXT(" "), V)));
		if (Lines.Num() > 800) Lines.RemoveAt(0, 200, EAllowShrinking::No);
		++Version;
	}
	FCriticalSection Lock;
	TArray<TSharedPtr<FString>> Lines;
	int32 Version = 0;
};

struct SHtsWorldGenPanel::FJob
{
	std::atomic<bool> bDone{ false };
	std::atomic<bool> bCancel{ false };
	bool bOk = false;
	FString Error;
	FCriticalSection Lock;
	FString Stage;
	double Fraction = 0.0;
	TSharedPtr<FHtsGenerateResult> Result = MakeShared<FHtsGenerateResult>();
};

struct SHtsWorldGenPanel::FBuildJob
{
	std::atomic<bool> bDone{ false };
	std::atomic<bool> bCancel{ false };
	bool bOk = false;
	FString Error;
	FCriticalSection Lock;
	FString Stage;
	double Fraction = 0.0;
	TSharedPtr<FHtsBuildingGenerateResult> Result = MakeShared<FHtsBuildingGenerateResult>();
	FHtsRoadNetwork Net;                // a copy of the prepared network of the last road run (the buildings stand on it)
};

namespace
{
	std::atomic<bool> GSelfTestRunning{ false };

	FLinearColor SevColor(int32 Sev)
	{
		switch (Sev) { case 3: return FLinearColor(0.90f, 0.20f, 0.20f); case 2: return FLinearColor(0.95f, 0.55f, 0.15f); case 1: return FLinearColor(0.90f, 0.80f, 0.25f); default: return FLinearColor(0.55f, 0.65f, 0.80f); }
	}

	const TCHAR* SevName(int32 Sev) { switch (Sev) { case 3: return TEXT("broken"); case 2: return TEXT("visible"); case 1: return TEXT("minor"); default: return TEXT("note"); } }

	class SDefectRow : public SMultiColumnTableRow<TSharedPtr<FHtsDefect>>
	{
	public:
		SLATE_BEGIN_ARGS(SDefectRow) {}
			SLATE_ARGUMENT(TSharedPtr<FHtsDefect>, Item)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner)
		{
			Item = InArgs._Item;
			SMultiColumnTableRow<TSharedPtr<FHtsDefect>>::Construct(FSuperRowType::FArguments(), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			const FHtsDefect& D = *Item;
			if (Column == TEXT("Sev"))
				return SNew(SBox).Padding(4, 2)[SNew(STextBlock).Text(FText::FromString(SevName(D.Severity))).ColorAndOpacity(SevColor(D.Severity))];
			if (Column == TEXT("Kind")) return SNew(STextBlock).Text(FText::FromString(D.Kind));
			if (Column == TEXT("Stage")) return SNew(STextBlock).Text(FText::FromString(D.Stage));
			if (Column == TEXT("Where")) return SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.0f, %.0f"), D.At.X, D.At.Y)));
			return SNew(STextBlock).Text(FText::FromString(D.Reason)).ToolTipText(FText::FromString(D.Reason));
		}

		TSharedPtr<FHtsDefect> Item;
	};

	class STestRow : public SMultiColumnTableRow<TSharedPtr<FHtsTestResult>>
	{
	public:
		SLATE_BEGIN_ARGS(STestRow) {}
			SLATE_ARGUMENT(TSharedPtr<FHtsTestResult>, Item)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner)
		{
			Item = InArgs._Item;
			SMultiColumnTableRow<TSharedPtr<FHtsTestResult>>::Construct(FSuperRowType::FArguments(), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			const FHtsTestResult& T = *Item;
			if (Column == TEXT("Result"))
				return SNew(SBox).Padding(4, 2)[SNew(STextBlock).Text(FText::FromString(T.bPass ? TEXT("pass") : (T.bCritical ? TEXT("CRITICAL") : TEXT("fail")))).ColorAndOpacity(T.bPass ? FLinearColor(0.45f, 0.8f, 0.45f) : (T.bCritical ? FLinearColor(0.95f, 0.2f, 0.2f) : FLinearColor(0.95f, 0.6f, 0.2f)))];
			if (Column == TEXT("Id")) return SNew(STextBlock).Text(FText::FromString(T.Id));
			if (Column == TEXT("Value")) return SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.2f %s (limit %.2f)"), T.Value, *T.Unit, T.Limit)));
			if (Column == TEXT("Where")) return SNew(STextBlock).Text(FText::FromString(T.Examples)).ToolTipText(FText::FromString(T.Examples));
			return SNew(STextBlock).Text(FText::FromString(T.Name)).ToolTipText(FText::FromString(T.Name));
		}

		TSharedPtr<FHtsTestResult> Item;
	};
}

// ================================================================================================================================================================ the tab
TWeakPtr<SHtsWorldGenPanel> SHtsWorldGenPanel::Live;

void SHtsWorldGenPanel::RegisterTab()
{
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&) -> TSharedRef<SDockTab>
	{
		TSharedRef<SHtsWorldGenPanel> Panel = SNew(SHtsWorldGenPanel);
		Live = Panel;
		return SNew(SDockTab).TabRole(ETabRole::NomadTab).Label(LOCTEXT("TabLabel", "HTS World Generator"))[Panel];
	}))
		.SetDisplayName(LOCTEXT("TabName", "HTS World Generator"))
		.SetTooltipText(LOCTEXT("TabTip", "Builds the roads of a map from its road network, checks them and shows where something is wrong."))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Outliner"));
}

void SHtsWorldGenPanel::UnregisterTab()
{
	if (FSlateApplication::IsInitialized()) FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
}

void SHtsWorldGenPanel::OpenTab()
{
	FGlobalTabmanager::Get()->TryInvokeTab(TabId);
}

bool SHtsWorldGenPanel::CaptureToFile(const FString& File)
{
	const TSharedPtr<SHtsWorldGenPanel> P = Live.Pin();
	if (!P.IsValid()) { UE_LOG(LogHtsWorldGen, Warning, TEXT("panel shot: the panel is not open (Hts.WorldGen.Panel)")); return false; }
	TArray<FColor> Pixels;
	FIntVector Size;
	if (!FSlateApplication::Get().TakeScreenshot(P.ToSharedRef(), Pixels, Size) || Size.X <= 0 || Size.Y <= 0) { UE_LOG(LogHtsWorldGen, Warning, TEXT("panel shot: the panel could not be captured")); return false; }
	for (FColor& C : Pixels) C.A = 255;
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	const bool bOk = FFileHelper::SaveArrayToFile(Png, *File);
	UE_LOG(LogHtsWorldGen, Log, TEXT("panel shot: %dx%d written to %s"), Size.X, Size.Y, *File);
	return bOk;
}

// ================================================================================================================================================================ construction
void SHtsWorldGenPanel::Construct(const FArguments& InArgs)
{
	Capture = MakeShared<FHtsLogCapture>();
	GLog->AddOutputDevice(Capture.Get());

	FPropertyEditorModule& PE = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs DA;
	DA.bAllowSearch = true; DA.bHideSelectionTip = true; DA.NameAreaSettings = FDetailsViewArgs::HideNameArea; DA.bShowOptions = false;
	SettingsView = PE.CreateDetailView(DA);
	SettingsView->SetObject(GetMutableDefault<UHtsWorldGenSettings>());

	auto Button = [this](const FText& Label, const FText& Tip, TFunction<void()> Fn, TFunction<bool()> Enabled) -> TSharedRef<SWidget>
	{
		return SNew(SButton).Text(Label).ToolTipText(Tip).OnClicked_Lambda([Fn]() { Fn(); return FReply::Handled(); }).IsEnabled_Lambda([Enabled]() { return Enabled(); }).ContentPadding(FMargin(10, 4));
	};
	auto TabButton = [this](const FText& Label, int32 Index) -> TSharedRef<SWidget>
	{
		return SNew(SCheckBox).Style(&FAppStyle::Get().GetWidgetStyle<FCheckBoxStyle>("ToggleButtonCheckbox")).IsChecked_Lambda([this, Index]() { return TabIndex == Index ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, Index](ECheckBoxState) { SetTab(Index); }).Padding(FMargin(14, 4))[SNew(STextBlock).Text(Label)];
	};

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(10, 10, 10, 4)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Title", "HTS World Generator")).Font(FAppStyle::GetFontStyle("BoldFont"))]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Sub", "Road network to road meshes: carve the terrain, build junctions, bridges and tunnels, check every result.")).ColorAndOpacity(FSlateColor::UseSubduedForeground())]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(10, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("Gen", "Generate roads"), LOCTEXT("GenTip", "Builds the roads of the network file on the carved terrain (a few minutes for the whole map)."), [this]() { StartGenerate(); }, [this]() { return !IsRunning(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("Cancel", "Cancel"), LOCTEXT("CancelTip", "Stops at the end of the current stage."), [this]() { Cancel(); }, [this]() { return IsRunning(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("Import", "Import into level"), LOCTEXT("ImportTip", "Creates the road cell meshes and actors of the last result in the open level."), [this]() { ImportIntoLevel(); }, [this]() { return HasResult() && !IsRunning(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("Show", "Show defects in level"), LOCTEXT("ShowTip", "Draws a marker at every defect that the filter lets through."), [this]() { ShowMarkers(true); }, [this]() { return HasResult(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("Hide", "Hide markers"), LOCTEXT("HideTip", "Removes the markers."), [this]() { ShowMarkers(false); }, []() { return true; })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("Self", "Run self test"), LOCTEXT("SelfTip", "Builds about a hundred small test maps (junctions, bends, tunnels, water, broken data) and checks the result. The report is in Saved/HtsWorldGen/selftest."), [this]() { RunSelfTest(); }, []() { return !GSelfTestRunning.load(); })]
			+ SHorizontalBox::Slot().AutoWidth()[Button(LOCTEXT("Folder", "Open report folder"), LOCTEXT("FolderTip", "Opens the folder with the defect register and the test reports."), [this]() { OpenReportFolder(); }, []() { return true; })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(10, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(STextBlock).Text(LOCTEXT("BuildingsLabel", "Buildings")).Font(FAppStyle::GetFontStyle("BoldFont"))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("GenB", "Generate buildings"), LOCTEXT("GenBTip", "Sets houses, shops and market stalls down along the roads of the places of the map with their real footprints: clear of roads, junction surfaces, water, landmarks and the cut and fill faces of the road carve, never overlapping, front to the road, varied in size and wall colour. Uses the prepared network and the carved ground of the last road run (files in the Settings tab)."), [this]() { StartBuildings(); }, [this]() { return !IsRunning() && !IsBuilding(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("ImpB", "Import buildings into level"), LOCTEXT("ImpBTip", "Creates the instanced building actors of the last buildings result in the open level (folder Villages, one actor per cell and tier) and replaces the old ones."), [this]() { ImportBuildings(); }, [this]() { return HasBuildings() && !IsBuilding(); })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(10, 4)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SProgressBar).Percent_Raw(this, &SHtsWorldGenPanel::ProgressValue)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[SNew(STextBlock).Text_Raw(this, &SHtsWorldGenPanel::StatusText)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(STextBlock).Text(LOCTEXT("ZipLabel", "Project zip")).Font(FAppStyle::GetFontStyle("BoldFont"))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("ZipGo", "Create project zip"), LOCTEXT("ZipGoTip", "Collects every file of the project that the engine does not rebuild (Content, Data, Plugins with their sources, Source, Config, Docs, Tools) and writes them into one zip that you can hand to the team. At the end the zip is listed again and its files are counted against the list, so nothing is missed. Left out: Intermediate, DerivedDataCache, solution files, and by default Binaries, Saved and .git (Settings > Project zip). The folder is Settings > Project zip, by default ../zips next to the project."), [this]() { StartZip(); }, [this]() { return !IsZipping(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(LOCTEXT("ZipCancel", "Cancel zip"), LOCTEXT("ZipCancelTip", "Stops the zip and deletes the partial file."), [this]() { CancelZip(); }, [this]() { return IsZipping(); })]
				+ SHorizontalBox::Slot().AutoWidth()[Button(LOCTEXT("ZipFolder", "Open zip folder"), LOCTEXT("ZipFolderTip", "Opens the folder the zips are written to."), [this]() { OpenZipFolder(); }, []() { return true; })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SProgressBar).Percent_Lambda([this]() -> TOptional<float> { return Zip.IsValid() ? Zip->Progress() : TOptional<float>(0.0f); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return FText::FromString(Zip.IsValid() ? Zip->Status() : FString(TEXT("Create project zip writes the whole project into one zip and checks that nothing is missing."))); })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(10, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[TabButton(LOCTEXT("TOverview", "Overview"), 0)]
			+ SHorizontalBox::Slot().AutoWidth()[TabButton(LOCTEXT("TDefects", "Defects"), 1)]
			+ SHorizontalBox::Slot().AutoWidth()[TabButton(LOCTEXT("TTests", "Tests"), 2)]
			+ SHorizontalBox::Slot().AutoWidth()[TabButton(LOCTEXT("TSettings", "Settings"), 3)]
			+ SHorizontalBox::Slot().AutoWidth()[TabButton(LOCTEXT("TLog", "Log"), 4)]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(10, 4, 10, 10)
		[
			SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(6)
			[
				SAssignNew(Tabs, SWidgetSwitcher).WidgetIndex_Lambda([this]() { return TabIndex; })
				+ SWidgetSwitcher::Slot()[MakeOverview()]
				+ SWidgetSwitcher::Slot()[MakeDefects()]
				+ SWidgetSwitcher::Slot()[MakeTests()]
				+ SWidgetSwitcher::Slot()[SettingsView.ToSharedRef()]
				+ SWidgetSwitcher::Slot()[MakeLog()]
			]
		]
	];
	RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SHtsWorldGenPanel::Poll));
}

SHtsWorldGenPanel::~SHtsWorldGenPanel()
{
	if (Job.IsValid()) Job->bCancel = true;
	if (Capture.IsValid() && GLog) GLog->RemoveOutputDevice(Capture.Get());
}

void SHtsWorldGenPanel::SetTab(int32 Index) { TabIndex = Index; }

// ================================================================================================================================================================ the tabs
TSharedRef<SWidget> SHtsWorldGenPanel::MakeOverview()
{
	return SNew(SScrollBox) + SScrollBox::Slot().Padding(8)[SNew(STextBlock).Text_Raw(this, &SHtsWorldGenPanel::OverviewText).AutoWrapText(true)];
}

TSharedRef<SWidget> SHtsWorldGenPanel::MakeDefects()
{
	auto Check = [this](const FText& Label, bool* Flag) -> TSharedRef<SWidget>
	{
		return SNew(SCheckBox).IsChecked_Lambda([Flag]() { return *Flag ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; }).OnCheckStateChanged_Lambda([this, Flag](ECheckBoxState S) { *Flag = S == ECheckBoxState::Checked; RebuildDefectList(); })
			[SNew(STextBlock).Text(Label).Margin(FMargin(4, 0, 12, 0))];
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Check(LOCTEXT("FBroken", "broken"), &bShowBroken)]
			+ SHorizontalBox::Slot().AutoWidth()[Check(LOCTEXT("FVisible", "visible"), &bShowVisible)]
			+ SHorizontalBox::Slot().AutoWidth()[Check(LOCTEXT("FMinor", "minor"), &bShowMinor)]
			+ SHorizontalBox::Slot().AutoWidth()[Check(LOCTEXT("FNotes", "notes"), &bShowNotes)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SSearchBox).HintText(LOCTEXT("Search", "kind, stage or words of the reason")).OnTextChanged(this, &SHtsWorldGenPanel::OnSearchChanged)]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SAssignNew(DefectList, SListView<FDefectPtr>).ListItemsSource(&Shown).OnGenerateRow(this, &SHtsWorldGenPanel::OnGenerateDefectRow).OnMouseButtonDoubleClick(this, &SHtsWorldGenPanel::OnDefectDoubleClick)
			.HeaderRow(SNew(SHeaderRow)
				+ SHeaderRow::Column("Sev").DefaultLabel(LOCTEXT("CSev", "Severity")).FixedWidth(80)
				+ SHeaderRow::Column("Kind").DefaultLabel(LOCTEXT("CKind", "Kind")).FixedWidth(110)
				+ SHeaderRow::Column("Stage").DefaultLabel(LOCTEXT("CStage", "Stage")).FixedWidth(80)
				+ SHeaderRow::Column("Where").DefaultLabel(LOCTEXT("CWhere", "x, y (m)")).FixedWidth(110)
				+ SHeaderRow::Column("Reason").DefaultLabel(LOCTEXT("CReason", "What is wrong and why")).FillWidth(1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Text(LOCTEXT("DefectHint", "Double click a line to fly the viewport to the spot.")).ColorAndOpacity(FSlateColor::UseSubduedForeground())];
}

TSharedRef<SWidget> SHtsWorldGenPanel::MakeTests()
{
	return SAssignNew(TestList, SListView<FTestPtr>).ListItemsSource(&Tests).OnGenerateRow(this, &SHtsWorldGenPanel::OnGenerateTestRow)
		.HeaderRow(SNew(SHeaderRow)
			+ SHeaderRow::Column("Result").DefaultLabel(LOCTEXT("TCResult", "Result")).FixedWidth(90)
			+ SHeaderRow::Column("Id").DefaultLabel(LOCTEXT("TCId", "Test")).FixedWidth(50)
			+ SHeaderRow::Column("Name").DefaultLabel(LOCTEXT("TCName", "What is checked")).FillWidth(1.0f)
			+ SHeaderRow::Column("Value").DefaultLabel(LOCTEXT("TCValue", "Measured")).FixedWidth(220)
			+ SHeaderRow::Column("Where").DefaultLabel(LOCTEXT("TCWhere", "First offenders")).FillWidth(0.6f));
}

TSharedRef<SWidget> SHtsWorldGenPanel::MakeLog()
{
	return SAssignNew(LogList, SListView<TSharedPtr<FString>>).ListItemsSource(&LogLines).OnGenerateRow(this, &SHtsWorldGenPanel::OnGenerateLogRow);
}

TSharedRef<ITableRow> SHtsWorldGenPanel::OnGenerateDefectRow(FDefectPtr Item, const TSharedRef<STableViewBase>& Owner) { return SNew(SDefectRow, Owner).Item(Item); }
TSharedRef<ITableRow> SHtsWorldGenPanel::OnGenerateTestRow(FTestPtr Item, const TSharedRef<STableViewBase>& Owner) { return SNew(STestRow, Owner).Item(Item); }

TSharedRef<ITableRow> SHtsWorldGenPanel::OnGenerateLogRow(TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<TSharedPtr<FString>>, Owner)[SNew(STextBlock).Text(FText::FromString(*Item)).Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))];
}

void SHtsWorldGenPanel::OnDefectDoubleClick(FDefectPtr Item) { if (Item.IsValid()) GoTo(*Item); }

void SHtsWorldGenPanel::OnSearchChanged(const FText& Text)
{
	Filter = Text.ToString();
	RebuildDefectList();
}

// ================================================================================================================================================================ state
bool SHtsWorldGenPanel::IsRunning() const { return Job.IsValid() && !Job->bDone; }
bool SHtsWorldGenPanel::IsBuilding() const { return BJob.IsValid() && !BJob->bDone; }
bool SHtsWorldGenPanel::HasBuildings() const { return BResult.IsValid() && BError.IsEmpty() && BResult->Result.Acceptance.Tests.Num() > 0; }
bool SHtsWorldGenPanel::HasResult() const { return Result.IsValid() && Result->Cells.IsValid(); }

TOptional<float> SHtsWorldGenPanel::ProgressValue() const
{
	if (IsBuilding()) return static_cast<float>(FMath::Clamp(BFraction, 0.0, 1.0));
	if (IsRunning()) return static_cast<float>(FMath::Clamp(Fraction, 0.0, 1.0));
	return HasResult() ? TOptional<float>(1.0f) : TOptional<float>(0.0f);
}

FText SHtsWorldGenPanel::StatusText() const
{
	if (IsBuilding()) return FText::FromString(FString::Printf(TEXT("Buildings: %s ... %.0f s"), *BStage, FPlatformTime::Seconds() - BStartedAt));
	if (!BError.IsEmpty() && !IsRunning()) return FText::FromString(FString::Printf(TEXT("Buildings stopped: %s"), *BError));
	if (IsRunning()) return FText::FromString(FString::Printf(TEXT("%s ... %.0f s"), *Stage, FPlatformTime::Seconds() - StartedAt));
	if (!LastError.IsEmpty()) return FText::FromString(FString::Printf(TEXT("Stopped: %s"), *LastError));
	if (HasResult()) return FText::FromString(FString::Printf(TEXT("Done in %.0f s. %d tests failed, %d of them critical; %d defects in the register."), FinishedAt - StartedAt, Result->Acceptance.Failed(), Result->Acceptance.CriticalFailed(), Result->Quality.Defects.Num()));
	return LOCTEXT("Ready", "Ready. Press Generate roads. The inputs and the road width are in Settings.");
}

FText SHtsWorldGenPanel::OverviewText() const
{
	FString BuildingsText;
	if (HasBuildings())
	{
		const FHtsBuildingResult& B = BResult->Result;
		int32 Sev[4] = { 0, 0, 0, 0 };
		for (const FHtsDefect& D : B.Quality.Defects) ++Sev[FMath::Clamp(D.Severity, 0, 3)];
		BuildingsText = FString::Printf(TEXT("\nBuildings: %s\nAcceptance tests of the buildings: %d, %d failed (%d critical); %d entries in the register (%d broken, %d visible, %d minor, %d notes). Result file: %s\n"),
			*B.Stats.ToString(), B.Acceptance.Tests.Num(), B.Acceptance.Failed(), B.Acceptance.CriticalFailed(), B.Quality.Defects.Num(), Sev[3], Sev[2], Sev[1], Sev[0], *BOptions.OutFile);
	}
	if (!HasResult() && !BuildingsText.IsEmpty()) return FText::FromString(BuildingsText);
	if (!HasResult()) return LOCTEXT("NoResult", "No result yet.\n\nPress Generate roads. The road network file, the ground and the road width are set in the Settings tab (Project Settings > Plugins > HTS World Generator).");
	const FHtsGenerateResult& R = *Result;
	const FHtsMesherStats& M = R.MeshStats;
	int32 Sev[4] = { 0, 0, 0, 0 };
	for (const FHtsDefect& D : R.Quality.Defects) ++Sev[FMath::Clamp(D.Severity, 0, 3)];
	FString S;
	{
		// the report card first: the defect register is the plugin's own list of what is wrong, it has to reach zero (producer, 2026-10-21: "it should be perfect, that is why we build it")
		const int32 Open = Sev[3] + Sev[2] + Sev[1];
		if (R.Acceptance.Failed() == 0 && Open == 0) S += TEXT("PERFECT: every acceptance test passes and the defect register is empty.\n\n");
		else S += FString::Printf(TEXT("NOT PERFECT YET: %d of %d acceptance tests fail, %d defects in the register (%d broken, %d visible, %d minor). The list below is what the plugin still has to fix - in the generator, not by hand in the level.\n\n"), R.Acceptance.Failed(), R.Acceptance.Tests.Num(), Open, Sev[3], Sev[2], Sev[1]);
	}
	S += FString::Printf(TEXT("Roads built: %d (%.1f km), junctions %d, junction surfaces %d of %d, dead-end turning areas %d, bridges %d, tunnels %d\n\n"), R.Prepared.Roads.Num(), R.Prepared.TotalKm(), R.Prepared.Junctions.Num(), M.PadsBuilt, M.Pads, M.DeadEndPads, M.Bridges, M.Tunnels);
	S += FString::Printf(TEXT("Structures: %d tunnels (%d of them planned from deep cuts, %.0f m; the others come from the data), %d portals with %d wing walls, %d bridges; %d bridge or tunnel ends in the open were linked to a road\n\n"), M.Tunnels, R.TunnelPlan.Tunnels, R.TunnelPlan.Metres, M.Tunnel.Portals, M.Tunnel.WingWalls, M.Bridges, M.Link.DeckLinked);
	S += FString::Printf(TEXT("What the plugin did to the data: %d roads widened to the class minimum, %d free ends joined to a road, %d decks over water, %d viaduct decks over stacked legs, %d crossings given a node, %d bridges or tunnels continue a road without a junction surface, %d road ends took the height of a structure\n\n"), M.Widened, M.Linked, M.WaterDecks, M.StackDecks, M.Crossings, M.StructureJoints, M.StructureRamps);
	S += FString::Printf(TEXT("Repairs of the input: %s\n\n"), *M.Input.ToString());
	S += FString::Printf(TEXT("Acceptance tests: %d, %d passed, %d failed (%d critical)\n"), R.Acceptance.Tests.Num(), R.Acceptance.Tests.Num() - R.Acceptance.Failed(), R.Acceptance.Failed(), R.Acceptance.CriticalFailed());
	S += FString::Printf(TEXT("Defect register: %d entries - %d broken, %d visible, %d minor, %d notes\n\n"), R.Quality.Defects.Num(), Sev[3], Sev[2], Sev[1], Sev[0]);
	S += FString::Printf(TEXT("Mesh: %d cells, %d triangles. Carved ground written to %s\n"), R.Cells->CellCount(), R.Cells->TriangleCount(), *FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_cpp.r16")));
	return FText::FromString(S + BuildingsText);
}

void SHtsWorldGenPanel::RebuildDefectList()
{
	Shown.Reset();
	for (const FDefectPtr& D : AllDefects)
	{
		const bool bSev = (D->Severity >= 3 && bShowBroken) || (D->Severity == 2 && bShowVisible) || (D->Severity == 1 && bShowMinor) || (D->Severity <= 0 && bShowNotes);
		if (!bSev) continue;
		if (!Filter.IsEmpty() && !D->Kind.Contains(Filter) && !D->Stage.Contains(Filter) && !D->Reason.Contains(Filter)) continue;
		Shown.Add(D);
	}
	if (DefectList.IsValid()) DefectList->RequestListRefresh();
}

void SHtsWorldGenPanel::RefreshLists()
{
	Tests.Reset(); AllDefects.Reset();
	if (HasResult() && LastError.IsEmpty())
	{
		for (const FHtsTestResult& T : Result->Acceptance.Tests) Tests.Add(MakeShared<FHtsTestResult>(T));
		for (const FHtsDefect& D : Result->Quality.Defects) AllDefects.Add(MakeShared<FHtsDefect>(D));
	}
	if (HasBuildings())
	{
		for (const FHtsTestResult& T : BResult->Result.Acceptance.Tests) Tests.Add(MakeShared<FHtsTestResult>(T));
		for (const FHtsDefect& D : BResult->Result.Quality.Defects) AllDefects.Add(MakeShared<FHtsDefect>(D));
	}
	RebuildDefectList();
	if (TestList.IsValid()) TestList->RequestListRefresh();
}

void SHtsWorldGenPanel::AdoptResult()
{
	Result = Job->Result;
	LastError = Job->bOk ? FString() : Job->Error;
	FinishedAt = FPlatformTime::Seconds();
	if (Job->bOk)
	{
		Result->Quality.SortWorstFirst();
		SetTab(0);
	}
	RefreshLists();
}

void SHtsWorldGenPanel::AdoptBuildings()
{
	BResult = BJob->Result;
	BError = BJob->bOk ? FString() : BJob->Error;
	BFinishedAt = FPlatformTime::Seconds();
	if (BJob->bOk) SetTab(0);
	RefreshLists();
}

EActiveTimerReturnType SHtsWorldGenPanel::Poll(double, float)
{
	if (BJob.IsValid())
	{
		if (BJob->bDone)
		{
			AdoptBuildings();
			BJob.Reset();
		}
		else
		{
			FScopeLock L(&BJob->Lock);
			BStage = BJob->Stage; BFraction = BJob->Fraction;
		}
	}
	if (Job.IsValid())
	{
		if (Job->bDone)
		{
			AdoptResult();
			Job.Reset();
		}
		else
		{
			FScopeLock L(&Job->Lock);
			Stage = Job->Stage; Fraction = Job->Fraction;
		}
	}
	if (Capture.IsValid())
	{
		FScopeLock L(&Capture->Lock);
		if (Capture->Version != LogVersion)
		{
			LogVersion = Capture->Version;
			LogLines = Capture->Lines;
			if (LogList.IsValid()) { LogList->RequestListRefresh(); if (LogLines.Num()) LogList->RequestScrollIntoView(LogLines.Last()); }
		}
	}
	return EActiveTimerReturnType::Continue;
}

// ================================================================================================================================================================ the work
void SHtsWorldGenPanel::StartGenerate()
{
	if (IsRunning()) return;
	Job = MakeShared<FJob>();
	LastError.Reset();
	Stage = TEXT("Starting");
	Fraction = 0.0;
	StartedAt = FPlatformTime::Seconds();
	FHtsGenerateOptions Opt = FHtsGenerator::DefaultOptions();
	Opt.bCheck = true;
	TSharedPtr<FJob> J = Job;
	Opt.OnProgress = [J](const TCHAR* S, double F) { FScopeLock L(&J->Lock); J->Stage = S; J->Fraction = F; };
	Opt.Cancel = &J->bCancel;
	Async(EAsyncExecution::ThreadPool, [J, Opt]()
	{
		FString Err;
		J->bOk = FHtsGenerator::Run(Opt, *J->Result, Err);
		J->Error = Err;
		J->bDone = true;
	});
}

void SHtsWorldGenPanel::Cancel()
{
	if (Job.IsValid()) Job->bCancel = true;
	if (BJob.IsValid()) BJob->bCancel = true;
}

void SHtsWorldGenPanel::StartBuildings()
{
	if (IsRunning() || IsBuilding()) return;
	BJob = MakeShared<FBuildJob>();
	BError.Reset();
	BStage = TEXT("Starting");
	BFraction = 0.0;
	BStartedAt = FPlatformTime::Seconds();
	FHtsBuildingGenerateOptions Opt = FHtsBuildingGenerator::DefaultOptions();
	TSharedPtr<FBuildJob> J = BJob;
	if (HasResult()) { J->Net = Result->Prepared; Opt.NetworkIn = &J->Net; }          // the roads of the last run: no need to read the network file again
	BOptions = Opt;
	Opt.OnProgress = [J](const TCHAR* S, double F) { FScopeLock L(&J->Lock); J->Stage = S; J->Fraction = F; };
	Opt.Cancel = &J->bCancel;
	Async(EAsyncExecution::ThreadPool, [J, Opt]()
	{
		FString Err;
		J->bOk = FHtsBuildingGenerator::Run(Opt, *J->Result, Err);
		J->Error = Err;
		J->bDone = true;
	});
}

void SHtsWorldGenPanel::ImportBuildings()
{
	if (!HasBuildings()) return;
	FString Err;
	const int32 N = FHtsBuildingImporter::Import(BOptions.OutFile, BOptions.KitsFile, TEXT("Villages"), 500.0, Err);
	if (N < 0) { UE_LOG(LogHtsWorldGen, Error, TEXT("panel: buildings not imported: %s"), *Err); }
	else { UE_LOG(LogHtsWorldGen, Log, TEXT("panel: %d buildings imported into the level"), N); }
}

void SHtsWorldGenPanel::ImportIntoLevel()
{
	if (!HasResult()) return;
	FScopedSlowTask Slow(1.0f, LOCTEXT("Importing", "Importing the road cells into the level ..."));
	Slow.MakeDialog();
	const int32 N = FHtsCellImporter::Import(*Result->Cells, FHtsImportSettings());
	UE_LOG(LogHtsWorldGen, Log, TEXT("panel: %d road cell meshes imported into the level"), N);
}

void SHtsWorldGenPanel::RunSelfTest()
{
	if (GSelfTestRunning.exchange(true)) return;
	SetTab(4);
	Async(EAsyncExecution::ThreadPool, []()
	{
		HtsCommands::RunTask(TEXT("SelfTest"), TEXT("-NoTransforms"));
		GSelfTestRunning = false;
	});
}

void SHtsWorldGenPanel::OpenReportFolder()
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	FPlatformProcess::ExploreFolder(*Dir);
}

bool SHtsWorldGenPanel::IsZipping() const { return Zip.IsValid() && Zip->IsRunning(); }

void SHtsWorldGenPanel::StartZip()
{
	if (IsZipping()) return;
	const UHtsWorldGenSettings* S = GetDefault<UHtsWorldGenSettings>();
	ZipFolderUsed = S->ZipFolder.Path.IsEmpty() ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../zips")) : FPaths::ConvertRelativePathToFull(S->ZipFolder.Path);
	FHtsZipOptions O;
	O.RootDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	O.ZipFile = FHtsProjectZip::DefaultZipFile(ZipFolderUsed);
	O.bIncludeBinaries = S->bZipIncludeBinaries;
	O.bIncludeGit = S->bZipIncludeGit;
	O.bIncludeSaved = S->bZipIncludeSaved;
	O.bStoreOnly = S->bZipStoreOnly;
	Zip = MakeShared<FHtsProjectZip>();
	Zip->Start(O);
}

void SHtsWorldGenPanel::CancelZip() { if (Zip.IsValid()) Zip->Cancel(); }

void SHtsWorldGenPanel::OpenZipFolder()
{
	const FString Dir = ZipFolderUsed.IsEmpty() ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../zips")) : ZipFolderUsed;
	IFileManager::Get().MakeDirectory(*Dir, true);
	FPlatformProcess::ExploreFolder(*Dir);
}

void SHtsWorldGenPanel::ShowMarkers(bool bShow)
{
	if (!GEditor) return;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return;
	FlushPersistentDebugLines(World);
	if (!bShow) return;
	int32 N = 0;
	for (const FDefectPtr& D : Shown)
	{
		if (++N > 600) break;
		DrawDebugSphere(World, FVector(D->At.X * 100.0, D->At.Y * 100.0, D->At.Z * 100.0), 250.0f, 10, SevColor(D->Severity).ToFColor(true), true, -1.0f, 0, 8.0f);
	}
}

void SHtsWorldGenPanel::GoTo(const FHtsDefect& D)
{
	if (!GEditor) return;
	const FVector Loc(D.At.X * 100.0, D.At.Y * 100.0, D.At.Z * 100.0);
	for (FLevelEditorViewportClient* VC : GEditor->GetLevelViewportClients())
	{
		if (!VC || !VC->IsPerspective()) continue;
		const FVector Cam = Loc + FVector(0.0, 3200.0, 2400.0);
		VC->SetViewLocation(Cam);
		VC->SetViewRotation((Loc - Cam).Rotation());
		VC->Invalidate();
		break;
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("panel: %s at (%.0f, %.0f, %.0f): %s"), *D.Kind, D.At.X, D.At.Y, D.At.Z, *D.Reason);
}

#undef LOCTEXT_NAMESPACE
