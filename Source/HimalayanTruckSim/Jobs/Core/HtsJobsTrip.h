// What a drive costs, measured from where the truck is, plain C++ (Docs/UI_SYSTEM.md, section economy): the game positions (metres) become real kilometres and real metres of climb, which the fuel model of HtsJobsPay.h reads.
// The map is 1:19 across and 1:10 up (Docs/KUMAON_MAP.md). A ground-contact jitter of the body is not a climb (a band of half a game metre), and a jump of the position (a teleport to the depot, a reset) is not driven.
#pragma once

namespace HtsJobs
{
	class TripMeter
	{
	public:
		struct Step
		{
			double Km = 0.0;         // real kilometres since the last position
			double ClimbUpM = 0.0;   // real metres of climb since the last position
			bool bJumped = false;    // the position moved too far to be driving: the meter started again from here
		};

		explicit TripMeter(double HScale = 19.0, double VScale = 10.0, double JumpM = 150.0, double BandM = 0.5);

		/** A position in game metres; a coordinate that is not a finite number is ignored (the last good position stays). */
		Step Feed(double X, double Y, double Z);
		void Reset();
		double TotalKm() const { return Km; }
		double TotalClimbM() const { return Climb; }

	private:
		double HScale, VScale, JumpM, BandM;
		bool bHave = false;
		double LastX = 0.0, LastY = 0.0, RefZ = 0.0;
		double Km = 0.0, Climb = 0.0;
	};
}
