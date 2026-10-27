// Automation tests of the toll system that need the engine (the plain-C++ core is tested by Tests/TollCore without it):
//   Hts.Toll.Data       the real data files load into a game world: the 8 plazas of the stage, none left out, the fee table of Data/Toll.
//   Hts.Toll.Economy    a truck stops at a booth of a real plaza and the real economy subsystem pays: the ledger has the toll with its reason, the balance is lower by the fee, the career file keeps it; too little money is a denial and the balance
//                       does not move; paying with exactly the fee leaves zero.
//   Hts.Toll.Arms       the boom arms the subsystem spawns: one per lane, lying across the lane when closed, standing up when open (skips with a message when the arm mesh is not imported in this project).
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "Misc/AutomationTest.h"
#include "Toll/HtsTollBarrierActor.h"
#include "Toll/HtsTollSubsystem.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	/** A game world with a game instance (the economy lives there) and the toll subsystem, like the weather tests make theirs. */
	struct FTollWorld
	{
		UWorld* World = nullptr;
		UGameInstance* Instance = nullptr;

		FTollWorld()
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
			World->SetGameMode(FURL());
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FTollWorld()
		{
			if (!World) return;
			for (TActorIterator<AActor> It(World); It; ++It) It->RouteEndPlay(EEndPlayReason::Quit);
			if (Instance) Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			if (Instance) Instance->RemoveFromRoot();
		}
		UHtsTollSubsystem* Toll() const { return UHtsTollSubsystem::Get(World); }
		UHtsEconomySubsystem* Economy() const { return UHtsEconomySubsystem::Get(World); }
	};

	/** A lane point (s along the lane's driving direction, v from the lane centre) in game metres: the inverse of the plaza frame. */
	void LaneToWorld(const HtsToll::Plaza& P, int32 Lane, double S, double VOff, double& Wx, double& Wy)
	{
		const HtsToll::Lane& L = P.Lanes[static_cast<size_t>(Lane)];
		const double U = L.Dir * S, V = L.CentreV + VOff, Yu = -V;
		const double R = P.PsiDeg * UE_DOUBLE_PI / 180.0, C = FMath::Cos(R), Sn = FMath::Sin(R);
		Wx = P.X + U * C - Yu * Sn;
		Wy = P.Y + U * Sn + Yu * C;
	}

	HtsToll::Vehicle Truck(const HtsToll::Plaza& P, int32 Lane, double FrontS, double Speed, double Length = 9.6)
	{
		HtsToll::Vehicle V;
		V.Id = 1; V.HalfWidth = 1.5; V.SpeedMps = Speed; V.Cls = HtsToll::VehicleClass::Truck3;
		LaneToWorld(P, Lane, FrontS, 0.0, V.Fx, V.Fy);
		LaneToWorld(P, Lane, FrontS - Length, 0.0, V.Rx, V.Ry);
		return V;
	}

	int32 Count(const TArray<HtsToll::Event>& E, HtsToll::Event::Kind K) { int32 N = 0; for (const HtsToll::Event& X : E) if (X.K == K) ++N; return N; }

	const TCHAR* PlazaId = TEXT("T448467387");        // the first plaza of the real map: NH 7, four lanes
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTollDataTest, "Hts.Toll.Data", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsTollDataTest::RunTest(const FString& Parameters)
{
	FTollWorld W;
	UHtsTollSubsystem* Toll = W.Toll();
	if (!TestNotNull(TEXT("the toll subsystem exists in a game world"), Toll)) return false;
	TestTrue(TEXT("the data of the project loaded"), Toll->IsReady());
	TestEqual(TEXT("the 8 plazas of the stage"), Toll->PlazaCount(), 8);
	TestEqual(TEXT("none left out"), Toll->GetSkipped().Num(), 0);
	const HtsToll::Plaza* P = Toll->FindPlaza(PlazaId);
	if (TestNotNull(TEXT("the first plaza"), P))
	{
		TestEqual(TEXT("four lanes"), static_cast<int32>(P->Lanes.size()), 4);
		TestTrue(TEXT("at least 4 m clear"), P->LaneClear >= 4.0);
		TestEqual(TEXT("its car fee"), P->CarRs, 85.0);
	}
	TestTrue(TEXT("a 3-axle truck pays 3.69 times the car fee"), HtsToll::SingleFee(Toll->GetFees(), 85.0, HtsToll::VehicleClass::Truck3) == 315.0);
	TestNull(TEXT("an unknown plaza"), Toll->FindPlaza(TEXT("nowhere")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTollEconomyTest, "Hts.Toll.Economy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsTollEconomyTest::RunTest(const FString& Parameters)
{
	FTollWorld W;
	UHtsTollSubsystem* Toll = W.Toll();
	UHtsEconomySubsystem* Econ = W.Economy();
	if (!TestNotNull(TEXT("toll subsystem"), Toll) || !TestNotNull(TEXT("economy subsystem"), Econ) || !TestTrue(TEXT("toll data"), Toll->IsReady())) return false;
	if (!TestTrue(TEXT("the economy has its data"), Econ->IsReady())) return false;
	Econ->BeginCareer(FName(TEXT("almora")), TEXT("Tester"), 0, 1, false);          // not saved by BeginCareer; the toll payment saves (that is part of the test)
	if (!TestTrue(TEXT("a career"), Econ->HasCareer())) return false;
	const HtsToll::Plaza* P = Toll->FindPlaza(PlazaId);
	if (!TestNotNull(TEXT("plaza"), P)) return false;
	const int32 Lane = 3;
	const double Arm = P->Lanes[Lane].ArmS;
	FHtsCareerWallet Wallet(Econ);

	auto Stand = [&](double Seconds, TArray<HtsToll::Event>& Ev)
	{
		const TArray<HtsToll::Vehicle> Vs{ Truck(*P, Lane, Arm - 0.5, 0.0) };
		for (double T = 0; T < Seconds; T += 1.0 / 30.0) Toll->StepPlaza(PlazaId, 1.0 / 30.0, Vs, &Wallet, 10.0, Ev);
	};

	// 1) a payment: the fee of a 3-axle truck at car fee 85 is 315, taken from the career, written with its reason
	const double Before = Econ->Balance();
	const size_t EntriesBefore = Econ->GetCareer().Money.Entries().size();
	TArray<HtsToll::Event> Ev;
	Stand(2.5, Ev);
	TestEqual(TEXT("one payment"), Count(Ev, HtsToll::Event::Kind::Paid), 1);
	TestEqual(TEXT("the balance is lower by the fee"), Econ->Balance(), Before - 315.0);
	TestEqual(TEXT("one ledger entry more"), Econ->GetCareer().Money.Entries().size(), EntriesBefore + 1);
	if (Econ->GetCareer().Money.Entries().size() > EntriesBefore)
	{
		const HtsJobs::Tx& Tx = Econ->GetCareer().Money.Entries().back();
		TestTrue(TEXT("kind toll, the amount, the plaza as the reason"), Tx.Kind == HtsJobs::TxKind::Toll && Tx.Amount == -315.0 && Tx.Memo.find("Sal Valley") != std::string::npos);
	}
	for (const HtsToll::Event& E : Ev) if (E.K == HtsToll::Event::Kind::Paid) TestEqual(TEXT("the receipt names the balance after"), E.Balance, Before - 315.0);

	// 2) the career file keeps it
	const double Kept = Econ->Balance();
	TestTrue(TEXT("the career loads again from its file"), Econ->LoadCareer());
	TestEqual(TEXT("the same balance after a save and a load"), Econ->Balance(), Kept);
	if (!Econ->GetCareer().Money.Entries().empty()) TestTrue(TEXT("the toll is in the loaded ledger"), Econ->GetCareer().Money.Entries().back().Kind == HtsJobs::TxKind::Toll);

	// 3) too little money: a denial, the balance does not move, no ledger entry
	W.Toll()->StepPlaza(PlazaId, 1.0 / 30.0, TArray<HtsToll::Vehicle>{ Truck(*P, Lane, -80.0, 5.0) }, &Wallet, 20.0, Ev);       // the truck drives away: the lane is idle again
	W.Toll()->StepPlaza(PlazaId, 8.0, TArray<HtsToll::Vehicle>(), &Wallet, 20.0, Ev);
	const double Spare = Econ->Balance() - 100.0;
	TestTrue(TEXT("money is spent elsewhere first"), Econ->PayToll(Spare, "test: spent elsewhere"));
	const size_t Entries2 = Econ->GetCareer().Money.Entries().size();
	TArray<HtsToll::Event> Ev2;
	Stand(3.0, Ev2);
	TestEqual(TEXT("a denial, once"), Count(Ev2, HtsToll::Event::Kind::Denied), 1);
	TestEqual(TEXT("no payment"), Count(Ev2, HtsToll::Event::Kind::Paid), 0);
	TestEqual(TEXT("the balance did not move"), Econ->Balance(), 100.0);
	TestEqual(TEXT("no ledger entry"), Econ->GetCareer().Money.Entries().size(), Entries2);

	// 4) an economy refuses what the balance cannot pay, and nonsense
	TestFalse(TEXT("PayToll above the balance"), Econ->PayToll(100.01, "x"));
	TestFalse(TEXT("PayToll of nothing"), Econ->PayToll(0.0, "x"));
	TestFalse(TEXT("PayToll of a negative amount"), Econ->PayToll(-5.0, "x"));
	TestFalse(TEXT("PayToll of NaN"), Econ->PayToll(NAN, "x"));
	TestEqual(TEXT("still 100"), Econ->Balance(), 100.0);
	TestTrue(TEXT("exactly the balance is paid"), Econ->PayToll(100.0, "x"));
	TestEqual(TEXT("zero left, never below"), Econ->Balance(), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsTollArmsTest, "Hts.Toll.Arms", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsTollArmsTest::RunTest(const FString& Parameters)
{
	if (!StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/HimalayanTruckSim/Roads/Toll/SM_HTS_Toll_Boom_Arm_L4p4.SM_HTS_Toll_Boom_Arm_L4p4")))
	{
		AddInfo(TEXT("the boom arm mesh is not imported in this project: skipped (import the toll kit, Docs/TOLL_AND_STATION.md)"));
		return true;
	}
	FTollWorld W;
	UHtsTollSubsystem* Toll = W.Toll();
	if (!TestNotNull(TEXT("toll subsystem"), Toll)) return false;
	const HtsToll::Plaza* P = Toll->FindPlaza(PlazaId);
	if (!TestNotNull(TEXT("plaza"), P)) return false;
	TArray<HtsToll::Event> Ev;
	Toll->StepPlaza(PlazaId, 0.1, TArray<HtsToll::Vehicle>(), nullptr, 10.0, Ev);       // activates the plaza: its arms are spawned
	for (int32 Lane = 0; Lane < static_cast<int32>(P->Lanes.size()); ++Lane)
	{
		AHtsTollBarrierActor* Arm = Toll->ArmActor(PlazaId, Lane);
		if (!TestNotNull(*FString::Printf(TEXT("an arm for lane %d"), Lane), Arm)) continue;
		const HtsToll::Barrier& B = P->Barriers[static_cast<size_t>(P->Lanes[static_cast<size_t>(Lane)].BarrierIndex)];
		TestTrue(*FString::Printf(TEXT("lane %d: the arm stands at its hinge"), Lane), FVector::Dist(Arm->GetActorLocation(), FVector(B.X * 100.0, B.Y * 100.0, B.Z * 100.0)) < 1.0);
		Arm->SetArmDeg(0.f);
		const double Closed = Arm->ArmTopZM();
		Arm->SetArmDeg(85.f);
		const double Open = Arm->ArmTopZM();
		TestTrue(*FString::Printf(TEXT("lane %d: closed, the arm lies across the lane (top at %.2f m, hinge %.2f m)"), Lane, Closed, B.Z), Closed < B.Z + 0.35);
		TestTrue(*FString::Printf(TEXT("lane %d: open, the arm stands up (top at %.2f m, hinge %.2f m)"), Lane, Open, B.Z), Open > B.Z + 3.5);
		TestTrue(*FString::Printf(TEXT("lane %d: the arm is solid"), Lane), Arm->GetArm()->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Arm->GetArm()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block);
	}
	return true;
}

#endif
