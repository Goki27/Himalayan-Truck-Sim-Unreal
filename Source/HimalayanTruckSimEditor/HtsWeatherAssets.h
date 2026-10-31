// Editor only (module HimalayanTruckSimEditor, never in a game build): builds the assets of the weather system from code, so nothing has to be clicked together and the result is the same on every machine
// (Docs/WEATHER_SYSTEM.md). Console command in the editor: hts.wx.buildassets [rebuild] [verify]
//   /Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather      the material parameter collection that AHtsSkyWeatherActor writes every frame (wet roads by altitude, puddles, snow, ice, rain, stars, wind...)
//   /Game/HimalayanTruckSim/Materials/Weather/M_HTS_PP_Weather     the full-screen weather material (rain streaks in three depth layers, snow flakes, stars, lightning flash)
//   /Game/HimalayanTruckSim/Materials/Weather/MF_HTS_WeatherSurface a material function for the road, ground and rock materials: wet darkening, puddles, snow cover and black ice from the collection
// Without "rebuild" an asset that already exists is left alone.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

class UMaterial;


#include "HtsWeatherAssets.generated.h"

UCLASS()
class UHtsWeatherAssets : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Create the three assets above; returns a report of what was made, kept or failed. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather|Editor")
	static FString BuildWeatherAssets(bool bRebuild = false, bool bVerify = false);

	/** Put MF_HTS_WeatherSurface between a material's base colour / roughness and its outputs (what fed them feeds the function; the function feeds the outputs). Idempotent; refuses a material with no base colour; bVerify waits for the shader compiler and reports the errors; bSave writes an asset (never a transient material); bGround (natural ground: the landscape) feeds the call's Ground input a constant 1 (HtsEnv::GroundWetRoughnessFloor, no puddles), also on a material that is already hooked. Returns a report. */
	static FString HookWeatherSurface(UMaterial* Material, bool bSave = false, bool bVerify = false, bool bGround = false);
	/** True when the material already calls MF_HTS_WeatherSurface. */
	static bool IsWeatherSurfaceHooked(const UMaterial* Material);
	/** True when the material calls the function AND the call's colour and roughness inputs are connected to something. A hooked material that is not connected is broken (the function was rebuilt under it with other ids, or a load dropped the links): it shows the function's grey 0.2 and loses its paint. */
	static bool IsWeatherSurfaceConnected(const UMaterial* Material);

	/** The same by asset path ("/Game/HimalayanTruckSim/Roads/Materials/M_HTS_Road"), callable from the editor tools: loads the material, hooks it, verifies the shader compile, saves it when bSave. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather|Editor")
	static FString HookWeatherSurfaceByPath(const FString& MaterialPath, bool bSave = true, bool bGround = false);
	/** The road material (parent of every MI_HTS_Road_*) and the landscape material: what the producer sees as road and ground. Rocks and trees keep their own materials. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather|Editor")
	static FString HookRoadAndGround(bool bSave = true);
};
