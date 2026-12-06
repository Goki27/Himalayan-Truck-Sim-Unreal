// The look of the front end in one place (Docs/UI_SYSTEM.md, "Look"): the truck-art palette, the fonts (Teko for display, Rajdhani for the interface, Noto Sans Devanagari behind them for the conjuncts of Hindi) and the brushes made from code,
// so that no widget has a colour or a font written into it. Every font and colour has a name; nothing here is a Blueprint asset except the font faces imported in Content/HimalayanTruckSim/UI/Fonts.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"

#include <string>

namespace HtsUiStyle
{
	/** 0xRRGGBB in sRGB (as in a colour picker) to the linear colour Slate wants. */
	FLinearColor Hex(uint32 Rgb, float Alpha = 1.f);

	// the truck-art palette: marigold, saffron, signal red, deep teal, leaf green, sky blue on warm near-black and cream
	FLinearColor Ink();           // the darkest background
	FLinearColor Panel();         // a panel on it
	FLinearColor PanelRaised();   // a focused or hovered row
	FLinearColor Cream();         // body text
	FLinearColor Muted();         // second-line text
	FLinearColor Saffron();       // the accent and the focus colour
	FLinearColor Marigold();      // bright accent, headings, money
	FLinearColor Red();           // danger, destructive buttons, alerts
	FLinearColor Teal();          // calm accent, success band
	FLinearColor Leaf();          // good
	FLinearColor Sky();           // information
	FLinearColor Veil(float Alpha);   // the dark veil over the world behind a menu

	enum class EFont : uint8 { Display, Ui, UiSemi, UiBold };

	/** Loads the imported font faces once (safe to call again). False when a face is missing: the engine's default fonts are used then, Hindi shows boxes. */
	bool EnsureFonts();
	/** A font of the role at a size in points at 1080p (before the user's text scale). */
	FSlateFontInfo Font(EFont Role, int32 Size);
	/** The text scale of the accessibility settings (0.8 .. 1.6); screens are rebuilt after it changes. */
	void SetTextScale(float Scale);
	float GetTextScale();
	/** English headlines use the serif face (Playfair Display, OFL); Hindi keeps Teko, which has the Devanagari look. */
	void SetSerifDisplay(bool bSerif);

	/** The last device the player used: true after a gamepad key or stick, false after a keyboard key or the mouse. The key hints and the glyphs follow it. */
	bool UsesGamepad();
	void SetUsesGamepad(bool bGamepad);

	// brushes (function statics: they live as long as the program)
	const FSlateBrush* White();            // a flat rectangle
	const FSlateBrush* Rounded8();         // rounded corners, 8
	const FSlateBrush* Rounded14();        // rounded corners, 14

	// text helpers: the UI core speaks UTF-8 std::string, Slate speaks FString
	FString FromUtf8(const std::string& S);
	std::string ToUtf8(const FString& S);
}
