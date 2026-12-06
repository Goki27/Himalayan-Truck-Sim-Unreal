#include "UI/SHtsJobMap.h"

#include <cmath>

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
	FString LabelText;
	if (FFileHelper::LoadFileToString(LabelText, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui/map_labels.json"))))
	{
		const FTCHARToUTF8 Utf8(*LabelText);
		std::vector<HtsUi::JobMap::Label> Loaded;
		std::string LabelError;
		if (HtsUi::JobMap::LoadLabels(std::string_view(Utf8.Get(), static_cast<size_t>(Utf8.Length())), Loaded, LabelError)) for (const HtsUi::JobMap::Label& L : Loaded) Labels.Add(L);
	}
	SetCanTick(true);
	SetClipping(EWidgetClipping::ClipToBounds);   // the 3D relief reaches past the edges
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
	bFitted = false;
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
	const double Need = FMath::Max((LatMax - LatMin) * 1.0, LonSpanScaled / Aspect) * (Is3D() ? 1.7 : 1.55);   // a margin of about a fifth on every side, more in 3D where the surroundings with their names are the point (design values)
	Out.Lat = Lat0;
	Out.Lon = (LonMin + LonMax) * 0.5;
	Out.SpanLat = FMath::Clamp(Need, 0.14, 4.0);   // not closer than about 15 km (the relief is 270 m a cell, about 6 px at that size), not wider than the region
}

namespace
{
	// the 3D view: the ground tilted back by 55 degrees, heights lifted 4x (design values: a real 1:1 mountain looks flat from this far), a slight perspective
	constexpr double kSinPitch = 0.819, kCosPitch = 0.574, kLiftExaggeration = 4.0, kPerspective = 0.0007;
}

double SHtsJobMap::HeightM(const LatLon& P) const
{
	if (!(ZMax > 0.0)) return 0.0;
	const FHtsAtlasRegion* Region = FHtsAtlas::Get().LoadRelief(JobMapRegion);
	if (!Region || !Region->HasRelief()) return 0.0;
	return FMath::Max(0.0, HtsUi::Atlas::ElevationAt(Region->Relief, P.Lat, P.Lon, ZMax));
}

void SHtsJobMap::FitHeights()
{
	bFitted = true;
	ZMax = -1.0;
	const FHtsAtlasRegion* Region = FHtsAtlas::Get().LoadRelief(JobMapRegion);
	if (!Region || !Region->HasRelief()) return;
	std::vector<std::pair<double, double>> Known;
	for (const FPin& P : Pins) if (P.AltM > 0.0) Known.emplace_back(HtsUi::Atlas::ElevationAt(Region->Relief, P.At.Lat, P.At.Lon, 255.0), P.AltM);   // with ZMax 255 the answer is the byte itself
	ZMax = HtsUi::Atlas::FitZMax(Known);
}

FVector2f SHtsJobMap::ToScreen(const LatLon& P, const FView& V, const FVector2f& Size) const
{
	const double PxPerLat = Size.Y / V.SpanLat;
	const double PxPerLon = PxPerLat * FMath::Cos(V.Lat * JobMapDegToRad);
	const double Gx = (P.Lon - V.Lon) * PxPerLon, Gy = (P.Lat - V.Lat) * PxPerLat;
	if (!Is3D()) return FVector2f(static_cast<float>(Size.X * 0.5 + Gx), static_cast<float>(Size.Y * 0.5 - Gy));
	const double Lift = (HeightM(P) - RefM) * (PxPerLat / 111195.0) * kLiftExaggeration;
	const double K = 1.0 / FMath::Max(0.4, 1.0 + Gy * kPerspective);   // farther (north) is smaller
	return FVector2f(static_cast<float>(Size.X * 0.5 + Gx * K), static_cast<float>(Size.Y * 0.66 - (Gy * kSinPitch + Lift * kCosPitch) * K));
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
	if (!bFitted && Pins.Num() >= 2) FitHeights();
	if (Is3D()) RefM += (HeightM(LatLon{ Current.Lat, Current.Lon }) - RefM) * K;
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

int32 SHtsJobMap::ChipAt(const FVector2f& Local) const
{
	if (ZMax <= 0.0 || Local.Y < 10.f || Local.Y > 46.f || Local.X < LastSize.X - 120.f || Local.X > LastSize.X - 10.f) return 0;
	return Local.X < LastSize.X - 65.f ? 2 : 3;
}

void SHtsJobMap::ZoomBy(double Notches)
{
	if (!std::isfinite(Notches)) return;
	Target.SpanLat = FMath::Clamp(Target.SpanLat * FMath::Pow(0.8, FMath::Clamp(Notches, -6.0, 6.0)), 0.14, 4.0);   // the wheel: about a fifth per notch (design value); the limits are the ones of the fit
}

FReply SHtsJobMap::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	DownAt = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	bDown = true;
	bDragged = false;
	return FReply::Handled().CaptureMouse(AsShared());
}

FReply SHtsJobMap::OnMouseWheel(const FGeometry&, const FPointerEvent& MouseEvent)
{
	ZoomBy(MouseEvent.GetWheelDelta());
	return FReply::Handled();
}

FReply SHtsJobMap::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	const bool bWasDragged = bDragged;
	bDown = false;
	bDragged = false;
	FReply Reply = FReply::Handled().ReleaseMouseCapture();
	if (bWasDragged) return Reply;   // a drag is not a click
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	if (const int32 Half = ChipAt(Local)) { Set3D(Half == 3); return Reply; }
	const FString Id = PlaceAt(Local);
	if (!Id.IsEmpty()) OnPlaceClicked.ExecuteIfBound(Id);
	return Reply;
}

FReply SHtsJobMap::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	if (bDown)
	{
		if (!bDragged && (Local - DownAt).Size() > 5.f) bDragged = true;
		if (bDragged)
		{
			// the map follows the hand: the same pixels in the ground plane (the heights are ignored for the inverse)
			const FVector2f D = MouseEvent.GetCursorDelta() / FMath::Max(0.0001f, MyGeometry.GetAccumulatedLayoutTransform().GetScale());
			const double PxPerLat = LastSize.Y / Target.SpanLat;
			const double PxPerLon = PxPerLat * FMath::Cos(Target.Lat * JobMapDegToRad);
			const double Dy = Is3D() ? D.Y / kSinPitch : D.Y;
			Target.Lon = FMath::Clamp(Target.Lon - D.X / PxPerLon, 77.0, 82.0);
			Target.Lat = FMath::Clamp(Target.Lat + Dy / PxPerLat, 28.5, 31.6);
			Current.Lon = Target.Lon; Current.Lat = Target.Lat;
		}
		return FReply::Handled();
	}
	const FString Id = PlaceAt(Local);
	HoverPin = INDEX_NONE;
	for (int32 I = 0; I < Pins.Num(); ++I) if (Pins[I].Id == Id && !Id.IsEmpty()) HoverPin = I;
	bOverChip = ChipAt(Local) != 0;
	return FReply::Unhandled();
}

void SHtsJobMap::OnMouseLeave(const FPointerEvent&)
{
	HoverPin = INDEX_NONE;
	bOverChip = false;
}

FCursorReply SHtsJobMap::OnCursorQuery(const FGeometry&, const FPointerEvent&) const
{
	return (HoverPin != INDEX_NONE || bOverChip) ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Unhandled();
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
	Box(FVector2f::ZeroVector, Size, HtsUiStyle::Hex(0x0B1216), 0);
	if (const FHtsAtlasRegion* Region = FHtsAtlas::Get().LoadRelief(JobMapRegion); Is3D() && Region && Region->HasRelief() && bViewReady)
	{
		// 3D: the relief picture on a grid whose corners are lifted by the real heights; rows are drawn from the far (north) to the near (south), so the near hills cover the far ones
		const HtsUi::Atlas::ReliefData& R = Region->Relief;
		const HtsUi::JobMap::Bounds B{ R.LatS, R.LatN, R.LonW, R.LonE };
		const double HalfLat = Current.SpanLat * 0.5;
		const double HalfLon = HalfLat * (Size.X / FMath::Max(1.f, Size.Y)) / FMath::Cos(Current.Lat * JobMapDegToRad);
		const double LatN = Current.Lat + HalfLat * 1.9, LatS = Current.Lat - HalfLat * 1.0;
		const double LonW = Current.Lon - HalfLon * 1.45, LonE = Current.Lon + HalfLon * 1.45;
		constexpr int32 Nx = 128, Ny = 88;   // the picture is twice as sharp since the 152 m bake: the grid follows
		const FSlateRenderTransform Xf = G.ToPaintGeometry().GetAccumulatedRenderTransform();
		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Idx;
		Verts.Reserve((Nx + 1) * (Ny + 1));
		for (int32 Y = 0; Y <= Ny; ++Y)
		{
			const double Ty = static_cast<double>(Y) / Ny;
			const double Lat = LatN + (LatS - LatN) * Ty;
			for (int32 X = 0; X <= Nx; ++X)
			{
				const double Lon = LonW + (LonE - LonW) * (static_cast<double>(X) / Nx);
				const FVector2f P = ToScreen(LatLon{ Lat, Lon }, Current, Size);
				const HtsUi::JobMap::Uv Uv = HtsUi::JobMap::ToUv(LatLon{ Lat, Lon }, B);
				const float Haze = static_cast<float>(1.0 - 0.45 * (1.0 - Ty));   // the far rows melt into the dark: depth
				const FColor Col(static_cast<uint8>(255 * Haze), static_cast<uint8>(247 * Haze), static_cast<uint8>(235 * Haze), 255);
				Verts.Add(FSlateVertex::Make(Xf, P, FVector2f(static_cast<float>(FMath::Clamp(Uv.U, 0.0, 1.0)), static_cast<float>(FMath::Clamp(Uv.V, 0.0, 1.0))), Col));
			}
		}
		for (int32 Y = 0; Y < Ny; ++Y)
			for (int32 X = 0; X < Nx; ++X)
			{
				const SlateIndex A = static_cast<SlateIndex>(Y * (Nx + 1) + X), Bi = A + 1, C = static_cast<SlateIndex>(A + (Nx + 1)), D = C + 1;
				Idx.Add(A); Idx.Add(Bi); Idx.Add(C); Idx.Add(Bi); Idx.Add(D); Idx.Add(C);
			}
		FSlateDrawElement::MakeCustomVerts(Out, LayerId + 1, FSlateApplication::Get().GetRenderer()->GetResourceHandle(Region->Brush), Verts, Idx, nullptr, 0, 0);
	}
	else if (Region && Region->HasRelief() && bViewReady)   // flat: the picture cropped to the visible rectangle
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
		const FLinearColor Dark = HtsUiStyle::Hex(0x0B1216, 0.92f), Clear = HtsUiStyle::Hex(0x0B1216, 0.f);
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
		Diamond(C, bHot ? 20.f : 14.f, HtsUiStyle::Hex(0x05090C), 8);
		Diamond(C, bHot ? 15.f : 10.f, bHot ? HtsUiStyle::Marigold() : HtsUiStyle::Cream(), 9);
		if (bHot)
		{
			const FVector2f Sz = Measure->Measure(P.Name, FontName);
			Box(C + FVector2f(16.f, -Sz.Y * 0.5f - 4.f), Sz + FVector2f(16.f, 8.f), HtsUiStyle::Hex(0x0B1216, 0.88f), 10, HtsUiStyle::Rounded8());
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
		Diamond(C, 26.f, HtsUiStyle::Hex(0x05090C), 13);
		Diamond(C, 20.f, Colour, 14);
		Diamond(C, 7.f, HtsUiStyle::Hex(0x05090C), 15);
		// the name and the real altitude in a small card, on the side that has room
		const FString Alt = P->AltM >= 0.0 ? FString::Printf(TEXT("%s m"), *Sys()->Num(P->AltM, 0)) : FString();
		const FVector2f A = Measure->Measure(P->Name, FontName), B = Measure->Measure(Alt, FontSmall);
		const FVector2f Card(FMath::Max(A.X, B.X) + 26.f, A.Y + (Alt.IsEmpty() ? 0.f : B.Y) + 14.f);
		const bool bRoom = C.X - 30.f - Card.X > 10.f, bRoomRight = C.X + 30.f + Card.X < Size.X - 10.f;
		const bool bLeft = (OtherC.X > C.X && bRoom) || !bRoomRight;   // the card sits on the side away from the other end, so it does not cover the road
		FVector2f Pos(bLeft ? C.X - 30.f - Card.X : C.X + 30.f, C.Y - Card.Y * 0.5f + (OtherC.Y > C.Y ? -Card.Y * 0.3f : Card.Y * 0.3f));
		if (!bRoom && OtherC.X > C.X)
		{
			// no room on the far side and the road runs to the right: the card goes above the pin (below it near the top edge), clear of the road
			Pos = FVector2f(FMath::Clamp(C.X - 20.f, 8.f, Size.X - Card.X - 8.f), C.Y - 34.f - Card.Y);
			if (Pos.Y < 8.f) Pos.Y = C.Y + 34.f;
		}
		Pos.Y = FMath::Clamp(Pos.Y, 8.f, Size.Y - Card.Y - 34.f);   // above the credit line
		Box(Pos, Card, HtsUiStyle::Hex(0x1A1410, 0.92f), 16, HtsUiStyle::Rounded8());
		Box(Pos, FVector2f(5.f, Card.Y), Colour, 17);
		Text(P->Name, Pos + FVector2f(16.f, 5.f), FontName, HtsUiStyle::Cream(), 18);
		Text(Alt, Pos + FVector2f(16.f, 5.f + A.Y), FontSmall, HtsUiStyle::Muted(), 18);
	};
	End(EndFrom, EndTo, HtsUiStyle::Marigold());
	End(EndTo, EndFrom, HtsUiStyle::Red());

	// the names around the route: the towns and the peaks of the region, small, never over a pin, a card or another name
	{
		const bool bHindi = Sys() && Sys()->GetLanguage() == HtsUi::Lang::Hi;
		TArray<FSlateRect> Taken;
		for (const FPin& P : Pins) { const FVector2f C = ToScreen(P.At, Current, Size); Taken.Add(FSlateRect(C.X - 30.f, C.Y - 24.f, C.X + 340.f, C.Y + 40.f)); }   // a pin and its name card
		for (int32 Pass = 0; Pass < 2; ++Pass)   // the peaks first: they are the landmarks
			for (const HtsUi::JobMap::Label& L : Labels)
			{
				if ((L.PeakM > 0.0) != (Pass == 0)) continue;
				const FVector2f C = ToScreen(L.At, Current, Size);
				const FString Name = HtsUiStyle::FromUtf8(bHindi ? L.Hi : L.En) + (L.PeakM > 0.0 && Sys() ? TEXT("  ") + Sys()->Num(L.PeakM, 0) + TEXT(" m") : FString());
				const FVector2f Ts = Measure->Measure(Name, FontSmall);
				const FSlateRect R(C.X - 6.f, C.Y - Ts.Y * 0.5f - 2.f, C.X + 14.f + Ts.X, C.Y + Ts.Y * 0.5f + 2.f);
				if (R.Left < 6.f || R.Top < 6.f || R.Right > Size.X - 6.f || R.Bottom > Size.Y - 36.f) continue;
				bool bFree = true;
				for (const FSlateRect& T : Taken) if (FSlateRect::DoRectanglesIntersect(T, R)) { bFree = false; break; }
				if (!bFree) continue;
				Taken.Add(R);
				const FLinearColor Tone = L.PeakM > 0.0 ? HtsUiStyle::Marigold() : HtsUiStyle::Cream();
				Diamond(C, L.PeakM > 0.0 ? 11.f : 8.f, HtsUiStyle::Hex(0x05090C), 18);
				Diamond(C, L.PeakM > 0.0 ? 7.f : 5.f, Tone, 19);
				Text(Name, FVector2f(C.X + 11.f, C.Y - Ts.Y * 0.5f) + FVector2f(1.f, 1.f), FontSmall, HtsUiStyle::Hex(0x05090C, 0.9f), 19);
				Text(Name, FVector2f(C.X + 11.f, C.Y - Ts.Y * 0.5f), FontSmall, JobMapA(Tone, 0.95f), 20);
			}
	}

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
		for (const double S : Steps) if (S / KmPerPx <= 130.0) Km = S;
		const float Len = static_cast<float>(Km / KmPerPx);
		const FVector2f P0(24.f, Size.Y - 34.f);
		Lines(TArray<FVector2f>{ P0 + FVector2f(0.f, -7.f), P0, P0 + FVector2f(Len, 0.f), P0 + FVector2f(Len, -7.f) }, HtsUiStyle::Cream(), 2.f, 20);
		Text(FString::Printf(TEXT("%d km"), static_cast<int32>(Km)), P0 + FVector2f(Len + 10.f, -17.f), FontSmall, HtsUiStyle::Cream(), 22);
		const FString Credit = TEXT("Relief: SRTM  |  Roads: OpenStreetMap contributors");
		const FVector2f Cs = Measure->Measure(Credit, FontSmall);
		Text(Credit, FVector2f(Size.X - Cs.X - 14.f, Size.Y - Cs.Y - 8.f), FontSmall, JobMapA(HtsUiStyle::Muted(), 0.8f), 22);
	}
	// the view switch at the top right: the tilted relief with real heights, or the flat painted map (only offered when the heights could be fitted)
	if (ZMax > 0.0)
	{
		// two halves, the lit one is the view in use
		const FVector2f Pos(Size.X - 120.f, 10.f), Sz(110.f, 36.f);
		Box(Pos - FVector2f(1.5f, 1.5f), Sz + FVector2f(3.f, 3.f), HtsUiStyle::Hex(0x32454E), 24, HtsUiStyle::Rounded8());
		Box(Pos, Sz, HtsUiStyle::Hex(0x0B1216, 0.92f), 25, HtsUiStyle::Rounded8());
		const bool bOn3D = b3D;
		const FVector2f Half(55.f, 36.f);
		Box(Pos + FVector2f(bOn3D ? 55.f : 0.f, 0.f), Half, HtsUiStyle::Hex(0xFFC62E, 0.95f), 26, HtsUiStyle::Rounded8());
		const FVector2f A = Measure->Measure(TEXT("2D"), FontName), B = Measure->Measure(TEXT("3D"), FontName);
		Text(TEXT("2D"), Pos + FVector2f((Half.X - A.X) * 0.5f, (Half.Y - A.Y) * 0.5f), FontName, bOn3D ? HtsUiStyle::Cream() : HtsUiStyle::Ink(), 27);
		Text(TEXT("3D"), Pos + FVector2f(55.f + (Half.X - B.X) * 0.5f, (Half.Y - B.Y) * 0.5f), FontName, bOn3D ? HtsUiStyle::Ink() : HtsUiStyle::Cream(), 27);
	}
	return LayerId + 30;
}
