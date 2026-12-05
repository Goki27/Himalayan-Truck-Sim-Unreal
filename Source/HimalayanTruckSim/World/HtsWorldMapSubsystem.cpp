#include "World/HtsWorldMapSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UI/HtsWorldMapWidget.h"
#include "World/HtsProgressSave.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsWorldMap, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarHtsAlwaysChooseStart(TEXT("hts.World.AlwaysChooseStart"), 1,
		TEXT("1: every start of the game shows the map to choose the start area (until the main menu has a Continue button); 0: a career that has a start area continues at its last position."), ECVF_Default);

	std::string WorldMapUtf8(const FString& S)
	{
		const FTCHARToUTF8 Conv(*S);
		return std::string(Conv.Get(), static_cast<size_t>(Conv.Length()));
	}

	std::string WorldMapUtf8(FName N)
	{
		return WorldMapUtf8(N.ToString());
	}

	FString WorldMapFromUtf8(const std::string& S)
	{
		const FUTF8ToTCHAR Conv(S.c_str(), static_cast<int32>(S.size()));   // not null-terminated: the length goes with it
		return FString(Conv.Length(), Conv.Get());
	}
}

UHtsWorldMapSubsystem* UHtsWorldMapSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHtsWorldMapSubsystem>() : nullptr;
}

void UHtsWorldMapSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadData();
	if (bReady) LoadProgress();
}

void UHtsWorldMapSubsystem::Deinitialize()
{
	CloseWorldMap();
	if (bReady) SaveProgress();
	Super::Deinitialize();
}

bool UHtsWorldMapSubsystem::ReadProjectFile(const TCHAR* RelativePath, std::string& OutText) const
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), RelativePath))) return false;
	OutText = WorldMapUtf8(Text);
	return true;
}

void UHtsWorldMapSubsystem::LoadData()
{
	bReady = false;
	LoadProblem.Empty();
	std::string WorldText, RulesText, Error;
	if (!ReadProjectFile(TEXT("Data/World/world_map.json"), WorldText))
	{
		LoadProblem = TEXT("Data/World/world_map.json cannot be read");
	}
	else if (!HtsWorld::LoadWorldMap(WorldText, Data, Error))
	{
		LoadProblem = WorldMapFromUtf8(Error);
	}
	else if (!ReadProjectFile(TEXT("Data/World/progress_rules.json"), RulesText))
	{
		LoadProblem = TEXT("Data/World/progress_rules.json cannot be read");
	}
	else if (!Rules.Load(RulesText, Error))
	{
		LoadProblem = WorldMapFromUtf8(Error);
	}
	else
	{
		for (const std::string& P : HtsWorld::ValidateRules(Data, Rules)) LoadProblem += WorldMapFromUtf8(P) + TEXT("\n");
	}
	if (!LoadProblem.IsEmpty())
	{
		UE_LOG(LogHtsWorldMap, Error, TEXT("The world map data is unusable: %s"), *LoadProblem);
		return;
	}

	// the outline of India: the Survey of India depiction of the Natural Earth India point-of-view file (a cut with India and its neighbours), nothing else draws the land
	std::string GeoJson;
	if (!ReadProjectFile(*WorldMapFromUtf8(Data.OutlineFile), GeoJson)) LoadProblem = WorldMapFromUtf8(Data.OutlineFile) + TEXT(" cannot be read (the outline of India)");
	else if (!HtsWorld::LoadOutline(Data, GeoJson, Error)) LoadProblem = WorldMapFromUtf8(Error);
	if (!LoadProblem.IsEmpty())
	{
		UE_LOG(LogHtsWorldMap, Error, TEXT("The world map has no outline of India: %s"), *LoadProblem);
		return;
	}

	Model.Init(Data);
	bReady = true;
	UE_LOG(LogHtsWorldMap, Log, TEXT("World map: %d regions, %d start areas, %d cities, %d stats, %d rules; outline of India with %d polygons and %d neighbours."), static_cast<int32>(Data.Regions.size()), static_cast<int32>(Data.Areas.size()),
		static_cast<int32>(Data.Cities.size()), static_cast<int32>(Rules.Stats.size()), static_cast<int32>(Rules.Rules.size()), static_cast<int32>(Data.Outline.size()), static_cast<int32>(Data.Neighbours.size()));
}

void UHtsWorldMapSubsystem::LoadProgress()
{
	Progress = Rules.NewState();
	if (UGameplayStatics::DoesSaveGameExist(UHtsProgressSave::SlotName(), 0))
	{
		if (const UHtsProgressSave* Save = Cast<UHtsProgressSave>(UGameplayStatics::LoadGameFromSlot(UHtsProgressSave::SlotName(), 0)))
		{
			HtsWorld::ProgressState Loaded;
			std::string Error;
			if (HtsWorld::ProgressState::FromJson(WorldMapUtf8(Save->Payload), Loaded, Error))
			{
				Progress = Loaded;
				for (const HtsWorld::StatDef& D : Rules.Stats)
					if (!Progress.Stats.count(D.Id)) Progress.Stats[D.Id] = D.Start;   // a stat that a later version added starts at its start value
			}
			else
			{
				UE_LOG(LogHtsWorldMap, Warning, TEXT("The progress save cannot be read (%s): a new career starts."), *WorldMapFromUtf8(Error));
			}
		}
	}
	HtsWorld::RefreshUnlocks(Data, Rules, Progress);
}

void UHtsWorldMapSubsystem::BeginDraftCareer()
{
	if (!bReady || bDraft) return;
	DraftBackup = Progress;
	bDraftBackupStarted = bStartChosenThisSession;
	Progress = Rules.NewState();
	bStartChosenThisSession = false;
	bDraft = true;
	HtsWorld::RefreshUnlocks(Data, Rules, Progress);
}

void UHtsWorldMapSubsystem::CommitDraftCareer()
{
	if (!bDraft) return;
	bDraft = false;
	SaveProgress();
}

void UHtsWorldMapSubsystem::AbortDraftCareer()
{
	if (!bDraft) return;
	Progress = DraftBackup;
	bStartChosenThisSession = bDraftBackupStarted;
	bDraft = false;
}

void UHtsWorldMapSubsystem::SaveProgress()
{
	if (!bReady || bDraft) return;   // a draft career is not written until it is committed
	UHtsProgressSave* Save = Cast<UHtsProgressSave>(UGameplayStatics::CreateSaveGameObject(UHtsProgressSave::StaticClass()));
	if (!Save) return;
	Save->Payload = WorldMapFromUtf8(Progress.ToJson());
	if (!UGameplayStatics::SaveGameToSlot(Save, UHtsProgressSave::SlotName(), 0))
	{
		UE_LOG(LogHtsWorldMap, Warning, TEXT("The progress could not be saved."));
	}
}

void UHtsWorldMapSubsystem::ResetProgress()
{
	if (!bReady) return;
	Progress = Rules.NewState();
	bStartChosenThisSession = false;
	HtsWorld::RefreshUnlocks(Data, Rules, Progress);
	SaveProgress();
}

void UHtsWorldMapSubsystem::RefreshAndSave()
{
	const std::vector<std::string> Added = HtsWorld::RefreshUnlocks(Data, Rules, Progress);
	for (const std::string& Id : Added) OnUnlocked.Broadcast(FName(*WorldMapFromUtf8(Id)));
	if (!Added.empty()) SaveProgress();
}

bool UHtsWorldMapSubsystem::IsAreaUnlocked(FName AreaId) const
{
	const int32 I = bReady ? Data.FindArea(WorldMapUtf8(AreaId)) : -1;
	return I >= 0 && HtsWorld::AreaStatus(Data, Rules, Progress, I).bAvailable;
}

bool UHtsWorldMapSubsystem::IsRegionUnlocked(FName RegionId) const
{
	const int32 I = bReady ? Data.FindRegion(WorldMapUtf8(RegionId)) : -1;
	return I >= 0 && HtsWorld::RegionStatus(Data, Rules, Progress, I).bAvailable;
}

bool UHtsWorldMapSubsystem::UnlockArea(FName AreaId)
{
	if (!bReady) return false;
	const std::string Id = WorldMapUtf8(AreaId);
	if (Data.FindArea(Id) < 0 && Data.FindRegion(Id) < 0) return false;
	if (Progress.AddUnlocked(Id))
	{
		OnUnlocked.Broadcast(AreaId);
		SaveProgress();
	}
	return true;
}

void UHtsWorldMapSubsystem::SetStat(FName Stat, double Value)
{
	if (!bReady) return;
	Progress.Stats[WorldMapUtf8(Stat)] = Value;
	RefreshAndSave();
}

void UHtsWorldMapSubsystem::AddToStat(FName Stat, double Delta)
{
	if (bReady) SetStat(Stat, Progress.Stat(WorldMapUtf8(Stat)) + Delta);
}

double UHtsWorldMapSubsystem::GetStat(FName Stat) const
{
	return Progress.Stat(WorldMapUtf8(Stat));
}

bool UHtsWorldMapSubsystem::SelectStart(FName AreaId)
{
	if (!bReady) return false;
	const std::string Id = WorldMapUtf8(AreaId);
	const int32 I = Data.FindArea(Id);
	if (I < 0 || !HtsWorld::AreaStatus(Data, Rules, Progress, I).bAvailable)
	{
		UE_LOG(LogHtsWorldMap, Warning, TEXT("Start area %s cannot be chosen (unknown or not open)."), *AreaId.ToString());
		return false;
	}
	const HtsWorld::StartArea& A = Data.Areas[static_cast<size_t>(I)];
	Progress.SelectedStart = Id;
	Progress.CurrentRegion = A.Region;
	Progress.bHasLastPosition = true;   // the career begins at the spot of the area
	Progress.LastRegion = A.Region;
	Progress.LastLevel = A.Map;
	Progress.LastX = A.X;
	Progress.LastY = A.Y;
	Progress.LastZ = A.Z;
	Progress.LastYawDeg = A.YawDeg;
	bStartChosenThisSession = true;
	SaveProgress();
	UE_LOG(LogHtsWorldMap, Log, TEXT("The career starts at %s (%s)."), *WorldMapFromUtf8(A.Name), *AreaId.ToString());
	OnStartSelected.Broadcast(AreaId);
	return true;
}

FString UHtsWorldMapSubsystem::GetCreditsText() const
{
	FString Out;
	for (const std::string& Line : Data.Credits) Out += (Out.IsEmpty() ? FString() : FString(TEXT("\n"))) + WorldMapFromUtf8(Line);
	return Out;
}

FName UHtsWorldMapSubsystem::GetSelectedStart() const
{
	return Progress.SelectedStart.empty() ? NAME_None : FName(*WorldMapFromUtf8(Progress.SelectedStart));
}

FName UHtsWorldMapSubsystem::GetCurrentRegion() const
{
	return Progress.CurrentRegion.empty() ? NAME_None : FName(*WorldMapFromUtf8(Progress.CurrentRegion));
}

bool UHtsWorldMapSubsystem::NeedsStartChoice() const
{
	if (!bReady || bStartChosenThisSession) return false;
	return CVarHtsAlwaysChooseStart.GetValueOnGameThread() != 0 || Progress.SelectedStart.empty();
}

bool UHtsWorldMapSubsystem::GetSpawnTransform(FVector& OutLocationCm, FRotator& OutRotation) const
{
	if (!bReady) return false;
	double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0;
	if (Data.LastPositionFits(Progress))
	{
		X = Progress.LastX;
		Y = Progress.LastY;
		Z = Progress.LastZ;
		Yaw = Progress.LastYawDeg;
	}
	else
	{
		const int32 I = Data.FindArea(Progress.SelectedStart);
		if (I < 0) return false;
		const HtsWorld::StartArea& A = Data.Areas[static_cast<size_t>(I)];
		X = A.X;
		Y = A.Y;
		Z = A.Z;
		Yaw = A.YawDeg;
	}
	OutLocationCm = FVector(X * 100.0, Y * 100.0, Z * 100.0);   // game metres to centimetres
	OutRotation = FRotator(0.0, Yaw, 0.0);
	return true;
}

int32 UHtsWorldMapSubsystem::FindRegionOfWorld(const UWorld* ForWorld) const
{
	if (!bReady || !ForWorld) return -1;
	const FString Package = UWorld::RemovePIEPrefix(ForWorld->GetOutermost()->GetName());
	return Data.RegionOfLevel(WorldMapUtf8(Package), Progress.SelectedStart);
}

bool UHtsWorldMapSubsystem::OpenGameMap(UObject* WorldContext)
{
	if (!bReady || !WorldContext) return false;
	const int32 RI = Data.FindRegion(Progress.CurrentRegion);
	if (RI < 0) return false;
	const int32 AI = Data.FindArea(Progress.SelectedStart);
	const std::string Level = AI >= 0 && Data.Areas[static_cast<size_t>(AI)].Region == Progress.CurrentRegion ? Data.LevelOf(Progress.SelectedStart) : Data.Regions[static_cast<size_t>(RI)].Map;
	if (Level.empty()) return false;
	if (FindRegionOfWorld(WorldContext->GetWorld()) == RI) return true;   // this level is the one: the game mode puts the truck at the spawn spot
	bTravelled = true;
	UGameplayStatics::OpenLevel(WorldContext, FName(*WorldMapFromUtf8(Level)));
	return true;
}

void UHtsWorldMapSubsystem::ReportPlayerPosition(const UWorld* ForWorld, const FVector& LocationCm, float YawDeg)
{
	const int32 RI = FindRegionOfWorld(ForWorld);
	if (RI < 0) return;
	Progress.bHasLastPosition = true;
	Progress.LastRegion = Data.Regions[static_cast<size_t>(RI)].Id;
	const int32 AI = Data.FindArea(Progress.SelectedStart);
	Progress.LastLevel = AI >= 0 ? Data.Areas[static_cast<size_t>(AI)].Map : std::string();
	Progress.CurrentRegion = Progress.LastRegion;
	Progress.LastX = LocationCm.X / 100.0;
	Progress.LastY = LocationCm.Y / 100.0;
	Progress.LastZ = LocationCm.Z / 100.0;
	Progress.LastYawDeg = YawDeg;
}

UHtsWorldMapWidget* UHtsWorldMapSubsystem::ShowWorldMap(APlayerController* Controller, EHtsWorldMapMode Mode)
{
	if (!Controller || !Controller->IsLocalController()) return nullptr;
	CloseWorldMap();
	UHtsWorldMapWidget* Widget = CreateWidget<UHtsWorldMapWidget>(Controller, UHtsWorldMapWidget::StaticClass());
	if (!Widget) return nullptr;
	Widget->Setup(this, Mode);
	Widget->AddToViewport(1000);
	OpenWidget = Widget;

	// the screen takes the mouse; a key it does not use still reaches the game, so the truck keeps driving and key M closes the map again
	FInputModeGameAndUI Input;
	Input.SetWidgetToFocus(Widget->TakeWidget());
	Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Input.SetHideCursorDuringCapture(false);
	Controller->SetInputMode(Input);
	Controller->SetShowMouseCursor(true);
	SaveProgress();
	return Widget;
}

void UHtsWorldMapSubsystem::CloseWorldMap()
{
	if (!OpenWidget) return;
	UHtsWorldMapWidget* Widget = OpenWidget;
	OpenWidget = nullptr;
	APlayerController* Controller = Widget->GetOwningPlayer();
	Widget->RemoveFromParent();
	if (Controller)
	{
		Controller->SetInputMode(FInputModeGameOnly());
		Controller->SetShowMouseCursor(false);
	}
}

#if !UE_BUILD_SHIPPING
namespace
{
	UHtsWorldMapSubsystem* WorldMapDebugSubsystem(UWorld* W)
	{
		UHtsWorldMapSubsystem* S = UHtsWorldMapSubsystem::Get(W);
		if (!S)
		{
			UE_LOG(LogHtsWorldMap, Warning, TEXT("No world map subsystem here."));
		}
		return S;
	}

	FAutoConsoleCommandWithWorldAndArgs GHtsWorldMapCmdMap(TEXT("hts.World.Map"), TEXT("Shows the world map like key M does."), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
	{
		if (UHtsWorldMapSubsystem* S = WorldMapDebugSubsystem(W)) S->ShowWorldMap(W ? W->GetFirstPlayerController() : nullptr, EHtsWorldMapMode::View);
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsWorldMapCmdStat(TEXT("hts.World.SetStat"), TEXT("hts.World.SetStat <stat> <value>: sets a stat of the career (reputation, licence, money, deliveries, km_driven) and opens what it reaches."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (Args.Num() < 2)
		{
			UE_LOG(LogHtsWorldMap, Warning, TEXT("usage: hts.World.SetStat <stat> <value>"));
			return;
		}
		if (UHtsWorldMapSubsystem* S = WorldMapDebugSubsystem(W)) S->SetStat(FName(*Args[0]), FCString::Atod(*Args[1]));
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsWorldMapCmdUnlock(TEXT("hts.World.Unlock"), TEXT("hts.World.Unlock <area or region id>: opens it for good."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogHtsWorldMap, Warning, TEXT("usage: hts.World.Unlock <id>"));
			return;
		}
		if (UHtsWorldMapSubsystem* S = WorldMapDebugSubsystem(W))
		{
			UE_LOG(LogHtsWorldMap, Log, TEXT("Unlock %s: %s"), *Args[0], S->UnlockArea(FName(*Args[0])) ? TEXT("done") : TEXT("unknown id"));
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsWorldMapCmdStart(TEXT("hts.World.Start"), TEXT("hts.World.Start <area id>: chooses the start area like the world map does and opens its level."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		UHtsWorldMapSubsystem* S = Args.Num() >= 1 ? WorldMapDebugSubsystem(W) : nullptr;
		if (S && S->SelectStart(FName(*Args[0]))) UE_LOG(LogHtsWorldMap, Log, TEXT("Start %s: done"), *Args[0]);
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsWorldMapCmdReset(TEXT("hts.World.Reset"), TEXT("Starts a new career: stats at their start values, nothing unlocked, no start area chosen (the save is overwritten)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
	{
		if (UHtsWorldMapSubsystem* S = WorldMapDebugSubsystem(W)) S->ResetProgress();
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsWorldMapCmdDump(TEXT("hts.World.Dump"), TEXT("Writes the progress of the career (the save text) to the log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
	{
		if (UHtsWorldMapSubsystem* S = WorldMapDebugSubsystem(W))
		{
			UE_LOG(LogHtsWorldMap, Log, TEXT("%s"), *WorldMapFromUtf8(S->GetProgress().ToJson()));
		}
	}));
}
#endif
