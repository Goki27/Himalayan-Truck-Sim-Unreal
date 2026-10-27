// A toll plaza as the game sees it, plain C++ (Docs/TOLL_SYSTEM.md): read from the manifest of the placement stage (Data/Regions/<region>/infra_manifest.json, array "toll") and the rates file
// (Data/Toll/plazas.json). The geometry is the plaza's own frame: u along the travel direction of the plaza, v to the left of it (the Blender y of the kit); a lane serves one direction, its coordinate s grows
// in the direction the lane is driven (s = dir * u). The booth stands at s = 0, the barrier arm at s = ArmS in front of it, the stop line at s = StopS behind the arm.
#pragma once

#include <string>
#include <vector>

namespace HtsWorld { class Json; }

namespace HtsToll
{
	enum class LaneType : int { Cash, Etc, All };

	struct Barrier
	{
		int Lane = 0;
		double X = 0, Y = 0, Z = 0, YawDeg = 0;   // hinge of the arm in game metres and the heading of the arm lying across the lane (closed)
		double XKit = 0, YKit = 0;
		double LengthM = 4.4;
	};

	struct Lane
	{
		int Index = 0;
		int Dir = 1;                // +1 along the plaza's travel direction, -1 against it
		LaneType Type = LaneType::Cash;
		double CentreV = 0;         // lateral position of the lane centre in the plaza frame
		double ArmS = 2.2;          // the arm of this lane, in lane coordinates (s)
		double StopS = -1.5;        // the stop line: the booth window is here, the front of a stopped vehicle may stand between StopS - StopSlack and ArmS + ArmReach
		double SpeedKmh = 5.0;
		int BarrierIndex = -1;
	};

	struct Plaza
	{
		std::string Id, Name, NameHi, Ref;
		double X = 0, Y = 0, Z = 0, PsiDeg = 0;
		double Pitch = 5.9, LaneClear = 4.0, Island = 1.9;
		double CarRs = 0;           // the single-crossing fee of a car (Data/Toll/plazas.json)
		std::vector<Lane> Lanes;
		std::vector<Barrier> Barriers;
	};

	struct Frame { double U = 0, V = 0; };

	/** A world point in the plaza frame (u along the plaza heading, v to the left of the driver; the same arithmetic as the placement stage's KitToWorld, inverted). */
	Frame ToPlaza(const Plaza& P, double Wx, double Wy);
	/** The plaza heading as a unit vector in game metres. */
	void Heading(const Plaza& P, double& Hx, double& Hy);

	/** Reads the "toll" array of the manifest into plazas (a plaza whose data is unusable is left out and named in Skipped), then the car fees of the rates file: {"default_car_rs": {"0": 95, ...by road class}, "plazas": {"<id>": {"name": {"en", "hi"}, "car_rs": 90}}}. */
	bool ParsePlazas(const HtsWorld::Json& Manifest, const HtsWorld::Json& Rates, std::vector<Plaza>& Out, std::vector<std::string>& Skipped, std::string& Error);

	/** The lane a point belongs to: the nearest lane centre when the point is within half a pitch of it, else -1. */
	int LaneAt(const Plaza& P, double V);
}
