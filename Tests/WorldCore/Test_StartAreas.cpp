#include "HtsTest.h"

#include <algorithm>
#include <cstdio>
#include <set>

#include "RoadNet.h"
#include "TestSupport.h"
#include "World/Core/HtsWorldGeo.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	bool ParseLatLon(const std::string& Text, LatLon& Out)
	{
		return std::sscanf(Text.c_str(), "%lf,%lf", &Out.Lat, &Out.Lon) == 2;
	}

	/** The road network a start area was picked on: --set net=, else scratch/uk_out/<tag>/net_prepared.json beside the project. */
	std::string NetPath(const std::string& Tag)
	{
		const std::string Given = HtsTest::Setting("net");
		if (!Given.empty()) return Given;
		return ProjectFile("../scratch/uk_out/" + Tag + "/net_prepared.json");
	}

	struct Candidate
	{
		int Road = -1;
		double S = 0.0;
		double Dist = 0.0;   // game metres to the anchor
		StretchResult Res;
	};

	std::vector<Candidate> FindCandidates(const RoadNet& Net, const RegionFrame& F, const LatLon& Anchor, double Radius, int MaxClass, bool bMainOnly, const StretchLimits& Limits, double Separation, size_t Count, bool bRankByQuality = false)
	{
		const Vec2 A = F.ToGame(Anchor);
		std::vector<Candidate> All;
		for (size_t Ri = 0; Ri < Net.Roads.size(); ++Ri)
		{
			const NetRoad& R = Net.Roads[Ri];
			if (R.Cls > MaxClass || (bMainOnly && Net.Comp[Ri] != Net.Main)) continue;
			if (R.Length() < 2.0 * Limits.Half + 10.0) continue;
			bool bNear = false;
			for (const Pt& P : R.P)
				if (std::hypot(P.X - A.X, P.Y - A.Y) <= Radius + 100.0) { bNear = true; break; }
			if (!bNear) continue;
			for (double S = Limits.Half; S <= R.Length() - Limits.Half; S += 5.0)
			{
				const OnRoad P = Net.At(static_cast<int>(Ri), S);
				const double D = std::hypot(P.At.X - A.X, P.At.Y - A.Y);
				if (D > Radius) continue;
				Candidate C;
				C.Road = static_cast<int>(Ri);
				C.S = S;
				C.Dist = D;
				C.Res = EvaluateStretch(Net, C.Road, S, Limits);
				if (C.Res.bOk) All.push_back(C);
			}
		}
		// nearest first, or (rank=quality) the best stretch first: distance to the anchor in 25 m steps against 4 degrees of turn, 3 % of grade, a pad closer than 12 m, another road closer than 8 m
		auto Cost = [bRankByQuality](const Candidate& C) {
			if (!bRankByQuality) return C.Dist;
			return C.Dist / 25.0 + C.Res.TurnDeg / 4.0 + C.Res.GradePct / 3.0 + std::max(0.0, 12.0 - C.Res.JunctionEdge) / 3.0 + std::max(0.0, 8.0 - C.Res.OtherRoad) / 2.0;
		};
		std::sort(All.begin(), All.end(), [&Cost](const Candidate& L, const Candidate& R) { return Cost(L) < Cost(R); });
		std::vector<Candidate> Picked;
		for (const Candidate& C : All)
		{
			const OnRoad P = Net.At(C.Road, C.S);
			bool bTooClose = false;
			for (const Candidate& Q : Picked)
			{
				const OnRoad O = Net.At(Q.Road, Q.S);
				if (std::hypot(P.At.X - O.At.X, P.At.Y - O.At.Y) < Separation) { bTooClose = true; break; }
			}
			if (bTooClose) continue;
			Picked.push_back(C);
			if (Picked.size() >= Count) break;
		}
		return Picked;
	}
}

/**
 * Finds spawn spots for a start area: --filter Debug_PickStart --set anchor=29.22,79.51 [--set toward=29.39,79.45] [--set radius=700] [--set cls=1] [--set net=...] [--set frame=29.95,79.3] [--set count=8] [--set spot=flat|town|hill] [--set rank=quality] [--set half=25] [--set turn=5] [--set grade=3] [--set junction=14] [--set other=10] [--set width=6.5]
 * radius is in game metres around the anchor (1 km real = 52.6 game m), cls the largest road class (0 NH, 1 SH, 2 MDR, 3 ODR), toward the place the truck should face. Prints a JSON line per spot for world_map.json.
 */
HTS_TEST(Debug_PickStart)
{
	LatLon Anchor;
	if (!ParseLatLon(HtsTest::Setting("anchor"), Anchor)) return;
	LatLon FrameCentre{ 29.95, 79.3 }, Toward{ 0, 0 };
	if (!HtsTest::Setting("frame").empty()) ParseLatLon(HtsTest::Setting("frame"), FrameCentre);
	const bool bToward = ParseLatLon(HtsTest::Setting("toward"), Toward);
	const RegionFrame F{ FrameCentre.Lat, FrameCentre.Lon, 19.0, 10.0 };
	std::string Text, Error;
	const std::string Path = NetPath("uk71");
	if (!ReadWholeFile(Path, Text)) { std::printf("    cannot read %s\n", Path.c_str()); return; }
	RoadNet Net;
	HTS_REQUIRE(Net.Load(Text, Error));
	StretchLimits Limits = StretchLimits::ForSpot(HtsTest::Setting("spot", HtsTest::Setting("hill") == "1" ? "hill" : "flat"));
	if (!HtsTest::Setting("half").empty()) Limits.Half = std::atof(HtsTest::Setting("half").c_str());
	if (!HtsTest::Setting("turn").empty()) Limits.MaxTurnDeg = std::atof(HtsTest::Setting("turn").c_str());
	if (!HtsTest::Setting("grade").empty()) Limits.MaxGradePct = std::atof(HtsTest::Setting("grade").c_str());
	if (!HtsTest::Setting("junction").empty()) Limits.JunctionClear = std::atof(HtsTest::Setting("junction").c_str());
	if (!HtsTest::Setting("other").empty()) Limits.OtherRoadClear = std::atof(HtsTest::Setting("other").c_str());
	if (!HtsTest::Setting("width").empty()) Limits.MinWidth = std::atof(HtsTest::Setting("width").c_str());
	const std::vector<Candidate> Found = FindCandidates(Net, F, Anchor, std::atof(HtsTest::Setting("radius", "700").c_str()), std::atoi(HtsTest::Setting("cls", "1").c_str()), true, Limits, 150.0,
		static_cast<size_t>(std::atoi(HtsTest::Setting("count", "8").c_str())), HtsTest::Setting("rank") == "quality");
	std::printf("    %zu spots near (%.4f, %.4f) = game (%.0f, %.0f), main component %d of %zu (%.0f km game)\n", Found.size(), Anchor.Lat, Anchor.Lon, F.ToGame(Anchor).X, F.ToGame(Anchor).Y, Net.Main, Net.CompKm.size(),
		Net.Main >= 0 ? Net.CompKm[static_cast<size_t>(Net.Main)] : 0.0);
	for (const Candidate& C : Found)
	{
		const NetRoad& R = Net.Roads[static_cast<size_t>(C.Road)];
		const OnRoad P = Net.At(C.Road, C.S);
		Vec2 Dir = P.Dir;
		if (bToward)
		{
			const Vec2 T = F.ToGame(Toward);
			if ((T.X - P.At.X) * Dir.X + (T.Y - P.At.Y) * Dir.Y < 0.0) Dir = Vec2(-Dir.X, -Dir.Y);
		}
		const double Yaw = ToDeg(std::atan2(Dir.Y, Dir.X));
		const double Off = R.LaneOffset();                        // the middle of the left lane: India drives on the left
		const double X = P.At.X + Dir.Y * Off, Y = P.At.Y - Dir.X * Off;   // left of the heading is (sin yaw, -cos yaw)
		const LatLon L = F.ToLatLon(X, Y);
		std::printf("    %5.0f m from the anchor: %s %s road %lld%s width %.1f at %.0f of %.0f m, turn %.1f deg, grade %.1f %%, junction %.0f m, other road %.0f m\n", C.Dist, ClassName(R.Cls), R.Ref.c_str(),
			static_cast<long long>(R.Uid), R.bDual ? " (dual)" : "", R.Width, C.S, R.Length(), C.Res.TurnDeg, C.Res.GradePct, std::min(C.Res.JunctionEdge, 9999.0), std::min(C.Res.OtherRoad, 9999.0));
		std::printf("      \"lat\": %.6f, \"lon\": %.6f, \"x\": %.2f, \"y\": %.2f, \"z\": %.2f, \"yaw\": %.2f, \"road_uid\": %lld, \"road_class\": \"%s\", \"road_ref\": \"%s\"\n", L.Lat, L.Lon, X, Y, P.Z, Yaw,
			static_cast<long long>(R.Uid), ClassName(R.Cls), R.Ref.c_str());
	}
}

/**
 * Every start area lies where it says: on the road of its record, in the lane a truck keeps (the left), facing along the road, on a stretch that is level, straight and free of junctions, and the road is part of the biggest
 * connected network of the map (a truck put there can drive to every other place). Uses the network the areas were picked on (scratch/uk_out/<network>/net_prepared.json) or --set net=<file> to try a newer run;
 * with the network of another run only the geometry is checked, not the road id (a new run may number its roads again). The test is skipped, not failed, when no network file is at hand (the scratch folder is not in git).
 */
HTS_TEST(StartAreas_LieOnTheRealRoads)
{
	const LoadedWorld L = MustLoadWorld();
	HTS_REQUIRE(!L.World.Areas.empty());
	const std::string Given = HtsTest::Setting("net");
	const std::string Path = NetPath(L.World.Areas[0].Network);
	std::string Text, Error;
	if (!ReadWholeFile(Path, Text))
	{
		std::printf("    (skipped: no road network at %s)\n", Path.c_str());
		return;
	}
	RoadNet Net;
	HTS_REQUIRE(Net.Load(Text, Error));
	HTS_REQUIRE(Net.Main >= 0);
	Text.clear();
	Text.shrink_to_fit();
	for (const StartArea& A : L.World.Areas)
	{
		const std::string Who = "start area " + A.Id + ": ";
		// R1d (31 Oct 2026): an area of another network (the 1:1 corridor's ar_square) is not on this network's roads: its own file when there is one, else its own test
		// (StartAreas_CorridorSpotLiesOnACorridorRoad reads the corridor's corridor.json; the corridor has no net_prepared.json)
		if (A.Network != L.World.Areas[0].Network)
		{
			std::string OwnText, OwnError;
			if (!ReadWholeFile(ProjectFile("../scratch/uk_out/" + A.Network + "/net_prepared.json"), OwnText)) { std::printf("    (%s: its network %s has no road file here, checked by its own test)\n", A.Id.c_str(), A.Network.c_str()); continue; }
			RoadNet Own;
			HTS_REQUIRE(Own.Load(OwnText, OwnError));
			const OnRoad Ro = Own.Nearest(A.X, A.Y, 8.0);
			HTS_CHECK_MSG(Ro.Road >= 0, Who + "no road of its own network within 8 m of its spot");
			continue;
		}
		const bool bSameRun = Given.empty() || Given.find("/" + A.Network + "/") != std::string::npos || Given.find("\\" + A.Network + "\\") != std::string::npos;   // another run may number its roads again
		const OnRoad R = Net.Nearest(A.X, A.Y, 8.0);
		HTS_CHECK_MSG(R.Road >= 0, Who + "no road within 8 m of its spot");
		if (R.Road < 0) continue;
		const NetRoad& Road = Net.Roads[static_cast<size_t>(R.Road)];
		if (bSameRun) HTS_CHECK_MSG(Road.Uid == A.RoadUid, Who + "the nearest road is " + std::to_string(Road.Uid) + ", the record says " + std::to_string(A.RoadUid));
		HTS_CHECK_MSG(std::string(ClassName(Road.Cls)) == A.RoadClass, Who + "road class is " + ClassName(Road.Cls) + ", the record says " + A.RoadClass);
		HTS_CHECK_MSG(Road.Ref == A.RoadRef, Who + "road ref is '" + Road.Ref + "', the record says '" + A.RoadRef + "'");
		HTS_CHECK_MSG(Road.Cls <= 1, Who + "not a national or state highway");
		HTS_CHECK_MSG(Net.Comp[static_cast<size_t>(R.Road)] == Net.Main, Who + "the road is not in the main network (" + HtsTest::Show(Net.CompKm[static_cast<size_t>(Net.Comp[static_cast<size_t>(R.Road)])]) + " km of " + HtsTest::Show(Net.CompKm[static_cast<size_t>(Net.Main)]) + ")");
		// the spot is in the left lane of a truck that heads along its yaw
		const double Yaw = ToRad(A.YawDeg);
		const Vec2 Fwd(std::cos(Yaw), std::sin(Yaw)), Left(std::sin(Yaw), -std::cos(Yaw));
		HTS_CHECK_MSG(std::fabs(Fwd.X * R.Dir.X + Fwd.Y * R.Dir.Y) > std::cos(ToRad(2.0)), Who + "the truck does not face along the road");
		const double Side = (A.X - R.At.X) * Left.X + (A.Y - R.At.Y) * Left.Y;   // positive: left of the heading
		HTS_CHECK_MSG(std::fabs(Side - Road.LaneOffset()) < 0.35, Who + "the spot is " + HtsTest::Show(Side) + " m left of the centre line, the lane is at " + HtsTest::Show(Road.LaneOffset()));
		HTS_CHECK_MSG(std::fabs(R.Z - A.Z) < 0.35, Who + "height " + HtsTest::Show(A.Z) + " but the road is at " + HtsTest::Show(R.Z));
		// level, straight, no junction
		const StretchLimits Limits = StretchLimits::ForSpot(A.Spot);
		const StretchResult S = EvaluateStretch(Net, R.Road, R.S, Limits);
		HTS_CHECK_MSG(S.bOk, Who + "the stretch of road is not fit: " + S.Why);
		HTS_CHECK_MSG(DistanceKm(A.Pos, L.World.FrameOf(A).ToLatLon(A.X, A.Y)) <= 4.0, Who + "the spot is more than 4 km from the town");
	}
	// no two start areas on top of each other
	for (size_t I = 0; I < L.World.Areas.size(); ++I)
		for (size_t J = I + 1; J < L.World.Areas.size(); ++J)
			HTS_CHECK_MSG(std::hypot(L.World.Areas[I].X - L.World.Areas[J].X, L.World.Areas[I].Y - L.World.Areas[J].Y) > 150.0, "start areas " + L.World.Areas[I].Id + " and " + L.World.Areas[J].Id + " are closer than 150 game m");
}

HTS_TEST(StartAreas_TheMainNetworkIsOneBigNetwork)
{
	const LoadedWorld L = MustLoadWorld();
	std::string Text, Error;
	const std::string Path = NetPath(L.World.Areas[0].Network);
	if (!ReadWholeFile(Path, Text))
	{
		std::printf("    (skipped: no road network at %s)\n", Path.c_str());
		return;
	}
	RoadNet Net;
	HTS_REQUIRE(Net.Load(Text, Error));
	// the reading of the network is sound: roads were found, the biggest component holds the most road (about 70 % of it for uk71)
	double Total = 0.0;
	for (const double K : Net.CompKm) Total += K;
	HTS_CHECK(Net.Roads.size() > 1000);
	HTS_CHECK(Net.CompKm[static_cast<size_t>(Net.Main)] > 0.5 * Total);
	// a point on a road finds that road, a point far from every road finds none
	const NetRoad& R = Net.Roads[Net.Roads.size() / 2];
	const OnRoad O = Net.At(static_cast<int>(Net.Roads.size() / 2), R.Length() / 2);
	const OnRoad F = Net.Nearest(O.At.X, O.At.Y, 1.0);
	HTS_CHECK(F.Road >= 0 && F.Dist < 1e-6);
	HTS_CHECK(Net.Nearest(1.0e7, 1.0e7, 50.0).Road < 0);
}

/** R1d (31 Oct 2026): the corridor start area's spot lies on a drivable road of the 1:1 corridor: corridor.json (the corridor build's record, --set corridor=<file>, default
 *  D:/HimalayanTruckSim_UE/scratch/corridor/ar_square/corridor.json) holds every road's processed centre line in grid metres (x east, y north); the map's game frame is grid x, 4 - grid y
*  (the spot is in the level's metres: x = grid x, y = -grid y). The spot must be within half the road's width of a centre point of a road that is not a bridge, and within 6 km of its pin. */
HTS_TEST(StartAreas_CorridorSpotLiesOnACorridorRoad)
{
	const LoadedWorld L = MustLoadWorld(false);
	std::string Path = HtsTest::Setting("corridor");
	if (Path.empty()) Path = "D:/HimalayanTruckSim_UE/scratch/corridor/ar_square/corridor.json";
	std::string Text, Error;
	if (!HtsWorldTest::ReadWholeFile(Path, Text)) { std::printf("    (no corridor record at %s: the corridor spot is not checked)\n", Path.c_str()); return; }
	Json C;
	HTS_REQUIRE(ParseJson(Text, C, Error));
	const Json* Roads = C.Find("roads");
	HTS_REQUIRE(Roads != nullptr && Roads->IsArray());
	int Checked = 0;
	for (const StartArea& A : L.World.Areas)
	{
		if (A.Network != "ar_square") continue;
		++Checked;
		const double Gx = A.X, Gy = -A.Y;   // the LEVEL's metres (grid x, -grid y), as the truck is spawned; 4 - grid y is the road graph's frame, 4 m off (6 Dec 2026)
		double Best = 1e300, BestHalf = 0.0; int64_t BestWay = 0; bool BestBridge = false;
		for (const Json& R : Roads->Items)
		{
			const Json* D = R.Find("derived"); const Json* S = R.Find("source");
			if (!D || !S) continue;
			const Json* Ctr = D->Find("centre"); const Json* Wd = D->Find("width");
			if (!Ctr || !Ctr->IsArray()) continue;
			const double Half = 0.5 * (Wd ? Wd->NumberOr("final_m", 3.0) : 3.0);
			for (const Json& P : Ctr->Items)
			{
				const double Dx = P.NumberAt(0) - Gx, Dy = P.NumberAt(1) - Gy, Dd = std::sqrt(Dx * Dx + Dy * Dy);
				if (Dd < Best) { Best = Dd; BestHalf = Half; BestWay = static_cast<int64_t>(S->NumberOr("way", 0)); BestBridge = D->BoolOr("bridge", false); }
			}
		}
		HTS_CHECK_MSG(Best <= BestHalf + 0.5 && !BestBridge, "start area " + A.Id + ": the spot is " + HtsTest::Show(Best) + " m from the nearest corridor road centre line (way " + std::to_string(BestWay) + ", half width " + HtsTest::Show(BestHalf) + ")");
		HTS_CHECK_MSG(BestWay == A.RoadUid, "start area " + A.Id + ": the nearest corridor road is way " + std::to_string(BestWay) + ", the record says " + std::to_string(A.RoadUid));
		HTS_CHECK(DistanceKm(A.Pos, L.World.FrameOf(A).ToLatLon(A.X, A.Y)) <= 6.0);
	}
	HTS_CHECK_MSG(Checked == 1, "one corridor start area expected (got " + std::to_string(Checked) + ")");
}
