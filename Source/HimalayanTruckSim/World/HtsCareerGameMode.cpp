#include "World/HtsCareerGameMode.h"

#include "CollisionQueryParams.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "InputCoreTypes.h"
#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/HtsTruckPawn.h"
#include "UI/HtsUiSubsystem.h"
#include "Vehicle/HtsDriveGameMode.h"
#include "World/HtsWorldMapSubsystem.h"

// ------------------------------------------------------------------------------------------------ controller

void AHtsCareerPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	if (!UHtsUiSubsystem::FrontEndWanted()) return;   // a scripted drive: no menu, no map, the truck is already there
#if !UE_BUILD_SHIPPING
	if (const AHtsDriveGameMode* Mode = GetWorld()->GetAuthGameMode<AHtsDriveGameMode>(); Mode && Mode->IsDevSpotStart()) return;   // the developer's jump menu opened this level for a spot: straight in the truck
#endif
	UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this);
	if (!Sub) return;
	Sub->OnStartSelected.AddDynamic(this, &AHtsCareerPlayerController::OnStartSelected);   // the truck appears when a start area is chosen (by the world map screen, or by Continue)
	if (UHtsUiSubsystem* Ui = UHtsUiSubsystem::Get(this))
	{
		if (Ui->IsReady())
		{
			Ui->StartFrontEnd(this);   // the main menu is the first screen; it shows the world map itself when a new career asks for a start town
			return;
		}
	}
	if (Sub->NeedsStartChoice() && !GetPawn()) Sub->ShowWorldMap(this, EHtsWorldMapMode::ChooseStart);
}

void AHtsCareerPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this))
	{
		Sub->OnStartSelected.RemoveDynamic(this, &AHtsCareerPlayerController::OnStartSelected);
		if (IsLocalController())
		{
			ReportPosition();
			Sub->SaveProgress();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AHtsCareerPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent)
	{
		// the world map key and button come from the control table (Vehicle/Core/HtsVehControls.h)
		if (const HtsVeh::Binding* B = HtsVeh::Find(HtsVeh::Action::WorldMap))
		{
			if (B->Key1) InputComponent->BindKey(FKey(FName(B->Key1)), IE_Pressed, this, &AHtsCareerPlayerController::ToggleWorldMap);
			if (B->Pad) InputComponent->BindKey(FKey(FName(B->Pad)), IE_Pressed, this, &AHtsCareerPlayerController::ToggleWorldMap);
		}
	}
}

void AHtsCareerPlayerController::ReportPosition()
{
	UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this);
	const APawn* P = GetPawn();
	if (Sub && P) Sub->ReportPlayerPosition(GetWorld(), P->GetActorLocation(), P->GetActorRotation().Yaw);
}

void AHtsCareerPlayerController::ToggleWorldMap()
{
	UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this);
	if (!Sub || !Sub->IsReady() || !IsLocalController()) return;
	if (const UHtsUiSubsystem* Ui = UHtsUiSubsystem::Get(this))
	{
		if (Ui->IsFrontEndActive() && Ui->CurrentScreen() != HtsUi::Screen::Drive) return;   // in a menu the key belongs to the menu
	}
	if (Sub->IsWorldMapOpen())
	{
		if (!Sub->NeedsStartChoice()) Sub->CloseWorldMap();   // the start has to be chosen first: the map stays
		return;
	}
	ReportPosition();
	Sub->ShowWorldMap(this, EHtsWorldMapMode::View);
}

void AHtsCareerPlayerController::OnStartSelected(FName AreaId)
{
	UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this);
	if (!Sub || GetPawn()) return;   // the truck exists already: the map of the running game only looks
	if (Sub->FindRegionOfWorld(GetWorld()) == Sub->GetCurrentRegionIndex())
	{
		if (AGameModeBase* GameMode = GetWorld()->GetAuthGameMode()) GameMode->RestartPlayer(this);   // this level is the one: the truck appears on the road of the area
	}
	else Sub->OpenGameMap(this);   // the level of the area's region is another one: load it, the game mode there spawns the truck
}

// ------------------------------------------------------------------------------------------------ game mode

AHtsCareerGameMode::AHtsCareerGameMode()
{
	PlayerControllerClass = AHtsCareerPlayerController::StaticClass();
}

bool AHtsCareerGameMode::MakeCareerSpawn(FTransform& OutTransform) const
{
	const UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this);
	FVector Location;
	FRotator Rotation;
	if (!Sub || !Sub->IsReady() || !Sub->GetSpawnTransform(Location, Rotation)) return false;
	if (Sub->FindRegionOfWorld(GetWorld()) != Sub->GetCurrentRegionIndex()) return false;   // the spot belongs to the level of another region
	// the ground under the spot: a trace through the height of the road in the data; where nothing is loaded yet the truck is dropped from the height of the road and waits for the ground like the drive game mode's truck
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(HtsCareerSpawnTrace), false);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Location + FVector(0.0, 0.0, 3000.0), Location - FVector(0.0, 0.0, 3000.0), ECC_Visibility, Query)) Location.Z = Hit.ImpactPoint.Z;
	Location.Z += 90.0;
	OutTransform = FTransform(Rotation, Location);
	return true;
}

bool AHtsCareerGameMode::DevSpotStart() const
{
#if !UE_BUILD_SHIPPING
	return IsDevSpotStart();
#else
	return false;
#endif
}

void AHtsCareerGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!UHtsUiSubsystem::FrontEndWanted() || DevSpotStart()) { AHtsDriveGameMode::RestartPlayer(NewPlayer); return; }   // the old direct start (and a spot of the developer's jump menu)
	if (!NewPlayer || NewPlayer->IsPendingKillPending()) return;
	const UHtsWorldMapSubsystem* Sub = UHtsWorldMapSubsystem::Get(this);
	if (Sub && Sub->NeedsStartChoice()) return;   // the player has not chosen where to start: the controller shows the map and calls this again
	FTransform Spawn;
	if (MakeCareerSpawn(Spawn)) RestartPlayerAtTransform(NewPlayer, Spawn);
	else Super::RestartPlayer(NewPlayer);
}

APawn* AHtsCareerGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	if (!UHtsUiSubsystem::FrontEndWanted() || DevSpotStart()) return AHtsDriveGameMode::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	FTransform Spawn;
	if (!MakeCareerSpawn(Spawn)) return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	AHtsTruckPawn* Truck = GetWorld()->SpawnActorDeferred<AHtsTruckPawn>(AHtsTruckPawn::StaticClass(), Spawn, nullptr, GetInstigator(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Truck) Truck->FinishSpawning(Spawn);
	return Truck;
}
