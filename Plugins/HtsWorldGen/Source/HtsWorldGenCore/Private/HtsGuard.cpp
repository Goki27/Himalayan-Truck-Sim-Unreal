#include "HtsGuard.h"

#include "HtsBuildingGeom.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** A small scanner over the bytes of a JSON file that holds nothing but {"name": [[n, n, ...], ...]}. strtod stops at the first character that is no number (the buffer ends in a zero byte). */
	struct FScan
	{
		const char* P = nullptr;
		const char* E = nullptr;
		void Ws() { while (P < E && (*P == ' ' || *P == '\n' || *P == '\r' || *P == '\t')) ++P; }
		bool Eat(char C) { Ws(); if (P < E && *P == C) { ++P; return true; } return false; }
		bool Peek(char C) { Ws(); return P < E && *P == C; }
		bool Str(FString& Out)
		{
			Ws();
			if (P >= E || *P != '"') return false;
			++P;
			const char* S = P;
			while (P < E && *P != '"') { if (*P == '\\' && P + 1 < E) ++P; ++P; }
			if (P >= E) return false;
			const FUTF8ToTCHAR Conv(S, static_cast<int32>(P - S));
			Out = FString(Conv.Length(), Conv.Get());
			++P;
			return true;
		}
		bool Num(double& V)
		{
			Ws();
			char* End = nullptr;
			V = strtod(P, &End);
			if (End == P) return false;
			P = End;
			return true;
		}
	};

	/** Segments with a half width in a grid; a query returns the gap from a point (with a radius) to the nearest road edge. */
	class FRoadWorld
	{
	public:
		TArray<float> Ax, Ay, Bx, By, Half;
		HtsBld::FCsrGrid Grid;
		struct FPad { double X, Y, R; };
		TArray<FPad> Pads;
		HtsBld::FCsrGrid PadGrid;
		TArray<HtsBld::FRect> Houses;
		HtsBld::FCsrGrid HouseGrid;

		void Build(const FHtsRoadNetwork& Net, const TArray<FHtsGuardRect>& InHouses)
		{
			double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
			for (const FHtsRoad& R : Net.Roads)
			{
				if (R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) continue;                       // trees stand under a bridge and over a tunnel
				const double H = 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder;
				for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
				{
					Ax.Add(static_cast<float>(R.Pts[i].X)); Ay.Add(static_cast<float>(R.Pts[i].Y));
					Bx.Add(static_cast<float>(R.Pts[i + 1].X)); By.Add(static_cast<float>(R.Pts[i + 1].Y));
					Half.Add(static_cast<float>(H + FMath::Max(R.ApexExtra(R.Pts[i], H), R.ApexExtra(R.Pts[i + 1], H))));   // (+ a widened hairpin apex)
				}
				for (const FVector3d& P : R.Pts) { X0 = FMath::Min(X0, P.X); Y0 = FMath::Min(Y0, P.Y); X1 = FMath::Max(X1, P.X); Y1 = FMath::Max(Y1, P.Y); }
			}
			for (const FHtsJunction& J : Net.Junctions)
			{
				Pads.Add({ J.X, J.Y, J.R });
				X0 = FMath::Min(X0, J.X - J.R); Y0 = FMath::Min(Y0, J.Y - J.R); X1 = FMath::Max(X1, J.X + J.R); Y1 = FMath::Max(Y1, J.Y + J.R);
			}
			for (const FHtsGuardRect& H : InHouses)
			{
				Houses.Add(HtsBld::FRect(H.Cx, H.Cy, H.AngRad, H.Hu, H.Hv));
				X0 = FMath::Min(X0, H.Cx - 20.0); Y0 = FMath::Min(Y0, H.Cy - 20.0); X1 = FMath::Max(X1, H.Cx + 20.0); Y1 = FMath::Max(Y1, H.Cy + 20.0);
			}
			if (X0 > X1) { X0 = Y0 = 0.0; X1 = Y1 = 1.0; }
			const double Origin = FMath::Min(X0, Y0) - 16.0, Extent = FMath::Max(X1, Y1) - Origin + 32.0;
			const double Reach = 9.0;                                                                // the most a query looks beyond the half width: a 5.6 m rock plus the gap
			Grid.Init(Origin, Extent, 8.0);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (int32 i = 0; i < Ax.Num(); ++i)
				{
					const double E = Half[i] + Reach;
					const double Lx = FMath::Min(Ax[i], Bx[i]) - E, Hx = FMath::Max(Ax[i], Bx[i]) + E, Ly = FMath::Min(Ay[i], By[i]) - E, Hy = FMath::Max(Ay[i], By[i]) + E;
					if (Pass == 0) Grid.Count(Lx, Ly, Hx, Hy); else Grid.Put(i, Lx, Ly, Hx, Hy);
				}
				if (Pass == 0) Grid.Prepare();
			}
			PadGrid.Init(Origin, Extent, 16.0);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (int32 i = 0; i < Pads.Num(); ++i)
				{
					const double E = Pads[i].R + Reach;
					if (Pass == 0) PadGrid.Count(Pads[i].X - E, Pads[i].Y - E, Pads[i].X + E, Pads[i].Y + E); else PadGrid.Put(i, Pads[i].X - E, Pads[i].Y - E, Pads[i].X + E, Pads[i].Y + E);
				}
				if (Pass == 0) PadGrid.Prepare();
			}
			HouseGrid.Init(Origin, Extent, 16.0);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (int32 i = 0; i < Houses.Num(); ++i)
				{
					const double E = Houses[i].Radius() + Reach;
					if (Pass == 0) HouseGrid.Count(Houses[i].Cx - E, Houses[i].Cy - E, Houses[i].Cx + E, Houses[i].Cy + E); else HouseGrid.Put(i, Houses[i].Cx - E, Houses[i].Cy - E, Houses[i].Cx + E, Houses[i].Cy + E);
				}
				if (Pass == 0) HouseGrid.Prepare();
			}
		}

		/** Gap from the disc (X, Y, Rad) to the nearest road edge (carriageway and shoulder); 1e9 when no road is near. Negative: the disc reaches into the road. */
		double RoadGap(double X, double Y, double Rad) const
		{
			double Best = 1e9;
			const int32 C = Grid.CellOf(Y) * Grid.N + Grid.CellOf(X);
			for (int32 k = Grid.Start[C]; k < Grid.Start[C + 1]; ++k)
			{
				const int32 i = Grid.Items[k];
				const double Dx = Bx[i] - Ax[i], Dy = By[i] - Ay[i];
				const double L2 = Dx * Dx + Dy * Dy;
				const double T = L2 > 1e-9 ? FMath::Clamp(((X - Ax[i]) * Dx + (Y - Ay[i]) * Dy) / L2, 0.0, 1.0) : 0.0;
				const double D = FMath::Sqrt(FMath::Square(Ax[i] + Dx * T - X) + FMath::Square(Ay[i] + Dy * T - Y)) - Half[i] - Rad;
				Best = FMath::Min(Best, D);
			}
			return Best;
		}

		double PadGap(double X, double Y, double Rad) const
		{
			double Best = 1e9;
			const int32 C = PadGrid.CellOf(Y) * PadGrid.N + PadGrid.CellOf(X);
			for (int32 k = PadGrid.Start[C]; k < PadGrid.Start[C + 1]; ++k)
			{
				const FPad& P = Pads[PadGrid.Items[k]];
				Best = FMath::Min(Best, FMath::Sqrt(FMath::Square(P.X - X) + FMath::Square(P.Y - Y)) - P.R - Rad);
			}
			return Best;
		}

		double HouseGap(double X, double Y, double Rad) const
		{
			double Best = 1e9;
			const int32 C = HouseGrid.CellOf(Y) * HouseGrid.N + HouseGrid.CellOf(X);
			for (int32 k = HouseGrid.Start[C]; k < HouseGrid.Start[C + 1]; ++k) Best = FMath::Min(Best, HtsBld::PointRectDistance(Houses[HouseGrid.Items[k]], X, Y) - Rad);
			return Best;
		}
	};

	enum class EWhy { None, Road, Pad, House };

	EWhy Judge(const FRoadWorld& W, double X, double Y, double Rad, double RoadGap, double PadGap, double HouseGap)
	{
		if (W.RoadGap(X, Y, Rad) < RoadGap) return EWhy::Road;
		if (W.PadGap(X, Y, Rad) < PadGap) return EWhy::Pad;
		if (W.HouseGap(X, Y, Rad) < HouseGap) return EWhy::House;
		return EWhy::None;
	}

	void Count(FHtsGuardStats& S, bool bTree, EWhy Why)
	{
		if (bTree) { ++S.Trees; if (Why == EWhy::Road) ++S.TreesOnRoad; else if (Why == EWhy::Pad) ++S.TreesOnPad; else if (Why == EWhy::House) ++S.TreesInHouse; }
		else { ++S.Rocks; if (Why == EWhy::Road) ++S.RocksOnRoad; else if (Why == EWhy::Pad) ++S.RocksOnPad; else if (Why == EWhy::House) ++S.RocksInHouse; }
	}
}

bool FHtsInstanceFile::Load(const FString& File, FString& OutError)
{
	Names.Reset(); Stride.Reset(); Data.Reset();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	Bytes.Add(0);
	FScan S;
	S.P = reinterpret_cast<const char*>(Bytes.GetData());
	S.E = S.P + Bytes.Num() - 1;
	if (!S.Eat('{')) { OutError = FString::Printf(TEXT("%s: no object"), *File); return false; }
	while (!S.Peek('}'))
	{
		FString Name;
		if (!S.Str(Name) || !S.Eat(':') || !S.Eat('[')) { OutError = FString::Printf(TEXT("%s: bad mesh entry after %d meshes"), *File, Names.Num()); return false; }
		Names.Add(Name);
		Stride.Add(0);
		Data.AddDefaulted();
		TArray<double>& D = Data.Last();
		int32& St = Stride.Last();
		while (!S.Peek(']'))
		{
			if (!S.Eat('[')) { OutError = FString::Printf(TEXT("%s: instance expected in %s"), *File, *Name); return false; }
			int32 N = 0;
			while (!S.Peek(']'))
			{
				double V = 0.0;
				if (!S.Num(V)) { OutError = FString::Printf(TEXT("%s: number expected in %s"), *File, *Name); return false; }
				D.Add(V); ++N;
				if (!S.Eat(',')) break;
			}
			if (!S.Eat(']')) { OutError = FString::Printf(TEXT("%s: ] expected in %s"), *File, *Name); return false; }
			if (St == 0) St = N;
			else if (St != N) { OutError = FString::Printf(TEXT("%s: %s has instances of %d and %d numbers"), *File, *Name, St, N); return false; }
			if (!S.Eat(',')) break;
		}
		if (!S.Eat(']')) { OutError = FString::Printf(TEXT("%s: ] expected after %s"), *File, *Name); return false; }
		if (!S.Eat(',')) break;
	}
	return true;
}

bool FHtsInstanceFile::Save(const FString& File, FString& OutError) const
{
	FString Out;
	int64 N = 0;
	for (const TArray<double>& D : Data) N += D.Num();
	Out.Reserve(static_cast<int32>(FMath::Min<int64>(N * 9 + 4096, 1 << 30)));
	Out += TEXT("{");
	for (int32 M = 0; M < Names.Num(); ++M)
	{
		if (M) Out += TEXT(",");
		Out += FString::Printf(TEXT("\"%s\":["), *Names[M]);
		const int32 St = FMath::Max(1, Stride[M]);
		for (int32 I = 0; I + St <= Data[M].Num(); I += St)
		{
			if (I) Out += TEXT(",");
			Out += TEXT("[");
			for (int32 K = 0; K < St; ++K) { if (K) Out += TEXT(","); Out += FString::Printf(TEXT("%.3f"), Data[M][I + K]); }
			Out += TEXT("]");
		}
		Out += TEXT("]");
	}
	Out += TEXT("}");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

int64 FHtsInstanceFile::Count() const
{
	int64 N = 0;
	for (int32 M = 0; M < Names.Num(); ++M) N += Stride[M] > 0 ? Data[M].Num() / Stride[M] : 0;
	return N;
}

double FHtsGuard::RockRadius(const FString& Mesh, double Scale, const FHtsGuardOptions& O)
{
	// the radii of the rock meshes at scale 1 (Tools/kumaon/build_rocks.py); a mesh that is not listed gets the radius of its kind
	static const TMap<FString, double> Known = {
		{ TEXT("RK_Cliff_01"), 3.2 }, { TEXT("RK_Cliff_02"), 5.0 }, { TEXT("RK_Cliff_03"), 3.5 }, { TEXT("RK_Large_01"), 3.5 }, { TEXT("RK_Large_02"), 4.5 }, { TEXT("RK_Large_03"), 2.0 }, { TEXT("RK_Large_04"), 3.5 },
		{ TEXT("RK_Med_01"), 0.7 }, { TEXT("RK_Med_02"), 0.7 }, { TEXT("RK_Med_03"), 0.8 }, { TEXT("RK_Med_04"), 0.7 }, { TEXT("RK_Group_01"), 0.4 }, { TEXT("RK_Group_02"), 0.3 } };
	const double S = FMath::Max(Scale, 0.2);
	if (const double* R = Known.Find(Mesh)) return *R * S;
	if (Mesh.Contains(TEXT("Cliff"))) return O.CliffRadiusM * S;
	if (Mesh.Contains(TEXT("Large")) || Mesh.Contains(TEXT("Big"))) return O.LargeRadiusM * S;
	return O.SmallRadiusM * S;
}

void FHtsGuard::SignRects(const FHtsInstanceFile& Signs, const FHtsGuardOptions& O, TArray<FHtsGuardRect>& Out)
{
	// the width of a board comes from the name of its mesh: SM_HTS_SignKit_Frame_W36_H190 is 3.6 m wide (half width W / 20), a shield SM_HTS_SignKit_Shield_NH_W24 has the half width W / 200 (Tools/kumaon/audit_placement.py sign_obbs)
	for (int32 M = 0; M < Signs.Names.Num(); ++M)
	{
		const FString& Name = Signs.Names[M];
		double Half = -1.0;
		const int32 W = Name.Find(TEXT("_W"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (W == INDEX_NONE) continue;
		if (Name.Contains(TEXT("SignKit_Frame_"))) Half = FCString::Atod(*Name.Mid(W + 2)) / 20.0;
		else if (Name.Contains(TEXT("SignKit_Shield_"))) Half = FCString::Atod(*Name.Mid(W + 2)) / 200.0;
		if (Half <= 0.0) continue;
		const int32 St = Signs.Stride[M];
		if (St < 4) continue;
		for (int32 I = 0; I + St <= Signs.Data[M].Num(); I += St)
		{
			const double* P = &Signs.Data[M][I];
			const double Ang = FMath::DegreesToRadians(P[3]);
			FHtsGuardRect R;
			R.Cx = P[0] + 0.04 * FMath::Cos(Ang); R.Cy = P[1] + 0.04 * FMath::Sin(Ang); R.AngRad = Ang; R.Hu = O.SignThickM; R.Hv = Half;
			Out.Add(R);
		}
	}
}

void FHtsGuard::GantryRects(const FHtsInstanceFile& Gantry, const FHtsGuardOptions& O, TArray<FHtsGuardRect>& Out)
{
	for (int32 M = 0; M < Gantry.Names.Num(); ++M)
	{
		if (Gantry.Names[M] != TEXT("SM_HTS_GantryLeg")) continue;
		const int32 St = Gantry.Stride[M];
		if (St < 2) continue;
		for (int32 I = 0; I + St <= Gantry.Data[M].Num(); I += St)
		{
			FHtsGuardRect R;
			R.Cx = Gantry.Data[M][I]; R.Cy = Gantry.Data[M][I + 1]; R.AngRad = 0.0; R.Hu = O.GantryLegRadiusM; R.Hv = O.GantryLegRadiusM;
			Out.Add(R);
		}
	}
}

void FHtsGuard::FilterHouses(FHtsInstanceFile& Villages, const TArray<FHtsBuildingKit>& Kits, const TArray<FHtsGuardRect>& Fixed, const FHtsGuardOptions& O, FHtsGuardStats& Stats)
{
	// a grid of the fixed obstacles: a house only looks at the ones within its own reach
	HtsBld::FCsrGrid Grid;
	double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
	for (const FHtsGuardRect& R : Fixed) { X0 = FMath::Min(X0, R.Cx); Y0 = FMath::Min(Y0, R.Cy); X1 = FMath::Max(X1, R.Cx); Y1 = FMath::Max(Y1, R.Cy); }
	if (X0 > X1) { X0 = Y0 = 0.0; X1 = Y1 = 1.0; }
	const double Origin = FMath::Min(X0, Y0) - 64.0, Extent = FMath::Max(X1, Y1) - Origin + 128.0;
	Grid.Init(Origin, Extent, 16.0);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 i = 0; i < Fixed.Num(); ++i)
		{
			const double E = FMath::Sqrt(Fixed[i].Hu * Fixed[i].Hu + Fixed[i].Hv * Fixed[i].Hv) + 14.0;       // the biggest house is about 8 m from its centre to a corner
			if (Pass == 0) Grid.Count(Fixed[i].Cx - E, Fixed[i].Cy - E, Fixed[i].Cx + E, Fixed[i].Cy + E); else Grid.Put(i, Fixed[i].Cx - E, Fixed[i].Cy - E, Fixed[i].Cx + E, Fixed[i].Cy + E);
		}
		if (Pass == 0) Grid.Prepare();
	}
	for (int32 M = 0; M < Villages.Names.Num(); ++M)
	{
		double Hx = 3.0, Hy = 3.0;
		for (const FHtsBuildingKit& K : Kits) { if (K.Mesh == Villages.Names[M]) { Hx = K.HalfX; Hy = K.HalfY; break; } }
		const int32 St = Villages.Stride[M];
		if (St < 7) continue;
		TArray<double>& D = Villages.Data[M];
		TArray<double> Keep;
		Keep.Reserve(D.Num());
		for (int32 I = 0; I + St <= D.Num(); I += St)
		{
			const double* P = &D[I];
			const HtsBld::FRect House(P[0], P[1], FMath::DegreesToRadians(P[3]), Hx * P[4], Hy * P[5]);
			bool bHit = false;
			const int32 C = Grid.CellOf(P[1]) * Grid.N + Grid.CellOf(P[0]);
			for (int32 k = Grid.Start[C]; k < Grid.Start[C + 1] && !bHit; ++k)
			{
				const FHtsGuardRect& F = Fixed[Grid.Items[k]];
				if (HtsBld::RectGap(House, HtsBld::FRect(F.Cx, F.Cy, F.AngRad, F.Hu, F.Hv)) < O.HouseSignGapM) bHit = true;
			}
			++Stats.Houses;
			if (bHit) ++Stats.HousesRemoved; else Keep.Append(P, St);
		}
		D = MoveTemp(Keep);
	}
}

void FHtsGuard::HouseRects(const FHtsInstanceFile& Villages, const TArray<FHtsBuildingKit>& Kits, TArray<FHtsGuardRect>& Out)
{
	Out.Reset();
	for (int32 M = 0; M < Villages.Names.Num(); ++M)
	{
		double Hx = 3.0, Hy = 3.0;
		for (const FHtsBuildingKit& K : Kits) { if (K.Mesh == Villages.Names[M]) { Hx = K.HalfX; Hy = K.HalfY; break; } }
		const int32 St = Villages.Stride[M];
		if (St < 7) continue;
		for (int32 I = 0; I + St <= Villages.Data[M].Num(); I += St)
		{
			const double* P = &Villages.Data[M][I];
			FHtsGuardRect R;
			R.Cx = P[0]; R.Cy = P[1]; R.AngRad = FMath::DegreesToRadians(P[3]); R.Hu = Hx * P[4]; R.Hv = Hy * P[5];
			Out.Add(R);
		}
	}
}

struct FHtsGuard::FImpl
{
	FRoadWorld W;
};

FHtsGuard::FHtsGuard() {}
FHtsGuard::~FHtsGuard() {}

void FHtsGuard::Build(const FHtsRoadNetwork& Net, const TArray<FHtsGuardRect>& Houses, const FHtsGuardOptions& InOptions)
{
	Opt = InOptions;
	Impl = MakeShared<FImpl>();
	Impl->W.Build(Net, Houses);
}

void FHtsGuard::FilterFile(FHtsInstanceFile& F, bool bTrees, FHtsGuardStats& Stats) const
{
	if (!Impl.IsValid()) return;
	for (int32 M = 0; M < F.Names.Num(); ++M)
	{
		const int32 St = F.Stride[M];
		if (St < 7) continue;
		TArray<double>& D = F.Data[M];
		TArray<double> Keep;
		Keep.Reserve(D.Num());
		for (int32 I = 0; I + St <= D.Num(); I += St)
		{
			const double* P = &D[I];
			const double Rad = bTrees ? Opt.TreeRadiusM : RockRadius(F.Names[M], P[4], Opt);
			const EWhy Why = bTrees ? Judge(Impl->W, P[0], P[1], Rad, Opt.TreeRoadGapM, Opt.TreePadGapM, Opt.TreeHouseGapM) : Judge(Impl->W, P[0], P[1], Rad, Opt.RockRoadGapM, Opt.RockRoadGapM, Opt.RockHouseGapM);
			Count(Stats, bTrees, Why);
			if (Why == EWhy::None) Keep.Append(P, St);
		}
		D = MoveTemp(Keep);
	}
}

void FHtsGuard::FilterSigns(FHtsInstanceFile& Signs, FHtsGuardStats& Stats) const
{
	if (!Impl.IsValid()) return;
	struct FBoard { double Cx, Cy, Fz, Cs, Sn, Hv; };
	TArray<FBoard> Bad;
	for (int32 M = 0; M < Signs.Names.Num(); ++M)
	{
		const FString& Name = Signs.Names[M];
		const int32 W = Name.Find(TEXT("_W"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (W == INDEX_NONE) continue;
		double Half = -1.0;
		if (Name.Contains(TEXT("SignKit_Frame_"))) Half = FCString::Atod(*Name.Mid(W + 2)) / 20.0;
		else if (Name.Contains(TEXT("SignKit_Shield_"))) Half = FCString::Atod(*Name.Mid(W + 2)) / 200.0;
		const int32 St = Signs.Stride[M];
		if (Half <= 0.0 || St < 4) continue;
		for (int32 I = 0; I + St <= Signs.Data[M].Num(); I += St)
		{
			const double* P = &Signs.Data[M][I];
			++Stats.Boards;
			const double Ang = FMath::DegreesToRadians(P[3]);
			const double Cs = FMath::Cos(Ang), Sn = FMath::Sin(Ang);
			bool bOn = false;
			for (int32 k = -2; k <= 2 && !bOn; ++k)
			{
				const double X = P[0] + 0.04 * Cs - Sn * Half * 0.5 * k, Y = P[1] + 0.04 * Sn + Cs * Half * 0.5 * k;      // along the board (its lateral axis is (-sin, cos))
				bOn = Impl->W.RoadGap(X, Y, 0.13) < 0.0 || Impl->W.PadGap(X, Y, 0.13) < 0.0;
			}
			if (bOn) Bad.Add({ P[0], P[1], P[2], Cs, Sn, Half });
		}
	}
	if (Bad.Num() == 0) return;
	Stats.BoardsRemoved += Bad.Num();
	for (int32 M = 0; M < Signs.Names.Num(); ++M)
	{
		const int32 St = Signs.Stride[M];
		if (St < 4) continue;
		TArray<double>& D = Signs.Data[M];
		TArray<double> Keep;
		Keep.Reserve(D.Num());
		for (int32 I = 0; I + St <= D.Num(); I += St)
		{
			const double* P = &D[I];
			bool bGone = false;
			for (const FBoard& B : Bad)
			{
				const double Dx = P[0] - B.Cx, Dy = P[1] - B.Cy;
				const double U = Dx * B.Cs + Dy * B.Sn, V = -Dx * B.Sn + Dy * B.Cs;
				if (FMath::Abs(U) <= 0.8 && FMath::Abs(V) <= B.Hv + 0.7 && P[2] >= B.Fz - 2.0 && P[2] <= B.Fz + 6.0) { bGone = true; break; }
			}
			if (!bGone) Keep.Append(P, St);
		}
		D = MoveTemp(Keep);
	}
}

void FHtsGuard::AuditFile(const FHtsInstanceFile& F, bool bTrees, FHtsGuardStats& Stats, TArray<FVector2d>* Examples) const
{
	if (!Impl.IsValid()) return;
	for (int32 M = 0; M < F.Names.Num(); ++M)
	{
		const int32 St = F.Stride[M];
		if (St < 7) continue;
		for (int32 I = 0; I + St <= F.Data[M].Num(); I += St)
		{
			const double* P = &F.Data[M][I];
			const double Rad = bTrees ? Opt.TreeRadiusM : RockRadius(F.Names[M], P[4], Opt);
			const EWhy Why = bTrees ? Judge(Impl->W, P[0], P[1], Rad, Opt.TreeRoadGapM, Opt.TreePadGapM, Opt.TreeHouseGapM) : Judge(Impl->W, P[0], P[1], Rad, Opt.RockRoadGapM, Opt.RockRoadGapM, Opt.RockHouseGapM);
			Count(Stats, bTrees, Why);
			if (Why != EWhy::None && Examples && Examples->Num() < 40) Examples->Add(FVector2d(P[0], P[1]));
		}
	}
}
