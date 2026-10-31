#include "HtsBridgeAssembler.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using namespace HtsBridgeParams;
	using namespace HtsBridgeAssembler;

	// the sizes the truss pieces were modelled at (bridge_pieces.py TRUSS_P, TRUSS_H, TRUSS_ZB): panel 5.5 m, 7.0 m between chord centres, bottom chord centre 0.5 m under the road
	constexpr double BaTrussPanelM = 5.5, BaTrussDepthM = 7.0, BaTrussChordZ = -0.5;
	constexpr double BaPipeRowPitchM = 3.6;                  // INTERIM (BRIDGE_KIT.md R12): env-gap's headwall is single-pipe and 3.6 m wide; real rows are ~D + 0.8 apart
	constexpr int32 BaRowCap = 4000, BaStackCap = 400000;    // hts_gn.GN.count: a row never places more points than this, a stack row never more than this

	/** The GN count (hts_gn.GN.count): floor(a + 1e-6) clamped to 0..Cap, so a count is never negative and never unbounded. */
	int32 BaCount(double A, int32 Cap = BaRowCap) { return static_cast<int32>(FMath::Clamp(FMath::Floor(A + 1e-6), 0.0, static_cast<double>(Cap))); }

	/** The GN ROUND node: floor(a + 0.5) (Blender's math node; not Python's half-to-even round). */
	double BaRound(double A) { return FMath::Floor(A + 0.5); }

	/** The nearest modelled variant of a piece (make_bridge_kit.variant): the first of Choices on a tie, as Python's min. */
	double BaNearest(double Value, const TArray<double>& Choices)
	{
		double Best = Choices[0];
		for (const double Ch : Choices) if (FMath::Abs(Ch - Value) < FMath::Abs(Best - Value)) Best = Ch;
		return Best;
	}

	/** A size in a piece name (bridge_pieces._n): '%.2f' without trailing zeros, the point as 'p': 1.2 -> 1p2, 5.0 -> 5, 0.9 -> 0p9, 10.0 -> 10. */
	FString BaNum(double Value)
	{
		FString S = FString::Printf(TEXT("%.2f"), Value);
		while (S.EndsWith(TEXT("0"), ESearchCase::CaseSensitive)) S.LeftChopInline(1);
		if (S.EndsWith(TEXT("."), ESearchCase::CaseSensitive)) S.LeftChopInline(1);
		return S.Replace(TEXT("."), TEXT("p"), ESearchCase::CaseSensitive);
	}

	/** A 3 x 3 rotation matrix, row major: the deck frame composed with a piece's own rotation, and the distance between two rotations in MatchGolden. */
	struct FBaMat { double M[3][3]; };
	FBaMat BaRotX(double A) { const double C = FMath::Cos(A), S = FMath::Sin(A); return { { { 1.0, 0.0, 0.0 }, { 0.0, C, -S }, { 0.0, S, C } } }; }
	FBaMat BaRotY(double A) { const double C = FMath::Cos(A), S = FMath::Sin(A); return { { { C, 0.0, S }, { 0.0, 1.0, 0.0 }, { -S, 0.0, C } } }; }
	FBaMat BaRotZ(double A) { const double C = FMath::Cos(A), S = FMath::Sin(A); return { { { C, -S, 0.0 }, { S, C, 0.0 }, { 0.0, 0.0, 1.0 } } }; }
	FBaMat BaMul(const FBaMat& A, const FBaMat& B)
	{
		FBaMat R{};
		for (int32 I = 0; I < 3; ++I) for (int32 J = 0; J < 3; ++J) R.M[I][J] = A.M[I][0] * B.M[0][J] + A.M[I][1] * B.M[1][J] + A.M[I][2] * B.M[2][J];
		return R;
	}
	FVector3d BaApply(const FBaMat& A, const FVector3d& P)
	{
		return FVector3d(A.M[0][0] * P.X + A.M[0][1] * P.Y + A.M[0][2] * P.Z, A.M[1][0] * P.X + A.M[1][1] * P.Y + A.M[1][2] * P.Z, A.M[2][0] * P.X + A.M[2][1] * P.Y + A.M[2][2] * P.Z);
	}
	/** Blender's XYZ Euler (degrees) as a matrix: R = Rz Ry Rx, X applied first (eul_to_mat3). */
	FBaMat BaEulerToMat(const FVector3d& RotDeg)
	{
		return BaMul(BaRotZ(FMath::DegreesToRadians(RotDeg.Z)), BaMul(BaRotY(FMath::DegreesToRadians(RotDeg.Y)), BaRotX(FMath::DegreesToRadians(RotDeg.X))));
	}
	/**
	 * A matrix back to Blender's XYZ Euler in degrees, as the golden lists were written (Matrix.decompose + Quaternion.to_euler('XYZ') = mat3_normalized_to_eulO): of the two
	 * solutions the one with the smaller sum of |angles|; the degenerate one (cos of the Y angle ~ 0) with Z = 0.
	 */
	FVector3d BaMatToEulerDeg(const FBaMat& A)
	{
		const double Cy = FMath::Sqrt(A.M[0][0] * A.M[0][0] + A.M[1][0] * A.M[1][0]);
		FVector3d E(FMath::Atan2(-A.M[1][2], A.M[1][1]), FMath::Atan2(-A.M[2][0], Cy), 0.0);
		if (Cy > 16.0 * 1.1920929e-07)      // 16 FLT_EPSILON: Blender's test
		{
			const FVector3d E1(FMath::Atan2(A.M[2][1], A.M[2][2]), FMath::Atan2(-A.M[2][0], Cy), FMath::Atan2(A.M[1][0], A.M[0][0]));
			const FVector3d E2(FMath::Atan2(-A.M[2][1], -A.M[2][2]), FMath::Atan2(-A.M[2][0], -Cy), FMath::Atan2(-A.M[1][0], -A.M[0][0]));
			const double Sum1 = FMath::Abs(E1.X) + FMath::Abs(E1.Y) + FMath::Abs(E1.Z), Sum2 = FMath::Abs(E2.X) + FMath::Abs(E2.Y) + FMath::Abs(E2.Z);
			E = Sum1 <= Sum2 ? E1 : E2;
		}
		return E * (180.0 / UE_DOUBLE_PI);
	}
	/** The angle between two rotations given as XYZ Eulers in degrees: 0 for the same rotation however it is written (180 = -180, a flipped triple). */
	double BaAngleBetweenDeg(const FVector3d& A, const FVector3d& B)
	{
		const FBaMat Ma = BaEulerToMat(A), Mb = BaEulerToMat(B);
		double Tr = 0.0;      // trace(Ma^T Mb) = 1 + 2 cos(angle)
		for (int32 I = 0; I < 3; ++I) for (int32 K = 0; K < 3; ++K) Tr += Ma.M[I][K] * Mb.M[I][K];
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((Tr - 1.0) / 2.0, -1.0, 1.0)));
	}

	/** A deck-frame point (x along the slope, z above the deck) in the bridge frame: the deck is turned up by Th = atan(gradient) about Y (hts_gn.GN.deck_to_world). */
	FVector3d BaDeckToWorld(double X, double Z, double Th)
	{
		const double C = FMath::Cos(Th), S = FMath::Sin(Th);
		return FVector3d(X * C - Z * S, 0.0, X * S + Z * C);
	}

	/** Where the instances go, with the two things every row shares: the finish and the deck frame. */
	struct FBaOut
	{
		TArray<FInstance>* Out = nullptr;
		bool bOld = false;        // weathering > 0.5: the _Old finish of every kit piece (env-gap's SM_HTS_Rd_* pieces have none: make_bridge_kit.external_pieces)
		double Th = 0.0;          // atan(gradient): the deck frame is the bridge frame turned up by Th about Y

		/** One instance from its own frame: a rotation about one axis in radians (the GN rows set one axis), scale, and the deck frame when the row carries it. */
		void Add(const TCHAR* Piece, const FVector3d& Loc, const FVector3d& RotRad, const FVector3d& Scale, bool bDeckFrame = false) const
		{
			FInstance& I = Out->AddDefaulted_GetRef();
			I.Piece = Piece;
			if (bOld && I.Piece.StartsWith(TEXT("SM_HTS_Br_"), ESearchCase::CaseSensitive)) I.Piece += TEXT("_Old");
			I.Loc = Loc; I.RotDeg = RotRad * (180.0 / UE_DOUBLE_PI); I.Scale = Scale;
			if (bDeckFrame && Th != 0.0)      // the Transform node after the row: rotation (0, -Th, 0), no translation
			{
				const FBaMat F = BaRotY(-Th);
				I.Loc = BaApply(F, Loc);
				I.RotDeg = BaMatToEulerDeg(BaMul(F, BaEulerToMat(I.RotDeg)));
			}
		}
	};

	/**
	 * One stack of 1 m modules under a top point (hts_gn.GN.stack): count = ceil(h - 1e-4), every module scaled z = h / count so the courses stay even; at most NMax modules (the
	 * GN's points per stack) and no point past the GN's cap of a stack row (Unit = the stack's index in its row). Stacks never take the deck frame: they stay vertical.
	 */
	void BaStack(const FBaOut& O, const TCHAR* Piece, int32 Unit, int32 NMax, const FVector3d& Top, double Height, double YawRad, double Sx, double Sy)
	{
		const double H = FMath::Max(Height, 0.0);
		const int32 Cnt = FMath::Min(FMath::CeilToInt32(H - 1e-4), NMax);
		const double Sz = H / FMath::Max(Cnt, 1);
		for (int32 M = 0; M < Cnt && Unit * NMax + M < BaStackCap; ++M)
			O.Add(Piece, FVector3d(Top.X, Top.Y, Top.Z - M * Sz), FVector3d(0.0, 0.0, YawRad), FVector3d(Sx, Sy, Sz));
	}

	/** The inputs every generator has (bridge_gn.common): length, spans, width, height, skew and gradient of the file, the span S = L / N. */
	struct FBaCommon { double L = 0.0, W = 0.0, H = 0.0, Sk = 0.0, Th = 0.0, S = 0.0; int32 N = 0; };
	FBaCommon BaCommon(const FBridgeParams& P, const FDerived& D)
	{
		FBaCommon C;
		C.L = D.LengthM; C.N = D.Spans; C.W = P.DeckWidthM; C.H = P.DeckTopAboveBedM;
		C.Sk = FMath::DegreesToRadians(P.SkewDeg); C.Th = FMath::Atan(P.Gradient); C.S = C.L / FMath::Max(C.N, 1);
		return C;
	}

	/** Square 2 x 2 m tiles over [0, Length] x [-Width / 2, Width / 2], fit_count modules each way scaled to fit exactly (bridge_gn.tiles; the culvert's tile row is the same). */
	void BaTiles(const FBaOut& O, const TCHAR* Piece, double Length, double Width, double Sz, bool bDeckFrame)
	{
		const int32 Nx = FitCount(Length, 2.0), Ny = FitCount(Width, 2.0);
		const double Sx = Length / (Nx * 2.0), Sy = Width / (Ny * 2.0);
		const int32 Total = Length > 0.01 ? BaCount(static_cast<double>(Nx) * Ny) : 0;
		for (int32 I = 0; I < Total; ++I)
			O.Add(Piece, FVector3d((I % Nx) * 2.0 * Sx, -Width / 2.0 + ((I / Nx) + 0.5) * 2.0 * Sy, 0.0), FVector3d::ZeroVector, FVector3d(Sx, Sy, Sz), bDeckFrame);
	}

	/** Edge modules on both deck edges (bridge_gn.edges): the left at +HalfW, the right at -HalfW turned 180 deg and starting one module on; in the deck frame. */
	void BaEdges(const FBaOut& O, const TCHAR* Piece, double Length, double HalfW)
	{
		const int32 Nn = FitCount(Length, 2.0), Total = BaCount(2.0 * Nn);
		const double Sc = Length / (Nn * 2.0);
		for (int32 I = 0; I < Total; ++I)
		{
			const int32 Side = I / Nn, K = I % Nn;
			O.Add(Piece, FVector3d((K + Side) * 2.0 * Sc, HalfW * (1 - 2 * Side), 0.0), FVector3d(0.0, 0.0, Side * UE_DOUBLE_PI), FVector3d(Sc, 1.0, 1.0), true);
		}
	}

	/** Where a wing wall starts: a point on the road at the end of an abutment line and the yaw its local -X runs along. */
	struct FBaRoot { double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0; };

	/**
	 * Wing walls as 0.5 m columns (bridge_gn.sloped_wings): each wing runs from its root along its local -X for min(1.5 H, 6 m) (IRC:SP:13-2004 cl.13.5.9: a straight return
	 * is 1.5 x the embankment height; the 6 m cap is a design value), every column's top on the 1:1.5 embankment + 0.1 m (IRC:78 cl.710.6.6), stacked down to the bed, with a
	 * wedge cap on every column whose top is above the bed.
	 */
	void BaSlopedWings(const FBaOut& O, const TCHAR* Col, const TCHAR* Cap, const TArray<FBaRoot>& Roots, double H, double BedZ)
	{
		const double K = V(TEXT("rcc.wing_len_per_h")), L = FMath::Min(K * H, V(TEXT("rcc.wing_len_cap_m")));
		const int32 Nc = FMath::Max(FMath::CeilToInt32(L / 0.5 - 1e-4), 1);
		for (int32 Wi = 0; Wi < Roots.Num(); ++Wi)
			for (int32 Ci = 0; Ci < Nc; ++Ci)
			{
				const FBaRoot& R = Roots[Wi];
				const double Along = Ci * 0.5;
				const FVector3d Top(R.X - FMath::Cos(R.Yaw) * Along, R.Y - FMath::Sin(R.Yaw) * Along, R.Z - (Along + 0.5) / K + V(TEXT("rcc.wing_above_fill_m")));
				BaStack(O, Col, Wi * Nc + Ci, 60, Top, Top.Z - BedZ, R.Yaw, 1.0, 1.0);
				if (Top.Z > BedZ) O.Add(Cap, Top, FVector3d(0.0, 0.0, R.Yaw), FVector3d(1.0, 1.0, 1.0));
			}
	}

	/**
	 * Both abutments (bridge_gn.abutments): shelf tiles along the skewed bearing line at the deck end, the ballast (dirt) wall stacked up to the road, the stem stacked down to
	 * the bed, two wing walls each splayed 45 deg (IRC:78 cl.710.6.9). The end abutment is the start one turned 180 deg at x = L. SeatZ = the shelf top in the deck frame (under
	 * the deck end); Width = the abutment's length across (the deck width, or the truss / Bailey spacing + margin).
	 */
	void BaAbutments(const FBaOut& O, const FBaCommon& C, const TCHAR* Shelf, const TCHAR* Ballast, const TCHAR* Stem, const TCHAR* Wing, const TCHAR* WingCap, double SeatZ, double BedZ, double Width)
	{
		const double Wsk = Width / FMath::Cos(C.Sk);
		const int32 Nn = FitCount(Wsk, 2.0), Total = BaCount(2.0 * Nn);
		const double Sy = Wsk / (Nn * 2.0);
		auto LinePt = [&](int32 Ee, double Along, double ZDeck)      // the point Along the abutment line of end Ee (0 start, 1 end) at the deck-frame height ZDeck
		{
			const FVector3d End = BaDeckToWorld(Ee * C.L, ZDeck, C.Th);
			return FVector3d(End.X - Along * FMath::Sin(C.Sk), Along * FMath::Cos(C.Sk), End.Z - Along * FMath::Sin(C.Sk) * FMath::Tan(C.Th));      // on the deck plane: a skewed line on a graded deck is not level (248deb539: up to 9 cm on 39 corridor bridges)
		};
		for (int32 J = 0; J < Total; ++J)
		{
			const int32 E = J / Nn, K = J % Nn;
			const double Sa = -Wsk / 2.0 + (K + 0.5) * 2.0 * Sy, Yaw = C.Sk + E * UE_DOUBLE_PI;
			O.Add(Shelf, LinePt(E, Sa, SeatZ), FVector3d(0.0, 0.0, Yaw), FVector3d(1.0, Sy, 1.0));
			BaStack(O, Ballast, J, 40, LinePt(E, Sa, 0.0), -SeatZ, Yaw, 1.0, Sy);
			const FVector3d StemTop = LinePt(E, Sa, SeatZ) - FVector3d(0.0, 0.0, 1.0);
			BaStack(O, Stem, J, 60, StemTop, StemTop.Z - BedZ, Yaw, 1.0, Sy);
		}
		const double Spl = FMath::DegreesToRadians(V(TEXT("rcc.wing_splay_deg")));
		TArray<FBaRoot> Roots;      // wing w: end e, side sd; the left wing turns to +Y, the right to -Y, seen from its own abutment
		for (int32 Wi = 0; Wi < 4; ++Wi)
		{
			const int32 E = Wi / 2, Sd = (Wi % 2) * 2 - 1;
			const FVector3d Pt = LinePt(E, Sd * (Wsk / 2.0 - V(TEXT("rcc.wing_t_m")) / 2.0 / FMath::Cos(C.Sk)), 0.0);
			Roots.Add({ Pt.X, Pt.Y, Pt.Z, E * UE_DOUBLE_PI + C.Sk - Sd * Spl * (1 - 2 * E) });
		}
		BaSlopedWings(O, Wing, WingCap, Roots, -BedZ, BedZ);
	}

	/**
	 * RCC T-beam or solid slab bridge (GN_HTS_Bridge_RCC: bridge_gn.gn_rcc with apply_params' variants): deck tiles, edges, girder modules with 20 mm end joints, cross girders on
	 * round(span / 6) + 1 lines per span in every girder gap, bearings 0.4 m in from the span ends, wall piers with cap and well cap at the joints, abutments. A solid slab has no
	 * girders: the pier seat is the slab soffit minus the bearing.
	 */
	void BaRcc(const FBridgeParams& P, const FDerived& D, const FBaOut& O)
	{
		const FBaCommon C = BaCommon(P, D);
		const bool bGirder = P.Type == TEXT("rcc_girder");
		const double Bed = -C.H, Wc = V(TEXT("gen.wearing_coat_m"));
		// the driver's piece choice: wall pier and well cap by the pier length (5 or 8 m), the cap beam one metre longer (6 or 9 m); girder and cross girder by depth; slab tile by depth
		const double PierLen = bGirder ? FMath::Max(1.0, C.W - 2.0 * V(TEXT("rcc.cantilever_m")) + 0.6) : C.W - 1.0;
		const double Pv = BaNearest(PierLen, { 5.0, 8.0 }), Cv = BaNearest(PierLen + 1.0, { 6.0, 9.0 });
		const FString PierPiece = TEXT("SM_HTS_Br_PierWall_L") + BaNum(Pv) + TEXT("_1m"), BasePiece = TEXT("SM_HTS_Br_PierBase_L") + BaNum(Pv), CapPiece = TEXT("SM_HTS_Br_PierCap_L") + BaNum(Cv);
		const double Pt = D.PierTM / V(TEXT("rcc.pier_wall_t_m"));      // the pier's X scale: IRC:78 top width by span over the modelled 1.2 m
		const int32 G = bGirder ? D.Girders : 0, Xl = bGirder ? D.CrossGirderLines : 3;     // the group's defaults where the driver sets nothing (a slab has no girders)
		double Gs = 2.1, Gd = 0.0, Gdp = 0.0, Dd = 1.5, Sz = 1.0;
		FString GirderPiece, DiaphragmPiece = TEXT("SM_HTS_Br_Diaphragm_D1p5"), SlabPiece = TEXT("SM_HTS_Br_DeckSlab_2x2");
		if (bGirder)
		{
			Gs = D.GirderSpacingM; Gd = D.GirderDepthM; Gdp = BaNearest(Gd, { 1.2, 1.6, 2.0 });
			GirderPiece = TEXT("SM_HTS_Br_Girder_D") + BaNum(Gdp) + TEXT("_L2");
			Dd = BaNearest(Gd - V(TEXT("rcc.deck_slab_t_m")) - 0.15, { 0.9, 1.5 });
			DiaphragmPiece = TEXT("SM_HTS_Br_Diaphragm_D") + BaNum(Dd);
		}
		else
		{
			Gd = D.SlabDepthM; Gdp = Gd;
			const double Sv = BaNearest(Gd, { 0.5, 0.8 });
			SlabPiece = TEXT("SM_HTS_Br_SolidSlab_D") + BaNum(Sv) + TEXT("_2x2"); Sz = Gd / Sv;
		}
		const TCHAR* EdgePiece = P.Railing == TEXT("rcc_post") ? TEXT("SM_HTS_Br_RccRailing_L2") : TEXT("SM_HTS_Br_CrashBarrier_L2");
		BaTiles(O, *SlabPiece, C.L, C.W, Sz, true);
		BaTiles(O, TEXT("SM_HTS_Br_DeckWear_2x2"), C.L, C.W, 1.0, true);      // the asphalt wearing coat on the slab (bridge-builder e4e37fb5b, 31 Oct 2026): the drive surface is the profile, the bare slab top sat 56 mm under it
		BaEdges(O, EdgePiece, C.L, C.W / 2.0);
		// girders: span s, girder k, module m; 20 mm joint at each span end (40 mm expansion joint, MoST SD/200)
		const int32 M = FitCount(C.S - 0.04, 2.0), NGirders = BaCount(static_cast<double>(C.N) * G * M);
		const double Scm = (C.S - 0.04) / (M * 2.0), Gz = Gd / Gdp;
		auto Gy = [&](int32 Kg) { return -(G - 1) * Gs / 2.0 + Kg * Gs; };
		for (int32 I = 0; I < NGirders; ++I)
		{
			const int32 Sp = I / (M * G), K = (I / M) % G, Mo = I % M;
			O.Add(*GirderPiece, FVector3d(Sp * C.S + 0.02 + Mo * 2.0 * Scm, Gy(K), 0.0), FVector3d::ZeroVector, FVector3d(Scm, 1.0, Gz), true);
		}
		// cross girders: XL lines per span from 0.3 m in, in every girder gap, hung from the slab soffit
		const double TSl = V(TEXT("rcc.deck_slab_t_m")), DzD = FMath::Max(Gd - TSl - 0.15, 0.2) / Dd;
		const int32 Gg = FMath::Max(G - 1, 1), NDia = BaCount(static_cast<double>(C.N) * Xl * FMath::Max(G - 1, 0));
		for (int32 I = 0; I < NDia; ++I)
		{
			const int32 Sp = I / (Xl * Gg), R = I % (Xl * Gg), Line = R / Gg, K = R % Gg;
			O.Add(*DiaphragmPiece, FVector3d(Sp * C.S + 0.30 + Line * (C.S - 0.60) / FMath::Max(Xl - 1, 1), Gy(K) + Gs / 2.0, -Wc - TSl), FVector3d::ZeroVector,
				FVector3d(1.0, (Gs - V(TEXT("rcc.girder_web_m"))) / 2.0, DzD), true);
		}
		// bearings: two lines per span under every girder, 0.4 m in from the span ends
		const double Soffit = -Wc - Gd;
		const int32 NBearings = BaCount(static_cast<double>(C.N) * 2 * G);
		for (int32 I = 0; I < NBearings; ++I)
		{
			const int32 Sp = I / (2 * G), E = (I / G) % 2, K = I % G;
			O.Add(TEXT("SM_HTS_Br_Bearing"), FVector3d(Sp * C.S + 0.4 + E * (C.S - 0.8), Gy(K), Soffit), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0), true);
		}
		// piers at the span joints: cap (top = bearing seat), wall stacked to the well cap, well cap top 0.3 m above the bed; all on the skew, none in the deck frame
		const double Seat = Soffit - V(TEXT("rcc.bearing_h_m")), CapD = V(TEXT("rcc.pier_cap_h_m")), PWsk = PierLen / FMath::Cos(C.Sk);
		for (int32 J = 0; J + 1 < C.N; ++J)
		{
			const FVector3d Joint = BaDeckToWorld((J + 1) * C.S, Seat, C.Th);
			O.Add(*CapPiece, Joint, FVector3d(0.0, 0.0, C.Sk), FVector3d(1.0, (PWsk + 1.0) / Cv, 1.0));
			BaStack(O, *PierPiece, J, 150, Joint - FVector3d(0.0, 0.0, CapD), Joint.Z - CapD - (Bed + 0.3), C.Sk, Pt, PWsk / Pv);
			O.Add(*BasePiece, FVector3d(Joint.X, 0.0, Bed + 0.3), FVector3d(0.0, 0.0, C.Sk), FVector3d(Pt, PWsk / Pv, 1.0));
		}
		BaAbutments(O, C, TEXT("SM_HTS_Br_AbutShelf_W2"), TEXT("SM_HTS_Br_AbutBallast_W2_1m"), TEXT("SM_HTS_Br_AbutStem_W2_1m"), TEXT("SM_HTS_Br_WingCol_0p5_1m"), TEXT("SM_HTS_Br_WingCap_0p5"), Seat, Bed, C.W);
	}

	/**
	 * Stone arch bridge (GN_HTS_Bridge_Arch: bridge_gn.gn_arch): voussoir courses on the intrados circle of every span, spandrel strips on both faces stacked from the road down to
	 * the extrados (over a pier: to the springing), masonry blocks from the road to the bed over the abutment lengths, cutwater piers, parapets, splayed masonry wings.
	 * Arch frame per span k: springing at x = AbutLen + k (S + PierT), intrados crown at z = -(cushion + ring), centre z = crown - R.
	 */
	void BaArch(const FBridgeParams& P, const FDerived& D, const FBaOut& O)
	{
		const FBaCommon C = BaCommon(P, D);
		const double S = P.SpansM[0], Rise = D.RiseM, R = D.RadiusM, Phi = D.HalfAngle, Ring = D.RingM, Cu = D.CushionM, Ab = D.AbutLenM, Pt = D.PierTM;
		const int32 Nv = D.Voussoirs;
		const double RingP = BaNearest(Ring, { 0.6, 0.9, 1.2 });      // the voussoir piece nearest in ring depth, scaled z to the ring
		const FString VoussoirPiece = TEXT("SM_HTS_Br_Voussoir_D") + BaNum(RingP) + TEXT("_W2");
		const double Bed = -C.H, Zc = -(Cu + Ring), Cz = Zc - R, Zsp = Zc - Rise;
		const int32 Ny = FitCount(C.W, 2.0);
		const double Sy = C.W / (Ny * 2.0), Arcs = 2.0 * Phi * R / Nv / V(TEXT("arch.voussoir_len_m"));
		// voussoir courses: span k, course c at the angle a from the crown (pitch 2 phi / n), tile t across the barrel; x along the arc, z radial
		const int32 NVous = BaCount(static_cast<double>(C.N) * Nv * Ny);
		for (int32 I = 0; I < NVous; ++I)
		{
			const int32 K = I / (Nv * Ny), Rm = I % (Nv * Ny), Course = Rm / Ny, T = Rm % Ny;
			const double A = -Phi + (Course + 0.5) * 2.0 * Phi / Nv, Cx = Ab + S / 2.0 + K * (S + Pt);
			O.Add(*VoussoirPiece, FVector3d(Cx + R * FMath::Sin(A), -C.W / 2.0 + (T + 0.5) * 2.0 * Sy, Cz + R * FMath::Cos(A)), FVector3d(0.0, A, 0.0), FVector3d(Arcs, Sy, Ring / RingP));
		}
		// spandrel strips of 0.25 m on both faces over the clear length (spans + piers): the bottom is the extrados at the strip edge farther from the crown, never below the
		// intrados at the nearer edge + 0.02 (no step into the opening), never below the springing; over a pier the strips go down to the springing. UV variant = strip index mod 8,
		// the right face runs backwards (turned 180 deg)
		const double Sw = V(TEXT("arch.spandrel_strip_m")), Cl = C.N * S + (C.N - 1) * Pt, Face = C.W / 2.0 - 0.05, Re = R + Ring;
		const int32 Ns = FMath::CeilToInt32(Cl / Sw - 1e-4);
		for (int32 J = 0; J < 2 * Ns; ++J)
		{
			const int32 Side = J / Ns, Q = J % Ns;
			const double X0 = Ab + Q * Sw, U0 = X0 - Ab;
			const double Kf = FMath::Floor(U0 / (S + Pt)), Lu0 = U0 - Kf * (S + Pt), Lu1 = FMath::Min(Lu0 + Sw, S);
			const double Dx = FMath::Max(FMath::Abs(Lu0 - S / 2.0), FMath::Abs(Lu1 - S / 2.0)), Dn = FMath::Min(FMath::Abs(Lu0 - S / 2.0), FMath::Abs(Lu1 - S / 2.0));
			const double Ext = Cz + FMath::Sqrt(FMath::Max(Re * Re - Dx * Dx, 0.0)), Intr = Cz + FMath::Sqrt(FMath::Max(R * R - Dn * Dn, 0.0));
			const double Zb = Lu0 > S - 1e-4 ? Zsp : FMath::Max(FMath::Max(Ext, Intr + 0.02), Zsp);
			const FString Strip = FString::Printf(TEXT("SM_HTS_Br_Spandrel_0p25_1m_U%d"), Side == 0 ? Q % 8 : 7 - Q % 8);
			BaStack(O, *Strip, J, 40, FVector3d(X0 + Side * Sw, Face * (1 - 2 * Side), 0.0), -Zb, Side * UE_DOUBLE_PI, 1.0, 1.0);
		}
		// abutments: masonry blocks 2 x 2 m from the road to the bed over [0, AbutLen] and [L - AbutLen, L], across the full width
		const int32 Na = FitCount(Ab, 2.0);
		const double Sa = Ab / (Na * 2.0);
		for (int32 J = 0; J < 2 * Na * Ny; ++J)
		{
			const int32 E = J / (Na * Ny), Rm = J % (Na * Ny), Ai = Rm / Ny, T = Rm % Ny;
			BaStack(O, TEXT("SM_HTS_Br_MasonryBlock_2x2_1m"), J, 60, FVector3d(E * (C.L - Ab) + Ai * 2.0 * Sa, -C.W / 2.0 + (T + 0.5) * 2.0 * Sy, 0.0), C.H, 0.0, Sa, Sy);
		}
		// piers between the spans: cutwater piers from the springing down to the bed, scaled to the pier thickness and a tenth of the width
		for (int32 J = 0; J + 1 < C.N; ++J)
			BaStack(O, TEXT("SM_HTS_Br_ArchPier_1m"), J, 60, FVector3d(Ab + (J + 1) * S + J * Pt + Pt / 2.0, 0.0, Zsp), Zsp - Bed, 0.0, Pt / 2.0, C.W / 10.0);
		// the walk surface (bridge-builder, 31 Oct 2026, be456a062): asphalt tiles 2 x 2 m over the whole deck at z = 0, nx along the length, Ny across as the masonry rows; without them a
		// wheel met the voussoirs 2-3.7 m down (the road mesh was meant to cross, and bridge ways carry none since R6)
		const int32 Nx = FitCount(C.L, 2.0);
		const double Sx = C.L / (Nx * 2.0);
		for (int32 J = 0; J < Nx * Ny; ++J)
			O.Add(TEXT("SM_HTS_Br_DeckWear_2x2"), FVector3d((J % Nx) * 2.0 * Sx, -C.W / 2.0 + (J / Nx + 0.5) * 2.0 * Sy, 0.0), FVector3d::ZeroVector, FVector3d(Sx, Sy, 1.0));
		BaEdges(O, TEXT("SM_HTS_Br_MasonryParapet_L2"), C.L, C.W / 2.0);
		const double Spl = FMath::DegreesToRadians(V(TEXT("rcc.wing_splay_deg")));
		TArray<FBaRoot> Roots;
		for (int32 Wi = 0; Wi < 4; ++Wi)
		{
			const int32 E = Wi / 2, Sd = (Wi % 2) * 2 - 1;
			Roots.Add({ E * C.L, Sd * (C.W / 2.0 - 0.3), 0.0, E * UE_DOUBLE_PI - Sd * Spl * (1 - 2 * E) });
		}
		BaSlopedWings(O, TEXT("SM_HTS_Br_MasonryWingCol_0p5_1m"), TEXT("SM_HTS_Br_MasonryWingCap_0p5"), Roots, C.H, Bed);
	}

	/**
	 * Steel through truss (GN_HTS_Bridge_Truss: bridge_gn.gn_truss): per span the end panels (inclined end posts; a lattice: vertical end posts), the inner panels (Pratt: the
	 * second half turned 180 deg so the diagonals fall to mid span, plus a centre vertical; Warren: every other panel turned; lattice: every panel, crossed), floor beams at every
	 * panel point, top bracing on the inner bays, portals at the first / last top panel point, RCC deck tiles and steel railings inside, abutments and plain wall piers.
	 */
	void BaTruss(const FBridgeParams& P, const FDerived& D, const FBaOut& O)
	{
		const FBaCommon C = BaCommon(P, D);
		const int32 Np = D.Panels;
		const double Hd = D.DepthM, Ty = D.TrussHalfM;
		const bool bWarren = D.Form == TEXT("warren"), bLat = D.Form == TEXT("lattice");
		const FString PanelPiece = FString(TEXT("SM_HTS_Br_TrussPanel_")) + (bWarren ? TEXT("Warren") : bLat ? TEXT("Lattice") : TEXT("Pratt"));
		const double Pl = C.S / Np, Sx = Pl / BaTrussPanelM, Sz = Hd / BaTrussDepthM, Zb = BaTrussChordZ;
		const int32 NPanels = BaCount(static_cast<double>(C.N) * 2 * Np);
		for (int32 I = 0; I < NPanels; ++I)
		{
			const int32 Sp = I / (2 * Np), Rm = I % (2 * Np), Side = Rm / Np, K = Rm % Np;
			const int32 Turned = bWarren ? 1 - K % 2 : (K > Np / 2.0 - 0.5 ? 1 : 0);
			if (!((K > 0.5 && K < Np - 1.5) || bLat)) continue;      // the end panels are the TrussEnd pieces, except in a lattice
			O.Add(*PanelPiece, FVector3d(Sp * C.S + (K + Turned) * Pl, Ty * (1 - 2 * Side), Zb), FVector3d(0.0, 0.0, Turned * UE_DOUBLE_PI), FVector3d(Sx, 1.0, Sz), true);      // 248deb539 (31 Oct): every truss row on the deck frame (a level frame on a graded deck crossed the road)
		}
		const int32 NEnds = BaCount(static_cast<double>(C.N) * 4);
		for (int32 I = 0; I < NEnds; ++I)
		{
			const int32 Sp = I / 4, Rm = I % 4, Side = Rm / 2, E = Rm % 2;
			const FVector3d At(Sp * C.S + E * C.S, Ty * (1 - 2 * Side), Zb);
			if (bLat) O.Add(TEXT("SM_HTS_Br_TrussEndPost"), At, FVector3d::ZeroVector, FVector3d(1.0, 1.0, Sz), true);
			else O.Add(TEXT("SM_HTS_Br_TrussEnd"), At, FVector3d(0.0, 0.0, E * UE_DOUBLE_PI), FVector3d(Sx, 1.0, Sz), true);
		}
		const int32 NTwice = BaCount(static_cast<double>(C.N) * 2);
		if (!bWarren && !bLat)
			for (int32 I = 0; I < NTwice; ++I) O.Add(TEXT("SM_HTS_Br_TrussVertical"), FVector3d((I / 2) * C.S + C.S / 2.0, Ty * (1 - 2 * (I % 2)), Zb), FVector3d::ZeroVector, FVector3d(1.0, 1.0, Sz), true);
		const int32 NBeams = BaCount(static_cast<double>(C.N) * (Np + 1));
		for (int32 I = 0; I < NBeams; ++I)
			O.Add(TEXT("SM_HTS_Br_TrussFloorBeam"), FVector3d((I / (Np + 1)) * C.S + (I % (Np + 1)) * Pl, 0.0, Zb), FVector3d::ZeroVector, FVector3d(1.0, 2.0 * Ty, 1.0), true);
		const int32 NBays = BaCount(static_cast<double>(C.N) * Np);
		for (int32 I = 0; I < NBays; ++I)
		{
			const int32 K = I % Np;
			if ((K > 0.5 && K < Np - 1.5) || bLat) O.Add(TEXT("SM_HTS_Br_TrussTopBracing"), FVector3d((I / Np) * C.S + K * Pl, 0.0, Zb + Hd), FVector3d::ZeroVector, FVector3d(Sx, 2.0 * Ty, 1.0), true);
		}
		const double PortalIn = bLat ? 0.0 : Pl;      // portals over the end posts: a lattice's are vertical at the span ends
		for (int32 I = 0; I < NTwice; ++I)
			O.Add(TEXT("SM_HTS_Br_TrussPortal"), FVector3d((I / 2) * C.S + PortalIn + (I % 2) * (C.S - 2.0 * PortalIn), 0.0, Zb + Hd), FVector3d::ZeroVector, FVector3d(1.0, 2.0 * Ty, 1.0), true);
		BaTiles(O, TEXT("SM_HTS_Br_DeckSlab_2x2"), C.L, C.W, 1.0, true);
		BaTiles(O, TEXT("SM_HTS_Br_DeckWear_2x2"), C.L, C.W, 1.0, true);      // the asphalt wearing coat (e4e37fb5b), as on the RCC decks
		BaEdges(O, TEXT("SM_HTS_Br_SteelRailing_L2"), C.L, C.W / 2.0);
		// supports: abutments as long as the trusses + 1 m, piers at the joints (as the RCC group's, without skew), the seat 0.55 m under the bottom chord
		const double Seat = Zb - 0.55, CapD = V(TEXT("rcc.pier_cap_h_m"));
		BaAbutments(O, C, TEXT("SM_HTS_Br_AbutShelf_W2"), TEXT("SM_HTS_Br_AbutBallast_W2_1m"), TEXT("SM_HTS_Br_AbutStem_W2_1m"), TEXT("SM_HTS_Br_WingCol_0p5_1m"), TEXT("SM_HTS_Br_WingCap_0p5"), Seat, -C.H, 2.0 * Ty + 1.0);
		for (int32 J = 0; J + 1 < C.N; ++J)
		{
			const FVector3d Jt = BaDeckToWorld((J + 1) * C.S, Seat, C.Th);      // 248deb539: the bearing seat on the deck-frame seat line (as the RCC group's joint)
			O.Add(TEXT("SM_HTS_Br_PierCap_L9"), FVector3d(Jt.X, 0.0, Jt.Z), FVector3d::ZeroVector, FVector3d(1.0, (2.0 * Ty + 1.0) / 9.0, 1.0));
			BaStack(O, TEXT("SM_HTS_Br_PierWall_L8_1m"), J, 150, FVector3d(Jt.X, 0.0, Jt.Z - CapD), Jt.Z - CapD + C.H - 0.3, 0.0, 1.33, 2.0 * Ty / 8.0);
			O.Add(TEXT("SM_HTS_Br_PierBase_L8"), FVector3d(Jt.X, 0.0, -C.H + 0.3), FVector3d::ZeroVector, FVector3d(1.33, 2.0 * Ty / 8.0, 1.0));
		}
	}

	/**
	 * Bailey bridge of whole bays (GN_HTS_Bridge_Bailey: bridge_gn.gn_bailey): panel trusses each side (1 / 2 / 3 trusses 0.25 m apart, one storey), transoms every 1.524 m,
	 * stringers and chess per bay, end posts, ramps at both ends, bank seats as abutment pieces. The chess top is the road level; the length is whole bays (D.LengthM).
	 */
	void BaBailey(const FBridgeParams& P, const FDerived& D, const FBaOut& O)
	{
		const FBaCommon C = BaCommon(P, D);
		const int32 Nb = D.Bays, T = D.Trusses;
		const double Yi = D.InnerTrussY, Bl = V(TEXT("bailey.panel_m")), ChessT = V(TEXT("bailey.chess_t_m"));
		const double Zp = -(ChessT + 0.102 + V(TEXT("bailey.transom_d_m"))) - 0.102;      // panel bottom: chess, stringer, transom on the bottom chord
		const int32 NPanels = BaCount(static_cast<double>(Nb) * 2 * T);
		for (int32 I = 0; I < NPanels; ++I)
		{
			const int32 B = I / (2 * T), Rm = I % (2 * T), Side = Rm / T, Ti = Rm % T;
			O.Add(TEXT("SM_HTS_Br_BaileyPanel"), FVector3d(B * Bl, (Yi + Ti * 0.25) * (1 - 2 * Side), Zp), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0), true);      // 248deb539: every Bailey row on the deck frame
		}
		const int32 NTransoms = BaCount(2.0 * Nb + 1);
		for (int32 I = 0; I < NTransoms; ++I) O.Add(TEXT("SM_HTS_Br_BaileyTransom"), FVector3d(I * V(TEXT("bailey.transom_pitch_m")), 0.0, -(ChessT + 0.102)), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0), true);
		const int32 NBays = BaCount(Nb);
		for (int32 I = 0; I < NBays; ++I)
		{
			O.Add(TEXT("SM_HTS_Br_BaileyStringers"), FVector3d(I * Bl, 0.0, -ChessT), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0), true);
			O.Add(TEXT("SM_HTS_Br_BaileyChess"), FVector3d(I * Bl, 0.0, 0.0), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0), true);
		}
		const int32 NPosts = BaCount(4.0 * T);
		for (int32 I = 0; I < NPosts; ++I)
		{
			const int32 E = I / (2 * T), Rm = I % (2 * T), Side = Rm / T, Ti = Rm % T;
			O.Add(TEXT("SM_HTS_Br_BaileyEndPost"), FVector3d(E * C.L, (Yi + Ti * 0.25) * (1 - 2 * Side), Zp), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0), true);
		}
		for (int32 I = 0; I < 2; ++I) O.Add(TEXT("SM_HTS_Br_BaileyRamp"), FVector3d(I * C.L, 0.0, 0.0), FVector3d(0.0, 0.0, I * UE_DOUBLE_PI), FVector3d(1.0, 1.0, 1.0), true);
		BaAbutments(O, C, TEXT("SM_HTS_Br_AbutShelf_W2"), TEXT("SM_HTS_Br_AbutBallast_W2_1m"), TEXT("SM_HTS_Br_AbutStem_W2_1m"), TEXT("SM_HTS_Br_WingCol_0p5_1m"), TEXT("SM_HTS_Br_WingCap_0p5"),
			Zp - 0.11, -C.H, 2.0 * (Yi + T * 0.25) + 0.6);
	}

	/**
	 * Jhula pul, a suspension footbridge (GN_HTS_Bridge_Jhula: bridge_gn.gn_jhula): walkway bays on a small camber, two main cables on the parabola sag x span below the saddles
	 * (tower top + 0.18), suspenders at the inner bay points from the deck crossbeams up to the cables, towers at both ends scaled to the fitted height, backstays to anchor
	 * blocks the backstay length behind the towers. The walkway at the towers is the road level.
	 */
	void BaJhula(const FBridgeParams& P, const FDerived& D, const FBaOut& O)
	{
		const FBaCommon C = BaCommon(P, D);
		const double Sag = D.SagM, TowerH = D.TowerHM, Cam = D.CamberM, Sy = D.WalkScaleY, Bl = D.BackstayM;
		const int32 Nh = D.Bays;
		const double Tp = BaNearest(TowerH, { 6.0, 10.0 });
		const FString TowerPiece = TEXT("SM_HTS_Br_JhulaTower_H") + BaNum(Tp);
		const double S = C.L, Pl = S / Nh, Zs = TowerH + 0.18, Yc = 0.9 * Sy;
		auto CableZ = [&](double Xc) { return Zs - 4.0 * Sag * Xc * (S - Xc) / (S * S); };
		auto DeckZ = [&](double Xd) { return 4.0 * Cam * Xd * (S - Xd) / (S * S); };
		const int32 NBays = BaCount(Nh);
		for (int32 I = 0; I < NBays; ++I)
		{
			const double X0 = I * Pl;
			O.Add(TEXT("SM_HTS_Br_WalkDeck_Steel_1p2"), FVector3d(X0, 0.0, DeckZ(X0)), FVector3d(0.0, -FMath::Atan2(DeckZ((I + 1) * Pl) - DeckZ(X0), Pl), 0.0), FVector3d(Pl / 1.2, Sy, 1.0));
		}
		// wire-mesh netting panels on both walkway sides (ea9d8e69b, R11): one per bay on the post line, pitched with the camber, the right side turned 180 deg; the GN count is
		// 2 * NH * Netting, and apply_params sets Netting 1.0 unless the file's jhula.netting is falsy (FBridgeParams::Jhula.bNetting)
		const int32 NMesh = P.Jhula.bNetting ? BaCount(2.0 * Nh) : 0;
		for (int32 I = 0; I < NMesh; ++I)
		{
			const int32 Side = I / Nh, K = I % Nh;
			const double Xm = (K + Side) * Pl, Pitch = -FMath::Atan2(DeckZ((K + 1) * Pl) - DeckZ(K * Pl), Pl) * (1 - 2 * Side);
			O.Add(TEXT("SM_HTS_Br_JhulaMesh_1p2"), FVector3d(Xm, (V(TEXT("jhula.walkway_m")) / 2.0 + 0.02) * Sy * (1 - 2 * Side), DeckZ(Xm)), FVector3d(0.0, Pitch, Side * UE_DOUBLE_PI), FVector3d(Pl / 1.2, 1.0, 1.0));
		}
		const int32 NCables = BaCount(2.0 * Nh);
		for (int32 I = 0; I < NCables; ++I)
		{
			const int32 Side = I / Nh, K = I % Nh;
			const double X0 = K * Pl, Dz = CableZ(X0 + Pl) - CableZ(X0);
			O.Add(TEXT("SM_HTS_Br_Cable_1m"), FVector3d(X0, Yc * (1 - 2 * Side), CableZ(X0)), FVector3d(0.0, -FMath::Atan2(Dz, Pl), 0.0), FVector3d(FMath::Sqrt(Pl * Pl + Dz * Dz), 1.0, 1.0));
		}
		const int32 NHangers = BaCount(2.0 * (Nh - 1));
		for (int32 I = 0; I < NHangers; ++I)
		{
			const int32 Side = I / (Nh - 1), K = I % (Nh - 1) + 1;
			const double X = K * Pl;
			O.Add(TEXT("SM_HTS_Br_Hanger_1m"), FVector3d(X, Yc * (1 - 2 * Side), DeckZ(X) - 0.05), FVector3d::ZeroVector, FVector3d(1.0, 1.0, CableZ(X) - DeckZ(X) + 0.05));
		}
		for (int32 I = 0; I < 2; ++I) O.Add(*TowerPiece, FVector3d(I * S, 0.0, 0.0), FVector3d(0.0, 0.0, I * UE_DOUBLE_PI), FVector3d(1.0, 1.0, TowerH / Tp));
		for (int32 I = 0; I < 4; ++I)
		{
			const int32 E = I / 2, Side = I % 2;
			const double Ax = -Bl + E * (S + 2.0 * Bl);      // the anchor's x: the backstay length behind the tower
			O.Add(TEXT("SM_HTS_Br_Cable_1m"), FVector3d(E * S, Yc * (1 - 2 * Side), Zs), FVector3d(0.0, -FMath::Atan2(-1.0 - Zs, Ax - E * S), 0.0), FVector3d(FMath::Sqrt(Bl * Bl + (Zs + 1.0) * (Zs + 1.0)), 1.0, 1.0));
		}
		for (int32 I = 0; I < 2; ++I) O.Add(TEXT("SM_HTS_Br_JhulaAnchor"), FVector3d(-Bl + I * (S + 2.0 * Bl), 0.0, 0.0), FVector3d(0.0, 0.0, I * UE_DOUBLE_PI), FVector3d(1.0, 1.0, 1.0));
	}

	/**
	 * Causeway, box culvert or pipe culvert (GN_HTS_Bridge_Culvert, Kind 0 / 1 / 2: bridge_gn.gn_culvert). The road runs along +X, the stream crosses along Y.
	 * Causeway: slab tiles on the bed, or vented cells when the road is more than 0.3 m above it; cut-off walls on both edges (1 m upstream, 2 m downstream: SP:48 Fig 8.15);
	 * SP:20 kerb runs of 1.5 m with 0.3 m gaps, skipped where a guide post stands; env-gap's guide posts at every second tile joint. Box: cells at the pitch w + 2 t along X, the
	 * barrel in 1 m modules along Y, 4 wings splayed 45 deg, parapets. Pipe: rows of NP4 barrels of 2.5 m falling 1 in 30 to the downstream outlet, env-gap headwalls at both ends.
	 */
	void BaCulvert(const FBridgeParams& P, const FDerived& D, const FBaOut& O)
	{
		const FBaCommon C = BaCommon(P, D);
		const double Cw = D.CellWM, Ct = D.CellWallM, Barrel = D.BarrelM, Ds = D.DownSign, Fall = D.PipeFall;
		if (D.Kind == 0)
		{
			const bool bVented = C.H > 0.3;
			BaTiles(O, bVented ? TEXT("SM_HTS_Br_CauseVent_D1p0_2x2") : TEXT("SM_HTS_Br_CauseSlab_2x2"), C.L, C.W, bVented ? C.H / 1.35 : 1.0, false);
			// cut-off walls: the deep one on the downstream edge only (DownSign +1: downstream is +Y = edge 0), the 1 m one on the other
			const int32 Nc = FitCount(C.L, 2.0), NWalls = BaCount(2.0 * Nc), DownEdge = Ds > 0.0 ? 0 : 1;
			const double Scc = C.L / (Nc * 2.0);
			for (int32 I = 0; I < NWalls; ++I)
			{
				const int32 Edge = I / Nc, K = I % Nc;
				O.Add(Edge == DownEdge ? TEXT("SM_HTS_Br_CauseCutoff_D2_L2") : TEXT("SM_HTS_Br_CauseCutoff_L2"), FVector3d((K + Edge) * 2.0 * Scc, C.W / 2.0 * (1 - 2 * Edge), bVented ? -C.H : 0.0),
					FVector3d(0.0, 0.0, Edge * UE_DOUBLE_PI), FVector3d(Scc, 1.0, 1.0));
			}
			// guide posts at every second tile joint (~4 m, design R13: between the vents, the buried foot clear of them), the end ones 0.2 m in from the slab ends
			const int32 Nx = FitCount(C.L, 2.0);
			const double Pp = 2.0 * C.L / Nx;
			const int32 Npst = FMath::FloorToInt32(C.L / Pp + 1e-4) + 1, Nk = FMath::FloorToInt32(C.L / 1.8), NKerbs = BaCount(2.0 * Nk), NPosts = BaCount(2.0 * Npst);
			for (int32 I = 0; I < NKerbs; ++I)
			{
				const int32 Edge = I / Nk, K = I % Nk;
				const double Centre = 0.15 + K * 1.8 + 0.75, Clear = FMath::Abs(Centre - BaRound(Centre / Pp) * Pp);
				if (Clear > 0.92) O.Add(TEXT("SM_HTS_Br_CauseKerb_L1p5"), FVector3d(0.15 + K * 1.8 + Edge * 1.5, C.W / 2.0 * (1 - 2 * Edge), 0.0), FVector3d(0.0, 0.0, Edge * UE_DOUBLE_PI), FVector3d(1.0, 1.0, 1.0));
			}
			for (int32 I = 0; I < NPosts; ++I)
			{
				const int32 Edge = I / Npst, K = I % Npst;
				O.Add(TEXT("SM_HTS_Rd_CausewayPost"), FVector3d(FMath::Max(FMath::Min(K * Pp, C.L - 0.2), 0.2), (C.W / 2.0 - 0.15) * (1 - 2 * Edge), 0.0), FVector3d::ZeroVector, FVector3d(1.0, 1.0, 1.0));
			}
		}
		if (D.Kind == 1)
		{
			const int32 Nb = FMath::CeilToInt32(Barrel - 1e-4), NCells = BaCount(static_cast<double>(C.N) * Nb);
			const double Sb = Barrel / Nb, Pitch = Cw + 2.0 * Ct;
			const TCHAR* CellPiece = Cw < 2.5 ? TEXT("SM_HTS_Br_BoxCell_2x2_1m") : TEXT("SM_HTS_Br_BoxCell_3x3_1m");
			for (int32 I = 0; I < NCells; ++I)
				O.Add(CellPiece, FVector3d(((I / Nb) + 0.5) * Pitch, -Barrel / 2.0 + (I % Nb) * Sb, 0.0), FVector3d::ZeroVector, FVector3d(1.0, Sb, 1.0));
			TArray<FBaRoot> Roots;      // splayed 45 deg out of the culvert ends
			for (int32 Wi = 0; Wi < 4; ++Wi)
			{
				const int32 E = Wi / 2, Sd = 1 - 2 * (Wi % 2);
				Roots.Add({ E * C.N * Pitch, Barrel / 2.0 * Sd, 0.0, -Sd * (UE_DOUBLE_PI / 4.0 + E * UE_DOUBLE_PI / 2.0) });
			}
			BaSlopedWings(O, TEXT("SM_HTS_Br_WingCol_0p5_1m"), TEXT("SM_HTS_Br_WingCap_0p5"), Roots, C.H, -C.H);
			BaEdges(O, TEXT("SM_HTS_Br_MasonryParapet_L2"), C.N * Pitch, C.W / 2.0);
		}
		if (D.Kind == 2)
		{
			// the group places the NP4 1.2 m barrel whatever the file's diameter (the D1.0 piece exists but no generator uses it)
			const int32 Npipe = FMath::CeilToInt32(Barrel / 2.5 - 1e-4), NBarrels = BaCount(static_cast<double>(C.N) * Npipe), NHeads = BaCount(static_cast<double>(C.N) * 2);
			const double Tilt = FMath::Atan(Fall), Sb2 = Barrel / (Npipe * 2.5);
			auto InvertZ = [&](double Yy) { return -C.H + (Barrel / 2.0 - Ds * Yy) * Fall; };      // the invert falls toward the outlet on the downstream side (SP:48-2023 cl.2.10.5.2(a))
			for (int32 I = 0; I < NBarrels; ++I)
			{
				const double Y = -Barrel / 2.0 + (I % Npipe) * 2.5 * Sb2;
				O.Add(TEXT("SM_HTS_Br_PipeBarrel_D1p2_L2p5"), FVector3d(((I / Npipe) + 0.5) * BaPipeRowPitchM, Y, InvertZ(Y)), FVector3d(-Ds * Tilt, 0.0, 0.0), FVector3d(1.0, Sb2 / FMath::Cos(Tilt), 1.0));
			}
			for (int32 I = 0; I < NHeads; ++I)
			{
				const int32 End = I % 2;
				const double Y = Barrel / 2.0 * (1 - 2 * End);
				O.Add(TEXT("SM_HTS_Rd_Culvert_Head_D1200"), FVector3d(((I / 2) + 0.5) * BaPipeRowPitchM, Y, InvertZ(Y)), FVector3d(0.0, 0.0, End * UE_DOUBLE_PI), FVector3d(1.0, 1.0, 1.0));
			}
		}
	}

	/** A list of three JSON numbers (a golden list's loc / rot_xyz_deg / scale). */
	bool BaVec3(const TSharedPtr<FJsonObject>& J, const TCHAR* Key, FVector3d& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!J->TryGetArrayField(Key, A) || A->Num() != 3) return false;
		double Vals[3] = { 0.0, 0.0, 0.0 };
		for (int32 K = 0; K < 3; ++K) if (!(*A)[K].IsValid() || (*A)[K]->Type != EJson::Number || !(*A)[K]->TryGetNumber(Vals[K])) return false;
		Out = FVector3d(Vals[0], Vals[1], Vals[2]);
		return true;
	}

	FString BaText(const FInstance& I)
	{
		return FString::Printf(TEXT("%s (%.4f, %.4f, %.4f) rot (%.3f, %.3f, %.3f) scale (%.4f, %.4f, %.4f)"), *I.Piece, I.Loc.X, I.Loc.Y, I.Loc.Z, I.RotDeg.X, I.RotDeg.Y, I.RotDeg.Z, I.Scale.X, I.Scale.Y, I.Scale.Z);
	}
}

bool HtsBridgeAssembler::Assemble(const FBridgeParams& P, const FDerived& D, TArray<FInstance>& Out, FString& OutError)
{
	Out.Reset();
	OutError.Reset();
	const TArray<FString> Errors = Validate(P);
	if (!Errors.IsEmpty()) { OutError = TEXT("bad bridge parameters: ") + FString::Join(Errors, TEXT("; ")); return false; }
	if (D.Type != P.Type || D.Spans != P.SpansM.Num()) { OutError = TEXT("derived values are not this file's: pass Derive(P)"); return false; }
	FBaOut O;
	O.Out = &Out; O.bOld = P.Age.Weathering > 0.5; O.Th = FMath::Atan(P.Gradient);
	const FString& T = P.Type;
	if (T == TEXT("rcc_girder") || T == TEXT("rcc_slab")) BaRcc(P, D, O);
	else if (T == TEXT("masonry_arch")) BaArch(P, D, O);
	else if (T == TEXT("steel_truss")) BaTruss(P, D, O);
	else if (T == TEXT("bailey")) BaBailey(P, D, O);
	else if (T == TEXT("jhula")) BaJhula(P, D, O);
	else if (T == TEXT("causeway") || T == TEXT("box_culvert") || T == TEXT("pipe_culvert")) BaCulvert(P, D, O);
	else { OutError = FString::Printf(TEXT("type: no generator for %s"), *T); return false; }      // Validate refuses these first; kept so the dispatch is total
	return true;
}

bool HtsBridgeAssembler::LoadGolden(const FString& File, TArray<FInstance>& Out, FString& OutError)
{
	Out.Reset();
	OutError.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) { OutError = TEXT("cannot read ") + File; return false; }
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	TSharedPtr<FJsonValue> Root;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { OutError = FString::Printf(TEXT("%s: not JSON (%s)"), *File, *Reader->GetErrorMessage()); return false; }
	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (Root->TryGetObject(Obj)) { if (!(*Obj)->TryGetArrayField(TEXT("instances"), Items)) { OutError = File + TEXT(": no 'instances' list"); return false; } }
	else if (!Root->TryGetArray(Items)) { OutError = File + TEXT(": neither an object with 'instances' nor a list"); return false; }
	for (int32 K = 0; K < Items->Num(); ++K)
	{
		const TSharedPtr<FJsonObject>* It = nullptr;
		FInstance I;
		const bool bOk = (*Items)[K].IsValid() && (*Items)[K]->TryGetObject(It) && (*It)->TryGetStringField(TEXT("piece"), I.Piece)
			&& BaVec3(*It, TEXT("loc"), I.Loc) && BaVec3(*It, TEXT("rot_xyz_deg"), I.RotDeg) && BaVec3(*It, TEXT("scale"), I.Scale);
		if (!bOk) { Out.Reset(); OutError = FString::Printf(TEXT("%s: instance %d is not {piece, loc[3], rot_xyz_deg[3], scale[3]}"), *File, K); return false; }
		Out.Add(MoveTemp(I));
	}
	return true;
}

int32 HtsBridgeAssembler::MatchGolden(const TArray<FInstance>& Got, const TArray<FInstance>& Golden, double TolM, double TolDeg, double TolScale, FString& OutReport)
{
	TMap<FString, TArray<int32>> Unpaired;      // the made instances per piece, those not yet paired
	for (int32 K = 0; K < Got.Num(); ++K) Unpaired.FindOrAdd(Got[K].Piece).Add(K);
	TArray<int32> Left;                         // golden instances nothing pairs with
	for (int32 Gi = 0; Gi < Golden.Num(); ++Gi)
	{
		const FInstance& Gd = Golden[Gi];
		TArray<int32>* Cands = Unpaired.Find(Gd.Piece);
		int32 Hit = INDEX_NONE;
		for (int32 Ci = 0; Cands && Ci < Cands->Num() && Hit == INDEX_NONE; ++Ci)
		{
			const FInstance& Mi = Got[(*Cands)[Ci]];
			if ((Mi.Loc - Gd.Loc).GetAbsMax() <= TolM && (Mi.Scale - Gd.Scale).GetAbsMax() <= TolScale && BaAngleBetweenDeg(Mi.RotDeg, Gd.RotDeg) <= TolDeg) Hit = Ci;
		}
		if (Hit == INDEX_NONE) Left.Add(Gi); else Cands->RemoveAtSwap(Hit);
	}
	int32 Extra = 0;
	FString ExtraText;
	for (const TPair<FString, TArray<int32>>& KV : Unpaired)
		for (const int32 K : KV.Value) { if (Extra < 3) ExtraText += (Extra ? TEXT("; ") : TEXT("")) + BaText(Got[K]); ++Extra; }
	OutReport = FString::Printf(TEXT("%d of %d golden unmatched, %d of %d made unpaired"), Left.Num(), Golden.Num(), Extra, Got.Num());
	for (int32 K = 0; K < Left.Num() && K < 3; ++K) OutReport += (K ? TEXT("; ") : TEXT("; golden only: ")) + BaText(Golden[Left[K]]);
	if (Extra) OutReport += TEXT("; made only: ") + ExtraText;
	return Left.Num();
}
