// UHtsUiSubsystem: the front end of the game (Docs/UI_SYSTEM.md). It owns what the plain-C++ UI core decides (texts in Hindi and English, settings with their file, the control bindings, the screen flow, the notification queue, the loading model)
// and the engine side of it: it builds the Slate screens, applies the settings to the engine (console variables, window mode, volume, UI scale, language), runs the effects the flow asks for (save, load, pause, input mode, quit) and keeps the menu camera.
// The screens (UI/SHts*.h) only draw and send events: they call Post(FlowEvent), read texts with T() and edit the settings through EditSettings() + SettingsEdited().
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UI/Core/HtsUiCue.h"
#include "UI/Core/HtsUiFlow.h"
#include "UI/Core/HtsUiFlyPath.h"
#include "UI/Core/HtsUiNotify.h"
#include "UI/Core/HtsUiSettings.h"
#include "UI/Core/HtsUiStrings.h"
#include "HtsUiSubsystem.generated.h"

class APlayerController;
class ACameraActor;
class SHtsUiRoot;
class SWidget;
class UHtsUiRootWidget;
class UCommonActivatableWidgetStack;
class UHtsInputDevices;
class UHtsEconomySubsystem;
enum class EHtsEconomyEvent : uint8;

/** Which part of the settings changed: the subsystem applies that part (and saves). */
enum class EHtsUiSettingsPart : uint8 { Graphics, Display, Audio, Controls, Gameplay, Access, Language };

/** The user widget that carries the Slate root of the front end into the viewport (no Blueprint asset, like the world map widget). */
UCLASS()
class HIMALAYANTRUCKSIM_API UHtsUiRootWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UHtsUiSubsystem* InSubsystem);
	TSharedPtr<SHtsUiRoot> GetRoot() const { return Root; }
	/** The CommonUI stack the screens live on when hts.Ui.Common is on (made on first use). */
	UCommonActivatableWidgetStack* GetScreenStack();
	void ClearScreenStack();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UHtsUiSubsystem> Subsystem;
	TSharedPtr<SHtsUiRoot> Root;
	UPROPERTY(Transient)
	TObjectPtr<UCommonActivatableWidgetStack> ScreenStack;
};

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsUiSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** For automation tests: loads the texts, presets, default settings and bindings without a game instance (no ticker, no screens). */
	void InitializeForTesting();

	static UHtsUiSubsystem* Get(const UObject* WorldContext);
	/** Does the game start with the front end (main menu) or straight in the truck? Yes unless the cvar hts.Ui.FrontEnd is 0 or the command line has -HtsDirectDrive (scripted drives and test runs; not in shipping builds). */
	static bool FrontEndWanted();

	// ---------------------------------------------------------------- data
	/** False when Data/Ui/strings.json or graphics_presets.json could not be used: GetLoadProblem says why (the old screens keep working then). */
	bool IsReady() const { return bReady; }
	const FString& GetLoadProblem() const { return LoadProblem; }

	/** The text of a key in the language of the settings (a missing key shows "!key!"). */
	FString T(const char* Key) const;
	FString TF(const char* Key, const TArray<FString>& Args) const;
	FString Rupees(double Amount) const;
	FString Km(double Kilometres) const;
	FString Duration(double Minutes) const;
	FString Digits(const FString& Text) const;
	/** The economy of the running career (nullptr when its data is unusable). */
	UHtsEconomySubsystem* GetEconomy() const { return Economy; }
	/** For automation tests: an economy made without a game instance. */
	void SetEconomyForTesting(UHtsEconomySubsystem* InEconomy) { Economy = InEconomy; }
	/** For automation tests: the Slate root without a viewport or a player (the screens can be shown and clicked in an offscreen window). */
	void InitializeRootForTesting();
	/** For automation tests: the events the screens have queued and not yet run. */
	int32 QueuedEventCount() const { return Queue.Num(); }
	TSharedPtr<SHtsUiRoot> GetRootForTesting() const { return Root; }
	/** The front end for a console command or a test: the event is run at once, the way a click or a key of a screen would after its queue turn. */
	void RunFlowNow(HtsUi::FlowEvent E) { RunFlow(E); }
	FString DescribeState() const;
	/** Called by the input log: writes the first key / click of each screen to the log. */
	void NoteInput(const TCHAR* What);
	/** For automation tests: the flow sees a saved career, a named driver, a chosen start town and a truck standing on the ground (a career is created by the flow itself) (no map subsystem, no player); the economy stays real. */
	void AssumeCareerForTesting(bool bOn) { bAssumeCareer = bOn; }
	/** The input mode the last InputMenu / InputGame effect asked for (-1 none yet, 0 game, 1 menu), recorded also when there is no player controller. */
	int32 LastInputMode() const { return LastInputModeSeen; }
	/** Selects the first job of the board the player can take (what a click on a card does before JobAccepted); false when there is none. */
	bool DebugPickFirstJob();
	FString PlaceName(const std::string& PlaceId) const;
	FString CargoName(const std::string& CargoId) const;
	FString TruckName(const std::string& TruckId) const;
	/** A number with a fixed count of decimals, in the digits of the language setting. */
	FString Num(double Value, int32 Decimals) const;
	HtsUi::Lang GetLanguage() const { return Settings.Language.Language; }
	const HtsUi::StringTable& GetStrings() const { return Strings; }

	// ---------------------------------------------------------------- settings
	const HtsUi::Settings& GetSettings() const { return Settings; }
	/** Change a value, then call SettingsEdited with the part you changed. */
	HtsUi::Settings& EditSettings() { return Settings; }
	void SettingsEdited(EHtsUiSettingsPart Part);
	const HtsUi::PresetTable& GetPresets() const { return Presets; }
	HtsUi::BindingMap& GetBindings() { return Bindings; }
	const HtsUi::BindingMap& GetBindings() const { return Bindings; }
	/** After the player changed a binding: stores the changes in the settings and saves. */
	void BindingsEdited();
	/** The key now in effect for an action slot (the pawn asks this when it builds its key lists). */
	FKey GetEffectiveKey(const FString& ActionName, HtsUi::BindSlot Slot) const;
	FSimpleMulticastDelegate OnBindingsChanged;

	/** The sound moments of the front end (HtsUiCue.h) with the screen they happened on; the menu audio listens here. */
	TMulticastDelegate<void(HtsUi::Cue, HtsUi::Screen)> OnUiCue;
	void FireCue(HtsUi::Cue C) { OnUiCue.Broadcast(C, Flow.Current()); }
	/** The audio volume of one bus, 0 .. 1, master included (engine, world, music, ui, voice). */
	float GetBusVolume(const FString& Bus) const;
	HtsUi::DisplayRevert& GetRevert() { return Revert; }
	/** The resolutions the display offers, biggest first (a fallback list when the engine reports none). */
	TArray<FIntPoint> GetResolutions() const;
	/** Applies resolution and window mode of the settings to the engine (the caller started the revert timer). */
	void ApplyDisplayNow();

	// ---------------------------------------------------------------- flow and screens
	HtsUi::Screen CurrentScreen() const { return Flow.Current(); }
	HtsUi::Modal CurrentModal() const { return Flow.CurrentModal(); }
	/** The event is handled at the start of the next frame (a click must not rebuild the screen it came from). */
	void Post(HtsUi::FlowEvent E);
	/** Starts the front end for a local player: the boot screen, then the main menu. Does nothing without data. */
	void StartFrontEnd(APlayerController* PC);
	bool IsFrontEndActive() const { return bFrontEnd; }
	/** How many flights the menu camera has (one per start area; 0 = the menu camera stands still). */
	int32 GetMenuPathCount() const { return static_cast<int32>(MenuPaths.Items.size()); }
	/** "Almora, Rs 25,000": where the career started and the money, for the Continue button and the depot. */
	FString ProfileHint() const;
	HtsUi::FlowContext BuildContext() const;
	/** The settings screen opened from a place that is not in the flow (the pause menu's controls button): which tab to show first. */
	int32 ConsumeSettingsTab();
	void SetSettingsTab(int32 Tab) { PendingSettingsTab = Tab; }
	/** The new driver form: name and money preset typed so far (read by the profile screen and by the flow context). */
	FString DraftName;
	int32 DraftCompany = 0;
	int32 DraftEconomy = 1;

	// ---------------------------------------------------------------- messages and loading
	void Notify(const char* Key, const TArray<FString>& Args = TArray<FString>(), HtsUi::NoteKind Kind = HtsUi::NoteKind::Info, int32 Priority = 0, double Seconds = 4.0, double Cooldown = 0.0);
	HtsUi::Notifier& GetNotes() { return Notes; }
	HtsUi::LoadingModel& GetLoading() { return Loading; }
	/** Shows the pause menu is the front end's (the HUD does not draw its own while this is true). */
	bool IsPauseMenuShown() const { return Flow.Current() == HtsUi::Screen::Pause || (Flow.IsPaused() && Flow.Current() != HtsUi::Screen::Drive); }

	/** Console / test hooks: show a screen by name without the flow (the screenshots use them). */
	void DebugShowScreen(HtsUi::Screen S);
	/** hts.Ui.Post PauseKey: the pawn pauses itself and the flow only follows it, so a bare PauseKey event is undone the same tick ("pause" pictures showed the drive). This presses the real pause key. */
	void DebugPressPause();
	TSharedPtr<SWidget> DebugBuildScreen(HtsUi::Screen S);
	UHtsUiRootWidget* GetRootWidget() const { return RootWidget; }
	/** The device layer the Settings > Devices page talks to (the game instance's subsystem, or the one a test set). */
	UHtsInputDevices* GetInputDevices() const;
	void SetInputDevicesForTesting(UHtsInputDevices* Devices) { InputDevicesForTest = Devices; }
	/** True while CommonUI carries the screens (hts.Ui.Common 1 and the root is in the viewport): it then sets the input mode and handles back. */
	bool UsesCommonUi() const;

	APlayerController* GetPlayerController() const { return Player.Get(); }
#if !UE_BUILD_SHIPPING
	/** The developer's jump menu opened a level for a spot (UI/HtsDevSpotMenu.h): that level is a direct drive like a scripted one; the front end of the last level (a menu, its pause) is left behind. */
	void DevLeaveFrontEnd() { bFrontEnd = false; Player.Reset(); Queue.Reset(); Flow = HtsUi::Flow(); }
#endif

private:
	bool TickFrame(float Dt);
	void LoadData();
	void LoadSettings();
	void ApplyLanguageSwitch();
	void SaveSettingsNow();
	void ApplyAllSettings();
	void ApplyGraphics();
	void ApplyAudio();
	void ApplyAccess();
	void ApplyGameplay();
	void ApplyLanguage();
	void EnsureRoot();
	void ShowScreen(HtsUi::Screen S);
	void RefreshScreen();
	void SyncPresentation();
	TSharedRef<SWidget> BuildScreen(HtsUi::Screen S);
	void ShowModal(HtsUi::Modal M);
	void RunFlow(HtsUi::FlowEvent E);
	void RunEffects(const HtsUi::FlowResult& R);
	void RunEffect(HtsUi::Effect E);
	void SetInputMode(bool bMenu);
	void ShowOnStack(HtsUi::Screen S);
	/** A wheel, pedal box or pad was plugged in or pulled out (the input-devices layer): the toast. */
	void OnDeviceEvent(bool bConnected, const FString& Name);
	void InjectKey(const FKey& Key);
	void FollowPawnPause();
	void RegisterInputLog();
	void SpawnMenuCamera();
	void RemoveMenuCamera();
	UFUNCTION()
	void OnStartSelectedByMap(FName AreaId);
	void OnChooseBackFromMap();
	void OnEconomyEvent(EHtsEconomyEvent Event);

	HtsUi::StringTable Strings;
	HtsUi::PresetTable Presets;
	HtsUi::Settings Settings;
	HtsUi::BindingMap Bindings;
	HtsUi::Flow Flow;
	HtsUi::Notifier Notes;
	HtsUi::LoadingModel Loading;
	HtsUi::DisplayRevert Revert;
	FString LoadProblem;
	bool bReady = false;
	bool bFrontEnd = false;
	FDelegateHandle DeviceEventHandle;
	UHtsInputDevices* InputDevicesForTest = nullptr;   // a test sets it (rooted there); the game finds the subsystem of the game instance
	bool bSettingsDirty = false;
	bool bLangOverridden = false;            // -HtsLang=hi on the command line (not shipping): the language of this run, never saved
	HtsUi::Lang LangOfFile = HtsUi::Lang::En;
	double SaveAt = 0.0;
	int32 PendingSettingsTab = -1;
	TArray<HtsUi::FlowEvent> Queue;
	FTSTicker::FDelegateHandle TickHandle;
	double ClockSeconds = 0.0;
	double PauseResumeWait = -1.0;
	bool bPawnPausedSeen = false;
	TSharedPtr<class IInputProcessor> InputLog;   // logs the first key and the first click of each screen (LogHtsUi: Input: ...)
	int32 InputKeyLoggedOn = -1, InputMouseLoggedOn = -1;
	bool bAssumeCareer = false;
	int32 LastInputModeSeen = -1;

	TWeakObjectPtr<APlayerController> Player;
	UPROPERTY(Transient)
	TObjectPtr<UHtsUiRootWidget> RootWidget;
	UPROPERTY(Transient)
	TObjectPtr<UHtsEconomySubsystem> Economy;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> MenuCamera;
	TSharedPtr<SHtsUiRoot> Root;
	HtsUi::Screen ShownScreen = HtsUi::Screen::Count;
	HtsUi::Modal ShownModal = HtsUi::Modal::Count;
	double LoadingFailedAt = -1.0;
	FKey PendingRelease;
	FVector MenuCameraBase = FVector::ZeroVector;
	FVector MenuCameraForward = FVector::ForwardVector;
	double MenuCameraTime = 0.0;
	HtsUi::FlyPaths MenuPaths;              // the flights of the menu camera (Data/Ui/menu_paths.json), one per start area
	int32 MenuPathIndex = -1;
	float PadPollClock = 0.f;
	bool bPadAttached = true;
	bool bPadSeen = false;
	bool bWorldMapShown = false;
	FDelegateHandle ChooseBackHandle;
	bool bCareerReady = false;
	FString ProfileNameSaved;
	int32 ProfileCompanySaved = 0;
	int32 ProfileEconomySaved = 1;
};
