#include "Vehicle/HtsVehicleSpec.h"

UHtsVehicleSpec* UHtsVehicleSpec::MakeMonal6x4(UObject* Outer)
{
	UHtsVehicleSpec* S = NewObject<UHtsVehicleSpec>(Outer, TEXT("Spec_Monal6x4"));
	S->DisplayName = FText::FromString(TEXT("Monal 6x4 Day Cab"));
	S->bHasEngine = true;
	S->KerbTonnes = 9.1f;
	S->MaxCargoTonnes = 0.f;            // a tractor carries its load on the trailer
	S->CogHeightEmpty = 1.15f;
	S->CogHeightLoaded = 1.15f;
	S->CogXEmpty = 0.66f;               // 60 % of the kerb weight on the steer axle (lever rule over the 6.1 m span)
	S->CogXLoaded = 0.66f;

	// Unity rig report (hubs, Loc_FifthWheel, lamps): front axle +3.096, tandem -2.297 / -3.707, frame to -4.4, bumper +3.9
	S->BodyBoxCentre = FVector(-0.25f, 0.f, 0.85f);    // frame + fuel tanks, floored 0.5 m over the road
	S->BodyBoxSize = FVector(8.3f, 2.5f, 0.7f);
	S->CabBoxCentre = FVector(1.9f, 0.f, 1.85f);        // bonnet and day cab
	S->CabBoxSize = FVector(4.0f, 2.5f, 2.3f);

	FHtsAxle Front;
	Front.X = 3.096f; Front.HalfTrack = 1.0628f; Front.TyreRadius = 0.5479f; Front.TyreWidth = 0.383f;
	Front.bSteered = true; Front.MaxSteerDeg = 38.f; Front.Travel = 0.22f; Front.AntiRoll = 0.8f;
	FHtsAxle Mid;
	Mid.X = -2.297f; Mid.HalfTrack = 0.997f; Mid.TyreRadius = 0.5479f; Mid.TyreWidth = 0.672f;
	Mid.bDriven = true; Mid.bParkingBrake = true; Mid.Travel = 0.24f;
	FHtsAxle Rear = Mid;
	Rear.X = -3.707f;
	S->Axles = { Front, Mid, Rear };

	S->TyreGrip = 0.8f;
	S->RollingResistance = 0.008f;
	S->DragArea = 8.5f;

	S->PeakTorqueNm = 2305.f; S->Horsepower = 475.f; S->bTurbo = true;
	S->IdleRpm = 600.f; S->PeakTorqueRpm = 1000.f; S->RatedRpm = 1700.f; S->RedlineRpm = 2100.f;      // the Cat CT13 (Cat's CT680 page): 475 hp at 1700 rpm, 2304 Nm at 1000 rpm
	S->IdleTorqueFraction = 0.72f; S->FrictionTorqueFraction = 0.12f; S->RevUpTime = 1.5f;
	S->TurboLag = 0.8f; S->TurboOffTorque = 0.4f;
	S->GearRatios = { 12.57f, 8.38f, 6.22f, 4.57f, 3.4f, 2.46f, 2.0f, 1.83f, 1.48f, 1.34f, 1.09f, 1.0f, 0.82f };
	S->ReverseRatio = 12.08f; S->FinalDrive = 4.1f; S->DrivetrainEfficiency = 0.88f; S->ShiftTime = 1.0f;
	S->UpshiftRpm = 1700.f; S->UpshiftRpmLight = 1350.f; S->DownshiftRpm = 1050.f; S->ClutchEngageRpm = 900.f;
	S->StartGear = 2; S->GovernorKmh = 80.f;

	S->MaxBrakeDecelG = 0.43f; S->BrakeApplyTime = 0.45f; S->bABS = true; S->ParkingBrakeG = 0.3f;      // ABS: FMVSS 121 and UN R13 5.2.1.22
	S->EngineBrakeLevels = 3; S->ExhaustBrakeTorqueFraction = 0.75f;

	S->FifthWheel = FVector(-3.1f, 0.f, 1.39f);
	return S;
}

UHtsVehicleSpec* UHtsVehicleSpec::MakeKraz250(UObject* Outer)
{
	UHtsVehicleSpec* S = NewObject<UHtsVehicleSpec>(Outer, TEXT("Spec_Kraz250"));
	S->DisplayName = FText::FromString(TEXT("KrAZ-250 flatbed 6x4"));
	S->bHasEngine = true;
	// the real KrAZ-250 (AutoKrAZ catalogue, the 2022-04-12 archive of autokraz.com.ua/acat/acat_ru/info/17/216/model.html; Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 6): chassis 9.2 t
	// (4.58 t front), gross 24.0 t (6.0 t front, 18.0 t on the bogie); the flatbed body about 2 t over the tandem (a design value)
	S->KerbTonnes = 11.2f;
	S->MaxCargoTonnes = 12.8f;
	S->CogHeightEmpty = 1.25f;
	S->CogHeightLoaded = 1.65f;
	S->CogXEmpty = 0.205f;                // 43.6 % of the kerb weight on the steer axle by the lever rule
	S->CogXLoaded = -0.845f;              // 25 % at the gross mass (the catalogue)

	// Unity rig report (hubs of Kraz250_report.json): front axle +3.389, tandem -1.530 / -2.981; the model runs from -4.88 to +4.70 m, 3.0 m wide with the mirrors
	S->BodyBoxCentre = FVector(-1.85f, 0.f, 1.55f);     // frame, tank and flatbed with tarp
	S->BodyBoxSize = FVector(6.6f, 2.5f, 1.1f);
	S->CabBoxCentre = FVector(2.75f, 0.f, 2.0f);        // cab and bonnet
	S->CabBoxSize = FVector(3.1f, 2.4f, 2.0f);

	FHtsAxle Front;
	Front.X = 3.389f; Front.HalfTrack = 1.0866f; Front.TyreRadius = 0.5468f; Front.TyreWidth = 0.329f;
	Front.bSteered = true; Front.MaxSteerDeg = 30.7f; Front.Travel = 0.22f; Front.AntiRoll = 0.8f;      // the catalogue's 12 m turning radius at the outer wheel
	FHtsAxle Mid;
	Mid.X = -1.530f; Mid.HalfTrack = 1.033f; Mid.TyreRadius = 0.5461f; Mid.TyreWidth = 0.677f;
	Mid.bDriven = true; Mid.bParkingBrake = true; Mid.Travel = 0.24f;
	FHtsAxle Rear = Mid;
	Rear.X = -2.981f;
	S->Axles = { Front, Mid, Rear };

	S->TyreGrip = 0.8f;
	S->RollingResistance = 0.012f;        // with the drag area, the catalogue's coast-down of 700 m from 50 km/h at 24 t
	S->DragArea = 6.0f;                   // a low-roof cab with a flatbed (EPA / NHTSA GHG low-roof bins 3.8-6.0 m2; a design value)

	S->PeakTorqueNm = 883.f; S->Horsepower = 240.f; S->bTurbo = false;       // YaMZ-238M2, naturally aspirated V8, 14.86 L: 176 kW at 2100 rpm, 883 Nm at 1250-1450
	S->IdleRpm = 600.f; S->PeakTorqueRpm = 1250.f; S->RatedRpm = 2100.f; S->RedlineRpm = 2275.f;
	S->IdleTorqueFraction = 0.72f; S->FrictionTorqueFraction = 0.3f; S->RevUpTime = 1.5f;         // motoring drag: FHWA GSRS 73 hp at 1900 rpm for the engines of 1980 = 274 Nm
	S->TurboLag = 0.8f; S->TurboOffTorque = 0.4f;
	S->EngineInertia = 3.8f;
	S->AltitudeFullPowerM = 0.f; S->AltitudePowerLossPerKm = 0.1f;
	S->GearRatios = { 5.26f, 2.90f, 1.52f, 1.00f, 0.66f };                    // YaMZ-236N
	S->ReverseRatio = 5.48f; S->FinalDrive = 8.21f; S->TransferHigh = 1.23f; S->TransferLow = 2.28f; S->DrivetrainEfficiency = 0.85f; S->ShiftTime = 0.6f;
	S->UpshiftRpm = 1950.f; S->UpshiftRpmLight = 1500.f; S->DownshiftRpm = 1100.f; S->ClutchEngageRpm = 850.f;
	S->StartGear = 1; S->GovernorKmh = 75.f;

	S->MaxBrakeDecelG = 0.52f; S->BrakeApplyTime = 0.45f; S->bABS = false; S->ParkingBrakeG = 0.3f; S->BrakeLoadSensing = 0.f;
	S->EngineBrakeLevels = 1; S->ExhaustBrakeTorqueFraction = 0.36f;          // an exhaust flap: about 36 % of the peak torque (Volvo exhaust brake 200 kW at 2300 rpm on 2300 Nm)
	return S;
}

UHtsVehicleSpec* UHtsVehicleSpec::MakeBox136(UObject* Outer)
{
	UHtsVehicleSpec* S = NewObject<UHtsVehicleSpec>(Outer, TEXT("Spec_Box136"));
	S->DisplayName = FText::FromString(TEXT("Box trailer 13.6 m"));
	S->bHasEngine = false;
	S->KerbTonnes = 7.4f;
	S->MaxCargoTonnes = 24.f;
	// Unity TrailerHitch.ApplyMass: CoM 60 % of the way from the kingpin to the axle group, 0.5 -> 1.1 m over the deck
	S->CogHeightEmpty = 1.26f + 0.5f;
	S->CogHeightLoaded = 1.26f + 1.1f;
	S->CogXEmpty = -10.41f * 0.6f;
	S->CogXLoaded = -10.41f * 0.55f;

	// box from 1.4 m ahead of the kingpin to the rear lamps at -12.4, deck underside at the plate height 1.26 m
	S->BodyBoxCentre = FVector(-5.5f, 0.f, 1.26f + 1.4f);
	S->BodyBoxSize = FVector(13.8f, 2.55f, 2.8f);
	S->CabBoxSize = FVector::ZeroVector;

	FHtsAxle A1;
	A1.X = -9.8113f; A1.HalfTrack = 0.8054f; A1.TyreRadius = 0.5403f; A1.TyreWidth = 0.574f;
	A1.bParkingBrake = true; A1.Travel = 0.22f; A1.DampingBump = 0.3f; A1.DampingRebound = 0.45f; A1.AntiRoll = 1.0f;
	FHtsAxle A2 = A1;
	A2.X = -11.0142f;
	S->Axles = { A1, A2 };

	S->TyreGrip = 0.8f;
	S->RollingResistance = 0.007f;
	S->DragArea = 2.0f;                 // the tractor carries the frontal area; this is the gap and side drag
	S->MaxBrakeDecelG = 0.45f;
	S->BrakeApplyTime = 0.6f;           // the trailer's chambers fill a little later
	S->ParkingBrakeG = 0.3f;
	S->Kingpin = FVector(0.f, 0.f, 1.26f);
	return S;
}

float UHtsVehicleSpec::SteerWheelbase() const
{
	float SteerX = 0.f, RearX = 0.f; int32 NS = 0, NR = 0;
	for (const FHtsAxle& A : Axles)
	{
		if (A.bSteered) { SteerX += A.X; ++NS; }
		else { RearX += A.X; ++NR; }
	}
	if (NS == 0 || NR == 0) return 5.f;
	return FMath::Max(1.f, SteerX / NS - RearX / NR);
}
