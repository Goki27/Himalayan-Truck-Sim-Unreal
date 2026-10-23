#include "HtsGraph.h"
#include "HtsJson.h"
#include "HtsRandom.h"

#include <climits>
#include <cmath>
#include <unordered_set>

namespace Hts
{
	namespace
	{
		using namespace Json;

		constexpr size_t AnyLength = static_cast<size_t>(-1);
		constexpr double MaxCoord = 1.0e6;
		constexpr double MaxHeight = 1.0e5;

		std::string Join(const std::string& Path, const char* Key) { return Path.empty() ? std::string(Key) : Path + "." + Key; }
		std::string Idx(const std::string& Path, size_t I) { return Path + "[" + std::to_string(I) + "]"; }
		std::string Num(double V) { return FormatNumber(V, 6); }

		bool IsHex(char C) { return (C >= '0' && C <= '9') || (C >= 'a' && C <= 'f') || (C >= 'A' && C <= 'F'); }
		char LowerHex(char C) { return (C >= 'A' && C <= 'F') ? static_cast<char>(C - 'A' + 'a') : C; }

		class Loader
		{
		public:
			Loader(Document& InDoc, FaultList& InFaults, const LoadOptions& InOptions, RoadGraph& InGraph, std::string_view InText)
				: Doc(InDoc), Faults(InFaults), Options(InOptions), Graph(InGraph), Text(InText), ErrorsAtStart(InFaults.ErrorCount)
			{
			}

			void Run()
			{
				const Value& Root = Doc.Root;
				if (!Doc.IsObject(Root))
				{
					Faults.Error("bad_type", "", "the file must hold one JSON object");
					return;
				}
				if (!ReadHeader(Root)) return; // another format or version: nothing else is worth reading

				const Value* RoadsV = ItemArray(Root, "roads");
				const Value* JunctionsV = ItemArray(Root, "junctions");
				const Value* ConnectorsV = ItemArray(Root, "connectors");
				const Value* PlacesV = ItemArray(Root, "places");
				const Value* SignalsV = ItemArray(Root, "signals");
				const Value* ComponentsV = ItemArray(Root, "components");
				if (RoadsV == nullptr || JunctionsV == nullptr || ConnectorsV == nullptr || PlacesV == nullptr || SignalsV == nullptr || ComponentsV == nullptr) return;

				const int NR = static_cast<int>(Doc.Size(*RoadsV));
				const int NJ = static_cast<int>(Doc.Size(*JunctionsV));
				const int NK = static_cast<int>(Doc.Size(*ConnectorsV));
				const int NP = static_cast<int>(Doc.Size(*PlacesV));
				const int NS = static_cast<int>(Doc.Size(*SignalsV));
				const int NC = static_cast<int>(Doc.Size(*ComponentsV));
				CheckCounts(Root, NR, NJ, NK, NP, NS, NC);

				Graph.Roads.resize(static_cast<size_t>(NR));
				for (int I = 0; I < NR && !TooMany(); ++I) ReadRoad(Doc.Item(*RoadsV, static_cast<size_t>(I)), static_cast<size_t>(I), Graph.Roads[static_cast<size_t>(I)], NJ, NC);
				Graph.Junctions.resize(static_cast<size_t>(NJ));
				for (int I = 0; I < NJ && !TooMany(); ++I) ReadJunction(Doc.Item(*JunctionsV, static_cast<size_t>(I)), static_cast<size_t>(I), Graph.Junctions[static_cast<size_t>(I)], NR, NS);
				Graph.Connectors.resize(static_cast<size_t>(NK));
				for (int I = 0; I < NK && !TooMany(); ++I) ReadConnector(Doc.Item(*ConnectorsV, static_cast<size_t>(I)), static_cast<size_t>(I), Graph.Connectors[static_cast<size_t>(I)], NJ, NR, NK);
				Graph.Places.resize(static_cast<size_t>(NP));
				for (int I = 0; I < NP && !TooMany(); ++I) ReadPlace(Doc.Item(*PlacesV, static_cast<size_t>(I)), static_cast<size_t>(I), Graph.Places[static_cast<size_t>(I)], NR);
				Graph.Signals.resize(static_cast<size_t>(NS));
				for (int I = 0; I < NS && !TooMany(); ++I) ReadSignal(Doc.Item(*SignalsV, static_cast<size_t>(I)), static_cast<size_t>(I), Graph.Signals[static_cast<size_t>(I)], NJ, NK);
				Graph.Components.resize(static_cast<size_t>(NC));
				for (int I = 0; I < NC && !TooMany(); ++I) ReadComponent(Doc.Item(*ComponentsV, static_cast<size_t>(I)), static_cast<size_t>(I), Graph.Components[static_cast<size_t>(I)], NR);

				if (NewErrors() == 0) CrossCheck();
				if (Options.bVerifyHash) CheckHash();
			}

		private:
			Document& Doc;
			FaultList& Faults;
			const LoadOptions& Options;
			RoadGraph& Graph;
			std::string_view Text;
			int ErrorsAtStart;

			int NewErrors() const { return Faults.ErrorCount - ErrorsAtStart; }
			bool TooMany() const { return NewErrors() > 400; }

			// ---- field access ---------------------------------------------------------------------------------------------------

			const Value* Require(const Value& O, const char* Key, const std::string& Path)
			{
				const Value* V = Doc.Find(O, Key);
				if (V == nullptr) Faults.Error("missing_key", Path, std::string("the key \"") + Key + "\" is missing");
				return V;
			}

			void WrongType(const std::string& Path, const char* Key, const char* Wanted) { Faults.Error("bad_type", Join(Path, Key), std::string("must be ") + Wanted); }

			const Value* ItemArray(const Value& O, const char* Key)
			{
				const Value* V = Require(O, Key, std::string());
				if (V == nullptr) return nullptr;
				if (!Doc.IsItemArray(*V))
				{
					WrongType(std::string(), Key, "an array");
					return nullptr;
				}
				return V;
			}

			bool GetInt(const Value& O, const char* Key, const std::string& Path, int& Out, int Lo, int Hi)
			{
				const Value* V = Require(O, Key, Path);
				if (V == nullptr) return false;
				if (!Doc.IsNumber(*V))
				{
					WrongType(Path, Key, "a whole number");
					return false;
				}
				const double D = V->Num;
				if (D != std::floor(D))
				{
					Faults.Error("bad_value", Join(Path, Key), "must be a whole number, found " + Num(D));
					return false;
				}
				if (D < static_cast<double>(Lo) || D > static_cast<double>(Hi))
				{
					Faults.Error("range", Join(Path, Key), "is " + Num(D) + ", allowed " + std::to_string(Lo) + " to " + std::to_string(Hi));
					return false;
				}
				Out = static_cast<int>(D);
				return true;
			}

			bool GetNum(const Value& O, const char* Key, const std::string& Path, double& Out, double Lo, double Hi)
			{
				const Value* V = Require(O, Key, Path);
				if (V == nullptr) return false;
				if (!Doc.IsNumber(*V))
				{
					WrongType(Path, Key, "a number");
					return false;
				}
				if (!(V->Num >= Lo && V->Num <= Hi))
				{
					Faults.Error("range", Join(Path, Key), "is " + Num(V->Num) + ", allowed " + Num(Lo) + " to " + Num(Hi));
					return false;
				}
				Out = V->Num;
				return true;
			}

			bool GetStr(const Value& O, const char* Key, const std::string& Path, std::string& Out, bool bRequired)
			{
				const Value* V = bRequired ? Require(O, Key, Path) : Doc.Find(O, Key);
				if (V == nullptr) return !bRequired;
				if (!Doc.IsString(*V))
				{
					WrongType(Path, Key, "a string");
					return false;
				}
				Out = Doc.Text(*V);
				return true;
			}

			bool GetBool(const Value& O, const char* Key, const std::string& Path, bool& Out)
			{
				const Value* V = Require(O, Key, Path);
				if (V == nullptr) return false;
				if (!Doc.IsBool(*V))
				{
					WrongType(Path, Key, "true or false");
					return false;
				}
				Out = V->Num != 0.0;
				return true;
			}

			template <class E>
			bool GetEnum(const Value& O, const char* Key, const std::string& Path, E& Out, bool (*Parse)(std::string_view, E&))
			{
				std::string S;
				if (!GetStr(O, Key, Path, S, true)) return false;
				if (!Parse(S, Out))
				{
					Faults.Error("bad_enum", Join(Path, Key), "\"" + S + "\" is not a known value");
					return false;
				}
				return true;
			}

			bool GetNums(const Value& O, const char* Key, const std::string& Path, size_t Expected, std::vector<double>& Out)
			{
				const Value* V = Require(O, Key, Path);
				if (V == nullptr) return false;
				if (!Doc.IsNumberArray(*V))
				{
					WrongType(Path, Key, "an array of numbers");
					return false;
				}
				const size_t Size = Doc.Size(*V);
				if (Expected != AnyLength && Size != Expected)
				{
					Faults.Error("bad_length", Join(Path, Key), "has " + std::to_string(Size) + " entries, expected " + std::to_string(Expected));
					return false;
				}
				Out.clear();
				if (V->Type == Kind::NumArray && V->Index < Doc.NumArrays.size()) Out = std::move(Doc.NumArrays[V->Index]);
				return true;
			}

			bool GetInts(const Value& O, const char* Key, const std::string& Path, int Lo, int Hi, std::vector<int>& Out)
			{
				std::vector<double> Raw;
				if (!GetNums(O, Key, Path, AnyLength, Raw)) return false;
				Out.clear();
				Out.reserve(Raw.size());
				for (size_t I = 0; I < Raw.size(); ++I)
				{
					const double D = Raw[I];
					if (D != std::floor(D) || D < static_cast<double>(Lo) || D > static_cast<double>(Hi))
					{
						Faults.Error("range", Idx(Join(Path, Key), I), "is " + Num(D) + ", allowed whole numbers " + std::to_string(Lo) + " to " + std::to_string(Hi));
						return false;
					}
					Out.push_back(static_cast<int>(D));
				}
				return true;
			}

			/** Reports the first entry outside [Lo, Hi]; returns false when there is one. */
			bool CheckRange(const std::vector<double>& A, const char* Name, const std::string& Path, double Lo, double Hi, FaultSeverity Severity, const char* Code)
			{
				for (size_t I = 0; I < A.size(); ++I)
					if (!(A[I] >= Lo && A[I] <= Hi))
					{
						Faults.Add(Severity, Code, Idx(Join(Path, Name), I), "is " + Num(A[I]) + ", expected " + Num(Lo) + " to " + Num(Hi));
						return false;
					}
				return true;
			}

			void UnknownKeys(const Value& O, const std::string& Path, std::initializer_list<const char*> Known)
			{
				const size_t N = Doc.Size(O);
				for (size_t I = 0; I < N; ++I)
				{
					const std::string& K = Doc.KeyAt(O, I);
					bool bKnown = false;
					for (const char* Name : Known)
						if (K == Name)
						{
							bKnown = true;
							break;
						}
					if (!bKnown) Faults.Info("unknown_key", Join(Path, K.c_str()), "this key is not part of schema version 1 and is ignored");
				}
			}

			// ---- header ---------------------------------------------------------------------------------------------------------

			bool ReadHeader(const Value& Root)
			{
				std::string Format;
				if (!GetStr(Root, "format", std::string(), Format, true)) return false;
				if (Format != "hts_road_graph")
				{
					Faults.Error("bad_format", "format", "is \"" + Format + "\", expected \"hts_road_graph\"");
					return false;
				}
				int Version = 0;
				if (!GetInt(Root, "version", std::string(), Version, INT_MIN, INT_MAX)) return false;
				if (Version != 1)
				{
					Faults.Error("unsupported_version", "version", "is " + std::to_string(Version) + "; this reader understands version 1");
					return false;
				}
				Graph.Version = Version;
				GetStr(Root, "region", std::string(), Graph.Region, true);
				GetStr(Root, "run", std::string(), Graph.Run, true);
				if (GetStr(Root, "drive_side", std::string(), Graph.DriveSide, true) && Graph.DriveSide != "left" && Graph.DriveSide != "right")
					Faults.Error("bad_value", "drive_side", "is \"" + Graph.DriveSide + "\", expected \"left\" or \"right\"");
				GetStr(Root, "hash", std::string(), Graph.Hash, true);
				UnknownKeys(Root, std::string(), { "format", "version", "region", "run", "drive_side", "counts", "hash", "roads", "junctions", "connectors", "places", "signals", "components" });
				return NewErrors() == 0;
			}

			void CheckCounts(const Value& Root, int NR, int NJ, int NK, int NP, int NS, int NC)
			{
				const Value* Counts = Require(Root, "counts", std::string());
				if (Counts == nullptr) return;
				if (!Doc.IsObject(*Counts))
				{
					WrongType(std::string(), "counts", "an object");
					return;
				}
				const struct { const char* Name; int Actual; } Expected[] = { { "roads", NR }, { "junctions", NJ }, { "connectors", NK }, { "places", NP }, { "signals", NS }, { "components", NC } };
				for (const auto& E : Expected)
				{
					int Declared = 0;
					if (GetInt(*Counts, E.Name, "counts", Declared, 0, INT_MAX) && Declared != E.Actual)
						Faults.Error("count_mismatch", Join("counts", E.Name), "declares " + std::to_string(Declared) + " but the file holds " + std::to_string(E.Actual));
				}
			}

			// ---- roads ----------------------------------------------------------------------------------------------------------

			bool ReadRoad(const Value& O, size_t Index, GraphRoad& R, int NJ, int NC)
			{
				const std::string P = Idx("roads", Index);
				if (!Doc.IsObject(O))
				{
					Faults.Error("bad_type", P, "must be an object");
					return false;
				}
				const int Before = Faults.ErrorCount;
				GetInt(O, "uid", P, R.Uid, INT_MIN, INT_MAX);
				GetStr(O, "key", P, R.Key, true);
				GetStr(O, "ref", P, R.Ref, false);
				GetStr(O, "name", P, R.Name, false);
				GetInt(O, "cls", P, R.Cls, 0, 5);
				GetNum(O, "width", P, R.Width, 0.0, 100.0);
				GetEnum(O, "structure", P, R.Structure, ParseStructure);
				GetBool(O, "dual", P, R.bDual);
				GetBool(O, "roundabout", P, R.bRoundabout);
				GetInt(O, "oneway", P, R.OneWay, -1, 1);
				GetInt(O, "lanes_fwd", P, R.LanesFwd, 0, 16);
				GetInt(O, "lanes_bwd", P, R.LanesBwd, 0, 16);
				GetNum(O, "speed_kmh", P, R.SpeedKmh, 1.0, 200.0);
				GetInt(O, "from_j", P, R.FromJ, -1, NJ - 1);
				GetInt(O, "to_j", P, R.ToJ, -1, NJ - 1);
				GetInt(O, "comp", P, R.Comp, -1, NC - 1);
				int N = 0;
				if (GetInt(O, "n", P, N, 2, 5000000))
				{
					const size_t Count = static_cast<size_t>(N);
					GetNums(O, "s", P, Count, R.S);
					GetNums(O, "x", P, Count, R.X);
					GetNums(O, "y", P, Count, R.Y);
					GetNums(O, "z", P, Count, R.Z);
					GetNums(O, "hdg", P, Count, R.Hdg);
					GetNums(O, "curv", P, Count, R.Curv);
					GetNums(O, "grade", P, Count, R.Grade);
					GetNums(O, "hw", P, Count, R.Hw);
					GetNums(O, "el", P, Count, R.El);
					GetNums(O, "er", P, Count, R.Er);
					GetNums(O, "vl", P, Count, R.Vl);
					GetNums(O, "vr", P, Count, R.Vr);
					GetNums(O, "dl", P, Count, R.Dl);
					GetNums(O, "dr", P, Count, R.Dr);
					GetNums(O, "sf", P, Count, R.Sf);
					GetNums(O, "sb", P, Count, R.Sb);
					GetBeyond(O, "bl", P, Count, R.Bl);
					GetBeyond(O, "br", P, Count, R.Br);
				}
				UnknownKeys(O, P, { "uid", "key", "cls", "ref", "name", "width", "structure", "dual", "roundabout", "oneway", "lanes_fwd", "lanes_bwd", "speed_kmh", "from_j", "to_j",
					"comp", "n", "s", "x", "y", "z", "hdg", "curv", "grade", "hw", "el", "er", "vl", "vr", "bl", "br", "dl", "dr", "sf", "sb" });
				if (Faults.ErrorCount == Before) ValidateRoad(R, P);
				return Faults.ErrorCount == Before;
			}

			bool GetBeyond(const Value& O, const char* Key, const std::string& Path, size_t Count, std::vector<uint8_t>& Out)
			{
				std::vector<int> Raw;
				if (!GetNumsAsInts(O, Key, Path, Count, 0, 3, Raw)) return false;
				Out.resize(Raw.size());
				for (size_t I = 0; I < Raw.size(); ++I) Out[I] = static_cast<uint8_t>(Raw[I]);
				return true;
			}

			bool GetNumsAsInts(const Value& O, const char* Key, const std::string& Path, size_t Count, int Lo, int Hi, std::vector<int>& Out)
			{
				std::vector<double> Raw;
				if (!GetNums(O, Key, Path, Count, Raw)) return false;
				Out.resize(Raw.size());
				for (size_t I = 0; I < Raw.size(); ++I)
				{
					const double D = Raw[I];
					if (D != std::floor(D) || D < static_cast<double>(Lo) || D > static_cast<double>(Hi))
					{
						Faults.Error("range", Idx(Join(Path, Key), I), "is " + Num(D) + ", allowed whole numbers " + std::to_string(Lo) + " to " + std::to_string(Hi));
						return false;
					}
					Out[I] = static_cast<int>(D);
				}
				return true;
			}

			void ValidateRoad(const GraphRoad& R, const std::string& P)
			{
				const int N = R.N();
				if (R.LanesFwd + R.LanesBwd < 1) Faults.Error("bad_lanes", P, "has no lane");
				if (R.OneWay == 0 && (R.LanesFwd < 1 || R.LanesBwd < 1)) Faults.Error("bad_lanes", P, "a two-way road needs at least one lane in each direction");
				if (R.OneWay == 1 && (R.LanesBwd != 0 || R.LanesFwd < 1)) Faults.Error("bad_lanes", P, "a road that is one-way in the direction of increasing s has lanes_bwd 0 and lanes_fwd at least 1");
				if (R.OneWay == -1 && (R.LanesFwd != 0 || R.LanesBwd < 1)) Faults.Error("bad_lanes", P, "a road that is one-way in the direction of decreasing s has lanes_fwd 0 and lanes_bwd at least 1");

				if (std::fabs(R.S[0]) > 1e-6) Faults.Error("bad_s", Idx(Join(P, "s"), 0), "must be 0 at the first station, found " + Num(R.S[0]));
				bool bLongStep = false;
				for (int I = 1; I < N; ++I)
				{
					const double Step = R.S[static_cast<size_t>(I)] - R.S[static_cast<size_t>(I - 1)];
					if (!(Step > 1e-6))
					{
						Faults.Error("not_increasing", Idx(Join(P, "s"), static_cast<size_t>(I)), "does not increase (step " + Num(Step) + " m)");
						break;
					}
					if (Step > 30.0 && !bLongStep)
					{
						bLongStep = true;
						Faults.Warning("long_step", Idx(Join(P, "s"), static_cast<size_t>(I)), "stations are " + Num(Step) + " m apart, bends and grades are sampled coarsely");
					}
				}
				CheckRange(R.X, "x", P, -MaxCoord, MaxCoord, FaultSeverity::Error, "range");
				CheckRange(R.Y, "y", P, -MaxCoord, MaxCoord, FaultSeverity::Error, "range");
				CheckRange(R.Z, "z", P, -MaxHeight, MaxHeight, FaultSeverity::Error, "range");
				CheckRange(R.Hdg, "hdg", P, -4.0 * Pi, 4.0 * Pi, FaultSeverity::Error, "range");
				if (CheckRange(R.Curv, "curv", P, -5.0, 5.0, FaultSeverity::Error, "range")) CheckRange(R.Curv, "curv", P, -1.0, 1.0, FaultSeverity::Warning, "sharp_curve");
				if (CheckRange(R.Grade, "grade", P, -1.5, 1.5, FaultSeverity::Error, "range")) CheckRange(R.Grade, "grade", P, -0.6, 0.6, FaultSeverity::Warning, "steep_grade");
				CheckRange(R.Hw, "hw", P, 0.25, 25.0, FaultSeverity::Error, "range");
				CheckRange(R.El, "el", P, 0.25, 60.0, FaultSeverity::Error, "range");
				CheckRange(R.Er, "er", P, 0.25, 60.0, FaultSeverity::Error, "range");
				CheckRange(R.Vl, "vl", P, 0.0, 100.0, FaultSeverity::Error, "range");
				CheckRange(R.Vr, "vr", P, 0.0, 100.0, FaultSeverity::Error, "range");
				CheckRange(R.Dl, "dl", P, 0.0, 5000.0, FaultSeverity::Error, "range");
				CheckRange(R.Dr, "dr", P, 0.0, 5000.0, FaultSeverity::Error, "range");
				CheckRange(R.Sf, "sf", P, 0.0, 20000.0, FaultSeverity::Error, "range");
				CheckRange(R.Sb, "sb", P, 0.0, 20000.0, FaultSeverity::Error, "range");
				for (int I = 0; I < N; ++I)
				{
					const size_t K = static_cast<size_t>(I);
					if (R.El[K] < R.Hw[K] - 1e-3)
					{
						Faults.Error("edge_inside_lanes", Idx(Join(P, "el"), K), "the drivable edge (" + Num(R.El[K]) + ") lies inside the lanes (hw " + Num(R.Hw[K]) + ")");
						break;
					}
				}
				for (int I = 0; I < N; ++I)
				{
					const size_t K = static_cast<size_t>(I);
					if (R.Er[K] < R.Hw[K] - 1e-3)
					{
						Faults.Error("edge_inside_lanes", Idx(Join(P, "er"), K), "the drivable edge (" + Num(R.Er[K]) + ") lies inside the lanes (hw " + Num(R.Hw[K]) + ")");
						break;
					}
				}
				if (R.Key.empty()) Faults.Warning("empty_key", P, "the road has no key, overrides cannot refer to it");
			}

			// ---- junctions ------------------------------------------------------------------------------------------------------

			bool ReadJunction(const Value& O, size_t Index, GraphJunction& J, int NR, int NS)
			{
				const std::string P = Idx("junctions", Index);
				if (!Doc.IsObject(O))
				{
					Faults.Error("bad_type", P, "must be an object");
					return false;
				}
				const int Before = Faults.ErrorCount;
				GetNum(O, "x", P, J.X, -MaxCoord, MaxCoord);
				GetNum(O, "y", P, J.Y, -MaxCoord, MaxCoord);
				GetNum(O, "z", P, J.Z, -MaxHeight, MaxHeight);
				GetNum(O, "r", P, J.R, 0.0, 500.0);
				GetEnum(O, "kind", P, J.Kind, ParseJunctionKind);
				GetEnum(O, "control", P, J.Control, ParseControl);
				GetInt(O, "signal", P, J.Signal, -1, NS - 1);

				if (const Value* Outline = Require(O, "outline", P))
				{
					if (!Doc.IsItemArray(*Outline)) WrongType(P, "outline", "an array of [x, y] pairs");
					else
					{
						const size_t Count = Doc.Size(*Outline);
						for (size_t I = 0; I < Count; ++I)
						{
							const Value& Pt = Doc.Item(*Outline, I);
							const std::vector<double>& XY = Doc.Numbers(Pt);
							if (Pt.Type != Kind::NumArray || XY.size() != 2 || !(std::fabs(XY[0]) <= MaxCoord) || !(std::fabs(XY[1]) <= MaxCoord))
							{
								Faults.Error("bad_value", Idx(Join(P, "outline"), I), "must be [x, y] with finite coordinates");
								break;
							}
							J.Outline.push_back(Vec2(XY[0], XY[1]));
						}
					}
				}

				if (const Value* Arms = Require(O, "arms", P))
				{
					if (!Doc.IsItemArray(*Arms)) WrongType(P, "arms", "an array of objects");
					else
					{
						const size_t Count = Doc.Size(*Arms);
						J.Arms.resize(Count);
						for (size_t I = 0; I < Count; ++I)
						{
							const std::string AP = Idx(Join(P, "arms"), I);
							const Value& A = Doc.Item(*Arms, I);
							if (!Doc.IsObject(A))
							{
								Faults.Error("bad_type", AP, "must be an object");
								continue;
							}
							GraphArm& Arm = J.Arms[I];
							GetInt(A, "road", AP, Arm.Road, 0, NR - 1);
							GetInt(A, "end", AP, Arm.End, 0, 1);
							GetNum(A, "width", AP, Arm.Width, 0.0, 100.0);
							GetInt(A, "rank", AP, Arm.Rank, 0, 100);
							GetEnum(A, "control", AP, Arm.Control, ParseControl);
							GetNum(A, "hdg", AP, Arm.Hdg, -4.0 * Pi, 4.0 * Pi);
							UnknownKeys(A, AP, { "road", "end", "width", "rank", "control", "hdg" });
						}
					}
				}
				UnknownKeys(O, P, { "x", "y", "z", "r", "kind", "control", "signal", "outline", "arms" });
				return Faults.ErrorCount == Before;
			}

			// ---- connectors -----------------------------------------------------------------------------------------------------

			bool ReadConnector(const Value& O, size_t Index, GraphConnector& C, int NJ, int NR, int NK)
			{
				const std::string P = Idx("connectors", Index);
				if (!Doc.IsObject(O))
				{
					Faults.Error("bad_type", P, "must be an object");
					return false;
				}
				const int Before = Faults.ErrorCount;
				GetInt(O, "j", P, C.J, 0, NJ - 1);
				GetInt(O, "from_road", P, C.FromRoad, 0, NR - 1);
				GetInt(O, "from_end", P, C.FromEnd, 0, 1);
				GetInt(O, "from_lane", P, C.FromLane, 0, 15);
				GetInt(O, "to_road", P, C.ToRoad, 0, NR - 1);
				GetInt(O, "to_end", P, C.ToEnd, 0, 1);
				GetInt(O, "to_lane", P, C.ToLane, 0, 15);
				GetEnum(O, "kind", P, C.Kind, ParseConnectorKind);
				std::vector<double> Bez;
				if (GetNums(O, "bez", P, 12, Bez))
				{
					for (size_t I = 0; I < 12; ++I)
					{
						const double Limit = (I % 3 == 2) ? MaxHeight : MaxCoord;
						if (!(std::fabs(Bez[I]) <= Limit))
						{
							Faults.Error("range", Idx(Join(P, "bez"), I), "is " + Num(Bez[I]) + ", expected within " + Num(Limit));
							break;
						}
						C.Bez[I] = Bez[I];
					}
				}
				GetNum(O, "len", P, C.Len, 0.01, 10000.0);
				GetNum(O, "vmax_kmh", P, C.VmaxKmh, 1.0, 200.0);
				GetInt(O, "rank", P, C.Rank, 0, 100);
				if (const Value* Conflicts = Require(O, "conflicts", P))
				{
					if (!Doc.IsItemArray(*Conflicts)) WrongType(P, "conflicts", "an array of objects");
					else
					{
						const size_t Count = Doc.Size(*Conflicts);
						C.Conflicts.resize(Count);
						for (size_t I = 0; I < Count; ++I)
						{
							const std::string CP = Idx(Join(P, "conflicts"), I);
							const Value& V = Doc.Item(*Conflicts, I);
							if (!Doc.IsObject(V))
							{
								Faults.Error("bad_type", CP, "must be an object");
								continue;
							}
							GraphConflict& Cf = C.Conflicts[I];
							GetInt(V, "other", CP, Cf.Other, 0, NK - 1);
							GetNum(V, "s", CP, Cf.S, 0.0, 10000.0);
							GetNum(V, "so", CP, Cf.So, 0.0, 10000.0);
							GetEnum(V, "kind", CP, Cf.Kind, ParseConflictKind);
							if (Cf.Other == static_cast<int>(Index)) Faults.Error("bad_value", Join(CP, "other"), "a connector cannot conflict with itself");
						}
					}
				}
				UnknownKeys(O, P, { "j", "from_road", "from_end", "from_lane", "to_road", "to_end", "to_lane", "kind", "bez", "len", "vmax_kmh", "rank", "conflicts" });
				return Faults.ErrorCount == Before;
			}

			// ---- places, signals, components -----------------------------------------------------------------------------------

			bool ReadPlace(const Value& O, size_t Index, GraphPlace& Pl, int NR)
			{
				const std::string P = Idx("places", Index);
				if (!Doc.IsObject(O))
				{
					Faults.Error("bad_type", P, "must be an object");
					return false;
				}
				const int Before = Faults.ErrorCount;
				GetEnum(O, "kind", P, Pl.Kind, ParsePlaceKind);
				GetInt(O, "road", P, Pl.Road, 0, NR - 1);
				GetNum(O, "s", P, Pl.S, 0.0, 1.0e6);
				GetNum(O, "len", P, Pl.Len, 0.0, 1.0e5);
				GetEnum(O, "side", P, Pl.Side, ParsePlaceSide);
				GetNum(O, "width", P, Pl.Width, 0.0, 100.0);
				GetNum(O, "x", P, Pl.X, -MaxCoord, MaxCoord);
				GetNum(O, "y", P, Pl.Y, -MaxCoord, MaxCoord);
				GetNum(O, "z", P, Pl.Z, -MaxHeight, MaxHeight);
				UnknownKeys(O, P, { "kind", "road", "s", "len", "side", "width", "x", "y", "z" });
				return Faults.ErrorCount == Before;
			}

			bool ReadSignal(const Value& O, size_t Index, GraphSignal& S, int NJ, int NK)
			{
				const std::string P = Idx("signals", Index);
				if (!Doc.IsObject(O))
				{
					Faults.Error("bad_type", P, "must be an object");
					return false;
				}
				const int Before = Faults.ErrorCount;
				GetInt(O, "junction", P, S.Junction, 0, NJ - 1);
				GetNum(O, "cycle", P, S.Cycle, 1.0, 600.0);
				if (const Value* Phases = Require(O, "phases", P))
				{
					if (!Doc.IsItemArray(*Phases)) WrongType(P, "phases", "an array of objects");
					else
					{
						const size_t Count = Doc.Size(*Phases);
						S.Phases.resize(Count);
						for (size_t I = 0; I < Count; ++I)
						{
							const std::string PP = Idx(Join(P, "phases"), I);
							const Value& V = Doc.Item(*Phases, I);
							if (!Doc.IsObject(V))
							{
								Faults.Error("bad_type", PP, "must be an object");
								continue;
							}
							GraphPhase& Ph = S.Phases[I];
							GetNum(V, "start", PP, Ph.Start, 0.0, 600.0);
							GetNum(V, "green", PP, Ph.Green, 0.0, 600.0);
							GetNum(V, "amber", PP, Ph.Amber, 0.0, 60.0);
							GetInts(V, "connectors", PP, 0, NK - 1, Ph.Connectors);
						}
					}
				}
				UnknownKeys(O, P, { "junction", "cycle", "phases" });
				return Faults.ErrorCount == Before;
			}

			bool ReadComponent(const Value& O, size_t Index, GraphComponent& C, int NR)
			{
				const std::string P = Idx("components", Index);
				if (!Doc.IsObject(O))
				{
					Faults.Error("bad_type", P, "must be an object");
					return false;
				}
				const int Before = Faults.ErrorCount;
				GetInts(O, "roads", P, 0, NR - 1, C.Roads);
				GetNum(O, "length", P, C.Length, 0.0, 1.0e8);
				GetBool(O, "spawn", P, C.bSpawn);
				UnknownKeys(O, P, { "roads", "length", "spawn" });
				return Faults.ErrorCount == Before;
			}

			// ---- cross checks (every index is valid here) -----------------------------------------------------------------------

			/** Lane-centre point where a connector meets a road end. bArriving: the connector leaves the road there. */
			Vec2 EndLanePoint(const GraphRoad& R, int End, bool bArriving, int Lane) const
			{
				const int Station = End == 0 ? 0 : R.N() - 1;
				const bool bForward = bArriving ? (End == 1) : (End == 0);
				return R.PointAt(Station, R.LaneCenterD(Station, bForward, Lane));
			}

			void CrossCheck()
			{
				// every arm names a road end that points back at this junction
				for (size_t J = 0; J < Graph.Junctions.size(); ++J)
				{
					const GraphJunction& Jn = Graph.Junctions[J];
					for (size_t A = 0; A < Jn.Arms.size(); ++A)
					{
						const GraphArm& Arm = Jn.Arms[A];
						const GraphRoad& R = Graph.Roads[static_cast<size_t>(Arm.Road)];
						const int Back = Arm.End == 0 ? R.FromJ : R.ToJ;
						if (Back != static_cast<int>(J))
							Faults.Error("arm_mismatch", Idx(Join(Idx("junctions", J), "arms"), A),
								"road " + std::to_string(Arm.Road) + " end " + std::to_string(Arm.End) + " belongs to junction " + std::to_string(Back) + ", not to this one");
					}
				}
				// every road end that names a junction is listed among its arms
				for (size_t I = 0; I < Graph.Roads.size(); ++I)
				{
					const GraphRoad& R = Graph.Roads[I];
					if (R.FromJ >= 0 && Graph.FindArm(R.FromJ, static_cast<int>(I), 0) < 0)
						Faults.Warning("arm_missing", Join(Idx("roads", I), "from_j"), "junction " + std::to_string(R.FromJ) + " has no arm for the start of this road");
					if (R.ToJ >= 0 && Graph.FindArm(R.ToJ, static_cast<int>(I), 1) < 0)
						Faults.Warning("arm_missing", Join(Idx("roads", I), "to_j"), "junction " + std::to_string(R.ToJ) + " has no arm for the end of this road");
				}
				// connectors
				for (size_t K = 0; K < Graph.Connectors.size() && !TooMany(); ++K)
				{
					const GraphConnector& C = Graph.Connectors[K];
					const std::string P = Idx("connectors", K);
					const GraphRoad& From = Graph.Roads[static_cast<size_t>(C.FromRoad)];
					const GraphRoad& To = Graph.Roads[static_cast<size_t>(C.ToRoad)];
					if (Graph.FindArm(C.J, C.FromRoad, C.FromEnd) < 0) Faults.Error("connector_arm", Join(P, "from_road"), "junction " + std::to_string(C.J) + " has no arm for this road end");
					if (Graph.FindArm(C.J, C.ToRoad, C.ToEnd) < 0) Faults.Error("connector_arm", Join(P, "to_road"), "junction " + std::to_string(C.J) + " has no arm for this road end");
					const int ArrivingLanes = C.FromEnd == 1 ? From.LanesFwd : From.LanesBwd;
					const int LeavingLanes = C.ToEnd == 0 ? To.LanesFwd : To.LanesBwd;
					if (C.FromLane >= ArrivingLanes) Faults.Error("connector_lane", Join(P, "from_lane"), "lane " + std::to_string(C.FromLane) + " does not exist (the road has " + std::to_string(ArrivingLanes) + " arriving lanes at that end)");
					if (C.ToLane >= LeavingLanes) Faults.Error("connector_lane", Join(P, "to_lane"), "lane " + std::to_string(C.ToLane) + " does not exist (the road has " + std::to_string(LeavingLanes) + " leaving lanes at that end)");
					if (NewErrors() == 0 && Options.bCheckConnectorEnds)
					{
						const Vec2 A = EndLanePoint(From, C.FromEnd, true, C.FromLane);
						const Vec2 B = EndLanePoint(To, C.ToEnd, false, C.ToLane);
						const double DA = (A - Vec2(C.Bez[0], C.Bez[1])).Length();
						const double DB = (B - Vec2(C.Bez[9], C.Bez[10])).Length();
						if (DA > Options.ConnectorEndTolerance)
							Faults.Warning("connector_start_off_lane", Join(P, "bez"), "starts " + Num(DA) + " m from the lane centre where the road ends");
						if (DB > Options.ConnectorEndTolerance)
							Faults.Warning("connector_end_off_lane", Join(P, "bez"), "ends " + Num(DB) + " m from the lane centre where the next road begins");
					}
					// conflicts should be listed on both connectors
					for (size_t Cf = 0; Cf < C.Conflicts.size(); ++Cf)
					{
						const GraphConflict& X = C.Conflicts[Cf];
						bool bFound = false;
						for (const GraphConflict& Y : Graph.Connectors[static_cast<size_t>(X.Other)].Conflicts)
							if (Y.Other == static_cast<int>(K))
							{
								bFound = true;
								break;
							}
						if (!bFound) Faults.Warning("conflict_not_symmetric", Idx(Join(P, "conflicts"), Cf), "connector " + std::to_string(X.Other) + " does not list this connector back");
					}
				}
				// signals refer to connectors of their own junction
				for (size_t S = 0; S < Graph.Signals.size(); ++S)
				{
					const GraphSignal& Sg = Graph.Signals[S];
					for (size_t Ph = 0; Ph < Sg.Phases.size(); ++Ph)
						for (int K : Sg.Phases[Ph].Connectors)
							if (Graph.Connectors[static_cast<size_t>(K)].J != Sg.Junction)
								Faults.Error("signal_connector", Idx(Join(Idx(Join(Idx("signals", S), "phases"), Ph), "connectors"), 0), "connector " + std::to_string(K) + " belongs to another junction");
				}
				// components list the roads that name them
				for (size_t I = 0; I < Graph.Roads.size(); ++I)
				{
					const int C = Graph.Roads[I].Comp;
					if (C < 0) continue;
					bool bListed = false;
					for (int R : Graph.Components[static_cast<size_t>(C)].Roads)
						if (R == static_cast<int>(I))
						{
							bListed = true;
							break;
						}
					if (!bListed) Faults.Warning("component_mismatch", Join(Idx("roads", I), "comp"), "component " + std::to_string(C) + " does not list this road");
				}
				// keys and uids should be unique
				std::unordered_set<std::string> Keys;
				std::unordered_set<int> Uids;
				for (size_t I = 0; I < Graph.Roads.size(); ++I)
				{
					const GraphRoad& R = Graph.Roads[I];
					if (!R.Key.empty() && !Keys.insert(R.Key).second) Faults.Warning("duplicate_key", Join(Idx("roads", I), "key"), "\"" + R.Key + "\" is used by another road");
					if (!Uids.insert(R.Uid).second) Faults.Warning("duplicate_uid", Join(Idx("roads", I), "uid"), "uid " + std::to_string(R.Uid) + " is used by another road");
				}
			}

			void CheckHash()
			{
				if (Graph.Hash.size() != 16)
				{
					Faults.Error("bad_hash", "hash", "must be 16 hex digits");
					return;
				}
				for (char C : Graph.Hash)
					if (!IsHex(C))
					{
						Faults.Error("bad_hash", "hash", "must be 16 hex digits");
						return;
					}
				uint64_t Computed = 0;
				if (!ComputeGraphTextHash(Text, Computed))
				{
					Faults.Error("hash_not_found", "hash", "the hash value could not be located in the text");
					return;
				}
				static const char Digits[] = "0123456789abcdef";
				std::string Hex(16, '0');
				for (int I = 0; I < 16; ++I) Hex[static_cast<size_t>(I)] = Digits[(Computed >> ((15 - I) * 4)) & 15u];
				std::string Stored = Graph.Hash;
				for (char& C : Stored) C = LowerHex(C);
				if (Stored != Hex) Faults.Error("hash_mismatch", "hash", "the file says " + Stored + " but its text hashes to " + Hex + " (edited or cut short?)");
			}
		};
	}

	bool ComputeGraphTextHash(std::string_view Text, uint64_t& OutHash, size_t* OutValueOffset)
	{
		const std::string_view Key = "\"hash\"";
		const size_t Limit = Text.size() < 4096 ? Text.size() : 4096;
		size_t Pos = 0;
		while (Pos < Limit)
		{
			const size_t At = Text.find(Key, Pos);
			if (At == std::string_view::npos || At >= Limit) return false;
			size_t Q = At + Key.size();
			while (Q < Text.size() && (Text[Q] == ' ' || Text[Q] == '\t' || Text[Q] == '\n' || Text[Q] == '\r')) ++Q;
			if (Q < Text.size() && Text[Q] == ':')
			{
				++Q;
				while (Q < Text.size() && (Text[Q] == ' ' || Text[Q] == '\t' || Text[Q] == '\n' || Text[Q] == '\r')) ++Q;
				if (Q < Text.size() && Text[Q] == '"' && Q + 17 < Text.size() && Text[Q + 17] == '"')
				{
					bool bHex = true;
					for (size_t I = 1; I <= 16; ++I)
						if (!IsHex(Text[Q + I])) bHex = false;
					if (bHex)
					{
						const size_t Value = Q + 1;
						uint64_t H = Fnv1a64(Text.data(), Value);
						H = Fnv1a64("0000000000000000", 16, H);
						H = Fnv1a64(Text.data() + Value + 16, Text.size() - (Value + 16), H);
						OutHash = H;
						if (OutValueOffset != nullptr) *OutValueOffset = Value;
						return true;
					}
				}
			}
			Pos = At + 1;
		}
		return false;
	}

	bool LoadRoadGraph(std::string_view Text, RoadGraph& Out, FaultList& Faults, const LoadOptions& Options)
	{
		Out.Clear();
		const int ErrorsBefore = Faults.ErrorCount;
		Json::Document Doc;
		Json::ParseError Err;
		if (!Doc.Parse(Text, Err))
		{
			Faults.Error("parse", std::string(), Err.ToString());
			return false;
		}
		Loader L(Doc, Faults, Options, Out, Text);
		L.Run();
		if (Faults.ErrorCount > ErrorsBefore)
		{
			Out.Clear();
			return false;
		}
		return true;
	}
}
