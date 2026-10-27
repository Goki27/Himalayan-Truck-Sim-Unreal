// The specs the tests drive (Harness.h: MakeYakSpec = the Yak 6x4 flatbed, MakeMonalSpec, MakeBoxTrailerSpec) are copies of the specs of the game. A copy drifts: this test reads the numbers out of the game's data
// (Data/Vehicles/catalogue.json for the Yak and the Monal, the trailer's factory function in Vehicle/HtsVehicleSpec.cpp, the trailer is not in the catalogue yet) and compares them with the copies, so that a change of
// a game spec cannot leave the realism tests proving another truck. Plain C++, no Unreal; the files are found from the path of this source.
#include "HtsTest.h"
#include "Harness.h"

#include <fstream>
#include <map>
#include <regex>
#include <sstream>

using namespace HtsVeh;

namespace
{
	// ------------------------------------------------------------------------------------------------ a small JSON tree (the catalogue is machine written)
	struct J
	{
		enum Type { Null, Num, Str, Bool, Arr, Obj } T = Null;
		double N = 0.0;
		std::string S;
		std::vector<J> A;
		std::vector<std::pair<std::string, J>> O;
		const J* Get(const std::string& K) const { for (const auto& KV : O) if (KV.first == K) return &KV.second; return nullptr; }
		double Number(const std::string& K, double Def = std::nan("")) const { const J* V = Get(K); return V && (V->T == Num || V->T == Bool) ? V->N : Def; }
	};

	struct Reader
	{
		const std::string& X; size_t P = 0; bool bOk = true;
		explicit Reader(const std::string& Text) : X(Text) {}
		void Ws() { while (P < X.size() && std::isspace(static_cast<unsigned char>(X[P]))) ++P; }
		J Value()
		{
			Ws();
			J V;
			if (P >= X.size()) { bOk = false; return V; }
			const char C = X[P];
			if (C == '{') { ++P; V.T = J::Obj; Ws(); if (X[P] == '}') { ++P; return V; } for (;;) { Ws(); const J K = Value(); Ws(); if (X[P] != ':') { bOk = false; return V; } ++P; J Val = Value(); V.O.emplace_back(K.S, std::move(Val)); Ws(); if (X[P] == ',') { ++P; continue; } if (X[P] == '}') { ++P; break; } bOk = false; return V; } }
			else if (C == '[') { ++P; V.T = J::Arr; Ws(); if (X[P] == ']') { ++P; return V; } for (;;) { V.A.push_back(Value()); Ws(); if (X[P] == ',') { ++P; continue; } if (X[P] == ']') { ++P; break; } bOk = false; return V; } }
			else if (C == '"') { ++P; V.T = J::Str; while (P < X.size() && X[P] != '"') { if (X[P] == '\\') ++P; V.S += X[P++]; } ++P; }
			else if (X.compare(P, 4, "true") == 0) { V.T = J::Bool; V.N = 1.0; P += 4; }
			else if (X.compare(P, 5, "false") == 0) { V.T = J::Bool; V.N = 0.0; P += 5; }
			else if (X.compare(P, 4, "null") == 0) { P += 4; }
			else { size_t E = P; while (E < X.size() && (std::isdigit(static_cast<unsigned char>(X[E])) || X[E] == '-' || X[E] == '+' || X[E] == '.' || X[E] == 'e' || X[E] == 'E')) ++E; if (E == P) { bOk = false; return V; } V.T = J::Num; V.N = std::stod(X.substr(P, E - P)); P = E; }
			return V;
		}
	};

	std::string RepoFile(const char* Relative)
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == '\\') C = '/';
		const size_t I = P.rfind("/Tests/VehicleCore/");
		return I == std::string::npos ? std::string() : P.substr(0, I) + "/" + Relative;
	}

	std::string ReadAll(const std::string& Path)
	{
		std::ifstream F(Path, std::ios::binary);
		std::stringstream SS; SS << F.rdbuf();
		return SS.str();
	}

	/** The "spec" object of the catalogue entry with this id. */
	bool CatalogueSpec(const std::string& Id, J& Out)
	{
		const std::string Text = ReadAll(RepoFile("Data/Vehicles/catalogue.json"));
		if (Text.empty()) return false;
		Reader R(Text);
		const J Root = R.Value();
		if (!R.bOk) return false;
		const J* List = &Root;
		if (Root.T == J::Obj) { for (const auto& KV : Root.O) if (KV.second.T == J::Arr) { List = &KV.second; break; } }
		for (const J& E : List->A)
		{
			const J* IdV = E.Get("id");
			if (IdV && IdV->S == Id) { const J* S = E.Get("spec"); if (!S) return false; Out = *S; return true; }
		}
		return false;
	}

	/** A number of the game spec: the catalogue's, else the default of the UPROPERTY in HtsVehicleSpec.h (the catalogue writer leaves out what equals the default). */
	double GameNumber(const J& G, const std::string& Key)
	{
		const double V = G.Number(Key);
		if (!std::isnan(V)) return V;
		static const std::string Header = ReadAll(RepoFile("Source/HimalayanTruckSim/Vehicle/HtsVehicleSpec.h"));
		const std::regex Rx(std::string(R"((?:float|int32)\s+)") + Key + R"(\s*=\s*(-?(?:[0-9]+\.?[0-9]*|\.[0-9]+)(?:[eE][-+]?[0-9]+)?)f?\s*;)");          // 3, 3.5f, 235.f, 3.42e-4f
		std::smatch M;
		if (std::regex_search(Header, M, Rx)) return std::stod(M[1]);
		return std::nan("");
	}

	void Same(double Game, double Mine, const char* Key, const char* Where, double Eps = 1e-3)
	{
		if (std::isnan(Game)) { HTS_FAIL(std::string(Where) + ": the game data has no number " + Key); return; }
		HTS_CHECK_MSG(std::fabs(Game - Mine) <= Eps * std::max(1.0, std::fabs(Mine)), std::string(Where) + ": " + Key + " is " + HtsTest::Show(Game) + " in the game and " + HtsTest::Show(Mine) + " in the test copy");
	}

	void CompareSpec(const J& G, const Spec& S, const char* W)
	{
#define SAME(Field) Same(GameNumber(G, #Field), static_cast<double>(S.Field), #Field, W)
		SAME(TyreGrip); SAME(RollingResistance); SAME(DragArea); SAME(PeakTorqueNm); SAME(Horsepower); SAME(IdleRpm); SAME(PeakTorqueRpm); SAME(RatedRpm); SAME(RedlineRpm);
		SAME(IdleTorqueFraction); SAME(FrictionTorqueFraction); SAME(RevUpTime); SAME(TurboLag); SAME(TurboOffTorque); SAME(ReverseRatio); SAME(FinalDrive); SAME(DrivetrainEfficiency);
		SAME(UpshiftRpm); SAME(UpshiftRpmLight); SAME(DownshiftRpm); SAME(ClutchEngageRpm); SAME(StartGear); SAME(GovernorKmh); SAME(AutoShiftTime);
		SAME(MaxBrakeDecelG); SAME(BrakeApplyTime); SAME(ParkingBrakeG); SAME(EngineBrakeLevels); SAME(ExhaustBrakeTorqueFraction);
		SAME(TransferHigh); SAME(TransferLow); SAME(EngineInertia); SAME(AltitudeFullPowerM); SAME(AltitudePowerLossPerKm); SAME(BrakeLoadSensing);
		SAME(BrakeThermalMassKJ); SAME(BrakeCooling); SAME(FadeStartTemp); SAME(FadeFullTemp); SAME(MinBrakeEffectiveness);
#undef SAME
		Same(G.Number("bABS", 0.0), S.bABS ? 1.0 : 0.0, "bABS", W);
		const J* Gears = G.Get("GearRatios");
		if (!Gears) { HTS_FAIL(std::string(W) + ": no gear ratios in the game data"); return; }
		HTS_CHECK_MSG(Gears->A.size() == S.GearRatios.size(), std::string(W) + ": the number of gears differs");
		for (size_t I = 0; I < std::min(Gears->A.size(), S.GearRatios.size()); ++I) Same(Gears->A[I].N, S.GearRatios[I], ("gear " + std::to_string(I + 1)).c_str(), W);
		const J* Axles = G.Get("Axles");
		if (!Axles) { HTS_FAIL(std::string(W) + ": no axles"); return; }
		HTS_CHECK_MSG(Axles->A.size() == S.Axles.size(), std::string(W) + ": the number of axles differs");
		for (size_t I = 0; I < std::min(Axles->A.size(), S.Axles.size()); ++I)
		{
			const J& A = Axles->A[I]; const AxleSpec& M = S.Axles[I];
			const std::string Ax = std::string(W) + " axle " + std::to_string(I + 1);
			Same(A.Number("X"), M.X, "X", Ax.c_str()); Same(A.Number("HalfTrack"), M.HalfTrack, "HalfTrack", Ax.c_str()); Same(A.Number("TyreRadius"), M.TyreRadius, "TyreRadius", Ax.c_str());
			Same(A.Number("TyreWidth"), M.TyreWidth, "TyreWidth", Ax.c_str()); Same(A.Number("Travel"), M.Travel, "Travel", Ax.c_str());
			Same(A.Number("MaxSteerDeg"), M.MaxSteerDeg, "MaxSteerDeg", Ax.c_str()); Same(A.Number("bDriven"), M.bDriven ? 1.0 : 0.0, "bDriven", Ax.c_str()); Same(A.Number("bSteered"), M.bSteered ? 1.0 : 0.0, "bSteered", Ax.c_str());
			Same(A.Number("AntiRoll"), M.AntiRoll, "AntiRoll", Ax.c_str());
		}
	}
}

HTS_TEST(SpecParity_Yak_Flatbed_Matches_The_Catalogue)
{
	J G;
	HTS_REQUIRE(CatalogueSpec("heavy_yak", G));
	CompareSpec(G, MakeYakSpec(true), "Yak 6x4 (heavy_yak)");
	Same(G.Number("KerbTonnes"), YakKerbT, "KerbTonnes", "Yak");
	Same(G.Number("MaxCargoTonnes"), YakCargoT, "MaxCargoTonnes", "Yak");
}

HTS_TEST(SpecParity_Monal_Matches_The_Catalogue)
{
	J G;
	HTS_REQUIRE(CatalogueSpec("artic_monal", G));
	CompareSpec(G, MakeMonalSpec(true), "Monal (artic_monal)");
	Same(G.Number("KerbTonnes"), 9.1, "KerbTonnes", "Monal");
}

HTS_TEST(SpecParity_The_Centre_Of_Gravity_Of_The_Tests_Is_The_Games)
{
	// the realism tests build the Yak's centre of gravity themselves (Harness.h YakCog: a share of the weight on the steered axle by the lever rule, the cargo at x -1.764, z 2.0); the game builds it from
	// CogXEmpty / CogXLoaded / CogHeight* of the catalogue (HtsTruckPawn::SetupSim). They must be the same place, else the braking, load transfer and axle-load numbers are those of another truck
	J G;
	HTS_REQUIRE(CatalogueSpec("heavy_yak", G));
	const Spec S = MakeYakSpec(true);
	const V3 Empty = YakCog(S), Laden = YakCog(S, YakCargoT);
	Same(G.Number("CogXEmpty"), Empty.X, "CogXEmpty", "Yak", 0.01);
	Same(G.Number("CogXLoaded"), Laden.X, "CogXLoaded", "Yak", 0.03);
	Same(G.Number("CogHeightEmpty"), Empty.Z, "CogHeightEmpty", "Yak", 0.01);
	Same(G.Number("CogHeightLoaded"), Laden.Z, "CogHeightLoaded", "Yak", 0.06);
	J M;
	HTS_REQUIRE(CatalogueSpec("artic_monal", M));
	Same(M.Number("CogXEmpty"), 0.66, "CogXEmpty", "Monal", 0.02);
	Same(M.Number("CogHeightEmpty"), 1.15, "CogHeightEmpty", "Monal", 0.01);
	const J* Fifth = M.Get("FifthWheel");
	if (Fifth && Fifth->A.size() == 3) { Same(Fifth->A[0].N, -3.1, "FifthWheel.X", "Monal", 0.02); Same(Fifth->A[2].N, 1.39, "FifthWheel.Z", "Monal", 0.02); }
}

namespace
{
	/** A number assigned in the factory function of the trailer in HtsVehicleSpec.cpp: "<Name> = <number>f". */
	double TrailerNumber(const std::string& Body, const std::string& Name)
	{
		const std::regex Rx(Name + R"(\s*=\s*(-?[0-9]+(?:\.[0-9]*)?)f?\s*;)");
		std::smatch M;
		return std::regex_search(Body, M, Rx) ? std::stod(M[1]) : std::nan("");
	}
}

HTS_TEST(SpecParity_Box136_Trailer_Matches_The_Factory_Spec)
{
	// the trailer is not in the catalogue yet: the numbers of the factory function MakeBox136
	const std::string Text = ReadAll(RepoFile("Source/HimalayanTruckSim/Vehicle/HtsVehicleSpec.cpp"));
	const size_t A = Text.find("UHtsVehicleSpec::MakeBox136("), B = Text.find("float UHtsVehicleSpec::", A);
	HTS_REQUIRE(A != std::string::npos && B != std::string::npos);
	const std::string Body = Text.substr(A, B - A);
	const Spec S = MakeBoxTrailerSpec();
	Same(TrailerNumber(Body, R"(A1\.X)"), S.Axles[0].X, "A1.X", "Box136");
	Same(TrailerNumber(Body, R"(A2\.X)"), S.Axles[1].X, "A2.X", "Box136");
	Same(TrailerNumber(Body, R"(A1\.HalfTrack)"), S.Axles[0].HalfTrack, "A1.HalfTrack", "Box136");
	Same(TrailerNumber(Body, R"(A1\.TyreRadius)"), S.Axles[0].TyreRadius, "A1.TyreRadius", "Box136");
	Same(TrailerNumber(Body, R"(A1\.TyreWidth)"), S.Axles[0].TyreWidth, "A1.TyreWidth", "Box136");
	Same(TrailerNumber(Body, R"(A1\.Travel)"), S.Axles[0].Travel, "A1.Travel", "Box136");
	Same(TrailerNumber(Body, R"(A1\.AntiRoll)"), S.Axles[0].AntiRoll, "A1.AntiRoll", "Box136");
	Same(TrailerNumber(Body, R"(S->TyreGrip)"), S.TyreGrip, "TyreGrip", "Box136");
	Same(TrailerNumber(Body, R"(S->RollingResistance)"), S.RollingResistance, "RollingResistance", "Box136");
	Same(TrailerNumber(Body, R"(S->DragArea)"), S.DragArea, "DragArea", "Box136");
	Same(TrailerNumber(Body, R"(S->MaxBrakeDecelG)"), S.MaxBrakeDecelG, "MaxBrakeDecelG", "Box136");
	Same(TrailerNumber(Body, R"(S->BrakeApplyTime)"), S.BrakeApplyTime, "BrakeApplyTime", "Box136");
	Same(TrailerNumber(Body, R"(S->KerbTonnes)"), 7.4, "KerbTonnes", "Box136");
	Same(TrailerNumber(Body, R"(S->MaxCargoTonnes)"), 24.0, "MaxCargoTonnes", "Box136");
	HTS_CHECK_MSG(Body.find("Kingpin = FVector(0.f, 0.f, 1.26f)") != std::string::npos, "Box136: the kingpin at (0, 0, 1.26)");
}

HTS_TEST(SpecParity_Factory_Yak_Cog_Matches_The_Catalogue)
{
	// the factory KrAZ spec (the fallback when no catalogue entry is found) said CogXEmpty 0.75 / CogXLoaded -0.55 under a comment "about 36 % of the kerb weight on the steer axle": by the lever rule that is
	// 53 % empty and 30 % (8.2 t, over the legal 7.5 t) laden, a nose-heavy truck with too little weight on its drive axles. The catalogue (the data the game uses) has -0.167 / -1.064 = 37 % / 21 %
	const std::string Text = ReadAll(RepoFile("Source/HimalayanTruckSim/Vehicle/HtsVehicleSpec.cpp"));
	const size_t A = Text.find("UHtsVehicleSpec::MakeYak6x4("), B = Text.find("UHtsVehicleSpec* UHtsVehicleSpec::Make", A + 10);
	HTS_REQUIRE(A != std::string::npos && B != std::string::npos);
	const std::string Body = Text.substr(A, B - A);
	J G;
	HTS_REQUIRE(CatalogueSpec("heavy_yak", G));
	Same(TrailerNumber(Body, R"(S->CogXEmpty)"), G.Number("CogXEmpty"), "CogXEmpty", "factory Yak", 0.01);
	Same(TrailerNumber(Body, R"(S->CogXLoaded)"), G.Number("CogXLoaded"), "CogXLoaded", "factory Yak", 0.01);
	Same(TrailerNumber(Body, R"(S->CogHeightEmpty)"), G.Number("CogHeightEmpty"), "CogHeightEmpty", "factory Yak", 0.01);
	Same(TrailerNumber(Body, R"(S->CogHeightLoaded)"), G.Number("CogHeightLoaded"), "CogHeightLoaded", "factory Yak", 0.01);
}

namespace
{
	/** The speed at an engine speed in the top gear (the high range of a transfer box), from the catalogue entry: the mean radius of the driven tyres. */
	double TopGearKmh(const J& G, double Rpm)
	{
		const J* Gears = G.Get("GearRatios");
		const J* Axles = G.Get("Axles");
		if (!Gears || Gears->A.empty() || !Axles) return 0.0;
		double R = 0.0; int N = 0;
		for (const J& A : Axles->A) if (A.Number("bDriven", 0.0) > 0.5) { R += A.Number("TyreRadius"); ++N; }
		if (N == 0) return 0.0;
		const double Ratio = Gears->A.back().N * G.Number("FinalDrive") * G.Number("TransferHigh", 1.0);
		return Rpm * RpmToRad / Ratio * (R / N) * 3.6;
	}
}

// ---- every truck of the catalogue against its sources (Docs/Research/TRUCK_PHYSICS_REFERENCE.md sections 6 and 7): the engine, the gearing's top speed, the masses against the published gross, ABS
// by the era of the truck, India's 60 km/h speed governors (CMVR Rule 118) for the dumper and the tankers
HTS_TEST(SpecParity_Fleet_Numbers_Match_Their_Sources)
{
	struct Row { const char* Id; double Hp, Nm, RatedRpm, GrossMax, Governor; bool bAbs; };
	const Row Rows[] = {
		{ "heavy_tahr", 236.0 / 0.7457, 1250.0, 2200.0, 28.0, 80.0, true },   // BharatBenz 2832CM: 236 kW at 2200, 1250 Nm, 28,000 kg; ABS (2828C); 80 km/h (CMVR 118) (D-TRUCK1)
		{ "heavy_yak", 240.0, 883.0, 2100.0, 24.0, 75.0, false },           // AutoKrAZ KrAZ-250: 176 kW (240 PS) at 2100, 883 Nm, gross 24.0 t
		{ "heavy_yak_tanker", 240.0, 883.0, 2100.0, 24.0, 60.0, false },
		{ "heavy_yak_cement", 240.0, 883.0, 2100.0, 24.0, 60.0, false },
		{ "heavy_yak_mixer", 240.0, 883.0, 2100.0, 24.0, 75.0, false },
		{ "heavy_yak_dump", 240.0, 883.0, 2100.0, 23.515, 60.0, false },    // AutoKrAZ KrAZ-256B1: kerb 10,850 kg, 12,500 kg, gross 23,515 kg
		{ "heavy_markhor", 290.0, 809.0, 2650.0, 26.0, 73.0, false },         // Magirus-Deutz 290 D 26 K: 290 PS at 2650, 809 Nm, gross 26 t, 73 km/h (secondary)
		{ "artic_monal", 475.0, 2304.0, 1700.0, 0.0, 80.0, true },               // Cat CT680: CT13 475 hp at 1700 rpm, 2304 Nm at 1000 rpm; ABS (FMVSS 121, UN R13 5.2.1.22)
	};
	for (const Row& R : Rows)
	{
		J G;
		HTS_REQUIRE(CatalogueSpec(R.Id, G));
		Same(G.Number("Horsepower"), R.Hp, "Horsepower", R.Id);
		Same(G.Number("PeakTorqueNm"), R.Nm, "PeakTorqueNm", R.Id, 0.002);
		Same(G.Number("RatedRpm"), R.RatedRpm, "RatedRpm", R.Id);
		Same(GameNumber(G, "GovernorKmh"), R.Governor, "GovernorKmh", R.Id);
		Same(G.Number("bABS", 0.0), R.bAbs ? 1.0 : 0.0, "bABS", R.Id);
		if (R.GrossMax > 0.0) HTS_CHECK_MSG(G.Number("KerbTonnes") + G.Number("MaxCargoTonnes") <= R.GrossMax + 1e-6, std::string(R.Id) + ": kerb + cargo over the published gross");
	}
	// the KrAZ-256B1 dump: the maker's masses
	J D;
	HTS_REQUIRE(CatalogueSpec("heavy_yak_dump", D));
	Same(D.Number("KerbTonnes"), 10.85, "KerbTonnes", "dump");
	Same(D.Number("MaxCargoTonnes"), 12.5, "MaxCargoTonnes", "dump");
	// the gearing reaches what the trucks are listed at: the KrAZ family at its 2275 rpm 62-75 km/h (the KrAZ-257B1 with the same driveline 68, the KrAZ-256B1 68), the Magirus 73 km/h at its rated speed
	J K, M;
	HTS_REQUIRE(CatalogueSpec("heavy_yak", K) && CatalogueSpec("heavy_markhor", M));
	const double KTop = TopGearKmh(K, K.Number("RedlineRpm")), MTop = TopGearKmh(M, M.Number("RatedRpm"));
	std::printf("    top gear: the KrAZ %.1f km/h at %.0f rpm, the Magirus %.1f km/h at %.0f rpm\n", KTop, K.Number("RedlineRpm"), MTop, M.Number("RatedRpm"));
	HTS_CHECK_MSG(KTop > 62.0 && KTop < 75.0, "the KrAZ's top gear: " + HtsTest::Show(KTop));
	HTS_CHECK_MSG(std::fabs(MTop - 73.0) < 0.05 * 73.0, "the Magirus's top gear: " + HtsTest::Show(MTop));
}

// the player's first truck (D-TRUCK1): the copy the tests drive (Harness.h MakeTahrSpec) is the catalogue's heavy_tahr
HTS_TEST(SpecParity_Tahr_Matches_The_Catalogue)
{
	J G;
	HTS_REQUIRE(CatalogueSpec("heavy_tahr", G));
	CompareSpec(G, MakeTahrSpec(true), "Tahr 6x4 (heavy_tahr)");
	Same(G.Number("KerbTonnes"), TahrKerbT, "KerbTonnes", "heavy_tahr");
	Same(G.Number("MaxCargoTonnes"), TahrCargoT, "MaxCargoTonnes", "heavy_tahr");
}
