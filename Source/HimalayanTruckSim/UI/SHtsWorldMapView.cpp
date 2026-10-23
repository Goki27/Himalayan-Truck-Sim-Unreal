#include "UI/SHtsWorldMapView.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float MapPanelWidth = 380.f;

	const FLinearColor MapSea(0.030f, 0.045f, 0.070f, 1.f);
	const FLinearColor MapGraticule(0.35f, 0.50f, 0.65f, 0.10f);
	const FLinearColor MapLand(0.105f, 0.170f, 0.150f, 1.f);
	const FLinearColor MapCoast(0.78f, 0.90f, 0.84f, 0.95f);
	const FLinearColor MapGold(1.00f, 0.78f, 0.25f, 1.f);
	const FLinearColor MapGrey(0.55f, 0.60f, 0.66f, 1.f);
	const FLinearColor MapText(0.90f, 0.93f, 0.95f, 1.f);
	const FLinearColor MapWarn(1.00f, 0.55f, 0.35f, 1.f);
	const FLinearColor MapGreen(0.45f, 0.90f, 0.55f, 1.f);
	const FLinearColor MapYou(0.35f, 0.85f, 1.00f, 1.f);

	FLinearColor MapAlpha(FLinearColor C, float A)
	{
		C.A *= A;
		return C;
	}

	FString MapUtf8(const std::string& S)
	{
		return FString(FUTF8ToTCHAR(S.c_str(), static_cast<int32>(S.size())).Get());
	}

	FVector2f MapPoint(const HtsWorld::Vec2& P)
	{
		return FVector2f(static_cast<float>(P.X), static_cast<float>(P.Y));
	}

	const TCHAR* MapRoadClassWords(const std::string& Cls)
	{
		if (Cls == "NH") return TEXT("national highway");
		if (Cls == "SH") return TEXT("state highway");
		if (Cls == "MDR") return TEXT("major district road");
		return TEXT("district road");
	}

	/** Everything the painting needs in one place: the element list, the geometry, the layers above the widget's own layer, fonts and the plain white brush. */
	struct FHtsMapPaint
	{
		static constexpr int32 LayerCount = 16;

		FSlateWindowElementList& Out;
		const FGeometry& G;
		const int32 Base;
		const FSlateBrush* White;

		void Lines(const TArray<FVector2f>& P, const FLinearColor& C, float Thickness, int32 Layer) const
		{
			if (P.Num() >= 2) FSlateDrawElement::MakeLines(Out, Base + Layer, G.ToPaintGeometry(), P, ESlateDrawEffect::None, C, true, Thickness);
		}

		void Box(const FVector2f& Pos, const FVector2f& Size, const FLinearColor& C, int32 Layer) const
		{
			FSlateDrawElement::MakeBox(Out, Base + Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), White, ESlateDrawEffect::None, C);
		}

		FVector2f Measure(const FString& T, const FSlateFontInfo& Font) const
		{
			const FVector2f Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, Font);
			return Size;
		}

		void Text(const FString& T, const FVector2f& Pos, const FSlateFontInfo& Font, const FLinearColor& C, int32 Layer) const
		{
			if (T.IsEmpty()) return;
			FSlateDrawElement::MakeText(Out, Base + Layer, G.ToPaintGeometry(Measure(T, Font), FSlateLayoutTransform(Pos)), T, Font, ESlateDrawEffect::None, C);
		}

		/** A filled polygon: points in local space and the triangles (corner indices) that cover it. */
		void Fill(const TArray<FVector2f>& P, const TArray<SlateIndex>& Tri, const FLinearColor& C, int32 Layer) const
		{
			if (P.Num() < 3 || Tri.Num() < 3) return;
			const FSlateResourceHandle Handle = White->GetRenderingResource();
			const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
			if (!Proxy) return;
			const FVector2f UV = Proxy->StartUV + Proxy->SizeUV * 0.5f;   // the middle of the white picture: the colour is the colour of the vertex
			const FColor Colour = C.ToFColor(true);
			const FPaintGeometry Geometry = G.ToPaintGeometry();
			const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
			TArray<FSlateVertex> Verts;
			Verts.Reserve(P.Num());
			for (const FVector2f& V : P) Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, V, UV, Colour));
			FSlateDrawElement::MakeCustomVerts(Out, Base + Layer, Handle, Verts, Tri, nullptr, 0, 0);
		}

		void FillQuad(const FVector2f (&Q)[4], const FLinearColor& C, int32 Layer) const
		{
			TArray<FVector2f> P;
			P.Append(Q, 4);
			TArray<SlateIndex> Tri = { 0, 1, 2, 0, 2, 3 };
			Fill(P, Tri, C, Layer);
		}
	};

	/** Layers above the widget's own, in painting order. */
	enum EMapLayer : int32
	{
		LayerSea = 0, LayerGraticule, LayerLand, LayerCoast, LayerRegionFill, LayerRegionBorder, LayerCityDot, LayerCityText, LayerLabelPlate, LayerAreaMarker, LayerAreaText, LayerPlayer, LayerTipPlate, LayerTipText,
	};
}

void SHtsWorldMapView::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	Controller = InArgs._Controller;
	Mode = InArgs._Mode;
	OnCloseRequested = InArgs._OnCloseRequested;
	White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
	FontSmall = FCoreStyle::GetDefaultFontStyle("Regular", 11);
	FontNormal = FCoreStyle::GetDefaultFontStyle("Regular", 14);
	FontBold = FCoreStyle::GetDefaultFontStyle("Bold", 14);
	FontLabel = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	SetClipping(EWidgetClipping::ClipToBounds);

	if (UHtsWorldMapSubsystem* S = Sys())
	{
		if (S->IsReady())
		{
			S->GetModel().ZoomTo(-1, false);   // every opening starts with the whole of India
			const HtsWorld::WorldMap& W = S->GetWorldMap();
			CityOrder.Reserve(static_cast<int32>(W.Cities.size()));
			for (size_t I = 0; I < W.Cities.size(); ++I) CityOrder.Add(static_cast<int32>(I));
			CityOrder.Sort([&W](int32 A, int32 B) { return W.Cities[static_cast<size_t>(A)].Population > W.Cities[static_cast<size_t>(B)].Population; });
		}
	}

	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 26);
	const FSlateFontInfo HeaderFont = FCoreStyle::GetDefaultFontStyle("Bold", 30);
	const FSlateFontInfo ButtonFont = FCoreStyle::GetDefaultFontStyle("Bold", 17);

	ChildSlot
	[
		SNew(SOverlay)
		// the title and the hint, top left
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(26.f, 20.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(INVTEXT("HIMALAYAN TRUCK SIM")).Font(FontLabel).ColorAndOpacity(MapGold)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 4.f)
			[
				SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(HeaderTitle()); }).Font(HeaderFont).ColorAndOpacity(MapText)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(HeaderHint()); }).Font(FontNormal).ColorAndOpacity(MapGrey)
			]
		]
		// the panel, right
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill)
		[
			SNew(SBox).WidthOverride(MapPanelWidth)
			[
				SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.015f, 0.022f, 0.034f, 0.92f)).Padding(FMargin(24.f, 22.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(PanelKind()); }).Font(FontLabel).ColorAndOpacity(MapGold)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(PanelTitle()); }).Font(TitleFont).ColorAndOpacity(MapText).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { FSlateColor C; return FText::FromString(PanelStatus(C)); }).Font(FontBold).AutoWrapText(true)
							.ColorAndOpacity_Lambda([this]() { FSlateColor C; PanelStatus(C); return C; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(PanelBlurb()); }).Font(FontNormal).ColorAndOpacity(MapText).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(PanelDetails()); }).Font(FontSmall).ColorAndOpacity(MapGrey).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SSpacer)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 10.f))
							.Visibility_Lambda([this]() { return Mode == EHtsWorldMapMode::ChooseStart ? EVisibility::Visible : EVisibility::Collapsed; })
							.IsEnabled_Lambda([this]() { return CanStart(); })
							.OnClicked(this, &SHtsWorldMapView::OnStartClicked)
						[
							SNew(STextBlock).Text(INVTEXT("START HERE")).Font(ButtonFont)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 6.f))
							.Visibility_Lambda([this]() { UHtsWorldMapSubsystem* S = Sys(); return S && S->GetModel().ZoomedRegion() >= 0 ? EVisibility::Visible : EVisibility::Collapsed; })
							.OnClicked(this, &SHtsWorldMapView::OnBackClicked)
						[
							SNew(STextBlock).Text(INVTEXT("BACK TO INDIA  (Esc)")).Font(FontNormal)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 6.f))
							.Visibility_Lambda([this]() { return Mode == EHtsWorldMapMode::View ? EVisibility::Visible : EVisibility::Collapsed; })
							.OnClicked(this, &SHtsWorldMapView::OnCloseClicked)
						[
							SNew(STextBlock).Text(INVTEXT("CLOSE MAP  (M)")).Font(FontNormal)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(StatsLine()); }).Font(FontSmall).ColorAndOpacity(MapGrey).AutoWrapText(true)
					]
				]
			]
		]
	];
}

// ------------------------------------------------------------------------------------------------ texts

FString SHtsWorldMapView::HeaderTitle() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (S && S->IsReady() && S->GetModel().ZoomedRegion() >= 0) return MapUtf8(S->GetWorldMap().Regions[static_cast<size_t>(S->GetModel().ZoomedRegion())].Name);
	return Mode == EHtsWorldMapMode::ChooseStart ? TEXT("Choose where your career starts") : TEXT("World map");
}

FString SHtsWorldMapView::HeaderHint() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	const bool bZoomed = S && S->IsReady() && S->GetModel().ZoomedRegion() >= 0;
	if (Mode == EHtsWorldMapMode::ChooseStart)
		return bZoomed ? TEXT("Click a start area, then START HERE. Grey areas unlock with progress. Right click or Esc: back to India.")
		               : TEXT("Click an open region (gold) to look closer. Grey regions unlock with progress.");
	return bZoomed ? TEXT("Right click or Esc: back to India. M closes the map.") : TEXT("Click a region to look closer. M or Esc closes the map.");
}

FString SHtsWorldMapView::PanelKind() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FString();
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0) return TEXT("START AREA  |  ") + MapUtf8(W.Regions[static_cast<size_t>(W.FindRegion(W.Areas[static_cast<size_t>(SelectedArea)].Region))].Name).ToUpper();
	if (SelectedRegion >= 0) return TEXT("REGION");
	return Mode == EHtsWorldMapMode::ChooseStart ? TEXT("YOUR CAREER") : TEXT("INDIA");
}

FString SHtsWorldMapView::PanelTitle() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S) return FString();
	if (!S->IsReady()) return TEXT("World map unavailable");
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0) return MapUtf8(W.Areas[static_cast<size_t>(SelectedArea)].Name);
	if (SelectedRegion >= 0) return MapUtf8(W.Regions[static_cast<size_t>(SelectedRegion)].Name);
	return Mode == EHtsWorldMapMode::ChooseStart ? TEXT("Pick a start area") : TEXT("The whole of India");
}

FString SHtsWorldMapView::PanelStatus(FSlateColor& OutColor) const
{
	OutColor = MapGrey;
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FString();
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0)
	{
		const HtsWorld::UnlockStatus St = HtsWorld::AreaStatus(W, S->GetRules(), S->GetProgress(), SelectedArea);
		if (St.bAvailable)
		{
			OutColor = MapGreen;
			return Mode == EHtsWorldMapMode::ChooseStart ? TEXT("Open: your career can start here.") : TEXT("Open.");
		}
		OutColor = MapWarn;
		return MapUtf8(St.Why);
	}
	if (SelectedRegion >= 0)
	{
		const HtsWorld::UnlockStatus St = HtsWorld::RegionStatus(W, S->GetRules(), S->GetProgress(), SelectedRegion);
		if (St.bAvailable)
		{
			OutColor = MapGreen;
			return TEXT("Open.");
		}
		OutColor = MapWarn;
		return MapUtf8(St.Why);
	}
	return FString();
}

FString SHtsWorldMapView::PanelBlurb() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S) return FString();
	if (!S->IsReady()) return S->GetLoadProblem();
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0) return MapUtf8(W.Areas[static_cast<size_t>(SelectedArea)].Blurb);
	if (SelectedRegion >= 0) return MapUtf8(W.Regions[static_cast<size_t>(SelectedRegion)].Blurb);
	return Mode == EHtsWorldMapMode::ChooseStart ? TEXT("Your first job is waiting. Choose the road where it begins; the other areas open as your reputation, licence and money grow.")
	                                             : TEXT("Open regions are gold, regions that come later or unlock with progress are grey.");
}

FString SHtsWorldMapView::PanelDetails() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FString();
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0)
	{
		const HtsWorld::StartArea& A = W.Areas[static_cast<size_t>(SelectedArea)];
		const HtsWorld::RegionFrame& F = W.Regions[static_cast<size_t>(W.FindRegion(A.Region))].Frame;
		FString Road = A.RoadRef.empty() ? FString(MapRoadClassWords(A.RoadClass)) : FString::Printf(TEXT("%s, %s"), *MapUtf8(A.RoadRef), MapRoadClassWords(A.RoadClass));
		// the name of an area can say more than its spot does: the panel tells which city lies nearest
		const HtsWorld::City* Nearest = nullptr;
		double NearestKm = 1.0e9;
		for (const HtsWorld::City& C : W.Cities)
		{
			const double D = HtsWorld::DistanceKm(C.Pos, A.Pos);
			if (D < NearestKm)
			{
				NearestKm = D;
				Nearest = &C;
			}
		}
		const FString Near = Nearest ? FString::Printf(TEXT("Near: %s (%.0f km)\n"), *MapUtf8(Nearest->Name), NearestKm) : FString();
		return FString::Printf(TEXT("%sRoad: %s\nAltitude: %.0f m\nPosition: %.4f N, %.4f E"), *Near, *Road, F.AltitudeM(A.Z), A.Pos.Lat, A.Pos.Lon);
	}
	if (SelectedRegion >= 0)
	{
		const HtsWorld::Region& R = W.Regions[static_cast<size_t>(SelectedRegion)];
		return FString::Printf(TEXT("Landscape of 309 x 309 km (game scale 1:%.0f)\nCentre: %.2f N, %.2f E"), R.Frame.HScale, R.Frame.Lat0, R.Frame.Lon0);
	}
	if (W.bPlaceholderOutline) return TEXT("PLACEHOLDER OUTLINE of India (typed, coarse): not the Survey of India boundary.");
	return FString();
}

FString SHtsWorldMapView::StatsLine() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FString();
	FString Out;
	for (const HtsWorld::StatDef& D : S->GetRules().Stats)
	{
		if (!Out.IsEmpty()) Out += TEXT("    ");
		const double V = S->GetProgress().Stat(D.Id);
		Out += FString::Printf(TEXT("%s %.0f%s"), *MapUtf8(D.Label), V, D.Unit.empty() ? TEXT("") : *(FString(TEXT(" ")) + MapUtf8(D.Unit)));
	}
	return Out;
}

TArray<FString> SHtsWorldMapView::HoverLines(FLinearColor& OutStatusColor) const
{
	TArray<FString> Lines;
	OutStatusColor = MapGrey;
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady() || Hover.Kind == HtsWorld::HitKind::None) return Lines;
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (Hover.Kind == HtsWorld::HitKind::Area)
	{
		const HtsWorld::StartArea& A = W.Areas[static_cast<size_t>(Hover.Index)];
		const HtsWorld::UnlockStatus St = HtsWorld::AreaStatus(W, S->GetRules(), S->GetProgress(), Hover.Index);
		Lines.Add(MapUtf8(A.Name));
		Lines.Add(St.bAvailable ? FString(TEXT("Open")) : MapUtf8(St.Why));
		OutStatusColor = St.bAvailable ? MapGreen : MapWarn;
		Lines.Add(A.RoadRef.empty() ? FString(MapRoadClassWords(A.RoadClass)) : MapUtf8(A.RoadRef));
	}
	else
	{
		const HtsWorld::Region& R = W.Regions[static_cast<size_t>(Hover.Index)];
		const HtsWorld::UnlockStatus St = HtsWorld::RegionStatus(W, S->GetRules(), S->GetProgress(), Hover.Index);
		Lines.Add(MapUtf8(R.Name));
		Lines.Add(St.bAvailable ? FString(TEXT("Open: click to look closer")) : MapUtf8(St.Why));
		OutStatusColor = St.bAvailable ? MapGreen : MapWarn;
	}
	return Lines;
}

// ------------------------------------------------------------------------------------------------ painting

int32 SHtsWorldMapView::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FHtsMapPaint P{ OutDrawElements, AllottedGeometry, LayerId, White };
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	P.Box(FVector2f::ZeroVector, Size, MapSea, LayerSea);

	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady())
	{
		P.Text(S ? S->GetLoadProblem() : FString(TEXT("The world map is not available.")), FVector2f(60.f, 140.f), FontNormal, MapWarn, LayerCityText);
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + FHtsMapPaint::LayerCount, InWidgetStyle, bParentEnabled);
	}

	const HtsWorld::WorldMap& W = S->GetWorldMap();
	const HtsWorld::MapModel& M = S->GetModel();
	const HtsWorld::MapView V = M.View();
	const float Amount = static_cast<float>(M.RegionAmount());
	const int32 Zoomed = M.ZoomedRegion();
	auto Scr = [&V](const HtsWorld::Vec2& Plane) { return MapPoint(V.ToScreen(Plane)); };
	const FBox2f Visible(FVector2f(-40.f, -40.f), Size + FVector2f(40.f, 40.f));
	TArray<FBox2f> Taken;   // label rectangles that are placed: later labels keep clear of them

	// the lines of latitude and longitude
	for (const std::vector<HtsWorld::Vec2>& Line : M.GraticuleCoarse)
	{
		TArray<FVector2f> Pts;
		for (const HtsWorld::Vec2& Q : Line) Pts.Add(Scr(Q));
		P.Lines(Pts, MapGraticule, 1.f, LayerGraticule);
	}
	if (Amount > 0.02f)
		for (const std::vector<HtsWorld::Vec2>& Line : M.GraticuleFine)
		{
			TArray<FVector2f> Pts;
			for (const HtsWorld::Vec2& Q : Line) Pts.Add(Scr(Q));
			P.Lines(Pts, MapAlpha(MapGraticule, Amount * 0.8f), 1.f, LayerGraticule);
		}

	// India: filled, then its outline
	for (size_t I = 0; I < M.OutlineRings.size(); ++I)
	{
		TArray<FVector2f> Pts;
		Pts.Reserve(static_cast<int32>(M.OutlineRings[I].size()) + 1);
		for (const HtsWorld::Vec2& Q : M.OutlineRings[I]) Pts.Add(Scr(Q));
		TArray<SlateIndex> Tri;
		Tri.Reserve(static_cast<int32>(M.OutlineTriangles[I].size()));
		for (const uint32_t K : M.OutlineTriangles[I]) Tri.Add(static_cast<SlateIndex>(K));
		P.Fill(Pts, Tri, MapLand, LayerLand);
		if (Pts.Num() > 0) Pts.Add(Pts[0]);
		P.Lines(Pts, MapAlpha(MapCoast, 0.18f), 5.f, LayerCoast);
		P.Lines(Pts, MapCoast, 1.6f, LayerCoast);
	}

	// the region squares
	for (size_t I = 0; I < W.Regions.size(); ++I)
	{
		const HtsWorld::Region& R = W.Regions[I];
		const HtsWorld::UnlockStatus St = HtsWorld::RegionStatus(W, S->GetRules(), S->GetProgress(), static_cast<int32>(I));
		const bool bHover = Hover.Kind == HtsWorld::HitKind::Region && Hover.Index == static_cast<int32>(I);
		const bool bSelected = SelectedRegion == static_cast<int32>(I);
		const bool bIsZoomed = Zoomed == static_cast<int32>(I);
		const FLinearColor Tone = St.bAvailable ? MapGold : MapGrey;
		const float Fade = bIsZoomed ? 1.f - 0.45f * Amount : 1.f - Amount * 0.85f;
		FVector2f Q[4];
		for (size_t K = 0; K < 4; ++K) Q[K] = Scr(M.RegionQuads[I][K]);
		P.FillQuad(Q, MapAlpha(Tone, (bHover ? 0.26f : St.bAvailable ? 0.13f : 0.07f) * (bIsZoomed ? 0.35f : Fade)), LayerRegionFill);
		TArray<FVector2f> Border = { Q[0], Q[1], Q[2], Q[3], Q[0] };
		P.Lines(Border, MapAlpha(Tone, (bHover || bSelected ? 1.f : 0.75f) * Fade), bSelected ? 3.f : 2.f, LayerRegionBorder);
		if (Fade > 0.15f && !bIsZoomed)
		{
			const FVector2f Centre = MapPoint(V.ToScreen(M.RegionCentres[I]));
			const FString Name = MapUtf8(R.Name);
			const FVector2f NameSize = P.Measure(Name, FontLabel);
			const FVector2f At(Centre.X - NameSize.X * 0.5f, Centre.Y - NameSize.Y);
			P.Text(Name, At, FontLabel, MapAlpha(Tone, Fade), LayerCityText);
			Taken.Add(FBox2f(At, At + NameSize));
			const FString StateWord = St.bAvailable ? FString(TEXT("OPEN")) : (R.bPlayable ? FString(TEXT("LOCKED")) : FString(TEXT("COMING LATER")));
			const FVector2f StateSize = P.Measure(StateWord, FontSmall);
			const FVector2f StateAt(Centre.X - StateSize.X * 0.5f, Centre.Y + 1.f);
			P.Text(StateWord, StateAt, FontSmall, MapAlpha(Tone, 0.85f * Fade), LayerCityText);
			Taken.Add(FBox2f(StateAt, StateAt + StateSize));
		}
	}

	// the cities: a dot each, a name where there is room (the biggest cities choose first)
	for (const int32 CityIndex : CityOrder)
	{
		const HtsWorld::City& C = W.Cities[static_cast<size_t>(CityIndex)];
		const float CityFade = C.Tier == 1 ? 1.f : Amount;
		if (CityFade < 0.05f) continue;
		const FVector2f At = Scr(M.CityPoints[static_cast<size_t>(CityIndex)]);
		if (!Visible.IsInside(At)) continue;
		const float Radius = C.Tier == 1 ? (C.Population > 1000000 ? 3.f : 2.4f) : 2.f;
		P.Box(At - FVector2f(Radius, Radius), FVector2f(Radius * 2.f, Radius * 2.f), MapAlpha(MapText, 0.9f * CityFade), LayerCityDot);
		const FString Name = MapUtf8(C.Name);
		const FVector2f NameSize = P.Measure(Name, FontSmall);
		const FVector2f Pos(At.X + Radius + 3.f, At.Y - NameSize.Y * 0.5f);
		const FBox2f Rect(Pos - FVector2f(2.f, 1.f), Pos + NameSize + FVector2f(2.f, 1.f));
		bool bFree = true;
		for (const FBox2f& T : Taken)
			if (Rect.Intersect(T)) { bFree = false; break; }
		if (!bFree) continue;
		P.Text(Name, Pos, FontSmall, MapAlpha(MapText, 0.75f * CityFade), LayerCityText);
		Taken.Add(Rect);
	}

	// the start areas of the zoomed region
	if (Zoomed >= 0 && Amount > 0.5f)
	{
		const float Show = FMath::Clamp((Amount - 0.5f) * 2.f, 0.f, 1.f);
		for (size_t I = 0; I < W.Areas.size(); ++I)
		{
			const HtsWorld::StartArea& A = W.Areas[I];
			if (W.FindRegion(A.Region) != Zoomed) continue;
			const HtsWorld::UnlockStatus St = HtsWorld::AreaStatus(W, S->GetRules(), S->GetProgress(), static_cast<int32>(I));
			const bool bHover = Hover.Kind == HtsWorld::HitKind::Area && Hover.Index == static_cast<int32>(I);
			const bool bSelected = SelectedArea == static_cast<int32>(I);
			const FVector2f At = Scr(M.AreaPoints[I]);
			const float Rad = (bHover || bSelected ? 11.f : 9.f);
			const FLinearColor Tone = St.bAvailable ? MapGold : MapGrey;
			FVector2f D[4] = { At + FVector2f(0.f, -Rad), At + FVector2f(Rad, 0.f), At + FVector2f(0.f, Rad), At + FVector2f(-Rad, 0.f) };
			P.FillQuad(D, MapAlpha(Tone, Show * (St.bAvailable ? 1.f : 0.65f)), LayerAreaMarker);
			TArray<FVector2f> Edge = { D[0], D[1], D[2], D[3], D[0] };
			P.Lines(Edge, MapAlpha(FLinearColor::White, Show * (bSelected || bHover ? 1.f : 0.7f)), bSelected ? 2.5f : 1.5f, LayerAreaMarker);
			if (bSelected)
			{
				TArray<FVector2f> Ring;
				const float Pulse = 17.f + 3.f * FMath::Sin(static_cast<float>(Seconds) * 4.f);
				for (int32 K = 0; K <= 24; ++K) Ring.Add(At + FVector2f(FMath::Cos(K * UE_TWO_PI / 24.f), FMath::Sin(K * UE_TWO_PI / 24.f)) * Pulse);
				P.Lines(Ring, MapAlpha(MapGold, Show * 0.8f), 2.f, LayerAreaMarker);
			}
			const FString Name = MapUtf8(A.Name);
			const FVector2f NameSize = P.Measure(Name, FontLabel);
			const FVector2f Pos(At.X + Rad + 8.f, At.Y - NameSize.Y * 0.5f);
			P.Box(Pos - FVector2f(5.f, 2.f), NameSize + FVector2f(10.f, 4.f), FLinearColor(0.f, 0.f, 0.f, 0.55f * Show), LayerLabelPlate);
			P.Text(Name, Pos, FontLabel, MapAlpha(St.bAvailable ? MapText : MapGrey, Show), LayerAreaText);
			if (!St.bAvailable)
			{
				P.Text(TEXT("LOCKED"), FVector2f(Pos.X, Pos.Y + NameSize.Y + 3.f), FontSmall, MapAlpha(MapWarn, Show), LayerAreaText);
			}
		}
	}

	// the truck
	if (bPlayerValid)
	{
		const FVector2f At = Scr(HtsWorld::Vec2(S->GetWorldMap().Projection.Forward(PlayerPos)));
		if (Visible.IsInside(At))
		{
			const float Angle = FMath::DegreesToRadians(static_cast<float>(PlayerBearing));
			const float Co = FMath::Cos(Angle), Si = FMath::Sin(Angle);
			auto Rot = [&](float X, float Y) { return At + FVector2f(X * Co - Y * Si, X * Si + Y * Co); };
			const float Pulse = 1.f + 0.12f * FMath::Sin(static_cast<float>(Seconds) * 5.f);
			FVector2f T[4] = { Rot(0.f, -11.f * Pulse), Rot(7.f * Pulse, 8.f * Pulse), Rot(0.f, 4.f * Pulse), Rot(-7.f * Pulse, 8.f * Pulse) };
			P.FillQuad(T, MapYou, LayerPlayer);
			TArray<FVector2f> Edge = { T[0], T[1], T[2], T[3], T[0] };
			P.Lines(Edge, FLinearColor::White, 1.5f, LayerPlayer);
			P.Text(TEXT("YOU"), At + FVector2f(12.f, -7.f), FontLabel, MapYou, LayerPlayer);
		}
	}

	// the legend and, while the outline is a placeholder, the warning
	const float Left = 28.f;
	float Y = Size.Y - 30.f;
	if (W.bPlaceholderOutline)
	{
		P.Text(TEXT("PLACEHOLDER OUTLINE: typed and coarse, not the Survey of India boundary. The legal outline file is not in the project yet."), FVector2f(Left, Y), FontBold, MapWarn, LayerCityText);
		Y -= 24.f;
	}
	P.Text(TEXT("Gold: open    Grey: locked or coming later    Game scale 1:19 across, 1:10 up"), FVector2f(Left, Y), FontSmall, MapGrey, LayerCityText);

	// the tooltip of whatever is under the mouse
	FLinearColor StatusColor;
	const TArray<FString> Tip = HoverLines(StatusColor);
	if (bMouseInside && Tip.Num() > 0 && !M.IsAnimating())
	{
		float Width = 0.f, Height = 0.f;
		for (int32 I = 0; I < Tip.Num(); ++I)
		{
			const FVector2f Sz = P.Measure(Tip[I], I == 0 ? FontBold : FontSmall);
			Width = FMath::Max(Width, Sz.X);
			Height += Sz.Y + 2.f;
		}
		FVector2f At = MouseLocal + FVector2f(18.f, 18.f);
		At.X = FMath::Min(At.X, Size.X - MapPanelWidth - Width - 24.f);
		At.Y = FMath::Min(At.Y, Size.Y - Height - 16.f);
		P.Box(At - FVector2f(8.f, 6.f), FVector2f(Width + 16.f, Height + 10.f), FLinearColor(0.01f, 0.015f, 0.025f, 0.94f), LayerTipPlate);
		float Line = At.Y;
		for (int32 I = 0; I < Tip.Num(); ++I)
		{
			const FSlateFontInfo& F = I == 0 ? FontBold : FontSmall;
			P.Text(Tip[I], FVector2f(At.X, Line), F, I == 0 ? MapText : (I == 1 ? StatusColor : MapGrey), LayerTipText);
			Line += P.Measure(Tip[I], F).Y + 2.f;
		}
	}

	// the panel and its buttons paint above the map
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + FHtsMapPaint::LayerCount, InWidgetStyle, bParentEnabled);
}

// ------------------------------------------------------------------------------------------------ time

void SHtsWorldMapView::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Seconds += InDeltaTime;
	UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return;

	const FVector2f Size = AllottedGeometry.GetLocalSize();
	HtsWorld::MapModel& M = S->GetModel();
	M.SetMapRect(HtsWorld::Vec2(0.0, 0.0), HtsWorld::Vec2(FMath::Max(200.f, Size.X - MapPanelWidth), Size.Y));
	const bool bWasAnimating = M.IsAnimating();
	M.Update(InDeltaTime);
	if (bWasAnimating) Hover = HtsWorld::Hit();
	else if (bMouseInside) UpdateHover(MouseLocal);

	// the keys go to this widget once it is on the screen (the input mode asks for it too)
	if (!bFocused && FocusTries < 30)
	{
		++FocusTries;
		FSlateApplication::Get().SetKeyboardFocus(SharedThis(this), EFocusCause::SetDirectly);
		bFocused = HasKeyboardFocus();
	}

	// where the truck is: its place in the game frame of the region of the loaded level, as latitude and longitude
	bPlayerValid = false;
	const APlayerController* PC = Controller.Get();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Pawn)
	{
		const int32 RI = S->FindRegionOfWorld(Pawn->GetWorld());
		if (RI >= 0)
		{
			const FVector Loc = Pawn->GetActorLocation();
			PlayerPos = S->GetWorldMap().Regions[static_cast<size_t>(RI)].Frame.ToLatLon(Loc.X / 100.0, Loc.Y / 100.0);
			PlayerBearing = HtsWorld::BearingOfYaw(Pawn->GetActorRotation().Yaw);
			bPlayerValid = true;
		}
	}
}

// ------------------------------------------------------------------------------------------------ what the player does

void SHtsWorldMapView::UpdateHover(const FVector2f& Local)
{
	UHtsWorldMapSubsystem* S = Sys();
	Hover = S && S->IsReady() ? S->GetModel().HitTest(HtsWorld::Vec2(Local.X, Local.Y)) : HtsWorld::Hit();
}

void SHtsWorldMapView::ClickAt(const FVector2f& Local)
{
	UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return;
	HtsWorld::MapModel& M = S->GetModel();
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	const HtsWorld::Hit H = M.HitTest(HtsWorld::Vec2(Local.X, Local.Y));
	if (H.Kind == HtsWorld::HitKind::Region)
	{
		SelectedRegion = H.Index;
		SelectedArea = -1;
		if (HtsWorld::RegionStatus(W, S->GetRules(), S->GetProgress(), H.Index).bAvailable) M.ZoomTo(H.Index);
	}
	else if (H.Kind == HtsWorld::HitKind::Area)
	{
		SelectedArea = H.Index;
		SelectedRegion = W.FindRegion(W.Areas[static_cast<size_t>(H.Index)].Region);
	}
}

void SHtsWorldMapView::ZoomOut()
{
	if (UHtsWorldMapSubsystem* S = Sys())
		if (S->IsReady())
		{
			S->GetModel().ZoomTo(-1);
			SelectedArea = -1;
			Hover = HtsWorld::Hit();
		}
}

bool SHtsWorldMapView::CanStart() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady() || Mode != EHtsWorldMapMode::ChooseStart || SelectedArea < 0) return false;
	return HtsWorld::AreaStatus(S->GetWorldMap(), S->GetRules(), S->GetProgress(), SelectedArea).bAvailable;
}

void SHtsWorldMapView::StartSelected()
{
	UHtsWorldMapSubsystem* S = Sys();
	if (!CanStart() || !S) return;
	const FName Id(*MapUtf8(S->GetWorldMap().Areas[static_cast<size_t>(SelectedArea)].Id));
	if (S->SelectStart(Id)) S->CloseWorldMap();
}

void SHtsWorldMapView::RequestClose()
{
	if (Mode == EHtsWorldMapMode::View) OnCloseRequested.ExecuteIfBound();
}

FReply SHtsWorldMapView::OnStartClicked()
{
	StartSelected();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnBackClicked()
{
	ZoomOut();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnCloseClicked()
{
	RequestClose();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	MouseLocal = Local;
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		ZoomOut();
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	ClickAt(Local);
	return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

FReply SHtsWorldMapView::OnMouseButtonDoubleClick(const FGeometry& InMyGeometry, const FPointerEvent& InMouseEvent)
{
	// a double click on an open start area starts the career there
	const FVector2f Local = InMyGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	ClickAt(Local);
	StartSelected();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	MouseLocal = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	bMouseInside = true;
	UpdateHover(MouseLocal);
	return FReply::Unhandled();
}

void SHtsWorldMapView::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	bMouseInside = false;
	Hover = HtsWorld::Hit();
}

FReply SHtsWorldMapView::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FReply::Unhandled();
	if (MouseEvent.GetWheelDelta() > 0.f)
	{
		// away from the player: look closer at the region under the mouse
		if (Hover.Kind == HtsWorld::HitKind::Region) ClickAt(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	}
	else if (MouseEvent.GetWheelDelta() < 0.f) ZoomOut();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const UHtsWorldMapSubsystem* S = Sys();
	const bool bZoomed = S && S->IsReady() && S->GetModel().ZoomedRegion() >= 0;
	if (Key == EKeys::M)
	{
		RequestClose();
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::BackSpace)
	{
		if (bZoomed) ZoomOut();
		else RequestClose();
		return FReply::Handled();
	}
	if ((Key == EKeys::Enter || Key == EKeys::SpaceBar) && CanStart())
	{
		StartSelected();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FCursorReply SHtsWorldMapView::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	if (Hover.Kind != HtsWorld::HitKind::None) return FCursorReply::Cursor(EMouseCursor::Hand);
	return FCursorReply::Unhandled();
}
