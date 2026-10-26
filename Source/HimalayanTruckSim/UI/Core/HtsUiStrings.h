// The text of the game's screens as data (Data/Ui/strings.json): every string has an English and a Hindi form, looked up by a key; the screens never contain a sentence.
// Plain C++ (no Unreal types), so the lookup, the fallback, the {0} arguments, the number and rupee formats (Indian lakh grouping) and the check of the table run in Tests/UiCore without the editor.
// Docs/UI_SYSTEM.md. The engine side shows the result with FText::FromString (UI/HtsUiSubsystem).
#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace HtsUi
{
	enum class Lang : int { En = 0, Hi = 1 };
	constexpr int LangCount = 2;

	/** "en" / "hi". */
	const char* LangCode(Lang L);
	/** Accepts "en", "hi", "en-IN", "hi_IN", any case. False for anything else (L is then untouched). */
	bool ParseLang(std::string_view Code, Lang& L);

	class StringTable
	{
	public:
		/** {"version":1,"strings":{"menu.new":{"en":"New career","hi":"..."}, ...}}. False with Error (line and column for bad JSON) when the file is unusable; the table is then empty. Entries with a wrong shape are skipped and listed in Problems(). */
		bool Load(std::string_view JsonText, std::string& Error);

		bool Has(std::string_view Key) const;
		size_t Size() const { return Entries.size(); }

		/** The text in language L; a missing or empty Hindi text falls back to English, a missing key returns "!key!" (visible in the UI, never empty, never a crash). */
		std::string Get(std::string_view Key, Lang L) const;
		/** Get with {0} {1} ... replaced by Args ("{{" and "}}" are the braces themselves; a placeholder without an argument stays as written). */
		std::string Format(std::string_view Key, Lang L, const std::vector<std::string>& Args) const;

		/** Faults of the table: a key without English, without Hindi, whose Hindi text has other placeholders than the English one, an empty text, a key that is not lower-case dotted words. Empty = fine. */
		std::vector<std::string> Problems() const;
		/** Keys in file order (for the checks of the screens: every key a screen uses must exist). */
		const std::vector<std::string>& Keys() const { return Order; }

	private:
		struct Entry
		{
			std::string Text[LangCount];
		};
		std::unordered_map<std::string, Entry> Entries;
		std::vector<std::string> Order;
		std::vector<std::string> Faults;
	};

	/** Replaces {0} {1} ... in Pattern. */
	std::string FormatArgs(std::string_view Pattern, const std::vector<std::string>& Args);
	/** The highest placeholder number of a pattern plus one (0 = none); "{{" does not count. Used to compare the English and the Hindi text. */
	int PlaceholderCount(std::string_view Pattern);

	/** 1234567 -> "12,34,567" (Indian grouping: the last three digits, then pairs). Negative numbers get a leading minus sign. */
	std::string GroupIndian(long long Value);
	/** Digits 0-9 -> Devanagari digits (U+0966..U+096F); every other byte is kept. */
	std::string ToDevanagariDigits(std::string_view Utf8);
	/** "Rs 1,23,456" for English, the rupee sign for Hindi too; whole rupees (the game pays in whole rupees), rounded half away from zero. */
	std::string FormatRupees(double Amount, Lang L, bool bDevanagariDigits);
	/** "148.5 km" / "148.5 कि.मी." with one decimal below 100 km, none from 100 km up. */
	std::string FormatKm(double Km, Lang L, bool bDevanagariDigits);
	/** "2 h 05 min" / "2 घं 05 मि"; minutes only below one hour. Negative times are shown as 0. */
	std::string FormatDuration(double Minutes, Lang L, bool bDevanagariDigits);

	/** Number of Unicode code points of valid UTF-8 text (an invalid byte counts as one). */
	size_t Utf8Length(std::string_view S);
	/** At most MaxCodePoints code points, cut on a code point border and ended with "..." when something was cut; invalid bytes are replaced by U+FFFD. Never splits a multi-byte letter. */
	std::string TruncateUtf8(std::string_view S, size_t MaxCodePoints);
	/** Removes control characters (everything below 0x20 except tab and newline becomes nothing, newline and tab become a space) and trims: for names the player types. */
	std::string CleanPlayerText(std::string_view S, size_t MaxCodePoints);
}
