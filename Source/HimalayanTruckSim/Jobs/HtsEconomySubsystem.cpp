#include "Jobs/HtsEconomySubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "UI/HtsUiDiskFs.h"
#include "UI/HtsUiStyle.h"
#include "Vehicle/HtsTruckPawn.h"
#include "World/HtsWorldMapSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsEconomy, Log, All);

namespace
{
	constexpr double EcoArrivalRadiusM = 60.0;     // game metres around the road point of the destination
	constexpr double EcoArrivalSpeedMs = 2.2;      // 8 km/h: a truck that rolls through is not delivering
	constexpr double EcoPumpRadiusM = 30.0;
	constexpr double EcoPumpLeaveM = 80.0;
	constexpr double EcoPumpStandSeconds = 1.5;

	const char* const EcoCompanyKeys[3] = { "company.kumaon", "company.deodar", "company.kosi" };
	const char* const EcoPresetIds[3] = { "relaxed", "normal", "hard" };

	FString EcoCareerPath()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Hts"), TEXT("career.json")));
	}

	bool EcoCareerTextIsUsable(const std::string& Text)
	{
		HtsJobs::CareerState Probe;
		std::string Error;
		return HtsJobs::CareerState::FromJson(Text, Probe, Error);
	}
}

UHtsEconomySubsystem* UHtsEconomySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHtsEconomySubsystem>() : nullptr;
}

bool UHtsEconomySubsystem::ReadFile(const TCHAR* Relative, std::string& OutText) const
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), Relative))) return false;
	OutText = HtsUiStyle::ToUtf8(Text);
	return true;
}

void UHtsEconomySubsystem::LoadData()
{
	bReady = false;
	LoadProblem.Reset();
	Jobs = HtsJobs::JobData();
	struct FPart { const TCHAR* File; bool (HtsJobs::JobData::*Load)(std::string_view, std::string&); };
	const FPart Parts[] = {
		{ TEXT("Data/Jobs/cargo.json"), &HtsJobs::JobData::LoadCargo }, { TEXT("Data/Jobs/places.json"), &HtsJobs::JobData::LoadPlaces }, { TEXT("Data/Jobs/trucks.json"), &HtsJobs::JobData::LoadTrucks },
		{ TEXT("Data/Jobs/economy.json"), &HtsJobs::JobData::LoadEconomy }, { TEXT("Data/Jobs/routes.json"), &HtsJobs::JobData::LoadRoutes }, { TEXT("Data/Jobs/yards.json"), &HtsJobs::JobData::LoadYards },
	};
	for (const FPart& P : Parts)
	{
		std::string Text, Error;
		if (!ReadFile(P.File, Text)) { LoadProblem = FString(P.File) + TEXT(" is missing"); return; }
		if (!(Jobs.*P.Load)(Text, Error)) { LoadProblem = FString(P.File) + TEXT(": ") + HtsUiStyle::FromUtf8(Error); return; }
	}
	{
		std::string Text, Error;
		if (!ReadFile(TEXT("Data/Jobs/corridor.json"), Text)) { LoadProblem = TEXT("Data/Jobs/corridor.json is missing"); return; }
		if (!Jobs.AddFullScale(Text, Error)) { LoadProblem = TEXT("Data/Jobs/corridor.json: ") + HtsUiStyle::FromUtf8(Error); return; }
	}
	const std::vector<std::string> Problems = Jobs.Problems();
	if (!Problems.empty()) { LoadProblem = HtsUiStyle::FromUtf8(Problems.front()); return; }
	bReady = true;
}

void UHtsEconomySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadData();
	if (!bReady)
	{
		UE_LOG(LogHtsEconomy, Error, TEXT("The job data is unusable, there is no job board: %s"), *LoadProblem);
		return;
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UHtsEconomySubsystem::TickFrame), 0.f);
	UE_LOG(LogHtsEconomy, Log, TEXT("Economy ready: %d cargo, %d places, %d trucks, %d routes."), static_cast<int32>(Jobs.CargoList().size()), static_cast<int32>(Jobs.Places().size()), static_cast<int32>(Jobs.Trucks().size()), static_cast<int32>(Jobs.Routes().size()));
}

void UHtsEconomySubsystem::InitializeForTesting()
{
	LoadData();
}

void UHtsEconomySubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

AHtsTruckPawn* UHtsEconomySubsystem::GetTruck() const
{
	const UGameInstance* GI = GetGameInstance();
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	return PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
}

// ------------------------------------------------------------------------------------------------ the career

const HtsJobs::Preset& UHtsEconomySubsystem::GetPreset() const
{
	static const HtsJobs::Preset Fallback;
	const HtsJobs::Preset* P = Jobs.FindPreset(Career.PresetId);
	return P ? *P : Fallback;
}

int32 UHtsEconomySubsystem::Licence() const
{
	return HtsJobs::LicenceFor(Jobs.Eco(), Career.Reputation);
}

bool UHtsEconomySubsystem::BeginCareer(FName AreaId, const FString& Driver, int32 CompanyIndex, int32 EconomyIndex, bool bSave)
{
	if (!bReady) return false;
	const HtsJobs::Place* Start = Jobs.FindPlaceForArea(HtsUiStyle::ToUtf8(AreaId.ToString()));
	if (!Start)
	{
		UE_LOG(LogHtsEconomy, Warning, TEXT("No place of the economy belongs to the start area '%s'."), *AreaId.ToString());
		return false;
	}
	const HtsJobs::Preset* Pre = Jobs.FindPreset(EcoPresetIds[FMath::Clamp(EconomyIndex, 0, 2)]);
	HtsJobs::CareerState C;
	C.Place = Start->Id;
	C.DriverName = HtsUiStyle::ToUtf8(Driver);
	C.Company = EcoCompanyKeys[FMath::Clamp(CompanyIndex, 0, 2)];
	C.PresetId = Pre ? Pre->Id : "normal";
	C.Money = HtsJobs::Ledger(Pre ? Pre->StartMoney : 25000.0, Jobs.Eco().MaxDebt);
	C.Trucks = { "heavy_yak" };                    // the company truck: the one the game drives
	C.Seed = static_cast<uint64_t>(FDateTime::UtcNow().GetTicks()) ^ (static_cast<uint64_t>(GetTypeHash(Driver)) << 32);
	Career = C;
	bCareer = true;
	SelectedJobId.clear();
	SelectedTruckId = "heavy_yak";
	bBoardDirty = true;
	ApplyStartTank();
	if (bSave) SaveCareer();
	return true;
}

void UHtsEconomySubsystem::ApplyStartTank()
{
	const HtsJobs::TruckDef* T = SelectedTruckDef();
	if (T && Career.TankLitres < 0.0) Career.TankLitres = T->TankL;
}

bool UHtsEconomySubsystem::LoadCareer()
{
	if (!bReady) return false;
	FHtsUiDiskFs Fs;
	const HtsUi::LoadResult R = HtsUi::LoadTextSafely(Fs, HtsUiStyle::ToUtf8(EcoCareerPath()), EcoCareerTextIsUsable);
	for (const std::string& N : R.Notes) UE_LOG(LogHtsEconomy, Warning, TEXT("Career file: %s"), *HtsUiStyle::FromUtf8(N));
	if (!R.bOk) return false;
	HtsJobs::CareerState C;
	std::string Error;
	if (!HtsJobs::CareerState::FromJson(R.Text, C, Error)) return false;
	if (const UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this))
	{
		// a career from before its start moved to the 1:1 level: it stands there now, and a job of the old map cannot be driven there (dropped, no penalty)
		const std::string Place = Jobs.PlaceForStart(C.Place, Map->GetProgress().SelectedStart);
		if (Place != C.Place)
		{
			UE_LOG(LogHtsEconomy, Log, TEXT("The career moves from '%s' to '%s'."), *HtsUiStyle::FromUtf8(C.Place), *HtsUiStyle::FromUtf8(Place));
			C.Place = Place;
			C.Active = HtsJobs::ActiveJob();
		}
	}
	if (!Jobs.FindPlace(C.Place)) { UE_LOG(LogHtsEconomy, Warning, TEXT("The career stands in an unknown place '%s'."), *HtsUiStyle::FromUtf8(C.Place)); return false; }
	Career = C;
	bCareer = true;
	if (Career.Trucks.empty()) Career.Trucks = { "heavy_yak" };
	SelectedTruckId = !Career.Active.TruckId.empty() ? Career.Active.TruckId : Career.Trucks.front();
	SelectedJobId.clear();
	bBoardDirty = true;
	ApplyStartTank();
	SyncStats();
	return true;
}

void UHtsEconomySubsystem::SaveCareer()
{
	if (!bCareer) return;
	FHtsUiDiskFs Fs;
	const HtsUi::SaveResult R = HtsUi::SaveTextSafely(Fs, HtsUiStyle::ToUtf8(EcoCareerPath()), Career.ToJson(), 2, EcoCareerTextIsUsable);
	for (const std::string& W : R.Warnings) UE_LOG(LogHtsEconomy, Warning, TEXT("Career save: %s"), *HtsUiStyle::FromUtf8(W));
	if (!R.bOk) UE_LOG(LogHtsEconomy, Error, TEXT("The career could not be saved: %s"), *HtsUiStyle::FromUtf8(R.Error));
	SyncStats();
}

void UHtsEconomySubsystem::SyncStats()
{
	// the money, the reputation and the licence of the career open the areas of the world map (Data/World/progress_rules.json)
	UHtsWorldMapSubsystem* Map = UHtsWorldMapSubsystem::Get(this);
	if (!Map || !Map->IsReady() || Map->IsDraftCareer()) return;
	for (const auto& [Stat, Value] : Career.Stats(Jobs))
	{
		const FName Name(*HtsUiStyle::FromUtf8(Stat));
		if (!FMath::IsNearlyEqual(Map->GetStat(Name), Value, 1e-6)) Map->SetStat(Name, Value);
	}
}

// ------------------------------------------------------------------------------------------------ the board and the job

const std::vector<HtsJobs::Job>& UHtsEconomySubsystem::GetBoard()
{
	if (!bReady || !bCareer) { Board.clear(); return Board; }
	if (bBoardDirty || BoardPlace != Career.Place || BoardDay != Career.Day)
	{
		HtsJobs::JobRequest Req;
		Req.Origin = Career.Place;
		Req.Day = Career.Day;
		Req.Seed = Career.Seed;
		Req.Licence = Licence();
		Req.TruckIds = Career.Trucks;
		Req.PresetId = Career.PresetId;
		Req.Count = 10;
		Req.Kind = HtsJobs::JobKind::Company;
		Board = HtsJobs::GenerateJobs(Jobs, Req);
		BoardPlace = Career.Place;
		BoardDay = Career.Day;
		bBoardDirty = false;
		if (!SelectedJobId.empty() && !SelectedJob()) SelectedJobId.clear();
	}
	return Board;
}

const HtsJobs::Job* UHtsEconomySubsystem::SelectedJob()
{
	if (HasAcceptedJob()) return &Career.Active.Spec;
	for (const HtsJobs::Job& J : GetBoard()) if (J.Id == SelectedJobId) return &J;
	return nullptr;
}

void UHtsEconomySubsystem::SelectTruck(const std::string& TruckId)
{
	if (HasAcceptedJob() && IsDriving()) return;   // not on the road
	if (!Career.OwnsTruck(TruckId) || !Jobs.FindTruck(TruckId)) return;
	SelectedTruckId = TruckId;
	if (HasAcceptedJob()) Career.Active.TruckId = TruckId;
	OnChanged.Broadcast();
}

const HtsJobs::TruckDef* UHtsEconomySubsystem::SelectedTruckDef() const
{
	const std::string& Id = HasAcceptedJob() && !Career.Active.TruckId.empty() ? Career.Active.TruckId : SelectedTruckId;
	return Jobs.FindTruck(Id);
}

std::vector<std::string> UHtsEconomySubsystem::WhyNot(const HtsJobs::Job& J) const
{
	return HtsJobs::CheckJob(Jobs, J, SelectedTruckDef(), Licence());
}

bool UHtsEconomySubsystem::IsReadyToStart() const
{
	if (!HasAcceptedJob()) return false;
	return WhyNot(Career.Active.Spec).empty() && TankLitres() > 0.0;
}

bool UHtsEconomySubsystem::AcceptSelected()
{
	if (!bCareer || HasAcceptedJob()) return false;
	const HtsJobs::Job* J = SelectedJob();
	if (!J) return false;
	const HtsJobs::Job Copy = *J;   // the board may be made again while the job is taken
	if (!Career.Accept(Copy, SelectedTruckId)) return false;
	OnChanged.Broadcast();
	return true;
}

void UHtsEconomySubsystem::Unaccept()
{
	if (Career.Active.Status != HtsJobs::JobStatus::Accepted) return;
	Career.Active = HtsJobs::ActiveJob();
	OnChanged.Broadcast();
}

void UHtsEconomySubsystem::StartJob()
{
	if (!HasAcceptedJob()) return;
	ApplyStartTank();
	if (Career.Active.Status == HtsJobs::JobStatus::Accepted)
	{
		Career.Active.Status = HtsJobs::JobStatus::Driving;
		Career.Active.ElapsedMin = 0.0;
		Career.Active.FuelUsedL = 0.0;
		Career.Active.FuelSpentRs = 0.0;
		Career.Active.Damage = 0.0;
		Career.Active.Fines.clear();
	}
	TankAtStart = Career.TankLitres;
	Trip = MapScale() == 1.0 ? HtsJobs::TripMeter(1.0, 1.0) : HtsJobs::TripMeter();
	bLateReported = bLowReported = bEmptyReported = bPumpOffered = false;
	StoppedAtPump.clear();
	StandStill = 0.0;
	OnChanged.Broadcast();
}

void UHtsEconomySubsystem::RestartJob()
{
	if (!IsDriving()) return;
	HtsJobs::ActiveJob& Job = Career.Active;
	Job.ElapsedMin = 0.0;
	Job.FuelUsedL = 0.0;
	Job.FuelSpentRs = 0.0;
	Job.Damage = 0.0;
	Job.Fines.clear();
	if (TankAtStart >= 0.0) Career.TankLitres = TankAtStart;
	Trip = MapScale() == 1.0 ? HtsJobs::TripMeter(1.0, 1.0) : HtsJobs::TripMeter();
	bLateReported = bLowReported = bEmptyReported = bPumpOffered = false;
	StoppedAtPump.clear();
	StandStill = 0.0;
	OnChanged.Broadcast();
}

HtsJobs::Settlement UHtsEconomySubsystem::FinishJob(bool bFailed)
{
	HtsJobs::Settlement S;
	if (!HasAcceptedJob()) return S;
	LastJob = Career.Active.Spec;
	bLastFailed = bFailed;
	if (bFailed) S = Career.Abandon(Jobs);
	else
	{
		const double Paid = Career.Active.FuelUsedL > 0.0 && Career.Active.FuelSpentRs > 0.0 ? Career.Active.FuelSpentRs / Career.Active.FuelUsedL : Jobs.Eco().DieselRefPrice * GetPreset().FuelPrice;
		S = Career.Deliver(Jobs, Paid);
	}
	LastSettlement = S;
	SelectedJobId.clear();
	bBoardDirty = true;
	StoppedAtPump.clear();
	SyncStats();
	OnChanged.Broadcast();
	return S;
}

void UHtsEconomySubsystem::AddFine(const std::string& Kind, double Amount)
{
	if (!IsDriving()) return;
	const double F = HtsJobs::FineAmount(Jobs.Eco(), GetPreset(), Kind, Amount);
	if (F > 0.0) Career.Active.Fines.push_back(F);
}

void UHtsEconomySubsystem::SetCargoDamage(double Fraction)
{
	if (!IsDriving() || !FMath::IsFinite(Fraction)) return;
	Career.Active.Damage = FMath::Max(Career.Active.Damage, FMath::Clamp(Fraction, 0.0, 1.0));   // damage never heals on the road
}

// ------------------------------------------------------------------------------------------------ the tank and the pump

double UHtsEconomySubsystem::TankCapacity() const
{
	const HtsJobs::TruckDef* T = SelectedTruckDef();
	return T ? T->TankL : 0.0;
}

double UHtsEconomySubsystem::TankLitres() const
{
	return FMath::Max(0.0, Career.TankLitres);
}

double UHtsEconomySubsystem::TankFraction() const
{
	const double Cap = TankCapacity();
	return Cap > 0.0 ? FMath::Clamp(TankLitres() / Cap, 0.0, 1.0) : 0.0;
}

double UHtsEconomySubsystem::RangeKm() const
{
	if (!HasAcceptedJob() || Career.Active.Spec.Km <= 0.0 || Career.Active.Spec.FuelEstimateL <= 0.0) return 0.0;
	return TankLitres() / (Career.Active.Spec.FuelEstimateL / Career.Active.Spec.Km);
}

std::string UHtsEconomySubsystem::PumpPlaceId() const
{
	if (IsDriving()) return StoppedAtPump;
	const HtsJobs::Place* P = Jobs.FindPlace(Career.Place);
	return P && P->bFuel ? P->Id : std::string();
}

double UHtsEconomySubsystem::PumpPrice() const
{
	const std::string Id = PumpPlaceId();
	if (Id.empty()) return 0.0;
	const HtsJobs::Yard* Y = Jobs.FindYard(Id);
	return HtsJobs::StationPrice(Jobs.Eco(), GetPreset(), Id, Y ? Y->AltM : 0.0, Career.Day);
}

double UHtsEconomySubsystem::DieselPriceNear(double X, double Y) const
{
	if (!bReady) return 0.0;
	for (const HtsJobs::Place& P : Jobs.Places())
	{
		const HtsJobs::Yard* Yd = P.bFuel ? Jobs.FindYard(P.Id) : nullptr;
		if (Yd && FMath::Square(X - Yd->X) + FMath::Square(Y - Yd->Y) < FMath::Square(100.0))
			return HtsJobs::StationPrice(Jobs.Eco(), GetPreset(), P.Id, Yd->AltM, bCareer ? Career.Day : 1);
	}
	return 0.0;
}

HtsJobs::RefuelResult UHtsEconomySubsystem::BuyFuel(double Litres)
{
	HtsJobs::RefuelResult R;
	const double Price = PumpPrice();
	if (!bCareer || Price <= 0.0 || TankCapacity() <= 0.0) { R.bBadPrice = true; return R; }
	HtsJobs::FuelTank Tank(TankCapacity(), TankLitres());
	const bool bCompany = CompanyPaysFuel();
	R = HtsJobs::Refuel(Tank, Price, bCompany ? 1e12 : FMath::Max(0.0, Career.Money.Balance()), Litres);
	if (R.Litres <= 0.0) return R;
	if (!bCompany && !Career.Money.Spend(R.Cost, HtsJobs::TxKind::Fuel, PumpPlaceId(), Career.Day))
	{
		R = HtsJobs::RefuelResult();   // the ledger refused: nothing was bought
		return R;
	}
	Career.TankLitres = Tank.Litres();
	if (HasAcceptedJob()) Career.Active.FuelSpentRs += R.Cost;
	bLowReported = bEmptyReported = false;
	SyncStats();
	OnChanged.Broadcast();
	return R;
}

bool UHtsEconomySubsystem::PayToll(double Rs, const std::string& Memo, bool bSave)
{
	if (!bCareer || !FMath::IsFinite(Rs) || Rs <= 0.0 || Career.Money.Balance() < Rs) return false;
	if (!Career.Money.Spend(Rs, HtsJobs::TxKind::Toll, Memo, Career.Day)) return false;
	if (bSave) SaveCareer();
	OnChanged.Broadcast();
	return true;
}

HtsJobs::BuyResult UHtsEconomySubsystem::BuyTruck(const std::string& TruckId)
{
	if (!bCareer) return HtsJobs::BuyResult::Unknown;
	const HtsJobs::BuyResult R = Career.Buy(Jobs, TruckId);
	if (R == HtsJobs::BuyResult::Ok)
	{
		bBoardDirty = true;   // a new truck opens new loads
		SaveCareer();
		OnChanged.Broadcast();
	}
	return R;
}

// ------------------------------------------------------------------------------------------------ driving

double UHtsEconomySubsystem::DistanceToDestinationM() const
{
	const AHtsTruckPawn* T = GetTruck();
	const HtsJobs::Yard* Y = HasAcceptedJob() ? Jobs.FindYard(Career.Active.Spec.To) : nullptr;
	if (!T || !Y) return -1.0;
	const FVector L = T->GetActorLocation() / 100.0;
	return FMath::Sqrt(FMath::Square(L.X - Y->X) + FMath::Square(L.Y - Y->Y));
}

double UHtsEconomySubsystem::MapScale() const
{
	const HtsJobs::Place* From = Jobs.FindPlace(HasAcceptedJob() ? Career.Active.Spec.From : Career.Place);
	return From && From->bFullScale ? 1.0 : 19.0;
}

double UHtsEconomySubsystem::MinutesLeft() const
{
	return HasAcceptedJob() ? Career.Active.Spec.DeadlineMin - Career.Active.ElapsedMin : 0.0;
}

void UHtsEconomySubsystem::ReturnTruckToPlace()
{
	AHtsTruckPawn* T = GetTruck();
	const HtsJobs::Yard* Y = Jobs.FindYard(Career.Place);
	if (!T || !Y) return;
	const FVector L = T->GetActorLocation() / 100.0;
	if (FMath::Sqrt(FMath::Square(L.X - Y->X) + FMath::Square(L.Y - Y->Y)) < 300.0) return;   // already at the depot (a delivery ends there)
	const FVector Target(Y->X * 100.0, Y->Y * 100.0, Y->Z * 100.0 + 90.0);
	T->SetActorLocation(Target, false, nullptr, ETeleportType::ResetPhysics);
	T->ResetUpright();
	Trip = MapScale() == 1.0 ? HtsJobs::TripMeter(1.0, 1.0) : HtsJobs::TripMeter();
}

bool UHtsEconomySubsystem::TickFrame(float Dt)
{
	AHtsTruckPawn* T = GetTruck();
	// the goods ride on the truck while the job is driven, and leave it with the job (only what a job loaded: a dev drive keeps its own cargo)
	if (!bCareer || !IsDriving())
	{
		if (T && LoadedTruck.Get() == T) T->SetCargoTonnes(0.f);
		LoadedTruck.Reset();
		return true;
	}
	if (T) { T->SetCargoTonnes(static_cast<float>(Career.Active.Spec.WeightT)); LoadedTruck = T; }
	if (!T || T->IsWaitingForGround() || T->IsPaused()) return true;
	const HtsJobs::Economy& Eco = Jobs.Eco();
	HtsJobs::ActiveJob& Job = Career.Active;
	const FVector L = T->GetActorLocation() / 100.0;   // game metres
	const double Speed = FMath::Abs(static_cast<double>(T->GetOutput().SpeedMs));

	Job.ElapsedMin += static_cast<double>(Dt) * (MapScale() == 1.0 ? 1.0 : Eco.ClockScale) / 60.0;
	if (!bLateReported && Job.ElapsedMin > Job.Spec.DeadlineMin) { bLateReported = true; OnEvent.Broadcast(EHtsEconomyEvent::Late); }

	// the fuel burns by what the truck really covers: distance and climb at the weight of the load
	const HtsJobs::TripMeter::Step Step = Trip.Feed(L.X, L.Y, L.Z);
	if (const HtsJobs::TruckDef* TD = SelectedTruckDef(); TD && (Step.Km > 0.0 || Step.ClimbUpM > 0.0))
	{
		HtsJobs::FuelTank Tank(TD->TankL, TankLitres());
		const double Burnt = Tank.Burn(HtsJobs::FuelLitres(*TD, Eco, Job.Spec.WeightT, Step.Km, Step.ClimbUpM));
		Career.TankLitres = Tank.Litres();
		Job.FuelUsedL += Burnt;
		const HtsJobs::FuelTank::Level Lv = Tank.GetLevel();
		if (Lv == HtsJobs::FuelTank::Level::Empty && !bEmptyReported) { bEmptyReported = true; OnEvent.Broadcast(EHtsEconomyEvent::OutOfFuel); }
		else if (Lv != HtsJobs::FuelTank::Level::Ok && Lv != HtsJobs::FuelTank::Level::Empty && !bLowReported) { bLowReported = true; OnEvent.Broadcast(EHtsEconomyEvent::LowFuel); }
	}

	// the arrival: at the road point of the destination and standing; asked again every second and a half until the job is finished (the front end may be busy with a pump screen)
	bool bAtDestination = false;
	if (const HtsJobs::Yard* Dest = Jobs.FindYard(Job.Spec.To))
	{
		bAtDestination = FMath::Sqrt(FMath::Square(L.X - Dest->X) + FMath::Square(L.Y - Dest->Y)) < EcoArrivalRadiusM;
	}
	if (bAtDestination && Speed < EcoArrivalSpeedMs)
	{
		StandStill += Dt;
		if (StandStill >= EcoPumpStandSeconds)
		{
			StandStill = 0.0;
			OnEvent.Broadcast(EHtsEconomyEvent::Arrived);
			return true;   // the job may be finished by now
		}
	}

	// a pump: stopped within a few lengths of it for a moment, once per visit
	if (!StoppedAtPump.empty())
	{
		const HtsJobs::Yard* Y = Jobs.FindYard(StoppedAtPump);
		if (!Y || FMath::Sqrt(FMath::Square(L.X - Y->X) + FMath::Square(L.Y - Y->Y)) > EcoPumpLeaveM) { StoppedAtPump.clear(); bPumpOffered = false; }
	}
	if (!bAtDestination && !bPumpOffered && Speed < 0.3)
	{
		for (const HtsJobs::Place& P : Jobs.Places())
		{
			if (!P.bFuel || P.bFullScale != (MapScale() == 1.0)) continue;   // only pumps of this level
			const HtsJobs::Yard* Y = Jobs.FindYard(P.Id);
			if (!Y || FMath::Sqrt(FMath::Square(L.X - Y->X) + FMath::Square(L.Y - Y->Y)) > EcoPumpRadiusM) continue;
			StandStill += Dt;
			if (StandStill >= EcoPumpStandSeconds)
			{
				StandStill = 0.0;
				bPumpOffered = true;
				StoppedAtPump = P.Id;
				OnEvent.Broadcast(EHtsEconomyEvent::FuelStop);
			}
			return true;
		}
	}
	if (!bAtDestination) StandStill = 0.0;   // not standing at a pump or at the destination: the count starts again
	return true;
}
