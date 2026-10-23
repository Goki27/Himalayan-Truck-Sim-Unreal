#include "Vehicle/HtsDriveGameMode.h"

#include "CollisionQueryParams.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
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

void AHtsDriveHUD::DrawHUD()
{
	Super::DrawHUD();
	const AHtsTruckPawn* Truck = Cast<AHtsTruckPawn>(GetOwningPawn());
	if (!Truck || !Canvas) return;
	if (Truck->IsWaitingForGround())
	{
		DrawText(TEXT("loading the ground under the truck ..."), FLinearColor(1.f, 0.85f, 0.4f), Canvas->SizeX * 0.04f, Canvas->SizeY * 0.86f, GEngine->GetLargeFont(), 1.2f);
		return;
	}
	const FHtsVehicleOutput& O = Truck->GetOutput();
	const float Kmh = O.SpeedMs * 3.6f;
	const TCHAR* GearName = O.Gear < 0 ? TEXT("R") : O.Gear == 0 ? TEXT("N") : nullptr;
	const FString Gear = GearName ? FString(GearName) : FString::FromInt(O.Gear);
	int32 Grounded = 0;
	for (const FHtsWheelOutput& W : O.Wheels) Grounded += W.bContact ? 1 : 0;
	const FString Line1 = FString::Printf(TEXT("%3.0f km/h    gear %s%s    %4.0f rpm"), FMath::Abs(Kmh), *Gear, Truck->IsAutomatic() ? TEXT(" (auto)") : TEXT(" (manual)"), O.EngineRpm);
	const FString Slip = O.bSlipDriveline ? FString::Printf(TEXT("    brakes %.0f C (%.0f %%)    air %.1f bar%s"), O.BrakeTempMax, O.BrakeEffectiveness * 100.f, O.AirBar, O.TractionControl < 0.9f ? TEXT("    traction control") : TEXT("")) : FString();
	const FString Line2 = FString::Printf(TEXT("%s%s    grade %+.0f %%    wheels on the ground %d / %d%s"), Truck->IsParkingBrakeOn() ? TEXT("PARKING BRAKE   ") : TEXT(""), O.bWheelspin ? TEXT("wheelspin   ") : TEXT(""), O.GradePct, Grounded, O.Wheels.Num(), *Slip);
	const FString Help = TEXT("W throttle   S brake   A / D steer   Space parking brake   R reverse   T auto / manual   E / Q shift   Shift exhaust brake   H horn (cycles)   K engine off / on   L hold the diff locks (they come in by themselves on wheelspin)   C camera   Backspace upright");
	UFont* Font = GEngine->GetLargeFont();
	const float X = Canvas->SizeX * 0.04f, Y = Canvas->SizeY * 0.86f;
	DrawText(Line1, FLinearColor::White, X, Y, Font, 1.6f);
	DrawText(Line2, FLinearColor(1.f, 0.85f, 0.4f), X, Y + 44.f, Font, 1.0f);
	DrawText(Help, FLinearColor(0.8f, 0.8f, 0.8f, 0.7f), X, Canvas->SizeY * 0.96f, Font, 0.6f);
}
