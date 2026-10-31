#include "HtsBridgeParams.h"
#include "HtsWorldGenCore.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using namespace HtsBridgeParams;

	/** The Python's _num: a number that is finite (a bool and a text are no number: Parse keeps those as NaN). */
	bool BpIsNum(double X) { return FMath::IsFinite(X); }

	/** The Python's max(a, b) and min(a, b): the first unless the second compares greater / smaller (a NaN second keeps the first, as in Python; FMath::Max would keep the NaN). */
	double BpMax(double A, double B) { return B > A ? B : A; }
	double BpMin(double A, double B) { return B < A ? B : A; }

	/** The Python's round(x, n): the exact binary value rounded to n decimals, half to even, which the C runtime's %.nf does too (correctly rounded since VS 2015), read back. */
	double BpRoundTo(double X, int32 Decimals) { return FMath::IsFinite(X) ? FCString::Atod(*FString::Printf(TEXT("%.*f"), Decimals, X)) : X; }

	/**
	 * The Python's repr of a float: the shortest text that reads back as the same number, with ".0" on an integral value; nan, inf, -inf.
	 * The JSON reader keeps no int, so a file's 7 prints as 7.0 where the Python prints 7.
	 */
	FString BpRepr(double X)
	{
		if (FMath::IsNaN(X)) return TEXT("nan");
		if (!FMath::IsFinite(X)) return X > 0.0 ? TEXT("inf") : TEXT("-inf");
		FString S;
		for (int32 Digits = 1; Digits <= 17; ++Digits)
		{
			S = FString::Printf(TEXT("%.*g"), Digits, X);
			if (FCString::Atod(*S) == X) break;
		}
		bool bIntegral = true;
		for (const TCHAR Ch : S) bIntegral &= FChar::IsDigit(Ch) || Ch == TEXT('-');
		return bIntegral ? S + TEXT(".0") : S;
	}

	/** The Python's repr of a text: 'x', or "x" when the text holds a quote but no double quote; backslashes and the quote escaped (control characters are not). */
	FString BpReprStr(const FString& S)
	{
		const TCHAR Q = (S.Contains(TEXT("'"), ESearchCase::CaseSensitive) && !S.Contains(TEXT("\""), ESearchCase::CaseSensitive)) ? TEXT('"') : TEXT('\'');
		FString Out;
		Out.AppendChar(Q);
		for (const TCHAR Ch : S)
		{
			if (Ch == TEXT('\\') || Ch == Q) Out.AppendChar(TEXT('\\'));
			Out.AppendChar(Ch);
		}
		Out.AppendChar(Q);
		return Out;
	}

	/** %r of a text field: None for the absent one (the Python's p.get gives None; an empty text in the file prints the same). */
	FString BpReprStrOrNone(const FString& S) { return S.IsEmpty() ? FString(TEXT("None")) : BpReprStr(S); }

	/** The Python's repr of what json.load gives for a JSON value: None, True / False, a float, 'text', [a, b], {'k': v}. */
	FString BpReprJson(const TSharedPtr<FJsonValue>& V)
	{
		if (!V.IsValid() || V->IsNull()) return TEXT("None");
		switch (V->Type)
		{
		case EJson::Boolean: return V->AsBool() ? TEXT("True") : TEXT("False");
		case EJson::Number: return BpRepr(V->AsNumber());
		case EJson::String: return BpReprStr(V->AsString());
		case EJson::Array:
		{
			TArray<FString> Items;
			for (const TSharedPtr<FJsonValue>& Item : V->AsArray()) Items.Add(BpReprJson(Item));
			return TEXT("[") + FString::Join(Items, TEXT(", ")) + TEXT("]");
		}
		case EJson::Object:
		{
			TArray<FString> Items;
			for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : V->AsObject()->Values) Items.Add(BpReprStr(KV.Key) + TEXT(": ") + BpReprJson(KV.Value));
			return TEXT("{") + FString::Join(Items, TEXT(", ")) + TEXT("}");
		}
		case EJson::None:
		case EJson::Null:
		default: return TEXT("None");
		}
	}

	/** %r of a number field: the file's non-number value when Parse kept its repr under Path, else the number's repr (nan / inf for a value made by hand). */
	FString BpReprOf(const FBridgeParams& P, const TCHAR* Path, double X)
	{
		const FString* Raw = P.NotNumber.Find(Path);
		return Raw ? *Raw : BpRepr(X);
	}

	/** A field of the object that is not null (the Python's dict.get: None for absent and for null alike). */
	TSharedPtr<FJsonValue> BpField(const TSharedPtr<FJsonObject>& J, const TCHAR* Key)
	{
		const TSharedPtr<FJsonValue> Val = J->TryGetField(Key);
		return (Val.IsValid() && !Val->IsNull()) ? Val : TSharedPtr<FJsonValue>();
	}

	/** A text field: a text, number or bool as its text (so a wrong scalar is refused by name, not taken as absent); a list / object or an absent field leaves Out as it is. */
	void BpStr(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, FString& Out)
	{
		const TSharedPtr<FJsonValue> Val = BpField(J, Key);
		if (Val.IsValid() && Val->Type != EJson::Array && Val->Type != EJson::Object) Out = Val->AsString();
	}

	/** A flag read as the Python's truthiness of p.get(key, default) (apply_params: 1.0 if value else 0.0): absent -> untouched; null -> false; a bool -> it; a number -> nonzero; a text -> non-empty; a list / object -> non-empty. */
	void BpBool(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, bool& Out)
	{
		const TSharedPtr<FJsonValue> Val = J.IsValid() ? J->TryGetField(Key) : TSharedPtr<FJsonValue>();   // the raw field: a null is present and falsy (dict.get gives None), unlike BpField
		if (!Val.IsValid()) return;
		switch (Val->Type)
		{
		case EJson::Null: Out = false; break;
		case EJson::Boolean: Out = Val->AsBool(); break;
		case EJson::Number: Out = Val->AsNumber() != 0.0; break;
		case EJson::String: Out = !Val->AsString().IsEmpty(); break;
		case EJson::Array: Out = Val->AsArray().Num() > 0; break;
		case EJson::Object: Out = Val->AsObject().IsValid() && Val->AsObject()->Values.Num() > 0; break;
		default: break;
		}
	}

	/** A JSON number at an index of a list (a bool or a numeric text is none). */
	bool BpNumAt(const TArray<TSharedPtr<FJsonValue>>& A, int32 I, double& Out)
	{
		return A.IsValidIndex(I) && A[I].IsValid() && A[I]->Type == EJson::Number && A[I]->TryGetNumber(Out);
	}

	/** A number field (the Python's p.get(key)): absent or null -> bHas false, Out untouched; a JSON number -> the value; anything else -> NaN, bHas true, its repr in NotNumber under Path. */
	void BpNum(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, const TCHAR* Path, FBridgeParams& P, double& Out, bool& bHas)
	{
		const TSharedPtr<FJsonValue> Val = BpField(J, Key);
		bHas = Val.IsValid();
		if (!bHas) return;
		if (Val->Type == EJson::Number) Out = Val->AsNumber();
		else { Out = NAN; P.NotNumber.Add(Path, BpReprJson(Val)); }
	}

	/** A required number: as BpNum, and an absent one prints as None (the Python's p.get(key) in the message). */
	void BpReqNum(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, FBridgeParams& P, double& Out)
	{
		bool bHas = false;
		BpNum(J, Key, Key, P, Out, bHas);
		if (!bHas) P.NotNumber.Add(Key, TEXT("None"));
	}

	/** A point: a list of three numbers. */
	void BpVec3(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, FVector3d& Out, bool& bHas)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		double X = 0.0, Y = 0.0, Z = 0.0;
		bHas = J->TryGetArrayField(Key, A) && A->Num() == 3 && BpNumAt(*A, 0, X) && BpNumAt(*A, 1, Y) && BpNumAt(*A, 2, Z);
		if (bHas) Out = FVector3d(X, Y, Z);
	}

	/** The text fields of an object into a map (tags, provenance); other values are skipped. */
	void BpStrMap(const TSharedPtr<FJsonObject>& J, TMap<FString, FString>& Out)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : J->Values) if (KV.Value.IsValid() && KV.Value->Type == EJson::String) Out.Add(KV.Key, KV.Value->AsString());
	}

	/** A sub-object (the Python's p.get(key) or {}): an empty object when absent or not an object. */
	TSharedPtr<FJsonObject> BpObj(const TSharedPtr<FJsonObject>& J, const TCHAR* Key)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (J->TryGetObjectField(Key, O)) return *O;
		return MakeShared<FJsonObject>();
	}

	/** The number fields the Python's validate() names in a message (their non-number values are reported there, not by the addition at the end). */
	bool BpPythonReports(const FString& Path)
	{
		static const TCHAR* const Named[] = { TEXT("deck_width_m"), TEXT("carriageway_m"), TEXT("deck_top_above_bed_m"), TEXT("skew_deg"), TEXT("gradient"), TEXT("age.weathering"),
			TEXT("arch.rise_m"), TEXT("arch.ring_depth_m"), TEXT("jhula.sag_ratio"), TEXT("jhula.tower_h_m") };
		if (Path.StartsWith(TEXT("spans_m["), ESearchCase::CaseSensitive)) return true;
		for (const TCHAR* N : Named) if (Path == N) return true;
		return false;
	}
}

const TArray<HtsBridgeParams::FDim>& HtsBridgeParams::Dims()
{
	static const TArray<FDim> Table = {
		{ TEXT("gen.lane_single_m"), 4.25, TEXT("read"), TEXT("S1 IRC:5-2015 cl.104.3.1: single-lane carriageway >= 4.25 m") },
		{ TEXT("gen.lane_two_m"), 7.5, TEXT("read"), TEXT("IRC:5-2015 cl.104.3.1; IRC:52-2019 cl.6.2.4: two-lane bridge >= 7.5 m between kerbs (warning below)") },
		{ TEXT("gen.std_deck_m"), 12.0, TEXT("ocr"), TEXT("S3 MoST T-beam plans 1991 SD/210: 12.0 m overall, 10.9 m kerb to kerb") },
		{ TEXT("gen.rail_kerb_w_m"), 0.55, TEXT("ocr"), TEXT("S3 MoST SD/210, 215: 550 kerb + railing each side of the 12 m deck") },
		{ TEXT("gen.kerb_h_m"), 0.225, TEXT("ocr"), TEXT("S2 IRC:5-1998 Fig.2: kerb 225 (min) high") },
		{ TEXT("gen.crash_barrier_w_m"), 0.45, TEXT("read"), TEXT("IRC:5-2015 Fig.2 (cl.109.6.3), figure read from the PDF image: base 450 = 50 back batter + 175 top + 225 front") },
		{ TEXT("gen.crash_barrier_h_m"), 1.10, TEXT("read"), TEXT("IRC:5-2015 Fig.2, bridges without footpath: 1100 = 100 kerb + 250 slope + 750 (Fig.1 with footpath: 900)") },
		{ TEXT("gen.crash_barrier_top_m"), 0.175, TEXT("read"), TEXT("IRC:5-2015 Figs.1-3: top width 175; New Jersey type (IRC:SP:73-2018 cl.9.7.3, cl.7.17)") },
		{ TEXT("gen.railing_h_m"), 1.10, TEXT("read"), TEXT("S1 IRC:5-2015 cl.109.7.2.3: railing / parapet >= 1.1 m above the roadway or kerb") },
		{ TEXT("gen.rail_gap_max_m"), 0.15, TEXT("read"), TEXT("S1 IRC:5-2015 cl.109.7.2.5: bottom gap and infill gaps <= 150 mm") },
		{ TEXT("gen.wearing_coat_m"), 0.056, TEXT("ocr"), TEXT("S3 MoST SD/200: 6 mm mastic + 50 mm asphaltic concrete, drawn \"56 THICK\"") },
		{ TEXT("gen.crossfall"), 0.025, TEXT("ocr"), TEXT("S3 MoST SD/200 section: 2.5 %") },
		{ TEXT("gen.min_clearance_m"), 0.15, TEXT("read"), TEXT("S1 IRC:5-2015 cl.106.8.2: soffit above HFL >= 150 mm (smallest discharge)") },
		{ TEXT("gen.bearing_above_hfl_m"), 0.50, TEXT("read"), TEXT("S1 IRC:5-2015 cl.106.8.4") },
		{ TEXT("gen.bridge_min_len_m"), 6.0, TEXT("read"), TEXT("S1 IRC:5-2015 cl.101.6 / 101.13: bridge > 6 m total length, else culvert") },
		{ TEXT("gen.skew_pref_deg"), 30.0, TEXT("read"), TEXT("S1 IRC:5-2015 cl.105.3.3: skew preferably <= 30 deg (warning above)") },
		{ TEXT("gen.max_skew_deg"), 45.0, TEXT("design"), TEXT("hard limit of the kit (MoST skew slab plans stop at 30-45 deg [mem])") },
		{ TEXT("gen.max_gradient"), 0.05, TEXT("mem"), TEXT("max gradient on bridges ~5 % (warning above); not read in a code") },
		{ TEXT("gen.joint_gap_m"), 0.04, TEXT("ocr"), TEXT("S3 MoST SD/200 note: expansion joint 40 mm gap between concrete faces") },
		{ TEXT("rcc.slab_span_min_m"), 3.0, TEXT("read"), TEXT("S7 SP:13 Plate 9: solid slab 3-10 m") },
		{ TEXT("rcc.slab_span_max_m"), 10.0, TEXT("read"), TEXT("S7 SP:13 Plate 9") },
		{ TEXT("rcc.slab_depth_3_m"), 0.45, TEXT("ocr"), TEXT("S7 SP:13 Plate 9 D1 at 3 m") },
		{ TEXT("rcc.slab_depth_6_m"), 0.60, TEXT("ocr"), TEXT("S7 SP:13 Plate 9 D1 at 6 m") },
		{ TEXT("rcc.slab_depth_10_m"), 0.90, TEXT("ocr"), TEXT("S7 SP:13 Plate 9 D1 at 10 m") },
		{ TEXT("rcc.girder_span_min_m"), 10.0, TEXT("read"), TEXT("S3 MoST 1991 preface: T-beam 10-24 m") },
		{ TEXT("rcc.girder_span_max_m"), 24.0, TEXT("read"), TEXT("S3 MoST 1991 preface") },
		{ TEXT("rcc.girder_depth_per_span"), 1.0 / 11.5, TEXT("ocr"), TEXT("S3 MoST SD/214: 2080 mm at 24 m (one data point, low confidence) = L / 11.5") },
		{ TEXT("rcc.girder_depth_min_m"), 1.0, TEXT("design"), TEXT("floor of the depth rule at 10 m") },
		{ TEXT("rcc.deck_slab_t_m"), 0.22, TEXT("mem"), TEXT("deck slab thickness not extracted from S3 (gap); 200-250 mm") },
		{ TEXT("rcc.girder_web_m"), 0.30, TEXT("ocr"), TEXT("S3 SD/214: \"300\" and \"380\" appear on the girder sheet (web / bulb?), low confidence") },
		{ TEXT("rcc.girder_bulb_m"), 0.60, TEXT("design"), TEXT("bottom bulb width not read") },
		{ TEXT("rcc.girder_spacing_m"), 2.65, TEXT("ocr"), TEXT("S3 MoST SD/210, 211, 215: 4 girders at 2650 c/c on the 12 m deck") },
		{ TEXT("rcc.cantilever_m"), 2.025, TEXT("ocr"), TEXT("S3 MoST: outer girder centre 2025 from the deck edge (2 x 2025 + 3 x 2650 = 12000)") },
		{ TEXT("rcc.cross_girder_pitch_m"), 6.0, TEXT("ocr"), TEXT("S3 MoST SD/211: cross girders at 6000 c/c (24 m: ends + 3)") },
		{ TEXT("rcc.diaphragm_t_m"), 0.25, TEXT("mem"), TEXT("cross girder width not read") },
		{ TEXT("rcc.bearing_h_m"), 0.10, TEXT("mem"), TEXT("elastomeric bearing + pedestal visible height") },
		{ TEXT("rcc.pier_top_3_m"), 0.50, TEXT("read"), TEXT("S9 IRC:78 cl.710.8.5 / S8 IRC:40 cl.403.11.2: pier top width at 3 m span") },
		{ TEXT("rcc.pier_top_6_m"), 1.00, TEXT("read"), TEXT("same, 6 m") },
		{ TEXT("rcc.pier_top_12_m"), 1.20, TEXT("read"), TEXT("same, 12 m") },
		{ TEXT("rcc.pier_top_24_m"), 1.60, TEXT("read"), TEXT("same, 24 m") },
		{ TEXT("rcc.abut_top_3_m"), 0.40, TEXT("read"), TEXT("S9 IRC:78 cl.710.8.5: abutment top width at 3 m span") },
		{ TEXT("rcc.abut_top_6_m"), 0.75, TEXT("read"), TEXT("same, 6 m") },
		{ TEXT("rcc.abut_top_12_m"), 1.00, TEXT("read"), TEXT("same, 12 m") },
		{ TEXT("rcc.abut_top_24_m"), 1.30, TEXT("read"), TEXT("same, 24 m") },
		{ TEXT("rcc.pier_wall_t_m"), 1.2, TEXT("derived"), TEXT("pier piece modelled at the 12 m top width; scaled X to the span rule") },
		{ TEXT("rcc.pier_cap_h_m"), 1.0, TEXT("design"), TEXT("cap depth: code minimum 0.2 m (S9 cl.710.8.2), 1.0 m from photos of river piers") },
		{ TEXT("rcc.abut_seat_m"), 0.75, TEXT("design"), TEXT("bearing shelf from the deck end to the front face") },
		{ TEXT("rcc.abut_wall_t_m"), 1.2, TEXT("design"), TEXT("stem thickness (the code gives the top width only)") },
		{ TEXT("rcc.dirt_wall_t_m"), 0.28, TEXT("read"), TEXT("S9 IRC:78 cl.710.6.4: dirt wall >= 0.20 m (0.28 modelled)") },
		{ TEXT("rcc.wing_len_m"), 4.0, TEXT("read"), TEXT("S9 IRC:78 cl.710.6.8: cantilever returns <= 4 m") },
		{ TEXT("rcc.wing_splay_deg"), 45.0, TEXT("read"), TEXT("S9 IRC:78 cl.710.6.9: wing walls splayed 45 deg on river bridges") },
		{ TEXT("rcc.wing_t_m"), 0.45, TEXT("read"), TEXT("IRC:SP:13-2004 cl.13.5.9 and IRC:40 cl.403.11.2.3: wing / return wall top width >= 450 mm") },
		{ TEXT("rcc.wing_len_per_h"), 1.5, TEXT("read"), TEXT("IRC:SP:13-2004 cl.13.5.9: straight return 1.5 x the embankment height (so the wing top follows a 1:1.5 slope)") },
		{ TEXT("rcc.wing_len_cap_m"), 6.0, TEXT("design"), TEXT("cap on the wing length: in hill gorges the abutment sits on rock, the bridge height is not an embankment height") },
		{ TEXT("rcc.wing_above_fill_m"), 0.10, TEXT("read"), TEXT("IRC:78-2014 cl.710.6.6 (research S9): wing top >= 100 mm above the embankment") },
		{ TEXT("rcc.module_m"), 2.0, TEXT("design"), TEXT("kit module length (tiles are placed, not stretched)") },
		{ TEXT("arch.span_max_m"), 45.0, TEXT("design"), TEXT("kit limit; the real Kosi arch is 30.80 m (PWD register, env-gap A3). IRC:40 cl.403.13 bans NEW arches > 6 m in zones IV-V") },
		{ TEXT("arch.rise_per_span"), 0.25, TEXT("read"), TEXT("IRC:SP:13-2004 Table 14.2 / Fig.14.1: rise of arch one quarter of span; Plate 6 rise 1500 / 2250 mm") },
		{ TEXT("arch.ring_6m_m"), 0.535, TEXT("ocr"), TEXT("S7 SP:13 Plate 6: ring ~535 mm at 6 m span, R 3.75 m") },
		{ TEXT("arch.ring_r_ref_m"), 3.75, TEXT("read"), TEXT("IRC:SP:13-2004 Plate 6: radius of centre line 3750 mm (6 m), 5625 mm (9 m)") },
		{ TEXT("arch.cushion_min_m"), 0.50, TEXT("read"), TEXT("S8 IRC:40 cl.403.3.2: cushion over the crown >= 0.5 m") },
		{ TEXT("arch.parapet_t_m"), 0.45, TEXT("read"), TEXT("IRC:SP:13-2004 cl.13.5.1: parapet 450 mm top width; on hill roads pipe culverts also get parapets") },
		{ TEXT("arch.coping_t_m"), 0.15, TEXT("read"), TEXT("S8 IRC:40 cl.403.15: coping >= 150 mm") },
		{ TEXT("arch.voussoir_len_m"), 0.45, TEXT("design"), TEXT("voussoir length along the intrados (not found)") },
		{ TEXT("arch.spandrel_t_m"), 0.75, TEXT("design"), TEXT("spandrel wall thickness (not found)") },
		{ TEXT("arch.spandrel_strip_m"), 0.25, TEXT("design"), TEXT("kit module width of the spandrel stacks (0.25: the step below the extrados stays inside the ring)") },
		{ TEXT("truss.span_min_m"), 25.0, TEXT("design"), TEXT("kit range (no code range)") },
		{ TEXT("truss.span_max_m"), 100.0, TEXT("design"), TEXT("kit range") },
		{ TEXT("truss.clear_h_m"), 5.0, TEXT("read"), TEXT("S1 IRC:5-2015 cl.104.4.2.1: 5.0 m vertical clearance (non-urban), applies between end posts (S2 Fig.3)") },
		{ TEXT("truss.depth_per_span"), 1.0 / 8.0, TEXT("design"), TEXT("span / 8, inside the code minimum below") },
		{ TEXT("truss.depth_min_per_span"), 0.1, TEXT("read"), TEXT("IRC:24-2010 cl.504.4(a): truss depth preferably >= 1/10 of the effective span") },
		{ TEXT("truss.depth_max_per_spacing"), 3.0, TEXT("read"), TEXT("IRC:24-2010 cl.504.4: effective depth <= 3 x the distance between girder centres") },
		{ TEXT("truss.spacing_min_per_span"), 1.0 / 20.0, TEXT("read"), TEXT("IRC:24-2010 cl.504.3: girder centres >= 1/20 of the span") },
		{ TEXT("truss.depth_min_m"), 6.7, TEXT("derived"), TEXT("clearance 5.0 + portal bracing ~1.0 + floor ~0.5") },
		{ TEXT("truss.panel_m"), 5.5, TEXT("mem"), TEXT("panel ~ depth, 5-8 m typical: design value, risk") },
		{ TEXT("bailey.panel_m"), 3.048, TEXT("read"), TEXT("S14 TM 5-277 par.7: panel 10 ft pin centres") },
		{ TEXT("bailey.panel_h_m"), 1.549, TEXT("read"), TEXT("S14 TM 5-277 par.7: 5 ft 1 in") },
		{ TEXT("bailey.panel_t_m"), 0.178, TEXT("read"), TEXT("S14 TM 5-277 par.7: 7 in") },
		{ TEXT("bailey.roadway_m"), 3.277, TEXT("read"), TEXT("S14 TM 5-277 par.2a: 10 ft 9 in clear roadway (M1)") },
		{ TEXT("bailey.footwalk_m"), 0.762, TEXT("read"), TEXT("S14 par.2a: 2 ft 6 in footwalk outside each truss") },
		{ TEXT("bailey.transom_pitch_m"), 1.524, TEXT("read"), TEXT("S14 / S15: transoms every 5 ft") },
		{ TEXT("bailey.transom_len_m"), 5.486, TEXT("read"), TEXT("S14 par.9: 10 in I-beam, 18 ft") },
		{ TEXT("bailey.transom_d_m"), 0.254, TEXT("read"), TEXT("S14 par.9: 10 in deep, 4.5 in flange") },
		{ TEXT("bailey.stringers"), 5.0, TEXT("read"), TEXT("S14 par.17: 5 per bay (3 plain + 2 button), 3 x 4 in I-beams") },
		{ TEXT("bailey.chess_w_m"), 0.222, TEXT("read"), TEXT("S14 par.18: chess 8 3/4 x 2 in x 11 ft 11 in, 13 per bay") },
		{ TEXT("bailey.chess_t_m"), 0.051, TEXT("read"), TEXT("S14 par.18") },
		{ TEXT("bailey.chess_len_m"), 3.632, TEXT("read"), TEXT("S14 par.18") },
		{ TEXT("bailey.span_max_m"), 54.9, TEXT("read"), TEXT("S14 TM 5-277 par.1: up to 180 ft") },
		{ TEXT("jhula.span_max_m"), 350.0, TEXT("read"), TEXT("S18: longest Nepal suspended bridge 350 m") },
		{ TEXT("jhula.sag_ratio_min"), 0.045, TEXT("read"), TEXT("S19 F2.5: suspended type sag L/22 (spans > 80 m)") },
		{ TEXT("jhula.sag_ratio_max"), 0.14, TEXT("read"), TEXT("S19 F3: suspension type main cable sag 0.075-0.14 L") },
		{ TEXT("jhula.walkway_m"), 1.06, TEXT("read"), TEXT("S18 Annex II: SSTB suspension type walkway 1.06 m (LSTB 1.2 m)") },
		{ TEXT("jhula.hanger_pitch_m"), 1.2, TEXT("read"), TEXT("S18 Annex II: suspenders at 1.20 m") },
		{ TEXT("jhula.cable_d_m"), 0.032, TEXT("read"), TEXT("S19 F2.3.2: ropes 26 / 32 mm (7 x 19)") },
		{ TEXT("jhula.tower_h_ref_m"), 5.5, TEXT("ocr"), TEXT("S19 Table F.3.1: 5.50 m steel tower for ~60 m spans") },
		{ TEXT("jhula.handrail_h_m"), 1.10, TEXT("design"), TEXT("not found in S18 / S19 (gap): IRC:5 railing height used") },
		{ TEXT("jhula.freeboard_m"), 5.0, TEXT("read"), TEXT("S18 / S19: freeboard over HFL >= 5 m") },
		{ TEXT("culv.pipe_d_min_m"), 0.9, TEXT("read"), TEXT("IRC:SP:48-2023 cl.2.10.5.2(a): pipes not less than 90 cm, preferably 100-120 cm") },
		{ TEXT("culv.pipe_fall_min"), 1.0 / 30.0, TEXT("read"), TEXT("IRC:SP:48-2023 cl.2.10.5.2(a): pipe gradient not flatter than 1 in 30") },
		{ TEXT("culv.pipe_d_np3_m"), 1.0, TEXT("read"), TEXT("IRC:SP:13-2004 cl.1.3.2, 13.3.3: NP3 / NP4 pipes, standard drawings for 1000 mm") },
		{ TEXT("culv.pipe_d_np4_m"), 1.2, TEXT("read"), TEXT("S7 SP:13 cl.13.3.3 (NP4 1200 mm)") },
		{ TEXT("culv.pipe_len_m"), 2.5, TEXT("mem"), TEXT("IS 458 pipe length 2.5 m") },
		{ TEXT("culv.pipe_wall_m"), 0.125, TEXT("mem"), TEXT("NP4 1200 pipe wall; the value of env-gap's SM_HTS_Rd_Culvert_Head_D1200 opening (OD 1.45), so pipe and headwall meet") },
		{ TEXT("culv.cushion_min_m"), 0.6, TEXT("read"), TEXT("IRC:SP:13-2004 cl.13.3.3: top of pipe to road >= 600 mm; IRC:SP:48-2023 cl.2.10.5.2(a): 60 cm") },
		{ TEXT("culv.box_span_max_m"), 8.0, TEXT("read"), TEXT("IRC:SP:13-2004 cl.14.5: single cell box up to 8 m opening") },
		{ TEXT("culv.box_wall_2_m"), 0.36, TEXT("ocr"), TEXT("S6 MoST 1992 SD/107: 2 x 2 members ~350-380 mm (column order unconfirmed)") },
		{ TEXT("culv.box_wall_3_m"), 0.42, TEXT("ocr"), TEXT("S6 SD/107: 3 x 3 420 / 420 / 420") },
		{ TEXT("cause.vented_low_max_m"), 1.2, TEXT("read"), TEXT("S11 SP:82 cl.3.2.2: low vented causeway < 1.2 m above the bed (max 1.5)") },
		{ TEXT("cause.vented_high_max_m"), 3.0, TEXT("read"), TEXT("S11 SP:82 cl.3.2.2: high vented 1.5-3.0 m") },
		{ TEXT("cause.cutoff_up_m"), 1.0, TEXT("read"), TEXT("IRC:SP:48-1998 Fig 8.15 (env-gap standards S10): cut-off >= 1 m upstream") },
		{ TEXT("cause.cutoff_down_m"), 2.0, TEXT("read"), TEXT("IRC:SP:48-1998 Fig 8.15: >= 2 m downstream; SP:48-2023 cl.2.10.4 ford trench 1-1.2 m; (bridges with rigid flooring: SP:13-2004 cl.20.1.2.3 curtain walls 2 / 2.5 m)") },
		{ TEXT("cause.kerb_l_m"), 0.5, TEXT("read"), TEXT("S12 SP:20 cl.7.8.1: kerb block 500 x 250 x 300, 1.5 m runs with 0.3 m gaps") },
		{ TEXT("cause.post_d_m"), 0.30, TEXT("read"), TEXT("IRC:SP:48 Fig 8.15 (env-gap standards S10): guard post 0.30 dia") },
	};
	return Table;
}

double HtsBridgeParams::V(const TCHAR* Key)
{
	for (const FDim& D : Dims()) if (FCString::Strcmp(D.Key, Key) == 0) return D.Value;
	static TSet<FString> Logged;
	if (!Logged.Contains(Key))
	{
		Logged.Add(Key);
		UE_LOG(LogHtsWorldGen, Error, TEXT("HtsBridgeParams::V: no DIMS entry %s (the C++ names a number the table lacks: a programming error), 0 used"), Key);
	}
	return 0.0;
}

const TArray<FString>& HtsBridgeParams::Tags()
{
	static const TArray<FString> A = { TEXT("read"), TEXT("ocr"), TEXT("snippet"), TEXT("photo"), TEXT("mem"), TEXT("design"), TEXT("derived") };
	return A;
}

const TArray<FString>& HtsBridgeParams::Types()
{
	static const TArray<FString> A = { TEXT("rcc_slab"), TEXT("rcc_girder"), TEXT("steel_truss"), TEXT("bailey"), TEXT("masonry_arch"), TEXT("jhula"), TEXT("causeway"), TEXT("box_culvert"), TEXT("pipe_culvert") };
	return A;
}

const TArray<FString>& HtsBridgeParams::Railings()
{
	static const TArray<FString> A = { TEXT("crash_barrier_rcc"), TEXT("rcc_post"), TEXT("masonry_parapet"), TEXT("steel_rail"), TEXT("cable"), TEXT("guard_posts"), TEXT("none") };
	return A;
}

const TArray<FString>& HtsBridgeParams::Piers()
{
	static const TArray<FString> A = { TEXT("wall"), TEXT("circular"), TEXT("twin_circular"), TEXT("cutwater_masonry"), TEXT("trestle"), TEXT("none") };
	return A;
}

const TArray<FString>& HtsBridgeParams::Abutments()
{
	static const TArray<FString> A = { TEXT("rcc_wall"), TEXT("masonry"), TEXT("anchor"), TEXT("none") };
	return A;
}

bool HtsBridgeParams::SpanRange(const FString& Type, double& OutMinM, double& OutMaxM)
{
	struct FRange { const TCHAR* Type; double Lo, Hi; };
	const FRange Ranges[] = {
		{ TEXT("rcc_slab"), V(TEXT("rcc.slab_span_min_m")), V(TEXT("rcc.slab_span_max_m")) },
		{ TEXT("rcc_girder"), V(TEXT("rcc.girder_span_min_m")) - 1.0, V(TEXT("rcc.girder_span_max_m")) + 1.0 },
		{ TEXT("steel_truss"), V(TEXT("truss.span_min_m")), V(TEXT("truss.span_max_m")) },
		{ TEXT("bailey"), V(TEXT("bailey.panel_m")), V(TEXT("bailey.span_max_m")) },
		{ TEXT("masonry_arch"), 2.0, V(TEXT("arch.span_max_m")) },
		{ TEXT("jhula"), 10.0, V(TEXT("jhula.span_max_m")) },
		{ TEXT("causeway"), 1.0, 40.0 },
		{ TEXT("box_culvert"), 1.0, V(TEXT("culv.box_span_max_m")) },
		{ TEXT("pipe_culvert"), V(TEXT("culv.pipe_d_min_m")), 3.0 } };
	for (const FRange& R : Ranges) if (Type == R.Type) { OutMinM = R.Lo; OutMaxM = R.Hi; return true; }
	return false;
}

bool HtsBridgeParams::Parse(const TSharedPtr<FJsonObject>& Json, FBridgeParams& Out, FString& OutError)
{
	Out = FBridgeParams();
	if (!Json.IsValid()) { OutError = TEXT("file: not a JSON object"); return false; }
	BpStr(Json, TEXT("schema"), Out.Schema); BpStr(Json, TEXT("id"), Out.Id); BpStr(Json, TEXT("name"), Out.Name); BpStr(Json, TEXT("type"), Out.Type);
	BpStr(Json, TEXT("railing"), Out.Railing); BpStr(Json, TEXT("material"), Out.Material);
	BpStrMap(BpObj(BpObj(Json, TEXT("source")), TEXT("tags")), Out.SourceTags);
	BpVec3(Json, TEXT("start"), Out.Start, Out.bHasStart); BpVec3(Json, TEXT("end"), Out.End, Out.bHasEnd);
	BpReqNum(Json, TEXT("deck_width_m"), Out, Out.DeckWidthM);
	BpReqNum(Json, TEXT("carriageway_m"), Out, Out.CarriagewayM);
	BpReqNum(Json, TEXT("deck_top_above_bed_m"), Out, Out.DeckTopAboveBedM);
	BpNum(Json, TEXT("kerb_m"), TEXT("kerb_m"), Out, Out.KerbM, Out.bHasKerb);
	BpNum(Json, TEXT("footpath_m"), TEXT("footpath_m"), Out, Out.FootpathM, Out.bHasFootpath);
	const TArray<TSharedPtr<FJsonValue>>* Spans = nullptr;      // a value that is no list leaves the array empty: Validate says "need a non-empty list"
	if (Json->TryGetArrayField(TEXT("spans_m"), Spans))
		for (int32 k = 0; k < Spans->Num(); ++k)
		{
			double S = NAN;
			if (!BpNumAt(*Spans, k, S)) Out.NotNumber.Add(FString::Printf(TEXT("spans_m[%d]"), k), BpReprJson((*Spans)[k]));
			Out.SpansM.Add(S);
		}
	BpNum(Json, TEXT("bed_z"), TEXT("bed_z"), Out, Out.BedZ, Out.bHasBedZ);
	BpNum(Json, TEXT("hfl_z"), TEXT("hfl_z"), Out, Out.HflZ, Out.bHasHflZ);
	BpNum(Json, TEXT("hfl_above_bed_m"), TEXT("hfl_above_bed_m"), Out, Out.HflAboveBedM, Out.bHasHfl);
	bool bHas = false;
	BpNum(Json, TEXT("skew_deg"), TEXT("skew_deg"), Out, Out.SkewDeg, bHas);
	BpNum(Json, TEXT("gradient"), TEXT("gradient"), Out, Out.Gradient, bHas);
	BpNum(Json, TEXT("length_m"), TEXT("length_m"), Out, Out.LengthM, Out.bHasLength);
	const TSharedPtr<FJsonObject> Pier = BpObj(Json, TEXT("pier"));
	BpStr(Pier, TEXT("type"), Out.Pier.Type);
	BpNum(Pier, TEXT("thickness_m"), TEXT("pier.thickness_m"), Out, Out.Pier.ThicknessM, Out.Pier.bHasThickness);
	BpStr(BpObj(Json, TEXT("abutment")), TEXT("type"), Out.Abutment.Type);
	const TSharedPtr<FJsonObject> Arch = BpObj(Json, TEXT("arch"));
	BpNum(Arch, TEXT("rise_m"), TEXT("arch.rise_m"), Out, Out.Arch.RiseM, Out.Arch.bHasRise);
	BpNum(Arch, TEXT("ring_depth_m"), TEXT("arch.ring_depth_m"), Out, Out.Arch.RingDepthM, Out.Arch.bHasRing);
	BpNum(Arch, TEXT("cushion_m"), TEXT("arch.cushion_m"), Out, Out.Arch.CushionM, Out.Arch.bHasCushion);
	BpStr(Arch, TEXT("shape"), Out.Arch.Shape);
	const TSharedPtr<FJsonObject> Truss = BpObj(Json, TEXT("truss"));
	BpNum(Truss, TEXT("panel_m"), TEXT("truss.panel_m"), Out, Out.Truss.PanelM, Out.Truss.bHasPanel);
	BpNum(Truss, TEXT("depth_m"), TEXT("truss.depth_m"), Out, Out.Truss.DepthM, Out.Truss.bHasDepth);
	BpStr(Truss, TEXT("form"), Out.Truss.Form);
	const TSharedPtr<FJsonObject> Jhula = BpObj(Json, TEXT("jhula"));
	BpNum(Jhula, TEXT("sag_ratio"), TEXT("jhula.sag_ratio"), Out, Out.Jhula.SagRatio, Out.Jhula.bHasSag);
	BpNum(Jhula, TEXT("tower_h_m"), TEXT("jhula.tower_h_m"), Out, Out.Jhula.TowerHM, Out.Jhula.bHasTower);
	BpNum(Jhula, TEXT("walkway_m"), TEXT("jhula.walkway_m"), Out, Out.Jhula.WalkwayM, Out.Jhula.bHasWalkway);
	BpBool(Jhula, TEXT("netting"), Out.Jhula.bNetting);
	const TSharedPtr<FJsonObject> Culvert = BpObj(Json, TEXT("culvert"));
	BpStr(Culvert, TEXT("downstream_side"), Out.Culvert.DownstreamSide);
	BpNum(Culvert, TEXT("barrel_len_m"), TEXT("culvert.barrel_len_m"), Out, Out.Culvert.BarrelLenM, Out.Culvert.bHasBarrel);
	BpNum(Culvert, TEXT("cell_h_m"), TEXT("culvert.cell_h_m"), Out, Out.Culvert.CellHM, Out.Culvert.bHasCellH);
	const TSharedPtr<FJsonObject> Age = BpObj(Json, TEXT("age"));
	double Year = NAN;
	BpNum(Age, TEXT("year"), TEXT("age.year"), Out, Year, Out.Age.bHasYear);
	Out.Age.bHasYear = Out.Age.bHasYear && FMath::IsFinite(Year);
	if (Out.Age.bHasYear) Out.Age.Year = FMath::RoundToInt32(FMath::Clamp(Year, -1.0e9, 1.0e9));
	BpNum(Age, TEXT("weathering"), TEXT("age.weathering"), Out, Out.Age.Weathering, bHas);
	BpStrMap(BpObj(Json, TEXT("provenance")), Out.Provenance);
	return true;
}

bool HtsBridgeParams::Parse(const FString& JsonText, FBridgeParams& Out, FString& OutError)
{
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	TSharedPtr<FJsonValue> Root;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		Out = FBridgeParams();
		OutError = FString::Printf(TEXT("file: not JSON (%s)"), *Reader->GetErrorMessage());
		return false;
	}
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (!Root->TryGetObject(Obj)) { Out = FBridgeParams(); OutError = TEXT("file: not a JSON object"); return false; }
	return Parse(*Obj, Out, OutError);
}

bool HtsBridgeParams::LoadFile(const FString& Path, FBridgeParams& Out, TArray<FString>& OutErrors)
{
	OutErrors.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) { OutErrors.Add(TEXT("file: cannot read ") + Path); return false; }
	FString Err;
	if (!Parse(Text, Out, Err)) { OutErrors.Add(Err); return false; }
	OutErrors = Validate(Out);
	return OutErrors.IsEmpty();
}

TArray<FString> HtsBridgeParams::Validate(const FBridgeParams& P)
{
	TArray<FString> E;
	if (P.Schema != SchemaId) E.Add(FString::Printf(TEXT("schema: expected %s, got %s"), *BpReprStr(SchemaId), *BpReprStrOrNone(P.Schema)));
	const bool bType = Types().Contains(P.Type);
	if (!bType) E.Add(FString::Printf(TEXT("type: %s not one of %s"), *BpReprStrOrNone(P.Type), *FString::Join(Types(), TEXT(", "))));
	const FString TypeOrNone = bType ? P.Type : FString(TEXT("None"));      // the Python's t after its check: None for an unknown type
	double SpanLo = 0.0, SpanHi = 0.0;
	if (bType) SpanRange(P.Type, SpanLo, SpanHi);
	TArrayView<const double> Sp = P.SpansM;
	if (Sp.IsEmpty()) E.Add(TEXT("spans_m: need a non-empty list of span lengths"));
	else if (Sp.Num() > MaxSpans) { E.Add(FString::Printf(TEXT("spans_m: %d spans, more than %d (split the bridge)"), Sp.Num(), MaxSpans)); Sp = TArrayView<const double>(); }
	for (int32 k = 0; k < Sp.Num(); ++k)
	{
		const double S = Sp[k];
		if (!BpIsNum(S) || S <= 0.0) E.Add(FString::Printf(TEXT("spans_m[%d]: span must be a finite number > 0, got %s"), k, *BpReprOf(P, *FString::Printf(TEXT("spans_m[%d]"), k), S)));
		else if (bType && !(SpanLo <= S && S <= SpanHi)) E.Add(FString::Printf(TEXT("spans_m[%d]: span %.2f m outside %s range %.1f-%.1f m (use another type)"), k, S, *P.Type, SpanLo, SpanHi));
	}
	const double W = P.DeckWidthM, Cw = P.CarriagewayM;
	if (!BpIsNum(W) || !BpIsNum(Cw)) E.Add(FString::Printf(TEXT("width: deck_width_m and carriageway_m must be numbers, got %s / %s"), *BpReprOf(P, TEXT("deck_width_m"), W), *BpReprOf(P, TEXT("carriageway_m"), Cw)));
	else
	{
		const double Lo = (bType && P.Type == TEXT("jhula")) ? 0.6 : 2.5;
		if (Cw < Lo) E.Add(FString::Printf(TEXT("width: carriageway %.2f m below %.2f m"), Cw, Lo));
		if (W < Cw) E.Add(FString::Printf(TEXT("width: deck %.2f m narrower than the carriageway %.2f m"), W, Cw));
		if (W > 40.0) E.Add(FString::Printf(TEXT("width: deck %.2f m above 40 m"), W));
	}
	const double H = P.DeckTopAboveBedM;
	if (!BpIsNum(H)) E.Add(FString::Printf(TEXT("height: deck_top_above_bed_m must be a finite number, got %s"), *BpReprOf(P, TEXT("deck_top_above_bed_m"), H)));
	else if (H < MinHeight(P) - 1e-9) E.Add(FString::Printf(TEXT("height: %.2f m below the minimum %.2f m for %s (structure depth + clearance)"), H, MinHeight(P), *TypeOrNone));
	else if (H > 150.0) E.Add(FString::Printf(TEXT("height: %.2f m above 150 m"), H));
	if (!BpIsNum(P.SkewDeg) || FMath::Abs(P.SkewDeg) > V(TEXT("gen.max_skew_deg"))) E.Add(FString::Printf(TEXT("skew: %s beyond +-%.0f deg"), *BpReprOf(P, TEXT("skew_deg"), P.SkewDeg), V(TEXT("gen.max_skew_deg"))));
	if (!BpIsNum(P.Gradient) || FMath::Abs(P.Gradient) > 0.12) E.Add(FString::Printf(TEXT("gradient: %s beyond 12 %% (a bridge deck is near level; check the profile)"), *BpReprOf(P, TEXT("gradient"), P.Gradient)));
	if (!Railings().Contains(P.Railing)) E.Add(FString::Printf(TEXT("railing: %s not one of %s"), *BpReprStrOrNone(P.Railing), *FString::Join(Railings(), TEXT(", "))));
	if (!Piers().Contains(P.Pier.Type)) E.Add(FString::Printf(TEXT("pier: %s not one of %s"), *BpReprStrOrNone(P.Pier.Type), *FString::Join(Piers(), TEXT(", "))));
	if (!Abutments().Contains(P.Abutment.Type)) E.Add(FString::Printf(TEXT("abutment: %s not one of %s"), *BpReprStrOrNone(P.Abutment.Type), *FString::Join(Abutments(), TEXT(", "))));
	const double Wt = P.Age.Weathering;
	if (!BpIsNum(Wt) || !(0.0 <= Wt && Wt <= 1.0)) E.Add(FString::Printf(TEXT("weathering: %s not in 0..1"), *BpReprOf(P, TEXT("age.weathering"), Wt)));
	const bool bArch = bType && P.Type == TEXT("masonry_arch");
	if (bArch)
	{
		const double S0 = (Sp.Num() > 0 && BpIsNum(Sp[0])) ? Sp[0] : 0.0;
		const double R = P.Arch.RiseM, Rd = P.Arch.RingDepthM;
		if (P.Arch.bHasRise && (!BpIsNum(R) || R <= 0.0 || R > S0 / 2.0 + 1e-9)) E.Add(FString::Printf(TEXT("arch rise: %s must be > 0 and <= half the span (%.2f) (leave it out to fit it)"), *BpReprOf(P, TEXT("arch.rise_m"), R), S0 / 2.0));
		if (P.Arch.bHasRing && (!BpIsNum(Rd) || !(0.2 <= Rd && Rd <= 3.0))) E.Add(FString::Printf(TEXT("arch ring_depth_m: %s not in 0.2..3.0 (leave it out for the SP:13 rule)"), *BpReprOf(P, TEXT("arch.ring_depth_m"), Rd)));
	}
	if (bArch && E.IsEmpty())
	{
		const FDerived D = Derive(P);
		if (D.SpringingAboveBedM < -1e-6)
			E.Add(FString::Printf(TEXT("height: arch rise %.2f + ring %.2f + cushion %.2f = %.2f m does not fit under the deck %.2f m above the bed (lower the rise or check the height)"),
				D.RiseM, D.RingM, D.CushionM, D.RiseM + D.RingM + D.CushionM, H));
		if (D.AbutLenM < 0.5) E.Add(FString::Printf(TEXT("length_m: %.2f m leaves %.2f m for each abutment (< 0.5 m)"), D.LengthM, D.AbutLenM));
	}
	if (bArch && E.IsEmpty() && P.bHasHfl && BpIsNum(P.HflAboveBedM))
	{
		const FDerived D = Derive(P);
		const double Hfl = P.HflAboveBedM;
		const double Need = Hfl + Hfl / 10.0 + D.RiseM / 3.0, Crown = D.SpringingAboveBedM + D.RiseM;
		if (Crown < Need - 1e-9) E.Add(FString::Printf(TEXT("HFL: arch crown %.2f m above the bed is below HFL %.2f + depth/10 + rise/3 = %.2f m (IRC:5-2015 cl.106.8.3)"), Crown, Hfl, Need));
	}
	if (bType && P.Type == TEXT("steel_truss") && E.IsEmpty())
	{
		const FDerived D = Derive(P);
		const double S = D.SpanMax, Spacing = 2.0 * D.TrussHalfM;
		if (Spacing < S * V(TEXT("truss.spacing_min_per_span")) - 1e-9) E.Add(FString::Printf(TEXT("spacing: trusses %.2f m apart, below span / 20 = %.2f m (IRC:24-2010 cl.504.3)"), Spacing, S / 20.0));
		if (D.DepthM > V(TEXT("truss.depth_max_per_spacing")) * Spacing + 1e-9) E.Add(FString::Printf(TEXT("depth: %.2f m above 3 x the truss spacing (IRC:24-2010 cl.504.4)"), D.DepthM));
	}
	if (bType && P.Type == TEXT("jhula"))
	{
		const double Sr = P.Jhula.SagRatio, Th = P.Jhula.TowerHM;
		if (!BpIsNum(Sr) || !(V(TEXT("jhula.sag_ratio_min")) <= Sr && Sr <= V(TEXT("jhula.sag_ratio_max"))))
			E.Add(FString::Printf(TEXT("jhula sag_ratio: %s not in %.3f..%.3f"), *(P.Jhula.bHasSag ? BpReprOf(P, TEXT("jhula.sag_ratio"), Sr) : FString(TEXT("None"))), V(TEXT("jhula.sag_ratio_min")), V(TEXT("jhula.sag_ratio_max"))));
		if (P.Jhula.bHasTower && (!BpIsNum(Th) || !(2.0 <= Th && Th <= 60.0))) E.Add(FString::Printf(TEXT("jhula tower_h_m: %s not in 2..60 (leave it out to fit it)"), *BpReprOf(P, TEXT("jhula.tower_h_m"), Th)));
		else if (E.IsEmpty())
		{
			const FDerived D = Derive(P);
			if (D.MidClearM < 1.2) E.Add(FString::Printf(TEXT("jhula tower_h_m: %.2f m too low: the cable at mid span is %.2f m above the walkway (< 1.2 m handrail + hanger)"), D.TowerHM, D.MidClearM));
		}
	}
	// the addition: a number field holding no number that no message above names (the Python raises on it in derive, or ignores it when the type does not read it)
	for (const TPair<FString, FString>& KV : P.NotNumber) if (!BpPythonReports(KV.Key)) E.Add(FString::Printf(TEXT("%s: must be a number, got %s"), *KV.Key, *KV.Value));
	return E;
}

double HtsBridgeParams::MinHeight(const FBridgeParams& P)
{
	double SMax = 0.0;
	for (const double S : P.SpansM) if (BpIsNum(S) && S > 0.0) SMax = BpMax(SMax, S);
	const FString& T = P.Type;
	if (T == TEXT("causeway")) return 0.0;
	if (T == TEXT("pipe_culvert")) return SMax + V(TEXT("culv.pipe_wall_m")) + V(TEXT("culv.cushion_min_m"));      // road above the invert = D + wall + SP:13 cushion (env-gap headwall: 1.925 m)
	if (T == TEXT("box_culvert")) return (P.Culvert.bHasCellH ? P.Culvert.CellHM : SMax) + 2.0 * BoxWall(SMax);
	if (T == TEXT("masonry_arch") || T == TEXT("jhula")) return 1.0;
	return StructureDepth(T, SMax) + V(TEXT("gen.min_clearance_m"));
}

double HtsBridgeParams::StructureDepth(const FString& Type, double SpanM)
{
	if (Type == TEXT("rcc_slab")) return SlabDepth(SpanM) + V(TEXT("gen.wearing_coat_m"));
	if (Type == TEXT("rcc_girder")) return GirderDepth(SpanM) + V(TEXT("rcc.deck_slab_t_m")) + V(TEXT("gen.wearing_coat_m")) + V(TEXT("rcc.bearing_h_m"));
	if (Type == TEXT("steel_truss") || Type == TEXT("bailey")) return 1.2;
	return 0.5;
}

double HtsBridgeParams::GirderDepth(double SpanM)
{
	return BpMax(V(TEXT("rcc.girder_depth_min_m")), FMath::RoundHalfToEven(SpanM * V(TEXT("rcc.girder_depth_per_span")) / 0.05) * 0.05);
}

double HtsBridgeParams::Interp(double X, const TArray<double>& Xs, const TArray<double>& Ys)
{
	if (Xs.IsEmpty() || Ys.Num() != Xs.Num()) return 0.0;
	if (X <= Xs[0]) return Ys[0];
	for (int32 k = 1; k < Xs.Num(); ++k) if (X <= Xs[k]) return Ys[k - 1] + (Ys[k] - Ys[k - 1]) * (X - Xs[k - 1]) / (Xs[k] - Xs[k - 1]);
	return Ys.Last();
}

double HtsBridgeParams::SlabDepth(double SpanM)
{
	return Interp(SpanM, { 3.0, 6.0, 10.0 }, { V(TEXT("rcc.slab_depth_3_m")), V(TEXT("rcc.slab_depth_6_m")), V(TEXT("rcc.slab_depth_10_m")) });
}

double HtsBridgeParams::PierTop(double SpanM)
{
	return Interp(SpanM, { 3.0, 6.0, 12.0, 24.0 }, { V(TEXT("rcc.pier_top_3_m")), V(TEXT("rcc.pier_top_6_m")), V(TEXT("rcc.pier_top_12_m")), V(TEXT("rcc.pier_top_24_m")) });
}

double HtsBridgeParams::AbutTop(double SpanM)
{
	return Interp(SpanM, { 3.0, 6.0, 12.0, 24.0 }, { V(TEXT("rcc.abut_top_3_m")), V(TEXT("rcc.abut_top_6_m")), V(TEXT("rcc.abut_top_12_m")), V(TEXT("rcc.abut_top_24_m")) });
}

HtsBridgeParams::FDerived HtsBridgeParams::Derive(const FBridgeParams& P)
{
	FDerived D;
	D.Type = P.Type; D.DeckWidthM = P.DeckWidthM;
	const TArray<double>& Sp = P.SpansM;
	D.Spans = Sp.Num();
	if (Sp.IsEmpty()) return D;
	double Sum = 0.0, SMax = Sp[0];
	for (int32 k = 0; k < Sp.Num(); ++k)
	{
		Sum += Sp[k];
		if (k + 1 < Sp.Num()) D.PierX.Add(Sum);      // pier stations at the span joints
		SMax = BpMax(SMax, Sp[k]);
	}
	D.LengthM = Sum; D.SpanMax = SMax;
	const double W = P.DeckWidthM;
	const FString& T = P.Type;
	if (T == TEXT("rcc_girder"))
	{
		const double Inner = BpMax(0.0, W - 2.0 * V(TEXT("rcc.cantilever_m")));
		const int32 N = FMath::Max(3, static_cast<int32>(FMath::CeilToDouble(Inner / V(TEXT("rcc.girder_spacing_m")) - 1e-9)) + 1);
		const double S = Inner / (N - 1);
		D.Girders = N; D.GirderSpacingM = S;
		for (int32 k = 0; k < N; ++k) D.GirderY.Add(-Inner / 2.0 + k * S);
		D.GirderDepthM = GirderDepth(SMax);
		D.CrossGirderLines = static_cast<int32>(FMath::RoundHalfToEven(SMax / V(TEXT("rcc.cross_girder_pitch_m")))) + 1;
	}
	if (T == TEXT("rcc_girder") || T == TEXT("rcc_slab")) { D.PierTM = PierTop(SMax); D.AbutTopM = AbutTop(SMax); }
	if (T == TEXT("rcc_slab")) D.SlabDepthM = SlabDepth(SMax);
	if (FMath::Abs(P.SkewDeg) > V(TEXT("gen.skew_pref_deg"))) D.Warnings.Add(FString::Printf(TEXT("skew %.0f deg above the preferred %.0f deg (IRC:5 cl.105.3.3)"), P.SkewDeg, V(TEXT("gen.skew_pref_deg"))));
	if (T == TEXT("masonry_arch"))
	{
		const double S = Sp[0], Cush = P.Arch.bHasCushion ? P.Arch.CushionM : 0.6, H = P.DeckTopAboveBedM;
		const double Ring0 = P.Arch.bHasRing ? P.Arch.RingDepthM : 0.0;                                       // the Python's a.get('ring_depth_m'): None or 0 = not given
		const double R = (P.Arch.bHasRise && P.Arch.RiseM != 0.0) ? P.Arch.RiseM : FitRise(S, H, Cush, Ring0);  // a.get('rise_m') falsy = fit it
		const double Rad = (S * S / 4.0 + R * R) / (2.0 * R);
		const double Ring = Ring0 != 0.0 ? Ring0 : RingDepth(Rad);
		const double Pt = P.Pier.bHasThickness ? P.Pier.ThicknessM : BpMax(1.0, S / 5.0);
		const double Clear = Sum + Pt * (Sp.Num() - 1);
		const double Total = (P.bHasLength && P.LengthM != 0.0) ? P.LengthM : Clear + 2.0 * 3.0;
		const double Abut = (Total - Clear) / 2.0;
		D.RiseM = R; D.RadiusM = Rad; D.RingM = Ring; D.CushionM = Cush; D.PierTM = Pt; D.AbutLenM = Abut; D.LengthM = Total; D.ClearLenM = Clear;
		D.HalfAngle = FMath::Asin(BpMin(1.0, S / 2.0 / Rad));
		D.SpringingAboveBedM = H - Cush - Ring - R;
		D.ArchCx = Abut + S / 2.0; D.ArchCz = -(Cush + Ring) - Rad;
		D.PierX.Reset();
		for (int32 k = 0; k + 1 < Sp.Num(); ++k) D.PierX.Add(Abut + (k + 1) * S + k * Pt + Pt / 2.0);
		D.Voussoirs = FMath::Max(3, static_cast<int32>(FMath::RoundHalfToEven(2.0 * D.HalfAngle * Rad / V(TEXT("arch.voussoir_len_m")))));
	}
	if (T == TEXT("steel_truss"))
	{
		D.Panels = 2 * FMath::Max(1, static_cast<int32>(FMath::RoundHalfToEven(SMax / (2.0 * V(TEXT("truss.panel_m"))))));
		D.DepthM = BpMax(BpMax(V(TEXT("truss.depth_min_m")), SMax * V(TEXT("truss.depth_per_span"))), SMax * V(TEXT("truss.depth_min_per_span")));
		D.TrussHalfM = W / 2.0 + 0.25;
		D.Form = (P.Truss.Form == TEXT("warren") || P.Truss.Form == TEXT("lattice")) ? P.Truss.Form : FString(TEXT("pratt"));
	}
	if (T == TEXT("bailey"))
	{
		const FString Form = P.Truss.Form.IsEmpty() ? FString(TEXT("bailey_ds")) : P.Truss.Form;
		D.Bays = static_cast<int32>(FMath::CeilToDouble(Sum / V(TEXT("bailey.panel_m")) - 1e-9));
		D.Trusses = Form == TEXT("bailey_ss") ? 1 : (Form == TEXT("bailey_ts") ? 3 : 2);
		D.InnerTrussY = P.CarriagewayM / 2.0 + 0.30;
		D.LengthM = D.Bays * V(TEXT("bailey.panel_m"));
		D.PierX.Reset();
	}
	if (T == TEXT("jhula"))
	{
		const double S = Sum;
		D.SagM = S * (P.Jhula.bHasSag ? P.Jhula.SagRatio : 0.09);
		D.CamberM = 0.02 * S;
		D.TowerHM = (P.Jhula.bHasTower && P.Jhula.TowerHM != 0.0) ? P.Jhula.TowerHM : BpRoundTo(D.SagM + D.CamberM + 1.3, 2);
		D.Bays = 2 * static_cast<int32>(FMath::CeilToDouble(S / (2.0 * V(TEXT("jhula.hanger_pitch_m")))));
		D.Hangers = D.Bays - 1;
		D.BackstayM = BpMax(6.0, 2.0 * D.TowerHM);
		D.WalkScaleY = P.CarriagewayM / V(TEXT("jhula.walkway_m"));
		D.PierX.Reset();
		D.MidClearM = D.TowerHM + 0.18 - D.SagM - D.CamberM;
	}
	if (T == TEXT("causeway") || T == TEXT("box_culvert") || T == TEXT("pipe_culvert"))
	{
		const bool bBox = T == TEXT("box_culvert"), bPipe = T == TEXT("pipe_culvert");
		D.Kind = bBox ? 1 : (bPipe ? 2 : 0);
		D.CellWM = SMax;
		D.CellWallM = bBox ? BoxWall(SMax) : 0.1;
		D.BarrelM = (P.Culvert.bHasBarrel && P.Culvert.BarrelLenM != 0.0) ? P.Culvert.BarrelLenM : W + (bPipe ? 2.0 : 1.0);
		D.PierX.Reset();
		D.DownSign = P.Culvert.DownstreamSide == TEXT("left") ? 1.0 : -1.0;      // downstream (valley, the graph's 'drop' edge) side: left = +Y
		if (bPipe) D.PipeFall = V(TEXT("culv.pipe_fall_min"));
		if (T == TEXT("causeway")) { D.CutoffUpM = V(TEXT("cause.cutoff_up_m")); D.CutoffDownM = V(TEXT("cause.cutoff_down_m")); }
	}
	if ((T == TEXT("rcc_slab") || T == TEXT("rcc_girder") || T == TEXT("steel_truss") || T == TEXT("masonry_arch")) && V(TEXT("gen.lane_single_m")) < P.CarriagewayM && P.CarriagewayM < V(TEXT("gen.lane_two_m")) - 1e-9)
		D.Warnings.Add(FString::Printf(TEXT("carriageway %.2f m: wider than one lane but under the 7.5 m two-lane minimum (IRC:5-2015 cl.104.3.1, IRC:52-2019 cl.6.2.4); old or 1.5-lane bridge"), P.CarriagewayM));
	if (FMath::Abs(P.Gradient) > V(TEXT("gen.max_gradient"))) D.Warnings.Add(FString::Printf(TEXT("gradient %.1f %% above the %.0f %% bridge limit"), 100.0 * P.Gradient, 100.0 * V(TEXT("gen.max_gradient"))));
	return D;
}

double HtsBridgeParams::BoxWall(double SpanM)
{
	return BpRoundTo(Interp(SpanM, { 2.0, 3.0, 6.0 }, { V(TEXT("culv.box_wall_2_m")), V(TEXT("culv.box_wall_3_m")), 0.70 }), 3);
}

double HtsBridgeParams::RingDepth(double R)
{
	return BpRoundTo(V(TEXT("arch.ring_6m_m")) * FMath::Sqrt(R / V(TEXT("arch.ring_r_ref_m"))), 3);
}

int32 HtsBridgeParams::FitCount(double Length, double Module)
{
	const double Q = Length / Module;
	if (!(Module > 0.0) || !(Q < 1.0e9)) return 1;      // the Python divides by zero, or counts without bound
	const int32 N1 = FMath::Max(FMath::FloorToInt32(Q), 1);
	const double S1 = Length / (N1 * Module), S2 = Length / ((N1 + 1) * Module);
	return N1 + (S1 * S2 > 1.0 ? 1 : 0);
}

double HtsBridgeParams::FitRise(double S, double H, double Cush, double Ring)
{
	const double Quarter = S * V(TEXT("arch.rise_per_span"));
	double R = Quarter;
	for (int32 It = 0; It < 100; ++It)
	{
		const double Rad = (S * S / 4.0 + R * R) / (2.0 * R);
		const double D = Ring != 0.0 ? Ring : RingDepth(Rad);
		if (R + D + Cush <= H + 1e-9 && R >= Quarter - 1e-9) return R;
		const double R2 = BpMax(0.05 * S, BpMin(Quarter, H - Cush - D));
		if (FMath::Abs(R2 - R) < 1e-5) return R2;
		R = R2;
	}
	return R;
}
