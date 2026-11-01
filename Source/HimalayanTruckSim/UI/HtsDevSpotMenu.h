// The developer's jump menu (Docs/DRIVING.md, "Developer jump menu"; never in Shipping, Docs/SECURITY_POLICY.md): a small DEV button in the corner of the game viewport and key F10 open a list of the
// test places of Data/Dev/dev_spots.json ("Corridor (start)" on top); a click puts the player truck there, ready to drive (AHtsTruckPawn::DevJumpTo), or, from another map, opens the spot's level with the
// option ?HtsDevSpot=<id> so the game mode starts the truck at the spot (AHtsDriveGameMode::ReadSpawn). Console: hts.Dev.List, hts.Dev.Go <id>, hts.Dev.Menu 0|1. The rules are plain C++ (UI/Core/HtsUiDevSpots.h).
// The UI subsystem starts it (UHtsUiSubsystem::Initialize); it keeps its own ticker, so it works with or without the front end and on every map.
#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "UI/Core/HtsUiDevSpots.h"

class UWorld;

namespace HtsDevMenu
{
	/** Starts the menu (counted: one per game instance; the last Stop removes it). */
	void Start();
	void Stop();
	/** Data/Dev/dev_spots.json, read and checked; what is wrong with it goes to the log. */
	HtsUi::DevSpotFile LoadSpots();
	/** The spot with this id when it belongs to the map of World (the level a pick on another map opened); false with the reason. */
	bool FindSpotForWorld(const UWorld* World, const FString& Id, HtsUi::DevSpot& Out, FString& OutWhy);
	/** A pick (the list, hts.Dev.Go): moves the truck, or opens the spot's level; false with the reason when it cannot. OutMessage says what happened. */
	bool Go(UWorld* World, const FString& Id, FString& OutMessage);
}
#endif
