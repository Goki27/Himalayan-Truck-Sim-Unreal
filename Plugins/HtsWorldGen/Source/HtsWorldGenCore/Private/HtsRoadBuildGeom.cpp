#include "HtsRoadBuildMath.h"

#include "Misc/FileHelper.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace HtsRoadBuildImplMath
{
	double Pairwise(const double* A, int32 N)
	{
		if (N < 8)
		{
			double Res = 0.0;
			for (int32 i = 0; i < N; ++i) Res += A[i];
			return Res;
		}
		if (N <= 128)
		{
			double R[8];
			for (int32 j = 0; j < 8; ++j) R[j] = A[j];
			int32 i = 8;
			for (; i < N - (N % 8); i += 8)
			{
				for (int32 j = 0; j < 8; ++j) R[j] += A[i + j];
			}
			double Res = ((R[0] + R[1]) + (R[2] + R[3])) + ((R[4] + R[5]) + (R[6] + R[7]));
			for (; i < N; ++i) Res += A[i];
			return Res;
		}
		int32 N2 = N / 2;
		N2 -= N2 % 8;
		return Pairwise(A, N2) + Pairwise(A + N2, N - N2);
	}
}

double HtsRoadBuildMath::NpSum(const double* A, int32 N)
{
	return HtsRoadBuildImplMath::Pairwise(A, N);
}

double HtsRoadBuildMath::NpInterp(double X, const double* Xp, const double* Fp, int32 N)
{
	if (X > Xp[N - 1]) return Fp[N - 1];
	if (X < Xp[0]) return Fp[0];
	// the last index j with Xp[j] <= X (numpy's bisection returns the same one, whatever its first guess)
	int32 Lo = 0, Hi = N;
	while (Lo < Hi)
	{
		const int32 Mid = Lo + ((Hi - Lo) >> 1);
		if (X >= Xp[Mid]) Lo = Mid + 1; else Hi = Mid;
	}
	const int32 J = Lo - 1;
	if (J == N - 1) return Fp[J];
	if (Xp[J] == X) return Fp[J];
	const double Slope = (Fp[J + 1] - Fp[J]) / (Xp[J + 1] - Xp[J]);
	double Res = Slope * (X - Xp[J]) + Fp[J];
	if (std::isnan(Res))
	{
		Res = Slope * (X - Xp[J + 1]) + Fp[J + 1];
		if (std::isnan(Res) && Fp[J] == Fp[J + 1]) Res = Fp[J];
	}
	return Res;
}

void HtsRoadBuildMath::NpLinspace(double Stop, int32 N, TArray<double>& Out)
{
	Out.SetNumUninitialized(N);
	if (N <= 0) return;
	if (N == 1) { Out[0] = 0.0; return; }
	const double Div = N - 1;
	const double Step = Stop / Div;
	if (Step == 0.0)
	{
		for (int32 i = 0; i < N; ++i) Out[i] = (static_cast<double>(i) / Div) * Stop;
	}
	else
	{
		for (int32 i = 0; i < N; ++i) Out[i] = static_cast<double>(i) * Step;
	}
	Out[N - 1] = Stop;
}

double HtsRoadBuildMath::PyFloorDiv(double X, double W)
{
	double Mod = std::fmod(X, W);
	double Div = (X - Mod) / W;
	if (Mod != 0.0)
	{
		if ((W < 0.0) != (Mod < 0.0)) { Mod += W; Div -= 1.0; }
	}
	double FloorDiv;
	if (Div != 0.0)
	{
		FloorDiv = std::floor(Div);
		if (Div - FloorDiv > 0.5) FloorDiv += 1.0;
	}
	else FloorDiv = std::copysign(0.0, X / W);
	return FloorDiv;
}

void HtsRoadBuildMath::NpArange(double Stop, double Step, TArray<double>& Out)
{
	const double Len = std::ceil(Stop / Step);
	const int32 N = Len > 0.0 ? static_cast<int32>(Len) : 0;
	Out.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i) Out[i] = static_cast<double>(i) * Step;
}

void HtsRoadBuildMath::NpLinspaceRange(double Start, double Stop, int32 N, TArray<double>& Out)
{
	Out.SetNumUninitialized(N);
	if (N <= 0) return;
	if (N == 1) { Out[0] = Start; return; }
	const double Div = N - 1;
	const double Delta = Stop - Start;
	const double Step = Delta / Div;
	if (Step == 0.0) { for (int32 i = 0; i < N; ++i) Out[i] = (static_cast<double>(i) / Div) * Delta + Start; }
	else { for (int32 i = 0; i < N; ++i) Out[i] = static_cast<double>(i) * Step + Start; }
	Out[N - 1] = Stop;
}

int64 HtsRoadBuildMath::RoundPyScaled(double V, int32 Digits)
{
	double Pow = 1.0;
	for (int32 i = 0; i < Digits; ++i) Pow *= 10.0;
	const double S = V * Pow;
	const double R = std::nearbyint(S);
	// the product is rounded: near a tie the exact decision needs the exact decimal expansion of the binary value
	if (std::fabs(std::fabs(S - std::floor(S)) - 0.5) > 1.0e-6) return static_cast<int64>(R);
	char Buf[64];
	std::snprintf(Buf, sizeof(Buf), "%.*f", Digits, V);
	const double D = std::strtod(Buf, nullptr);
	return static_cast<int64>(std::llround(D * Pow));
}

double HtsRoadBuildMath::RoundPy(double V, int32 Digits)
{
	double Pow = 1.0;
	for (int32 i = 0; i < Digits; ++i) Pow *= 10.0;
	const int64 Scaled = RoundPyScaled(V, Digits);
	if (Scaled == 0 && std::signbit(V)) return -0.0;
	return static_cast<double>(Scaled) / Pow;
}

void HtsRoadBuildMath::PadReflectOdd(const double* In, int32 N, int32 K, TArray<double>& Out)
{
	const int32 Total = N + 2 * K;
	Out.SetNumUninitialized(Total);
	for (int32 i = 0; i < N; ++i) Out[K + i] = In[i];
	if (K <= 0) return;
	if (N == 1)
	{
		for (int32 i = 0; i < K; ++i) { Out[i] = In[0]; Out[K + N + i] = In[0]; }
		return;
	}
	int32 Left = K, Right = K;
	while (Left > 0 || Right > 0)
	{
		int32 OldLength = Total - Right - Left;
		OldLength = ((OldLength - 1) / (N - 1)) * (N - 1) + 1;
		OldLength -= 1;
		if (Left > 0)
		{
			const int32 Chunk = FMath::Min(OldLength, Left);
			const int32 Start = Left + Chunk;
			const double Edge = Out[Left];
			for (int32 m = 0; m < Chunk; ++m) Out[Left - Chunk + m] = 2.0 * Edge - Out[Start - m];
			Left -= Chunk;
		}
		if (Right > 0)
		{
			const int32 Chunk = FMath::Min(OldLength, Right);
			const double Edge = Out[Total - Right - 1];
			for (int32 m = 0; m < Chunk; ++m) Out[Total - Right + m] = 2.0 * Edge - Out[Total - Right - 2 - m];
			Right -= Chunk;
		}
	}
}

void HtsRoadBuildMath::DouglasPeucker(const TArray<FVector2d>& P, double Tol, TArray<FVector2d>& Out)
{
	const int32 N = P.Num();
	if (N < 3) { Out = P; return; }
	TBitArray<> Keep(false, N);
	Keep[0] = true; Keep[N - 1] = true;
	TArray<TPair<int32, int32>> Stack;
	Stack.Emplace(0, N - 1);
	while (Stack.Num() > 0)
	{
		const TPair<int32, int32> Range = Stack.Pop(EAllowShrinking::No);
		const int32 A = Range.Key, B = Range.Value;
		if (B <= A + 1) continue;
		const double Abx = P[B].X - P[A].X, Aby = P[B].Y - P[A].Y;
		const double L = std::hypot(Abx, Aby);
		int32 Best = -1;
		double BestD = -1.0;
		for (int32 i = A + 1; i < B; ++i)
		{
			const double Sx = P[i].X - P[A].X, Sy = P[i].Y - P[A].Y;
			const double D = L > 1.0e-9 ? std::fabs(Sx * Aby - Sy * Abx) / L : std::hypot(Sx, Sy);
			if (D > BestD) { BestD = D; Best = i; }          // the first largest, as argmax
		}
		if (BestD > Tol)
		{
			Keep[Best] = true;
			Stack.Emplace(A, Best);
			Stack.Emplace(Best, B);
		}
	}
	Out.Reset();
	for (int32 i = 0; i < N; ++i) { if (Keep[i]) Out.Add(P[i]); }
}

void HtsRoadBuildMath::Chaikin(TArray<FVector2d>& P, int32 Rounds)
{
	TArray<FVector2d> Q;
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		if (P.Num() < 3) break;
		Q.Reset();
		Q.Reserve(P.Num() * 2);
		Q.Add(P[0]);
		for (int32 i = 0; i + 1 < P.Num(); ++i)
		{
			const FVector2d& A = P[i];
			const FVector2d& B = P[i + 1];
			Q.Add(FVector2d(0.75 * A.X + 0.25 * B.X, 0.75 * A.Y + 0.25 * B.Y));
			Q.Add(FVector2d(0.25 * A.X + 0.75 * B.X, 0.25 * A.Y + 0.75 * B.Y));
		}
		Q.Add(P.Last());
		P = Q;
	}
}

void HtsRoadBuildMath::Resample(const TArray<FVector2d>& P, double Step, TArray<FVector2d>& Out, TArray<double>& OutT)
{
	const int32 N = P.Num();
	TArray<double> S, Px, Py;
	S.SetNumUninitialized(N); Px.SetNumUninitialized(N); Py.SetNumUninitialized(N);
	double Acc = 0.0;
	S[0] = 0.0;
	for (int32 i = 0; i < N; ++i)
	{
		Px[i] = P[i].X; Py[i] = P[i].Y;
		if (i > 0) { Acc += std::hypot(P[i].X - P[i - 1].X, P[i].Y - P[i - 1].Y); S[i] = Acc; }
	}
	const double Length = S[N - 1];
	const int32 Count = FMath::Max(2, static_cast<int32>(Length / Step) + 1);
	NpLinspace(Length, Count, OutT);
	Out.SetNumUninitialized(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		Out[i] = FVector2d(NpInterp(OutT[i], S.GetData(), Px.GetData(), N), NpInterp(OutT[i], S.GetData(), Py.GetData(), N));
	}
}

void HtsRoadBuildMath::SmoothLine(const TArray<FVector2d>& P, double Sigma, double Step, TArray<FVector2d>& Out)
{
	TArray<FVector2d> Q;
	TArray<double> T;
	Resample(P, Step, Q, T);
	if (Q.Num() < 5) { Out = Q; return; }
	const int32 K = static_cast<int32>(3.0 * Sigma / Step);
	const int32 Taps = 2 * K + 1;
	TArray<double> W;
	W.SetNumUninitialized(Taps);
	for (int32 i = 0; i < Taps; ++i)
	{
		const double U = (static_cast<double>(i - K) * Step) / Sigma;
		W[i] = std::exp(-0.5 * (U * U));
	}
	const double Sum = NpSum(W.GetData(), Taps);
	for (int32 i = 0; i < Taps; ++i) W[i] /= Sum;
	const int32 N = Q.Num();
	TArray<double> Col, Pad;
	Col.SetNumUninitialized(N);
	Out.SetNumUninitialized(N);
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		for (int32 i = 0; i < N; ++i) Col[i] = Axis == 0 ? Q[i].X : Q[i].Y;
		PadReflectOdd(Col.GetData(), N, K, Pad);
		for (int32 m = 0; m < N; ++m)
		{
			double Acc = 0.0;
			for (int32 i = 0; i < Taps; ++i) Acc += Pad[m + i] * W[Taps - 1 - i];
			if (Axis == 0) Out[m].X = Acc; else Out[m].Y = Acc;
		}
	}
	Out[0] = Q[0];
	Out[N - 1] = Q[N - 1];
}

void HtsRoadBuildMath::FitProfile(const TArray<double>& Zt, double Step, double GMax, double Za, double Zb, TArray<double>& Out)
{
	const int32 N = Zt.Num();
	Out = Zt;
	const int32 K = FMath::Max(1, static_cast<int32>(30.0 / Step));
	if (N > 2 * K + 1)
	{
		const int32 Taps = 2 * K + 1;
		const double Wt = 1.0 / static_cast<double>(Taps);
		TArray<double> Pad;
		Pad.SetNumUninitialized(N + 2 * K);
		for (int32 i = 0; i < K; ++i) { Pad[i] = Zt[0]; Pad[K + N + i] = Zt[N - 1]; }
		for (int32 i = 0; i < N; ++i) Pad[K + i] = Zt[i];
		for (int32 m = 0; m < N; ++m)
		{
			double Acc = 0.0;
			for (int32 i = 0; i < Taps; ++i) Acc += Pad[m + i] * Wt;
			Out[m] = Acc;
		}
	}
	Out[0] = Za;
	Out[N - 1] = Zb;
	const double Dz = GMax * Step;
	for (int32 Iter = 0; Iter < 3; ++Iter)
	{
		for (int32 i = 1; i < N - 1; ++i) Out[i] = FMath::Min(FMath::Max(Out[i], Out[i - 1] - Dz), Out[i - 1] + Dz);
		for (int32 i = N - 2; i > 0; --i) Out[i] = FMath::Min(FMath::Max(Out[i], Out[i + 1] - Dz), Out[i + 1] + Dz);
	}
}

bool HtsRoadBuildMath::FTerrain::LoadNpy(const FString& File, int32 ExpectedSize, double InCorner, double InQuad, FString& OutError)
{
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	if (Bytes.Num() < 128 || Bytes[0] != 0x93 || FMemory::Memcmp(Bytes.GetData() + 1, "NUMPY", 5) != 0) { OutError = FString::Printf(TEXT("%s is not a .npy file"), *File); return false; }
	const int32 Major = Bytes[6];
	int32 HeaderLen = 0, DataStart = 0;
	if (Major == 1) { HeaderLen = Bytes[8] | (Bytes[9] << 8); DataStart = 10 + HeaderLen; }
	else { HeaderLen = Bytes[8] | (Bytes[9] << 8) | (Bytes[10] << 16) | (Bytes[11] << 24); DataStart = 12 + HeaderLen; }
	if (DataStart > Bytes.Num()) { OutError = FString::Printf(TEXT("%s: the header is cut off"), *File); return false; }
	const FString Header = FString(DataStart - (Major == 1 ? 10 : 12), reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + (Major == 1 ? 10 : 12)));
	if (!Header.Contains(TEXT("'<f4'")) || Header.Contains(TEXT("'fortran_order': True")))
	{
		OutError = FString::Printf(TEXT("%s: needs little endian float32 in C order, the header says %s"), *File, *Header);
		return false;
	}
	const FString Shape = FString::Printf(TEXT("(%d, %d)"), ExpectedSize, ExpectedSize);
	if (!Header.Contains(Shape)) { OutError = FString::Printf(TEXT("%s: the shape is not %s: %s"), *File, *Shape, *Header); return false; }
	const int64 Expected = static_cast<int64>(ExpectedSize) * ExpectedSize * 4;
	if (Bytes.Num() - DataStart != Expected) { OutError = FString::Printf(TEXT("%s has %d data bytes, expected %lld"), *File, Bytes.Num() - DataStart, Expected); return false; }
	if (DataStart % 4 != 0)
	{
		// not aligned for float reads: copy
		Own.SetNumUninitialized(static_cast<int64>(ExpectedSize) * ExpectedSize);
		FMemory::Memcpy(Own.GetData(), Bytes.GetData() + DataStart, Expected);
		Z = Own.GetData();
		Bytes.Empty();
	}
	else Z = reinterpret_cast<const float*>(Bytes.GetData() + DataStart);
	N = ExpectedSize; Corner = InCorner; Quad = InQuad;
	return true;
}

void HtsRoadBuildMath::FTerrain::SetData(TArray<float>&& Data, int32 InSize, double InCorner, double InQuad)
{
	Own = MoveTemp(Data);
	Z = Own.GetData();
	N = InSize; Corner = InCorner; Quad = InQuad;
}

double HtsRoadBuildMath::FTerrain::Sample(double X, double Y) const
{
	double Fi = (X - Corner) / Quad, Fj = (Y - Corner) / Quad;
	const double Hi = N - 1.001;
	Fi = Fi < 0.0 ? 0.0 : (Fi > Hi ? Hi : Fi);
	Fj = Fj < 0.0 ? 0.0 : (Fj > Hi ? Hi : Fj);
	const int32 I = static_cast<int32>(Fi), J = static_cast<int32>(Fj);
	const double A = Fi - I, B = Fj - J;
	const float* R0 = Z + static_cast<int64>(J) * N;
	const float* R1 = R0 + N;
	return (static_cast<double>(R0[I]) * (1.0 - A) + static_cast<double>(R0[I + 1]) * A) * (1.0 - B) + (static_cast<double>(R1[I]) * (1.0 - A) + static_cast<double>(R1[I + 1]) * A) * B;
}

double HtsRoadBuildMath::JunctionHeight(const FTerrain& Terrain, double Gx, double Gy)
{
	static const double Ox[9] = { 0, 10, -10, 0, 0, 7, -7, 7, -7 };
	static const double Oy[9] = { 0, 0, 0, 10, -10, 7, 7, -7, -7 };
	double V[9];
	for (int32 i = 0; i < 9; ++i) V[i] = Terrain.Sample(Gx + Ox[i], Gy + Oy[i]);
	return NpSum(V, 9) / 9.0;
}
