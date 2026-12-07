// UHtsEconomySubsystem: the working life of the career in the running game (Docs/UI_SYSTEM.md, section economy). It owns the plain-C++ models of Jobs/Core (the data tables, the career with its ledger, the job board, the tank) and the engine side of them:
// the career file, the board of the place the truck stands in, the fuel the truck burns by driving (from the distance and climb it really covers), the arrival at the destination, the stop at a pump, and the money, reputation and licence that the world map's unlock rules read.
// The screens (UI/SHtsJobScreens.h) read it and ask it to do things; it tells the front end what happened through OnEvent and never touches a widget.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Jobs/Core/HtsJobsCareer.h"
#include "Jobs/Core/HtsJobsData.h"
#include "Jobs/Core/HtsJobsFuel.h"
#include "Jobs/Core/HtsJobsTrip.h"
#include "HtsEconomySubsystem.generated.h"

enum class EHtsEconomyEvent : uint8
{
	Arrived,      // the truck reached the destination of the job, standing
	FuelStop,     // the truck stands at a pump
	LowFuel,      // the tank went under a fifth
	OutOfFuel,    // the tank is empty
	Late,         // the deadline of the job passed
};

DECLARE_MULTICAST_DELEGATE_OneParam(FHtsEconomyEvent, EHtsEconomyEvent);

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsEconomySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	/** For automation tests: the data only, no ticker. */
	void InitializeForTesting();

	static UHtsEconomySubsystem* Get(const UObject* WorldContext);

	bool IsReady() const { return bReady; }
	const FString& GetLoadProblem() const { return LoadProblem; }
	const HtsJobs::JobData& Data() const { return Jobs; }

	// ---------------------------------------------------------------- the career
	bool HasCareer() const { return bCareer; }
	const HtsJobs::CareerState& GetCareer() const { return Career; }
	/** A new career that starts in the place of a start area of the world map: the preset index is 0 relaxed, 1 normal, 2 hard; the company index 0 .. 2 is stored as its text key. False without a place for the area. */
	bool BeginCareer(FName AreaId, const FString& Driver, int32 CompanyIndex, int32 EconomyIndex, bool bSave = true);
	/** The career file (Saved/Hts/career.json); false when there is none or it is unusable (the damaged copy is kept). */
	bool LoadCareer();
	/** Writes the career atomically and tells the world map's stats about it. */
	void SaveCareer();
	int32 Licence() const;
	const HtsJobs::Preset& GetPreset() const;
	double Balance() const { return Career.Money.Balance(); }

	// ---------------------------------------------------------------- the board and the job
	/** The jobs of the place the truck stands in on this day (made again when the place, the day or the trucks changed). */
	const std::vector<HtsJobs::Job>& GetBoard();
	void RefreshBoard() { bBoardDirty = true; }
	void SelectJob(const std::string& JobId) { SelectedJobId = JobId; }
	const HtsJobs::Job* SelectedJob();
	/** The truck the player picked for the job (an owned one, the first by default). */
	void SelectTruck(const std::string& TruckId);
	const HtsJobs::TruckDef* SelectedTruckDef() const;
	/** The reasons the picked truck cannot take the job (text keys, empty = it can). */
	std::vector<std::string> WhyNot(const HtsJobs::Job& J) const;
	bool HasAcceptedJob() const { return Career.Active.Status == HtsJobs::JobStatus::Accepted || Career.Active.Status == HtsJobs::JobStatus::Driving; }
	bool IsDriving() const { return Career.Active.Status == HtsJobs::JobStatus::Driving; }
	/** The job picked on the board can be taken: the truck fits it and the tank is not empty. */
	bool IsReadyToStart() const;
	bool AcceptSelected();
	void Unaccept();
	/** The truck leaves with the job: the trip meter and the clock start (a job that was already driving when the career was loaded goes on). */
	void StartJob();
	/** The job begins again from the start (the restart of the pause menu): the clock, the damage, the fines and the fuel used are as at the start, the tank is what it was then. */
	void RestartJob();
	/** The load arrived (or the job was given up with bFailed): the money, the reputation and the counters change; returns the statement of the delivery. */
	HtsJobs::Settlement FinishJob(bool bFailed);
	/** The statement of the last finished job, for the delivery screen. */
	const HtsJobs::Settlement& GetLastSettlement() const { return LastSettlement; }
	const HtsJobs::Job& GetLastJob() const { return LastJob; }
	bool WasLastFailed() const { return bLastFailed; }
	/** Reports a fine (kind: speeding, overload, red_light, wrong_side; amount: tonnes for an overload, 1 for the others) and damage 0 .. 1 of the cargo; the traffic and physics sessions call these. */
	void AddFine(const std::string& Kind, double Amount);
	void SetCargoDamage(double Fraction);

	// ---------------------------------------------------------------- the tank and the pump
	double TankLitres() const;
	double TankCapacity() const;
	double TankFraction() const;
	/** How far the fuel goes at the consumption the job promises (the estimate of the job), or 0 without a job. */
	double RangeKm() const;
	/** The place whose pump the player is at: the one the truck stands at in the depot, or the one it stopped at while driving; empty when none. */
	std::string PumpPlaceId() const;
	double PumpPrice() const;
	/** Buys diesel (a negative amount fills the tank): a company job's fuel is paid by the company, anything else by the player. */
	HtsJobs::RefuelResult BuyFuel(double Litres);
	/** Rupees per litre at the pump within 100 m of these game metres (what its price board shows and BuyFuel charges); 0 where there is none. */
	double DieselPriceNear(double X, double Y) const;
	bool CompanyPaysFuel() const { return HasAcceptedJob() && Career.Active.Spec.Kind == HtsJobs::JobKind::Company; }
	/** A toll plaza takes its fee from the career's balance, written to the ledger with the plaza as the reason (kind toll) and saved: false (nothing changes) without a career, for an amount that is not finite or not positive, or when the balance is lower - a toll never takes the career into debt. */
	bool PayToll(double Rs, const std::string& Memo, bool bSave = true);

	// ---------------------------------------------------------------- trucks
	std::vector<std::string> OwnedTrucks() const { return Career.Trucks; }
	HtsJobs::BuyResult BuyTruck(const std::string& TruckId);

	/** Moves the truck to the road point of the career's place when it is far from it (after a job given up on the road). */
	void ReturnTruckToPlace();
	/** The distance in game metres to the destination of the running job, or a negative number without one. */
	double DistanceToDestinationM() const;
	/** Real metres per game metre on the level of the running job: 1 on a 1:1 level, else the old map's 19. */
	double MapScale() const;
	/** Minutes left (negative: late) of the running job. */
	double MinutesLeft() const;

	FHtsEconomyEvent OnEvent;
	FSimpleMulticastDelegate OnChanged;

private:
	bool TickFrame(float Dt);
	void LoadData();
	void ApplyStartTank();
	void SyncStats();
	bool ReadFile(const TCHAR* Relative, std::string& OutText) const;
	class AHtsTruckPawn* GetTruck() const;

	HtsJobs::JobData Jobs;
	HtsJobs::CareerState Career;
	bool bReady = false;
	bool bCareer = false;
	FString LoadProblem;
	std::vector<HtsJobs::Job> Board;
	bool bBoardDirty = true;
	std::string BoardPlace;
	int32 BoardDay = -1;
	std::string SelectedJobId;
	std::string SelectedTruckId;
	HtsJobs::Settlement LastSettlement;
	HtsJobs::Job LastJob;
	bool bLastFailed = false;

	HtsJobs::TripMeter Trip;
	TWeakObjectPtr<AHtsTruckPawn> LoadedTruck;
	double TankAtStart = -1.0;      // the litres in the tank when the job started
	FTSTicker::FDelegateHandle TickHandle;
	std::string StoppedAtPump;      // the pump place the truck is standing at (while driving)
	double StandStill = 0.0;        // seconds the truck has stood still
	bool bPumpOffered = false;      // the stop at this pump was reported; reset when the truck has left it
	bool bLateReported = false;
	bool bLowReported = false;
	bool bEmptyReported = false;
};
