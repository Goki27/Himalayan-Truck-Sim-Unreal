#pragma once

// Text helpers of the sign stage, the same results as the Python reference (Tools/roads/gen_sign_manifest.py, signlayout.py): Unicode normalisation, the board alphabet, match keys, SHA-1.
// Plain C++ (no engine types). Normalisation uses Windows' NormalizeString (the same Unicode data class as Python's unicodedata); where it is not there the text is left as it is
// (shortcut: then only plain ASCII names survive the board alphabet; upgrade: an own decomposition table).

#include <cstdint>
#include <string>
#include <vector>

namespace HtsSigns
{
	std::u32string Utf8ToU32(const std::string& S);
	std::string U32ToUtf8(const std::u32string& S);

	/** Unicode normalisation forms of a UTF-8 string. */
	std::string NormalizeNFC(const std::string& S);
	std::string NormalizeNFKD(const std::string& S);

	/** The board alphabet (Kit.clean): NFKD, then only ASCII letters, digits, space and . - ' / ( ) & , stay, trimmed. */
	std::string CleanBoardText(const std::string& S);

	/** Match key of a name (fold): NFKD without marks, lower case, runs of anything but a-z / 0-9 become one space, trimmed. */
	std::string Fold(const std::string& S);

	/** Letters and digits only (slug). */
	std::string Slug(const std::string& S);

	/** Python's str.isupper() / str.title() for ASCII text. */
	bool IsUpperAscii(const std::string& S);
	std::string TitleAscii(const std::string& S);

	/** is_latin(): at least 80 % of the letters are Latin (code point below U+0250). */
	bool IsLatinText(const std::string& S);

	/** First four hex digits of the SHA-1 of the UTF-8 text (the key of a Hindi word). */
	std::string Sha1Hex4(const std::string& Text);

	/** Python's round(x, n) for the small n of the files (half to even on the decimal value, near enough for numbers of this size). */
	double RoundN(double X, int Digits);

	/** Strips ASCII white space at both ends. */
	std::string Trim(const std::string& S);

	/** Python's float(text) for a plain number (optional sign, digits, one dot, exponent), whitespace around allowed; false for anything else ("1540 m", ""). */
	bool ParseFloatStrict(const std::string& S, double& Out);

	/** Population like the OSM tag: the digits of the part before the first ';'. 0 when there are none. */
	long long ParsePopulation(const std::string& S);

	/** norm_ref(): "NH 109K" form of a road ref (NH or SH, number without leading zeros, one optional letter), empty when it is no NH / SH ref. */
	std::string NormRef(const std::string& S);
}
