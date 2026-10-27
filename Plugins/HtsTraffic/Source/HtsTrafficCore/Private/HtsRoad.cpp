#include "HtsRoad.h"

namespace Hts
{
	namespace
	{
		/** Makes an optional per-sample array exactly N entries long; returns true when something had to be repaired. */
		bool FitArray(std::vector<double>& A, size_t N, double Default, double Lo, double Hi)
		{
			bool bRepaired = false;
			if (A.empty())
			{
				A.assign(N, Default);
				return false;
			}
			if (A.size() != N)
			{
				A.resize(N, A.back());
				bRepaired = true;
			}
			for (double& V : A)
			{
				if (!IsFinite(V))
				{
					V = Default;
					bRepaired = true;
				}
				else if (V < Lo)
				{
					V = Lo;
				}
				else if (V > Hi)
				{
					V = Hi;
				}
			}
			return bRepaired;
		}

		bool FitFlags(std::vector<uint8_t>& A, size_t N)
		{
			if (A.empty())
			{
				A.assign(N, 0);
				return false;
			}
			if (A.size() != N)
			{
				A.resize(N, A.back());
				return true;
			}
			return false;
		}
	}

	Road::Road(RoadSamples InSamples)
	{
		if (IsFinite(InSamples.Spacing) && InSamples.Spacing > 0.0)
		{
			Step = InSamples.Spacing;
		}
		else
		{
			Step = 2.0;
			bWasRepaired = true;
		}
		Pts = std::move(InSamples.Points);
		for (size_t I = 0; I < Pts.size(); ++I)
		{
			if (!IsFinite(Pts[I].X) || !IsFinite(Pts[I].Y) || !IsFinite(Pts[I].Z))
			{
				Pts[I] = I > 0 ? Pts[I - 1] : Vec3();
				bWasRepaired = true;
			}
		}
		if (Pts.size() < 2)
		{
			bWasRepaired = true;
			while (Pts.size() < 2) Pts.push_back(Pts.empty() ? Vec3() : Pts.back() + Vec3(Step, 0.0, 0.0));
		}
		const size_t N = Pts.size();
		Hw = std::move(InSamples.LaneHalfWidth);
		BayL = std::move(InSamples.BayLeft);
		BayR = std::move(InSamples.BayRight);
		VergeL = std::move(InSamples.VergeLeft);
		VergeR = std::move(InSamples.VergeRight);
		DropL = std::move(InSamples.DropLeft);
		DropR = std::move(InSamples.DropRight);
		Fl = std::move(InSamples.Flags);
		SightF = std::move(InSamples.SightFwd);
		SightB = std::move(InSamples.SightBack);
		bool bFix = false;
		bFix |= FitArray(Hw, N, 3.0, 0.0, 50.0);
		bFix |= FitArray(BayL, N, 0.0, 0.0, 50.0);
		bFix |= FitArray(BayR, N, 0.0, 0.0, 50.0);
		bFix |= FitArray(VergeL, N, 0.0, 0.0, 100.0);
		bFix |= FitArray(VergeR, N, 0.0, 0.0, 100.0);
		bFix |= FitFlags(DropL, N);
		bFix |= FitFlags(DropR, N);
		bFix |= FitFlags(Fl, N);
		const bool bHaveSightF = !SightF.empty(), bHaveSightB = !SightB.empty();
		bFix |= FitArray(SightF, N, MaxSight, 0.0, 20000.0);
		bFix |= FitArray(SightB, N, MaxSight, 0.0, 20000.0);
		if (bFix) bWasRepaired = true;

		EndS = Length();

		CurvAt.assign(N, 0.0);
		const int Last = static_cast<int>(N) - 1;
		for (int I = 0; I <= Last; ++I)
		{
			const int A = I - 3 > 0 ? I - 3 : 0;
			const int B = I + 3 < Last ? I + 3 : Last;
			const Vec2 Ta = TangentAtIndex(A), Tb = TangentAtIndex(B);
			const double Angle = AngleDelta(HeadingOf(Tb), HeadingOf(Ta));
			CurvAt[static_cast<size_t>(I)] = Angle / Max(Step, static_cast<double>(B - A) * Step);
		}
		if (InSamples.bDeriveHairpins) DeriveHairpinFlags();
		// sight: the file's values when given, else the geometric rule
		if (!bHaveSightF)
			for (int I = 0; I <= Last; ++I) SightF[static_cast<size_t>(I)] = ComputeSight(I, +1);
		if (!bHaveSightB)
			for (int I = 0; I <= Last; ++I) SightB[static_cast<size_t>(I)] = ComputeSight(I, -1);
	}

	void Road::DeriveHairpinFlags()
	{
		// A hairpin is a run of samples bending the same way with a radius of 20 m or less that is at least 10 m long: tight enough that a long
		// vehicle inside it sweeps the road (an 11 m bus at 11 m radius needs 2.2 m more than its width, two cannot pass) and long enough to be
		// inside of. The angle does not matter: the real map's switchbacks at 1:19 (NH109 road 1004) turn 74 degrees at 11-20 m and the rest at
		// 23-45 m, and the old rule (70 degrees at 20 m or less) flagged none of them (2026-10-27, D67). The generator's own 12-16 m arcs of about
		// 180 degrees still qualify; a joint's kink of a few metres does not. The run and one sample each side are marked.
		constexpr double MinCurvature = 1.0 / 20.0;
		constexpr double MinRunLength = 10.0;
		const int N = Count();
		int I = 0;
		while (I < N)
		{
			if (std::fabs(CurvAt[static_cast<size_t>(I)]) < MinCurvature)
			{
				++I;
				continue;
			}
			const bool bRight = CurvAt[static_cast<size_t>(I)] > 0.0;
			int J = I;
			while (J < N && std::fabs(CurvAt[static_cast<size_t>(J)]) >= MinCurvature && (CurvAt[static_cast<size_t>(J)] > 0.0) == bRight) ++J;
			if ((J - I) * Step >= MinRunLength)
				for (int K = I - 1 > 0 ? I - 1 : 0; K <= (J < N - 1 ? J : N - 1); ++K) Fl[static_cast<size_t>(K)] |= RoadFlag::Hairpin;
			I = J;
		}
	}

	Vec2 Road::TangentAtIndex(int I) const
	{
		const int A = I - 1 > 0 ? I - 1 : 0;
		const int B = I + 1 < Count() - 1 ? I + 1 : Count() - 1;
		const Vec2 D = Pts[static_cast<size_t>(B)].XY() - Pts[static_cast<size_t>(A)].XY();
		return D.LengthSq() > 1e-6 ? D.Normalized() : Vec2(1.0, 0.0);
	}

	Vec3 Road::Point(double S) const
	{
		const double F = Clamp(S / Step, 0.0, static_cast<double>(Count()) - 1.001);
		const int I = static_cast<int>(F);
		const double T = F - static_cast<double>(I);
		const Vec3& A = Pts[static_cast<size_t>(I)];
		const Vec3& B = Pts[static_cast<size_t>(I + 1)];
		return Vec3(Lerp(A.X, B.X, T), Lerp(A.Y, B.Y, T), Lerp(A.Z, B.Z, T));
	}

	Vec2 Road::Tangent(double S) const
	{
		const double F = Clamp(S / Step, 0.0, static_cast<double>(Count()) - 1.001);
		const int I = static_cast<int>(F);
		const double T = F - static_cast<double>(I);
		const Vec2 T0 = TangentAtIndex(I);
		const Vec2 T1 = TangentAtIndex(I + 1 < Count() - 1 ? I + 1 : Count() - 1);
		const double H0 = HeadingOf(T0);
		const double H1 = H0 + AngleDelta(HeadingOf(T1), H0);
		return DirOfHeading(Lerp(H0, H1, T));
	}

	double Road::Curv(double S) const
	{
		const double F = Clamp(S / Step, 0.0, static_cast<double>(Count()) - 1.001);
		const int I = static_cast<int>(F);
		const int J = I + 1 < Count() - 1 ? I + 1 : Count() - 1;
		return Lerp(CurvAt[static_cast<size_t>(I)], CurvAt[static_cast<size_t>(J)], F - static_cast<double>(I));
	}

	Vec3 Road::Pos(double S, double D) const
	{
		const Vec3 P = Point(S);
		const Vec2 R = RightOf(S);
		const bool bInBay = (BayLeftAt(S) > 0.05 && D < -HalfWidth(S)) || (BayRightAt(S) > 0.05 && D > HalfWidth(S));
		return Vec3(P.X + R.X * D, P.Y + R.Y * D, P.Z + (bInBay ? 0.02 : 0.0));
	}

	Vec2 Road::PosExtended(double S, double D) const
	{
		const double L = Length();
		if (S >= 0.0 && S <= L) return Pos(S, D).XY();
		const double At = S < 0.0 ? 0.0 : L;
		return Pos(At, D).XY() + Tangent(At) * (S - At);
	}

	double Road::LaneLength(double S0, double S1, double D) const
	{
		const double Lo = Min(S0, S1), Hi = Max(S0, S1);
		double Len = 0.0;
		for (double X = Lo; X < Hi; X += 2.0)
		{
			const double St = Min(2.0, Hi - X);
			Len += St * LaneScale(X + St * 0.5, D);
		}
		return Len;
	}

	double Road::Grade(double S, int Dir) const
	{
		const double A = Point(S - 4.0).Z, B = Point(S + 4.0).Z;
		return (B - A) / 8.0 * static_cast<double>(Dir);
	}

	int Road::NearestIndex(const Vec2& P) const
	{
		int Best = 0;
		double BestD = Unlimited;
		const int N = Count();
		for (int I = 0; I < N; I += 8)
		{
			const double D = (Pts[static_cast<size_t>(I)].XY() - P).LengthSq();
			if (D < BestD)
			{
				BestD = D;
				Best = I;
			}
		}
		const int Lo = Best - 8 > 0 ? Best - 8 : 0;
		const int Hi = Best + 8 < N - 1 ? Best + 8 : N - 1;
		for (int I = Lo; I <= Hi; ++I)
		{
			const double D = (Pts[static_cast<size_t>(I)].XY() - P).LengthSq();
			if (D < BestD)
			{
				BestD = D;
				Best = I;
			}
		}
		return Best;
	}

	void Road::Project(const Vec2& P, double& OutS, double& OutD) const
	{
		const int I = NearestIndex(P);
		const Vec2 C = Pts[static_cast<size_t>(I)].XY();
		const Vec2 T = TangentAtIndex(I);
		const Vec2 Rel = P - C;
		OutS = Clamp(static_cast<double>(I) * Step + Rel.Dot(T), 0.0, Length());
		OutD = Rel.Dot(T.Right());
	}

	double Road::ComputeSight(int I, int Dir) const
	{
		const Vec3 Eye = Pts[static_cast<size_t>(I)] + Vec3(0.0, 0.0, 1.6);
		double Lo = -Pi, Hi = Pi, MaxPitch = -Pi * 0.5;
		bool bFirst = true;
		double BaseBearing = 0.0;
		const int MaxK = RoundToInt(MaxSight / Step);
		for (int K = 1; K <= MaxK; ++K)
		{
			const int J = I + Dir * K;
			if (J < 0 || J >= Count()) return static_cast<double>(K) * Step;
			const Vec3& Q = Pts[static_cast<size_t>(J)];
			const double Dx = Q.X - Eye.X, Dy = Q.Y - Eye.Y;
			const double Dist = std::sqrt(Dx * Dx + Dy * Dy);
			if (Dist < 2.0) continue;
			const double Bearing = std::atan2(Dy, Dx);
			if (bFirst)
			{
				BaseBearing = Bearing;
				bFirst = false;
			}
			const double Rel = AngleDelta(Bearing, BaseBearing);
			const double Half = std::asin(Clamp01((Hw[static_cast<size_t>(J)] + 2.0) / Dist));
			const double PitchTop = std::atan2(Q.Z + 1.3 - Eye.Z, Dist); // roof of a car there
			if (Rel + Half < Lo || Rel - Half > Hi || PitchTop < MaxPitch) return static_cast<double>(K) * Step; // hidden by the hillside or a crest
			Lo = Max(Lo, Rel - Half);
			Hi = Min(Hi, Rel + Half);
			MaxPitch = Max(MaxPitch, std::atan2(Q.Z + 0.2 - Eye.Z, Dist)); // the road surface itself blocks beyond a crest
		}
		return MaxSight;
	}

	// ---- from the road graph ------------------------------------------------------------------------------------------------------------

	RoadSamples MakeRoadSamples(const GraphRoad& G, const RoadFromGraphOptions& Options)
	{
		RoadSamples Out;
		Out.bDeriveHairpins = true;
		const int N = G.N();
		if (N < 2) return Out;
		const double Len = G.Length();
		const double Target = Options.Spacing > 0.1 ? Options.Spacing : 2.0;
		int Count = static_cast<int>(std::ceil(Len / Target - 1e-9)) + 1;
		if (Count < 2) Count = 2;
		const double Step = Len / static_cast<double>(Count - 1);
		Out.Spacing = Step;
		const size_t Cn = static_cast<size_t>(Count);
		Out.Points.resize(Cn);
		Out.LaneHalfWidth.resize(Cn);
		Out.BayLeft.resize(Cn);
		Out.BayRight.resize(Cn);
		Out.VergeLeft.resize(Cn);
		Out.VergeRight.resize(Cn);
		Out.DropLeft.resize(Cn);
		Out.DropRight.resize(Cn);
		Out.Flags.assign(Cn, 0);
		Out.SightFwd.resize(Cn);
		Out.SightBack.resize(Cn);

		const std::vector<double>& S = G.S;
		const double Half = Step * 0.5;
		size_t Seg = 0; // station at or before the grid sample
		for (int K = 0; K < Count; ++K)
		{
			const double Sk = K == Count - 1 ? Len : Step * static_cast<double>(K);
			while (Seg + 2 < S.size() && S[Seg + 1] <= Sk) ++Seg;
			const size_t I0 = Seg, I1 = Seg + 1;
			const double Den = S[I1] - S[I0];
			const double T = Den > 0.0 ? Clamp01((Sk - S[I0]) / Den) : 0.0;
			auto Interp = [&](const std::vector<double>& A) { return Lerp(A[I0], A[I1], T); };

			// Stations whose position lies inside the grid cell of this sample. A width, verge or sight is the narrowest of the two
			// stations around the sample and of the stations in its cell: a lay-by never starts before its first station.
			const size_t CellLo = static_cast<size_t>(std::lower_bound(S.begin(), S.end(), Sk - Half) - S.begin());
			const size_t CellHi = static_cast<size_t>(std::upper_bound(S.begin(), S.end(), Sk + Half) - S.begin()); // one past the last
			auto NarrowestOf = [&](const std::vector<double>& A)
			{
				double M = Min(A[I0], A[I1]);
				for (size_t I = CellLo; I < CellHi && I < A.size(); ++I) M = Min(M, A[I]);
				return M;
			};
			const size_t Ku = static_cast<size_t>(K);
			Out.Points[Ku] = Vec3(Interp(G.X), Interp(G.Y), Interp(G.Z));
			const double Off = IsFinite(Options.LateralOffset) ? Options.LateralOffset : 0.0;
			if (Off != 0.0 && G.Hdg.size() == S.size())
			{
				// sideways along the right of the station heading (the heading as a vector, so a wrap at +-pi between two stations cannot turn it round)
				const Vec2 Tv(Lerp(std::cos(G.Hdg[I0]), std::cos(G.Hdg[I1]), T), Lerp(std::sin(G.Hdg[I0]), std::sin(G.Hdg[I1]), T));
				const double Tn = Tv.Length();
				if (Tn > 1e-9)
				{
					const Vec2 R = Tv.Right() * (Off / Tn);
					Out.Points[Ku] = Out.Points[Ku] + Vec3(R.X, R.Y, 0.0);
				}
			}
			const double HwK = NarrowestOf(G.Hw);
			const double ElK = NarrowestOf(G.El), ErK = NarrowestOf(G.Er);
			Out.LaneHalfWidth[Ku] = HwK;
			Out.BayLeft[Ku] = Max(0.0, ElK + Off - HwK);  // the left outer edge is at -El of the old centre: nearer by a move to the left (Off < 0)
			Out.BayRight[Ku] = Max(0.0, ErK - Off - HwK);
			Out.VergeLeft[Ku] = NarrowestOf(G.Vl);
			Out.VergeRight[Ku] = NarrowestOf(G.Vr);
			Out.SightFwd[Ku] = NarrowestOf(G.Sf);
			Out.SightBack[Ku] = NarrowestOf(G.Sb);
			bool bDropL = G.Bl[I0] == static_cast<uint8_t>(Beyond::Drop) || G.Bl[I1] == static_cast<uint8_t>(Beyond::Drop);
			bool bDropR = G.Br[I0] == static_cast<uint8_t>(Beyond::Drop) || G.Br[I1] == static_cast<uint8_t>(Beyond::Drop);
			for (size_t I = CellLo; I < CellHi && I < S.size(); ++I)
			{
				bDropL |= G.Bl[I] == static_cast<uint8_t>(Beyond::Drop);
				bDropR |= G.Br[I] == static_cast<uint8_t>(Beyond::Drop);
			}
			Out.DropLeft[Ku] = bDropL ? 1 : 0;
			Out.DropRight[Ku] = bDropR ? 1 : 0;
		}
		return Out;
	}
}
