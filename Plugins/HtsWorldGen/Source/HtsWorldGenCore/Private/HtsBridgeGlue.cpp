#include "HtsBridgeGlue.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	using namespace HtsBridgeGlue;

	// ---------------------------------------------------------------------------------------------------------------------------------------------- 3 x 3 rotations
	/** Row major (M[row][col]); the columns are the images of the axes. Blender's XYZ Euler is R = Rz Ry Rx (X applied first), as HtsBridgeAssembler reads it. */
	struct FBgMat { double M[3][3]; };
	FBgMat BgRotX(double A) { const double C = FMath::Cos(A), S = FMath::Sin(A); return { { { 1.0, 0.0, 0.0 }, { 0.0, C, -S }, { 0.0, S, C } } }; }
	FBgMat BgRotY(double A) { const double C = FMath::Cos(A), S = FMath::Sin(A); return { { { C, 0.0, S }, { 0.0, 1.0, 0.0 }, { -S, 0.0, C } } }; }
	FBgMat BgRotZ(double A) { const double C = FMath::Cos(A), S = FMath::Sin(A); return { { { C, -S, 0.0 }, { S, C, 0.0 }, { 0.0, 0.0, 1.0 } } }; }
	FBgMat BgMul(const FBgMat& A, const FBgMat& B)
	{
		FBgMat R{};
		for (int32 I = 0; I < 3; ++I) for (int32 J = 0; J < 3; ++J) R.M[I][J] = A.M[I][0] * B.M[0][J] + A.M[I][1] * B.M[1][J] + A.M[I][2] * B.M[2][J];
		return R;
	}
	FBgMat BgEuler(const FVector3d& RotDeg)
	{
		return BgMul(BgRotZ(FMath::DegreesToRadians(RotDeg.Z)), BgMul(BgRotY(FMath::DegreesToRadians(RotDeg.Y)), BgRotX(FMath::DegreesToRadians(RotDeg.X))));
	}
	FVector3d BgCol(const FBgMat& A, int32 K) { return FVector3d(A.M[0][K], A.M[1][K], A.M[2][K]); }

	// ---------------------------------------------------------------------------------------------------------------------------------------------- JSON text
	/** A JSON string (the escaper of HtsCorridor.cpp's CorJson). */
	FString BgJson(const FString& S)
	{
		FString O = TEXT("\"");
		for (TCHAR C : S) { if (C == TEXT('"')) O += TEXT("\\\""); else if (C == TEXT('\\')) O += TEXT("\\\\"); else if (C < 0x20) O += FString::Printf(TEXT("\\u%04x"), int32(C)); else O += C; }
		return O + TEXT("\"");
	}
	FString BgNum(double V, int32 Decimals = 3) { return FMath::IsFinite(V) ? FString::Printf(TEXT("%.*f"), Decimals, V) : FString(TEXT("null")); }
	FString BgVec3(const FVector3d& V, int32 Decimals = 3) { return FString::Printf(TEXT("[%s,%s,%s]"), *BgNum(V.X, Decimals), *BgNum(V.Y, Decimals), *BgNum(V.Z, Decimals)); }
	FString BgBool(bool B) { return B ? TEXT("true") : TEXT("false"); }
	FString BgStrList(const TArray<FString>& L)
	{
		FString O = TEXT("[");
		for (int32 i = 0; i < L.Num(); ++i) O += (i ? TEXT(",") : TEXT("")) + BgJson(L[i]);
		return O + TEXT("]");
	}
	FString BgNumList(const TArray<double>& L, int32 Decimals = 3)
	{
		FString O = TEXT("[");
		for (int32 i = 0; i < L.Num(); ++i) O += (i ? TEXT(",") : TEXT("")) + BgNum(L[i], Decimals);
		return O + TEXT("]");
	}
	FString BgStrMap(const TMap<FString, FString>& M)
	{
		FString O = TEXT("{");
		int32 i = 0;
		for (const TPair<FString, FString>& KV : M) O += (i++ ? TEXT(",") : TEXT("")) + BgJson(KV.Key) + TEXT(":") + BgJson(KV.Value);
		return O + TEXT("}");
	}

	/** The parameter set as the hts_bridge/1 object (the schema's shape: HtsBridgeParams::Parse reads it back). Optional numbers only when the set holds them. */
	FString BgParamsJson(const HtsBridgeParams::FBridgeParams& P)
	{
		const FString& T = P.Type;
		FString O = FString::Printf(TEXT("{\"schema\":%s,\"id\":%s,\"name\":%s,\"source\":{\"tags\":%s},\"type\":%s"), *BgJson(P.Schema), *BgJson(P.Id), *BgJson(P.Name), *BgStrMap(P.SourceTags), *BgJson(T));
		if (P.bHasStart) O += TEXT(",\"start\":") + BgVec3(P.Start);
		if (P.bHasEnd) O += TEXT(",\"end\":") + BgVec3(P.End);
		if (P.bHasLength) O += TEXT(",\"length_m\":") + BgNum(P.LengthM);
		O += TEXT(",\"spans_m\":") + BgNumList(P.SpansM);
		O += FString::Printf(TEXT(",\"carriageway_m\":%s,\"deck_width_m\":%s"), *BgNum(P.CarriagewayM), *BgNum(P.DeckWidthM));
		if (P.bHasKerb) O += TEXT(",\"kerb_m\":") + BgNum(P.KerbM);
		if (P.bHasFootpath) O += TEXT(",\"footpath_m\":") + BgNum(P.FootpathM);
		O += TEXT(",\"deck_top_above_bed_m\":") + BgNum(P.DeckTopAboveBedM);
		if (P.bHasBedZ) O += TEXT(",\"bed_z\":") + BgNum(P.BedZ);
		if (P.bHasHfl) O += TEXT(",\"hfl_above_bed_m\":") + BgNum(P.HflAboveBedM);
		O += FString::Printf(TEXT(",\"skew_deg\":%s,\"gradient\":%s"), *BgNum(P.SkewDeg), *BgNum(P.Gradient, 4));
		O += TEXT(",\"pier\":{\"type\":") + BgJson(P.Pier.Type) + (P.Pier.bHasThickness ? TEXT(",\"thickness_m\":") + BgNum(P.Pier.ThicknessM) : FString()) + TEXT("}");
		O += TEXT(",\"abutment\":{\"type\":") + BgJson(P.Abutment.Type) + TEXT("},\"railing\":") + BgJson(P.Railing);
		if (T == TEXT("masonry_arch"))
		{
			FString A;
			if (P.Arch.bHasRise) A += TEXT("\"rise_m\":") + BgNum(P.Arch.RiseM);
			if (P.Arch.bHasRing) A += (A.IsEmpty() ? TEXT("") : TEXT(",")) + FString(TEXT("\"ring_depth_m\":")) + BgNum(P.Arch.RingDepthM);
			if (P.Arch.bHasCushion) A += (A.IsEmpty() ? TEXT("") : TEXT(",")) + FString(TEXT("\"cushion_m\":")) + BgNum(P.Arch.CushionM);
			if (!P.Arch.Shape.IsEmpty()) A += (A.IsEmpty() ? TEXT("") : TEXT(",")) + FString(TEXT("\"shape\":")) + BgJson(P.Arch.Shape);
			O += TEXT(",\"arch\":{") + A + TEXT("}");
		}
		if (T == TEXT("steel_truss") || T == TEXT("bailey"))
		{
			FString A = TEXT("\"form\":") + BgJson(P.Truss.Form);
			if (P.Truss.bHasPanel) A += TEXT(",\"panel_m\":") + BgNum(P.Truss.PanelM);
			if (P.Truss.bHasDepth) A += TEXT(",\"depth_m\":") + BgNum(P.Truss.DepthM);
			O += TEXT(",\"truss\":{") + A + TEXT("}");
		}
		if (T == TEXT("jhula"))
		{
			FString A = TEXT("\"netting\":") + BgBool(P.Jhula.bNetting);
			if (P.Jhula.bHasSag) A += TEXT(",\"sag_ratio\":") + BgNum(P.Jhula.SagRatio, 4);
			if (P.Jhula.bHasTower) A += TEXT(",\"tower_h_m\":") + BgNum(P.Jhula.TowerHM);
			if (P.Jhula.bHasWalkway) A += TEXT(",\"walkway_m\":") + BgNum(P.Jhula.WalkwayM);
			O += TEXT(",\"jhula\":{") + A + TEXT("}");
		}
		if (T == TEXT("causeway") || T == TEXT("box_culvert") || T == TEXT("pipe_culvert"))
		{
			FString A = TEXT("\"downstream_side\":") + BgJson(P.Culvert.DownstreamSide);
			if (P.Culvert.bHasBarrel) A += TEXT(",\"barrel_len_m\":") + BgNum(P.Culvert.BarrelLenM);
			if (P.Culvert.bHasCellH) A += TEXT(",\"cell_h_m\":") + BgNum(P.Culvert.CellHM);
			O += TEXT(",\"culvert\":{") + A + TEXT("}");
		}
		if (!P.Material.IsEmpty()) O += TEXT(",\"material\":") + BgJson(P.Material);
		O += FString::Printf(TEXT(",\"age\":{%s\"weathering\":%s}"), P.Age.bHasYear ? *FString::Printf(TEXT("\"year\":%d,"), P.Age.Year) : TEXT(""), *BgNum(P.Age.Weathering));
		O += TEXT(",\"provenance\":") + BgStrMap(P.Provenance) + TEXT("}");
		return O;
	}

	/** The derived values the level step and a reader may want (the counts; the rest is Derive's business). */
	FString BgDerivedJson(const HtsBridgeParams::FDerived& D)
	{
		return FString::Printf(TEXT("{\"length_m\":%s,\"spans\":%d,\"span_max_m\":%s,\"pier_x\":%s,\"girders\":%d,\"girder_depth_m\":%s,\"cross_girder_lines\":%d,\"slab_depth_m\":%s,\"panels\":%d,\"truss_depth_m\":%s,\"rise_m\":%s,\"radius_m\":%s,\"voussoirs\":%d,\"bays\":%d,\"cell_w_m\":%s,\"cell_wall_m\":%s,\"barrel_m\":%s}"),
			*BgNum(D.LengthM), D.Spans, *BgNum(D.SpanMax), *BgNumList(D.PierX), D.Girders, *BgNum(D.GirderDepthM), D.CrossGirderLines, *BgNum(D.SlabDepthM), D.Panels, *BgNum(D.DepthM), *BgNum(D.RiseM), *BgNum(D.RadiusM), D.Voussoirs, D.Bays, *BgNum(D.CellWM), *BgNum(D.CellWallM), *BgNum(D.BarrelM));
	}

	FString BgRecordJson(const FBridgeRecord& B)
	{
		FString Course = TEXT("null");
		if (B.Course != INDEX_NONE)
			Course = FString::Printf(TEXT("{\"index\":%d,\"way\":%lld,\"kind\":%s,\"name\":%s,\"width_m\":%s,\"water_z\":%s,\"clearance_m\":%s,\"at\":%s,\"crossings\":%d}"),
				B.Course, B.CourseWay, *BgJson(B.CourseKind), *BgJson(B.CourseName), *BgNum(B.CourseWidthM), *BgNum(B.WaterZ), *BgNum(B.ClearM), *BgVec3(B.At), B.Crossings);
		FString O = FString::Printf(TEXT("{\"way\":%lld,\"road\":%d,\"highway\":%s,\"type\":%s,\"source\":%s,\"register_file\":%s,\"imagery_check\":%s,\"course\":%s"),
			B.Way, B.Road, *BgJson(B.Highway), *BgJson(B.Type), *BgJson(B.Source), *BgJson(B.RegisterFile), *BgBool(B.bImageryCheck), *Course);
		O += FString::Printf(TEXT(",\"start\":%s,\"end\":%s,\"length_m\":%s,\"dir\":[%s,%s],\"origin\":%s,\"gradient\":%s,\"skew_deg\":%s,\"skew_measured_deg\":%s,\"bed_z\":%s,\"deck_above_bed_raw_m\":%s,\"plan_bend_m\":%s"),
			*BgVec3(B.Start), *BgVec3(B.End), *BgNum(B.LengthM), *BgNum(B.Dir.X, 6), *BgNum(B.Dir.Y, 6), *BgVec3(B.Origin), *BgNum(B.Gradient, 4), *BgNum(B.SkewDeg), *BgNum(B.SkewMeasuredDeg), *BgNum(B.BedZ), *BgNum(B.DeckAboveBedRawM), *BgNum(B.PlanBendM));
		O += TEXT(",\"params\":") + BgParamsJson(B.Params);
		O += FString::Printf(TEXT(",\"errors\":%s,\"notes\":%s,\"warnings\":%s,\"derived\":%s,\"built\":%s,\"instances\":%d,\"origin_game\":%s,\"yaw_game_deg\":%s}"),
			*BgStrList(B.Errors), *BgStrList(B.Notes), *BgStrList(B.Warnings), *BgDerivedJson(B.Derived), *BgBool(B.bBuilt), B.Instances.Num(), *BgVec3(B.OriginGame), *BgNum(B.YawGameDeg));
		return O;
	}

	bool BgSave(const FString& Text, const FString& File, FString& OutError)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
		return true;
	}

	// ---------------------------------------------------------------------------------------------------------------------------------------------- geometry helpers
	/** The segment of a polyline nearest a point in plan (INDEX_NONE for fewer than 2 points). */
	int32 BgNearestSegment(const TArray<FVector3d>& Pts, const FVector2d& P)
	{
		int32 Best = INDEX_NONE;
		double BestD = TNumericLimits<double>::Max();
		for (int32 b = 0; b + 1 < Pts.Num(); ++b)
		{
			const FVector2d A(Pts[b]), Bq(Pts[b + 1]);
			const FVector2d AB = Bq - A;
			const double L2 = AB.SizeSquared();
			const double T = L2 > 1e-18 ? FMath::Clamp(FVector2d::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
			const double D = (P - (A + AB * T)).SizeSquared();
			if (D < BestD) { BestD = D; Best = b; }
		}
		return Best;
	}

	/** The course width at the crossing: the nearer end of its nearest segment. */
	double BgWidthAt(const HtsCorridorWater::FRiver& Rv, int32 Seg, const FVector2d& P)
	{
		if (Seg == INDEX_NONE || !Rv.Width.IsValidIndex(Seg + 1)) return Rv.Width.IsValidIndex(0) ? Rv.Width[0] : 0.0;
		const double Da = (FVector2d(Rv.Pts[Seg]) - P).SizeSquared(), Db = (FVector2d(Rv.Pts[Seg + 1]) - P).SizeSquared();
		return Rv.Width[Da <= Db ? Seg : Seg + 1];
	}

	/** The crossing a deck is built for: the widest course, ties the one nearest the deck's middle. Idx = the indices into Bridges of this road's crossings. */
	int32 BgPickCrossing(const TArray<HtsCorridorWater::FCrossing>& Bridges, const TArray<int32>& Idx, const HtsCorridorWater::FResult* Water, const FVector3d& Start, const FVector2d& Dir, double LengthM)
	{
		int32 Best = INDEX_NONE;
		double BestW = -1.0, BestMid = TNumericLimits<double>::Max();
		for (const int32 k : Idx)
		{
			const HtsCorridorWater::FCrossing& X = Bridges[k];
			double W = 0.0;
			if (Water && Water->Rivers.IsValidIndex(X.Course))
			{
				const HtsCorridorWater::FRiver& Rv = Water->Rivers[X.Course];
				W = BgWidthAt(Rv, BgNearestSegment(Rv.Pts, FVector2d(X.At)), FVector2d(X.At));
			}
			const double S = (X.At.X - Start.X) * Dir.X + (X.At.Y - Start.Y) * Dir.Y;
			const double Mid = FMath::Abs(S - 0.5 * LengthM);
			if (W > BestW + 1e-9 || (FMath::Abs(W - BestW) <= 1e-9 && Mid < BestMid)) { Best = k; BestW = W; BestMid = Mid; }
		}
		return Best;
	}

	/** The year of an OSM start_date ("1962", "1962-05", "1962-05-01"): its leading four digits inside 1800..2100, else 0. */
	int32 BgYearOf(const FString& StartDate)
	{
		const FString S = StartDate.TrimStartAndEnd();
		if (S.Len() < 4) return 0;
		for (int32 i = 0; i < 4; ++i) if (!FChar::IsDigit(S[i])) return 0;
		const int32 Y = FCString::Atoi(*S.Left(4));
		return (Y >= 1800 && Y <= 2100) ? Y : 0;
	}

	/** Weathering by age: design values (the examples: 1923 -> 0.8, 1962 -> 0.6, 2005-2018 -> 0.3; the kit's _Old finish starts above 0.5). */
	double BgWeatheringOf(int32 Year) { return Year < 1980 ? 0.8 : (Year < 2010 ? 0.5 : 0.3); }

	/** NH / SH: trunk, primary, secondary (and their links): concrete crash barriers on every new bridge without footpaths (IRC:SP:73-2018 cl.7.17); the rest gets RCC posts. */
	bool BgIsNhSh(const FString& Highway) { return Highway.StartsWith(TEXT("trunk")) || Highway.StartsWith(TEXT("primary")) || Highway.StartsWith(TEXT("secondary")); }

	// ---------------------------------------------------------------------------------------------------------------------------------------------- the parameter sets
	/** The parameters of a bridge the register has nothing on: the tags, then the type table. Fills B.Params, B.Source, B.BedZ. */
	void BgTableParams(FBridgeRecord& B, const HtsCorridor::FRoad& R, const FVector2d& FlowDir)
	{
		using namespace HtsBridgeParams;
		FBridgeParams& P = B.Params;
		P = FBridgeParams();
		P.Schema = SchemaId;
		P.Id = FString::Printf(TEXT("osm_%lld"), B.Way);
		const FString* Name = nullptr;
		const FString* Structure = nullptr;
		const FString* StartDate = nullptr;
		if (R.Source)
		{
			P.SourceTags = R.Source->Tags.ToMap();
			Name = R.Source->Tags.Find(TEXT("name"));
			if (!Name) Name = R.Source->Tags.Find(TEXT("bridge:name"));
			Structure = R.Source->Tags.Find(TEXT("bridge:structure"));
			StartDate = R.Source->Tags.Find(TEXT("start_date"));
		}
		if (Name) P.Name = *Name;
		const double W = R.Width.FinalM;
		P.CarriagewayM = W;
		P.KerbM = V(TEXT("gen.crash_barrier_w_m")); P.bHasKerb = true;
		P.DeckWidthM = W + 2.0 * P.KerbM;
		P.Start = B.Start; P.End = B.End; P.bHasStart = P.bHasEnd = true;
		P.SkewDeg = B.SkewDeg; P.Gradient = B.Gradient;
		const bool bCourse = B.Course != INDEX_NONE;
		const FString Over = bCourse ? FString::Printf(TEXT("over a %s"), *B.CourseKind) : FString(TEXT("over no mapped course"));
		// the type: a bridge:structure tag the kit can map, else the table
		FString Type;
		TArray<double> Spans;
		bool bTagged = false;
		if (Structure && *Structure == TEXT("arch"))
		{
			const double Clear = B.LengthM - 2.0 * 3.0;      // the kit's default abutment length (Derive: absent length = clear + 2 x 3 m)
			if (Clear >= 2.0 && Clear <= V(TEXT("arch.span_max_m")))
			{
				Type = TEXT("masonry_arch"); Spans.Add(Clear); P.LengthM = B.LengthM; P.bHasLength = true; bTagged = true;
				B.Source = FString::Printf(TEXT("tags: bridge:structure=arch: one %.1f m masonry arch between 3 m abutments over the %.1f m deck %s (rise fitted under the deck, SP:13 rules)"), Clear, B.LengthM, *Over);
			}
			else B.Notes.Add(FString::Printf(TEXT("bridge:structure=arch, but a %.1f m deck leaves no arch the kit builds (2-%.0f m clear): the table used"), B.LengthM, V(TEXT("arch.span_max_m"))));
		}
		else if (Structure && *Structure == TEXT("truss"))
		{
			double Lo = 0.0, Hi = 0.0;
			SpanRange(TEXT("steel_truss"), Lo, Hi);
			if (B.LengthM >= Lo && B.LengthM <= Hi)
			{
				Type = TEXT("steel_truss"); Spans.Add(B.LengthM); bTagged = true;
				B.Source = FString::Printf(TEXT("tags: bridge:structure=truss: one %.1f m steel truss %s (form pratt: design)"), B.LengthM, *Over);
			}
			else B.Notes.Add(FString::Printf(TEXT("bridge:structure=truss, but a %.1f m deck is outside the kit's truss range %.0f-%.0f m: the table used"), B.LengthM, Lo, Hi));
		}
		else if (Structure && !Structure->IsEmpty() && *Structure != TEXT("beam")) B.Notes.Add(FString::Printf(TEXT("bridge:structure=%s is not one the kit maps (arch, truss, beam): the table used"), **Structure));
		if (!bTagged)
		{
			TypeOf(B.LengthM, B.CourseKind, bCourse, Type, Spans);
			B.Source = FString::Printf(TEXT("table: %.1f m deck %s: %s, %d span%s of %.2f m (design: IRC:SP:13 / IRC:5 practice; the register not read for this way)"), B.LengthM, *Over, *Type, Spans.Num(), Spans.Num() == 1 ? TEXT("") : TEXT("s"), Spans.Num() ? Spans[0] : 0.0);
		}
		P.Type = Type; P.SpansM = Spans;
		// the kit's defaults per type (the examples of Data/Bridges/examples)
		const bool bNhSh = BgIsNhSh(R.Highway);
		const TCHAR* RoadRailing = bNhSh ? TEXT("crash_barrier_rcc") : TEXT("rcc_post");
		if (Type == TEXT("rcc_girder")) { P.Pier.Type = Spans.Num() > 1 ? TEXT("wall") : TEXT("none"); P.Abutment.Type = TEXT("rcc_wall"); P.Railing = RoadRailing; P.Material = TEXT("concrete"); }
		else if (Type == TEXT("rcc_slab")) { P.Pier.Type = TEXT("none"); P.Abutment.Type = TEXT("rcc_wall"); P.Railing = RoadRailing; P.Material = TEXT("concrete"); }
		else if (Type == TEXT("steel_truss")) { P.Pier.Type = TEXT("none"); P.Abutment.Type = TEXT("rcc_wall"); P.Railing = TEXT("steel_rail"); P.Truss.Form = TEXT("pratt"); P.Material = TEXT("steel"); }
		else if (Type == TEXT("masonry_arch")) { P.Pier.Type = TEXT("none"); P.Abutment.Type = TEXT("masonry"); P.Railing = TEXT("masonry_parapet"); P.Arch.Shape = TEXT("segmental"); P.Arch.CushionM = 0.6; P.Arch.bHasCushion = true; P.Material = TEXT("stone"); }
		else
		{
			P.Pier.Type = TEXT("none"); P.Abutment.Type = TEXT("none"); P.Railing = TEXT("masonry_parapet"); P.Material = TEXT("concrete");
			const FVector2d Left(-B.Dir.Y, B.Dir.X);
			P.Culvert.DownstreamSide = (FVector2d::DotProduct(FlowDir, Left) >= 0.0) ? TEXT("left") : TEXT("right");
		}
		// age
		const int32 Year = StartDate ? BgYearOf(*StartDate) : 0;
		P.Age.Year = Year ? Year : DesignYear; P.Age.bHasYear = true;
		P.Age.Weathering = Year ? BgWeatheringOf(Year) : DesignWeathering;
		// the height: start z - bed, never under the type's minimum; a box culvert's cell squeezed under a low deck
		const FString BedFrom = bCourse ? FString::Printf(TEXT("the water surface %.2f m under the deck less the %s depth %.1f m (design value)"), B.ClearM, B.CourseKind == TEXT("river") ? TEXT("river") : TEXT("stream"), B.CourseKind == TEXT("river") ? RiverDepthM : StreamDepthM)
			: FString(TEXT("the lowest DEM post under the deck (no mapped course)"));
		double H = B.DeckAboveBedRawM;
		if (Type == TEXT("box_culvert") && Spans.Num())
		{
			const double Wall = BoxWall(Spans[0]);
			const double Cell = FMath::Clamp(H - 2.0 * Wall, BoxCellMinHM, BoxCellHM);
			P.Culvert.CellHM = Cell; P.Culvert.bHasCellH = true;
			if (Cell < BoxCellHM - 1e-9) B.Notes.Add(FString::Printf(TEXT("box cell %.2f m high instead of %.1f m: squeezed under a deck %.2f m above the bed (design)"), Cell, BoxCellHM, H));
		}
		P.DeckTopAboveBedM = H;
		const double Min = MinHeight(P);
		if (!FMath::IsFinite(H) || H < Min - 1e-9)
		{
			B.Notes.Add(FString::Printf(TEXT("deck %.2f m above the bed (%s) is under the %s minimum %.2f m (structure depth + clearance): raised to it, the bed lowered"), H, *BedFrom, *Type, Min));
			H = Min;
		}
		P.DeckTopAboveBedM = H;
		P.BedZ = B.Start.Z - H; P.bHasBedZ = true;
		B.BedZ = P.BedZ;
		// provenance
		P.Provenance.Add(TEXT("type"), B.Source);
		P.Provenance.Add(TEXT("spans_m"), bTagged ? TEXT("tags: the deck length (osm) by the tagged structure") : TEXT("osm: the deck length split into equal spans of at most 20 m (design: the type table)"));
		P.Provenance.Add(TEXT("carriageway_m"), FString::Printf(TEXT("corridor: width record %s, confidence %s, %.2f m"), HtsRoadWidth::MethodName(R.Width.Method), HtsRoadWidth::ConfidenceName(R.Width.Confidence), W));
		P.Provenance.Add(TEXT("deck_width_m"), TEXT("code: carriageway + 2 x 0.45 m (IRC:5-2015 Fig.2 crash barrier base = SP:13 cl.13.5.1 parapet top width); design: no footpath"));
		P.Provenance.Add(TEXT("deck_top_above_bed_m"), FString::Printf(TEXT("corridor: deck start z minus %s%s"), *BedFrom, H > B.DeckAboveBedRawM + 1e-9 ? TEXT("; raised to the type's minimum (structure depth + clearance)") : TEXT("")));
		P.Provenance.Add(TEXT("skew_deg"), bCourse ? TEXT("corridor: the course direction at the crossing (the nearest segment of the course polyline)") : TEXT("design: 0 (no course)"));
		P.Provenance.Add(TEXT("gradient"), TEXT("corridor: the deck ends (GL1 capped decks at 5 %)"));
		P.Provenance.Add(TEXT("railing"), Type == TEXT("steel_truss") ? TEXT("design: the kit's truss railing") : Type == TEXT("masonry_arch") || Type == TEXT("box_culvert") ? TEXT("design: the kit's masonry parapet (SP:13 cl.13.5.1)")
			: bNhSh ? TEXT("code: NH / SH: concrete crash barrier (IRC:SP:73-2018 cl.7.17, IRC:5-2015 Fig.2)") : TEXT("design: RCC post railing on the lower classes"));
		P.Provenance.Add(TEXT("pier"), TEXT("design: the kit's default for the type (Data/Bridges/examples)"));
		P.Provenance.Add(TEXT("abutment"), TEXT("design: the kit's default for the type"));
		P.Provenance.Add(TEXT("material"), TEXT("design: by type"));
		P.Provenance.Add(TEXT("age"), Year ? FString::Printf(TEXT("osm: start_date=%s; weathering %.1f by age (design)"), **StartDate, P.Age.Weathering) : FString::Printf(TEXT("design: %d, weathering %.1f (no start_date tag)"), DesignYear, DesignWeathering));
	}

	/** A registered bridge: its file as it is; the deck ends, gradient and skew from the corridor road; the structure centred on the crossing after Derive (BgRecord does that). */
	void BgRegisteredParams(FBridgeRecord& B, const TCHAR* File)
	{
		using namespace HtsBridgeParams;
		FBridgeParams& P = B.Params;
		B.RegisterFile = File;
		B.Source = FString::Printf(TEXT("register: %s (%s: %s)"), File, *P.Id, *P.Name);
		if (P.bHasStart)
		{
			const double Dplan = (FVector2d(P.Start) - FVector2d(B.Start)).Size(), Dz = P.Start.Z - B.Start.Z;
			if (Dplan > RegisterEndTolM) B.Notes.Add(FString::Printf(TEXT("the file's start is %.1f m (plan) from the road's %.1f m deck start: the road's used"), Dplan, B.LengthM));
			else if (FMath::Abs(Dz) > 1.0) B.Notes.Add(FString::Printf(TEXT("the file's start is %.2f m %s the road's (the profile changed since the file was written): the road's used"), FMath::Abs(Dz), Dz > 0.0 ? TEXT("above") : TEXT("below")));
		}
		if (P.bHasEnd)
		{
			const double Dplan = (FVector2d(P.End) - FVector2d(B.End)).Size(), Dz = P.End.Z - B.End.Z;
			if (Dplan > RegisterEndTolM) B.Notes.Add(FString::Printf(TEXT("the file's end is %.1f m (plan) from the road's deck end: the road's used"), Dplan));
			else if (FMath::Abs(Dz) > 1.0) B.Notes.Add(FString::Printf(TEXT("the file's end is %.2f m %s the road's (GL1 capped the deck at 5 %%): the road's used"), FMath::Abs(Dz), Dz > 0.0 ? TEXT("above") : TEXT("below")));
		}
		if (FMath::Abs(P.Gradient - B.Gradient) > 1e-4) B.Notes.Add(FString::Printf(TEXT("gradient %.2f %% from the corridor road (the file says %.2f %%)"), 100.0 * B.Gradient, 100.0 * P.Gradient));
		if (FMath::Abs(P.SkewDeg - B.SkewDeg) > 0.05) B.Notes.Add(FString::Printf(TEXT("skew %.1f deg from the crossing (the file says %.1f deg)"), B.SkewDeg, P.SkewDeg));
		P.Start = B.Start; P.End = B.End; P.bHasStart = P.bHasEnd = true;
		P.Gradient = B.Gradient; P.SkewDeg = B.SkewDeg;
		P.Provenance.Add(TEXT("start"), TEXT("corridor: the road's first processed point (grid metres)"));
		P.Provenance.Add(TEXT("end"), TEXT("corridor: the road's last processed point"));
		P.Provenance.Add(TEXT("gradient"), TEXT("corridor: the deck ends (GL1 capped decks at 5 %)"));
		P.Provenance.Add(TEXT("skew_deg"), B.Course != INDEX_NONE ? TEXT("corridor: the course direction at the crossing") : TEXT("design: 0 (no course)"));
		// G14c (bridge-builder 31 Oct): the deck height over the bed comes from the corridor (the level deck minus the water bed: clearance + depth), not the file: the arch's rise, springings and
		// wings hang from it. RISK (Docs/BRIDGE_KIT.md section 4): the 30 m DEM cannot resolve the gorge, the water surface under the Kosi is the DEM's
		if (B.Course != INDEX_NONE && FMath::IsFinite(B.DeckAboveBedRawM) && B.DeckAboveBedRawM > 0.0)
		{
			if (FMath::Abs(B.DeckAboveBedRawM - P.DeckTopAboveBedM) > 0.05) B.Notes.Add(FString::Printf(TEXT("deck_top_above_bed_m %.2f from the corridor (the deck minus the water bed: clearance %.2f m + depth); the file said %.2f"), B.DeckAboveBedRawM, B.ClearM, P.DeckTopAboveBedM));
			P.DeckTopAboveBedM = B.DeckAboveBedRawM;
			P.Provenance.Add(TEXT("deck_top_above_bed_m"), TEXT("corridor: the deck minus the water bed (clearance + the course depth, design); the file's value replaced (bridge-builder 31 Oct: the rise, springings and wings hang from it); RISK: the 30 m DEM under the gorge"));
		}
	}

	/** One bridge road into its record. Idx = the indices of this road's crossings in Bridges. */
	void BgRecord(const HtsCorridor::FCorridor& C, const HtsCorridorWater::FResult* Water, const TArray<HtsCorridorWater::FCrossing>& Bridges, const TArray<int32>& Idx, bool bListedNoCourse,
		const HtsCorridorRoads::FFrame& F, const FString& DataDir, FBridgeRecord& B)
	{
		using namespace HtsBridgeParams;
		const HtsCorridor::FRoad& R = C.Roads[B.Road];
		B.Highway = R.Highway;
		B.Crossings = Idx.Num();
		// ---- the deck
		if (R.Centre.Num() < 2) { B.Errors.Add(FString::Printf(TEXT("deck: %d centreline point(s), no deck"), R.Centre.Num())); return; }
		B.Start = R.Centre[0]; B.End = R.Centre.Last();
		if (B.Start.ContainsNaN() || B.End.ContainsNaN()) { B.Errors.Add(TEXT("deck: a NaN in the centreline ends")); return; }
		const FVector2d D(B.End.X - B.Start.X, B.End.Y - B.Start.Y);
		B.LengthM = D.Size();
		if (B.LengthM < MinDeckM) { B.Errors.Add(FString::Printf(TEXT("deck: %.2f m from start to end, shorter than %.1f m: a split way or a mapping artefact, no structure"), B.LengthM, MinDeckM)); return; }
		B.Dir = D / B.LengthM;
		B.Gradient = (B.End.Z - B.Start.Z) / B.LengthM;
		B.Origin = B.Start;
		for (const FVector3d& P : R.Centre) B.PlanBendM = FMath::Max(B.PlanBendM, FMath::Abs((P.X - B.Start.X) * B.Dir.Y - (P.Y - B.Start.Y) * B.Dir.X));
		if (B.PlanBendM > 1.0) B.Notes.Add(FString::Printf(TEXT("the deck's plan leaves its start-end chord by %.1f m: the structure is straight, the road strip follows the road"), B.PlanBendM));
		// ---- the crossing
		const int32 Pick = BgPickCrossing(Bridges, Idx, Water, B.Start, B.Dir, B.LengthM);
		FVector2d FlowDir(0.0, 0.0);
		if (Pick != INDEX_NONE)
		{
			const HtsCorridorWater::FCrossing& X = Bridges[Pick];
			B.Course = X.Course; B.At = X.At; B.WaterZ = X.At.Z; B.ClearM = X.ClearM;
			if (Water && Water->Rivers.IsValidIndex(X.Course))
			{
				const HtsCorridorWater::FRiver& Rv = Water->Rivers[X.Course];
				B.CourseWay = Rv.Way; B.CourseKind = Rv.Kind; B.CourseName = Rv.Name;
				const int32 Seg = BgNearestSegment(Rv.Pts, FVector2d(X.At));
				B.CourseWidthM = BgWidthAt(Rv, Seg, FVector2d(X.At));
				if (Seg != INDEX_NONE) FlowDir = FVector2d(Rv.Pts[Seg + 1]) - FVector2d(Rv.Pts[Seg]);
			}
			else B.Notes.Add(TEXT("the course's kind and width are unknown (no water result given): taken as a stream, skew 0"));
			if (Idx.Num() > 1) B.Notes.Add(FString::Printf(TEXT("%d crossings under the deck: the widest course taken"), Idx.Num()));
			if (bListedNoCourse) B.Notes.Add(TEXT("listed among the bridges without a course, yet a crossing names it: the two lists disagree"));
		}
		else
		{
			B.bImageryCheck = true;
			B.Notes.Add(TEXT("no mapped course under the deck: check the imagery (a dry gully, a causeway or an unmapped stream)"));
		}
		B.SkewMeasuredDeg = SkewDeg(B.Dir, FlowDir);
		const double MaxSkew = V(TEXT("gen.max_skew_deg"));
		B.SkewDeg = FMath::Clamp(B.SkewMeasuredDeg, -MaxSkew, MaxSkew);
		if (B.SkewDeg != B.SkewMeasuredDeg) B.Notes.Add(FString::Printf(TEXT("skew %.1f deg at the crossing clamped to the kit's +-%.0f deg (the course segment there may be mapping noise: check)"), B.SkewMeasuredDeg, MaxSkew));
		// ---- the bed
		if (Pick != INDEX_NONE) B.BedZ = B.WaterZ - (B.CourseKind == TEXT("river") ? RiverDepthM : StreamDepthM);
		else
		{
			double Low = TNumericLimits<double>::Max();
			for (const double Z : R.DemZ) if (FMath::IsFinite(Z)) Low = FMath::Min(Low, Z);
			B.BedZ = Low < TNumericLimits<double>::Max() ? Low : B.Start.Z;
		}
		B.DeckAboveBedRawM = B.Start.Z - B.BedZ;
		// ---- the parameter set
		bool bRegistered = false;
		if (const TCHAR* File = RegisterFile(B.Way))
		{
			TArray<FString> Errs;
			FBridgeParams P;
			if (LoadFile(DataDir / File, P, Errs)) { bRegistered = true; B.Params = P; BgRegisteredParams(B, File); }
			else B.Notes.Add(FString::Printf(TEXT("register file %s cannot be used (%s): the type table used instead"), File, *FString::Join(Errs, TEXT("; "))));
		}
		if (!bRegistered) BgTableParams(B, R, FlowDir);
		B.Type = B.Params.Type;
		// ---- validate, derive, the frame, assemble
		B.Errors.Append(Validate(B.Params));
		B.Derived = Derive(B.Params);
		B.Warnings = B.Derived.Warnings;
		if (bRegistered)
		{
			// the register's structure centred on the crossing point (the deck middle without one); the road mesh's deck strip covers the rest of the OSM deck
			const double Target = Pick != INDEX_NONE ? FMath::Clamp((B.At.X - B.Start.X) * B.Dir.X + (B.At.Y - B.Start.Y) * B.Dir.Y, 0.0, B.LengthM) : 0.5 * B.LengthM;
			const double Station = Target - 0.5 * B.Derived.LengthM;
			B.Origin = FVector3d(B.Start.X + B.Dir.X * Station, B.Start.Y + B.Dir.Y * Station, B.Start.Z + B.Gradient * Station);
			B.BedZ = B.Origin.Z - B.Params.DeckTopAboveBedM;
			B.Notes.Add(FString::Printf(TEXT("the register's %.2f m structure centred at station %.2f of the %.2f m deck (origin at station %.2f): the deck strip covers %.2f m before and %.2f m after it"),
				B.Derived.LengthM, Target, B.LengthM, Station, Station, B.LengthM - Station - B.Derived.LengthM));
		}
		if (B.Errors.IsEmpty())
		{
			FString Err;
			if (!HtsBridgeAssembler::Assemble(B.Params, B.Derived, B.Instances, Err)) B.Errors.Add(Err);
		}
		B.bBuilt = B.Errors.IsEmpty() && B.Instances.Num() > 0;
		B.OriginGame = F.GridToGame(B.Origin);
		B.YawGameDeg = FMath::RadiansToDegrees(FMath::Atan2(-B.Dir.Y, B.Dir.X));
	}
}

namespace
{
	struct FBgReg { int64 Way; const TCHAR* File; };
	const FBgReg BgRegister[] = { { 357309432, TEXT("kosi_357309432.json") } };     // PWD Uttarakhand register, NH 109 Ch 79.615 (Docs/BRIDGE_KIT.md section 4); more rows as the register is read
}

const TCHAR* HtsBridgeGlue::RegisterFile(int64 Way)
{
	for (const FBgReg& R : BgRegister) if (R.Way == Way) return R.File;
	return nullptr;
}

bool HtsBridgeGlue::IsCulvertSpan(double ChordM)
{
	return !FMath::IsFinite(ChordM) || ChordM <= CulvertMaxM;
}

void HtsBridgeGlue::LevelDeckWays(const FString& DataDir, TSet<int64>& Out, TArray<FString>* OutNotes)
{
	for (const FBgReg& R : BgRegister)
	{
		HtsBridgeParams::FBridgeParams P; TArray<FString> Errs;
		if (!HtsBridgeParams::LoadFile(DataDir / R.File, P, Errs))
		{
			if (OutNotes) OutNotes->Add(FString::Printf(TEXT("register: way %lld: %s not read (%s): its deck profile follows the table"), R.Way, R.File, Errs.Num() ? *Errs[0] : TEXT("?")));
			continue;
		}
		if (P.Type == TEXT("masonry_arch")) Out.Add(R.Way);
	}
}

void HtsBridgeGlue::TypeOf(double LengthM, const FString& CourseKind, bool bCourse, FString& OutType, TArray<double>& OutSpans)
{
	OutSpans.Reset();
	if (IsCulvertSpan(LengthM)) { OutType = TEXT("box_culvert"); OutSpans.Add(LengthM); return; }
	if (LengthM <= SlabMaxM) { OutType = TEXT("rcc_slab"); OutSpans.Add(LengthM); return; }
	if (LengthM <= TrussFromM || (bCourse && CourseKind != TEXT("river")))
	{
		OutType = TEXT("rcc_girder");
		const int32 N = FMath::Max(1, FMath::CeilToInt32(LengthM / GirderSpanMaxM - 1e-9));
		for (int32 k = 0; k < N; ++k) OutSpans.Add(LengthM / N);
		return;
	}
	OutType = TEXT("steel_truss");
	OutSpans.Add(LengthM);
}

double HtsBridgeGlue::SkewDeg(const FVector2d& DeckDir, const FVector2d& CourseDir)
{
	const double Ld = DeckDir.Size(), Lc = CourseDir.Size();
	if (!(Ld > 1e-12) || !(Lc > 1e-12)) return 0.0;
	const FVector2d D = DeckDir / Ld, N(-CourseDir.Y / Lc, CourseDir.X / Lc);      // N = the perpendicular of the course (anticlockwise)
	double A = FMath::RadiansToDegrees(FMath::Atan2(D.X * N.Y - D.Y * N.X, D.X * N.X + D.Y * N.Y));      // signed angle from D to N, + anticlockwise
	if (A > 90.0) A -= 180.0;
	else if (A <= -90.0) A += 180.0;
	return A;
}

HtsBridgeGlue::FGameInstance HtsBridgeGlue::ToGame(const HtsBridgeAssembler::FInstance& I, const FVector3d& Origin, const FVector2d& DirIn, const HtsCorridorRoads::FFrame& F)
{
	FGameInstance G;
	G.Piece = I.Piece;
	G.Scale = I.Scale;
	const double Ld = DirIn.Size();
	const FVector2d Dir = Ld > 1e-12 ? DirIn / Ld : FVector2d(1.0, 0.0);
	const FVector3d Grid(Origin.X + Dir.X * I.Loc.X - Dir.Y * I.Loc.Y, Origin.Y + Dir.Y * I.Loc.X + Dir.X * I.Loc.Y, Origin.Z + I.Loc.Z);
	G.LocCm = F.GridToGame(Grid) * 100.0;
	// R_grid = Rz(yaw) R_b; R_ue = S R_grid S with S = diag(1, -1, 1): its columns (the local axes in the game frame) are S c0, -S c1, S c2 (header comment)
	const FBgMat Rg = BgMul(BgRotZ(FMath::Atan2(Dir.Y, Dir.X)), BgEuler(I.RotDeg));
	const FVector3d C0 = BgCol(Rg, 0), C1 = BgCol(Rg, 1), C2 = BgCol(Rg, 2);
	G.Rows[0] = FVector3d(C0.X, -C0.Y, C0.Z);
	G.Rows[1] = FVector3d(-C1.X, C1.Y, -C1.Z);
	G.Rows[2] = FVector3d(C2.X, -C2.Y, C2.Z);
	G.Rot = FRotationMatrix::MakeFromXZ(G.Rows[0], G.Rows[2]).Rotator();
	return G;
}

bool HtsBridgeGlue::Build(const HtsCorridor::FCorridor& C, const HtsCorridorWater::FResult* Water, const TArray<HtsCorridorWater::FCrossing>& Bridges, const TArray<int32>& NoCourse,
	const HtsCorridorRoads::FFrame& F, const FString& DataDir, FResult& Out, FString& OutError)
{
	Out = FResult();
	OutError.Reset();
	TMap<int32, TArray<int32>> ByRoad;
	for (int32 k = 0; k < Bridges.Num(); ++k)
	{
		const HtsCorridorWater::FCrossing& X = Bridges[k];
		if (!C.Roads.IsValidIndex(X.Road)) { OutError = FString::Printf(TEXT("crossing %d names road %d of %d: the crossings belong to another corridor"), k, X.Road, C.Roads.Num()); return false; }
		if (Water && !Water->Rivers.IsValidIndex(X.Course)) { OutError = FString::Printf(TEXT("crossing %d names course %d of %d: the crossings belong to another water result"), k, X.Course, Water->Rivers.Num()); return false; }
		ByRoad.FindOrAdd(X.Road).Add(k);
	}
	TSet<int32> NoCourseSet;
	for (const int32 r : NoCourse) NoCourseSet.Add(r);
	const TArray<int32> None;
	for (int32 r = 0; r < C.Roads.Num(); ++r)
	{
		if (!C.Roads[r].bBridge) continue;
		FBridgeRecord& B = Out.Bridges.AddDefaulted_GetRef();
		B.Road = r;
		B.Way = C.Roads[r].Source ? C.Roads[r].Source->Id : 0;
		const TArray<int32>* Idx = ByRoad.Find(r);
		BgRecord(C, Water, Bridges, Idx ? *Idx : None, NoCourseSet.Contains(r), F, DataDir, B);
		Out.WithCourse += B.Course != INDEX_NONE ? 1 : 0;
		Out.WithoutCourse += B.Course == INDEX_NONE ? 1 : 0;
		Out.Registered += B.RegisterFile.IsEmpty() ? 0 : 1;
		Out.Built += B.bBuilt ? 1 : 0;
		Out.Refused += B.bBuilt ? 0 : 1;
		Out.Instances += B.Instances.Num();
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("bridge glue: %d bridge roads (%d over a course, %d without, %d registered): %d built with %lld instances, %d refused"), Out.Bridges.Num(), Out.WithCourse, Out.WithoutCourse, Out.Registered, Out.Built, Out.Instances, Out.Refused);
	return true;
}

bool HtsBridgeGlue::SaveBridgesJson(const FResult& R, const FString& File, FString& OutError)
{
	FString O = FString::Printf(TEXT("{\"schema\":\"hts_bridges/1\",\"frame\":\"grid metres x east, y north, z EGM96 m; bridge frame: origin, dir = unit bridge +X in the horizontal plane, left = (-dir.y, dir.x), Z up; origin_game / yaw_game_deg in the game frame (x east, y south)\",\n\"design_values\":{\"kerb_m\":%s,\"stream_depth_m\":%s,\"river_depth_m\":%s,\"culvert_max_m\":%s,\"slab_max_m\":%s,\"girder_span_max_m\":%s,\"truss_from_m\":%s,\"box_cell_h_m\":%s,\"box_cell_min_h_m\":%s,\"min_deck_m\":%s,\"year\":%d,\"weathering\":%s,\"register_end_tol_m\":%s},\n\"counts\":{\"bridges\":%d,\"with_course\":%d,\"without_course\":%d,\"registered\":%d,\"built\":%d,\"refused\":%d,\"instances\":%lld},\n\"bridges\":["),
		*BgNum(HtsBridgeParams::V(TEXT("gen.crash_barrier_w_m"))), *BgNum(StreamDepthM), *BgNum(RiverDepthM), *BgNum(CulvertMaxM), *BgNum(SlabMaxM), *BgNum(GirderSpanMaxM), *BgNum(TrussFromM), *BgNum(BoxCellHM), *BgNum(BoxCellMinHM), *BgNum(MinDeckM), DesignYear, *BgNum(DesignWeathering), *BgNum(RegisterEndTolM),
		R.Bridges.Num(), R.WithCourse, R.WithoutCourse, R.Registered, R.Built, R.Refused, R.Instances);
	for (int32 i = 0; i < R.Bridges.Num(); ++i) O += (i ? TEXT(",\n") : TEXT("\n")) + BgRecordJson(R.Bridges[i]);
	O += TEXT("]}\n");
	return BgSave(O, File, OutError);
}

bool HtsBridgeGlue::SaveInstancesJson(const FResult& R, const HtsCorridorRoads::FFrame& F, const FString& File, FString& OutError)
{
	FString O = FString::Printf(TEXT("{\"schema\":\"hts_bridge_instances_game/1\",\"frame\":\"UE: x east, y south, z up; loc_cm centimetres; rot_deg = [roll, pitch, yaw] (FRotator); rot_rows = the rotation matrix rows, row k = the piece's local axis k in the game frame (FMatrix(rows[0], rows[1], rows[2], 0).Rotator() = rot_deg); scale per local axis\",\"count\":%d,\"instances\":%lld,\n\"bridges\":["), R.Bridges.Num(), R.Instances);
	for (int32 i = 0; i < R.Bridges.Num(); ++i)
	{
		const FBridgeRecord& B = R.Bridges[i];
		O += FString::Printf(TEXT("%s{\"way\":%lld,\"road\":%d,\"type\":%s,\"built\":%s,\"origin_m\":%s,\"yaw_deg\":%s,\"count\":%d,\"instances\":["), i ? TEXT(",\n") : TEXT("\n"), B.Way, B.Road, *BgJson(B.Type), *BgBool(B.bBuilt), *BgVec3(B.OriginGame), *BgNum(B.YawGameDeg), B.Instances.Num());
		for (int32 k = 0; k < B.Instances.Num(); ++k)
		{
			const FGameInstance G = ToGame(B.Instances[k], B.Origin, B.Dir, F);
			O += FString::Printf(TEXT("%s{\"piece\":%s,\"loc_cm\":%s,\"rot_deg\":[%s,%s,%s],\"rot_rows\":[%s,%s,%s],\"scale\":%s}"), k ? TEXT(",\n") : TEXT("\n"), *BgJson(G.Piece), *BgVec3(G.LocCm),
				*BgNum(G.Rot.Roll), *BgNum(G.Rot.Pitch), *BgNum(G.Rot.Yaw), *BgVec3(G.Rows[0], 6), *BgVec3(G.Rows[1], 6), *BgVec3(G.Rows[2], 6), *BgVec3(G.Scale, 4));
		}
		O += TEXT("]}");
	}
	O += TEXT("]}\n");
	return BgSave(O, File, OutError);
}
