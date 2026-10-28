#pragma once

// BudgetGovernor: keeps the traffic system inside its millisecond budget for the active quality level (section 7.6 and 11 of Docs/TRAFFIC_SYSTEM.md), by
// taking the levers in the order that costs the player the least to see (D77, 2026-10-28), and giving them back in the reverse order once there is room:
//   hold     : the measured cost must stay over budget for OverBudgetHold seconds before anything moves; a brief dip back under budget resets the hold, so one
//              slow frame starts nothing;
//   stage 1  : the far instances (the cheap instanced bodies beyond the actor radius) are moved every 2nd step, a StageHold later every 4th: beyond a few
//              hundred metres a step of a metre is not seen (FarUpdateDivisor, FarUpdateDue);
//   stage 2  : a StageHold later the farthest tier that is not at its floor loses TrimPerSecond of its cap every second (the spawn planner's TierScale,
//              see HtsSpawn.h), far first, then mid; the near tier's cap is never trimmed;
//   stage 3  : only when far and mid sit at their floors does the actor radius shrink (ActorRadiusScale, down to ActorRadiusMinScale): the near traffic is
//              what the player is driving among, so it is the last thing to give;
//   recover  : every step under budget the radius comes back (GiveBackPerSecond) together with the nearest tier below its cap (mid before far); once
//              everything is back the divisor halves, a StageHold apart;
//   floor    : neither trimmed tier is ever taken below MinScale of its cap, so the far tier never disappears outright.
// The governor only produces numbers; applying them and measuring the cost are the caller's job, so this stays plain data and a pure step function with no
// knowledge of the world, the engine or how the time is measured.

#include "HtsCoreTypes.h"

namespace Hts
{
	struct GovernorParams
	{
		double OverBudgetHold = 1.0;     // seconds the cost must stay over budget before the first lever moves
		double StageHold = 1.0;          // seconds between one lever and the next while still over budget
		double TrimPerSecond = 0.15;     // fraction of a tier's cap (or of the actor radius) removed per second once it is being trimmed
		double GiveBackPerSecond = 0.03; // fraction restored per second while under budget
		double MinScale = 0.2;           // a tier is never trimmed below this fraction of its cap
		double ActorRadiusMinScale = 0.5; // the actor radius is never shrunk below this fraction of its setting
		int MaxFarUpdateDivisor = 4;     // the far instances move at least every this many steps
	};

	/** Whether far instance Id moves on step Step under a divisor: every one with a divisor of 1 or less, else one in Divisor by its id, so the work
	 *  spreads evenly over the steps and each instance moves exactly once in Divisor steps. */
	inline bool FarUpdateDue(int Id, int Step, int Divisor)
	{
		if (Divisor <= 1) return true;
		const int A = ((Id % Divisor) + Divisor) % Divisor, B = ((Step % Divisor) + Divisor) % Divisor;
		return A == B;
	}

	class BudgetGovernor
	{
	public:
		GovernorParams Params;

		void Init(const GovernorParams& InParams = GovernorParams())
		{
			Params = InParams;
			Scale[0] = Scale[1] = Scale[2] = 1.0;
			RadiusScale = 1.0;
			Divisor = 1;
			OverFor = 0.0;
			SinceDivisorChange = 0.0;
		}

		/** One measurement: MeasuredMs is what the traffic system cost this step, BudgetMs is the quality level's ceiling for it (section 11); Dt is how long
		 *  this measurement covers, seconds. Bad input (non-finite, Dt <= 0, BudgetMs <= 0) leaves everything exactly as it was. */
		void Update(double MeasuredMs, double BudgetMs, double Dt)
		{
			if (!IsFinite(MeasuredMs) || !IsFinite(BudgetMs) || !IsFinite(Dt) || !(Dt > 0.0) || !(BudgetMs > 0.0)) return;
			const int MaxDiv = Params.MaxFarUpdateDivisor > 1 ? Params.MaxFarUpdateDivisor : 1;
			if (MeasuredMs > BudgetMs)
			{
				OverFor += Dt;
				SinceDivisorChange += Dt;
				if (OverFor < Params.OverBudgetHold) return;
				// stage 1: the far instances slow down, one doubling per StageHold
				if (Divisor < MaxDiv)
				{
					if (SinceDivisorChange >= Params.StageHold || Divisor == 1)
					{
						Divisor = Divisor * 2 < MaxDiv ? Divisor * 2 : MaxDiv;
						SinceDivisorChange = 0.0;
					}
					return;
				}
				if (SinceDivisorChange < Params.StageHold) return;
				// stage 2: far, then mid
				for (int Tier = 2; Tier >= 1; --Tier)
					if (Scale[Tier] > Params.MinScale + 1e-9)
					{
						Scale[Tier] = Max(Params.MinScale, Scale[Tier] - Params.TrimPerSecond * Dt);
						return;
					}
				// stage 3: the actor radius
				RadiusScale = Max(Params.ActorRadiusMinScale, RadiusScale - Params.TrimPerSecond * Dt);
			}
			else
			{
				OverFor = 0.0;
				bool bGave = false;
				if (RadiusScale < 1.0 - 1e-9)
				{
					RadiusScale = Min(1.0, RadiusScale + Params.GiveBackPerSecond * Dt);
					bGave = true;
				}
				for (int Tier = 0; Tier < 3; ++Tier) // Near, Mid, Far: give back to the nearest tier that is not full yet
					if (Scale[Tier] < 1.0 - 1e-9)
					{
						Scale[Tier] = Min(1.0, Scale[Tier] + Params.GiveBackPerSecond * Dt);
						bGave = true;
						break;
					}
				SinceDivisorChange += Dt;
				if (!bGave && Divisor > 1 && SinceDivisorChange >= Params.StageHold)
				{
					Divisor = Divisor / 2 > 1 ? Divisor / 2 : 1;
					SinceDivisorChange = 0.0;
				}
			}
		}

		/** 0..1 per SimTier (Near, Mid, Far): feed straight into SpawnParams::TierScale. 1.0 everywhere until the budget is first exceeded. */
		const double* TierScale() const { return Scale; }
		/** The actor radius setting times this is the radius to use. */
		double ActorRadiusScale() const { return RadiusScale; }
		/** The far instances move every this many steps (see FarUpdateDue). */
		int FarUpdateDivisor() const { return Divisor; }

	private:
		double Scale[3] = { 1.0, 1.0, 1.0 };
		double RadiusScale = 1.0;
		int Divisor = 1;
		double OverFor = 0.0;
		double SinceDivisorChange = 0.0;
	};
}
