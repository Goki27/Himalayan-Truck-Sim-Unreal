// CommonUI for the front end (Docs/UI_COMMONUI_PLAN.md): the screens stay our Slate widgets and our flow machine decides what is on top; CommonUI carries them as activatable widgets on a stack, so
// the back action (Esc, gamepad B), the input config (menu over nothing, menu over the paused game) and the focus come from its action router. Off by default (hts.Ui.Common 0) until proven in real Play.
// Needs, in the project: GameViewportClientClassName = CommonGameViewportClient (DefaultEngine.ini) and CommonInputSettings.InputData = /CommonUI/GenericInputData (DefaultGame.ini).
#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Components/Widget.h"
#include "UI/Core/HtsUiFlow.h"

#include "HtsCommonUi.generated.h"

class UHtsUiSubsystem;

/** A UMG widget whose content is a Slate widget made elsewhere: it lets a plain Slate screen stand in the widget tree of an activatable widget (CommonUI finds the owner of an input binding by walking those trees). */
UCLASS()
class HIMALAYANTRUCKSIM_API UHtsSlateContent : public UWidget
{
	GENERATED_BODY()

public:
	void SetContent(TSharedRef<SWidget> InContent);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	TSharedPtr<SWidget> Content;
};

/** One front-end screen on the activatable stack: it shows the Slate screen it was given and tells CommonUI how input should work while it is the top screen. */
UCLASS()
class HIMALAYANTRUCKSIM_API UHtsScreenHost : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UHtsScreenHost(const FObjectInitializer& ObjectInitializer);

	/** bBack: Esc / gamepad B go back (the main menu, the statement and the loading screen do not). bGameBelow: the game runs behind it (the pause menu), so the game keeps its keys. */
	void Bind(UHtsUiSubsystem* InSystem, TSharedRef<SWidget> InContent, HtsUi::Screen InScreen, bool bInBack, bool bInGameBelow);

	/** The input config the screen asks for: Menu (the UI only) or All (the pause menu over the game). Public so a test can read it. */
	static FUIInputConfig ConfigFor(bool bGameBelow);
	/** How many times CommonUI's back action reached a screen (the proof run counts them). */
	static int32 BackActions;
	/** Whether a screen goes back with Esc / B. */
	static bool ScreenGoesBack(HtsUi::Screen S);

protected:
	virtual bool Initialize() override;
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
	virtual bool NativeOnHandleBackAction() override;

private:
	TWeakObjectPtr<UHtsUiSubsystem> System;
	UPROPERTY(Transient)
	TObjectPtr<UHtsSlateContent> Inner;
	TSharedPtr<SWidget> Pending;   // the screen given by Bind before the widget tree exists
	HtsUi::Screen Screen = HtsUi::Screen::Boot;
	bool bBack = true;
	bool bGameBelow = false;
};
