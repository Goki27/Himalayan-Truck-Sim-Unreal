// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests) after #include "HtsBridgeAssembler.h"; call BridgeAssembler(C) from Main.
// The bridge assembler (HtsBridgeAssembler.h): the 9 example files of Data/Bridges/examples and the Kosi against their golden lists (A1-A10, multiset within 1 cm / 0.5 deg /
// 0.01 scale); the types and paths no golden list covers, pinned to the Python mirror of the generators that reproduced every golden list (claude_temp/r1to1/r6/step2/_proto/
// proto_assembler.py, 31 Oct: a solid slab, a Pratt and a Warren truss, a graded deck, the GN's row cap on a 60-span arch) (A11-A16); break tests (A17-A21); MatchGolden itself (A22-A27).

void BridgeAssembler(FChecks& C)
{
	using namespace HtsBridgeParams;
	using namespace HtsBridgeAssembler;
	const FString Data = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bridges"));
	auto Load = [&](const TCHAR* Rel, FBridgeParams& P, FString& Why)
	{
		TArray<FString> Errs;
		const bool bOk = LoadFile(Data / Rel, P, Errs);
		Why = FString::Join(Errs, TEXT("; "));
		return bOk;
	};
	auto CountOf = [](const TArray<FInstance>& L, const TCHAR* Piece) { int32 Nn = 0; for (const FInstance& I : L) Nn += I.Piece == Piece ? 1 : 0; return Nn; };
	auto Finite = [](const TArray<FInstance>& L) { for (const FInstance& I : L) if (I.Loc.ContainsNaN() || I.RotDeg.ContainsNaN() || I.Scale.ContainsNaN()) return false; return true; };

	// ---- A1-A10 and A1g-A2g (the graded truss and Bailey of 31 Oct): every example + the Kosi: load, validate, derive, assemble, match the golden list as a multiset, any order
	{
		struct FEx { const TCHAR* Name; const TCHAR* File; };
		const FEx Examples[] = { { TEXT("kosi_357309432"), TEXT("kosi_357309432.json") }, { TEXT("test_arch_3x12"), TEXT("examples/test_arch_3x12.json") },
			{ TEXT("test_arch_sp13_9m"), TEXT("examples/test_arch_sp13_9m.json") }, { TEXT("test_bailey_ds_30m"), TEXT("examples/test_bailey_ds_30m.json") },
			{ TEXT("test_box_culvert_2x2"), TEXT("examples/test_box_culvert_2x2.json") }, { TEXT("test_causeway_vented_12m"), TEXT("examples/test_causeway_vented_12m.json") },
			{ TEXT("test_jhula_80m"), TEXT("examples/test_jhula_80m.json") }, { TEXT("test_pipe_np4_2rows"), TEXT("examples/test_pipe_np4_2rows.json") },
			{ TEXT("test_rcc_girder_3x20"), TEXT("examples/test_rcc_girder_3x20.json") }, { TEXT("test_truss_45p7"), TEXT("examples/test_truss_45p7.json") },
			{ TEXT("test_bailey_ds_30m_gp5"), TEXT("examples/test_bailey_ds_30m_gp5.json") }, { TEXT("test_truss_2x45p7_gm5"), TEXT("examples/test_truss_2x45p7_gm5.json") } };      // A1g / A2g: bridge-builder's graded truss and Bailey (248deb539, 31 Oct): every superstructure row on the deck frame, the truss piers on the deck-frame seat line, the skewed abutment line on the deck plane
		int32 N = 1;
		for (const FEx& Ex : Examples)
		{
			FBridgeParams P;
			FString Why, AsmErr, GoldErr, Report;
			TArray<FInstance> Got, Gold;
			const bool bLoaded = Load(Ex.File, P, Why);
			const bool bAsm = bLoaded && Assemble(P, Derive(P), Got, AsmErr);
			const bool bGold = LoadGolden(Data / TEXT("golden") / (FString(Ex.Name) + TEXT(".instances.json")), Gold, GoldErr);
			const int32 Left = (bAsm && bGold) ? MatchGolden(Got, Gold, 0.01, 0.5, 0.01, Report) : -1;
			const bool bOk = bAsm && bGold && Left == 0 && Got.Num() == Gold.Num();
			const FString Label = N <= 10 ? FString::Printf(TEXT("A%d"), N) : FString::Printf(TEXT("A%dg"), N - 10);
			C.Check(bOk, FString::Printf(TEXT("%s %s: %d unmatched of %d golden, %d made%s%s%s%s"), *Label, Ex.Name, Left, Gold.Num(), Got.Num(),
				Why.IsEmpty() ? TEXT("") : *(TEXT(" (file: ") + Why + TEXT(")")), AsmErr.IsEmpty() ? TEXT("") : *(TEXT(" (assemble: ") + AsmErr + TEXT(")")),
				GoldErr.IsEmpty() ? TEXT("") : *(TEXT(" (golden: ") + GoldErr + TEXT(")")), bOk ? TEXT("") : *(TEXT(" ") + Report)));
			++N;
		}
	}

	// ---- A11-A16: no golden list exists for these; the numbers are the Python mirror's (the same rules, verified on the 10 golden lists)
	FBridgeParams Base;
	FString BaseWhy;
	const bool bBase = Load(TEXT("examples/test_rcc_girder_3x20.json"), Base, BaseWhy);
	{
		FBridgeParams Slab = Base;      // a solid slab: no girders, bearings or cross girders; SolidSlab_D0p8 tiles (SP:13 depth 0.75 m at 8 m), the old post railing
		Slab.Type = TEXT("rcc_slab"); Slab.SpansM = { 8.0 }; Slab.DeckTopAboveBedM = 4.0; Slab.Railing = TEXT("rcc_post");
		TArray<FInstance> Out;
		FString Err;
		const bool bOk = bBase && Assemble(Slab, Derive(Slab), Out, Err);
		C.Check(bOk && Out.Num() == 248 && CountOf(Out, TEXT("SM_HTS_Br_SolidSlab_D0p8_2x2")) == 16 && CountOf(Out, TEXT("SM_HTS_Br_RccRailing_L2")) == 8 && CountOf(Out, TEXT("SM_HTS_Br_Bearing")) == 0
			&& CountOf(Out, TEXT("SM_HTS_Br_Diaphragm_D1p5")) == 0 && CountOf(Out, TEXT("SM_HTS_Br_AbutStem_W2_1m")) == 24 && Finite(Out),
			FString::Printf(TEXT("A11 rcc_slab 8 m: 248 instances (16 asphalt tiles since e4e37fb5b), 16 SolidSlab_D0p8 tiles, 8 RccRailing modules, no girders / bearings / cross girders, 24 stem modules (%d made, %s%s)"), Out.Num(), *BaseWhy, *Err));
	}
	{
		FBridgeParams Tr = Base;        // the 45.7 m truss of test_truss_45p7 as a Pratt and as a Warren: inclined end posts, 12 inner panels, the Pratt's centre verticals
		Tr.Type = TEXT("steel_truss"); Tr.SpansM = { 45.7 }; Tr.DeckWidthM = 5.15; Tr.CarriagewayM = 4.25; Tr.DeckTopAboveBedM = 8.0; Tr.Railing = TEXT("steel_rail");
		Tr.Pier.Type = TEXT("none"); Tr.Abutment.Type = TEXT("rcc_wall"); Tr.Truss.Form = TEXT("pratt");
		TArray<FInstance> Pratt, Warren;
		FString ErrP, ErrW;
		const bool bPratt = bBase && Assemble(Tr, Derive(Tr), Pratt, ErrP);
		Tr.Truss.Form = TEXT("warren");
		const bool bWarren = bBase && Assemble(Tr, Derive(Tr), Warren, ErrW);
		C.Check(bPratt && Pratt.Num() == 633 && CountOf(Pratt, TEXT("SM_HTS_Br_TrussPanel_Pratt")) == 12 && CountOf(Pratt, TEXT("SM_HTS_Br_TrussVertical")) == 2 && CountOf(Pratt, TEXT("SM_HTS_Br_TrussEnd")) == 4
			&& CountOf(Pratt, TEXT("SM_HTS_Br_TrussTopBracing")) == 6 && CountOf(Pratt, TEXT("SM_HTS_Br_TrussPortal")) == 2 && CountOf(Pratt, TEXT("SM_HTS_Br_TrussEndPost")) == 0 && Finite(Pratt),
			FString::Printf(TEXT("A12 Pratt truss 45.7 m: 633 instances (69 asphalt tiles), 12 panels, 2 centre verticals, 4 inclined end posts, 6 top bracings, 2 portals (%d made, %s)"), Pratt.Num(), *ErrP));
		C.Check(bWarren && Warren.Num() == 631 && CountOf(Warren, TEXT("SM_HTS_Br_TrussPanel_Warren")) == 12 && CountOf(Warren, TEXT("SM_HTS_Br_TrussVertical")) == 0 && CountOf(Warren, TEXT("SM_HTS_Br_TrussEnd")) == 4 && Finite(Warren),
			FString::Printf(TEXT("A13 Warren truss 45.7 m: 631 instances (69 asphalt tiles), 12 panels, no verticals, 4 inclined end posts (%d made, %s)"), Warren.Num(), *ErrW));
	}
	{
		FBridgeParams Graded = Base;    // the deck frame: a 2 % gradient turns the deck pieces up by atan(0.02) about Y; the piers stay vertical on the tilted seat line
		Graded.Gradient = 0.02;
		TArray<FInstance> Out;
		FString Err, Report;
		const bool bOk = bBase && Assemble(Graded, Derive(Graded), Out, Err);
		TArray<FInstance> Want;
		Want.Add({ TEXT("SM_HTS_Br_CrashBarrier_L2"), FVector3d(57.988403, 4.25, 1.159768), FVector3d(0.0, -1.145763, 0.0), FVector3d(1.0, 1.0, 1.0) });
		Want.Add({ TEXT("SM_HTS_Br_CrashBarrier_L2"), FVector3d(59.988004, -4.25, 1.199760), FVector3d(0.0, 1.145763, 180.0), FVector3d(1.0, 1.0, 1.0) });
		Want.Add({ TEXT("SM_HTS_Br_Bearing"), FVector3d(59.624196, 2.225, -0.613877), FVector3d(0.0, -1.145763, 0.0), FVector3d(1.0, 1.0, 1.0) });
		Want.Add({ TEXT("SM_HTS_Br_PierCap_L6"), FVector3d(20.034114, 0.0, -1.505699), FVector3d(0.0, 0.0, 0.0), FVector3d(1.0, 1.008333, 1.0) });
		const int32 Left = bOk ? MatchGolden(Out, Want, 0.001, 0.01, 0.001, Report) : -1;
		C.Check(bOk && Out.Num() == 966 && Left == 0 && Finite(Out), FString::Printf(TEXT("A14 2 %% gradient: 966 instances (120 asphalt tiles); the last barriers, a bearing and the first pier cap where the Python mirror puts them (1 mm) (%d made, %d unpaired of 4%s%s)"),
			Out.Num(), Left, *Err, Left == 0 ? TEXT("") : *(TEXT("; ") + Report)));
	}
	{
		FBridgeParams Big = Base;       // 60 spans (the validator's limit): 7200 instances, every row under the GN's 4000-point cap
		Big.SpansM.Init(20.0, 60);
		TArray<FInstance> Out;
		FString Err;
		const bool bOk = bBase && Assemble(Big, Derive(Big), Out, Err);
		C.Check(bOk && Out.Num() == 9600 && CountOf(Out, TEXT("SM_HTS_Br_PierCap_L6")) == 59 && CountOf(Out, TEXT("SM_HTS_Br_Girder_D1p6_L2")) == 1800 && Finite(Out),
			FString::Printf(TEXT("A15 60 x 20 m rcc_girder: 9600 instances (2,400 asphalt tiles), 59 pier caps, 1800 girder modules (%d made, %s)"), Out.Num(), *Err));
		FBridgeParams BigArch = Base;   // 60 x 12 m arch: 60 x 31 x 3 = 5580 voussoirs wanted, 4000 placed: the GN's row cap, kept so the lists stay equal (BRIDGE_KIT.md section 6: 'the GN counts are clamped')
		BigArch.Type = TEXT("masonry_arch"); BigArch.SpansM.Init(12.0, 60); BigArch.Pier.Type = TEXT("cutwater_masonry"); BigArch.Abutment.Type = TEXT("masonry"); BigArch.Railing = TEXT("masonry_parapet");
		TArray<FInstance> ArchOut;
		FString ArchErr;
		const bool bArch = bBase && Assemble(BigArch, Derive(BigArch), ArchOut, ArchErr);
		C.Check(bArch && ArchOut.Num() == 24065 && CountOf(ArchOut, TEXT("SM_HTS_Br_Voussoir_D0p9_W2")) == 4000 && CountOf(ArchOut, TEXT("SM_HTS_Br_ArchPier_1m")) == 295 && CountOf(ArchOut, TEXT("SM_HTS_Br_DeckWear_2x2")) == 1736 && Finite(ArchOut),
			FString::Printf(TEXT("A16 60 x 12 m arch: 24065 instances (the mirror with the asphalt tiles of be456a062), the voussoir row capped at the GN's 4000 points, 295 pier modules, 1736 tiles (%d made, %s)"), ArchOut.Num(), *ArchErr));
	}

	// ---- A17-A21: break tests
	{
		FBridgeParams Bad = Base;
		Bad.Type = TEXT("rope_of_spaghetti");
		TArray<FInstance> Out;
		Out.Add(FInstance());
		FString Err;
		const bool bRefused = !Assemble(Bad, Derive(Bad), Out, Err);
		C.Check(bRefused && Err.Contains(TEXT("type"), ESearchCase::CaseSensitive) && Out.IsEmpty(), FString::Printf(TEXT("A17 break: an invalid type is refused with the validator's message, the output emptied (%s)"), *Err));
		FBridgeParams NoSpans = Base;
		NoSpans.SpansM.Reset();
		const bool bNoSpans = !Assemble(NoSpans, Derive(NoSpans), Out, Err);
		C.Check(bNoSpans && Err.Contains(TEXT("span"), ESearchCase::CaseSensitive) && Out.IsEmpty(), FString::Printf(TEXT("A18 break: a file without spans is refused, nothing placed (%s)"), *Err));
		const bool bWrongDerived = bBase && !Assemble(Base, FDerived(), Out, Err);
		C.Check(bWrongDerived && Err.Contains(TEXT("Derive"), ESearchCase::CaseSensitive) && Out.IsEmpty(), FString::Printf(TEXT("A19 break: derived values of another file are refused (%s)"), *Err));
		TArray<FInstance> Gold;
		Gold.Add(FInstance());
		const bool bMissing = !LoadGolden(Data / TEXT("golden/no_such_bridge.instances.json"), Gold, Err);
		C.Check(bMissing && Err.Contains(TEXT("cannot read"), ESearchCase::CaseSensitive) && Gold.IsEmpty(), FString::Printf(TEXT("A20 break: a golden list that is not there is refused with one message, the output emptied (%s)"), *Err));
		const bool bNotList = !LoadGolden(Data / TEXT("bridge_params.schema.json"), Gold, Err);
		C.Check(bNotList && Err.Contains(TEXT("instances"), ESearchCase::CaseSensitive) && Gold.IsEmpty(), FString::Printf(TEXT("A21 break: a JSON file without an instance list is refused by name (%s)"), *Err));
	}

	// ---- A22-A27: MatchGolden itself on the girder example's 936 instances (816 + 120 wearing-coat tiles since e4e37fb5b)
	{
		TArray<FInstance> Got;
		FString Err, Report;
		const bool bOk = bBase && Assemble(Base, Derive(Base), Got, Err);
		C.Check(bOk && MatchGolden(Got, Got, 0.01, 0.5, 0.01, Report) == 0 && Report.StartsWith(TEXT("0 of 936 golden unmatched, 0 of 936 made unpaired")), FString::Printf(TEXT("A22 MatchGolden: a list against itself pairs completely (%s)"), *Report));
		TArray<FInstance> Moved = Got;
		if (Moved.Num()) Moved[0].Loc.X += 0.05;
		const int32 LeftMoved = bOk ? MatchGolden(Got, Moved, 0.01, 0.5, 0.01, Report) : -1;
		C.Check(LeftMoved == 1 && Moved.Num() && Report.Contains(Moved[0].Piece, ESearchCase::CaseSensitive) && Report.Contains(TEXT("golden only"), ESearchCase::CaseSensitive) && Report.Contains(TEXT("made only"), ESearchCase::CaseSensitive),
			FString::Printf(TEXT("A23 MatchGolden: one instance moved 5 cm leaves 1 unmatched and the report names it on both sides (%d, %s)"), LeftMoved, *Report));
		TArray<FInstance> Nudged = Got;
		if (Nudged.Num()) Nudged[0].Loc.X += 0.005;
		C.Check(bOk && MatchGolden(Got, Nudged, 0.01, 0.5, 0.01, Report) == 0, FString::Printf(TEXT("A24 MatchGolden: a 5 mm move is inside the 1 cm tolerance (%s)"), *Report));
		TArray<FInstance> Wrapped = Got;      // every 180 written as -180 (as Blender writes the turned pieces), one rotation really changed by 1 deg
		int32 Flipped = 0;
		for (FInstance& I : Wrapped) if (FMath::Abs(I.RotDeg.Z - 180.0) < 1e-9) { I.RotDeg.Z = -180.0; ++Flipped; }
		C.Check(bOk && Flipped > 0 && MatchGolden(Got, Wrapped, 0.01, 0.5, 0.01, Report) == 0, FString::Printf(TEXT("A25 MatchGolden: 180 and -180 are the same rotation (%d written as -180, %s)"), Flipped, *Report));
		if (Wrapped.Num()) Wrapped[0].RotDeg.Z += 1.0;
		C.Check(bOk && MatchGolden(Got, Wrapped, 0.01, 0.5, 0.01, Report) == 1, FString::Printf(TEXT("A26 MatchGolden: a rotation 1 deg off is 1 unmatched at 0.5 deg (%s)"), *Report));
		TArray<FInstance> Reversed;
		for (int32 K = Got.Num() - 1; K >= 0; --K) Reversed.Add(Got[K]);
		if (Reversed.Num()) Reversed[0].Piece += TEXT("_Old");
		const int32 LeftRenamed = bOk ? MatchGolden(Got, Reversed, 0.01, 0.5, 0.01, Report) : -1;
		C.Check(LeftRenamed == 1 && Report.Contains(TEXT("_Old"), ESearchCase::CaseSensitive), FString::Printf(TEXT("A27 MatchGolden: order free; a piece of the other finish is 1 unmatched (%d, %s)"), LeftRenamed, *Report));
	}

	// ---- A28: jhula.netting false (schema ea9d8e69b): the GN's Netting input 0 -> no mesh panels, everything else as the golden list (482 - 136 = 346)
	{
		FBridgeParams J;
		FString Why, Err;
		const bool bJ = Load(TEXT("examples/test_jhula_80m.json"), J, Why);
		J.Jhula.bNetting = false;
		TArray<FInstance> Out;
		const bool bOk = bJ && Assemble(J, Derive(J), Out, Err);
		C.Check(bOk && Out.Num() == 346 && CountOf(Out, TEXT("SM_HTS_Br_JhulaMesh_1p2")) == 0 && CountOf(Out, TEXT("SM_HTS_Br_JhulaMesh_1p2_Old")) == 0 && CountOf(Out, TEXT("SM_HTS_Br_WalkDeck_Steel_1p2_Old")) == 68,
			FString::Printf(TEXT("A28 jhula netting off: 346 instances, no mesh panel, the 68 deck plates kept (%d made, %d mesh, %s%s)"), Out.Num(), CountOf(Out, TEXT("SM_HTS_Br_JhulaMesh_1p2_Old")) + CountOf(Out, TEXT("SM_HTS_Br_JhulaMesh_1p2")), *Why, *Err));
	}
}
