#include "HtsSignsGraph.h"

#include "HtsSignsJson.h"
#include "HtsSignsNet.h"

#include <charconv>
#include <cmath>
#include <cstring>

namespace HtsSigns
{
	namespace
	{
		/** The number after `"Key":` in [B, E); false when the key is not there. */
		bool NumAfter(const char* B, const char* E, const char* Key, double& V)
		{
			const size_t N = std::strlen(Key);
			for (const char* P = B; P + N + 3 < E; ++P)
			{
				if (P[0] != '"' || std::strncmp(P + 1, Key, N) != 0 || P[N + 1] != '"' || P[N + 2] != ':') continue;
				const char* S = P + N + 3;
				const auto R = std::from_chars(S, E, V);
				return R.ec == std::errc();
			}
			return false;
		}

		/** Same, from the first occurrence at or after From. Returns the position behind the number, or nullptr. */
		const char* NextNum(const char* From, const char* E, const char* Key, double& V)
		{
			const size_t N = std::strlen(Key);
			for (const char* P = From; P + N + 3 < E; ++P)
			{
				if (P[0] != '"' || std::strncmp(P + 1, Key, N) != 0 || P[N + 1] != '"' || P[N + 2] != ':') continue;
				const char* S = P + N + 3;
				const auto R = std::from_chars(S, E, V);
				return R.ec == std::errc() ? R.ptr : nullptr;
			}
			return nullptr;
		}

		uint64_t MoveKey(int J, int Fr, int Fe, int Tr, int Te)
		{
			return (static_cast<uint64_t>(J) << 36) | (static_cast<uint64_t>(Fr) << 19) | (static_cast<uint64_t>(Fe & 1) << 18) | (static_cast<uint64_t>(Tr) << 1) | static_cast<uint64_t>(Te & 1);
		}
	}

	bool RoadGraphIndex::Load(const std::string& File, std::string& Error)
	{
		std::string Text;
		if (!ReadFile(File, Text)) { Error = "cannot read " + File; return false; }
		Roads.clear(); J.clear(); Cells.clear(); Moves.clear(); NConnectors = 0;
		enum class Sec { None, Roads, Junctions, Connectors, Other } Sec = Sec::None;
		int NRoads = 0;
		const char* P = Text.data();
		const char* const End = P + Text.size();
		while (P < End)
		{
			const char* Nl = static_cast<const char*>(std::memchr(P, '\n', static_cast<size_t>(End - P)));
			const char* E = Nl ? Nl : End;
			const size_t Len = static_cast<size_t>(E - P);
			if (Len >= 3 && P[0] == '"')
			{
				if (std::strncmp(P, "\"roads\":[", 9) == 0) Sec = Sec::Roads;
				else if (std::strncmp(P, "\"junctions\":[", 13) == 0) Sec = Sec::Junctions;
				else if (std::strncmp(P, "\"connectors\":[", 14) == 0) Sec = Sec::Connectors;
				else Sec = Sec::Other;
			}
			else if (Len > 2 && P[0] == '{')
			{
				if (Sec == Sec::Roads)
				{
					double Uid;
					if (NumAfter(P, E, "uid", Uid)) Roads[static_cast<int64_t>(Uid)] = NRoads;
					++NRoads;
				}
				else if (Sec == Sec::Junctions)
				{
					Jn Jc;
					double X, Y;
					if (NumAfter(P, E, "x", X) && NumAfter(P, E, "y", Y)) { Jc.X = X; Jc.Y = Y; }
					const char* A = nullptr;
					for (const char* Q = P; Q + 8 < E; ++Q) if (std::strncmp(Q, "\"arms\":[", 8) == 0) { A = Q + 8; break; }
					if (A)
					{
						const char* AEnd = static_cast<const char*>(std::memchr(A, ']', static_cast<size_t>(E - A)));
						if (!AEnd) AEnd = E;
						const char* Q = A;
						while (Q < AEnd)
						{
							double Rd, En;
							const char* After = NextNum(Q, AEnd, "road", Rd);
							if (!After) break;
							if (!NextNum(After, AEnd, "end", En)) break;
							Jc.Arms.push_back({ static_cast<int>(Rd), static_cast<int>(En) });
							Q = After;
						}
					}
					const int Idx = static_cast<int>(J.size());
					Cells[Net::CellKey(static_cast<int>(std::floor(Jc.X / 64.0)), static_cast<int>(std::floor(Jc.Y / 64.0)))].push_back(Idx);
					J.push_back(std::move(Jc));
				}
				else if (Sec == Sec::Connectors)
				{
					double Jj, Fr, Fe, Tr, Te;
					if (NumAfter(P, E, "j", Jj) && NumAfter(P, E, "from_road", Fr) && NumAfter(P, E, "from_end", Fe) && NumAfter(P, E, "to_road", Tr) && NumAfter(P, E, "to_end", Te))
					{
						uint32_t K = 0;
						for (const char* Q = P; Q + 8 < E; ++Q)
							if (std::strncmp(Q, "\"kind\":\"", 8) == 0)
							{
								const char* V = Q + 8;
								if (std::strncmp(V, "straight", 8) == 0) K = Straight;
								else if (std::strncmp(V, "left", 4) == 0) K = Left;
								else if (std::strncmp(V, "right", 5) == 0) K = Right;
								else if (std::strncmp(V, "uturn", 5) == 0) K = UTurn;
								else if (std::strncmp(V, "diverge", 7) == 0) K = Diverge;
								else if (std::strncmp(V, "merge", 5) == 0) K = Merge;
								break;
							}
						Moves[MoveKey(static_cast<int>(Jj), static_cast<int>(Fr), static_cast<int>(Fe), static_cast<int>(Tr), static_cast<int>(Te))] |= K;
						++NConnectors;
					}
				}
			}
			P = Nl ? Nl + 1 : End;
		}
		if (Roads.empty() || J.empty()) { Error = File + ": not a road graph (no roads or junctions found)"; return false; }
		return true;
	}

	int RoadGraphIndex::FindJunction(double X, double Y, int Road, int End) const
	{
		const int Gx = static_cast<int>(std::floor(X / 64.0)), Gy = static_cast<int>(std::floor(Y / 64.0));
		int Best = -1;
		double Bd = 3.0;
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const auto It = Cells.find(Net::CellKey(Gx + A, Gy + B));
				if (It == Cells.end()) continue;
				for (const int K : It->second)
				{
					const Jn& Jc = J[static_cast<size_t>(K)];
					const double D = std::hypot(Jc.X - X, Jc.Y - Y);
					if (D > Bd) continue;
					for (const auto& Arm : Jc.Arms) if (Arm[0] == Road && Arm[1] == End) { Best = K; Bd = D; break; }
				}
			}
		return Best;
	}

	uint32_t RoadGraphIndex::Movements(int Jn0, int FromRoad, int FromEnd, int ToRoad, int ToEnd) const
	{
		const auto It = Moves.find(MoveKey(Jn0, FromRoad, FromEnd, ToRoad, ToEnd));
		return It == Moves.end() ? 0u : It->second;
	}
}
