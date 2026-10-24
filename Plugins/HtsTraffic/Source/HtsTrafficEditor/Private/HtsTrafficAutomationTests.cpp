#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HtsTrafficMidFarActor.h"
#include "HtsTrafficPartVehicleActor.h"
#include "HtsTrafficSettings.h"
#include "HtsTrafficSubsystem.h"
#include "HtsTrafficVehicleActor.h"
#include "LevelEditorViewport.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Runs in the live editor with no click needed (AutomationTestToolset can discover and run these by name): loads the real
// graph, spawns the real way, steps the real subsystem, and checks the real actors in the world — the same things the
// producer's own try-out checks, just without a person. Each default: fin4, High, observer at the hero road start.
namespace
{
	const TCHAR* GHtsTestGraphPath = TEXT("D:\\HimalayanTruckSim_UE\\scratch\\uk_out\\fin4\\road_graph.json");
	const FVector2D GHtsTestObserverM(1237.0, 4006.0); // NH109 chain, Kathgodam end

	UHtsTrafficSubsystem* HtsTestSubsystem()
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		return World ? World->GetSubsystem<UHtsTrafficSubsystem>() : nullptr;
	}

	/** Load + spawn + run 5 simulated seconds, stepped directly rather than waiting on real engine frames so the test is
	 *  deterministic. Applies UHtsTrafficSettings::DensityScale the same way OnWorldBeginPlay does (producer, 2026-10-24:
	 *  "check the performance... with the new densities"), so this measures the real in-game population, not the lonely-
	 *  road minimum the core's own default represents. */
	bool HtsTestSpawnAndRun(UHtsTrafficSubsystem* Sys, FAutomationTestBase& Test)
	{
		FString Error;
		if (!Test.TestTrue(FString::Printf(TEXT("graph loaded (%s)"), *Error), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
		Test.AddInfo(FString::Printf(TEXT("graph: %d roads, %d junctions, %d dead ends"), Sys->RoadCount(), Sys->JunctionCount(), Sys->DeadEndCount()));

		const UHtsTrafficSettings* Settings = GetDefault<UHtsTrafficSettings>();
		Sys->SetQuality(static_cast<Hts::QualityLevel>(Settings->QualityLevel));
		Sys->SetDensityScale(Settings->DensityScale);
		Sys->SetObserverPos(GHtsTestObserverM);
		Sys->SpawnOnHeroRoad();
		Sys->SetPaused(false);
		for (int32 I = 0; I < 100; ++I) Sys->StepSimulation(0.05); // 5 simulated seconds
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficSpawnSmokeTest, "Hts.Traffic.SpawnSmoke", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficSpawnSmokeTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();

	if (!HtsTestSpawnAndRun(Sys, *this)) return false;

	TestTrue(TEXT("vehicles simulated > 0"), Sys->VehicleCount() > 0);
	TestTrue(TEXT("tier A actors > 0"), Sys->TierAActorCount() > 0);

	int32 CheckedPack = 0, CheckedPart = 0, MeshlessCount = 0;
	for (TActorIterator<AHtsTrafficVehicleActor> It(World); It; ++It)
	{
		AHtsTrafficVehicleActor* Actor = *It;
		++CheckedPack;
		if (!Actor->Mesh || !Actor->Mesh->GetSkinnedAsset()) ++MeshlessCount;
	}
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
	{
		AHtsTrafficPartVehicleActor* Actor = *It;
		++CheckedPart;
		if (!Actor->Body || !Actor->Body->GetStaticMesh()) { ++MeshlessCount; continue; }
		for (int32 W = 0; W < Actor->GetWheelCount(); ++W) // 2 for a bike, 3 for an auto-rickshaw, 4 for a car or van
		{
			const UStaticMeshComponent* WheelMesh = Actor->GetWheelMesh(W);
			const USceneComponent* Pivot = Actor->GetWheelPivot(W);
			if (!WheelMesh || !WheelMesh->GetStaticMesh()) ++MeshlessCount;
			TestTrue(FString::Printf(TEXT("part vehicle wheel %d sits at a real (non-origin) hub"), W), Pivot && !Pivot->GetRelativeLocation().IsNearlyZero());
		}
	}
	AddInfo(FString::Printf(TEXT("tier-A actors checked: %d pack-mesh, %d catalogue part-mesh; %d missing a mesh"), CheckedPack, CheckedPart, MeshlessCount));
	TestEqual(TEXT("every tier-A actor has a mesh"), MeshlessCount, 0);

	AddInfo(FString::Printf(TEXT("nearest vehicle: %.0f m, step cost: %.2f ms"), Sys->NearestVehicleDistanceM(), Sys->LastStepMs()));
	if (!Sys->LastAssetError.IsEmpty()) AddError(FString::Printf(TEXT("asset load error seen during the test: %s"), *Sys->LastAssetError));

	// one line, easy to grep from the test log (producer, 2026-10-24: "report numbers"). "Drawn" is tier-A actors + mid/far
	// instances, a proxy for how many things reach the renderer — not a literal draw-call count, which needs a live
	// FSceneView this test does not stand up (same scope note as Hts.Traffic.ActorsVisible).
	AddInfo(FString::Printf(TEXT("PERFORMANCE: %d vehicles simulated, %d drawn (%d tier-A actor + %d mid/far instanced), %.2f ms/step, quality %d, density scale %.2f"),
		Sys->VehicleCount(), Sys->TierAActorCount() + Sys->MidFarInstanceCount(), Sys->TierAActorCount(), Sys->MidFarInstanceCount(),
		Sys->LastStepMs(), static_cast<int32>(GetDefault<UHtsTrafficSettings>()->QualityLevel), GetDefault<UHtsTrafficSettings>()->DensityScale));

	// producer, 2026-10-23: "the cars are in the air" — an independent trace under each actor's own final (post-snap)
	// location, not a read of the actors' own internal smoothing state, so this checks what SnapToGround actually produced
	// rather than trusting it. 5 cm is the producer's own tolerance.
	{
		float WorstGapCm = 0.0f, WorstPackGapCm = 0.0f, WorstPartGapCm = 0.0f;
		int32 CheckedForGround = 0;
		auto CheckGround = [&](AActor* Actor, float& WorstForKind)
		{
			const FVector Loc = Actor->GetActorLocation();
			FHitResult Hit;
			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HtsTrafficSpawnSmokeGroundCheck), false);
			QueryParams.AddIgnoredActor(Actor);
			if (World->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 200.0), Loc - FVector(0, 0, 400.0), ECC_Visibility, QueryParams))
			{
				++CheckedForGround;
				const float GapCm = FMath::Abs(Loc.Z - Hit.Location.Z);
				WorstGapCm = FMath::Max(WorstGapCm, GapCm);
				WorstForKind = FMath::Max(WorstForKind, GapCm);
			}
		};
		for (TActorIterator<AHtsTrafficVehicleActor> It(World); It; ++It) CheckGround(*It, WorstPackGapCm);
		for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It) CheckGround(*It, WorstPartGapCm);
		AddInfo(FString::Printf(TEXT("ground snap: %d actor(s) checked, worst gap %.1f cm overall (pack-mesh %.1f cm, Indian part-mesh %.1f cm)"),
			CheckedForGround, WorstGapCm, WorstPackGapCm, WorstPartGapCm));
		if (CheckedForGround > 0) TestTrue(FString::Printf(TEXT("worst ground gap (%.1f cm) is within 5 cm"), WorstGapCm), WorstGapCm <= 5.0f);
	}

	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficActorsVisibleTest, "Hts.Traffic.ActorsVisible", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficActorsVisibleTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();

	if (!HtsTestSpawnAndRun(Sys, *this)) return false;

	if (!TestNotNull(TEXT("an active level viewport"), GCurrentLevelEditingViewportClient))
	{
		Sys->ClearVehicles();
		return false;
	}
	// 3 m up at the observer point: roughly eye height, not exact — good enough to put traffic actors in view, which is all this checks.
	GCurrentLevelEditingViewportClient->SetViewLocation(FVector(GHtsTestObserverM.X * 100.0, GHtsTestObserverM.Y * 100.0, 300.0));

	// shortcut: a true view-frustum test needs a full FSceneViewFamily (scene, render target, show flags), which is heavy
	// to stand up correctly in an automation test and unverified here (no rendered editor in this session to check against).
	// This checks not-hidden, registered and actually added to the scene (SceneProxy != null) instead — the same thing that
	// decides whether anything reaches the screen, short of the camera's own framing. Upgrade to GetViewFrustumBounds +
	// FConvexVolume::IntersectBox if framing (not just "is it drawable at all") needs to be verified too.
	int32 Visible = 0, Total = 0;
	for (TActorIterator<AHtsTrafficVehicleActor> It(World); It; ++It)
	{
		AHtsTrafficVehicleActor* Actor = *It;
		++Total;
		if (Actor->Mesh && !Actor->IsHidden() && Actor->Mesh->IsVisible() && Actor->Mesh->SceneProxy != nullptr) ++Visible;
	}
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
	{
		AHtsTrafficPartVehicleActor* Actor = *It;
		++Total;
		if (Actor->Body && !Actor->IsHidden() && Actor->Body->IsVisible() && Actor->Body->SceneProxy != nullptr) ++Visible;
	}

	AddInfo(FString::Printf(TEXT("%d of %d tier-A actors are visible, not hidden, with a render proxy"), Visible, Total));
	TestTrue(TEXT("at least one tier-A actor is actually visible"), Visible > 0);

	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficAutoStartTest, "Hts.Traffic.AutoStart", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficAutoStartTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();

	// the safety gate: the editor world has no local player controller (it isn't in Play), so OnWorldBeginPlay calling it
	// directly must do nothing at all — no load, no crash. This is the branch that matters on a dedicated server too.
	TestFalse(TEXT("editor world has no player controller (precondition for this check)"), World->GetFirstPlayerController() != nullptr);
	Sys->OnWorldBeginPlay(*World);
	TestFalse(TEXT("auto-start did nothing without a local player"), Sys->IsLoaded());

	// shortcut: the "has a player" branch (a real game/PIE world, OnWorldBeginPlay firing on its own, a live pawn moving the
	// observer every tick) needs an actual running PIE session to exercise end to end, which this session cannot stand up
	// and check correctly without a rendered editor in front of it — a materially bigger, riskier piece of work than the
	// rest of this test. What IS checked here: the settings auto-start reads are sane, and applying them the same way
	// OnWorldBeginPlay does produces the state they promise.
	const UHtsTrafficSettings* Settings = GetDefault<UHtsTrafficSettings>();
	TestTrue(TEXT("density scale setting is in its own clamped range"), Settings->DensityScale >= 0.25f && Settings->DensityScale <= 3.0f);
	TestTrue(TEXT("tier-A radius setting is positive"), Settings->TierAActorRadius > 0.0f);

	FString Error;
	const FString GamePath = FPaths::ProjectDir() / Settings->GraphPath;
	if (!TestTrue(TEXT("graph loads from the game's own default path, or this dev copy's test graph if that one is absent here"),
		Sys->LoadGraph(GamePath, Error) || Sys->LoadGraph(GHtsTestGraphPath, Error)))
		return false;

	Sys->SetQuality(static_cast<Hts::QualityLevel>(Settings->QualityLevel));
	TestEqual(TEXT("the quality setting actually took effect"), static_cast<uint8>(Sys->GetQuality()), static_cast<uint8>(Settings->QualityLevel));

	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficLeftoverActorsTest, "Hts.Traffic.LeftoverActorsAreSwept", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficLeftoverActorsTest::RunTest(const FString& Parameters)
{
	// 2026-10-24, from a real editor log: a stale HtsTrafficPartVehicleActor saved into the Kumaon level (from before
	// RF_Transient was added to every spawn) warned at load ("Array bound exceeded", an old property layout) until
	// OnWorldBeginPlay's own sweep destroyed it -- proven live, but never by an automation test. DestroyLeftoverTrafficActors
	// is public and editor-world-safe precisely so this does not need a saved level or a PIE session: stand a stray actor
	// in for "one saved into a level", call the real sweep, and check it is gone.
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();

	FActorSpawnParameters Params; // deliberately not transient: standing in for an actor a level actually saved
	AHtsTrafficMidFarActor* Stray = World->SpawnActor<AHtsTrafficMidFarActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("stray actor spawned"), Stray)) return false;

	int32 Before = 0;
	for (TActorIterator<AHtsTrafficMidFarActor> It(World); It; ++It) ++Before;
	TestTrue(TEXT("the stray actor is really there before the sweep"), Before >= 1);

	Sys->DestroyLeftoverTrafficActors(*World);

	int32 After = 0;
	for (TActorIterator<AHtsTrafficMidFarActor> It(World); It; ++It) ++After;
	TestEqual(TEXT("the sweep destroys every leftover traffic actor found in the world"), After, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficNoSpawnNearPlayerTest, "Hts.Traffic.NoSpawnNearPlayer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficNoSpawnNearPlayerTest::RunTest(const FString& Parameters)
{
	// producer, 2026-10-24: a white SUV spawned 3 m ahead of the player in the PLAY world. This exercises the same
	// PrefillAwayFromObserver(150.0) OnWorldBeginPlay calls, with ObserverPos set to the default player spawn directly
	// (an editor-context test has no real player controller to drive UpdateObserverFromPlayer) — it checks the fill-and-
	// cleanup algorithm itself, not the engine's own (separately reliable) BeginPlay/player-detection plumbing.
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;

	FString Error;
	if (!TestTrue(FString::Printf(TEXT("graph loaded (%s)"), *Error), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;

	// the default player spawn (driving session, 2026-10-24); that session is moving it off the road edge on its own side,
	// so this point may need updating here if theirs changes.
	const FVector2D PlayerSpawnM(516.0, 4197.3);
	Sys->SetQuality(Hts::QualityLevel::High);
	Sys->SetDensityScale(GetDefault<UHtsTrafficSettings>()->DensityScale);
	Sys->SetObserverPos(PlayerSpawnM);
	Sys->PrefillAwayFromObserver(150.0);
	Sys->SetPaused(false);
	for (int32 I = 0; I < 100; ++I) Sys->StepSimulation(0.05); // 5 simulated seconds

	const double NearestM = Sys->NearestVehicleDistanceM();
	AddInfo(FString::Printf(TEXT("%d vehicles simulated, nearest to the player spawn: %s"), Sys->VehicleCount(), NearestM < 0.0 ? TEXT("none") : *FString::Printf(TEXT("%.0f m"), NearestM)));
	TestTrue(FString::Printf(TEXT("nearest vehicle (%.0f m) is at least 120 m from the player"), NearestM), NearestM < 0.0 || NearestM >= 120.0);

	Sys->ClearVehicles();
	return true;
}

// ==================================================================================================================== break attempts (producer, 2026-10-24, Docs/ENGINEERING_RULES.md rule 4: "you are the tester of your own feature")

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficBadGraphTest, "Hts.Traffic.BadGraphNeverCrashes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficBadGraphTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;

	// a path that does not exist
	{
		FString Error;
		const bool bLoaded = Sys->LoadGraph(TEXT("D:\\HimalayanTruckSim_UE\\scratch\\this_file_does_not_exist_hts_test.json"), Error);
		TestFalse(TEXT("a missing graph file is refused, not crashed on"), bLoaded);
		TestFalse(TEXT("a missing graph file leaves the subsystem unloaded"), Sys->IsLoaded());
		TestFalse(TEXT("a missing graph file reports a clear error"), Error.IsEmpty());
	}

	// corrupt JSON (not valid JSON at all) — the core's own fuzz tests (Test_Graph.cpp) already hammer malformed JSON text
	// extensively; this just confirms the engine-side wrapper surfaces that refusal the same way, with a readable error.
	{
		const FString BadPath = FPaths::ProjectSavedDir() / TEXT("HtsTrafficTest_corrupt.json");
		FFileHelper::SaveStringToFile(TEXT("{ this is not valid json at all "), *BadPath);
		FString Error;
		const bool bLoaded = Sys->LoadGraph(BadPath, Error);
		TestFalse(TEXT("corrupt JSON is refused, not crashed on"), bLoaded);
		TestFalse(TEXT("corrupt JSON reports a clear error"), Error.IsEmpty());
		IFileManager::Get().Delete(*BadPath);
	}

	// a well-formed graph with zero roads: tested at the Network/TrafficWorld level directly (bypassing JSON and its hash
	// check, which is not what this is about) — Network::Build and TrafficWorld::Init must not crash on an empty graph.
	{
		Hts::RoadGraph EmptyGraph;
		Hts::FaultList Faults;
		Hts::Network Net;
		const bool bBuilt = Net.Build(EmptyGraph, Hts::NetworkOptions(), Faults);
		AddInfo(FString::Printf(TEXT("0-road graph: Network::Build returned %s, %d error fault(s)"), bBuilt ? TEXT("true") : TEXT("false"), Faults.ErrorCount));
		Hts::TrafficWorld EmptyWorld;
		EmptyWorld.Init(Net, Hts::WorldParams()); // must not crash
		TestEqual(TEXT("a 0-road graph has zero vehicles"), EmptyWorld.VehicleCount(), 0);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficMissingMeshTest, "Hts.Traffic.MissingMeshFallsBackGracefully", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficMissingMeshTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;

	FString Error;
	if (!TestTrue(TEXT("graph loaded for the missing-mesh test"), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;

	// a deliberately bogus path, restored at the end so this does not poison another test run in the same editor session
	const TSoftObjectPtr<USkeletalMesh> OriginalSedanMesh = Sys->SedanMesh;
	Sys->SedanMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/HtsTestDoesNotExist/Nope.Nope")));

	Sys->SetObserverPos(GHtsTestObserverM);
	Sys->SetDensityScale(GetDefault<UHtsTrafficSettings>()->DensityScale);
	Sys->SpawnOnHeroRoad();
	Sys->SetPaused(false);
	for (int32 I = 0; I < 40; ++I) Sys->StepSimulation(0.05); // 2 simulated seconds: enough for a Hatchback to need SedanMesh at least once

	AddInfo(FString::Printf(TEXT("%d vehicles simulated with a bogus SedanMesh path, %d tier-A actors, no crash"), Sys->VehicleCount(), Sys->TierAActorCount()));
	TestFalse(TEXT("a missing mesh path is reported, not silent"), Sys->LastAssetError.IsEmpty());

	Sys->ClearVehicles();
	Sys->SedanMesh = OriginalSedanMesh;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficDensityExtremesTest, "Hts.Traffic.DensityScaleExtremes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficDensityExtremesTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;

	FString Error;
	if (!TestTrue(TEXT("graph loaded for the density-extremes test"), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
	Sys->SetObserverPos(GHtsTestObserverM);

	Sys->SetDensityScale(0.0f);
	Sys->SpawnOnHeroRoad();
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	TestEqual(TEXT("density scale 0 produces no vehicles"), Sys->VehicleCount(), 0);
	Sys->ClearVehicles();

	Sys->SetDensityScale(3.0f); // the settings' own clamp maximum
	Sys->SpawnOnHeroRoad();
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	AddInfo(FString::Printf(TEXT("density scale 3.0: %d vehicles, step cost %.2f ms, no crash"), Sys->VehicleCount(), Sys->LastStepMs()));
	TestTrue(TEXT("density scale 3 produces a sane, bounded count"), Sys->VehicleCount() >= 0 && Sys->VehicleCount() < 5000);
	Sys->ClearVehicles();

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficTeleportTest, "Hts.Traffic.TeleportNoSpawnSpike", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficTeleportTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;

	FString Error;
	if (!TestTrue(TEXT("graph loaded for the teleport test"), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
	Sys->SetDensityScale(GetDefault<UHtsTrafficSettings>()->DensityScale);
	Sys->SetObserverPos(GHtsTestObserverM);
	Sys->SpawnOnHeroRoad();
	Sys->SetPaused(false);
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	const int32 BeforeJump = Sys->VehicleCount();

	// a 5+ km jump, the way a player teleport or a fast-travel would move the observer in one frame
	Sys->SetObserverPos(GHtsTestObserverM + FVector2D(5000.0, 5000.0));
	const double StepStart = FPlatformTime::Seconds();
	Sys->StepSimulation(0.05); // the one tick right after the jump: must not spawn hundreds at once or crash
	const double StepMs = (FPlatformTime::Seconds() - StepStart) * 1000.0;

	AddInfo(FString::Printf(TEXT("before jump: %d vehicles; one tick after a 5+ km jump: %d vehicles, %.2f ms, no crash"), BeforeJump, Sys->VehicleCount(), StepMs));
	TestTrue(TEXT("a large teleport does not spawn hundreds of vehicles in one tick"), Sys->VehicleCount() < BeforeJump + 50);

	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficPauseDuringFillTest, "Hts.Traffic.PauseDuringFill", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficPauseDuringFillTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;

	FString Error;
	if (!TestTrue(TEXT("graph loaded for the pause test"), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
	Sys->SetObserverPos(GHtsTestObserverM);
	Sys->SetDensityScale(1.0f);

	Sys->SetPaused(true);
	Sys->PrefillAwayFromObserver(60.0); // a one-shot fill, not a per-tick step: must work even while paused
	const int32 AfterFill = Sys->VehicleCount();
	TestTrue(TEXT("a fill while paused still populates"), AfterFill > 0);

	Sys->StepSimulation(0.05); // paused: must be a strict no-op
	TestEqual(TEXT("stepping while paused changes nothing"), Sys->VehicleCount(), AfterFill);

	Sys->SetPaused(false);
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	AddInfo(FString::Printf(TEXT("after unpausing a paused fill: %d vehicles, step cost %.2f ms, no crash"), Sys->VehicleCount(), Sys->LastStepMs()));

	Sys->ClearVehicles();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
