// Editor only (module HimalayanTruckSimEditor, never in a game build): builds the assets of the weather system from code, so nothing has to be clicked together and the result is the same on every machine
// (Docs/WEATHER_SYSTEM.md). Console command in the editor: hts.wx.buildassets [rebuild] [verify]
//   /Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather      the material parameter collection that AHtsSkyWeatherActor writes every frame (wet roads by altitude, puddles, snow, ice, rain, stars, wind...)
//   /Game/HimalayanTruckSim/Materials/Weather/M_HTS_PP_Weather     the full-screen weather material (rain streaks in three depth layers, snow flakes, stars, lightning flash)
//   /Game/HimalayanTruckSim/Materials/Weather/MF_HTS_WeatherSurface a material function for the road, ground and rock materials: wet darkening, puddles, snow cover and black ice from the collection
// Without "rebuild" an asset that already exists is left alone.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HtsWeatherAssets.generated.h"

UCLASS()
class UHtsWeatherAssets : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Create the three assets above; returns a report of what was made, kept or failed. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather|Editor")
	static FString BuildWeatherAssets(bool bRebuild = false, bool bVerify = false);
};
