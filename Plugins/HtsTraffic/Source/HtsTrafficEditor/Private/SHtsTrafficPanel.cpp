#include "SHtsTrafficPanel.h"

#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HtsTrafficSubsystem.h"
#include "LevelEditorViewport.h"
#include "Styling/AppStyle.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "HtsTrafficPanel"

const FName SHtsTrafficPanel::TabId(TEXT("HtsTrafficPanel"));

namespace
{
	const TCHAR* ClassNames[6] = { TEXT("NH"), TEXT("SH"), TEXT("MDR"), TEXT("ODR"), TEXT("VIL"), TEXT("TRK") };
}

UHtsTrafficSubsystem* SHtsTrafficPanel::Subsystem() const
{
	if (!GEditor) return nullptr;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	return World ? World->GetSubsystem<UHtsTrafficSubsystem>() : nullptr;
}

void SHtsTrafficPanel::Construct(const FArguments& InArgs)
{
	TSharedRef<SVerticalBox> Root = SNew(SVerticalBox);

	Root->AddSlot().AutoHeight().Padding(4)
	[
		SNew(STextBlock).Text(this, &SHtsTrafficPanel::StatusText).AutoWrapText(true)
	];

	Root->AddSlot().AutoHeight().Padding(4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(2)
		[ SNew(SButton).Text(LOCTEXT("Load", "Load fin4 graph")).OnClicked(this, &SHtsTrafficPanel::OnLoadGraph) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2)
		[ SNew(SButton).Text(LOCTEXT("Spawn", "Spawn near camera")).OnClicked(this, &SHtsTrafficPanel::OnSpawnHeroRoad) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2)
		[ SNew(SButton).Text(LOCTEXT("Clear", "Clear")).OnClicked(this, &SHtsTrafficPanel::OnClear) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2)
		[ SNew(SButton).Text(this, &SHtsTrafficPanel::PauseLabel).OnClicked(this, &SHtsTrafficPanel::OnTogglePause) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 2, 2, 2)
		[ SNew(SCheckBox).IsChecked(this, &SHtsTrafficPanel::GetDrawLaneGraph).OnCheckStateChanged(this, &SHtsTrafficPanel::OnDrawLaneGraphChanged)
			[ SNew(STextBlock).Text(LOCTEXT("DrawGraph", "Draw lane graph near camera")) ] ]
	];

	TSharedRef<SHorizontalBox> QualityRow = SNew(SHorizontalBox);
	const TPair<const TCHAR*, Hts::QualityLevel> Levels[] = {
		{ TEXT("Low"), Hts::QualityLevel::Low }, { TEXT("Medium"), Hts::QualityLevel::Medium },
		{ TEXT("High"), Hts::QualityLevel::High }, { TEXT("Epic"), Hts::QualityLevel::Epic }
	};
	for (const TPair<const TCHAR*, Hts::QualityLevel>& L : Levels)
	{
		const Hts::QualityLevel Level = L.Value;
		QualityRow->AddSlot().AutoWidth().Padding(2)
		[
			SNew(SButton).Text(FText::FromString(L.Key)).OnClicked(FOnClicked::CreateSP(this, &SHtsTrafficPanel::OnSetQuality, Level))
		];
	}
	Root->AddSlot().AutoHeight().Padding(4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2)[ SNew(STextBlock).Text(LOCTEXT("Quality", "Quality:")) ]
		+ SHorizontalBox::Slot().AutoWidth()[ QualityRow ]
	];

	TSharedRef<SVerticalBox> DensityBox = SNew(SVerticalBox);
	for (int32 I = 0; I < 6; ++I)
	{
		DensityBox->AddSlot().AutoHeight().Padding(2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
			[ SNew(SBox).WidthOverride(50.0f)[ SNew(STextBlock).Text(FText::FromString(ClassNames[I])) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SSpinBox<float>)
				.MinValue(0.0f).MaxValue(20.0f).Delta(0.1f)
				.Value(TAttribute<float>::Create(TAttribute<float>::FGetter::CreateSP(this, &SHtsTrafficPanel::GetDensity, I)))
				.OnValueChanged(SSpinBox<float>::FOnValueChanged::CreateSP(this, &SHtsTrafficPanel::SetDensity, I))
			]
		];
	}
	Root->AddSlot().AutoHeight().Padding(4)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[ SNew(STextBlock).Text(LOCTEXT("Density", "Density by road class (vehicles/km, both directions):")) ]
		+ SVerticalBox::Slot().AutoHeight()[ DensityBox ]
	];

	Root->AddSlot().AutoHeight().Padding(4)
	[
		SNew(STextBlock).Text(this, &SHtsTrafficPanel::CountersText)
	];

	Root->AddSlot().AutoHeight().Padding(4)
	[
		SNew(STextBlock).Text(this, &SHtsTrafficPanel::AssetErrorText).ColorAndOpacity(this, &SHtsTrafficPanel::AssetErrorColor).AutoWrapText(true)
	];

	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[ SNew(SBox).Padding(6)[ Root ] ]
	];

	RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SHtsTrafficPanel::TickSim));
}

FReply SHtsTrafficPanel::OnLoadGraph()
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	if (!Sys) { LastError = TEXT("no editor world / subsystem yet"); return FReply::Handled(); }
	FString Error;
	LastError = Sys->LoadGraph(GraphPath, Error) ? FString() : Error;
	return FReply::Handled();
}

FReply SHtsTrafficPanel::OnSpawnHeroRoad()
{
	if (UHtsTrafficSubsystem* Sys = Subsystem())
	{
		Sys->SpawnOnHeroRoad();
		Sys->SetPaused(false);
	}
	return FReply::Handled();
}

FReply SHtsTrafficPanel::OnClear()
{
	if (UHtsTrafficSubsystem* Sys = Subsystem()) Sys->ClearVehicles();
	return FReply::Handled();
}

FReply SHtsTrafficPanel::OnTogglePause()
{
	if (UHtsTrafficSubsystem* Sys = Subsystem()) Sys->SetPaused(!Sys->IsPaused());
	return FReply::Handled();
}

FReply SHtsTrafficPanel::OnSetQuality(Hts::QualityLevel Level)
{
	if (UHtsTrafficSubsystem* Sys = Subsystem()) Sys->SetQuality(Level);
	return FReply::Handled();
}

FText SHtsTrafficPanel::StatusText() const
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	if (!Sys) return LOCTEXT("NoWorld", "No editor world yet.");
	if (!LastError.IsEmpty()) return FText::FromString(FString::Printf(TEXT("Error: %s"), *LastError));
	if (!Sys->IsLoaded()) return FText::FromString(FString::Printf(TEXT("Not loaded. Path: %s"), *GraphPath));
	return FText::FromString(FString::Printf(TEXT("Loaded: %d roads, %d junctions, %d components, %d dead ends"),
		Sys->RoadCount(), Sys->JunctionCount(), Sys->ComponentCount(), Sys->DeadEndCount()));
}

FText SHtsTrafficPanel::CountersText() const
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	if (!Sys || !Sys->IsLoaded()) return FText::GetEmpty();
	int32 Near = 0, Mid = 0, Far = 0, TNear = 0, TMid = 0, TFar = 0;
	Sys->GetTierCounts(Near, Mid, Far);
	Sys->GetTierTargets(TNear, TMid, TFar);
	const double NearestM = Sys->NearestVehicleDistanceM();
	const FString NearestStr = NearestM < 0.0 ? TEXT("none") : FString::Printf(TEXT("%.0f m"), NearestM);
	// actors/simulated spelled out so an empty viewport is explained (producer feedback: no cars shown, no reason given)
	return FText::FromString(FString::Printf(TEXT("Vehicles: %d (actors: %d, instanced: %d)  |  nearest: %s  |  near %d/%d, mid %d/%d, far %d/%d  |  step %.2f ms"),
		Sys->VehicleCount(), Sys->TierAActorCount(), Sys->MidFarInstanceCount(), *NearestStr, Near, TNear, Mid, TMid, Far, TFar, Sys->LastStepMs()));
}

FText SHtsTrafficPanel::AssetErrorText() const
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	return (Sys && !Sys->LastAssetError.IsEmpty()) ? FText::FromString(Sys->LastAssetError) : FText::GetEmpty();
}

FSlateColor SHtsTrafficPanel::AssetErrorColor() const
{
	return FSlateColor(FLinearColor::Red);
}

FText SHtsTrafficPanel::PauseLabel() const
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	const bool bIsPaused = !Sys || Sys->IsPaused();
	return bIsPaused ? LOCTEXT("Resume", "Resume") : LOCTEXT("Pause", "Pause");
}

float SHtsTrafficPanel::GetDensity(int32 ClassIndex) const
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	double* D = Sys ? Sys->DensityByClass() : nullptr;
	return D ? static_cast<float>(D[ClassIndex]) : 0.0f;
}

void SHtsTrafficPanel::SetDensity(float Value, int32 ClassIndex)
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	double* D = Sys ? Sys->DensityByClass() : nullptr;
	if (D) D[ClassIndex] = Value;
}

TOptional<FVector2D> SHtsTrafficPanel::GetCameraPosM()
{
	if (!GCurrentLevelEditingViewportClient) return TOptional<FVector2D>();
	const FVector CameraCm = GCurrentLevelEditingViewportClient->GetViewLocation();
	return FVector2D(CameraCm.X / 100.0, CameraCm.Y / 100.0);
}

EActiveTimerReturnType SHtsTrafficPanel::TickSim(double InCurrentTime, float InDeltaTime)
{
	// the subsystem now ticks itself (UTickableWorldSubsystem), so a console-driven test runs without this panel open; this
	// timer's own job is feeding it the live observer (the viewport camera here) and driving the optional debug draw.
	if (UHtsTrafficSubsystem* Sys = Subsystem())
	{
		if (const TOptional<FVector2D> CameraM = GetCameraPosM()) Sys->SetObserverPos(*CameraM);
	}
	if (bDrawLaneGraph) DrawLaneGraph();
	return EActiveTimerReturnType::Continue;
}

void SHtsTrafficPanel::DrawLaneGraph() const
{
	UHtsTrafficSubsystem* Sys = Subsystem();
	const Hts::RoadGraph* Graph = Sys ? Sys->GetGraph() : nullptr;
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!Graph || !World) return;

	const FVector2D CameraM = Sys->GetObserverPos();
	const double RadiusSqM = static_cast<double>(DrawRadiusM) * DrawRadiusM;

	for (const Hts::GraphRoad& Road : Graph->Roads)
	{
		const int32 N = Road.N();
		if (N < 2) continue;
		if (FVector2D::DistSquared(FVector2D(Road.X[0], Road.Y[0]), CameraM) > RadiusSqM) continue; // shortcut: checks the road's start station only, not every point along a long road
		for (int32 I = 1; I < N; ++I)
		{
			const FVector A(Road.X[I - 1] * 100.0, Road.Y[I - 1] * 100.0, Road.Z[I - 1] * 100.0);
			const FVector B(Road.X[I] * 100.0, Road.Y[I] * 100.0, Road.Z[I] * 100.0);
			DrawDebugLine(World, A, B, FColor::Green, false, -1.0f, 0, 8.0f);
		}
	}
}

// ==================================================================================================================== the tab

void SHtsTrafficPanel::RegisterTab()
{
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&) -> TSharedRef<SDockTab>
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab).Label(LOCTEXT("TabLabel", "HTS Traffic"))[ SNew(SHtsTrafficPanel) ];
	}))
		.SetDisplayName(LOCTEXT("TabName", "HTS Traffic"))
		.SetTooltipText(LOCTEXT("TabTip", "Loads a road graph, drives the traffic simulation clock, shows tier counts and step cost."))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Outliner"));
}

void SHtsTrafficPanel::UnregisterTab()
{
	if (FSlateApplication::IsInitialized()) FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
}

void SHtsTrafficPanel::OpenTab()
{
	FGlobalTabmanager::Get()->TryInvokeTab(TabId);
}

#undef LOCTEXT_NAMESPACE
