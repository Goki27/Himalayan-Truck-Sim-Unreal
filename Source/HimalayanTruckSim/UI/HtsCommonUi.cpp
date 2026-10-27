#include "UI/HtsCommonUi.h"

#include "Input/UIActionBindingHandle.h"
#include "Blueprint/WidgetTree.h"
#include "UI/HtsUiSubsystem.h"
#include "Widgets/Layout/SBox.h"

void UHtsSlateContent::SetContent(TSharedRef<SWidget> InContent)
{
	Content = InContent;
}

TSharedRef<SWidget> UHtsSlateContent::RebuildWidget()
{
	return SNew(SBox)[ Content.IsValid() ? Content.ToSharedRef() : SNullWidget::NullWidget ];
}

void UHtsSlateContent::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Content.Reset();
}

int32 UHtsScreenHost::BackActions = 0;

UHtsScreenHost::UHtsScreenHost(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIsBackHandler = true;
	bAutoActivate = true;
}

bool UHtsScreenHost::ScreenGoesBack(HtsUi::Screen S)
{
	return S != HtsUi::Screen::MainMenu && S != HtsUi::Screen::Delivery && S != HtsUi::Screen::Loading && S != HtsUi::Screen::Boot && S != HtsUi::Screen::Drive;
}

FUIInputConfig UHtsScreenHost::ConfigFor(bool bGameBelowIn)
{
	// the menu takes every key; over the paused game the game keeps its own (the pawn reads its pause keys), and the cursor stays visible in both
	return FUIInputConfig(bGameBelowIn ? ECommonInputMode::All : ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, EMouseLockMode::DoNotLock, false);
}

void UHtsScreenHost::Bind(UHtsUiSubsystem* InSystem, TSharedRef<SWidget> InContent, HtsUi::Screen InScreen, bool bInBack, bool bInGameBelow)
{
	System = InSystem;
	if (Inner) Inner->SetContent(InContent);
	else Pending = InContent;
	Screen = InScreen;
	bBack = bInBack;
	bGameBelow = bInGameBelow;
	bIsBackHandler = bInBack;
}

bool UHtsScreenHost::Initialize()
{
	const bool bOk = Super::Initialize();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		Inner = WidgetTree->ConstructWidget<UHtsSlateContent>(UHtsSlateContent::StaticClass());
		WidgetTree->RootWidget = Inner;   // the screen stands in a real widget tree: CommonUI finds the owner of a binding through it
		if (Pending.IsValid()) { Inner->SetContent(Pending.ToSharedRef()); Pending.Reset(); }
	}
	return bOk;
}

TOptional<FUIInputConfig> UHtsScreenHost::GetDesiredInputConfig() const
{
	return ConfigFor(bGameBelow);
}

bool UHtsScreenHost::NativeOnHandleBackAction()
{
	if (!bBack) return false;
	++BackActions;
	if (UHtsUiSubsystem* S = System.Get()) S->Post(HtsUi::FlowEvent::Back);   // the flow decides where back goes; the stack follows the flow
	return true;
}
