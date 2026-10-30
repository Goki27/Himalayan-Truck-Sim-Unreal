#pragma once

// Phase 3 scenario harness (directive 29 Oct, Part 10.2): vehicles as kinematic single-track bodies (HtsManoeuvre) on a real-width road, each
// executing the Negotiator's command with physical speed limits (curves from grip, sight over the terrain, grade, stopping distance), plus the
// checks a scenario is judged by: vehicle-vehicle contact (mirrors where they meet), any part of a body off the road, the smallest clearance,
// every state change with its reason, the chosen yielder, reverse feasibility, completion or failure reason. Optionally writes a CSV capture
// (HTS_SCENARIO_OUT=folder). The road is never widened: Width() reads the Road the test built.

#include "HtsNegotiation.h"
#include "RealRoads.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace HtsTestUtil
{
	using namespace Hts;

	/** AASHTO Green Book deceleration for stopping sight distance, 3.4 m/s2: what a driver brakes with for a planned stop. */
	constexpr double ComfortDecel = 3.4;

	struct Scenario;

	struct SimAgent
	{
		int Id = 0;
		// the player: never commanded by the negotiation (it only knows where he is); he drives by the scenario's script, which may change the wanted
		// speed and line (by default he drives the road like anybody and stops for whatever is in his path)
		bool bPlayer = false;
		std::function<void(const Scenario&, const SimAgent&, double& V, double& Line)> PlayerDrive;
		std::string Label;
		VehicleEnvelope Env;
		KinematicBody Body;
		int Dir = 1;
		double S = 0.0, D = 0.0;
		double Cruise = 10.0;     // wanted speed on the open road, m/s
		double Goal = 0.0;        // s where it has arrived
		bool bArrived = false;
		double ArrivedAt = NoValue;
		double MinEdge = Unlimited, MinEdgeS = NoValue;
		double MaxSpeed = 0.0;
		double MaxSpeedOverSight = 0.0; // the largest v - (speed that stops within the sight rule), positive = too fast for what it could see
		double OverSightAtS = NoValue, OverSightAtT = NoValue;
		double StoppedTime = 0.0;
		double ReversedDistance = 0.0;
		bool bHonked = false;
		bool bStoppedOnStructure = false;
		std::vector<std::pair<double, double>> Trace; // (s, v) every tick
		double MaxSpeedBetween(double S0, double S1) const
		{
			double M = 0.0;
			for (const auto& P : Trace)
				if (P.first >= S0 && P.first <= S1) M = Max(M, std::fabs(P.second));
			return M;
		}
		int SteerSaturatedTicks = 0;
	};

	struct Scenario
	{
		std::string Name;
		RealRoad Spec;
		std::unique_ptr<Road> TheRoad;
		Corridor C;
		Negotiator N;
		std::vector<SimAgent> Agents;
		double Time = 0.0, Dt = 0.05;
		// results
		int Collisions = 0;
		std::string FirstCollision;
		int OffRoad = 0;
		std::string FirstOffRoad;
		double MinClearance = Unlimited; // vehicle to vehicle, alongside, boxes over the mirrors where they meet
		std::vector<std::string> Csv;
		int MaxOnStructure = 0;          // most vehicles on the one-vehicle structure at once
		std::function<void(Scenario&)> OnTick;

		explicit Scenario(std::string InName, const RealRoad& InSpec) : Name(std::move(InName)), Spec(InSpec)
		{
			TheRoad = std::make_unique<Road>(Spec.Samples());
			C.R = TheRoad.get();
			C.Structure = Spec.StructureMask(TheRoad->Count());
		}

		SimAgent& Add(int Id, const std::string& Label, const VehicleEnvelope& E, double S, int Dir, double V, double Cruise, double Goal)
		{
			SimAgent A;
			A.Id = Id;
			A.Label = Label;
			A.Env = E;
			A.Dir = Dir;
			A.Cruise = Cruise;
			A.Goal = Goal;
			A.S = S;
			Agents.push_back(A);
			SimAgent& Me = Agents.back();
			Me.D = N.DriveLine(C, E, S, Dir);
			Me.Body.Rear = PoseOnRoad(C, E, S, Me.D, Dir);
			Me.Body.V = V;
			return Me;
		}

		void Bind()
		{
			for (SimAgent& A : Agents) A.Body.Env = &A.Env;
		}

		double Grade(const SimAgent& A) const { return C.R->Grade(A.S, A.Dir); }

		/** Speed limit of the physics and of what the driver can see, without the meeting. */
		double FreeSpeed(const SimAgent& A) const
		{
			const VehicleEnvelope& E = A.Env;
			const double Mu = C.Mu;
			const double G = Grade(A);
			double V = Min(A.Cruise, E.MaxSpeedKmh / 3.6);
			const double Dec = Min(ComfortDecel, Max(0.1, BrakingDecel(E, G, Mu)));
			for (double X = 0.0; X <= 80.0; X += 2.0)
			{
				const double S = A.S + A.Dir * X;
				if (S < 0.0 || S > C.R->Length()) break;
				const double Vc = CurveSpeed(E, C.Radius(S), Mu);
				if (Vc < Unlimited) V = Min(V, std::sqrt(Vc * Vc + 2.0 * Dec * X));
			}
			V = Min(V, SightSpeed(A));
			for (double X = 0.5; X <= 80.0; X += (X < 6.0 ? 0.5 : 2.0)) // fine near the vehicle: the next ticks
			{
				SimAgent Ahead = A;
				Ahead.S = A.S + A.Dir * X;
				if (Ahead.S < 0.0 || Ahead.S > C.R->Length()) break;
				const double Vs = SightSpeed(Ahead);
				V = Min(V, std::sqrt(Vs * Vs + 2.0 * Dec * X));
			}
			return V;
		}

		/** IRC:52 hill roads: on a single-lane road (carriageway under 5.5 m) the sight must cover twice the stopping distance (both may be moving). */
		double SightSpeed(const SimAgent& A) const
		{
			const double Eye = Clamp(A.Env.Height - 0.3, 1.0, 2.5);
			const double Sight = C.Sight(A.S + A.Dir * A.Env.Length() * 0.5, A.Dir, Eye, 300.0);
			const bool bSingle = 2.0 * C.R->HalfWidth(A.S) < 5.5;
			return SpeedToStopWithin(A.Env, bSingle ? Sight * 0.5 : Sight, Grade(A), C.Mu, DesignReactionTime);
		}

		double PlannedStop(const SimAgent& A, double Dist) const
		{
			if (!(Dist > 0.0)) return 0.0;
			const double Dec = Min(ComfortDecel, Max(0.1, BrakingDecel(A.Env, Grade(A), C.Mu)));
			return std::sqrt(2.0 * Dec * Dist);
		}

		/** Nearest body in my path ahead (same lane band), bumper gap. */
		double GapAhead(const SimAgent& A) const
		{
			double Best = Unlimited;
			for (const SimAgent& O : Agents)
			{
				if (O.Id == A.Id || O.bArrived) continue;
				const double Rel = (O.S - A.S) * A.Dir;
				if (Rel <= 0.0 || Rel > 120.0) continue;
				const double Lat = std::fabs(O.D - A.D);
				if (Lat > PassingHalfWidth(O.Env, A.Env) + PassingHalfWidth(A.Env, O.Env) + 0.05) continue; // beside me, not in my path: the negotiation keeps that gap
				Best = Min(Best, Rel - O.Env.Length() * 0.5 - A.Env.Length() * 0.5);
			}
			return Best;
		}

		/** Something within Gap behind me (reversing)? */
		bool BehindBlocked(const SimAgent& A, double Gap) const
		{
			const Obb Me = A.Body.Box(true);
			for (const SimAgent& O : Agents)
			{
				if (O.Id == A.Id || O.bArrived) continue;
				const double Rel = (O.S - A.S) * A.Dir;
				if (Rel >= 0.0) continue;
				if (Distance(Me, O.Body.Box(true)) < Gap) return true;
			}
			return false;
		}

		void Tick()
		{
			// 1. where everybody is
			std::vector<NegAgent> Na;
			for (SimAgent& A : Agents)
			{
				if (A.bArrived) continue;
				A.S = BodyS(C, A.Env, A.Body.Rear, A.S);
				double S = 0.0, D = 0.0;
				const Vec2 Mid = A.Body.Box(false).C;
				if (C.Project(Mid, A.S, 20.0, S, D)) A.D = D;
				NegAgent G;
				G.Id = A.Id;
				G.Env = &A.Env;
				G.Rear = A.Body.Rear;
				G.S = A.S;
				G.D = A.D;
				G.Dir = A.Dir;
				G.V = A.Body.V;
				G.bPlayer = A.bPlayer;
				Na.push_back(G);
			}
			// 2. the negotiation
			N.Step(C, Na, Time);
			// 3. every vehicle executes
			for (SimAgent& A : Agents)
			{
				if (A.bArrived) continue;
				const NegCommand& Cmd = N.CommandFor(A.Id);
				const VehicleEnvelope& E = A.Env;
				const double Hl = E.Length() * 0.5;
				double V = 0.0, Steer = 0.0;
				if (A.bPlayer)
				{
					V = FreeSpeed(A);
					const double Gap = GapAhead(A);
					if (Gap < Unlimited) V = Min(V, SpeedToStopWithin(E, Gap - 2.0, Grade(A), C.Mu, 1.0));
					double Line = N.DriveLine(C, E, A.S, A.Dir);
					if (A.PlayerDrive) A.PlayerDrive(*this, A, V, Line);
					if (V < 0.0 && BehindBlocked(A, 0.5)) V = 0.0;
					Steer = V < 0.0 ? SteerReverse(C, A.Body, A.Dir, Line, A.S) : SteerForward(C, A.Body, A.Dir, Line, A.S);
					if (std::fabs(Line - A.D) > 0.5) V = Min(V, 4.0);
				}
				else if (Cmd.State == NegState::Reverse && A.Body.V > 0.1)
				{
					// told to reverse while still rolling forward: stop first, steering as a forward driver
					V = 0.0;
					Steer = SteerForward(C, A.Body, A.Dir, A.D, A.S);
				}
				else if (Cmd.State == NegState::Reverse)
				{
					const bool bThere = (A.S - Cmd.TargetS) * A.Dir <= 0.05;
					V = bThere || BehindBlocked(A, 0.5) ? 0.0 : -Min(Cmd.SpeedCap, 1.5);
					Steer = SteerReverse(C, A.Body, A.Dir, Cmd.TargetD, A.S);
					if (V == 0.0) Steer = A.Body.Steer;
				}
				else
				{
					V = FreeSpeed(A);
					V = Min(V, Cmd.SpeedCap);
					const double Gap = GapAhead(A);
					if (Gap < Unlimited) V = Min(V, SpeedToStopWithin(E, Gap - 2.0, Grade(A), C.Mu, 1.0));
					double Line = N.DriveLine(C, E, A.S, A.Dir);
					switch (Cmd.State)
					{
					case NegState::Hold:
					case NegState::Approach:
						if (!IsNaN(Cmd.StopAtS)) V = Min(V, PlannedStop(A, (Cmd.StopAtS - (A.S + A.Dir * Hl)) * A.Dir));
						break;
					case NegState::PullIn:
						V = Min(V, PlannedStop(A, (Cmd.TargetS - A.S) * A.Dir));
						if ((Cmd.TargetS - A.S) * A.Dir < 40.0) V = Min(V, 6.0);
						Line = Cmd.TargetD;
						break;
					case NegState::Pass:
					{
						Line = N.PassLine(C, E, A.S, A.Dir, Cmd.bUseRefuges);
						break;
					}
					case NegState::Refuge:
					case NegState::Recover:
					case NegState::Blocked:
						V = 0.0;
						Line = IsNaN(Cmd.TargetD) ? A.D : Cmd.TargetD;
						break;
					default:
						break;
					}
					Steer = SteerForward(C, A.Body, A.Dir, Line, A.S);
					// moving sideways onto a line well off where it is (out of a bay, round a block): at manoeuvring pace
					if (std::fabs(Line - A.D) > 0.5) V = Min(V, 4.0);
					// the sight rule: how much faster than what it could see is it going (only outside a negotiated meeting state)
					// (not near the ends of the test road, where its sight ends with the road)
					if (Cmd.State == NegState::Drive && A.S > 60.0 && A.S < C.R->Length() - 60.0 && A.Body.V - SightSpeed(A) > A.MaxSpeedOverSight)
					{
						A.MaxSpeedOverSight = A.Body.V - SightSpeed(A);
						A.OverSightAtS = A.S;
						A.OverSightAtT = Time;
					}
				}
				if (std::fabs(A.Body.Steer) >= A.Body.MaxSteer() - 1e-6) ++A.SteerSaturatedTicks;
				const double V0 = A.Body.V;
				A.Body.Step(Dt, V, Steer, Grade(A), C.Mu);
				if (A.Body.V < 0.0) A.ReversedDistance += -0.5 * (V0 + A.Body.V) * Dt;
				A.MaxSpeed = Max(A.MaxSpeed, std::fabs(A.Body.V));
				A.Trace.emplace_back(A.S, A.Body.V);
				if (std::fabs(A.Body.V) < 0.05) A.StoppedTime += Dt;
				A.bHonked |= Cmd.bHonk;
				// the horn before a blind bend on a single lane (Uttarakhand Transport Dept, "sound horn on curves"): when it cannot see far enough for its cruise speed
				if (2.0 * C.R->HalfWidth(A.S) < 5.5 && SightSpeed(A) < A.Cruise - 0.5) A.bHonked = true;
				if (std::fabs(A.Body.V) < 0.05 && C.IsStructure(A.S)) A.bStoppedOnStructure = true;
				if ((A.S - A.Goal) * A.Dir >= 0.0)
				{
					A.bArrived = true;
					A.ArrivedAt = Time;
				}
			}
			// 4. the judge: contact, off the road, clearance
			for (size_t I = 0; I < Agents.size(); ++I)
			{
				SimAgent& A = Agents[I];
				if (A.bArrived) continue;
				double Where = A.S;
				const double Edge = BodyEdgeMargin(C, A.Env, A.Body.Rear, A.S, 0.0, 0.0, &Where);
				if (Edge < A.MinEdge)
				{
					A.MinEdge = Edge;
					A.MinEdgeS = Where;
				}
				if (Edge < -0.02)
				{
					++OffRoad;
					if (FirstOffRoad.empty()) FirstOffRoad = Fmt2("%s off the road by %.2f m at s %.1f, t %.1f", A.Label.c_str(), -Edge, Where, Time);
				}
				for (size_t J = I + 1; J < Agents.size(); ++J)
				{
					SimAgent& B = Agents[J];
					if (B.bArrived) continue;
					Obb Ba = A.Body.Box(false), Bb = B.Body.Box(false);
					Ba.HalfW = PassingHalfWidth(A.Env, B.Env);
					Bb.HalfW = PassingHalfWidth(B.Env, A.Env);
					if (Overlap(Ba, Bb))
					{
						++Collisions;
						if (FirstCollision.empty()) FirstCollision = Fmt2("%s and %s touch at t %.1f", A.Label.c_str(), B.Label.c_str(), Time);
					}
					if (std::fabs(A.S - B.S) < A.Env.Length() * 0.5 + B.Env.Length() * 0.5 + 1.0) MinClearance = Min(MinClearance, Distance(Ba, Bb));
				}
			}
			int OnS = 0;
			for (const SimAgent& A : Agents)
				if (!A.bArrived && (C.IsStructure(A.S - A.Env.Length() * 0.5) || C.IsStructure(A.S + A.Env.Length() * 0.5) || C.IsStructure(A.S))) ++OnS;
			MaxOnStructure = std::max(MaxOnStructure, OnS);
			if (OnTick) OnTick(*this);
			if (std::fmod(Time + 1e-9, 0.5) < Dt * 0.5) Capture();
			Time += Dt;
		}

		static std::string Fmt2(const char* F, const char* A, double X, double Y = 0.0, double Z = 0.0)
		{
			char Buf[300];
			std::snprintf(Buf, sizeof(Buf), F, A, X, Y, Z);
			return Buf;
		}
		static std::string Fmt2(const char* F, const char* A, const char* B, double X)
		{
			char Buf[300];
			std::snprintf(Buf, sizeof(Buf), F, A, B, X);
			return Buf;
		}

		void Capture()
		{
			for (const SimAgent& A : Agents)
			{
				if (A.bArrived) continue;
				char Buf[400];
				std::snprintf(Buf, sizeof(Buf), "%.2f,%d,%s,%.3f,%.3f,%.4f,%.2f,%.3f,%.3f,%s,%.2f,%.2f,%.3f,%.3f,%.3f", Time, A.Id, A.Label.c_str(), A.Body.Rear.P.X, A.Body.Rear.P.Y,
					A.Body.Rear.Heading, A.S, A.D, A.Body.V, ToString(N.CommandFor(A.Id).State), C.Width(A.S), 2.0 * C.R->HalfWidth(A.S), A.Env.Length(), A.Env.Width,
					A.Env.MirrorWidth);
				Csv.push_back(Buf);
			}
		}

		bool AllArrived() const
		{
			for (const SimAgent& A : Agents)
				if (!A.bArrived) return false;
			return true;
		}

		/** Runs until everybody arrived or Seconds passed. */
		bool Run(double Seconds)
		{
			Bind();
			const int Steps = static_cast<int>(Seconds / Dt);
			for (int I = 0; I < Steps && !AllArrived(); ++I) Tick();
			WriteCapture();
			return AllArrived();
		}

		const MeetingRecord* FirstMeeting() const
		{
			// refreshed once per sim time, so a pointer handed out stays valid while the test reads the finished run
			if (AllAt != Time || All.empty())
			{
				All = N.AllRecords();
				AllAt = Time;
			}
			return All.empty() ? nullptr : &All.front();
		}
		mutable std::vector<MeetingRecord> All;
		mutable double AllAt = -1.0;

		int YielderLead() const
		{
			const MeetingRecord* M = FirstMeeting();
			if (M == nullptr || M->YieldSide < 0) return -1;
			return M->YieldSide == 0 ? M->LeadA : M->LeadB;
		}

		bool Visited(int Id, NegState S) const
		{
			for (const NegEvent& E : N.Events())
				if (E.Id == Id && E.To == S) return true;
			return false;
		}

		std::string Report() const
		{
			std::string Out = "scenario " + Name + "\n";
			char Buf[600];
			for (const SimAgent& A : Agents)
			{
				std::snprintf(Buf, sizeof(Buf), "  %d %-10s %-24s L %.2f W %.2f (mirrors %.2f) H %.2f WB %.2f | arrived %s t %.1f | min edge %.2f at s %.1f | vmax %.1f | stopped %.1f s | reversed %.1f m | over sight %.2f (s %.1f t %.1f)\n",
					A.Id, A.Label.c_str(), A.Env.Name.c_str(), A.Env.Length(), A.Env.Width, A.Env.MirrorWidth, A.Env.Height, A.Env.Wheelbase, A.bArrived ? "yes" : "NO",
					IsNaN(A.ArrivedAt) ? -1.0 : A.ArrivedAt, A.MinEdge, A.MinEdgeS, A.MaxSpeed, A.StoppedTime, A.ReversedDistance, A.MaxSpeedOverSight, A.OverSightAtS, A.OverSightAtT);
				Out += Buf;
			}
			for (const MeetingRecord& M : N.AllRecords())
			{
				std::snprintf(Buf, sizeof(Buf), "  meeting %d A%d/B%d fits %d margin %.2f yield side %d reverse %d refuge s %.1f replans %d min clearance %.2f\n    rule: %s\n    A: %s\n    B: %s\n    rev: %s (%.1f m, min edge %.2f)\n    outcome: %s\n",
					M.Id, M.LeadA, M.LeadB, M.bFits ? 1 : 0, M.FitMargin, M.YieldSide, M.bReverse ? 1 : 0, M.RefugeS, M.Replans, M.MinClearance >= Unlimited ? -1.0 : M.MinClearance,
					M.Rule.c_str(), M.OptionA.c_str(), M.OptionB.c_str(), M.Rev.Reason.empty() ? "-" : M.Rev.Reason.c_str(), M.Rev.Distance,
					M.Rev.MinEdgeMargin >= Unlimited ? -1.0 : M.Rev.MinEdgeMargin, M.Outcome.c_str());
				Out += Buf;
			}
			std::snprintf(Buf, sizeof(Buf), "  collisions %d (%s) | off road %d (%s) | min clearance %.2f | t %.1f\n  transitions:\n", Collisions, FirstCollision.c_str(), OffRoad,
				FirstOffRoad.c_str(), MinClearance, Time);
			Out += Buf;
			for (const NegEvent& E : N.Events())
			{
				std::snprintf(Buf, sizeof(Buf), "    t %6.2f id %d %s -> %s: %s\n", E.Time, E.Id, ToString(E.From), ToString(E.To), E.Why.c_str());
				Out += Buf;
			}
			return Out;
		}

		void WriteCapture() const
		{
			const char* Dir = std::getenv("HTS_SCENARIO_OUT");
			if (Dir == nullptr || *Dir == 0) return;
			const std::string Base = std::string(Dir) + "/" + Name;
			if (FILE* F = std::fopen((Base + ".csv").c_str(), "wb"))
			{
				std::fputs("t,id,label,x,y,heading,s,d,v,state,road_width,carriageway,length,width,mirror_width\n", F);
				for (const std::string& L : Csv)
				{
					std::fputs(L.c_str(), F);
					std::fputc('\n', F);
				}
				std::fclose(F);
			}
			if (FILE* F = std::fopen((Base + ".txt").c_str(), "wb"))
			{
				std::fputs(Report().c_str(), F);
				std::fclose(F);
			}
		}
	};
}
