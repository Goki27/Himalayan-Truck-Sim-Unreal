#include "UI/HtsUiStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"

namespace HtsUiStyle
{
	namespace
	{
		float GUiTextScale = 1.f;
		bool GUiUsesGamepad = false;
		bool GUiSerifDisplay = false;

		struct FUiFonts
		{
			TSharedPtr<FStandaloneCompositeFont> Display, Ui, UiSemi, UiBold, Serif;
			bool bTried = false;
			bool bHind = false;
			bool bOk = false;
		};

		FUiFonts& UiFontsState()
		{
			static FUiFonts Fonts;
			return Fonts;
		}

		UFontFace* UiLoadFace(const TCHAR* Name)
		{
			const FString Path = FString::Printf(TEXT("/Game/HimalayanTruckSim/UI/Fonts/%s.%s"), Name, Name);
			return LoadObject<UFontFace>(nullptr, *Path);
		}

		/** A composite font: the primary face for Latin (and for Devanagari where it has the glyphs), the Noto Sans Devanagari face behind it as the fallback. */
		TSharedPtr<FStandaloneCompositeFont> UiMakeFont(UFontFace* Primary, UFontFace* DevanagariFallback)
		{
			if (!Primary) return nullptr;
			TSharedPtr<FStandaloneCompositeFont> Font = MakeShared<FStandaloneCompositeFont>();
			FTypefaceEntry Main(FName(TEXT("Regular")));
			Main.Font = FFontData(Primary);
			Font->DefaultTypeface.Fonts.Add(Main);
			if (DevanagariFallback)
			{
				FTypefaceEntry Fallback(FName(TEXT("Devanagari")));
				Fallback.Font = FFontData(DevanagariFallback);
				Font->FallbackTypeface.Typeface.Fonts.Add(Fallback);
			}
			return Font;
		}
	}

	FLinearColor Hex(uint32 Rgb, float Alpha)
	{
		const FColor C(static_cast<uint8>((Rgb >> 16) & 0xFF), static_cast<uint8>((Rgb >> 8) & 0xFF), static_cast<uint8>(Rgb & 0xFF), 255);
		FLinearColor L = FLinearColor::FromSRGBColor(C);
		L.A = Alpha;
		return L;
	}

	FLinearColor Ink() { return Hex(0x0B1216); }
	FLinearColor Panel() { return Hex(0x121C22); }
	FLinearColor PanelRaised() { return Hex(0x1C2A31); }
	FLinearColor Cream() { return Hex(0xF4EAD5); }
	FLinearColor Muted() { return Hex(0xB9AA90); }
	FLinearColor Saffron() { return Hex(0xFFC62E); }
	FLinearColor Marigold() { return Hex(0xFFC62E); }
	FLinearColor Red() { return Hex(0xD7352B); }
	FLinearColor Teal() { return Hex(0x137F7A); }
	FLinearColor Leaf() { return Hex(0x4CAF5E); }
	FLinearColor Sky() { return Hex(0x4A9AD8); }
	FLinearColor Veil(float Alpha) { return Hex(0x05090C, Alpha); }

	bool EnsureFonts()
	{
		FUiFonts& F = UiFontsState();
		if (F.bTried) return F.bOk;
		F.bTried = true;
		UFontFace* Devanagari = UiLoadFace(TEXT("NotoSansDevanagari_Variable"));
		F.Display = UiMakeFont(UiLoadFace(TEXT("Teko_Variable")), Devanagari);
		// the serif headline face is a loose file (Data/Ui/fonts), like the pictures; without it the Teko headlines stay
		const FString SerifPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui/fonts/PlayfairDisplay.ttf")));
		if (FPaths::FileExists(SerifPath))
		{
			F.Serif = MakeShared<FStandaloneCompositeFont>();
			FTypefaceEntry SerifMain(FName(TEXT("Regular")));
			SerifMain.Font = FFontData(SerifPath, EFontHinting::Auto, EFontLoadingPolicy::LazyLoad);
			F.Serif->DefaultTypeface.Fonts.Add(SerifMain);
			if (Devanagari)
			{
				FTypefaceEntry SerifFallback(FName(TEXT("Devanagari")));
				SerifFallback.Font = FFontData(Devanagari);
				F.Serif->FallbackTypeface.Typeface.Fonts.Add(SerifFallback);
			}
		}
		// the reading text: Hind (Indian Type Foundry, OFL; Latin and Devanagari in one family) as loose files, Rajdhani when a file is missing
		const auto Hind = [&](const TCHAR* File) -> TSharedPtr<FStandaloneCompositeFont>
		{
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui/fonts"), File));
			if (!FPaths::FileExists(Path)) return nullptr;
			TSharedPtr<FStandaloneCompositeFont> Font = MakeShared<FStandaloneCompositeFont>();
			FTypefaceEntry Main(FName(TEXT("Regular")));
			Main.Font = FFontData(Path, EFontHinting::Auto, EFontLoadingPolicy::LazyLoad);
			Font->DefaultTypeface.Fonts.Add(Main);
			if (Devanagari)
			{
				FTypefaceEntry Fallback(FName(TEXT("Devanagari")));
				Fallback.Font = FFontData(Devanagari);
				Font->FallbackTypeface.Typeface.Fonts.Add(Fallback);
			}
			return Font;
		};
		F.Ui = Hind(TEXT("Hind-Medium.ttf"));
		F.UiSemi = Hind(TEXT("Hind-SemiBold.ttf"));
		F.UiBold = Hind(TEXT("Hind-Bold.ttf"));
		F.bHind = F.Ui.IsValid() && F.UiSemi.IsValid() && F.UiBold.IsValid();
		if (!F.bHind)
		{
			F.Ui = UiMakeFont(UiLoadFace(TEXT("Rajdhani_Medium")), Devanagari);
			F.UiSemi = UiMakeFont(UiLoadFace(TEXT("Rajdhani_SemiBold")), Devanagari);
			F.UiBold = UiMakeFont(UiLoadFace(TEXT("Rajdhani_Bold")), Devanagari);
		}
		F.bOk = F.Display.IsValid() && F.Ui.IsValid() && F.UiSemi.IsValid() && F.UiBold.IsValid() && Devanagari != nullptr;
		return F.bOk;
	}

	void SetSerifDisplay(bool bSerif)
	{
		GUiSerifDisplay = bSerif;
	}

	void SetTextScale(float Scale)
	{
		GUiTextScale = FMath::Clamp(Scale, 0.8f, 1.6f);
	}

	float GetTextScale()
	{
		return GUiTextScale;
	}

	bool UsesGamepad()
	{
		return GUiUsesGamepad;
	}

	void SetUsesGamepad(bool bGamepad)
	{
		GUiUsesGamepad = bGamepad;
	}

	FSlateFontInfo Font(EFont Role, int32 Size)
	{
		EnsureFonts();
		const FUiFonts& F = UiFontsState();
	const bool bSerif = Role == EFont::Display && GUiSerifDisplay && F.Serif.IsValid();
		const float Scale = Role == EFont::Display ? FMath::Min(GUiTextScale, 1.2f) : GUiTextScale;   // the big headlines are large already: the text size setting grows the reading text more
		const float Scaled = FMath::Max(8.f, static_cast<float>(Size) * Scale * (bSerif ? 0.64f : 1.f) * (F.bHind && Role != EFont::Display ? 0.9f : 1.f));   // Playfair is far wider than condensed Teko, Hind roomier than Rajdhani: the layouts were set for the narrow faces
		const TSharedPtr<FStandaloneCompositeFont>* Pick = nullptr;
		switch (Role)
		{
		case EFont::Display: Pick = bSerif ? &F.Serif : &F.Display; break;
		case EFont::UiSemi: Pick = &F.UiSemi; break;
		case EFont::UiBold: Pick = &F.UiBold; break;
		default: Pick = &F.Ui; break;
		}
		if (Pick && Pick->IsValid()) return FSlateFontInfo(TSharedPtr<const FCompositeFont>(*Pick), Scaled);
		return FCoreStyle::GetDefaultFontStyle(Role == EFont::Ui ? "Regular" : "Bold", FMath::RoundToInt(Scaled));
	}

	const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	const FSlateBrush* Rounded8()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 8.f);
		return &Brush;
	}

	const FSlateBrush* Rounded14()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 14.f);
		return &Brush;
	}

	FString FromUtf8(const std::string& S)
	{
		const FUTF8ToTCHAR Conv(S.c_str(), static_cast<int32>(S.size()));   // the converted text is not null-terminated: the length goes with it
		return FString(Conv.Length(), Conv.Get());
	}

	std::string ToUtf8(const FString& S)
	{
		const FTCHARToUTF8 Conv(*S);
		return std::string(Conv.Get(), static_cast<size_t>(Conv.Length()));
	}
}
