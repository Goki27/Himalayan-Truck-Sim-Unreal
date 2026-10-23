#include "HtsTrafficSubsystem.h"

#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"

using namespace Hts;

bool UHtsTrafficSubsystem::LoadGraph(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("could not read %s"), *Path);
		return false;
	}

	const std::string Utf8(TCHAR_TO_UTF8(*Text));
	TUniquePtr<RoadGraph> NewGraph = MakeUnique<RoadGraph>();
	FaultList LoadFaults;
	if (!LoadRoadGraph(Utf8, *NewGraph, LoadFaults))
	{
		const std::string First = LoadFaults.Items.empty() ? std::string("?") : LoadFaults.Items[0].Message;
		OutError = FString::Printf(TEXT("%d error(s) loading the graph, first: %s"), LoadFaults.ErrorCount, UTF8_TO_TCHAR(First.c_str()));
		return false;
	}

	TUniquePtr<Network> NewNet = MakeUnique<Network>();
	FaultList NetFaults;
	NewNet->Build(*NewGraph, NetworkOptions(), NetFaults);
	if (NetFaults.ErrorCount > 0)
	{
		const std::string First = NetFaults.Items.empty() ? std::string("?") : NetFaults.Items[0].Message;
		OutError = FString::Printf(TEXT("%d error(s) building the network, first: %s"), NetFaults.ErrorCount, UTF8_TO_TCHAR(First.c_str()));
		return false;
	}

	TUniquePtr<TrafficWorld> NewWorld = MakeUnique<TrafficWorld>();
	NewWorld->Init(*NewNet, WorldParams());

	TUniquePtr<SpawnPlanner> NewPlanner = MakeUnique<SpawnPlanner>();
	SpawnParams SParams;
	SParams.Profile = ProfileFor(Quality);
	NewPlanner->Init(*NewNet, SParams);

	Graph = MoveTemp(NewGraph);
	Net = MoveTemp(NewNet);
	World = MoveTemp(NewWorld);
	Planner = MoveTemp(NewPlanner);
	LastStepMs_ = 0.0;
	return true;
}

void UHtsTrafficSubsystem::StepSimulation(double Dt)
{
	if (bPaused || !World.IsValid() || !Planner.IsValid()) return;

	const double Start = FPlatformTime::Seconds();
	const std::vector<SpawnObserver> Observers; // no camera/player link yet: Prefill (via SpawnOnHeroRoad) seeds the population instead
	Planner->Update(*World, Observers, Dt);
	World->Step(Dt);
	LastStepMs_ = (FPlatformTime::Seconds() - Start) * 1000.0;
}

void UHtsTrafficSubsystem::SetQuality(Hts::QualityLevel Level)
{
	Quality = Level;
	if (Planner.IsValid()) Planner->Params.Profile = ProfileFor(Level);
}

void UHtsTrafficSubsystem::SpawnOnHeroRoad(const FVector2D& ObserverPos)
{
	if (!World.IsValid() || !Planner.IsValid()) return;
	const std::vector<SpawnObserver> Observers{ SpawnObserver{ Vec2(ObserverPos.X, ObserverPos.Y), Vec2(0.0, 0.0) } };
	Planner->Prefill(*World, Observers);
}

void UHtsTrafficSubsystem::ClearVehicles()
{
	if (!World.IsValid() || !Net.IsValid()) return;
	World = MakeUnique<TrafficWorld>();
	World->Init(*Net, WorldParams());
}

void UHtsTrafficSubsystem::GetTierCounts(int32& OutNear, int32& OutMid, int32& OutFar) const
{
	OutNear = OutMid = OutFar = 0;
	if (!Planner.IsValid()) return;
	const SpawnStats& S = Planner->Stats();
	OutNear = S.TierCount[0];
	OutMid = S.TierCount[1];
	OutFar = S.TierCount[2];
}

void UHtsTrafficSubsystem::GetTierTargets(int32& OutNear, int32& OutMid, int32& OutFar) const
{
	OutNear = OutMid = OutFar = 0;
	if (!Planner.IsValid()) return;
	const SpawnStats& S = Planner->Stats();
	OutNear = S.TierTarget[0];
	OutMid = S.TierTarget[1];
	OutFar = S.TierTarget[2];
}
