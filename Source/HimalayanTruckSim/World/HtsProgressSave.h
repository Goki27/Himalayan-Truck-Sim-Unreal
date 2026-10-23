// UHtsProgressSave: the save slot of a career as far as the world map is concerned: what is unlocked, the stats the unlock rules look at, the start area the career began at and the last position of the truck.
// The content is the JSON text of HtsWorld::ProgressState (World/Core/HtsWorldProgress.h): the format, its versions and its tests live in the plain C++ core, this object only carries the text into a save slot.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "HtsProgressSave.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsProgressSave : public USaveGame
{
	GENERATED_BODY()

public:
	/** Save slot of the career (user index 0). */
	static const TCHAR* SlotName() { return TEXT("HtsProgress"); }

	/** Version of this wrapper (the version of the progress text is inside the text). */
	UPROPERTY(SaveGame)
	int32 FormatVersion = 1;

	/** HtsWorld::ProgressState as JSON text. */
	UPROPERTY(SaveGame)
	FString Payload;
};
