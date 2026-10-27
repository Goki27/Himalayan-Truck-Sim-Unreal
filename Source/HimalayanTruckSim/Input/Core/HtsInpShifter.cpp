#include "Input/Core/HtsInpShifter.h"

#include <algorithm>
#include <cmath>

namespace HtsInp
{
	bool Sanitise(ShifterConfig& C)
	{
		const int Old = C.Positions;
		C.Positions = std::clamp(C.Positions, 1, 8);
		return C.Positions != Old;
	}

	int GearCount(const ShifterConfig& C)
	{
		return C.Positions * (C.bRange ? 2 : 1) * (C.bSplitter ? 2 : 1);
	}

	int GearNumber(const ShifterConfig& C, int Position, bool bRangeHigh, bool bSplitHigh)
	{
		if (Position < 1 || Position > C.Positions) return 0;
		const int Steps = C.bSplitter ? 2 : 1;
		const int Range = C.bRange && bRangeHigh ? 1 : 0;
		const int Split = C.bSplitter && bSplitHigh ? 1 : 0;
		return (Range * C.Positions + (Position - 1)) * Steps + Split + 1;
	}

	void ShifterTracker::Reset()
	{
		*this = ShifterTracker();
	}

	void ShifterTracker::Update(double Dt, const ShifterConfig& Config, const ShifterRead& R)
	{
		ShifterConfig C = Config;
		Sanitise(C);
		if (!std::isfinite(Dt) || Dt < 0.0) Dt = 0.0;
		int Pressed = 0, Position = 0;
		const size_t N = std::min(R.Gates.size(), static_cast<size_t>(C.Positions));
		for (size_t I = 0; I < N; ++I)
			if (R.Gates[I]) { ++Pressed; Position = static_cast<int>(I) + 1; }
		const bool bRev = C.bReverse && R.bReverse;
		if (bRev) ++Pressed;
		Invalid = Pressed > 1;
		int Target = 0;
		if (Pressed == 1) Target = bRev ? -1 : GearNumber(C, Position, R.bRangeHigh, R.bSplitHigh);
		if (Target != Candidate) { Candidate = Target; CandidateS = 0.0; }
		else CandidateS += Dt;
		if (Candidate != Lever && CandidateS >= DebounceS) Lever = Candidate;
	}
}
