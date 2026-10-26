#include "Vehicle/HtsDriveGameMode.h"

#include "CollisionQueryParams.h"
#include "Dom/JsonObject.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "Vehicle/Core/HtsVehAlerts.h"
#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/Core/HtsVehView.h"
#include "Vehicle/HtsTruckPawn.h"

AHtsDriveGameMode::AHtsDriveGameMode()
{
	DefaultPawnClass = AHtsTruckPawn::StaticClass();
	HUDClass = AHtsDriveHUD::StaticClass();
}

bool AHtsDriveGameMode::ReadSpawn(FVector& OutCm, float& OutYaw, float& OutCargo) const
{
	// the state road west of Haldwani (a long, wide stretch with lane markings) is the default spot of the first drive
	OutCm = FVector(51600.0, 419730.0, 0.0);
	OutYaw = -176.f;
	OutCargo = 0.f;
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json"))))
	{
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
		{
			double V = 0.0;
			if (Root->TryGetNumberField(TEXT("x"), V)) OutCm.X = V * 100.0;
			if (Root->TryGetNumberField(TEXT("y"), V)) OutCm.Y = V * 100.0;
			if (Root->TryGetNumberField(TEXT("yaw"), V)) OutYaw = static_cast<float>(V);
			if (Root->TryGetNumberField(TEXT("cargo"), V)) OutCargo = static_cast<float>(V);
			return true;
		}
	}
	return false;
}

FTransform AHtsDriveGameMode::MakeSpawn(float& OutCargo) const
{
	FVector P; float Yaw;
	ReadSpawn(P, Yaw, OutCargo);
	// the ground under the spot: a trace from above; the truck is dropped from a little over it and settles on its springs
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsSpawnTrace), false);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, 400000.0), FVector(P.X, P.Y, -50000.0), ECC_Visibility, Q)) P.Z = Hit.ImpactPoint.Z;
	P.Z += 90.0;
	return FTransform(FRotator(0.f, Yaw, 0.f), P);
}

AActor* AHtsDriveGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	return nullptr;                       // no player start is needed: the spawn spot comes from the arguments file
}

void AHtsDriveGameMode::RestartPlayer(AController* NewPlayer)
{
	// no player start in the map: the truck is spawned at the spot of the arguments file
	if (!NewPlayer || NewPlayer->IsPendingKillPending()) return;
	float Cargo = 0.f;
	const FTransform T = MakeSpawn(Cargo);
	RestartPlayerAtTransform(NewPlayer, T);
}

APawn* AHtsDriveGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& Transform)
{
	FActorSpawnParameters Params;
	Params.Instigator = GetInstigator();
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	float Cargo = 0.f;
	const FTransform T = MakeSpawn(Cargo);
	AHtsTruckPawn* Truck = GetWorld()->SpawnActorDeferred<AHtsTruckPawn>(AHtsTruckPawn::StaticClass(), T, nullptr, GetInstigator(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Truck)
	{
		Truck->CargoTonnes = Cargo;
		Truck->FinishSpawning(T);
	}
	return Truck;
}

void AHtsDriveHUD::DrawHUD()
{
	Super::DrawHUD();
	const AHtsTruckPawn* Truck = Cast<AHtsTruckPawn>(GetOwningPawn());
	if (!Truck || !Canvas) return;
	if (Truck->IsWaitingForGround())
	{
		DrawText(TEXT("loading the ground under the truck ..."), FLinearColor(1.f, 0.85f, 0.4f), Canvas->SizeX * 0.04f, Canvas->SizeY * 0.86f, GEngine->GetLargeFont(), 1.2f);
		return;
	}
	if (!HtsVeh::ViewShowsHud(Truck->GetViewIndex()) && !Truck->IsPaused()) return;                  // the cinematic view (7) is for the trailer: no HUD at all
	const FHtsVehicleOutput& O = Truck->GetOutput();
	const float Kmh = O.SpeedMs * 3.6f;
	const TCHAR* GearName = O.Gear < 0 ? TEXT("R") : O.Gear == 0 ? TEXT("N") : nullptr;
	const FString Gear = GearName ? FString(GearName) : FString::FromInt(O.Gear);
	int32 Grounded = 0;
	for (const FHtsWheelOutput& W : O.Wheels) Grounded += W.bContact ? 1 : 0;
	const FString Line1 = FString::Printf(TEXT("%3.0f km/h    gear %s%s    %4.0f rpm"), FMath::Abs(Kmh), *Gear, Truck->IsAutomatic() ? TEXT(" (auto)") : TEXT(" (manual)"), O.EngineRpm);
	const FString Slip = O.bSlipDriveline ? FString::Printf(TEXT("    brakes %.0f C (%.0f %%)    air %.1f bar%s"), O.BrakeTempMax, O.BrakeEffectiveness * 100.f, O.AirBar, O.TractionControl < 0.9f ? TEXT("    traction control") : TEXT("")) : FString();
	const FString Line2 = FString::Printf(TEXT("%sgrade %+.0f %%    wheels on the ground %d / %d%s"), O.bWheelspin ? TEXT("wheelspin    ") : TEXT(""), O.GradePct, Grounded, O.Wheels.Num(), *Slip);
	UFont* Font = GEngine->GetLargeFont();
	const float X = Canvas->SizeX * 0.04f, Y = Canvas->SizeY * 0.86f;
	{
		// a dark panel behind the two lines: the second one is small yellow text that vanished on the pale road
		float W2 = 0.f, H2 = 0.f;
		GetTextSize(Line2, W2, H2, Font, 1.0f);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), X - 16.f, Y - 10.f, FMath::Max(W2, 460.f) * 1.08f + 32.f, 44.f + H2 + 18.f);
	}
	DrawText(Line1, FLinearColor::White, X, Y, Font, 1.6f);
	DrawText(Line2, FLinearColor(1.f, 0.85f, 0.4f), X, Y + 44.f, Font, 1.0f);

	// texts through the UI string table (English + Hindi): a key the table has is drawn with the UI fonts when the language is Hindi (the canvas font has no Devanagari), anything else is the English text of the core
	const UHtsUiSubsystem* Ui = UHtsUiSubsystem::Get(this);
	const bool bHindi = Ui && Ui->IsReady() && Ui->GetLanguage() == HtsUi::Lang::Hi;
	struct FShown { FString Text; bool bSlate = false; };
	auto Shown = [&](const std::string& Key, const std::string& Arg, const std::string& English) -> FShown
	{
		if (Ui && Ui->IsReady() && !Key.empty() && Ui->GetStrings().Has(Key))
		{
			TArray<FString> Args;
			if (!Arg.empty()) Args.Add(bHindi ? Ui->Digits(UTF8_TO_TCHAR(Arg.c_str())) : FString(UTF8_TO_TCHAR(Arg.c_str())));
			return FShown{ Ui->TF(Key.c_str(), Args), bHindi };
		}
		return FShown{ UTF8_TO_TCHAR(English.c_str()), false };
	};
	auto SlateFont = [](float Scale) { return HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, FMath::Max(10, FMath::RoundToInt(18.f * Scale))); };
	auto Measure = [&](const FShown& S, float Scale, float& W, float& H)
	{
		if (S.bSlate && FSlateApplication::IsInitialized())
		{
			const FVector2f V = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S.Text, SlateFont(Scale));
			W = V.X; H = V.Y;
		}
		else GetTextSize(S.Text, W, H, Font, Scale);
	};
	auto Put = [&](const FShown& S, const FLinearColor& C, float PX, float PY, float Scale)
	{
		if (S.bSlate)
		{
			FCanvasTextItem Item(FVector2D(PX, PY), FText::FromString(S.Text), SlateFont(Scale), C);
			Canvas->DrawItem(Item);
		}
		else DrawText(S.Text, C, PX, PY, Font, Scale);
	};

	// the air-brake warnings right of the speed panel: LOW AIR (amber, flashing slowly, with the pressure) and SPRING BRAKES ON (red, steady)
	{
		float W2 = 0.f, H2 = 0.f;
		GetTextSize(Line2, W2, H2, Font, 1.0f);
		const float AX = X - 16.f + FMath::Max(W2, 460.f) * 1.08f + 32.f + 24.f;
		float AY = Y - 10.f;
		for (const HtsVeh::Alert& A : HtsVeh::AirLines(Truck->GetAirAlert(), Truck->GetAirBar()))
		{
			const FShown S = Shown(A.Key, A.Args.empty() ? std::string() : A.Args[0], A.English);
			float TW = 0.f, TH = 0.f;
			Measure(S, 1.5f, TW, TH);
			const bool bRed = A.Kind == HtsVeh::AlertKind::Red;
			const bool bOn = !A.bFlashes || Truck->GetAirAlert().bFlashOn;
			const FLinearColor Base = bRed ? FLinearColor(1.f, 0.18f, 0.15f) : FLinearColor(1.f, 0.72f, 0.1f);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), AX, AY, TW * 1.08f + 32.f, TH + 16.f);
			if (bOn) DrawRect(Base, AX, AY, 6.f, TH + 16.f);                                  // a coloured edge that flashes with the text
			Put(S, bOn ? Base : FLinearColor(Base.R, Base.G, Base.B, 0.18f), AX + 18.f, AY + 8.f, 1.5f);
			AY += TH + 24.f;
		}
	}

	// the engine is off and the parking brake is on when the level starts: say so, big, in the upper middle of the screen, until the driver has dealt with it
	const HtsVeh::EngineView EngineState = Truck->IsEngineRunning() ? HtsVeh::EngineView::Running : (Truck->IsEngineCranking() ? HtsVeh::EngineView::Cranking : HtsVeh::EngineView::Off);
	const HtsVeh::DrivePrompt Prompt = HtsVeh::MakePrompt(EngineState, Truck->IsParkingBrakeOn(), Truck->IsUsingGamepad());
	float PromptY = Canvas->SizeY * 0.20f;
	for (int32 Row = 0; Row < 2; ++Row)
	{
		const std::string& English = Row == 0 ? Prompt.Engine : Prompt.Brake;
		if (English.empty()) continue;
		const FShown Text = Shown(Row == 0 ? Prompt.EngineKey : Prompt.BrakeKey, Row == 0 ? Prompt.EngineArg : Prompt.BrakeArg, English);
		float TW = 0.f, TH = 0.f;
		Measure(Text, 2.4f, TW, TH);
		const float PX = (Canvas->SizeX - TW) * 0.5f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.65f), PX - 40.f, PromptY - 8.f, TW * 1.08f + 80.f, TH + 16.f);       // the measured width is a little short of the drawn one
		Put(Text, FLinearColor(1.f, 0.85f, 0.2f), PX, PromptY, 2.4f);
		PromptY += TH + 28.f;
	}

	// "view 3 / 7   chase far" in the upper left corner for 2 seconds after a change of view
	if (HtsVeh::ViewLabelVisible(Truck->GetViewAge()))
	{
		const FString Label = UTF8_TO_TCHAR(HtsVeh::ViewLabel(Truck->GetViewIndex()).c_str());
		float LW = 0.f, LH = 0.f;
		GetTextSize(Label, LW, LH, Font, 1.5f);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), Canvas->SizeX * 0.04f - 14.f, Canvas->SizeY * 0.05f - 8.f, LW + 28.f, LH + 16.f);
		DrawText(Label, FLinearColor::White, Canvas->SizeX * 0.04f, Canvas->SizeY * 0.05f, Font, 1.5f);
	}

	// the keys of a first drive: one line, light text on a dark strip at the bottom; the full table is Docs/DRIVING.md
	{
		const FString Help = UTF8_TO_TCHAR(HtsVeh::HelpCompact(Truck->IsUsingGamepad()).c_str());
		float HW = 0.f, HH = 0.f;
		GetTextSize(Help, HW, HH, Font, 1.2f);
		const float HY = Canvas->SizeY - HH - 14.f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, HY - 8.f, Canvas->SizeX, HH + 22.f);
		DrawText(Help, FLinearColor(0.95f, 0.95f, 0.95f), (Canvas->SizeX - HW) * 0.5f, HY, Font, 1.2f);
	}
	if (Truck->IsPaused())
	{
		// the pause menu: a dark veil and the three actions of the table
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
		const bool bPad = Truck->IsUsingGamepad();
		float Y2 = Canvas->SizeY * 0.30f;
		DrawText(TEXT("PAUSED"), FLinearColor::White, Canvas->SizeX * 0.40f, Y2, Font, 2.4f);
		Y2 += 110.f;
		for (const HtsVeh::Binding& B : HtsVeh::Bindings())
		{
			if (std::string(B.Group) != "pause") continue;
			const FString Line = FString::Printf(TEXT("%s    %s"), UTF8_TO_TCHAR(bPad ? B.PadLabel : B.KeyLabel), UTF8_TO_TCHAR(B.Help));
			DrawText(Line, FLinearColor(1.f, 0.85f, 0.4f), Canvas->SizeX * 0.36f, Y2, Font, 1.3f);
			Y2 += 56.f;
		}
	}
}
