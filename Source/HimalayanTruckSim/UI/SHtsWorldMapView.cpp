#include "UI/SHtsWorldMapView.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"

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
	const FLinearColor MapNeighbourLand(0.062f, 0.082f, 0.094f, 1.f);
	const FLinearColor MapNeighbourLine(0.45f, 0.55f, 0.62f, 0.32f);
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
		const FUTF8ToTCHAR Conv(S.c_str(), static_cast<int32>(S.size()));   // not null-terminated: the length goes with it
		return FString(Conv.Length(), Conv.Get());
	}

	FVector2f MapPoint(const HtsWorld::Vec2& P)
	{
		return FVector2f(static_cast<float>(P.X), static_cast<float>(P.Y));
	}

	bool MapBoxesOverlap(const HtsWorld::Bounds2& A, const HtsWorld::Bounds2& B)
	{
		return A.Min.X <= B.Max.X && A.Max.X >= B.Min.X && A.Min.Y <= B.Max.Y && A.Max.Y >= B.Min.Y;
	}

	const TCHAR* MapRoadClassWords(const std::string& Cls)
	{
		if (Cls == "NH") return TEXT("national highway");
		if (Cls == "SH") return TEXT("state highway");
		if (Cls == "MDR") return TEXT("major district road");
		return TEXT("district road");
	}

	/** Everything the painting needs in one place: the element list, the geometry, the layers above the widget's own and the plain white brush. */
	struct FHtsMapPaint
	{
		static constexpr int32 LayerCount = 20;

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

		/** A disc of Radius pixels (a fan of triangles) and, when Edge has any opacity, its ring. */
		void Disc(const FVector2f& Centre, float Radius, const FLinearColor& C, const FLinearColor& Edge, float EdgeThickness, int32 Layer) const
		{
			constexpr int32 Segments = 18;
			TArray<FVector2f> P;
			TArray<SlateIndex> Tri;
			P.Add(Centre);
			for (int32 K = 0; K < Segments; ++K) P.Add(Centre + FVector2f(FMath::Cos(K * UE_TWO_PI / Segments), FMath::Sin(K * UE_TWO_PI / Segments)) * Radius);
			for (int32 K = 1; K <= Segments; ++K)
			{
				Tri.Add(0);
				Tri.Add(static_cast<SlateIndex>(K));
				Tri.Add(static_cast<SlateIndex>(K % Segments + 1));
			}
			Fill(P, Tri, C, Layer);
			if (Edge.A > 0.f)
			{
				P.RemoveAt(0);
				{ const FVector2f First = P[0]; P.Add(First); }   // a copy: UE refuses to add an element of the same array
				Lines(P, Edge, EdgeThickness, Layer + 1);   // the ring on the layer above the disc
			}
		}
	};

	/** Layers above the widget's own, in painting order. */
	enum EMapLayer : int32
	{
		LayerSea = 0, LayerGraticule, LayerNeighbour, LayerNeighbourLine, LayerLand, LayerCoast, LayerRegionFill, LayerRegionBorder, LayerCityDot, LayerCityText, LayerLeader, LayerDot, LayerCardPlate, LayerCardLine, LayerCardText, LayerPlayer, LayerTipPlate, LayerTipText,
	};
}

void SHtsWorldMapView::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	Controller = InArgs._Controller;
	Mode = InArgs._Mode;
	OnCloseRequested = InArgs._OnCloseRequested;
	White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
	FontSmall = HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 15);
	FontNormal = HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 19);
	FontBold = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 19);
	FontLabel = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 17);
	FontCard = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 21);
	SetClipping(EWidgetClipping::ClipToBounds);

	if (UHtsWorldMapSubsystem* S = Sys())
	{
		if (S->IsReady())
		{
			HtsWorld::MapModel& M = S->GetModel();
			M.SetCardSize(HtsWorld::Vec2(MeasureCard().X, MeasureCard().Y));
			M.ResetHome();   // every opening starts at the home view: the whole of India, a little closer on Uttarakhand
			const HtsWorld::WorldMap& W = S->GetWorldMap();
			CityOrder.Reserve(static_cast<int32>(W.Cities.size()));
			for (size_t I = 0; I < W.Cities.size(); ++I)
			{
				CityOrder.Add(static_cast<int32>(I));
				for (const HtsWorld::StartArea& A : W.Areas)
					if (HtsWorld::DistanceKm(W.Cities[I].Pos, A.Pos) < 8.0) PinTowns.Add(static_cast<int32>(I));
			}
			CityOrder.Sort([&W](int32 A, int32 B) { return W.Cities[static_cast<size_t>(A)].Population > W.Cities[static_cast<size_t>(B)].Population; });
		}
	}

	const FSlateFontInfo TitleFont = HtsUiStyle::Font(HtsUiStyle::EFont::Display, 40);
	const FSlateFontInfo HeaderFont = HtsUiStyle::Font(HtsUiStyle::EFont::Display, 46);
	const FSlateFontInfo ButtonFont = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 21);

	ChildSlot
	[
		SNew(SOverlay)
		// the title and the hint, top left
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(26.f, 20.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(MapT("brand.game", TEXT("HIMALAYAN TRUCK SIM")).ToUpper()); }).Font(FontLabel).ColorAndOpacity(MapGold)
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
		// the zoom buttons, bottom right of the map
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, MapPanelWidth + 22.f, 62.f))
		[
			SNew(SBox).WidthOverride(92.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 2.f)).OnClicked(this, &SHtsWorldMapView::OnZoomInClicked)
					[
						SNew(STextBlock).Text(INVTEXT("+")).Font(ButtonFont)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 2.f)).OnClicked(this, &SHtsWorldMapView::OnZoomOutClicked)
					[
						SNew(STextBlock).Text(INVTEXT("-")).Font(ButtonFont)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 4.f)).OnClicked(this, &SHtsWorldMapView::OnHomeClicked)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(MapT("map.uttarakhand", TEXT("UTTARAKHAND"))); }).Font(FontSmall)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 4.f)).OnClicked(this, &SHtsWorldMapView::OnWorldClicked)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(MapT("map.all_india", TEXT("ALL INDIA"))); }).Font(FontSmall)
					]
				]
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
							SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(MapT("map.start_button", TEXT("START HERE"))); }).Font(ButtonFont)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8.f, 6.f))
							.Visibility_Lambda([this]() { return Mode == EHtsWorldMapMode::View ? EVisibility::Visible : EVisibility::Collapsed; })
							.OnClicked(this, &SHtsWorldMapView::OnCloseClicked)
						[
							SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(MapT("map.close", TEXT("CLOSE MAP  (M)"))); }).Font(FontNormal)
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
	return Mode == EHtsWorldMapMode::ChooseStart ? MapT("map.choose_title", TEXT("Choose where your career starts")) : MapT("map.world_title", TEXT("World map"));
}

FString SHtsWorldMapView::HeaderHint() const
{
	if (Mode == EHtsWorldMapMode::ChooseStart) return MapT("map.hint_choose", TEXT("Click a town, then START HERE."));
	return MapT("map.hint_view", TEXT("Drag the map to move it, scroll to zoom. M or Esc closes the map."));
}

FString SHtsWorldMapView::PanelKind() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FString();
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0) return MapT("map.start_area", TEXT("START AREA")) + TEXT("  |  ") + MapUtf8(W.Regions[static_cast<size_t>(W.FindRegion(W.Areas[static_cast<size_t>(SelectedArea)].Region))].Name).ToUpper();
	if (SelectedRegion >= 0) return MapT("map.region", TEXT("REGION"));
	return Mode == EHtsWorldMapMode::ChooseStart ? MapT("map.your_career", TEXT("YOUR CAREER")) : MapT("map.india", TEXT("INDIA"));
}

FString SHtsWorldMapView::PanelTitle() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S) return FString();
	if (!S->IsReady()) return TEXT("World map unavailable");
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	if (SelectedArea >= 0) return MapUtf8(W.Areas[static_cast<size_t>(SelectedArea)].Name);
	if (SelectedRegion >= 0) return MapUtf8(W.Regions[static_cast<size_t>(SelectedRegion)].Name);
	return Mode == EHtsWorldMapMode::ChooseStart ? MapT("map.pick_town", TEXT("Pick a town")) : MapT("map.whole_india", TEXT("The whole of India"));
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
	return Mode == EHtsWorldMapMode::ChooseStart ? TEXT("Your first job is waiting. Choose the town where it begins; more areas open as your reputation, licence and money grow.")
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
		const FString Road = A.RoadRef.empty() ? FString(MapRoadClassWords(A.RoadClass)) : FString::Printf(TEXT("%s, %s"), *MapUtf8(A.RoadRef), MapRoadClassWords(A.RoadClass));
		// the spot is on a road in or at the town: the panel says how far from the town it lies
		const HtsWorld::LatLon Spot = F.ToLatLon(A.X, A.Y);
		const double Km = HtsWorld::DistanceKm(A.Pos, Spot);
		return FString::Printf(TEXT("You drive: %s\nStart: %s, %.1f km from the town centre\nStart altitude: %s m\nPosition: %.4f N, %.4f E"), *MapUtf8(A.Drive), *Road, Km, *FText::AsNumber(FMath::RoundToInt(F.AltitudeM(A.Z))).ToString(), Spot.Lat, Spot.Lon);
	}
	if (SelectedRegion >= 0)
	{
		const HtsWorld::Region& R = W.Regions[static_cast<size_t>(SelectedRegion)];
		return FString::Printf(TEXT("Landscape of 309 x 309 km (game scale 1:%.0f)\nCentre: %.2f N, %.2f E"), R.Frame.HScale, R.Frame.Lat0, R.Frame.Lon0);
	}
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

void SHtsWorldMapView::CardLines(int32 AreaIndex, FString& OutName, FString& OutInfo, bool& bOutOpen) const
{
	const UHtsWorldMapSubsystem* S = Sys();
	OutName.Reset();
	OutInfo.Reset();
	bOutOpen = false;
	if (!S || !S->IsReady()) return;
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	const HtsWorld::StartArea& A = W.Areas[static_cast<size_t>(AreaIndex)];
	const HtsWorld::UnlockStatus St = HtsWorld::AreaStatus(W, S->GetRules(), S->GetProgress(), AreaIndex);
	OutName = MapUtf8(A.Name);
	bOutOpen = St.bAvailable;
	if (St.bAvailable)
	{
		const HtsWorld::RegionFrame& F = W.Regions[static_cast<size_t>(W.FindRegion(A.Region))].Frame;
		OutInfo = FString::Printf(TEXT("Start at %s m  -  %s"), *FText::AsNumber(FMath::RoundToInt(F.AltitudeM(A.Z))).ToString(), *MapUtf8(A.Drive));
	}
	else OutInfo = MapUtf8(St.Why);
}

FVector2f SHtsWorldMapView::MeasureCard() const
{
	const UHtsWorldMapSubsystem* S = Sys();
	float Width = 220.f;
	const TSharedRef<FSlateFontMeasure> Service = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2f NameSize = Service->Measure(FString(TEXT("Hg")), FontCard);
	const FVector2f InfoSize = Service->Measure(FString(TEXT("Hg")), FontSmall);
	if (S && S->IsReady())
		for (size_t I = 0; I < S->GetWorldMap().Areas.size(); ++I)
		{
			FString Name, Info;
			bool bOpen = false;
			CardLines(static_cast<int32>(I), Name, Info, bOpen);
			const FVector2f A = Service->Measure(Name, FontCard), B = Service->Measure(Info, FontSmall);
			Width = FMath::Max(Width, FMath::Max(A.X, B.X) + 34.f);
		}
	return FVector2f(FMath::Min(Width, 460.f), NameSize.Y + InfoSize.Y + 20.f);
}

TArray<FString> SHtsWorldMapView::HoverLines(FLinearColor& OutStatusColor) const
{
	TArray<FString> Lines;
	OutStatusColor = MapGrey;
	const UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady() || Hover.Kind != HtsWorld::HitKind::Region) return Lines;   // a pin has its card: only the squares of the regions get a tooltip
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	const HtsWorld::Region& R = W.Regions[static_cast<size_t>(Hover.Index)];
	const HtsWorld::UnlockStatus St = HtsWorld::RegionStatus(W, S->GetRules(), S->GetProgress(), Hover.Index);
	Lines.Add(MapUtf8(R.Name));
	Lines.Add(St.bAvailable ? FString(TEXT("Open")) : MapUtf8(St.Why));
	OutStatusColor = St.bAvailable ? MapGreen : MapWarn;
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
	const float Detail = static_cast<float>(M.DetailAmount());
	auto Scr = [&V](const HtsWorld::Vec2& Plane) { return MapPoint(V.ToScreen(Plane)); };
	const HtsWorld::Bounds2 VisiblePlane = M.VisiblePlane();
	const FBox2f Visible(FVector2f(-40.f, -40.f), Size + FVector2f(40.f, 40.f));
	TArray<FBox2f> Taken;   // label rectangles that are placed: later labels keep clear of them

	// the pins first: their cards claim their room, so no label lies under a card
	const std::vector<HtsWorld::PinCard> Pins = M.LayoutPins();
	for (const HtsWorld::PinCard& C : Pins)
	{
		const FVector2f Min = MapPoint(C.CardMin), Max = Min + MapPoint(C.CardSize);
		Taken.Add(FBox2f(Min - FVector2f(4.f, 4.f), Max + FVector2f(4.f, 4.f)));
		const FVector2f Dot = MapPoint(C.Dot);
		Taken.Add(FBox2f(Dot - FVector2f(12.f, 12.f), Dot + FVector2f(12.f, 12.f)));
	}

	// the lines of latitude and longitude
	for (const std::vector<HtsWorld::Vec2>& Line : M.GraticuleCoarse)
	{
		TArray<FVector2f> Pts;
		for (const HtsWorld::Vec2& Q : Line) Pts.Add(Scr(Q));
		P.Lines(Pts, MapGraticule, 1.f, LayerGraticule);
	}
	if (Detail > 0.02f)
		for (const std::vector<HtsWorld::Vec2>& Line : M.GraticuleFine)
		{
			TArray<FVector2f> Pts;
			for (const HtsWorld::Vec2& Q : Line) Pts.Add(Scr(Q));
			P.Lines(Pts, MapAlpha(MapGraticule, Detail * 0.8f), 1.f, LayerGraticule);
		}

	// the land: the neighbours faint, India filled and outlined (every ring at the level of detail that fits the zoom, rings out of view are skipped)
	if (IndexCache.Num() != static_cast<int32>(M.Rings.size())) IndexCache.SetNum(static_cast<int32>(M.Rings.size()));
	for (size_t R = 0; R < M.Rings.size(); ++R)
	{
		const HtsWorld::MapRing& Ring = M.Rings[R];
		if (!MapBoxesOverlap(Ring.Box, VisiblePlane)) continue;
		const size_t Lv = M.LevelFor(Ring);
		const HtsWorld::MapRing::Level& Level = Ring.Levels[Lv];
		TArray<FVector2f> Pts;
		Pts.Reserve(static_cast<int32>(Level.Points.size()) + 1);
		for (const HtsWorld::Vec2& Q : Level.Points) Pts.Add(Scr(Q));
		TArray<TArray<SlateIndex>>& Cache = IndexCache[static_cast<int32>(R)];
		if (Cache.Num() != static_cast<int32>(Ring.Levels.size())) Cache.SetNum(static_cast<int32>(Ring.Levels.size()));
		if (Cache[static_cast<int32>(Lv)].Num() == 0 && !Level.Triangles.empty())
		{
			Cache[static_cast<int32>(Lv)].Reserve(static_cast<int32>(Level.Triangles.size()));
			for (const uint32_t K : Level.Triangles) Cache[static_cast<int32>(Lv)].Add(static_cast<SlateIndex>(K));
		}
		const bool bIndia = Ring.Neighbour < 0;
		P.Fill(Pts, Cache[static_cast<int32>(Lv)], bIndia ? MapLand : MapNeighbourLand, bIndia ? LayerLand : LayerNeighbour);
		if (Pts.Num() > 0) { const FVector2f First = Pts[0]; Pts.Add(First); }   // a copy: UE refuses to add an element of the same array
		if (bIndia)
		{
			P.Lines(Pts, MapAlpha(MapCoast, 0.18f), 5.f, LayerCoast);
			P.Lines(Pts, MapCoast, 1.6f, LayerCoast);
		}
		else P.Lines(Pts, MapNeighbourLine, 1.f, LayerNeighbourLine);
	}

	// the region squares, their names above them
	for (size_t I = 0; I < W.Regions.size(); ++I)
	{
		const HtsWorld::Region& R = W.Regions[I];
		const HtsWorld::UnlockStatus St = HtsWorld::RegionStatus(W, S->GetRules(), S->GetProgress(), static_cast<int32>(I));
		const bool bHover = Hover.Kind == HtsWorld::HitKind::Region && Hover.Index == static_cast<int32>(I);
		const bool bSelected = SelectedRegion == static_cast<int32>(I);
		const FLinearColor Tone = St.bAvailable ? MapGold : MapGrey;
		const float Fade = 1.f - 0.45f * Detail;
		FVector2f Q[4];
		for (size_t K = 0; K < 4; ++K) Q[K] = Scr(M.RegionQuads[I][K]);
		P.FillQuad(Q, MapAlpha(Tone, (bHover ? 0.22f : St.bAvailable ? 0.10f : 0.06f) * (1.f - 0.6f * Detail)), LayerRegionFill);
		TArray<FVector2f> Border = { Q[0], Q[1], Q[2], Q[3], Q[0] };
		P.Lines(Border, MapAlpha(Tone, (bHover || bSelected ? 1.f : 0.7f) * Fade), bSelected ? 3.f : 2.f, LayerRegionBorder);
		const FString Name = MapUtf8(R.Name);
		const FString StateWord = St.bAvailable ? FString(TEXT("OPEN")) : (R.bPlayable ? FString(TEXT("LOCKED")) : FString(TEXT("COMING LATER")));
		const FVector2f NameSize = P.Measure(Name, FontLabel), StateSize = P.Measure(StateWord, FontSmall);
		const FVector2f TopMid = (Q[0] + Q[1]) * 0.5f;
		const FVector2f At(TopMid.X - (NameSize.X + 8.f + StateSize.X) * 0.5f, TopMid.Y - NameSize.Y - 4.f);
		if (Visible.IsInside(At))
		{
			P.Text(Name, At, FontLabel, MapAlpha(Tone, Fade), LayerCityText);
			P.Text(StateWord, At + FVector2f(NameSize.X + 8.f, NameSize.Y - StateSize.Y), FontSmall, MapAlpha(Tone, 0.85f * Fade), LayerCityText);
			Taken.Add(FBox2f(At, At + FVector2f(NameSize.X + 8.f + StateSize.X, NameSize.Y)));
		}
	}

	// the neighbours by name (faint), where there is room
	for (size_t N = 0; N < W.Neighbours.size(); ++N)
	{
		const HtsWorld::MapRing* Biggest = nullptr;
		for (const HtsWorld::MapRing& Ring : M.Rings)
			if (Ring.Neighbour == static_cast<int>(N) && (!Biggest || Ring.Levels[0].Points.size() > Biggest->Levels[0].Points.size())) Biggest = &Ring;
		if (!Biggest) continue;
		const FString Name = MapUtf8(W.Neighbours[N].Name).ToUpper();
		const FVector2f NameSize = P.Measure(Name, FontSmall);
		const FVector2f Centre = Scr(Biggest->Box.Centre());
		const FVector2f At = Centre - NameSize * 0.5f;
		const FBox2f Rect(At - FVector2f(3.f, 2.f), At + NameSize + FVector2f(3.f, 2.f));
		if (!Visible.IsInside(Centre)) continue;
		bool bFree = true;
		for (const FBox2f& T : Taken)
			if (Rect.Intersect(T)) { bFree = false; break; }
		if (!bFree) continue;
		P.Text(Name, At, FontSmall, MapAlpha(MapNeighbourLine, 1.8f), LayerCityText);
		Taken.Add(Rect);
	}

	// the cities: a dot each, a name where there is room (the biggest cities choose first); the towns of the pins are named by their cards
	for (const int32 CityIndex : CityOrder)
	{
		if (PinTowns.Contains(CityIndex)) continue;
		const HtsWorld::City& C = W.Cities[static_cast<size_t>(CityIndex)];
		const float CityFade = C.Tier == 1 ? 1.f : Detail;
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

	// the pins: a line from the town to its card, the dot on the town, the card with the name and what you drive
	for (const HtsWorld::PinCard& C : Pins)
	{
		const bool bHover = Hover.Kind == HtsWorld::HitKind::Area && Hover.Index == C.Area;
		const bool bSelected = SelectedArea == C.Area;
		FString Name, Info;
		bool bOpen = false;
		CardLines(C.Area, Name, Info, bOpen);
		const FLinearColor Tone = bOpen ? MapGold : MapGrey;
		const FVector2f Dot = MapPoint(C.Dot), Min = MapPoint(C.CardMin), CardSize = MapPoint(C.CardSize);
		TArray<FVector2f> Leader = { Dot, MapPoint(C.LeaderEnd) };
		P.Lines(Leader, MapAlpha(bSelected || bHover ? FLinearColor::White : Tone, 0.85f), 1.5f, LayerLeader);
		P.Disc(Dot, bSelected || bHover ? 7.f : 5.5f, MapAlpha(Tone, 1.f), FLinearColor::White, 1.5f, LayerDot);
		if (bSelected)
		{
			TArray<FVector2f> Ring;
			const float Pulse = 12.f + 2.5f * FMath::Sin(static_cast<float>(Seconds) * 4.f);
			for (int32 K = 0; K <= 24; ++K) Ring.Add(Dot + FVector2f(FMath::Cos(K * UE_TWO_PI / 24.f), FMath::Sin(K * UE_TWO_PI / 24.f)) * Pulse);
			P.Lines(Ring, MapAlpha(MapGold, 0.8f), 2.f, LayerDot);
		}
		P.Box(Min, CardSize, FLinearColor(0.01f, 0.015f, 0.025f, bHover ? 0.97f : 0.90f), LayerCardPlate);
		P.Box(Min, FVector2f(4.f, CardSize.Y), Tone, LayerCardLine);
		TArray<FVector2f> Frame = { Min, Min + FVector2f(CardSize.X, 0.f), Min + CardSize, Min + FVector2f(0.f, CardSize.Y), Min };
		P.Lines(Frame, MapAlpha(bSelected || bHover ? MapGold : MapGrey, bSelected ? 1.f : 0.6f), bSelected ? 2.5f : 1.2f, LayerCardLine);
		const FVector2f NameSize = P.Measure(Name, FontCard);
		P.Text(Name, Min + FVector2f(14.f, 6.f), FontCard, bOpen ? MapText : MapGrey, LayerCardText);
		P.Text(Info, Min + FVector2f(14.f, 6.f + NameSize.Y + 3.f), FontSmall, bOpen ? MapGrey : MapWarn, LayerCardText);
	}

	// the truck
	if (bPlayerValid)
	{
		const FVector2f At = Scr(W.Projection.Forward(PlayerPos));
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

	// the legend and the credit of the land
	const float Left = 28.f;
	float Y = Size.Y - 30.f;
	if (!W.OutlineCredit.empty())
	{
		P.Text(MapUtf8(W.OutlineCredit) + TEXT("  (public domain, India point of view)"), FVector2f(Left, Y), FontSmall, MapGrey, LayerCityText);
		Y -= 18.f;
	}
	P.Text(MapT("map.legend", TEXT("Gold: open    Grey: locked or coming later    Game scale 1:19 across, 1:10 up")), FVector2f(Left, Y), FontSmall, MapGrey, LayerCityText);

	// the tooltip of the region square under the mouse
	FLinearColor StatusColor;
	const TArray<FString> Tip = HoverLines(StatusColor);
	if (bMouseInside && !bDragging && Tip.Num() > 0 && !M.IsGliding())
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
			P.Text(Tip[I], FVector2f(At.X, Line), F, I == 0 ? MapText : StatusColor, LayerTipText);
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
	if (Size != LastMapSize)
	{
		LastMapSize = Size;
		M.SetMapRect(HtsWorld::Vec2(0.0, 0.0), HtsWorld::Vec2(FMath::Max(200.f, Size.X - MapPanelWidth), Size.Y));
	}
	const bool bWasGliding = M.IsGliding();
	M.Update(InDeltaTime);
	if (bWasGliding) Hover = HtsWorld::Hit();
	else if (bMouseInside && !bDragging) UpdateHover(MouseLocal);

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
	// the map of the running game opens on the truck
	if (Mode == EHtsWorldMapMode::View && bPlayerValid && !bCenteredOnPlayer)
	{
		bCenteredOnPlayer = true;
		HtsWorld::MapView V = M.View();
		V.Centre = S->GetWorldMap().Projection.Forward(PlayerPos);
		V.PixelsPerMetre = FMath::Max(V.PixelsPerMetre, M.ViewOfWorld().PixelsPerMetre * 6.0);
		M.SetView(V);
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
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	const HtsWorld::Hit H = S->GetModel().HitTest(HtsWorld::Vec2(Local.X, Local.Y));
	if (H.Kind == HtsWorld::HitKind::Area)
	{
		SelectedArea = H.Index;
		SelectedRegion = W.FindRegion(W.Areas[static_cast<size_t>(H.Index)].Region);
	}
	else if (H.Kind == HtsWorld::HitKind::Region)
	{
		SelectedRegion = H.Index;
		SelectedArea = -1;
	}
	// a click on empty map keeps the selection: START HERE stays where it is
}

FString SHtsWorldMapView::MapT(const char* Key, const TCHAR* Fallback) const
{
	const UHtsUiSubsystem* U = UHtsUiSubsystem::Get(Sys());
	return (U && U->IsReady() && U->GetStrings().Has(Key)) ? U->T(Key) : FString(Fallback);
}

void SHtsWorldMapView::CycleArea(int32 Dir)
{
	UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady() || Mode != EHtsWorldMapMode::ChooseStart) return;
	const HtsWorld::WorldMap& W = S->GetWorldMap();
	const int32 Count = static_cast<int32>(W.Areas.size());
	if (Count <= 0) return;
	SelectedArea = SelectedArea < 0 ? (Dir > 0 ? 0 : Count - 1) : (SelectedArea + Dir + Count) % Count;
	SelectedRegion = W.FindRegion(W.Areas[static_cast<size_t>(SelectedArea)].Region);
}

void SHtsWorldMapView::GoHome()
{
	if (UHtsWorldMapSubsystem* S = Sys())
		if (S->IsReady()) S->GetModel().GlideTo(S->GetModel().ViewHome());
}

void SHtsWorldMapView::GoWorld()
{
	if (UHtsWorldMapSubsystem* S = Sys())
		if (S->IsReady()) S->GetModel().GlideTo(S->GetModel().ViewOfWorld());
}

void SHtsWorldMapView::ZoomBy(double Factor)
{
	if (UHtsWorldMapSubsystem* S = Sys())
		if (S->IsReady())
		{
			const HtsWorld::MapModel& M = S->GetModel();
			HtsWorld::MapView Target = M.View();
			Target.PixelsPerMetre *= Factor;
			S->GetModel().GlideTo(Target);   // clamped to the limits by the model; the middle of the map stays where it is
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
	else if (UHtsWorldMapSubsystem* Subsys = Sys()) Subsys->OnChooseBackRequested.Broadcast();
}

FReply SHtsWorldMapView::OnStartClicked()
{
	StartSelected();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnZoomInClicked()
{
	ZoomBy(1.6);
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnZoomOutClicked()
{
	ZoomBy(1.0 / 1.6);
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnHomeClicked()
{
	GoHome();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnWorldClicked()
{
	GoWorld();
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
		GoHome();
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	// a press may become a drag of the map or a click: that is known when the mouse is released
	bLeftDown = true;
	bDragging = false;
	DragStart = DragLast = Local;
	return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

FReply SHtsWorldMapView::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bLeftDown) return FReply::Unhandled();
	bLeftDown = false;
	const bool bWasDrag = bDragging;
	bDragging = false;
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	MouseLocal = Local;
	if (!bWasDrag) ClickAt(Local);
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SHtsWorldMapView::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	MouseLocal = Local;
	bMouseInside = true;
	if (bLeftDown)
	{
		if (!bDragging && (Local - DragStart).Size() > 5.f) bDragging = true;   // a few pixels of wobble are still a click
		if (bDragging)
		{
			if (UHtsWorldMapSubsystem* S = Sys())
				if (S->IsReady()) S->GetModel().Pan(HtsWorld::Vec2(Local.X - DragLast.X, Local.Y - DragLast.Y));
			Hover = HtsWorld::Hit();
		}
		DragLast = Local;
		return FReply::Handled();
	}
	UpdateHover(Local);
	return FReply::Unhandled();
}

void SHtsWorldMapView::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	if (bLeftDown) return;   // the mouse is captured: the drag goes on outside the map
	bMouseInside = false;
	Hover = HtsWorld::Hit();
}

FReply SHtsWorldMapView::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UHtsWorldMapSubsystem* S = Sys();
	if (!S || !S->IsReady()) return FReply::Unhandled();
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	S->GetModel().ZoomAt(HtsWorld::Vec2(Local.X, Local.Y), FMath::Pow(1.2, static_cast<double>(MouseEvent.GetWheelDelta())));   // the point under the mouse stays under it
	Hover = HtsWorld::Hit();
	return FReply::Handled();
}

FReply SHtsWorldMapView::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const UHtsWorldMapSubsystem* S = Sys();
	if (Key == EKeys::M)
	{
		RequestClose();
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::BackSpace)
	{
		if (S && S->IsReady() && !S->GetModel().IsHome()) GoHome();
		else RequestClose();
		return FReply::Handled();
	}
	if (Key == EKeys::Home)
	{
		GoHome();
		return FReply::Handled();
	}
	if (Key == EKeys::End)
	{
		GoWorld();
		return FReply::Handled();
	}
	if (Key == EKeys::Equals || Key == EKeys::Add || Key == EKeys::PageUp)
	{
		ZoomBy(1.6);
		return FReply::Handled();
	}
	if (Key == EKeys::Hyphen || Key == EKeys::Subtract || Key == EKeys::PageDown)
	{
		ZoomBy(1.0 / 1.6);
		return FReply::Handled();
	}
	if (Key == EKeys::Right || Key == EKeys::Down || Key == EKeys::Tab || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_RightShoulder)
	{
		CycleArea(+1);
		return FReply::Handled();
	}
	if (Key == EKeys::Left || Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftShoulder)
	{
		CycleArea(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Gamepad_FaceButton_Right) { RequestClose(); return FReply::Handled(); }   // B
	if ((Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) && CanStart())
	{
		StartSelected();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FCursorReply SHtsWorldMapView::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	if (bDragging) return FCursorReply::Cursor(EMouseCursor::GrabHandClosed);
	if (Hover.Kind != HtsWorld::HitKind::None) return FCursorReply::Cursor(EMouseCursor::Hand);
	return FCursorReply::Cursor(EMouseCursor::GrabHand);
}
