#include "HtsCondition.h"

namespace
{
	const double BaseLo[6] = { 0.14, 0.24, 0.34, 0.42, 0.52, 0.80 };
	const double BaseHi[6] = { 0.64, 0.74, 0.80, 0.88, 0.96, 1.00 };
	const double EventsPerKm[6] = { 0.8, 1.2, 1.8, 2.2, 2.6, 3.2 };

	double SmoothStep(double A, double B, double X)
	{
		const double T = FMath::Clamp((X - A) / FMath::Max(B - A, 1e-9), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double Bump(double S, double S0, double S1, double Edge)
	{
		return SmoothStep(S0 - Edge, S0 + Edge * 0.2, S) * (1.0 - SmoothStep(S1 - Edge * 0.2, S1 + Edge, S));
	}

	bool IsUnpavedSurface(const FString& S)
	{
		static const TCHAR* Names[] = { TEXT("unpaved"), TEXT("ground"), TEXT("gravel"), TEXT("dirt"), TEXT("sand"), TEXT("compacted"), TEXT("earth"), TEXT("mud"), TEXT("grass"), TEXT("fine_gravel"), TEXT("pebblestone"), TEXT("rock") };
		for (const TCHAR* N : Names) { if (S == N) return true; }
		return false;
	}

	double SmoothnessShift(const FString& S)
	{
		if (S == TEXT("excellent")) return -0.30;
		if (S == TEXT("good")) return -0.18;
		if (S == TEXT("intermediate")) return 0.0;
		if (S == TEXT("bad")) return 0.15;
		if (S == TEXT("very_bad")) return 0.28;
		if (S == TEXT("horrible")) return 0.40;
		if (S == TEXT("very_horrible")) return 0.50;
		if (S == TEXT("impassable")) return 0.60;
		return 0.0;
	}
}

double FHtsRandom::Normal(double Mean, double Sd)
{
	const double U1 = Uniform(), U2 = Uniform();
	return Mean + Sd * FMath::Sqrt(-2.0 * FMath::Loge(U1)) * FMath::Cos(2.0 * PI * U2);
}

double FHtsRandom::Gamma(double Shape)
{
	if (Shape < 1.0)
	{
		const double U = Uniform();
		return Gamma(Shape + 1.0) * FMath::Pow(U, 1.0 / Shape);
	}
	const double D = Shape - 1.0 / 3.0, C = 1.0 / FMath::Sqrt(9.0 * D);
	while (true)
	{
		double X, V;
		do { X = Normal(0.0, 1.0); V = 1.0 + C * X; } while (V <= 0.0);
		V = V * V * V;
		const double U = Uniform();
		if (U < 1.0 - 0.0331 * X * X * X * X) return D * V;
		if (FMath::Loge(U) < 0.5 * X * X + D * (1.0 - V + FMath::Loge(V))) return D * V;
	}
}

double FHtsRandom::Beta(double A, double B)
{
	const double X = Gamma(A), Y = Gamma(B);
	return X / FMath::Max(X + Y, 1e-12);
}

int32 FHtsRandom::Poisson(double Lambda)
{
	if (Lambda <= 0.0) return 0;
	if (Lambda > 30.0) return FMath::Max(0, FMath::RoundToInt(Normal(Lambda, FMath::Sqrt(Lambda))));
	const double L = FMath::Exp(-Lambda);
	int32 K = 0;
	double P = 1.0;
	do { ++K; P *= Uniform(); } while (P > L);
	return K - 1;
}

FHtsCondition::FHtsCondition(double InLength, int32 InCls, double InHw, uint64 Seed, const FString& Surface, const FString& Smoothness, double InGridStation, double InGridColumn, double InMinStep)
	: Rng(Seed), Cls(FMath::Clamp(InCls, 0, 5)), Hw(InHw), Length(InLength), GridStation(InGridStation), GridColumn(InGridColumn), MinStepM(InMinStep)
{
	bUnpaved = (IsUnpavedSurface(Surface) && Cls >= 2) || Cls == 5;
	double Lo = BaseLo[Cls], Hi = BaseHi[Cls];
	if (bUnpaved) { Lo = FMath::Max(Lo, 0.80); Hi = 1.0; }
	const double Shift = SmoothnessShift(Smoothness);
	Lo = FMath::Clamp(Lo + Shift, 0.0, 0.95);
	Hi = FMath::Clamp(Hi + Shift, 0.05, 1.0);
	Knots.Add(0.0);
	while (Knots.Last() < Length) Knots.Add(Knots.Last() + Rng.Uniform(60.0, 380.0));
	for (int32 i = 0; i < Knots.Num(); ++i) Vals.Add(Lo + (Hi - Lo) * Rng.Beta(0.9, 1.1));
	RoadOff = Rng.Normal(0.0, 0.05);
	const int32 NEvents = Rng.Poisson(EventsPerKm[Cls] * Length / 1000.0);
	for (int32 i = 0; i < NEvents; ++i)
	{
		FEvent E;
		const double K = Rng.Uniform();
		E.Kind = K < 0.45 ? 0 : (K < 0.75 ? 1 : 2);
		E.S0 = Rng.Uniform(0.0, Length);
		const double Ln = Rng.Uniform(6.0, 38.0);
		E.S1 = FMath::Min(Length, E.S0 + Ln);
		E.Side = Rng.Uniform() < 0.5 ? -1 : 1;
		E.Depth = Rng.Uniform(0.10, 0.40);
		Events.Add(E);
	}
}

double FHtsCondition::At(double S) const
{
	// piecewise linear through the knots
	double C;
	if (S <= Knots[0]) C = Vals[0];
	else if (S >= Knots.Last()) C = Vals.Last();
	else
	{
		int32 I = 0;
		while (I + 1 < Knots.Num() && Knots[I + 1] < S) ++I;
		const double T = (S - Knots[I]) / FMath::Max(Knots[I + 1] - Knots[I], 1e-9);
		C = Vals[I] + (Vals[I + 1] - Vals[I]) * T;
	}
	C += RoadOff;
	for (const FEvent& E : Events) C = FMath::Max(C, 0.88 * Bump(S, E.S0, E.S1, 10.0));
	return FMath::Clamp(C, 0.0, 1.0);
}

double FHtsCondition::StationStep(double S) const
{
	return 2.5 - (2.5 - MinStepM) * SmoothStep(0.25, 0.60, At(S));
}

void FHtsCondition::MakePotholes()
{
	const double Ds = 0.5;
	const double RMin = FMath::Max(0.3, 0.55 * FMath::Max(GridStation, GridColumn));
	for (double S = 0.0; S < Length; S += Ds)
	{
		const double C = At(S);
		const int32 Count = Rng.Poisson(0.11 * FMath::Pow(C, 2.2) * Ds);
		for (int32 n = 0; n < Count; ++n)
		{
			const int32 M = 1 + ((Rng.Uniform() < 0.35) ? Rng.Range(1, 4) : 0);
			const double Lat0 = Rng.Uniform(-Hw + 0.25, Hw - 0.25);
			for (int32 K = 0; K < M; ++K)
			{
				const double R = FMath::Clamp(FMath::Exp(Rng.Normal(FMath::Loge(0.55), 0.3)), RMin, FMath::Max(1.1, RMin));
				const double Cc = At(S);
				const double Sj = S + (K > 0 ? Rng.Normal(0.0, 1.2) : 0.0);
				const double Lj = FMath::Clamp(Lat0 + (K > 0 ? Rng.Normal(0.0, 0.8) : 0.0), -Hw + 0.2, Hw - 0.2);
				Potholes.Add(FVector4d(Sj, Lj, R, Rng.Uniform(0.04, 0.12) * (0.6 + 0.8 * Cc)));
			}
		}
	}
	bPotholesMade = true;
}

void FHtsCondition::Displace(const TArray<double>& S, const TArray<double>& Lat, double Half, double InHw, TArray<double>& Dz)
{
	const int32 N = S.Num(), M = Lat.Num();
	Dz.Init(0.0, N * M);
	TArray<double> Cs;
	Cs.SetNum(N);
	for (int32 i = 0; i < N; ++i) Cs[i] = At(S[i]);
	const double Ph = Rng.Uniform(0.0, 6.28);
	const bool bRutty = bUnpaved || Cls >= 3;
	for (int32 i = 0; i < N; ++i)
	{
		const double C = Cs[i];
		const double Rut = SmoothStep(0.55, 0.88, C) * (bRutty ? 1.0 : 0.5);
		const double StoneAmp = 0.03 * C * C * SmoothStep(0.35, 0.7, C);
		for (int32 j = 0; j < M; ++j)
		{
			const double L = Lat[j];
			const bool bInside = FMath::Abs(L) <= InHw + 1e-6;
			double V = FMath::Pow(C, 1.5) * 0.035 * FMath::Sin(S[i] / 9.0 + Ph + L * 0.35) * (1.0 - 0.5 * FMath::Abs(L) / Half);
			if (bInside)
			{
				const double Q = (FMath::Abs(L) - 0.42 * InHw) / (0.2 * InHw + 0.05);
				V -= 0.05 * Rut * FMath::Exp(-Q * Q);
				V += StoneAmp * Rng.Normal(0.0, 1.0);
			}
			Dz[i * M + j] = V;
		}
	}
	if (!bPotholesMade) MakePotholes();
	for (const FVector4d& P : Potholes)
	{
		const double Ps = P.X, Pl = P.Y, Pr = P.Z, Pd = P.W;
		for (int32 i = 0; i < N; ++i)
		{
			if (S[i] < Ps - Pr || S[i] > Ps + Pr) continue;
			for (int32 j = 0; j < M; ++j)
			{
				if (FMath::Abs(Lat[j] - Pl) >= Pr) continue;
				const double Rho = FMath::Sqrt((S[i] - Ps) * (S[i] - Ps) + (Lat[j] - Pl) * (Lat[j] - Pl)) / Pr;
				const double T = FMath::Clamp(1.0 - Rho * Rho, 0.0, 1.0);
				Dz[i * M + j] -= Pd * T * T;
			}
		}
	}
	for (const FEvent& E : Events)
	{
		for (int32 i = 0; i < N; ++i)
		{
			const double W = Bump(S[i], E.S0, E.S1, 3.0);
			if (W < 1e-4) continue;
			for (int32 j = 0; j < M; ++j)
			{
				const double L = Lat[j];
				if (E.Kind == 0)
				{
					Dz[i * M + j] -= E.Depth * 1.2 * W * SmoothStep(0.55 * InHw, Half, E.Side * L);
				}
				else if (E.Kind == 1)
				{
					const double Q = FMath::Abs(L) / Half;
					Dz[i * M + j] -= E.Depth * 0.55 * W * (1.0 - 0.45 * Q * Q);
				}
				else
				{
					const double Edge = SmoothStep(0.55 * InHw, 1.1 * InHw, -E.Side * L) * (1.0 - SmoothStep(1.2 * InHw, Half + 0.1, -E.Side * L));
					Dz[i * M + j] += E.Depth * 0.9 * W * Edge * (0.6 + 0.4 * FMath::Sin(S[i] * 2.1 + L * 3.7));
				}
			}
		}
	}
}

FColor FHtsCondition::VertexData(double S, double Lat, double Half) const
{
	const double C = At(S);
	const double L = FMath::Abs(Lat);
	double Wear = FMath::Clamp(0.12 + 0.85 * C + 0.10 * FMath::Sin(S / 7.0 + 1.3 * L), 0.0, 1.0);
	const double Edge = FMath::Clamp(FMath::Pow(L / Half, 1.6), 0.0, 1.0) * (0.3 + 0.7 * C);
	double Dirt = SmoothStep(0.70, 0.95, C);
	if (bUnpaved) { Dirt = 1.0; Wear = FMath::Max(Wear, 0.85); }
	return FColor(static_cast<uint8>(FMath::Clamp(Wear, 0.0, 1.0) * 255.0), static_cast<uint8>(FMath::Clamp(Edge, 0.0, 1.0) * 255.0), static_cast<uint8>(FMath::Clamp(Dirt, 0.0, 1.0) * 255.0), 255);
}
