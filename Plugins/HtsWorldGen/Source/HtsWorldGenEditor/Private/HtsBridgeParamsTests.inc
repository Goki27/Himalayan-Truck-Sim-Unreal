// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests) after #include "HtsBridgeParams.h"; call BridgeParams(C) from Main.
// The bridge parameter core (HtsBridgeParams.h): the 64 checks of Tools/blender/bridges/check_bridge_params.py, same numbers, in its order (B1-B64), on the Python's hand-made
// files; then the 9 example files + the Kosi of Data/Bridges (B65, B66) and two break tests (B67, B68); the netting flag (B69).

void BridgeParams(FChecks& C)
{
	using namespace HtsBridgeParams;
	const FString Data = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bridges"));
	// the Python's base(**kw): a good two-span RCC girder file, with the fields of the override object replaced (dict.update)
	const TCHAR* BaseJson = TEXT("{\"schema\": \"hts_bridge/1\", \"id\": \"t\", \"type\": \"rcc_girder\", \"spans_m\": [20.0, 20.0], \"deck_width_m\": 8.5, \"carriageway_m\": 7.5, \"deck_top_above_bed_m\": 8.0, ")
		TEXT("\"skew_deg\": 0.0, \"gradient\": 0.0, \"railing\": \"crash_barrier_rcc\", \"pier\": {\"type\": \"wall\"}, \"abutment\": {\"type\": \"rcc_wall\"}, \"age\": {\"year\": 2000, \"weathering\": 0.3}}");
	auto Make = [&](const FString& Overrides)
	{
		TSharedPtr<FJsonObject> J, O;
		FBridgeParams P;
		FString Err;
		const bool bBase = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(BaseJson)), J) && J.IsValid();
		const bool bOver = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TEXT("{") + Overrides + TEXT("}")), O) && O.IsValid();
		if (bBase && bOver) for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : O->Values) J->SetField(KV.Key, KV.Value);
		if (!(bBase && bOver && Parse(J, P, Err))) UE_LOG(LogHtsWorldGen, Error, TEXT("bridge params test: a hand-made file does not parse {%s}: %s"), *Overrides, *Err);
		return P;
	};
	auto Errs = [](const FBridgeParams& P) { return FString::Join(Validate(P), TEXT("; ")); };
	auto Refused = [](const FBridgeParams& P, const TCHAR* Word)
	{
		for (const FString& M : Validate(P)) if (M.Contains(Word, ESearchCase::CaseSensitive)) return true;
		return false;
	};
	const double NaN = NAN, Inf = INFINITY;      // not writable as JSON: set on the struct

	// ---- a good file passes
	{
		const FBridgeParams Good = Make(TEXT(""));
		C.Check(Validate(Good).IsEmpty(), FString::Printf(TEXT("B1 good rcc_girder file accepted (%s)"), *Errs(Good)));
	}

	// ---- hostile values (the break list of the brief + more): B2-B22
	{
		struct FHostile { const TCHAR* Name; const TCHAR* Over; const TCHAR* Word; int32 Special; };      // Special: 1 NaN span, 2 inf height, 3 10000 spans (not writable as JSON)
		const FHostile Hostile[] = {
			{ TEXT("zero span"), TEXT("\"spans_m\": [0.0]"), TEXT("span"), 0 },
			{ TEXT("negative span"), TEXT("\"spans_m\": [-5.0]"), TEXT("span"), 0 },
			{ TEXT("500 m RCC girder span"), TEXT("\"spans_m\": [500.0]"), TEXT("span"), 0 },
			{ TEXT("no spans"), TEXT("\"spans_m\": []"), TEXT("span"), 0 },
			{ TEXT("spans not a list"), TEXT("\"spans_m\": 20"), TEXT("span"), 0 },
			{ TEXT("NaN span"), TEXT(""), TEXT("span"), 1 },
			{ TEXT("inf height"), TEXT(""), TEXT("height"), 2 },
			{ TEXT("negative height"), TEXT("\"deck_top_above_bed_m\": -3.0"), TEXT("height"), 0 },
			{ TEXT("height below clearance"), TEXT("\"deck_top_above_bed_m\": 0.5"), TEXT("height"), 0 },
			{ TEXT("deck narrower than carriageway"), TEXT("\"deck_width_m\": 6.0"), TEXT("width"), 0 },
			{ TEXT("carriageway 1 m"), TEXT("\"carriageway_m\": 1.0, \"deck_width_m\": 2.0"), TEXT("width"), 0 },
			{ TEXT("skew 80 deg"), TEXT("\"skew_deg\": 80.0"), TEXT("skew"), 0 },
			{ TEXT("gradient 40 %"), TEXT("\"gradient\": 0.40"), TEXT("gradient"), 0 },
			{ TEXT("unknown type"), TEXT("\"type\": \"rope_of_spaghetti\""), TEXT("type"), 0 },
			{ TEXT("unknown railing"), TEXT("\"railing\": \"laser\""), TEXT("railing"), 0 },
			{ TEXT("unknown pier"), TEXT("\"pier\": {\"type\": \"balloon\"}"), TEXT("pier"), 0 },
			{ TEXT("10000 spans"), TEXT(""), TEXT("span"), 3 },
			{ TEXT("weathering 7"), TEXT("\"age\": {\"year\": 2000, \"weathering\": 7}"), TEXT("weathering"), 0 },
			{ TEXT("wrong schema"), TEXT("\"schema\": \"other/9\""), TEXT("schema"), 0 },
			{ TEXT("string number"), TEXT("\"deck_width_m\": \"8.5\""), TEXT("width"), 0 },
			{ TEXT("bool number"), TEXT("\"deck_top_above_bed_m\": true"), TEXT("height"), 0 } };
		int32 N = 2;
		for (const FHostile& Hs : Hostile)
		{
			FBridgeParams P = Make(Hs.Over);
			if (Hs.Special == 1) P.SpansM = { NaN };
			if (Hs.Special == 2) P.DeckTopAboveBedM = Inf;
			if (Hs.Special == 3) P.SpansM.Init(20.0, 10000);
			C.Check(Refused(P, Hs.Word), FString::Printf(TEXT("B%d refused: %s (%s)"), N, Hs.Name, *Errs(P)));
			++N;
		}
	}

	// ---- per-type span limits: B23-B32
	const FString Arch = TEXT("\"type\": \"masonry_arch\", \"spans_m\": [30.8], \"pier\": {\"type\": \"none\"}, \"abutment\": {\"type\": \"masonry\"}, \"railing\": \"masonry_parapet\", \"length_m\": 39.94");
	const FString ArchNoLen = TEXT("\"type\": \"masonry_arch\", \"spans_m\": [30.8], \"pier\": {\"type\": \"none\"}, \"abutment\": {\"type\": \"masonry\"}, \"railing\": \"masonry_parapet\"");
	const FString Rise77 = TEXT("\"arch\": {\"rise_m\": 7.7, \"ring_depth_m\": 1.2, \"shape\": \"segmental\"}");
	{
		const FBridgeParams A12 = Make(Arch + TEXT(", \"deck_top_above_bed_m\": 12.0, ") + Rise77);
		C.Check(Validate(A12).IsEmpty(), FString::Printf(TEXT("B23 masonry arch 30.8 m, rise 7.7, 12 m high accepted (%s)"), *Errs(A12)));
		const FBridgeParams A59 = Make(Arch + TEXT(", \"deck_top_above_bed_m\": 5.9, ") + Rise77);
		C.Check(Refused(A59, TEXT("does not fit")), FString::Printf(TEXT("B24 arch taller than the deck height refused (rise + ring + cushion > height) (%s)"), *Errs(A59)));
		const FBridgeParams A31 = Make(Arch + TEXT(", \"length_m\": 31.0, \"deck_top_above_bed_m\": 12.0, ") + Rise77);
		C.Check(Refused(A31, TEXT("abutment")), FString::Printf(TEXT("B25 arch length leaving no abutment refused (%s)"), *Errs(A31)));
		const FDerived D = Derive(Make(Arch + TEXT(", \"deck_top_above_bed_m\": 12.0, \"arch\": {\"rise_m\": 7.7, \"shape\": \"segmental\"}")));
		C.Near(D.RadiusM, (30.8 * 30.8 / 4.0 + 7.7 * 7.7) / (2.0 * 7.7), 1e-9, TEXT("B26 arch derive: radius from span and rise"));
		C.Near(D.RingM, 0.535 * FMath::Sqrt(D.RadiusM / 3.75), 0.001, TEXT("B27 arch derive: ring from SP:13 sqrt(R) rule when not given"));
		C.Near(D.AbutLenM, (39.94 - 30.8) / 2.0, 1e-9, TEXT("B28 arch derive: abutments share the OSM length"));
		const FBridgeParams R40 = Make(ArchNoLen + TEXT(", \"arch\": {\"rise_m\": 40.0, \"ring_depth_m\": 0.9, \"shape\": \"segmental\"}"));
		C.Check(Refused(R40, TEXT("rise")), FString::Printf(TEXT("B29 arch rise above half span refused (%s)"), *Errs(R40)));
		const FBridgeParams Rm1 = Make(ArchNoLen + TEXT(", \"arch\": {\"rise_m\": -1.0, \"ring_depth_m\": 0.9, \"shape\": \"segmental\"}"));
		C.Check(Refused(Rm1, TEXT("rise")), FString::Printf(TEXT("B30 negative arch rise refused (%s)"), *Errs(Rm1)));
		const FString Jhula = TEXT("\"type\": \"jhula\", \"deck_width_m\": 1.2, \"carriageway_m\": 1.0, \"railing\": \"cable\", \"pier\": {\"type\": \"none\"}, \"abutment\": {\"type\": \"anchor\"}");
		const FBridgeParams J1500 = Make(Jhula + TEXT(", \"spans_m\": [1500.0], \"jhula\": {\"sag_ratio\": 0.09, \"tower_h_m\": 6.0}"));
		C.Check(Refused(J1500, TEXT("span")), FString::Printf(TEXT("B31 1.5 km jhula refused (%s)"), *Errs(J1500)));
		const FBridgeParams J0 = Make(Jhula + TEXT(", \"spans_m\": [100.0], \"jhula\": {\"sag_ratio\": 0.0, \"tower_h_m\": 6.0}"));
		C.Check(Refused(J0, TEXT("sag")), FString::Printf(TEXT("B32 jhula with zero sag refused (a cable cannot be straight) (%s)"), *Errs(J0)));
	}

	// ---- derive(): numbers the assemblers use: B33-B40
	{
		const FDerived D = Derive(Make(TEXT("")));
		C.Near(D.LengthM, 40.0, 1e-9, TEXT("B33 derive: total length = sum of spans"));
		C.Check(D.PierX.Num() == 1 && D.PierX[0] == 20.0, FString::Printf(TEXT("B34 derive: pier stations at span joints (%d piers, first %.3f)"), D.PierX.Num(), D.PierX.Num() ? D.PierX[0] : 0.0));
		C.Check(D.Girders >= 3, FString::Printf(TEXT("B35 derive: girder count >= 3 for an 8.5 m deck (%d)"), D.Girders));
		C.Check(D.GirderY.Num() > 0 && D.GirderY[0] > -4.25 && D.GirderY.Last() < 4.25, FString::Printf(TEXT("B36 derive: girders inside the deck (%d girders)"), D.GirderY.Num()));
		C.Check(Derive(Make(TEXT("\"spans_m\": [24.0]"))).GirderDepthM > Derive(Make(TEXT("\"spans_m\": [12.0]"))).GirderDepthM, TEXT("B37 derive: girder depth grows with span"));
		const FDerived D1 = Derive(Make(TEXT("\"type\": \"rcc_slab\", \"spans_m\": [8.0]")));
		C.Check(D1.Girders == 0, FString::Printf(TEXT("B38 derive: rcc_slab has no girders (%d)"), D1.Girders));
		const FDerived Fit = Derive(Make(Arch + TEXT(", \"deck_top_above_bed_m\": 5.9, \"arch\": {\"shape\": \"segmental\"}")));
		C.Check(FMath::Abs(Fit.RiseM + Fit.RingM + Fit.CushionM - 5.9) < 0.005 && Fit.RiseM < 30.8 / 4.0, FString::Printf(TEXT("B39 arch without a rise: rise fitted under the deck (rise + ring + cushion = height) (rise %.4f, ring %.3f)"), Fit.RiseM, Fit.RingM));
		const FDerived High = Derive(Make(Arch + TEXT(", \"deck_top_above_bed_m\": 20.0, \"arch\": {\"shape\": \"segmental\"}")));
		C.Near(High.RiseM, 30.8 / 4.0, 1e-9, TEXT("B40 arch without a rise, high deck: SP:13 rise span / 4"));
	}

	// ---- verified against the IRC texts on disk (claude_temp/irc, 31 Oct): B41-B55
	const FString Tr = TEXT("\"type\": \"steel_truss\", \"railing\": \"steel_rail\", \"pier\": {\"type\": \"none\"}, \"truss\": {\"form\": \"lattice\"}");
	{
		const double Spans[] = { 25.0, 45.7, 100.0 };
		int32 N = 41;
		for (const double S : Spans)
		{
			const FDerived D = Derive(Make(FString::Printf(TEXT("\"spans_m\": [%s], \"deck_width_m\": 5.15, \"carriageway_m\": 4.25, \"deck_top_above_bed_m\": 10.0, "), *FString::SanitizeFloat(S)) + Tr));
			C.Check(D.DepthM >= S / 10.0 - 1e-9, FString::Printf(TEXT("B%d truss %.1f m: depth >= span / 10 (IRC:24-2010 cl.504.4) (%.3f)"), N, S, D.DepthM));
			C.Check(D.DepthM <= 3.0 * 2.0 * D.TrussHalfM + 1e-9, FString::Printf(TEXT("B%d truss %.1f m: depth <= 3 x truss spacing (IRC:24-2010 cl.504.4) (%.3f, %.3f)"), N + 1, S, D.DepthM, 2.0 * D.TrussHalfM));
			N += 2;
		}
		const FBridgeParams Narrow = Make(TEXT("\"spans_m\": [100.0], \"deck_width_m\": 3.0, \"carriageway_m\": 3.0, \"deck_top_above_bed_m\": 10.0, ") + Tr);
		C.Check(Refused(Narrow, TEXT("spacing")), FString::Printf(TEXT("B47 truss with trusses closer than span / 20 refused (IRC:24-2010 cl.504.3) (%s)"), *Errs(Narrow)));
	}
	const FString Pipe = TEXT("\"type\": \"pipe_culvert\", \"railing\": \"none\", \"pier\": {\"type\": \"none\"}, \"abutment\": {\"type\": \"none\"}");
	{
		const FBridgeParams Small = Make(TEXT("\"spans_m\": [0.8], \"deck_top_above_bed_m\": 2.0, ") + Pipe);
		C.Check(Refused(Small, TEXT("span")), FString::Printf(TEXT("B48 pipe below 900 mm refused (IRC:SP:48-2023 cl.2.10.5.2(a)) (%s)"), *Errs(Small)));
		const FBridgeParams Np4 = Make(TEXT("\"spans_m\": [1.2], \"deck_top_above_bed_m\": 1.925, ") + Pipe);
		C.Check(Validate(Np4).IsEmpty(), FString::Printf(TEXT("B49 pipe 1.2 m accepted (%s)"), *Errs(Np4)));
		const FDerived D = Derive(Np4);
		C.Check(D.PipeFall >= 1.0 / 30.0 - 1e-12, FString::Printf(TEXT("B50 pipe barrel falls >= 1 in 30 (IRC:SP:48-2023 cl.2.10.5.2(a)) (%.6f)"), D.PipeFall));
	}
	const FString ArchH = Arch + TEXT(", \"arch\": {\"shape\": \"segmental\", \"cushion_m\": 0.6}");
	{
		const FBridgeParams Hfl4 = Make(ArchH + TEXT(", \"deck_top_above_bed_m\": 5.9, \"hfl_above_bed_m\": 4.0"));
		C.Check(Refused(Hfl4, TEXT("HFL")), FString::Printf(TEXT("B51 arch crown below HFL + depth/10 + rise/3 refused (IRC:5-2015 cl.106.8.3) (%s)"), *Errs(Hfl4)));
		const FBridgeParams Hfl1 = Make(ArchH + TEXT(", \"deck_top_above_bed_m\": 5.9, \"hfl_above_bed_m\": 1.0"));
		C.Check(Validate(Hfl1).IsEmpty(), FString::Printf(TEXT("B52 arch with a low HFL accepted (IRC:5-2015 cl.106.8.3) (%s)"), *Errs(Hfl1)));
		const FDerived D = Derive(Make(ArchH + TEXT(", \"deck_width_m\": 7.9, \"carriageway_m\": 7.0, \"deck_top_above_bed_m\": 5.9")));
		bool bWarned = false;
		for (const FString& Wn : D.Warnings) bWarned |= Wn.Contains(TEXT("7.5"), ESearchCase::CaseSensitive);
		C.Check(bWarned, FString::Printf(TEXT("B53 two-lane bridge under 7.5 m between kerbs warned (IRC:5 cl.104.3.1, IRC:52 cl.6.2.4) (%s)"), *FString::Join(D.Warnings, TEXT("; "))));
		C.Check(V(TEXT("gen.crash_barrier_h_m")) == 1.10 && V(TEXT("gen.crash_barrier_w_m")) == 0.45 && V(TEXT("gen.crash_barrier_top_m")) == 0.175, TEXT("B54 crash barrier 1.10 m high, 0.45 base, 0.175 top (IRC:5-2015 Fig.2, bridges without footpath)"));
		const FDerived Cw = Derive(Make(TEXT("\"type\": \"causeway\", \"railing\": \"guard_posts\", \"pier\": {\"type\": \"none\"}, \"abutment\": {\"type\": \"none\"}, \"spans_m\": [12.0], \"deck_width_m\": 6.0, \"carriageway_m\": 5.5, \"deck_top_above_bed_m\": 1.0")));
		C.Check(Cw.CutoffUpM == 1.0 && Cw.CutoffDownM == 2.0, FString::Printf(TEXT("B55 causeway cut-off 1 m upstream, 2 m downstream (IRC:SP:48 Fig 8.15) (%.2f, %.2f)"), Cw.CutoffUpM, Cw.CutoffDownM));
	}

	// ---- the files, the table, the module count: B56-B64
	{
		FBridgeParams Kosi;
		TArray<FString> Ke;
		const bool bKosi = LoadFile(Data / TEXT("kosi_357309432.json"), Kosi, Ke);
		C.Check(bKosi && Ke.IsEmpty(), FString::Printf(TEXT("B56 the kosi example file is valid (%s)"), *FString::Join(Ke, TEXT("; "))));
		int32 Bad = 0;
		FString BadKeys;
		for (const FDim& Dm : Dims())
			if (!Tags().Contains(Dm.Tag) || !Dm.Source || !*Dm.Source) { if (++Bad <= 5) BadKeys += FString(Dm.Key) + TEXT(" "); }
		C.Check(Bad == 0 && Dims().Num() == 113, FString::Printf(TEXT("B57 every DIMS entry has a source tag and a source, 113 entries as the Python (%d entries, %d bad: %s)"), Dims().Num(), Bad, *BadKeys));
		FString SchemaText;
		TSharedPtr<FJsonObject> Schema;
		const bool bSchema = FFileHelper::LoadFileToString(SchemaText, *(Data / TEXT("bridge_params.schema.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SchemaText), Schema) && Schema.IsValid();
		C.Check(bSchema && Schema->HasField(TEXT("properties")), TEXT("B58 schema file parses"));
		struct FFit { double L, M; int32 Want0, Want1; };      // Want1 < 0: one answer only
		const FFit Fits[] = { { 2.83, 2.0, 1, 2 }, { 40.0, 2.0, 20, -1 }, { 2.0, 2.0, 1, -1 }, { 0.3, 2.0, 1, -1 }, { 5.0, 2.0, 2, 3 }, { 7.0, 2.0, 3, 4 } };
		int32 N = 59;
		for (const FFit& F : Fits)
		{
			const int32 Cnt = FitCount(F.L, F.M);
			const double Sc = F.L / (Cnt * F.M);
			C.Check((Cnt == F.Want0 || Cnt == F.Want1) && (F.L < F.M || (0.7 <= Sc && Sc <= 1.415)), FString::Printf(TEXT("B%d fit_count(%.2f, %.0f) = %d, scale %.3f within 1/sqrt2..sqrt2 (or below 1 module)"), N, F.L, F.M, Cnt, Sc));
			++N;
		}
	}

	// ---- the example files and the Kosi's fields: B65, B66
	{
		const TCHAR* Examples[] = { TEXT("test_arch_3x12"), TEXT("test_arch_sp13_9m"), TEXT("test_bailey_ds_30m"), TEXT("test_box_culvert_2x2"), TEXT("test_causeway_vented_12m"), TEXT("test_jhula_80m"),
			TEXT("test_pipe_np4_2rows"), TEXT("test_rcc_girder_3x20"), TEXT("test_truss_45p7") };
		FString Failed;
		for (const TCHAR* Ex : Examples)
		{
			FBridgeParams P;
			TArray<FString> Ee;
			if (!LoadFile(Data / TEXT("examples") / (FString(Ex) + TEXT(".json")), P, Ee) || P.Id != Ex || Derive(P).Spans != P.SpansM.Num()) Failed += FString::Printf(TEXT("%s: %s; "), Ex, *FString::Join(Ee, TEXT("; ")));
		}
		C.Check(Failed.IsEmpty(), FString::Printf(TEXT("B65 the 9 example files of Data/Bridges/examples load, validate and derive (%s)"), *Failed));
		FBridgeParams K;
		TArray<FString> Ke;
		const bool bK = LoadFile(Data / TEXT("kosi_357309432.json"), K, Ke);
		const FString* Ref = K.SourceTags.Find(TEXT("ref"));
		C.Check(bK && K.Id == TEXT("osm_357309432") && K.Type == TEXT("masonry_arch") && K.bHasStart && FMath::Abs(K.Start.X - 7473.798) < 1e-9 && K.bHasEnd && FMath::Abs(K.End.Z - 1139.373) < 1e-9
			&& K.bHasLength && K.LengthM == 39.94 && K.SpansM.Num() == 1 && K.SpansM[0] == 30.8 && K.Arch.bHasCushion && K.Arch.CushionM == 0.6 && !K.Arch.bHasRise && !K.Arch.bHasRing && K.Arch.Shape == TEXT("segmental")
			&& K.Pier.Type == TEXT("none") && K.Abutment.Type == TEXT("masonry") && K.Railing == TEXT("masonry_parapet") && K.Material == TEXT("stone") && K.Age.bHasYear && K.Age.Year == 1923 && K.Age.Weathering == 0.8
			&& Ref && *Ref == TEXT("NH109") && K.Provenance.Num() == 12 && !K.bHasHfl && K.NotNumber.IsEmpty(),
			FString::Printf(TEXT("B66 the Kosi file's fields parse: id, type, start / end, length, span, arch cushion (no rise, no ring), pier / abutment / railing, material, age, source tag ref, 12 provenance notes (%d notes, ref %s)"), K.Provenance.Num(), Ref ? **Ref : TEXT("-")));
	}

	// ---- break: text that is not JSON, a file that is not there
	{
		FBridgeParams P;
		FString Err;
		const bool bParsed = Parse(FString(TEXT("{\"schema\": \"hts_bridge/1\", \"id\": \"t\", \"type\": \"rcc_gi")), P, Err);
		C.Check(!bParsed && !Err.IsEmpty() && Err.StartsWith(TEXT("file: ")) && P.SpansM.IsEmpty(), FString::Printf(TEXT("B67 break: a truncated JSON text is refused with a reason, nothing parsed (%s)"), *Err));
		FBridgeParams Q;
		TArray<FString> Qe;
		const bool bLoaded = LoadFile(Data / TEXT("no_such_bridge_file.json"), Q, Qe);
		C.Check(!bLoaded && Qe.Num() == 1 && Qe[0].Contains(TEXT("cannot read"), ESearchCase::CaseSensitive) && Q.Type.IsEmpty(), FString::Printf(TEXT("B68 break: a file that does not exist is refused with one message, the struct untouched (%s)"), Qe.Num() ? *Qe[0] : TEXT("-")));
	}

	// ---- B69: jhula.netting (schema ea9d8e69b) read as the Python's truthiness at the GN's Netting input: absent / true / "x" / [1] -> on; false / 0 / null / "" / [] -> off
	{
		const bool bOn = Make(TEXT("\"type\": \"jhula\", \"spans_m\": [80.0], \"jhula\": {\"sag_ratio\": 0.09}")).Jhula.bNetting && Make(TEXT("\"jhula\": {\"netting\": true}")).Jhula.bNetting
			&& Make(TEXT("\"jhula\": {\"netting\": \"x\"}")).Jhula.bNetting && Make(TEXT("\"jhula\": {\"netting\": [1]}")).Jhula.bNetting && Make(TEXT("\"jhula\": {\"netting\": 2}")).Jhula.bNetting;
		const bool bOff = !Make(TEXT("\"jhula\": {\"netting\": false}")).Jhula.bNetting && !Make(TEXT("\"jhula\": {\"netting\": 0}")).Jhula.bNetting && !Make(TEXT("\"jhula\": {\"netting\": null}")).Jhula.bNetting
			&& !Make(TEXT("\"jhula\": {\"netting\": \"\"}")).Jhula.bNetting && !Make(TEXT("\"jhula\": {\"netting\": []}")).Jhula.bNetting;
		C.Check(bOn && bOff, FString::Printf(TEXT("B69 jhula.netting: absent, true, a non-empty text, a list and 2 are on; false, 0, null, an empty text and an empty list are off (on %d, off %d)"), bOn ? 1 : 0, bOff ? 1 : 0));
	}
}
