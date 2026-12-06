#include "UI/SHtsUiControls.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "UI/Core/HtsUiCue.h"
#include "UI/HtsUiStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	bool UiCtlIsAccept(const FKey& K)
	{
		return K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom;
	}

	bool UiCtlIsLeft(const FKey& K) { return K == EKeys::Left || K == EKeys::Gamepad_DPad_Left; }
	bool UiCtlIsRight(const FKey& K) { return K == EKeys::Right || K == EKeys::Gamepad_DPad_Right; }

	FLinearColor UiCtlWithAlpha(FLinearColor C, float A)
	{
		C.A *= A;
		return C;
	}

	FVector2f UiCtlSize(const FGeometry& G)
	{
		return FVector2f(G.GetLocalSize());
	}
}

// ------------------------------------------------------------------------------------------------ SHtsButton

void SHtsButton::Construct(const FArguments& InArgs)
{
	Label = InArgs._Label;
	OnClickedDelegate = InArgs._OnClicked;
	bPrimaryLook = InArgs._bPrimary;
	bDangerLook = InArgs._bDanger;
	bLockedState = InArgs._bLocked;
	const int32 Size = InArgs._FontSize;
	const EHorizontalAlignment Align = InArgs._bCentered ? HAlign_Center : HAlign_Left;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(HtsUiStyle::Rounded8())
		.BorderBackgroundColor_Lambda([this]() { return FSlateColor((bFocused || bHovered) && !bLockedState ? UiCtlWithAlpha(HtsUiStyle::Marigold(), 0.85f) : FLinearColor::Transparent); })
		.Padding(FMargin(1.5f))
		[
		SNew(SBorder)
		.BorderImage(HtsUiStyle::Rounded8())
		.BorderBackgroundColor_Lambda([this]() { return FSlateColor(Background()); })
		.Padding(FMargin(0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(8.f, 9.f, 0.f, 9.f))
			[
				SNew(SBox).WidthOverride(5.f)
				[
					SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor_Lambda([this]() { return FSlateColor(AccentColour()); })
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(Align).Padding(FMargin(16.f, 11.f, 16.f, 11.f))
			[
				SAssignNew(LabelText, STextBlock)
				.Text(FText::FromString(Label))
				.Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, Size))
				.ColorAndOpacity_Lambda([this]() { return FSlateColor(TextColour()); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 18.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(InArgs._Hint))
				.Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, FMath::Max(12, FMath::RoundToInt(Size * 0.72f))))
				.ColorAndOpacity_Lambda([this]() { return FSlateColor(bPrimaryLook && !bLockedState ? UiCtlWithAlpha(HtsUiStyle::Ink(), 0.78f) : HtsUiStyle::Muted()); })
			]
		]
		]
	];
}

FLinearColor SHtsButton::Background() const
{
	const bool bLit = bFocused || bHovered;
	if (bLockedState) return UiCtlWithAlpha(HtsUiStyle::Panel(), 0.65f);
	if (bPrimaryLook)
	{
		if (bPressed) return HtsUiStyle::Saffron();
		return bLit ? HtsUiStyle::Marigold() : HtsUiStyle::Saffron();
	}
	if (bPressed) return HtsUiStyle::Hex(0x3A2D24);
	return bLit ? HtsUiStyle::Hex(0x0E5A63, 0.94f) : UiCtlWithAlpha(HtsUiStyle::Hex(0x0F181D), 0.62f);   // the lit button is a deep glacier teal, the others a dark glass
}

FLinearColor SHtsButton::TextColour() const
{
	if (bLockedState) return UiCtlWithAlpha(HtsUiStyle::Muted(), 0.55f);
	if (bPrimaryLook) return HtsUiStyle::Ink();
	if (bDangerLook) return (bFocused || bHovered) ? HtsUiStyle::Hex(0xFFB3A8) : HtsUiStyle::Hex(0xFF8F82);
	return (bFocused || bHovered) ? HtsUiStyle::Cream() : UiCtlWithAlpha(HtsUiStyle::Cream(), 0.88f);
}

FLinearColor SHtsButton::AccentColour() const
{
	const bool bLit = bFocused || bHovered;
	if (bLockedState) return FLinearColor::Transparent;
	if (bPrimaryLook) return bLit ? HtsUiStyle::Ink() : FLinearColor::Transparent;
	if (bDangerLook) return bLit ? HtsUiStyle::Red() : UiCtlWithAlpha(HtsUiStyle::Red(), 0.55f);
	return bLit ? HtsUiStyle::Saffron() : FLinearColor::Transparent;
}

void SHtsButton::SetLocked(bool bLocked)
{
	bLockedState = bLocked;
}

void SHtsButton::SetLabel(const FString& NewLabel)
{
	Label = NewLabel;
	if (LabelText.IsValid()) LabelText->SetText(FText::FromString(Label));
}

void SHtsButton::Click()
{
	if (bLockedState) return;
	OnClickedDelegate.ExecuteIfBound();
}

FReply SHtsButton::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (UiCtlIsAccept(InKeyEvent.GetKey()))
	{
		Click();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SHtsButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bPressed = true;
	FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::Mouse);
	return FReply::Handled().CaptureMouse(AsShared());
}

FReply SHtsButton::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed) return FReply::Unhandled();
	bPressed = false;
	const bool bInside = MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition());
	if (bInside) Click();
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SHtsButton::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	HtsUiStyle::SetUsesGamepad(false);
	if (!bFocused && !bPressed) FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::Mouse);   // the mouse and the keyboard light the same single item
	return FReply::Unhandled();
}

void SHtsButton::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
}

void SHtsButton::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
}

FReply SHtsButton::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	bFocused = true;
	if (InFocusEvent.GetCause() != EFocusCause::SetDirectly) HtsUi::EmitCue(HtsUi::Cue::FocusMoved);   // a screen that opens sets its focus directly: it makes the one sound of the screen change only
	return SCompoundWidget::OnFocusReceived(MyGeometry, InFocusEvent);
}

void SHtsButton::OnFocusLost(const FFocusEvent& InFocusEvent)
{
	bFocused = false;
	bPressed = false;
	SCompoundWidget::OnFocusLost(InFocusEvent);
}

// ------------------------------------------------------------------------------------------------ SHtsBar

void SHtsBar::Construct(const FArguments& InArgs)
{
	BarHeight = InArgs._Height;
	Fraction = InArgs._Fraction;
	FillColour = InArgs._FillColour;
}

FVector2D SHtsBar::ComputeDesiredSize(float) const
{
	return FVector2D(120.0, BarHeight);
}

int32 SHtsBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = UiCtlSize(AllottedGeometry);
	const float H = FMath::Min(BarHeight, Size.Y);
	const float Y = (Size.Y - H) * 0.5f;
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, H), FSlateLayoutTransform(FVector2f(0.f, Y))), HtsUiStyle::Rounded8(), ESlateDrawEffect::None, HtsUiStyle::Hex(0x26363E));
	const float F = FMath::Clamp(Fraction.Get(0.f), 0.f, 1.f);
	if (F > 0.f)
	{
		const FLinearColor Fill = FillColour.IsSet() ? FillColour.Get(HtsUiStyle::Saffron()) : HtsUiStyle::Saffron();
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(FMath::Max(H, Size.X * F), H), FSlateLayoutTransform(FVector2f(0.f, Y))), HtsUiStyle::Rounded8(), ESlateDrawEffect::None, Fill);
	}
	return LayerId + 2;
}

// ------------------------------------------------------------------------------------------------ SHtsBand

void SHtsBand::Construct(const FArguments& InArgs)
{
	BandHeight = InArgs._Height;
	bFlipped = InArgs._bFlip;
}

FVector2D SHtsBand::ComputeDesiredSize(float) const
{
	return FVector2D(100.0, BandHeight);
}

int32 SHtsBand::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = UiCtlSize(AllottedGeometry);
	const float H = BandHeight;
	const FLinearColor Colours[4] = { HtsUiStyle::Marigold(), HtsUiStyle::Red(), HtsUiStyle::Teal(), HtsUiStyle::Cream() };
	// a thin ink base so the pattern reads on any background
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, H), FSlateLayoutTransform(FVector2f(0.f, 0.f))), HtsUiStyle::White(), ESlateDrawEffect::None, HtsUiStyle::Hex(0x05090C, 0.85f));
	const float Cell = H;
	const int32 Count = FMath::Min(400, FMath::CeilToInt(Size.X / Cell));
	for (int32 I = 0; I < Count; ++I)
	{
		const float X = I * Cell;
		const FLinearColor C = Colours[(bFlipped ? Count - 1 - I : I) % 4];
		// the diamond of every cell, in the colour of the cell, with a small ink diamond in it
		const float D = Cell * 0.62f;
		FSlateDrawElement::MakeRotatedBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(D, D), FSlateLayoutTransform(FVector2f(X + (Cell - D) * 0.5f, (H - D) * 0.5f))), HtsUiStyle::White(), ESlateDrawEffect::None,
			FMath::DegreesToRadians(45.f), TOptional<FVector2f>(FVector2f(D * 0.5f, D * 0.5f)), FSlateDrawElement::RelativeToElement, C);
		const float S = D * 0.38f;
		FSlateDrawElement::MakeRotatedBox(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(S, S), FSlateLayoutTransform(FVector2f(X + (Cell - S) * 0.5f, (H - S) * 0.5f))), HtsUiStyle::White(), ESlateDrawEffect::None,
			FMath::DegreesToRadians(45.f), TOptional<FVector2f>(FVector2f(S * 0.5f, S * 0.5f)), FSlateDrawElement::RelativeToElement, HtsUiStyle::Hex(0x05090C));
	}
	return LayerId + 3;
}

// ------------------------------------------------------------------------------------------------ SHtsRow

void SHtsRow::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	Detail = InArgs._Detail;
	Value = InArgs._Value;
	Fraction = InArgs._Fraction;
	On = InArgs._On;
	OnStepDelegate = InArgs._OnStep;
	OnFractionDelegate = InArgs._OnFraction;
	OnActivateDelegate = InArgs._OnActivate;
	OnFocusedDelegate = InArgs._OnFocused;

	const FSlateFontInfo LabelFont = HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 23);
	const FSlateFontInfo ValueFont = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 23);
	const auto ValueText = [this]() { return FText::FromString(Value.Get(FString())); };
	const auto ArrowColour = [this]() { return FSlateColor((bFocused || bHovered) ? HtsUiStyle::Saffron() : UiCtlWithAlpha(HtsUiStyle::Muted(), 0.6f)); };

	if (Kind == EHtsRowKind::Card)
	{
		// a contract card of the job board: dark when idle; the selected one is cream inside a red ornate frame
		const auto Sel = [this]() { return bFocused || bHovered; };
		const bool bUrg = InArgs._bUrgent;
		FString Dist = InArgs._Extra, Time;
		int32 Dot = INDEX_NONE;
		if (InArgs._Extra.FindChar(static_cast<TCHAR>(0x00B7), Dot)) { Dist = InArgs._Extra.Left(Dot); Time = InArgs._Extra.Mid(Dot + 1); }
		else { Dist = InArgs._Extra; Time.Reset(); }
		Dist.TrimStartAndEndInline();
		Time.TrimStartAndEndInline();
		ChildSlot
		[
			SNew(SBorder).BorderImage(HtsUiStyle::Rounded8())
			.BorderBackgroundColor_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x1FA3A8) : HtsUiStyle::Hex(0x26363E)); })
			.Padding(FMargin(3.f))
			[
				SNew(SBorder).BorderImage(HtsUiStyle::Rounded8())
				.BorderBackgroundColor_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Cream() : UiCtlWithAlpha(HtsUiStyle::Panel(), 0.92f)); })
				.Padding(FMargin(18.f, 10.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 16.f, 0.f))
					[
						SNew(SBox).Visibility(InArgs._Photo ? EVisibility::Visible : EVisibility::Collapsed).WidthOverride(104.f).HeightOverride(70.f)
						[
							SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x1FA3A8) : HtsUiStyle::Hex(0x32454E)); }).Padding(FMargin(2.f))
							[
								SNew(SImage).Image(InArgs._Photo)
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
					[
						SNew(SBox).Visibility(InArgs._Photo ? EVisibility::Collapsed : EVisibility::Visible).WidthOverride(8.f)
						[
							SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(bUrg ? HtsUiStyle::Red() : HtsUiStyle::Marigold()))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(InArgs._Label)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 22)).AutoWrapText(true)
							.ColorAndOpacity_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Ink() : HtsUiStyle::Cream()); })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(InArgs._Sub)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 22))
							.ColorAndOpacity_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x32454E) : HtsUiStyle::Muted()); })
						]
					]
					// as in the concept: thin dividers, then the pay over the distance, then the time left (Extra = "distance · time")
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(8.f, 2.f, 10.f, 2.f))
					[
						SNew(SBox).WidthOverride(1.f)[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x32454E, 0.35f) : HtsUiStyle::Hex(0xE8A317, 0.22f)); }) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).HAlign(HAlign_Left)
					[
						SNew(SBox).MinDesiredWidth(112.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text_Lambda(ValueText).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 25))
								.ColorAndOpacity_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x0E5A63) : HtsUiStyle::Marigold()); })
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(Dist)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 21))
								.ColorAndOpacity_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x32454E) : HtsUiStyle::Muted()); })
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(10.f, 2.f, 10.f, 2.f))
					[
						SNew(SBox).WidthOverride(1.f)[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor_Lambda([Sel]() { return FSlateColor(Sel() ? HtsUiStyle::Hex(0x32454E, 0.35f) : HtsUiStyle::Hex(0xE8A317, 0.22f)); }) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).HAlign(HAlign_Left)
					[
						SNew(SBox).MinDesiredWidth(84.f)
						[
							SNew(STextBlock).Text(FText::FromString(Time)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 21))
							.ColorAndOpacity_Lambda([Sel, bUrg]() { return FSlateColor(bUrg ? HtsUiStyle::Red() : (Sel() ? HtsUiStyle::Ink() : HtsUiStyle::Cream())); })
						]
					]
				]
			]
		];
		return;
	}


	TSharedRef<SHorizontalBox> ValueWidget = SNew(SHorizontalBox);
	switch (Kind)
	{
	case EHtsRowKind::Choice:
		ValueWidget->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("<"))).Font(ValueFont).ColorAndOpacity_Lambda(ArrowColour)
		];
		ValueWidget->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Center)
		[
			SNew(STextBlock).Text_Lambda(ValueText).Font(ValueFont).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
		];
		ValueWidget->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT(">"))).Font(ValueFont).ColorAndOpacity_Lambda(ArrowColour)
		];
		break;
	case EHtsRowKind::Toggle:
		ValueWidget->AddSlot().FillWidth(1.f)
		[
			SNullWidget::NullWidget
		];
		ValueWidget->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(HtsUiStyle::Rounded14())
			.BorderBackgroundColor_Lambda([this]() { return FSlateColor(On.Get(false) ? HtsUiStyle::Leaf() : HtsUiStyle::Hex(0x32454E)); })
			.Padding(FMargin(22.f, 3.f))
			[
				SNew(STextBlock).Text_Lambda(ValueText).Font(ValueFont).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
			]
		];
		break;
	case EHtsRowKind::Slider:
		ValueWidget->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SAssignNew(BarWidget, SHtsBar).Height(12.f).Fraction_Lambda([this]() { return Fraction.Get(0.f); })
		];
		ValueWidget->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(14.f, 0.f, 0.f, 0.f))
		[
			SNew(SBox).MinDesiredWidth(74.f).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Text_Lambda(ValueText).Font(ValueFont).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
			]
		];
		break;
	default:
		ValueWidget->AddSlot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text_Lambda(ValueText).Font(ValueFont)
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(Kind == EHtsRowKind::Action && (bFocused || bHovered) ? HtsUiStyle::Marigold() : HtsUiStyle::Cream()); })
		];
		break;
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(HtsUiStyle::Rounded8())
		.BorderBackgroundColor_Lambda([this]() { return FSlateColor(Background()); })
		.Padding(FMargin(22.f, 11.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(InArgs._bNarrowLabel ? 0.40f : 0.52f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(InArgs._Label)).Font(LabelFont).AutoWrapText(true)
				.ColorAndOpacity_Lambda([this]() { return FSlateColor((bFocused || bHovered) ? HtsUiStyle::Cream() : UiCtlWithAlpha(HtsUiStyle::Cream(), 0.82f)); })
			]
			+ SHorizontalBox::Slot().FillWidth(InArgs._bNarrowLabel ? 0.60f : 0.48f).VAlign(VAlign_Center)
			[
				ValueWidget
			]
		]
	];
}

FLinearColor SHtsRow::Background() const
{
	return (bFocused || bHovered) ? HtsUiStyle::PanelRaised() : UiCtlWithAlpha(HtsUiStyle::Panel(), 0.80f);
}

void SHtsRow::Step(int32 Direction)
{
	if (Kind != EHtsRowKind::Choice && Kind != EHtsRowKind::Toggle && Kind != EHtsRowKind::Slider) return;
	OnStepDelegate.ExecuteIfBound(Direction);
	HtsUi::EmitCue(HtsUi::Cue::ValueChanged);
}

void SHtsRow::SetFractionFromMouse(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!BarWidget.IsValid()) return;
	const FGeometry BarGeometry = BarWidget->GetCachedGeometry();
	const FVector2f Local = FVector2f(BarGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const float Width = FMath::Max(1.f, UiCtlSize(BarGeometry).X);
	OnFractionDelegate.ExecuteIfBound(FMath::Clamp(Local.X / Width, 0.f, 1.f));
}

FReply SHtsRow::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const bool bAdjustable = Kind == EHtsRowKind::Choice || Kind == EHtsRowKind::Toggle || Kind == EHtsRowKind::Slider;
	if (bAdjustable && UiCtlIsLeft(Key)) { Step(-1); return FReply::Handled(); }
	if (bAdjustable && UiCtlIsRight(Key)) { Step(+1); return FReply::Handled(); }
	if (UiCtlIsAccept(Key))
	{
		if (Kind == EHtsRowKind::Choice || Kind == EHtsRowKind::Toggle) { Step(+1); return FReply::Handled(); }
		if (Kind == EHtsRowKind::Action || Kind == EHtsRowKind::Value || Kind == EHtsRowKind::Card) { OnActivateDelegate.ExecuteIfBound(); return FReply::Handled(); }
	}
	return FReply::Unhandled();
}

FReply SHtsRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::Mouse);
	if (Kind == EHtsRowKind::Slider)
	{
		bDragging = true;
		HtsUi::EmitCue(HtsUi::Cue::ValueChanged);   // one sound for the grab, none while the bar is dragged
		SetFractionFromMouse(MyGeometry, MouseEvent);
		return FReply::Handled().CaptureMouse(AsShared());
	}
	const FVector2f Local = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const FVector2f Size = UiCtlSize(MyGeometry);
	if (Kind == EHtsRowKind::Choice)
	{
		const float ValueX = (Local.X - Size.X * 0.52f) / FMath::Max(1.f, Size.X * 0.48f);   // 0 .. 1 across the value area
		Step((ValueX >= 0.f && ValueX < 0.25f) ? -1 : +1);                                    // the left quarter steps back, everything else forward
		return FReply::Handled();
	}
	if (Kind == EHtsRowKind::Toggle) { Step(+1); return FReply::Handled(); }
	if (Kind == EHtsRowKind::Action || Kind == EHtsRowKind::Value || Kind == EHtsRowKind::Card) { OnActivateDelegate.ExecuteIfBound(); return FReply::Handled(); }
	return FReply::Unhandled();
}

FReply SHtsRow::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bDragging && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bDragging = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

FReply SHtsRow::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	HtsUiStyle::SetUsesGamepad(false);
	if (bDragging)
	{
		SetFractionFromMouse(MyGeometry, MouseEvent);
		return FReply::Handled();
	}
	if (!bFocused) FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::Mouse);
	return FReply::Unhandled();
}

FReply SHtsRow::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Kind != EHtsRowKind::Choice && Kind != EHtsRowKind::Slider && Kind != EHtsRowKind::Toggle) return FReply::Unhandled();
	Step(MouseEvent.GetWheelDelta() > 0.f ? +1 : -1);
	return FReply::Handled();
}

void SHtsRow::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
}

void SHtsRow::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
}

FReply SHtsRow::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	bFocused = true;
	if (InFocusEvent.GetCause() != EFocusCause::SetDirectly) HtsUi::EmitCue(HtsUi::Cue::FocusMoved);
	OnFocusedDelegate.ExecuteIfBound(Detail);
	return SCompoundWidget::OnFocusReceived(MyGeometry, InFocusEvent);
}

void SHtsRow::OnFocusLost(const FFocusEvent& InFocusEvent)
{
	bFocused = false;
	bDragging = false;
	SCompoundWidget::OnFocusLost(InFocusEvent);
}

// ------------------------------------------------------------------------------------------------ SHtsHintBar

void SHtsHintBar::Construct(const FArguments& InArgs)
{
	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	for (const FHtsHint& Hint : InArgs._Hints)
	{
		const FHtsHint Copy = Hint;
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(HtsUiStyle::Rounded8())
			.BorderBackgroundColor(FSlateColor(HtsUiStyle::Cream()))
			.Padding(FMargin(11.f, 2.f))
			[
				SNew(STextBlock)
				.Text_Lambda([Copy]() { return FText::FromString(HtsUiStyle::UsesGamepad() ? Copy.Gamepad : Copy.Keyboard); })
				.Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 19))
				.ColorAndOpacity(FSlateColor(HtsUiStyle::Ink()))
			]
		];
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(9.f, 0.f, 30.f, 0.f))
		[
			SNew(STextBlock).Text(FText::FromString(Copy.Text)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 21)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
		];
	}
	ChildSlot[Box];
}

// ------------------------------------------------------------------------------------------------ SHtsFade

void SHtsFade::Construct(const FArguments& InArgs)
{
	Colour = InArgs._Colour;
	bReversed = InArgs._bToLeft;
}

FVector2D SHtsFade::ComputeDesiredSize(float) const
{
	return FVector2D(80.0, 80.0);
}

int32 SHtsFade::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = UiCtlSize(AllottedGeometry);
	FLinearColor Clear = Colour;
	Clear.A = 0.f;
	TArray<FSlateGradientStop> Stops;
	Stops.Add(FSlateGradientStop(FVector2f(0.f, 0.f), bReversed ? Clear : Colour));
	Stops.Add(FSlateGradientStop(FVector2f(Size.X, 0.f), bReversed ? Colour : Clear));
	FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Stops), Orient_Horizontal, ESlateDrawEffect::None);   // left to right: the stops sit at x = 0 and x = width
	return LayerId + 1;
}

// ------------------------------------------------------------------------------------------------ SHtsPill

void SHtsPill::Construct(const FArguments& InArgs)
{
	OnStepDelegate = InArgs._OnStep;
	const TAttribute<FString> Value = InArgs._Value;
	const auto Lit = [this]() { return bHovered || bFocused; };
	ChildSlot
	[
		SNew(SBorder).BorderImage(HtsUiStyle::Rounded8())
		.BorderBackgroundColor_Lambda([Lit]() { return FSlateColor(Lit() ? HtsUiStyle::Saffron() : HtsUiStyle::Hex(0x32454E)); })
		.Padding(FMargin(2.f))
		[
			SNew(SBorder).BorderImage(HtsUiStyle::Rounded8())
			.BorderBackgroundColor_Lambda([Lit]() { return FSlateColor(Lit() ? HtsUiStyle::PanelRaised() : UiCtlWithAlpha(HtsUiStyle::Panel(), 0.92f)); })
			.Padding(FMargin(12.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(STextBlock).Text(FText::FromString(InArgs._Label)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 19)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([Value]() { return FText::FromString(Value.Get(FString())); }).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold,  21)).OverflowPolicy(ETextOverflowPolicy::Ellipsis).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("v"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 20)).ColorAndOpacity_Lambda([Lit]() { return FSlateColor(Lit() ? HtsUiStyle::Marigold() : HtsUiStyle::Muted()); })
				]
			]
		]
	];
}

FReply SHtsPill::OnKeyDown(const FGeometry&, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Right || K == EKeys::Gamepad_FaceButton_Bottom || K == EKeys::Gamepad_DPad_Right) { OnStepDelegate.ExecuteIfBound(1); return FReply::Handled(); }
	if (K == EKeys::Left || K == EKeys::Gamepad_DPad_Left) { OnStepDelegate.ExecuteIfBound(-1); return FReply::Handled(); }
	return FReply::Unhandled();
}

FReply SHtsPill::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition())) return FReply::Unhandled();
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) { OnStepDelegate.ExecuteIfBound(1); return FReply::Handled(); }
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton) { OnStepDelegate.ExecuteIfBound(-1); return FReply::Handled(); }
	return FReply::Unhandled();
}

FReply SHtsPill::OnMouseWheel(const FGeometry&, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetWheelDelta() == 0.f) return FReply::Unhandled();
	OnStepDelegate.ExecuteIfBound(MouseEvent.GetWheelDelta() > 0.f ? -1 : 1);
	return FReply::Handled();
}

void SHtsPill::OnMouseEnter(const FGeometry& G, const FPointerEvent& E) { SCompoundWidget::OnMouseEnter(G, E); bHovered = true; }
void SHtsPill::OnMouseLeave(const FPointerEvent& E) { SCompoundWidget::OnMouseLeave(E); bHovered = false; }
FReply SHtsPill::OnFocusReceived(const FGeometry&, const FFocusEvent&) { bFocused = true; return FReply::Handled(); }
void SHtsPill::OnFocusLost(const FFocusEvent&) { bFocused = false; }

// ------------------------------------------------------------------------------------------------ SHtsNavItem

void SHtsNavItem::Construct(const FArguments& InArgs)
{
	OnClickedDelegate = InArgs._OnClicked;
	bActiveItem = InArgs._bActive;
	bLockedItem = InArgs._bLocked;
	ChildSlot
	[
		SNew(SBorder).BorderImage(HtsUiStyle::Rounded8())
		.BorderBackgroundColor_Lambda([this]()
		{
			if (bActiveItem) return FSlateColor(HtsUiStyle::Marigold());
			return FSlateColor(bHovered && !bLockedItem ? HtsUiStyle::PanelRaised() : UiCtlWithAlpha(HtsUiStyle::Panel(), 0.0f));
		})
		.Padding(FMargin(22.f, 9.f))
		[
			SNew(STextBlock).Text(FText::FromString(InArgs._Label)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 25))
			.ColorAndOpacity_Lambda([this]()
			{
				if (bActiveItem) return FSlateColor(HtsUiStyle::Ink());
				return FSlateColor(bLockedItem ? UiCtlWithAlpha(HtsUiStyle::Muted(), 0.5f) : HtsUiStyle::Cream());
			})
		]
	];
}

FReply SHtsNavItem::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition())) return FReply::Unhandled();
	if (bLockedItem || bActiveItem) return FReply::Handled();   // nothing to open: the screen is this one, or it does not exist yet
	OnClickedDelegate.ExecuteIfBound();
	return FReply::Handled();
}

void SHtsNavItem::OnMouseEnter(const FGeometry& G, const FPointerEvent& E) { SCompoundWidget::OnMouseEnter(G, E); bHovered = true; }
void SHtsNavItem::OnMouseLeave(const FPointerEvent& E) { SCompoundWidget::OnMouseLeave(E); bHovered = false; }
FCursorReply SHtsNavItem::OnCursorQuery(const FGeometry&, const FPointerEvent&) const { return (bLockedItem || bActiveItem) ? FCursorReply::Unhandled() : FCursorReply::Cursor(EMouseCursor::Hand); }
