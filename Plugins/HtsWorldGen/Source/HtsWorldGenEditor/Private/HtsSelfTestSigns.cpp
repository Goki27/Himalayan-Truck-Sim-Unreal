#include "HtsSelfTest.h"
#include "HtsSigns.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <cstring>

/**
 * The acceptance tests of the signs (SG01-SG10, HtsSignsAudit.cpp) on a small map: an NH with a 32 m bridge, a district road leaving it at a T junction, three places. One board that is right
 * (it must pass every test) and one control per detector that is wrong in exactly one way (a board in a lane, floating, buried, on the deck, beside a road that does not exist, naming the wrong arm,
 * showing the wrong arrow). A detector that does not see its control is broken; a detector that flags the good board is too strict. The signs are made by hand here (no kit, no places file): the
 * generator itself is compared with the Python reference by Tests/SignsCore.
 */
using namespace HtsSelfTest;

namespace
{
	struct FSignSpec
	{
		FString Id, Type;
		double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 180.0, W = 3.2, Lateral = 11.0, Before = 0.0;
		int32 Road = -1, Junction = -1;
		FString Dests;           // a JSON array of lines, "[]" for none
	};

	FString Manifest(const TArray<FSignSpec>& Signs)
	{
		FString J = TEXT("{\"signs\": [");
		for (int32 I = 0; I < Signs.Num(); ++I)
		{
			const FSignSpec& S = Signs[I];
			if (I) J += TEXT(", ");
			J += FString::Printf(TEXT("{\"type\": \"%s\", \"id\": \"%s\", \"x\": %.3f, \"y\": %.3f, \"z\": %.3f, \"yaw_deg\": %.2f, \"w\": %.2f, \"road\": %d, \"junction\": %d, \"before_m\": %.2f, \"lateral_m\": %.2f"),
				*S.Type, *S.Id, S.X, S.Y, S.Z, S.Yaw, S.W, S.Road, S.Junction, S.Before, S.Lateral);
			if (S.Type == TEXT("dir")) J += TEXT(", \"dests\": ") + S.Dests;
			J += TEXT("}");
		}
		return J + TEXT("]}");
	}

	FString DestLine(const TCHAR* Name, int32 Place, int32 Uid, int32 Side, const TCHAR* Arrow)
	{
		return FString::Printf(TEXT("{\"name\": \"%s\", \"place\": %d, \"exit\": [%d, %d], \"arrow\": \"%s\"}"), Name, Place, Uid, Side, Arrow);
	}

	/** True when a test of the audit names this sign among its offenders (nullptr: any test of SG01-SG09). */
	bool Flags(const HtsSigns::AuditReport& A, const char* Test, const char* Id)
	{
		const size_t N = std::strlen(Id);
		for (const HtsSigns::AuditTest& T : A.Tests)
		{
			if (Test && T.Id != Test) continue;
			if (!Test && (T.Id == "SG10" || T.Id == "SG02" || T.Id == "SG07")) continue;       // the warnings: the good board may meet them on other maps
			for (const std::string& O : T.Offenders) if (O.size() > N && O.compare(0, N, Id) == 0 && O[N] == ' ') return true;
		}
		return false;
	}

	void AddStreamAt(FScenario& S, double Zw, double Width, double Cx)
	{
		FHtsCarveRiver Rv;
		Rv.Name = TEXT("test stream"); Rv.Width = Width;
		Rv.Pts = { FVector3d(Cx, -250, Zw), FVector3d(Cx, 250, Zw) };
		S.Inputs.Rivers.Add(Rv);
	}
}

HTS_SCENARIO(signs_audit_controls)
{
	FScenario Sc(TEXT("signs_audit_controls"), TEXT("signs"));
	Sc.bTransforms = false;                                   // the boards are placed at fixed offsets from the junction
	Sc.Ground = WithGully(Flat(100.0), 166.0, 3.0, 8.0);
	AddRoad(Sc, 10, 0, 7.2, HtsSelfTest::Line(FVector2d(-300, 0), FVector2d(150, 0)));
	TArray<FVector3d> Deck;
	for (int32 K = 0; K <= 8; ++K) Deck.Add(FVector3d(150.0 + 4.0 * K, 0.0, 100.3));
	AddRoad3(Sc, 11, 0, 7.2, Deck);
	Road(Sc, 11).bBridge = true; Road(Sc, 11).Structure = TEXT("river");
	AddRoad(Sc, 12, 0, 7.2, HtsSelfTest::Line(FVector2d(182, 0), FVector2d(300, 0)));
	AddRoad(Sc, 2, 2, 6.0, HtsSelfTest::Line(FVector2d(0, 0), FVector2d(0, -300)));
	for (int32 U : { 10, 11, 12 }) Road(Sc, U).Ref = TEXT("NH 9");
	AddStreamAt(Sc, 96.6, 6.0, 166.0);
	Sc.AllowFail = { TEXT("N06") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		// the junction and the road of each of its arms
		int32 JI = INDEX_NONE;
		for (int32 I = 0; I < R.Prepared.Junctions.Num(); ++I)
		{
			const FHtsJunction& J = R.Prepared.Junctions[I];
			if (FMath::Abs(J.X) < 14.0 && FMath::Abs(J.Y) < 14.0 && J.Arms.Num() >= 3 && !J.bDeadEnd) { JI = I; break; }
		}
		if (JI == INDEX_NONE) { C.Expect(false, S.Name + TEXT(": a junction with three arms at the T")); return; }
		const FHtsJunction& J = R.Prepared.Junctions[JI];
		FHtsJunctionArm West, East, North;
		bool bW = false, bE = false, bN = false;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = R.Prepared.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || R.Prepared.Roads[Ri].Pts.Num() < 2) continue;
			const FVector3d Far = A.Side == 0 ? R.Prepared.Roads[Ri].Pts.Last() : R.Prepared.Roads[Ri].Pts[0];
			const double Dx = Far.X - J.X, Dy = Far.Y - J.Y;
			if (FMath::Abs(Dx) > FMath::Abs(Dy)) { if (Dx < 0) { West = A; bW = true; } else { East = A; bE = true; } }
			else if (Dy < 0) { North = A; bN = true; }
		}
		if (!(bW && bE && bN)) { C.Expect(false, S.Name + TEXT(": the three arms of the T are the west, east and north roads")); return; }

		// the network as the audit reads it, the carved ground, the three places
		FString Err, NetJson;
		const FString Tmp = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/signs_selftest_net.json");
		if (!R.Prepared.SaveJson(Tmp, Err) || !FFileHelper::LoadFileToString(NetJson, *Tmp)) { C.Expect(false, S.Name + TEXT(": the prepared network is written"), Err); return; }
		HtsSigns::AuditInputs In;
		In.NetJson = std::string(TCHAR_TO_UTF8(*NetJson));
		In.Ground = [&R](double X, double Y) { return CarvedAt(R, X, Y); };
		In.Places = { { 101, 0.0, -280.0, 1, "North Town" }, { 102, 290.0, 0.0, 1, "East Town" }, { 103, -290.0, 0.0, 1, "West Town" } };

		auto Z = [&R](double X, double Y, double Dz) { return FMath::Min(CarvedAt(R, X, Y - 1.05), CarvedAt(R, X, Y + 1.05)) + Dz; };
		TArray<FSignSpec> Signs;
		auto Add = [&](const TCHAR* Id, const TCHAR* Type, double X, double Y, double Dz, int32 Road, double Lat, double Before, const FString& Dests)
		{
			FSignSpec S2; S2.Id = Id; S2.Type = Type; S2.X = X; S2.Y = Y; S2.Z = Z(X, Y, Dz); S2.Road = Road; S2.Lateral = Lat; S2.Before = Before; S2.Junction = Type == FString(TEXT("dir")) ? JI : -1; S2.Dests = Dests;
			Signs.Add(S2);
		};
		const FString Good = TEXT("[") + DestLine(TEXT("North Town"), 101, North.Uid, North.Side, TEXT("L")) + TEXT(", ") + DestLine(TEXT("East Town"), 102, East.Uid, East.Side, TEXT("U")) + TEXT("]");
		Add(TEXT("G_dir"), TEXT("dir"), -100.0, -11.0, 0.0, West.Uid, 11.0, 100.0, Good);
		Add(TEXT("C_lane"), TEXT("town"), -150.0, 0.0, 0.0, West.Uid, 0.0, 0.0, TEXT("[]"));
		Add(TEXT("C_float"), TEXT("town"), -200.0, -11.0, 6.0, West.Uid, 11.0, 0.0, TEXT("[]"));
		Add(TEXT("C_buried"), TEXT("town"), -220.0, -11.0, -3.0, West.Uid, 11.0, 0.0, TEXT("[]"));
		Add(TEXT("C_deck"), TEXT("town"), 166.0, -2.0, 0.0, East.Uid, 2.0, 0.0, TEXT("[]"));
		Add(TEXT("C_far"), TEXT("town"), -200.0, -150.0, 0.0, West.Uid, 11.0, 0.0, TEXT("[]"));
		Add(TEXT("C_stale"), TEXT("town"), -250.0, -11.0, 0.0, 999999, 11.0, 0.0, TEXT("[]"));
		Add(TEXT("C_arm"), TEXT("dir"), -130.0, -11.0, 0.0, West.Uid, 11.0, 130.0, TEXT("[") + DestLine(TEXT("North Town"), 101, East.Uid, East.Side, TEXT("U")) + TEXT("]"));
		Add(TEXT("C_arrow"), TEXT("dir"), -160.0, -11.0, 0.0, West.Uid, 11.0, 160.0, TEXT("[") + DestLine(TEXT("North Town"), 101, North.Uid, North.Side, TEXT("R")) + TEXT("]"));

		HtsSigns::AuditReport A;
		std::string AuditError;
		if (!HtsSigns::AuditText(In, std::string(TCHAR_TO_UTF8(*Manifest(Signs))), A, AuditError)) { C.Expect(false, S.Name + TEXT(": the audit runs"), UTF8_TO_TCHAR(AuditError.c_str())); return; }
		C.Expect(A.Signs == Signs.Num(), S.Name + TEXT(": the audit reads every board"), FString::Printf(TEXT("%d of %d"), A.Signs, Signs.Num()));
		C.Expect(!Flags(A, nullptr, "G_dir"), S.Name + TEXT(": the board that is right passes every test"));
		C.Expect(Flags(A, "SG01", "C_lane"), S.Name + TEXT(": SG01 sees the board in the lane"));
		C.Expect(Flags(A, "SG03", "C_deck"), S.Name + TEXT(": SG03 sees the board on the bridge deck"));
		C.Expect(Flags(A, "SG04", "C_float"), S.Name + TEXT(": SG04 sees the board that floats"));
		C.Expect(Flags(A, "SG05", "C_buried"), S.Name + TEXT(": SG05 sees the board that is buried in the hill"));
		C.Expect(Flags(A, "SG06", "C_far"), S.Name + TEXT(": SG06 sees the board that stands far from its road"));
		C.Expect(Flags(A, "SG06", "C_stale"), S.Name + TEXT(": SG06 sees the board of a road that does not exist"));
		C.Expect(Flags(A, "SG08", "C_arm"), S.Name + TEXT(": SG08 sees the line that names the wrong arm"));
		C.Expect(!Flags(A, "SG08", "C_arrow") && Flags(A, "SG09", "C_arrow"), S.Name + TEXT(": SG09 (and only SG09) sees the wrong arrow"));
		C.Expect(A.CriticalFailed() >= 5, S.Name + TEXT(": the critical tests fail on this manifest"), FString::Printf(TEXT("%d"), A.CriticalFailed()));
	};
	return Sc;
}
