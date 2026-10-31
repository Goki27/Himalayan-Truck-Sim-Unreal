#include "HtsTrafficModule.h"

#include "HtsTrafficSubsystem.h"
#include "Modules/ModuleManager.h"

#if !UE_BUILD_SHIPPING             // the Hts.Traffic.* console commands are developer tools (one of them names a studio path): a Shipping build has none (Docs/SECURITY_POLICY.md)
namespace
{
	UHtsTrafficSubsystem* GetSys(UWorld* World)
	{
		return World ? World->GetSubsystem<UHtsTrafficSubsystem>() : nullptr;
	}
}
#endif

void FHtsTrafficModule::StartupModule()
{
#if !UE_BUILD_SHIPPING
	Commands.Add(MakeUnique<FAutoConsoleCommandWithWorldAndArgs>(TEXT("Hts.Traffic.Load"),
		TEXT("Loads a road_graph.json (default: scratch/uk_out/fin4/road_graph.json). Args: [path]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsTrafficSubsystem* Sys = GetSys(World);
			if (!Sys) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Load: no world / subsystem")); return; }
			const FString Path = Args.Num() > 0 ? Args[0] : TEXT("D:\\HimalayanTruckSim_UE\\scratch\\uk_out\\fin4\\road_graph.json");
			FString ErrorMsg;
			const bool bLoaded = Sys->LoadGraph(Path, ErrorMsg);
			if (bLoaded)
			{
				UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Load: %d roads, %d junctions, %d dead ends"), Sys->RoadCount(), Sys->JunctionCount(), Sys->DeadEndCount());
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("Hts.Traffic.Load failed: %s"), *ErrorMsg);
			}
		})));

	Commands.Add(MakeUnique<FAutoConsoleCommandWithWorldAndArgs>(TEXT("Hts.Traffic.Spawn"),
		TEXT("Prefills the population around a point and unpauses (default: the NH109 chain, 1237 4006). Args: [x] [y], game metres"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsTrafficSubsystem* Sys = GetSys(World);
			if (!Sys) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Spawn: no world / subsystem")); return; }
			if (!Sys->IsLoaded()) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Spawn: no graph loaded yet — run Hts.Traffic.Load first")); return; }
			const double X = Args.Num() > 0 ? FCString::Atod(*Args[0]) : 1237.0;
			const double Y = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 4006.0;
			Sys->SetObserverPos(FVector2D(X, Y)); // a console test has no viewport camera to follow, so the args set it explicitly
			Sys->SpawnOnHeroRoad();
			Sys->SetPaused(false);
			UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Spawn: %d vehicles around (%.0f, %.0f)"), Sys->VehicleCount(), X, Y);
		})));

	Commands.Add(MakeUnique<FAutoConsoleCommandWithWorldAndArgs>(TEXT("Hts.Traffic.Clear"), TEXT("Removes every vehicle."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UHtsTrafficSubsystem* Sys = GetSys(World)) Sys->ClearVehicles();
		})));

	Commands.Add(MakeUnique<FAutoConsoleCommandWithWorldAndArgs>(TEXT("Hts.Traffic.Pause"), TEXT("Pauses or resumes the simulation clock. Args: 1 = pause, 0 = resume, none = toggle"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsTrafficSubsystem* Sys = GetSys(World);
			if (!Sys) return;
			const bool bNewPaused = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Sys->IsPaused(); // 1 pauses, 0 resumes (it read backwards until 31 Oct 2026)
			Sys->SetPaused(bNewPaused);
			UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Pause: %s"), bNewPaused ? TEXT("paused") : TEXT("running"));
		})));

	Commands.Add(MakeUnique<FAutoConsoleCommandWithWorldAndArgs>(TEXT("Hts.Traffic.Dump"), TEXT("Logs every vehicle near the observer: road, s, d, state, beyond the edge, drawn vs brain. Args: [radius m, default 150]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsTrafficSubsystem* Sys = GetSys(World);
			if (!Sys) return;
			const double Radius = Args.Num() > 0 ? FMath::Clamp(FCString::Atod(*Args[0]), 1.0, 5000.0) : 150.0;
			UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Dump: %d vehicle(s) logged"), Sys->DumpVehicles(Radius));
		})));

	Commands.Add(MakeUnique<FAutoConsoleCommandWithWorldAndArgs>(TEXT("Hts.Traffic.Quality"), TEXT("Sets the quality level. Args: <0=Low|1=Medium|2=High|3=Epic>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsTrafficSubsystem* Sys = GetSys(World);
			if (!Sys || Args.Num() == 0) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Quality: needs a level 0-3")); return; }
			const int32 Level = FMath::Clamp(FCString::Atoi(*Args[0]), 0, 3);
			Sys->SetQuality(static_cast<Hts::QualityLevel>(Level));
		})));
#endif
}

void FHtsTrafficModule::ShutdownModule()
{
	Commands.Reset();
}

IMPLEMENT_MODULE(FHtsTrafficModule, HtsTraffic)
