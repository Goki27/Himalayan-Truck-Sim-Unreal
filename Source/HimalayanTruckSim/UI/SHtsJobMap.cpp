#include "UI/SHtsJobMap.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "UI/Core/HtsUiAtlas.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/HtsWorldMapAtlas.h"

namespace
{
	using HtsUi::JobMap::LatLon;

	constexpr double JobMapDegToRad = 3.14159265358979323846 / 180.0;
	/** The region whose baked relief is the base of the map (Data/Ui/atlas_<id>.bin). */
	const TCHAR* const JobMapRegion = TEXT("uttarakhand");

	const HtsUi::JobMap::RoutePaths& JobMapPaths()
	{
		static HtsUi::JobMap::RoutePaths Paths;
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			FString Text;
			if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui/job_routes.json"))))
			{
				const FTCHARToUTF8 Utf8(*Text);
				std::string Error;
				Paths.Load(std::string_view(Utf8.Get(), static_cast<size_t>(Utf8.Length())), Error);
			}
			// the 1:1 corridor (Data/Jobs/corridor.json): its paths come from the corridor's own road network
			FString Corridor;
			if (FFileHelper::LoadFileToString(Corridor, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui/job_routes_corridor.json"))))
			{
				const FTCHARToUTF8 CUtf8(*Corridor);
				std::string CError;
				Paths.Add(std::string_view(CUtf8.Get(), static_cast<size_t>(CUtf8.Length())), CError);
			}
		}
		return Paths;
	}

	float JobMapEase(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	FLinearColor JobMapA(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, A); }
}

void SHtsJobMap::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	OnPlaceClicked = InArgs._OnPlaceClicked;
	FontName = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 24);
	FontSmall = HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 19);
	SetCanTick(true);
}

void SHtsJobMap::SetJobs(const std::vector<HtsJobs::Job>& Shown)
{
	Pins.Reset();
	OtherLines.Reset();
	UHtsUiSubsystem* S = Sys();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	const HtsJobs::JobData& Data = Econ->Data();
	for (const HtsUi::JobMap::Pin& P : HtsUi::JobMap::PinsForJobs(Data, Shown))
	{
		FPin Pin;
		Pin.Id = HtsUiStyle::FromUtf8(P.PlaceId);
		Pin.Name = S->PlaceName(P.PlaceId);
		Pin.At = P.At;
		Pin.Jobs = P.JobCount;
		if (const HtsJobs::Yard* Y = Data.FindYard(P.PlaceId)) Pin.AltM = Y->AltM;
		Pins.Add(MoveTemp(Pin));
	}
	for (const HtsJobs::Job& J : Shown)
	{
		HtsUi::JobMap::RouteResult R;
		if (!HtsUi::JobMap::RouteForJob(JobMapPaths(), Data, J.From, J.To, R)) continue;
		FLine L;
		L.bStraight = R.bStraight;
		for (const LatLon& P : R.Line) L.Pts.Add(P);
		OtherLines.Add(MoveTemp(L));
	}
	HoverPin = -1;
	FitTargets(Target);
	if (!bViewReady) { Current = Target; bViewReady = true; }
}

void SHtsJobMap::SetSelected(const HtsJobs::Job* Job)
{
	Chosen = FLine();
	SelFrom.Reset();
	SelTo.Reset();
	Reveal = 0.f;
	UHtsUiSubsystem* S = Sys();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (Job && Econ)
	{
		HtsUi::JobMap::RouteResult R;
		if (HtsUi::JobMap::RouteForJob(JobMapPaths(), Econ->Data(), Job->From, Job->To, R))
		{
			Chosen.bStraight = R.bStraight;
			for (const LatLon& P : R.Line) Chosen.Pts.Add(P);
			SelFrom = HtsUiStyle::FromUtf8(Job->From);
			SelTo = HtsUiStyle::FromUtf8(Job->To);
		}
	}
	FitTargets(Target);
	if (!bViewReady) { Current = Target; bViewReady = true; }
}

void SHtsJobMap::FitTargets(FView& Out) const
{
	// what has to be in view: the chosen route, else every pin
	double LatMin = 1e9, LatMax = -1e9, LonMin = 1e9, LonMax = -1e9;
	const auto Add = [&](const LatLon& P) { LatMin = FMath::Min(LatMin, P.Lat); LatMax = FMath::Max(LatMax, P.Lat); LonMin = FMath::Min(LonMin, P.Lon); LonMax = FMath::Max(LonMax, P.Lon); };
	if (Chosen.Pts.Num() >= 2) for (const LatLon& P : Chosen.Pts) Add(P);
	else for (const FPin& P : Pins) Add(P.At);
	if (LatMin > LatMax) return;   // nothing to show: the view stays where it is
	const double Lat0 = (LatMin + LatMax) * 0.5;
	const double Aspect = LastSize.Y > 1.f ? LastSize.X / LastSize.Y : 1.4;
	const double LonSpanScaled = (LonMax - LonMin) * FMath::Cos(Lat0 * JobMapDegToRad);
	const double Need = FMath::Max((LatMax - LatMin) * 1.0, LonSpanScaled / Aspect) * 1.55;   // a margin of about a fifth on every side (design value)
	Out.Lat = Lat0;
	Out.Lon = (LonMin + LonMax) * 0.5;
	Out.SpanLat = FMath::Clamp(Need, 0.14, 4.0);   // not closer than about 15 km (the relief is 270 m a cell, about 6 px at that size), not wider than the region
}

FVector2f SHtsJobMap::ToScreen(const LatLon& P, const FView& V, const FVector2f& Size) const
{
	const double PxPerLat = Size.Y / V.SpanLat;
	const double PxPerLon = PxPerLat * FMath::Cos(V.Lat * JobMapDegToRad);
	return FVector2f(static_cast<float>(Size.X * 0.5 + (P.Lon - V.Lon) * PxPerLon), static_cast<float>(Size.Y * 0.5 - (P.Lat - V.Lat) * PxPerLat));
}

TArray<FVector2f> SHtsJobMap::Project(const TArray<LatLon>& L, const FView& V, const FVector2f& Size) const
{
	TArray<FVector2f> Out;
	Out.Reserve(L.Num());
	for (const LatLon& P : L) Out.Add(ToScreen(P, V, Size));
	return Out;
}

void SHtsJobMap::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Seconds = InCurrentTime;
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	if (Size.X > 1.f && Size.Y > 1.f && (FMath::Abs(Size.X - LastSize.X) > 0.5f || FMath::Abs(Size.Y - LastSize.Y) > 0.5f))
	{
		LastSize = Size;
		FitTargets(Target);   // the shape of the widget changed: fit again
	}
	const float K = 1.f - FMath::Exp(-InDeltaTime * 4.5f);   // the view glides to the next route (about half a second)
	Current.Lat += (Target.Lat - Current.Lat) * K;
	Current.Lon += (Target.Lon - Current.Lon) * K;
	Current.SpanLat += (Target.SpanLat - Current.SpanLat) * K;
	if (Chosen.Pts.Num() >= 2) Reveal = FMath::Min(1.f, Reveal + InDeltaTime / 1.6f);   // the road draws itself in 1.6 s (design value)
}

FString SHtsJobMap::PlaceAt(const FVector2f& Local) const
{
	std::vector<std::pair<double, double>> Px;
	for (const FPin& P : Pins) { const FVector2f V = ToScreen(P.At, Current, LastSize); Px.emplace_back(V.X, V.Y); }
	const int32 I = HtsUi::JobMap::HitPin(Px, Local.X, Local.Y, 22.0);
	return Pins.IsValidIndex(I) ? Pins[I].Id : FString();
}

bool SHtsJobMap::PlaceScreenPos(const FString& PlaceId, FVector2f& Out) const
{
	for (const FPin& P : Pins) if (P.Id == PlaceId) { Out = ToScreen(P.At, Current, LastSize); return true; }
	return false;
}

FReply SHtsJobMap::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	const FString Id = PlaceAt(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if (Id.IsEmpty()) return FReply::Unhandled();
	OnPlaceClicked.ExecuteIfBound(Id);
	return FReply::Handled();
}

FReply SHtsJobMap::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FString Id = PlaceAt(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	HoverPin = INDEX_NONE;
	for (int32 I = 0; I < Pins.Num(); ++I) if (Pins[I].Id == Id && !Id.IsEmpty()) HoverPin = I;
	return FReply::Unhandled();
}

void SHtsJobMap::OnMouseLeave(const FPointerEvent&)
{
	HoverPin = INDEX_NONE;
}

FCursorReply SHtsJobMap::OnCursorQuery(const FGeometry&, const FPointerEvent&) const
{
	return HoverPin != INDEX_NONE ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Unhandled();
}

int32 SHtsJobMap::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const FVector2f Size = G.GetLocalSize();
	const FSlateBrush* White = HtsUiStyle::White();
	const auto Box = [&](const FVector2f& Pos, const FVector2f& Sz, const FLinearColor& C, int32 Layer, const FSlateBrush* Brush = nullptr)
	{
		FSlateDrawElement::MakeBox(Out, LayerId + Layer, G.ToPaintGeometry(Sz, FSlateLayoutTransform(Pos)), Brush ? Brush : White, ESlateDrawEffect::None, C);
	};
	const auto Lines = [&](const TArray<FVector2f>& P, const FLinearColor& C, float Thick, int32 Layer)
	{
		if (P.Num() >= 2) FSlateDrawElement::MakeLines(Out, LayerId + Layer, G.ToPaintGeometry(), P, ESlateDrawEffect::None, C, true, Thick);
	};
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const auto Text = [&](const FString& T, const FVector2f& Pos, const FSlateFontInfo& Font, const FLinearColor& C, int32 Layer)
	{
		if (!T.IsEmpty()) FSlateDrawElement::MakeText(Out, LayerId + Layer, G.ToPaintGeometry(Measure->Measure(T, Font), FSlateLayoutTransform(Pos)), T, Font, ESlateDrawEffect::None, C);
	};

	// the base: dark ground, then the relief of the visible rectangle
	Box(FVector2f::ZeroVector, Size, HtsUiStyle::Hex(0x120D0A), 0);
	if (const FHtsAtlasRegion* Region = FHtsAtlas::Get().LoadRelief(JobMapRegion); Region && Region->HasRelief() && bViewReady)
	{
		const HtsUi::Atlas::ReliefData& R = Region->Relief;
		const HtsUi::JobMap::Bounds B{ R.LatS, R.LatN, R.LonW, R.LonE };
		const double HalfLat = Current.SpanLat * 0.5;
		const double HalfLon = HalfLat * (Size.X / FMath::Max(1.f, Size.Y)) / FMath::Cos(Current.Lat * JobMapDegToRad);
		const HtsUi::JobMap::Uv A = HtsUi::JobMap::ToUv(LatLon{ Current.Lat + HalfLat, Current.Lon - HalfLon }, B);
		const HtsUi::JobMap::Uv Z = HtsUi::JobMap::ToUv(LatLon{ Current.Lat - HalfLat, Current.Lon + HalfLon }, B);
		ViewBrush = Region->Brush;
		ViewBrush.SetUVRegion(FBox2f(FVector2f(static_cast<float>(FMath::Clamp(A.U, 0.0, 1.0)), static_cast<float>(FMath::Clamp(A.V, 0.0, 1.0))), FVector2f(static_cast<float>(FMath::Clamp(Z.U, 0.0, 1.0)), static_cast<float>(FMath::Clamp(Z.V, 0.0, 1.0)))));
		Box(FVector2f::ZeroVector, Size, FLinearColor(1.f, 0.97f, 0.92f, 1.f), 1, &ViewBrush);   // the palette itself is the dark painted board (HtsUiAtlas Hypso)
	}
	// the edges melt into the dark panel (a vignette: four soft strips)
	{
		const float Edge = FMath::Min(Size.X, Size.Y) * 0.22f;
		const FLinearColor Dark = HtsUiStyle::Hex(0x120D0A, 0.92f), Clear = HtsUiStyle::Hex(0x120D0A, 0.f);
		const auto Strip = [&](const FVector2f& Pos, const FVector2f& Sz, bool bVertical, bool bFlip)
		{
			TArray<FSlateGradientStop> Stops;
			const float L = bVertical ? Sz.Y : Sz.X;
			const auto At = [bVertical](float V) { return bVertical ? FVector2f(0.f, V) : FVector2f(V, 0.f); };
			Stops.Add(FSlateGradientStop(At(bFlip ? L : 0.f), Dark));
			Stops.Add(FSlateGradientStop(At(bFlip ? 0.f : L), Clear));
			FSlateDrawElement::MakeGradient(Out, LayerId + 2, G.ToPaintGeometry(Sz, FSlateLayoutTransform(Pos)), Stops, bVertical ? Orient_Vertical : Orient_Horizontal, ESlateDrawEffect::None);
		};
		Strip(FVector2f(0.f, 0.f), FVector2f(Edge, Size.Y), false, false);
		Strip(FVector2f(Size.X - Edge, 0.f), FVector2f(Edge, Size.Y), false, true);
		Strip(FVector2f(0.f, 0.f), FVector2f(Size.X, Edge), true, false);
		Strip(FVector2f(0.f, Size.Y - Edge), FVector2f(Size.X, Edge), true, true);
	}

	// the other jobs' roads, faint; a pair without a baked road is a dashed crow's flight
	for (const FLine& L : OtherLines)
	{
		Lines(Project(L.Pts, Current, Size), JobMapA(HtsUiStyle::Cream(), L.bStraight ? 0.18f : 0.22f), 1.6f, 3);
	}
	// the chosen road: a wide soft glow, a marigold body, a bright core; it draws itself in
	if (Chosen.Pts.Num() >= 2)
	{
		TArray<LatLon> Part;
		std::vector<LatLon> Whole;
		for (const LatLon& P : Chosen.Pts) Whole.push_back(P);
		for (const LatLon& P : HtsUi::JobMap::Reveal(Whole, JobMapEase(Reveal))) Part.Add(P);
		const TArray<FVector2f> Px = Project(Part, Current, Size);
		if (Chosen.bStraight)
		{
			Lines(Px, JobMapA(HtsUiStyle::Marigold(), 0.55f), 3.f, 5);   // honest: no road baked for this pair
		}
		else
		{
			Lines(Px, JobMapA(HtsUiStyle::Saffron(), 0.10f), 22.f, 4);
			Lines(Px, JobMapA(HtsUiStyle::Saffron(), 0.22f), 12.f, 5);
			Lines(Px, HtsUiStyle::Marigold(), 5.f, 6);
			Lines(Px, HtsUiStyle::Hex(0xFFE9B0), 1.8f, 7);
		}
	}

	// the pins: small cream diamonds for the places with jobs, big marked ends for the chosen job
	const float Pulse = static_cast<float>(HtsUi::Atlas::Pulse(Seconds));
	const auto Diamond = [&](const FVector2f& Centre, float D, const FLinearColor& C, int32 Layer)
	{
		FSlateDrawElement::MakeRotatedBox(Out, LayerId + Layer, G.ToPaintGeometry(FVector2f(D, D), FSlateLayoutTransform(Centre - FVector2f(D, D) * 0.5f)), White, ESlateDrawEffect::None,
			FMath::DegreesToRadians(45.f), TOptional<FVector2f>(FVector2f(D * 0.5f, D * 0.5f)), FSlateDrawElement::RelativeToElement, C);
	};
	const FPin* EndFrom = nullptr; const FPin* EndTo = nullptr;
	for (int32 I = 0; I < Pins.Num(); ++I)
	{
		const FPin& P = Pins[I];
		const FVector2f C = ToScreen(P.At, Current, Size);
		if (C.X < -40.f || C.Y < -40.f || C.X > Size.X + 40.f || C.Y > Size.Y + 40.f) continue;
		if (P.Id == SelFrom) { EndFrom = &P; continue; }
		if (P.Id == SelTo) { EndTo = &P; continue; }
		const bool bHot = I == HoverPin || P.Id == FilterPlace;
		Diamond(C, bHot ? 20.f : 14.f, HtsUiStyle::Hex(0x0A0706), 8);
		Diamond(C, bHot ? 15.f : 10.f, bHot ? HtsUiStyle::Marigold() : HtsUiStyle::Cream(), 9);
		if (bHot)
		{
			const FVector2f Sz = Measure->Measure(P.Name, FontName);
			Box(C + FVector2f(16.f, -Sz.Y * 0.5f - 4.f), Sz + FVector2f(16.f, 8.f), HtsUiStyle::Hex(0x120D0A, 0.88f), 10, HtsUiStyle::Rounded8());
			Text(P.Name, C + FVector2f(24.f, -Sz.Y * 0.5f), FontName, HtsUiStyle::Cream(), 11);
		}
	}
	const auto End = [&](const FPin* P, const FPin* Other, const FLinearColor& Colour)
	{
		if (!P) return;
		const FVector2f C = ToScreen(P->At, Current, Size);
		const FVector2f OtherC = Other ? ToScreen(Other->At, Current, Size) : C;
		const float Ring = 30.f + 14.f * Pulse;
		Diamond(C, Ring, JobMapA(Colour, 0.20f * (1.f - Pulse)), 12);
		Diamond(C, 26.f, HtsUiStyle::Hex(0x0A0706), 13);
		Diamond(C, 20.f, Colour, 14);
		Diamond(C, 7.f, HtsUiStyle::Hex(0x0A0706), 15);
		// the name and the real altitude in a small card, on the side that has room
		const FString Alt = P->AltM >= 0.0 ? FString::Printf(TEXT("%s m"), *Sys()->Num(P->AltM, 0)) : FString();
		const FVector2f A = Measure->Measure(P->Name, FontName), B = Measure->Measure(Alt, FontSmall);
		const FVector2f Card(FMath::Max(A.X, B.X) + 26.f, A.Y + (Alt.IsEmpty() ? 0.f : B.Y) + 14.f);
		const bool bRoom = C.X - 30.f - Card.X > 10.f, bRoomRight = C.X + 30.f + Card.X < Size.X - 10.f;
		const bool bLeft = (OtherC.X > C.X && bRoom) || !bRoomRight;   // the card sits on the side away from the other end, so it does not cover the road
		FVector2f Pos(bLeft ? C.X - 30.f - Card.X : C.X + 30.f, C.Y - Card.Y * 0.5f + (OtherC.Y > C.Y ? -Card.Y * 0.3f : Card.Y * 0.3f));
		Pos.Y = FMath::Clamp(Pos.Y, 8.f, Size.Y - Card.Y - 34.f);   // above the credit line
		Box(Pos, Card, HtsUiStyle::Hex(0x1A1410, 0.92f), 16, HtsUiStyle::Rounded8());
		Box(Pos, FVector2f(5.f, Card.Y), Colour, 17);
		Text(P->Name, Pos + FVector2f(16.f, 5.f), FontName, HtsUiStyle::Cream(), 18);
		Text(Alt, Pos + FVector2f(16.f, 5.f + A.Y), FontSmall, HtsUiStyle::Muted(), 18);
	};
	End(EndFrom, EndTo, HtsUiStyle::Marigold());
	End(EndTo, EndFrom, HtsUiStyle::Red());

	// the compass at the top left and the scale bar and the credit at the bottom
	{
		const FVector2f C(64.f, 70.f);
		Lines(TArray<FVector2f>{ C + FVector2f(0.f, -34.f), C + FVector2f(0.f, 34.f) }, JobMapA(HtsUiStyle::Cream(), 0.8f), 1.6f, 20);
		Lines(TArray<FVector2f>{ C + FVector2f(-34.f, 0.f), C + FVector2f(34.f, 0.f) }, JobMapA(HtsUiStyle::Cream(), 0.8f), 1.6f, 20);
		Diamond(C + FVector2f(0.f, -20.f), 14.f, HtsUiStyle::Marigold(), 21);
		Diamond(C, 9.f, HtsUiStyle::Cream(), 21);
		Text(TEXT("N"), C + FVector2f(-7.f, -66.f), FontSmall, HtsUiStyle::Cream(), 22);
		Text(TEXT("S"), C + FVector2f(-6.f, 40.f), FontSmall, HtsUiStyle::Muted(), 22);
		Text(TEXT("W"), C + FVector2f(-64.f, -12.f), FontSmall, HtsUiStyle::Muted(), 22);
		Text(TEXT("E"), C + FVector2f(44.f, -12.f), FontSmall, HtsUiStyle::Muted(), 22);
	}
	{
		// a scale bar of a round number of real kilometres, about 150 px long (degrees to km: 111.195 km per degree of latitude)
		const double KmPerPx = Current.SpanLat * 111.195 / FMath::Max(1.f, Size.Y);
		static const double Steps[] = { 1, 2, 5, 10, 20, 50, 100 };
		double Km = Steps[0];
		for (const double S : Steps) if (S / KmPerPx <= 190.0) Km = S;
		const float Len = static_cast<float>(Km / KmPerPx);
		const FVector2f P0(24.f, Size.Y - 34.f);
		Lines(TArray<FVector2f>{ P0 + FVector2f(0.f, -7.f), P0, P0 + FVector2f(Len, 0.f), P0 + FVector2f(Len, -7.f) }, HtsUiStyle::Cream(), 2.f, 20);
		Text(FString::Printf(TEXT("%d km"), static_cast<int32>(Km)), P0 + FVector2f(Len + 10.f, -17.f), FontSmall, HtsUiStyle::Cream(), 22);
		const FString Credit = TEXT("Relief: SRTM  |  Roads: OpenStreetMap contributors");
		const FVector2f Cs = Measure->Measure(Credit, FontSmall);
		Text(Credit, FVector2f(Size.X - Cs.X - 14.f, Size.Y - Cs.Y - 8.f), FontSmall, JobMapA(HtsUiStyle::Muted(), 0.8f), 22);
	}
	return LayerId + 30;
}
