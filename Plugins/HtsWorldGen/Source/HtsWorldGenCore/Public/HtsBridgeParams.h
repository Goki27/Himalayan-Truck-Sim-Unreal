#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/**
 * Bridge parameter files (hts_bridge/1): the numbers of the kit with their sources, the validator and the derived values the assemblers use.
 * A 1:1 port of Tools/blender/bridges/bridge_params.py: the Blender kit, its tests and the doc generator keep the Python; the corridor's C++ assembler (R6) reads the same JSON
 * (Data/Bridges/bridge_params.schema.json) through this, so Docs/BRIDGE_KIT.md section 5 is the one set of rules for both. Validate gives the Python's error strings word for
 * word (the %r of a number as its repr), so the one test list (check_bridge_params.py, HtsBridgeParamsTests.inc) serves both sides.
 * Every number of the kit is in Dims() as (key, value, tag, source). Tags: read = primary text read (clause given); snippet = search snippet / secondary page; ocr = a scanned
 * primary drawing read through its OCR layer (the number is real, its label uncertain); photo = measured from a CC reference photo; mem = from memory, to verify; design = no
 * source found, our value (listed as a risk in Docs/BRIDGE_KIT.md); derived = arithmetic of other entries. Research notes: claude_temp/bridges/research/standards.md (S-numbers).
 * Python's round() is half to even on a tie: FMath::RoundHalfToEven here; round(x, n) is the decimal rounding of the exact binary value (the C runtime's %.nf, read back).
 */
namespace HtsBridgeParams
{
	/** One number of the kit: the Python DIMS entry, key, value, tag and source text verbatim. */
	struct HTSWORLDGENCORE_API FDim { const TCHAR* Key; double Value; const TCHAR* Tag; const TCHAR* Source; };

	/** The schema id a file must carry (Python SCHEMA_ID). */
	inline constexpr const TCHAR* SchemaId = TEXT("hts_bridge/1");
	/** More spans than this and the file is refused: split the bridge (Python MAX_SPANS). */
	inline constexpr int32 MaxSpans = 60;

	/** Every entry of the Python DIMS in its order (113 of them). */
	HTSWORLDGENCORE_API const TArray<FDim>& Dims();
	/** The value of a DIMS key (Python V). A key the table lacks is a programming error: logged once per key, 0 given back. */
	HTSWORLDGENCORE_API double V(const TCHAR* Key);
	/** The source tags an entry may carry (Python TAGS). */
	HTSWORLDGENCORE_API const TArray<FString>& Tags();
	/** The bridge types, railings, pier and abutment kinds a file may name (Python TYPES, RAILINGS, PIERS, ABUTMENTS: the schema's enums). */
	HTSWORLDGENCORE_API const TArray<FString>& Types();
	HTSWORLDGENCORE_API const TArray<FString>& Railings();
	HTSWORLDGENCORE_API const TArray<FString>& Piers();
	HTSWORLDGENCORE_API const TArray<FString>& Abutments();
	/** The span range of a type in metres (Python SPAN): beyond it the type is wrong, not the bridge. False for a type that is not in Types(). */
	HTSWORLDGENCORE_API bool SpanRange(const FString& Type, double& OutMinM, double& OutMaxM);

	/**
	 * One file of the hts_bridge/1 schema as Validate and Derive see it: the dict the Python's json.load gives, typed. Metres, degrees; corridor metres, Z up.
	 *  - A number the schema makes optional carries a bHas flag: false when the key is absent or null (the Python's p.get(key) is None). The three required numbers are NaN when absent.
	 *  - A number field that holds no JSON number (text, bool, list, object) is NaN with bHas true, and the value's Python repr is in NotNumber under the field's path
	 *    ("deck_width_m", "spans_m[2]", "arch.rise_m"): Validate prints it as the Python does ("got '8.5' / 7.5") and refuses the file.
	 *  - The strings the Python defaults start at those defaults (railing, pier.type, abutment.type = "none"; culvert.downstream_side = "left"; skew_deg, gradient,
	 *    age.weathering = 0), so a default-made struct is the empty file.
	 */
	struct HTSWORLDGENCORE_API FBridgeParams
	{
		FString Schema, Id, Name, Type;
		TMap<FString, FString> SourceTags;               // source.tags: the OSM tags of the way
		FVector3d Start = FVector3d::ZeroVector;         // deck-top centre-line point where the bridge starts (corridor m)
		FVector3d End = FVector3d::ZeroVector;
		bool bHasStart = false, bHasEnd = false;
		double DeckWidthM = NAN;                         // out-to-out deck width (carriageway + kerbs / barriers / footpaths)
		double CarriagewayM = NAN;                       // kerb to kerb = the road's real width
		double KerbM = NAN, FootpathM = NAN;             // not in the schema yet; read when present
		bool bHasKerb = false, bHasFootpath = false;
		TArray<double> SpansM;                           // clear spans in order from start to end (a pipe culvert: the pipe diameter); empty when the file holds no list
		double DeckTopAboveBedM = NAN;                   // road surface above the river bed (or the ground under the bridge) at the start
		double BedZ = NAN, HflZ = NAN, HflAboveBedM = NAN;
		bool bHasBedZ = false, bHasHflZ = false, bHasHfl = false;
		double SkewDeg = 0.0;                            // pier / abutment line against the square to the road, + = anticlockwise seen from above
		double Gradient = 0.0;                           // rise / run of the deck from start to end
		struct FPier { FString Type = TEXT("none"); double ThicknessM = NAN; bool bHasThickness = false; } Pier;
		struct FAbutment { FString Type = TEXT("none"); } Abutment;
		FString Railing = TEXT("none");
		struct FArch { double RiseM = NAN, RingDepthM = NAN, CushionM = NAN; FString Shape; bool bHasRise = false, bHasRing = false, bHasCushion = false; } Arch;
		struct FTruss { double PanelM = NAN, DepthM = NAN; FString Form; bool bHasPanel = false, bHasDepth = false; } Truss;
		struct FJhula { double SagRatio = NAN, TowerHM = NAN, WalkwayM = NAN; bool bHasSag = false, bHasTower = false, bHasWalkway = false; bool bNetting = true; } Jhula;   // bNetting: jhula.netting (schema ea9d8e69b; the GN Netting input: make_bridge_kit.apply_params sets 1.0 if the field is truthy or absent, else 0.0)
		struct FCulvert { FString DownstreamSide = TEXT("left"); double BarrelLenM = NAN, CellHM = NAN; bool bHasBarrel = false, bHasCellH = false; } Culvert;
		FString Material;
		struct FAge { int32 Year = 0; double Weathering = 0.0; bool bHasYear = false; } Age;
		double LengthM = NAN;                            // the OSM way length (an arch: abutments included); absent = clear length + 2 x 3 m
		bool bHasLength = false;
		TMap<FString, FString> Provenance;               // per field: osm | register | photo | code | design | class_estimate (+ note)
		TMap<FString, FString> NotNumber;                // field path -> Python repr of a value that is no number (see above)
	};

	/**
	 * What Derive gives the assemblers: the Python derive() dict (Docs/BRIDGE_KIT.md section 5, "Assembly rules"; the GN groups and the C++ share these rules).
	 * A value the type does not set keeps its default (0, empty); the Python leaves the key out.
	 */
	struct HTSWORLDGENCORE_API FDerived
	{
		FString Type;
		double LengthM = 0.0;                            // sum of the spans; an arch: the OSM length (abutments included); a Bailey: bays x panel
		int32 Spans = 0;
		double SpanMax = 0.0;
		TArray<double> PierX;                            // pier stations from the bridge start (m); empty for the single-piece types
		double DeckWidthM = 0.0;
		TArray<FString> Warnings;
		// rcc_girder / rcc_slab
		int32 Girders = 0;                               // G = max(3, ceil((W - 2 x 2.025) / 2.65) + 1)
		TArray<double> GirderY;
		double GirderDepthM = 0.0, GirderSpacingM = 0.0;
		int32 CrossGirderLines = 0;                      // round(span / 6) + 1 per span
		double PierTM = 0.0;                             // IRC:78 pier top width by span; an arch: the pier thickness
		double AbutTopM = 0.0, SlabDepthM = 0.0;
		// masonry_arch
		double RiseM = 0.0, RadiusM = 0.0, RingM = 0.0, CushionM = 0.0, AbutLenM = 0.0, ClearLenM = 0.0;
		double HalfAngle = 0.0;                          // radians, springing to crown
		double SpringingAboveBedM = 0.0;                 // < 0: the arch does not fit under the deck
		double ArchCx = 0.0, ArchCz = 0.0;               // first arch centre in the bridge frame
		int32 Voussoirs = 0;
		// steel_truss
		int32 Panels = 0;
		double DepthM = 0.0, TrussHalfM = 0.0;
		FString Form;                                    // pratt / warren / lattice (a Bailey's form stays in the file)
		// bailey (Bays also a jhula)
		int32 Bays = 0, Trusses = 0;
		double InnerTrussY = 0.0;
		// jhula
		double SagM = 0.0, CamberM = 0.0, TowerHM = 0.0;
		int32 Hangers = 0;
		double BackstayM = 0.0, WalkScaleY = 0.0, MidClearM = 0.0;
		// causeway / box_culvert / pipe_culvert
		int32 Kind = -1;                                 // 0 causeway, 1 box, 2 pipe; -1 for the bridge types
		double CellWM = 0.0, CellWallM = 0.0, BarrelM = 0.0;
		double DownSign = 0.0;                           // downstream (valley, the graph's 'drop' edge) side: left = +Y
		double PipeFall = 0.0, CutoffUpM = 0.0, CutoffDownM = 0.0;
	};

	/** The file's JSON object into Out (the dict the Python's json.load gives). False only when Json is no object; a wrong field is kept for Validate to report, never a failure. */
	HTSWORLDGENCORE_API bool Parse(const TSharedPtr<FJsonObject>& Json, FBridgeParams& Out, FString& OutError);
	/** The file's text into Out: text that is not JSON, or a root that is no object, fails with the reason ("file: ..."). */
	HTSWORLDGENCORE_API bool Parse(const FString& JsonText, FBridgeParams& Out, FString& OutError);
	/** The Python load: read, parse and validate. False with the messages (the Validate strings, or one "file: ..." line) when the file is refused; a caller names the file. */
	HTSWORLDGENCORE_API bool LoadFile(const FString& Path, FBridgeParams& Out, TArray<FString>& OutErrors);
	/**
	 * The error strings of the Python validate(), same wording, same order (empty = good). Never fails on a bad input: every fault is reported.
	 * One addition: a number field of the file that holds no number and that no Python message names is reported last ("<path>: must be a number, got ..."); the Python
	 * raises in derive() on such a value, or ignores it when the type does not read it.
	 */
	HTSWORLDGENCORE_API TArray<FString> Validate(const FBridgeParams& P);

	/** Smallest deck-top-above-bed the type can stand on: structure depth + the smallest IRC:5 clearance (0 for a causeway on the bed). A type not in Types() counts as 0.5 + clearance. */
	HTSWORLDGENCORE_API double MinHeight(const FBridgeParams& P);
	/** Road surface to the soffit: slab + wearing coat; girder + deck slab + wearing coat + bearing; 1.2 m for a truss / Bailey floor; 0.5 m else. */
	HTSWORLDGENCORE_API double StructureDepth(const FString& Type, double SpanM);
	/** T-beam depth: span / 11.5 (MoST SD/214, one data point) to the 5 cm, at least rcc.girder_depth_min_m. */
	HTSWORLDGENCORE_API double GirderDepth(double SpanM);
	/** Piecewise-linear table lookup clamped at both ends (Python interp). Xs ascending, Ys as many; 0 for an empty or unequal table (the Python indexes out of range). */
	HTSWORLDGENCORE_API double Interp(double X, const TArray<double>& Xs, const TArray<double>& Ys);
	/** Solid slab depth: SP:13 Plate 9 D1 at 3 / 6 / 10 m, linear between. */
	HTSWORLDGENCORE_API double SlabDepth(double SpanM);
	/** Pier top width by span: IRC:78 cl.710.8.5 at 3 / 6 / 12 / 24 m, linear between. */
	HTSWORLDGENCORE_API double PierTop(double SpanM);
	/** Abutment top width by span: IRC:78 cl.710.8.5 at 3 / 6 / 12 / 24 m, linear between. */
	HTSWORLDGENCORE_API double AbutTop(double SpanM);
	/** The assembly values of a file that passed Validate (the Python raises on an empty span list; this gives the type and 0 spans). */
	HTSWORLDGENCORE_API FDerived Derive(const FBridgeParams& P);
	/** Box culvert member thickness: MoST 1992 SD/107 (OCR): 0.36 m at 2 x 2, 0.42 m at 3 x 3, ~0.70 m at 6 m; linear between, to the mm. */
	HTSWORLDGENCORE_API double BoxWall(double SpanM);
	/** Arch ring depth: SP:13 Plate 6 (0.535 m at R 3.75 m, OCR) scaled by Rankine's sqrt(R) law [mem]: derived value, risk. To the mm. */
	HTSWORLDGENCORE_API double RingDepth(double R);
	/** Modules along a length: floor or floor + 1, whichever scale is nearer 1 in ratio. Same rule in the GN groups (hts_gn.GN.fit). 1 for a module that is not > 0 (the Python divides by zero). */
	HTSWORLDGENCORE_API int32 FitCount(double Length, double Module);
	/**
	 * Rise of an arch with no surveyed rise: SP:13's span / 4 when it fits under the deck top H (above the bed), else the largest rise with the springing on the bed
	 * (rise + ring(R) + cushion = H; a fixed point, the ring grows with R as the rise falls). Ring 0 = not given, the SP:13 sqrt(R) rule. A fitted rise is a design value: flag it.
	 */
	HTSWORLDGENCORE_API double FitRise(double S, double H, double Cush, double Ring = 0.0);
}
