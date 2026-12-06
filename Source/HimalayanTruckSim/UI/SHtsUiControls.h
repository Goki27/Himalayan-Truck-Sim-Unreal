// The small controls every screen of the front end is built from, in Slate (no Blueprint assets):
//   SHtsButton   a menu button: keyboard, mouse and gamepad (Enter / Space / A click it, the mouse moving over it focuses it, so exactly one item is lit); primary, danger and locked looks.
//   SHtsRow      one line of the settings: label and value as a choice (left / right), a toggle, a slider (left / right, drag, wheel), an action or a plain value.
//   SHtsBar      the painted bar of a slider and of the loading progress.
//   SHtsBand     the truck-art band (a row of painted diamonds and stripes) that frames the main screens.
//   SHtsHintBar  the key hints at the bottom ("Enter Select", "Esc Back"), in keyboard or gamepad words by the last device used.
// Colours and fonts come from HtsUiStyle only. Docs/UI_SYSTEM.md.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class SHtsButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsButton) : _FontSize(26), _bPrimary(false), _bDanger(false), _bLocked(false), _bCentered(false) {}
		SLATE_ARGUMENT(FString, Label)
		/** Small text at the right end of the button (a value, a key, the reason it is locked). */
		SLATE_ARGUMENT(FString, Hint)
		SLATE_ARGUMENT(int32, FontSize)
		SLATE_ARGUMENT(bool, bPrimary)
		SLATE_ARGUMENT(bool, bDanger)
		SLATE_ARGUMENT(bool, bLocked)
		SLATE_ARGUMENT(bool, bCentered)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetLocked(bool bLocked);
	bool IsLocked() const { return bLockedState; }
	void SetLabel(const FString& NewLabel);
	const FString& GetLabel() const { return Label; }
	/** The same as a click of the mouse. */
	void Click();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override;

private:
	FLinearColor Background() const;
	FLinearColor TextColour() const;
	FLinearColor AccentColour() const;

	FString Label;
	FSimpleDelegate OnClickedDelegate;
	bool bPrimaryLook = false, bDangerLook = false, bLockedState = false;
	bool bHovered = false, bFocused = false, bPressed = false;
	TSharedPtr<class STextBlock> LabelText;
};

enum class EHtsRowKind : uint8 { Choice, Toggle, Slider, Action, Value, Card };

class SHtsRow : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnStep, int32);
	DECLARE_DELEGATE_OneParam(FOnFraction, float);
	DECLARE_DELEGATE_OneParam(FOnDetail, const FString&);

	SLATE_BEGIN_ARGS(SHtsRow) : _Kind(EHtsRowKind::Choice), _bNarrowLabel(false), _bUrgent(false), _Photo(nullptr) {}
		SLATE_ARGUMENT(EHtsRowKind, Kind)
		SLATE_ARGUMENT(FString, Label)
		/** A sentence shown at the bottom of the screen while this row is focused. */
		SLATE_ARGUMENT(FString, Detail)
		SLATE_ARGUMENT(bool, bNarrowLabel)
		/** Card kind (the job board): Label = the route, Value = the pay, Sub = what is carried, Extra = distance and deadline. */
		SLATE_ARGUMENT(FString, Sub)
		SLATE_ARGUMENT(FString, Extra)
		SLATE_ARGUMENT(bool, bUrgent)
		/** Card kind: the photo of the cargo (HtsUiArt::CargoPhoto), drawn at the left; none = the plain accent stripe. */
		SLATE_ARGUMENT(const FSlateBrush*, Photo)
		/** The value as text (choice, toggle, slider, action, value). */
		SLATE_ATTRIBUTE(FString, Value)
		/** The slider position, 0 .. 1. */
		SLATE_ATTRIBUTE(float, Fraction)
		/** The state of a toggle. */
		SLATE_ATTRIBUTE(bool, On)
		/** Left / right: -1 or +1 (choice, slider, toggle). */
		SLATE_EVENT(FOnStep, OnStep)
		/** A drag or a click on the slider bar. */
		SLATE_EVENT(FOnFraction, OnFraction)
		/** Enter or a click (action, value; a toggle uses OnStep). */
		SLATE_EVENT(FSimpleDelegate, OnActivate)
		SLATE_EVENT(FOnDetail, OnFocused)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override;

private:
	void Step(int32 Direction);
	void SetFractionFromMouse(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent);
	FLinearColor Background() const;

	EHtsRowKind Kind = EHtsRowKind::Choice;
	FString Detail;
	TAttribute<FString> Value;
	TAttribute<float> Fraction;
	TAttribute<bool> On;
	FOnStep OnStepDelegate;
	FOnFraction OnFractionDelegate;
	FSimpleDelegate OnActivateDelegate;
	FOnDetail OnFocusedDelegate;
	bool bHovered = false, bFocused = false, bDragging = false;
	TSharedPtr<class SHtsBar> BarWidget;
};

/** A flat bar: a dark track and a fill from the left, the width of the fill is the fraction. */
class SHtsBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsBar) : _Height(10.f), _Fraction(0.f) {}
		SLATE_ARGUMENT(float, Height)
		SLATE_ATTRIBUTE(float, Fraction)
		SLATE_ATTRIBUTE(FLinearColor, FillColour)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	float BarHeight = 10.f;
	TAttribute<float> Fraction;
	TAttribute<FLinearColor> FillColour;
};

/** The truck-art band: stripes and diamonds in marigold, red, teal and cream, like the painted edge of a lorry. */
class SHtsBand : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsBand) : _Height(16.f), _bFlip(false) {}
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(bool, bFlip)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	float BandHeight = 16.f;
	bool bFlipped = false;
};

struct FHtsHint
{
	FString Keyboard;   // "Enter"
	FString Gamepad;    // "A"
	FString Text;       // "Select"
};

/** A row of key hints; the key words change with the last device used. */
class SHtsHintBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsHintBar) {}
		SLATE_ARGUMENT(TArray<FHtsHint>, Hints)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** A horizontal gradient: the colour at the left edge fades to transparent at the right edge (bToLeft: the other way round). Used to melt a panel into the 3D world behind it. */
class SHtsFade : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsFade) : _Colour(FLinearColor::Black), _bToLeft(false) {}
		SLATE_ARGUMENT(FLinearColor, Colour)
		SLATE_ARGUMENT(bool, bToLeft)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	FLinearColor Colour = FLinearColor::Black;
	bool bReversed = false;
};

/** A filter pill of the job board: a small label, the current value and a chevron. A click (or Enter, Right, wheel up) steps to the next value, a right click (Left, wheel down) to the previous one. A real drop-down list is not built: the pills have 3 to 6 values. */
class SHtsPill : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnStep, int32);

	SLATE_BEGIN_ARGS(SHtsPill) {}
		SLATE_ARGUMENT(FString, Label)
		SLATE_ATTRIBUTE(FString, Value)
		SLATE_EVENT(FOnStep, OnStep)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override;

private:
	FOnStep OnStepDelegate;
	bool bHovered = false, bFocused = false;
};

/** An item of the top bar of the job board: the active one is a marigold plate, a locked one is dim (its screen does not exist yet) and does nothing. */
class SHtsNavItem : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsNavItem) : _bActive(false), _bLocked(false) {}
		SLATE_ARGUMENT(FString, Label)
		SLATE_ARGUMENT(bool, bActive)
		SLATE_ARGUMENT(bool, bLocked)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	FSimpleDelegate OnClickedDelegate;
	bool bActiveItem = false, bLockedItem = false, bHovered = false;
};
