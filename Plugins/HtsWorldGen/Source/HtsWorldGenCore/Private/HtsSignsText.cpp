#include "HtsSignsText.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
// NormalizeString is looked up at run time, so no import library and no <windows.h> (the engine wraps it) are needed.
extern "C"
{
	__declspec(dllimport) void* __stdcall LoadLibraryA(const char* Name);
	__declspec(dllimport) void* __stdcall GetModuleHandleA(const char* Name);
	__declspec(dllimport) void* (__stdcall* __stdcall GetProcAddress(void* Module, const char* Name))(void);
}
#endif

namespace HtsSigns
{
	std::u32string Utf8ToU32(const std::string& S)
	{
		std::u32string Out;
		Out.reserve(S.size());
		const size_t N = S.size();
		size_t I = 0;
		while (I < N)
		{
			const unsigned char C = static_cast<unsigned char>(S[I]);
			uint32_t Cp = 0xFFFD;
			size_t Len = 1;
			if (C < 0x80) Cp = C;
			else if ((C >> 5) == 0x6 && I + 1 < N) { Cp = (static_cast<uint32_t>(C & 0x1F) << 6) | (static_cast<unsigned char>(S[I + 1]) & 0x3F); Len = 2; }
			else if ((C >> 4) == 0xE && I + 2 < N) { Cp = (static_cast<uint32_t>(C & 0x0F) << 12) | (static_cast<uint32_t>(static_cast<unsigned char>(S[I + 1]) & 0x3F) << 6) | (static_cast<unsigned char>(S[I + 2]) & 0x3F); Len = 3; }
			else if ((C >> 3) == 0x1E && I + 3 < N) { Cp = (static_cast<uint32_t>(C & 0x07) << 18) | (static_cast<uint32_t>(static_cast<unsigned char>(S[I + 1]) & 0x3F) << 12) | (static_cast<uint32_t>(static_cast<unsigned char>(S[I + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(S[I + 3]) & 0x3F); Len = 4; }
			Out.push_back(static_cast<char32_t>(Cp));
			I += Len;
		}
		return Out;
	}

	std::string U32ToUtf8(const std::u32string& S)
	{
		std::string Out;
		Out.reserve(S.size());
		for (const char32_t Ch : S)
		{
			const uint32_t Cp = static_cast<uint32_t>(Ch);
			if (Cp < 0x80) Out.push_back(static_cast<char>(Cp));
			else if (Cp < 0x800) { Out.push_back(static_cast<char>(0xC0 | (Cp >> 6))); Out.push_back(static_cast<char>(0x80 | (Cp & 0x3F))); }
			else if (Cp < 0x10000) { Out.push_back(static_cast<char>(0xE0 | (Cp >> 12))); Out.push_back(static_cast<char>(0x80 | ((Cp >> 6) & 0x3F))); Out.push_back(static_cast<char>(0x80 | (Cp & 0x3F))); }
			else { Out.push_back(static_cast<char>(0xF0 | (Cp >> 18))); Out.push_back(static_cast<char>(0x80 | ((Cp >> 12) & 0x3F))); Out.push_back(static_cast<char>(0x80 | ((Cp >> 6) & 0x3F))); Out.push_back(static_cast<char>(0x80 | (Cp & 0x3F))); }
		}
		return Out;
	}

	namespace
	{
		bool IsAscii(const std::string& S)
		{
			for (const char C : S) if (static_cast<unsigned char>(C) >= 0x80) return false;
			return true;
		}

#ifdef _WIN32
		typedef int(__stdcall* NormalizeStringFn)(int Form, const wchar_t* Src, int SrcLen, wchar_t* Dst, int DstLen);

		NormalizeStringFn FindNormalizeString()
		{
			static NormalizeStringFn Fn = []() -> NormalizeStringFn
			{
				void* K = GetModuleHandleA("kernel32.dll");
				void* P = K ? reinterpret_cast<void*>(GetProcAddress(K, "NormalizeString")) : nullptr;
				if (!P)
				{
					void* N = LoadLibraryA("Normaliz.dll");
					P = N ? reinterpret_cast<void*>(GetProcAddress(N, "NormalizeString")) : nullptr;
				}
				return reinterpret_cast<NormalizeStringFn>(P);
			}();
			return Fn;
		}
#endif

		/** Form: 1 = NFC, 6 = NFKD (the NORM_FORM values of winnls.h). */
		std::string Normalize(const std::string& S, int Form)
		{
			if (IsAscii(S)) return S;                       // ASCII is in every normal form already
#ifdef _WIN32
			NormalizeStringFn Fn = FindNormalizeString();
			if (!Fn) return S;
			std::vector<wchar_t> Src;
			for (const char32_t Ch : Utf8ToU32(S))
			{
				const uint32_t Cp = static_cast<uint32_t>(Ch);
				if (Cp >= 0x10000) { const uint32_t V = Cp - 0x10000; Src.push_back(static_cast<wchar_t>(0xD800 + (V >> 10))); Src.push_back(static_cast<wchar_t>(0xDC00 + (V & 0x3FF))); }
				else Src.push_back(static_cast<wchar_t>(Cp));
			}
			const int SrcLen = static_cast<int>(Src.size());
			int Need = Fn(Form, Src.data(), SrcLen, nullptr, 0);
			if (Need <= 0) return S;
			std::vector<wchar_t> Dst(static_cast<size_t>(Need) + 4, 0);
			const int Got = Fn(Form, Src.data(), SrcLen, Dst.data(), static_cast<int>(Dst.size()));
			if (Got <= 0) return S;
			std::u32string Out;
			for (int I = 0; I < Got; ++I)
			{
				const uint32_t W = static_cast<uint32_t>(Dst[static_cast<size_t>(I)]);
				if (W >= 0xD800 && W < 0xDC00 && I + 1 < Got) { const uint32_t Lo = static_cast<uint32_t>(Dst[static_cast<size_t>(I) + 1]); Out.push_back(static_cast<char32_t>(0x10000 + ((W - 0xD800) << 10) + (Lo - 0xDC00))); ++I; }
				else Out.push_back(static_cast<char32_t>(W));
			}
			return U32ToUtf8(Out);
#else
			(void)Form;
			return S;
#endif
		}

		/** unicodedata.combining(c) != 0 for the marks that matter: Latin and Cyrillic accents, Hebrew / Arabic points and the nukta / virama of the Indic scripts. */
		bool IsCombining(uint32_t C)
		{
			if (C >= 0x300 && C <= 0x36F) return true;
			if (C >= 0x483 && C <= 0x489) return true;
			if (C >= 0x591 && C <= 0x5BD) return true;
			if (C >= 0x64B && C <= 0x65F) return true;
			if (C >= 0x900 && C <= 0xDFF) { const uint32_t Off = C & 0x7F; return Off == 0x3C || Off == 0x4D; }
			if (C >= 0x1AB0 && C <= 0x1AFF) return true;
			if (C >= 0x1DC0 && C <= 0x1DFF) return true;
			if (C >= 0x20D0 && C <= 0x20F0) return true;
			if (C >= 0xFE20 && C <= 0xFE2F) return true;
			return false;
		}

		/** str.isalpha() approximated by blocks (letters, not marks / digits / punctuation / symbols); exact for Latin, near enough elsewhere (only the share of Latin letters in a name uses it). */
		bool IsAlpha(uint32_t C)
		{
			if (C < 0x80) return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z');
			if (C == 0xAA || C == 0xB5 || C == 0xBA) return true;
			if (C < 0xC0) return false;
			if (C == 0xD7 || C == 0xF7) return false;
			if (C < 0x2C2) return true;
			if (C < 0x370) return (C >= 0x2C6 && C <= 0x2D1) || (C >= 0x2E0 && C <= 0x2E4);   // spacing modifiers (Lm); the combining marks 0x300-0x36F are not letters
			if (C < 0x400) return !(C == 0x375 || C == 0x37E || C == 0x384 || C == 0x385 || C == 0x387 || C == 0x3F6);
			if (C < 0x530) return !(C >= 0x482 && C <= 0x489);
			if (C >= 0x900 && C <= 0xDFF)
			{
				const uint32_t Off = C & 0x7F;
				if (Off <= 0x03 || (Off >= 0x3A && Off <= 0x4F && Off != 0x3D) || (Off >= 0x51 && Off <= 0x57) || (Off >= 0x62 && Off <= 0x70)) return false;
				return true;
			}
			if (C >= 0x2000 && C <= 0x2BFF) return false;
			if (C >= 0x3000 && C <= 0x303F) return false;
			if (C >= 0xFE00 && C <= 0xFE6F) return false;
			if (C >= 0xFF00 && C <= 0xFF20) return false;
			return true;
		}
	}

	std::string NormalizeNFC(const std::string& S) { return Normalize(S, 1); }
	std::string NormalizeNFKD(const std::string& S) { return Normalize(S, 6); }

	std::string Trim(const std::string& S)
	{
		size_t A = 0, B = S.size();
		while (A < B && (S[A] == ' ' || S[A] == '\t' || S[A] == '\n' || S[A] == '\r' || S[A] == '\v' || S[A] == '\f')) ++A;
		while (B > A && (S[B - 1] == ' ' || S[B - 1] == '\t' || S[B - 1] == '\n' || S[B - 1] == '\r' || S[B - 1] == '\v' || S[B - 1] == '\f')) --B;
		return S.substr(A, B - A);
	}

	std::string CleanBoardText(const std::string& S)
	{
		const std::string D = NormalizeNFKD(S);
		std::string Out;
		for (const char C : D)
		{
			const bool Ok = (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == ' ' || C == '.' || C == '-' || C == '\'' || C == '/' || C == '(' || C == ')' || C == '&' || C == ',';
			if (Ok) Out.push_back(C);
		}
		return Trim(Out);
	}

	std::string Fold(const std::string& S)
	{
		std::string Out;
		bool Sep = false;
		for (const char32_t Ch : Utf8ToU32(NormalizeNFKD(S)))
		{
			const uint32_t C = static_cast<uint32_t>(Ch);
			if (IsCombining(C)) continue;
			char A = 0;
			if (C >= 'A' && C <= 'Z') A = static_cast<char>(C - 'A' + 'a');
			else if ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9')) A = static_cast<char>(C);
			if (A) { if (Sep && !Out.empty()) Out.push_back(' '); Sep = false; Out.push_back(A); }
			else Sep = true;
		}
		return Out;
	}

	std::string Slug(const std::string& S)
	{
		std::string Out;
		for (const char C : S) if ((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9')) Out.push_back(C);
		return Out;
	}

	bool IsUpperAscii(const std::string& S)
	{
		bool Upper = false;
		for (const char C : S)
		{
			if (C >= 'a' && C <= 'z') return false;
			if (C >= 'A' && C <= 'Z') Upper = true;
		}
		return Upper;
	}

	std::string TitleAscii(const std::string& S)
	{
		std::string Out = S;
		bool PrevLetter = false;
		for (char& C : Out)
		{
			const bool Letter = (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z');
			if (Letter) C = static_cast<char>(PrevLetter ? ((C >= 'A' && C <= 'Z') ? C - 'A' + 'a' : C) : ((C >= 'a' && C <= 'z') ? C - 'a' + 'A' : C));
			PrevLetter = Letter;
		}
		return Out;
	}

	bool IsLatinText(const std::string& S)
	{
		if (S.empty()) return false;
		int Alpha = 0, Latin = 0;
		for (const char32_t Ch : Utf8ToU32(S))
		{
			const uint32_t C = static_cast<uint32_t>(Ch);
			if (!IsAlpha(C)) continue;
			++Alpha;
			if (C < 0x250) ++Latin;
		}
		return Latin >= 0.8 * (Alpha > 1 ? Alpha : 1);
	}

	namespace
	{
		struct Sha1State
		{
			uint32_t H[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
			static uint32_t Rol(uint32_t X, int N) { return (X << N) | (X >> (32 - N)); }
			void Block(const unsigned char* P)
			{
				uint32_t W[80];
				for (int I = 0; I < 16; ++I) W[I] = (static_cast<uint32_t>(P[I * 4]) << 24) | (static_cast<uint32_t>(P[I * 4 + 1]) << 16) | (static_cast<uint32_t>(P[I * 4 + 2]) << 8) | P[I * 4 + 3];
				for (int I = 16; I < 80; ++I) W[I] = Rol(W[I - 3] ^ W[I - 8] ^ W[I - 14] ^ W[I - 16], 1);
				uint32_t A = H[0], B = H[1], C = H[2], D = H[3], E = H[4];
				for (int I = 0; I < 80; ++I)
				{
					uint32_t F, K;
					if (I < 20) { F = (B & C) | (~B & D); K = 0x5A827999u; }
					else if (I < 40) { F = B ^ C ^ D; K = 0x6ED9EBA1u; }
					else if (I < 60) { F = (B & C) | (B & D) | (C & D); K = 0x8F1BBCDCu; }
					else { F = B ^ C ^ D; K = 0xCA62C1D6u; }
					const uint32_t T = Rol(A, 5) + F + E + K + W[I];
					E = D; D = C; C = Rol(B, 30); B = A; A = T;
				}
				H[0] += A; H[1] += B; H[2] += C; H[3] += D; H[4] += E;
			}
		};
	}

	std::string Sha1Hex4(const std::string& Text)
	{
		Sha1State S;
		std::string Msg = Text;
		const uint64_t Bits = static_cast<uint64_t>(Text.size()) * 8u;
		Msg.push_back(static_cast<char>(0x80));
		while (Msg.size() % 64 != 56) Msg.push_back('\0');
		for (int I = 7; I >= 0; --I) Msg.push_back(static_cast<char>((Bits >> (I * 8)) & 0xFF));
		for (size_t Off = 0; Off < Msg.size(); Off += 64) S.Block(reinterpret_cast<const unsigned char*>(Msg.data()) + Off);
		char Buf[16];
		std::snprintf(Buf, sizeof(Buf), "%08x", static_cast<unsigned>(S.H[0]));
		return std::string(Buf, 4);
	}

	double RoundN(double X, int Digits)
	{
		if (!std::isfinite(X)) return X;
		char Buf[512];
		std::snprintf(Buf, sizeof(Buf), "%.*f", Digits, X);
		return std::strtod(Buf, nullptr);
	}

	bool ParseFloatStrict(const std::string& In, double& Out)
	{
		const std::string S = Trim(In);
		if (S.empty()) return false;
		size_t I = 0;
		if (S[I] == '+' || S[I] == '-') ++I;
		size_t Digits = 0;
		while (I < S.size() && S[I] >= '0' && S[I] <= '9') { ++I; ++Digits; }
		if (I < S.size() && S[I] == '.') { ++I; while (I < S.size() && S[I] >= '0' && S[I] <= '9') { ++I; ++Digits; } }
		if (Digits == 0) return false;
		if (I < S.size() && (S[I] == 'e' || S[I] == 'E'))
		{
			++I;
			if (I < S.size() && (S[I] == '+' || S[I] == '-')) ++I;
			size_t Exp = 0;
			while (I < S.size() && S[I] >= '0' && S[I] <= '9') { ++I; ++Exp; }
			if (Exp == 0) return false;
		}
		if (I != S.size()) return false;
		Out = std::strtod(S.c_str(), nullptr);
		return true;
	}

	long long ParsePopulation(const std::string& S)
	{
		const size_t Semi = S.find(';');
		const std::string Part = Semi == std::string::npos ? S : S.substr(0, Semi);
		long long V = 0;
		for (const char C : Part)
		{
			if (C < '0' || C > '9') continue;
			V = V * 10 + (C - '0');
			if (V > 1000000000000LL) V = 1000000000000LL;      // a number of this size is an error in the tag anyway
		}
		return V;
	}

	std::string NormRef(const std::string& In)
	{
		std::string S = Trim(In);
		for (char& C : S) if (C >= 'a' && C <= 'z') C = static_cast<char>(C - 'a' + 'A');
		const size_t Semi = S.find(';');
		if (Semi != std::string::npos) S = S.substr(0, Semi);
		S = Trim(S);
		if (S.size() < 3) return std::string();
		const std::string Fam = S.substr(0, 2);
		if (Fam != "NH" && Fam != "SH") return std::string();
		size_t I = 2;
		while (I < S.size() && (S[I] == ' ' || S[I] == '\t' || S[I] == '-')) ++I;
		const size_t D0 = I;
		while (I < S.size() && S[I] >= '0' && S[I] <= '9') ++I;
		if (I == D0) return std::string();
		size_t Z = D0;
		while (Z + 1 < I && S[Z] == '0') ++Z;                                           // 0*(\d+): leading zeros go, one digit stays
		const std::string Num = S.substr(Z, I - Z);
		while (I < S.size() && (S[I] == ' ' || S[I] == '\t')) ++I;
		std::string Letter;
		if (I < S.size() && S[I] >= 'A' && S[I] <= 'Z') { Letter = S.substr(I, 1); ++I; }
		if (I != S.size()) return std::string();
		return Fam + " " + Num + Letter;
	}
}
