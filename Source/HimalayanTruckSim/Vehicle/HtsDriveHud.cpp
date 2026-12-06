// The drive HUD: the instrument cluster (speedometer, tachometer, gear, range, air pressure, brake temperature, fuel, lamps, indicators), the prompts and warnings, the view label, the key help
// and the pause menu. What is shown and where is decided in plain C++ (Vehicle/Core/HtsVehCluster.h, HtsVehAlerts.h, HtsVehRange.h, HtsVehView.h; tests in Tests/VehicleCore); this file draws it on
// the canvas. Every number comes from the sim output or a real subsystem (no fakes); texts go through the UI string table (English + Hindi) with an English fallback.
#include "Vehicle/HtsDriveGameMode.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HtsTrafficSubsystem.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GlobalRenderResources.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "Toll/HtsTollSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "Vehicle/Core/HtsVehAlerts.h"
#include "Vehicle/Core/HtsVehCluster.h"
#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/Core/HtsVehMirrors.h"
#include "Vehicle/Core/HtsVehMapStyle.h"
#include "Vehicle/Core/HtsVehMeetingPrompt.h"
#include "Vehicle/Core/HtsVehMiniMap.h"
#include "Vehicle/Core/HtsVehRange.h"
#include "Vehicle/Core/HtsVehView.h"
#include "Vehicle/HtsTruckPawn.h"
#include "Vehicle/HtsVehicleSpec.h"
#include "World/HtsWorldStateSubsystem.h"
#include "World/HtsStorySubsystem.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHtsMapTilt(TEXT("hts.MapTilt"), 0, TEXT("Mini map with a slight 3D tilt: 1 on, 0 off (the default, a flat map)."), ECVF_Default);
	namespace Cl = HtsVeh::Cluster;

	/** A text with the way to draw it: the canvas font for English, the UI fonts (Devanagari) when the table has the key and the language is Hindi. */
	struct FHudText { FString Text; bool bSlate = false; };

	/** The drawing tools of one frame: brightness (night) and opacity (accessibility) in every colour, texts, arcs, discs, needles. */
	class FPainter
	{
	public:
		FPainter(AHUD& InHud, UCanvas* InCanvas, const UHtsUiSubsystem* InUi, float InBrightness, float InOpacity, bool bInContrast)
			: Hud(InHud), Canvas(InCanvas), Ui(InUi), Brightness(InBrightness), Opacity(InOpacity), bHighContrast(bInContrast), Font(GEngine->GetLargeFont())
		{
			bHindi = Ui && Ui->IsReady() && Ui->GetLanguage() == HtsUi::Lang::Hi;
			float W = 0.f;
			Hud.GetTextSize(TEXT("0Hg"), W, FontH1, Font, 1.f);
			if (FontH1 < 1.f) FontH1 = 20.f;
		}

		/** A colour at night brightness and the opacity of the settings (alpha multiplied, rgb dimmed). */
		FLinearColor Tint(const FLinearColor& C, float Alpha = 1.f) const { return FLinearColor(C.R * Brightness, C.G * Brightness, C.B * Brightness, FMath::Clamp(C.A * Alpha * Opacity, 0.f, 1.f)); }
		/** A panel colour: opaque enough to read in sunlight; high contrast makes it nearly solid. */
		FLinearColor PanelColour(float Alpha = 0.82f) const { return Tint(HtsUiStyle::Ink(), bHighContrast ? 0.96f : Alpha); }

		FHudText Text(const std::string& Key, const std::string& Arg, const std::string& English, const std::string& Arg2 = std::string()) const
		{
			if (Ui && Ui->IsReady() && !Key.empty() && Ui->GetStrings().Has(Key))
			{
				TArray<FString> Args;
				if (!Arg.empty()) Args.Add(bHindi ? Ui->Digits(UTF8_TO_TCHAR(Arg.c_str())) : FString(UTF8_TO_TCHAR(Arg.c_str())));
				if (!Arg2.empty()) Args.Add(FString(UTF8_TO_TCHAR(Arg2.c_str())));
				return FHudText{ Ui->TF(Key.c_str(), Args), bHindi };
			}
			return FHudText{ UTF8_TO_TCHAR(English.c_str()), false };
		}
		FHudText Plain(const FString& S) const { return FHudText{ S, false }; }

		/** The size of a text whose letters are HeightPx tall. */
		FVector2D Measure(const FHudText& T, float HeightPx) const
		{
			if (T.bSlate && FSlateApplication::IsInitialized())
			{
				const FVector2f V = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T.Text, SlateFont(HeightPx));
				return FVector2D(V.X, V.Y);
			}
			float W = 0.f, H = 0.f;
			Hud.GetTextSize(T.Text, W, H, Font, HeightPx / FontH1);
			return FVector2D(W * 1.06f, H);                                    // the canvas measures a little short
		}

		/** Draws a text with its top left corner at (X, Y); Align 0 = left, 0.5 = centred on X, 1 = right-aligned to X. A dark outline keeps it readable on a bright road. */
		void Put(const FHudText& T, const FLinearColor& C, float X, float Y, float HeightPx, float Align = 0.f, bool bShadow = true) const
		{
			const FVector2D S = Measure(T, HeightPx);
			const float PX = X - static_cast<float>(S.X) * Align;
			if (T.bSlate)
			{
				if (bShadow) { FCanvasTextItem Sh(FVector2D(PX + 1.5f, Y + 1.5f), FText::FromString(T.Text), SlateFont(HeightPx), Tint(FLinearColor::Black, 0.85f)); Canvas->DrawItem(Sh); }
				FCanvasTextItem Item(FVector2D(PX, Y), FText::FromString(T.Text), SlateFont(HeightPx), C);
				Canvas->DrawItem(Item);
				return;
			}
			if (bShadow) Hud.DrawText(T.Text, Tint(FLinearColor::Black, 0.85f), PX + 1.5f, Y + 1.5f, Font, HeightPx / FontH1);
			Hud.DrawText(T.Text, C, PX, Y, Font, HeightPx / FontH1);
		}

		void Disc(float Cx, float Cy, float R, const FLinearColor& C) const
		{
			FCanvasNGonItem Item(FVector2D(Cx, Cy), FVector2D(R, R), 64, C);
			Canvas->DrawItem(Item);
		}

		/** A thick arc from angle A0 to A1 (degrees clockwise from 12 o'clock) at radius R. */
		void Arc(float Cx, float Cy, float R, float A0, float A1, float Thickness, const FLinearColor& C) const
		{
			const int32 N = FMath::Max(1, FMath::CeilToInt(FMath::Abs(A1 - A0) / 3.f));
			Cl::P2 Prev = Cl::OnCircle(Cx, Cy, R, A0);
			for (int32 I = 1; I <= N; ++I)
			{
				const Cl::P2 P = Cl::OnCircle(Cx, Cy, R, A0 + (A1 - A0) * I / N);
				Hud.DrawLine(static_cast<float>(Prev.X), static_cast<float>(Prev.Y), static_cast<float>(P.X), static_cast<float>(P.Y), C, Thickness);
				Prev = P;
			}
		}

		void Radial(float Cx, float Cy, float R0, float R1, float Ang, float Thickness, const FLinearColor& C) const
		{
			const Cl::P2 A = Cl::OnCircle(Cx, Cy, R0, Ang), B = Cl::OnCircle(Cx, Cy, R1, Ang);
			Hud.DrawLine(static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(B.X), static_cast<float>(B.Y), C, Thickness);
		}

		/** A needle: a tapered triangle from the hub out to radius R, with a round hub. */
		void Needle(float Cx, float Cy, float R, float Ang, float Width, const FLinearColor& C) const
		{
			const Cl::P2 Tip = Cl::OnCircle(Cx, Cy, R, Ang), Tail = Cl::OnCircle(Cx, Cy, -R * 0.16f, Ang);
			const Cl::P2 L = Cl::OnCircle(Cx, Cy, Width, Ang - 90.f), Rr = Cl::OnCircle(Cx, Cy, Width, Ang + 90.f);
			FCanvasTriangleItem Tri(FVector2D(Tip.X, Tip.Y), FVector2D(L.X, L.Y), FVector2D(Rr.X, Rr.Y), GWhiteTexture);
			Tri.SetColor(C);
			Canvas->DrawItem(Tri);
			FCanvasTriangleItem Tri2(FVector2D(Tail.X, Tail.Y), FVector2D(L.X, L.Y), FVector2D(Rr.X, Rr.Y), GWhiteTexture);
			Tri2.SetColor(C);
			Canvas->DrawItem(Tri2);
			Disc(Cx, Cy, Width * 1.7f, Tint(HtsUiStyle::Cream()));
			Disc(Cx, Cy, Width * 0.8f, Tint(HtsUiStyle::Ink(), 1.f));
		}

		void Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C2, const FLinearColor& C) const
		{
			FCanvasTriangleItem Tri(A, B, C2, GWhiteTexture);
			Tri.SetColor(C);
			Canvas->DrawItem(Tri);
		}

		void Box(float X, float Y, float W, float H, const FLinearColor& C) const { Hud.DrawRect(C, X, Y, W, H); }
		void Frame(float X, float Y, float W, float H, float T, const FLinearColor& C) const
		{
			Hud.DrawRect(C, X, Y, W, T); Hud.DrawRect(C, X, Y + H - T, W, T); Hud.DrawRect(C, X, Y, T, H); Hud.DrawRect(C, X + W - T, Y, T, H);
		}

		AHUD& Hud;
		UCanvas* Canvas;
		const UHtsUiSubsystem* Ui;
		float Brightness, Opacity;
		bool bHighContrast, bHindi = false;
		UFont* Font;
		float FontH1 = 20.f;

	private:
		FSlateFontInfo SlateFont(float HeightPx) const { return HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, FMath::Max(8, FMath::RoundToInt(HeightPx * 0.85f))); }
	};

	FLinearColor LampColour(Cl::LampColour C)
	{
		switch (C)
		{
		case Cl::LampColour::Red: return HtsUiStyle::Red();
		case Cl::LampColour::Amber: return HtsUiStyle::Marigold();
		case Cl::LampColour::Blue: return HtsUiStyle::Sky();
		default: return HtsUiStyle::Leaf();
		}
	}
}

void AHtsDriveHUD::OnTollEvent(const HtsToll::Event& E)
{
	using K = HtsToll::Event::Kind;
	HtsVeh::TollHud::Event Ev;
	Ev.Rs = E.Rs;
	Ev.Balance = E.Balance;
	switch (E.K)
	{
	case K::Prompt: Ev.K = HtsVeh::TollHud::Ev::Prompt; break;
	case K::Paid: Ev.K = HtsVeh::TollHud::Ev::Paid; break;
	case K::Denied: Ev.K = HtsVeh::TollHud::Ev::Denied; break;
	case K::FreePass: Ev.K = HtsVeh::TollHud::Ev::Free; break;
	case K::Left: Ev.K = HtsVeh::TollHud::Ev::Left; break;
	default: return;                                                    // the arm's own events are the audio's
	}
	TollBanner.OnEvent(Ev);
}

void AHtsDriveHUD::DrawHUD()
{
	Super::DrawHUD();
	const AHtsTruckPawn* Truck = Cast<AHtsTruckPawn>(GetOwningPawn());
	if (!Truck || !Canvas) return;
	UWorld* World = GetWorld();
	const double Now = World ? World->GetRealTimeSeconds() : 0.0;
	const float Dt = LastDrawTime < 0.0 ? 0.f : static_cast<float>(FMath::Clamp(Now - LastDrawTime, 0.0, 0.25));
	LastDrawTime = Now;
	// the toll plaza's events (Toll/HtsTollSubsystem.h) feed the toll messages; the subsystem may start after the HUD, so it is bound when it first shows up
	if (UHtsTollSubsystem* Toll = UHtsTollSubsystem::Get(this))
		if (TollBoundTo.Get() != Toll) { Toll->OnTollEvent.AddUObject(this, &AHtsDriveHUD::OnTollEvent); TollBoundTo = Toll; }
	TollBanner.Update(Dt);
	if (!HtsVeh::ViewShowsHud(Truck->GetViewIndex()) && !Truck->IsPaused()) { MapKeyState.Cancel(); return; }                  // the cinematic view (7) is for the trailer: no HUD at all

	// the settings of the player and the time of day (night dimming)
	const UHtsUiSubsystem* Ui = UHtsUiSubsystem::Get(this);
	// a screen of the front end over the drive (menus, the pause menu of the UI) owns the screen: no HUD under it
	if (Ui && Ui->IsReady() && (Ui->IsPauseMenuShown() || (Ui->IsFrontEndActive() && Ui->CurrentScreen() != HtsUi::Screen::Drive))) { MapKeyState.Cancel(); return; }       // the keys belong to the screen: a Tab behind it changes nothing
	float Opacity = 1.f, UiScale = 1.f;
	bool bContrast = false, bMinimal = false, bMph = false;
	if (Ui && Ui->IsReady())
	{
		const HtsUi::Settings& St = Ui->GetSettings();
		Opacity = static_cast<float>(FMath::Clamp(St.Access.HudOpacity, 0.3, 1.0));
		UiScale = static_cast<float>(FMath::Clamp(St.Access.UiScale * St.Access.TextScale, 0.8, 1.6));
		bContrast = St.Access.bHighContrast;
		bMinimal = St.Gameplay.Hud == 1;
	}
	// the cab view (key 1) has its own gauges in the model: the round overlay dials stay away, a small digital speed / gear chip and the red lamps stay (QA 2026-10-27: double instruments, the wheel hidden)
	const HtsVeh::HudShape Shape = HtsVeh::HudShapeFor(Truck->GetViewIndex(), bMinimal);
	const bool bCab = Shape.bCabChip;
	const bool bNoDials = !Shape.bDials;
	float Hour = 12.f;
	if (const UHtsWorldStateSubsystem* WS = UHtsWorldStateSubsystem::Get(this)) Hour = WS->GetTimeOfDayHours();
	const float Brightness = static_cast<float>(Cl::NightBrightness(Hour));
	FPainter P(*this, Canvas, Ui, Brightness, Opacity, bContrast);

	// ------------------------------------------------------------------------------------------------------ the cab mirrors: the render target of each mirror over the projected glass of its model, flipped
	if (AHtsTruckPawn* TruckW = Cast<AHtsTruckPawn>(GetOwningPawn()))
	{
		const bool bWanted = TruckW->MirrorsWanted();
		for (int32 I = 0; I < TruckW->GetMirrorCount(); ++I)
		{
			HtsVeh::Mirrors::Rect R;
			bool bTile = false;
			const UStaticMeshComponent* M = TruckW->GetMirrorMesh(I);
			UTextureRenderTarget2D* RT = TruckW->GetMirrorTarget(I);
			if (bWanted && M && RT)
			{
				const FBox Box = M->Bounds.GetBox();
				HtsVeh::Mirrors::Pt Pts[8];
				bool bFront = true;
				for (int32 K = 0; K < 8; ++K)
				{
					const FVector C((K & 1) ? Box.Max.X : Box.Min.X, (K & 2) ? Box.Max.Y : Box.Min.Y, (K & 4) ? Box.Max.Z : Box.Min.Z);
					const FVector Q = Canvas->Project(C);
					if (Q.Z <= 0.0) bFront = false;
					Pts[K] = HtsVeh::Mirrors::Pt{ Q.X, Q.Y };
				}
				bTile = bFront && HtsVeh::Mirrors::TileFor(Pts, 8, Canvas->ClipX, Canvas->ClipY, R);
				if (!bTile) bTile = HtsVeh::Mirrors::DockedTile(I == 0, Canvas->ClipX, Canvas->ClipY, R);          // the housing is out of the picture (the default cab view): the mirror sits at the side edge instead
			}
			TruckW->SetMirrorTile(I, bTile);
			if (!bTile || !TruckW->MirrorHasImage(I)) continue;
			const float W = static_cast<float>(R.X1 - R.X0), H = static_cast<float>(R.Y1 - R.Y0);
			FCanvasTileItem Tile(FVector2D(R.X0, R.Y0), RT->GameThread_GetRenderTargetResource(), FVector2D(W, H), FVector2D(1.f, 0.f), FVector2D(0.f, 1.f), FLinearColor::White);          // U flipped: a mirror image
			Tile.BlendMode = SE_BLEND_Opaque;
			Canvas->DrawItem(Tile);
			P.Frame(static_cast<float>(R.X0), static_cast<float>(R.Y0), W, H, 2.f, FLinearColor(0.02f, 0.02f, 0.02f, 1.f));
		}
	}

	const FHtsVehicleOutput& O = Truck->GetOutput();
	const Cl::Layout L = Cl::MakeLayout(Canvas->SizeX, Canvas->SizeY, UiScale);
	const float S = static_cast<float>(L.Scale);
	const bool bWaiting = Truck->IsWaitingForGround();
	if (!bWaiting && DriveStartTime < 0.0) DriveStartTime = Now;                                       // the key help counts from the moment the truck can be driven
	const UHtsVehicleSpec* Spec = Truck->GetSpec();

	// ------------------------------------------------------------------------------------------------------ the instruments: the needles follow the sim, smoothed
	const double TopKmh = Spec ? Spec->GovernorKmh : -1.0;
	const Cl::Scale SpeedScale = Cl::SpeedScale(TopKmh, bMph);
	const double Redline = Spec ? Spec->RedlineRpm : -1.0;
	const Cl::Scale RpmScale = Cl::TachoScale(Redline);
	const double SpeedShown = bWaiting ? 0.0 : Cl::SpeedDisplay(O.SpeedMs, bMph);
	if (!bNeedlesInit) { SpeedNeedle.Reset(0.0); RpmNeedle.Reset(0.0); AirNeedle.Reset(0.0); TempNeedle.Reset(0.0); bNeedlesInit = true; }
	const double SpeedNeedleV = SpeedNeedle.Update(SpeedShown, Dt);
	const double RpmNeedleV = RpmNeedle.Update(bWaiting ? 0.0 : O.EngineRpm, Dt);
	const double AirNeedleV = AirNeedle.Update(bWaiting ? 0.0 : O.AirBar, Dt);
	const double TempNeedleV = TempNeedle.Update(bWaiting ? 0.0 : O.BrakeTempMax, Dt);
	const FLinearColor Cream = P.Tint(HtsUiStyle::Cream()), Muted = P.Tint(HtsUiStyle::Muted()), Ink = P.PanelColour(), Accent = P.Tint(HtsUiStyle::Saffron());

	const HtsVeh::RangeIndicator::Out Rg = RangeState.Update(O.bLowRange, O.bLowRangeAuto, Dt, O.bRangeRefused);       // the range the sim reports, its refusals

	// ---- the speedometer
	if (!bNoDials)
	{
		const float Cx = static_cast<float>(L.Speedo.Cx), Cy = static_cast<float>(L.Speedo.Cy), R = static_cast<float>(L.Speedo.R);
		P.Disc(Cx, Cy, R, Ink);
		P.Arc(Cx, Cy, R - 2.f * S, -120.f, 120.f, 3.f * S, Muted);
		for (const Cl::Tick& T : Cl::Ticks(SpeedScale.Max, SpeedScale.MajorStep, SpeedScale.MinorStep))
		{
			const float Ang = static_cast<float>(Cl::NeedleAngle(T.Value, 0.0, SpeedScale.Max));
			P.Radial(Cx, Cy, R - (T.bMajor ? 24.f : 16.f) * S, R - 8.f * S, Ang, (T.bMajor ? 3.5f : 1.6f) * S, T.bMajor ? Cream : Muted);
			if (T.bLabel)
			{
				const Cl::P2 Q = Cl::OnCircle(Cx, Cy, R - 42.f * S, Ang);
				const FHudText N = P.Plain(FString::FromInt(FMath::RoundToInt(static_cast<float>(T.Value))));
				const FVector2D Sz = P.Measure(N, static_cast<float>(L.LabelPx) * 1.15f);
				P.Put(N, Cream, static_cast<float>(Q.X), static_cast<float>(Q.Y - Sz.Y * 0.5), static_cast<float>(L.LabelPx) * 1.15f, 0.5f, false);
			}
		}
		// the speed limit of the vehicle (the governor) as a red mark on the scale: the needle stops there
		if (Spec && Spec->GovernorKmh > 0.f)
		{
			const double Lim = bMph ? Spec->GovernorKmh * 0.621371 : Spec->GovernorKmh;
			P.Arc(Cx, Cy, R - 10.f * S, static_cast<float>(Cl::NeedleAngle(Lim, 0.0, SpeedScale.Max)), 120.f, 5.f * S, P.Tint(HtsUiStyle::Red(), 0.9f));
		}
		P.Needle(Cx, Cy, R - 14.f * S, static_cast<float>(Cl::NeedleAngle(SpeedNeedleV, 0.0, SpeedScale.Max)), 4.5f * S, P.Tint(HtsUiStyle::Marigold()));
		// the digital speed and its unit
		const FHudText Num = P.Plain(FString::FromInt(FMath::RoundToInt(static_cast<float>(SpeedShown))));
		P.Put(Num, Cream, Cx, static_cast<float>(L.SpeedBox.Y), static_cast<float>(L.SpeedPx), 0.5f);
		P.Put(P.Text(bMph ? "hud.unit.mph" : "hud.unit.kmh", "", bMph ? "mph" : "km/h"), Muted, Cx, static_cast<float>(L.SpeedBox.Y + L.SpeedBox.H) + 2.f * S, static_cast<float>(L.LabelPx), 0.5f, false);
		// the gear (D3 / M3 / N / R) with AUTO / MANUAL, and the transfer range
		P.Box(static_cast<float>(L.GearBox.X), static_cast<float>(L.GearBox.Y), static_cast<float>(L.GearBox.W), static_cast<float>(L.GearBox.H), P.Tint(HtsUiStyle::Panel(), 0.9f));
		P.Frame(static_cast<float>(L.GearBox.X), static_cast<float>(L.GearBox.Y), static_cast<float>(L.GearBox.W), static_cast<float>(L.GearBox.H), 1.5f * S, Accent);
		const std::string GearStr = Cl::GearText(bWaiting ? 0 : O.Gear, Truck->IsAutomatic());
		P.Put(P.Plain(UTF8_TO_TCHAR(GearStr.c_str())), Cream, static_cast<float>(L.GearBox.X + L.GearBox.W * 0.5), static_cast<float>(L.GearBox.Y + 2.f * S), static_cast<float>(L.GearPx), 0.5f);
		P.Put(P.Text(Truck->GetGearboxMode() == HtsVeh::Ignition::Mode::Automatic ? "hud.gear.auto" : (Truck->GetGearboxMode() == HtsVeh::Ignition::Mode::PureReal ? "hud.gear.real" : "hud.gear.manual"), "", Truck->GetGearboxMode() == HtsVeh::Ignition::Mode::Automatic ? "AUTO" : (Truck->GetGearboxMode() == HtsVeh::Ignition::Mode::PureReal ? "REAL" : "MANUAL")), Muted, static_cast<float>(L.GearBox.X + L.GearBox.W * 0.5), static_cast<float>(L.GearBox.Y + L.GearBox.H - L.LabelPx * 1.05), static_cast<float>(L.LabelPx) * 0.85f, 0.5f, false);
		P.Box(static_cast<float>(L.RangeBox.X), static_cast<float>(L.RangeBox.Y), static_cast<float>(L.RangeBox.W), static_cast<float>(L.RangeBox.H), Rg.bAmber ? P.Tint(HtsUiStyle::Marigold(), 0.95f) : P.Tint(HtsUiStyle::Panel(), 0.9f));
		P.Put(P.Text(Rg.bLow ? HtsVeh::Range::LowKey : HtsVeh::Range::HighKey, "", Rg.bLow ? "L" : "H"), Rg.bAmber ? P.Tint(HtsUiStyle::Ink(), 1.f) : Cream, static_cast<float>(L.RangeBox.X + L.RangeBox.W * 0.5), static_cast<float>(L.RangeBox.Y + 2.f * S), static_cast<float>(L.GearPx), 0.5f, !Rg.bAmber);
		P.Put(P.Text(HtsVeh::Range::LabelKey, "", "RANGE"), Muted, static_cast<float>(L.RangeBox.X + L.RangeBox.W * 0.5), static_cast<float>(L.RangeBox.Y + L.RangeBox.H - L.LabelPx * 1.05), static_cast<float>(L.LabelPx) * 0.7f, 0.5f, false);
		// the indicator arrows at the top of the dial
		const HtsVeh::PlayerSignals& Sg = Truck->GetSignals();
		const bool bBlink = Cl::IndicatorOn(Now);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const bool bOn = Sg.bHazards || Sg.Indicator == Side;
			const float Ax = Cx + Side * 0.62f * R, Ay = Cy - 0.78f * R, W = 15.f * S, H = 11.f * S;
			const FLinearColor C = (bOn && bBlink) ? P.Tint(HtsUiStyle::Leaf()) : P.Tint(HtsUiStyle::Muted(), 0.35f);
			P.Triangle(FVector2D(Ax + Side * W, Ay), FVector2D(Ax - Side * W * 0.3f, Ay - H), FVector2D(Ax - Side * W * 0.3f, Ay + H), C);
		}
	}

	// ---- the tachometer with the real bands of the engine
	if (!bNoDials)
	{
		const float Cx = static_cast<float>(L.Tacho.Cx), Cy = static_cast<float>(L.Tacho.Cy), R = static_cast<float>(L.Tacho.R);
		P.Disc(Cx, Cy, R, Ink);
		P.Arc(Cx, Cy, R - 2.f * S, -120.f, 120.f, 2.5f * S, Muted);
		if (Spec)
		{
			for (const Cl::Band& B : Cl::TachoBands(Spec->IdleRpm, Spec->PeakTorqueRpm, Spec->RatedRpm, Spec->RedlineRpm, RpmScale.Max))
			{
				FLinearColor C = HtsUiStyle::Sky();
				if (B.Kind == Cl::BandKind::Torque) C = HtsUiStyle::Leaf();
				else if (B.Kind == Cl::BandKind::Power) C = HtsUiStyle::Marigold();
				else if (B.Kind == Cl::BandKind::Redline) C = HtsUiStyle::Red();
				P.Arc(Cx, Cy, R - 12.f * S, static_cast<float>(Cl::NeedleAngle(B.From, 0.0, RpmScale.Max)), static_cast<float>(Cl::NeedleAngle(B.To, 0.0, RpmScale.Max)), 7.f * S, P.Tint(C, 0.95f));
			}
		}
		for (const Cl::Tick& T : Cl::Ticks(RpmScale.Max, RpmScale.MajorStep, RpmScale.MinorStep))
		{
			const float Ang = static_cast<float>(Cl::NeedleAngle(T.Value, 0.0, RpmScale.Max));
			P.Radial(Cx, Cy, R - (T.bMajor ? 28.f : 22.f) * S, R - 18.f * S, Ang, (T.bMajor ? 2.5f : 1.2f) * S, T.bMajor ? Cream : Muted);
			if (T.bLabel)
			{
				const Cl::P2 Q = Cl::OnCircle(Cx, Cy, R - 40.f * S, Ang);
				const FHudText N = P.Plain(FString::FromInt(FMath::RoundToInt(static_cast<float>(T.Value / 100.0))));
				const FVector2D Sz = P.Measure(N, static_cast<float>(L.LabelPx));
				P.Put(N, Cream, static_cast<float>(Q.X), static_cast<float>(Q.Y - Sz.Y * 0.5), static_cast<float>(L.LabelPx), 0.5f, false);
			}
		}
		P.Needle(Cx, Cy, R - 20.f * S, static_cast<float>(Cl::NeedleAngle(RpmNeedleV, 0.0, RpmScale.Max)), 3.5f * S, Cream);
		P.Put(P.Plain(FString::FromInt(FMath::RoundToInt(static_cast<float>(bWaiting ? 0.0 : O.EngineRpm) / 10.f) * 10)), Cream, Cx, Cy + 8.f * S, static_cast<float>(L.LabelPx) * 1.3f, 0.5f);
		P.Put(P.Text("hud.rpm", "", "RPM x100"), Muted, Cx, Cy + 29.f * S, static_cast<float>(L.LabelPx) * 0.8f, 0.5f, false);
	}

	// ---- the plain digital readout (the "minimal" HUD of the settings): one large speed number with its unit and the gear, no dials
	if (bMinimal)
	{
		const float Cx = static_cast<float>(L.Speedo.Cx), Cy = static_cast<float>(L.Speedo.Cy), R = static_cast<float>(L.Speedo.R);
		const float W = R * 1.5f, H = R * 1.15f;
		P.Box(Cx - W * 0.5f, Cy - H * 0.5f, W, H, Ink);
		P.Box(Cx - W * 0.5f, Cy - H * 0.5f, W, 5.f * S, Accent);
		const FHudText Num = P.Plain(FString::FromInt(FMath::RoundToInt(static_cast<float>(SpeedShown))));
		P.Put(Num, Cream, Cx, Cy - H * 0.5f + 14.f * S, static_cast<float>(L.SpeedPx) * 1.5f, 0.5f);
		P.Put(P.Text(bMph ? "hud.unit.mph" : "hud.unit.kmh", "", bMph ? "mph" : "km/h"), Muted, Cx - W * 0.25f, Cy + H * 0.5f - 34.f * S, static_cast<float>(L.LabelPx) * 1.1f, 0.5f, false);
		P.Put(P.Plain(UTF8_TO_TCHAR(Cl::GearText(bWaiting ? 0 : O.Gear, Truck->IsAutomatic()).c_str())), Cream, Cx + W * 0.25f, Cy + H * 0.5f - 40.f * S, static_cast<float>(L.GearPx), 0.5f);
		const HtsVeh::PlayerSignals& Sg = Truck->GetSignals();
		const bool bBlink = Cl::IndicatorOn(Now);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const bool bOn = Sg.bHazards || Sg.Indicator == Side;
			const float Ax = Cx + Side * (W * 0.5f + 20.f * S), Ay = Cy - H * 0.2f, Aw = 15.f * S, Ah = 11.f * S;
			P.Triangle(FVector2D(Ax + Side * Aw, Ay), FVector2D(Ax - Side * Aw * 0.3f, Ay - Ah), FVector2D(Ax - Side * Aw * 0.3f, Ay + Ah), (bOn && bBlink) ? P.Tint(HtsUiStyle::Leaf()) : P.Tint(HtsUiStyle::Muted(), 0.35f));
		}
	}

	// ---- the cab view: a small chip at the bottom right with the speed, its unit and the gear (the cab's own gauges show the rest)
	if (bCab)
	{
		const float W = 150.f * S, H = 58.f * S, X = static_cast<float>(Canvas->ClipX) - W - 24.f * S, Y = static_cast<float>(Canvas->ClipY) - H - 60.f * S;
		P.Box(X, Y, W, H, P.PanelColour(0.72f));
		P.Box(X, Y, 4.f * S, H, Accent);
		P.Put(P.Plain(FString::FromInt(FMath::RoundToInt(static_cast<float>(SpeedShown)))), Cream, X + 58.f * S, Y + 4.f * S, 34.f * S, 1.f, false);
		P.Put(P.Text(bMph ? "hud.unit.mph" : "hud.unit.kmh", "", bMph ? "mph" : "km/h"), Muted, X + 62.f * S, Y + 22.f * S, static_cast<float>(L.LabelPx) * 0.85f, 0.f, false);
		P.Put(P.Plain(UTF8_TO_TCHAR(Cl::GearText(bWaiting ? 0 : O.Gear, Truck->IsAutomatic()).c_str())), Cream, X + W - 14.f * S, Y + 6.f * S, 30.f * S, 1.f, false);
		{
			// why the box holds or drops a gear: HOLD (grade hold), KICKDOWN, ENG BRAKE, a small tag left of the gear (producer 2026-10-28: "D6 AUTOMATIC" at 23 km/h on a climb says nothing)
			Cl::GearFlagIn Fi;
			Fi.bAutomatic = Truck->IsAutomatic();
			Fi.bEngineBrake = O.bEngineBrake;
			Fi.bHold = O.bGradeHold;                                          // the automatic holds its gear on a climb (latched 1 s by the sim)
			Fi.bKickdown = O.bKickdown;                                       // a kickdown in the last second
			const Cl::GearFlag Flag = Cl::GearFlagOf(Fi);
			if (Flag != Cl::GearFlag::None)
			{
				const FHudText Gear = P.Plain(UTF8_TO_TCHAR(Cl::GearText(bWaiting ? 0 : O.Gear, Truck->IsAutomatic()).c_str()));
				const FHudText Tag = P.Text(Cl::GearFlagKey(Flag), "", Cl::GearFlagEnglish(Flag));
				const float TagPx = static_cast<float>(L.LabelPx) * 0.8f;
				const FVector2D TagSz = P.Measure(Tag, TagPx);
				const float Right = X + W - 14.f * S - static_cast<float>(P.Measure(Gear, 30.f * S).X) - 10.f * S;
				P.Box(Right - static_cast<float>(TagSz.X) - 10.f * S, Y + 10.f * S, static_cast<float>(TagSz.X) + 12.f * S, static_cast<float>(TagSz.Y) + 6.f * S, P.Tint(HtsUiStyle::Marigold(), 0.9f));
				P.Put(Tag, P.Tint(HtsUiStyle::Ink(), 1.f), Right - 4.f * S, Y + 13.f * S, TagPx, 1.f, false);
			}
		}
		{
			// the indicator and hazard arrows above the chip (the model's own lamps cannot be driven yet): green, blinking at 1.5 Hz with the stalk (the keys Z / X / V)
			const HtsVeh::PlayerSignals& Sg = Truck->GetSignals();
			const bool bBlink = Cl::IndicatorOn(Now);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const bool bOn = Sg.bHazards || Sg.Indicator == Side;
				const float Ax = X + W * (Side < 0 ? 0.3f : 0.7f), Ay = Y - 12.f * S, Aw = 13.f * S, Ah = 9.f * S;
				P.Triangle(FVector2D(Ax + Side * Aw, Ay), FVector2D(Ax - Side * Aw * 0.3f, Ay - Ah), FVector2D(Ax - Side * Aw * 0.3f, Ay + Ah), (bOn && bBlink) ? P.Tint(HtsUiStyle::Leaf()) : P.Tint(HtsUiStyle::Muted(), 0.5f));
			}
		}
		P.Put(P.Text(HtsVeh::Ignition::ModeChipKey(Truck->GetGearboxMode()), "", HtsVeh::Ignition::ModeChipEnglish(Truck->GetGearboxMode())), Muted, X + W - 14.f * S, Y + 38.f * S, static_cast<float>(L.LabelPx) * 0.8f, 1.f, false);          // the transmission mode: AUTO / MAN / REAL
	}

	// ---- the small gauges: air pressure, brake temperature, fuel (only what the vehicle and the game really know)
	if (!bNoDials)
	{
		auto SmallGauge = [&](const Cl::Circle& C, double Value, double Max, double RedBelow, double AmberFrom, double RedFrom, const FHudText& Label, const FString& Num)
		{
			const float Cx = static_cast<float>(C.Cx), Cy = static_cast<float>(C.Cy), R = static_cast<float>(C.R);
			P.Disc(Cx, Cy, R, Ink);
			if (RedBelow > 0.0) P.Arc(Cx, Cy, R - 5.f * S, -120.f, static_cast<float>(Cl::NeedleAngle(RedBelow, 0.0, Max)), 5.f * S, P.Tint(HtsUiStyle::Red(), 0.95f));
			if (AmberFrom > 0.0) P.Arc(Cx, Cy, R - 5.f * S, static_cast<float>(Cl::NeedleAngle(AmberFrom, 0.0, Max)), static_cast<float>(Cl::NeedleAngle(RedFrom, 0.0, Max)), 5.f * S, P.Tint(HtsUiStyle::Marigold(), 0.95f));
			if (RedFrom > 0.0) P.Arc(Cx, Cy, R - 5.f * S, static_cast<float>(Cl::NeedleAngle(RedFrom, 0.0, Max)), 120.f, 5.f * S, P.Tint(HtsUiStyle::Red(), 0.95f));
			P.Arc(Cx, Cy, R - 1.5f * S, -120.f, 120.f, 1.5f * S, Muted);
			P.Needle(Cx, Cy, R - 8.f * S, static_cast<float>(Cl::NeedleAngle(Value, 0.0, Max)), 2.4f * S, Cream);
			P.Put(Label, Muted, Cx, Cy + 7.f * S, static_cast<float>(L.LabelPx) * 0.75f, 0.5f, false);
			P.Put(P.Plain(Num), Cream, Cx, Cy + 7.f * S + static_cast<float>(L.LabelPx) * 0.8f, static_cast<float>(L.LabelPx) * 0.95f, 0.5f, false);
		};
		SmallGauge(L.Air, AirNeedleV, Cl::AirScaleMax(), Cl::AirRedBelow(), -1.0, -1.0, P.Text("hud.air", "", "AIR"), FString::Printf(TEXT("%.1f"), bWaiting ? 0.f : O.AirBar));
		SmallGauge(L.BrakeTemp, TempNeedleV, Cl::BrakeTempScaleMax(), -1.0, Cl::BrakeTempAmberFrom(), Cl::BrakeTempRedFrom(), P.Text("hud.brake_temp", "", "BRAKES"), FString::Printf(TEXT("%.0f°"), bWaiting ? 0.f : O.BrakeTempMax));
		const UHtsEconomySubsystem* Eco = UHtsEconomySubsystem::Get(this);
		if (Eco && Eco->TankCapacity() > 0.0)
		{
			const double Frac = Cl::Fraction(Eco->TankLitres(), Eco->TankCapacity());
			SmallGauge(L.Fuel, Frac, 1.0, Cl::FuelRedBelow(), -1.0, -1.0, P.Text("hud.fuel", "", "FUEL"), FString::Printf(TEXT("%.0f%%"), Frac * 100.0));
		}
	}

	// ---- the lamps (real states only) in a strip above the cluster
	{
		Cl::LampInputs In;
		In.bEngineOff = !Truck->IsEngineRunning() && !Truck->IsEngineCranking();
		In.bParkingBrake = Truck->IsParkingBrakeOn();
		const HtsVeh::AirAlert::Out& Al = Truck->GetAirAlert();
		In.bSpringBrakes = Al.bSpring;
		In.bLowAir = Al.bLow;
		In.bTraction = O.TractionControl < 0.9f;
		In.bWheelspin = O.bWheelspin;
		In.bDiffLock = O.bDiffLockIn || O.bInterAxleLockIn;                 // the dog clutches are really in
		In.bExhaust = Truck->IsExhaustBrakeOn();
		In.LightsLevel = Truck->GetSignals().Headlights;
		float X = static_cast<float>(L.LampStrip.X);
		const float Y = static_cast<float>(L.LampStrip.Y), H = static_cast<float>(L.LampStrip.H);
		const float Right = static_cast<float>(L.LampStrip.X + L.LampStrip.W);
		for (const Cl::Lamp& Lp : Cl::Lamps(In))
		{
			if (bNoDials && Lp.Colour != Cl::LampColour::Red) continue;
			const FHudText T = P.Text(Lp.Key, "", Lp.English);
			const float TH = static_cast<float>(L.LabelPx) * 0.95f;
			const FVector2D Sz = P.Measure(T, TH);
			const float W = static_cast<float>(Sz.X) + 22.f * S;
			if (X + W > Right) break;
			const bool bFlash = Lp.Id == Cl::LampId::LowAir && !Al.bFlashOn;                       // the LOW AIR lamp flashes with its warning
			const FLinearColor C = LampColour(Lp.Colour);
			P.Box(X, Y, W, H, P.Tint(C, bFlash ? 0.25f : 0.95f));
			P.Put(T, Lp.Colour == Cl::LampColour::Amber || Lp.Colour == Cl::LampColour::Green ? P.Tint(HtsUiStyle::Ink(), 1.f) : P.Tint(FLinearColor::White), X + W * 0.5f, Y + (H - TH) * 0.5f - 1.f, TH, 0.5f, false);
			X += W + 8.f * S;
		}
	}

	// ---- the top right: cargo, grade
	if (!bMinimal)
	{
		const float X = static_cast<float>(L.Cargo.X), Y = static_cast<float>(L.Cargo.Y), W = static_cast<float>(L.Cargo.W), H = static_cast<float>(L.Cargo.H);
		P.Box(X, Y, W, H, Ink);
		P.Box(X, Y, 5.f * S, H, Accent);
		const float TH = static_cast<float>(L.LabelPx) * 1.15f;
		P.Put(P.Text("hud.cargo", "", "CARGO"), Muted, X + 16.f * S, Y + 8.f * S, static_cast<float>(L.LabelPx) * 0.85f, 0.f, false);
		const std::string Tonnes = TCHAR_TO_UTF8(*FString::Printf(TEXT("%.1f"), Truck->GetCargoTonnes()));
		P.Put(P.Text("hud.tonnes", Tonnes, Tonnes + " t"), Cream, X + W - 14.f * S, Y + 8.f * S, TH, 1.f);
		const FHudText GradeLabel = P.Text("hud.grade", "", "GRADE");
		P.Put(GradeLabel, Muted, X + 16.f * S, Y + H - TH - 8.f * S, static_cast<float>(L.LabelPx) * 0.85f, 0.f, false);
		P.Put(P.Plain(FString::Printf(TEXT("%+.0f %%"), bWaiting ? 0.f : O.GradePct)), Cream, X + W - 14.f * S, Y + H - TH - 10.f * S, TH, 1.f);
	}
	// the job: time left (red when late) and the distance to the destination, from the economy (real km = game metres x 19 / 1000)
	if (!bMinimal && Ui && Ui->IsReady())
	{
		const UHtsEconomySubsystem* Eco = UHtsEconomySubsystem::Get(this);
		if (Eco && Eco->HasAcceptedJob())
		{
			const float X = static_cast<float>(L.Cargo.X), W = static_cast<float>(L.Cargo.W), Y = static_cast<float>(L.Cargo.Y + L.Cargo.H) + 6.f * S, H = 34.f * S;
			const double Min = Eco->MinutesLeft();
			// by road when the minimap has the route of this job (drawn last frame), else the straight line
			double LeftM = Eco->DistanceToDestinationM();
			const auto& Run = Eco->GetCareer().Active.Spec;
			if (MapRoute.bOk && MapRouteKey == UTF8_TO_TCHAR((Run.From + ">" + Run.To).c_str()))
			{
				const FVector At = Truck->GetActorLocation() / 100.0;
				LeftM = HtsVeh::MiniMap::RemainingM(MapRoute.Pts, At.X, At.Y);
			}
			const FString Line = Ui->Duration(FMath::Abs(Min)) + TEXT("   ") + Ui->Km(LeftM * Eco->MapScale() / 1000.0);
			P.Box(X, Y, W, H, Ink);
			P.Box(X, Y, 5.f * S, H, Min < 0.0 ? P.Tint(HtsUiStyle::Red()) : Accent);
			P.Put(P.Text("hud.eta", "", "ARRIVAL"), Muted, X + 16.f * S, Y + 8.f * S, static_cast<float>(L.LabelPx) * 0.85f, 0.f, false);
			P.Put(P.Plain(Line), Min < 0.0 ? P.Tint(HtsUiStyle::Red()) : Cream, X + W - 14.f * S, Y + 6.f * S, static_cast<float>(L.LabelPx) * 1.05f, 1.f);
		}
	}

	// the wallet: the career's balance under the cargo (and the job line), like the money in ETS2's top bar; red when the career owes money
	if (!bMinimal)
	{
		const UHtsEconomySubsystem* Eco = UHtsEconomySubsystem::Get(this);
		const HtsVeh::TollHud::Chip Chip = HtsVeh::TollHud::WalletChip(Eco && Eco->HasCareer(), Eco ? Eco->Balance() : 0.0);
		if (Chip.bShown)
		{
			const bool bJobLine = Ui && Ui->IsReady() && Eco->HasAcceptedJob();
			const float X = static_cast<float>(L.Cargo.X), W = static_cast<float>(L.Cargo.W), H = 34.f * S;
			const float Y = static_cast<float>(L.Cargo.Y + L.Cargo.H) + 6.f * S + (bJobLine ? H + 6.f * S : 0.f);
			const FLinearColor C = Chip.bRed ? P.Tint(HtsUiStyle::Red()) : Cream;
			P.Box(X, Y, W, H, Ink);
			P.Box(X, Y, 5.f * S, H, Chip.bRed ? P.Tint(HtsUiStyle::Red()) : Accent);
			P.Put(P.Text("hud.wallet_label", "", "WALLET"), Muted, X + 16.f * S, Y + 8.f * S, static_cast<float>(L.LabelPx) * 0.85f, 0.f, false);
			P.Put(P.Text(Chip.Key, Ui && Ui->IsReady() ? std::string(TCHAR_TO_UTF8(*Ui->Rupees(Chip.Num))) : Chip.Amount, Chip.English), C, X + W - 14.f * S, Y + 6.f * S, static_cast<float>(L.LabelPx) * 1.05f, 1.f);
		}
	}

	// ------------------------------------------------------------------------------------------------------ the mini map (bottom left; heading up; the zoom widens with speed; Tab: tap = show / hide, hold = big)
	{
		const double MapT0 = FPlatformTime::Seconds();
		if (!bMapLoadTried)
		{
			bMapLoadTried = true;
			TArray<uint8> Bytes;
			// the road file of the loaded map (Kumaon: minimap_roads.bin; the 1:1 corridor: minimap_roads_<map>.bin); a map without one has no minimap (logged below)
			const FString MapName = GetWorld() ? UWorld::RemovePIEPrefix(GetWorld()->GetMapName()) : FString();
			const FString File = UTF8_TO_TCHAR(HtsVeh::MiniMap::FileForMap(TCHAR_TO_UTF8(*MapName)).c_str());
			const FString Path = FPaths::ProjectDir() / TEXT("Data/Map") / File;
			TSharedPtr<HtsVeh::MiniMap::Data> Loaded = MakeShared<HtsVeh::MiniMap::Data>();
			std::string Err = File.IsEmpty() ? std::string("the map name has no road file") : std::string();
			if (!File.IsEmpty() && FFileHelper::LoadFileToArray(Bytes, *Path) && HtsVeh::MiniMap::Parse(Bytes.GetData(), static_cast<size_t>(Bytes.Num()), *Loaded, Err)) MapData = Loaded;
			else UE_LOG(LogTemp, Warning, TEXT("HtsHUD: no mini map road file (%s): %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		}
		MapKeyState.Update(Truck->IsMiniMapKeyDown(), Dt);
		if (MapData.IsValid() && !bWaiting && (MapKeyState.bVisible || MapKeyState.bBig))
		{
			namespace Mm = HtsVeh::MiniMap;
			const bool bBig = MapKeyState.bBig;
			const Cl::Circle& C = bBig ? L.MapBig : L.MiniMap;
			const FVector Loc = Truck->GetActorLocation() * 0.01;
			if (!bMapZoomInit) { MapZoom.Reset(Mm::ZoomRadiusM(0.0)); bMapZoomInit = true; }
			const double Radius = MapZoom.Update(Mm::ZoomRadiusM(O.SpeedMs) * (bBig ? 2.2 : 1.0), Dt);
			Mm::View V;
			if (!bMapHeadingInit) { MapHeading.Reset(Truck->GetActorRotation().Yaw); bMapHeadingInit = true; }
			V.Px = Loc.X; V.Py = Loc.Y; V.HeadingDeg = MapHeading.Update(Truck->GetActorRotation().Yaw, Dt); V.RadiusM = Radius;     // the map turns smoothly
			V.Cx = C.Cx; V.Cy = C.Cy + 0.30 * C.R; V.RadiusPx = C.R * 1.1;                  // the truck sits low in the panel: more road ahead than behind
			const float Cx = static_cast<float>(C.Cx), Cy = static_cast<float>(C.Cy), R = static_cast<float>(C.R);
			// the roads near the truck, by class, when the truck has moved or the zoom has changed
			if (std::hypot(Loc.X - MapQx, Loc.Y - MapQy) > 40.0 || Radius > MapQr * 1.15 || Radius < MapQr * 0.8)
			{
				MapData->Query(Loc.X, Loc.Y, Radius * 1.9, MapVisible);
				for (auto& B : MapBuckets) B.clear();
				for (int Id : MapVisible) MapBuckets[FMath::Min<int>(MapData->Roads[static_cast<size_t>(Id)].Cls, 5)].push_back(Id);
				MapQx = Loc.X; MapQy = Loc.Y; MapQr = Radius;
			}
			// the panel: a dark rounded square with a thin frame and a soft shadow (ETS2 / GPS look); roads, route and arrows are clipped to its inside
			namespace Ms = HtsVeh::MapStyle;
			auto Col = [&P](const Ms::Rgb& C, float A = 1.f) { return P.Tint(FLinearColor(static_cast<float>(C.R), static_cast<float>(C.G), static_cast<float>(C.B), 1.f), A); };
			const float Px0 = Cx - R, Py0 = Cy - R, Pw = 2.f * R, Rc = 10.f * S;                // panel box and the corner radius
			auto RoundedFill = [&P](float X, float Y, float W, float H, float Rad, const FLinearColor& Colour)
			{
				P.Box(X + Rad, Y, W - 2.f * Rad, H, Colour);
				P.Box(X, Y + Rad, Rad, H - 2.f * Rad, Colour);
				P.Box(X + W - Rad, Y + Rad, Rad, H - 2.f * Rad, Colour);
				P.Disc(X + Rad, Y + Rad, Rad, Colour); P.Disc(X + W - Rad, Y + Rad, Rad, Colour); P.Disc(X + Rad, Y + H - Rad, Rad, Colour); P.Disc(X + W - Rad, Y + H - Rad, Rad, Colour);
			};
			RoundedFill(Px0 + 3.f * S, Py0 + 4.f * S, Pw, Pw, Rc, P.Tint(FLinearColor::Black, 0.35f));                                   // the shadow
			RoundedFill(Px0 - 1.5f * S, Py0 - 1.5f * S, Pw + 3.f * S, Pw + 3.f * S, Rc + 1.5f * S, P.Tint(FLinearColor(0.55f, 0.58f, 0.64f, 1.f), 0.85f));        // the thin frame
			RoundedFill(Px0, Py0, Pw, Pw, Rc, P.Tint(FLinearColor(0.055f, 0.062f, 0.078f, 1.f), bContrast ? 0.98f : 0.93f));             // the land
			const double ClipX0 = Px0 + 1.0, ClipY0 = Py0 + 1.0, ClipX1 = Px0 + Pw - 1.0, ClipY1 = Py0 + Pw - 1.0;
			const double TiltF = Ms::TiltFactor(CVarHtsMapTilt.GetValueOnGameThread() != 0);
			auto ToPanel = [&](double Wx, double Wy)
			{
				Cl::P2 Q = Mm::WorldToMap(V, Wx, Wy);
				Q.Y = Ms::TiltY(Q.Y, V.Cy, TiltF);
				return Q;
			};
			auto Seg = [&](const Cl::P2& A0, const Cl::P2& B0, const FLinearColor& Colour, float Thick)
			{
				Cl::P2 A, B;
				if (!Ms::ClipToRect(A0, B0, ClipX0, ClipY0, ClipX1, ClipY1, A, B)) return false;
				DrawLine(static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(B.X), static_cast<float>(B.Y), Colour, Thick);
				return true;
			};
			// the roads, class by class from the smallest: a dark casing under the main roads, then the fill; a budget of segments keeps the frame cost down
			const int32 ClassLimit = FMath::Min(5, Mm::ClassLimitForRadius(Radius));
			const double Ppm = V.RadiusPx / Radius;                                          // pixels per metre
			int32 Segments = 0;
			const int32 Budget = bBig ? 4600 : 2600;
			for (int32 Cls = ClassLimit; Cls >= 0 && Segments < Budget; --Cls)
			{
				const Ms::RoadLook Look = Ms::RoadLookFor(Cls);
				const float CAlpha = Cls <= 3 ? 1.f : (Cls == 4 ? 0.85f : 0.7f);
				for (int Pass = Look.bCasing ? 0 : 1; Pass < 2; ++Pass)
				{
					for (int Id : MapBuckets[Cls])
					{
						const Mm::Road& Rd = MapData->Roads[static_cast<size_t>(Id)];
						const float Fill = static_cast<float>(FMath::Clamp(Rd.WidthM * Ppm * 1.1, 1.3 * S, 6.5 * S) * Look.WidthScale);
						const float Th = Pass == 0 ? Fill + 2.6f * S : Fill;
						const FLinearColor Colour = Pass == 0 ? Col(Look.Casing, CAlpha) : Col(Look.Fill, CAlpha);
						Cl::P2 Prev = ToPanel(Rd.X[0], Rd.Y[0]);
						for (size_t K = 1; K < Rd.X.size(); ++K)
						{
							const Cl::P2 Cur = ToPanel(Rd.X[K], Rd.Y[K]);
							if (Seg(Prev, Cur, Colour, Th) && ++Segments >= Budget) break;
							Prev = Cur;
						}
						if (Segments >= Budget) break;
					}
				}
			}
			MapSegments = Segments;
			// the job: the route (once per job, from its start place to its destination) as a bright line with arrow chevrons, the destination pin and the distance chip
			float ChipKm = -1.f;
			if (Ui && Ui->IsReady())
			{
				const UHtsEconomySubsystem* Eco = UHtsEconomySubsystem::Get(this);
				if (Eco && Eco->HasAcceptedJob())
				{
					const auto& JobSpec = Eco->GetCareer().Active.Spec;
					const HtsJobs::Yard* To = Eco->Data().FindYard(JobSpec.To);
					const HtsJobs::Yard* From = Eco->Data().FindYard(JobSpec.From);
					const FString Key = UTF8_TO_TCHAR((JobSpec.From + ">" + JobSpec.To).c_str());
					if (To && Key != MapRouteKey)
					{
						MapRouteKey = Key;
						MapRoute = Mm::FindRoute(*MapData, Cl::P2{ From ? From->X : Loc.X, From ? From->Y : Loc.Y }, Cl::P2{ To->X, To->Y }, 300.0);
					}
					const double Left = MapRoute.bOk ? Mm::RemainingM(MapRoute.Pts, Loc.X, Loc.Y) : Eco->DistanceToDestinationM();
					if (Left >= 0.0) ChipKm = static_cast<float>(Left / 1000.0);
					if (MapRoute.bOk)
					{
						std::vector<Cl::P2> Screen;
						Screen.reserve(MapRoute.Pts.size());
						for (const auto& Pt : MapRoute.Pts) Screen.push_back(ToPanel(Pt.X, Pt.Y));
						for (int Pass = 0; Pass < 2; ++Pass)
							for (size_t K = 1; K < Screen.size(); ++K) Seg(Screen[K - 1], Screen[K], Pass == 0 ? Col(Ms::RouteCasing(), 0.95f) : Col(Ms::RouteColour(), 1.f), (Pass == 0 ? 9.f : 5.5f) * S);
						MapChevronPhase = FMath::Fmod(MapChevronPhase + 26.f * S * Dt, 34.f * S);
						for (const Ms::Chevron& Ch : Ms::ChevronsAlong(Screen, 34.0 * S, MapChevronPhase, 60))
						{
							if (Ch.X < ClipX0 + 6.0 || Ch.X > ClipX1 - 6.0 || Ch.Y < ClipY0 + 6.0 || Ch.Y > ClipY1 - 6.0) continue;
							const float Ca = static_cast<float>(Ch.AngleRad), Len = 4.5f * S;
							const FVector2D Tip(Ch.X + FMath::Cos(Ca) * Len, Ch.Y + FMath::Sin(Ca) * Len);
							const FVector2D W1(Ch.X + FMath::Cos(Ca + 2.4f) * Len, Ch.Y + FMath::Sin(Ca + 2.4f) * Len), W2(Ch.X + FMath::Cos(Ca - 2.4f) * Len, Ch.Y + FMath::Sin(Ca - 2.4f) * Len);
							DrawLine(static_cast<float>(W1.X), static_cast<float>(W1.Y), static_cast<float>(Tip.X), static_cast<float>(Tip.Y), P.Tint(FLinearColor::White, 0.95f), 2.f * S);
							DrawLine(static_cast<float>(W2.X), static_cast<float>(W2.Y), static_cast<float>(Tip.X), static_cast<float>(Tip.Y), P.Tint(FLinearColor::White, 0.95f), 2.f * S);
						}
					}
					if (To)
					{
						// the destination: a pin when it is on the map, else an arrow at the edge of the panel that points out towards it
						const Cl::P2 D = ToPanel(To->X, To->Y);
						const Cl::P2 Me{ V.Cx, V.Cy };
						const FLinearColor Red = P.Tint(HtsUiStyle::Red());
						const double Inset = 12.0 * S;
						if (D.X > ClipX0 + Inset && D.X < ClipX1 - Inset && D.Y > ClipY0 + Inset && D.Y < ClipY1 - Inset)
						{
							const float Dx = static_cast<float>(D.X), Dy = static_cast<float>(D.Y), Sz = 8.f * S;
							P.Disc(Dx, Dy - Sz * 1.6f, Sz, Red);
							P.Triangle(FVector2D(Dx - Sz * 0.85f, Dy - Sz * 1.2f), FVector2D(Dx + Sz * 0.85f, Dy - Sz * 1.2f), FVector2D(Dx, Dy), Red);
							P.Disc(Dx, Dy - Sz * 1.6f, Sz * 0.4f, P.Tint(FLinearColor::White));
						}
						else
						{
							Cl::P2 A, B;
							if (Ms::ClipToRect(Me, D, ClipX0 + Inset, ClipY0 + Inset, ClipX1 - Inset, ClipY1 - Inset, A, B))
							{
								const float Ang = FMath::Atan2(static_cast<float>(D.Y - Me.Y), static_cast<float>(D.X - Me.X)), Sz = 8.f * S;
								const float Dx = static_cast<float>(B.X), Dy = static_cast<float>(B.Y);
								const FVector2D Tip(Dx + FMath::Cos(Ang) * Sz, Dy + FMath::Sin(Ang) * Sz), L1(Dx + FMath::Cos(Ang + 2.3f) * Sz, Dy + FMath::Sin(Ang + 2.3f) * Sz), L2(Dx + FMath::Cos(Ang - 2.3f) * Sz, Dy + FMath::Sin(Ang - 2.3f) * Sz);
								P.Triangle(Tip, L1, L2, Red);
							}
						}
					}
				}
			}
			// the player: an arrow in the vehicle position, fixed, pointing up (the map turns, not the arrow), with a soft glow and a light outline
			{
				const float Vx = static_cast<float>(V.Cx), Vy = static_cast<float>(V.Cy), Sz = (bBig ? 12.f : 9.f) * S;
				const FLinearColor Glow = HtsUiStyle::Marigold();
				P.Disc(Vx, Vy, Sz * 2.6f, P.Tint(Glow, 0.10f));
				P.Disc(Vx, Vy, Sz * 2.0f, P.Tint(Glow, 0.14f));
				P.Disc(Vx, Vy, Sz * 1.5f, P.Tint(Glow, 0.20f));
				auto Arrow = [&](float K, const FLinearColor& Colour)
				{
					const FVector2D Tip(Vx, Vy - Sz * 1.5f * K), L(Vx - Sz * K, Vy + Sz * K), Rr(Vx + Sz * K, Vy + Sz * K), Notch(Vx, Vy + Sz * 0.45f * K);
					P.Triangle(Tip, L, Notch, Colour);
					P.Triangle(Tip, Rr, Notch, Colour);
				};
				Arrow(1.22f, P.Tint(FLinearColor::White, 0.95f));
				Arrow(1.0f, P.Tint(HtsUiStyle::Marigold()));
			}
			// the north marker, the distance chip (top) and the scale bar (bottom left)
			{
				Mm::View Vc = V;
				Vc.Cx = Cx; Vc.Cy = Cy;
				const Cl::P2 N = Mm::NorthMarker(Vc, R * 0.80);
				P.Disc(static_cast<float>(N.X), static_cast<float>(N.Y), 9.f * S, P.Tint(HtsUiStyle::Red(), 0.95f));
				P.Put(P.Plain(TEXT("N")), P.Tint(FLinearColor::White), static_cast<float>(N.X), static_cast<float>(N.Y) - 6.5f * S, 13.f * S, 0.5f, false);
				if (ChipKm >= 0.f)
				{
					const FHudText Dist = P.Plain(Ui->Km(ChipKm));
					const float Th = 15.f * S;
					const FVector2D Sz = P.Measure(Dist, Th);
					const float W = static_cast<float>(Sz.X) + 18.f * S, H = Th + 8.f * S, X = Cx - W * 0.5f, Y = Py0 + 8.f * S;
					RoundedFill(X, Y, W, H, H * 0.5f, P.Tint(FLinearColor(0.02f, 0.03f, 0.04f, 1.f), 0.88f));
					P.Disc(X + 9.f * S, Y + H * 0.5f, 3.2f * S, Col(Ms::RouteColour()));
					P.Put(Dist, P.Tint(HtsUiStyle::Cream()), X + W * 0.5f + 3.f * S, Y + 3.f * S, Th, 0.5f, false);
				}
				const Ms::ScaleBar Bar = Ms::ScaleBarFor(Ppm, Pw * 0.34);
				if (Bar.LengthM > 0.0)
				{
					const float Bx = Px0 + 12.f * S, By = Py0 + Pw - 14.f * S, Bw = static_cast<float>(Bar.Px);
					P.Box(Bx, By, Bw, 2.f * S, P.Tint(HtsUiStyle::Cream(), 0.9f));
					P.Box(Bx, By - 3.f * S, 1.6f * S, 5.f * S, P.Tint(HtsUiStyle::Cream(), 0.9f));
					P.Box(Bx + Bw - 1.6f * S, By - 3.f * S, 1.6f * S, 5.f * S, P.Tint(HtsUiStyle::Cream(), 0.9f));
					P.Put(P.Plain(UTF8_TO_TCHAR(Bar.Label.c_str())), P.Tint(HtsUiStyle::Cream(), 0.9f), Bx, By - 16.f * S, static_cast<float>(L.LabelPx) * 0.85f, 0.f);
				}
			}
		}
		MapMsAcc += (FPlatformTime::Seconds() - MapT0) * 1000.0;
		if (++MapFrames >= 600)
		{
#if !UE_BUILD_SHIPPING
			const_cast<AHtsTruckPawn*>(Truck)->AppendTestLog(FString::Printf(TEXT("MINIMAP %.3f ms a frame over %d frames (%d road segments drawn, %d roads near, radius %.0f m)"), MapMsAcc / MapFrames, MapFrames, MapSegments, static_cast<int32>(MapVisible.size()), MapQr));
#endif
			MapMsAcc = 0.0; MapFrames = 0;
		}
	}

	// ------------------------------------------------------------------------------------------------------ messages
	float PromptY = Canvas->SizeY * 0.17f;
	// a message wider than the window (800 x 600, 720p) gets smaller letters, not a cut-off line (Cl::FitTextPx, Test_Cluster); Extra = the panel's padding
	auto Fit = [&](const FHudText& T, float Px, float Extra) { return static_cast<float>(Cl::FitTextPx(Px, P.Measure(T, Px).X, Canvas->ClipX * 0.94 - Extra)); };
	if (bWaiting)
	{
		const FHudText T = P.Plain(TEXT("loading the ground under the truck ..."));
		const FVector2D Sz = P.Measure(T, 34.f * S);
		P.Box(static_cast<float>((Canvas->SizeX - Sz.X) * 0.5 - 30.f * S), PromptY - 8.f * S, static_cast<float>(Sz.X) + 60.f * S, static_cast<float>(Sz.Y) + 16.f * S, P.PanelColour(0.7f));
		P.Put(T, P.Tint(HtsUiStyle::Marigold()), Canvas->SizeX * 0.5f, PromptY, 34.f * S, 0.5f);
		PromptY += static_cast<float>(Sz.Y) + 30.f * S;
	}
	// the engine is off and the parking brake is on when the level starts: say so, big, in the upper middle of the screen, until the driver has dealt with it
	const HtsVeh::EngineView EngineState = Truck->IsEngineRunning() ? HtsVeh::EngineView::Running : (Truck->IsEngineCranking() ? HtsVeh::EngineView::Cranking : HtsVeh::EngineView::Off);
	HtsVeh::DrivePrompt Prompt = HtsVeh::MakePrompt(EngineState, Truck->IsParkingBrakeOn(), Truck->IsUsingGamepad(), Truck->GetIgnitionHint(), Truck->GetStopProgress());
	if (Ui && Ui->IsReady() && !Truck->IsUsingGamepad())
	{
		// the key the player really has (rebinding in the settings), not the default of the table
		auto Rebound = [&](const char* Action, HtsVeh::Action A, std::string& Arg, std::string& English)
		{
			const HtsVeh::Binding* B = HtsVeh::Find(A);
			const FKey K = Ui->GetEffectiveKey(UTF8_TO_TCHAR(Action), HtsUi::BindSlot::Key1);
			if (!B || !B->Key1 || Arg.empty() || !K.IsValid() || K.GetFName() == FName(B->Key1)) return;
			FString Name = K.GetDisplayName(false).ToString();
			if (Name.Equals(TEXT("Space Bar"), ESearchCase::IgnoreCase)) Name = TEXT("Space");
			const std::string NewArg = TCHAR_TO_UTF8(*Name);
			for (size_t At = English.rfind(Arg); At != std::string::npos; At = At == 0 ? std::string::npos : English.rfind(Arg, At - 1))
			{
				const bool bWordStart = At == 0 || !std::isalnum(static_cast<unsigned char>(English[At - 1])), bWordEnd = At + Arg.size() >= English.size() || !std::isalnum(static_cast<unsigned char>(English[At + Arg.size()]));
				if (bWordStart && bWordEnd) { English.replace(At, Arg.size(), NewArg); break; }
			}
			Arg = NewArg;
		};
		Rebound("Ignition", HtsVeh::Action::Ignition, Prompt.EngineArg, Prompt.Engine);
		Rebound("Clutch", HtsVeh::Action::Clutch, Prompt.EngineArg2, Prompt.Engine);
		Rebound("ParkingBrake", HtsVeh::Action::ParkingBrake, Prompt.BrakeArg, Prompt.Brake);
	}
	if (!bWaiting)
	{
		for (int32 Row = 0; Row < 2; ++Row)
		{
			const std::string& English = Row == 0 ? Prompt.Engine : Prompt.Brake;
			if (English.empty()) continue;
			const FHudText Text = P.Text(Row == 0 ? Prompt.EngineKey : Prompt.BrakeKey, Row == 0 ? Prompt.EngineArg : Prompt.BrakeArg, English, Row == 0 ? Prompt.EngineArg2 : std::string());
			const float Px = Fit(Text, 44.f * S, 72.f * S);
			const FVector2D Sz = P.Measure(Text, Px);
			const float PX = (Canvas->SizeX - static_cast<float>(Sz.X)) * 0.5f;
			P.Box(PX - 36.f * S, PromptY - 8.f * S, static_cast<float>(Sz.X) + 72.f * S, static_cast<float>(Sz.Y) + 16.f * S, P.PanelColour(0.78f));
			P.Put(Text, P.Tint(HtsUiStyle::Marigold()), PX, PromptY, Px);
			PromptY += static_cast<float>(Sz.Y) + 26.f * S;
		}
		// the transfer range messages: LOW RANGE when the automatic chose it by itself (3 s), STOP TO CHANGE RANGE when a request was refused because the truck rolled (2 s)
		for (int32 Row = 0; Row < 2; ++Row)
		{
			if (!(Row == 0 ? Rg.bAutoMessage : Rg.bRefusedMessage)) continue;
			const FHudText T = Row == 0 ? P.Text(HtsVeh::Range::AutoKey, "", HtsVeh::Range::AutoEnglish) : P.Text(HtsVeh::Range::RefusedKey, "", HtsVeh::Range::RefusedEnglish);
			const float Px = 30.f * S;
			const FVector2D Sz = P.Measure(T, Px);
			const float PX = (Canvas->SizeX - static_cast<float>(Sz.X)) * 0.5f;
			P.Box(PX - 28.f * S, PromptY - 6.f * S, static_cast<float>(Sz.X) + 56.f * S, static_cast<float>(Sz.Y) + 12.f * S, P.PanelColour(0.78f));
			P.Box(PX - 28.f * S, PromptY - 6.f * S, 7.f * S, static_cast<float>(Sz.Y) + 12.f * S, P.Tint(HtsUiStyle::Marigold()));
			P.Put(T, P.Tint(HtsUiStyle::Marigold()), PX, PromptY, Px);
			PromptY += static_cast<float>(Sz.Y) + 18.f * S;
		}
		// a narrow-road meeting only the player can end (traffic Phase 3, UHtsTrafficSubsystem::GetMeetingHint): REVERSE 60 m TO THE PASSING PLACE with an arrow,
		// or WAIT: ONCOMING TRUCK while the other side makes room (the words and the 5 m rounding: Vehicle/Core/HtsVehMeetingPrompt.h)
		if (const UHtsTrafficSubsystem* MeetTraffic = GetWorld() ? GetWorld()->GetSubsystem<UHtsTrafficSubsystem>() : nullptr)
		{
			const Hts::MeetingDirector::PlayerHint MeetH = MeetTraffic->GetMeetingHint();
			HtsVeh::MeetingPrompt::In MeetIn;
			if (MeetH.bActive) MeetIn.K = MeetH.bBlocked ? HtsVeh::MeetingPrompt::Kind::Blocked : MeetH.bWait ? HtsVeh::MeetingPrompt::Kind::Wait : MeetH.bReverse ? HtsVeh::MeetingPrompt::Kind::Reverse : HtsVeh::MeetingPrompt::Kind::PullAhead;
			MeetIn.Metres = MeetH.Distance;
			MeetIn.O = HtsVeh::MeetingPrompt::OtherOf(MeetH.bOtherHeavy, MeetH.bOtherBus, MeetH.bOtherTwoWheeler);
			const HtsVeh::MeetingPrompt::Out MeetOut = HtsVeh::MeetingPrompt::Make(MeetIn);
			if (MeetOut.bShow)
			{
				const FHudText MeetText = P.Text(MeetOut.Key, MeetOut.Arg, MeetOut.English);
				const float MeetPx = 30.f * S;
				const FVector2D MeetSz = P.Measure(MeetText, MeetPx);
				const float MeetArrowW = MeetOut.Arrow != 0 ? MeetPx * 1.2f : 0.f;
				const float MeetX = (Canvas->SizeX - static_cast<float>(MeetSz.X) + MeetArrowW) * 0.5f;
				P.Box(MeetX - 28.f * S - MeetArrowW, PromptY - 6.f * S, static_cast<float>(MeetSz.X) + 56.f * S + MeetArrowW, static_cast<float>(MeetSz.Y) + 12.f * S, P.PanelColour(0.78f));
				P.Box(MeetX - 28.f * S - MeetArrowW, PromptY - 6.f * S, 7.f * S, static_cast<float>(MeetSz.Y) + 12.f * S, P.Tint(HtsUiStyle::Marigold()));
				if (MeetOut.Arrow != 0)
				{
					// down = back up, up = pull ahead (the truck's own frame, as the reversing lamps)
					const float MeetCx = MeetX - MeetArrowW * 0.55f, MeetCy = PromptY + static_cast<float>(MeetSz.Y) * 0.5f, MeetHh = MeetPx * 0.42f, MeetDy = MeetOut.Arrow < 0 ? 1.f : -1.f;
					P.Triangle(FVector2D(MeetCx - MeetHh, MeetCy - MeetDy * MeetHh * 0.6f), FVector2D(MeetCx + MeetHh, MeetCy - MeetDy * MeetHh * 0.6f), FVector2D(MeetCx, MeetCy + MeetDy * MeetHh * 0.8f), P.Tint(HtsUiStyle::Marigold()));
				}
				P.Put(MeetText, P.Tint(HtsUiStyle::Marigold()), MeetX, PromptY, MeetPx);
				PromptY += static_cast<float>(MeetSz.Y) + 18.f * S;
			}
		}
		// the story's line: the speaker and the subtitle at the foot of the picture while a voice line plays (UHtsStorySubsystem, off unless hts.Story / hts.Story.Start)
		if (const UHtsStorySubsystem* Story = UHtsStorySubsystem::Get(this))
		{
			FString SubWho, SubEn, SubHi;
			if (Story->GetSubtitle(SubWho, SubEn, SubHi))
			{
				const bool bHi = Ui && Ui->IsReady() && Ui->GetLanguage() == HtsUi::Lang::Hi && !SubHi.IsEmpty();
				const FHudText SubText{ bHi ? SubHi : SubEn, bHi };
				const float SubPx = 34.f * S;
				const FVector2D SubSz = P.Measure(SubText, SubPx);
				const float SubX = (Canvas->SizeX - static_cast<float>(SubSz.X)) * 0.5f, SubY = Canvas->SizeY * 0.84f;
				P.Box(SubX - 28.f * S, SubY - 6.f * S, static_cast<float>(SubSz.X) + 56.f * S, static_cast<float>(SubSz.Y) + 12.f * S, P.PanelColour(0.78f));
				P.Put(SubText, P.Tint(FLinearColor(0.96f, 0.93f, 0.85f)), SubX, SubY, SubPx);
			}
		}
		// the clutch and the gearbox: GRIND message (a shift without the clutch on the manual gearbox, 2 s) and the gearbox toast after T (which gearbox, which key is the clutch, 2.5 s)
		for (int32 Row = 0; Row < 2; ++Row)
		{
			FHudText T;
			const HtsVeh::Binding* ClutchB = HtsVeh::Find(HtsVeh::Action::Clutch);
			const std::string ClutchLabel = ClutchB ? std::string(HtsVeh::FirstLabel(Truck->IsUsingGamepad() ? ClutchB->PadLabel : ClutchB->KeyLabel)) : std::string("Shift");
			const std::string ClutchWord = ClutchLabel.substr(0, ClutchLabel.find(" ("));
			if (Row == 0 && Truck->GetGrindMessageSeconds() > 0.f) T = P.Text("hud.clutch_to_shift", ClutchWord, "PRESS THE CLUTCH TO SHIFT (" + ClutchWord + ")");
			else if (Row == 1 && Truck->GetGearboxToastSeconds() > 0.f)
			{
				const HtsVeh::Ignition::Mode GM = Truck->GetGearboxMode();
				std::string English = HtsVeh::Ignition::ModeToastEnglish(GM);
				const size_t Tok = English.find("{0}");
				if (Tok != std::string::npos) English.replace(Tok, 3, ClutchWord);
				T = P.Text(HtsVeh::Ignition::ModeToastKey(GM), GM == HtsVeh::Ignition::Mode::PureReal ? ClutchWord : std::string(), English);
			}
			else continue;
			const float Px = 30.f * S;
			const FVector2D Sz = P.Measure(T, Px);
			const float PX = (Canvas->SizeX - static_cast<float>(Sz.X)) * 0.5f;
			P.Box(PX - 28.f * S, PromptY - 6.f * S, static_cast<float>(Sz.X) + 56.f * S, static_cast<float>(Sz.Y) + 12.f * S, P.PanelColour(0.78f));
			P.Box(PX - 28.f * S, PromptY - 6.f * S, 7.f * S, static_cast<float>(Sz.Y) + 12.f * S, Row == 0 ? P.Tint(HtsUiStyle::Red()) : P.Tint(HtsUiStyle::Marigold()));
			P.Put(T, P.Tint(HtsUiStyle::Marigold()), PX, PromptY, Px);
			PromptY += static_cast<float>(Sz.Y) + 18.f * S;
		}
		// the air-brake warnings under them: LOW AIR (amber, flashing slowly, with the pressure) and SPRING BRAKES ON / nn % (red / amber, steady)
		for (const HtsVeh::Alert& A : HtsVeh::AirLines(Truck->GetAirAlert(), Truck->GetAirBar()))
		{
			const FHudText S2 = P.Text(A.Key, A.Args.empty() ? std::string() : A.Args[0], A.English);
			const float Px = 30.f * S;
			const FVector2D Sz = P.Measure(S2, Px);
			const bool bRed = A.Kind == HtsVeh::AlertKind::Red;
			const bool bOn = !A.bFlashes || Truck->GetAirAlert().bFlashOn;
			const FLinearColor Base = bRed ? HtsUiStyle::Red() : HtsUiStyle::Marigold();
			const float PX = (Canvas->SizeX - static_cast<float>(Sz.X)) * 0.5f;
			P.Box(PX - 28.f * S, PromptY - 6.f * S, static_cast<float>(Sz.X) + 56.f * S, static_cast<float>(Sz.Y) + 12.f * S, P.PanelColour(0.78f));
			if (bOn) P.Box(PX - 28.f * S, PromptY - 6.f * S, 7.f * S, static_cast<float>(Sz.Y) + 12.f * S, P.Tint(Base));
			P.Put(S2, bOn ? P.Tint(Base) : P.Tint(Base, 0.2f), PX, PromptY, Px);
			PromptY += static_cast<float>(Sz.Y) + 18.f * S;
		}
	}

	// the toll plaza: the prompt with the balance while the truck waits at the barrier, the receipt, the red refusal, the free-drive line (Core/HtsVehTollHud.h)
	{
		const UHtsEconomySubsystem* Eco = UHtsEconomySubsystem::Get(this);
		const bool bCareer = Eco && Eco->HasCareer();
		const HtsVeh::TollHud::View V = TollBanner.Compose(bCareer, bCareer ? Eco->Balance() : 0.0);
		if (V.bMain)
		{
			const FLinearColor Tone = V.Main.T == HtsVeh::TollHud::Tone::Alert ? HtsUiStyle::Red() : (V.Main.T == HtsVeh::TollHud::Tone::Success ? HtsUiStyle::Leaf() : HtsUiStyle::Marigold());
			// the amounts in the player's language and digits (the UI's rupee format); without the UI the English text of the core
			const bool bUi = Ui && Ui->IsReady();
			auto Money = [&](const std::string& Fallback, double N) { return bUi ? std::string(TCHAR_TO_UTF8(*Ui->Rupees(N))) : Fallback; };
			const FHudText T = P.Text(V.Main.Key, V.Main.Arg.empty() ? std::string() : Money(V.Main.Arg, V.Main.Num), V.Main.English, V.Main.Arg2.empty() ? std::string() : Money(V.Main.Arg2, V.Main.Num2));
			const float Px = Fit(T, 38.f * S, 72.f * S);
			const FVector2D Sz = P.Measure(T, Px);
			const bool bSecond = V.bSecond;
			const FHudText T2 = bSecond ? P.Text(V.Second.Key, Money(V.Second.Arg, V.Second.Num), V.Second.English) : FHudText();
			const float Px2 = 28.f * S;
			const FVector2D Sz2 = bSecond ? P.Measure(T2, Px2) : FVector2D::ZeroVector;
			const float W = static_cast<float>(FMath::Max(Sz.X, Sz2.X)) + 72.f * S, H = static_cast<float>(Sz.Y + Sz2.Y) + (bSecond ? 30.f : 20.f) * S;
			const float X0 = (Canvas->SizeX - W) * 0.5f;
			P.Box(X0, PromptY - 8.f * S, W, H, P.PanelColour(0.85f));
			P.Box(X0, PromptY - 8.f * S, 8.f * S, H, P.Tint(Tone));
			P.Put(T, P.Tint(Tone), Canvas->SizeX * 0.5f, PromptY, Px, 0.5f);
			if (bSecond) P.Put(T2, Cream, Canvas->SizeX * 0.5f, PromptY + static_cast<float>(Sz.Y) + 6.f * S, Px2, 0.5f);
			PromptY += H + 12.f * S;
		}
	}

	// "view 3 / 7   chase far" in the upper left corner for 2 seconds after a change of view
	if (HtsVeh::ViewLabelVisible(Truck->GetViewAge()))
	{
		const FHudText T = P.Plain(UTF8_TO_TCHAR(HtsVeh::ViewLabel(Truck->GetViewIndex()).c_str()));
		const float Px = 28.f * S;
		const FVector2D Sz = P.Measure(T, Px);
		P.Box(24.f * S, 24.f * S, static_cast<float>(Sz.X) + 36.f * S, static_cast<float>(Sz.Y) + 16.f * S, P.PanelColour(0.7f));
		P.Put(T, Cream, 42.f * S, 32.f * S, Px);
	}

	// the keys of a first drive along the bottom for the first 20 s of driving, then they fade out (the full table is Docs/DRIVING.md)
	{
		const double Seen = DriveStartTime < 0.0 ? 0.0 : Now - DriveStartTime;
		const float A = static_cast<float>(Cl::KeyHelpAlpha(Seen));
		if (A > 0.01f)
		{
			const FHudText T = P.Plain(UTF8_TO_TCHAR(HtsVeh::HelpCompact(Truck->IsUsingGamepad()).c_str()));
			const float Px = Fit(T, static_cast<float>(L.LabelPx) * 1.2f, 24.f * S);
			const FVector2D Sz = P.Measure(T, Px);
			P.Box(static_cast<float>(L.KeyHelp.X), static_cast<float>(L.KeyHelp.Y), static_cast<float>(L.KeyHelp.W), static_cast<float>(L.KeyHelp.H), P.PanelColour(0.7f * A));
			P.Put(T, P.Tint(HtsUiStyle::Cream(), A), (Canvas->SizeX - static_cast<float>(Sz.X)) * 0.5f, static_cast<float>(L.KeyHelp.Y + (L.KeyHelp.H - Sz.Y) * 0.5), Px, 0.f, false);
		}
	}

	if (Truck->IsPaused())
	{
		// the pause menu: a dark veil and the three actions of the table
		UFont* Font = GEngine->GetLargeFont();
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
