#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HtsContact.h"
#include "HtsTrafficLampsComponent.h"
#include "HtsTrafficMidFarActor.h"
#include "HtsTrafficPaint.h"
#include "HtsTrafficPartVehicleActor.h"
#include "HtsTrafficSettings.h"
#include "HtsTrafficShellComponent.h"
#include "HtsTrafficSubsystem.h"
#include "HtsTrafficVehicleActor.h"
#include "HtsVehicleCatalogue.h"
#include "Materials/MaterialInstanceDynamic.h"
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

// ==================================================================================================================== traffic bodies (playtest 2026-10-26: a van drove inside the truck, a motorbike overlapped it, a neon hatchback, the tyres never checked on screen)

namespace
{
	// 20 km above the map: the ground snap finds nothing, so the actor stands exactly where DriveTo puts it
	const FVector GHtsTestSky(0.0, 0.0, 2.0e6);

	AHtsTrafficPartVehicleActor* HtsSpawnPart(UWorld* World, const FHtsCataloguePart& Part, const FVector& At)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AHtsTrafficPartVehicleActor* Actor = World->SpawnActor<AHtsTrafficPartVehicleActor>(At, FRotator::ZeroRotator, Params);
		if (!Actor) return nullptr;
		TArray<UStaticMesh*> Wheels;
		for (const TSoftObjectPtr<UStaticMesh>& W : Part.WheelMeshes) Wheels.Add(W.LoadSynchronous());
		Actor->SetupFromCatalogue(Part.Body.LoadSynchronous(), Wheels, Part.HubsM);
		return Actor;
	}

	/** Where a wheel's geometry centre sits off its hub, in the vehicle's own frame, ignoring the axle direction (Y): a tyre whose
	 *  centre is off the axle swings round it instead of spinning in place. */
	double HtsOffAxleCm(const AHtsTrafficPartVehicleActor* Actor, int32 W)
	{
		const UStaticMeshComponent* Mesh = Actor->GetWheelMesh(W);
		const USceneComponent* Pivot = Actor->GetWheelPivot(W);
		if (!Mesh || !Pivot || !Mesh->GetStaticMesh()) return 0.0;
		const FVector Local = Actor->GetActorTransform().InverseTransformVector(Mesh->Bounds.Origin - Pivot->GetComponentLocation());
		return FVector2D(Local.X, Local.Z).Size();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficWheelAxesTest, "Hts.Traffic.WheelAxes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficWheelAxesTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();

	const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadTrafficParts();
	TestTrue(FString::Printf(TEXT("the traffic models of the catalogue load (%d)"), Parts.Num()), Parts.Num() >= 25);
	for (const TPair<FString, FHtsCataloguePart>& Pair : Parts)
	{
		AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, Pair.Value, GHtsTestSky);
		if (!TestNotNull(*FString::Printf(TEXT("%s spawned"), *Pair.Key), A)) continue;

		// 1. at rest: every tyre's geometry is centred on its catalogue hub
		for (int32 W = 0; W < A->GetWheelCount(); ++W)
		{
			const double Off = HtsOffAxleCm(A, W);
			TestTrue(*FString::Printf(TEXT("%s wheel %d: tyre centre %.1f cm off its hub (2 cm allowed)"), *Pair.Key, W, Off), Off <= 2.0);
		}

		// 2. rolling forward 0.5 m in a straight line: every wheel turns about the lateral axis only, top towards the nose, by distance / radius
		// (each wheel by its own radius, its hub height: a road roller's two drums, a truck's front and rear tyres differ)
		A->DriveTo(GHtsTestSky, 0.0f, 5.0f, 0.05f);
		A->DriveTo(GHtsTestSky + FVector(25.0, 0.0, 0.0), 0.0f, 5.0f, 0.05f);
		for (int32 W = 0; W < A->GetWheelCount(); ++W)
		{
			FVector Axis;
			float Angle = 0.0f;
			A->GetWheelPivot(W)->GetRelativeRotation().Quaternion().ToAxisAndAngle(Axis, Angle);
			const double Expected = 50.0 / FMath::Max(Pair.Value.HubsM[W].Z * 100.0, 1.0); // two steps of 5 m/s x 0.05 s
			TestTrue(*FString::Printf(TEXT("%s wheel %d rolls about the lateral axis (axis %s)"), *Pair.Key, W, *Axis.ToString()), FMath::Abs(Axis.Y) > 0.999);
			TestTrue(*FString::Printf(TEXT("%s wheel %d rolls forwards by %.3f rad (expected %.3f)"), *Pair.Key, W, Angle * FMath::Sign(Axis.Y), Expected), FMath::IsNearlyEqual(Angle * FMath::Sign(Axis.Y), Expected, 0.01));
			const double Off = HtsOffAxleCm(A, W);
			TestTrue(*FString::Printf(TEXT("%s wheel %d stays on its hub while it rolls (%.1f cm)"), *Pair.Key, W, Off), Off <= 2.0);
		}

		// 3. turning right (the heading grows): the front wheels steer right, the rear ones do not steer
		A->DriveTo(GHtsTestSky + FVector(50.0, 0.0, 0.0), 0.05f, 5.0f, 0.05f);
		for (int32 W = 0; W < A->GetWheelCount(); ++W)
		{
			// read off the axle (local Y): rolling leaves it alone, only the steering turns it (the forward axis has rolled past 90 degrees by now)
			const FVector Axle = A->GetWheelPivot(W)->GetRelativeRotation().Quaternion().GetAxisY();
			const double YawDeg = FMath::RadiansToDegrees(FMath::Atan2(-Axle.X, Axle.Y));
			if (A->IsFrontWheel(W)) TestTrue(*FString::Printf(TEXT("%s front wheel %d steers right (%.1f deg)"), *Pair.Key, W, YawDeg), YawDeg > 1.0);
			else TestTrue(*FString::Printf(TEXT("%s rear wheel %d does not steer (%.2f deg)"), *Pair.Key, W, YawDeg), FMath::Abs(YawDeg) < 0.1);
		}
		A->Destroy();
	}

	// the pack-mesh vehicles (pickups, trucks, buses): each wheel bone turns about the vehicle's lateral axis and stays where the rig put it
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AHtsTrafficVehicleActor* Pack = World->SpawnActor<AHtsTrafficVehicleActor>(GHtsTestSky, FRotator::ZeroRotator, Params);
	USkeletalMesh* Sedan = Sys->SedanMesh.LoadSynchronous();
	if (TestNotNull(TEXT("pack actor"), Pack) && TestNotNull(TEXT("pack sedan mesh"), Sedan))
	{
		Pack->SetMesh(Sedan);
		Pack->DriveTo(GHtsTestSky, 0.0f, 5.0f, 0.05f);
		const FName Bones[] = { TEXT("Wheel_Front_Left"), TEXT("Wheel_Front_Right"), TEXT("Wheel_Rear_Left"), TEXT("Wheel_Rear_Right") };
		FTransform Before[4];
		for (int32 B = 0; B < 4; ++B) Before[B] = Pack->Mesh->GetBoneTransformByName(Bones[B], EBoneSpaces::ComponentSpace);
		Pack->DriveTo(GHtsTestSky + FVector(25.0, 0.0, 0.0), 0.0f, 5.0f, 0.05f);
		for (int32 B = 0; B < 4; ++B)
		{
			const FTransform After = Pack->Mesh->GetBoneTransformByName(Bones[B], EBoneSpaces::ComponentSpace);
			FVector Axis;
			float Angle = 0.0f;
			(After.GetRotation() * Before[B].GetRotation().Inverse()).ToAxisAndAngle(Axis, Angle);
			TestTrue(*FString::Printf(TEXT("pack sedan %s turns about the lateral axis (axis %s, %.3f rad)"), *Bones[B].ToString(), *Axis.ToString(), Angle), Angle > 0.01f && FMath::Abs(Axis.Y) > 0.999);
			TestTrue(*FString::Printf(TEXT("pack sedan %s rolls forwards"), *Bones[B].ToString()), Axis.Y * Angle > 0.0f);
			TestTrue(*FString::Printf(TEXT("pack sedan %s stays on its pivot (%.2f cm)"), *Bones[B].ToString(), FVector::Dist(After.GetLocation(), Before[B].GetLocation())), FVector::Dist(After.GetLocation(), Before[B].GetLocation()) < 0.5);
		}
	}
	if (Pack) Pack->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficGroundSnapTest, "Hts.Traffic.TyresOnTheGroundOnFlatAndSteepRoads", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficGroundSnapTest::RunTest(const FString& Parameters)
{
	// the second playtest round (2026-10-26, leg nainital_kainchi t55, grade -28 %): a van hovered with its wheels in the air. A slab of
	// collision 100 x 40 m, flat and then at 28 %, high above the map; a car driven with the core's height at the surface, 1 m above, 3 m
	// below and 6 m above it (the graph and the road mesh disagree by metres in places), along the slope and across it. Every wheel's hub must
	// stand one tyre radius from the ground along the ground's normal: round tyres standing on the road, not sunk into it, not in the air.
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("editor world"), World)) return false;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the engine's cube"), Cube)) return false;
	const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadParts({ TEXT("traffic_car_hatch_a"), TEXT("traffic_van_panel_a"), TEXT("traffic_bike_sport_a") });
	const FVector Base = GHtsTestSky + FVector(0.0, 0.0, -50000.0);

	for (const double Grade : { 0.0, 0.28 })
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		const FRotator Tilt(-FMath::RadiansToDegrees(FMath::Atan(Grade)), 0.0, 0.0); // pitch down along +X: driving +X is downhill
		AStaticMeshActor* Slab = World->SpawnActor<AStaticMeshActor>(Base, Tilt, Params);
		if (!TestNotNull(TEXT("slab"), Slab)) return false;
		Slab->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Slab->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Slab->SetActorScale3D(FVector(100.0, 40.0, 1.0)); // the cube is 1 m: the top face lies 50 cm above the slab's centre plane
		Slab->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		const FVector Up = Tilt.RotateVector(FVector::UpVector);
		const auto SurfaceZ = [&](double X, double Y) // the top face under (X, Y)
		{
			const FVector P0 = Base + Up * 50.0;
			return P0.Z - ((X - P0.X) * Up.X + (Y - P0.Y) * Up.Y) / Up.Z;
		};

		for (const TPair<FString, FHtsCataloguePart>& Pair : Parts)
			for (const float HeadingDeg : { 0.0f, 90.0f })
				for (const double OffsetM : { 0.0, 1.0, -3.0, 6.0 })
				{
					AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, Pair.Value, Base + FVector(0.0, 0.0, 3000.0));
					if (!A) continue;
					const FVector Core(300.0, -200.0, SurfaceZ(300.0, -200.0) + OffsetM * 100.0);
					A->DriveTo(Core, FMath::DegreesToRadians(HeadingDeg), 8.0f, 0.05f);
					A->DriveTo(Core + FRotator(0.0, HeadingDeg, 0.0).RotateVector(FVector(40.0, 0.0, 0.0)), FMath::DegreesToRadians(HeadingDeg), 8.0f, 0.05f);
					double Worst = 0.0;
					int32 Worse = INDEX_NONE;
					for (int32 W = 0; W < A->GetWheelCount(); ++W)
					{
						const FVector Hub = A->GetWheelPivot(W)->GetComponentLocation();
						const double Radius = Pair.Value.HubsM[W].Z * 100.0;
						const FVector Foot(Hub.X, Hub.Y, SurfaceZ(Hub.X, Hub.Y));
						const double Off = FMath::Abs(FVector::DotProduct(Hub - Foot, Up) - Radius); // hub height over the ground along its normal, minus the radius
						if (Off > Worst) { Worst = Off; Worse = W; }
					}
					TestTrue(*FString::Printf(TEXT("%s, grade %.0f %%, heading %.0f, core %+.0f m off the road: every hub one radius above the ground (worst wheel %d, %.1f cm off)"),
						*Pair.Key, Grade * 100.0, HeadingDeg, OffsetM, Worse, Worst), Worst <= 4.0);
					A->Destroy();
				}
		Slab->Destroy();
	}

	// break: a bridge deck 6 m above the road (the squeeze stacks legs and decks): with the core's height on the road the car stays on the
	// road, the wide second window must never lift it onto the deck
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* Road = World->SpawnActor<AStaticMeshActor>(Base, FRotator::ZeroRotator, Params);
		AStaticMeshActor* Deck = World->SpawnActor<AStaticMeshActor>(Base + FVector(0.0, 0.0, 600.0), FRotator::ZeroRotator, Params);
		const FHtsCataloguePart* Hatch = Parts.Find(TEXT("traffic_car_hatch_a"));
		if (TestNotNull(TEXT("road and deck"), Road) && TestNotNull(TEXT("deck"), Deck) && Hatch)
		{
			for (AStaticMeshActor* S : { Road, Deck })
			{
				S->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				S->GetStaticMeshComponent()->SetStaticMesh(Cube);
				S->SetActorScale3D(FVector(100.0, 40.0, 1.0));
				S->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			}
			AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, *Hatch, Base + FVector(0.0, 0.0, 3000.0));
			if (A)
			{
				const FVector Core(300.0, -200.0, Base.Z + 50.0 + 30.0); // the road's top face plus 30 cm: the graph a little above the mesh
				A->DriveTo(Core, 0.0f, 8.0f, 0.05f);
				const double Z = A->GetActorLocation().Z;
				TestTrue(*FString::Printf(TEXT("under a deck 6 m up the car stays on its road (actor at %.0f cm, road top %.0f, deck top %.0f)"), Z, Base.Z + 50.0, Base.Z + 650.0), FMath::Abs(Z - (Base.Z + 50.0)) < 5.0);
				A->Destroy();
			}
		}
		if (Road) Road->Destroy();
		if (Deck) Deck->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficPlayerBodyTest, "Hts.Traffic.PlayerBodyAndShells", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficPlayerBodyTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;

	// a stand-in for the truck (the editor world has no player pawn): a 9.6 x 3 x 3 m box, put down where a tier-A car is now (on a road for sure)
	AHtsTrafficPartVehicleActor* Car = nullptr;
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It && !Car; ++It) Car = *It;
	if (!TestNotNull(TEXT("a tier-A part-mesh car to stand the truck on"), Car)) { Sys->ClearVehicles(); return false; }
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AActor* Truck = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Car->GetActorRotation(), Car->GetActorLocation()), Params);
	UBoxComponent* Box = NewObject<UBoxComponent>(Truck);
	Box->SetBoxExtent(FVector(480.0, 150.0, 150.0));
	Truck->SetRootComponent(Box);
	Box->RegisterComponent();
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Truck->SetActorLocationAndRotation(Car->GetActorLocation() + FVector(0.0, 0.0, 150.0), Car->GetActorRotation());

	Sys->SetPlayerActorOverride(Truck);
	Sys->StepSimulation(0.05);
	TestTrue(TEXT("the truck standing on a road is registered with the traffic"), Sys->HasPlayerBody());
	if (Sys->HasPlayerBody())
	{
		const Hts::Body& B = Sys->GetPlayerBody();
		AddInfo(FString::Printf(TEXT("player body: road %d s %.1f d %.2f dir %d, %.1f x %.1f m"), B.Road, B.S, B.D, B.Dir, B.HalfLen * 2.0, B.HalfWidth * 2.0));
		TestTrue(TEXT("the body is the player's"), B.bIsPlayer);
		TestTrue(TEXT("its length is the truck's (9.6 m, more when turned against the road)"), B.HalfLen >= 4.7 && B.HalfLen <= 5.5);
	}
	TestTrue(TEXT("the car under the truck has a solid body"), Car->Shell && Car->Shell->IsSolid());
	int32 FarSolid = 0;
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
		if (It->Shell && It->Shell->IsSolid() && FVector::Dist(It->GetActorLocation(), Truck->GetActorLocation()) > 15000.0) ++FarSolid;
	TestEqual(TEXT("no car 150 m or more from the truck is solid"), FarSolid, 0);
	AddInfo(FString::Printf(TEXT("%d solid of %d tier-A, traffic frame %.3f ms"), Sys->SolidBodyCount(), Sys->TierAActorCount(), Sys->LastFrameMs()));

	// break: the truck lifted 1 km into the air (off every road): no body, and every shell goes back to a ghost
	Truck->SetActorLocation(Truck->GetActorLocation() + FVector(0.0, 0.0, 100000.0));
	Sys->StepSimulation(0.05);
	TestFalse(TEXT("a truck on no road is not registered"), Sys->HasPlayerBody());
	TestEqual(TEXT("without a truck on the road no car is solid"), Sys->SolidBodyCount(), 0);

	Sys->SetPlayerActorOverride(nullptr);
	Truck->Destroy();
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficShellHitTest, "Hts.Traffic.ShellHardHitMakesAWreck", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficShellHitTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("editor world"), World)) return false;
	const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadParts({ TEXT("traffic_car_hatch_a") });
	const FHtsCataloguePart* Part = Parts.Find(TEXT("traffic_car_hatch_a"));
	if (!TestNotNull(TEXT("hatch A in the catalogue"), Part)) return false;
	AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, *Part, GHtsTestSky);
	if (!TestNotNull(TEXT("hatch A spawned"), A)) return false;
	UHtsTrafficShellComponent* Shell = A->Shell;
	if (!TestNotNull(TEXT("its shell"), Shell)) { A->Destroy(); return false; }

	TestFalse(TEXT("a new car is a ghost"), Shell->IsSolid() || Shell->IsCollisionEnabled());
	const FVector Ext = Shell->GetScaledBoxExtent();
	AddInfo(FString::Printf(TEXT("hatch A shell: %.0f x %.0f x %.0f cm"), Ext.X * 2.0, Ext.Y * 2.0, Ext.Z * 2.0));
	TestTrue(TEXT("the shell is fitted to the body (a small car: 3-4.5 m long, 1.3-2 m wide)"), Ext.X > 150.0 && Ext.X < 225.0 && Ext.Y > 65.0 && Ext.Y < 100.0);
	Shell->SetSolid(true);
	TestTrue(TEXT("solid: it blocks"), Shell->IsSolid() && Shell->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
	TestEqual(TEXT("the ground traces pass through a car"), Shell->GetCollisionResponseToChannel(ECC_Visibility), ECR_Ignore);
	TestEqual(TEXT("it blocks the truck's own parts"), Shell->GetCollisionResponseToChannel(ECC_WorldDynamic), ECR_Block);

	Shell->SetKinematicVelocity(FVector::ZeroVector);
	Shell->NoteHit(FVector(1.0, 0.0, 0.0), FVector(150.0, 0.0, 0.0), true);
	TestFalse(TEXT("a nudge at 1.5 m/s is no crash"), Shell->WantsWreck());
	Shell->NoteHit(FVector(1.0, 0.0, 0.0), FVector(800.0, 0.0, 0.0), false);
	TestFalse(TEXT("a hit by something that is not the player is not this rule's business"), Shell->WantsWreck());
	Shell->NoteHit(FVector(0.0, 1.0, 0.0), FVector(300.0, 0.0, 0.0), true);
	TestFalse(TEXT("a brush along the car at 3 m/s is no crash"), Shell->WantsWreck());
	Shell->NoteHit(FVector(-1.0, 0.0, 0.0), FVector(500.0, 0.0, 0.0), true);
	TestTrue(TEXT("the truck at 18 km/h into a standing car is a crash"), Shell->WantsWreck());
	// the Play test of 2026-10-26: the truck struck a rickshaw at an angle at 14 m/s, the normal sideways: a scrape that fast is a crash too
	{
		AHtsTrafficPartVehicleActor* B = HtsSpawnPart(World, *Part, GHtsTestSky + FVector(2000.0, 0.0, 0.0));
		if (B && B->Shell)
		{
			B->Shell->SetKinematicVelocity(FVector(250.0, 0.0, 0.0));
			B->Shell->NoteHit(FVector(0.0, 1.0, 0.0), FVector(1600.0, 0.0, 0.0), true);
			TestTrue(TEXT("a 14 m/s scrape is a crash"), B->Shell->WantsWreck());
			TestEqual(TEXT("and it was counted"), B->Shell->PlayerHits(), 1);
		}
		if (B) B->Destroy();
	}

	Shell->BecomeWreck(950.0f);
	TestTrue(TEXT("a wreck: the shell is the root"), A->GetRootComponent() == Shell);
	TestTrue(TEXT("the body rides on the wreck"), A->Body->GetAttachParent() == Shell);
	TestTrue(TEXT("the wreck simulates"), Shell->IsSimulatingPhysics());
	TestTrue(TEXT("with the car's mass"), FMath::IsNearlyEqual(Shell->GetMass(), 950.0f, 1.0f));
	TestEqual(TEXT("a wreck lies on the ground"), Shell->GetCollisionResponseToChannel(ECC_WorldStatic), ECR_Block);
	// break: the subsystem asks again, or turns it to a ghost: nothing changes
	Shell->BecomeWreck(950.0f);
	Shell->SetSolid(false);
	TestTrue(TEXT("a wreck stays solid"), Shell->IsCollisionEnabled() && Shell->IsWreck());
	A->DriveTo(GHtsTestSky + FVector(1000.0, 0.0, 0.0), 0.0f, 10.0f, 0.05f);
	TestTrue(TEXT("the traffic no longer drives a wreck"), FVector::Dist(A->GetActorLocation(), GHtsTestSky + FVector(1000.0, 0.0, 0.0)) > 500.0);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficPaintTest, "Hts.Traffic.NeonPaintIsTonedDown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficPaintTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("editor world"), World)) return false;
	const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadTrafficParts();
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> Cache;
	const Hts::PaintRule Rule;
	bool bHatchAChanged = false;
	for (const TPair<FString, FHtsCataloguePart>& Pair : Parts)
	{
		AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, Pair.Value, GHtsTestSky);
		if (!A) continue;
		UStaticMesh* Mesh = A->Body->GetStaticMesh();
		const bool bChanged = HtsTrafficPaint::Apply(A->Body, Mesh, Cache);
		if (Pair.Key == TEXT("traffic_car_hatch_a")) bHatchAChanged = bChanged;
		int32 Neon = 0, Lamps = 0;
		const TArray<int32> PaintSlots = HtsTrafficPaint::PaintSlotsOf(Mesh);
		for (int32 Slot = 0; Slot < A->Body->GetNumMaterials(); ++Slot)
		{
			UMaterialInterface* M = A->Body->GetMaterial(Slot);
			FLinearColor C;
			if (!M || !M->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("DiffuseColor")), C)) continue;
			if (PaintSlots.Contains(Slot) && Hts::IsUnbelievablePaint(Hts::PaintColour{ C.R, C.G, C.B }, Rule)) ++Neon;
			if (M->IsA<UMaterialInstanceDynamic>() && M->GetName().Contains(TEXT("Glass"))) ++Lamps;
		}
		AddInfo(FString::Printf(TEXT("%s: paint slots %d, changed %s"), *Pair.Key, PaintSlots.Num(), bChanged ? TEXT("yes") : TEXT("no")));
		TestEqual(*FString::Printf(TEXT("%s wears no neon paint"), *Pair.Key), Neon, 0);
		TestEqual(*FString::Printf(TEXT("%s keeps its lamps and glass as they are"), *Pair.Key), Lamps, 0);
		A->Destroy();
	}
	TestTrue(TEXT("the playtest's lime hatchback (hatch A) was toned down"), bHatchAChanged);

	// a second hatch A shares the one toned-down instance; a null component or mesh is no crash
	if (const FHtsCataloguePart* HatchA = Parts.Find(TEXT("traffic_car_hatch_a")))
	{
		AHtsTrafficPartVehicleActor* A1 = HtsSpawnPart(World, *HatchA, GHtsTestSky);
		AHtsTrafficPartVehicleActor* A2 = HtsSpawnPart(World, *HatchA, GHtsTestSky + FVector(1000.0, 0.0, 0.0));
		if (A1 && A2)
		{
			HtsTrafficPaint::Apply(A1->Body, A1->Body->GetStaticMesh(), Cache);
			HtsTrafficPaint::Apply(A2->Body, A2->Body->GetStaticMesh(), Cache);
			HtsTrafficPaint::Apply(A2->Body, A2->Body->GetStaticMesh(), Cache); // twice on one component
			int32 Shared = 0;
			for (int32 Slot = 0; Slot < A1->Body->GetNumMaterials(); ++Slot)
				if (A1->Body->GetMaterial(Slot)->IsA<UMaterialInstanceDynamic>() && A1->Body->GetMaterial(Slot) == A2->Body->GetMaterial(Slot)) ++Shared;
			TestTrue(TEXT("two hatchbacks share one toned-down paint instance"), Shared >= 1);
		}
		if (A1) A1->Destroy();
		if (A2) A2->Destroy();
	}
	TestFalse(TEXT("no component: nothing to paint"), HtsTrafficPaint::Apply(nullptr, nullptr, Cache));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficCatalogueMixTest, "Hts.Traffic.TheCatalogueDrivesTheMix", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficCatalogueMixTest::RunTest(const FString& Parameters)
{
	// the traffic dresses its vehicles in every traffic entry of the catalogue (role, traffic role, weight), not in a fixed list of ids
	// (2026-10-26: 12 new models had been added that the traffic never showed). Synthetic catalogues of 0, 1, 6 and 12 entries, a weight of 0,
	// a missing mesh, a broken entry; then the real one.
	const auto Entry = [](const FString& Id, const FString& Role, const FString& TrafficRole, double Weight, const FString& Body)
	{
		return FString::Printf(TEXT("{\"id\": \"%s\", \"role\": \"%s\", \"traffic_role\": \"%s\", \"traffic_weight\": %.2f, \"body\": \"%s\", ")
			TEXT("\"art_dir\": \"/Game/HimalayanTruckSim/Vehicles/Indian/Car_Hatch_A/\", \"wheels\": [{\"mesh\": \"Tyre_FL\", \"hub\": [1.18, -0.66, 0.27]}, ")
			TEXT("{\"mesh\": \"Tyre_FR\", \"hub\": [1.18, 0.66, 0.27]}, {\"mesh\": \"Tyre_RL\", \"hub\": [-1.18, -0.66, 0.27]}, {\"mesh\": \"Tyre_RR\", \"hub\": [-1.18, 0.66, 0.27]}]}"),
			*Id, *Role, *TrafficRole, Weight, *Body);
	};
	const FString GoodBody = TEXT("/Game/HimalayanTruckSim/Vehicles/Indian/Car_Hatch_A/Body");
	const auto Catalogue = [](const TArray<FString>& Entries) { return FString(TEXT("{\"vehicles\": [")) + FString::Join(Entries, TEXT(", ")) + TEXT("]}"); };

	for (const int32 N : { 0, 1, 6, 12 })
	{
		TArray<FString> Entries;
		for (int32 I = 0; I < N; ++I) Entries.Add(Entry(FString::Printf(TEXT("t%d"), I), TEXT("TrafficCar"), I % 2 ? TEXT("car") : TEXT("suv"), 1.0 + I, GoodBody));
		const FString Json = Catalogue(Entries);
		const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadTrafficParts(&Json);
		TestEqual(*FString::Printf(TEXT("a catalogue of %d traffic entries gives %d models"), N, N), Parts.Num(), N);
		for (const TPair<FString, FHtsCataloguePart>& P : Parts) TestTrue(*FString::Printf(TEXT("%s keeps its weight"), *P.Key), P.Value.Weight >= 1.0 && P.Value.WheelMeshes.Num() == 4);
	}
	{
		const FString Json = Catalogue({ Entry(TEXT("zero"), TEXT("TwoWheeler"), TEXT("two_wheeler"), 0.0, GoodBody),
			Entry(TEXT("missing"), TEXT("TrafficCar"), TEXT("car"), 2.0, TEXT("/Game/HtsTestDoesNotExist/Body")),
			Entry(TEXT("player"), TEXT("PlayerTruck"), TEXT(""), 1.0, GoodBody), // no traffic role: not traffic
			TEXT("{\"id\": \"broken\", \"traffic_role\": \"car\", \"traffic_weight\": 1}"),
			Entry(TEXT("ok"), TEXT("TrafficCar"), TEXT("car"), 2.0, GoodBody) });
		const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadTrafficParts(&Json);
		TestTrue(TEXT("a model of weight 0 is read (the picker never draws it)"), Parts.Contains(TEXT("zero")));
		TestFalse(TEXT("a model whose mesh is missing is left out"), Parts.Contains(TEXT("missing")));
		TestFalse(TEXT("a player truck is no traffic"), Parts.Contains(TEXT("player")));
		TestFalse(TEXT("a broken entry is left out"), Parts.Contains(TEXT("broken")));
		TestTrue(TEXT("the good one is in"), Parts.Contains(TEXT("ok")));
		AddExpectedError(TEXT("did not parse as JSON"), EAutomationExpectedErrorFlags::Contains, 1); // the break case below logs it on purpose
		const FString Bad = TEXT("{ not json");
		TestEqual(TEXT("broken JSON gives no models and no crash"), HtsVehicleCatalogue::LoadTrafficParts(&Bad).Num(), 0);
	}

	// the real catalogue: every model with a weight above 0 can be drawn, its body and wheels load
	const TMap<FString, FHtsCataloguePart> Real = HtsVehicleCatalogue::LoadTrafficParts();
	int32 Drawable = 0;
	for (const TPair<FString, FHtsCataloguePart>& P : Real)
	{
		if (P.Value.Weight <= 0.0) continue;
		++Drawable;
		TestNotNull(*FString::Printf(TEXT("%s body loads"), *P.Key), P.Value.Body.LoadSynchronous());
		for (int32 W = 0; W < P.Value.WheelMeshes.Num(); ++W) TestNotNull(*FString::Printf(TEXT("%s wheel %d loads"), *P.Key, W), P.Value.WheelMeshes[W].LoadSynchronous());
	}
	AddInfo(FString::Printf(TEXT("real catalogue: %d traffic models, %d with a weight above 0"), Real.Num(), Drawable));
	TestTrue(TEXT("the real catalogue gives at least 25 drawable traffic models"), Drawable >= 25);

	// the live subsystem: the lorries, buses and the roller are drawn from the catalogue now; two-wheelers (only a weight-0 bike) are not
	// spawned at all rather than shown as sedans; the sport bike is never drawn
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	FString Error;
	if (!TestNotNull(TEXT("subsystem"), Sys) || !TestTrue(TEXT("graph loaded"), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
	TestFalse(TEXT("no motorbike is spawned (no model with a weight)"), Sys->SpawnsCategory(Hts::VehicleCategory::Motorbike));
	TestFalse(TEXT("no scooter is spawned"), Sys->SpawnsCategory(Hts::VehicleCategory::Scooter));
	TestTrue(TEXT("cars are spawned"), Sys->SpawnsCategory(Hts::VehicleCategory::Hatchback));
	TMap<FString, int32> Seen;
	for (const Hts::VehicleCategory C : { Hts::VehicleCategory::Truck, Hts::VehicleCategory::Bus, Hts::VehicleCategory::MiniTruck,
			 Hts::VehicleCategory::Hatchback, Hts::VehicleCategory::Van, Hts::VehicleCategory::Suv, Hts::VehicleCategory::ThreeWheeler })
		for (int32 Id = 1; Id <= 400; ++Id)
			if (const FHtsCataloguePart* P = Sys->ModelFor(C, Id)) ++Seen.FindOrAdd(P->Id);
	TestTrue(TEXT("a lorry of the new set is drawn"), Seen.Contains(TEXT("traffic_truck_lorry_open_a")) && Seen.Contains(TEXT("traffic_truck_lorry_box_a")));
	TestTrue(TEXT("the city bus is drawn"), Seen.Contains(TEXT("traffic_bus_city_a")));
	const FHtsCataloguePart* Roller = Real.Find(TEXT("traffic_roller_road_a"));
	if (Roller && (Roller->TrafficRole == TEXT("roller") || Roller->TrafficRole == TEXT("tractor")))
		TestTrue(TEXT("the road roller is drawn as a tractor"), Sys->ModelFor(Hts::VehicleCategory::Tractor, 7) != nullptr && Sys->ModelFor(Hts::VehicleCategory::Tractor, 7)->Id == TEXT("traffic_roller_road_a"));
	else if (Roller)
		AddWarning(TEXT("the catalogue marks the road roller traffic_role \"truck\": it is drawn as a rare truck (at truck speed) and the core's road roller has no model; it should say \"roller\""));
	TestFalse(TEXT("the sport bike is never drawn"), Seen.Contains(TEXT("traffic_bike_sport_a")));
	AddInfo(FString::Printf(TEXT("%d distinct models drawn for 8 categories x 400 vehicles"), Seen.Num()));
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficSignalsTest, "Hts.Traffic.HornsAndLampsReachTheActors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficSignalsTest::RunTest(const FString& Parameters)
{
	// the core's horns and flashes (TrafficWorld::Events) and indicators (Driver::Indicator) were never read by the engine layer
	// (2026-10-26, the hill-traffic session): no AI horn was heard, no lamp blinked
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;
	TArray<AHtsTrafficPartVehicleActor*> Cars;
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It) Cars.Add(*It);
	if (!TestTrue(TEXT("tier-A cars to signal with"), Cars.Num() >= 2)) { Sys->ClearVehicles(); return false; }
	AHtsTrafficPartVehicleActor* Car = Cars[0];
	const int32 Id = Sys->VehicleIdOf(Car);
	TestTrue(TEXT("the actor knows its vehicle"), Id != INDEX_NONE);
	Sys->SetObserverPos(FVector2D(Car->GetActorLocation().X * 0.01, Car->GetActorLocation().Y * 0.01)); // stand next to it
	Sys->SetPaused(false);

	int32 Before = Sys->HornTapsStarted();
	Sys->QueueSignal(Hts::DriverEvent::Kind::Honk, Id);
	for (int32 I = 0; I < 10; ++I) Sys->StepSimulation(0.05);
	TestTrue(TEXT("a honk is a horn tap"), Sys->HornTapsStarted() >= Before + 1);
	Before = Sys->HornTapsStarted();
	Sys->QueueSignal(Hts::DriverEvent::Kind::DoubleHonk, Id);
	for (int32 I = 0; I < 12; ++I) Sys->StepSimulation(0.05);
	TestTrue(TEXT("a double honk is two taps"), Sys->HornTapsStarted() >= Before + 2);

	Sys->QueueSignal(Hts::DriverEvent::Kind::Flash, Id);
	Sys->StepSimulation(0.05);
	UHtsTrafficLampsComponent* L = Sys->LampsOf(Id);
	TestTrue(TEXT("a flash lights the headlights"), L != nullptr && L->HeadlightsOn());
	for (int32 I = 0; I < 12; ++I) Sys->StepSimulation(0.05);
	TestTrue(TEXT("and they go off again"), L != nullptr && !L->HeadlightsOn());

	// break: a vehicle out of earshot signals to nobody; a crowd of horns is a few horns
	AHtsTrafficPartVehicleActor* Far = nullptr;
	for (AHtsTrafficPartVehicleActor* C : Cars) if (FVector::Dist2D(C->GetActorLocation(), Car->GetActorLocation()) > 20000.0) { Far = C; break; }
	if (Far)
	{
		Before = Sys->HornTapsStarted();
		Sys->QueueSignal(Hts::DriverEvent::Kind::Honk, Sys->VehicleIdOf(Far));
		Sys->StepSimulation(0.05);
		TestTrue(TEXT("a vehicle 200 m away does not honk for the player"), Sys->HornTapsStarted() <= Before + 1); // +1: a near car may honk by itself this step
	}
	Before = Sys->HornTapsStarted();
	for (AHtsTrafficPartVehicleActor* C : Cars) Sys->QueueSignal(Hts::DriverEvent::Kind::Honk, Sys->VehicleIdOf(C));
	Sys->QueueSignal(Hts::DriverEvent::Kind::Honk, 99999999); // an id nobody has
	Sys->StepSimulation(0.05);
	TestTrue(FString::Printf(TEXT("at most %d horns at once (%d taps)"), Sys->MaxHornVoices, Sys->HornTapsStarted() - Before), Sys->HornTapsStarted() - Before <= Sys->MaxHornVoices);

	// the lamps themselves
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AActor* Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(GHtsTestSky), Params);
	UHtsTrafficLampsComponent* Test = NewObject<UHtsTrafficLampsComponent>(Holder);
	Holder->SetRootComponent(Test);
	Test->RegisterComponent();
	Test->FitTo(FVector(200.0, 85.0, 75.0));
	Test->SetState(false, -1, true);
	TestEqual(TEXT("the left indicator lights the left lamps"), Test->LitIndicator(), -1);
	Test->SetState(false, -1, false);
	TestEqual(TEXT("and blinks off"), Test->LitIndicator(), 0);
	Test->SetState(true, 1, true);
	TestTrue(TEXT("a flash and the right indicator at once"), Test->HeadlightsOn() && Test->LitIndicator() == 1);
	Test->SetState(false, 0, true);
	TestTrue(TEXT("no indicator: no indicator lamp, whatever the blink"), !Test->HeadlightsOn() && Test->LitIndicator() == 0);
	Holder->Destroy();
	Sys->ClearVehicles();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
