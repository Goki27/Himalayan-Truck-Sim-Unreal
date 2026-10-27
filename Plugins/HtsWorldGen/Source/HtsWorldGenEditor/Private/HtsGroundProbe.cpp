#include "HtsWorldGenCommandlet.h"

#include "HtsGeoRef.h"
#include "HtsGrades.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsQuality.h"
#include "HtsRoadGraph.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** One letter per material slot: road classes n s m o v t, J junction, k skirt, X structure, j class junction, f furniture. */
	TCHAR SlotLetter(int32 S)
	{
		if (S <= HtsSlots::TRK) return TEXT("nsmovt")[S];
		if (S == HtsSlots::Junction) return TEXT('J');
		if (S == HtsSlots::Skirt) return TEXT('k');
		if (S == HtsSlots::Struct) return TEXT('X');
		if (S <= HtsSlots::JunctionTRK) return TEXT('j');
		return TEXT('f');
	}

	/**
	 * -Task=GroundProbe -Cells=<cells dir> -Carved=<landscape r16> -At=x,y[;x,y...] [-R=24] [-Step=2] [-Graph=<road_graph.json>] [-ShowU]
	 * What a wheel ray finds around a spot: per grid point the top mesh surface of the cells (slot letter, layers) and its height over the landscape (dm), '.' and the landscape height
	 * against the spot's (dm) where only the landscape is. With -Graph: every junction path (connector) within R, sampled every metre, with the surface under its middle and its two wheel tracks.
	 */
	int32 GroundProbeMain(const FString& Params)
	{
		FString CellDir, CarvedFile, At, GraphFile;
		double R = 24.0, Step = 2.0;
		FParse::Value(*Params, TEXT("Cells="), CellDir);
		FParse::Value(*Params, TEXT("Carved="), CarvedFile);
		FParse::Value(*Params, TEXT("At="), At, false);
		FParse::Value(*Params, TEXT("R="), R);
		FParse::Value(*Params, TEXT("Step="), Step);
		FParse::Value(*Params, TEXT("Graph="), GraphFile);
		const bool bShowU = FParse::Param(*Params, TEXT("ShowU"));     // the grid shows the road UV u (metres across from the left edge: where the material paints the lines) instead of the height
		FString DumpFile, Dump;
		FParse::Value(*Params, TEXT("Dump="), DumpFile);              // a CSV for pictures: G,x,y,slot,top z,u,landscape z per grid point; C,connector,x,y,1 = no ground under that wheel point
		if (CellDir.IsEmpty() || CarvedFile.IsEmpty() || At.IsEmpty() || !(R > 0.0) || !(Step > 0.0)) { UE_LOG(LogHtsWorldGen, Error, TEXT("GroundProbe needs -Cells= -Carved= -At=x,y[;x,y] (-R>0 -Step>0)")); return 2; }
		const FHtsGeoRef Geo;
		FHtsHeightField Ground;
		FString Error;
		if (!FHtsHeightField::LoadR16(CarvedFile, Geo, Ground, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Error); return 3; }
		FHtsRoadGraph Graph;
		if (!GraphFile.IsEmpty())
		{
			TArray<FString> Faults;
			if (!HtsRoadGraphIo::LoadJson(GraphFile, Graph, Faults)) { UE_LOG(LogHtsWorldGen, Error, TEXT("graph %s: %s"), *GraphFile, Faults.Num() ? *Faults[0] : TEXT("unreadable")); return 3; }
		}
		TArray<FString> Spots;
		At.ParseIntoArray(Spots, TEXT(";"));
		for (const FString& Spot : Spots)
		{
			FString Sx, Sy;
			if (!Spot.Split(TEXT(","), &Sx, &Sy)) { UE_LOG(LogHtsWorldGen, Error, TEXT("bad spot %s"), *Spot); return 2; }
			const double Cx = FCString::Atod(*Sx), Cy = FCString::Atod(*Sy);
			const FBox2D Window(FVector2D(Cx - R - 30.0, Cy - R - 30.0), FVector2D(Cx + R + 30.0, Cy + R + 30.0));
			FHtsMeshCells Cells(Geo);
			if (!Cells.ReadHrc(CellDir, Error, &Window)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Error); return 3; }
			struct FTri { FVector3d A, B, C; int32 Slot; float Ua, Ub, Uc; };
			TArray<FTri> Tris;
			for (const TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Cells.All())
				for (const TPair<int32, TArray<int32>>& S : KV.Value.TrisBySlot)
					for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
					{
						const FVector3d& A = KV.Value.P[S.Value[i]]; const FVector3d& B = KV.Value.P[S.Value[i + 1]]; const FVector3d& C = KV.Value.P[S.Value[i + 2]];
						if (FMath::Max3(A.X, B.X, C.X) < Window.Min.X || FMath::Min3(A.X, B.X, C.X) > Window.Max.X || FMath::Max3(A.Y, B.Y, C.Y) < Window.Min.Y || FMath::Min3(A.Y, B.Y, C.Y) > Window.Max.Y) continue;
						Tris.Add({ A, B, C, S.Key, KV.Value.UV[S.Value[i]].X, KV.Value.UV[S.Value[i + 1]].X, KV.Value.UV[S.Value[i + 2]].X });
					}
			// the highest mesh surface straight under (x, y), as a vertical wheel ray meets it (furniture is not in the road cells)
			double TopU = 0.0;
			auto TopAt = [&Tris, &TopU](double X, double Y, double& OutZ, int32& OutSlot, int32& OutLayers)
			{
				OutZ = -1e9; OutSlot = -1; OutLayers = 0;
				for (const FTri& T : Tris)
				{
					const double D = (T.B.X - T.A.X) * (T.C.Y - T.A.Y) - (T.C.X - T.A.X) * (T.B.Y - T.A.Y);
					if (FMath::Abs(D) < 1e-9) continue;
					const double U = ((T.B.X - X) * (T.C.Y - Y) - (T.C.X - X) * (T.B.Y - Y)) / D;
					const double V = ((T.C.X - X) * (T.A.Y - Y) - (T.A.X - X) * (T.C.Y - Y)) / D;
					const double W = 1.0 - U - V;
					if (U < 0.0 || V < 0.0 || W < 0.0) continue;
					const double Z = U * T.A.Z + V * T.B.Z + W * T.C.Z;
					++OutLayers;
					if (Z > OutZ) { OutZ = Z; OutSlot = T.Slot; TopU = U * T.Ua + V * T.Ub + W * T.Uc; }
				}
				return OutSlot >= 0;
			};
			UE_LOG(LogHtsWorldGen, Display, TEXT("PROBE spot (%.1f, %.1f): %d cells, %d triangles in the window, landscape %.2f m; rows north (y small) to south, columns west to east, step %.1f m"), Cx, Cy, Cells.CellCount(), Tris.Num(), Ground.At(Cx, Cy), Step);
			const int32 N = FMath::FloorToInt32(R / Step);
			for (int32 j = -N; j <= N; ++j)
			{
				FString Row = FString::Printf(TEXT("PROBE y %7.1f |"), Cy + j * Step);
				for (int32 i = -N; i <= N; ++i)
				{
					const double X = Cx + i * Step, Y = Cy + j * Step;
					double TopZ; int32 TopSlot, Layers;
					const double G = Ground.At(X, Y);
					if (!DumpFile.IsEmpty()) { const bool bTop = TopAt(X, Y, TopZ, TopSlot, Layers); Dump += FString::Printf(TEXT("G,%.2f,%.2f,%d,%.3f,%.3f,%.3f\n"), X, Y, bTop ? TopSlot : -1, bTop ? TopZ : 0.0, bTop ? TopU : 0.0, G); }
					if (!TopAt(X, Y, TopZ, TopSlot, Layers)) Row += FString::Printf(TEXT("   .%+4d"), FMath::RoundToInt32((G - Ground.At(Cx, Cy)) * 10.0));
					else Row += FString::Printf(TEXT(" %c%d%+4d"), SlotLetter(TopSlot), FMath::Min(Layers, 9), FMath::Clamp(FMath::RoundToInt32((bShowU && TopSlot <= HtsSlots::TRK ? TopU : TopZ - G) * 10.0), -999, 999));
				}
				UE_LOG(LogHtsWorldGen, Display, TEXT("%s"), *Row);
			}
			// the junction paths: what a wheel finds under the middle and 1.25 m either side (mesh height minus path height, '.' = no mesh, then the landscape minus path height)
			for (int32 c = 0; c < Graph.Connectors.Num(); ++c)
			{
				const FHtsGraphConnector& Cn = Graph.Connectors[c];
				bool bNear = false;
				for (int32 k = 0; k <= 20 && !bNear; ++k) { const FVector3d P = FHtsRoadGraphBuilder::BezierAt(Cn.Bez, k / 20.0); bNear = FMath::Abs(P.X - Cx) <= R && FMath::Abs(P.Y - Cy) <= R; }
				if (!bNear) continue;
				const int32 Ns = FMath::Max(2, FMath::CeilToInt32(Cn.Len));
				int32 Bare = 0;
				FString Line;
				for (int32 k = 0; k <= Ns; ++k)
				{
					const FVector3d P = FHtsRoadGraphBuilder::BezierAt(Cn.Bez, static_cast<double>(k) / Ns);
					const FVector3d P2 = FHtsRoadGraphBuilder::BezierAt(Cn.Bez, FMath::Min(1.0, (k + 0.5) / Ns)), P1 = FHtsRoadGraphBuilder::BezierAt(Cn.Bez, FMath::Max(0.0, (k - 0.5) / Ns));
					FVector2d D(P2.X - P1.X, P2.Y - P1.Y);
					if (!D.Normalize()) continue;
					const FVector2d Nrm(-D.Y, D.X);
					FString Cell = FString::Printf(TEXT(" [%.0f,%.0f"), P.X, P.Y);
					for (const double Off : { 1.25, 0.0, -1.25 })
					{
						const double X = P.X + Nrm.X * Off, Y = P.Y + Nrm.Y * Off;
						double TopZ; int32 TopSlot, Layers;
						const bool bGot = TopAt(X, Y, TopZ, TopSlot, Layers) && TopZ > P.Z - 1.0;
						if (!DumpFile.IsEmpty()) Dump += FString::Printf(TEXT("C,%d,%.2f,%.2f,%d\n"), c, X, Y, bGot || Ground.At(X, Y) > P.Z - 0.3 ? 0 : 1);
						if (bGot) Cell += FString::Printf(TEXT(" %c%+d"), SlotLetter(TopSlot), FMath::RoundToInt32((TopZ - P.Z) * 10.0));
						else { Cell += FString::Printf(TEXT(" .%+d"), FMath::RoundToInt32((Ground.At(X, Y) - P.Z) * 10.0)); ++Bare; }
					}
					Line += Cell + TEXT("]");
				}
				UE_LOG(LogHtsWorldGen, Display, TEXT("PROBE connector %d junction %d road %d -> %d, %.1f m, %d of %d wheel points without mesh within 1 m below the path:%s"), c, Cn.J, Cn.FromRoad, Cn.ToRoad, Cn.Len, Bare, 3 * (Ns + 1), *Line);
			}
		}
		if (!DumpFile.IsEmpty() && !FFileHelper::SaveStringToFile(Dump, *DumpFile)) { UE_LOG(LogHtsWorldGen, Error, TEXT("cannot write %s"), *DumpFile); return 4; }
		return 0;
	}

	FHtsCommandRegistrar GGroundProbe(TEXT("GroundProbe"), &GroundProbeMain);

	/** -Task=SiteReport -Quality=<quality.json of a run> -Sites=<regression_sites.json>: the defects of that run within every regression site (what a whole-map run prints itself). */
	int32 SiteReportMain(const FString& Params)
	{
		FString QualityFile, SitesFile, Text, Error;
		FParse::Value(*Params, TEXT("Quality="), QualityFile);
		FParse::Value(*Params, TEXT("Sites="), SitesFile);
		FHtsQualityReport Q;
		TArray<FHtsSite> Sites;
		if (QualityFile.IsEmpty() || SitesFile.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("SiteReport needs -Quality= and -Sites=")); return 2; }
		if (!FHtsQualityReport::ReadJson(QualityFile, Q, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s: %s"), *QualityFile, *Error); return 3; }
		if (!FFileHelper::LoadFileToString(Text, *SitesFile) || !HtsQuality::ParseSites(Text, Sites, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s: %s"), *SitesFile, Error.IsEmpty() ? TEXT("cannot read") : *Error); return 3; }
		for (const FString& L : HtsQuality::SiteReport(Q, Sites)) UE_LOG(LogHtsWorldGen, Display, TEXT("%s"), *L);
		return 0;
	}

	FHtsCommandRegistrar GSiteReport(TEXT("SiteReport"), &SiteReportMain);

	/** -Task=GradeReport -Network=<net_prepared.json> [-Window=30] [-Limit=0.14] [-Box=x0,y0,x1,y1] [-Worst=20]: the sustained grades of the roads by class (km per bin) and the steepest stretches. */
	int32 GradeReportMain(const FString& Params)
	{
		FString NetFile, BoxText, Error;
		double Window = 30.0, Limit = 0.14;
		int32 NWorst = 20;
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Window="), Window);
		FParse::Value(*Params, TEXT("Limit="), Limit);
		FParse::Value(*Params, TEXT("Worst="), NWorst);
		FParse::Value(*Params, TEXT("Box="), BoxText, false);
		if (NetFile.IsEmpty() || !(Window > 0.0) || !(Limit > 0.0)) { UE_LOG(LogHtsWorldGen, Error, TEXT("GradeReport needs -Network= (and -Window, -Limit above 0)")); return 2; }
		FHtsRoadNetwork Net;
		if (!Net.LoadJson(NetFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s: %s"), *NetFile, *Error); return 3; }
		TOptional<FBox2D> Box;
		if (!BoxText.IsEmpty())
		{
			TArray<FString> F;
			BoxText.ParseIntoArray(F, TEXT(","));
			if (F.Num() != 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Box= wants x0,y0,x1,y1")); return 2; }
			Box = FBox2D(FVector2D(FMath::Min(FCString::Atod(*F[0]), FCString::Atod(*F[2])), FMath::Min(FCString::Atod(*F[1]), FCString::Atod(*F[3]))), FVector2D(FMath::Max(FCString::Atod(*F[0]), FCString::Atod(*F[2])), FMath::Max(FCString::Atod(*F[1]), FCString::Atod(*F[3]))));
		}
		const FHtsGradeHistogram H = HtsGrades::Histogram(Net, Window, Box.IsSet() ? &Box.GetValue() : nullptr);
		TArray<FString> Lines;
		H.ToString(Limit).ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Display, TEXT("GRADE %s"), *L);
		for (int32 i = 0; i < FMath::Min(NWorst, H.Worst.Num()); ++i)
		{
			const FHtsGradeSpot& W = H.Worst[i];
			UE_LOG(LogHtsWorldGen, Display, TEXT("GRADE worst %d: %.1f %% at (%.1f, %.1f, %.1f) road %d class %d"), i + 1, 100.0 * W.Grade, W.At.X, W.At.Y, W.At.Z, W.Road, W.Cls);
		}
		// -Route=<leg json>[;<leg json>] [-RouteLimit=0.16] [-MinRadius=13.25]: the driven route (the "route" array of a playtest leg) on this network; exit code 1 when it breaks the hero road's bar
		// (studio head, 2026-10-27: sustained grade at most 16 %, no bend under 12 m inside radius for the 12 m truck: 13.25 m on the lane's centre, no stretch off the road)
		FString RouteFiles;
		double RouteLimit = 0.16, MinRadius = 13.25;
		FParse::Value(*Params, TEXT("Route="), RouteFiles, false);
		FParse::Value(*Params, TEXT("RouteLimit="), RouteLimit);
		FParse::Value(*Params, TEXT("MinRadius="), MinRadius);
		TSet<int32> ClosedUids;                         // a route over a road closed to vehicles (a made link too steep to climb) breaks the bar too
		for (const FHtsRoad& R : Net.Roads) { if (R.Access & HtsRoadAccess::Closed) ClosedUids.Add(R.Uid); }
		int32 Broken = 0;
		TArray<FString> Files;
		RouteFiles.ParseIntoArray(Files, TEXT(";"));
		for (const FString& File : Files)
		{
			FString Text;
			TSharedPtr<FJsonObject> Root;
			const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
			if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("route"), Pts))
			{
				UE_LOG(LogHtsWorldGen, Error, TEXT("%s: no \"route\" array"), *File);
				return 3;
			}
			TArray<FVector2d> Route;
			for (const TSharedPtr<FJsonValue>& V : *Pts) { const TArray<TSharedPtr<FJsonValue>>* A = nullptr; if (V->TryGetArray(A) && A->Num() >= 2) Route.Add(FVector2d((*A)[0]->AsNumber(), (*A)[1]->AsNumber())); }
			const FHtsRouteProfile Pr = HtsGrades::RouteProfile(Net, Route, Window);
			double MaxG = 0.0, MinR = 1e9, OffM = 0.0, ClosedM = 0.0;
			FVector3d MaxGAt = FVector3d::ZeroVector, MinRAt = FVector3d::ZeroVector;
			for (int32 n = 0; n < Pr.Samples.Num(); ++n)
			{
				const FHtsRouteSample& Sm = Pr.Samples[n];
				if (FMath::Abs(Sm.Grade) > MaxG) { MaxG = FMath::Abs(Sm.Grade); MaxGAt = Sm.P; }
				if (Sm.Radius < MinR) { MinR = Sm.Radius; MinRAt = Sm.P; }
				if (Sm.Road < 0 && n + 1 < Pr.Samples.Num()) OffM += Pr.Samples[n + 1].S - Sm.S;
				if (ClosedUids.Contains(Sm.Road) && n + 1 < Pr.Samples.Num()) ClosedM += Pr.Samples[n + 1].S - Sm.S;
			}
			const double OverM = Pr.MetresOver(RouteLimit);
			UE_LOG(LogHtsWorldGen, Display, TEXT("ROUTE %s: %.0f m; sustained grade max %.1f %% at (%.1f, %.1f, %.1f), %.0f m at %.0f %% or more, %.0f m at 14 %% or more; tightest bend %.1f m at (%.1f, %.1f); %.0f m off the road, %.0f m on a closed road"),
				*FPaths::GetBaseFilename(File), Pr.Length, 100.0 * MaxG, MaxGAt.X, MaxGAt.Y, MaxGAt.Z, OverM, 100.0 * RouteLimit, Pr.MetresOver(0.14), MinR, MinRAt.X, MinRAt.Y, OffM, ClosedM);
			// every stretch that breaks the bar, once per stretch
			bool bIn = false;
			for (int32 n = 0; n < Pr.Samples.Num(); ++n)
			{
				const FHtsRouteSample& Sm = Pr.Samples[n];
				const bool bBad = FMath::Abs(Sm.Grade) >= RouteLimit || Sm.Radius < MinRadius || Sm.Road < 0 || ClosedUids.Contains(Sm.Road);
				if (bBad && !bIn) UE_LOG(LogHtsWorldGen, Display, TEXT("ROUTE %s s %.0f (%.1f, %.1f, %.1f): grade %.1f %%, bend %.1f m, road %d"), *FPaths::GetBaseFilename(File), Sm.S, Sm.P.X, Sm.P.Y, Sm.P.Z, 100.0 * Sm.Grade, FMath::Min(Sm.Radius, 9999.0), Sm.Road);
				bIn = bBad;
			}
			Broken += (OverM > 0.0 || MinR < MinRadius || OffM > 0.0 || ClosedM > 0.0) ? 1 : 0;
		}
		return Broken > 0 ? 1 : 0;
	}

	FHtsCommandRegistrar GGradeReport(TEXT("GradeReport"), &GradeReportMain);
}
