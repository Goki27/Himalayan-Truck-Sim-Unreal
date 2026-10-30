#include "HtsRoadWidth.h"

namespace
{
	// Basis texts. The IRC figures below are quoted from secondary sources (summaries of IRC:52 hill-road clauses, IRC:SP:20 / IRC 84 rural roads, MoRTH circular 302.29 of 15 Dec 2020 on lane
	// widths of hill roads); the printed standards were not opened in this session: verify against them before shipping. They are ESTIMATES for roads whose width is not mapped.
	const TCHAR* const RwTwoLane = TEXT("IRC:52 hill roads, two-lane carriageway 7.0 m (secondary-source attribution; MoRTH circular 302.29, 2020)");
	const TCHAR* const RwIntermediate = TEXT("IRC intermediate lane carriageway 5.5 m (secondary-source attribution); OSM primary in Kumaon = mostly state highways");
	const TCHAR* const RwSingleLane = TEXT("IRC:52 hill roads, single-lane carriageway 3.75 m (secondary-source attribution)");
	const TCHAR* const RwVillage = TEXT("IRC:SP:20 / IRC 84 rural roads in hills, single-lane village road carriageway 3.0 m (secondary-source attribution)");
	const TCHAR* const RwNoStandard = TEXT("design estimate 3.0 m: no IRC standard for this OSM class; unpaved / access ways in the hills (verify on site photos)");

	bool RwIsNumberText(const FString& S)
	{
		if (S.IsEmpty()) return false;
		int32 Dots = 0, Digits = 0;
		for (TCHAR C : S)
		{
			if (C == TEXT('.')) { if (++Dots > 1) return false; }
			else if (FChar::IsDigit(C)) ++Digits;
			else return false;
		}
		return Digits > 0;
	}
}

const TCHAR* HtsRoadWidth::MethodName(EMethod M)
{
	switch (M)
	{
	case EMethod::Tagged: return TEXT("tagged_width");
	case EMethod::TaggedEstimate: return TEXT("tagged_est_width");
	case EMethod::Lanes: return TEXT("lanes_x_lane_width");
	default: return TEXT("class_estimate");
	}
}

const TCHAR* HtsRoadWidth::ConfidenceName(EConfidence C)
{
	switch (C)
	{
	case EConfidence::High: return TEXT("high");
	case EConfidence::Medium: return TEXT("medium");
	default: return TEXT("low");
	}
}

bool HtsRoadWidth::ClassEstimate(const FString& HighwayIn, double& OutM, FString& OutBasis)
{
	FString H = HighwayIn;
	H.RemoveFromEnd(TEXT("_link"));
	OutM = 0.0;
	OutBasis.Reset();
	if (H == TEXT("motorway") || H == TEXT("trunk")) { OutM = 7.0; OutBasis = RwTwoLane; }
	else if (H == TEXT("primary")) { OutM = 5.5; OutBasis = RwIntermediate; }
	else if (H == TEXT("secondary") || H == TEXT("tertiary")) { OutM = 3.75; OutBasis = RwSingleLane; }
	else if (H == TEXT("unclassified") || H == TEXT("residential") || H == TEXT("living_street") || H == TEXT("road")) { OutM = 3.0; OutBasis = RwVillage; }
	else if (H == TEXT("service") || H == TEXT("track")) { OutM = 3.0; OutBasis = RwNoStandard; }
	return OutM > 0.0;
}

double HtsRoadWidth::LaneWidthM(int32 Lanes)
{
	return Lanes <= 1 ? 3.75 : 3.5;
}

bool HtsRoadWidth::ParseLength(const FString& Value, double& OutM, FString& OutUnit)
{
	OutM = 0.0;
	OutUnit.Reset();
	FString S = Value.TrimStartAndEnd();
	if (S.IsEmpty()) return false;
	// feet and inches: 12' / 12'6" / 12'6
	int32 Quote = INDEX_NONE;
	if (S.FindChar(TEXT('\''), Quote))
	{
		const FString Ft = S.Left(Quote).TrimStartAndEnd();
		FString In = S.Mid(Quote + 1).TrimStartAndEnd();
		if (!RwIsNumberText(Ft)) return false;
		double Inches = 0.0;
		if (!In.IsEmpty())
		{
			if (!In.RemoveFromEnd(TEXT("\""))) return false;
			In.TrimStartAndEndInline();
			if (!RwIsNumberText(In)) return false;
			Inches = FCString::Atod(*In);
			if (Inches >= 12.0) return false;
		}
		OutM = (FCString::Atod(*Ft) * 12.0 + Inches) * 0.0254;
		OutUnit = In.IsEmpty() ? TEXT("ft") : TEXT("ft+in");
		return FMath::IsFinite(OutM) && OutM > 0.0;
	}
	S.ReplaceCharInline(TEXT(','), TEXT('.'));                         // a decimal comma
	double Factor = 1.0;
	const TCHAR* Units[] = { TEXT("cm"), TEXT("ft"), TEXT("m") };      // longest suffix first ("cm" before "m")
	const double Factors[] = { 0.01, 0.3048, 1.0 };
	for (int32 u = 0; u < 3; ++u)
	{
		if (S.EndsWith(Units[u], ESearchCase::CaseSensitive))
		{
			S.LeftChopInline(FCString::Strlen(Units[u]));
			S.TrimEndInline();
			Factor = Factors[u];
			OutUnit = Units[u];
			break;
		}
	}
	if (!RwIsNumberText(S)) { OutUnit.Reset(); return false; }
	OutM = FCString::Atod(*S) * Factor;
	if (!FMath::IsFinite(OutM) || OutM <= 0.0 || OutM > 1000.0) { OutM = 0.0; OutUnit.Reset(); return false; }
	return true;
}

HtsRoadWidth::FRecord HtsRoadWidth::Resolve(const TMap<FString, FString>& Tags, const FDateTime& WayTimestamp)
{
	FRecord R;
	const FString* Highway = Tags.Find(TEXT("highway"));
	TArray<FString> Notes;
	auto TryLength = [&](const TCHAR* Key, EMethod Method, EConfidence Conf) -> bool
	{
		const FString* V = Tags.Find(Key);
		if (!V) return false;
		double M = 0.0; FString Unit;
		if (!ParseLength(*V, M, Unit)) { Notes.Add(FString::Printf(TEXT("%s='%s' does not parse as a length"), Key, **V)); if (R.SourceKey.IsEmpty()) { R.SourceKey = Key; R.SourceValue = *V; } return false; }
		if (M < MinPlausibleM || M > MaxPlausibleM) { Notes.Add(FString::Printf(TEXT("%s='%s' = %.2f m is implausible for a carriageway (%.1f..%.0f m)"), Key, **V, M, MinPlausibleM, MaxPlausibleM)); if (R.SourceKey.IsEmpty()) { R.SourceKey = Key; R.SourceValue = *V; } return false; }
		R.SourceKey = Key; R.SourceValue = *V; R.SourceUnit = Unit; R.Method = Method; R.Confidence = Conf; R.FinalM = M;
		R.Basis = FString::Printf(TEXT("OSM %s tag"), Key);
		return true;
	};
	R.SourceTimestamp = WayTimestamp;
	bool bDone = TryLength(TEXT("width"), EMethod::Tagged, EConfidence::Medium);           // mapped, but not necessarily surveyed and not always the carriageway alone: medium
	if (!bDone) bDone = TryLength(TEXT("est_width"), EMethod::TaggedEstimate, EConfidence::Low);
	if (!bDone)
	{
		if (const FString* L = Tags.Find(TEXT("lanes")))
		{
			const FString T = L->TrimStartAndEnd();
			const int32 N = T.IsNumeric() && !T.Contains(TEXT(".")) ? FCString::Atoi(*T) : 0;
			if (N >= 1 && N <= 8)
			{
				R.SourceKey = TEXT("lanes"); R.SourceValue = *L; R.SourceUnit.Reset(); R.Method = EMethod::Lanes; R.Confidence = EConfidence::Low;
				R.FinalM = N * LaneWidthM(N);
				R.Basis = FString::Printf(TEXT("OSM lanes=%d x %.2f m (IRC lane widths)"), N, LaneWidthM(N));
				bDone = true;
			}
			else Notes.Add(FString::Printf(TEXT("lanes='%s' is not a lane count"), **L));
		}
	}
	if (!bDone)
	{
		R.Method = EMethod::ClassEstimate;
		R.Confidence = EConfidence::Low;
		double M = 0.0; FString Basis;
		if (Highway && ClassEstimate(*Highway, M, Basis)) { R.FinalM = M; R.Basis = Basis; }
		else { R.FinalM = 0.0; Notes.Add(FString::Printf(TEXT("highway='%s' is not a road for motor vehicles: no carriageway"), Highway ? **Highway : TEXT(""))); }
		if (R.SourceKey.IsEmpty()) R.SourceUnit.Reset();
	}
	R.Note = FString::Join(Notes, TEXT("; "));
	return R;
}
