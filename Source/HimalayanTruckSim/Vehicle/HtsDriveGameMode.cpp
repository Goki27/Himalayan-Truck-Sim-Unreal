#include "Vehicle/HtsDriveGameMode.h"

#include "CollisionQueryParams.h"
#include "Dom/JsonObject.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "Vehicle/Core/HtsVehAlerts.h"
#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/Core/HtsVehView.h"
#include "Vehicle/HtsTruckPawn.h"

AHtsDriveGameMode::AHtsDriveGameMode()
{
	DefaultPawnClass = AHtsTruckPawn::StaticClass();
	HUDClass = AHtsDriveHUD::StaticClass();
}

bool AHtsDriveGameMode::ReadSpawn(FVector& OutCm, float& OutYaw, float& OutCargo) const
{
	// the state road west of Haldwani (a long, wide stretch with lane markings) is the default spot of the first drive
	OutCm = FVector(51600.0, 419730.0, 0.0);
	OutYaw = -176.f;
	OutCargo = 0.f;
#if !UE_BUILD_SHIPPING                    // the test spot of the arguments file: a Shipping build always starts at the default spot (Docs/SECURITY_POLICY.md)
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json"))))
	{
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
		{
			double V = 0.0;
			if (Root->TryGetNumberField(TEXT("x"), V)) OutCm.X = V * 100.0;
			if (Root->TryGetNumberField(TEXT("y"), V)) OutCm.Y = V * 100.0;
			if (Root->TryGetNumberField(TEXT("yaw"), V)) OutYaw = static_cast<float>(V);
			if (Root->TryGetNumberField(TEXT("cargo"), V)) OutCargo = static_cast<float>(V);
			return true;
		}
	}
#endif
	return false;
}

FTransform AHtsDriveGameMode::MakeSpawn(float& OutCargo) const
{
	FVector P; float Yaw;
	ReadSpawn(P, Yaw, OutCargo);
	// the ground under the spot: a trace from above; the truck is dropped from a little over it and settles on its springs
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsSpawnTrace), false);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, 400000.0), FVector(P.X, P.Y, -50000.0), ECC_Visibility, Q)) P.Z = Hit.ImpactPoint.Z;
	P.Z += 90.0;
	return FTransform(FRotator(0.f, Yaw, 0.f), P);
}

AActor* AHtsDriveGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	return nullptr;                       // no player start is needed: the spawn spot comes from the arguments file
}

void AHtsDriveGameMode::RestartPlayer(AController* NewPlayer)
{
	// no player start in the map: the truck is spawned at the spot of the arguments file
	if (!NewPlayer || NewPlayer->IsPendingKillPending()) return;
	float Cargo = 0.f;
	const FTransform T = MakeSpawn(Cargo);
	RestartPlayerAtTransform(NewPlayer, T);
}

APawn* AHtsDriveGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& Transform)
{
	FActorSpawnParameters Params;
	Params.Instigator = GetInstigator();
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	float Cargo = 0.f;
	const FTransform T = MakeSpawn(Cargo);
	AHtsTruckPawn* Truck = GetWorld()->SpawnActorDeferred<AHtsTruckPawn>(AHtsTruckPawn::StaticClass(), T, nullptr, GetInstigator(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Truck)
	{
		Truck->CargoTonnes = Cargo;
		Truck->FinishSpawning(T);
	}
	return Truck;
}

// the HUD (AHtsDriveHUD::DrawHUD) is in HtsDriveHud.cpp
