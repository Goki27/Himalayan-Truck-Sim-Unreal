#include "HtsGenerate.h"

#include "HtsBuildings.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FHtsGenerateOptions FHtsGenerator::DefaultOptions()
{
	FHtsGenerateOptions O;
	const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
	const FString Gen = Settings ? Settings->GeneratedFolder() : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
	O.NetworkFile = Gen / TEXT("kumaon_roads.json");
	O.BaseFile = Gen / TEXT("kumaon_base.r16");
	O.InputsDir = Gen;
	O.PlacesFile = (Settings ? Settings->RegionsFolder() : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Regions/kumaon"))) / TEXT("building_places.json");
	O.QualityFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/quality.json"));
	O.OutR16 = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_cpp.r16"));
	if (Settings)
	{
		Settings->ApplyTo(O.Mesher.Widen);                                                                                 // the width slider of Project Settings
		Settings->ApplyTo(O.TunnelPlan);                                                                                   // the structures of Project Settings
		Settings->ApplyTo(O.Mesher.Link);
		Settings->ApplyTo(O.Mesher.OsmBridges);                                                                            // the decks of OpenStreetMap bridges and the opening under every deck
		Settings->ApplyTo(O.Carve);
		if (!Settings->NetworkFile.FilePath.IsEmpty()) O.NetworkFile = FPaths::ConvertRelativePathToFull(Settings->NetworkFile.FilePath);
		if (!Settings->BaseHeightmap.FilePath.IsEmpty()) O.BaseFile = FPaths::ConvertRelativePathToFull(Settings->BaseHeightmap.FilePath);
		if (!Settings->InputsDirectory.Path.IsEmpty()) O.InputsDir = FPaths::ConvertRelativePathToFull(Settings->InputsDirectory.Path);
		double Lat = 0.0, Lon = 0.0;
		if (Settings->RegionCentre(Lat, Lon)) { O.Geo.Lat0 = Lat; O.Geo.Lon0 = Lon; O.Geo.Update(); }
		else UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: the centre of region '%s' is not known (Data/Regions/regions.json not found under the project or the region is not in it): the map centre stays at Kumaon (%.2f, %.2f), so every lat/lon of the reports and the must-reach list is wrong; pass -Lat0= -Lon0="), *Settings->Region, O.Geo.Lat0, O.Geo.Lon0);
	}
	return O;
}

void FHtsGenerator::ParseOptions(const FString& Params, FHtsGenerateOptions& O)
{
	auto Path = [&](const TCHAR* Key, FString& Dst) { FString V; if (FParse::Value(*Params, Key, V) && !V.IsEmpty()) Dst = FPaths::ConvertRelativePathToFull(V); };
	Path(TEXT("Network="), O.NetworkFile);
	Path(TEXT("Base="), O.BaseFile);
	Path(TEXT("Inputs="), O.InputsDir);
	Path(TEXT("OutR16="), O.OutR16);
	Path(TEXT("DumpNetwork="), O.DumpNetwork);
	Path(TEXT("AuditOut="), O.AuditFile);
	Path(TEXT("QualityOut="), O.QualityFile);
	O.bRepair = !FParse::Param(*Params, TEXT("NoRepair"));
	O.Fill.bEnabled = !FParse::Param(*Params, TEXT("NoFillBridges"));
	FParse::Value(*Params, TEXT("FillM="), O.Fill.FillM);
	if (FParse::Param(*Params, TEXT("NoOpening"))) O.Carve.OpeningClearM = 0.0;
	FParse::Value(*Params, TEXT("OpeningClear="), O.Carve.OpeningClearM);
	if (FParse::Param(*Params, TEXT("NoOpeningShield"))) O.Carve.bOpeningShield = false;
	if (FParse::Param(*Params, TEXT("NoOpeningJoin"))) O.Carve.bOpeningJoin = false;
	O.TunnelPlan.bEnabled = !FParse::Param(*Params, TEXT("NoTerrainTunnels"));
	O.bLostEnds = !FParse::Param(*Params, TEXT("NoLostEnds"));
	O.Drive.bEnabled = !FParse::Param(*Params, TEXT("NoDrive"));
	O.Mesher.Bends.bEnabled = !FParse::Param(*Params, TEXT("NoOpenBends"));
	FParse::Value(*Params, TEXT("BendMaxShift="), O.Mesher.Bends.MaxShiftM);
	O.Mesher.Grades.bEnabled = !FParse::Param(*Params, TEXT("NoRelaxGrades"));
	O.Mesher.NetGrades.bEnabled = !FParse::Param(*Params, TEXT("NoNetGrades"));
	if (FParse::Param(*Params, TEXT("NoNetGradeJunctionApproach"))) O.Mesher.NetGrades.bApproachAtJunctions = false;
	FParse::Value(*Params, TEXT("NetGradeDelta="), O.Mesher.NetGrades.MaxDeltaM);
	FParse::Value(*Params, TEXT("NetGradeApproachM="), O.Mesher.NetGrades.ApproachM);
	O.Mesher.CloseLinks.bEnabled = !FParse::Param(*Params, TEXT("NoCloseLinks"));
	FParse::Value(*Params, TEXT("CloseLinkGrade="), O.Mesher.CloseLinks.MaxGrade);
	FParse::Value(*Params, TEXT("GradeLimit="), O.Mesher.Grades.LimitGrade);
	O.Mesher.JointGaps.bEnabled = !FParse::Param(*Params, TEXT("NoJointGaps"));
	FParse::Value(*Params, TEXT("JointGapMin="), O.Mesher.JointGaps.MinGapM);
	FParse::Value(*Params, TEXT("PadMaxArm="), O.Mesher.PadMaxArmM);
	if (FParse::Param(*Params, TEXT("NoForkBands"))) O.Mesher.bForkBands = false;
	if (FParse::Param(*Params, TEXT("NoPadWedge"))) O.Mesher.bPadWedge = false;
	if (FParse::Param(*Params, TEXT("NoPadPaths"))) O.Mesher.bPadPaths = false;
	if (FParse::Param(*Params, TEXT("NoPadClip"))) O.Mesher.bPadClip = false;
	FParse::Value(*Params, TEXT("PadWallDeg="), O.Mesher.PadWallDeg);
	if (FParse::Param(*Params, TEXT("NoPadWall"))) O.Mesher.PadWallDeg = 0.0;
	O.Mesher.Clearance.bEnabled = FParse::Param(*Params, TEXT("Clearance"));
	FParse::Value(*Params, TEXT("BendMinRadius="), O.Mesher.Bends.MinRadiusM[3]);
	{ FString Fu; if (FParse::Value(*Params, TEXT("FurnitureOut="), Fu) && !Fu.IsEmpty()) O.FurnitureOut = FPaths::ConvertRelativePathToFull(Fu); }
	O.Furniture.bEnabled = !FParse::Param(*Params, TEXT("NoFurniture"));
	FParse::Value(*Params, TEXT("FurnitureOutside="), O.Furniture.OutsideM);
	{ FString Pl; if (FParse::Value(*Params, TEXT("Places="), Pl)) O.PlacesFile = FPaths::ConvertRelativePathToFull(Pl); }
	{ FString Ob; if (FParse::Value(*Params, TEXT("OsmBaseline="), Ob)) O.OsmBaselineFile = FPaths::ConvertRelativePathToFull(Ob); }
	{ double LM = 0.0; if (FParse::Value(*Params, TEXT("LostMaxM="), LM)) { for (int32 c = 0; c < 6; ++c) O.Mesher.Stubs.LostMaxM[c] = LM; } }
	FParse::Value(*Params, TEXT("TunnelEnterM="), O.TunnelPlan.EnterM);
	FParse::Value(*Params, TEXT("TunnelExitM="), O.TunnelPlan.ExitM);
	FParse::Value(*Params, TEXT("TunnelMinM="), O.TunnelPlan.MinLenM);
	FParse::Value(*Params, TEXT("TunnelNodeGapM="), O.TunnelPlan.NodeGapM);
	FParse::Value(*Params, TEXT("TunnelRoadGapM="), O.TunnelPlan.RoadGapM);
	FParse::Value(*Params, TEXT("Soften="), O.SoftenPasses);
	FParse::Value(*Params, TEXT("SoftenMax="), O.SoftenMaxM);
	FParse::Value(*Params, TEXT("SuperSample="), O.SuperSample);
	O.bHeal = !FParse::Param(*Params, TEXT("NoHeal"));
	O.Heal.bOverlap = FParse::Param(*Params, TEXT("HealOverlap"));
	O.bAudit = FParse::Param(*Params, TEXT("Audit"));
	O.Mesher.bCondition = !FParse::Param(*Params, TEXT("NoCondition"));
	O.Mesher.bPads = !FParse::Param(*Params, TEXT("NoPads"));
	O.Mesher.Duplicates.bEnabled = !FParse::Param(*Params, TEXT("NoDuplicates"));
	O.Mesher.Snap.bEnabled = !FParse::Param(*Params, TEXT("NoSnap"));
	O.Mesher.Stubs.bEnabled = !FParse::Param(*Params, TEXT("NoStubs"));
	O.Mesher.Merge.bFillets = !FParse::Param(*Params, TEXT("NoFillets"));
	O.Mesher.Topology.bEnabled = !FParse::Param(*Params, TEXT("NoTopology"));
	O.Mesher.Collapse.bEnabled = !FParse::Param(*Params, TEXT("NoCollapse"));
	O.Mesher.Gaps.bEnabled = !FParse::Param(*Params, TEXT("NoGapCollapse"));
	FParse::Value(*Params, TEXT("GapClear="), O.Mesher.Gaps.MinClearM);
	FParse::Value(*Params, TEXT("GapMaxArms="), O.Mesher.Gaps.MaxArms);
	FParse::Value(*Params, TEXT("GapMaxFar="), O.Mesher.Gaps.MaxFarM);
	O.Mesher.Gaps.bSkipStructures = !FParse::Param(*Params, TEXT("GapStructures"));
	O.Mesher.Loops.bEnabled = !FParse::Param(*Params, TEXT("NoStubLoops"));
	O.Mesher.Topology.bCoincidentEnds = FParse::Param(*Params, TEXT("CoincidentJoin"));
	O.Mesher.Merge.bEnabled = !FParse::Param(*Params, TEXT("NoMerge"));
	O.Mesher.Link.bEnabled = !FParse::Param(*Params, TEXT("NoLink"));
	O.Mesher.RefLink.bEnabled = !FParse::Param(*Params, TEXT("NoRefLink"));
	if (FParse::Param(*Params, TEXT("NoRefRelax"))) { O.Mesher.Link.RefReachM = 0.0; O.Mesher.Link.RefMaxGrade = 0.0; }     // a highway end takes the plain reach and grade of its class, whatever road it joins
	FParse::Value(*Params, TEXT("RefLinkGrade="), O.Mesher.RefLink.MaxGrade);
	O.bPrepareOnly = FParse::Param(*Params, TEXT("PrepareOnly"));
	{
		FString W;
		TArray<FString> Wp;
		if (FParse::Value(*Params, TEXT("Window="), W)) { W.ParseIntoArray(Wp, TEXT(","), true); if (Wp.Num() == 3) { O.WindowX = FCString::Atod(*Wp[0]); O.WindowY = FCString::Atod(*Wp[1]); O.WindowHalfM = FCString::Atod(*Wp[2]); } }
	}
	O.Mesher.Restore.bEnabled = !FParse::Param(*Params, TEXT("NoRestore"));
	O.Mesher.Restore.bConnect = !FParse::Param(*Params, TEXT("NoRestoreConnect"));
	O.Mesher.Restore.bDetours = !FParse::Param(*Params, TEXT("NoRestoreDetours"));
	O.Mesher.Restore.bEnds = !FParse::Param(*Params, TEXT("NoRestoreEnds"));
	FParse::Value(*Params, TEXT("RestoreDetour="), O.Mesher.Restore.DetourM);
	FParse::Value(*Params, TEXT("RestoreCover="), O.Mesher.Restore.CoverM);
	FParse::Value(*Params, TEXT("RestoreLoop="), O.Mesher.Restore.LoopMaxM);
	FParse::Value(*Params, TEXT("RestoreGrade="), O.Mesher.Restore.MaxGrade);
	FParse::Value(*Params, TEXT("RestoreDelta="), O.Mesher.Restore.MaxDeltaM);
	FParse::Value(*Params, TEXT("RestoreLinkGrade="), O.Mesher.Restore.LinkGrade);
	FParse::Value(*Params, TEXT("RestoreSteepDetour="), O.Mesher.Restore.SteepDetourM);
	{ FString Sk; if (FParse::Value(*Params, TEXT("Skeleton="), Sk) && !Sk.IsEmpty()) O.SkeletonFile = FPaths::ConvertRelativePathToFull(Sk); }
	{ FString Mr; if (FParse::Value(*Params, TEXT("MustReach="), Mr) && !Mr.IsEmpty()) O.MustReachFile = FPaths::ConvertRelativePathToFull(Mr); }
	{ FString Si; if (FParse::Value(*Params, TEXT("Sites="), Si) && !Si.IsEmpty()) O.SitesFile = FPaths::ConvertRelativePathToFull(Si); }
	if (FParse::Value(*Params, TEXT("Lat0="), O.Geo.Lat0) | FParse::Value(*Params, TEXT("Lon0="), O.Geo.Lon0)) O.Geo.Update();            // the centre of the map where the project settings do not hold the region (a build copy)
	O.Mesher.Widen.bEnabled = !FParse::Param(*Params, TEXT("NoWiden"));
	O.Mesher.bApexes = !FParse::Param(*Params, TEXT("NoApexes"));                                  // hairpin apexes widened for the truck (D-HP1)
	O.Mesher.Switchbacks.bEnabled = !FParse::Param(*Params, TEXT("NoSwitchbacks"));                // highways too short for their drop get a zigzag (A4)
	O.Mesher.bTrueArmAngle = !FParse::Param(*Params, TEXT("OldArmAngle"));
	{ int32 ME = 0; if (FParse::Value(*Params, TEXT("MaxExamples="), ME)) FHtsAcceptance::SetMaxExamples(ME); }
	FParse::Value(*Params, TEXT("WidthScale="), O.Mesher.Widen.Scale);
	FParse::Value(*Params, TEXT("WidthExtra="), O.Mesher.Widen.ExtraM);
	FParse::Value(*Params, TEXT("TruckWidth="), O.Mesher.Widen.TruckM);
	FParse::Value(*Params, TEXT("PassGap="), O.Mesher.Widen.PassGapM);
	O.Mesher.Stack.bEnabled = !FParse::Param(*Params, TEXT("NoStack"));
	O.Mesher.OsmBridges.bEnabled = !FParse::Param(*Params, TEXT("NoOsmBridges"));
	O.Mesher.OsmTunnels.bEnabled = !FParse::Param(*Params, TEXT("NoOsmTunnels"));
	FParse::Value(*Params, TEXT("OsmTunnelHill="), O.Mesher.OsmTunnels.HillM);
	FParse::Value(*Params, TEXT("OsmMinReal="), O.Mesher.OsmBridges.MinRealM);
	FParse::Value(*Params, TEXT("OsmSnap="), O.Mesher.OsmBridges.SnapM);
	O.Mesher.bDeadEnds = !FParse::Param(*Params, TEXT("NoDeadEnds"));
	O.bRoadGraph = FParse::Param(*Params, TEXT("RoadGraph"));
	FParse::Value(*Params, TEXT("Region="), O.GraphRegion);
	FParse::Value(*Params, TEXT("RunTag="), O.GraphRun);
	O.Graph.bCheckDeterminism = !FParse::Param(*Params, TEXT("NoGraphDeterminism"));
	O.Graph.bCheckRoundTrip = !FParse::Param(*Params, TEXT("NoGraphRoundTrip"));
	O.Graph.bSight = !FParse::Param(*Params, TEXT("NoGraphSight"));
	if (FParse::Param(*Params, TEXT("NoHairpinRoute"))) O.Graph.HairpinChordGrade = 0.0;            // the connectors of a switchback across the chord between the mouths (the old rule: test T24 sees them)
	FParse::Value(*Params, TEXT("HairpinGrade="), O.Graph.HairpinChordGrade);
	if (FParse::Param(*Params, TEXT("NoMiterTrim"))) O.Graph.bTrimMiteredEnds = false;      // the roads run on to a sharp joint and the path between them pivots on the miter line (the old rule: test T25 sees them)
	FParse::Value(*Params, TEXT("HairpinTurn="), O.Graph.HairpinTurnDeg);
}

bool FHtsGenerator::Run(const FHtsGenerateOptions& Opt, FHtsGenerateResult& Out, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	const FHtsGeoRef Geo = Opt.Geo;
	// the stage boundaries report their progress (the editor panel shows it) and are where a cancel takes effect
	auto Stage = [&](const TCHAR* Name, double Fraction) -> bool
	{
		if (Opt.OnProgress) Opt.OnProgress(Name, Fraction);
		if (Opt.Cancel && Opt.Cancel->load()) { OutError = TEXT("cancelled"); return false; }
		return true;
	};
	if (!Stage(TEXT("Reading the data"), 0.0)) return false;
	FHtsRoadNetwork Net;
	if (Opt.NetworkIn) Net = *Opt.NetworkIn;
	else if (!Net.LoadJson(Opt.NetworkFile, OutError)) return false;
	if (Opt.WindowHalfM > 0.0)
	{
		auto In = [&](double X, double Y) { return FMath::Abs(X - Opt.WindowX) <= Opt.WindowHalfM && FMath::Abs(Y - Opt.WindowY) <= Opt.WindowHalfM; };
		TSet<int32> Keep;
		for (const FHtsRoad& R : Net.Roads) { for (const FVector3d& P : R.Pts) { if (In(P.X, P.Y)) { Keep.Add(R.Uid); break; } } }
		TArray<FHtsJunction> Js;
		for (const FHtsJunction& J : Net.Junctions) { if (In(J.X, J.Y)) { Js.Add(J); for (const FHtsJunctionArm& A : J.Arms) Keep.Add(A.Uid); } }
		TArray<FHtsRoad> Rs;
		for (FHtsRoad& R : Net.Roads) { if (Keep.Contains(R.Uid)) Rs.Add(MoveTemp(R)); }
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: window (%.0f, %.0f) +-%.0f m: %d roads and %d junctions kept of %d and %d"), Opt.WindowX, Opt.WindowY, Opt.WindowHalfM, Rs.Num(), Js.Num(), Net.Roads.Num(), Net.Junctions.Num());
		Net.Roads = MoveTemp(Rs);
		Net.Junctions = MoveTemp(Js);
		Net.Reindex();
	}
	FHtsCarveInputs Inputs;
	if (Opt.InputsIn) Inputs = *Opt.InputsIn;
	else if (!Inputs.LoadDirectory(Opt.InputsDir, OutError)) return false;
	TArray<float> BaseZ;
	if (Opt.BaseIn) BaseZ = *Opt.BaseIn;
	else if (!FHtsCarver::LoadR16(Opt.BaseFile, Geo, BaseZ, OutError)) return false;
	// the natural ground is never modified: the carve daylights against it, the audit and the register compare the carved ground with it
	const FHtsHeightField NaturalField(Geo, MoveTemp(BaseZ));
	FHtsMesherOptions MesherOpt = Opt.Mesher;
	MesherOpt.Water = &Inputs;
	MesherOpt.Sanity.MinXY = Geo.LandscapeCornerM() + 1.0;                    // a road that leaves the landscape is cut at its border
	MesherOpt.Sanity.MaxXY = Geo.LandscapeCornerM() + Geo.LandscapeExtentM() - 1.0;
	MesherOpt.Link.Ground = &NaturalField;
	MesherOpt.RefLink.Ground = &NaturalField;
	// the numbered-road skeleton of the data (register row I112): the stretches of the main roads that the chain cut out are taken back from it; no file, no restoration
	FHtsRoadNetwork Skeleton;
	if (Opt.Mesher.Restore.bEnabled)
	{
		if (Opt.SkeletonIn) { Skeleton = *Opt.SkeletonIn; MesherOpt.Restore.Skeleton = &Skeleton; }
		else if (!Opt.NetworkIn)
		{
			const FString SkelFile = !Opt.SkeletonFile.IsEmpty() ? Opt.SkeletonFile : Opt.InputsDir / TEXT("kumaon_roads_numbered.json");
			FString SkelErr;
			if (IFileManager::Get().FileExists(*SkelFile))
			{
				if (Skeleton.LoadJson(SkelFile, SkelErr)) { MesherOpt.Restore.Skeleton = &Skeleton; UE_LOG(LogHtsWorldGen, Log, TEXT("generate: numbered-road skeleton %s: %d roads, %.1f km"), *SkelFile, Skeleton.Roads.Num(), Skeleton.TotalKm()); }
				else UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: skeleton not read (%s): the main roads the data step cut are not taken back"), *SkelErr);
			}
		}
	}
	// where a road may end: the places of the map and the border of the landscape; anything else that a road runs into leads nowhere
	FHtsRoadNetwork OsmBaseline;
	if (!Opt.OsmBaselineFile.IsEmpty())
	{
		FString ObErr;
		if (HtsLoadOsmBaseline(Opt.OsmBaselineFile, Geo, OsmBaseline, ObErr)) { UE_LOG(LogHtsWorldGen, Log, TEXT("generate: OSM baseline for N40: %d drivable ways from %s"), OsmBaseline.Roads.Num(), *Opt.OsmBaselineFile); }
		else { UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: OSM baseline not loaded (N40 falls back to the input network): %s"), *ObErr); }
	}
	FHtsDestinations Dest;
	if (Opt.bLostEnds && !Opt.NetworkIn && !Opt.PlacesFile.IsEmpty() && IFileManager::Get().FileExists(*Opt.PlacesFile))      // (a run on the data of the self test has its own places or none)
	{
		FHtsBuildingInputs PlaceIn;
		FString PlaceErr;
		if (PlaceIn.LoadPlaces(Opt.PlacesFile, PlaceErr))
		{
			for (const FHtsBuildingPlace& P : PlaceIn.Places) Dest.Add(P.X, P.Y, FHtsDestinations::RadiusOfType(P.Type));
			Dest.EdgeLo = Geo.LandscapeCornerM(); Dest.EdgeHi = Geo.LandscapeCornerM() + Geo.LandscapeExtentM();
			Dest.Build();
			MesherOpt.Destinations = &Dest;
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d destinations (places) for the roads that lead nowhere"), Dest.Items.Num());
		}
		else UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: places not read (%s): roads that lead nowhere are kept"), *PlaceErr);
	}
	// the places a driver must reach (acceptance test N30): the must-reach list beside the places file (a place outside the landscape square is left out: the roads of the next map reach it)
	TArray<FHtsMustReachPlace> MustReach;
	if (Opt.MustReachIn) MustReach = *Opt.MustReachIn;
	else if (!Opt.NetworkIn)
	{
		const FString MrFile = !Opt.MustReachFile.IsEmpty() ? Opt.MustReachFile : (Opt.PlacesFile.IsEmpty() ? FString() : FPaths::GetPath(Opt.PlacesFile) / TEXT("must_reach.json"));
		FString Txt;
		TArray<TSharedPtr<FJsonValue>> Arr;
		if (!MrFile.IsEmpty() && FFileHelper::LoadFileToString(Txt, *MrFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Txt), Arr))
		{
			const double Lo = Geo.LandscapeCornerM(), Hi = Geo.LandscapeCornerM() + Geo.LandscapeExtentM();
			for (const TSharedPtr<FJsonValue>& V : Arr)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				double Lat = 0.0, Lon = 0.0;
				if (!V.IsValid() || !V->TryGetObject(O) || !(*O)->TryGetNumberField(TEXT("lat"), Lat) || !(*O)->TryGetNumberField(TEXT("lon"), Lon)) continue;
				const FVector2d G = Geo.LatLonToGame(Lat, Lon);
				if (G.X < Lo || G.X > Hi || G.Y < Lo || G.Y > Hi) continue;
				FHtsMustReachPlace P;
				(*O)->TryGetStringField(TEXT("name"), P.Name);
				P.X = G.X; P.Y = G.Y;
				MustReach.Add(P);
			}
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d must-reach places (%s)"), MustReach.Num(), *MrFile);
		}
	}

	if (!Stage(TEXT("Preparing the road network"), 0.10)) return false;
	// 1. the network the mesh and the carve both use
	FHtsMesherOptions Prep = MesherOpt;
	FHtsMesherStats PrepStats;
	FHtsRoadMesher::PrepareNetwork(Net, Prep, Out.Prepared, &PrepStats);
	{
		// a road that stands on a deep embankment becomes a viaduct before anything is carved (the ground stays under it)
		FHtsRoadNetwork Bridged;
		FHtsFillStats FS;
		HtsNetworkOps::BridgeDeepFills(Out.Prepared, NaturalField, Opt.Fill, Bridged, FS);
		if (FS.Decks > 0 || FS.TailsCut > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Bridged, Opt.Mesher.Topology, Rep, TS);          // the nodes where a deck starts and ends get their junction records
			Out.Prepared = MoveTemp(Rep);
		}
	}
	{
		// ... and a road in a deep cut becomes a tunnel (the hill stays over it, the portals stand in cuttings of ExitM): the terrain decides the structures, like the data does
		FHtsTunnelPlanOptions TP = Opt.TunnelPlan;
		TP.Ground = &NaturalField;
		if (HtsNetworkOps::PlanTerrainTunnels(Out.Prepared, TP, Out.TunnelPlan) > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Out.Prepared, Opt.Mesher.Topology, Rep, TS);          // the nodes of the portals get their junction records
			Out.Prepared = MoveTemp(Rep);
		}
		if (Opt.Mesher.DeckEnds.bEnabled)
		{
			// a deck that leads nowhere is not removed (producer, 2026-10-23): it gets a road beyond its end
			FHtsDeckEndOptions DE = Opt.Mesher.DeckEnds;
			DE.Ground = &NaturalField;
			FHtsDeckEndStats DS;
			if (HtsNetworkOps::ExtendDeckEnds(Out.Prepared, DE, DS) > 0)
			{
				FHtsRoadNetwork Rep;
				FHtsTopologyStats TS;
				HtsNetworkOps::RepairTopology(Out.Prepared, Opt.Mesher.Topology, Rep, TS);
				Out.Prepared = MoveTemp(Rep);
				PrepStats.DeckEndsExtended += DS.Extended;
			}
		}
	}

	// roads that lead nowhere, once more: what the steps above and the ground repair below cut away leaves new free ends. Returns how many roads went.
	auto PruneLost = [&](const TCHAR* Why) -> int32
	{
		if (!MesherOpt.Destinations || !Opt.Mesher.Stubs.bEnabled) return 0;
		FHtsStubOptions Lost = Opt.Mesher.Stubs;
		Lost.Keep = MesherOpt.Destinations;
		Lost.Passes = 12;
		FHtsRoadNetwork Next;
		FHtsStubStats SS;
		HtsNetworkOps::DropDeadEndStubs(Out.Prepared, Lost, Next, SS);
		if (SS.Roads == 0) return 0;
		FHtsRoadNetwork Rep;
		FHtsTopologyStats TS;
		HtsNetworkOps::RepairTopology(Next, Opt.Mesher.Topology, Rep, TS);
		Out.Prepared = MoveTemp(Rep);
		PrepStats.StubsDropped += SS.Roads; PrepStats.LostDropped += SS.LostRoads; PrepStats.LostMetres += SS.LostMetres;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %s: %s"), Why, *SS.ToString());
		return SS.Roads;
	};
	PruneLost(TEXT("after the structure steps"));
	if (Opt.Mesher.CloseLinks.bEnabled)
	{
		// the turning areas before the closed links once more: the structure steps rebuilt the junction records (RepairTopology makes a dead end of two arms a plain node again; T06 +4 on the whole map)
		const int32 Turns = HtsGrades::TurnBeforeClosedLinks(Out.Prepared);
		if (Turns > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d open roads that end at a closed one got their turning area back after the structure steps"), Turns);
	}
	// what the old pass removed stays (producer, 2026-10-23: keep all the roads); counted on the network as it stands
	auto CountKept = [&](FHtsMesherStats& Into)
	{
		if (!Opt.Mesher.Stubs.bEnabled) return;
		FHtsStubOptions Meas = Opt.Mesher.Stubs;
		Meas.Keep = MesherOpt.Destinations; Meas.bRemove = false; Meas.Passes = 1;
		FHtsRoadNetwork Unused;
		FHtsStubStats SS;
		HtsNetworkOps::DropDeadEndStubs(Out.Prepared, Meas, Unused, SS);
		Into.DeadEndsKept = SS.KeptRoads; Into.LostKept = SS.KeptLostRoads; Into.LostKeptMetres = SS.KeptLostMetres;
	};
	if (Opt.bPrepareOnly)
	{
		// the network preparation alone: the connectivity and the free ends of the main roads can be judged on it (the acceptance tests that need a mesh do not run)
		Out.MeshStats = PrepStats;
		CountKept(Out.MeshStats);
		if (!Opt.DumpNetwork.IsEmpty())
		{
			FString Err;
			if (!Out.Prepared.SaveJson(Opt.DumpNetwork, Err)) { UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: %s"), *Err); }
			else { UE_LOG(LogHtsWorldGen, Log, TEXT("generate: prepared network written to %s"), *Opt.DumpNetwork); }
		}
		if (!Opt.QualityFile.IsEmpty() || Opt.bCheck)
		{
			FHtsQualityReport& Q = Out.Quality;
			Q = FHtsQualityReport();
			FHtsAcceptanceInputs AI;
			AI.Net = &Out.Prepared; AI.Carve = &Inputs; AI.Natural = &NaturalField; AI.Mesh = &Out.MeshStats; AI.Stack = &Opt.Mesher.Stack; AI.Clearance = &Opt.Mesher.Clearance; AI.Widths = &Opt.Mesher.Widen; AI.Destinations = MesherOpt.Destinations;
			AI.Source = &Net; AI.SourceMinXY = Geo.LandscapeCornerM() + 1.0; AI.SourceMaxXY = Geo.LandscapeCornerM() + Geo.LandscapeExtentM() - 1.0;
			if (OsmBaseline.Roads.Num() > 0) AI.OsmSource = &OsmBaseline;
			if (MustReach.Num() > 0) AI.MustReach = &MustReach;
			if (MesherOpt.Restore.Skeleton) AI.Restore = &MesherOpt.Restore;
			FHtsAcceptance::Run(AI, Out.Acceptance, &Q);
			TArray<FString> TLines;
			Out.Acceptance.Table().ParseIntoArrayLines(TLines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- acceptance tests (network only)"));
			for (const FString& L : TLines) { UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L); }
			if (!Opt.QualityFile.IsEmpty())
			{
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(Opt.QualityFile), true);
				Out.Acceptance.WriteJson(FPaths::ChangeExtension(Opt.QualityFile, TEXT("tests.json")));
				HtsQuality::ExplainNetwork(PrepStats.Link, Out.MeshStats, Out.Repair, Q);
				Q.SortWorstFirst();
				Q.Geo = Geo;
				Q.WriteJson(Opt.QualityFile);
			}
		}
		Out.Seconds = FPlatformTime::Seconds() - T0;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: prepared the network in %.1f s: %s"), Out.Seconds, *Out.MeshStats.ToString());
		return true;
	}

	// 2. a first mesh on the natural ground (only for the ground plans of the junction surfaces), 3. the terrain follows the roads and the junction surfaces that are built
	TArray<float> CarvedZ;
	auto HullsAndCarve = [&]() -> bool
	{
		if (Opt.Mesher.bApexes)
		{
			// the hairpin apexes once more on the network as it is carved: the viaducts, tunnels, deck ends and the ground repair after the preparation split and move roads (rb7: SH 41 at 670, 3294
			// had no apex in the result, the stage had seen the turn before them)
			Out.Prepared.Reindex();
			const int32 W = HtsHairpins::WidenApexes(Out.Prepared, Opt.Mesher.Hairpins);
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: hairpins: %d apexes widened on the network that is carved"), W);
		}
		TArray<FHtsPadHull> Hulls;
		{
			FHtsMesherOptions First = MesherOpt;
			First.bSkipPreparation = true;
			First.bCondition = false;
			First.bStructures = false;
			// (the natural ground is NaturalField)
			FHtsMeshCells Scratch(Geo);
			FHtsMesherStats S;
			FHtsRoadMesher::Build(Out.Prepared, Geo, &NaturalField, First, Scratch, S, nullptr, &Hulls);
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d junction surfaces give the carve their ground plans"), Hulls.Num());
		}
		const int32 NSpan = FHtsRoadMesher::FlagSpanPads(Out.Prepared, Hulls);
		if (NSpan > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d junction surfaces lie over a lower road and span instead of filling"), NSpan);
		Inputs.PadHulls.Reset();
		for (const FHtsPadHull& H : Hulls) { FHtsCarvePadHull C; C.bSpan = H.bSpan; C.Pts = H.Pts; C.Z = H.Z; C.GridX0 = H.GridX0; C.GridY0 = H.GridY0; C.GridStep = H.GridStep; C.GridNx = H.GridNx; C.GridNy = H.GridNy; C.GridZ = H.GridZ; Inputs.PadHulls.Add(MoveTemp(C)); }
		Inputs.Ribbons.Reset();                                  // the pad ribbons of the Python run belong to its junction surfaces; ours come from the mesh run
		{
			// debugging aid: HTS_DEBUG_HULLS=x,y,radius logs the ground plans of the junction surfaces near a spot (what the carve shapes the terrain to)
			TArray<FString> Dbg;
			FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_HULLS")).ParseIntoArray(Dbg, TEXT(","), true);
			if (Dbg.Num() == 3)
			{
				const FVector2d Spot(FCString::Atod(*Dbg[0]), FCString::Atod(*Dbg[1]));
				const double Rad = FCString::Atod(*Dbg[2]);
				for (const FHtsCarvePadHull& C : Inputs.PadHulls)
				{
					double MinD = 1e30, MaxD = 0.0;
					FVector2d Mid = FVector2d::ZeroVector;
					for (const FVector2d& V : C.Pts) { Mid += V; MinD = FMath::Min(MinD, FVector2d::Distance(V, Spot)); MaxD = FMath::Max(MaxD, FVector2d::Distance(V, Spot)); }
					if (C.Pts.Num() == 0 || MinD > Rad) continue;
					Mid /= C.Pts.Num();
					double Ext = 0.0;
					for (const FVector2d& A : C.Pts) for (const FVector2d& B : C.Pts) Ext = FMath::Max(Ext, FVector2d::Distance(A, B));
					UE_LOG(LogHtsWorldGen, Log, TEXT("HULLDBG hull at (%.1f, %.1f) z %.1f: %d vertices, longest chord %.1f m"), Mid.X, Mid.Y, C.Z, C.Pts.Num(), Ext);
				}
			}
		}
		FHtsCarveOptions CO = Opt.Carve;
		CO.SoftenPasses = Opt.SoftenPasses;
		CO.SoftenMaxM = Opt.SoftenMaxM;
		CO.SuperSample = Opt.SuperSample;
		CarvedZ.Reset();
		if (!FHtsCarver::Carve(Out.Prepared, Inputs, NaturalField.Raw(), CarvedZ, Out.CarveStats, Geo, CO)) { OutError = TEXT("carve failed"); return false; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: carve %.2f s (super sample x%d), %lld face vertices softened (%d passes)"), Out.CarveStats.TotalSeconds, Opt.SuperSample, Out.CarveStats.VerticesSoftened, Opt.SoftenPasses);
		return true;
	};
	if (!Stage(TEXT("Carving the terrain to the roads"), 0.30)) return false;
	if (!HullsAndCarve()) return false;
	// the plugin checks its own work: a road that floats over the carved ground is repaired (viaduct deck, dead-end tail cut) and the terrain is carved again for the changed network
	if (!Stage(TEXT("Checking that every road lies on the ground"), 0.55)) return false;
	if (Opt.bRepair)
	{
		FHtsHeightField First(Geo, TArray<float>(CarvedZ));
		FHtsRoadNetwork Fixed;
		HtsNetworkOps::RepairGroundConflicts(Out.Prepared, First, Opt.Repair, Fixed, Out.Repair);
		if (Out.Repair.Decks > 0 || Out.Repair.Trimmed > 0 || Out.Repair.Dropped > 0)
		{
			FHtsRoadNetwork Rep;
			FHtsTopologyStats TS;
			HtsNetworkOps::RepairTopology(Fixed, Opt.Mesher.Topology, Rep, TS);          // the new nodes where a deck starts and ends get their junction records
			Out.Prepared = MoveTemp(Rep);
			PruneLost(TEXT("after the ground repair"));
			if (!HullsAndCarve()) return false;
		}
		else if (PruneLost(TEXT("after the first carve")) > 0)
		{
			if (!HullsAndCarve()) return false;                      // the terrain follows the network that is left
		}
	}
	if (!Opt.DumpNetwork.IsEmpty())
	{
		FString Err;
		if (!Out.Prepared.SaveJson(Opt.DumpNetwork, Err)) { UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: %s"), *Err); }
		else { UE_LOG(LogHtsWorldGen, Log, TEXT("generate: prepared network written to %s"), *Opt.DumpNetwork); }
	}
	if (!Opt.OutR16.IsEmpty())
	{
		TArray<uint16> U16;
		FHtsCarver::ToU16(CarvedZ, Geo, U16);
		if (!FHtsCarver::SaveR16(Opt.OutR16, U16, OutError)) return false;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: wrote the carved ground %s"), *Opt.OutR16);
	}

	if (!Stage(TEXT("Building the road meshes"), 0.65)) return false;
	// 4. the real mesh on the carved ground
	Out.Cells = MakeUnique<FHtsMeshCells>(Geo);
	FHtsHeightField Ground(Geo, MoveTemp(CarvedZ));
	TArray<FHtsPadHull> GraphHulls;                          // what the road graph stage reads from the final mesh (strips, pad surfaces)
	FHtsMeshedStrips GraphStrips;
	{
		FHtsMesherOptions Second = MesherOpt;
		Second.bSkipPreparation = true;
		const bool bKeepStrips = Opt.bRoadGraph || (!Opt.FurnitureOut.IsEmpty() && Opt.Furniture.bEnabled);
		FHtsRoadMesher::Build(Out.Prepared, Geo, &Ground, Second, *Out.Cells, Out.MeshStats, nullptr, Opt.bRoadGraph ? &GraphHulls : nullptr, bKeepStrips ? &GraphStrips : nullptr);
		Out.MeshStats.Duplicates = PrepStats.Duplicates;
		Out.MeshStats.Snapped = PrepStats.Snapped;
		Out.MeshStats.StubsDropped = PrepStats.StubsDropped;
		Out.MeshStats.Fillets = PrepStats.Fillets;
		Out.MeshStats.Bridged = PrepStats.Bridged;
		Out.MeshStats.Nodes = PrepStats.Nodes;
		Out.MeshStats.Contracted = PrepStats.Contracted;
		Out.MeshStats.Collapsed = PrepStats.Collapsed;
		Out.MeshStats.LoopsDropped = PrepStats.LoopsDropped;
		Out.MeshStats.GapRoads = PrepStats.GapRoads;
		Out.MeshStats.BendsMerged = PrepStats.BendsMerged;
		Out.MeshStats.Linked = PrepStats.Linked;
		Out.MeshStats.Widened = PrepStats.Widened;
		Out.MeshStats.StackDecks = PrepStats.StackDecks;
			Out.MeshStats.WaterDecks = PrepStats.WaterDecks;
			Out.MeshStats.OsmDecks = PrepStats.OsmDecks;
			Out.MeshStats.Osm = PrepStats.Osm;
			Out.MeshStats.Crossings = PrepStats.Crossings;
			Out.MeshStats.Input = PrepStats.Input;
		Out.MeshStats.Link = PrepStats.Link;
		Out.MeshStats.LateLinked = PrepStats.LateLinked;
		Out.MeshStats.LostDropped = PrepStats.LostDropped;
		Out.MeshStats.LostMetres = PrepStats.LostMetres;
		Out.MeshStats.DeckEndsExtended = PrepStats.DeckEndsExtended;
		Out.MeshStats.ClosedLinks = PrepStats.ClosedLinks;
		Out.MeshStats.OsmTunnelsMade = PrepStats.OsmTunnelsMade;
		Out.MeshStats.OsmTunnelStats = PrepStats.OsmTunnelStats;
		CountKept(Out.MeshStats);
		Out.MeshStats.RefLink = PrepStats.RefLink;
		Out.MeshStats.Restore = PrepStats.Restore;
	}
	const bool bReport = !Opt.QualityFile.IsEmpty() || Opt.bCheck;
	if (!Opt.FurnitureOut.IsEmpty() && Opt.Furniture.bEnabled && GraphStrips.Strips.Num() > 0)
	{
		// roadside furniture on the real surface of the final mesh: beside every road, never on it
		if (!Stage(TEXT("Building the roadside furniture"), 0.70)) return false;
		Out.Furniture = MakeUnique<FHtsMeshCells>(Geo);
		FHtsFurniture::Build(Out.Prepared, GraphStrips, Ground, Opt.Furniture, *Out.Furniture, Out.FurnitureStats);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %s"), *Out.FurnitureStats.ToString());
	}
	FHtsRoadGraphInputs GraphIn;
	if (Opt.bRoadGraph)
	{
		// stage N14: the lanes the traffic drives on, from the strips and pad surfaces of the final mesh and the carved ground
		if (!Stage(TEXT("Drawing the lanes (road graph)"), 0.78)) return false;
		GraphIn.Net = &Out.Prepared; GraphIn.Strips = &GraphStrips; GraphIn.Hulls = &GraphHulls; GraphIn.Ground = &Ground;
		GraphIn.Geo = Geo; GraphIn.Region = Opt.GraphRegion; GraphIn.Run = Opt.GraphRun; GraphIn.Options = Opt.Graph;
		Out.Graph = MakeUnique<FHtsRoadGraph>();
		if (!FHtsRoadGraphBuilder::Build(GraphIn, *Out.Graph, Out.GraphStats)) { OutError = TEXT("road graph: no strips to draw lanes on"); return false; }
		if (!bReport && !Out.Furniture.IsValid()) GraphStrips = FHtsMeshedStrips();           // nothing else reads them
	}
	if (!Stage(TEXT("Healing the seams and auditing the mesh"), 0.80)) return false;
	if (Opt.bAudit)
	{
		FHtsAuditOptions AO;
		FHtsRoadAudit::Run(*Out.Cells, &Out.Prepared, AO, Out.Audit);
		TArray<FString> Lines;
		Out.Audit.Summary().ParseIntoArrayLines(Lines);
		UE_LOG(LogHtsWorldGen, Log, TEXT("---- audit before healing"));
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
		if (!Opt.AuditFile.IsEmpty()) Out.Audit.WriteJson(Opt.AuditFile);
	}
	FHtsAuditReport Final;
	bool bHaveFinal = false;
	if (Opt.bHeal)
	{
		FHtsRoadAudit::Heal(*Out.Cells, Opt.Heal, Out.HealStats);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: heal: %s"), *Out.HealStats.ToString());
	}
	if (Out.Furniture.IsValid())
	{
		// the heal paves holes and bridges seams: furniture that stood beside the road before may stand on road surface now (nothing solid stays on a road)
		Out.FurnitureStats.RemovedOnRoad = FHtsFurniture::RemoveOnRoad(*Out.Furniture, *Out.Cells, Out.FurnitureStats.EndSpots);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: furniture: %d triangles taken off road surfaces (last-resort pass)"), Out.FurnitureStats.RemovedOnRoad);
	}
	if (Opt.Drive.bEnabled)
	{
		// a wall or parapet of a structure that stands on a road surface (a viaduct's parapet across the pad of a junction, the inner wall of a stacked hairpin): out (the same test as the furniture's F01, for the structures)
		FHtsOnRoadRule Rule;
		Rule.OnlySlot = HtsSlots::Struct; Rule.MinDepthM = 0.5; Rule.ZBelowM = 0.15;
		Out.StructWallsRemoved = FHtsFurniture::RemoveOnRoad(*Out.Cells, *Out.Cells, Out.FurnitureStats.EndSpots, 3.0, Rule);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: structures: %d wall triangles taken off road surfaces"), Out.StructWallsRemoved);
	}
	if (Out.Graph.IsValid() && Opt.Drive.bEnabled)
	{
		// the drivability audit: a truck drives every lane and every junction path of the final mesh
		if (!Stage(TEXT("Driving every lane"), 0.82)) return false;
		static const TArray<FVector3d> NoEndSpots;
		FHtsDrivability::Run(*Out.Graph, *Out.Cells, Out.Furniture.Get(), Out.Furniture.IsValid() ? Out.FurnitureStats.EndSpots : NoEndSpots, Opt.Drive, Out.DriveIssues, Out.DriveStats, &Ground);
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %s"), *Out.DriveStats.ToString());
	}
	if (Opt.bAudit && Opt.bHeal || bReport)
	{
		FHtsAuditOptions AO;
		FHtsRoadAudit::Run(*Out.Cells, &Out.Prepared, AO, Final);
		bHaveFinal = true;
		if (Opt.bAudit)
		{
			TArray<FString> Lines;
			Final.Summary().ParseIntoArrayLines(Lines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- audit %s"), Opt.bHeal ? TEXT("after healing") : TEXT("(final)"));
			for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
			if (!Opt.AuditFile.IsEmpty() && Opt.bHeal) Final.WriteJson(Opt.AuditFile.Replace(TEXT(".json"), TEXT("_healed.json")));
		}
	}
	{
		const FHtsMesherStats& M = Out.MeshStats;
		UE_LOG(LogHtsWorldGen, Log, TEXT("generate: road edges against the ground: %.0f km measured, buried %.2f km (%.2f %%), floating over 3 m %.2f km (%.2f %%)"), M.EdgeM / 1000.0, M.BuriedEdgeM / 1000.0, 100.0 * M.BuriedEdgeM / FMath::Max(M.EdgeM, 1.0), M.FloatingEdgeM / 1000.0, 100.0 * M.FloatingEdgeM / FMath::Max(M.EdgeM, 1.0));
		if (Opt.bAudit && !Opt.AuditFile.IsEmpty())
		{
			FString J = TEXT("[\n");
			for (int32 i = 0; i < M.GroundSpots.Num(); ++i)
			{
				const FHtsGroundCheck::FSpot& S = M.GroundSpots[i];
				J += FString::Printf(TEXT("%s{\"x\": %.1f, \"y\": %.1f, \"z\": %.2f, \"depth\": %.2f, \"road\": %d, \"kind\": \"%s\"}"), i ? TEXT(",\n") : TEXT(""), S.P.X, S.P.Y, S.P.Z, S.Depth, Out.Prepared.Roads.IsValidIndex(S.Road) ? Out.Prepared.Roads[S.Road].Uid : -1, S.bBuried ? TEXT("buried") : TEXT("floating"));
			}
			J += TEXT("\n]\n");
			FFileHelper::SaveStringToFile(J, *Opt.AuditFile.Replace(TEXT(".json"), TEXT("_ground.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}
	if (!Stage(TEXT("Running the acceptance tests"), 0.92)) return false;
	// 5. the defect register: where, which stage, why
	if (bReport)
	{
		const FHtsHeightField& Natural = NaturalField;
		FHtsQualityReport& Q = Out.Quality;
		Q = FHtsQualityReport();
		Q.Header = FString::Printf(TEXT("Stages: %d roads widened to the class minimum; %d viaduct decks over stacked legs; %d decks over rivers and lakes; %s; free ends: %s; %d dead-end turning areas. %s"),
			PrepStats.Widened, PrepStats.StackDecks, PrepStats.WaterDecks, *Out.Repair.ToString(), *PrepStats.Link.ToString(), Out.MeshStats.DeadEndPads, bHaveFinal ? *Final.Summary().Replace(TEXT("\n"), TEXT("; ")) : TEXT(""));
		{
			FHtsAcceptanceInputs AI;
			AI.Net = &Out.Prepared; AI.Carve = &Inputs; AI.Ground = &Ground; AI.Natural = &Natural; AI.Mesh = &Out.MeshStats; AI.Audit = bHaveFinal ? &Final : nullptr;
			AI.Cells = Out.Cells.Get(); AI.CarveStats = &Out.CarveStats; AI.Repair = &Out.Repair; AI.Stack = &Opt.Mesher.Stack; AI.Clearance = &Opt.Mesher.Clearance; AI.Widths = &Opt.Mesher.Widen;
			if (Out.Graph.IsValid()) { AI.Graph = Out.Graph.Get(); AI.GraphInputs = &GraphIn; } AI.CarveOptions = &Opt.Carve; AI.OsmBridges = &Opt.Mesher.OsmBridges;
			AI.Destinations = MesherOpt.Destinations;
			AI.Source = &Net; AI.SourceMinXY = Geo.LandscapeCornerM() + 1.0; AI.SourceMaxXY = Geo.LandscapeCornerM() + Geo.LandscapeExtentM() - 1.0;
			if (OsmBaseline.Roads.Num() > 0) AI.OsmSource = &OsmBaseline;
			if (MustReach.Num() > 0) AI.MustReach = &MustReach;
			if (MesherOpt.Restore.Skeleton) AI.Restore = &MesherOpt.Restore;
			AI.Furniture = Out.Furniture.Get(); AI.FurnitureEnds = &Out.FurnitureStats.EndSpots;
			if (Out.Graph.IsValid() && Opt.Drive.bEnabled) { AI.Drive = &Out.DriveStats; AI.DriveIssues = &Out.DriveIssues; }
			FHtsAcceptance::Run(AI, Out.Acceptance, &Q);
			TArray<FString> TLines;
			Out.Acceptance.Table().ParseIntoArrayLines(TLines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- acceptance tests"));
			for (const FString& L : TLines) { UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L); }
			if (!Opt.QualityFile.IsEmpty())
			{
				Out.Acceptance.WriteJson(FPaths::ChangeExtension(Opt.QualityFile, TEXT("tests.json")));
				Out.Acceptance.WriteMarkdown(FPaths::ChangeExtension(Opt.QualityFile, TEXT("tests.md")));
			}
		}
		HtsQuality::ExplainInput(PrepStats.Input, Q);
		HtsQuality::ExplainNetwork(PrepStats.Link, Out.MeshStats, Out.Repair, Q);
		HtsQuality::ExplainGround(Out.Prepared, Natural, Ground, Out.MeshStats.GroundSpots, Q);
		if (bHaveFinal) HtsQuality::ExplainAudit(Out.Prepared, Final, Q);
		Q.SortWorstFirst();
		Q.Geo = Geo;
		if (!Opt.QualityFile.IsEmpty())
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Opt.QualityFile), true);
			if (Q.WriteJson(Opt.QualityFile) && Q.WriteMarkdown(FPaths::ChangeExtension(Opt.QualityFile, TEXT("md")))) UE_LOG(LogHtsWorldGen, Log, TEXT("generate: defect register written to %s (and .md)"), *Opt.QualityFile);
		}
		TArray<FString> Lines;
		Q.Summary().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
		// the regression sites of the playtests: the defects within each of them (a fixed site reads clean)
		const FString SitesFile = !Opt.SitesFile.IsEmpty() ? Opt.SitesFile : (Opt.PlacesFile.IsEmpty() || Opt.NetworkIn ? FString() : FPaths::GetPath(Opt.PlacesFile) / TEXT("regression_sites.json"));
		FString SitesText, SitesErr;
		TArray<FHtsSite> Sites;
		if (!SitesFile.IsEmpty() && FFileHelper::LoadFileToString(SitesText, *SitesFile))
		{
			if (!HtsQuality::ParseSites(SitesText, Sites, SitesErr)) UE_LOG(LogHtsWorldGen, Warning, TEXT("generate: regression sites not read (%s): %s"), *SitesFile, *SitesErr);
			const TArray<FString> SiteLines = HtsQuality::SiteReport(Q, Sites);
			for (const FString& L : SiteLines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
			if (!Opt.QualityFile.IsEmpty() && SiteLines.Num() > 0) FFileHelper::SaveStringToFile(FString::Join(SiteLines, TEXT("\n")) + TEXT("\n"), *FPaths::ChangeExtension(Opt.QualityFile, TEXT("sites.txt")));
		}
	}
	if (Opt.bKeepGround) Out.Carved = MakeUnique<FHtsHeightField>(MoveTemp(Ground));
	Stage(TEXT("Done"), 1.0);
	Out.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("generate: done in %.1f s: %s"), Out.Seconds, *Out.MeshStats.ToString());
	return true;
}

#include "HtsWorldGenCommandlet.h"
#include "HtsSignsCommand.h"

namespace
{
	/** -Task=Generate [-Network=..] [-Base=..] [-Inputs=..] [-OutR16=..] [-OutDir=<folder for the .hrc cells>] [-DumpNetwork=..] [-Soften=3] [-NoHeal] [-Audit [-AuditOut=..]] [-NoCondition] [-No<Stage>] */
	int32 GenerateMain(const FString& Params)
	{
		FHtsGenerateOptions Opt = FHtsGenerator::DefaultOptions();
		FHtsGenerator::ParseOptions(Params, Opt);
		FHtsGenerateResult R;
		FString Error;
		if (!FHtsGenerator::Run(Opt, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %s"), *Error); return 3; }
		if (FParse::Param(*Params, TEXT("Gate")) && R.Acceptance.CriticalFailed() > 0) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %d critical acceptance tests failed (gate)"), R.Acceptance.CriticalFailed()); return 5; }
		FString OutDir;
		if (FParse::Value(*Params, TEXT("OutDir="), OutDir) && !OutDir.IsEmpty())
		{
			OutDir = FPaths::ConvertRelativePathToFull(OutDir);
			if (!R.Cells->WriteHrc(OutDir, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %s"), *Error); return 4; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d cells, %d triangles written to %s"), R.Cells->CellCount(), R.Cells->TriangleCount(), *OutDir);
		}
		if (R.Furniture.IsValid() && !Opt.FurnitureOut.IsEmpty())
		{
			if (!R.Furniture->WriteHrc(Opt.FurnitureOut, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: %s"), *Error); return 4; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("generate: %d furniture cells, %d triangles written to %s"), R.Furniture->CellCount(), R.Furniture->TriangleCount(), *Opt.FurnitureOut);
		}
		if (FParse::Param(*Params, TEXT("Signs")))                   // the signs of the roads this run just made (stage Signs; -SignsOut=<folder>, default <folder of -OutR16>/signs)
		{
			if (Opt.DumpNetwork.IsEmpty() || Opt.OutR16.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("generate: -Signs needs -DumpNetwork=<net_prepared.json> and -OutR16=<carved.r16>")); return 2; }
			FString SignsOut;
			if (!FParse::Value(*Params, TEXT("SignsOut="), SignsOut) || SignsOut.IsEmpty()) SignsOut = FPaths::GetPath(Opt.OutR16) / TEXT("signs");
			const int32 SignsRc = HtsRunSignsStage(Params, Opt.DumpNetwork, Opt.OutR16, FPaths::ConvertRelativePathToFull(SignsOut));
			if (SignsRc != 0) return SignsRc;
			if (FParse::Param(*Params, TEXT("Gantries")))              // the overhead gantries against these signs (-GantriesOut=<folder>, default <folder of -OutR16>/gantries)
			{
				FString GantriesOut;
				if (!FParse::Value(*Params, TEXT("GantriesOut="), GantriesOut) || GantriesOut.IsEmpty()) GantriesOut = FPaths::GetPath(Opt.OutR16) / TEXT("gantries");
				const int32 GantryRc = HtsRunGantriesStage(Params, Opt.DumpNetwork, Opt.OutR16, FPaths::ConvertRelativePathToFull(GantriesOut), FPaths::ConvertRelativePathToFull(SignsOut) / TEXT("signs_manifest.json"));
				if (GantryRc != 0) return GantryRc;
			}
		}
		return 0;
	}

	FHtsCommandRegistrar GGenerate(TEXT("Generate"), &GenerateMain);
}
