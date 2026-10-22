#include "HtsBuildings.h"

#include "HtsBuildingGeom.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Async/ParallelFor.h"

using namespace HtsBld;

namespace
{
	constexpr double Tol = 0.05;       // a building that stands this close to its limit passes (the placer accepts at the limit itself)

	struct FOffender
	{
		int32 Idx = -1;
		double X = 0.0, Y = 0.0, Z = 0.0;
		double Measure = 0.0;
	};

	struct FAcc
	{
		int32 Count = 0;
		TArray<FOffender> Examples;
		TSet<int32> Seen;
		void Add(int32 Idx, const FHtsBuildingInstance& B, double Measure)
		{
			++Count;
			if (Examples.Num() < 25) { FOffender O; O.Idx = Idx; O.X = B.X; O.Y = B.Y; O.Z = B.Z; O.Measure = Measure; Examples.Add(O); }
		}
		void AddUnique(int32 Idx, const FHtsBuildingInstance& B, double Measure)
		{
			if (Seen.Contains(Idx)) return;
			Seen.Add(Idx);
			Add(Idx, B, Measure);
		}
		void AddAt(double X, double Y, double Z, double Measure)
		{
			++Count;
			if (Examples.Num() < 25) { FOffender O; O.X = X; O.Y = Y; O.Z = Z; O.Measure = Measure; Examples.Add(O); }
		}
	};

	double SegSegDistance(double Ax, double Ay, double Bx, double By, double Cx, double Cy, double Dx, double Dy)
	{
		auto Orient = [](double Px, double Py, double Qx, double Qy, double Rx, double Ry) { return (Qx - Px) * (Ry - Py) - (Qy - Py) * (Rx - Px); };
		const double O1 = Orient(Ax, Ay, Bx, By, Cx, Cy), O2 = Orient(Ax, Ay, Bx, By, Dx, Dy), O3 = Orient(Cx, Cy, Dx, Dy, Ax, Ay), O4 = Orient(Cx, Cy, Dx, Dy, Bx, By);
		if (((O1 > 0.0) != (O2 > 0.0)) && ((O3 > 0.0) != (O4 > 0.0)) && O1 != 0.0 && O2 != 0.0 && O3 != 0.0 && O4 != 0.0) return 0.0;
		auto PointSeg = [](double Px, double Py, double Sx, double Sy, double Ex, double Ey)
		{
			const double Dx2 = Ex - Sx, Dy2 = Ey - Sy;
			const double L2 = Dx2 * Dx2 + Dy2 * Dy2;
			const double T = L2 > 1e-12 ? FMath::Clamp(((Px - Sx) * Dx2 + (Py - Sy) * Dy2) / L2, 0.0, 1.0) : 0.0;
			return FMath::Sqrt(FMath::Square(Sx + Dx2 * T - Px) + FMath::Square(Sy + Dy2 * T - Py));
		};
		return FMath::Min(FMath::Min(PointSeg(Ax, Ay, Cx, Cy, Dx, Dy), PointSeg(Bx, By, Cx, Cy, Dx, Dy)), FMath::Min(PointSeg(Cx, Cy, Ax, Ay, Bx, By), PointSeg(Dx, Dy, Ax, Ay, Bx, By)));
	}

	/** Exact distance between two rectangles (0 when they overlap): corner containment, then edge to edge. Independent of the separating axis test the placer uses. */
	double RectDistanceExact(const FRect& A, const FRect& B)
	{
		double Ax[4], Ay[4], Bx[4], By[4];
		const double Cu[4] = { -1.0, 1.0, 1.0, -1.0 }, Cv[4] = { -1.0, -1.0, 1.0, 1.0 };
		for (int32 K = 0; K < 4; ++K)
		{
			A.ToWorld(Cu[K] * A.Hu, Cv[K] * A.Hv, Ax[K], Ay[K]);
			B.ToWorld(Cu[K] * B.Hu, Cv[K] * B.Hv, Bx[K], By[K]);
		}
		for (int32 K = 0; K < 4; ++K)
		{
			double U, V;
			B.ToLocal(Ax[K], Ay[K], U, V);
			if (FMath::Abs(U) <= B.Hu && FMath::Abs(V) <= B.Hv) return 0.0;
			A.ToLocal(Bx[K], By[K], U, V);
			if (FMath::Abs(U) <= A.Hu && FMath::Abs(V) <= A.Hv) return 0.0;
		}
		double Best = 1e18;
		for (int32 I = 0; I < 4; ++I)
		{
			for (int32 J = 0; J < 4; ++J)
			{
				Best = FMath::Min(Best, SegSegDistance(Ax[I], Ay[I], Ax[(I + 1) % 4], Ay[(I + 1) % 4], Bx[J], By[J], Bx[(J + 1) % 4], By[(J + 1) % 4]));
				if (Best <= 0.0) return 0.0;
			}
		}
		return Best;
	}

	bool PointInPoly(const TArray<FVector2d>& Pts, double X, double Y)
	{
		bool bInside = false;
		for (int32 I = 0, J = Pts.Num() - 1; I < Pts.Num(); J = I++)
		{
			if ((Pts[I].Y > Y) != (Pts[J].Y > Y) && X < (Pts[J].X - Pts[I].X) * (Y - Pts[I].Y) / (Pts[J].Y - Pts[I].Y + 1e-12) + Pts[I].X) bInside = !bInside;
		}
		return bInside;
	}

	FString Where(const FAcc& A)
	{
		FString S;
		for (int32 I = 0; I < A.Examples.Num() && I < 5; ++I) S += FString::Printf(TEXT("%s(%.0f, %.0f)"), I == 0 ? TEXT("") : TEXT(" "), A.Examples[I].X, A.Examples[I].Y);
		return S;
	}
}

void FHtsBuildingAudit::Footprint(const FHtsBuildingKit& Kit, const FHtsBuildingInstance& I, double& Cx, double& Cy, double& AngRad, double& Hu, double& Hv)
{
	Cx = I.X; Cy = I.Y;
	AngRad = FMath::DegreesToRadians(I.YawDeg);
	Hu = Kit.HalfX * I.Sx;
	Hv = Kit.HalfY * I.Sy;
}

double FHtsBuildingAudit::SegmentRectDistance(double Cx, double Cy, double AngRad, double Hu, double Hv, double Ax, double Ay, double Bx, double By)
{
	return HtsBld::SegmentRectDistance(FRect(Cx, Cy, AngRad, Hu, Hv), Ax, Ay, Bx, By);
}

double FHtsBuildingAudit::RectGap(double Ax, double Ay, double AAng, double AHu, double AHv, double Bx, double By, double BAng, double BHu, double BHv)
{
	return HtsBld::RectGap(FRect(Ax, Ay, AAng, AHu, AHv), FRect(Bx, By, BAng, BHu, BHv));
}

void FHtsBuildingAudit::Run(const FHtsBuildingInputs& In, const FHtsBuildingOptions& Opt, FHtsBuildingResult& Out)
{
	const TArray<FHtsBuildingInstance>& Bs = Out.Instances;
	const int32 N = Bs.Num();
	Out.Acceptance.Tests.Reset();
	TArray<FRect> Rects;
	Rects.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		double Cx, Cy, Ang, Hu, Hv;
		Footprint(In.Kits[Bs[I].Kit], Bs[I], Cx, Cy, Ang, Hu, Hv);
		Rects[I] = FRect(Cx, Cy, Ang, Hu, Hv);
	}

	FAcc A10;                                                           // terrace banks that reach a road, a junction surface or water (collected over the sections below)
	auto Finish = [&](const TCHAR* Id, const TCHAR* Name, const TCHAR* Unit, double Limit, bool bCritical, const FAcc& A, const TCHAR* Kind, int32 Severity, const TCHAR* Reason)
	{
		FHtsTestResult T;
		T.Id = Id; T.Group = TEXT("buildings"); T.Name = Name; T.Unit = Unit;
		T.Value = A.Count; T.Limit = Limit; T.bPass = A.Count <= Limit; T.bCritical = bCritical;
		T.Examples = Where(A);
		Out.Acceptance.Tests.Add(T);
		if (A.Count > Limit)
		{
			for (const FOffender& O : A.Examples)
			{
				const FString Mesh = Bs.IsValidIndex(O.Idx) ? In.Kits[Bs[O.Idx].Kit].Mesh : FString(TEXT("ground"));
				Out.Quality.Add(Kind, Severity, FVector3d(O.X, O.Y, O.Z), TEXT("buildings"), FString::Printf(TEXT("%s (%s): %s"), Reason, *Mesh, O.Measure > 0.0 ? *FString::Printf(TEXT("%.2f m"), O.Measure) : TEXT("")), O.Measure);
			}
		}
	};

	// ------------------------------------------------------------------------------------------------ B01 roads, B02 junction surfaces (+ the banks of the terraces, B10)
	{
		TArray<float> RoadPen, PadPen, BankPen;
		RoadPen.Init(0.f, N);
		PadPen.Init(0.f, N);
		BankPen.Init(0.f, N);
		if (In.Net)
		{
			const FHtsRoadNetwork& Net = *In.Net;
			struct FBox { double X0, Y0, X1, Y1, Keep; };
			TArray<FBox> Boxes;
			Boxes.SetNum(Net.Roads.Num());
			for (int32 Ri = 0; Ri < Net.Roads.Num(); ++Ri)
			{
				const FHtsRoad& Rd = Net.Roads[Ri];
				const bool bStruct = Rd.bBridge || Rd.bTunnel || !Rd.Structure.IsEmpty();
				const double Keep = Rd.Width * 0.5 + FHtsRoadClasses::Get(FMath::Clamp(Rd.Cls, 0, 5)).Shoulder + (bStruct ? Opt.StructureGapM : Opt.RoadGapM);
				FBox& Bx = Boxes[Ri];
				Bx.X0 = Bx.Y0 = 1e18; Bx.X1 = Bx.Y1 = -1e18; Bx.Keep = Keep;
				for (const FVector3d& P : Rd.Pts) { Bx.X0 = FMath::Min(Bx.X0, P.X); Bx.Y0 = FMath::Min(Bx.Y0, P.Y); Bx.X1 = FMath::Max(Bx.X1, P.X); Bx.Y1 = FMath::Max(Bx.Y1, P.Y); }
				const double Grow = Keep + Opt.BlendMaxM;
				Bx.X0 -= Grow; Bx.Y0 -= Grow; Bx.X1 += Grow; Bx.Y1 += Grow;
			}
			ParallelFor(N, [&](int32 I)
			{
				const FHtsBuildingInstance& B = Bs[I];
				const double Extra = B.bTerrace ? 0.0 : -(Opt.RoadGapM - Opt.LightRoadGapM);       // a stall stands closer to the road than a house with its shelf
				const double Blend = B.bTerrace ? B.BlendM : 0.0;
				const FRect& R = Rects[I];
				const double Rad = R.Radius();
				float Worst = 0.f, WorstBank = 0.f;
				for (int32 Ri = 0; Ri < Boxes.Num(); ++Ri)
				{
					const FBox& Bx = Boxes[Ri];
					if (R.Cx + Rad < Bx.X0 || R.Cx - Rad > Bx.X1 || R.Cy + Rad < Bx.Y0 || R.Cy - Rad > Bx.Y1) continue;
					const TArray<FVector3d>& Pts = Net.Roads[Ri].Pts;
					const double Keep = Bx.Keep + Extra;
					for (int32 P = 0; P + 1 < Pts.Num(); ++P)
					{
						const double Ax = Pts[P].X, Ay = Pts[P].Y, Bxx = Pts[P + 1].X, Byy = Pts[P + 1].Y;
						const double Grow = Keep + Blend;
						if (FMath::Max(Ax, Bxx) + Grow < R.Cx - Rad || FMath::Min(Ax, Bxx) - Grow > R.Cx + Rad || FMath::Max(Ay, Byy) + Grow < R.Cy - Rad || FMath::Min(Ay, Byy) - Grow > R.Cy + Rad) continue;
						const double D = HtsBld::SegmentRectDistance(R, Ax, Ay, Bxx, Byy);
						if (Keep - D > Tol) Worst = FMath::Max(Worst, static_cast<float>(Keep - D));
						if (B.bTerrace && Keep + Blend - D > Tol) WorstBank = FMath::Max(WorstBank, static_cast<float>(Keep + Blend - D));
					}
				}
				RoadPen[I] = Worst;
				float WorstPad = 0.f;
				for (const FHtsJunction& J : Net.Junctions)
				{
					if (J.Arms.Num() < 2 && !J.bDeadEnd) continue;
					const double Keep = J.R + Opt.PadGapM + Extra;
					if (FMath::Abs(J.X - R.Cx) > Rad + Keep + Blend || FMath::Abs(J.Y - R.Cy) > Rad + Keep + Blend) continue;
					const double D = PointRectDistance(R, J.X, J.Y);
					if (Keep - D > Tol) WorstPad = FMath::Max(WorstPad, static_cast<float>(Keep - D));
					if (B.bTerrace && Keep + Blend - D > Tol) WorstBank = FMath::Max(WorstBank, static_cast<float>(Keep + Blend - D));
				}
				PadPen[I] = WorstPad;
				BankPen[I] = WorstBank;
			});
		}
		FAcc A1, A2;
		for (int32 I = 0; I < N; ++I)
		{
			if (RoadPen[I] > 0.f) A1.Add(I, Bs[I], RoadPen[I]);
			if (PadPen[I] > 0.f) A2.Add(I, Bs[I], PadPen[I]);
			if (BankPen[I] > 0.f) A10.AddUnique(I, Bs[I], BankPen[I]);
		}
		Finish(TEXT("B01"), TEXT("Buildings keep clear of roads (carriageway, shoulder and safety gap)"), TEXT("buildings"), 0.0, true, A1, TEXT("building_on_road"), 3, TEXT("stands on a road or closer than the safety gap"));
		Finish(TEXT("B02"), TEXT("Buildings keep clear of junction surfaces"), TEXT("buildings"), 0.0, true, A2, TEXT("building_on_junction"), 3, TEXT("stands on a junction surface"));
	}

	// ------------------------------------------------------------------------------------------------ B03 overlaps (sweep over x, exact rectangle distance)
	{
		TArray<int32> Order;
		Order.SetNum(N);
		for (int32 I = 0; I < N; ++I) Order[I] = I;
		Order.Sort([&Rects](int32 A, int32 C) { return Rects[A].Cx - Rects[A].Radius() < Rects[C].Cx - Rects[C].Radius(); });
		double MaxRad = 0.0;
		for (const FRect& R : Rects) MaxRad = FMath::Max(MaxRad, R.Radius());
		FAcc A3;
		for (int32 Oi = 0; Oi < N; ++Oi)
		{
			const int32 I = Order[Oi];
			const FRect& Ri = Rects[I];
			for (int32 Oj = Oi + 1; Oj < N; ++Oj)
			{
				const int32 J = Order[Oj];
				const FRect& Rj = Rects[J];
				if (Rj.Cx - Rj.Radius() > Ri.Cx + Ri.Radius() + 1.0) break;
				if (FMath::Abs(Rj.Cy - Ri.Cy) > Ri.Radius() + Rj.Radius() + 1.0) continue;
				const double D = RectDistanceExact(Ri, Rj);
				if (D < 0.1) A3.Add(I, Bs[I], 0.1 - D);
			}
		}
		Finish(TEXT("B03"), TEXT("No two buildings overlap or touch"), TEXT("pairs"), 0.0, true, A3, TEXT("building_overlap"), 3, TEXT("overlaps or touches another building"));
	}

	// ------------------------------------------------------------------------------------------------ B04 ground under the building (final ground), B06 carve faces round the shelf
	{
		const FHtsHeightField* Final = Out.FinalGround.IsValid() ? Out.FinalGround.Get() : In.Ground;
		TArray<float> Range, Delta;
		Range.Init(0.f, N);
		Delta.Init(0.f, N);
		const bool bNat = In.Natural && In.Natural->IsValid();
		if (Final && Final->IsValid() && In.Ground && In.Ground->IsValid())
		{
			ParallelFor(N, [&](int32 I)
			{
				const FRect& R = Rects[I];
				double Lo = 1e18, Hi = -1e18;
				for (int32 Iu = -3; Iu <= 3; ++Iu)
				{
					for (int32 Iv = -3; Iv <= 3; ++Iv)
					{
						double X, Y;
						R.ToWorld(R.Hu * Iu / 3.0, R.Hv * Iv / 3.0, X, Y);
						const double Z = Final->At(X, Y);
						Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z);
					}
				}
				Range[I] = static_cast<float>(Hi - Lo);
				if (bNat)
				{
					const double Ring = Bs[I].bTerrace ? Opt.PadM + Bs[I].BlendM : 1.0;
					double Worst = 0.0;
					for (int32 Iu = -2; Iu <= 2; ++Iu)
					{
						for (int32 Iv = -2; Iv <= 2; ++Iv)
						{
							double X, Y;
							R.ToWorld((R.Hu + Ring) * Iu * 0.5, (R.Hv + Ring) * Iv * 0.5, X, Y);
							Worst = FMath::Max(Worst, FMath::Abs(In.Ground->At(X, Y) - In.Natural->At(X, Y)));
						}
					}
					Delta[I] = static_cast<float>(Worst);
				}
			});
		}
		FAcc A4, A6;
		for (int32 I = 0; I < N; ++I)
		{
			const double Lim = Bs[I].bTerrace ? 0.12 : In.Kits[Bs[I].Kit].MaxRangeM + Tol;
			if (Range[I] > Lim) A4.Add(I, Bs[I], Range[I] - Lim);
			if (bNat && Delta[I] > Opt.MaxCarveM + Tol) A6.Add(I, Bs[I], Delta[I]);
		}
		Finish(TEXT("B04"), TEXT("The ground under a building is flat in the final ground (shelf) or level enough for its kind"), TEXT("buildings"), 0.0, true, A4, TEXT("building_steep"), 3, TEXT("ground not flat under the footprint by"));
		Finish(TEXT("B06"), TEXT("Buildings do not stand on cut or fill faces of the road carve (shelf and bank included)"), TEXT("buildings"), 0.0, false, A6, TEXT("building_carve_face"), 2, TEXT("the carve changed the ground round it by"));
	}

	// ------------------------------------------------------------------------------------------------ B05 water, B07 landmarks
	{
		FAcc A5, A7;
		for (int32 I = 0; I < N && In.Water; ++I)
		{
			const FRect& R = Rects[I];
			const double Rad = R.Radius();
			bool bWet = false;
			for (const FHtsCarveRiver& Rv : In.Water->Rivers)
			{
				const double Keep = FMath::Max(Rv.Width, 2.0) * 0.5 + Opt.WaterGapM + (Bs[I].bTerrace ? 0.0 : -(Opt.RoadGapM - Opt.LightRoadGapM)) - Tol;
				const double Bank = Bs[I].bTerrace ? Bs[I].BlendM : 0.0;
				for (int32 P = 0; P + 1 < Rv.Pts.Num() && !bWet; ++P)
				{
					const double Ax = Rv.Pts[P].X, Ay = Rv.Pts[P].Y, Bx = Rv.Pts[P + 1].X, By = Rv.Pts[P + 1].Y;
					if (FMath::Max(Ax, Bx) + Keep + Bank < R.Cx - Rad || FMath::Min(Ax, Bx) - Keep - Bank > R.Cx + Rad || FMath::Max(Ay, By) + Keep + Bank < R.Cy - Rad || FMath::Min(Ay, By) - Keep - Bank > R.Cy + Rad) continue;
					const double D = HtsBld::SegmentRectDistance(R, Ax, Ay, Bx, By);
					if (D < Keep) bWet = true;
					else if (Bs[I].bTerrace && D < Keep + Bank) A10.AddUnique(I, Bs[I], Keep + Bank - D);
				}
				if (bWet) break;
			}
			for (int32 L = 0; L < In.Water->Lakes.Num() && !bWet; ++L)
			{
				const TArray<FVector2d>& Pts = In.Water->Lakes[L].Pts;
				if (Pts.Num() < 3) continue;
				double X0 = 1e18, Y0 = 1e18, X1 = -1e18, Y1 = -1e18;
				for (const FVector2d& Q : Pts) { X0 = FMath::Min(X0, Q.X); Y0 = FMath::Min(Y0, Q.Y); X1 = FMath::Max(X1, Q.X); Y1 = FMath::Max(Y1, Q.Y); }
				if (R.Cx + Rad < X0 - 5.0 || R.Cx - Rad > X1 + 5.0 || R.Cy + Rad < Y0 - 5.0 || R.Cy - Rad > Y1 + 5.0) continue;
				double Px[5], Py[5];
				R.ToWorld(-R.Hu, -R.Hv, Px[0], Py[0]); R.ToWorld(R.Hu, -R.Hv, Px[1], Py[1]); R.ToWorld(R.Hu, R.Hv, Px[2], Py[2]); R.ToWorld(-R.Hu, R.Hv, Px[3], Py[3]);
				Px[4] = R.Cx; Py[4] = R.Cy;
				for (int32 K = 0; K < 5 && !bWet; ++K) { if (PointInPoly(Pts, Px[K], Py[K])) bWet = true; }
				for (int32 P = 0; P < Pts.Num() && !bWet; ++P)
				{
					const FVector2d& A = Pts[P];
					const FVector2d& B = Pts[(P + 1) % Pts.Num()];
					if (HtsBld::SegmentRectDistance(R, A.X, A.Y, B.X, B.Y) < Opt.WaterGapM - Tol) bWet = true;
				}
			}
			if (bWet) A5.Add(I, Bs[I], 0.0);
			for (const FHtsCarveLandmark& Lm : In.Water->Landmarks)
			{
				if (FMath::Abs(Lm.X - R.Cx) > Rad + Lm.R + Opt.LandmarkGapM || FMath::Abs(Lm.Y - R.Cy) > Rad + Lm.R + Opt.LandmarkGapM) continue;
				const double Pen = Lm.R + Opt.LandmarkGapM - Tol - PointRectDistance(R, Lm.X, Lm.Y);
				if (Pen > 0.0) { A7.Add(I, Bs[I], Pen); break; }
			}
		}
		Finish(TEXT("B05"), TEXT("Buildings stay out of rivers and lakes"), TEXT("buildings"), 0.0, true, A5, TEXT("building_in_water"), 3, TEXT("stands in or at the edge of water"));
		Finish(TEXT("B07"), TEXT("Buildings keep clear of landmark terraces"), TEXT("buildings"), 0.0, false, A7, TEXT("building_on_landmark"), 2, TEXT("stands on a landmark terrace"));
	}

	// ------------------------------------------------------------------------------------------------ B10 terrace banks, B11 the shelves change the ground only where they are
	{
		Finish(TEXT("B10"), TEXT("The slope a terrace blends into keeps clear of roads, junction surfaces and water"), TEXT("buildings"), 0.0, true, A10, TEXT("building_bank_on_road"), 3, TEXT("the bank of its terrace reaches a road, junction surface or water by"));
		FAcc A11;
		if (Out.FinalGround.IsValid() && In.Ground && In.Ground->IsValid())
		{
			const double Quad = In.Geo.LandscapeQuadM, Corner = In.Geo.LandscapeCornerM();
			const int32 NV = In.Geo.LandscapeVerts;
			struct FInfl { double Cx, Cy, Ca, Sa, Hu, Hv, Reach; };
			TArray<FInfl> Infl;
			TMap<int64, TArray<int32>> Cells;
			for (const FHtsBuildingInstance& B : Bs)
			{
				if (!B.bTerrace) continue;
				FInfl F;
				const double Ang = FMath::DegreesToRadians(B.YawDeg);
				F.Cx = B.X; F.Cy = B.Y; F.Ca = FMath::Cos(Ang); F.Sa = FMath::Sin(Ang);
				F.Hu = In.Kits[B.Kit].HalfX * B.Sx; F.Hv = In.Kits[B.Kit].HalfY * B.Sy; F.Reach = Opt.PadM + B.BlendM + 0.01;
				const double Rad = FMath::Sqrt(F.Hu * F.Hu + F.Hv * F.Hv) + F.Reach + Quad;
				const int32 K = Infl.Add(F);
				for (int32 Gx = FMath::FloorToInt((F.Cx - Rad) / 64.0); Gx <= FMath::FloorToInt((F.Cx + Rad) / 64.0); ++Gx)
				{
					for (int32 Gy = FMath::FloorToInt((F.Cy - Rad) / 64.0); Gy <= FMath::FloorToInt((F.Cy + Rad) / 64.0); ++Gy) Cells.FindOrAdd(static_cast<int64>(Gx + 4096) * 100003 + (Gy + 4096)).Add(K);
				}
			}
			const TArray<float>& Orig = In.Ground->Raw();
			const TArray<float>& Fin = Out.FinalGround->Raw();
			TArray<int32> RowBad;
			TArray<float> RowX, RowY;
			RowBad.Init(0, NV);
			RowX.Init(0.f, NV);
			RowY.Init(0.f, NV);
			ParallelFor(NV, [&](int32 Vj)
			{
				const int64 Base = static_cast<int64>(Vj) * NV;
				for (int32 Vi = 0; Vi < NV; ++Vi)
				{
					if (Fin[Base + Vi] == Orig[Base + Vi]) continue;
					const double X = Corner + Vi * Quad, Y = Corner + Vj * Quad;
					bool bInside = false;
					if (const TArray<int32>* C = Cells.Find(static_cast<int64>(FMath::FloorToInt(X / 64.0) + 4096) * 100003 + (FMath::FloorToInt(Y / 64.0) + 4096)))
					{
						for (const int32 K : *C)
						{
							const FInfl& F = Infl[K];
							const double Dx = X - F.Cx, Dy = Y - F.Cy;
							if (PointBoxDistance(Dx * F.Ca + Dy * F.Sa, -Dx * F.Sa + Dy * F.Ca, F.Hu, F.Hv) <= F.Reach) { bInside = true; break; }
						}
					}
					if (!bInside) { if (RowBad[Vj]++ == 0) { RowX[Vj] = static_cast<float>(X); RowY[Vj] = static_cast<float>(Y); } }
				}
			});
			for (int32 Vj = 0; Vj < NV; ++Vj) { for (int32 K = 0; K < RowBad[Vj]; ++K) A11.AddAt(RowX[Vj], RowY[Vj], 0.0, 0.0); }
		}
		Finish(TEXT("B11"), TEXT("The shelves change the ground only within their own reach (vertices changed outside every shelf)"), TEXT("vertices"), 0.0, true, A11, TEXT("terrace_stray"), 3, TEXT("the ground changed where no shelf reaches"));
	}

	// ------------------------------------------------------------------------------------------------ B08 the front faces a road (information), B09 repetition (information)
	{
		TArray<uint8> Away;
		Away.Init(0, N);
		if (In.Net)
		{
			const FHtsRoadNetwork& Net = *In.Net;
			ParallelFor(N, [&](int32 I)
			{
				const FRect& R = Rects[I];
				double Best = 1e18, Bx = 0.0, By = 0.0;
				const int32 Host = Net.FindRoad(Bs[I].Road);                  // the road it stands at (the nearest road may be another one at a corner)
				for (int32 Ri = 0; Ri < Net.Roads.Num(); ++Ri)
				{
					if (Host != INDEX_NONE && Ri != Host) continue;
					const FHtsRoad& Rd = Net.Roads[Ri];
					for (int32 P = 0; P + 1 < Rd.Pts.Num(); ++P)
					{
						const double Ax = Rd.Pts[P].X, Ay = Rd.Pts[P].Y, Ex = Rd.Pts[P + 1].X, Ey = Rd.Pts[P + 1].Y;
						if (FMath::Min(Ax, Ex) > R.Cx + 70.0 || FMath::Max(Ax, Ex) < R.Cx - 70.0 || FMath::Min(Ay, Ey) > R.Cy + 70.0 || FMath::Max(Ay, Ey) < R.Cy - 70.0) continue;
						const double Dx = Ex - Ax, Dy = Ey - Ay;
						const double L2 = Dx * Dx + Dy * Dy;
						const double T = L2 > 1e-12 ? FMath::Clamp(((R.Cx - Ax) * Dx + (R.Cy - Ay) * Dy) / L2, 0.0, 1.0) : 0.0;
						const double Qx = Ax + Dx * T, Qy = Ay + Dy * T;
						const double D = FMath::Sqrt(FMath::Square(Qx - R.Cx) + FMath::Square(Qy - R.Cy));
						if (D < Best) { Best = D; Bx = Qx; By = Qy; }
					}
				}
				if (Best > 1e17) return;
				const double Yaw = FMath::DegreesToRadians(Bs[I].YawDeg - In.Kits[Bs[I].Kit].FrontYawDeg);
				const double Fx = -FMath::Sin(Yaw), Fy = FMath::Cos(Yaw);
				const double Tx = Bx - R.Cx, Ty = By - R.Cy;
				const double L = FMath::Sqrt(Tx * Tx + Ty * Ty);
				if (L < 1e-6) return;
				const double CosA = (Fx * Tx + Fy * Ty) / L;
				if (CosA >= FMath::Cos(FMath::DegreesToRadians(40.0))) return;           // the front looks at the nearest point of its road
				// a second row: the road is farther along the front, behind the first row; three rays within 20 degrees of the front still reach it
				bool bSeen = false;
				for (int32 K = -1; K <= 1 && !bSeen; ++K)
				{
					const double Ang = FMath::DegreesToRadians(20.0 * K);
					const double Dx = Fx * FMath::Cos(Ang) - Fy * FMath::Sin(Ang), Dy = Fx * FMath::Sin(Ang) + Fy * FMath::Cos(Ang);
					for (int32 Ri = 0; Ri < Net.Roads.Num() && !bSeen; ++Ri)
					{
						if (Host != INDEX_NONE && Ri != Host) continue;
						const TArray<FVector3d>& Pts = Net.Roads[Ri].Pts;
						for (int32 P = 0; P + 1 < Pts.Num() && !bSeen; ++P)
						{
							const double Ax = Pts[P].X, Ay = Pts[P].Y, Sx = Pts[P + 1].X - Ax, Sy = Pts[P + 1].Y - Ay;
							const double Den = Dx * Sy - Dy * Sx;
							if (FMath::Abs(Den) < 1e-12) continue;
							const double T = ((Ax - R.Cx) * Sy - (Ay - R.Cy) * Sx) / Den;
							const double U = ((Ax - R.Cx) * Dy - (Ay - R.Cy) * Dx) / Den;
							if (T >= 0.0 && T <= 80.0 && U >= 0.0 && U <= 1.0) bSeen = true;
						}
					}
				}
				if (!bSeen) Away[I] = 1;
			});
		}
		FAcc A8;
		for (int32 I = 0; I < N; ++I) { if (Away[I]) A8.Add(I, Bs[I], 0.0); }
		Finish(TEXT("B08"), TEXT("The front of a building looks at its road (within 40 degrees, up to 4 % may not)"), TEXT("buildings"), N * 0.04, false, A8, TEXT("building_turned_away"), 1, TEXT("front turned away from the nearest road"));

		TArray<int32> Order;
		Order.SetNum(N);
		for (int32 I = 0; I < N; ++I) Order[I] = I;
		Order.Sort([&Rects](int32 A, int32 C) { return Rects[A].Cx < Rects[C].Cx; });
		FAcc A9;
		for (int32 Oi = 0; Oi < N; ++Oi)
		{
			const int32 I = Order[Oi];
			int32 Same = 0;
			auto Look = [&Bs](int32 A, int32 C) { return Bs[A].Kit == Bs[C].Kit && Bs[A].Tint.Equals(Bs[C].Tint, 0.01f) && FMath::Abs(Bs[A].HueShift - Bs[C].HueShift) < 0.01f; };
			for (int32 Oj = Oi + 1; Oj < N && Rects[Order[Oj]].Cx - Rects[I].Cx <= 25.0; ++Oj)
			{
				const int32 J = Order[Oj];
				if (FMath::Square(Rects[J].Cx - Rects[I].Cx) + FMath::Square(Rects[J].Cy - Rects[I].Cy) <= 625.0 && Look(I, J)) ++Same;
			}
			for (int32 Oj = Oi - 1; Oj >= 0 && Rects[I].Cx - Rects[Order[Oj]].Cx <= 25.0; --Oj)
			{
				const int32 J = Order[Oj];
				if (FMath::Square(Rects[J].Cx - Rects[I].Cx) + FMath::Square(Rects[J].Cy - Rects[I].Cy) <= 625.0 && Look(I, J)) ++Same;
			}
			if (Same >= 3) A9.Add(I, Bs[I], 0.0);
		}
		Finish(TEXT("B09"), TEXT("No street of look-alikes (a building with three or more of the same kit and colour within 25 m; up to 3 % may)"), TEXT("buildings"), N * 0.03, false, A9, TEXT("building_repeat"), 1, TEXT("three or more look-alike neighbours"));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("buildings audit: %d tests, %d failed"), Out.Acceptance.Tests.Num(), Out.Acceptance.Failed());
}
