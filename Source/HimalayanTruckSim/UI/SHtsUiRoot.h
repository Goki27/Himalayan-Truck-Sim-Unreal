// The Slate root of the front end and the pieces every screen shares:
//   SHtsUiRoot       layers: the screen, a modal question over it, the loading screen, the toast stack. It lets the mouse and the keys through to the game when nothing is shown.
//   SHtsScreenBase   the base of a full screen: it finds the first control to light, turns Esc / B into the Back event, and remembers whether the last input came from a gamepad (the key hints follow it).
//   SHtsConfirm      a question with two buttons over a dimmed screen.
//   SHtsLoading      the loading screen: title, stage, bar that never goes back, a tip, "press any key" when the load asks for it.
//   SHtsNotifyStack  the notification toasts at the top right.
// Docs/UI_SYSTEM.md.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UHtsUiSubsystem;
class SBox;

class SHtsScreenBase : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsScreenBase) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return false; }

protected:
	/** The screen builds its content in its own Construct and then tells the base which widget gets the focus first. */
	void SetInitialFocus(TSharedPtr<SWidget> Widget);
	/** True when Back (Esc, gamepad B) should leave this screen; the main menu says false. */
	virtual bool WantsBack() const { return true; }
	UHtsUiSubsystem* Sys() const { return Host.Get(); }

	TWeakObjectPtr<UHtsUiSubsystem> Host;

private:
	TWeakPtr<SWidget> FocusTarget;
	int32 FocusTries = 0;
	float ShownFor = 0.f;
};

class SHtsUiRoot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsUiRoot) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetScreen(TSharedPtr<SWidget> Widget);
	void SetModal(TSharedPtr<SWidget> Widget);
	void SetLoading(TSharedPtr<SWidget> Widget);
	/** The black curtain behind the screens (0 clear .. 1 black): the menu camera closes it at the end of each pass of its flight. */
	void SetCurtain(float Alpha) { CurtainAlpha = FMath::Clamp(Alpha, 0.f, 1.f); }
	bool HasScreen() const { return bHasScreen; }
	bool HasModal() const { return bHasModal; }
	TSharedPtr<SWidget> GetScreenWidget() const { return ScreenWidget; }

private:
	void RefreshVisibility();

	TSharedPtr<SBox> ScreenBox, ModalBox, LoadingBox;
	TSharedPtr<SWidget> ScreenWidget;
	bool bHasScreen = false, bHasModal = false, bHasLoading = false;
	float CurtainAlpha = 0.f;
};

class SHtsConfirm : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsConfirm) : _bDanger(false) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ATTRIBUTE(FString, Body)
		SLATE_ARGUMENT(FString, YesLabel)
		SLATE_ARGUMENT(FString, NoLabel)
		SLATE_ARGUMENT(bool, bDanger)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

class SHtsLoading : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsLoading) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool WantsBack() const override { return false; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
};

class SHtsNotifyStack : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsNotifyStack) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Rebuild();

	TWeakObjectPtr<UHtsUiSubsystem> Host;
	TSharedPtr<class SVerticalBox> Column;
	TArray<int32> ShownIds;
	TArray<int32> ShownCounts;
	FString ShownLanguage;
};
