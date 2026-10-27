// The settings screen in Slate: six pages (graphics, audio, controls, gameplay, accessibility, language) of rows that work with the keyboard, the mouse and the gamepad. Every change is applied at once (a display mode change asks for a confirmation and
// comes back by itself after 15 seconds), the file is saved by the subsystem, and the controls page rebinds keys with conflict handling. What a value may be, its limits and the presets live in the UI core (UI/Core/HtsUiSettings.h).
#pragma once

#include "CoreMinimal.h"
#include "UI/Core/HtsUiSettings.h"
#include "UI/SHtsUiRoot.h"

class SBox;
class SHorizontalBox;
class SHtsButton;
class SHtsRow;
namespace HtsInp { struct AxisCal; struct InputProfile; }

class SHtsSettings : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsSettings) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
		SLATE_ARGUMENT(int32, Tab)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	friend class FHtsUiDevicesTest;   // the automation test of the devices page drives the assign and calibrate steps

private:
	static constexpr int32 TabCount = 7;

	void SetTab(int32 NewTab);
	void BuildTabs();
	TSharedRef<SWidget> BuildPage(int32 Page);
	TSharedRef<SWidget> BuildGraphics();
	TSharedRef<SWidget> BuildAudio();
	TSharedRef<SWidget> BuildControls();
	TSharedRef<SWidget> BuildGameplay();
	TSharedRef<SWidget> BuildAccess();
	TSharedRef<SWidget> BuildDevices();   // SHtsDevicesPage.cpp
	TSharedRef<SWidget> BuildLanguage();

	// rows
	TSharedRef<SWidget> Heading(const FString& Text) const;
	TSharedRef<SWidget> ChoiceRow(const FString& Label, TFunction<FString()> Value, TFunction<void(int32)> OnStep, const FString& Detail = FString(), TFunction<FString()> DetailFn = nullptr);   // DetailFn: a description that follows the chosen value
	TSharedRef<SWidget> ToggleRow(const FString& Label, TFunction<bool()> Get, TFunction<void(bool)> Set, const FString& Detail = FString());
	TSharedRef<SWidget> SliderRow(const FString& Label, double Min, double Max, double Step, TFunction<double()> Get, TFunction<void(double)> Set, TFunction<FString(double)> Format, const FString& Detail = FString());
	TSharedRef<SWidget> ActionRow(const FString& Label, const FString& Value, FSimpleDelegate OnActivate, const FString& Detail = FString());
	TSharedRef<SWidget> BindingRow(const FString& Action, const FString& ActionName);
	void ResetPage();

	// controls page
	void StartCapture(const FString& Action, HtsUi::BindSlot Slot);
	void FinishCapture(const FString& KeyName, bool bClear);
	void CancelCapture(bool bTell);
	void AskSwap(const FString& Action, HtsUi::BindSlot Slot, const FString& Key, const FString& OtherAction);
	void AnswerSwap(bool bYes);
	void RefreshBindingLabels();
	FString KeyLabel(const FString& KeyName) const;
	FString ActionName(const FString& Action) const;
	void ShowCaptureOverlay(const FString& Text, bool bAsk);
	void HideCaptureOverlay();

	// devices page (SHtsDevicesPage.cpp)
	void DevicesTick();
	void DevAssign(int32 Role);
	void DevCalibrate(int32 Role);
	void DevCancel(bool bTell);
	void DevAssignShifter(int32 Control, int32 Position);
	void DevUnbindFocused();
	FString DevShifterLabel(int32 Control, int32 Position) const;
	void PollDeviceKeyCapture();   // Controls > Keys: a wheel button or a pad key pressed while a key slot waits
	void DevEditProfile(TFunction<void(HtsInp::InputProfile&)> Fn);
	void DevEditAxis(int32 Role, TFunction<void(HtsInp::AxisCal&)> Fn);
	FString DevRoleName(int32 Role) const;
	FString DevBoundLabel(int32 Role) const;
	FString DevSourceLabel(const FString& Device, const FString& Key) const;
	FString DevSignature() const;
	double DevLive(int32 Role, bool bBipolar) const;

	UHtsUiSubsystem* S() const { return Sys(); }

	int32 Tab = 0;
	TSharedPtr<SBox> PageBox;
	TSharedPtr<SHorizontalBox> TabRow;
	TSharedPtr<SBox> OverlayBox;
	TArray<TSharedPtr<SHtsButton>> TabButtons;
	TMap<FString, TSharedPtr<SHtsButton>> SlotButtons;   // "Action|slot"
	FString DetailText;

	// devices page
	int32 DevRole = -1;            // the role being assigned or calibrated, -1 = none
	bool bDevLearning = false;     // a calibration is running (the second press ends it)
	int32 DevResetAsk = -1;        // the device whose reset waits for its second press
	FString DevStatus;             // the line under the heading
	FString DevListSig;            // the devices as the page was built: a change builds it again
	int32 DevShifterControl = -1;  // the lever control being assigned (0 gate, 1 reverse, 2 range, 3 splitter), -1 = none
	int32 DevShifterPos = 0;       // the gate position being assigned
	TArray<TSharedPtr<SHtsRow>> DevShifterRows;   // the rows of the lever, to know which one the player stands on (Backspace clears it)
	TArray<int32> DevShifterCodes;                // Control * 16 + Position of each row above

	// the display mode the player is choosing (applied by the "apply" row)
	int32 PendingMode = 1;
	FIntPoint PendingResolution = FIntPoint(1920, 1080);

	// rebinding
	bool bCapturing = false, bAsking = false;
	FString CaptureAction;
	HtsUi::BindSlot CaptureSlot = HtsUi::BindSlot::Key1;
	FString SwapKey, SwapOther;
	TSharedPtr<SHtsButton> SwapYes, SwapNo;
};
