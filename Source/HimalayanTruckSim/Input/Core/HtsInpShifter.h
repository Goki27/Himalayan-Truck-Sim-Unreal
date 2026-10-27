// An H-pattern truck shifter: gate buttons (one per lever position) plus an optional range switch and splitter, turned into an absolute gear number. The lever is a set of switches, so it is read like one:
// no gate pressed = neutral, more than one pressed = a broken or half-engaged lever and counts as neutral, and a position must be stable for two frames (switch chatter never gives a gear).
// Gear numbers: gear = (range * Positions + (position - 1)) * splitter_steps + split + 1, so 4 positions with a range switch and a splitter are the 16 gears of a typical heavy box; the vehicle clamps
// to the gears it has (shortcut: a 9-speed box with a crawler gear is set up as 5 positions + range, its gears above 9 are refused by the driveline; add a crawler flag when such a truck exists).
#pragma once

#include <climits>
#include <vector>

namespace HtsInp
{
	struct ShifterConfig
	{
		int Positions = 4;           // forward gates per range: 1 .. 8
		bool bRange = false;         // a range switch (low / high) doubles the gears
		bool bSplitter = false;      // a splitter (low / high) doubles them again
		bool bReverse = true;        // the lever has a reverse gate
	};

	bool Sanitise(ShifterConfig& C);

	/** The forward gate positions (1-based) of the lever, range and split flags to the gear number 1..N. A position outside 1..Positions gives 0 (neutral). */
	int GearNumber(const ShifterConfig& C, int Position, bool bRangeHigh, bool bSplitHigh);
	int GearCount(const ShifterConfig& C);

	struct ShifterRead
	{
		std::vector<bool> Gates;     // forward gates, index 0 = position 1
		bool bReverse = false;
		bool bRangeHigh = false;
		bool bSplitHigh = false;
	};

	class ShifterTracker
	{
	public:
		static constexpr double DebounceS = 0.03;
		void Reset();
		/** One frame; Dt is the frame time. */
		void Update(double Dt, const ShifterConfig& C, const ShifterRead& R);
		/** The lever's gear now: -1 reverse, 0 neutral, 1..N. */
		int Gear() const { return Lever; }
		bool bInvalid() const { return Invalid; }     // more than one gate was pressed

	private:
		int Lever = 0;
		int Candidate = 0;
		double CandidateS = 0.0;
		bool Invalid = false;
	};
}
