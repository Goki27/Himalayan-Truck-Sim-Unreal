#include "HtsTrafficEditorModule.h"

#include "Editor.h"
#include "Engine/World.h"
#include "HtsTrafficSubsystem.h"
#include "Modules/ModuleManager.h"
#include "UObject/ObjectSaveContext.h"
#include "SHtsTrafficPanel.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "HtsTrafficEditor"

void FHtsTrafficEditorModule::StartupModule()
{
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.Traffic.Panel"), TEXT("Opens the dockable HTS Traffic panel."), FConsoleCommandDelegate::CreateStatic(&SHtsTrafficPanel::OpenTab)));
	SHtsTrafficPanel::RegisterTab();
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FHtsTrafficEditorModule::RegisterMenus));
	// a traffic actor saved by older code and loaded back (World Partition loads it with its cell) is destroyed before the level saves,
	// so that save deletes its actor file too; this session's own traffic is never saved (UCLASS(Transient)) and keeps driving
	PreSaveHandle = FEditorDelegates::PreSaveWorldWithContext.AddLambda([](UWorld* World, FObjectPreSaveContext)
	{
		if (UHtsTrafficSubsystem* Sys = World ? World->GetSubsystem<UHtsTrafficSubsystem>() : nullptr) Sys->DestroyLeftoverTrafficActors(*World, true);
	});
}

void FHtsTrafficEditorModule::ShutdownModule()
{
	SHtsTrafficPanel::UnregisterTab();
	FEditorDelegates::PreSaveWorldWithContext.Remove(PreSaveHandle);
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
