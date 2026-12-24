#include "HtsCarver.h"

#include "Algo/Sort.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <atomic>
#include <cmath>
#include <limits>
#include <memory>

/*
 * Port of Tools/kumaon/carve.py. Every function below names the Python function it replaces. The arithmetic follows the Python expression by expression (same constants, same order of
 * operations, the ground kept as float32 between operations like the numpy array), so the result differs from the Python only by what the machine does with the last bit of a double.
 *
 * Parallel scheme: the Python walks operation by operation over windows of the heightmap. Here the heightmap is cut into tiles of TileSize x TileSize vertices; each operation is listed in
 * the tiles its window touches (in the global order of the Python) and a tile runs its operations in that order for its own vertices only. A vertex never reads another vertex's
 * carved value (only the immutable natural ground), so tiles are independent and the result does not depend on the number of threads.
 */

namespace HtsCarveImpl
{
	// ---- the numbers of carve.py (the comments there give the reasons)
	constexpr double ShoulderDefaultM = 1.5;          // SHOULDER_M: a class without an entry in the class table
	constexpr double DrainM = 2.2;                    // flat verge beyond the shoulder before the face starts
	constexpr double CutSlope = 1.0 / 0.8;            // metres up per metre out
	constexpr double FillSlope = 1.0 / 1.8;           // metres down per metre out
	constexpr double JunctionExtraM = 1.0;
	constexpr double SinkM = 0.45;                    // the ground sits this far under the road surface
	constexpr double SpanEndsM = 6.0;                 // bridge / tunnel ends carved like a road
	constexpr double SpanSlope = 3.0;                 // the cut beside a bridge deck rises this steeply
	constexpr int32 CarveChunk = 24;                  // segments per carve chunk
	constexpr int32 CarveMargin = 8;                  // extra segments measured each side of a chunk
	constexpr double MaxBandM = 50.0;                 // the face never reaches further than this from the road edge
	constexpr double RiverDepthM = 1.2;
	constexpr double BankSlope = 1.0 / 1.5;
	constexpr double PadMaxArmM = 30.0;               // arms whose end row is farther from the centre are not part of the pad polygon
	constexpr double LakeBandM = 4.0;

	constexpr int32 TileSize = 64;                    // vertices per tile side
	const double Inf = std::numeric_limits<double>::infinity();

	double ClassShoulder(int32 Cls)
	{
		const TArray<FHtsRoadClass>& Table = FHtsRoadClasses::All();
		return Table.IsValidIndex(Cls) ? Table[Cls].Shoulder : ShoulderDefaultM;
	}

	// ---- JSON helpers (like HtsRoadNetwork.cpp)
	double Num(const rapidjson::Value& V, const char* Key, double Default = 0.0)
	{
		const auto It = V.FindMember(Key);
		return (It != V.MemberEnd() && It->value.IsNumber()) ? It->value.GetDouble() : Default;
	}

	FString Str(const rapidjson::Value& V, const char* Key)
	{
		const auto It = V.FindMember(Key);
		return (It != V.MemberEnd() && It->value.IsString()) ? FString(UTF8_TO_TCHAR(It->value.GetString())) : FString();
	}

	bool ParseFile(const FString& File, TArray<uint8>& Bytes, rapidjson::Document& Doc, FString& OutError)
	{
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			OutError = FString::Printf(TEXT("cannot read %s"), *File);
			return false;
		}
		Bytes.Add(0);
		Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
		if (Doc.HasParseError())
		{
			OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset()));
			return false;
		}
		return true;
	}

	/** Points [x, y, z, ...] of a JSON array; entries with fewer than 3 numbers are dropped. */
	void ReadPts3(const rapidjson::Value& Arr, TArray<FVector3d>& Out)
	{
		if (!Arr.IsArray()) return;
		Out.Reserve(Arr.Size());
		for (const rapidjson::Value& P : Arr.GetArray())
		{
			if (P.IsArray() && P.Size() >= 3) Out.Add(FVector3d(P[0].GetDouble(), P[1].GetDouble(), P[2].GetDouble()));
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------- inputs

bool FHtsCarveInputs::LoadLakes(const FString& File, FString& OutError)
{
	Lakes.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!HtsCarveImpl::ParseFile(File, Bytes, Doc, OutError)) return false;
	const auto It = Doc.IsObject() ? Doc.FindMember("lakes") : Doc.MemberEnd();
	if (!Doc.IsObject() || It == Doc.MemberEnd() || !It->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no lakes array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		FHtsCarveLake Lk;
		Lk.Name = HtsCarveImpl::Str(E, "name");
		Lk.Z = HtsCarveImpl::Num(E, "z");
		Lk.Depth = HtsCarveImpl::Num(E, "depth");
		const auto PtsIt = E.FindMember("pts");
		if (PtsIt != E.MemberEnd() && PtsIt->value.IsArray())
		{
			for (const rapidjson::Value& P : PtsIt->value.GetArray())
			{
				if (P.IsArray() && P.Size() >= 2) Lk.Pts.Add(FVector2d(P[0].GetDouble(), P[1].GetDouble()));
			}
		}
		Lakes.Add(MoveTemp(Lk));
	}
	return true;
}

bool FHtsCarveInputs::LoadRivers(const FString& File, FString& OutError)
{
	Rivers.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!HtsCarveImpl::ParseFile(File, Bytes, Doc, OutError)) return false;
	const auto It = Doc.IsObject() ? Doc.FindMember("rivers") : Doc.MemberEnd();
	if (!Doc.IsObject() || It == Doc.MemberEnd() || !It->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no rivers array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		FHtsCarveRiver Rv;
		Rv.Name = HtsCarveImpl::Str(E, "name");
		Rv.Width = HtsCarveImpl::Num(E, "width");
		const auto PtsIt = E.FindMember("pts");
		if (PtsIt != E.MemberEnd()) HtsCarveImpl::ReadPts3(PtsIt->value, Rv.Pts);
		Rivers.Add(MoveTemp(Rv));
	}
	return true;
}

bool FHtsCarveInputs::LoadRibbons(const FString& File, FString& OutError)
{
	Ribbons.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!HtsCarveImpl::ParseFile(File, Bytes, Doc, OutError)) return false;
	if (!Doc.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: not an array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : Doc.GetArray())
	{
		FHtsCarveRibbon Rb;
		Rb.Cls = static_cast<int32>(HtsCarveImpl::Num(E, "cls"));
		Rb.Width = HtsCarveImpl::Num(E, "width");
		const auto PtsIt = E.FindMember("pts");
		if (PtsIt != E.MemberEnd()) HtsCarveImpl::ReadPts3(PtsIt->value, Rb.Pts);
		const auto UidsIt = E.FindMember("uids");
		if (UidsIt != E.MemberEnd() && UidsIt->value.IsArray())
		{
			for (const rapidjson::Value& U : UidsIt->value.GetArray())
			{
				if (U.IsNumber()) Rb.Uids.Add(static_cast<int32>(U.GetDouble()));
			}
		}
		Ribbons.Add(MoveTemp(Rb));
	}
	return true;
}

bool FHtsCarveInputs::LoadLandmarks(const FString& File, FString& OutError)
{
	Landmarks.Reset();
	if (!LoadFuelPads(File, OutError)) return false;
	for (FHtsCarveLandmark& Lm : Landmarks) Lm.bRoadPad = false;          // terraces, not road pads (the list was empty before)
	return true;
}

/** The flat discs of a landmark-schema file are ADDED to the landmarks (landmark_placements.json first, then fuel_pads.json: the fuel station pads, Docs/FUEL_STATION.md). */
bool FHtsCarveInputs::LoadFuelPads(const FString& File, FString& OutError)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!HtsCarveImpl::ParseFile(File, Bytes, Doc, OutError)) return false;
	if (!Doc.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: not an array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : Doc.GetArray())
	{
		FHtsCarveLandmark Lm;
		Lm.Name = HtsCarveImpl::Str(E, "name");
		Lm.X = HtsCarveImpl::Num(E, "x"); Lm.Y = HtsCarveImpl::Num(E, "y"); Lm.Z = HtsCarveImpl::Num(E, "z"); Lm.R = HtsCarveImpl::Num(E, "r");
		Lm.bRoadPad = true;
		Landmarks.Add(MoveTemp(Lm));
	}
	return true;
}

static bool ReadOsmWays(const FString& File, TArray<FHtsOsmBridge>& Out, FString& OutError)
{
	Out.Reset();
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!HtsCarveImpl::ParseFile(File, Bytes, Doc, OutError)) return false;
	const auto It = Doc.IsObject() ? Doc.FindMember("bridges") : Doc.MemberEnd();
	if (!Doc.IsObject() || It == Doc.MemberEnd() || !It->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no bridges array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : It->value.GetArray())
	{
		FHtsOsmBridge B;
		B.Id = static_cast<int64>(HtsCarveImpl::Num(E, "id"));
		B.Cls = static_cast<int32>(HtsCarveImpl::Num(E, "cls"));
		B.Layer = static_cast<int32>(HtsCarveImpl::Num(E, "layer"));
		B.RealM = HtsCarveImpl::Num(E, "real");
		B.Name = HtsCarveImpl::Str(E, "name");
		B.Ref = HtsCarveImpl::Str(E, "ref");
		const auto PtsIt = E.FindMember("pts");
		if (PtsIt != E.MemberEnd() && PtsIt->value.IsArray())
		{
			for (const rapidjson::Value& P : PtsIt->value.GetArray())
			{
				if (P.IsArray() && P.Size() >= 2) B.Pts.Add(FVector2d(P[0].GetDouble(), P[1].GetDouble()));
			}
		}
		if (B.Pts.Num() >= 2) Out.Add(MoveTemp(B));
	}
	return true;
}

bool FHtsCarveInputs::LoadOsmBridges(const FString& File, FString& OutError) { return ReadOsmWays(File, OsmBridges, OutError); }
bool FHtsCarveInputs::LoadOsmTunnels(const FString& File, FString& OutError) { return ReadOsmWays(File, OsmTunnels, OutError); }

bool FHtsCarveInputs::LoadDirectory(const FString& GeneratedDir, FString& OutError)
{
	struct FKind
	{
		const TCHAR* File;
		bool (FHtsCarveInputs::*Load)(const FString&, FString&);
	};
	const FKind Kinds[] = {
		{ TEXT("kumaon_lakes.json"), &FHtsCarveInputs::LoadLakes },
		{ TEXT("kumaon_rivers.json"), &FHtsCarveInputs::LoadRivers },
		{ TEXT("pad_ribbons.json"), &FHtsCarveInputs::LoadRibbons },
		{ TEXT("landmark_placements.json"), &FHtsCarveInputs::LoadLandmarks },
		{ TEXT("fuel_pads.json"), &FHtsCarveInputs::LoadFuelPads },
		{ TEXT("infra_pads.json"), &FHtsCarveInputs::LoadFuelPads },          // the flat discs of the toll plazas and railway stations (-Task=Infra, Docs/TOLL_AND_STATION.md): the same landmark schema
		{ TEXT("osm_bridges.json"), &FHtsCarveInputs::LoadOsmBridges },
		{ TEXT("osm_tunnels.json"), &FHtsCarveInputs::LoadOsmTunnels },
	};
	for (const FKind& K : Kinds)
	{
		const FString Path = GeneratedDir / K.File;
		if (!IFileManager::Get().FileExists(*Path))
		{
			UE_LOG(LogHtsWorldGen, Log, TEXT("carve input %s not there: none of that kind"), *Path);
			continue;
		}
		if (!(this->*K.Load)(Path, OutError)) return false;
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("carve inputs from %s: %d lakes, %d rivers, %d ribbon pads, %d landmarks, %d OSM bridges, %d OSM tunnels"), *GeneratedDir, Lakes.Num(), Rivers.Num(), Ribbons.Num(), Landmarks.Num(), OsmBridges.Num(), OsmTunnels.Num());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------- the carve

namespace HtsCarveImpl
{
	/** Inclusive rectangle of vertex columns I0..I1 and rows J0..J1. */
	struct FRect
	{
		int32 I0 = 0, I1 = -1, J0 = 0, J1 = -1;
		bool IsEmpty() const { return I1 < I0 || J1 < J0; }
		int32 Width() const { return I1 - I0 + 1; }
		int32 Height() const { return J1 - J0 + 1; }
	};

	FRect Intersect(const FRect& A, const FRect& B)
	{
		FRect R;
		R.I0 = FMath::Max(A.I0, B.I0); R.I1 = FMath::Min(A.I1, B.I1);
		R.J0 = FMath::Max(A.J0, B.J0); R.J1 = FMath::Min(A.J1, B.J1);
		return R;
	}

	/** Python int(): truncation toward zero, clamped so that a wild coordinate cannot overflow. */
	int32 TruncIndex(double V) { return static_cast<int32>(FMath::Clamp(V, -2.0e9, 2.0e9)); }
	int32 FloorIndex(double V) { return static_cast<int32>(FMath::Clamp(FMath::FloorToDouble(V), -2.0e9, 2.0e9)); }

	constexpr uint8 SegDegenerate = 1;                // shorter than 3 cm: skipped like the Python (L2 < 1e-9)
	constexpr uint8 SegSpan = 2;                      // inside a bridge / tunnel span: the valley stays (the road stages skip it)
	constexpr uint8 SegNoCapA = 4;                    // first segment of a road that ends at a tunnel portal: nothing is carved beyond its start (the hill stays where the portal is)
	constexpr uint8 SegNoFill = 16;                   // a river segment whose bed is not dug through a road's fill
	constexpr uint8 SegNoCapB = 8;                    // the same at the end of the road

	/** One segment of a polyline. The height at parameter t is Az + t * Dz, the same expression as the Python (a[2] + t * (b[2] - a[2])). */
	struct FSeg
	{
		double Ax = 0, Ay = 0, Bx = 0, By = 0, Az = 0, Dz = 0;
		double Abx = 0, Aby = 0, L2 = 0;
		double Cum = 0;                                   // plan arclength of the road at the start of the segment (the span opening needs the distance to the deck ends)
		double Extra = 0;                                 // a widened hairpin apex (FHtsRoad::Apexes): the surface, the verge and the faces reach this much farther on the side away from (ExCx, ExCy)
		double ExCx = 0, ExCy = 0;                        // the centre of that turn
		uint8 Flags = 0;
	};

	FSeg MakeSeg(const FVector3d& A, const FVector3d& B)
	{
		FSeg S;
		S.Ax = A.X; S.Ay = A.Y; S.Bx = B.X; S.By = B.Y; S.Az = A.Z; S.Dz = B.Z - A.Z;
		S.Abx = B.X - A.X; S.Aby = B.Y - A.Y;
		S.L2 = S.Abx * S.Abx + S.Aby * S.Aby;
		if (S.L2 < 1e-9) S.Flags |= SegDegenerate;
		return S;
	}

	/** A road of the working list (the network's roads, then the ribbon pads). */
	struct FWorkRoad
	{
		int32 Cls = 0;
		double Half = 0, Flat = 0, Band = 0;          // half carriageway + shoulder, + drain, + MaxBandM
		double MaxExtra = 0;                          // the largest FSeg::Extra of the road (0 on almost every road)
		int32 NSeg = 0;
		const TArray<FVector3d>* Pts = nullptr;
		TArray<FSeg> Segs;
		double Total = 0;                             // plan length of the road
		bool bOpening = false;                        // a bridge deck whose span gets an opening (FHtsCarveOptions::OpeningClearM)
		TArray<FVector3d> OwnPts;                     // a deck with an opening: its points with two more where the abutments end (Pts then points here)
		double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;   // box of the points
		double MidX = 0, MidY = 0;                    // the point at half the plan length
		bool bTaperA = true, bTaperB = true;          // the end has an abutment (the opening grows from there); a deck that runs on into another deck at that end has none
	};

	/** A segment of another road under the footprint of a deck's span opening: the ground within Reach of it (measured across the segment, no round ends) is held by that road and is not cut. */
	struct FShieldSeg
	{
		double Ax = 0, Ay = 0, Abx = 0, Aby = 0, InvLen = 0, Reach = 0;
		bool bCapA = false, bCapB = false;            // the start / end is a bend of the road (not its end, not the end of an abutment): the claim is round there, so that no wedge is left open on the outside of a bend
	};

	/** What other roads and junction surfaces hold under the footprint of one deck's span opening. */
	struct FShield
	{
		TArray<FShieldSeg> Segs;
		TArray<int32> Pads;                           // indices into the pad polygons
		TArray<int32> RiverOps;                       // indices into the river chunks whose window touches the footprint of the deck (the river bed is cut again under the deck)
	};

	/** One chunk of a road: CarveChunk segments it owns, measured together with CarveMargin segments each side. */
	struct FRoadOp
	{
		int32 Road = 0;
		int32 C0 = 0;                                 // first owned segment
		int32 S0 = 0, S1 = 0;                         // measured segments [S0, S1)
		double MinX = 0, MinY = 0, MaxX = 0, MaxY = 0; // box of the chunk's points (S0..S1), before the band
		FRect Win;                                    // vertex window: the box plus the band
	};

	struct FEdge
	{
		double Ax = 0, Ay = 0, Abx = 0, Aby = 0, L2 = 0;
	};

	struct FPadPoly
	{
		TArray<FEdge> Edges;                          // counter-clockwise hull; edges shorter than 3 cm left out like the Python
		double Z = 0;
		double MinX = 0, MinY = 0, MaxX = 0, MaxY = 0;
		FRect Win;
		bool bSpan = false;                                // a pad over a lower road: cut under it, never fill
		double GridX0 = 0, GridY0 = 0, GridStep = 2.0;     // the height of the surface on a grid (empty: flat at Z)
		int32 GridNx = 0, GridNy = 0;
		TArray<float> GridZ;

		double ZAt(double X, double Y) const
		{
			if (GridNx < 2 || GridNy < 2) return Z;
			const double Fx = FMath::Clamp((X - GridX0) / GridStep, 0.0, GridNx - 1.000001), Fy = FMath::Clamp((Y - GridY0) / GridStep, 0.0, GridNy - 1.000001);
			const int32 I = static_cast<int32>(Fx), J = static_cast<int32>(Fy);
			const double Tx = Fx - I, Ty = Fy - J;
			const double A = GridZ[J * GridNx + I] * (1.0 - Tx) + GridZ[J * GridNx + I + 1] * Tx, B = GridZ[(J + 1) * GridNx + I] * (1.0 - Tx) + GridZ[(J + 1) * GridNx + I + 1] * Tx;
			return A * (1.0 - Ty) + B * Ty;
		}
	};

	struct FLandmarkOp
	{
		double X = 0, Y = 0, Flat = 0, Band = 0, Road = 0;
		FRect Win;
	};

	struct FLakeOp
	{
		int32 Lake = 0;
		FRect Win;
	};

	struct FRiverWork
	{
		double Hb = 1.0, Band = 0.0, Depth = RiverDepthM;
		TArray<FSeg> Segs;
	};

	struct FRiverOp
	{
		int32 River = 0;
		int32 S0 = 0, S1 = 0;                         // segments [S0, S1) of the chunk (25 points)
		FRect Win;
	};

	/** For every tile the operations whose window touches it, in the order the operations were added (= the global order of the Python). */
	struct FTileBins
	{
		TArray<int32> Start;
		TArray<int32> Items;
		TArray<int32> Active;                         // tiles that have at least one operation

		void Build(const TArray<FRect>& Rects, int32 TilesPerSide)
		{
			const int32 NumTiles = TilesPerSide * TilesPerSide;
			Start.Init(0, NumTiles + 1);
			Items.Reset();
			Active.Reset();
			for (const FRect& R : Rects)
			{
				if (R.IsEmpty()) continue;
				for (int32 TJ = R.J0 / TileSize; TJ <= R.J1 / TileSize; ++TJ)
				{
					for (int32 TI = R.I0 / TileSize; TI <= R.I1 / TileSize; ++TI) ++Start[TJ * TilesPerSide + TI + 1];
				}
			}
			for (int32 i = 0; i < NumTiles; ++i) Start[i + 1] += Start[i];
			Items.SetNumUninitialized(Start[NumTiles]);
			TArray<int32> Cursor;
			Cursor.SetNumUninitialized(NumTiles);
			for (int32 i = 0; i < NumTiles; ++i) Cursor[i] = Start[i];
			for (int32 Op = 0; Op < Rects.Num(); ++Op)
			{
				const FRect& R = Rects[Op];
				if (R.IsEmpty()) continue;
				for (int32 TJ = R.J0 / TileSize; TJ <= R.J1 / TileSize; ++TJ)
				{
					for (int32 TI = R.I0 / TileSize; TI <= R.I1 / TileSize; ++TI) Items[Cursor[TJ * TilesPerSide + TI]++] = Op;
				}
			}
			for (int32 i = 0; i < NumTiles; ++i)
			{
				if (Start[i + 1] > Start[i]) Active.Add(i);
			}
		}

		TConstArrayView<int32> Get(int32 Tile) const { return TConstArrayView<int32>(Items.GetData() + Start[Tile], Start[Tile + 1] - Start[Tile]); }
	};

	/** Per-tile working arrays of the nearest segment search (the window of an operation clipped to the tile). */
	struct FScratch
	{
		TArray<double> D2;
		TArray<int32> K;

		FScratch()
		{
			D2.Reserve(TileSize * TileSize);
			K.Reserve(TileSize * TileSize);
		}
	};

	// ---- convex hull of a pad (carve.py _hull2)

	/** Python round(x, 3): the nearest double to the decimal rounding of the exact value (printf and strtod are correctly rounded on this platform). */
	double Round3(double V)
	{
		ANSICHAR Buf[64];
		FCStringAnsi::Snprintf(Buf, 64, "%.3f", V);
		return FCStringAnsi::Atod(Buf);
	}

	double Cross(const FVector2d& O, const FVector2d& A, const FVector2d& B)
	{
		return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X);
	}

	TArray<FVector2d> ConvexHull(const TArray<FVector2d>& In)
	{
		TArray<FVector2d> Sorted;
		Sorted.Reserve(In.Num());
		for (const FVector2d& V : In) Sorted.Add(FVector2d(Round3(V.X), Round3(V.Y)));
		Algo::Sort(Sorted, [](const FVector2d& A, const FVector2d& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		TArray<FVector2d> P;                          // sorted(set(...)): the rounding makes near-equal points one
		for (const FVector2d& V : Sorted)
		{
			if (P.Num() == 0 || P.Last().X != V.X || P.Last().Y != V.Y) P.Add(V);
		}
		if (P.Num() < 3) return P;
		TArray<FVector2d> Lo, Up;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			while (Lo.Num() >= 2 && Cross(Lo[Lo.Num() - 2], Lo.Last(), P[i]) <= 0.0) Lo.Pop();
			Lo.Add(P[i]);
		}
		for (int32 i = P.Num() - 1; i >= 0; --i)
		{
			while (Up.Num() >= 2 && Cross(Up[Up.Num() - 2], Up.Last(), P[i]) <= 0.0) Up.Pop();
			Up.Add(P[i]);
		}
		Lo.Pop();
		Up.Pop();
		Lo.Append(Up);
		return Lo;
	}

	class FCarveJob
	{
	public:
		FCarveJob(const FHtsRoadNetwork& InNet, const FHtsCarveInputs& InInputs, const TArray<float>& InBase, TArray<float>& InZ, const FHtsGeoRef& InGeo, const FHtsCarveOptions& InOptions, FHtsCarveStats& InStats)
			: Net(InNet), Inputs(InInputs), Geo(InGeo), Stats(InStats), BaseP(InBase.GetData()), ZP(InZ.GetData())
		{
			N = Geo.LandscapeVerts;
			Corner = Geo.LandscapeCornerM();
			Quad = Geo.LandscapeQuadM;
			TilesPerSide = (N + TileSize - 1) / TileSize;
			PFlags = EParallelForFlags::Unbalanced;
			if (InOptions.bForceSingleThread) PFlags |= EParallelForFlags::ForceSingleThread;
			SoftenPasses = InOptions.SoftenPasses;
			DrainM = InOptions.VergeM + InOptions.DrainExtraM;
			SinkM = InOptions.SinkM; CutSlope = InOptions.CutSlope; FillSlope = InOptions.FillSlope; CutSlopeRock = InOptions.CutSlopeRock; RockCrossSlope = InOptions.RockCrossSlope;
			SoftenMaxM = static_cast<float>(InOptions.SoftenMaxM);
			OpeningClearM = InOptions.OpeningClearM;
			OpeningEndsM = InOptions.OpeningEndsM;
			OpeningInsetM = InOptions.OpeningInsetM;
			OpeningTaperM = FMath::Max(InOptions.OpeningTaperM, 0.5);
			OpeningMarginM = InOptions.OpeningMarginM;
			OpeningBankSlope = FMath::Max(InOptions.OpeningBankSlope, 0.05);
			bOpeningShield = InOptions.bOpeningShield;
			bBedsThroughFill = InOptions.bBedsThroughFill;
			bOpeningJoin = InOptions.bOpeningJoin;
		}

		void Prepare();
		void Run();
		void FinishStats(const TArray<float>& BaseZ, const TArray<float>& Z);
		static void FinishStatsStatic(const TArray<float>& BaseZ, const TArray<float>& Z, const FHtsGeoRef& Geo, FHtsCarveStats& Stats);

	private:
		const FHtsRoadNetwork& Net;
		const FHtsCarveInputs& Inputs;
		const FHtsGeoRef& Geo;
		FHtsCarveStats& Stats;
		const float* BaseP = nullptr;                 // natural ground: never modified
		float* ZP = nullptr;                          // the ground being carved
		int32 N = 0;
		double Corner = 0.0, Quad = 2.0;
		int32 TilesPerSide = 0;
		EParallelForFlags PFlags = EParallelForFlags::None;
		int32 SoftenPasses = 0;
		float SoftenMaxM = 2.5f;
		double DrainM = HtsCarveImpl::DrainM;       // the flat verge: wider when the result is filtered (the filter must not reach the road edge)
		double SinkM = HtsCarveImpl::SinkM, CutSlope = HtsCarveImpl::CutSlope, FillSlope = HtsCarveImpl::FillSlope;      // FHtsCarveOptions: the cross-section
		double CutSlopeRock = 0.0, RockCrossSlope = 0.6;      // R2e (FHtsCarveOptions): the rock angle where the natural ground rises steeply beyond the band
		double OpeningClearM = 0.0, OpeningEndsM = 6.0, OpeningInsetM = 1.5, OpeningTaperM = 3.0, OpeningMarginM = 0.5, OpeningBankSlope = 1.0 / 1.5;      // FHtsCarveOptions: the span openings (0 clear = off)
		bool bOpeningShield = true, bOpeningJoin = true, bBedsThroughFill = false;
		TArray<uint8> Mask;                           // face softening: 1 = moved by a cut / fill face, 2 = stamped flat (verge, surface, landmark flat), 4 = lake or river bed, 8 = a ground cell of a road's or a junction's flat band may stand on it
		uint8* MaskP = nullptr;

		// working data
		TArray<FWorkRoad> Roads;                      // network roads, then the ribbon pads that are still alive
		TArray<int32> Order;                          // indices into Roads: minor class first, highways last (stable)
		TArray<FRoadOp> RoadOps;                      // in the global order of the Python
		TArray<FRoadOp> SpanOps;
		TArray<FPadPoly> PadPolys;
		TArray<FShield> Shields;                      // per deck with an opening: what other roads hold under it
		TArray<int32> ShieldOf;                       // work road -> index in Shields, -1 for none
		TArray<FLandmarkOp> LandmarkOps;
		TArray<FLakeOp> LakeOps;
		TArray<TArray<FEdge>> LakeEdges;              // per lake: the ring edges that are long enough
		TArray<FRiverWork> RiverWork;
		TArray<FRiverOp> RiverOps;
		FTileBins RoadBins, SpanBins, PadBins, LandmarkBins, LakeBins, RiverBins;
		int32 PadPolysBuilt = 0;                      // polygons pad_polygons() makes (a few may lie off the landscape and need no work)
		int64 PadHullVertices = 0;
		double PadHullChecksum = 0.0;                 // sum of x + y over all hull vertices: compared with the Python to prove the hulls equal

		// ---- geometry of the grid
		FRect TileRect(int32 Tile) const
		{
			FRect R;
			R.I0 = (Tile % TilesPerSide) * TileSize; R.I1 = FMath::Min(N - 1, R.I0 + TileSize - 1);
			R.J0 = (Tile / TilesPerSide) * TileSize; R.J1 = FMath::Min(N - 1, R.J0 + TileSize - 1);
			return R;
		}

		/** The window of the Python (int(...) of the box and the band; i0 / i1 and j0 / j1 as there); false when it is empty (the Python `continue`). */
		bool MakeWindow(double X0, double Y0, double X1, double Y1, FRect& Out) const
		{
			Out.I0 = FMath::Max(0, TruncIndex((X0 - Corner) / Quad));
			Out.I1 = FMath::Min(N - 1, TruncIndex((X1 - Corner) / Quad) + 1);
			Out.J0 = FMath::Max(0, TruncIndex((Y0 - Corner) / Quad));
			Out.J1 = FMath::Min(N - 1, TruncIndex((Y1 - Corner) / Quad) + 1);
			return Out.I1 > Out.I0 && Out.J1 > Out.J0;
		}

		/** A window that surely contains every vertex within Margin of the box (used to shrink the work of the cheap stages; no Python counterpart). */
		FRect RectAround(double X0, double Y0, double X1, double Y1, double Margin) const
		{
			FRect R;
			R.I0 = FMath::Max(0, FloorIndex((X0 - Margin - Corner) / Quad) - 1);
			R.I1 = FMath::Min(N - 1, FloorIndex((X1 + Margin - Corner) / Quad) + 2);
			R.J0 = FMath::Max(0, FloorIndex((Y0 - Margin - Corner) / Quad) - 1);
			R.J1 = FMath::Min(N - 1, FloorIndex((Y1 + Margin - Corner) / Quad) + 2);
			return R;
		}

		// ---- preparation
		void BuildRoad(int32 WorkIdx, const TArray<FVector3d>& P, int32 Cls, double Width, bool bAllSpan, bool bStructure, bool bNoCapA = false, bool bNoCapB = false, bool bPortalCut = false, bool bDeckOpening = false, bool bFreeA = false, bool bFreeB = false, double ShoulderM = -1.0);
		void MakeChunks(int32 WorkIdx, TArray<FRoadOp>& Out) const;
		void BuildPadPolys();
		void BuildShields();
		bool Claimed(const FShield& Sh, double X, double Y) const;
		void BuildLandmarks();
		void BuildLakes();
		void BuildRivers();

		// ---- the stages
		template <typename TFunc>
		void ForTiles(const FTileBins& Bins, TFunc&& Func) const
		{
			if (Bins.Active.Num() == 0) return;
			ParallelFor(TEXT("HtsCarve"), Bins.Active.Num(), 1, [&](int32 Idx) { Func(Bins.Active[Idx]); }, PFlags);
		}

		template <typename TFunc>
		void TimedStage(const TCHAR* Name, TFunc&& Func)
		{
			const double T0 = FPlatformTime::Seconds();
			Func();
			FHtsCarveStageTime St;
			St.Name = Name;
			St.Seconds = FPlatformTime::Seconds() - T0;
			Stats.Stages.Add(St);
			UE_LOG(LogHtsWorldGen, Log, TEXT("carve stage %-22s %7.3f s"), Name, St.Seconds);
		}

		void Scan(const FSeg* Segs, int32 S0, int32 S1, uint8 SkipMask, double Cut, const FRect& Rc, int32 CapFirst, int32 CapLast, FScratch& Sc) const;
		double SampleBase(double X, double Y) const;
		void FaceClip(int64 V, double X, double Y, double Px, double Py, double D, double Flat, double Road, bool bCutOnly = false);
		void PolyDistance(const FPadPoly& P, double X, double Y, double& OutD, double& OutBx, double& OutBy) const;

		void LakeTile(int32 Tile);
		void RiverTile(int32 Tile, bool bThroughFill = false);
		void RoadTile(int32 Tile, int32 Stage);                   // 0 slopes, 1 verge, 2 surface
		void PadTile(int32 Tile, int32 Stage);
		void LandmarkTile(int32 Tile, bool bFlats);
		void SpanTile(int32 Tile, std::atomic<int64>& Count);
		std::atomic<int64> OpenedCount{ 0 };                       // ground vertices the span openings lowered (the Python's span cut leaves them)
		std::atomic<int64> ShieldedCount{ 0 };                     // ... and the ones another road or a junction surface held
		std::unique_ptr<std::atomic<uint8>[]> MidShield;           // per work road: ground within 3 m of the middle of the deck was held by another road or a junction surface
		void SoftenFaces();
	};

	// ------------------------------------------------------------------------------------------------------------------------------------------------------ preparation

	/** One road of the working list: band numbers and its segments, with the bridge / tunnel spans flagged (carve() preamble). */
	void FCarveJob::BuildRoad(int32 WorkIdx, const TArray<FVector3d>& Pin, int32 Cls, double Width, bool bAllSpan, bool bStructure, bool bNoCapA, bool bNoCapB, bool bPortalCut, bool bDeckOpening, bool bFreeA, bool bFreeB, double ShoulderM)
	{
		FWorkRoad& R = Roads[WorkIdx];
		R.Cls = Cls;
		R.Half = Width * 0.5 + (ShoulderM >= 0.0 ? ShoulderM : ClassShoulder(Cls));
		R.Flat = R.Half + DrainM;
		R.Band = R.Flat + MaxBandM;
		const TArray<FVector3d>* Src = &Pin;
		if (bDeckOpening && bAllSpan && Pin.Num() >= 2)
		{
			// the deck is cut at the ends of its abutments (OpeningEndsM from each end), so that the span is made of whole segments: a segment is a span only when both its points are, and a deck of 8 to 12 m has one
			// or two points of the data between its abutments (a deck like that stayed an ordinary road: no span, no opening)
			TArray<double> Cum;
			Cum.SetNumUninitialized(Pin.Num());
			Cum[0] = 0.0;
			for (int32 i = 1; i < Pin.Num(); ++i) Cum[i] = Cum[i - 1] + std::hypot(Pin[i].X - Pin[i - 1].X, Pin[i].Y - Pin[i - 1].Y);
			const double Tot = Cum.Last();
			if (Tot > 2.0 * OpeningEndsM + 0.5)
			{
				const double Cut0 = OpeningEndsM, Cut1 = Tot - OpeningEndsM;
				R.OwnPts.Reset();
				for (int32 i = 0; i < Pin.Num(); ++i)
				{
					R.OwnPts.Add(Pin[i]);
					if (i + 1 >= Pin.Num()) break;
					for (const double C : { Cut0, Cut1 })
					{
						if (C > Cum[i] + 1e-6 && C < Cum[i + 1] - 1e-6) R.OwnPts.Add(Pin[i] + (Pin[i + 1] - Pin[i]) * ((C - Cum[i]) / (Cum[i + 1] - Cum[i])));
					}
				}
				Src = &R.OwnPts;
			}
		}
		const TArray<FVector3d>& P = *Src;
		R.Pts = &P;
		const int32 NP = P.Num();
		R.NSeg = NP - 1;
		if (NP < 2) return;
		TArray<uint8> SpanPt;                             // per point: inside a span (the ground stays)
		TArray<double> Dcum;                              // plan arclength of every point
		Dcum.SetNumUninitialized(NP);
		Dcum[0] = 0.0;
		for (int32 i = 1; i < NP; ++i) Dcum[i] = Dcum[i - 1] + std::hypot(P[i].X - P[i - 1].X, P[i].Y - P[i - 1].Y);
		const double Total = Dcum[NP - 1];
		R.Total = Total;
		for (int32 i = 0; i < NP; ++i) { R.MinX = FMath::Min(R.MinX, P[i].X); R.MaxX = FMath::Max(R.MaxX, P[i].X); R.MinY = FMath::Min(R.MinY, P[i].Y); R.MaxY = FMath::Max(R.MaxY, P[i].Y); }
		R.MidX = P[0].X; R.MidY = P[0].Y;
		for (int32 i = 1; i < NP; ++i)
		{
			if (Dcum[i] >= 0.5 * Total)
			{
				const double L = FMath::Max(Dcum[i] - Dcum[i - 1], 1e-9), T = (0.5 * Total - Dcum[i - 1]) / L;
				R.MidX = P[i - 1].X + (P[i].X - P[i - 1].X) * T; R.MidY = P[i - 1].Y + (P[i].Y - P[i - 1].Y) * T;
				break;
			}
		}
		if (bAllSpan)
		{
			SpanPt.Init(1, NP);
			if (bStructure || bDeckOpening)
			{
				// the first / last SpanEndsM of a bridge or tunnel are carved like a road: the abutment platform, the portal cutting. A deck with a span opening has a short abutment (OpeningEndsM): the
				// Python's 6 m reach the middle of a deck of 12 m, and the round cap of the carve of such an abutment fills the valley under the span
				const double Ends = bDeckOpening ? OpeningEndsM : SpanEndsM;
				const double EndA = bFreeA ? -1.0 : Ends, EndB = bFreeB ? -1.0 : Ends;          // a tunnel end that no road leads out of is closed inside the hill: no portal cutting there
				if (bDeckOpening) { for (int32 i = 0; i < NP; ++i) SpanPt[i] = (Dcum[i] >= EndA - 1e-6 && Dcum[i] <= Total - EndB + 1e-6) ? 1 : 0; }          // (the points at the ends of the abutments belong to the span)
				else { for (int32 i = 0; i < NP; ++i) SpanPt[i] = (Dcum[i] > EndA && Dcum[i] < Total - EndB) ? 1 : 0; }
			}
		}
		R.Segs.SetNumUninitialized(R.NSeg);
		bool bAnySpan = false;
		for (int32 k = 0; k < R.NSeg; ++k)
		{
			R.Segs[k] = MakeSeg(P[k], P[k + 1]);
			R.Segs[k].Cum = Dcum[k];
			if (SpanPt.Num() > 0 && SpanPt[k] && SpanPt[k + 1]) { R.Segs[k].Flags |= SegSpan; bAnySpan = true; }
		}
		if (R.NSeg > 0)
		{
			if (bNoCapA) R.Segs[0].Flags |= SegNoCapA;
			if (bNoCapB) R.Segs[R.NSeg - 1].Flags |= SegNoCapB;
		}
		if (bPortalCut && SpanPt.Num() > 0)
		{
			// a tunnel: its first and last SpanEndsM are carved like a road (the portal cutting) but the cut stops where the stretch ends, so the hill face stands right behind the portal gallery
			for (int32 k = 0; k < R.NSeg; ++k)
			{
				if (!SpanPt[k] && SpanPt[k + 1]) R.Segs[k].Flags |= SegNoCapB;
				if (SpanPt[k] && !SpanPt[k + 1]) R.Segs[k].Flags |= SegNoCapA;
			}
		}
		R.bTaperA = !(bDeckOpening && bFreeA);
		R.bTaperB = !(bDeckOpening && bFreeB);
		if (bDeckOpening && bAnySpan)
		{
			// a bridge: the abutment is carved like a road but the carve stops where the span starts (no round cap, no fill faces into the span): the valley under the deck stays, and the span
			// opening of the last stage digs the clearance. Same rule as the tunnel portal above.
			R.bOpening = true;
			for (int32 k = 0; k < R.NSeg; ++k)
			{
				if (!SpanPt[k] && SpanPt[k + 1]) R.Segs[k].Flags |= SegNoCapB;
				if (SpanPt[k] && !SpanPt[k + 1]) R.Segs[k].Flags |= SegNoCapA;
			}
		}
	}

	/** The chunks of a road: `for c0 in range(0, nseg, CARVE_CHUNK)`, the same loop in carve() and in carve_spans() (the windows and segments are the same, only the rule per vertex differs). */
	void FCarveJob::MakeChunks(int32 WorkIdx, TArray<FRoadOp>& Out) const
	{
		const FWorkRoad& R = Roads[WorkIdx];
		const TArray<FVector3d>& P = *R.Pts;
		const int32 NSeg = R.NSeg;
		if (NSeg < 1) return;
		for (int32 C0 = 0; C0 < NSeg; C0 += CarveChunk)
		{
			const int32 S0 = FMath::Max(0, C0 - CarveMargin);
			const int32 S1 = FMath::Min(NSeg, C0 + CarveChunk + CarveMargin);
			if (S1 - S0 + 1 < 2) continue;                // len(c) < 2
			FRoadOp Op;
			Op.Road = WorkIdx; Op.C0 = C0; Op.S0 = S0; Op.S1 = S1;
			Op.MinX = Op.MaxX = P[S0].X; Op.MinY = Op.MaxY = P[S0].Y;
			for (int32 k = S0 + 1; k <= S1; ++k)
			{
				Op.MinX = FMath::Min(Op.MinX, P[k].X); Op.MaxX = FMath::Max(Op.MaxX, P[k].X);
				Op.MinY = FMath::Min(Op.MinY, P[k].Y); Op.MaxY = FMath::Max(Op.MaxY, P[k].Y);
			}
			if (!MakeWindow(Op.MinX - R.Band - R.MaxExtra, Op.MinY - R.Band - R.MaxExtra, Op.MaxX + R.Band + R.MaxExtra, Op.MaxY + R.Band + R.MaxExtra, Op.Win)) continue;
			Out.Add(Op);
		}
	}

	/** carve.py pad_polygons(): the convex hull of the pad core circle and the end rows (corners at +- half width) of every arm. */
	void FCarveJob::BuildPadPolys()
	{
		const double AngleStep = (2.0 * UE_DOUBLE_PI) / 12.0;            // np.linspace(0, 2 pi, 13)[:-1]
		for (const FHtsJunction& Jn : Net.Junctions)
		{
			const FVector2d C0(Jn.X, Jn.Y);
			const double R = Jn.CoreR;
			TArray<FVector2d> Pts;
			for (int32 k = 0; k < 12; ++k)
			{
				const double A = static_cast<double>(k) * AngleStep;
				Pts.Add(FVector2d(C0.X + R * std::cos(A), C0.Y + R * std::sin(A)));
			}
			int32 NArms = 0;
			const int32 NEnds = FMath::Min(Jn.Arms.Num(), Jn.Ends.Num());       // zip(arms, ends)
			for (int32 k = 0; k < NEnds; ++k)
			{
				const FHtsJunctionArm& Arm = Jn.Arms[k];
				const FHtsJunctionEnd& End = Jn.Ends[k];
				const int32 RoadIdx = Net.FindRoad(Arm.Uid);
				if (RoadIdx == INDEX_NONE) continue;
				const TArray<FVector3d>& PP = Net.Roads[RoadIdx].Pts;
				if (PP.Num() == 0) continue;
				const FVector2d E(Arm.Side == 0 ? PP[0].X : PP.Last().X, Arm.Side == 0 ? PP[0].Y : PP.Last().Y);
				if (std::hypot(E.X - C0.X, E.Y - C0.Y) > PadMaxArmM) continue;
				const FVector3d& Q3 = Arm.Side == 0 ? PP[FMath::Min(3, PP.Num() - 1)] : PP[FMath::Max(PP.Num() - 4, 0)];
				double Hx = E.X - Q3.X, Hy = E.Y - Q3.Y;
				const double Hn = std::hypot(Hx, Hy);
				if (Hn < 1e-6) continue;
				Hx /= Hn; Hy /= Hn;
				const double Nx = -Hy, Ny = Hx;
				const double Half = End.Width * 0.5 + ClassShoulder(End.Cls);
				Pts.Add(FVector2d(E.X + Nx * Half, E.Y + Ny * Half));
				Pts.Add(FVector2d(E.X - Nx * Half, E.Y - Ny * Half));
				Pts.Add(E);
				++NArms;
			}
			if (NArms < 2) continue;
			const TArray<FVector2d> Hull = ConvexHull(Pts);
			if (Hull.Num() < 3) continue;
			++PadPolysBuilt;
			PadHullVertices += Hull.Num();
			for (const FVector2d& V : Hull) PadHullChecksum += V.X + V.Y;
			FPadPoly Pg;
			Pg.Z = Jn.Z;
			Pg.MinX = Pg.MaxX = Hull[0].X; Pg.MinY = Pg.MaxY = Hull[0].Y;
			for (const FVector2d& V : Hull)
			{
				Pg.MinX = FMath::Min(Pg.MinX, V.X); Pg.MaxX = FMath::Max(Pg.MaxX, V.X);
				Pg.MinY = FMath::Min(Pg.MinY, V.Y); Pg.MaxY = FMath::Max(Pg.MaxY, V.Y);
			}
			for (int32 i = 0; i < Hull.Num(); ++i)
			{
				const FVector2d& A = Hull[i];
				const FVector2d& B = Hull[(i + 1) % Hull.Num()];
				FEdge Ed;
				Ed.Ax = A.X; Ed.Ay = A.Y; Ed.Abx = B.X - A.X; Ed.Aby = B.Y - A.Y;
				Ed.L2 = Ed.Abx * Ed.Abx + Ed.Aby * Ed.Aby;
				if (Ed.L2 < 1e-9) continue;
				Pg.Edges.Add(Ed);
			}
			const double Band = DrainM + MaxBandM;
			if (!MakeWindow(Pg.MinX - Band, Pg.MinY - Band, Pg.MaxX + Band, Pg.MaxY + Band, Pg.Win)) continue;
			PadPolys.Add(MoveTemp(Pg));
		}
		// the junction surfaces of the mesh run
		for (const FHtsCarvePadHull& Hl : Inputs.PadHulls)
		{
			if (Hl.Pts.Num() < 3) continue;
			++PadPolysBuilt;
			FPadPoly Pg;
			Pg.Z = Hl.Z;
			Pg.bSpan = Hl.bSpan;
			Pg.GridX0 = Hl.GridX0; Pg.GridY0 = Hl.GridY0; Pg.GridStep = Hl.GridStep; Pg.GridNx = Hl.GridNx; Pg.GridNy = Hl.GridNy; Pg.GridZ = Hl.GridZ;
			Pg.MinX = Pg.MaxX = Hl.Pts[0].X; Pg.MinY = Pg.MaxY = Hl.Pts[0].Y;
			for (const FVector2d& V : Hl.Pts)
			{
				Pg.MinX = FMath::Min(Pg.MinX, V.X); Pg.MaxX = FMath::Max(Pg.MaxX, V.X);
				Pg.MinY = FMath::Min(Pg.MinY, V.Y); Pg.MaxY = FMath::Max(Pg.MaxY, V.Y);
			}
			for (int32 i = 0; i < Hl.Pts.Num(); ++i)
			{
				const FVector2d& A = Hl.Pts[i];
				const FVector2d& B = Hl.Pts[(i + 1) % Hl.Pts.Num()];
				FEdge Ed;
				Ed.Ax = A.X; Ed.Ay = A.Y; Ed.Abx = B.X - A.X; Ed.Aby = B.Y - A.Y;
				Ed.L2 = Ed.Abx * Ed.Abx + Ed.Aby * Ed.Aby;
				if (Ed.L2 < 1e-9) continue;
				Pg.Edges.Add(Ed);
			}
			const double Band = DrainM + MaxBandM;
			if (!MakeWindow(Pg.MinX - Band, Pg.MinY - Band, Pg.MaxX + Band, Pg.MaxY + Band, Pg.Win)) continue;
			PadPolys.Add(MoveTemp(Pg));
		}
	}

	/** carve_junctions(): the landmark terraces. */
	/** For every deck with an opening: the segments of other roads and the junction surfaces that lie under its footprint. A hill road or a village street 8 m from a viaduct keeps its ground; the opening is cut where nothing else stands. */
	void FCarveJob::BuildShields()
	{
		ShieldOf.Init(-1, Roads.Num());
		MidShield = std::make_unique<std::atomic<uint8>[]>(Roads.Num());
		for (int32 i = 0; i < Roads.Num(); ++i) MidShield[i].store(0);
		if (!bOpeningShield) return;
		TArray<int32> Decks;
		for (int32 i = 0; i < Roads.Num(); ++i) { if (Roads[i].bOpening) { ShieldOf[i] = Decks.Num(); Decks.Add(i); } }
		Shields.SetNum(Decks.Num());
		if (Decks.Num() == 0) return;
		ParallelFor(TEXT("HtsCarveShields"), Decks.Num(), 16, [&](int32 K)
		{
			const int32 Di = Decks[K];
			const FWorkRoad& D = Roads[Di];
			const double Reach = D.Half + OpeningMarginM + (OpeningClearM - SinkM) / OpeningBankSlope + 12.0;       // plus the widest flat band of another road
			const double X0 = D.MinX - Reach, X1 = D.MaxX + Reach, Y0 = D.MinY - Reach, Y1 = D.MaxY + Reach;
			FShield& Sh = Shields[K];
			for (int32 J = 0; J < Roads.Num(); ++J)
			{
				if (J == Di) continue;
				const FWorkRoad& O = Roads[J];
				if (O.NSeg < 1 || O.MaxX < X0 || O.MinX > X1 || O.MaxY < Y0 || O.MinY > Y1) continue;
				for (int32 k = 0; k < O.Segs.Num(); ++k)
				{
					const FSeg& S = O.Segs[k];
					if (S.Flags & (SegDegenerate | SegSpan)) continue;
					if (FMath::Max(S.Ax, S.Bx) < X0 || FMath::Min(S.Ax, S.Bx) > X1 || FMath::Max(S.Ay, S.By) < Y0 || FMath::Min(S.Ay, S.By) > Y1) continue;
					FShieldSeg C;
					C.Ax = S.Ax; C.Ay = S.Ay; C.Abx = S.Abx; C.Aby = S.Aby; C.InvLen = 1.0 / std::sqrt(S.L2); C.Reach = O.Half + 1.2;      // the carriageway and its shoulders and a little more: the road edge must not hang over the trench
					C.bCapA = k > 0 && !(O.Segs[k - 1].Flags & (SegDegenerate | SegSpan)) && !(S.Flags & SegNoCapA);
					C.bCapB = k + 1 < O.Segs.Num() && !(O.Segs[k + 1].Flags & (SegDegenerate | SegSpan)) && !(S.Flags & SegNoCapB);
					Sh.Segs.Add(C);
				}
			}
			for (int32 P = 0; P < PadPolys.Num(); ++P)
			{
				const FPadPoly& Pg = PadPolys[P];
				if (Pg.MaxX < X0 || Pg.MinX > X1 || Pg.MaxY < Y0 || Pg.MinY > Y1) continue;
				Sh.Pads.Add(P);
			}
			FRect Win;
			if (MakeWindow(X0, Y0, X1, Y1, Win))
			{
				for (int32 Rk = 0; Rk < RiverOps.Num(); ++Rk) { if (!Intersect(Win, RiverOps[Rk].Win).IsEmpty()) Sh.RiverOps.Add(Rk); }
			}
		}, PFlags);
		int64 NSegs = 0, NPads = 0, NRivers = 0;
		for (const FShield& Sh : Shields) { NSegs += Sh.Segs.Num(); NPads += Sh.Pads.Num(); NRivers += Sh.RiverOps.Num(); }
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: %d decks get a span opening; under their footprints %lld road segments and %lld junction surfaces hold ground, %lld river chunks are cut again"), Decks.Num(), NSegs, NPads, NRivers);
	}

	bool FCarveJob::Claimed(const FShield& Sh, double X, double Y) const
	{
		for (const FShieldSeg& C : Sh.Segs)
		{
			const double Dx = X - C.Ax, Dy = Y - C.Ay;
			const double T = (Dx * C.Abx + Dy * C.Aby) * C.InvLen * C.InvLen;           // where the vertex projects on the segment: 0 to 1 = beside it
			double Dist;
			if (T < 0.0) { if (!C.bCapA) continue; Dist = std::hypot(Dx, Dy); }          // beyond the start: only at a bend (the round end of a road that runs into the deck is no claim)
			else if (T > 1.0) { if (!C.bCapB) continue; Dist = std::hypot(Dx - C.Abx, Dy - C.Aby); }
			else Dist = FMath::Abs(Dx * C.Aby - Dy * C.Abx) * C.InvLen;
			if (Dist <= C.Reach) return true;
		}
		for (const int32 P : Sh.Pads)
		{
			double Dd, Bx, By;
			PolyDistance(PadPolys[P], X, Y, Dd, Bx, By);
			if (Dd <= 0.6) return true;                                                  // the junction surface itself
		}
		return false;
	}

	void FCarveJob::BuildLandmarks()
	{
		for (const FHtsCarveLandmark& Lm : Inputs.Landmarks)
		{
			FLandmarkOp Op;
			Op.X = Lm.X; Op.Y = Lm.Y;
			Op.Flat = Lm.R + JunctionExtraM + DrainM;
			Op.Band = Op.Flat + MaxBandM;
			Op.Road = Lm.Z - SinkM;
			if (!MakeWindow(Lm.X - Op.Band, Lm.Y - Op.Band, Lm.X + Op.Band, Lm.Y + Op.Band, Op.Win)) continue;
			LandmarkOps.Add(Op);
		}
	}

	/** carve_lakes(): window of the shore polygon plus 4 m. */
	void FCarveJob::BuildLakes()
	{
		LakeEdges.SetNum(Inputs.Lakes.Num());
		for (int32 L = 0; L < Inputs.Lakes.Num(); ++L)
		{
			const FHtsCarveLake& Lk = Inputs.Lakes[L];
			const int32 NP = Lk.Pts.Num();
			if (NP < 3) continue;                         // fewer than 3 corners enclose nothing
			double X0 = Lk.Pts[0].X, X1 = X0, Y0 = Lk.Pts[0].Y, Y1 = Y0;
			for (const FVector2d& P : Lk.Pts)
			{
				X0 = FMath::Min(X0, P.X); X1 = FMath::Max(X1, P.X);
				Y0 = FMath::Min(Y0, P.Y); Y1 = FMath::Max(Y1, P.Y);
			}
			FLakeOp Op;
			Op.Lake = L;
			if (!MakeWindow(X0 - LakeBandM, Y0 - LakeBandM, X1 + LakeBandM, Y1 + LakeBandM, Op.Win)) continue;
			for (int32 k = 0; k < NP; ++k)
			{
				const FVector2d& A = Lk.Pts[k];
				const FVector2d& B = Lk.Pts[(k + 1) % NP];
				FEdge Ed;
				Ed.Ax = A.X; Ed.Ay = A.Y; Ed.Abx = B.X - A.X; Ed.Aby = B.Y - A.Y;
				Ed.L2 = Ed.Abx * Ed.Abx + Ed.Aby * Ed.Aby;
				if (Ed.L2 < 1e-9) continue;
				LakeEdges[L].Add(Ed);
			}
			LakeOps.Add(Op);
		}
	}

	/** carve_rivers(): chunks of 24 segments (25 points), each with its own window. */
	void FCarveJob::BuildRivers()
	{
		RiverWork.SetNum(Inputs.Rivers.Num());
		for (int32 V = 0; V < Inputs.Rivers.Num(); ++V)
		{
			const FHtsCarveRiver& Rv = Inputs.Rivers[V];
			FRiverWork& W = RiverWork[V];
			W.Depth = Rv.DepthM > 0.0 ? Rv.DepthM : RiverDepthM;
			W.Hb = Rv.HalfBedM >= 0.0 ? Rv.HalfBedM : FMath::Max(1.0, Rv.Width * 0.5 - 1.5);
			W.Band = W.Hb + W.Depth / BankSlope + 8.0;
			const int32 NP = Rv.Pts.Num();
			W.Segs.SetNumUninitialized(FMath::Max(NP - 1, 0));
			for (int32 k = 0; k + 1 < NP; ++k) 
			{
				W.Segs[k] = MakeSeg(Rv.Pts[k], Rv.Pts[k + 1]);
				if (!(Rv.ThroughFill.IsValidIndex(k + 1) && Rv.ThroughFill[k] && Rv.ThroughFill[k + 1])) W.Segs[k].Flags |= SegNoFill;
			}
			for (int32 C0 = 0; C0 < NP; C0 += 24)
			{
				const int32 CEnd = FMath::Min(C0 + 24, NP - 1);              // last point of the chunk (p[c0:c0+25])
				if (CEnd <= C0) continue;                                     // one point: no segment, the Python changes nothing
				double X0 = Rv.Pts[C0].X, X1 = X0, Y0 = Rv.Pts[C0].Y, Y1 = Y0;
				for (int32 k = C0 + 1; k <= CEnd; ++k)
				{
					X0 = FMath::Min(X0, Rv.Pts[k].X); X1 = FMath::Max(X1, Rv.Pts[k].X);
					Y0 = FMath::Min(Y0, Rv.Pts[k].Y); Y1 = FMath::Max(Y1, Rv.Pts[k].Y);
				}
				FRiverOp Op;
				Op.River = V; Op.S0 = C0; Op.S1 = CEnd;
				if (!MakeWindow(X0 - W.Band, Y0 - W.Band, X1 + W.Band, Y1 + W.Band, Op.Win)) continue;
				RiverOps.Add(Op);
			}
		}
	}

	void FCarveJob::Prepare()
	{
		const double T0 = FPlatformTime::Seconds();
		FHtsRoadClasses::All();                           // build the class table on this thread

		// the working roads: the network's, then the ribbon pads whose two roads still exist (main(): `allr = roads + rbs`)
		const int32 NumNet = Net.Roads.Num();
		// the road ends at a tunnel portal: a two-arm junction of a tunnel and a road (the road is the approach), and the tunnel arm of any junction
		TSet<int64> PortalEnds;
		for (const FHtsJunction& Jn : Net.Junctions)
		{
			for (const FHtsJunctionArm& A : Jn.Arms)
			{
				const int32 Ri = Net.FindRoad(A.Uid);
				if (Ri != INDEX_NONE && OpeningClearM > 0.0 && Net.Roads[Ri].bBridge && !Net.Roads[Ri].bTunnel && Jn.Arms.Num() == 2)
				{
					// a bridge with a span opening: the road that leads to it stops its round cap and fill faces at the abutment (they would reach 10 m and more under the deck and dam the valley)
					for (const FHtsJunctionArm& B : Jn.Arms)
					{
						const int32 Rb = Net.FindRoad(B.Uid);
						if (Rb != INDEX_NONE && !(B.Uid == A.Uid && B.Side == A.Side) && !Net.Roads[Rb].bBridge && !Net.Roads[Rb].bTunnel) PortalEnds.Add(static_cast<int64>(B.Uid) * 2 + B.Side);
					}
					continue;
				}
				if (Ri == INDEX_NONE || !Net.Roads[Ri].bTunnel) continue;
				PortalEnds.Add(static_cast<int64>(A.Uid) * 2 + A.Side);
				if (Jn.Arms.Num() == 2) { for (const FHtsJunctionArm& B : Jn.Arms) PortalEnds.Add(static_cast<int64>(B.Uid) * 2 + B.Side); }
			}
		}
		// a deck whose end meets the end of another deck at a node of two arms is one bridge with the other: no abutment there, the span goes on through the node (without it the two abutments back to back, with
		// their faces, are a dam of 4 m across the valley in the middle of the bridge)
		TSet<int64> JoinedDecks;
		if (OpeningClearM > 0.0 && bOpeningJoin)
		{
			for (const FHtsJunction& Jn : Net.Junctions)
			{
				if (Jn.Arms.Num() != 2) continue;
				const int32 Ra = Net.FindRoad(Jn.Arms[0].Uid), Rb = Net.FindRoad(Jn.Arms[1].Uid);
				if (Ra == INDEX_NONE || Rb == INDEX_NONE || Ra == Rb) continue;
				const FHtsRoad &A = Net.Roads[Ra], &B = Net.Roads[Rb];
				if (A.bBridge && !A.bTunnel && B.bBridge && !B.bTunnel)
				{
					JoinedDecks.Add(static_cast<int64>(A.Uid) * 2 + Jn.Arms[0].Side);
					JoinedDecks.Add(static_cast<int64>(B.Uid) * 2 + Jn.Arms[1].Side);
				}
			}
		}
		TSet<int32> SkipUids;
		{
			TArray<FString> Parts;
			FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_CARVE_SKIP_UIDS")).ParseIntoArray(Parts, TEXT(","), true);
			for (const FString& Pt : Parts) SkipUids.Add(FCString::Atoi(*Pt));
		}
		TArray<int32> LiveRibbons;
		for (int32 i = 0; i < Inputs.Ribbons.Num(); ++i)
		{
			bool bAlive = true;
			for (const int32 Uid : Inputs.Ribbons[i].Uids)
			{
				if (Net.FindRoad(Uid) == INDEX_NONE) { bAlive = false; break; }
			}
			if (bAlive) LiveRibbons.Add(i);
		}
		Roads.SetNum(NumNet + LiveRibbons.Num());
		ParallelFor(TEXT("HtsCarvePrepare"), Roads.Num(), 64, [&](int32 i)
		{
			if (i < NumNet)
			{
				const FHtsRoad& R = Net.Roads[i];
				// bridge / tunnel decks: `span = bridge, or tunnel when bridge is false`, all points; a structure keeps SpanEndsM at both ends carved like a road
				BuildRoad(i, R.Pts, R.Cls, R.Width, R.bBridge || R.bTunnel, !R.Structure.IsEmpty(), PortalEnds.Contains(static_cast<int64>(R.Uid) * 2), PortalEnds.Contains(static_cast<int64>(R.Uid) * 2 + 1), R.bTunnel, OpeningClearM > 0.0 && R.bBridge && !R.bTunnel,
					R.bTunnel ? !PortalEnds.Contains(static_cast<int64>(R.Uid) * 2) : JoinedDecks.Contains(static_cast<int64>(R.Uid) * 2), R.bTunnel ? !PortalEnds.Contains(static_cast<int64>(R.Uid) * 2 + 1) : JoinedDecks.Contains(static_cast<int64>(R.Uid) * 2 + 1), R.ShoulderM);          // an end of a tunnel that no road leads out of is closed inside the hill
				if (SkipUids.Contains(R.Uid)) { for (FSeg& Sg : Roads[i].Segs) Sg.Flags |= SegDegenerate; }          // debugging aid: HTS_CARVE_SKIP_UIDS=25154,103 leaves these roads out of the carve
				if (R.Apexes.Num() && Roads[i].Pts)
				{
					// the widened apex of a hairpin: the ground under the wider surface is cut / filled as the road is, on the outer side only (the island inside the turn holds the other leg up)
					FWorkRoad& W = Roads[i];
					const TArray<FVector3d>& Wp = *W.Pts;
					for (int32 k = 0; k < W.NSeg; ++k)
					{
						for (const FHtsApex& Ap : R.Apexes)
						{
							const double E = FMath::Max(Ap.ExtraAt(Wp[k], W.Half) * R.ApexEndFade(Wp[k]), Ap.ExtraAt(Wp[k + 1], W.Half) * R.ApexEndFade(Wp[k + 1]));
							if (E > W.Segs[k].Extra) { W.Segs[k].Extra = E; W.Segs[k].ExCx = Ap.X; W.Segs[k].ExCy = Ap.Y; }
						}
						W.MaxExtra = FMath::Max(W.MaxExtra, W.Segs[k].Extra);
					}
				}
				if (R.bTunnel)
				{
					int32 SpanSegs = 0;
					for (const FSeg& Sg : Roads[i].Segs) SpanSegs += (Sg.Flags & SegSpan) ? 1 : 0;
					UE_LOG(LogHtsWorldGen, Log, TEXT("carve: tunnel road %d: %d points, %d of %d segments keep the ground (structure '%s')"), R.Uid, R.Pts.Num(), SpanSegs, Roads[i].NSeg, *R.Structure);
				}
			}
			else
			{
				const FHtsCarveRibbon& Rb = Inputs.Ribbons[LiveRibbons[i - NumNet]];
				BuildRoad(i, Rb.Pts, Rb.Cls, Rb.Width, false, false);
			}
		}, PFlags);
		Stats.Roads = NumNet;
		Stats.Ribbons = LiveRibbons.Num();
		for (int32 i = 0; i < NumNet; ++i) { if (Roads[i].bOpening) ++Stats.OpeningDecks; }

		// minor class first, highways last; equal classes keep their order (Python sorted() is stable)
		Order.Reset();
		for (int32 i = 0; i < Roads.Num(); ++i) Order.Add(i);
		Algo::Sort(Order, [this](int32 A, int32 B) { return Roads[A].Cls != Roads[B].Cls ? Roads[A].Cls > Roads[B].Cls : A < B; });
		for (const int32 WorkIdx : Order) MakeChunks(WorkIdx, RoadOps);
		// carve_spans(): the network's own roads that are bridges and not tunnels, in file order
		for (int32 i = 0; i < NumNet; ++i)
		{
			if (Net.Roads[i].bBridge && !Net.Roads[i].bTunnel) MakeChunks(i, SpanOps);
		}
		Stats.RoadChunks = RoadOps.Num();
		Stats.SpanChunks = SpanOps.Num();

		BuildPadPolys();
		BuildLandmarks();
		BuildLakes();
		BuildRivers();
		BuildShields();
		Stats.PadPolygons = PadPolysBuilt;
		Stats.Landmarks = LandmarkOps.Num();
		Stats.Lakes = LakeOps.Num();
		Stats.Rivers = Inputs.Rivers.Num();

		TArray<FRect> Rects;
		auto Bin = [&](FTileBins& Bins, auto&& GetRect, int32 Count)
		{
			Rects.Reset();
			for (int32 i = 0; i < Count; ++i) Rects.Add(GetRect(i));
			Bins.Build(Rects, TilesPerSide);
		};
		Bin(RoadBins, [&](int32 i) { return RoadOps[i].Win; }, RoadOps.Num());
		Bin(SpanBins, [&](int32 i) { return SpanOps[i].Win; }, SpanOps.Num());
		Bin(PadBins, [&](int32 i) { return PadPolys[i].Win; }, PadPolys.Num());
		Bin(LandmarkBins, [&](int32 i) { return LandmarkOps[i].Win; }, LandmarkOps.Num());
		Bin(LakeBins, [&](int32 i) { return LakeOps[i].Win; }, LakeOps.Num());
		Bin(RiverBins, [&](int32 i) { return RiverOps[i].Win; }, RiverOps.Num());
		Stats.PrepareSeconds = FPlatformTime::Seconds() - T0;
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve prepared in %.3f s: %d roads + %d ribbon pads, %d road chunks, %d span chunks, %d pad polygons (%lld hull vertices, checksum %.3f), %d landmarks, %d lakes, %d river chunks"),
			Stats.PrepareSeconds, Stats.Roads, Stats.Ribbons, RoadOps.Num(), SpanOps.Num(), PadPolysBuilt, PadHullVertices, PadHullChecksum, LandmarkOps.Num(), LakeOps.Num(), RiverOps.Num());
	}

	// ------------------------------------------------------------------------------------------------------------------------------------------------------ shared pieces

	/**
	 * The nearest segment search of the Python loops (`for k, (a, b) in enumerate(zip(c[:-1], c[1:]))` with `closer = d < best_d`): for every vertex of Rc the first segment of
	 * [S0, S1) at the least distance (squared here, the root is taken only for the winner). Segments with a flag in SkipMask are left out. Only vertices within Cut of a segment are
	 * visited by that segment: a vertex farther than Cut from every segment is not changed by any stage that calls this, so the winner stays the same wherever it matters.
	 * CapFirst / CapLast: the segment index whose start / end has no round cap (carve_spans), -1 for none.
	 * Result in Sc: K = winning segment (-1 none), D2 = its squared distance.
	 */
	void FCarveJob::Scan(const FSeg* Segs, int32 S0, int32 S1, uint8 SkipMask, double Cut, const FRect& Rc, int32 CapFirst, int32 CapLast, FScratch& Sc) const
	{
		const int32 W = Rc.Width();
		const int32 Count = W * Rc.Height();
		Sc.D2.SetNumUninitialized(Count);
		Sc.K.SetNumUninitialized(Count);
		double* const D2 = Sc.D2.GetData();
		int32* const K = Sc.K.GetData();
		for (int32 i = 0; i < Count; ++i) { D2[i] = Inf; K[i] = -1; }
		for (int32 S = S0; S < S1; ++S)
		{
			const FSeg& G = Segs[S];
			if (G.Flags & SkipMask) continue;
			const double MinX = FMath::Min(G.Ax, G.Bx) - Cut, MaxX = FMath::Max(G.Ax, G.Bx) + Cut;
			const double MinY = FMath::Min(G.Ay, G.By) - Cut, MaxY = FMath::Max(G.Ay, G.By) + Cut;
			const int32 Ia = FMath::Max(Rc.I0, FloorIndex((MinX - Corner) / Quad));
			const int32 Ib = FMath::Min(Rc.I1, FloorIndex((MaxX - Corner) / Quad) + 1);
			const int32 Ja = FMath::Max(Rc.J0, FloorIndex((MinY - Corner) / Quad));
			const int32 Jb = FMath::Min(Rc.J1, FloorIndex((MaxY - Corner) / Quad) + 1);
			if (Ia > Ib || Ja > Jb) continue;
			const double Ax = G.Ax, Ay = G.Ay, Abx = G.Abx, Aby = G.Aby, L2 = G.L2;
			const bool bCapLo = S == CapFirst, bCapHi = S == CapLast;
			for (int32 J = Ja; J <= Jb; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				const double RowTerm = (Y - Ay) * Aby;
				double* const RowD2 = D2 + static_cast<int64>(J - Rc.J0) * W - Rc.I0;
				int32* const RowK = K + static_cast<int64>(J - Rc.J0) * W - Rc.I0;
				for (int32 I = Ia; I <= Ib; ++I)
				{
					const double X = Corner + static_cast<double>(I) * Quad;
					const double TRaw = ((X - Ax) * Abx + RowTerm) / L2;
					if ((bCapLo && TRaw < 0.0) || (bCapHi && TRaw > 1.0)) continue;
					const double T = FMath::Clamp(TRaw, 0.0, 1.0);
					const double Ex = X - (Ax + T * Abx);
					const double Ey = Y - (Ay + T * Aby);
					const double Dd = Ex * Ex + Ey * Ey;
					if (Dd < RowD2[I]) { RowD2[I] = Dd; RowK[I] = S; }
				}
			}
		}
	}

	/** carve.py sample_z(base, x, y): bilinear height of the natural ground (the clamp 1.001 is the Python's). */
	double FCarveJob::SampleBase(double X, double Y) const
	{
		const double MaxU = static_cast<double>(N) - 1.001;
		const double Fi = FMath::Clamp((X - Corner) / Quad, 0.0, MaxU);
		const double Fj = FMath::Clamp((Y - Corner) / Quad, 0.0, MaxU);
		const int32 I = static_cast<int32>(Fi), J = static_cast<int32>(Fj);
		const double A = Fi - I, B = Fj - J;
		const float* R0 = BaseP + static_cast<int64>(J) * N + I;
		const float* R1 = R0 + N;
		return (static_cast<double>(R0[0]) * (1.0 - A) + static_cast<double>(R0[1]) * A) * (1.0 - B) + (static_cast<double>(R1[0]) * (1.0 - A) + static_cast<double>(R1[1]) * A) * B;
	}

	/**
	 * carve.py face_bounds() + np.clip: the cut / fill face that DAYLIGHTS. The earthwork thickness at the edge of the flat band (road surface against the natural ground there, measured on
	 * the ray from the road point (Px, Py) to this vertex) shrinks linearly with the run beyond the band and is added to / taken from the natural ground; the current ground is clipped into
	 * that bound. D is the distance from the road point, Flat the half width of the flat band, Road the road level (already minus SinkM).
	 */
	void FCarveJob::FaceClip(int64 V, double X, double Y, double Px, double Py, double D, double Flat, double Road, bool bCutOnly)
	{
		const double K = Flat / FMath::Max(D, 1e-6);
		const double Ex = Px + (X - Px) * K;
		const double Ey = Py + (Y - Py) * K;
		const double BaseE = SampleBase(Ex, Ey);
		const double HEdge = Road - BaseE;                               // > 0: the road is on fill at this side, < 0: in cut
		const double Out = FMath::Max(D - Flat, 0.0);
		const double Nat = static_cast<double>(BaseP[V]);
		// R2e: the rock angle where the natural ground rises at least RockCrossSlope per metre from the band edge to this vertex (IRC:SP:48-2023 cl. 1.4.1(b); the cross slope as the geology proxy)
		const double CutS = (CutSlopeRock > 0.0 && Out > 0.25 && (Nat - BaseE) / Out >= RockCrossSlope) ? CutSlopeRock : CutSlope;
		const double FillT = FMath::Max(HEdge - Out * FillSlope, 0.0);
		const double CutT = FMath::Max(-HEdge - Out * CutS, 0.0);
		double Cur = static_cast<double>(ZP[V]);
		if (FillT > 0.0 && !bCutOnly) Cur = FMath::Max(Cur, Nat + FillT);             // lower bound
		if (CutT > 0.0) Cur = FMath::Min(Cur, Nat - CutT);               // upper bound
		const float NewZ = static_cast<float>(Cur);
		if (MaskP && NewZ != ZP[V]) MaskP[V] |= 1;
		ZP[V] = NewZ;
	}

	/** carve.py _poly_distance() for one vertex: distance to a convex counter-clockwise polygon (0 inside) and the nearest boundary point. */
	void FCarveJob::PolyDistance(const FPadPoly& P, double X, double Y, double& OutD, double& OutBx, double& OutBy) const
	{
		double Best = Inf;
		int32 BestEdge = -1;
		bool bInside = true;
		const FEdge* Edges = P.Edges.GetData();
		const int32 NE = P.Edges.Num();
		for (int32 E = 0; E < NE; ++E)
		{
			const FEdge& G = Edges[E];
			const double TRaw = ((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2;
			const double T = FMath::Clamp(TRaw, 0.0, 1.0);
			const double Ex = X - (G.Ax + T * G.Abx);
			const double Ey = Y - (G.Ay + T * G.Aby);
			const double Dd = Ex * Ex + Ey * Ey;
			if (Dd < Best) { Best = Dd; BestEdge = E; }
			if (G.Abx * (Y - G.Ay) - G.Aby * (X - G.Ax) < 0.0) bInside = false;     // inside is on the left of every edge
		}
		OutD = 0.0; OutBx = 0.0; OutBy = 0.0;
		if (BestEdge < 0) { OutD = bInside ? 0.0 : Inf; return; }
		const FEdge& G = Edges[BestEdge];
		const double TRaw = ((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2;
		const double T = FMath::Clamp(TRaw, 0.0, 1.0);
		OutBx = G.Ax + T * G.Abx;
		OutBy = G.Ay + T * G.Aby;
		OutD = bInside ? 0.0 : std::hypot(X - OutBx, Y - OutBy);
	}

	// ------------------------------------------------------------------------------------------------------------------------------------------------------ the stages

	/** carve_lakes(): inside the shore polygon the ground drops from the water level with a 1 : 2 underwater slope down to the lake depth. Cut only. */
	void FCarveJob::LakeTile(int32 Tile)
	{
		const FRect T = TileRect(Tile);
		for (const int32 OpIdx : LakeBins.Get(Tile))
		{
			const FLakeOp& Op = LakeOps[OpIdx];
			const FHtsCarveLake& Lk = Inputs.Lakes[Op.Lake];
			const TArray<FEdge>& Edges = LakeEdges[Op.Lake];
			const FRect Rc = Intersect(T, Op.Win);
			const int32 NP = Lk.Pts.Num();
			for (int32 J = Rc.J0; J <= Rc.J1; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				for (int32 I = Rc.I0; I <= Rc.I1; ++I)
				{
					const double X = Corner + static_cast<double>(I) * Quad;
					bool bInside = false;                 // inside_poly(): even-odd rule
					for (int32 k = 0; k < NP; ++k)
					{
						const FVector2d& A = Lk.Pts[k];
						const FVector2d& C = Lk.Pts[(k + 1) % NP];
						if (A.Y == C.Y) continue;
						if ((A.Y > Y) != (C.Y > Y))
						{
							const double XInt = A.X + (Y - A.Y) * (C.X - A.X) / (C.Y - A.Y);
							if (X < XInt) bInside = !bInside;
						}
					}
					if (!bInside) continue;
					double Best = Inf;
					for (const FEdge& G : Edges)
					{
						const double T2 = FMath::Clamp(((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2, 0.0, 1.0);
						Best = FMath::Min(Best, std::hypot(X - (G.Ax + T2 * G.Abx), Y - (G.Ay + T2 * G.Aby)));
					}
					const double Bed = Lk.Z - FMath::Min(Lk.Depth, Best * 0.5);
					const int64 V = static_cast<int64>(J) * N + I;
					ZP[V] = static_cast<float>(FMath::Min(static_cast<double>(ZP[V]), Bed));
					if (MaskP) MaskP[V] |= 4;
				}
			}
		}
	}

	/** carve_rivers(): a flat bed RIVER_DEPTH_M under the water surface across the river width, banks rising 1 : 1.5 to the natural ground. Cut only.
	 *  bThroughFill (FHtsCarveOptions::bBedsThroughFill): the second run after the roads, only the bed and one cell of bank, only where the river allows it, never a flat band or the cells beside it. */
	void FCarveJob::RiverTile(int32 Tile, bool bThroughFill)
	{
		const FRect T = TileRect(Tile);
		FScratch Sc;
		for (const int32 OpIdx : RiverBins.Get(Tile))
		{
			const FRiverOp& Op = RiverOps[OpIdx];
			const FRiverWork& W = RiverWork[Op.River];
			const FRect Rc = Intersect(T, Op.Win);
			if (Rc.IsEmpty()) continue;
			Scan(W.Segs.GetData(), Op.S0, Op.S1, bThroughFill ? SegDegenerate | SegNoFill : SegDegenerate, W.Band, Rc, -1, -1, Sc);
			const int32 Wd = Rc.Width();
			for (int32 J = Rc.J0; J <= Rc.J1; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				const int32 Row = (J - Rc.J0) * Wd - Rc.I0;
				for (int32 I = Rc.I0; I <= Rc.I1; ++I)
				{
					const int32 K = Sc.K[Row + I];
					if (K < 0) continue;
					const double X = Corner + static_cast<double>(I) * Quad;
					const FSeg& G = W.Segs[K];
					const double Tt = FMath::Clamp(((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2, 0.0, 1.0);
					const double D = std::hypot(X - (G.Ax + Tt * G.Abx), Y - (G.Ay + Tt * G.Aby));
					if (D > (bThroughFill ? W.Hb + Quad : W.Band)) continue;
					const double Upper = (G.Az + Tt * G.Dz) - W.Depth + FMath::Max(D - W.Hb, 0.0) * BankSlope;
					const int64 V = static_cast<int64>(J) * N + I;
					if (bThroughFill && (MaskP[V] & (2 | 8))) continue;
					ZP[V] = static_cast<float>(FMath::Min(static_cast<double>(ZP[V]), Upper));
					if (MaskP) MaskP[V] |= 4;
				}
			}
		}
	}

	/**
	 * carve() for one tile and one stage: 'slopes' = the cut / fill faces outside the road's flat band (the ground is only clipped into the faces' bounds); 'verge' = the strip beyond
	 * the shoulder, set hard; 'surface' = carriageway + shoulders, set hard. A vertex is decided by the chunk that owns its nearest segment.
	 */
	void FCarveJob::RoadTile(int32 Tile, int32 Stage)
	{
		const FRect T = TileRect(Tile);
		FScratch Sc;
		for (const int32 OpIdx : RoadBins.Get(Tile))
		{
			const FRoadOp& Op = RoadOps[OpIdx];
			const FWorkRoad& R = Roads[Op.Road];
			const double Cut = (Stage == 0 ? R.Band : (Stage == 1 ? R.Flat : R.Half)) + R.MaxExtra;
			FRect Rc = Intersect(T, Op.Win);
			if (Stage != 0) Rc = Intersect(Rc, RectAround(Op.MinX, Op.MinY, Op.MaxX, Op.MaxY, Cut));
			if (Rc.IsEmpty()) continue;
			Scan(R.Segs.GetData(), Op.S0, Op.S1, SegDegenerate | SegSpan, Cut, Rc, -1, -1, Sc);
			const int32 Wd = Rc.Width();
			for (int32 J = Rc.J0; J <= Rc.J1; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				const int32 Row = (J - Rc.J0) * Wd - Rc.I0;
				for (int32 I = Rc.I0; I <= Rc.I1; ++I)
				{
					const int32 K = Sc.K[Row + I];
					if (K < Op.C0 || K >= Op.C0 + CarveChunk) continue;           // not owned by this chunk (also K = -1)
					const double X = Corner + static_cast<double>(I) * Quad;
					const FSeg& G = R.Segs[K];
					const double Tu = ((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2;
					if ((Tu < 0.0 && (G.Flags & SegNoCapA)) || (Tu > 1.0 && (G.Flags & SegNoCapB))) continue;         // beyond the end of a road that runs into a tunnel: the hill stays
					const double Tt = FMath::Clamp(((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2, 0.0, 1.0);
					const double Px = G.Ax + Tt * G.Abx, Py = G.Ay + Tt * G.Aby;
					const double D = std::hypot(X - Px, Y - Py);
					const double RoadZ = (G.Az + Tt * G.Dz) - SinkM;
					const int64 V = static_cast<int64>(J) * N + I;
					const double Ex = (G.Extra > 0.0 && (X - G.ExCx) * (X - G.ExCx) + (Y - G.ExCy) * (Y - G.ExCy) > (Px - G.ExCx) * (Px - G.ExCx) + (Py - G.ExCy) * (Py - G.ExCy)) ? G.Extra : 0.0;   // (outer side of the turn only)
					if (Stage == 0)
					{
						if (bBedsThroughFill && D <= R.Flat + Ex + 1.5 * Quad) MaskP[V] |= 8;
						if (D <= R.Band + Ex && D > R.Flat + Ex) FaceClip(V, X, Y, Px, Py, D, R.Flat + Ex, RoadZ);
					}
					else if (Stage == 1)
					{
						if (D <= R.Flat + Ex && D > R.Half + Ex) { ZP[V] = static_cast<float>(RoadZ); if (MaskP) MaskP[V] |= 2; }
					}
					else
					{
						if (D <= R.Half + Ex) { ZP[V] = static_cast<float>(RoadZ); if (MaskP) MaskP[V] |= 2; }
					}
				}
			}
		}
	}

	/** carve_pad_polys(): the flat shelf under every junction polygon (+ DrainM verge), then daylighted faces, like a road. */
	void FCarveJob::PadTile(int32 Tile, int32 Stage)
	{
		const FRect T = TileRect(Tile);
		const double PadBand = DrainM + MaxBandM;
		for (const int32 OpIdx : PadBins.Get(Tile))
		{
			const FPadPoly& P = PadPolys[OpIdx];
			FRect Rc = Intersect(T, P.Win);
			if (Stage != 0) Rc = Intersect(Rc, RectAround(P.MinX, P.MinY, P.MaxX, P.MaxY, DrainM + 0.5));       // verge and surface reach DrainM beyond the polygon only
			if (Rc.IsEmpty()) continue;
						for (int32 J = Rc.J0; J <= Rc.J1; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				for (int32 I = Rc.I0; I <= Rc.I1; ++I)
				{
					const double X = Corner + static_cast<double>(I) * Quad;
					double D, Bx, By;
					PolyDistance(P, X, Y, D, Bx, By);
					const int64 V = static_cast<int64>(J) * N + I;
					if (Stage == 0)
					{
						if (bBedsThroughFill && D <= DrainM + 1.5 * Quad) MaskP[V] |= 8;
						if (D > DrainM && D <= PadBand) FaceClip(V, X, Y, Bx, By, D, DrainM, P.ZAt(Bx, By) - SinkM, P.bSpan);
					}
					else if (Stage == 1)
					{
						if (D > 1e-6 && D <= DrainM) { const float Zs = static_cast<float>(P.ZAt(X, Y) - SinkM); if (!P.bSpan || ZP[V] > Zs) { ZP[V] = Zs; if (MaskP) MaskP[V] |= 2; } }
					}
					else
					{
						if (D <= 1e-6) { const float Zs = static_cast<float>(P.ZAt(X, Y) - SinkM); if (!P.bSpan || ZP[V] > Zs) { ZP[V] = Zs; if (MaskP) MaskP[V] |= 2; } }
					}
				}
			}
		}
	}

	/** carve_junctions() for the landmarks: a flat disc at the landmark height ('flats') meeting the slope like the roads do ('slopes'). */
	void FCarveJob::LandmarkTile(int32 Tile, bool bFlats)
	{
		const FRect T = TileRect(Tile);
		for (const int32 OpIdx : LandmarkBins.Get(Tile))
		{
			const FLandmarkOp& Lm = LandmarkOps[OpIdx];
			const FRect Rc = Intersect(T, Lm.Win);
			for (int32 J = Rc.J0; J <= Rc.J1; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				for (int32 I = Rc.I0; I <= Rc.I1; ++I)
				{
					const double X = Corner + static_cast<double>(I) * Quad;
					const double D = std::hypot(X - Lm.X, Y - Lm.Y);
					const int64 V = static_cast<int64>(J) * N + I;
					if (!bFlats)
					{
						if (D <= Lm.Band && D > Lm.Flat) FaceClip(V, X, Y, Lm.X, Lm.Y, D, Lm.Flat, Lm.Road);
					}
					else if (D <= Lm.Flat)
					{
						ZP[V] = static_cast<float>(Lm.Road);
						if (MaskP) MaskP[V] |= 2;
					}
				}
			}
		}
	}

	/**
	 * carve_spans(): the ground inside the corridor of a bridge deck is never above it: cut away to SinkM under the deck over the band of a road (carriageway + shoulders + verge) with the cut
	 * slope SpanSlope beyond. Cut only, only ALONG the deck (no round cap beyond its two ends). Counts the lowered vertices like the Python.
	 */
	void FCarveJob::SpanTile(int32 Tile, std::atomic<int64>& Count)
	{
		const FRect T = TileRect(Tile);
		FScratch Sc, Sc2;
		int64 Lowered = 0, Opened = 0, Shielded = 0;
		for (const int32 OpIdx : SpanBins.Get(Tile))
		{
			const FRoadOp& Op = SpanOps[OpIdx];
			const FWorkRoad& R = Roads[Op.Road];
			const FRect Rc = Intersect(T, Op.Win);
			if (Rc.IsEmpty()) continue;
			Scan(R.Segs.GetData(), Op.S0, Op.S1, SegDegenerate, R.Band, Rc, 0, R.NSeg - 1, Sc);
			// the span opening of this deck: ground under the deck down to OpeningClearM under its surface (full depth from OpeningInsetM + OpeningTaperM in from each end), over the deck width plus
			// the margin, banks beyond it; cut only, so a deeper river bed or gorge stays
			const bool bDeckOpen = R.bOpening && OpeningClearM > SinkM + 0.05 && R.Total >= 2.0 * OpeningInsetM + 2.0;
			const FShield* Shield = (ShieldOf.IsValidIndex(Op.Road) && ShieldOf[Op.Road] >= 0) ? &Shields[ShieldOf[Op.Road]] : nullptr;
			const double OpenHalf = R.Half + OpeningMarginM;
			const double OpenReach = OpenHalf + (OpeningClearM - SinkM) / OpeningBankSlope;
			const int32 Wd = Rc.Width();
			for (int32 J = Rc.J0; J <= Rc.J1; ++J)
			{
				const double Y = Corner + static_cast<double>(J) * Quad;
				const int32 Row = (J - Rc.J0) * Wd - Rc.I0;
				for (int32 I = Rc.I0; I <= Rc.I1; ++I)
				{
					const int32 K = Sc.K[Row + I];
					if (K < Op.C0 || K >= Op.C0 + CarveChunk) continue;
					const double X = Corner + static_cast<double>(I) * Quad;
					const FSeg& G = R.Segs[K];
					const double Tt = FMath::Clamp(((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2, 0.0, 1.0);
					const double D = std::hypot(X - (G.Ax + Tt * G.Abx), Y - (G.Ay + Tt * G.Aby));
					if (D > R.Band) continue;
					const double ZDeck = G.Az + Tt * G.Dz;
					const double OldBound = ZDeck - SinkM + FMath::Max(D - R.Flat, 0.0) * SpanSlope;
					double Bound = OldBound;
					if (bDeckOpen && D <= OpenReach)
					{
						const double S = G.Cum + Tt * std::sqrt(G.L2);                                         // plan distance from the start of the deck
						const double E = FMath::Min(R.bTaperA ? S : 1.0e9, R.bTaperB ? R.Total - S : 1.0e9);   // from the nearer end that has an abutment
						const double U = FMath::Clamp((E - OpeningInsetM) / OpeningTaperM, 0.0, 1.0);
						const double Depth = SinkM + (OpeningClearM - SinkM) * (U * U * (3.0 - 2.0 * U));      // smooth step: the bank under the abutment, then the full depth
						if (Depth > SinkM + 0.02)
						{
							const double Floor = ZDeck - Depth + FMath::Max(D - OpenHalf, 0.0) * OpeningBankSlope;
							if (Floor < Bound && static_cast<double>(ZP[static_cast<int64>(J) * N + I]) > Floor)
							{
								if (Shield && Claimed(*Shield, X, Y))                                // another road or a junction surface holds this ground
								{
									++Shielded;
									if (std::hypot(X - R.MidX, Y - R.MidY) <= 3.0) MidShield[Op.Road].store(1);
								}
								else Bound = Floor;
							}
						}
					}
					const int64 V = static_cast<int64>(J) * N + I;
					if (static_cast<double>(ZP[V]) > Bound)
					{
						if (Bound < OldBound && static_cast<double>(ZP[V]) <= OldBound) ++Opened;               // cut by the opening and by nothing the Python's span cut would have done
						ZP[V] = static_cast<float>(Bound);
						++Lowered;
					}
				}
			}
			// the river bed under the deck: the river stage cut it first, the faces of roads may have filled it since, and the opening above only goes down to the clearance. Where the opening is made (the width of
			// the deck and its margin, from the end of the abutment on, not under what another road holds) the bed is cut again, with the rule of the river stage (cut only).
			if (bDeckOpen && Shield && Shield->RiverOps.Num() > 0)
			{
				for (const int32 Rk : Shield->RiverOps)
				{
					const FRiverOp& RO = RiverOps[Rk];
					const FRect R2 = Intersect(Rc, RO.Win);
					if (R2.IsEmpty()) continue;
					const FRiverWork& RW = RiverWork[RO.River];
					Scan(RW.Segs.GetData(), RO.S0, RO.S1, SegDegenerate, RW.Band, R2, -1, -1, Sc2);
					const int32 W2 = R2.Width();
					for (int32 J = R2.J0; J <= R2.J1; ++J)
					{
						const double Y = Corner + static_cast<double>(J) * Quad;
						for (int32 I = R2.I0; I <= R2.I1; ++I)
						{
							const int32 Kr = Sc2.K[(J - R2.J0) * W2 + (I - R2.I0)];
							if (Kr < 0) continue;
							const int32 K = Sc.K[(J - Rc.J0) * Wd + (I - Rc.I0)];                          // the deck's own nearest segment here
							if (K < Op.C0 || K >= Op.C0 + CarveChunk) continue;
							const double X = Corner + static_cast<double>(I) * Quad;
							const FSeg& G = R.Segs[K];
							const double Tt = FMath::Clamp(((X - G.Ax) * G.Abx + (Y - G.Ay) * G.Aby) / G.L2, 0.0, 1.0);
							if (std::hypot(X - (G.Ax + Tt * G.Abx), Y - (G.Ay + Tt * G.Aby)) > OpenHalf) continue;
							const double S = G.Cum + Tt * std::sqrt(G.L2);
							if (FMath::Min(R.bTaperA ? S : 1.0e9, R.bTaperB ? R.Total - S : 1.0e9) <= OpeningInsetM + 0.02) continue;      // under the abutment the ground stays
							const FSeg& H = RW.Segs[Kr];
							const double Tr = FMath::Clamp(((X - H.Ax) * H.Abx + (Y - H.Ay) * H.Aby) / H.L2, 0.0, 1.0);
							const double Dr = std::hypot(X - (H.Ax + Tr * H.Abx), Y - (H.Ay + Tr * H.Aby));
							if (Dr > RW.Band) continue;
							const double Upper = (H.Az + Tr * H.Dz) - RW.Depth + FMath::Max(Dr - RW.Hb, 0.0) * BankSlope;
							const int64 V = static_cast<int64>(J) * N + I;
							if (static_cast<double>(ZP[V]) > Upper && !Claimed(*Shield, X, Y)) { ZP[V] = static_cast<float>(Upper); ++Opened; }
						}
					}
				}
			}
		}
		Count.fetch_add(Lowered, std::memory_order_relaxed);
		OpenedCount.fetch_add(Opened, std::memory_order_relaxed);
		ShieldedCount.fetch_add(Shielded, std::memory_order_relaxed);
	}

	/**
	 * Face softening: every vertex that a cut / fill face moved, and that is neither a flat band nor a water bed, takes the 3 x 3 binomial average of its neighbours (the neighbours may be flat
	 * bands, faces or untouched ground), SoftenPasses times, each pass reading the heights of the pass before (the result does not depend on the order or the thread count).
	 */
	void FCarveJob::SoftenFaces()
	{
		TArray<TArray<int32>> PerRow;
		PerRow.SetNum(N);
		ParallelFor(TEXT("HtsSoftenList"), N, 16, [&](int32 J)
		{
			if (J == 0 || J == N - 1) return;
			TArray<int32>& Row = PerRow[J];
			const uint8* const M = MaskP + static_cast<int64>(J) * N;
			for (int32 I = 1; I < N - 1; ++I)
			{
				if ((M[I] & 1) && !(M[I] & 6)) Row.Add(I);
			}
		}, PFlags);
		TArray<int64> List;
		int64 Total = 0;
		for (const TArray<int32>& R : PerRow) Total += R.Num();
		List.Reserve(Total);
		for (int32 J = 0; J < N; ++J) for (const int32 I : PerRow[J]) List.Add(static_cast<int64>(J) * N + I);
		PerRow.Empty();
		Stats.VerticesSoftened = List.Num();
		TArray<float> NewZ, Orig;
		NewZ.SetNumUninitialized(List.Num());
		Orig.SetNumUninitialized(List.Num());
		for (int32 k = 0; k < List.Num(); ++k) Orig[k] = ZP[List[k]];
		const float MaxSoftenM = SoftenMaxM;                // rounds teeth and creases; a cliff keeps its height
		const int32 Block = 4096;
		const int32 Blocks = FMath::DivideAndRoundUp(List.Num(), Block);
		for (int32 Pass = 0; Pass < SoftenPasses; ++Pass)
		{
			ParallelFor(TEXT("HtsSoften"), Blocks, 1, [&](int32 B)
			{
				const int32 End = FMath::Min(List.Num(), (B + 1) * Block);
				for (int32 k = B * Block; k < End; ++k)
				{
					const float* const C = ZP + List[k];
					const double Sum = 4.0 * C[0] + 2.0 * (C[-1] + C[1] + C[-N] + C[N]) + (C[-N - 1] + C[-N + 1] + C[N - 1] + C[N + 1]);
					NewZ[k] = FMath::Clamp(static_cast<float>(Sum / 16.0), Orig[k] - MaxSoftenM, Orig[k] + MaxSoftenM);
				}
			}, PFlags);
			ParallelFor(TEXT("HtsSoftenApply"), Blocks, 1, [&](int32 B)
			{
				const int32 End = FMath::Min(List.Num(), (B + 1) * Block);
				for (int32 k = B * Block; k < End; ++k) ZP[List[k]] = NewZ[k];
			}, PFlags);
		}
	}

	/** The stage order of carve.py main(). */
	void FCarveJob::Run()
	{
		if (SoftenPasses > 0 || bBedsThroughFill)
		{
			Mask.SetNumZeroed(static_cast<int64>(N) * N);
			MaskP = Mask.GetData();
		}
		TimedStage(TEXT("lakes"), [this] { ForTiles(LakeBins, [this](int32 Tile) { LakeTile(Tile); }); });
		TimedStage(TEXT("rivers"), [this] { ForTiles(RiverBins, [this](int32 Tile) { RiverTile(Tile); }); });
		TimedStage(TEXT("roads slopes"), [this] { ForTiles(RoadBins, [this](int32 Tile) { RoadTile(Tile, 0); }); });
		TimedStage(TEXT("pads slopes"), [this] { ForTiles(PadBins, [this](int32 Tile) { PadTile(Tile, 0); }); });
		TimedStage(TEXT("landmarks slopes"), [this] { ForTiles(LandmarkBins, [this](int32 Tile) { LandmarkTile(Tile, false); }); });
		// a pad's verge and flat come BEFORE the roads' own: a road that passes through the hull of a pad it is not an arm of keeps its level instead of being buried or lifted by the pad
		TimedStage(TEXT("pads verge"), [this] { ForTiles(PadBins, [this](int32 Tile) { PadTile(Tile, 1); }); });
		TimedStage(TEXT("roads verge"), [this] { ForTiles(RoadBins, [this](int32 Tile) { RoadTile(Tile, 1); }); });
		TimedStage(TEXT("pads surface"), [this] { ForTiles(PadBins, [this](int32 Tile) { PadTile(Tile, 2); }); });
		TimedStage(TEXT("roads surface"), [this] { ForTiles(RoadBins, [this](int32 Tile) { RoadTile(Tile, 2); }); });
		TimedStage(TEXT("landmarks flats"), [this] { ForTiles(LandmarkBins, [this](int32 Tile) { LandmarkTile(Tile, true); }); });
		if (SoftenPasses > 0) TimedStage(TEXT("soften faces"), [this] { SoftenFaces(); });
		if (bBedsThroughFill) TimedStage(TEXT("rivers through fill"), [this] { ForTiles(RiverBins, [this](int32 Tile) { RiverTile(Tile, true); }); });
		std::atomic<int64> SpanCount(0);
		TimedStage(TEXT("bridge spans"), [this, &SpanCount] { ForTiles(SpanBins, [this, &SpanCount](int32 Tile) { SpanTile(Tile, SpanCount); }); });   // LAST: what the road stages left above a deck
		Stats.SpanVerticesCut = SpanCount.load();
		Stats.OpeningVerticesCut = OpenedCount.load();
		Stats.OpeningVerticesShielded = ShieldedCount.load();
		Stats.ShieldedMiddleUids.Reset();
		for (int32 i = 0; i < Net.Roads.Num() && i < Roads.Num(); ++i) { if (MidShield && MidShield[i].load()) Stats.ShieldedMiddleUids.Add(Net.Roads[i].Uid); }
		if (Stats.OpeningDecks > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("carve: span openings of %d decks cut %lld ground vertices below what the span cut leaves; %lld vertices were held by other roads or junction surfaces (%d decks hold ground at their middle)"), Stats.OpeningDecks, Stats.OpeningVerticesCut, Stats.OpeningVerticesShielded, Stats.ShieldedMiddleUids.Num());
	}

	void FCarveJob::FinishStatsStatic(const TArray<float>& BaseZ, const TArray<float>& Z, const FHtsGeoRef& Geo, FHtsCarveStats& Stats)
	{
		const int32 N = Geo.LandscapeVerts;
		TArray<int64> RowCount;
		TArray<float> RowMax;
		RowCount.Init(0, N);
		RowMax.Init(0.0f, N);
		ParallelFor(TEXT("HtsCarveStatsS"), N, 16, [&](int32 J)
		{
			const int64 Base0 = static_cast<int64>(J) * N;
			int64 Count = 0;
			float Max = 0.0f;
			for (int32 I = 0; I < N; ++I)
			{
				const float Moved = FMath::Abs(Z[Base0 + I] - BaseZ[Base0 + I]);
				if (Moved > 0.5f) ++Count;
				Max = FMath::Max(Max, Moved);
			}
			RowCount[J] = Count;
			RowMax[J] = Max;
		});
		Stats.VerticesMovedOver05 = 0;
		Stats.MaxMovedM = 0.0;
		for (int32 J = 0; J < N; ++J)
		{
			Stats.VerticesMovedOver05 += RowCount[J];
			Stats.MaxMovedM = FMath::Max(Stats.MaxMovedM, static_cast<double>(RowMax[J]));
		}
	}

	/** main(): `moved = np.abs(z - z0)`: vertices moved more than 0.5 m and the largest move. */
	void FCarveJob::FinishStats(const TArray<float>& BaseZ, const TArray<float>& Z)
	{
		TArray<int64> RowCount;
		TArray<float> RowMax;
		RowCount.Init(0, N);
		RowMax.Init(0.0f, N);
		const float* const ZData = Z.GetData();
		const float* const BaseData = BaseZ.GetData();
		ParallelFor(TEXT("HtsCarveStats"), N, 16, [&](int32 J)
		{
			const int64 Base0 = static_cast<int64>(J) * N;
			int64 Count = 0;
			float Max = 0.0f;
			for (int32 I = 0; I < N; ++I)
			{
				const float Moved = FMath::Abs(ZData[Base0 + I] - BaseData[Base0 + I]);
				if (Moved > 0.5f) ++Count;
				Max = FMath::Max(Max, Moved);
			}
			RowCount[J] = Count;
			RowMax[J] = Max;
		}, PFlags);
		Stats.VerticesMovedOver05 = 0;
		Stats.MaxMovedM = 0.0;
		for (int32 J = 0; J < N; ++J)
		{
			Stats.VerticesMovedOver05 += RowCount[J];
			Stats.MaxMovedM = FMath::Max(Stats.MaxMovedM, static_cast<double>(RowMax[J]));
		}
	}
}

namespace HtsCarveImpl
{
	/** The carve on a grid S times finer, reduced to the landscape grid. */
	bool CarveSuperSampled(const FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const TArray<float>& BaseZ, TArray<float>& CarvedZ, FHtsCarveStats& Stats, const FHtsGeoRef& Geo, const FHtsCarveOptions& Options, double T0)
	{
		const int32 S = FMath::Clamp(Options.SuperSample, 2, 4);
		const int32 N = Geo.LandscapeVerts;
		const int32 Nf = (N - 1) * S + 1;
		FHtsGeoRef FineGeo = Geo;
		FineGeo.LandscapeVerts = Nf;
		FineGeo.LandscapeQuadM = Geo.LandscapeQuadM / S;
		const double Tup = FPlatformTime::Seconds();
		// the natural ground on the fine grid: bilinear, so the fine vertices lie on the very surface the coarse grid defines (the faces daylight against the same ground)
		TArray<float> FineBase, FineZ;
		FineBase.SetNumUninitialized(static_cast<int64>(Nf) * Nf);
		ParallelFor(TEXT("HtsSuperUp"), Nf, 4, [&](int32 Jf)
		{
			const int32 J = FMath::Min(Jf / S, N - 2);
			const float B = static_cast<float>(Jf - J * S) / S;
			const float* R0 = BaseZ.GetData() + static_cast<int64>(J) * N;
			const float* R1 = R0 + N;
			float* Dst = FineBase.GetData() + static_cast<int64>(Jf) * Nf;
			for (int32 If = 0; If < Nf; ++If)
			{
				const int32 I = FMath::Min(If / S, N - 2);
				const float A = static_cast<float>(If - I * S) / S;
				Dst[If] = (R0[I] * (1.0f - A) + R0[I + 1] * A) * (1.0f - B) + (R1[I] * (1.0f - A) + R1[I + 1] * A) * B;
			}
		});
		FineZ = FineBase;
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: super sampling x%d: fine grid %d x %d prepared in %.2f s"), S, Nf, Nf, FPlatformTime::Seconds() - Tup);
		FHtsCarveOptions Fine = Options;
		Fine.SuperSample = 1;
		Fine.DrainExtraM = (S - 1) * Geo.LandscapeQuadM / S;                        // the filter reaches (S - 1) fine steps
		FHtsCarveStats FineStats;
		FCarveJob Job(Net, Inputs, FineBase, FineZ, FineGeo, Fine, FineStats);
		Job.Prepare();
		Job.Run();
		Stats = FineStats;
		// triangle filter down to the landscape grid: a vertex whose neighbourhood was not touched keeps the natural height exactly
		const double Tdown = FPlatformTime::Seconds();
		CarvedZ = BaseZ;
		const int32 Reach = S - 1;
		ParallelFor(TEXT("HtsSuperDown"), N, 4, [&](int32 J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const int32 Jc = J * S, Ic = I * S;
				bool bTouched = false;
				double Acc = 0.0;
				for (int32 b = -Reach; b <= Reach; ++b)
				{
					const int32 Jj = FMath::Clamp(Jc + b, 0, Nf - 1);
					const int64 Row = static_cast<int64>(Jj) * Nf;
					const double Wb = S - FMath::Abs(b);
					double RowAcc = 0.0;
					for (int32 a = -Reach; a <= Reach; ++a)
					{
						const int32 Ii = FMath::Clamp(Ic + a, 0, Nf - 1);
						const float Z = FineZ[Row + Ii];
						if (Z != FineBase[Row + Ii]) bTouched = true;
						RowAcc += (S - FMath::Abs(a)) * static_cast<double>(Z);
					}
					Acc += Wb * RowAcc;
				}
				if (bTouched) CarvedZ[static_cast<int64>(J) * N + I] = static_cast<float>(Acc / (static_cast<double>(S) * S * S * S));
			}
		});
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: super sampling x%d: fine carve %.2f s, reduced in %.2f s"), S, Tdown - Tup, FPlatformTime::Seconds() - Tdown);
		// the statistics of the result on the landscape grid
		HtsCarveImpl::FCarveJob::FinishStatsStatic(BaseZ, CarvedZ, Geo, Stats);
		Stats.TotalSeconds = FPlatformTime::Seconds() - T0;
		UE_LOG(LogHtsWorldGen, Log, TEXT("carved %d roads (+ %d ribbon pads) super sampled x%d in %.2f s; vertices moved > 0.5 m: %lld, max %.1f m"), Stats.Roads, Stats.Ribbons, S, Stats.TotalSeconds, Stats.VerticesMovedOver05, Stats.MaxMovedM);
		return true;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------- public API

bool FHtsCarver::Carve(const FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const TArray<float>& BaseZ, TArray<float>& CarvedZ, FHtsCarveStats& Stats, const FHtsGeoRef& Geo, const FHtsCarveOptions& Options)
{
	const double T0 = FPlatformTime::Seconds();
	if (!(Options.SinkM >= 0.0 && Options.VergeM >= 0.0 && Options.CutSlope > 0.0 && Options.FillSlope > 0.0))
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("carve: the cross-section needs SinkM >= 0, VergeM >= 0 and positive cut / fill slopes (got %g, %g, %g, %g)"), Options.SinkM, Options.VergeM, Options.CutSlope, Options.FillSlope);
		return false;
	}
	const int64 Expected = static_cast<int64>(Geo.LandscapeVerts) * Geo.LandscapeVerts;
	if (static_cast<int64>(BaseZ.Num()) != Expected)
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("carve: the base height field has %d values, expected %lld (%d x %d)"), BaseZ.Num(), Expected, Geo.LandscapeVerts, Geo.LandscapeVerts);
		return false;
	}
	if (&BaseZ == &CarvedZ)
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("carve: the carved field may not be the base field (the faces daylight against the natural ground)"));
		return false;
	}
	Stats = FHtsCarveStats();
	if (Options.SuperSample > 1) return HtsCarveImpl::CarveSuperSampled(Net, Inputs, BaseZ, CarvedZ, Stats, Geo, Options, T0);
	CarvedZ = BaseZ;                                  // z0 = z.copy(): BaseZ stays the natural ground the faces daylight against
	HtsCarveImpl::FCarveJob Job(Net, Inputs, BaseZ, CarvedZ, Geo, Options, Stats);
	Job.Prepare();
	Job.Run();
	Job.FinishStats(BaseZ, CarvedZ);
	Stats.TotalSeconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("carved %d roads (+ %d ribbon pads) in %.2f s; %lld ground vertices cut away at bridge decks; vertices moved > 0.5 m: %lld, max %.1f m"),
		Stats.Roads, Stats.Ribbons, Stats.TotalSeconds, Stats.SpanVerticesCut, Stats.VerticesMovedOver05, Stats.MaxMovedM);
	return true;
}

bool FHtsCarver::LoadR16(const FString& File, const FHtsGeoRef& Geo, TArray<float>& OutZ, FString& OutError)
{
	const int32 N = Geo.LandscapeVerts;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *File);
		return false;
	}
	const int64 Expected = static_cast<int64>(N) * N * 2;
	if (static_cast<int64>(Bytes.Num()) != Expected)
	{
		OutError = FString::Printf(TEXT("%s has %d bytes, expected %lld (%d x %d x 2)"), *File, Bytes.Num(), Expected, N, N);
		return false;
	}
	TArray<float> Lut;                                // every possible 16-bit value converted once (the same double formula as FHtsGeoRef::U16ToGameZ)
	Lut.SetNumUninitialized(65536);
	for (int32 V = 0; V < 65536; ++V) Lut[V] = static_cast<float>(Geo.U16ToGameZ(static_cast<double>(V)));
	OutZ.SetNumUninitialized(static_cast<int64>(N) * N);
	const uint8* Src = Bytes.GetData();               // x86: little endian, as written by Tools/kumaon/build_heightmap.py
	float* Dst = OutZ.GetData();
	ParallelFor(TEXT("HtsLoadR16"), N, 16, [&](int32 J)
	{
		const int64 Base0 = static_cast<int64>(J) * N;
		for (int32 I = 0; I < N; ++I)
		{
			uint16 V;
			FMemory::Memcpy(&V, Src + (Base0 + I) * 2, 2);
			Dst[Base0 + I] = Lut[V];
		}
	});
	return true;
}

bool FHtsCarver::LoadNpyFloat32(const FString& File, int32 Side, TArray<float>& OutZ, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *File);
		return false;
	}
	static const uint8 Magic[6] = { 0x93, 'N', 'U', 'M', 'P', 'Y' };
	if (Bytes.Num() < 12 || FMemory::Memcmp(Bytes.GetData(), Magic, 6) != 0)
	{
		OutError = FString::Printf(TEXT("%s is not a .npy file"), *File);
		return false;
	}
	const int32 Major = Bytes[6];
	const int64 HeaderStart = Major == 1 ? 10 : 12;
	const int64 HeaderLen = Major == 1 ? (Bytes[8] | (Bytes[9] << 8)) : (Bytes[8] | (Bytes[9] << 8) | (Bytes[10] << 16) | (static_cast<int64>(Bytes[11]) << 24));
	if (HeaderStart + HeaderLen > Bytes.Num())
	{
		OutError = FString::Printf(TEXT("%s: bad .npy header"), *File);
		return false;
	}
	const FString Header(static_cast<int32>(HeaderLen), reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + HeaderStart));
	const FString Shape = FString::Printf(TEXT("(%d, %d)"), Side, Side);
	if (!Header.Contains(TEXT("'<f4'")) || !Header.Contains(TEXT("'fortran_order': False")) || !Header.Contains(Shape))
	{
		OutError = FString::Printf(TEXT("%s: expected float32, C order, shape %s; header is %s"), *File, *Shape, *Header);
		return false;
	}
	const int64 DataStart = HeaderStart + HeaderLen;
	const int64 Count = static_cast<int64>(Side) * Side;
	if (static_cast<int64>(Bytes.Num()) - DataStart != Count * 4)
	{
		OutError = FString::Printf(TEXT("%s: data is %lld bytes, expected %lld"), *File, static_cast<int64>(Bytes.Num()) - DataStart, Count * 4);
		return false;
	}
	OutZ.SetNumUninitialized(Count);
	FMemory::Memcpy(OutZ.GetData(), Bytes.GetData() + DataStart, Count * 4);
	return true;
}

uint16 FHtsCarver::ToU16(float Z, const FHtsGeoRef& Geo)
{
	// the float arithmetic of numpy on a float32 heightmap: every operation rounds to float, like Tools/kumaon/mapspec.py z_to_u16
	const float V = 32768.0f + (Z - static_cast<float>(Geo.LandscapeActorZM)) * 100.0f * 128.0f / static_cast<float>(Geo.LandscapeZScale);
	const float R = std::nearbyintf(V);               // np.rint: ties to even
	return static_cast<uint16>(FMath::Clamp(R, 0.0f, 65535.0f));
}

void FHtsCarver::ToU16(const TArray<float>& Z, const FHtsGeoRef& Geo, TArray<uint16>& Out)
{
	const int64 Count = Z.Num();
	Out.SetNumUninitialized(Count);
	const float* const Src = Z.GetData();
	uint16* const Dst = Out.GetData();
	const int64 Block = 1 << 16;
	const int32 Blocks = static_cast<int32>((Count + Block - 1) / Block);
	ParallelFor(TEXT("HtsToU16"), Blocks, 1, [&](int32 B)
	{
		const int64 From = static_cast<int64>(B) * Block;
		const int64 To = FMath::Min(From + Block, Count);
		for (int64 i = From; i < To; ++i) Dst[i] = ToU16(Src[i], Geo);
	});
}

bool FHtsCarver::SaveR16(const FString& File, const TArray<uint16>& Data, FString& OutError)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*File, 0));
	if (!Ar)
	{
		OutError = FString::Printf(TEXT("cannot write %s"), *File);
		return false;
	}
	Ar->Serialize(const_cast<uint16*>(Data.GetData()), static_cast<int64>(Data.Num()) * sizeof(uint16));      // x86: little endian
	Ar->Close();
	return true;
}
