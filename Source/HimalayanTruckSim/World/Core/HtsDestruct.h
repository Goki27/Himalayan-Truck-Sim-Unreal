// Destruction of roadside props, decided from the mechanics of the hit (Docs/DESTRUCTION_PLAN.md). Plain C++ (Tests/WorldCore, Test_Destruct.cpp); the engine glue only reads the Result and
// releases that many pre-fractured pieces with that speed.
//
// A hit is two bodies closing at a speed: the reduced mass mu = mi*mp/(mi+mp) carries the energy that can be absorbed, E = 1/2 mu v^2 (1 - e^2) with e the prop's restitution (a stiffer prop
// gives some of it back). The prop topples when E reaches its topple energy, breaks some pieces from half its break energy upward and all of them at its break energy. The impactor loses
// momentum mp v (1 + e) / (mi + mp) divided by its mass: a crate does not stop a truck. The numbers of a prop (mass, break energy) are in Data/Destruct/props.json and are DESIGN VALUES
// until drop tests calibrate them.
#pragma once

#include <string>
#include <vector>

namespace HtsDestruct
{
	enum class Outcome { None = 0, Topple = 1, Partial = 2, Break = 3 };

	struct PropDef
	{
		std::string Id, Material, Basis;
		double MassKg = 1.0;
		int Pieces = 1;
		double BreakEnergyJ = 1.0;     // E at which every connection gives way
		double ToppleEnergyJ = 0.0;    // E at which a standing prop falls over (0 = it cannot topple)
		double Restitution = 0.1;      // 0..1
		bool bFixed = false;           // immovable (concrete barrier, tree, boulder): never breaks or topples, the impactor takes the whole hit
	};

	struct Hit
	{
		double ImpactorMassKg = 0.0;
		double ClosingSpeedMs = 0.0;
	};

	struct Result
	{
		Outcome Out = Outcome::None;
		double EnergyJ = 0.0;          // absorbed by the prop
		double Ratio = 0.0;            // EnergyJ / BreakEnergyJ
		int PiecesReleased = 0;
		double PieceSpeedMs = 0.0;     // speed the loose pieces start with
		double ImpactorSlowedMs = 0.0; // speed the impactor loses
	};

	Result Resolve(const PropDef& P, const Hit& H);

	/** The mass of one piece of a prop that came apart into N (at least 0.5 kg, for the physics). */
	double PieceMassKg(const PropDef& P, int N);

	/** Reads Data/Destruct/props.json. False when the file is not usable (the reasons in Problems). */
	bool LoadProps(const std::string& Text, std::vector<PropDef>& Out, std::vector<std::string>& Problems);
}
