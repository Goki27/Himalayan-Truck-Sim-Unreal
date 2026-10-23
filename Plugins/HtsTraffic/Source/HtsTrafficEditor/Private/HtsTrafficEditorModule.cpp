#include "HtsTrafficEditorModule.h"

#include "Modules/ModuleManager.h"
#include "SHtsTrafficPanel.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "HtsTrafficEditor"

void FHtsTrafficEditorModule::StartupModule()
{
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.Traffic.Panel"), TEXT("Opens the dockable HTS Traffic panel."), FConsoleCommandDelegate::CreateStatic(&SHtsTrafficPanel::OpenTab)));
	SHtsTrafficPanel::RegisterTab();
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FHtsTrafficEditorModule::RegisterMenus));
}

void FHtsTrafficEditorModule::ShutdownModule()
{
	SHtsTrafficPanel::UnregisterTab();
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	Commands.Reset();
}

void FHtsTrafficEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	FToolMenuSection& Section = Menu->AddSection("HtsTraffic", LOCTEXT("HtsTrafficSection", "Cargo Craft Traffic"));
	Section.AddMenuEntry("HtsTrafficPanel", LOCTEXT("HtsTrafficPanel", "Open the HTS Traffic panel"), LOCTEXT("HtsTrafficPanelTip", "Loads a road graph, drives the simulation clock, shows tier counts and step cost."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { SHtsTrafficPanel::OpenTab(); })));
}

IMPLEMENT_MODULE(FHtsTrafficEditorModule, HtsTrafficEditor)

#undef LOCTEXT_NAMESPACE
