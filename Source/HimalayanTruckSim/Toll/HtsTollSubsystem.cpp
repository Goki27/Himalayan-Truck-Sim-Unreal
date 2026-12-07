#include "Toll/HtsTollSubsystem.h"

#include "HAL/FileManager.h"
#include "HtsTrafficSubsystem.h"
#include "Dom/JsonObject.h"
#include "Audio/HtsWorldCues.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Toll/HtsTollBarrierActor.h"
#include "UI/HtsUiSubsystem.h"
#include "Vehicle/HtsTruckPawn.h"
#include "Vehicle/HtsVehicleSpec.h"
#include "World/Core/HtsWorldJson.h"
#include "World/HtsFixtureSubsystem.h"
#include "World/HtsWorldStateSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsToll, Log, All);

bool FHtsCareerWallet::HasAccount() const { return Economy && Economy->HasCareer(); }
double FHtsCareerWallet::Balance() const { return Economy ? Economy->Balance() : 0.0; }
bool FHtsCareerWallet::Pay(double Rs, const std::string& Memo) { return Economy && Economy->PayToll(Rs, Memo, bSave); }

namespace
{
	constexpr double ActivateM = 300.0, DeactivateM = 450.0;      // the plaza's controller and arms exist while the truck is closer than the first and are removed beyond the second

	bool ReadJson(const FString& Path, HtsWorld::Json& Out, FString& Error)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) { Error = FString::Printf(TEXT("cannot read %s"), *Path); return false; }
		std::string E;
		if (!HtsWorld::ParseJson(std::string(TCHAR_TO_UTF8(*Text)), Out, E)) { Error = FString::Printf(TEXT("%s: %s"), *Path, UTF8_TO_TCHAR(E.c_str())); return false; }
		return true;
	}

	void ExtentOf(const UHtsVehicleSpec& S, double& MinX, double& MaxX)
	{
		MinX = S.BodyBoxCentre.X - S.BodyBoxSize.X * 0.5; MaxX = S.BodyBoxCentre.X + S.BodyBoxSize.X * 0.5;
		if (!S.CabBoxSize.IsNearlyZero())
		{
			MinX = FMath::Min(MinX, static_cast<double>(S.CabBoxCentre.X - S.CabBoxSize.X * 0.5));
			MaxX = FMath::Max(MaxX, static_cast<double>(S.CabBoxCentre.X + S.CabBoxSize.X * 0.5));
		}
	}
}

bool UHtsTollSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UHtsTollSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsTollSubsystem, STATGROUP_Tickables); }

UHtsTollSubsystem* UHtsTollSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UHtsTollSubsystem>() : nullptr;
}

void UHtsTollSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FString Root = FPaths::ProjectDir();
	FString Error;
	// a map with its own data folder takes its own plazas only: the region manifest is the old 1:19 frame, whose numbers fall on other places of a 1:1 map
	const FString MapDir = Root / TEXT("Data/Map") / FPaths::GetBaseFilename(InWorld.GetOutermost()->GetName());
	const FString Manifest = IFileManager::Get().DirectoryExists(*MapDir) ? MapDir / TEXT("toll_manifest.json") : Root / TEXT("Data/Regions/uttarakhand/infra_manifest.json");
	if (!LoadData(Manifest, Root / TEXT("Data/Toll/plazas.json"), Root / TEXT("Data/Toll/fees.json"), Error))
		UE_LOG(LogHtsToll, Warning, TEXT("No toll plazas in this world: %s"), *Error);
#if !UE_BUILD_SHIPPING
	// a recorded run without a front end has no career, so the plaza would let it through free: {"toll_balance": 400} in Data/Generated/ue_drive_args.json starts a test career whose balance is that many rupees (proof pictures of a payment and of not enough money)
	FString Args;
	TSharedPtr<FJsonObject> Json;
	double Balance = 0.0;
	if (FFileHelper::LoadFileToString(Args, *(Root / TEXT("Data/Generated/ue_drive_args.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Args), Json) && Json.IsValid() && Json->TryGetNumberField(TEXT("toll_balance"), Balance) && FMath::IsFinite(Balance) && Balance >= 0.0)
	{
		UHtsEconomySubsystem* Econ = UHtsEconomySubsystem::Get(this);
		if (Econ && Econ->IsReady())
		{
			if (!Econ->HasCareer()) Econ->BeginCareer(FName(TEXT("almora")), TEXT("Toll proof"), 0, 1, false);
			if (Econ->HasCareer() && Econ->Balance() > Balance) Econ->PayToll(Econ->Balance() - Balance, "proof run: balance set", false);
			bProofRun = true;
			UE_LOG(LogHtsToll, Log, TEXT("proof run: test career, balance %.0f"), Econ->Balance());
		}
	}
#endif
}

void UHtsTollSubsystem::Deinitialize()
{
	for (auto& Pair : Active)
		for (TWeakObjectPtr<AHtsTollBarrierActor>& Arm : Pair.Value.Arms) if (Arm.IsValid()) Arm->Destroy();
	Active.Empty();
	Super::Deinitialize();
}

bool UHtsTollSubsystem::LoadData(const FString& ManifestPath, const FString& RatesPath, const FString& FeesPath, FString& OutError)
{
	bReady = false;
	Plazas.Reset(); Skipped.Reset(); Active.Empty();
	HtsWorld::Json Manifest, Rates, FeeJson;
	if (!ReadJson(ManifestPath, Manifest, OutError) || !ReadJson(RatesPath, Rates, OutError) || !ReadJson(FeesPath, FeeJson, OutError)) return false;
	std::string E;
	HtsToll::FeeTable T;
	if (!HtsToll::ParseFeeTable(FeeJson, T, E)) { OutError = FString::Printf(TEXT("fees: %s"), UTF8_TO_TCHAR(E.c_str())); return false; }
	std::vector<HtsToll::Plaza> Ps;
	std::vector<std::string> Sk;
	if (!HtsToll::ParsePlazas(Manifest, Rates, Ps, Sk, E)) { OutError = UTF8_TO_TCHAR(E.c_str()); return false; }
	Fees = T;
	for (HtsToll::Plaza& P : Ps) Plazas.Add(MoveTemp(P));
	for (const std::string& S : Sk) { Skipped.Add(UTF8_TO_TCHAR(S.c_str())); UE_LOG(LogHtsToll, Warning, TEXT("toll plaza left out: %s"), UTF8_TO_TCHAR(S.c_str())); }
	bReady = Plazas.Num() > 0;
	UE_LOG(LogHtsToll, Log, TEXT("%d toll plazas loaded (%d left out)"), Plazas.Num(), Skipped.Num());
	return true;
}

const HtsToll::Plaza* UHtsTollSubsystem::FindPlaza(const FString& Id) const
{
	const int32 I = IndexOf(Id);
	return I >= 0 ? &Plazas[I] : nullptr;
}

int32 UHtsTollSubsystem::IndexOf(const FString& Id) const
{
	for (int32 I = 0; I < Plazas.Num(); ++I) if (Id.Equals(UTF8_TO_TCHAR(Plazas[I].Id.c_str()))) return I;
	return INDEX_NONE;
}

AHtsTollBarrierActor* UHtsTollSubsystem::ArmActor(const FString& PlazaId, int32 Lane) const
{
	const int32 I = IndexOf(PlazaId);
	const FActive* A = I >= 0 ? Active.Find(I) : nullptr;
	return (A && A->Arms.IsValidIndex(Lane)) ? A->Arms[Lane].Get() : nullptr;
}

void UHtsTollSubsystem::ClosedArms(TArray<const AHtsTollBarrierActor*>& Out) const
{
	for (const auto& Pair : Active)
		for (int32 Lane = 0; Lane < Pair.Value.Arms.Num(); ++Lane)
			if (Pair.Value.Arms[Lane].IsValid() && Pair.Value.Controller->ArmSolid(Lane)) Out.Add(Pair.Value.Arms[Lane].Get());
}

const HtsToll::Controller* UHtsTollSubsystem::ControllerOf(const FString& PlazaId) const
{
	const int32 I = IndexOf(PlazaId);
	const FActive* A = I >= 0 ? Active.Find(I) : nullptr;
	return A ? A->Controller.Get() : nullptr;
}

UHtsTollSubsystem::FActive* UHtsTollSubsystem::Activate(int32 Index)
{
	if (!Plazas.IsValidIndex(Index)) return nullptr;
	if (FActive* Have = Active.Find(Index)) return Have;
	const HtsToll::Plaza& P = Plazas[Index];
	FActive A;
	A.Controller = MakeUnique<HtsToll::Controller>(P, Fees);
	for (const HtsToll::Lane& L : P.Lanes)
	{
		AHtsTollBarrierActor* Arm = GetWorld()->SpawnActor<AHtsTollBarrierActor>();
		const bool bOk = Arm && Arm->Setup(P.Barriers[static_cast<size_t>(L.BarrierIndex)]);
		if (Arm && !bOk) { Arm->Destroy(); Arm = nullptr; UE_LOG(LogHtsToll, Warning, TEXT("toll plaza %s: the boom arm mesh is not in the project (Roads/Toll/SM_HTS_Toll_Boom_Arm_L4p4): the lane has no arm"), UTF8_TO_TCHAR(P.Id.c_str())); }
		A.Arms.Add(Arm);
	}
	if (UHtsFixtureSubsystem* Fixtures = GetWorld()->GetSubsystem<UHtsFixtureSubsystem>())
	{
		TArray<FString> Rates;
		for (int32 C = 0; C < static_cast<int32>(HtsToll::VehicleClass::Count); ++C)
			Rates.Add(FString::Printf(TEXT("Rs %.0f"), HtsToll::SingleFee(Fees, P.CarRs, static_cast<HtsToll::VehicleClass>(C))));
		Fixtures->WriteRates(FVector(P.X, P.Y, P.Z) * 100.0, Rates);
	}
	HtsWorldCue(this, EHtsWorldCue::BoothAmbienceOn, FVector(P.X * 100.0, P.Y * 100.0, P.Z * 100.0), Index * 16 + 15);
	return &Active.Add(Index, MoveTemp(A));
}

void UHtsTollSubsystem::Deactivate(int32 Index)
{
	FActive* A = Active.Find(Index);
	if (!A) return;
	for (TWeakObjectPtr<AHtsTollBarrierActor>& Arm : A->Arms) if (Arm.IsValid()) Arm->Destroy();
	const HtsToll::Plaza& P = Plazas[Index];
	HtsWorldCue(this, EHtsWorldCue::BoothAmbienceOff, FVector(P.X * 100.0, P.Y * 100.0, P.Z * 100.0), Index * 16 + 15);
	Active.Remove(Index);
}

HtsToll::Vehicle UHtsTollSubsystem::SampleOf(const AHtsTruckPawn& Pawn, HtsToll::VehicleClass& OutClass, double& OutGrossT, int32& OutAxles)
{
	HtsToll::Vehicle V;
	V.Id = static_cast<int32>(Pawn.GetUniqueID());
	FVector F = Pawn.GetActorForwardVector(); F.Z = 0.0;
	if (!F.Normalize()) F = FVector::ForwardVector;
	const FVector Loc = Pawn.GetActorLocation() * 0.01;
	double MinX = -1.0, MaxX = 1.0;
	const UHtsVehicleSpec* S = Pawn.GetSpec();
	double HalfW = 1.3, Gross = Pawn.GetCargoTonnes();
	int32 Axles = 2;
	if (S) { ExtentOf(*S, MinX, MaxX); HalfW = S->BodyBoxSize.Y * 0.5; Gross += S->KerbTonnes; Axles = S->Axles.Num(); }
	FVector Rear = Loc + F * MinX;
	if (const AHtsTruckPawn* Trailer = Pawn.Trailer)
	{
		FVector TF = Trailer->GetActorForwardVector(); TF.Z = 0.0;
		if (!TF.Normalize()) TF = F;
		double TMin = -1.0, TMax = 1.0;
		const UHtsVehicleSpec* TS = Trailer->GetSpec();
		if (TS) { ExtentOf(*TS, TMin, TMax); Gross += TS->KerbTonnes; Axles += TS->Axles.Num(); HalfW = FMath::Max(HalfW, static_cast<double>(TS->BodyBoxSize.Y * 0.5)); }
		Gross += Trailer->GetCargoTonnes();
		const FVector TR = Trailer->GetActorLocation() * 0.01 + TF * TMin;
		if (FVector::DotProduct(TR - Loc, F) < FVector::DotProduct(Rear - Loc, F)) Rear = TR;
	}
	const FVector Front = Loc + F * MaxX;
	V.Fx = Front.X; V.Fy = Front.Y; V.Rx = Rear.X; V.Ry = Rear.Y;
	V.HalfWidth = HalfW;
	V.SpeedMps = FVector::DotProduct(Pawn.GetVelocity() * 0.01, F);
	OutAxles = Axles; OutGrossT = Gross;
	OutClass = HtsToll::Classify({ Axles, Gross, true });
	V.Cls = OutClass;
	return V;
}

void UHtsTollSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const AHtsTruckPawn* Truck = World ? Cast<AHtsTruckPawn>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	if (!Truck) return;
	UHtsTrafficSubsystem* Traffic = World->GetSubsystem<UHtsTrafficSubsystem>();
	// tell traffic where the booth lanes are, once it has its road network (tried for the first half minute)
	ZoneClock += DeltaTime;
	if (Traffic && Zoned.Num() < Plazas.Num() && ZoneClock >= 2.f && ZoneTries < 15)
	{
		ZoneClock = 0.f; ++ZoneTries;
		for (int32 I = 0; I < Plazas.Num(); ++I)
			if (!Zoned.Contains(I) && Plazas[I].Lanes.size() == 2 && Traffic->AddTollZone(FVector2D(Plazas[I].X, Plazas[I].Y), FMath::Abs(Plazas[I].Lanes[0].CentreV), 3.0)) Zoned.Add(I);
	}
	const FVector P = Truck->GetActorLocation() * 0.01;
	for (int32 I = 0; I < Plazas.Num(); ++I)
	{
		const double D = FVector2D::Distance(FVector2D(P.X, P.Y), FVector2D(Plazas[I].X, Plazas[I].Y));
		if (D < ActivateM) Activate(I);
		else if (D > DeactivateM) Deactivate(I);
	}
	if (Active.IsEmpty()) return;
	HtsToll::VehicleClass Cls; double Gross; int32 Axles;
	const TArray<HtsToll::Vehicle> Vs{ SampleOf(*Truck, Cls, Gross, Axles) };
	UHtsEconomySubsystem* Economy = UHtsEconomySubsystem::Get(this);
	FHtsCareerWallet Wallet(Economy, !bProofRun);
	double Clock = Economy && Economy->HasCareer() ? Economy->GetCareer().Day * 24.0 : 0.0;
	if (const UHtsWorldStateSubsystem* WS = World->GetSubsystem<UHtsWorldStateSubsystem>()) Clock += WS->GetTimeOfDayHours();
	TArray<int32> Keys;
	Active.GetKeys(Keys);
	for (const int32 I : Keys)
	{
		TArray<HtsToll::Event> Ev;
		FActive& A = Active[I];
		std::vector<HtsToll::Vehicle> Std(Vs.GetData(), Vs.GetData() + Vs.Num());
		// the traffic at this plaza: it pays nothing, the arms lift for it
		if (Traffic)
		{
			TArray<Hts::ContactBox> Boxes;
			Traffic->GetVehicleBoxesNear(FVector(Plazas[I].X, Plazas[I].Y, Plazas[I].Z) * 100.0, 60.0, Boxes);
			for (const Hts::ContactBox& B : Boxes)
			{
				HtsToll::Vehicle V;
				V.Id = -2 - FMath::Abs(B.Id % 1000000000);
				V.Fx = B.Centre.X + B.Forward.X * B.HalfLen; V.Fy = B.Centre.Y + B.Forward.Y * B.HalfLen;
				V.Rx = B.Centre.X - B.Forward.X * B.HalfLen; V.Ry = B.Centre.Y - B.Forward.Y * B.HalfLen;
				V.HalfWidth = B.HalfWidth;
				V.SpeedMps = B.Velocity.X * B.Forward.X + B.Velocity.Y * B.Forward.Y;
				V.bFree = true;
				Std.push_back(V);
			}
		}
		std::vector<HtsToll::Event> Out;
		A.Controller->Update(DeltaTime, Std, &Wallet, Clock, Out);
		for (const HtsToll::Event& E : Out) Ev.Add(E);
		Apply(I, A, Ev);
	}
}

void UHtsTollSubsystem::StepPlaza(const FString& PlazaId, double Dt, const TArray<HtsToll::Vehicle>& Vehicles, HtsToll::Wallet* Wallet, double ClockHours, TArray<HtsToll::Event>& OutEvents)
{
	const int32 I = IndexOf(PlazaId);
	FActive* A = I >= 0 ? Activate(I) : nullptr;
	if (!A) return;
	std::vector<HtsToll::Vehicle> Std(Vehicles.GetData(), Vehicles.GetData() + Vehicles.Num());
	std::vector<HtsToll::Event> Out;
	A->Controller->Update(Dt, Std, Wallet, ClockHours, Out);
	TArray<HtsToll::Event> Ev;
	for (const HtsToll::Event& E : Out) Ev.Add(E);
	Apply(I, *A, Ev);
	OutEvents.Append(Ev);
}

void UHtsTollSubsystem::Apply(int32 Index, FActive& A, const TArray<HtsToll::Event>& Events)
{
	for (int32 Lane = 0; Lane < A.Arms.Num(); ++Lane)
		if (AHtsTollBarrierActor* Arm = A.Arms[Lane].Get()) Arm->SetArmDeg(static_cast<float>(A.Controller->ArmDeg(Lane)));
	for (const HtsToll::Event& E : Events)
	{
		Say(Plazas[Index], E);
	Sound(Index, E);
		OnTollEvent.Broadcast(E);
	}
}

void UHtsTollSubsystem::Sound(int32 Index, const HtsToll::Event& E) const
{
	using K = HtsToll::Event::Kind;
	const FVector At(E.X * 100.0, E.Y * 100.0, E.Z * 100.0);
	const int32 Source = Index * 16 + E.Lane;                    // one voice per barrier
	switch (E.K)
	{
	case K::ArmOpening: HtsWorldCue(this, EHtsWorldCue::BarrierMotorUp, At, Source); break;
	case K::ArmClosing: HtsWorldCue(this, EHtsWorldCue::BarrierMotorDown, At, Source); break;
	case K::ArmStopped: HtsWorldCue(this, EHtsWorldCue::BarrierMotorStop, At, Source); break;
	case K::Paid: HtsWorldCue(this, EHtsWorldCue::ReceiptBeep, At, Source); break;
	case K::Denied: HtsWorldCue(this, EHtsWorldCue::DeniedBuzz, At, Source); break;
	default: break;
	}
}

void UHtsTollSubsystem::Say(const HtsToll::Plaza& P, const HtsToll::Event& E) const
{
	UE_LOG(LogHtsToll, Log, TEXT("%s lane %d: event %d Rs %.0f balance %.0f"), UTF8_TO_TCHAR(P.Id.c_str()), E.Lane, static_cast<int32>(E.K), E.Rs, E.Balance);
	// what the driver sees is the drive HUD's (Vehicle/HtsDriveHud.cpp, Core/HtsVehTollHud.h): it listens to OnTollEvent and also works where the UI front end does not run
}
