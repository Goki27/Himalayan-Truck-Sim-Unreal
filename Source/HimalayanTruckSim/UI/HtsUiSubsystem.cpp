#include "UI/HtsUiSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Debugging/SlateDebugging.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/Core/HtsWorldJson.h"
#include "Widgets/SNullWidget.h"
#include "UI/Core/HtsUiFile.h"
#include "UI/Core/HtsUiStart.h"
#include "UI/Core/HtsUiVehBindings.h"
#include "Input/HtsInputDevices.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "CommonActivatableWidget.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/HtsCommonUi.h"
#if !UE_BUILD_SHIPPING
#include "UI/HtsDevSpotMenu.h"
#endif
#include "UI/HtsUiDiskFs.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "UI/HtsUiStyle.h"
#include "UI/SHtsJobScreens.h"
#include "UI/SHtsMenuScreens.h"
#include "UI/SHtsSettingsScreen.h"
#include "UI/SHtsUiRoot.h"
#include "Vehicle/HtsTruckPawn.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "World/HtsWorldMapSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsUi, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarHtsUiApplyInEditor(TEXT("hts.Ui.ApplyInEditor"), 0,
		TEXT("1: the settings screen also changes the engine's scalability, volume and window while running inside the editor (off by default: a Play-in-Editor session must not change the editor)."), ECVF_Default);

	using FUiSubFileSystem = FHtsUiDiskFs;

	TAutoConsoleVariable<int32> CVarHtsUiFrontEnd(TEXT("hts.Ui.FrontEnd"), 1,
		TEXT("1 (default): the game starts with the main menu. 0: it starts straight in the truck at the spot of the drive arguments (scripted drives, tests)."), ECVF_Default);

	TAutoConsoleVariable<int32> CVarHtsUiCommon(TEXT("hts.Ui.Common"), 0,
		TEXT("1: the screens of the front end stand on CommonUI's activatable stack (back, input config, focus from its action router; needs the CommonGameViewportClient). 0 (default until proven in real Play): the plain Slate root."), ECVF_Default);

	FString UiSubSettingsPath()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Hts"), TEXT("settings.json")));
	}

	FString UiSubProfilePath()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Hts"), TEXT("profile.json")));
	}

	bool UiSubReadProjectFile(const TCHAR* Relative, std::string& OutText)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), Relative))) return false;
		OutText = HtsUiStyle::ToUtf8(Text);
		return true;
	}

	const char* const UiSubScreenNames[] = { "Boot", "MainMenu", "Settings", "Credits", "ProfileSelect", "ProfileCreate", "WorldMap", "Hub", "JobBoard", "Prep", "Garage", "Loading", "Drive", "Pause", "Delivery" };
}

// ------------------------------------------------------------------------------------------------ the root widget

void UHtsUiRootWidget::Setup(UHtsUiSubsystem* InSubsystem)
{
	Subsystem = InSubsystem;
}

TSharedRef<SWidget> UHtsUiRootWidget::RebuildWidget()
{
	TWeakObjectPtr<UHtsUiSubsystem> Weak(Subsystem);
	Root = SNew(SHtsUiRoot).Host(Weak);
	return SNew(SDPIScaler).DPIScale_Lambda([Weak]() { const UHtsUiSubsystem* S = Weak.Get(); return S ? static_cast<float>(S->GetSettings().Access.UiScale) : 1.f; })
		[
			Root.ToSharedRef()
		];
}

void UHtsUiRootWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Root.Reset();
}

UCommonActivatableWidgetStack* UHtsUiRootWidget::GetScreenStack()
{
	if (!ScreenStack) ScreenStack = NewObject<UCommonActivatableWidgetStack>(this, NAME_None, RF_Transient);
	return ScreenStack;
}

void UHtsUiRootWidget::ClearScreenStack()
{
	if (ScreenStack) ScreenStack->ClearWidgets();
}

// ------------------------------------------------------------------------------------------------ the subsystem

UHtsUiSubsystem* UHtsUiSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHtsUiSubsystem>() : nullptr;
}

bool UHtsUiSubsystem::FrontEndWanted()
{
	bool bDirect = false;
	std::string Args;
#if !UE_BUILD_SHIPPING
	bDirect = FParse::Param(FCommandLine::Get(), TEXT("HtsDirectDrive"));
	UiSubReadProjectFile(TEXT("Data/Generated/ue_drive_args.json"), Args);   // scripted and recorded drives say so here (front_end, script, route, keys): HtsUiStart.h
#endif
	return HtsUi::ShouldStartFrontEnd(CVarHtsUiFrontEnd.GetValueOnAnyThread() != 0, bDirect, Args);
}

void UHtsUiSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Economy = Collection.InitializeDependency<UHtsEconomySubsystem>();
	UHtsInputDevices* Devices = Collection.InitializeDependency<UHtsInputDevices>();
	Super::Initialize(Collection);
	if (Devices) DeviceEventHandle = Devices->OnDeviceEvent.AddUObject(this, &UHtsUiSubsystem::OnDeviceEvent);
#if !UE_BUILD_SHIPPING
	HtsDevMenu::Start();   // the developer's jump menu (DEV button, F10): its own ticker, with or without the UI data
#endif
	LoadData();
	if (!bReady)
	{
		UE_LOG(LogHtsUi, Error, TEXT("The UI data is unusable, the old screens stay: %s"), *LoadProblem);
		return;
	}
	Bindings.Init(HtsUi::ToBindingDefaults(HtsVeh::Bindings()));
	LoadSettings();
	for (const std::string& P : Bindings.SetOverrides(Settings.Controls.Bindings)) UE_LOG(LogHtsUi, Warning, TEXT("Controls: %s"), *HtsUiStyle::FromUtf8(P));
	ApplyAllSettings();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UHtsUiSubsystem::TickFrame), 0.f);
	if (Economy) Economy->OnEvent.AddUObject(this, &UHtsUiSubsystem::OnEconomyEvent);
	HtsUi::SetCueSink([this](HtsUi::Cue C) { FireCue(C); });   // the widgets know no subsystem: they emit through this sink
	UE_LOG(LogHtsUi, Log, TEXT("UI ready: %d texts (en + hi), language %s, %d presets."), static_cast<int32>(Strings.Size()), *FString(HtsUi::LangCode(Settings.Language.Language)), static_cast<int32>(Presets.Count()));
}

UHtsInputDevices* UHtsUiSubsystem::GetInputDevices() const
{
	if (InputDevicesForTest) return InputDevicesForTest;
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UHtsInputDevices>() : nullptr;
}

void UHtsUiSubsystem::OnDeviceEvent(bool bConnected, const FString& Name)
{
	Notify(bConnected ? "input.event.connected" : "input.event.lost", { Name }, bConnected ? HtsUi::NoteKind::Success : HtsUi::NoteKind::Warning, 0, 4.0, 1.0);
}

void UHtsUiSubsystem::InitializeForTesting()
{
	LoadData();
	if (!bReady) return;
	Bindings.Init(HtsUi::ToBindingDefaults(HtsVeh::Bindings()));
	Settings = HtsUi::Settings();
	HtsUiStyle::SetTextScale(static_cast<float>(Settings.Access.TextScale));
}

void UHtsUiSubsystem::Deinitialize()
{
	if (UHtsInputDevices* Devices = GetGameInstance() ? GetGameInstance()->GetSubsystem<UHtsInputDevices>() : nullptr) Devices->OnDeviceEvent.Remove(DeviceEventHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
#if !UE_BUILD_SHIPPING
	HtsDevMenu::Stop();
#endif
	HtsUi::SetCueSink(nullptr);
	if (InputLog.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(InputLog);
	InputLog.Reset();
	if (bSettingsDirty) SaveSettingsNow();
	RemoveMenuCamera();
	if (UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this))
	{
		Map->OnStartSelected.RemoveDynamic(this, &UHtsUiSubsystem::OnStartSelectedByMap);
		Map->OnChooseBackRequested.Remove(ChooseBackHandle);
	}
	if (RootWidget) RootWidget->RemoveFromParent();
	Super::Deinitialize();
}

void UHtsUiSubsystem::LoadData()
{
	bReady = false;
	LoadProblem.Empty();
	std::string Text, Error;
	if (!UiSubReadProjectFile(TEXT("Data/Ui/strings.json"), Text)) LoadProblem = TEXT("Data/Ui/strings.json cannot be read");
	else if (!Strings.Load(Text, Error)) LoadProblem = HtsUiStyle::FromUtf8(Error);
	else if (!UiSubReadProjectFile(TEXT("Data/Ui/graphics_presets.json"), Text)) LoadProblem = TEXT("Data/Ui/graphics_presets.json cannot be read");
	else if (!Presets.Load(Text, Error)) LoadProblem = HtsUiStyle::FromUtf8(Error);
	if (!LoadProblem.IsEmpty()) return;
	for (const std::string& P : Strings.Problems()) UE_LOG(LogHtsUi, Warning, TEXT("Texts: %s"), *HtsUiStyle::FromUtf8(P));
	{
		std::string PathText;
		std::vector<std::string> PathProblems;
		if (UiSubReadProjectFile(TEXT("Data/Ui/menu_paths.json"), PathText)) MenuPaths = HtsUi::FlyPathsFromJson(PathText, PathProblems);
		else PathProblems.push_back("Data/Ui/menu_paths.json cannot be read: the menu camera stands still");
		for (const std::string& P : PathProblems) UE_LOG(LogHtsUi, Warning, TEXT("Menu camera: %s"), *HtsUiStyle::FromUtf8(P));
	}
	bReady = true;
}

// ------------------------------------------------------------------------------------------------ texts

FString UHtsUiSubsystem::T(const char* Key) const
{
	return HtsUiStyle::FromUtf8(Strings.Get(Key, Settings.Language.Language));
}

FString UHtsUiSubsystem::TF(const char* Key, const TArray<FString>& Args) const
{
	std::vector<std::string> A;
	for (const FString& S : Args) A.push_back(HtsUiStyle::ToUtf8(S));
	return HtsUiStyle::FromUtf8(Strings.Format(Key, Settings.Language.Language, A));
}

FString UHtsUiSubsystem::Rupees(double Amount) const
{
	return HtsUiStyle::FromUtf8(HtsUi::FormatRupees(Amount, Settings.Language.Language, Settings.Language.bDevanagariDigits));
}

FString UHtsUiSubsystem::Km(double Kilometres) const
{
	return HtsUiStyle::FromUtf8(HtsUi::FormatKm(Kilometres, Settings.Language.Language, Settings.Language.bDevanagariDigits));
}

FString UHtsUiSubsystem::Duration(double Minutes) const
{
	return HtsUiStyle::FromUtf8(HtsUi::FormatDuration(Minutes, Settings.Language.Language, Settings.Language.bDevanagariDigits));
}

FString UHtsUiSubsystem::Digits(const FString& Text) const
{
	if (!Settings.Language.bDevanagariDigits || Settings.Language.Language != HtsUi::Lang::Hi) return Text;
	return HtsUiStyle::FromUtf8(HtsUi::ToDevanagariDigits(HtsUiStyle::ToUtf8(Text)));
}

// ------------------------------------------------------------------------------------------------ settings

void UHtsUiSubsystem::ApplyLanguageSwitch()
{
#if !UE_BUILD_SHIPPING
	// a recorded run in Hindi without touching the player's file: -HtsLang=hi (or en)
	FString Code;
	HtsUi::Lang L = Settings.Language.Language;
	if (FParse::Value(FCommandLine::Get(), TEXT("HtsLang="), Code) && HtsUi::ParseLang(HtsUiStyle::ToUtf8(Code), L))
	{
		LangOfFile = Settings.Language.Language;
		Settings.Language.Language = L;
		bLangOverridden = true;
	}
#endif
	HtsUiStyle::SetSerifDisplay(Settings.Language.Language == HtsUi::Lang::En);
}

void UHtsUiSubsystem::LoadSettings()
{
	FUiSubFileSystem Fs;
	const std::string Path = HtsUiStyle::ToUtf8(UiSubSettingsPath());
	const HtsUi::LoadResult R = HtsUi::LoadTextSafely(Fs, Path, HtsUi::SettingsTextIsUsable);
	Settings = HtsUi::Settings();
	if (!R.bOk)
	{
		for (const std::string& N : R.Notes) UE_LOG(LogHtsUi, Warning, TEXT("Settings file: %s"), *HtsUiStyle::FromUtf8(N));
		if (!R.Notes.empty()) bSettingsDirty = true;   // damaged: the defaults are written over it (the damaged copy was kept)
		ApplyLanguageSwitch();
		return;
	}
	HtsUi::SettingsLoad Loaded = HtsUi::SettingsFromJson(R.Text);
	for (const std::string& P : Loaded.Problems) UE_LOG(LogHtsUi, Warning, TEXT("Settings: %s"), *HtsUiStyle::FromUtf8(P));
	Settings = Loaded.Value;
	if (R.Source != HtsUi::LoadSource::Main) bSettingsDirty = true;
	ApplyLanguageSwitch();
}

void UHtsUiSubsystem::SaveSettingsNow()
{
	bSettingsDirty = false;
	Settings.Controls.Bindings = Bindings.Overrides();
	FUiSubFileSystem Fs;
	HtsUi::Settings ToSave = Settings;
	if (bLangOverridden) ToSave.Language.Language = LangOfFile;   // the switch is for this run only
	const HtsUi::SaveResult R = HtsUi::SaveTextSafely(Fs, HtsUiStyle::ToUtf8(UiSubSettingsPath()), HtsUi::SettingsToJson(ToSave), 2, HtsUi::SettingsTextIsUsable);
	for (const std::string& W : R.Warnings) UE_LOG(LogHtsUi, Warning, TEXT("Settings save: %s"), *HtsUiStyle::FromUtf8(W));
	if (!R.bOk)
	{
		UE_LOG(LogHtsUi, Error, TEXT("The settings could not be saved: %s"), *HtsUiStyle::FromUtf8(R.Error));
		Notify("settings.problem_save", TArray<FString>(), HtsUi::NoteKind::Warning, 5, 6.0, 30.0);
		bSettingsDirty = true;
		SaveAt = ClockSeconds + 30.0;   // try again later, not every frame
	}
}

void UHtsUiSubsystem::SettingsEdited(EHtsUiSettingsPart Part)
{
	switch (Part)
	{
	case EHtsUiSettingsPart::Graphics: ApplyGraphics(); break;
	case EHtsUiSettingsPart::Audio: ApplyAudio(); break;
	case EHtsUiSettingsPart::Access: ApplyAccess(); break;
	case EHtsUiSettingsPart::Language: ApplyLanguage(); break;
	case EHtsUiSettingsPart::Gameplay: ApplyGameplay(); break;
	default: break;
	}
	bSettingsDirty = true;
	SaveAt = ClockSeconds + 0.8;   // a slider drag changes the value many times: one save after it settles
}

void UHtsUiSubsystem::BindingsEdited()
{
	Settings.Controls.Bindings = Bindings.Overrides();
	bSettingsDirty = true;
	SaveAt = ClockSeconds + 0.3;
	OnBindingsChanged.Broadcast();
}

FKey UHtsUiSubsystem::GetEffectiveKey(const FString& ActionName, HtsUi::BindSlot Slot) const
{
	const std::string Name = Bindings.Effective(HtsUiStyle::ToUtf8(ActionName), Slot);
	return Name.empty() ? FKey() : FKey(*HtsUiStyle::FromUtf8(Name));
}

float UHtsUiSubsystem::GetBusVolume(const FString& Bus) const
{
	const HtsUi::AudioSettings& A = Settings.Audio;
	double V = 1.0;
	if (Bus == TEXT("engine")) V = A.Engine;
	else if (Bus == TEXT("world")) V = A.World;
	else if (Bus == TEXT("music")) V = A.Music;
	else if (Bus == TEXT("ui")) V = A.Ui;
	else if (Bus == TEXT("voice")) V = A.Voice;
	return static_cast<float>(FMath::Clamp(A.Master * V, 0.0, 1.0));
}

void UHtsUiSubsystem::ApplyAllSettings()
{
	ApplyAccess();
	ApplyAudio();
	ApplyGraphics();
	ApplyLanguage();
	ApplyGameplay();
}

void UHtsUiSubsystem::ApplyGameplay()
{
	AHtsTruckPawn::SetMirrorsEnabled(Settings.Gameplay.bMirrors);   // the console variable hts.Mirrors
	if (IConsoleVariable* Tilt = IConsoleManager::Get().FindConsoleVariable(TEXT("hts.MapTilt"))) Tilt->Set(Settings.Gameplay.bMapTilt ? 1 : 0, ECVF_SetByGameSetting);   // the mini map of the HUD
}

void UHtsUiSubsystem::ApplyGraphics()
{
	if (GIsEditor && CVarHtsUiApplyInEditor.GetValueOnGameThread() == 0) return;
	for (const HtsUi::EngineCommand& C : HtsUi::GraphicsToEngineCommands(Settings.Graphics))
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*HtsUiStyle::FromUtf8(C.Name))) V->Set(*HtsUiStyle::FromUtf8(C.Value), ECVF_SetByGameSetting);
		else UE_LOG(LogHtsUi, Verbose, TEXT("Console variable %s does not exist"), *HtsUiStyle::FromUtf8(C.Name));
	}
	// one line per application: what the run really uses (a run's log says its quality level; 30 Oct: the fog grid, shadows and sky ran at High while the numbers said Epic)
	FString Levels;
	for (const TCHAR* Name : { TEXT("sg.ViewDistanceQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.ShadingQuality") })
		if (const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) Levels += FString::Printf(TEXT("%s=%d "), Name + 3, V->GetInt());
	const IConsoleVariable* FogGrid = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog.GridPixelSize"));
	UE_LOG(LogHtsUi, Log, TEXT("Graphics applied (preset %d): effective %sfog grid %d px, render scale %d %%"), Settings.Graphics.Preset, *Levels, FogGrid ? FogGrid->GetInt() : 0, Settings.Graphics.ResolutionScale);
}

void UHtsUiSubsystem::ApplyAudio()
{
	if (GIsEditor && CVarHtsUiApplyInEditor.GetValueOnGameThread() == 0) return;
	FApp::SetVolumeMultiplier(static_cast<float>(FMath::Clamp(Settings.Audio.Master, 0.0, 1.0)));
}

void UHtsUiSubsystem::ApplyAccess()
{
	HtsUiStyle::SetTextScale(static_cast<float>(Settings.Access.TextScale));
	if (Root.IsValid()) RefreshScreen();
}

void UHtsUiSubsystem::ApplyLanguage()
{
	HtsUiStyle::SetSerifDisplay(Settings.Language.Language == HtsUi::Lang::En);
	if (Root.IsValid()) RefreshScreen();
}

TArray<FIntPoint> UHtsUiSubsystem::GetResolutions() const
{
	TArray<FIntPoint> List;
	TArray<FIntPoint> FromEngine;
	if (UKismetSystemLibrary::GetSupportedFullscreenResolutions(FromEngine))
	{
		for (const FIntPoint& R : FromEngine) if (R.X >= 1280 && R.Y >= 720) List.AddUnique(R);
	}
	if (List.Num() == 0)
	{
		for (const FIntPoint& R : { FIntPoint(3840, 2160), FIntPoint(2560, 1440), FIntPoint(1920, 1080), FIntPoint(1600, 900), FIntPoint(1366, 768), FIntPoint(1280, 720) }) List.Add(R);
	}
	List.AddUnique(FIntPoint(Settings.Graphics.ResX, Settings.Graphics.ResY));
	List.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * static_cast<int64>(A.Y) > B.X * static_cast<int64>(B.Y); });
	return List;
}

void UHtsUiSubsystem::ApplyDisplayNow()
{
	if (GIsEditor && CVarHtsUiApplyInEditor.GetValueOnGameThread() == 0) return;
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User) return;
	static const EWindowMode::Type Modes[3] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
	User->SetFullscreenMode(Modes[FMath::Clamp(Settings.Graphics.WindowModeValue, 0, 2)]);
	User->SetScreenResolution(FIntPoint(Settings.Graphics.ResX, Settings.Graphics.ResY));
	User->ApplySettings(false);
}

// ------------------------------------------------------------------------------------------------ messages

void UHtsUiSubsystem::Notify(const char* Key, const TArray<FString>& Args, HtsUi::NoteKind Kind, int32 Priority, double Seconds, double Cooldown)
{
	HtsUi::NoteSpec Spec;
	Spec.Key = Key;
	for (const FString& A : Args) Spec.Args.push_back(HtsUiStyle::ToUtf8(A));
	Spec.Kind = Kind;
	Spec.Priority = Priority;
	Spec.Duration = Seconds;
	Spec.Cooldown = Cooldown;
	Notes.Post(Spec);
}

// ------------------------------------------------------------------------------------------------ the front end

void UHtsUiSubsystem::EnsureRoot()
{
	APlayerController* PC = Player.Get();
	if (!PC) return;
	if (RootWidget && RootWidget->IsInViewport() && Root.IsValid()) return;
	if (RootWidget) RootWidget->RemoveFromParent();
	RootWidget = CreateWidget<UHtsUiRootWidget>(PC, UHtsUiRootWidget::StaticClass());
	if (!RootWidget) return;
	RootWidget->Setup(this);
	RootWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RootWidget->AddToViewport(2000);
	RootWidget->TakeWidget();   // builds the Slate tree now
	Root = RootWidget->GetRoot();
	ShownScreen = HtsUi::Screen::Count;
	ShownModal = HtsUi::Modal::Count;
}

void UHtsUiSubsystem::InitializeRootForTesting()
{
	TWeakObjectPtr<UHtsUiSubsystem> Weak(this);
	Root = SNew(SHtsUiRoot).Host(Weak);
	ShownScreen = HtsUi::Screen::Count;
	ShownModal = HtsUi::Modal::Count;
}

void UHtsUiSubsystem::StartFrontEnd(APlayerController* PC)
{
	if (!bReady || !PC) return;
	Player = PC;
	bFrontEnd = true;
	RegisterInputLog();
	bCareerReady = false;
	Flow = HtsUi::Flow();
	Queue.Reset();
	EnsureRoot();
	if (UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this))
	{
		Map->OnStartSelected.RemoveDynamic(this, &UHtsUiSubsystem::OnStartSelectedByMap);
		Map->OnStartSelected.AddDynamic(this, &UHtsUiSubsystem::OnStartSelectedByMap);
		Map->OnChooseBackRequested.Remove(ChooseBackHandle);
		ChooseBackHandle = Map->OnChooseBackRequested.AddUObject(this, &UHtsUiSubsystem::OnChooseBackFromMap);
		Map->CloseWorldMap();
	}
	if (!PC->GetPawn()) SpawnMenuCamera();
	RunFlow(HtsUi::FlowEvent::BootDone);
	UHtsWorldMapSubsystem* Travelled = UHtsWorldMapSubsystem::Get(this);
	if (Travelled && Travelled->TakeTravelled()) Post(HtsUi::FlowEvent::Continue);   // Continue (or a new career) opened this level: carry on into it
}

void UHtsUiSubsystem::OnStartSelectedByMap(FName AreaId)
{
	if (!bFrontEnd) return;
	Post(HtsUi::FlowEvent::StartChosen);
}

void UHtsUiSubsystem::OnChooseBackFromMap()
{
	if (bFrontEnd && Flow.Current() == HtsUi::Screen::WorldMap) Post(HtsUi::FlowEvent::Back);
}

FString UHtsUiSubsystem::ProfileHint() const
{
	if (Economy && Economy->HasCareer())
	{
		const HtsJobs::CareerState& C = Economy->GetCareer();
		return HtsUiStyle::FromUtf8(C.DriverName) + TEXT("  |  ") + TF("hub.place", { PlaceName(C.Place), Num(C.Day, 0) }) + TEXT("  |  ") + Rupees(C.Money.Balance());
	}
	const UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
	if (!Map || !Map->IsReady()) return FString();
	const HtsWorld::WorldMap& Data = Map->GetWorldMap();
	const int32 AreaIndex = Data.FindArea(Map->GetProgress().SelectedStart);
	const FString Town = AreaIndex >= 0 ? HtsUiStyle::FromUtf8(Data.Areas[static_cast<size_t>(AreaIndex)].Name) : FString();
	const FString Line = TF("menu.continue_hint", { Town, Rupees(Map->GetStat(FName(TEXT("money")))) });
	return ProfileNameSaved.IsEmpty() ? Line : ProfileNameSaved + TEXT("  |  ") + Line;
}

HtsUi::FlowContext UHtsUiSubsystem::BuildContext() const
{
	HtsUi::FlowContext C;
	const UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
	C.bHasSave = Map && Map->HasCareer();
	const std::string Name = HtsUi::CleanPlayerText(HtsUiStyle::ToUtf8(DraftName), 24);
	C.bNameValid = !Name.empty();
	C.bDraftDirty = !DraftName.IsEmpty();
	C.bCareerCreated = bCareerReady;
	C.bStartChosen = Map && Map->IsReady() && !Map->NeedsStartChoice();
	const AHtsTruckPawn* Truck = Player.IsValid() ? Cast<AHtsTruckPawn>(Player->GetPawn()) : nullptr;
	C.bTruckReady = Truck && !Truck->IsWaitingForGround();
	if (bAssumeCareer) { C.bHasSave = C.bNameValid = C.bStartChosen = C.bTruckReady = true; }   // the career itself is made by the flow (bCareerReady)
	if (Economy && Economy->HasCareer())
	{
		C.bJobOffered = Economy->SelectedJob() != nullptr;
		C.bJobAccepted = Economy->HasAcceptedJob();
		if (C.bJobAccepted) C.bTruckReady = C.bTruckReady && Economy->IsReadyToStart();   // the truck must fit the load and have fuel
	}
	return C;
}

int32 UHtsUiSubsystem::ConsumeSettingsTab()
{
	const int32 Tab = PendingSettingsTab;
	PendingSettingsTab = -1;
	return Tab < 0 ? 0 : Tab;
}

void UHtsUiSubsystem::Post(HtsUi::FlowEvent E)
{
	Queue.Add(E);
}

void UHtsUiSubsystem::RunFlow(HtsUi::FlowEvent E)
{
	const HtsUi::FlowResult R = Flow.Dispatch(E, BuildContext());
	if (!R.bHandled)
	{
		if (!R.Refusal.empty()) UE_LOG(LogHtsUi, Display, TEXT("Refused: %s"), *HtsUiStyle::FromUtf8(R.Refusal));
		if (!R.Refusal.empty()) FireCue(HtsUi::Cue::Refused);
		if (!R.Refusal.empty() && Strings.Has(R.Refusal)) Notify(R.Refusal.c_str(), TArray<FString>(), HtsUi::NoteKind::Warning, 2, 3.0, 1.0);
		return;
	}
	SyncPresentation();
	if (E != HtsUi::FlowEvent::BootDone && E != HtsUi::FlowEvent::LoadingDone && E != HtsUi::FlowEvent::DisplayChanged) FireCue(E == HtsUi::FlowEvent::Back ? HtsUi::Cue::Back : HtsUi::Cue::Confirmed);   // the events the system itself sends make no sound
	RunEffects(R);
}

void UHtsUiSubsystem::RunEffects(const HtsUi::FlowResult& R)
{
	for (const HtsUi::Effect E : R.Effects) RunEffect(E);
}

void UHtsUiSubsystem::RunEffect(HtsUi::Effect E)
{
	UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
	APlayerController* PC = Player.Get();
	switch (E)
	{
	case HtsUi::Effect::SaveCareer:
		if (Map) Map->SaveProgress();
		if (Economy) Economy->SaveCareer();
		break;
	case HtsUi::Effect::SaveSettings:
		SaveSettingsNow();
		break;
	case HtsUi::Effect::LoadCareer:
		bCareerReady = true;
		if (Map && Map->HasCareer()) Map->SelectStart(Map->GetSelectedStart());   // the player controller spawns the truck at the saved spot
		if (Economy && !Economy->LoadCareer() && Map && Map->HasCareer()) Economy->BeginCareer(Map->GetSelectedStart(), ProfileNameSaved, ProfileCompanySaved, ProfileEconomySaved);   // a career of before the economy: it starts its working life now
		break;
	case HtsUi::Effect::CreateCareer:
	{
		bCareerReady = true;
		if (Map) Map->CommitDraftCareer();
		// the driver's name and choices of the new career: a small file of its own, next to the settings, written atomically
		ProfileNameSaved = HtsUiStyle::FromUtf8(HtsUi::CleanPlayerText(HtsUiStyle::ToUtf8(DraftName), 24));
		ProfileCompanySaved = DraftCompany;
		ProfileEconomySaved = DraftEconomy;
		HtsWorld::JsonWriter W;
		W.BeginObject().Key("version").Int(1).Key("name").Str(HtsUiStyle::ToUtf8(ProfileNameSaved)).Key("company").Int(DraftCompany).Key("economy").Int(DraftEconomy).EndObject();
		FUiSubFileSystem Fs;
		HtsUi::SaveTextSafely(Fs, HtsUiStyle::ToUtf8(UiSubProfilePath()), W.Output());
		if (Economy && Map && !Economy->BeginCareer(Map->GetSelectedStart(), ProfileNameSaved, DraftCompany, DraftEconomy)) Notify("job.none", TArray<FString>(), HtsUi::NoteKind::Warning, 2, 5.0);
		Notify("profile.created", { ProfileNameSaved }, HtsUi::NoteKind::Success, 0, 3.5);
		break;
	}
	case HtsUi::Effect::DiscardDraft:
		DraftName.Reset();
		if (Map) Map->AbortDraftCareer();
		break;
	case HtsUi::Effect::PauseGame:
		break;   // the truck pawn pauses the game itself (the pause key); the flow only follows it
	case HtsUi::Effect::ResumeGame:
	{
		const AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
		if (Truck && Truck->IsPaused())
		{
			InjectKey(GetEffectiveKey(TEXT("PauseResume"), HtsUi::BindSlot::Key1));   // the pawn resumes through its own key handling
			PauseResumeWait = 0.5;
		}
		break;
	}
	case HtsUi::Effect::RestartJob:
	{
		if (Economy) Economy->RestartJob();
		const AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
		if (Truck && Truck->IsPaused()) InjectKey(GetEffectiveKey(TEXT("PauseRestart"), HtsUi::BindSlot::Key1));
		else if (PC) PC->ConsoleCommand(TEXT("RestartLevel"));
		break;
	}
	case HtsUi::Effect::InputMenu:
		SetInputMode(true);
		break;
	case HtsUi::Effect::InputGame:
		SetInputMode(false);
		break;
	case HtsUi::Effect::ShowLoading:
	{
		Loading.Begin({ { "loading.stage.data", 1.0 }, { "loading.stage.world", 6.0 }, { "loading.stage.truck", 2.0 } }, 1.4, false);
		std::vector<std::string> Tips;
		for (const std::string& K : Strings.Keys()) if (K.rfind("tip.", 0) == 0) Tips.push_back(K);
		Loading.SetTips(Tips, static_cast<unsigned>(ClockSeconds * 1000.0) + 17u, 8.0);
		Loading.CompleteStage(0);
		LoadingFailedAt = -1.0;
		break;
	}
	case HtsUi::Effect::LoadMenuLevel:
		bCareerReady = false;
		if (Map) Map->SaveProgress();
		if (PC) UGameplayStatics::OpenLevel(PC, FName(*UGameplayStatics::GetCurrentLevelName(PC, true)));   // the level starts again and shows the main menu
		break;
	case HtsUi::Effect::QuitApp:
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		break;
	case HtsUi::Effect::RevertDisplay:
	{
		Revert.Cancel();
		const HtsUi::GraphicsSettings& Old = Revert.Old();
		Settings.Graphics.WindowModeValue = Old.WindowModeValue;
		Settings.Graphics.ResX = Old.ResX;
		Settings.Graphics.ResY = Old.ResY;
		ApplyDisplayNow();
		bSettingsDirty = true;
		break;
	}
	case HtsUi::Effect::KeepDisplay:
		Revert.Confirm();
		bSettingsDirty = true;
		SaveAt = ClockSeconds + 0.2;
		break;
	case HtsUi::Effect::AcceptJob:
		if (Economy && Economy->AcceptSelected())
		{
			const HtsJobs::Job& J = Economy->GetCareer().Active.Spec;
			Notify("job.taken", { CargoName(J.CargoId), PlaceName(J.To) }, HtsUi::NoteKind::Success, 1, 3.0);
			FireCue(HtsUi::Cue::JobTaken);
		}
		break;
	case HtsUi::Effect::UnacceptJob:
		if (Economy) Economy->Unaccept();
		break;
	case HtsUi::Effect::StartJob:
		if (Economy) Economy->StartJob();
		break;
	case HtsUi::Effect::ReadyTruck:
	{
		AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
		if (Truck && Settings.Gameplay.bEngineRunning) Truck->StartReadyToDrive();
		break;
	}
	case HtsUi::Effect::DeliverJob:
		if (Economy) Economy->FinishJob(false);
		break;
	case HtsUi::Effect::AbandonJob:
		if (Economy) Economy->FinishJob(true);
		break;
	case HtsUi::Effect::ReturnToDepot:
		if (Economy) Economy->ReturnTruckToPlace();
		break;
	default:
		break;
	}
}

namespace
{
	/** Sees every key and mouse press that reaches Slate (it takes none): the log says whether the player's input arrives and on which screen, so that a dead key is visible in the log. */
	class FUiInputLog : public IInputProcessor
	{
	public:
		explicit FUiInputLog(UHtsUiSubsystem* InOwner) : Owner(InOwner) {}
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			if (UHtsUiSubsystem* S = Owner.Get()) S->NoteInput(*FString::Printf(TEXT("key %s"), *Event.GetKey().GetFName().ToString()));
			return false;
		}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			if (UHtsUiSubsystem* S = Owner.Get()) S->NoteInput(*FString::Printf(TEXT("mouse %s"), *Event.GetEffectingButton().GetFName().ToString()));
			return false;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("HtsUiInputLog"); }

	private:
		TWeakObjectPtr<UHtsUiSubsystem> Owner;
	};
}

void UHtsUiSubsystem::RegisterInputLog()
{
#if !UE_BUILD_SHIPPING
	if (InputLog.IsValid() || !FSlateApplication::IsInitialized()) return;   // a shipped game logs no keys
	InputLog = MakeShared<FUiInputLog>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(InputLog);
#endif
}

void UHtsUiSubsystem::NoteInput(const TCHAR* What)
{
	const bool bMouse = FCString::Strncmp(What, TEXT("mouse"), 5) == 0;
	int32& Logged = bMouse ? InputMouseLoggedOn : InputKeyLoggedOn;
	const int32 Now = static_cast<int32>(Flow.Current());
	if (Logged == Now) return;
	Logged = Now;
	UE_LOG(LogHtsUi, Display, TEXT("Input: %s on screen %s"), What, ANSI_TO_TCHAR(HtsUi::ScreenName(Flow.Current())));
}

bool UHtsUiSubsystem::DebugPickFirstJob()
{
	if (!Economy || !Economy->HasCareer()) return false;
	for (const HtsJobs::Job& Job : Economy->GetBoard())
	{
		if (!Economy->WhyNot(Job).empty()) continue;
		Economy->SelectJob(Job.Id);
		return true;
	}
	return false;
}

FString UHtsUiSubsystem::DescribeState() const
{
	const APlayerController* PC = Player.Get();
	const AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
	return FString::Printf(TEXT("screen %s, modal %d, paused %d, front end %d, pawn %d, cursor %d, job %d"), ANSI_TO_TCHAR(HtsUi::ScreenName(Flow.Current())), static_cast<int32>(Flow.CurrentModal()), Flow.IsPaused() ? 1 : 0, bFrontEnd ? 1 : 0, Truck ? 1 : 0, (PC && PC->bShowMouseCursor) ? 1 : 0, (Economy && Economy->HasAcceptedJob()) ? 1 : 0);
}

bool UHtsUiSubsystem::UsesCommonUi() const
{
	return CVarHtsUiCommon.GetValueOnGameThread() != 0 && RootWidget && RootWidget->IsInViewport();
}

void UHtsUiSubsystem::ShowOnStack(HtsUi::Screen S)
{
	APlayerController* PC = Player.Get();
	UCommonActivatableWidgetStack* Stack = RootWidget ? RootWidget->GetScreenStack() : nullptr;
	UHtsScreenHost* Host = PC ? CreateWidget<UHtsScreenHost>(PC, UHtsScreenHost::StaticClass()) : nullptr;
	if (!Stack || !Host) { Root->SetScreen(BuildScreen(S)); return; }   // no player yet: the plain root shows it
	Host->Bind(this, BuildScreen(S), S, UHtsScreenHost::ScreenGoesBack(S), Flow.IsPaused());
	const TSharedRef<SWidget> StackSlate = Stack->TakeWidget();   // the stack shows a widget only once its own Slate exists
	Stack->ClearWidgets();
	Stack->AddWidgetInstance(*Host);
	Root->SetScreen(StackSlate);
}

void UHtsUiSubsystem::SetInputMode(bool bMenu)
{
	LastInputModeSeen = bMenu ? 1 : 0;
	APlayerController* PC = Player.Get();
	if (!PC) return;
	if (bMenu && UsesCommonUi())
	{
		UE_LOG(LogHtsUi, Display, TEXT("Input mode: %s (CommonUI)"), Flow.IsPaused() ? TEXT("menu over the paused game") : TEXT("menu"));   // the action router sets it when the screen activates
		return;
	}
	UE_LOG(LogHtsUi, Display, TEXT("Input mode: %s"), bMenu ? (Flow.IsPaused() ? TEXT("menu over the paused game") : TEXT("menu")) : TEXT("game"));
	if (!bMenu)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetUserFocusToGameViewport(0);
		return;
	}
	if (Flow.IsPaused())
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);   // the pawn still reads its pause keys; our screen takes the keys it uses first
	}
	else
	{
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	PC->SetShowMouseCursor(true);
}

void UHtsUiSubsystem::InjectKey(const FKey& Key)
{
	APlayerController* PC = Player.Get();
	if (!PC || !Key.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
	PendingRelease = Key;
}

void UHtsUiSubsystem::FollowPawnPause()
{
	APlayerController* PC = Player.Get();
	const AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
	if (!Truck) return;
	const bool bPaused = Truck->IsPaused();
	if (Flow.Current() == HtsUi::Screen::Drive && bPaused) RunFlow(HtsUi::FlowEvent::PauseKey);
	else if (Flow.Current() == HtsUi::Screen::Pause && !bPaused) RunFlow(HtsUi::FlowEvent::Resume);   // the game was resumed by its own key
}

// ------------------------------------------------------------------------------------------------ the screens

TSharedRef<SWidget> UHtsUiSubsystem::BuildScreen(HtsUi::Screen S)
{
	TWeakObjectPtr<UHtsUiSubsystem> Weak(this);
	switch (S)
	{
	case HtsUi::Screen::MainMenu: return SNew(SHtsMainMenu).Host(Weak);
	case HtsUi::Screen::Settings: return SNew(SHtsSettings).Host(Weak).Tab(ConsumeSettingsTab());
	case HtsUi::Screen::Credits: return SNew(SHtsCredits).Host(Weak);
	case HtsUi::Screen::ProfileCreate: return SNew(SHtsProfileCreate).Host(Weak);
	case HtsUi::Screen::Hub: return SNew(SHtsHub).Host(Weak);
	case HtsUi::Screen::JobBoard: return SNew(SHtsJobBoard).Host(Weak);
	case HtsUi::Screen::Prep: return SNew(SHtsPrep).Host(Weak);
	case HtsUi::Screen::Garage: return SNew(SHtsGarage).Host(Weak);
	case HtsUi::Screen::Fuel: return SNew(SHtsFuelStop).Host(Weak);
	case HtsUi::Screen::Delivery: return SNew(SHtsDelivery).Host(Weak);
	case HtsUi::Screen::Pause: return SNew(SHtsPauseMenu).Host(Weak);
	case HtsUi::Screen::Loading: return SNew(SHtsLoading).Host(Weak);
	default: return SNullWidget::NullWidget;
	}
}

TSharedPtr<SWidget> UHtsUiSubsystem::DebugBuildScreen(HtsUi::Screen S)
{
	return BuildScreen(S);
}

void UHtsUiSubsystem::ShowScreen(HtsUi::Screen S)
{
	UE_LOG(LogHtsUi, Display, TEXT("Screen: %s"), ANSI_TO_TCHAR(HtsUi::ScreenName(S)));   // the recorded proof runs wait for these lines (claude_temp/scripts/menu_proof.sh)
	FireCue(HtsUi::Cue::ScreenShown);
	if (!Root.IsValid()) return;
	UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
	if (bWorldMapShown && S != HtsUi::Screen::WorldMap)
	{
		bWorldMapShown = false;
		if (Map) Map->CloseWorldMap();
	}
	switch (S)
	{
	case HtsUi::Screen::Drive:
	case HtsUi::Screen::Boot:
		Root->SetScreen(nullptr);
		if (RootWidget) RootWidget->ClearScreenStack();
		Root->SetLoading(nullptr);
		break;
	case HtsUi::Screen::WorldMap:
		Root->SetScreen(nullptr);
		if (RootWidget) RootWidget->ClearScreenStack();
		Root->SetLoading(nullptr);
		if (Map && Player.IsValid())
		{
			if (!bCareerReady) Map->BeginDraftCareer();   // a new career: nothing is saved until the start town is chosen
			bWorldMapShown = true;
			Map->ShowWorldMap(Player.Get(), bCareerReady ? EHtsWorldMapMode::View : EHtsWorldMapMode::ChooseStart);
		}
		break;
	case HtsUi::Screen::Loading:
		Root->SetScreen(nullptr);
		if (RootWidget) RootWidget->ClearScreenStack();
		Root->SetLoading(BuildScreen(S));
		break;
	default:
		Root->SetLoading(nullptr);
		if (UsesCommonUi()) ShowOnStack(S);
		else Root->SetScreen(BuildScreen(S));
		break;
	}
}

void UHtsUiSubsystem::ShowModal(HtsUi::Modal M)
{
	if (!Root.IsValid()) return;
	if (M == HtsUi::Modal::None) { Root->SetModal(nullptr); return; }
	TWeakObjectPtr<UHtsUiSubsystem> Weak(this);
	FString Title, Body, Yes = T("common.yes"), No = T("common.no");
	bool bDanger = true;
	TAttribute<FString> BodyAttr;
	switch (M)
	{
	case HtsUi::Modal::ConfirmQuit: Title = T("confirm.quit_title"); Body = T("confirm.quit_body"); Yes = T("menu.quit"); break;
	case HtsUi::Modal::ConfirmDiscard: Title = T("confirm.discard_title"); Body = T("confirm.discard_body"); break;
	case HtsUi::Modal::ConfirmDelete: Title = T("confirm.delete_title"); Body = TF("confirm.delete_body", { ProfileNameSaved }); Yes = T("common.delete"); break;
	case HtsUi::Modal::ConfirmAbandon: Title = T("confirm.abandon_title"); Body = TF("confirm.abandon_body", { Rupees((Economy && Economy->HasAcceptedJob()) ? HtsJobs::AbandonFee(Economy->Data().Eco(), Economy->GetPreset(), Economy->GetCareer().Active.Spec.Pay) : 500.0) }); break;
	case HtsUi::Modal::ConfirmRestart: Title = T("confirm.restart_title"); Body = T("confirm.restart_body"); bDanger = false; break;
	case HtsUi::Modal::ConfirmMenu: Title = T("confirm.menu_title"); Body = T("confirm.menu_body"); bDanger = false; break;
	case HtsUi::Modal::ConfirmDisplay:
		Title = T("confirm.apply_title");
		bDanger = false;
		Yes = T("common.ok");
		No = T("common.cancel");
		BodyAttr = TAttribute<FString>::CreateLambda([Weak]() { const UHtsUiSubsystem* S = Weak.Get(); return S ? S->TF("confirm.apply_body", { FString::FromInt(FMath::CeilToInt(static_cast<float>(S->Revert.SecondsLeft()))) }) : FString(); });
		break;
	default: break;
	}
	if (!BodyAttr.IsSet()) BodyAttr = Body;
	Root->SetModal(SNew(SHtsConfirm).Host(Weak).Title(Title).Body(BodyAttr).YesLabel(Yes).NoLabel(No).bDanger(bDanger));
}

void UHtsUiSubsystem::SyncPresentation()
{
	if (!Root.IsValid()) return;
	const HtsUi::Screen S = Flow.Current();
	if (S != ShownScreen) { ShownScreen = S; ShowScreen(S); }
	const HtsUi::Modal M = Flow.CurrentModal();
	if (M != ShownModal) { ShownModal = M; ShowModal(M); }
}

void UHtsUiSubsystem::RefreshScreen()
{
	ShownScreen = HtsUi::Screen::Count;
	ShownModal = HtsUi::Modal::Count;
	if (Root.IsValid() && bFrontEnd) SyncPresentation();
}

void UHtsUiSubsystem::DebugPressPause()
{
	const APlayerController* PC = Player.Get();
	const AHtsTruckPawn* Truck = PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
	if (Truck && !Truck->IsPaused()) InjectKey(GetEffectiveKey(TEXT("Pause"), HtsUi::BindSlot::Key1));
}

void UHtsUiSubsystem::DebugShowScreen(HtsUi::Screen S)
{
	if (!Root.IsValid() || !Player.IsValid()) return;
	Root->SetModal(nullptr);
	if (S == HtsUi::Screen::Loading)
	{
		Root->SetScreen(nullptr);
		Root->SetLoading(BuildScreen(S));
	}
	else
	{
		Root->SetLoading(nullptr);
		Root->SetScreen(BuildScreen(S));
	}
}

// ------------------------------------------------------------------------------------------------ the menu camera

void UHtsUiSubsystem::SpawnMenuCamera()
{
	UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
	const UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
	if (!World || !Map || !Map->IsReady() || Map->GetWorldMap().Areas.empty() || (MenuCamera && !MenuCamera->IsActorBeingDestroyed())) return;
	FActorSpawnParameters FlightParams;
	FlightParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (!MenuPaths.Items.empty())
	{
		if (MenuPathIndex < 0 || MenuPathIndex >= static_cast<int32>(MenuPaths.Items.size())) MenuPathIndex = static_cast<int32>(FDateTime::UtcNow().GetTicks() / 10000 % static_cast<int64>(MenuPaths.Items.size()));   // another road each start
		HtsUi::FlyPath& Flight = MenuPaths.Items[static_cast<size_t>(MenuPathIndex)].Path;
		Flight.SetSpeed(Settings.Access.bReduceMotion ? 0.0 : 11.0);
		const HtsUi::FlyPose P = Flight.At(0.0);
		MenuCameraTime = 0.0;
		MenuCamera = World->SpawnActor<ACameraActor>(FVector(P.X * 100.0, P.Y * 100.0, P.Z * 100.0), FRotator(P.PitchDeg, P.YawDeg, 0.0), FlightParams);
		if (MenuCamera)
		{
			MenuCamera->GetCameraComponent()->bConstrainAspectRatio = false;   // the shot fills the window of any shape: no black bars
			MenuCamera->GetCameraComponent()->SetFieldOfView(static_cast<float>(FMath::Clamp(Settings.Graphics.Fov, 60.0, 110.0)));
			Player->SetViewTargetWithBlend(MenuCamera, 0.f);
			if (Root.IsValid()) Root->SetCurtain(1.f);
		}
		return;
	}
	const HtsWorld::StartArea& A = Map->GetWorldMap().Areas.front();
	const FRotator Heading(-9.0, A.YawDeg, 0.0);
	MenuCameraBase = FVector(A.X * 100.0, A.Y * 100.0, A.Z * 100.0 + 430.0) - Heading.Vector() * 1300.0;   // behind and above the first start, looking along its road
	MenuCameraForward = Heading.Vector();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	MenuCamera = World->SpawnActor<ACameraActor>(MenuCameraBase, Heading, Params);
	if (MenuCamera)
	{
		MenuCamera->GetCameraComponent()->bConstrainAspectRatio = false;   // the shot fills the window of any shape: no black bars
			MenuCamera->GetCameraComponent()->SetFieldOfView(static_cast<float>(FMath::Clamp(Settings.Graphics.Fov, 60.0, 110.0)));
		Player->SetViewTargetWithBlend(MenuCamera, 0.f);
	}
}

void UHtsUiSubsystem::RemoveMenuCamera()
{
	if (Root.IsValid()) Root->SetCurtain(0.f);
	if (MenuCamera && !MenuCamera->IsActorBeingDestroyed()) MenuCamera->Destroy();
	MenuCamera = nullptr;
}

// ------------------------------------------------------------------------------------------------ every frame

bool UHtsUiSubsystem::TickFrame(float Dt)
{
	if (!bReady) return true;
	ClockSeconds += Dt;
	Notes.Update(Dt);
	if (PendingRelease.IsValid() && Player.IsValid())
	{
		Player->InputKey(FInputKeyEventArgs::CreateSimulated(PendingRelease, IE_Released, 0.f));
		PendingRelease = FKey();
	}
	if (bSettingsDirty && ClockSeconds >= SaveAt) SaveSettingsNow();
	if (!bFrontEnd || !Player.IsValid())
	{
		return true;
	}

	// the queued events of the screens
	if (Queue.Num() > 0)
	{
		const TArray<HtsUi::FlowEvent> Now = MoveTemp(Queue);
		Queue.Reset();
		for (const HtsUi::FlowEvent E : Now) RunFlow(E);
	}

	// the truck: pawn spawned? the menu camera is not needed any more; the pause key of the pawn opens our pause menu
	if (Player->GetPawn() && MenuCamera) RemoveMenuCamera();
	if (MenuCamera)
	{
		MenuCameraTime += Dt;
		if (!MenuPaths.Items.empty() && (MenuPathIndex < 0 || MenuPathIndex >= static_cast<int32>(MenuPaths.Items.size()))) MenuPathIndex = 0;
		if (!MenuPaths.Items.empty())
		{
			// the live shot: a flight along a road of the map, a curtain at each end of the pass (reduce screen motion: nearly still)
			HtsUi::FlyPath& Flight = MenuPaths.Items[static_cast<size_t>(MenuPathIndex)].Path;
			Flight.SetSpeed(Settings.Access.bReduceMotion ? 0.0 : 11.0);
			const HtsUi::FlyPose P = Flight.At(MenuCameraTime);
			MenuCamera->SetActorLocationAndRotation(FVector(P.X * 100.0, P.Y * 100.0, P.Z * 100.0), FRotator(P.PitchDeg, P.YawDeg, 0.0));
			if (Root.IsValid()) Root->SetCurtain(static_cast<float>(Flight.Curtain(MenuCameraTime)));
		}
		else
		{
			const double Reach = Settings.Access.bReduceMotion ? 0.0 : FMath::Fmod(MenuCameraTime, 60.0) * 140.0;   // no flight data: the old slow drift
			MenuCamera->SetActorLocation(MenuCameraBase + MenuCameraForward * Reach);
		}
	}
	if (PauseResumeWait >= 0.0)
	{
		PauseResumeWait -= Dt;
		const AHtsTruckPawn* Truck = Cast<AHtsTruckPawn>(Player->GetPawn());
		if (!Truck || !Truck->IsPaused()) PauseResumeWait = -1.0;
		else if (PauseResumeWait < 0.0) UGameplayStatics::SetGamePaused(this, false);   // the pawn did not take the key: resume the game anyway
	}
	FollowPawnPause();

	// the map closed by its own key
	if (Flow.Current() == HtsUi::Screen::WorldMap && bWorldMapShown)
	{
		const UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
		if (Map && !Map->IsWorldMapOpen()) { bWorldMapShown = false; Post(HtsUi::FlowEvent::Back); }
	}

	// the display change that nobody confirmed
	if (Revert.IsPending() && Revert.Tick(Dt)) Post(HtsUi::FlowEvent::ConfirmNo);

	// the loading screen follows the real state of the game
	if (Flow.Current() == HtsUi::Screen::Loading)
	{
		Loading.Tick(Dt);
		const AHtsTruckPawn* Truck = Cast<AHtsTruckPawn>(Player->GetPawn());
		if (Truck)
		{
			Loading.CompleteStage(2);
			if (!Truck->IsWaitingForGround()) Loading.CompleteStage(1);
			else Loading.SetStageProgress(1, 0.6);
		}
		else if (bCareerReady) Loading.SetStageProgress(1, 0.3);
		if (Loading.CanClose()) Post(HtsUi::FlowEvent::LoadingDone);
		if (!Truck && Loading.ElapsedSeconds() > 120.0 && !Loading.HasFailed())
		{
			Loading.Fail("The game did not start. Going back to the main menu.");
			LoadingFailedAt = ClockSeconds;
		}
		if (Loading.HasFailed() && LoadingFailedAt >= 0.0 && ClockSeconds - LoadingFailedAt > 6.0) { LoadingFailedAt = -1.0; RunEffect(HtsUi::Effect::LoadMenuLevel); }
	}

	// a gamepad that was pulled out: say so, and pause a drive that was played with it
	if (FSlateApplication::IsInitialized())
	{
		PadPollClock += Dt;
		if (PadPollClock >= 0.5f)
		{
			PadPollClock = 0.f;
			const bool bAttached = FSlateApplication::Get().IsGamepadAttached();
			if (bAttached != bPadAttached)
			{
				if (bPadSeen)
				{
					Notify(bAttached ? "settings.controls.gamepad_found" : "settings.controls.gamepad_lost", TArray<FString>(), bAttached ? HtsUi::NoteKind::Info : HtsUi::NoteKind::Warning, 3, 4.0);
					if (!bAttached && HtsUiStyle::UsesGamepad()) HtsUiStyle::SetUsesGamepad(false);   // the hints go back to the keyboard
					if (!bAttached && Flow.Current() == HtsUi::Screen::Drive)
					{
						const AHtsTruckPawn* Truck = Cast<AHtsTruckPawn>(Player->GetPawn());
						if (Truck && !Truck->IsPaused()) InjectKey(GetEffectiveKey(TEXT("Pause"), HtsUi::BindSlot::Key1));   // nobody is steering: pause
					}
				}
				bPadAttached = bAttached;
				bPadSeen = true;
			}
		}
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ the economy

FString UHtsUiSubsystem::PlaceName(const std::string& PlaceId) const
{
	const HtsJobs::Place* P = Economy ? Economy->Data().FindPlace(PlaceId) : nullptr;
	return P ? HtsUiStyle::FromUtf8(P->Name.Get(Settings.Language.Language)) : HtsUiStyle::FromUtf8(PlaceId);
}

FString UHtsUiSubsystem::CargoName(const std::string& CargoId) const
{
	const HtsJobs::Cargo* C = Economy ? Economy->Data().FindCargo(CargoId) : nullptr;
	return C ? HtsUiStyle::FromUtf8(C->Name.Get(Settings.Language.Language)) : HtsUiStyle::FromUtf8(CargoId);
}

FString UHtsUiSubsystem::TruckName(const std::string& TruckId) const
{
	const HtsJobs::TruckDef* T = Economy ? Economy->Data().FindTruck(TruckId) : nullptr;
	return T ? HtsUiStyle::FromUtf8(T->Name.Get(Settings.Language.Language)) : HtsUiStyle::FromUtf8(TruckId);
}

FString UHtsUiSubsystem::Num(double Value, int32 Decimals) const
{
	if (!FMath::IsFinite(Value)) return FString();
	return Digits(FString::Printf(TEXT("%.*f"), FMath::Clamp(Decimals, 0, 3), Value));
}

void UHtsUiSubsystem::OnEconomyEvent(EHtsEconomyEvent Event)
{
	if (!bFrontEnd) return;
	switch (Event)
	{
	case EHtsEconomyEvent::Arrived: Post(HtsUi::FlowEvent::Arrived); break;
	case EHtsEconomyEvent::FuelStop: Post(HtsUi::FlowEvent::OpenFuel); break;
	case EHtsEconomyEvent::LowFuel: Notify("job.fuel_low", TArray<FString>(), HtsUi::NoteKind::Warning, 3, 5.0, 30.0); break;
	case EHtsEconomyEvent::OutOfFuel: Notify("job.fuel_empty", TArray<FString>(), HtsUi::NoteKind::Alert, 4, 6.0, 30.0); break;
	case EHtsEconomyEvent::Late: Notify("job.deadline_passed", TArray<FString>(), HtsUi::NoteKind::Warning, 2, 5.0, 60.0); break;
	}
}

// ------------------------------------------------------------------------------------------------ debugging

#if !UE_BUILD_SHIPPING
namespace
{
	UHtsUiSubsystem* UiSubDebug(UWorld* W)
	{
		return UHtsUiSubsystem::Get(W);
	}

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdShow(TEXT("hts.Ui.Show"), TEXT("hts.Ui.Show <MainMenu|Settings|Credits|ProfileCreate|Hub|Pause|Loading>: shows a screen of the front end without the flow (for pictures)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		UHtsUiSubsystem* S = UiSubDebug(W);
		if (!S || Args.Num() < 1) return;
		for (int32 I = 0; I < UE_ARRAY_COUNT(UiSubScreenNames); ++I)
			if (Args[0].Equals(UiSubScreenNames[I], ESearchCase::IgnoreCase)) S->DebugShowScreen(static_cast<HtsUi::Screen>(I));
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdFront(TEXT("hts.Ui.Start"), TEXT("Starts the front end (the main menu) for the first player."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
	{
		if (UHtsUiSubsystem* S = UiSubDebug(W)) S->StartFrontEnd(W ? W->GetFirstPlayerController() : nullptr);
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdPost(TEXT("hts.Ui.Post"), TEXT("hts.Ui.Post <FlowEvent, for example FreeDrive or OpenJobBoard>: the front end handles that event as if the player had clicked it; the log says which screen follows."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		UHtsUiSubsystem* S = UiSubDebug(W);
		if (!S || Args.Num() < 1) return;
		if (Args[0].Equals(TEXT("PauseKey"), ESearchCase::IgnoreCase)) { S->DebugPressPause(); return; }
		for (int32 I = 0; I < static_cast<int32>(HtsUi::FlowEvent::Count); ++I)
			if (Args[0].Equals(ANSI_TO_TCHAR(HtsUi::EventName(static_cast<HtsUi::FlowEvent>(I))), ESearchCase::IgnoreCase)) { S->Post(static_cast<HtsUi::FlowEvent>(I)); return; }
		UE_LOG(LogHtsUi, Warning, TEXT("hts.Ui.Post: no flow event called %s"), *Args[0]);
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdPick(TEXT("hts.Ui.PickJob"), TEXT("Selects the first job of the board that can be taken (then hts.Ui.Post JobAccepted)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
	{
		if (UHtsUiSubsystem* S = UiSubDebug(W)) UE_LOG(LogHtsUi, Display, TEXT("PickJob: %s"), S->DebugPickFirstJob() ? TEXT("selected") : TEXT("no job to take"));
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdState(TEXT("hts.Ui.State"), TEXT("Writes the state of the front end to the log (screen, modal, pause, pawn, mouse cursor, job)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
	{
		if (const UHtsUiSubsystem* S = UiSubDebug(W)) UE_LOG(LogHtsUi, Display, TEXT("State: %s"), *S->DescribeState());
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdKey(TEXT("hts.Ui.Key"), TEXT("hts.Ui.Key <Enter|Down|Up|Escape>: presses that key in the interface, as the player would (for unattended proof runs)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
	{
		if (Args.Num() < 1 || !FSlateApplication::IsInitialized()) return;
		const FKey Key(*Args[0]);
		if (!Key.IsValid()) return;
		const FKeyEvent E(Key, FModifierKeysState(), 0, false, 0, 0);
		const bool bHandled = FSlateApplication::Get().ProcessKeyDownEvent(E);
		FSlateApplication::Get().ProcessKeyUpEvent(E);
		UE_LOG(LogHtsUi, Display, TEXT("Key %s: %s"), *Args[0], bHandled ? TEXT("handled") : TEXT("not handled"));
	}));

	// for unattended proof runs: -ExecCmds can only run everything in one frame
	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdLater(TEXT("hts.Ui.Later"), TEXT("hts.Ui.Later <seconds> <command...>: runs a console command after that time."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
	{
		if (Args.Num() < 2) return;
		const FString Command = FString::Join(TArray<FString>(Args.GetData() + 1, Args.Num() - 1), TEXT(" "));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Command](float)
		{
			if (GEngine && GEngine->GameViewport) GEngine->GameViewport->ConsoleCommand(Command);   // the game world of that moment: levels change in between
			return false;
		}), FCString::Atof(*Args[0]));
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdLang(TEXT("hts.Ui.Lang"), TEXT("hts.Ui.Lang <en|hi>: switches the language of the UI."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		UHtsUiSubsystem* S = UiSubDebug(W);
		HtsUi::Lang L = HtsUi::Lang::En;
		if (!S || Args.Num() < 1 || !HtsUi::ParseLang(HtsUiStyle::ToUtf8(Args[0]), L)) return;
		S->EditSettings().Language.Language = L;
		S->SettingsEdited(EHtsUiSettingsPart::Language);
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdTab(TEXT("hts.Ui.Tab"), TEXT("hts.Ui.Tab <0..6>: the settings page the next hts.Ui.Show Settings opens on (for pictures)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (UHtsUiSubsystem* S = UiSubDebug(W)) if (Args.Num() >= 1) S->SetSettingsTab(FMath::Clamp(FCString::Atoi(*Args[0]), 0, 6));
	}));

	// hts.Ui.Selftest: a scripted pass over the front end with real Slate key events (focus, Down, a screen change, Esc back), the result in the log lines "Selftest: ...". For the CommonUI proof run:
	// the game is started with -ExecCmds="hts.Ui.Selftest" and the lines are read from its log.
	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdSelftest(TEXT("hts.Ui.Selftest"), TEXT("Runs the scripted front-end pass (menu, Down, settings, Esc back) and logs Selftest: lines."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld*)
	{
		struct FState { int32 Step = 0; double Since = 0.0; FString Focus; int32 BackBefore = 0; };
		const TSharedRef<FState> St = MakeShared<FState>();
#if WITH_SLATE_DEBUGGING
		FSlateDebugging::InputEvent.AddLambda([](const FSlateDebuggingInputEventArgs& A)
		{
			if (A.InputEvent && A.InputEventType == ESlateDebuggingInputEvent::KeyDown && A.Reply.IsEventHandled())
				UE_LOG(LogHtsUi, Display, TEXT("Selftest: KeyDown handled by %s %s"), A.HandlerWidget.IsValid() ? *A.HandlerWidget->GetTypeAsString() : TEXT("?"), *A.AdditionalContent);
		});
#endif
		if (FSlateApplication::IsInitialized())
			FSlateApplication::Get().OnFocusChanging().AddLambda([](const FFocusEvent& E, const FWeakWidgetPath& OldPath, const TSharedPtr<SWidget>& Old, const FWidgetPath& NewPath, const TSharedPtr<SWidget>& New)
			{
				UE_LOG(LogHtsUi, Display, TEXT("Selftest: focus %s -> %s (cause %d)"), Old.IsValid() ? *Old->GetTypeAsString() : TEXT("none"), New.IsValid() ? *New->GetTypeAsString() : TEXT("none"), static_cast<int32>(E.GetCause()));
			});
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([St](float Dt)
		{
			UHtsUiSubsystem* S = nullptr;
			if (GEngine) for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.OwningGameInstance && !S) S = C.OwningGameInstance->GetSubsystem<UHtsUiSubsystem>();
			if (!S || !FSlateApplication::IsInitialized()) return true;
			St->Since += Dt;
			const auto OnScreen = [S](const TCHAR* Name) { return S->DescribeState().Contains(FString::Printf(TEXT("screen %s,"), Name)); };
			const auto Press = [](const FKey& K)
			{
				const FKeyEvent E(K, FModifierKeysState(), FSlateApplication::Get().GetUserIndexForKeyboard(), false, 0, 0);
				FSlateApplication::Get().ProcessKeyDownEvent(E);
				FSlateApplication::Get().ProcessKeyUpEvent(E);
			};
			const auto FocusText = []() { const TSharedPtr<SWidget> F = FSlateApplication::Get().GetUserFocusedWidget(0); return F.IsValid() ? FString::Printf(TEXT("%s @%p"), *F->ToString(), F.Get()) : FString(TEXT("none")); };   // the address tells two buttons apart
			switch (St->Step)
			{
			case 0:
				if (OnScreen(TEXT("MainMenu")) && St->Since > 6.0)
				{
					St->Focus = FocusText();
					UE_LOG(LogHtsUi, Display, TEXT("Selftest: main menu up, focus %s, common %d"), *St->Focus, S->UsesCommonUi() ? 1 : 0);
					Press(EKeys::Down); St->Step = 1; St->Since = 0.0;
				}
				else if (St->Since > 90.0) { UE_LOG(LogHtsUi, Display, TEXT("Selftest: FAILED no main menu")); return false; }
				break;
			case 1:
				if (St->Since > 1.0)
				{
					UE_LOG(LogHtsUi, Display, TEXT("Selftest: after Down focus %s (%s)"), *FocusText(), FocusText() != St->Focus ? TEXT("moved") : TEXT("DID NOT MOVE"));
					St->Focus = FocusText();
					Press(EKeys::Down); St->Step = 5; St->Since = 0.0;
				}
				break;
			case 5:
				if (St->Since > 1.0)
				{
					UE_LOG(LogHtsUi, Display, TEXT("Selftest: after a second Down focus %s (%s)"), *FocusText(), FocusText() != St->Focus ? TEXT("moved") : TEXT("DID NOT MOVE"));
					S->Post(HtsUi::FlowEvent::OpenSettings); St->Step = 2; St->Since = 0.0;
				}
				break;
			case 2:
				if (St->Since > 1.5)
				{
					UE_LOG(LogHtsUi, Display, TEXT("Selftest: settings %s, focus %s"), OnScreen(TEXT("Settings")) ? TEXT("up") : TEXT("NOT UP"), *FocusText());
					St->BackBefore = UHtsScreenHost::BackActions;
					Press(EKeys::Escape); St->Step = 3; St->Since = 0.0;
				}
				break;
			case 3:
				if (St->Since > 1.5)
				{
					UE_LOG(LogHtsUi, Display, TEXT("Selftest: after Esc the screen is %s, CommonUI back actions %d"), OnScreen(TEXT("MainMenu")) ? TEXT("MainMenu (back worked)") : TEXT("NOT the main menu"), UHtsScreenHost::BackActions - St->BackBefore);
					UE_LOG(LogHtsUi, Display, TEXT("Selftest: done"));
					return false;
				}
				break;
			}
			return true;
		}), 0.25f);
	}));

	FAutoConsoleCommandWithWorldAndArgs GHtsUiCmdNotify(TEXT("hts.Ui.Notify"), TEXT("hts.Ui.Notify <text key>: posts a notification (for example notify.saved)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (UHtsUiSubsystem* S = UiSubDebug(W)) if (Args.Num() >= 1) { const FTCHARToUTF8 K(*Args[0]); S->Notify(K.Get(), TArray<FString>(), HtsUi::NoteKind::Info, 0, 4.0); }
	}));
}
#endif
