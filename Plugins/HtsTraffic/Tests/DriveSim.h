#pragma once

// A closed-loop world for the drivers: roads, real Drivers, fixed bodies (wrecks, the player), the meeting director, and the same
// order of work as the manager of the first brain: bodies and participants from everybody, the director, then every driver thinks.

#include "HtsDriver.h"
#include "HtsMeetingDirector.h"
#include "RoadBuilders.h"

#include <memory>

namespace HtsTestUtil
{
	using namespace Hts;

	struct DriveSim
	{
		std::vector<std::unique_ptr<TestRoad>> Roads;
		std::vector<std::unique_ptr<Driver>> Drivers; // the pointers stay valid when others are added or removed
		std::vector<Body> Fixed;                      // wrecks, parked objects
		bool bHasPlayer = false;
		Body Player;
		bool bPlayerHonking = false;
		bool bPlayerHeadlightFlash = false;
		bool bPlayerHazards = false;
		MeetingDirector Dir;
		std::vector<VehicleType> Types = DefaultVehicleTypes();
		std::vector<Personality> Personalities = DefaultPersonalities();
		DriverSettings Settings;
		bool bNight = false;
		bool bFog = false;
		double FogVisibilityM = 60.0;
		double Wetness = 0.0;
		double Time = 0.0;
		int Collisions = 0;
		int Removed = 0; // vehicles the director asked to remove
		double MinGap = Unlimited; // closest bumper-to-bumper approach seen between two bodies sharing a lane
		std::vector<DriverEvent> Events;
		bool bUseDirector = true;
		int NextId = 1;
		std::function<bool(bool)> HornSlot;
		bool bDebug = false;
		bool bMeetingsDirected = true; // the director runs here: the drivers carry out its plans (Phase 3); false only to look at the first brain alone
		/** The rule-breaker dial (WorldParams::RuleBreakerScale): 0 here, so every driver of a scenario is by the book unless the test gives him a Habit itself. */
		double QuirkScale = 0.0;

		explicit DriveSim(std::unique_ptr<TestRoad> Main) { Roads.push_back(std::move(Main)); }
		int AddRoad(std::unique_ptr<TestRoad> R)
		{
			Roads.push_back(std::move(R));
			return static_cast<int>(Roads.size()) - 1;
		}
		TestRoad& MainRoad() { return *Roads[0]; }

		const VehicleType* TypeNamed(const char* Name) const
		{
			for (const VehicleType& T : Types)
				if (T.Name == Name) return &T;
			return nullptr;
		}
		const Personality* PersonalityNamed(const char* Name) const
		{
			for (const Personality& P : Personalities)
				if (P.Name == Name) return &P;
			return nullptr;
		}

		Driver& Add(const char* TypeName, const char* PersonalityName, double S, int Dir0, double V0, double D0 = NoValue, int RoadId = 0, uint64_t Seed = 0)
		{
			const VehicleType* T = TypeNamed(TypeName);
			const Personality* P = PersonalityNamed(PersonalityName);
			auto Dr = std::make_unique<Driver>();
			const double HalfW = T->Width * 0.5;
			const double Hw = Roads[static_cast<size_t>(RoadId)]->TheRoad.HalfWidth(S);
			const double D = IsNaN(D0) ? -Dir0 * Min(Hw * 0.5, Hw - HalfW - 0.15) : D0;
			Dr->Id = NextId++;
			Dr->RoadId = RoadId;
			Dr->Init(*T, *P, S, D, Dir0, V0, Seed != 0 ? Seed : 1000 + static_cast<uint64_t>(Dr->Id), QuirkScale);
			Drivers.push_back(std::move(Dr));
			return *Drivers.back();
		}

		Driver* ById(int Id)
		{
			for (auto& D : Drivers)
				if (D->Id == Id) return D.get();
			return nullptr;
		}

		void Run(double Seconds, double Dt = 0.05)
		{
			const int N = RoundToInt(Seconds / Dt);
			for (int I = 0; I < N; ++I) Step(Dt);
		}

		void Step(double Dt)
		{
			std::vector<Body> Bodies;
			Bodies.reserve(Drivers.size() + Fixed.size() + 1);
			for (auto& D : Drivers) Bodies.push_back(D->ToBody());
			for (const Body& B : Fixed) Bodies.push_back(B);
			if (bHasPlayer) Bodies.push_back(Player);

			if (bUseDirector)
			{
				std::vector<Participant> Parts;
				for (auto& D : Drivers)
					if (D->State != DriverState::Crashed) Parts.push_back(D->ToParticipant(true));
				if (bHasPlayer)
				{
					Participant P;
					P.Id = -1;
					P.Road = Player.Road;
					P.S = Player.S;
					P.D = Player.D;
					P.V = Player.VAlong * Player.Dir;
					P.Dir = Player.Dir;
					P.HalfLen = Player.HalfLen;
					P.HalfWidth = Player.HalfWidth;
					P.bIsPlayer = true;
					P.bHeavy = Player.HalfLen > 3.0;
					P.bVisible = true;
					P.bFlashing = bPlayerHeadlightFlash;
					Parts.push_back(P);
				}
				Dir.Step(Parts, [this](int R) -> const PassingPlaces* { return R >= 0 && R < static_cast<int>(Roads.size()) ? &Roads[static_cast<size_t>(R)]->Places : nullptr; }, Time);
			}

			for (size_t I = 0; I < Drivers.size(); ++I)
			{
				Driver& D = *Drivers[I];
				DriverEnv Env;
				Env.TheRoad = &Roads[static_cast<size_t>(D.RoadId)]->TheRoad;
				Env.Bodies = &Bodies;
				Env.Director = bUseDirector ? &Dir : nullptr;
				Env.Time = Time;
				Env.bNight = bNight;
				Env.bFog = bFog;
				Env.FogVisibilityM = FogVisibilityM;
				Env.Wetness = Wetness;
				Env.bHasPlayer = bHasPlayer;
				Env.Player = Player;
				Env.bPlayerHonking = bPlayerHonking;
				Env.bPlayerHeadlightFlash = bPlayerHeadlightFlash;
				Env.bPlayerHazards = bPlayerHazards;
				Env.Settings = Settings;
				Env.HornSlot = HornSlot;
				Env.Events = &Events;
				Env.bDebug = bDebug;
				Env.bMeetingsDirected = bMeetingsDirected;
				if (!D.Tick(Env, Dt))
				{
					Drivers.erase(Drivers.begin() + static_cast<std::ptrdiff_t>(I));
					--I;
					++Removed;
				}
			}

			// contact check on the positions after the move
			std::vector<Body> After;
			for (auto& D : Drivers) After.push_back(D->ToBody());
			for (const Body& B : Fixed) After.push_back(B);
			if (bHasPlayer) After.push_back(Player);
			for (size_t I = 0; I < After.size(); ++I)
				for (size_t J = I + 1; J < After.size(); ++J)
				{
					const Body& A = After[I];
					const Body& B = After[J];
					if (A.Road != B.Road || std::fabs(A.D - B.D) >= A.HalfWidth + B.HalfWidth) continue;
					const double G = std::fabs(A.S - B.S) - A.HalfLen - B.HalfLen;
					MinGap = Min(MinGap, G);
					if (G < 0.0) ++Collisions;
				}
			Time += Dt;
		}
	};

	/** Standing wreck / obstacle on road 0 at (s, d) facing dir. */
	inline Body FixedBody(double S, double D, double HalfLen = 2.1, double HalfWidth = 0.9, int Dir = 1)
	{
		Body B;
		B.S = S;
		B.D = D;
		B.HalfLen = HalfLen;
		B.HalfWidth = HalfWidth;
		B.Dir = Dir;
		B.Road = 0;
		B.AgentId = -1;
		B.State = DriverState::Crashed;
		return B;
	}
}
