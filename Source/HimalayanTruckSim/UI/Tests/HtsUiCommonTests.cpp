// Hts.Ui.Common: the facts of the CommonUI layer that need no running game (docs/UI_COMMONUI_PLAN.md): which screens go back with Esc / B, what input config each asks for, that the switch exists.
// The behaviour with a player (the screen on the stack, the back action reaching it) is proven by the scripted run: -ExecCmds="hts.Ui.Selftest" in a game with hts.Ui.Common=1.
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/IConsoleManager.h"
#include "Input/UIActionBindingHandle.h"
#include "Misc/AutomationTest.h"
#include "UI/HtsCommonUi.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiCommonTest, "Hts.Ui.Common", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiCommonTest::RunTest(const FString& Parameters)
{
	using HtsUi::Screen;
	// a menu takes every key; over the paused game the game keeps its own
	const FUIInputConfig Menu = UHtsScreenHost::ConfigFor(false);
	const FUIInputConfig Over = UHtsScreenHost::ConfigFor(true);
	TestEqual(TEXT("a menu asks for menu input"), static_cast<int32>(Menu.GetInputMode()), static_cast<int32>(ECommonInputMode::Menu));
	TestEqual(TEXT("the pause menu shares the input with the game"), static_cast<int32>(Over.GetInputMode()), static_cast<int32>(ECommonInputMode::All));
	TestEqual(TEXT("no mouse capture in a menu"), static_cast<int32>(Menu.GetMouseCaptureMode()), static_cast<int32>(EMouseCaptureMode::NoCapture));
	TestFalse(TEXT("the cursor stays visible"), Menu.HideCursorDuringViewportCapture());

	// Esc / B go back on every screen except the ones that have their own way on
	for (const Screen S : { Screen::Settings, Screen::Credits, Screen::ProfileCreate, Screen::Hub, Screen::JobBoard, Screen::Prep, Screen::Garage, Screen::Pause })
		TestTrue(FString::Printf(TEXT("%s goes back"), ANSI_TO_TCHAR(HtsUi::ScreenName(S))), UHtsScreenHost::ScreenGoesBack(S));
	for (const Screen S : { Screen::MainMenu, Screen::Delivery, Screen::Loading, Screen::Boot, Screen::Drive })
		TestFalse(FString::Printf(TEXT("%s does not go back"), ANSI_TO_TCHAR(HtsUi::ScreenName(S))), UHtsScreenHost::ScreenGoesBack(S));

	TestNotNull(TEXT("the switch hts.Ui.Common exists"), IConsoleManager::Get().FindConsoleVariable(TEXT("hts.Ui.Common")));
	return true;
}

#endif
