#pragma once

// BudgetGovernor: keeps the traffic system inside its millisecond budget for the active quality level (section 7.6 and 11 of Docs/TRAFFIC_SYSTEM.md), by trimming
// how many vehicles the spawn planner is allowed in each tier (see HtsSpawn.h), farthest tier first, and giving the room back slowly once there is room again.
//   trim     : once the measured cost has stayed over budget for OverBudgetHold seconds, the farthest tier that is not already at its floor loses TrimPerSecond
//              of its cap every second; a brief dip back under budget resets the hold, so one slow frame does not start a trim; the near tier (what the player
//              is beside, section 7.4's tier A) is never trimmed by the governor, only mid and far are;
//   recover  : every step under budget, the nearest tier that is below its full cap gains GiveBackPerSecond back (mid before far, since far is never reduced
//              until mid is back to its own cap);
//   floor    : neither trimmed tier is ever taken below MinScale of its cap, so the far tier never disappears outright.
// The governor only produces the three scale numbers; applying them (SpawnParams::TierScale) and measuring the cost are the caller's job, so this stays plain
// data and a pure step function with no knowledge of the world, the engine or how the time is measured.

#include "HtsCoreTypes.h"

namespace Hts
{
	struct GovernorParams
	{
		double OverBudgetHold = 1.0;     // seconds the cost must stay over budget before a trim starts
		double TrimPerSecond = 0.15;     // fraction of a tier's cap removed per second once it is being trimmed
		double GiveBackPerSecond = 0.03; // fraction of a tier's cap restored per second while under budget
		double MinScale = 0.2;           // a tier is never trimmed below this fraction of its cap
	};

	class BudgetGovernor
	{
	public:
		GovernorParams Params;

		void Init(const GovernorParams& InParams = GovernorParams())
		{
			Params = InParams;
			Scale[0] = Scale[1] = Scale[2] = 1.0;
			OverFor = 0.0;
		}

		/** One measurement: MeasuredMs is what the traffic system cost this step, BudgetMs is the quality level's ceiling for it (section 11); Dt is how long
		 *  this measurement covers, seconds. Bad input (non-finite, Dt <= 0, BudgetMs <= 0) leaves the scales exactly as they were. */
		void Update(double MeasuredMs, double BudgetMs, double Dt)
		{
			if (!IsFinite(MeasuredMs) || !IsFinite(BudgetMs) || !IsFinite(Dt) || !(Dt > 0.0) || !(BudgetMs > 0.0)) return;
			if (MeasuredMs > BudgetMs)
			{
				OverFor += Dt;
				if (OverFor < Params.OverBudgetHold) return;
				for (int Tier = 2; Tier >= 1; --Tier) // Far, then Mid: the near tier is first-class and is never trimmed
					if (Scale[Tier] > Params.MinScale + 1e-9)
					{
						Scale[Tier] = Max(Params.MinScale, Scale[Tier] - Params.TrimPerSecond * Dt);
						break;
					}
			}
			else
			{
				OverFor = 0.0;
				for (int Tier = 0; Tier < 3; ++Tier) // Near, Mid, Far: give back to the nearest tier that is not full yet
					if (Scale[Tier] < 1.0 - 1e-9)
					{
						Scale[Tier] = Min(1.0, Scale[Tier] + Params.GiveBackPerSecond * Dt);
						break;
					}
			}
		}

		/** 0..1 per SimTier (Near, Mid, Far): feed straight into SpawnParams::TierScale. 1.0 everywhere until the budget is first exceeded. */
		const double* TierScale() const { return Scale; }

	private:
		double Scale[3] = { 1.0, 1.0, 1.0 };
		double OverFor = 0.0;
	};
}
