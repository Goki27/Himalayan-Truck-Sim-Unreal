#include "HtsEnvGen.h"

#include "HtsEnvCommon.h"
#include "HtsJsonText.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <charconv>

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <winnls.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

// the numbers of the Python tools: every float operation rounds as written
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

/** Places of a region map from OpenStreetMap: C++ port of Tools/kumaon/build_places.py (and its clean_name). */
namespace
{
	using namespace HtsEnv;

	/** NFKD of the system (Windows NormalizeString); the text unchanged when the platform has none. */
	FString Nfkd(const FString& S)
	{
#if PLATFORM_WINDOWS
		if (S.IsEmpty()) return S;
		const int32 Need = NormalizeString(NormalizationKD, reinterpret_cast<LPCWSTR>(*S), S.Len(), nullptr, 0);
		if (Need <= 0) return S;
		TArray<WCHAR> Out;
		Out.SetNumUninitialized(Need);
		const int32 Got = NormalizeString(NormalizationKD, reinterpret_cast<LPCWSTR>(*S), S.Len(), Out.GetData(), Need);
		if (Got <= 0) return S;
		return FString(Got, reinterpret_cast<const TCHAR*>(Out.GetData()));
#else
		return S;
#endif
	}

	/** Unicode combining marks that the NFKD of a Latin letter leaves behind (canonical combining class not 0). */
	bool IsCombining(TCHAR C)
	{
		return (C >= 0x0300 && C <= 0x036F) || (C >= 0x1AB0 && C <= 0x1AFF) || (C >= 0x1DC0 && C <= 0x1DFF) || (C >= 0x20D0 && C <= 0x20FF) || (C >= 0xFE20 && C <= 0xFE2F);
	}

	bool IsAsciiLetter(TCHAR C) { return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z'); }

	/** str.islower() of the first character and str.upper() of one character, with the Unicode tables of the system (the C locale of towupper knows only ASCII). */
	bool IsLowerChar(TCHAR C)
	{
#if PLATFORM_WINDOWS
		WORD Type = 0;
		return GetStringTypeW(CT_CTYPE1, reinterpret_cast<LPCWSTR>(&C), 1, &Type) && (Type & C1_LOWER);
#else
		return FChar::IsLower(C);
#endif
	}
	TCHAR UpperChar(TCHAR C)
	{
#if PLATFORM_WINDOWS
		WCHAR Out = C;
		LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, reinterpret_cast<LPCWSTR>(&C), 1, &Out, 1, nullptr, nullptr, 0);
		return static_cast<TCHAR>(Out);
#else
		return FChar::ToUpper(C);
#endif
	}
	/** Devanagari, Arabic, Tibetan, CJK: scripts whose marks are part of the letters (folding would strip the virama and nukta). */
	bool IsIndicLike(TCHAR C) { return (C >= 0x0600 && C <= 0x06FF) || (C >= 0x0900 && C <= 0x097F) || (C >= 0x0F00 && C <= 0x0FFF) || (C >= 0x3400 && C <= 0x9FFF); }

	bool IsPySpace(TCHAR C) { return C == ' ' || (C >= 9 && C <= 13) || C == 0x1C || C == 0x1D || C == 0x1E || C == 0x1F || C == 0x85 || C == 0xA0 || C == 0x1680 || (C >= 0x2000 && C <= 0x200A) || C == 0x2028 || C == 0x2029 || C == 0x202F || C == 0x205F || C == 0x3000; }

	FString PyStrip(const FString& S)
	{
		int32 A = 0, B = S.Len();
		while (A < B && IsPySpace(S[A])) ++A;
		while (B > A && IsPySpace(S[B - 1])) --B;
		return S.Mid(A, B - A);
	}

	void PutRepr(TArray<char>& B, double V)
	{
		char Buf[64];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), V, std::chars_format::fixed);
		FString S = FString(static_cast<int32>(R.ptr - Buf), Buf);
		if (!S.Contains(TEXT("."))) S += TEXT(".0");
		HtsRoadBuildIoImpl::Put(B, TCHAR_TO_UTF8(*S));
	}

	const TCHAR* GHq[] = { TEXT("dehradun"), TEXT("haridwar"), TEXT("new tehri"), TEXT("tehri"), TEXT("pauri"), TEXT("rudraprayag"), TEXT("gopeshwar"), TEXT("chamoli"), TEXT("uttarkashi"), TEXT("nainital"), TEXT("almora"),
		TEXT("bageshwar"), TEXT("champawat"), TEXT("pithoragarh"), TEXT("rudrapur"), TEXT("gairsain") };
}

FString FHtsEnvGen::CleanPlaceName(const FString& In)
{
	FString Nm = In;
	// a census code at the end ('Kandikhal (002)', 'Pokhri(004)'): \s*\(\d{2,4}\)\s*$
	{
		int32 E = Nm.Len();
		while (E > 0 && IsPySpace(Nm[E - 1])) --E;
		if (E > 0 && Nm[E - 1] == ')')
		{
			int32 D = E - 2, Digits = 0;
			while (D >= 0 && Nm[D] >= '0' && Nm[D] <= '9') { --D; ++Digits; }
			if (Digits >= 2 && Digits <= 4 && D >= 0 && Nm[D] == '(')
			{
				int32 S = D;
				while (S > 0 && IsPySpace(Nm[S - 1])) --S;
				Nm = Nm.Left(S);
			}
		}
	}
	Nm = PyStrip(Nm);
	bool bLatin = false, bIndic = false;
	for (const TCHAR C : Nm) { bLatin |= IsAsciiLetter(C); bIndic |= IsIndicLike(C); }
	if (bLatin && !bIndic)                                                                                          // diacritics off a Latin name (the sign kit has no accented letters)
	{
		const FString D = Nfkd(Nm);
		FString Out;
		for (const TCHAR C : D) if (!IsCombining(C)) Out.AppendChar(C);
		Nm = Out;
	}
	if (Nm.Len() > 0 && IsLowerChar(Nm[0]))                                                                      // an all-lower-case start: 'naugaon' -> 'Naugaon', 'badri khot' -> 'Badri Khot'
	{
		TArray<FString> Words;
		Nm.ParseIntoArray(Words, TEXT(" "), false);
		FString Joined;
		for (int32 I = 0; I < Words.Num(); ++I)
		{
			FString W = Words[I];
			if (W.Len() > 0) W[0] = UpperChar(W[0]);
			Joined += (I ? TEXT(" ") : TEXT("")) + W;
		}
		Nm = Joined;
	}
	return Nm;
}

bool FHtsEnvGen::BuildPlaces(const FString& PlacesJson, const FHtsGeoRef& Geo, const TArray<float>& GroundZ, TArray<FHtsPlace>& Out, FString& Err)
{
	const int32 Ls = Geo.LandscapeVerts;
	if (GroundZ.Num() != static_cast<int64>(Ls) * Ls) { Err = FString::Printf(TEXT("the ground has %d values, a %d x %d landscape needs %lld"), GroundZ.Num(), Ls, Ls, static_cast<int64>(Ls) * Ls); return false; }
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *PlacesJson)) { Err = FString::Printf(TEXT("cannot read %s"), *PlacesJson); return false; }
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *PlacesJson, static_cast<int32>(Doc.GetErrorOffset())); return false; }
	const auto El = Doc.FindMember("elements");
	if (El == Doc.MemberEnd() || !El->value.IsArray()) { Err = FString::Printf(TEXT("%s has no elements array"), *PlacesJson); return false; }
	Out.Reset();
	auto Tag = [](const rapidjson::Value& E, const char* K) -> const char*
	{
		const auto T = E.FindMember("tags");
		if (T == E.MemberEnd() || !T->value.IsObject()) return nullptr;
		const auto V = T->value.FindMember(K);
		return (V != T->value.MemberEnd() && V->value.IsString()) ? V->value.GetString() : nullptr;
	};
	for (const rapidjson::Value& E : El->value.GetArray())
	{
		if (!E.IsObject()) continue;
		const auto La = E.FindMember("lat"), Lo = E.FindMember("lon"), Id = E.FindMember("id");
		if (La == E.MemberEnd() || Lo == E.MemberEnd() || !La->value.IsNumber() || !Lo->value.IsNumber()) continue;
		const char* Nm = Tag(E, "name:en");
		if (!Nm || !*Nm) Nm = Tag(E, "name");
		const FString Name = CleanPlaceName(Nm ? FString(UTF8_TO_TCHAR(Nm)) : FString());
		if (Name.IsEmpty()) continue;
		static const struct { const TCHAR* Kind; int32 Imp; } Types[] = { { TEXT("city"), 1 }, { TEXT("town"), 2 }, { TEXT("village"), 3 }, { TEXT("hamlet"), 4 }, { TEXT("isolated_dwelling"), 4 }, { TEXT("suburb"), 3 }, { TEXT("locality"), 4 } };
		const char* Kind = Tag(E, "place");
		FString Typ;
		int32 Imp = 0;
		if (Kind) for (const auto& T : Types) if (FString(UTF8_TO_TCHAR(Kind)).Equals(T.Kind, ESearchCase::CaseSensitive)) { Typ = T.Kind; Imp = T.Imp; }
		if (Typ.IsEmpty())
		{
			const char* Nat = Tag(E, "natural");
			const char* Pass = Tag(E, "mountain_pass");
			if (Nat && FCStringAnsi::Strcmp(Nat, "peak") == 0) { Typ = TEXT("peak"); Imp = 4; }
			else if ((Nat && FCStringAnsi::Strcmp(Nat, "saddle") == 0) || (Pass && FCStringAnsi::Strcmp(Pass, "yes") == 0)) { Typ = TEXT("pass"); Imp = 4; }
			else continue;
		}
		int64 Pop = 0;
		if (const char* P = Tag(E, "population"))
		{
			for (const char* C = P; *C; ++C) if (*C >= '0' && *C <= '9' && Pop < 100000000000000000ll) Pop = Pop * 10 + (*C - '0');
		}
		if (Typ == TEXT("village") || Typ == TEXT("hamlet") || Typ == TEXT("town") || Typ == TEXT("city") || Typ == TEXT("suburb"))
		{
			if (Pop >= 100000) Imp = 1;
			else if (Pop >= 5000) Imp = FMath::Min(Imp, 2);
		}
		const double Lat = La->value.GetDouble(), Lon = Lo->value.GetDouble();
		const FVector2d G = Geo.LatLonToGame(Lat, Lon);
		const int32 I = RoundEven((G.X - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), J = RoundEven((G.Y - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM);
		if (!(I >= 0 && I < Ls && J >= 0 && J < Ls)) continue;
		FHtsPlace P;
		P.Id = (Id != E.MemberEnd() && Id->value.IsInt64()) ? FString::Printf(TEXT("%lld"), Id->value.GetInt64()) : ((Id != E.MemberEnd() && Id->value.IsString()) ? FString(UTF8_TO_TCHAR(Id->value.GetString())) : FString());
		P.Name = Name; P.Type = Typ; P.Importance = Imp; P.Lat = Lat; P.Lon = Lon; P.Population = Pop;
		P.AltM = FLT_MAX;
		if (const char* Ele = Tag(E, "ele"))                                                                           // ^-?\d+(\.\d+)?$
		{
			const char* C = Ele;
			if (*C == '-') ++C;
			const char* D0 = C;
			while (*C >= '0' && *C <= '9') ++C;
			bool bOk = C > D0;
			if (bOk && *C == '.') { ++C; const char* F0 = C; while (*C >= '0' && *C <= '9') ++C; bOk = C > F0; }
			if (bOk && *C == 0) P.AltM = FCStringAnsi::Atod(Ele);
		}
		P.X = G.X; P.Y = G.Y;
		P.Z = static_cast<double>(GroundZ[static_cast<int64>(J) * Ls + I]);
		bool bHq = false;
		const FString Lower = Name.ToLower();
		for (const TCHAR* H : GHq) bHq |= Lower.Equals(H, ESearchCase::CaseSensitive);
		P.bHq = bHq && (Typ == TEXT("city") || Typ == TEXT("town"));
		Out.Add(MoveTemp(P));
	}
	return true;
}

bool FHtsEnvGen::SavePlacesJson(const TArray<FHtsPlace>& Places, const FString& File, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	Put(B, Places.Num() ? "{\n\"places\": [\n" : "{\n\"places\": [");
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		const FHtsPlace& P = Places[I];
		Put(B, "{\n\"id\": "); PutString(B, P.Id);
		Put(B, ",\n\"name\": "); PutString(B, P.Name);
		Put(B, ",\n\"district\": \"\",\n\"type\": "); PutString(B, P.Type);
		Put(B, ",\n\"importance\": "); PutInt(B, P.Importance);
		Put(B, ",\n\"lat\": "); PutRepr(B, P.Lat);
		Put(B, ",\n\"lon\": "); PutRepr(B, P.Lon);
		Put(B, ",\n\"alt_m\": "); if (P.AltM == FLT_MAX) Put(B, "null"); else PutRepr(B, P.AltM);
		Put(B, ",\n\"population\": "); PutInt(B, P.Population);
		Put(B, ",\n\"x\": "); PutDouble(B, P.X, 1);
		Put(B, ",\n\"y\": "); PutDouble(B, P.Y, 1);
		Put(B, ",\n\"z\": "); PutDouble(B, P.Z, 2);
		Put(B, ",\n\"hq\": "); Put(B, P.bHq ? "true" : "false");
		Put(B, "\n}"); Put(B, I + 1 < Places.Num() ? ",\n" : "\n");
	}
	Put(B, "],\n\"note\": \"game metres; x east, y south, z ground; from OpenStreetMap place nodes\"\n}");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(B.GetData()), B.Num()), *File)) { Err = TEXT("cannot write ") + File; return false; }
	return true;
}
