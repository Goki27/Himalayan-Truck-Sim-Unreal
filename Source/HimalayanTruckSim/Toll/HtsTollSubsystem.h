// UHtsTollSubsystem: the toll plazas of the running world (Docs/TOLL_SYSTEM.md). It reads the plazas the placement stage found (Data/Regions/<region>/infra_manifest.json) and their rates (Data/Toll), keeps a plain-C++ controller
// (Toll/Core) for every plaza the player truck is near, spawns the boom arms of those plazas, and every tick tells the controller where the truck is. What the controller decides becomes the arm angle, the fee from the career's
// ledger (UHtsEconomySubsystem::PayToll), a message of the front end and an event for the audio. Nothing here needs the editor at run time; AI traffic is not part of it (their bodies have no collision with the arm, they pass free).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Toll/Core/HtsTollController.h"
#include "Toll/Core/HtsTollFees.h"
#include "Toll/Core/HtsTollPlaza.h"
#include "HtsTollSubsystem.generated.h"

class AHtsTollBarrierActor;
class AHtsTruckPawn;

DECLARE_MULTICAST_DELEGATE_OneParam(FHtsTollEvent, const HtsToll::Event&);

/** The career's ledger as the plaza's wallet (UHtsEconomySubsystem::PayToll). */
class HIMALAYANTRUCKSIM_API FHtsCareerWallet : public HtsToll::Wallet
{
public:
	explicit FHtsCareerWallet(class UHtsEconomySubsystem* InEconomy, bool bInSave = true) : Economy(InEconomy), bSave(bInSave) {}
	bool HasAccount() const override;
	double Balance() const override;
	bool Pay(double Rs, const std::string& Memo) override;
private:
	class UHtsEconomySubsystem* Economy;
	bool bSave;                            // false in a proof run: its test career must never overwrite the player's career file
};

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsTollSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bReady; }
	virtual TStatId GetStatId() const override;

	static UHtsTollSubsystem* Get(const UObject* WorldContext);

	/** Reads the three data files (absolute paths); false with the reason when one of them is unusable. Plazas that the stage's file cannot describe are left out and listed in GetSkipped(). */
	bool LoadData(const FString& ManifestPath, const FString& RatesPath, const FString& FeesPath, FString& OutError);
	bool IsReady() const { return bReady; }
	int32 PlazaCount() const { return Plazas.Num(); }
	const HtsToll::Plaza* FindPlaza(const FString& Id) const;
	const TArray<FString>& GetSkipped() const { return Skipped; }
	const HtsToll::FeeTable& GetFees() const { return Fees; }

	/** One frame of one plaza with the given vehicles and wallet (the tests and tools use this; Tick uses it with the player truck). Spawns the plaza's arms when they are not there. */
	void StepPlaza(const FString& PlazaId, double Dt, const TArray<HtsToll::Vehicle>& Vehicles, HtsToll::Wallet* Wallet, double ClockHours, TArray<HtsToll::Event>& OutEvents);
	AHtsTollBarrierActor* ArmActor(const FString& PlazaId, int32 Lane) const;
	const HtsToll::Controller* ControllerOf(const FString& PlazaId) const;

	/** The audio's hook: every event with its place (barrier motor, receipt beep, denied buzz). */
	FHtsTollEvent OnTollEvent;

	/** The class, the gross weight and the axles of a truck with its trailer; the extents and the speed along its heading. */
	static HtsToll::Vehicle SampleOf(const AHtsTruckPawn& Pawn, HtsToll::VehicleClass& OutClass, double& OutGrossT, int32& OutAxles);
	/** The arms that are down enough to stop a vehicle (the route drive's autopilot brakes for them as a driver does). */
	void ClosedArms(TArray<const AHtsTollBarrierActor*>& Out) const;


private:
	struct FActive
	{
		TUniquePtr<HtsToll::Controller> Controller;
		TArray<TWeakObjectPtr<AHtsTollBarrierActor>> Arms;
	};

	void Sound(int32 Index, const HtsToll::Event& E) const;
	FActive* Activate(int32 Index);
	void Deactivate(int32 Index);
	void Apply(int32 Index, FActive& A, const TArray<HtsToll::Event>& Events);
	void Say(const HtsToll::Plaza& P, const HtsToll::Event& E) const;
	int32 IndexOf(const FString& Id) const;

	TArray<HtsToll::Plaza> Plazas;
	TArray<FString> Skipped;
	HtsToll::FeeTable Fees;
	TMap<int32, FActive> Active;
	bool bReady = false;
	bool bProofRun = false;                // the drive arguments made a test career: nothing is saved
	TSet<int32> Zoned;                     // plazas traffic knows about
	float ZoneClock = 0.f;
	int32 ZoneTries = 0;
};
