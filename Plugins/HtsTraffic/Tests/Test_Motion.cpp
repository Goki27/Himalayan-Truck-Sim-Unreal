#include "HtsTest.h"

#include "HtsMotion.h"
#include "HtsRandom.h"
#include "HtsSpawn.h"
#include "WorldRig.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

// The motion layer (HtsMotion): what the player SEES of a traffic vehicle, between the brain's targets and the screen. Thresholds from
// Docs/Research/TRAFFIC_MOTION_REFERENCE.md. The world runs at 20 Hz as in the game; every vehicle is drawn at 60 Hz from samples
// interpolated in between.

namespace
{
	constexpr double SimDt = 0.05, RenderDt = 1.0 / 60.0, G = 9.81, Deg = Pi / 180.0;

	/** Appends Part to R (both polylines from the graph builders), joining at R's last point. */
	void Append(GraphRoad& R, const GraphRoad& Part)
	{
		for (size_t I = 1; I < Part.S.size(); ++I)
		{
			R.S.push_back(R.S.back() + (Vec2(Part.X[I], Part.Y[I]) - Vec2(Part.X[I - 1], Part.Y[I - 1])).Length());
			R.X.push_back(Part.X[I]);
			R.Y.push_back(Part.Y[I]);
			R.Z.push_back(0.0);
			R.Hdg.push_back(Part.Hdg[I]);
			R.Curv.push_back(Part.Curv[I]);
			R.Grade.push_back(0.0);
		}
	}

	/** A hill road: 120 m east, a hairpin of radius 12 m, 120 m west, a hairpin of 10 m the other way, 120 m east, a gentle 60 m bend. */
	RoadGraph HillRoad(double HalfWidth = 3.5)
	{
		GraphRoad R = StraightRoad(Vec2(0.0, 0.0), 0.0, 120.0, 2.0);
		Append(R, ArcRoad(Vec2(120.0, 12.0), 12.0, -Pi / 2.0, Pi, 1.0));
		Append(R, StraightRoad(Vec2(120.0, 24.0), Pi, 120.0, 2.0));
		Append(R, ArcRoad(Vec2(0.0, 34.0), 10.0, -Pi / 2.0, -Pi, 1.0));
		Append(R, StraightRoad(Vec2(0.0, 44.0), 0.0, 120.0, 2.0));
		Append(R, ArcRoad(Vec2(120.0, 104.0), 60.0, -Pi / 2.0, Pi / 3.0, 2.0));
		SetDefaults(R, 1, "Hill", 4, 40.0);
		SetCrossSection(R, HalfWidth, 0.5, 0.5);
		RoadGraph Gr;
		Gr.Version = 1;
		Gr.Region = "hill";
		Gr.Run = "t";
		Gr.DriveSide = "left";
		Gr.Roads = { R };
		AddComponentOfAllRoads(Gr, true);
		return Gr;
	}

	double Percentile(std::vector<double> V, double P)
	{
		if (V.empty()) return 0.0;
		std::sort(V.begin(), V.end());
		return V[static_cast<size_t>(std::min<double>(static_cast<double>(V.size() - 1), std::floor(P * static_cast<double>(V.size() - 1))))];
	}

	double Wrap(double A)
	{
		while (A > Pi) A -= 2.0 * Pi;
		while (A < -Pi) A += 2.0 * Pi;
		return A;
	}

	/** One drawn vehicle, frame to frame. */
	struct Track
	{
		BrainSample Prev, Cur;
		MotionState M;
		ShownPose Last;
		bool bHasLast = false;
		Vec2 LastMove;                  // the centre's move the frame before (for the second difference)
		bool bHasMove = false;
		double Age = 0.0, StandFor = 0.0;
		const VehicleType* Type = nullptr;
		MotionClass Class;
		double Wheelbase = 2.5;
	};

	struct Metrics
	{
		std::vector<double> Crab, SteerRate, LatAcc;  // degrees, deg/s, m/s2 over the type's own comfort value
		std::vector<double> OffLine;                 // metres between the shown front axle and the brain's (what the other drivers see)
		std::vector<double> TowardsCentre;           // metres the shown front is to the RIGHT of the brain's (towards the centre line, left-hand traffic)
		int Frames = 0, Teleports = 0, OverLock = 0, Creeping = 0, Vehicles = 0;
		int Jerks = 0;                               // frames whose second difference of the centre is over 2 cm (a smooth body's is millimetres)
		double WorstJerk = 0.0;
		std::string FirstJerk;
		double WorstTeleport = 0.0, WorstCreep = 0.0, WorstOffLine = 0.0;
		std::string FirstTeleport;
	};

	/** The render frames, at a frame time of their own (60 Hz, or anything a test gives). A frame at real time t, while the world runs
	 *  the tick after Now, is drawn at t - one tick: always between the world's last two samples (the game shows the world one tick late). */
	struct RenderClock
	{
		double Next = 0.0, Last = 0.0;
		std::function<double(int)> FrameDt = [](int) { return RenderDt; };
		int Frame = 0;
	};

	/** Draws every vehicle of the world for the render frames that fall into the last sim tick and measures what is drawn. */
	void RenderTick(const TrafficWorld& W, std::map<int, Track>& Tracks, Metrics& Out, RenderClock& Clock)
	{
		std::vector<std::pair<double, double>> Frames; // (display time, time since the frame before)
		while (Clock.Next < W.Now() + SimDt - 1e-9)
		{
			Frames.push_back({ Clock.Next - SimDt, Clock.Next - Clock.Last });
			Clock.Last = Clock.Next;
			Clock.Next += Clock.FrameDt(Clock.Frame++);
		}
		for (int I = 0; I < W.VehicleCount(); ++I)
		{
			const WorldVehicle& V = W.VehicleAt(I);
			const Driver& B = V.Brain;
			Track& T = Tracks[B.Id];
			if (T.Type == nullptr)
			{
				T.Type = B.Type;
				T.Class = MotionClassOf(*B.Type);
				T.Wheelbase = 1.2 * B.HalfLen();
				++Out.Vehicles;
			}
			T.Prev = T.Cur;
			T.Cur = SampleOf(W, V);
			if (!T.Prev.bValid) T.Prev = OneStepBefore(T.Cur, SimDt);
			LinkSamples(T.Prev, T.Cur);
			T.StandFor = std::fabs(B.V) < 0.01 ? T.StandFor + SimDt : 0.0;
			for (const auto& [Tr, Rdt] : Frames)
			{
				const BrainSample Now = Interpolate(T.Prev, T.Cur, Tr);
				const ShownPose P = MotionStep(Now, T.Wheelbase, T.Class, static_cast<unsigned>(B.Id), Rdt, T.M);
				T.Age += Rdt;
				if (T.bHasLast && T.Age > 1.0 && Rdt > 1e-6)
				{
					++Out.Frames;
					const double Off = (P.FrontAxle - Now.FrontTarget.XY()).Length();
					Out.OffLine.push_back(Off);
					Out.WorstOffLine = std::max(Out.WorstOffLine, Off);
					Out.TowardsCentre.push_back((P.FrontAxle - Now.FrontTarget.XY()).Dot(Now.Tangent.Right()));
					const Vec2 Move = P.Centre.XY() - T.Last.Centre.XY();
					if (T.bHasMove && Rdt > 0.004)
					{
						const double Second = (Move * (1.0 / Rdt) - T.LastMove).Length() * RenderDt * RenderDt * 60.0; // as at 60 Hz
						if (Second > 0.02 && ++Out.Jerks == 1) Out.FirstJerk = T.Type->Name + " id " + Show(B.Id) + " at t " + Show(Tr) + ": " + Show(Second * 100.0) + " cm";
						Out.WorstJerk = std::max(Out.WorstJerk, Second);
					}
					T.LastMove = Move * (1.0 / Rdt);
					T.bHasMove = Rdt > 0.004;
					const Vec2 RearMove = P.RearAxle - T.Last.RearAxle; // the rear axle never slides sideways (the middle of a turning car does, a little)
					const double Expect = std::fabs(P.Speed) * Rdt;
					const double Jump = Move.Length() - Expect;
					if (Jump > 0.10)
					{
						++Out.Teleports;
						if (Out.FirstTeleport.empty()) Out.FirstTeleport = T.Type->Name + " id " + Show(B.Id) + " at t " + Show(Tr) + ": " + Show(Move.Length()) + " m in a frame at " + Show(P.Speed) + " m/s";
					}
					Out.WorstTeleport = std::max(Out.WorstTeleport, Jump);
					if (std::fabs(P.Speed) > 3.0 && RearMove.Length() > 1e-6)
					{
						const double Crab = std::fabs(Wrap(std::atan2(RearMove.Y, RearMove.X) - std::atan2(P.Forward.Y, P.Forward.X)));
						Out.Crab.push_back(std::min(Crab, Pi - Crab) / Deg); // driving backwards is not crabbing
						const double YawRate = Wrap(P.Yaw - T.Last.Yaw) / Rdt;
						// over what the brain itself drives: the larger of the driver's own bend grip (a rash one corners harder on purpose) and the v^2 k
						// of the brain's own lane now (a bus that could not brake in time for a hairpin is the brain's business, not the drawing's)
						const Road& Rd = W.Net().RoadOf(B.RoadId);
						const double BrainLat = B.V * B.V * Rd.AbsCurvature(B.S) / Rd.LaneScale(B.S, B.D);
						Out.LatAcc.push_back(std::fabs(P.Speed * YawRate) - std::max(T.Type->ComfortLateral * B.Pers.Cornering, BrainLat));
					}
					const double SteerRate = std::fabs(P.Steer - T.Last.Steer) / Rdt / Deg;
					Out.SteerRate.push_back(SteerRate - 1.15 * T.Class.SteerRateDeg); // the class rates are design values (TRAFFIC_MOTION_REFERENCE.md: no source): 15 % of room
					if (std::fabs(P.Steer) > T.Class.MaxSteerDeg * Deg + 1e-6) ++Out.OverLock;
					if (T.StandFor > 1.0)
					{
						const double Creep = Move.Length() / Rdt;
						Out.WorstCreep = std::max(Out.WorstCreep, Creep);
						if (Creep > 0.02) ++Out.Creeping;
					}
				}
				T.Last = P;
				T.bHasLast = true;
			}
		}
	}

	/** Mixed traffic on a graph for Seconds, a vehicle every 3.5 s at one of its open road ends in turn, drawn by the given clock. */
	Metrics RecordTraffic(RoadGraph Graph, double Seconds, RenderClock Clock = RenderClock())
	{
		WorldRig R(std::move(Graph));
		const char* Types[] = { "Hatchback", "SUV", "Hill bus", "Goods truck", "Motorbike", "Mini truck", "Auto-rickshaw", "People carrier", "Lorry", "Scooter" };
		struct End { int Road; int Dir; double S; };
		std::vector<End> Ends;
		for (int Rd = 0; Rd < R.Net.GraphRoadCount(); ++Rd)
		{
			const double Len = R.Net.RoadOf(Rd).Length();
			Ends.push_back({ Rd, 1, 5.0 });
			Ends.push_back({ Rd, -1, Len - 5.0 });
		}
		std::map<int, Track> Tracks;
		Metrics Out;
		Rng Random(20261027);
		for (int Step = 0; Step < static_cast<int>(Seconds / SimDt); ++Step)
		{
			if (Step % 70 == 0)
			{
				const End& E = Ends[static_cast<size_t>(Step / 70) % Ends.size()];
				const char* Name = Types[Random.NextU32() % 10u];
				R.W.Spawn(E.Road, E.Dir, E.S, R.Type(Name), R.Pers(Random.NextDouble() < 0.2 ? "Rash" : "Normal"), 8.0);
			}
			R.W.Step(SimDt);
			RenderTick(R.W, Tracks, Out, Clock);
		}
		return Out;
	}

	/** The checks every recording must pass (Docs/Research/TRAFFIC_MOTION_REFERENCE.md). */
	void CheckDrivesLikeVehicles(const Metrics& M, const std::string& What)
	{
		HTS_CHECK_MSG(M.Frames > 1000, What + ": " + Show(M.Frames) + " frames");
		const double Crab99 = Percentile(M.Crab, 0.99), Steer99 = Percentile(M.SteerRate, 0.99), Lat99 = Percentile(M.LatAcc, 0.99), Off99 = Percentile(M.OffLine, 0.99);
		std::printf("    %s: %d vehicles, %d frames: crab p99 %.2f deg, steer rate p99 %+.1f deg/s over the class limit, lateral p99 %+.2f m/s2 over comfort, off the brain's line p99 %.2f m (worst %.2f, towards the centre p99 %.2f), %d teleports (worst %.3f m), %d over lock, %d creeping frames\n",
			What.c_str(), M.Vehicles, M.Frames, Crab99, Steer99, Lat99, Off99, M.WorstOffLine, Percentile(M.TowardsCentre, 0.99), M.Teleports, M.WorstTeleport, M.OverLock, M.Creeping);
		HTS_CHECK_MSG(Crab99 < 3.0, What + ": crab angle p99 " + Show(Crab99) + " deg");
		HTS_CHECK_MSG(Steer99 < 0.0, What + ": steer rate p99 " + Show(Steer99) + " deg/s over the class rate + 15 %");
		HTS_CHECK_MSG(M.OverLock == 0, What + ": " + Show(M.OverLock) + " frames past the lock");
		// 0.8 m/s2 above what the brain drives keeps every car inside the 2-4 m/s2 comfortable band (comfort 2.4-2.6 + 0.8)
	HTS_CHECK_MSG(Lat99 < 0.8, What + ": lateral acceleration p99 " + Show(Lat99) + " m/s2 over the driver's own comfort value");
		HTS_CHECK_MSG(M.Teleports == 0, What + ": " + Show(M.Teleports) + " teleport frames, first: " + M.FirstTeleport);
		HTS_CHECK_MSG(M.Jerks == 0, What + ": " + Show(M.Jerks) + " frames with a jolt (second difference over 2 cm at 60 Hz), first: " + M.FirstJerk);
		HTS_CHECK_MSG(M.Creeping == 0, What + ": " + Show(M.Creeping) + " frames creeping at standstill, worst " + Show(M.WorstCreep) + " m/s");
		// what the player sees is where the other drivers think the vehicle is: the wander and the bend lines are a few tenths of a metre,
		// and nothing ever drifts off by more than the glide's first metre and a bit
		const double Centre99 = Percentile(M.TowardsCentre, 0.99);
	HTS_CHECK_MSG(Off99 < 0.8 && M.WorstOffLine < 1.8, What + ": off the brain's line p99 " + Show(Off99) + " m, worst " + Show(M.WorstOffLine) + " m");
	HTS_CHECK_MSG(Centre99 < 0.3, What + ": towards the centre line p99 " + Show(Centre99) + " m");
	}
}

HTS_TEST(Motion_FiveMinutesOfHillTrafficDriveLikeVehicles)
{
	const Metrics M = RecordTraffic(HillRoad(), 300.0);
	HTS_REQUIRE(M.Vehicles >= 30);
	CheckDrivesLikeVehicles(M, "hill road, 5 min, 60 Hz");
}

HTS_TEST(Motion_TurningThroughAJunctionNeverJumps)
{
	// a T junction: vehicles turn off and on through the pad's connector paths (a road change for the brain every time)
	CheckDrivesLikeVehicles(RecordTraffic(MakeTJunction(), 150.0), "T junction, 2.5 min");
	CheckDrivesLikeVehicles(RecordTraffic(MakeYJunction(), 150.0), "Y junction, 2.5 min");
}

HTS_TEST(Motion_AnyFrameRateAndAHitchLookTheSame)
{
	// break test: 30 and 144 Hz, and a 60 Hz game with a 100 ms hitch every 10 s (a level streaming in, a shader compiling)
	RenderClock C30, C144, Hitch;
	C30.FrameDt = [](int) { return 1.0 / 30.0; };
	C144.FrameDt = [](int) { return 1.0 / 144.0; };
	Hitch.FrameDt = [](int F) { return F % 600 == 599 ? 0.1 : RenderDt; };
	CheckDrivesLikeVehicles(RecordTraffic(HillRoad(), 120.0, C30), "hill road at 30 Hz");
	CheckDrivesLikeVehicles(RecordTraffic(HillRoad(), 120.0, C144), "hill road at 144 Hz");
	CheckDrivesLikeVehicles(RecordTraffic(HillRoad(), 120.0, Hitch), "hill road with a 100 ms hitch every 10 s");
}

namespace
{
	/** A single vehicle drives the hill road from its start at a steady speed; returns its drawn frames (60 Hz). */
	std::vector<ShownPose> DriveAlone(const char* TypeName, double Speed, double Seconds, std::vector<BrainSample>* Samples = nullptr)
	{
		WorldRig R(HillRoad());
		const int Id = R.W.Spawn(0, 1, 5.0, R.Type(TypeName), R.Pers("Normal"), Speed);
		std::vector<ShownPose> Out;
		if (Id <= 0) return Out;
		MotionState M;
		BrainSample Prev, Cur;
		const WorldVehicle* V0 = R.W.Find(Id);
		const MotionClass C = MotionClassOf(*V0->Brain.Type);
		const double L = 1.2 * V0->Brain.HalfLen();
		for (int Step = 0; Step < static_cast<int>(Seconds / SimDt); ++Step)
		{
			R.W.Step(SimDt);
			const WorldVehicle* V = R.W.Find(Id);
			if (V == nullptr) break;
			Prev = Cur;
			Cur = SampleOf(R.W, *V);
			if (!Prev.bValid) Prev = OneStepBefore(Cur, SimDt);
			LinkSamples(Prev, Cur);
			if (Samples) Samples->push_back(Cur);
			for (int K = 1; K <= 3; ++K) Out.push_back(MotionStep(Interpolate(Prev, Cur, R.W.Now() - SimDt + K * RenderDt), L, C, static_cast<unsigned>(Id), RenderDt, M));
		}
		return Out;
	}
}

HTS_TEST(Motion_ABusSwingsWideOnAHairpinItsRearRunsInside)
{
	// off-tracking: the rear axle runs inside the front one, R - sqrt(R^2 - L^2) (sum of squares, SAE). On the 12 m hairpin a hill bus
	// (wheelbase 6.6 m here) off-tracks about 1.9 m
	const std::vector<ShownPose> F = DriveAlone("Hill bus", 5.0, 60.0);
	HTS_REQUIRE(F.size() > 100);
	const Vec2 Centre(120.0, 12.0);
	double Worst = 0.0, FrontR = 0.0;
	for (const ShownPose& P : F)
	{
		if (P.FrontAxle.X < 121.0 || P.FrontAxle.Y > 25.0) continue; // in the 12 m hairpin (not the gentle bend at the far end)
		const double Rf = (P.FrontAxle - Centre).Length(), Rr = (P.RearAxle - Centre).Length();
		if (Rf - Rr > Worst) { Worst = Rf - Rr; FrontR = Rf; }
	}
	const double L = 1.2 * 11.0 * 0.5;
	const double Theory = FrontR - std::sqrt(std::max(0.0, FrontR * FrontR - L * L));
	HTS_CHECK_MSG(Worst > 0.6 * Theory && Worst < 1.3 * Theory, "off-tracking " + Show(Worst) + " m, theory " + Show(Theory) + " m at a front radius of " + Show(FrontR) + " m");
}

HTS_TEST(Motion_TheFrontWheelsTurnBeforeTheBodyDoes)
{
	// steering leads: a driver starts turning the wheel before the bend, so the front wheels are past 1.5 degrees before the front axle
	// reaches the start of the first hairpin (x 120 m), and the body has turned less than the wheels then
	const std::vector<ShownPose> F = DriveAlone("Hatchback", 8.0, 30.0);
	HTS_REQUIRE(F.size() > 100);
	int SteerAt = -1;
	for (size_t I = 1; I < F.size() && SteerAt < 0; ++I)
		if (F[I].FrontAxle.X > 60.0 && F[I].Steer > 1.5 * Deg) SteerAt = static_cast<int>(I); // past the start (spawn) on the straight; the hairpin turns the heading-growing way
	HTS_REQUIRE(SteerAt > 0);
	const ShownPose& At = F[static_cast<size_t>(SteerAt)];
	HTS_CHECK_MSG(At.FrontAxle.X < 120.0, "the wheels only turned with the front axle at x " + Show(At.FrontAxle.X) + " m, in the bend");
	HTS_CHECK_MSG(Wrap(At.Yaw) < At.Steer, "the body had turned " + Show(Wrap(At.Yaw) / Deg) + " deg, more than the wheels (" + Show(At.Steer / Deg) + ")");
}

HTS_TEST(Motion_ACarChangingLanesPointsWhereItGoes)
{
	// a car overtaking a crawling roller on the straight: its body yaws into the move (no sideways slide)
	WorldRig R(HillRoad(4.0));
	const int Slow = R.W.Spawn(0, 1, 60.0, R.Type("Road roller"), R.Pers("Normal"), 2.0);
	const int Car = R.W.Spawn(0, 1, 10.0, R.Type("Hatchback"), R.Pers("Rash"), 12.0);
	HTS_REQUIRE(Slow > 0 && Car > 0);
	MotionState M;
	BrainSample Prev, Cur;
	ShownPose Last;
	bool bHas = false;
	double MaxYawOff = 0.0, MaxCrab = 0.0, MaxD = 0.0;
	for (int Step = 0; Step < 400; ++Step)
	{
		R.W.Step(SimDt);
		const WorldVehicle* V = R.W.Find(Car);
		if (V == nullptr || V->Brain.S > 115.0) break;
		MaxD = std::max(MaxD, std::fabs(V->Brain.D - R.W.Find(Slow)->Brain.D));
		Prev = Cur;
		Cur = SampleOf(R.W, *V);
		if (!Prev.bValid) Prev = OneStepBefore(Cur, SimDt);
		LinkSamples(Prev, Cur);
		for (int K = 1; K <= 3; ++K)
		{
			const ShownPose P = MotionStep(Interpolate(Prev, Cur, R.W.Now() - SimDt + K * RenderDt), 1.2 * 1.9, MotionClassOf(*V->Brain.Type), 7u, RenderDt, M);
			if (bHas && P.Speed > 3.0)
			{
				const Vec2 Move = P.RearAxle - Last.RearAxle;
				MaxYawOff = std::max(MaxYawOff, std::fabs(Wrap(P.Yaw - 0.0)) / Deg);
				MaxCrab = std::max(MaxCrab, std::fabs(Wrap(std::atan2(Move.Y, Move.X) - P.Yaw)) / Deg);
			}
			Last = P;
			bHas = true;
		}
	}
	HTS_CHECK_MSG(MaxD > 1.5, "the car never moved out to pass (" + Show(MaxD) + " m beside the roller)");
	HTS_REQUIRE(MaxD > 1.5);
	HTS_CHECK_MSG(MaxYawOff > 1.5, "the body never yawed into the lane change: " + Show(MaxYawOff) + " deg");
	HTS_CHECK_MSG(MaxCrab < 2.5, "it slid sideways: crab " + Show(MaxCrab) + " deg");
}

HTS_TEST(Motion_TheBodyDivesUnderBrakingAndRollsOutOfABend)
{
	const MotionClass C = MotionClassOf(VehicleType()); // a car's springs
	// braking at 3 m/s2 on a straight, held: the nose goes down by about PitchDegPerG x 0.31 g
	{
		MotionState M;
		BrainSample S;
		S.bValid = true;
		S.Tangent = Vec2(1.0, 0.0);
		S.Speed = 15.0;
		S.Accel = -3.0;
		ShownPose P;
		for (int I = 0; I < 180; ++I)
		{
			S.FrontTarget = Vec3(S.Speed * I * RenderDt, 0.0, 0.0);
			S.Time = I * RenderDt;
			P = MotionStep(S, 2.5, C, 1u, RenderDt, M);
		}
		const double Want = -C.PitchDegPerG * 3.0 / G;
		HTS_CHECK_MSG(P.Pitch / Deg < 0.0 && std::fabs(P.Pitch / Deg - Want) < 0.4 * std::fabs(Want), "pitch " + Show(P.Pitch / Deg) + " deg, wanted about " + Show(Want));
	}
	// a steady right-hand bend (yaw growing): the body rolls out of it, about RollDegPerG x a_lat / g
	{
		const std::vector<ShownPose> F = DriveAlone("Hatchback", 6.0, 40.0);
		double Roll = 0.0, Lat = 0.0;
		for (size_t I = 1; I < F.size(); ++I)
		{
			const double YawRate = Wrap(F[I].Yaw - F[I - 1].Yaw) / RenderDt;
			if (std::fabs(YawRate) * F[I].Speed > std::fabs(Lat)) { Lat = YawRate * F[I].Speed; Roll = F[I].Roll; }
		}
		HTS_REQUIRE(std::fabs(Lat) > 1.0);
		HTS_CHECK_MSG(Roll * Lat < 0.0, "the body rolled into the bend: roll " + Show(Roll / Deg) + " deg at lateral " + Show(Lat) + " m/s2");
		HTS_CHECK_MSG(std::fabs(Roll / Deg) < 1.6 * C.RollDegPerG * std::fabs(Lat) / G && std::fabs(Roll / Deg) > 0.4 * C.RollDegPerG * std::fabs(Lat) / G,
			"roll " + Show(Roll / Deg) + " deg for " + Show(Lat) + " m/s2 (gradient " + Show(C.RollDegPerG) + " deg/g)");
	}
}

HTS_TEST(Motion_EachBodyPitchesAtItsMeasuredRideFrequency)
{
	// TRAFFIC_MOTION_REFERENCE.md 5: street cars ride at 1.0-1.5 Hz; a coach's body bounces and pitches at 1.75-1.88 Hz laden and
	// 2.40-2.65 Hz empty (measured in stop-braking trials). The brakes go on at once; the time to the nose's first lowest point is half
	// a damped period, so the frequency the body really shows is 1 / (2 t sqrt(1 - zeta^2))
	struct Band { VehicleCategory Kind; double Lo, Hi; };
	for (const Band& B : { Band{ VehicleCategory::Hatchback, 1.0, 1.5 }, Band{ VehicleCategory::Suv, 1.0, 1.5 }, Band{ VehicleCategory::Mpv, 1.0, 1.5 },
		Band{ VehicleCategory::Bus, 1.75, 2.65 }, Band{ VehicleCategory::Truck, 1.75, 2.65 }, Band{ VehicleCategory::Tanker, 1.75, 2.65 } })
	{
		VehicleType T;
		T.Category = B.Kind;
		const MotionClass C = MotionClassOf(T);
		MotionState M;
		BrainSample S;
		S.bValid = true;
		S.Tangent = Vec2(1.0, 0.0);
		S.Speed = 15.0;
		double Lowest = 0.0, When = -1.0;
		for (int I = 0; I < 240; ++I)
		{
			S.Accel = I < 10 ? 0.0 : -3.0;
			S.FrontTarget = Vec3(S.Speed * I * RenderDt, 0.0, 0.0);
			S.Time = I * RenderDt;
			const ShownPose P = MotionStep(S, 2.5, C, 1u, RenderDt, M);
			if (P.Pitch < Lowest) { Lowest = P.Pitch; When = (I - 10) * RenderDt; }
		}
		HTS_REQUIRE(When > 0.0);
		const double Shown = 1.0 / (2.0 * When * std::sqrt(1.0 - C.Damping * C.Damping));
		HTS_CHECK_MSG(Shown >= B.Lo * 0.95 && Shown <= B.Hi * 1.05, "category " + Show(static_cast<int>(B.Kind)) + ": the body pitches at " + Show(Shown) + " Hz, measured "
			+ Show(B.Lo) + "-" + Show(B.Hi) + " Hz");
	}
}

HTS_TEST(Motion_ABikeLeansIntoTheBend)
{
	// the lateral acceleration a rider leans for is the bend's, not one frame's: averaged over half a second
	const std::vector<ShownPose> F = DriveAlone("Motorbike", 8.0, 40.0);
	HTS_REQUIRE(F.size() > 100);
	double Lean = 0.0, Lat = 0.0;
	for (size_t I = 31; I < F.size(); ++I)
	{
		const double A = Wrap(F[I].Yaw - F[I - 30].Yaw) / (30.0 * RenderDt) * F[I].Speed;
		if (std::fabs(A) > std::fabs(Lat)) { Lat = A; Lean = F[I].Lean; }
	}
	HTS_REQUIRE(std::fabs(Lat) > 1.0);
	const double Want = std::atan(std::fabs(Lat) / G);
	HTS_CHECK_MSG(Lean * Lat > 0.0, "the bike leaned out of the bend");
	HTS_CHECK_MSG(std::fabs(std::fabs(Lean) - Want) < 0.35 * Want, "lean " + Show(Lean / Deg) + " deg, atan(a/g) " + Show(Want / Deg) + " deg");
	for (const ShownPose& P : F) HTS_CHECK(std::fabs(P.Roll) < 1e-9); // a bike leans, it does not roll on springs
}

HTS_TEST(Motion_ACruisingCarWandersALittleAndOnlyWhileCruising)
{
	// SDLP about 0.2-0.3 m in normal driving: a slow sideways wander while cruising; none at all while the brain does anything else
	MotionState M;
	MotionClass C = MotionClassOf(VehicleType());
	BrainSample S;
	S.bValid = true;
	S.Tangent = Vec2(1.0, 0.0);
	S.Speed = 14.0;
	S.bCruising = true;
	double Sum = 0.0, Sum2 = 0.0, MaxStep = 0.0, Last = 0.0;
	const int N = 60 * 120;
	for (int I = 0; I < N; ++I)
	{
		S.FrontTarget = Vec3(S.Speed * I * RenderDt, 0.0, 0.0);
		S.Time = I * RenderDt;
		const ShownPose P = MotionStep(S, 2.5, C, 42u, RenderDt, M);
		const double Y = P.FrontAxle.Y;
		Sum += Y;
		Sum2 += Y * Y;
		if (I > 0) MaxStep = std::max(MaxStep, std::fabs(Y - Last));
		Last = Y;
	}
	const double Sd = std::sqrt(std::max(0.0, Sum2 / N - (Sum / N) * (Sum / N)));
	HTS_CHECK_MSG(Sd > 0.05 && Sd < 0.3, "wander SD " + Show(Sd) + " m");
	HTS_CHECK_MSG(MaxStep < 0.01, "the wander jumps " + Show(MaxStep) + " m in a frame");
	// the brain starts a manoeuvre: the wander fades out within 2 s and stays out
	S.bCruising = false;
	double After = 0.0;
	for (int I = N; I < N + 60 * 6; ++I)
	{
		S.FrontTarget = Vec3(S.Speed * I * RenderDt, 0.0, 0.0);
		S.Time = I * RenderDt;
		const ShownPose P = MotionStep(S, 2.5, C, 42u, RenderDt, M);
		if (I > N + 120) After = std::max(After, std::fabs(P.FrontAxle.Y));
	}
	HTS_CHECK_MSG(After < 0.01, "still " + Show(After) + " m off the brain's line 2 s into a manoeuvre");
}

HTS_TEST(Motion_BadInputNeverBreaksIt)
{
	MotionState M;
	const MotionClass C;
	BrainSample S;
	S.bValid = true;
	S.Tangent = Vec2(1.0, 0.0);
	for (const double Bad : { NoValue, 1.0e12, -1.0e12 })
	{
		S.FrontTarget = Vec3(Bad, 0.0, 0.0);
		S.Speed = Bad;
		const ShownPose P = MotionStep(S, 2.5, C, 1u, RenderDt, M);
		HTS_CHECK(IsFinite(P.Yaw) && IsFinite(P.Steer) && IsFinite(P.Pitch) && IsFinite(P.Roll));
	}
	S.FrontTarget = Vec3(0.0, 0.0, 0.0);
	S.Speed = 5.0;
	for (const double Dt : { 0.0, -1.0, 10.0, NoValue })
	{
		const ShownPose P = MotionStep(S, 2.5, C, 1u, Dt, M);
		HTS_CHECK(IsFinite(P.Centre.X) && IsFinite(P.Yaw));
	}
	const ShownPose P = MotionStep(S, 0.0, C, 1u, RenderDt, M); // no wheelbase (a broken type)
	HTS_CHECK(IsFinite(P.Yaw));
	BrainSample A = S, B = S;
	A.Time = B.Time = 3.0; // two samples at the same time
	HTS_CHECK(IsFinite(Interpolate(A, B, 3.0).FrontTarget.X));
}

HTS_TEST(Motion_ReversingRoundABendNeverSlidesSideways)
{
	// break test: the brain backs a car 20 m round a bend of 15 m radius (a yield in a hairpin): the rear leads, never slides sideways,
	// the front stays on the brain's line, the wheels point the way a reversing car's do
	MotionState M;
	const MotionClass C;
	const double R0 = 15.0, L = 2.5;
	double WorstOff = 0.0, WorstCrab = 0.0;
	ShownPose Last;
	for (int I = 0; I <= 60 * 8; ++I)
	{
		const double Along = 20.0 - 2.5 * I * RenderDt;            // backing up at 2.5 m/s, from 20 m round the bend to its start
		const double A = Along / R0;
		BrainSample S;
		S.bValid = true;
		S.FrontTarget = Vec3(R0 * std::sin(A), R0 - R0 * std::cos(A), 0.0); // a bend to the right (the heading grows)
		S.Tangent = Vec2(std::cos(A), std::sin(A));                // the way it faces (it drives backwards)
		S.Curvature = 1.0 / R0;
		S.Speed = -2.5;
		S.Time = I * RenderDt;
		const ShownPose P = MotionStep(S, L, C, 3u, RenderDt, M);
		if (I > 30)
		{
			WorstOff = std::max(WorstOff, (P.FrontAxle - S.FrontTarget.XY()).Length());
			const Vec2 RearMove = P.RearAxle - Last.RearAxle;
			const double Crab = std::fabs(Wrap(std::atan2(RearMove.Y, RearMove.X) - P.Yaw));
			WorstCrab = std::max(WorstCrab, std::min(Crab, Pi - Crab) / Deg);
			HTS_CHECK(std::fabs(P.Steer) <= C.MaxSteerDeg * Deg + 1e-9);
		}
		Last = P;
	}
	HTS_CHECK_MSG(WorstOff < 0.05, "the front axle left the brain's line by " + Show(WorstOff) + " m while reversing");
	HTS_CHECK_MSG(WorstCrab < 1.0, "the rear slid sideways while reversing: " + Show(WorstCrab) + " deg");
}

HTS_TEST(Motion_TheSampleUsesTheDrawnModelsOwnAxles)
{
	// the engine draws a catalogue model whose front axle is where its hubs are, not at 0.6 half lengths: the sample takes that offset
	// (and the model's wheelbase for the smoothing); without them it keeps the brain's own figures
	WorldRig R(HillRoad());
	const int Id = R.W.Spawn(0, 1, 40.0, R.Type("Hatchback"), R.Pers("Normal"), 0.0);
	HTS_REQUIRE(Id > 0);
	R.W.Step(SimDt);
	const WorldVehicle* V = R.W.Find(Id);
	HTS_REQUIRE(V != nullptr);
	const Vec3 Centre = R.Net.RoadOf(0).Pos(V->Brain.S, V->Brain.D);
	const BrainSample Own = SampleOf(R.W, *V);
	const BrainSample Model = SampleOf(R.W, *V, 1.35, 2.45);
	HTS_CHECK_NEAR(Own.FrontTarget.X - Centre.X, 0.6 * V->Brain.HalfLen(), 0.02);
	HTS_CHECK_NEAR(Model.FrontTarget.X - Centre.X, 1.35, 0.02);
	HTS_CHECK_NEAR(Model.FrontTarget.Y, Centre.Y, 0.02);
	const BrainSample Broken = SampleOf(R.W, *V, NoValue, -3.0); // nonsense from a broken model: the brain's figures
	HTS_CHECK_NEAR(Broken.FrontTarget.X - Centre.X, 0.6 * V->Brain.HalfLen(), 0.02);
}

HTS_TEST(Motion_ALateRoutePickIsNoJolt)
{
	// regression (editor test, 2026-10-27, vehicle 320): the brain picked its connector 5 m before the road's end, and the line ahead of
	// it moved 0.55 m sideways between two ticks. No vehicle drives that in a frame: the shown car must never jolt (second difference
	// over 2 cm), and it is back on the line within 1.5 s
	MotionState M;
	const MotionClass C;
	BrainSample Prev, Cur;
	Vec2 LastMove;
	double WorstSecond = 0.0, OffAfter = 0.0;
	ShownPose Last;
	for (int Tick = 0; Tick < 100; ++Tick)
	{
		const double T = Tick * SimDt;
		Prev = Cur;
		Cur = BrainSample();
		Cur.bValid = true;
		Cur.Tangent = Vec2(1.0, 0.0);
		Cur.Speed = 6.0;
		Cur.Time = T;
		Cur.FrontTarget = Vec3(6.0 * T, Tick >= 40 ? 0.55 : 0.0, 0.0);
		if (!Prev.bValid) Prev = OneStepBefore(Cur, SimDt);
		LinkSamples(Prev, Cur);
		for (int K = 1; K <= 3; ++K)
		{
			const BrainSample S = Interpolate(Prev, Cur, T - SimDt + K * RenderDt);
			const ShownPose P = MotionStep(S, 2.5, C, 1u, RenderDt, M);
			const Vec2 Move = P.FrontAxle - Last.FrontAxle;
			if (Tick > 2) WorstSecond = std::max(WorstSecond, (Move - LastMove).Length());
			if (Tick > 70) OffAfter = std::max(OffAfter, (P.FrontAxle - S.FrontTarget.XY()).Length());
			LastMove = Move;
			Last = P;
		}
	}
	HTS_CHECK_MSG(WorstSecond < 0.02, "a jolt of " + Show(WorstSecond * 100.0) + " cm in a frame");
	HTS_CHECK_MSG(OffAfter < 0.05, "still " + Show(OffAfter) + " m off the line 1.5 s after the jump");
}

namespace
{
	RoadGraph LongStraight(double Length = 800.0)
	{
		GraphRoad R = StraightRoad(Vec2(0.0, 0.0), 0.0, Length, 2.0);
		SetDefaults(R, 1, "Straight", 4, 60.0);
		SetCrossSection(R, 3.5, 0.5, 0.5);
		RoadGraph Gr;
		Gr.Version = 1;
		Gr.Region = "straight";
		Gr.Run = "t";
		Gr.DriveSide = "left";
		Gr.Roads = { R };
		AddComponentOfAllRoads(Gr, true);
		return Gr;
	}
}

HTS_TEST(Debug_TheBrainsJerkMeasured)
{
	// a measurement, not a pass mark: TRAFFIC_MOTION_REFERENCE.md 1 puts comfort at about 1-2 m/s3 (3 "small"); the brain changes its
	// acceleration at up to 6 m/s3 up and 14 m/s3 down (HtsDriver, the jerk limit). Lowering those from outside broke the brain's own
	// guarantees (the stop gap behind the truck, the guard's creep, two junction soaks: 2026-10-27), so that is the brain's retuning, the
	// hill session's; this prints where it stands (run_tests.bat --filter Debug_TheBrainsJerkMeasured --set jerk=1)
	if (HtsTest::Setting("jerk").empty()) return; // only when asked for
	{
		WorldRig R(LongStraight());
		const int Car = R.W.Spawn(0, 1, 20.0, R.Type("Hatchback"), R.Pers("Normal"), 3.0);
		const int Slow = R.W.Spawn(0, 1, 260.0, R.Type("Road roller"), R.Pers("Normal"), 2.5);
		HTS_REQUIRE(Car > 0 && Slow > 0);
		double LastA = R.W.Find(Car)->Brain.LastA, WorstUp = 0.0, WorstDown = 0.0, Hardest = 0.0;
		for (int Step = 0; Step < 900; ++Step) // 45 s
		{
			R.W.Step(SimDt);
			const WorldVehicle* V = R.W.Find(Car);
			if (V == nullptr) break;
			const double Rate = (V->Brain.LastA - LastA) / SimDt;
			if (LastA >= 0.0) WorstUp = std::max(WorstUp, Rate);                                               // onto the throttle
			if (V->Brain.LastA >= -V->Brain.Type->ComfortBrake) WorstDown = std::max(WorstDown, -Rate);       // onto the brakes, within comfort
			Hardest = std::min(Hardest, V->Brain.LastA);
			LastA = V->Brain.LastA;
		}
		std::printf("    the brain's jerk in normal driving: up %.1f m/s3, down (within comfort) %.1f m/s3, hardest braking %.2f m/s2 (reference: 1-2, 3 small)\n", WorstUp, WorstDown, Hardest);
	}
}

HTS_TEST(Motion_AnEmergencyStopStillBitesAtOnce)
{
	// a body suddenly 25 m ahead at 15 m/s: the brakes bite at once (over 5 m/s2 within half a second) and it is not hit
	{
		WorldRig R(LongStraight());
		const int Car = R.W.Spawn(0, 1, 50.0, R.Type("Hatchback"), R.Pers("Normal"), 15.0);
		HTS_REQUIRE(Car > 0);
		R.Run(1.0);
		const WorldVehicle* V = R.W.Find(Car);
		HTS_REQUIRE(V != nullptr);
		Body Obstacle;
		Obstacle.Road = 0;
		Obstacle.S = V->Brain.S + 25.0 + V->Brain.HalfLen() + 2.0;
		Obstacle.D = V->Brain.D;
		Obstacle.Dir = 1;
		Obstacle.HalfLen = 2.0;
		Obstacle.HalfWidth = 1.0;
		R.W.AddObstacle(Obstacle);
		double Hardest = 0.0;
		for (int Step = 0; Step < 200; ++Step)
		{
			R.W.Step(SimDt);
			const WorldVehicle* C = R.W.Find(Car);
			if (C == nullptr) break;
			if (Step < 10) Hardest = std::min(Hardest, C->Brain.LastA);
		}
		HTS_CHECK_MSG(Hardest < -5.0, "an emergency only braked " + Show(Hardest) + " m/s2 within half a second");
		HTS_CHECK_EQ(R.W.Stats().Contacts, 0);
	}
}

HTS_TEST(Motion_TheSampleCarriesTheRoadsOwnGrade)
{
	// the drawing checks each wheel's trace against the core's own road (Hts::FitWheels): it needs the road's height at the front axle and its
	// grade the way the vehicle drives (up a 12 % climb: + 0.12; the same road the other way: - 0.12), between two samples too
	GraphRoad Climb = StraightRoad(Vec2(0.0, 0.0), 0.0, 200.0, 2.0, 0.12);
	SetDefaults(Climb, 1, "Climb", 4, 40.0);
	SetCrossSection(Climb, 3.5, 0.5, 0.5);
	RoadGraph Gr;
	Gr.Version = 1;
	Gr.Region = "climb";
	Gr.Run = "t";
	Gr.DriveSide = "left";
	Gr.Roads = { Climb };
	AddComponentOfAllRoads(Gr, true);
	WorldRig R(std::move(Gr));
	const int Up = R.W.Spawn(0, 1, 60.0, R.Type("Hatchback"), R.Pers("Normal"), 0.0);
	const int Down = R.W.Spawn(0, -1, 140.0, R.Type("Hatchback"), R.Pers("Normal"), 0.0);
	HTS_REQUIRE(Up > 0 && Down > 0);
	R.W.Step(SimDt);
	const WorldVehicle* VU = R.W.Find(Up);
	const WorldVehicle* VD = R.W.Find(Down);
	HTS_REQUIRE(VU != nullptr && VD != nullptr);
	const BrainSample SU = SampleOf(R.W, *VU, 1.35, 2.45), SD = SampleOf(R.W, *VD, 1.35, 2.45);
	HTS_CHECK_NEAR(SU.Grade, 0.12, 0.005);
	HTS_CHECK_NEAR(SD.Grade, -0.12, 0.005);
	HTS_CHECK_NEAR(SU.FrontTarget.Z, 0.12 * SU.FrontTarget.X, 0.03); // the front axle's own road height
	BrainSample A = SU, B = SU;
	A.Grade = 0.10; B.Grade = 0.14; B.Time = A.Time + 0.05; B.FrontTarget = Vec3(A.FrontTarget.X + 0.5, A.FrontTarget.Y, A.FrontTarget.Z + 0.06);
	HTS_CHECK_NEAR(Interpolate(A, B, A.Time + 0.025).Grade, 0.12, 1e-9);
	HTS_CHECK_NEAR(OneStepBefore(SU, 0.05).Grade, SU.Grade, 1e-12);
}

namespace
{
	bool ReadWholeFile(const std::string& Path, std::string& Out)
	{
		std::FILE* F = std::fopen(Path.c_str(), "rb");
		if (!F) return false;
		char Buf[65536];
		size_t N;
		while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Out.append(Buf, N);
		std::fclose(F);
		return true;
	}
}

/** The editor's Hts.Traffic.TrafficMovesSmoothlyEveryFrame headless: the real graph, the scene of HtsTestSpawnAndRun (observer at x, y), the brain
 *  at 20 Hz and the motion layer drawn at 60 Hz as the subsystem draws it; lists every drawn front axle whose second difference passes 2 cm, with
 *  the roads it was on. --filter Debug_MotionJumps --set graph=<road_graph.json> [--set x=1237 --set y=4006 --set seconds=10 --set jump=0.02].
 *  Only when asked for (28 Oct: vehicle 43 at a junction mouth, the look-ahead crossing by the old hand-over rule after D81). */
HTS_TEST(Debug_MotionJumps)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::string Text;
	RoadGraph Graph;
	FaultList Faults;
	if (!ReadWholeFile(Path, Text) || !LoadRoadGraph(Text, Graph, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Network Net;
	FaultList NetFaults;
	Net.Build(Graph, NetworkOptions(), NetFaults);
	const Vec2 At(std::atof(HtsTest::Setting("x", "1237").c_str()), std::atof(HtsTest::Setting("y", "4006").c_str()));
	const double Seconds = std::atof(HtsTest::Setting("seconds", "10").c_str()), Jump = std::atof(HtsTest::Setting("jump", "0.02").c_str());
	TrafficWorld W;
	W.Init(Net, WorldParams());
	SpawnPlanner P;
	SpawnParams SP;
	SP.Profile.DensityScale = 1.5;
	SP.RingInner = SP.PrefillInner = 25.0;
	P.Init(Net, SP);
	const std::vector<SpawnObserver> Obs{ SpawnObserver{ At, Vec2(0.0, 0.0) } };
	P.Prefill(W, Obs);
	struct FTrack { BrainSample Prev, Cur; MotionState M; MotionClass C; Vec2 P1, P2; int N = 0; int Road = -1; };
	std::map<int, FTrack> Tracks;
	const double Step = 0.05, Frame = 1.0 / 60.0;
	const int Who = std::atoi(HtsTest::Setting("who", "-1").c_str());
	double Display = -1.0;
	int Jumps = 0, Measured = 0;
	for (int F = 0; F < static_cast<int>(Seconds * 60.0); ++F)
	{
		if (F % 3 == 0)
		{
			P.Update(W, Obs, Step);
			W.Step(Step);
			for (int I = 0; I < W.VehicleCount(); ++I)
			{
				const WorldVehicle& V = W.VehicleAt(I);
				if (V.bRemove || V.Brain.Type == nullptr) continue;
				FTrack& T = Tracks[V.Brain.Id];
				if (T.N == 0 && !T.Cur.bValid) T.C = MotionClassOf(*V.Brain.Type);
				T.Prev = T.Cur;
				T.Cur = SampleOf(W, V, 1.35, 2.45);
				if (V.Brain.Id == Who && T.Prev.bValid)
					std::printf("    step t %.2f road %d%s s %.2f d %.2f v %.2f: front target (%.2f, %.2f) moved %.3f m, speed says %.3f\n", W.Now(), V.Brain.RoadId, Net.IsConnectorRoad(V.Brain.RoadId) ? "p" : "", V.Brain.S, V.Brain.D, V.Brain.V,
						T.Cur.FrontTarget.X, T.Cur.FrontTarget.Y, (T.Cur.FrontTarget.XY() - T.Prev.FrontTarget.XY()).Length(), V.Brain.V * Step);
				if (!T.Prev.bValid) T.Prev = OneStepBefore(T.Cur, Step);
				LinkSamples(T.Prev, T.Cur);
			}
		}
		Display = Display < 0.0 ? W.Now() - Step : Clamp(Display + Frame, W.Now() - 2.0 * Step, W.Now());
		for (int I = 0; I < W.VehicleCount(); ++I)
		{
			const WorldVehicle& V = W.VehicleAt(I);
			auto It = Tracks.find(V.Brain.Id);
			if (V.bRemove || It == Tracks.end() || !It->second.Cur.bValid) continue;
			FTrack& T = It->second;
			const ShownPose S = MotionStep(Interpolate(T.Prev, T.Cur, Display), 2.45, T.C, static_cast<unsigned>(V.Brain.Id), Frame, T.M);
			if (T.N >= 2)
			{
				++Measured;
				const double Second = ((S.FrontAxle - T.P1) - (T.P1 - T.P2)).Length();
				if (Second > Jump && ++Jumps <= 30)
					std::printf("    frame %4d #%d %-12s %.1f cm: road %d%s -> road %d%s s %.1f d %.2f v %.2f\n", F, V.Brain.Id, V.Brain.Type->Name.c_str(), Second * 100.0, T.Road,
						Net.IsConnectorRoad(T.Road) ? "p" : "", V.Brain.RoadId, Net.IsConnectorRoad(V.Brain.RoadId) ? "p" : "", V.Brain.S, V.Brain.D, V.Brain.V);
			}
			T.P2 = T.P1;
			T.P1 = S.FrontAxle;
			T.Road = V.Brain.RoadId;
			++T.N;
		}
	}
	std::printf("    %d drawn frames measured, %d over %.0f cm\n", Measured, Jumps, Jump * 100.0);
}

namespace
{
	/** One vehicle on the hill road, drawn as the game draws it (UHtsTrafficSubsystem::Tick): a step runs on the worker and is joined a frame
	 *  later, at most three steps a frame, the drawing's own clock. OnFrame: the real time, the sample of this frame, what was drawn. */
	void DriveInGame(const char* TypeName, double Seconds, const std::function<double(double)>& FrameDt, const std::function<void(double, const BrainSample&, const ShownPose&)>& OnFrame)
	{
		WorldRig R(HillRoad());
		const int Id = R.W.Spawn(0, 1, 5.0, R.Type(TypeName), R.Pers("Normal"), 8.0);
		const WorldVehicle* V = R.W.Find(Id);
		HTS_REQUIRE(V != nullptr);
		const MotionClass C = MotionClassOf(*V->Brain.Type);
		const double L = 1.2 * V->Brain.HalfLen();
		MotionState M;
		BrainSample Prev, Cur;
		double Drawn = -1.0, Carry = 0.0;
		int Launched = 0;
		for (double T = 0.0; T < Seconds;)
		{
			const double Dt = FrameDt(T);
			T += Dt;
			for (int I = 0; I < Launched; ++I) R.W.Step(SimDt);
			V = R.W.Find(Id);
			if (V == nullptr) return;
			if (Launched > 0)
			{
				Prev = Cur;
				Cur = SampleOf(R.W, *V);
				if (!Prev.bValid) Prev = OneStepBefore(Cur, SimDt);
				LinkSamples(Prev, Cur);
			}
			Carry = std::min(Carry + std::min(Dt, 0.25), 3.0 * SimDt + 1e-9);
			for (Launched = 0; Carry >= SimDt - 1e-9 && Launched < 3; ++Launched) Carry = std::max(0.0, Carry - SimDt);
			Drawn = DrawTime(Drawn, R.W.Now(), SimDt, Dt);
			if (!Cur.bValid) continue;
			const BrainSample S = Interpolate(Prev, Cur, Drawn);
			OnFrame(T, S, MotionStep(S, L, C, static_cast<unsigned>(Id), Dt, M));
		}
	}
}

HTS_TEST(Motion_AHitchIsMadeUp)
{
	// regression (24 Dec, the scooter in the Kosi): after one long frame the drawing's clock stayed two steps behind, where nothing is kept to draw
	// from. Every vehicle stood still between steps and trailed the full 3 m for ever. 5 s after a hitch it is back where the brain has it
	for (const double Hz : { 30.0, 60.0, 106.0, 144.0 })
	{
		double Worst = 0.0;
		int Still = 0;
		Vec2 Last;
		DriveInGame("Scooter", 14.0, [Hz](double T) { return T > 2.0 && T < 2.0 + 1.0 / Hz ? 0.4 : 1.0 / Hz; }, [&](double T, const BrainSample& S, const ShownPose& P)
		{
			if (T > 8.0)
			{
				Worst = std::max(Worst, (P.FrontAxle - S.FrontTarget.XY()).Length());
				if (S.Speed > 1.0 && (S.FrontTarget.XY() - Last).Length() < 1e-6) ++Still;
			}
			Last = S.FrontTarget.XY();
		});
		HTS_CHECK_MSG(Worst < 0.7, Show(Hz) + " Hz: still " + Show(Worst) + " m off 6 s after a hitch");
		HTS_CHECK_MSG(Still == 0, Show(Hz) + " Hz: the line stood still in " + Show(Still) + " frames of a moving vehicle");
	}
}

HTS_TEST(Motion_BehindInABendIsNeverBeside)
{
	// a hitch every second right through the hairpins (a level streaming in): what a vehicle is behind, it is behind ALONG the road. Beside it by
	// 2.4 m the scooter rode over the Kosi bridge's parapet and its wheels found the river bank 8 m down
	for (const char* Type : { "Scooter", "Hatchback", "Hill bus" })
	{
		double Worst = 0.0;
		int Frame = 0;
		DriveInGame(Type, 60.0, [&Frame](double) { return ++Frame % 60 == 0 ? 0.3 : RenderDt; }, [&](double T, const BrainSample& S, const ShownPose& P)
		{
			if (T > 1.0) Worst = std::max(Worst, std::fabs((P.FrontAxle - S.FrontTarget.XY()).Dot(S.Tangent.Right())));
		});
		HTS_CHECK_MSG(Worst < 0.9, std::string(Type) + ": " + Show(Worst) + " m beside its line");
	}
}
