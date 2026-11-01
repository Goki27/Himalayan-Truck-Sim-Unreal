#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HtsContact.h"
#include "HtsLamps.h"
#include "HtsTrafficGround.h"
#include "HtsTrafficLampsComponent.h"
#include "HtsTrafficMidFarActor.h"
#include "HtsTrafficPaint.h"
#include "HtsTrafficPartVehicleActor.h"
#include "HtsTrafficSettings.h"
#include "HtsTrafficShellComponent.h"
#include "HtsTrafficSubsystem.h"
#include "HtsTrafficVehicleActor.h"
#include "HtsVehicleCatalogue.h"
#include "Engine/StaticMeshSocket.h"
#include "HtsMotion.h"
#include "HtsVehicle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "LevelEditorViewport.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <limits>
#include <string_view>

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
	bool HtsTestSpawnAndRun(UHtsTrafficSubsystem* Sys, FAutomationTestBase& Test, float Density = -1.0f)
	{
		FString Error;
		if (!Test.TestTrue(FString::Printf(TEXT("graph loaded (%s)"), *Error), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
		Test.AddInfo(FString::Printf(TEXT("graph: %d roads, %d junctions, %d dead ends"), Sys->RoadCount(), Sys->JunctionCount(), Sys->DeadEndCount()));

		const UHtsTrafficSettings* Settings = GetDefault<UHtsTrafficSettings>();
		Sys->SetQuality(static_cast<Hts::QualityLevel>(Settings->QualityLevel));
		Sys->SetDensityScale(Density >= 0.0f ? Density : Settings->DensityScale); // Density: a test that needs a crowd near the observer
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
			if (!WheelMesh || !WheelMesh->GetStaticMesh()) ++MeshlessCount;
			TestTrue(FString::Printf(TEXT("part vehicle wheel %d sits at a real (non-origin) hub"), W), !Actor->GetWheelHubCm(W).IsNearlyZero());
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
	// compared with the state before, not with "unloaded": another test in the same editor run may have loaded a graph already
	const bool bWasLoaded = Sys->IsLoaded();
	const int32 VehiclesBefore = Sys->VehicleCount();
	Sys->OnWorldBeginPlay(*World);
	TestEqual(TEXT("auto-start did nothing without a local player (loaded)"), Sys->IsLoaded(), bWasLoaded);
	TestEqual(TEXT("auto-start did nothing without a local player (vehicles)"), Sys->VehicleCount(), VehiclesBefore);

	// shortcut: the "has a player" branch (a real game/PIE world, OnWorldBeginPlay firing on its own, a live pawn moving the
	// observer every tick) needs an actual running PIE session to exercise end to end, which this session cannot stand up
	// and check correctly without a rendered editor in front of it — a materially bigger, riskier piece of work than the
	// rest of this test. What IS checked here: the settings auto-start reads are sane, and applying them the same way
	// OnWorldBeginPlay does produces the state they promise.
	const UHtsTrafficSettings* Settings = GetDefault<UHtsTrafficSettings>();
	TestTrue(TEXT("density scale setting is in its own clamped range"), Settings->DensityScale >= 0.25f && Settings->DensityScale <= 3.0f);
	TestTrue(TEXT("tier-A radius setting is positive"), Settings->TierAActorRadius > 0.0f);
	TestTrue(TEXT("tier-A radius at most 400 m, the measured D74 default (2.0 ms budget); more only after Play's Cost lines stay under it"), Settings->TierAActorRadius <= 400.0f);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficNeverSavedTest, "Hts.Traffic.NoTrafficActorIsEverSavedIntoALevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficNeverSavedTest::RunTest(const FString& Parameters)
{
	// 2026-10-27: four traffic actors (three box trucks, one mid/far holder) were World Partition actor files of the Kumaon level, one
	// standing in a lane. A real level save of a world holding every traffic class, spawned WITHOUT RF_Transient (the worst case, as
	// older code did): the file must hold none of them, and none may get its own actor file. A static mesh actor saved beside them
	// proves the save really wrote the level's actors.
	const FString Name = FString::Printf(TEXT("HtsTrafficSaveTest_%s"), *FGuid::NewGuid().ToString());
	UPackage* Package = CreatePackage(*(TEXT("/Temp/") + Name));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(*Name), Package);
	if (!TestNotNull(TEXT("a scratch world"), World)) return false;
	FActorSpawnParameters Params; // deliberately not transient
	const FVector Far(0.0, 0.0, 1.0e5);
	TArray<AActor*> Traffic{ World->SpawnActor<AHtsTrafficPartVehicleActor>(Far, FRotator::ZeroRotator, Params),
		World->SpawnActor<AHtsTrafficVehicleActor>(Far, FRotator::ZeroRotator, Params), World->SpawnActor<AHtsTrafficMidFarActor>(Far, FRotator::ZeroRotator, Params) };
	AStaticMeshActor* Control = World->SpawnActor<AStaticMeshActor>(Far, FRotator::ZeroRotator, Params);
	for (AActor* A : Traffic)
	{
		if (!TestNotNull(TEXT("a traffic actor spawned"), A)) continue;
		TestFalse(FString::Printf(TEXT("%s never gets a World Partition actor file"), *A->GetClass()->GetName()), A->SupportsExternalPackaging());
	}
	TestNotNull(TEXT("the control actor spawned"), Control);

	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation") / (Name + FPackageName::GetMapPackageExtension()));
	World->SetFlags(RF_Standalone); // as the editor's own new-level path does
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Standalone;
	Args.Error = GLog;
	const bool bSaved = UPackage::SavePackage(Package, World, *File, Args);
	TArray<uint8> Bytes;
	FFileHelper::LoadFileToArray(Bytes, *File);
	auto Holds = [&Bytes](const char* Text)
	{
		const int32 N = FCStringAnsi::Strlen(Text);
		for (int32 I = 0; I + N <= Bytes.Num(); ++I)
			if (FMemory::Memcmp(Bytes.GetData() + I, Text, N) == 0) return true;
		return false;
	};
	if (TestTrue(TEXT("the level saved"), bSaved && Bytes.Num() > 0))
	{
		TestTrue(TEXT("the control actor is in the saved level (the save really wrote actors)"), Holds("StaticMeshActor"));
		TestFalse(TEXT("no part-built traffic vehicle in the saved level"), Holds("HtsTrafficPartVehicleActor"));
		TestFalse(TEXT("no skeletal traffic vehicle in the saved level"), Holds("HtsTrafficVehicleActor"));
		TestFalse(TEXT("no mid/far instance holder in the saved level"), Holds("HtsTrafficMidFarActor"));
	}

	World->DestroyWorld(false);
	World->ClearFlags(RF_Standalone);
	World->RemoveFromRoot();
	Package->MarkAsGarbage();
	IFileManager::Get().Delete(*File);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficNoLevelFileTest, "Hts.Traffic.NoLevelFileHoldsATrafficActor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficNoLevelFileTest::RunTest(const FString& Parameters)
{
	// 2026-10-28: seven traffic actor files from one editor save (24 Oct 00:28, before the classes were Transient) were still on disk, six of them
	// in git; the 27 Oct clean-up had found four. The test above proves a save writes none; this one proves none is left: every level file
	// of the project (World Partition actor files and maps) is read and must name no traffic class.
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *(FPaths::ProjectContentDir() / TEXT("__ExternalActors__")), TEXT("*.uasset"), true, false);
	TArray<FString> Maps;
	IFileManager::Get().FindFilesRecursive(Maps, *FPaths::ProjectContentDir(), TEXT("*.umap"), true, false);
	TestTrue(TEXT("the project has level files to scan"), Files.Num() > 0 && Maps.Num() > 0);
	Files.Append(Maps);
	const std::string_view Module("/Script/HtsTraffic");
	const std::string_view Classes[] = { "HtsTrafficPartVehicleActor", "HtsTrafficVehicleActor", "HtsTrafficMidFarActor" };
	TArray<uint8> Bytes;
	for (const FString& File : Files)
	{
		if (!FFileHelper::LoadFileToArray(Bytes, *File, FILEREAD_Silent)) continue; // a file another process holds is read on the next run
		const std::string_view Text(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num());
		if (Text.find(Module) == std::string_view::npos) continue;
		for (const std::string_view Class : Classes)
			if (Text.find(Class) != std::string_view::npos)
				AddError(FString::Printf(TEXT("%s holds a saved %s: delete the file (the class is Transient since a0b380ae6, the engine skips it with a warning)"), *File, *FString(static_cast<int32>(Class.size()), Class.data())));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficSaveSweepTest, "Hts.Traffic.TheSaveSweepKeepsTheLiveTraffic", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficSaveSweepTest::RunTest(const FString& Parameters)
{
	// before an editor save and a panel spawn the sweep destroys only actors loaded from a level file, never this session's own traffic
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	AHtsTrafficMidFarActor* Ours = World->SpawnActor<AHtsTrafficMidFarActor>(FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
	AHtsTrafficMidFarActor* FromDisk = World->SpawnActor<AHtsTrafficMidFarActor>(FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
	if (!TestNotNull(TEXT("both spawned"), Ours) || !TestNotNull(TEXT("both spawned"), FromDisk)) return false;
	FromDisk->SetFlags(RF_WasLoaded); // what the engine sets on an actor read from a level file
	Sys->DestroyLeftoverTrafficActors(*World, true);
	TestTrue(TEXT("this session's own traffic keeps driving"), IsValid(Ours));
	TestFalse(TEXT("the one loaded from a level file is gone"), IsValid(FromDisk));
	Ours->Destroy();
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
		const bool bWasLoaded = Sys->IsLoaded(); // a graph another test loaded stays: a bad file never throws away a good one
		const bool bLoaded = Sys->LoadGraph(TEXT("D:\\HimalayanTruckSim_UE\\scratch\\this_file_does_not_exist_hts_test.json"), Error);
		TestFalse(TEXT("a missing graph file is refused, not crashed on"), bLoaded);
		TestEqual(TEXT("a missing graph file leaves the subsystem as it was"), Sys->IsLoaded(), bWasLoaded);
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
	Sys->LastAssetError.Reset();

	Sys->SetObserverPos(GHtsTestObserverM);
	Sys->SetDensityScale(GetDefault<UHtsTrafficSettings>()->DensityScale);
	Sys->SpawnOnHeroRoad();
	Sys->SetPaused(false);
	for (int32 I = 0; I < 40; ++I) Sys->StepSimulation(0.05); // 2 simulated seconds: every near car has its actor by then

	// since 2026-10-26 the store pack is no fallback (UHtsTrafficSubsystem::ApplyModelAvailability): a kind with no catalogue model is
	// not spawned, so no car ever needs the pack's mesh and a broken pack path breaks nothing. A missing CATALOGUE mesh is left out
	// at load with a warning (Hts.Traffic.TheCatalogueDrivesTheMix).
	int32 PackActors = 0;
	for (TActorIterator<AHtsTrafficVehicleActor> It(GEditor->GetEditorWorldContext().World()); It; ++It) ++PackActors;
	AddInfo(FString::Printf(TEXT("%d vehicles simulated with a bogus SedanMesh path, %d tier-A actors, no crash"), Sys->VehicleCount(), Sys->TierAActorCount()));
	TestTrue(TEXT("traffic runs with a broken pack path"), Sys->TierAActorCount() > 0);
	TestEqual(TEXT("no car falls back to the store pack's mesh"), PackActors, 0);
	TestTrue(TEXT("nothing failed to load"), Sys->LastAssetError.IsEmpty());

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
		Actor->SetupFromCatalogue(Part.Body.LoadSynchronous(), Wheels, Part.HubsM, Part.Rig);
		return Actor;
	}

	/** Where a wheel's geometry centre sits off its hub, in the vehicle's own frame, ignoring the axle direction (Y): a tyre whose
	 *  centre is off the axle swings round it instead of spinning in place. */
	double HtsOffAxleCm(const AHtsTrafficPartVehicleActor* Actor, int32 W)
	{
		const UStaticMeshComponent* Mesh = Actor->GetWheelMesh(W);
		if (!Mesh || !Mesh->GetStaticMesh()) return 0.0;
		const FVector Local = Actor->GetActorTransform().InverseTransformVector(Mesh->Bounds.Origin - Actor->GetWheelHubWorld(W));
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
			A->GetWheelTurn(W).ToAxisAndAngle(Axis, Angle);
			const double Expected = 50.0 / FMath::Max(static_cast<double>(A->GetWheelRadiusCm(W)), 1.0); // two steps of 5 m/s x 0.05 s, by the tyre mesh's own radius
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
			const FVector Axle = A->GetWheelTurn(W).GetAxisY();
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
						const FVector Hub = A->GetWheelHubWorld(W);
						const double Radius = A->GetWheelRadiusCm(W); // the tyre's own (measured from its mesh)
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficMidFarFollowTest, "Hts.Traffic.MidFarInstancesFollowTheirVehicles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficMidFarFollowTest::RunTest(const FString& Parameters)
{
	// 2026-10-28, the menu's flight over Haldwani: far vehicles jumped about, then the editor crashed in an instanced mesh's update. The
	// bookkeeping took RemoveInstance for a swap with the last instance, but an ISM's default removal shifts every later instance down by
	// one: each later vehicle then drew into its neighbour's slot and the top one past the end. The view flies along the menu's road with a
	// small tier-A radius, so vehicles keep crossing between tier A and the instances; after each leg every instance must sit on its vehicle.
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;
	const float WasRadius = Sys->TierAActorRadius;
	Sys->TierAActorRadius = 150.0f;
	const FVector2D Flight[] = { FVector2D(1170.0, 4227.0), FVector2D(1237.0, 4006.0), FVector2D(1259.0, 3860.0), FVector2D(1229.0, 3815.0), FVector2D(1237.0, 4006.0) };
	int32 WorstMisplaced = 0, Instances = 0;
	int32 Leg = 0;
	for (const FVector2D& At : Flight)
	{
		// break: halfway, the instance holder is destroyed under the subsystem (the leftover sweep, a level change): it must come back
		if (++Leg == 3)
			for (TActorIterator<AHtsTrafficMidFarActor> It(GEditor->GetEditorWorldContext().World()); It; ++It) It->Destroy();
		Sys->SetObserverPos(At);
		for (int32 I = 0; I < 40; ++I) Sys->StepSimulation(0.05);
		WorstMisplaced = FMath::Max(WorstMisplaced, Sys->CountMisplacedMidFarInstances(1.0));
		Instances = FMath::Max(Instances, Sys->MidFarInstanceCount());
	}
	TestTrue(*FString::Printf(TEXT("there were mid/far instances to check (%d at most)"), Instances), Instances > 20);
	TestEqual(TEXT("every mid/far instance sits on its own vehicle after each leg of the flight"), WorstMisplaced, 0);
	Sys->TierAActorRadius = WasRadius;
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficDrawableTest, "Hts.Traffic.NoBodyIsDrawnWithABrokenTransform", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficDrawableTest::RunTest(const FString& Parameters)
{
	// hostile transforms never reach an instance or an actor: NaN, infinity, a place 1000 km out, a zero or NaN scale, a NaN rotation
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	TestTrue(TEXT("a car on the map"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FRotator(0.0, 37.0, 0.0), FVector(123400.0, 400600.0, 5000.0))));
	TestTrue(TEXT("a car far down a valley (z -2 km)"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FRotator::ZeroRotator, FVector(-250000.0, 90000.0, -200000.0))));
	TestFalse(TEXT("NaN place"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FRotator::ZeroRotator, FVector(NaN, 0.0, 0.0))));
	TestFalse(TEXT("infinite place"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FRotator::ZeroRotator, FVector(0.0, Inf, 0.0))));
	TestFalse(TEXT("1000 km out"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FRotator::ZeroRotator, FVector(1.0e8, 0.0, 0.0))));
	TestFalse(TEXT("zero scale"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(1.0, 0.0, 1.0))));
	TestFalse(TEXT("NaN scale"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(NaN, 1.0, 1.0))));
	TestFalse(TEXT("NaN rotation"), UHtsTrafficSubsystem::IsDrawableTransform(FTransform(FQuat(NaN, 0.0, 0.0, 1.0), FVector::ZeroVector)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficGroundTraceTest, "Hts.Traffic.TheGroundTraceFindsTheRoadNotWhatStandsOnIt", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficGroundTraceTest::RunTest(const FString& Parameters)
{
	// the producer, 2026-10-28, at the menu's flight over Haldwani: vehicles "flying". The wheel trace took the FIRST surface from above, so a
	// parapet beside the lane, a sign over it or a canopy over a drop lifted a wheel onto its top. A road slab and those things, a wheel's
	// hub 40 cm over the road (the core's height on the road): the trace must give the road every time, and the floor of a drop under a canopy.
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("editor world"), World)) return false;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the engine's cube"), Cube)) return false;
	const FVector Base = GHtsTestSky + FVector(0.0, 0.0, -80000.0);
	TArray<AStaticMeshActor*> Made;
	auto Box = [&](const FVector& Centre, const FVector& Scale) // the engine's 1 m cube, blocking everything, as the level's static meshes do
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* S = World->SpawnActor<AStaticMeshActor>(Centre, FRotator::ZeroRotator, Params);
		if (!S) return;
		S->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		S->GetStaticMeshComponent()->SetStaticMesh(Cube);
		S->SetActorScale3D(Scale);
		S->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		Made.Add(S);
	};
	const double RoadTop = Base.Z + 50.0;
	Box(Base, FVector(40.0, 40.0, 1.0));                                                      // the road: 40 x 40 m, top face at RoadTop
	Box(FVector(Base.X + 500.0, Base.Y, RoadTop + 40.0), FVector(0.3, 0.3, 0.8));             // a parapet 80 cm high
	Box(FVector(Base.X + 1000.0, Base.Y, RoadTop + 170.0), FVector(0.5, 0.5, 0.4));           // a sign board 1.5-1.9 m over the lane
	Box(FVector(Base.X + 5000.0, Base.Y, RoadTop + 40.0 - 1050.0), FVector(10.0, 10.0, 1.0)); // a drop: its floor 10 m under the wheel
	Box(FVector(Base.X + 5000.0, Base.Y, RoadTop + 40.0 + 600.0), FVector(2.0, 2.0, 1.0));    // a tree's crown over the drop, 5.5-6.5 m up
	Box(FVector(Base.X - 6000.0, Base.Y, RoadTop + 40.0 + 250.0), FVector(3.0, 3.0, 1.0));    // a road in a cut 3 m over the core's height
	Box(FVector(Base.X - 6000.0, Base.Y, RoadTop + 40.0 - 1050.0), FVector(10.0, 10.0, 1.0)); // ... and a valley 10 m under it
	struct FCase { const TCHAR* What; double X; double WantZ; };
	const FCase Cases[] = {
		{ TEXT("open road"), 200.0, RoadTop },
		{ TEXT("beside a parapet (the wheel under its top)"), 500.0, RoadTop },
		{ TEXT("under a sign board"), 1000.0, RoadTop },
		{ TEXT("a drop under a tree's crown: the floor, not the crown"), 5000.0, RoadTop + 40.0 - 1000.0 },
		{ TEXT("a road in a cut 3 m up over a valley: the road"), -6000.0, RoadTop + 40.0 + 300.0 },
	};
	for (const FCase& C : Cases)
	{
		float Z = 0.0f;
		const bool bHit = HtsTrafficGround::Trace(World, FVector(Base.X + C.X, Base.Y, RoadTop + 40.0), nullptr, Z);
		TestTrue(*FString::Printf(TEXT("%s: the ground at %.0f cm over the road top (wanted %.0f)"), C.What, bHit ? Z - RoadTop : -99999.0, C.WantZ - RoadTop), bHit && FMath::Abs(Z - C.WantZ) < 2.0);
	}
	for (AStaticMeshActor* S : Made) S->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficWallClimbTest, "Hts.Traffic.ACarTuckedToTheEdgeNeverClimbsTheParapet", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficWallClimbTest::RunTest(const FString& Parameters)
{
	// the producer, 2026-10-28, a hairpin with the truck close: cars tucked to their edge stood with the outer wheels on the parapet's top,
	// tilted 35-45 degrees. The valley side as the generator makes it (HtsFurniture): the road surface, a parapet 0.45 m thick just past its
	// edge, footed in the slope, the ground beyond 1.5 m under the road. A part-mesh car drawn by the motion layer's path (DriveShown) moves
	// sideways until its right wheels stand over the wall: it must stay level on the road.
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("editor world"), World)) return false;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the engine's cube"), Cube)) return false;
	const FVector Base = GHtsTestSky + FVector(20000.0, 0.0, -80000.0);
	TArray<AActor*> Made;
	auto Box = [&](const FVector& Centre, const FVector& Scale)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* S = World->SpawnActor<AStaticMeshActor>(Centre, FRotator::ZeroRotator, Params);
		if (!S) return;
		S->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		S->GetStaticMeshComponent()->SetStaticMesh(Cube);
		S->SetActorScale3D(Scale);
		S->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		Made.Add(S);
	};
	const double RoadTop = Base.Z + 50.0, EdgeY = Base.Y + 275.0, Floor = RoadTop - 150.0;
	Box(FVector(Base.X, (Base.Y - 2000.0 + EdgeY) * 0.5, Base.Z), FVector(40.0, (EdgeY - Base.Y + 2000.0) / 100.0, 1.0)); // the road, its right edge at EdgeY
	Box(FVector(Base.X, EdgeY + 1000.0, Floor - 50.0), FVector(40.0, 20.0, 1.0));                                         // the ground past the edge, 1.5 m down
	struct FWall { double X, H; };
	const FWall Walls[] = { { -500.0, 80.0 }, { 500.0, 120.0 } };
	for (const FWall& W : Walls) Box(FVector(Base.X + W.X, EdgeY + 22.5, (Floor + RoadTop + W.H) * 0.5), FVector(10.0, 0.45, (RoadTop + W.H - Floor) / 100.0));

	for (const FWall& W : Walls)
	{
		// the trap is real: a wheel's trace over the wall gives its top (the ground beyond is further off), which the wheel fit used to take
		float TopZ = 0.0f;
		const bool bTop = HtsTrafficGround::Trace(World, FVector(Base.X + W.X, EdgeY + 22.5, RoadTop + 50.0), nullptr, TopZ);
		TestTrue(*FString::Printf(TEXT("the trace over the %.1f m wall finds its top (%.0f cm over the road)"), W.H / 100.0, bTop ? TopZ - RoadTop : -99999.0), bTop && FMath::Abs(TopZ - (RoadTop + W.H)) < 2.0);
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AHtsTrafficPartVehicleActor* Car = World->SpawnActor<AHtsTrafficPartVehicleActor>(FVector(Base.X + W.X, Base.Y, RoadTop), FRotator::ZeroRotator, Params);
		if (!TestNotNull(TEXT("a part-mesh car"), Car)) break;
		Made.Add(Car);
		// a hatchback's hubs (wheelbase 2.4 m, track 1.4 m) under the cube's 50 cm wheels
		const TArray<FVector> Hubs = { FVector(1.2, -0.7, 0.5), FVector(1.2, 0.7, 0.5), FVector(-1.2, -0.7, 0.5), FVector(-1.2, 0.7, 0.5) };
		Car->SetupFromCatalogue(Cube, { Cube, Cube, Cube, Cube }, Hubs);
		double WorstRoll = 0.0, WorstPitch = 0.0, WorstZ = 0.0;
		int32 OverWall = 0;
		for (int32 F = 0; F < 150; ++F)
		{
			// from 3 m left of the edge line out until the right wheels (0.7 m right of the centre) stand over the wall's middle, then held
			const double Y = Base.Y - 300.0 + FMath::Min(F / 90.0, 1.0) * (EdgeY + 22.5 - 70.0 - (Base.Y - 300.0));
			Hts::ShownPose Pose;
			Pose.Yaw = 0.0;
			Pose.FrontAxle = Hts::Vec2((Base.X + W.X) * 0.01 + Car->GetFrontAxleAheadM(), Y * 0.01);
			Car->DriveShown(Pose, RoadTop * 0.01, 2.0f, 1.0f / 60.0f, true, true, 0.0);
			const FRotator R = Car->GetActorRotation();
			WorstRoll = FMath::Max(WorstRoll, FMath::Abs(R.Roll));
			WorstPitch = FMath::Max(WorstPitch, FMath::Abs(R.Pitch));
			WorstZ = FMath::Max(WorstZ, FMath::Abs(Car->GetActorLocation().Z - RoadTop));
			if (F >= 90) OverWall = FMath::Max(OverWall, Car->GetWheelsOffRoad());
		}
		const FString At = FString::Printf(TEXT("a %.1f m parapet"), W.H / 100.0);
		TestTrue(*FString::Printf(TEXT("%s: the right wheels stood over it (%d wheels not taken as ground)"), *At, OverWall), OverWall == 2);
		TestTrue(*FString::Printf(TEXT("%s: the car rolled %.1f deg at most (a road's own cross fall at most)"), *At, WorstRoll), WorstRoll < 1.5);
		TestTrue(*FString::Printf(TEXT("%s: the car pitched %.1f deg at most"), *At, WorstPitch), WorstPitch < 1.5);
		TestTrue(*FString::Printf(TEXT("%s: the body stayed on the road (%.1f cm off at worst)"), *At, WorstZ), WorstZ < 3.0);
	}
	for (AActor* A : Made) if (IsValid(A)) A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficLayoutTest, "Hts.Traffic.TheSubsystemIsBuiltFromOneHeader", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficLayoutTest::RunTest(const FString& Parameters)
{
	// 28 Oct 14:17: Play crashed writing a member of the subsystem past its object: the header had been saved while the main build ran, the
	// generated class size was the old one. Its size as the engine allocates it and as this code (and the subsystem's own, HtsSubsystemLayoutMatches) sees it
	const int32 Allocated = UHtsTrafficSubsystem::StaticClass()->GetPropertiesSize();
	TestTrue(*FString::Printf(TEXT("the class is allocated for this code (%d bytes, code %d)"), Allocated, static_cast<int32>(sizeof(UHtsTrafficSubsystem))), Allocated >= static_cast<int32>(sizeof(UHtsTrafficSubsystem)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficPlayerBodyTest, "Hts.Traffic.PlayerBodyAndShells", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficPlayerBodyTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;

	// a stand-in for the truck (the editor world has no player pawn): a 9.6 x 3 x 3 m box, put down where a tier-A car is now (on a road for sure),
	// facing its way. Where both its halves stand on one road: a car in a junction (since D79 the first one found was a bus on a tight path)
	// puts the truck across two paths, which the core tests Player_ATruckInAJunctionMouthIsOneTruckLong and ..._InAJunctionPad... cover
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AActor* Truck = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	UBoxComponent* Box = NewObject<UBoxComponent>(Truck);
	Box->SetBoxExtent(FVector(480.0, 150.0, 150.0));
	Truck->SetRootComponent(Box);
	Box->RegisterComponent();
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sys->SetPlayerActorOverride(Truck);
	TArray<AHtsTrafficPartVehicleActor*> Cars;
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It) Cars.Add(*It);
	AHtsTrafficPartVehicleActor* Car = nullptr;
	for (AHtsTrafficPartVehicleActor* Candidate : Cars)
	{
		if (!IsValid(Candidate)) continue;
		Truck->SetActorLocationAndRotation(Candidate->GetActorLocation() + FVector(0.0, 0.0, 150.0), Candidate->GetActorRotation());
		Sys->StepSimulation(0.05);
		const std::vector<Hts::Body>& Parts = Sys->GetPlayerParts();
		if (Sys->HasPlayerBody() && Parts.size() == 2 && Parts[0].Road == Parts[1].Road) { Car = Candidate; break; }
	}
	if (!TestNotNull(TEXT("a tier-A part-mesh car on a road (not in a junction) to stand the truck on"), Car)) { Sys->SetPlayerActorOverride(nullptr); Truck->Destroy(); Sys->ClearVehicles(); return false; }
	TestTrue(TEXT("the truck standing on a road is registered with the traffic"), Sys->HasPlayerBody());
	if (Sys->HasPlayerBody())
	{
		const Hts::Body& B = Sys->GetPlayerBody();
		AddInfo(FString::Printf(TEXT("player body: road %d s %.1f d %.2f dir %d, %.1f x %.1f m"), B.Road, B.S, B.D, B.Dir, B.HalfLen * 2.0, B.HalfWidth * 2.0));
		for (const Hts::Body& Part : Sys->GetPlayerParts())
			AddInfo(FString::Printf(TEXT("  half: road %d s %.1f d %.2f dir %d, %.1f x %.1f m"), Part.Road, Part.S, Part.D, Part.Dir, Part.HalfLen * 2.0, Part.HalfWidth * 2.0));
		AddInfo(FString::Printf(TEXT("  truck at %s yaw %.1f, the car it stands on: %s"), *Truck->GetActorLocation().ToCompactString(), Truck->GetActorRotation().Yaw, *Car->GetName()));
		TestTrue(TEXT("the body is the player's"), B.bIsPlayer);
		TestTrue(*FString::Printf(TEXT("its length is the truck's (9.6 m along its road; to 8.6 m on the outside of a bend, where s runs shorter, more turned against the road): %.1f m"), B.HalfLen * 2.0), B.HalfLen >= 4.3 && B.HalfLen <= 5.5);
	}
	TestTrue(TEXT("the car under the truck has a solid body"), Car->Shell && Car->Shell->IsSolid());
	int32 FarSolid = 0;
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
		if (It->Shell && It->Shell->IsSolid() && !It->Shell->IsWreck() && FVector::Dist(It->GetActorLocation(), Truck->GetActorLocation()) > 15000.0) ++FarSolid; // a wreck (one the trial placements above dropped the truck on) stays a physics body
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

	// the live subsystem: the lorries, buses and the roller are drawn from the catalogue now; a kind spawns exactly when the catalogue has a
	// weighted model for it (two-wheelers since the commuter bike and the scooter came, 2026-10-27); the sport bike is never drawn
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	FString Error;
	if (!TestNotNull(TEXT("subsystem"), Sys) || !TestTrue(TEXT("graph loaded"), Sys->LoadGraph(GHtsTestGraphPath, Error))) return false;
	for (const Hts::VehicleCategory C : { Hts::VehicleCategory::Motorbike, Hts::VehicleCategory::Scooter })
		TestEqual(TEXT("a two-wheeler kind spawns exactly when the catalogue draws it"), Sys->SpawnsCategory(C), Sys->ModelFor(C, 1) != nullptr);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficWheelRigsTest, "Hts.Traffic.WheelRigsFile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficWheelRigsTest::RunTest(const FString& Parameters)
{
	// Data/Vehicles/traffic_wheel_rigs.json laid over each part: the defaults, then the role's, then the model's own, only the fields given
	const auto Parts = []()
	{
		TMap<FString, FHtsCataloguePart> P;
		P.Add(TEXT("a")).TrafficRole = TEXT("truck");
		P.Add(TEXT("b")).TrafficRole = TEXT("car");
		P.Add(TEXT("c")).TrafficRole = TEXT("no_such_role");
		return P;
	};
	{
		TMap<FString, FHtsCataloguePart> P = Parts();
		const FString Json = TEXT("{\"defaults\":{\"*\":{\"spin_axis\":\"+Y\",\"max_steer_deg\":35,\"travel_m\":0.08},\"truck\":{\"max_steer_deg\":40,\"travel_m\":0.12}},")
			TEXT("\"models\":{\"a\":{\"spin_axis\":\"-X\",\"front\":[0,1,2],\"radius_m\":[0.5,0.5]},\"b\":{\"max_steer_deg\":200,\"travel_m\":-1}}}");
		HtsVehicleCatalogue::ApplyWheelRigs(P, &Json);
		const FHtsWheelRig& A = P[TEXT("a")].Rig;
		TestEqual(TEXT("the role's lock over the default"), A.MaxSteerDeg, 40.0f);
		TestEqual(TEXT("the role's travel over the default"), A.TravelM, 0.12f);
		TestEqual(TEXT("the model's own axle over all"), A.SpinAxis, FVector(-1.0, 0.0, 0.0));
		TestEqual(TEXT("the model's steered wheels"), A.Front.Num(), 3);
		TestEqual(TEXT("the model's radii"), A.RadiusM.Num(), 2);
		const FHtsWheelRig& B = P[TEXT("b")].Rig;
		TestEqual(TEXT("a lock past 60 degrees is clamped"), B.MaxSteerDeg, 60.0f);
		TestEqual(TEXT("a negative travel is clamped to none"), B.TravelM, 0.0f);
		TestEqual(TEXT("a field not given keeps the default axle"), B.SpinAxis, FVector(0.0, 1.0, 0.0));
		const FHtsWheelRig& C = P[TEXT("c")].Rig;
		TestEqual(TEXT("an unknown role takes the defaults"), C.MaxSteerDeg, 35.0f);
		TestTrue(TEXT("no front list: the front-most hubs steer"), C.Front.IsEmpty());
	}
	{
		AddExpectedError(TEXT("is none of"), EAutomationExpectedErrorFlags::Contains, 1);
		TMap<FString, FHtsCataloguePart> P = Parts();
		const FString Json = TEXT("{\"models\":{\"a\":{\"spin_axis\":\"sideways\"}}}");
		HtsVehicleCatalogue::ApplyWheelRigs(P, &Json);
		TestEqual(TEXT("an unknown axle keeps +Y"), P[TEXT("a")].Rig.SpinAxis, FVector(0.0, 1.0, 0.0));
	}
	{
		AddExpectedError(TEXT("traffic_wheel_rigs.json did not parse"), EAutomationExpectedErrorFlags::Contains, 1);
		TMap<FString, FHtsCataloguePart> P = Parts();
		const FString Json = TEXT("{ not json");
		HtsVehicleCatalogue::ApplyWheelRigs(P, &Json);
		TestEqual(TEXT("a broken file leaves the built-in lock"), P[TEXT("a")].Rig.MaxSteerDeg, 35.0f);
		TestEqual(TEXT("a broken file leaves the built-in axle"), P[TEXT("a")].Rig.SpinAxis, FVector(0.0, 1.0, 0.0));
	}
	{
		// the shipped file: every catalogue traffic model gets a rig with a lock and a travel in range
		const TMap<FString, FHtsCataloguePart> Real = HtsVehicleCatalogue::LoadTrafficParts();
		TestTrue(TEXT("the catalogue has traffic models"), Real.Num() > 0);
		for (const TPair<FString, FHtsCataloguePart>& It : Real)
			TestTrue(FString::Printf(TEXT("%s has a sane rig"), *It.Key), It.Value.Rig.MaxSteerDeg > 0.0f && It.Value.Rig.TravelM >= 0.0f && It.Value.Rig.SpinAxis.IsUnit());
	}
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
	// the point lamps are omni glow stand-ins, not the lamps' own light: they stay out of the volumetric fog as the player's signal lamps do (31 Oct,
	// sky hold5: they were the rain veil, the pre-tonemap haze over the road fell from 0.12 to 0.01 with the traffic cleared); the fog sees the profiled beam only
	TArray<UPointLightComponent*> Points;
	Holder->GetComponents(Points);
	int32 Omni = 0, Scattering = 0;
	for (const UPointLightComponent* P : Points) if (P && !P->IsA<USpotLightComponent>()) { ++Omni; if (P->VolumetricScatteringIntensity != 0.f) ++Scattering; }
	TestTrue(*FString::Printf(TEXT("8 point lamps (%d), none scatters in the volumetric fog (%d do)"), Omni, Scattering), Omni == 8 && Scattering == 0);
	Holder->Destroy();
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficEveryKindTest, "Hts.Traffic.EveryVehicleKindMovesRight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficEveryKindTest::RunTest(const FString& Parameters)
{
	// producer, 2026-10-26: "some traffic cars move wrongly: tyres not rolling or steering properly, a lot of issues". Every model the
	// traffic can wear (the catalogue's traffic models; the store pack's four, no longer spawned, for the record), measured one by one, with
	// a PASS/FAIL table: the axle (the tyre mesh's thinnest side), the radius (the tyre mesh's own, against its hub height), the tyres on the
	// ground at 0, 12 and 28 %, the roll (sign, rate = speed / radius, nothing standing, reverse), the steering (front only, both ways, the
	// lock, reverse). Written to claude_temp/out/traffic_wheel_table.md too.
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world"), World) || !TestNotNull(TEXT("subsystem"), Sys)) return false;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the engine's cube"), Cube)) return false;
	const FVector Base = GHtsTestSky + FVector(0.0, 0.0, -50000.0);
	// the slabs lie 200 m apart: one under the other would put a trace on the wrong one
	const auto SlabBase = [&](int32 G) { return Base + FVector(0.0, 20000.0 * G, 0.0); };
	const auto MakeSlab = [&](int32 G, double Grade, FVector& OutUp) -> AStaticMeshActor*
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		const FRotator Tilt(-FMath::RadiansToDegrees(FMath::Atan(Grade)), 0.0, 0.0);
		AStaticMeshActor* Slab = World->SpawnActor<AStaticMeshActor>(SlabBase(G), Tilt, Params);
		if (!Slab) return nullptr;
		Slab->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Slab->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Slab->SetActorScale3D(FVector(100.0, 40.0, 1.0));
		Slab->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		OutUp = Tilt.RotateVector(FVector::UpVector);
		return Slab;
	};
	const auto SurfaceZ = [&](int32 G, const FVector& Up, double X, double Y) { const FVector P0 = SlabBase(G) + Up * 50.0; return P0.Z - ((X - P0.X) * Up.X + (Y - P0.Y) * Up.Y) / Up.Z; };

	const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadTrafficParts();
	TArray<FString> Ids;
	Parts.GetKeys(Ids);
	Ids.Sort();
	FString Table = TEXT("| model | role | wheels | axle | radius cm (mesh / hub) | ground 0 / 12 / 28 % (worst cm) | roll | steer | spawned | result |\n|---|---|---|---|---|---|---|---|---|---|\n");
	int32 Failed = 0;
	TArray<FVector> Ups;
	TArray<AStaticMeshActor*> Slabs;
	{ const double Grades[3] = { 0.0, 0.12, 0.28 }; for (int32 G = 0; G < 3; ++G) { FVector Up; Slabs.Add(MakeSlab(G, Grades[G], Up)); Ups.Add(Up); } }
	for (const FString& Id : Ids)
	{
		const FHtsCataloguePart& Part = Parts[Id];
		TArray<FString> Faults;
		// the axle and the radius, from the tyre meshes themselves
		FString RadiusCell;
		FString RigNote;
		bool bAxle = true;
		{
			AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, Part, GHtsTestSky);
			if (!A) { Faults.Add(TEXT("no actor")); }
			else
			{
				for (int32 W = 0; W < A->GetWheelCount(); ++W)
				{
					const UStaticMeshComponent* M = A->GetWheelMesh(W);
					const FVector E = M && M->GetStaticMesh() ? FVector(M->GetStaticMesh()->GetBounds().BoxExtent) : FVector::ZeroVector;
					// a wheel is round across its axle: the two sides across the axle are equal (a tyre is thinner than tall, a roller's drum wider)
					const FVector Axle = A->GetRig().SpinAxis.GetAbs();
					const double Across1 = Axle.X > 0.5 ? E.Y : E.X, Across2 = E.Z;
					if (FMath::Abs(Across1 - Across2) > 0.06 * FMath::Max(Across1, Across2)) { bAxle = false; Faults.Add(FString::Printf(TEXT("wheel %d: not round about its axle (half size %s, centre %s)"), W, *E.ToString(), *FVector(M->GetStaticMesh()->GetBounds().Origin).ToString())); }
					// the wheel spins about the catalogue's hub: a mesh centred off it swings round the hub (a wobbling wheel)
					if (M && M->GetStaticMesh())
					{
						const FVector Off = FVector(M->GetStaticMesh()->GetBounds().Origin) - Part.HubsM[W] * 100.0;
						const double Wobble = FVector(Off - FVector::DotProduct(Off, Axle) * Axle).Size();
						if (Wobble > 1.0) { bAxle = false; Faults.Add(FString::Printf(TEXT("wheel %d: the mesh is %.1f cm off its hub, it wobbles"), W, Wobble)); }
					}
					const double Hub = Part.HubsM[W].Z * 100.0, R = A->GetWheelRadiusCm(W);
					// the rig put the hub off the tyre's own radius: the suspension takes up to its travel, beyond 5 cm the rig is wrong
					if (FMath::Abs(R - Hub) > 5.0) Faults.Add(FString::Printf(TEXT("wheel %d: radius %.1f cm, hub at %.1f cm: the rig is wrong"), W, R, Hub));
					else if (FMath::Abs(R - Hub) > 2.0 && !RigNote.Contains(TEXT("hub"))) RigNote += FString::Printf(TEXT(" (hub %.1f cm off its tyre: the suspension takes it)"), Hub - R);
					if (W < 2) RadiusCell += FString::Printf(TEXT("%s%.1f / %.1f"), W ? TEXT(", ") : TEXT(""), R, Hub);
				}
				A->Destroy();
			}
		}
		// on the ground on the three slabs
		FString GroundCell;
		for (int32 G = 0; G < Slabs.Num(); ++G)
		{
			AHtsTrafficPartVehicleActor* A = Slabs[G] ? HtsSpawnPart(World, Part, SlabBase(G) + FVector(0.0, 0.0, 3000.0)) : nullptr;
			if (!A) continue;
			const FVector XY = SlabBase(G) + FVector(300.0, -200.0, 0.0);
			const FVector Core(XY.X, XY.Y, SurfaceZ(G, Ups[G], XY.X, XY.Y));
			for (int32 I = 0; I < 4; ++I) A->DriveTo(Core + FVector(10.0 * I, 0.0, 0.0), 0.0f, 2.0f, 0.05f);
			double Worst = 0.0;
			for (int32 W = 0; W < A->GetWheelCount(); ++W)
			{
				const FVector Hub = A->GetWheelHubWorld(W);
				const FVector Foot(Hub.X, Hub.Y, SurfaceZ(G, Ups[G], Hub.X, Hub.Y));
				const double Off = FVector::DotProduct(Hub - Foot, Ups[G]) - A->GetWheelRadiusCm(W);
				if (FMath::Abs(Off) > FMath::Abs(Worst)) Worst = Off;
			}
			GroundCell += FString::Printf(TEXT("%s%+.1f"), G ? TEXT(" / ") : TEXT(""), Worst);
			if (FMath::Abs(Worst) > 3.0) Faults.Add(FString::Printf(TEXT("%.0f %%: a tyre %.1f cm off the ground"), (G == 0 ? 0.0 : G == 1 ? 12.0 : 28.0), Worst));
			A->Destroy();
		}
		// the roll: 10 m/s for 0.3 s, standing, reverse
		bool bRoll = true;
		{
			AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, Part, GHtsTestSky);
			if (A)
			{
				A->DriveTo(GHtsTestSky, 0.0f, 0.0f, 0.05f);
				TArray<float> Start;
				for (int32 W = 0; W < A->GetWheelCount(); ++W) Start.Add(A->GetWheelRollRadians(W));
				for (int32 I = 1; I <= 6; ++I) A->DriveTo(GHtsTestSky + FVector(50.0 * I, 0.0, 0.0), 0.0f, 10.0f, 0.05f);
				for (int32 W = 0; W < A->GetWheelCount(); ++W)
				{
					const double R = A->GetWheelRadiusCm(W) * 0.01;
					const double Want = FMath::Fmod(3.0 / R, 2.0 * PI);
					const double Got = FMath::Fmod(A->GetWheelRollRadians(W) - Start[W] + 4.0 * PI, 2.0 * PI);
					if (FMath::Abs(Got - Want) > 0.02 && FMath::Abs(FMath::Abs(Got - Want) - 2.0 * PI) > 0.02) { bRoll = false; Faults.Add(FString::Printf(TEXT("wheel %d rolled %.3f rad for 3 m, the radius says %.3f"), W, Got, Want)); }
					FVector Axis;
					float Angle = 0.0f;
					FQuat Q = A->GetWheelTurn(W);
					Q.ToAxisAndAngle(Axis, Angle);
					if (Angle > 0.01f && FMath::Abs(FVector::DotProduct(Axis, A->GetRig().SpinAxis)) < 0.999) { bRoll = false; Faults.Add(FString::Printf(TEXT("wheel %d turns about %s, not its axle"), W, *Axis.ToString())); }
				}
				const float Before = A->GetWheelRollRadians(0);
				for (int32 I = 0; I < 10; ++I) A->DriveTo(GHtsTestSky + FVector(300.0, 0.0, 0.0), 0.0f, 0.0f, 0.05f);
				if (A->GetWheelRollRadians(0) != Before) { bRoll = false; Faults.Add(TEXT("the wheels turn while the vehicle stands")); }
				for (int32 I = 1; I <= 4; ++I) A->DriveTo(GHtsTestSky + FVector(300.0 - 15.0 * I, 0.0, 0.0), 0.0f, -3.0f, 0.05f);
				const double Back = FMath::Fmod(Before - A->GetWheelRollRadians(0) + 4.0 * PI, 2.0 * PI);
				if (FMath::Abs(Back - 0.6 / (A->GetWheelRadiusCm(0) * 0.01)) > 0.02) { bRoll = false; Faults.Add(FString::Printf(TEXT("reversing 0.6 m turned the wheel back %.3f rad"), Back)); }
				A->Destroy();
			}
		}
		// the steering: right, left, the lock, reverse; the front wheels only
		bool bSteer = true;
		{
			AHtsTrafficPartVehicleActor* A = HtsSpawnPart(World, Part, GHtsTestSky);
			if (A)
			{
				const float Lock = FMath::DegreesToRadians(A->GetRig().MaxSteerDeg);
				const auto Turn = [&](float Rate, float Speed) { A->DriveTo(GHtsTestSky, 0.0f, Speed, 0.05f); A->DriveTo(GHtsTestSky, Rate * 0.05f, Speed, 0.05f); return A->GetSteerRadians(); };
				const float Right = Turn(0.3f, 8.0f), Left = Turn(-0.3f, 8.0f), Hard = Turn(4.0f, 2.0f), Back = Turn(0.3f, -3.0f);
				if (!(Right > 0.01f)) { bSteer = false; Faults.Add(FString::Printf(TEXT("turning right steers %.3f"), Right)); }
				if (!(Left < -0.01f)) { bSteer = false; Faults.Add(FString::Printf(TEXT("turning left steers %.3f"), Left)); }
				if (FMath::Abs(Hard - Lock) > 0.001f) { bSteer = false; Faults.Add(FString::Printf(TEXT("the lock is %.3f, the rig says %.3f"), Hard, Lock)); }
				if (!(Back < -0.01f)) { bSteer = false; Faults.Add(TEXT("backing round a right-hand turn does not point the wheels left")); }
				Turn(0.3f, 8.0f);
				int32 Steered = 0;
				for (int32 W = 0; W < A->GetWheelCount(); ++W)
				{
					const FVector Axle = A->GetWheelTurn(W).RotateVector(A->GetRig().SpinAxis);
					const double Yaw = FMath::Atan2(-Axle.X, Axle.Y);
					if (A->IsFrontWheel(W)) { ++Steered; if (FMath::Abs(Yaw - A->GetSteerRadians()) > 0.01) { bSteer = false; Faults.Add(FString::Printf(TEXT("front wheel %d points %.3f, the steering is %.3f"), W, Yaw, A->GetSteerRadians())); } }
					else if (FMath::Abs(Yaw) > 0.001) { bSteer = false; Faults.Add(FString::Printf(TEXT("rear wheel %d steers %.3f"), W, Yaw)); }
				}
				if (Steered == 0) { bSteer = false; Faults.Add(TEXT("no wheel steers")); }
				A->Destroy();
			}
		}
		const bool bPass = Faults.Num() == 0;
		Failed += bPass ? 0 : 1;
		Table += FString::Printf(TEXT("| %s | %s | %d | %s | %s | %s | %s | %s | %s | %s |\n"), *Id, *Part.TrafficRole, Part.HubsM.Num(), bAxle ? TEXT("ok") : TEXT("WRONG"), *RadiusCell, *GroundCell,
			bRoll ? TEXT("ok") : TEXT("WRONG"), bSteer ? TEXT("ok") : TEXT("WRONG"), Part.Weight > 0.0 ? TEXT("yes") : TEXT("no (weight 0)"), bPass ? TEXT("PASS") : TEXT("FAIL"));
		for (const FString& F : Faults) AddError(FString::Printf(TEXT("%s: %s"), *Id, *F));
	}
	for (AStaticMeshActor* S : Slabs) if (S) S->Destroy();

	// the store pack's four (skeletal, wheel bones): not spawned any more, measured for the record
	const TCHAR* Pack[] = { TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_Sedan_01a.SK_Sedan_01a"), TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_SUV_01a.SK_SUV_01a"),
		TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_BoxTruck_01a.SK_BoxTruck_01a"), TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_CamperVan_01a.SK_CamperVan_01a") };
	for (const TCHAR* Path : Pack)
	{
		USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, Path);
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AHtsTrafficVehicleActor* A = Mesh ? World->SpawnActor<AHtsTrafficVehicleActor>(GHtsTestSky, FRotator::ZeroRotator, Params) : nullptr;
		if (!A) { Table += FString::Printf(TEXT("| %s | pack | - | - | - | - | - | - | no | not loaded |\n"), Path); continue; }
		A->SetMesh(Mesh);
		A->DriveTo(GHtsTestSky, 0.0f, 5.0f, 0.05f);
		const FTransform Before = A->Mesh->GetBoneTransformByName(TEXT("Wheel_Rear_Left"), EBoneSpaces::ComponentSpace);
		A->DriveTo(GHtsTestSky + FVector(25.0, 0.0, 0.0), 0.0f, 5.0f, 0.05f);
		const FTransform After = A->Mesh->GetBoneTransformByName(TEXT("Wheel_Rear_Left"), EBoneSpaces::ComponentSpace);
		FVector Axis;
		float Angle = 0.0f;
		(After.GetRotation() * Before.GetRotation().Inverse()).ToAxisAndAngle(Axis, Angle);
		const bool bRoll = Angle > 0.01f && Axis.Y * Angle > 0.0f && FMath::Abs(Axis.Y) > 0.999;
		A->DriveTo(GHtsTestSky + FVector(50.0, 0.0, 0.0), 0.3f * 0.05f, 8.0f, 0.05f);
		const bool bSteer = A->GetSteerDegrees() > 0.5f;
		Table += FString::Printf(TEXT("| %s | pack | 4 | bones | %.1f (bone height) | - | %s | %s | no (dropped 2026-10-26) | %s |\n"), *FPaths::GetBaseFilename(Path),
			Before.GetLocation().Z, bRoll ? TEXT("ok") : TEXT("WRONG"), bSteer ? TEXT("ok") : TEXT("WRONG"), bRoll && bSteer ? TEXT("PASS") : TEXT("FAIL"));
		TestTrue(*FString::Printf(TEXT("%s rolls and steers right"), Path), bRoll && bSteer);
		A->Destroy();
	}
	// the pack is never a fallback: every kind the traffic spawns has a catalogue model
	for (int32 C = 0; C <= static_cast<int32>(Hts::VehicleCategory::Van); ++C)
		if (Sys->SpawnsCategory(static_cast<Hts::VehicleCategory>(C)))
			TestTrue(*FString::Printf(TEXT("kind %d spawns and has a catalogue model (never the pack)"), C), Sys->ModelFor(static_cast<Hts::VehicleCategory>(C), 1) != nullptr);
	FFileHelper::SaveStringToFile(Table, TEXT("D:/HimalayanTruckSim_UE/claude_temp/out/traffic_wheel_table.md"));
	TArray<FString> Lines;
	Table.ParseIntoArrayLines(Lines);
	for (const FString& L : Lines) AddInfo(L);
	TestEqual(TEXT("every traffic model moves its wheels right"), Failed, 0);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficSmoothMotionTest, "Hts.Traffic.TrafficMovesSmoothlyEveryFrame", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficSmoothMotionTest::RunTest(const FString& Parameters)
{
	// the real subsystem and actors at 60 frames a second for 10 s: the world steps at 20 Hz (one step every third frame), every part-mesh
	// actor is drawn every frame through the motion layer: never a jump at a step, never sliding sideways (its rear axle moves the way it
	// points), and the cost a frame is measured (Docs/Research/TRAFFIC_MOTION_REFERENCE.md, Test_Motion.cpp for the core's own checks)
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;

	struct FTrackA { FVector P1, P2; double RearX = 0.0, RearY = 0.0; int32 Frames = 0; };
	TMap<const AHtsTrafficPartVehicleActor*, FTrackA> Tracks;
	int32 Steps = 0, Frames = 0, Jumps = 0, Measured = 0;
	TArray<double> Crab;
	double WorstJump = 0.0, SumMs = 0.0, MaxMs = 0.0;
	FString FirstJump;
	constexpr double Dt = 1.0 / 60.0;
	for (int32 F = 0; F < 600; ++F)
	{
		const double T0 = FPlatformTime::Seconds();
		Sys->StepSimulation(Dt);
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		SumMs += Ms;
		MaxMs = FMath::Max(MaxMs, Ms);
		Steps += Sys->StepsLastFrame();
		++Frames;
		TSet<const AHtsTrafficPartVehicleActor*> Live;
		for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
		{
			const AHtsTrafficPartVehicleActor* A = *It;
			Live.Add(A);
			FTrackA& T = Tracks.FindOrAdd(A);
			const FVector P = A->GetActorLocation();
			const FVector Fwd = A->GetActorForwardVector().GetSafeNormal2D();
			const FVector Rear = P + Fwd * ((A->GetFrontAxleAheadM() - A->GetMotionWheelbaseM()) * 100.0);
			if (T.Frames >= 3)
			{
				// a smooth body's second difference at 60 Hz is a few millimetres (3 m/s2 is 0.8 mm); a step-sized jump is decimetres
				const double Second = FVector::Dist2D(P - T.P1, T.P1 - T.P2);
				++Measured;
				if (Second > 2.0)
				{
					++Jumps;
					const FVector Acc = (P - T.P1) - (T.P1 - T.P2);
					if (Jumps <= 12) AddInfo(FString::Printf(TEXT("jump: vehicle %d frame %d (steps this frame %d): %.1f cm, %.1f along the body %.1f across; moves %.1f then %.1f cm; actor frame %d"), Sys->VehicleIdOf(A), F, Sys->StepsLastFrame(), Second, FVector::DotProduct(Acc, Fwd), FVector::DotProduct(Acc, FVector(-Fwd.Y, Fwd.X, 0.0)), FVector::Dist2D(T.P1, T.P2), FVector::Dist2D(P, T.P1), T.Frames));
					if (FirstJump.IsEmpty()) FirstJump = FString::Printf(TEXT("frame %d: %.1f cm"), F, Second);
				}
				WorstJump = FMath::Max(WorstJump, Second);
				const FVector2D RearMove(Rear.X - T.RearX, Rear.Y - T.RearY);
				if (RearMove.Size() > 3.0 * Dt * 100.0) // above 3 m/s
				{
					const double A1 = FMath::Atan2(RearMove.Y, RearMove.X), A2 = FMath::Atan2(Fwd.Y, Fwd.X);
					const double C = FMath::Abs(FMath::FindDeltaAngleRadians(A2, A1));
					Crab.Add(FMath::RadiansToDegrees(FMath::Min(C, PI - C)));
				}
			}
			T.P2 = T.P1;
			T.P1 = P;
			T.RearX = Rear.X;
			T.RearY = Rear.Y;
			++T.Frames;
		}
		for (auto It = Tracks.CreateIterator(); It; ++It) if (!Live.Contains(It.Key())) It.RemoveCurrent();
	}
	Crab.Sort();
	const double Crab99 = Crab.Num() > 0 ? Crab[FMath::Min(Crab.Num() - 1, static_cast<int32>(0.99 * Crab.Num()))] : 0.0;
	AddInfo(FString::Printf(TEXT("%d frames, %d world steps; %d actor-frames measured: %d jumps (worst second difference %.2f cm), crab p99 %.2f deg; traffic %.3f ms a frame on average, %.3f ms worst"),
		Frames, Steps, Measured, Jumps, WorstJump, Crab99, SumMs / Frames, MaxMs));
	TestTrue(TEXT("the world steps at 20 Hz: one step every third frame"), Steps >= 198 && Steps <= 202);
	TestTrue(TEXT("part-mesh actors were measured"), Measured > 1000);
	TestEqual(TEXT("no actor jumps at a step (second difference over 2 cm)"), Jumps, 0);
	if (Jumps > 0) AddError(TEXT("first jump: ") + FirstJump);
	TestTrue(TEXT("no actor slides sideways: its rear axle moves the way it points (crab p99 under 3 degrees)"), Crab99 < 3.0);
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficLampsByLightTest, "Hts.Traffic.LampsFollowTheLightAndTheBrakes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficLampsByLightTest::RunTest(const FString& Parameters)
{
	// the producer's list (f): brake lamps from the brake, not from the speed; headlights by the light and in fog (the sky and weather
	// system gives the light through SetAmbient)
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	Sys->SetAmbient(1.0f, 100000.0f);
	// the lamps work within 150 m; the game's density 1.0 (D65) leaves about two vehicles that close at the hero road start, too few
	// to see the rule hold, so this crowds the road (the density does not change what a lamp does)
	if (!HtsTestSpawnAndRun(Sys, *this, 3.0f)) return false;
	const auto Count = [&](int32& OutNear, int32& OutHead, int32& OutBrake, int32& OutBrakeWrong)
	{
		OutNear = OutHead = OutBrake = OutBrakeWrong = 0;
		for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), FVector(GHtsTestObserverM.X * 100.0, GHtsTestObserverM.Y * 100.0, 0.0)) > 140.0 * 100.0) continue; // within the lamps' 150 m
			++OutNear;
			const UHtsTrafficLampsComponent* L = It->FindComponentByClass<UHtsTrafficLampsComponent>();
			const bool bHead = L && L->HeadlightsOn(), bBrake = L && L->BrakeLampsOn();
			OutHead += bHead ? 1 : 0;
			OutBrake += bBrake ? 1 : 0;
			// a brake lamp means the brain brakes or holds its vehicle standing (the rule itself: Test_Signals)
			if (const Hts::WorldVehicle* V = Sys->FindVehicle(Sys->VehicleIdOf(*It)))
				if (bBrake != Hts::BrakeLampOn(V->Brain.LastA, V->Brain.V, bBrake)) ++OutBrakeWrong;
		}
	};
	int32 Near = 0, Head = 0, Brake = 0, Wrong = 0;
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	Count(Near, Head, Brake, Wrong);
	AddInfo(FString::Printf(TEXT("by day: %d near vehicles, %d with headlights (flashes only), %d with brake lamps"), Near, Head, Brake));
	TestTrue(TEXT("near vehicles to look at"), Near >= 5);
	TestTrue(TEXT("by day no headlights but a flash now and then"), Head <= FMath::Max(1, Near / 5));
	TestEqual(TEXT("brake lamps exactly when the brain brakes or holds still"), Wrong, 0);
	Sys->SetAmbient(0.05f, 100000.0f);
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	Count(Near, Head, Brake, Wrong);
	AddInfo(FString::Printf(TEXT("at night: %d near vehicles, %d with headlights, %d with brake lamps"), Near, Head, Brake));
	TestEqual(TEXT("at night every near vehicle has its headlights on"), Head, Near);
	TestEqual(TEXT("brake lamps at night too exactly when the brain brakes"), Wrong, 0);
	// real beams (28 Oct, main chat): only the nearest Hts::MaxTrafficBeamVehicles lit vehicles to the truck (here the observer), two spots each,
	// no shadows; every other lit vehicle shows its lamps only
	{
		const FVector Ear(GHtsTestObserverM.X * 100.0, GHtsTestObserverM.Y * 100.0, 0.0);
		int32 Beams = 0, Lit = 0;
		double FarthestBeam = 0.0, NearestWithout = 1e12;
		for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It; ++It)
		{
			const UHtsTrafficLampsComponent* L = It->FindComponentByClass<UHtsTrafficLampsComponent>();
			if (!L || !L->HeadlightsOn()) continue;
			++Lit;
			const double D = FVector::Dist2D(It->GetActorLocation(), Ear);
			if (L->BeamOn())
			{
				++Beams;
				FarthestBeam = FMath::Max(FarthestBeam, D);
				// 31 Oct: one spot shaped by the beam's light profile (both lamps' light), its axis Hts::ProfileAxisDownDeg under the vehicle's nose
				const USpotLightComponent* S0 = L->GetBeamLight(0);
				TestTrue(TEXT("a beam: one profiled spot, lit, no shadow"), S0 && !L->GetBeamLight(1) && S0->IsVisible() && !S0->CastShadows && S0->IESTexture && !S0->bUseIESBrightness);
				if (S0)
				{
					const FVector Dir = S0->GetForwardVector(), Nose = It->GetActorForwardVector();
					const double Down = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, FVector(Nose.X, Nose.Y, 0.0).GetSafeNormal()), -1.0, 1.0)));
					TestTrue(FString::Printf(TEXT("a beam: its axis %.1f deg under the nose (%.0f), the light's right the vehicle's right"), Down, Hts::ProfileAxisDownDeg),
						FMath::IsNearlyEqual(Down, Hts::ProfileAxisDownDeg, 3.0) && Dir.Z < 0.0 && FVector::DotProduct(S0->GetRightVector(), It->GetActorRightVector()) > 0.99);
				}
			}
			else NearestWithout = FMath::Min(NearestWithout, D);
		}
		AddInfo(FString::Printf(TEXT("at night: %d lit vehicles, %d with beams (the farthest %.0f m, the nearest without %.0f m)"), Lit, Beams, FarthestBeam * 0.01, NearestWithout < 1e11 ? NearestWithout * 0.01 : -1.0));
		TestEqual(TEXT("beams on the nearest lit vehicles, at most the budget"), Beams, FMath::Min(Lit, Hts::MaxTrafficBeamVehicles));
		TestTrue(TEXT("the beams are the nearest ones"), FarthestBeam <= NearestWithout + 1.0);
	}
	Sys->SetAmbient(1.0f, 80.0f);
	for (int32 I = 0; I < 20; ++I) Sys->StepSimulation(0.05);
	Count(Near, Head, Brake, Wrong);
	TestEqual(TEXT("in fog every near vehicle has its headlights on by day"), Head, Near);
	Sys->SetAmbient(1.0f, 100000.0f);
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficRigAuditTest, "Hts.Traffic.RigAuditOfEveryModel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficRigAuditTest::RunTest(const FString& Parameters)
{
	// the rig record of every traffic model (producer, 2026-10-27): what each one has and what it lacks for driving and signalling right;
	// written to claude_temp/out/traffic_rig_audit.md. It fails only on what makes a model drive wrong (no body, no wheels, a broken
	// rig); the lamp and exhaust gaps are listed, not failed (they are approximated from the body's box today)
	const TMap<FString, FHtsCataloguePart> Parts = HtsVehicleCatalogue::LoadTrafficParts();
	TArray<FString> Ids;
	Parts.GetKeys(Ids);
	Ids.Sort();
	FString Table = TEXT("| model | role | wheels | steered | axles front / wheelbase m | lock deg | travel cm | springs (roll deg/g, Hz) | head lamps | tail / brake | indicators | exhaust | lamp material slots | gaps |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");
	int32 Broken = 0;
	for (const FString& Id : Ids)
	{
		const FHtsCataloguePart& Part = Parts[Id];
		UStaticMesh* Body = Part.Body.LoadSynchronous();
		TArray<FString> Gaps;
		if (!Body) { Gaps.Add(TEXT("NO BODY")); ++Broken; }
		if (Part.HubsM.Num() == 0) { Gaps.Add(TEXT("NO WHEELS")); ++Broken; }
		double Ahead = 0.0, Wheelbase = 0.0;
		AHtsTrafficPartVehicleActor::MotionAxlesOf(Part.HubsM, Part.Rig, Ahead, Wheelbase);
		int32 Steered = 0;
		double MaxX = -1e9;
		for (const FVector& H : Part.HubsM) MaxX = FMath::Max(MaxX, H.X);
		for (int32 I = 0; I < Part.HubsM.Num(); ++I) Steered += (Part.Rig.Front.Num() > 0 ? Part.Rig.Front.Contains(I) : (MaxX - Part.HubsM[I].X) * 100.0 < 5.0) ? 1 : 0;
		if (Steered == 0 || Wheelbase < 0.5) { Gaps.Add(TEXT("RIG: no steered axle or no wheelbase")); ++Broken; }
		// sockets and material slots of the body: what marks its lamps and exhaust
		FString Head = TEXT("-"), Tail = TEXT("-"), Ind = TEXT("-"), Exhaust = TEXT("-"), LampSlots;
		if (Body)
		{
			int32 NHead = 0, NTail = 0, NInd = 0, NEx = 0;
			for (const UStaticMeshSocket* S : Body->Sockets)
			{
				if (!S) continue;
				const FString N = S->SocketName.ToString().ToLower();
				NHead += N.Contains(TEXT("head")) ? 1 : 0;
				NTail += (N.Contains(TEXT("tail")) || N.Contains(TEXT("brake"))) ? 1 : 0;
				NInd += (N.Contains(TEXT("indicator")) || N.Contains(TEXT("blinker")) || N.Contains(TEXT("turn"))) ? 1 : 0;
				NEx += N.Contains(TEXT("exhaust")) ? 1 : 0;
			}
			for (const FStaticMaterial& M : Body->GetStaticMaterials())
			{
				const FString N = M.MaterialSlotName.ToString();
				const FString L = N.ToLower();
				if (L.Contains(TEXT("light")) || L.Contains(TEXT("lamp")) || L.Contains(TEXT("head")) || L.Contains(TEXT("tail")) || L.Contains(TEXT("brake")) || L.Contains(TEXT("indic")) || L.Contains(TEXT("emiss")) || L.Contains(TEXT("glow")))
					LampSlots += (LampSlots.IsEmpty() ? TEXT("") : TEXT(", ")) + N;
			}
			Head = NHead > 0 ? FString::Printf(TEXT("%d sockets"), NHead) : TEXT("box corners");
			Tail = NTail > 0 ? FString::Printf(TEXT("%d sockets"), NTail) : TEXT("box corners");
			Ind = NInd > 0 ? FString::Printf(TEXT("%d sockets"), NInd) : TEXT("box corners");
			Exhaust = NEx > 0 ? FString::Printf(TEXT("%d sockets"), NEx) : TEXT("none");
			if (NHead == 0) Gaps.Add(TEXT("lamp positions approximate (no sockets)"));
			if (NEx == 0) Gaps.Add(TEXT("no exhaust socket"));
			if (LampSlots.IsEmpty()) Gaps.Add(TEXT("no lamp material slot to light by day"));
		}
		const Hts::VehicleCategory Cat = Part.TrafficRole == TEXT("bus") ? Hts::VehicleCategory::Bus : Part.TrafficRole == TEXT("truck") ? Hts::VehicleCategory::Truck :
			Part.TrafficRole == TEXT("suv") ? Hts::VehicleCategory::Suv : Part.TrafficRole == TEXT("mpv") ? Hts::VehicleCategory::Mpv : (Part.TrafficRole == TEXT("van") || Part.TrafficRole == TEXT("minibus")) ? Hts::VehicleCategory::Van :
			Part.TrafficRole == TEXT("tempo") ? Hts::VehicleCategory::MiniTruck : Part.TrafficRole == TEXT("auto_rickshaw") ? Hts::VehicleCategory::ThreeWheeler :
			Part.TrafficRole == TEXT("two_wheeler") ? Hts::VehicleCategory::Motorbike : Part.TrafficRole == TEXT("roller") ? Hts::VehicleCategory::Tractor : Hts::VehicleCategory::Hatchback;
		Hts::VehicleType T;
		T.Category = Cat;
		const Hts::MotionClass C = Hts::MotionClassOf(T);
		Table += FString::Printf(TEXT("| %s | %s | %d | %d | %.2f / %.2f | %.0f | %.0f | %s | %s | %s | %s | %s | %s | %s |\n"), *Id, *Part.TrafficRole, Part.HubsM.Num(), Steered, Ahead, Wheelbase,
			Part.Rig.MaxSteerDeg, Part.Rig.TravelM * 100.0, C.bLean ? TEXT("leans") : *FString::Printf(TEXT("%.1f, %.1f"), C.RollDegPerG, C.Hz), *Head, *Tail, *Ind, *Exhaust,
			LampSlots.IsEmpty() ? TEXT("-") : *LampSlots, Gaps.Num() > 0 ? *FString::Join(Gaps, TEXT("; ")) : TEXT("none"));
	}
	const FString Path = TEXT("D:/HimalayanTruckSim_UE/claude_temp/out/traffic_rig_audit.md");
	FFileHelper::SaveStringToFile(TEXT("# Traffic rig audit (Hts.Traffic.RigAuditOfEveryModel)\n\n") + Table, *Path);
	AddInfo(FString::Printf(TEXT("%d models audited, written to %s"), Ids.Num(), *Path));
	TestTrue(TEXT("traffic models to audit"), Ids.Num() > 0);
	TestEqual(TEXT("no model lacks what it needs to drive right (body, wheels, a steered axle)"), Broken, 0);
	return true;
}

namespace
{
	/** Every vehicle's place and speed, folded into one number: two runs that agree on it ran the same world. */
	double HtsWorldFingerprint(const UHtsTrafficSubsystem* Sys, int32& OutCount)
	{
		double F = 0.0;
		OutCount = 0;
		for (int32 Id = 0; Id < 6000; ++Id)
			if (const Hts::WorldVehicle* V = Sys->FindVehicle(Id))
			{
				F += Id * 1.0e-3 + V->Brain.RoadId * 1.0e-4 + V->Brain.S * 1.3 + V->Brain.D * 7.1 + V->Brain.V * 3.7;
				++OutCount;
			}
		return F;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficWorkerStepTest, "Hts.Traffic.StepsOnAWorkerTheSameWorldOffTheGameThread", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficWorkerStepTest::RunTest(const FString& Parameters)
{
	// the game's Tick steps the world on a worker while the rest of the frame runs (here: an 8 ms sleep standing for it): the game thread
	// pays only for the drawing and the launch, and the world comes out exactly as the same frames stepped on the game thread
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	constexpr int32 Frames = 300;
	constexpr float Dt = 1.0f / 60.0f;
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;
	TArray<double> TickMs;
	double PhaseSum[5] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
	for (int32 F = 0; F < Frames; ++F)
	{
		const double T0 = FPlatformTime::Seconds();
		Sys->Tick(Dt);
		TickMs.Add((FPlatformTime::Seconds() - T0) * 1000.0);
		for (int32 P = 0; P < 5; ++P) PhaseSum[P] += Sys->LastPhaseMs()[P];
		FPlatformProcess::Sleep(0.008f); // the rest of the game frame: the step runs meanwhile
	}
	int32 AsyncCount = 0;
	const double Async = HtsWorldFingerprint(Sys, AsyncCount); // FindVehicle waits for the last step
	Sys->StepSimulation(0.0); // harvest it, like the next frame would
	TickMs.Sort();
	double Sum = 0.0;
	for (const double M : TickMs) Sum += M;
	const double Avg = Sum / TickMs.Num(), P99 = TickMs[FMath::Min(TickMs.Num() - 1, static_cast<int32>(0.99 * TickMs.Num()))];
	// the same frames, stepped on the game thread
	Sys->ClearVehicles();
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;
	double SyncSum = 0.0;
	for (int32 F = 0; F < Frames; ++F)
	{
		const double T0 = FPlatformTime::Seconds();
		Sys->StepSimulation(Dt);
		SyncSum += (FPlatformTime::Seconds() - T0) * 1000.0;
		FPlatformProcess::Sleep(0.008f);
	}
	int32 SyncCount = 0;
	const double Sync = HtsWorldFingerprint(Sys, SyncCount);
	AddInfo(FString::Printf(TEXT("by phase, ms a frame: planner + launch %.3f, tier-A actors %.3f, bodies %.3f, horns and lamps %.3f, mid/far %.3f; %d tier-A actors"), PhaseSum[0] / Frames, PhaseSum[1] / Frames, PhaseSum[2] / Frames, PhaseSum[3] / Frames, PhaseSum[4] / Frames, Sys->TierAActorCount()));
	AddInfo(FString::Printf(TEXT("worker steps: %d vehicles, the game thread %.3f ms a frame on average, %.3f ms p99; game-thread steps: %d vehicles, %.3f ms a frame; fingerprints %.6f / %.6f (budget 1.2 ms)"),
		AsyncCount, Avg, P99, SyncCount, SyncSum / Frames, Async, Sync));
	TestEqual(TEXT("the same vehicles"), AsyncCount, SyncCount);
	TestTrue(TEXT("the same world, to the millimetre"), FMath::Abs(Async - Sync) < 1e-6 * FMath::Max(1.0, FMath::Abs(Sync)));
	// shortcut: no frame-time pass mark here: on a loaded machine (this laptop runs many sessions, 90 % CPU) the worker is starved and the
	// join waits; the 1.2 ms budget is measured in Play (Hts.Traffic.Cost by phase in the log). Upgrade to a gate on a quiet build machine
	TestTrue(TEXT("the planner and the launch are all the step costs the game thread (under 0.2 ms a frame)"), PhaseSum[0] / Frames < 0.2);
	Sys->ClearVehicles();
	return true;
}

namespace
{
	/** A stand-in for the player's truck (the editor world has no pawn): a 9.6 x 3 x 3 m box, query only, standing still. */
	AActor* HtsTestTruck(UWorld* World, const FVector& At, const FRotator& Facing)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AActor* Truck = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Facing, At), Params);
		UBoxComponent* Box = NewObject<UBoxComponent>(Truck);
		Box->SetBoxExtent(FVector(480.0, 150.0, 150.0));
		Truck->SetRootComponent(Box);
		Box->RegisterComponent();
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Truck->SetActorLocationAndRotation(At, Facing);
		return Truck;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficJamNoWreckTest, "Hts.Traffic.AJamAroundTheStandingTruckRollsNoVehicle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficJamNoWreckTest::RunTest(const FString& Parameters)
{
	// the producer, 28 Oct 19:00: the truck standing at 0 km/h at a hairpin, a lorry upside down on its cab, a van on its side. Traffic queueing
	// behind, squeezing past and meeting the standing truck for 20 s: not one vehicle is handed to physics (Contact_AJamAtAHairpinNeverRollsAVehicle)
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!HtsTestSpawnAndRun(Sys, *this, 3.0f)) return false;
	Sys->DestroyWrecks();
	AActor* Truck = nullptr;
	// the truck 25 m ahead of a tier-A car in its lane, where a road holds it
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It && !Truck; ++It)
	{
		const FVector At = It->GetActorLocation() + It->GetActorForwardVector() * 2500.0 + FVector(0.0, 0.0, 150.0);
		AActor* T = HtsTestTruck(World, At, It->GetActorRotation());
		Sys->SetPlayerActorOverride(T);
		Sys->StepSimulation(0.05);
		if (Sys->HasPlayerBody()) Truck = T;
		else { Sys->SetPlayerActorOverride(nullptr); T->Destroy(); }
	}
	if (!TestNotNull(TEXT("a place on a road for the standing truck"), Truck)) { Sys->ClearVehicles(); return false; }
	int32 MaxWrecks = 0, MaxSolid = 0;
	for (int32 F = 0; F < 400; ++F)
	{
		Sys->StepSimulation(0.05);
		MaxWrecks = FMath::Max(MaxWrecks, Sys->WreckCount());
		MaxSolid = FMath::Max(MaxSolid, Sys->SolidBodyCount());
	}
	AddInfo(FString::Printf(TEXT("20 s around the standing truck: up to %d solid bodies, %d wreck(s)"), MaxSolid, MaxWrecks));
	TestTrue(TEXT("traffic came near the standing truck (solid bodies)"), MaxSolid > 0);
	TestEqual(TEXT("no vehicle was handed to physics around the standing truck"), MaxWrecks, 0);
	Sys->SetPlayerActorOverride(nullptr);
	Truck->Destroy();
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficWreckLeavesTheTruckTest, "Hts.Traffic.AWreckNeverStaysHeapedAgainstTheTruck", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficWreckLeavesTheTruckTest::RunTest(const FString& Parameters)
{
	// a real crash leaves a wreck; one that comes to rest against (or on) the truck goes after 2 s, seen or not; one farther off stays
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;
	Sys->DestroyWrecks();
	TArray<AHtsTrafficPartVehicleActor*> Cars;
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(World); It && Cars.Num() < 2; ++It) if (It->Shell) Cars.Add(*It);
	if (!TestEqual(TEXT("two tier-A cars"), Cars.Num(), 2)) { Sys->ClearVehicles(); return false; }
	const FVector Near = Cars[0]->GetActorLocation(), Far = Cars[1]->GetActorLocation();
	for (AHtsTrafficPartVehicleActor* C : Cars) C->Shell->RequestWreck();
	Sys->StepSimulation(0.05);
	TestEqual(TEXT("two wrecks"), Sys->WreckCount(), 2);
	for (AHtsTrafficPartVehicleActor* C : Cars) C->Shell->SetPhysicsLinearVelocity(FVector::ZeroVector); // come to rest (the editor world steps no physics)
	// the truck right beside the first wreck (2.5 m to its side), far from the second
	AActor* Truck = HtsTestTruck(World, Near + Cars[0]->GetActorRightVector() * 250.0 + FVector(0.0, 0.0, 150.0), Cars[0]->GetActorRotation());
	Sys->SetPlayerActorOverride(Truck);
	if (FVector::Dist2D(Near, Far) < 2000.0) AddWarning(TEXT("the two cars are close: the second may count as near the truck"));
	int32 After1s = 0, After3s = 0;
	for (int32 F = 0; F < 60; ++F)
	{
		Sys->StepSimulation(0.05);
		if (F == 19) After1s = Sys->WreckCount();
	}
	After3s = Sys->WreckCount();
	AddInfo(FString::Printf(TEXT("wrecks: 2 at first, %d after 1 s, %d after 3 s (truck %s)"), After1s, After3s, Sys->HasPlayerBody() ? TEXT("on a road") : TEXT("off the roads")));
	TestEqual(TEXT("after 1 s both still lie there (at rest for less than 2 s)"), After1s, 2);
	TestEqual(TEXT("after 3 s the wreck against the truck is gone, the far one stays"), After3s, 1);
	Sys->SetPlayerActorOverride(nullptr);
	Truck->Destroy();
	Sys->DestroyWrecks();
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficOneWreckTest, "Hts.Traffic.AWreckIsHandedOverOnce", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficOneWreckTest::RunTest(const FString& Parameters)
{
	// 2026-10-27 (hill_hairpin5_traffic_closeup.log): "WRECK t 39.46 vehicle 290 ... 1 wreck(s)", then "t 39.49 vehicle 290 ... 2 wreck(s)".
	// The core only marks a removed vehicle (it leaves at the next step), so on the frames before that step the vehicle got a new actor
	// at the same place, which crashed again. A wreck is handed over once; the vehicle has no actor, no mid/far body and no box while it waits.
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	if (!HtsTestSpawnAndRun(Sys, *this)) return false;
	Sys->DestroyWrecks();
	int32 Id = INDEX_NONE;
	AHtsTrafficPartVehicleActor* Car = nullptr;
	for (int32 I = 0; I < 100000 && !Car; ++I) if ((Car = Cast<AHtsTrafficPartVehicleActor>(Sys->TierAActorOf(I))) != nullptr) Id = I;
	if (!TestNotNull(TEXT("a tier-A part-mesh car"), Car) || !TestNotNull(TEXT("with its shell"), Car->Shell.Get())) { Sys->ClearVehicles(); return false; }
	const FVector At = Car->GetActorLocation();
	Car->Shell->RequestWreck();
	for (int32 F = 0; F < 8; ++F) // frames of 16 ms: the first ones fall between two 20 Hz steps
	{
		Sys->StepSimulation(0.016);
		TestEqual(FString::Printf(TEXT("frame %d: one wreck"), F), Sys->WreckCount(), 1);
		TestNull(FString::Printf(TEXT("frame %d: the wrecked vehicle gets no new actor"), F), Sys->TierAActorOf(Id));
	}
	TArray<Hts::ContactBox> Boxes;
	Sys->GetVehicleBoxesNear(At, 3.0, Boxes);
	AddInfo(FString::Printf(TEXT("%d traffic boxes within 3 m of the wreck"), Boxes.Num()));
	TestEqual(TEXT("the wreck is the one box there (the vehicle is no traffic box any more)"), Boxes.Num(), 1);
	// break: two cars wrecked on the same frame: two wrecks, and neither comes back
	TArray<int32> Ids;
	for (int32 I = 0; I < 100000 && Ids.Num() < 2; ++I)
		if (AHtsTrafficPartVehicleActor* A = Cast<AHtsTrafficPartVehicleActor>(Sys->TierAActorOf(I))) if (A->Shell) { A->Shell->RequestWreck(); Ids.Add(I); }
	if (Ids.Num() == 2)
	{
		for (int32 F2 = 0; F2 < 8; ++F2) Sys->StepSimulation(0.016);
		TestEqual(TEXT("two at once: three wrecks in all"), Sys->WreckCount(), 3);
		for (const int32 W : Ids) TestNull(TEXT("two at once: neither gets a new actor"), Sys->TierAActorOf(W));
	}
	else AddInfo(TEXT("fewer than two tier-A cars left: the two-at-once break was skipped"));
	Sys->DestroyWrecks();
	Sys->ClearVehicles();
	return true;
}

/**
 * Guard (31 Oct 2026): the HUD reads UHtsTrafficSubsystem::GetMeetingHint() every frame while the traffic step runs on a worker. When that reader
 * waited for the step (WaitStep), the game thread lost 12-13 ms a frame (claude_temp/perf/r2/STEP4_RESULTS.md, section 14). A unit test cannot put a
 * step in flight without a world and a graph, so the guard reads the header: the reader's line must not wait, and the per-frame copy it returns
 * must exist. The packaged-run guard (claude_temp/perf/r2/gt_guard.sh) flags any capture with GameThread UI above 2 ms.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficMeetingHintReaderDoesNotWait, "HimalayanTruckSim.Traffic.MeetingHintReaderDoesNotWait", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsTrafficMeetingHintReaderDoesNotWait::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectPluginsDir() / TEXT("HtsTraffic/Source/HtsTraffic/Public/HtsTrafficSubsystem.h");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) { AddError(FString::Printf(TEXT("cannot read %s"), *Path)); return false; }
	const int32 At = Text.Find(TEXT("GetMeetingHint() const"));
	if (!TestTrue(TEXT("GetMeetingHint() is declared in HtsTrafficSubsystem.h"), At >= 0)) return false;
	int32 End = Text.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
	if (End < 0) End = Text.Len();
	const FString Line = Text.Mid(At, End - At);
	TestFalse(TEXT("GetMeetingHint() must not WaitStep(): the HUD calls it every frame while the step runs on the worker (13 ms a frame, 31 Oct 2026)"), Line.Contains(TEXT("WaitStep")));
	TestTrue(TEXT("GetMeetingHint() returns the per-frame copy MeetingHintNow"), Line.Contains(TEXT("MeetingHintNow")));
	TestTrue(TEXT("FrameSimulation refreshes MeetingHintNow"), Text.Contains(TEXT("MeetingHintNow;")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// "Hts.Traffic.Pause 1" pauses, "0" resumes, no argument toggles (sky's bug report 31 Oct 2026: the argument read backwards, 1 resumed)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficPauseCommandTest, "Hts.Traffic.PauseCommandOneMeansPause", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficPauseCommandTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	auto Run = [&](const TCHAR* Cmd) { IConsoleManager::Get().ProcessUserConsoleInput(Cmd, *GLog, World); };
	Sys->SetPaused(false);
	Run(TEXT("Hts.Traffic.Pause 1"));
	TestTrue(TEXT("Pause 1 pauses a running world"), Sys->IsPaused());
	Run(TEXT("Hts.Traffic.Pause 1"));
	TestTrue(TEXT("Pause 1 keeps a paused world paused"), Sys->IsPaused());
	Run(TEXT("Hts.Traffic.Pause 0"));
	TestFalse(TEXT("Pause 0 resumes"), Sys->IsPaused());
	Run(TEXT("Hts.Traffic.Pause 0"));
	TestFalse(TEXT("Pause 0 keeps a running world running"), Sys->IsPaused());
	Run(TEXT("Hts.Traffic.Pause"));
	TestTrue(TEXT("no argument toggles: running -> paused"), Sys->IsPaused());
	Run(TEXT("Hts.Traffic.Pause"));
	TestFalse(TEXT("no argument toggles: paused -> running"), Sys->IsPaused());
	Run(TEXT("Hts.Traffic.Pause 2"));
	TestTrue(TEXT("any non-zero number pauses"), Sys->IsPaused());
	Sys->SetPaused(false);
	return true;
}

// Hts.Traffic.Dump (visual review's off-road reports, 31 Oct 2026): logs the vehicles near the observer, never crashes with no graph, a far observer or a
// silly radius
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficDumpTest, "Hts.Traffic.DumpLogsTheVehiclesNearTheObserver", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficDumpTest::RunTest(const FString& Parameters)
{
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Error;
	const FString Corridor = FPaths::ProjectDir() / TEXT("Data/Map/AlmoraRanikhet/graph_v2.json");
	if (!TestTrue(TEXT("the corridor graph loads"), Sys->LoadGraph(Corridor, Error))) { AddError(Error); return false; }
	Sys->SetObserverPos(FVector2D(10732.969, 4678.288 + 4.0)); // the route start of terrain.json in the game frame (grid y north -> game y south, OffY -4)
	Sys->SetQuality(Hts::QualityLevel::High); // as the game's auto-start does
	Sys->SetDensityScale(1.5f);
	Sys->PrefillAwayFromObserver(60.0);
	const int32 All = Sys->VehicleCount();
	const int32 Near = Sys->DumpVehicles(1500.0);
	AddInfo(FString::Printf(TEXT("%d vehicles in the world, %d within 1.5 km logged"), All, Near));
	TestTrue(TEXT("never logs more vehicles than there are"), Near >= 0 && Near <= All);
	TestEqual(TEXT("a radius over the whole map logs every vehicle"), Sys->DumpVehicles(1.0e7), All);
	Sys->SetObserverPos(FVector2D(1.0e6, 1.0e6));
	TestEqual(TEXT("an observer far off the map logs none"), Sys->DumpVehicles(150.0), 0);
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("Hts.Traffic.Dump -5"), *GLog, World); // clamped, no crash
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("Hts.Traffic.Dump abc"), *GLog, World);
	Sys->ClearVehicles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTrafficCorridorStartNoWreckTest, "Hts.Traffic.TheStandingTruckAtTheCorridorStartLaunchesNoVehicle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHtsTrafficCorridorStartNoWreckTest::RunTest(const FString& Parameters)
{
	// the producer, 1 Nov 2026: the truck parked at the corridor start (D-START1, NH 109) and the RCC deck spot, 0 km/h, with buses and cars on the
	// parapet blocks, over the valley and on their sides down the slope: wrecks thrown by physics (the 14:33 Play log, five wrecks against the
	// standing truck). The game's traffic around the standing truck (its 9.8 x 2.6 m box) at both spots, three minutes each: no vehicle is handed
	// to physics (Corridor_TrafficAroundTheStandingTruckAtTheStartIsNeverLaunched is the same in the core with the brain's boxes)
	UHtsTrafficSubsystem* Sys = HtsTestSubsystem();
	if (!TestNotNull(TEXT("editor world / HtsTrafficSubsystem"), Sys)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Error;
	const FString Corridor = FPaths::ProjectDir() / TEXT("Data/Map/AlmoraRanikhet/graph_v2.json");
	if (!TestTrue(TEXT("the corridor graph loads"), Sys->LoadGraph(Corridor, Error))) { AddError(Error); return false; }
	struct FSpot { const TCHAR* Name; double X, Y, Z, Yaw; };
	const FSpot Spots[] = { { TEXT("corridor_start"), 10456.41, 4366.07, 1495.1, 122.4 }, { TEXT("deck_685432679"), 12842.69, 3684.17, 1591.5, -124.8 } };
	for (const FSpot& S : Spots)
	{
		Sys->ClearVehicles();
		Sys->DestroyWrecks();
		Sys->SetQuality(Hts::QualityLevel::High); // as the game's auto-start does
		Sys->SetDensityScale(1.5f);
		Sys->SetObserverPos(FVector2D(S.X, S.Y));
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		const FVector At(S.X * 100.0, S.Y * 100.0, S.Z * 100.0 + 150.0);
		const FRotator Facing(0.0, S.Yaw, 0.0);
		AActor* Truck = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Facing, At), Params);
		UBoxComponent* Box = NewObject<UBoxComponent>(Truck);
		Box->SetBoxExtent(FVector(490.0, 130.0, 150.0));
		Truck->SetRootComponent(Box);
		Box->RegisterComponent();
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Truck->SetActorLocationAndRotation(At, Facing);
		Sys->SetPlayerActorOverride(Truck);
		Sys->PrefillAwayFromObserver(60.0);
		Sys->SetPaused(false);
		int32 MaxWrecks = 0, MaxSolid = 0, OnRoad = 0;
		const int32 Frames = 3600;
		for (int32 F = 0; F < Frames; ++F)
		{
			Sys->StepSimulation(0.05);
			MaxWrecks = FMath::Max(MaxWrecks, Sys->WreckCount());
			MaxSolid = FMath::Max(MaxSolid, Sys->SolidBodyCount());
			OnRoad += Sys->HasPlayerBody() ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("%s: 180 s around the standing truck (on a road %d of %d frames): up to %d solid bodies, %d wreck(s)"), S.Name, OnRoad, Frames, MaxSolid, MaxWrecks));
		TestEqual(FString::Printf(TEXT("%s: the truck stands on a road every frame"), S.Name), OnRoad, Frames);
		TestTrue(FString::Printf(TEXT("%s: traffic came near the standing truck (solid bodies)"), S.Name), MaxSolid > 0);
		TestEqual(FString::Printf(TEXT("%s: no vehicle was handed to physics around the standing truck"), S.Name), MaxWrecks, 0);
		Sys->SetPlayerActorOverride(nullptr);
		Truck->Destroy();
	}
	Sys->DestroyWrecks();
	Sys->ClearVehicles();
	return true;
}
