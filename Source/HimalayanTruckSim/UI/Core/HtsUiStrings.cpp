#include "UI/Core/HtsUiStrings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "World/Core/HtsWorldJson.h"

namespace HtsUi
{
	namespace
	{
		std::string UiStrLower(std::string_view S)
		{
			std::string Out(S);
			for (char& C : Out) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
			return Out;
		}

		bool UiStrKeyIsValid(std::string_view K)
		{
			if (K.empty() || K.front() == '.' || K.back() == '.') return false;
			for (size_t I = 0; I < K.size(); ++I)
			{
				const char C = K[I];
				const bool bOk = (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_' || C == '.';
				if (!bOk) return false;
				if (C == '.' && I > 0 && K[I - 1] == '.') return false;
			}
			return true;
		}

		/** Length in bytes of the code point at S[I] (1 to 4), or 0 when the bytes there are not a valid UTF-8 sequence. */
		size_t UiStrCodePointBytes(std::string_view S, size_t I)
		{
			const unsigned char C = static_cast<unsigned char>(S[I]);
			size_t Need = 0;
			if (C < 0x80) return 1;
			else if (C >= 0xC2 && C <= 0xDF) Need = 2;
			else if (C >= 0xE0 && C <= 0xEF) Need = 3;
			else if (C >= 0xF0 && C <= 0xF4) Need = 4;
			else return 0;
			if (I + Need > S.size()) return 0;
			for (size_t K = 1; K < Need; ++K)
				if ((static_cast<unsigned char>(S[I + K]) & 0xC0) != 0x80) return 0;
			return Need;
		}

		/** The placeholder at S[I] = '{': returns its number and length, or -1 when it is not "{digits}" (at most 3 digits). */
		int UiStrPlaceholderAt(std::string_view S, size_t I, size_t& OutLen)
		{
			size_t J = I + 1;
			int N = 0;
			size_t Digits = 0;
			while (J < S.size() && S[J] >= '0' && S[J] <= '9' && Digits < 4) { N = N * 10 + (S[J] - '0'); ++J; ++Digits; }
			if (Digits == 0 || J >= S.size() || S[J] != '}') return -1;
			OutLen = J - I + 1;
			return N;
		}

		const char* UiStrRupeePrefix(Lang L) { return L == Lang::Hi ? "\xE2\x82\xB9 " : "Rs "; }   // U+20B9 for Hindi
	}

	const char* LangCode(Lang L)
	{
		return L == Lang::Hi ? "hi" : "en";
	}

	bool ParseLang(std::string_view Code, Lang& L)
	{
		const std::string C = UiStrLower(Code);
		if (C == "en" || C.rfind("en-", 0) == 0 || C.rfind("en_", 0) == 0) { L = Lang::En; return true; }
		if (C == "hi" || C.rfind("hi-", 0) == 0 || C.rfind("hi_", 0) == 0) { L = Lang::Hi; return true; }
		return false;
	}

	// ------------------------------------------------------------------------------------------------ the table

	bool StringTable::Load(std::string_view JsonText, std::string& Error)
	{
		Entries.clear();
		Order.clear();
		Faults.clear();
		HtsWorld::Json Root;
		if (!HtsWorld::ParseJson(JsonText, Root, Error)) return false;
		const HtsWorld::Json* Strings = Root.IsObject() ? Root.Find("strings") : nullptr;
		if (!Strings || !Strings->IsObject())
		{
			Error = "the file has no \"strings\" object";
			return false;
		}
		for (size_t I = 0; I < Strings->Keys.size() && I < Strings->Items.size(); ++I)
		{
			const std::string& Key = Strings->Keys[I];
			const HtsWorld::Json& V = Strings->Items[I];
			if (!V.IsObject()) { Faults.push_back(Key + ": the value is not an object {\"en\":..., \"hi\":...}"); continue; }
			Entry E;
			bool bBad = false;
			for (int L = 0; L < LangCount; ++L)
			{
				const HtsWorld::Json* T = V.Find(LangCode(static_cast<Lang>(L)));
				if (!T) continue;
				if (!T->IsString()) { Faults.push_back(Key + ": the \"" + LangCode(static_cast<Lang>(L)) + "\" text is not a string"); bBad = true; break; }
				E.Text[L] = T->Text;
			}
			if (bBad || Entries.count(Key)) { if (!bBad) Faults.push_back(Key + ": repeated key"); continue; }
			Entries[Key] = E;
			Order.push_back(Key);
		}
		return true;
	}

	bool StringTable::Has(std::string_view Key) const
	{
		return Entries.count(std::string(Key)) != 0;
	}

	std::string StringTable::Get(std::string_view Key, Lang L) const
	{
		const auto It = Entries.find(std::string(Key));
		if (It == Entries.end()) return "!" + std::string(Key) + "!";
		const std::string& Wanted = It->second.Text[static_cast<int>(L)];
		if (!Wanted.empty()) return Wanted;
		const std::string& English = It->second.Text[static_cast<int>(Lang::En)];
		return English.empty() ? "!" + std::string(Key) + "!" : English;
	}

	std::string StringTable::Format(std::string_view Key, Lang L, const std::vector<std::string>& Args) const
	{
		return FormatArgs(Get(Key, L), Args);
	}

	std::vector<std::string> StringTable::Problems() const
	{
		std::vector<std::string> Out = Faults;
		for (const std::string& Key : Order)
		{
			const Entry& E = Entries.at(Key);
			const std::string& En = E.Text[static_cast<int>(Lang::En)];
			const std::string& Hi = E.Text[static_cast<int>(Lang::Hi)];
			if (!UiStrKeyIsValid(Key)) Out.push_back(Key + ": the key is not lower-case words, digits and underscores joined by dots");
			if (En.empty()) { Out.push_back(Key + ": no English text"); continue; }
			if (Hi.empty()) { Out.push_back(Key + ": no Hindi (hi) text"); continue; }
			if (PlaceholderCount(En) != PlaceholderCount(Hi)) Out.push_back(Key + ": the Hindi text has other placeholders than the English one");
		}
		return Out;
	}

	// ------------------------------------------------------------------------------------------------ formats

	std::string FormatArgs(std::string_view Pattern, const std::vector<std::string>& Args)
	{
		std::string Out;
		Out.reserve(Pattern.size() + 16);
		for (size_t I = 0; I < Pattern.size();)
		{
			const char C = Pattern[I];
			if (C == '{' && I + 1 < Pattern.size() && Pattern[I + 1] == '{') { Out += '{'; I += 2; continue; }
			if (C == '}' && I + 1 < Pattern.size() && Pattern[I + 1] == '}') { Out += '}'; I += 2; continue; }
			if (C == '{')
			{
				size_t Len = 0;
				const int N = UiStrPlaceholderAt(Pattern, I, Len);
				if (N >= 0 && static_cast<size_t>(N) < Args.size()) { Out += Args[static_cast<size_t>(N)]; I += Len; continue; }
				if (N >= 0) { Out.append(Pattern.substr(I, Len)); I += Len; continue; }   // no such argument: stays as written
			}
			Out += C;
			++I;
		}
		return Out;
	}

	int PlaceholderCount(std::string_view Pattern)
	{
		int Count = 0;
		for (size_t I = 0; I < Pattern.size();)
		{
			if (Pattern[I] == '{' && I + 1 < Pattern.size() && Pattern[I + 1] == '{') { I += 2; continue; }
			if (Pattern[I] == '{')
			{
				size_t Len = 0;
				const int N = UiStrPlaceholderAt(Pattern, I, Len);
				if (N >= 0) { if (N + 1 > Count) Count = N + 1; I += Len; continue; }
			}
			++I;
		}
		return Count;
	}

	std::string GroupIndian(long long Value)
	{
		const bool bNegative = Value < 0;
		unsigned long long Mag = bNegative ? 0ull - static_cast<unsigned long long>(Value) : static_cast<unsigned long long>(Value);
		const std::string Digits = std::to_string(Mag);
		std::string Out;
		const size_t N = Digits.size();
		for (size_t I = 0; I < N; ++I)
		{
			const size_t FromEnd = N - I;   // digits left including this one
			Out += Digits[I];
			// a comma after the digit when the digits that follow are a thousand (3) or a lakh / crore step (5, 7, ...)
			if (FromEnd >= 4 && (FromEnd - 1) % 2 == 1) Out += ',';
		}
		return bNegative ? "-" + Out : Out;
	}

	std::string ToDevanagariDigits(std::string_view Utf8)
	{
		std::string Out;
		Out.reserve(Utf8.size() * 2);
		for (const char C : Utf8)
		{
			if (C >= '0' && C <= '9') { Out += "\xE0\xA5"; Out += static_cast<char>(0xA6 + (C - '0')); }
			else Out += C;
		}
		return Out;
	}

	namespace
	{
		std::string UiStrDigits(const std::string& S, bool bDevanagari) { return bDevanagari ? ToDevanagariDigits(S) : S; }
	}

	std::string FormatRupees(double Amount, Lang L, bool bDevanagariDigits)
	{
		if (!std::isfinite(Amount)) Amount = 0.0;
		Amount = std::fmax(-9.0e18, std::fmin(9.0e18, Amount));
		const long long Whole = std::llround(Amount);
		const std::string Number = UiStrDigits(GroupIndian(Whole < 0 ? -Whole : Whole), bDevanagariDigits);
		return std::string(Whole < 0 ? "-" : "") + UiStrRupeePrefix(L) + Number;
	}

	std::string FormatKm(double Km, Lang L, bool bDevanagariDigits)
	{
		if (!std::isfinite(Km) || Km < 0.0) Km = 0.0;
		Km = std::fmin(Km, 1.0e9);
		char Buf[48];
		std::snprintf(Buf, sizeof(Buf), Km < 99.95 ? "%.1f" : "%.0f", Km);
		return UiStrDigits(Buf, bDevanagariDigits) + (L == Lang::Hi ? " \xE0\xA4\x95\xE0\xA4\xBF.\xE0\xA4\xAE\xE0\xA5\x80." : " km");
	}

	std::string FormatDuration(double Minutes, Lang L, bool bDevanagariDigits)
	{
		if (!std::isfinite(Minutes) || Minutes < 0.0) Minutes = 0.0;
		const long long Total = std::llround(std::fmin(Minutes, 1.0e9));
		const long long H = Total / 60, M = Total % 60;
		char Buf[64];
		const bool bHi = L == Lang::Hi;
		if (H == 0) std::snprintf(Buf, sizeof(Buf), "%lld", M);
		else std::snprintf(Buf, sizeof(Buf), "%lld %s %02lld", H, bHi ? "\xE0\xA4\x98\xE0\xA4\x82" : "h", M);   // Hindi: घं
		std::string Out = UiStrDigits(Buf, bDevanagariDigits);
		return Out + (bHi ? " \xE0\xA4\xAE\xE0\xA4\xBF" : " min");                                                // Hindi: मि
	}

	// ------------------------------------------------------------------------------------------------ odd text

	size_t Utf8Length(std::string_view S)
	{
		size_t N = 0;
		for (size_t I = 0; I < S.size(); ++N)
		{
			const size_t B = UiStrCodePointBytes(S, I);
			I += B ? B : 1;
		}
		return N;
	}

	std::string TruncateUtf8(std::string_view S, size_t MaxCodePoints)
	{
		std::string Out;
		size_t N = 0, I = 0;
		for (; I < S.size(); ++N)
		{
			if (N == MaxCodePoints) return MaxCodePoints == 0 ? std::string() : Out + "...";
			const size_t B = UiStrCodePointBytes(S, I);
			if (B) Out.append(S.substr(I, B));
			else Out += "\xEF\xBF\xBD";
			I += B ? B : 1;
		}
		return Out;
	}

	std::string CleanPlayerText(std::string_view S, size_t MaxCodePoints)
	{
		std::string Out;
		bool bSpace = false;
		for (size_t I = 0; I < S.size();)
		{
			const unsigned char C = static_cast<unsigned char>(S[I]);
			if (C == ' ' || C == '\t' || C == '\n' || C == '\r') { bSpace = !Out.empty(); ++I; continue; }
			if (C < 0x20 || C == 0x7F) { ++I; continue; }
			if (bSpace) { Out += ' '; bSpace = false; }
			const size_t B = UiStrCodePointBytes(S, I);
			if (B) Out.append(S.substr(I, B));
			else Out += "\xEF\xBF\xBD";
			I += B ? B : 1;
		}
		// cut to the length without dots (a name that ends in dots is not what the player typed)
		size_t N = 0, I = 0;
		for (; I < Out.size() && N < MaxCodePoints; ++N)
		{
			const size_t B = UiStrCodePointBytes(Out, I);
			I += B ? B : 1;
		}
		Out.resize(I);
		while (!Out.empty() && Out.back() == ' ') Out.pop_back();
		return Out;
	}
}
