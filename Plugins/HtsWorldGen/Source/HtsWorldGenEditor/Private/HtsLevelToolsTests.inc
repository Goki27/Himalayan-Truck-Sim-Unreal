// Automation tests of UHtsLevelTools (Hts.LevelTools.*), included at the end of HtsLevelTools.cpp so that they can use its internals. The producer's rules of 2026-10-24 (Docs/ENGINEERING_RULES.md):
// unit tests, integration tests, the test comes first, and the author breaks the feature on purpose and keeps every break as a test.
//
// How they run: the tools edit "the open Kumaon map". A test that needs a map REPLACES the open map with a blank one (NewBlankMap) and makes it count as the Kumaon map (GMapOverride), so these
// tests run only without rendering (UnrealEditor-Cmd ... -nullrhi); in a normal editor window they report "skipped" and leave the open map alone. The libraries the tools call by name are
// replaced by UHtsLevelToolsFake (records the calls, spawns marker actors in the folder it is given), so no Kumaon assets are needed. Marker actors sit in every folder the tools empty; a
// refused call must leave ALL of them (and the fake library must not have been called). Break attempts, each a test: the map is not open, folders missing / empty / corrupt manifests,
// instance files with bad rows, missing meshes, the library missing, a failing library call in the middle of a run, a run twice in a row, a file another program holds open, a package that
// cannot be saved, a huge number of actors, a huge height map size. Not testable, so not tested: a cancel in the middle (the tools run synchronously on the game thread and cannot be
// cancelled; every step replaces what it made, so running it again is the way back), half of the World Partition unloaded (the blank map has no World Partition: Hts.LevelTools.Live.* and
// scratch/refresh_level.sh check that on the real map).
//
// Run: scratch/hlt_test.sh [filter]     (UnrealEditor-Cmd, private build copy HtsDevAssets)

#if WITH_DEV_AUTOMATION_TESTS

#include "HtsLevelToolsFake.h"
#include "HtsVehicleAssetsTestTypes.h"
#include "HtsFuelStations.h"

#include <limits>
#include "LandscapeBlueprintBrushBase.h"
#include "LandscapeSettings.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Curves/CurveFloat.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "ToolsetRegistry/ToolCallAsyncResultString.h"
#include "ToolsetRegistry/UToolsetRegistry.h"
#include "Components/StaticMeshComponent.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace HtsLevelToolsTests
{
	using FSnapshot = TMap<FString, int32>;

	const TCHAR* const FakeLibrary = TEXT("/Script/HtsWorldGenEditor.HtsLevelToolsFake");
	const TCHAR* const NoLibrary = TEXT("/Script/HtsWorldGenEditor.ThereIsNoSuchLibrary");
	const FString KitFolder = TEXT("/Game/HimalayanTruckSim/Roads/Signs/Kit");
	const FString GantryKitFolder = TEXT("/Game/HimalayanTruckSim/Roads/Signs/GantryKit");
	const FString FurnCells = TEXT("/Game/HimalayanTruckSim/Roads/FurnCells");
	const FString WallCells = TEXT("/Game/HimalayanTruckSim/Roads/WallCells");

	/** Actors per outliner folder of the open map. */
	FSnapshot Snapshot()
	{
		FSnapshot S;
		for (const AActor* Actor : ActorSubsystem()->GetAllLevelActors()) S.FindOrAdd(Actor->GetFolderPath().IsNone() ? FString() : Actor->GetFolderPath().ToString())++;
		return S;
	}

	bool Same(const FSnapshot& A, const FSnapshot& B)
	{
		if (A.Num() != B.Num()) return false;
		for (const TPair<FString, int32>& P : A) { const int32* Other = B.Find(P.Key); if (!Other || *Other != P.Value) return false; }
		return true;
	}

	FString Describe(const FSnapshot& S)
	{
		TArray<FString> Parts;
		for (const TPair<FString, int32>& P : S) Parts.Add(FString::Printf(TEXT("%s=%d"), P.Key.IsEmpty() ? TEXT("(none)") : *P.Key, P.Value));
		Parts.Sort();
		return FString::Join(Parts, TEXT(", "));
	}

	int32 CountIn(const FString& Prefix)
	{
		int32 N = 0;
		for (const AActor* Actor : ActorSubsystem()->GetAllLevelActors()) if (InFolder(Actor, Prefix)) ++N;
		return N;
	}

	template <typename T>
	int32 CountOf(UWorld* World)
	{
		int32 N = 0;
		for (TActorIterator<T> It(World); It; ++It) ++N;
		return N;
	}

	/** The Water plugin's brush manager (its class is in a private header of WaterEditor, so it is spawned by name), owned by a landscape or by none. */
	ALandscapeBlueprintBrushBase* SpawnBrushManager(FAutomationTestBase& T, UWorld* World, ALandscape* Owner)
	{
		UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/WaterEditor.WaterBrushManager"));
		if (!T.TestNotNull(TEXT("the Water plugin's WaterBrushManager class"), Class)) return nullptr;
		ALandscapeBlueprintBrushBase* Brush = Cast<ALandscapeBlueprintBrushBase>(World->SpawnActor(Class));
		T.TestNotNull(TEXT("a brush manager spawned"), Brush);
		if (Brush && Owner) Brush->SetOwningLandscape(Owner);
		return Brush;
	}

	/** Plain marker actors in an outliner folder. */
	void Mark(UWorld* World, const FString& Folder, int32 Count = 1)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			AActor* Actor = World->SpawnActor<AActor>();
			if (Actor) Actor->SetFolderPath(FName(*Folder));
		}
	}

	/** One marker in every folder the tools empty, so that a refused call that touched anything shows. */
	void MarkDestructiveFolders(UWorld* World)
	{
		for (const TCHAR* Folder : { TEXT("Villages/Core"), TEXT("VillageWalls"), TEXT("Forest/b_00_00"), TEXT("Rocks/big/b_00_00"), TEXT("Rocks/small/b_00_00"), TEXT("Roads_Furniture"), TEXT("Roads_Generated"),
			TEXT("Roads/Signs"), TEXT("FuelStations"), TEXT("Roads/Gantries/Structure"), TEXT("Water/Rivers"), TEXT("Water/Lakes"), TEXT("Keep"), TEXT("") })
			Mark(World, Folder);
	}

	struct FResult
	{
		bool bOk = false;
		FString Text, Error;
		TSharedPtr<FJsonObject> Json;

		double Num(const TCHAR* Field, double Default = -1.0) const { double V; return Json.IsValid() && Json->TryGetNumberField(Field, V) ? V : Default; }
		double Removed(const TCHAR* Folder) const
		{
			const TSharedPtr<FJsonObject>* O; double V;
			return Json.IsValid() && Json->TryGetObjectField(TEXT("removed"), O) && (*O)->TryGetNumberField(Folder, V) ? V : 0.0;
		}
	};

	FResult Parse(const FString& Text)
	{
		FResult R;
		R.Text = Text;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), R.Json) || !R.Json.IsValid()) return R;
		R.Json->TryGetBoolField(TEXT("ok"), R.bOk);
		R.Json->TryGetStringField(TEXT("error"), R.Error);
		return R;
	}

	/** The test map, the fake libraries, temporary files and in-memory assets; everything is put back in the destructor. */
	struct FFixture
	{
		FAutomationTestBase& Test;
		bool bReady = false;
		UWorld* World = nullptr;
		FString SavedOverride;
		const TCHAR* SavedMapLibrary;
		const TCHAR* SavedRoadLibrary;
		bool bSavedSkip;
		TArray<FString> Dirs, Files;
		TArray<TWeakObjectPtr<UObject>> Assets;

		explicit FFixture(FAutomationTestBase& InTest, bool bFakeLibraries = true)
			: Test(InTest), SavedOverride(GMapOverride), SavedMapLibrary(GMapBuildLibrary), SavedRoadLibrary(GRoadImportLibrary), bSavedSkip(bSkipSave)
		{
			if (FApp::CanEverRender() || !GEditor || !GMapOverride.IsEmpty())
			{
				Test.AddInfo(TEXT("skipped: this test replaces the open map, so it runs only without rendering (UnrealEditor-Cmd -nullrhi)"));
				return;
			}
			World = UEditorLoadingAndSavingUtils::NewBlankMap(false);
			if (!World) { Test.AddError(TEXT("cannot create a blank map")); return; }
			GMapOverride = World->GetOutermost()->GetName();
			bSkipSave = true;
			if (bFakeLibraries) { GMapBuildLibrary = FakeLibrary; GRoadImportLibrary = FakeLibrary; }
			UHtsLevelToolsFake::Reset();
			Test.AddExpectedError(TEXT("level tools:"), EAutomationExpectedErrorFlags::Contains, -1);   // refusals are logged as errors: expected, any number of them
			bReady = true;
		}

		~FFixture()
		{
			GMapOverride = SavedOverride; GMapBuildLibrary = SavedMapLibrary; GRoadImportLibrary = SavedRoadLibrary; bSkipSave = bSavedSkip;
			UHtsLevelToolsFake::Reset();
			for (const FString& File : Files) IFileManager::Get().Delete(*File, false, true, true);
			for (const FString& Dir : Dirs) IFileManager::Get().DeleteDirectory(*Dir, false, true);
			for (const TWeakObjectPtr<UObject>& Asset : Assets)
				if (UObject* Object = Asset.Get())
				{
					FAssetRegistryModule::AssetDeleted(Object);
					Object->ClearFlags(RF_Public | RF_Standalone);
					Object->MarkAsGarbage();
				}
		}

		/** An in-memory asset (never saved) that the asset registry knows, so DoesAssetExist and ListAssets see it. */
		UObject* Asset(UClass* Class, const FString& Path)
		{
			UPackage* Package = CreatePackage(*Path);
			UObject* Object = NewObject<UObject>(Package, Class, *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
			FAssetRegistryModule::AssetCreated(Object);
			Assets.Add(Object);
			return Object;
		}

		void Mesh(const FString& Folder, const TCHAR* Name) { Asset(UStaticMesh::StaticClass(), Folder / Name); }

		void FurnitureMaterials()
		{
			for (const TCHAR* Name : { TEXT("M_HTS_Furn_Stone"), TEXT("M_HTS_Furn_Steel"), TEXT("M_HTS_Furn_Rock") }) Asset(UMaterial::StaticClass(), FString(FurnitureMaterialFolder) + Name);
		}

		/** A fresh test region: Data/Regions/<name> and Data/Generated/<name> (emptied). */
		FString Region(const TCHAR* Name)
		{
			const FString R = FString(TEXT("_hts_test_")) + Name;
			for (const FString& Dir : { Root() / TEXT("Data/Regions") / R, Root() / TEXT("Data/Generated") / R })
			{
				IFileManager::Get().DeleteDirectory(*Dir, false, true);
				IFileManager::Get().MakeDirectory(*Dir, true);
				Dirs.Add(Dir);
			}
			return R;
		}

		FString RegionFile(const FString& Region, const TCHAR* Name) const { return Root() / TEXT("Data/Regions") / Region / Name; }
		FString GeneratedDir(const FString& Region, const TCHAR* Sub = nullptr) { const FString D = Root() / TEXT("Data/Generated") / Region / (Sub ? Sub : TEXT("")); IFileManager::Get().MakeDirectory(*D, true); return D; }

		FString Put(const FString& File, const FString& Text)
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
			FFileHelper::SaveStringToFile(Text, *File);
			Files.Add(File);
			return File;
		}

		FString PutBytes(const FString& File, int64 Bytes)
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
			TArray<uint8> Zero;
			Zero.SetNumZeroed(static_cast<int32>(Bytes));
			FFileHelper::SaveArrayToFile(Zero, *File);
			Files.Add(File);
			return File;
		}

		FString TempDir(const TCHAR* Name)
		{
			const FString D = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsLevelToolsTests") / Name;
			IFileManager::Get().DeleteDirectory(*D, false, true);
			IFileManager::Get().MakeDirectory(*D, true);
			Dirs.Add(D);
			return D;
		}
	};

	/** The call was refused with a reason, changed nothing in the map and did not reach the (fake) library. */
	FResult Refused(FAutomationTestBase& T, const FString& What, const FString& Answer, const FSnapshot& Before, const TCHAR* Contains = nullptr)
	{
		const FResult R = Parse(Answer);
		T.TestFalse(*FString::Printf(TEXT("%s: refused (answer: %s)"), *What, *Answer.Left(300)), R.bOk);
		T.TestFalse(*FString::Printf(TEXT("%s: the answer says why"), *What), R.Error.IsEmpty());
		if (Contains) T.TestTrue(*FString::Printf(TEXT("%s: the error mentions '%s' (error: %s)"), *What, Contains, *R.Error), R.Error.Contains(Contains));
		const FSnapshot After = Snapshot();
		T.TestTrue(*FString::Printf(TEXT("%s: nothing in the map changed (before: %s; after: %s)"), *What, *Describe(Before), *Describe(After)), Same(Before, After));
		T.TestTrue(*FString::Printf(TEXT("%s: the library was not called (calls: %s)"), *What, *FString::Join(UHtsLevelToolsFake::Calls, TEXT("; "))), UHtsLevelToolsFake::Calls.IsEmpty());
		UHtsLevelToolsFake::Calls.Reset();
		return R;
	}

	FResult Succeeded(FAutomationTestBase& T, const FString& What, const FString& Answer)
	{
		const FResult R = Parse(Answer);
		T.TestTrue(*FString::Printf(TEXT("%s: ok (answer: %s)"), *What, *Answer.Left(400)), R.bOk);
		return R;
	}

	/** Every tool of the toolset with arguments that point at nothing. */
	TArray<TPair<FString, TFunction<FString()>>> AllTools()
	{
		TArray<TPair<FString, TFunction<FString()>>> Tools;
		Tools.Emplace(TEXT("ActorCounts"), [] { return UHtsLevelTools::ActorCounts(false); });
		Tools.Emplace(TEXT("ActorCounts(force)"), [] { return UHtsLevelTools::ActorCounts(true); });
		Tools.Emplace(TEXT("CleanEnvActors"), [] { return UHtsLevelTools::CleanEnvActors(); });
		Tools.Emplace(TEXT("CleanFolders"), [] { return UHtsLevelTools::CleanFolders(TEXT("Villages,Forest")); });
		Tools.Emplace(TEXT("ImportSigns"), [] { return UHtsLevelTools::ImportSigns(TEXT("_hts_test_nowhere")); });
		Tools.Emplace(TEXT("ImportGantries"), [] { return UHtsLevelTools::ImportGantries(TEXT("_hts_test_nowhere")); });
		Tools.Emplace(TEXT("ImportInfra"), [] { return UHtsLevelTools::ImportInfra(TEXT("_hts_test_nowhere")); });
		Tools.Emplace(TEXT("ImportCells"), [] { return UHtsLevelTools::ImportCells(TEXT("D:/hts_test_nowhere")); });
		Tools.Emplace(TEXT("ReplaceLandscape"), [] { return UHtsLevelTools::ReplaceLandscape(TEXT("D:/hts_test_nowhere.r16"), TEXT("D:/hts_test_nowhere.json")); });
		Tools.Emplace(TEXT("ImportFurniture"), [] { return UHtsLevelTools::ImportFurniture(TEXT("D:/hts_test_nowhere")); });
		Tools.Emplace(TEXT("BuildWaterBodies"), [] { return UHtsLevelTools::BuildWaterBodies(TEXT("_hts_test_nowhere")); });
		Tools.Emplace(TEXT("ImportVillages"), [] { return UHtsLevelTools::ImportVillages(TEXT("_hts_test_nowhere"), 500.f); });
		Tools.Emplace(TEXT("ImportVillageWalls"), [] { return UHtsLevelTools::ImportVillageWalls(TEXT("D:/hts_test_nowhere")); });
		Tools.Emplace(TEXT("BakeForest"), [] { return UHtsLevelTools::BakeForest(TEXT("_hts_test_nowhere"), 500.f, 2200.f, 2800.f); });
		Tools.Emplace(TEXT("BakeRocks"), [] { return UHtsLevelTools::BakeRocks(TEXT("_hts_test_nowhere"), 500.f, 2200.f, 2800.f, 700.f, 1000.f); });
		Tools.Emplace(TEXT("PlaceLandmarks"), [] { return UHtsLevelTools::PlaceLandmarks(TEXT("_hts_test_nowhere")); });
	Tools.Emplace(TEXT("ImportFuelStations"), [] { return UHtsLevelTools::ImportFuelStations(TEXT("_hts_test_nowhere")); });
	Tools.Emplace(TEXT("ShowRegion"), [] { return UHtsLevelTools::ShowRegion(900.f, 3600.f, 1500.f); });
		return Tools;
	}

	const FString Instances = TEXT(R"({"SM_HtsTest_A": [[10, 20, 0, 90], [30, 40, 0, 0, 1, 1, 1]], "SM_HtsTest_B": [[50, 60, 0, 45]]})");   // 3 rows
}

using namespace HtsLevelToolsTests;

// ---------------------------------------------------------------------------------------------------------------------------------- the map is not open

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsMapGuardTest, "Hts.LevelTools.MapGuard", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsMapGuardTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	GMapOverride = TEXT("/Game/HtsLevelToolsTest/NotOpen");                     // the open map is a blank one: the Kumaon map is "closed" (and not on disk, so the tools must not try to open it)
	MarkDestructiveFolders(F.World);
	const FSnapshot Before = Snapshot();
	for (const TPair<FString, TFunction<FString()>>& Tool : AllTools()) Refused(*this, Tool.Key + TEXT(" with the Kumaon map closed"), Tool.Value(), Before, TEXT("not open"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- CleanEnvActors / CleanFolders

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsCleanTest, "Hts.LevelTools.Clean", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsCleanTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	UWorld* W = F.World;
	Mark(W, TEXT("Villages/Core"), 3); Mark(W, TEXT("VillageWalls"), 1); Mark(W, TEXT("Forest/b_01_01"), 2); Mark(W, TEXT("Rocks/small/b_00_00"), 4); Mark(W, TEXT("Roads_Furniture"), 2); Mark(W, TEXT("Roads_Generated"), 1);
	Mark(W, TEXT("Roads/Signs"), 2); Mark(W, TEXT("Keep"), 2); Mark(W, TEXT(""), 2);
	const int32 Before = ActorSubsystem()->GetAllLevelActors().Num();

	const FResult First = Succeeded(*this, TEXT("CleanEnvActors"), UHtsLevelTools::CleanEnvActors());
	TestEqual(TEXT("Villages removed"), First.Removed(TEXT("Villages")), 3.0);
	TestEqual(TEXT("VillageWalls removed"), First.Removed(TEXT("VillageWalls")), 1.0);
	TestEqual(TEXT("Forest removed"), First.Removed(TEXT("Forest")), 2.0);
	TestEqual(TEXT("Rocks removed"), First.Removed(TEXT("Rocks")), 4.0);
	TestEqual(TEXT("Roads_Furniture removed"), First.Removed(TEXT("Roads_Furniture")), 2.0);
	TestEqual(TEXT("Roads_Generated removed"), First.Removed(TEXT("Roads_Generated")), 1.0);
	TestEqual(TEXT("actors after = before - 13"), ActorSubsystem()->GetAllLevelActors().Num(), Before - 13);
	TestEqual(TEXT("the answer's actors_after agrees"), First.Num(TEXT("actors_after")), static_cast<double>(Before - 13));
	TestEqual(TEXT("signs stay"), CountIn(TEXT("Roads/Signs")), 2);
	TestEqual(TEXT("'Keep' stays"), CountIn(TEXT("Keep")), 2);

	const FSnapshot AfterFirst = Snapshot();
	const FResult Second = Succeeded(*this, TEXT("CleanEnvActors twice in a row"), UHtsLevelTools::CleanEnvActors());
	TestTrue(TEXT("the second run removes nothing"), Same(AfterFirst, Snapshot()));
	TestEqual(TEXT("the second run says 0 removed"), Second.Removed(TEXT("Villages")) + Second.Removed(TEXT("Forest")) + Second.Removed(TEXT("Rocks")), 0.0);

	// the folders you name: empty and blank names must never match every actor (an empty prefix matches everything)
	const FSnapshot Intact = Snapshot();
	for (const TCHAR* Bad : { TEXT(""), TEXT(" "), TEXT(" , ,"), TEXT(",,") }) Refused(*this, FString::Printf(TEXT("CleanFolders('%s')"), Bad), UHtsLevelTools::CleanFolders(Bad), Intact);
	const FResult Named = Succeeded(*this, TEXT("CleanFolders('Roads/Signs, ')"), UHtsLevelTools::CleanFolders(TEXT("Roads/Signs, ")));
	TestEqual(TEXT("only the named folder went"), Named.Removed(TEXT("Roads/Signs")), 2.0);
	TestEqual(TEXT("'Keep' still there"), CountIn(TEXT("Keep")), 2);
	TestEqual(TEXT("the actors without a folder are still there"), Snapshot().FindRef(TEXT("")), Intact.FindRef(TEXT("")));
	Succeeded(*this, TEXT("CleanFolders of a folder that does not exist"), UHtsLevelTools::CleanFolders(TEXT("Nothing/Here")));
	const FResult NoneFolder = Succeeded(*this, TEXT("CleanFolders('None'): actors without a folder are no folder named None"), UHtsLevelTools::CleanFolders(TEXT("None")));
	TestEqual(TEXT("nothing removed for 'None'"), NoneFolder.Removed(TEXT("None")), 0.0);
	Succeeded(*this, TEXT("CleanFolders('No')"), UHtsLevelTools::CleanFolders(TEXT("No")));
	TestEqual(TEXT("the actors without a folder survive 'None' and 'No'"), Snapshot().FindRef(TEXT("")), Intact.FindRef(TEXT("")));
	TestEqual(TEXT("'Keep' still there after a folder that does not exist"), CountIn(TEXT("Keep")), 2);

	// a lot of actors: removed in chunks, all of them
	Mark(W, TEXT("Forest/b_09_09"), 2500);
	const double T0 = FPlatformTime::Seconds();
	const FResult Huge = Succeeded(*this, TEXT("CleanFolders with 2500 actors"), UHtsLevelTools::CleanFolders(TEXT("Forest")));
	AddInfo(FString::Printf(TEXT("2500 actors removed in %.1f s"), FPlatformTime::Seconds() - T0));
	TestEqual(TEXT("all 2500 removed"), Huge.Removed(TEXT("Forest")), 2500.0);
	TestEqual(TEXT("none left"), CountIn(TEXT("Forest")), 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- ShowRegion

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsShowRegionTest, "Hts.LevelTools.ShowRegion", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsShowRegionTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	MarkDestructiveFolders(F.World);
	const FSnapshot Before = Snapshot();
	const float Nan = std::numeric_limits<float>::quiet_NaN(), Inf = std::numeric_limits<float>::infinity();
	Refused(*this, TEXT("ShowRegion R = 0 (would unload everything)"), UHtsLevelTools::ShowRegion(900.f, 3600.f, 0.f), Before);
	Refused(*this, TEXT("ShowRegion R < 0"), UHtsLevelTools::ShowRegion(900.f, 3600.f, -5.f), Before);
	Refused(*this, TEXT("ShowRegion R = NaN"), UHtsLevelTools::ShowRegion(900.f, 3600.f, Nan), Before);
	Refused(*this, TEXT("ShowRegion R = infinity"), UHtsLevelTools::ShowRegion(900.f, 3600.f, Inf), Before);
	Refused(*this, TEXT("ShowRegion Cx = NaN"), UHtsLevelTools::ShowRegion(Nan, 3600.f, 1500.f), Before);
	Refused(*this, TEXT("ShowRegion Cy = infinity"), UHtsLevelTools::ShowRegion(900.f, -Inf, 1500.f), Before);
	const FResult Ok = Succeeded(*this, TEXT("ShowRegion on a map without World Partition"), UHtsLevelTools::ShowRegion(900.f, 3600.f, 1500.f));
	TestEqual(TEXT("no descriptors in a blank map"), Ok.Num(TEXT("descriptors")), 0.0);
	TestTrue(TEXT("a valid call changes no actor"), Same(Before, Snapshot()));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- ReplaceLandscape

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsLandscapeTest, "Hts.LevelTools.ReplaceLandscape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsLandscapeTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	UWorld* W = F.World;
	ALandscape* Old = W->SpawnActor<ALandscape>();
	if (!TestNotNull(TEXT("the test landscape actor"), Old)) return true;
	// the Water plugin's brush manager of the old landscape, and one whose landscape went with an earlier replacement (the real map had 14 of them, 2026-10-28)
	ALandscapeBlueprintBrushBase* OldBrush = SpawnBrushManager(*this, W, Old);
	ALandscapeBlueprintBrushBase* LostBrush = SpawnBrushManager(*this, W, nullptr);
	if (!OldBrush || !LostBrush) return true;
	MarkDestructiveFolders(W);
	const FSnapshot Before = Snapshot();
	const FString Dir = F.TempDir(TEXT("landscape"));
	const auto Meta = [&](const TCHAR* Name, const FString& Json) { return F.Put(Dir / Name, Json); };
	const FString GoodMeta = Meta(TEXT("good.json"), TEXT(R"({"size": 255, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})"));
	const FString Good16 = F.PutBytes(Dir / TEXT("good.r16"), 255 * 255 * 2);
	const auto Run = [&](const FString& What, const FString& R16, const FString& MetaFile, const TCHAR* Contains = nullptr)
	{
		Refused(*this, What, UHtsLevelTools::ReplaceLandscape(R16, MetaFile), Before, Contains);
		TestTrue(*FString::Printf(TEXT("%s: the old landscape is still there"), *What), IsValid(Old) && CountOf<ALandscape>(W) == 1);
		TestTrue(*FString::Printf(TEXT("%s: both brush managers are still there"), *What), IsValid(OldBrush) && IsValid(LostBrush));
	};

	Run(TEXT("no height map file"), Dir / TEXT("nothing.r16"), GoodMeta, TEXT("not found"));
	Run(TEXT("no meta file"), Good16, Dir / TEXT("nothing.json"));
	Run(TEXT("meta is not JSON"), Good16, Meta(TEXT("m1.json"), TEXT("{{{")));
	Run(TEXT("meta is an array"), Good16, Meta(TEXT("m2.json"), TEXT("[1, 2]")));
	Run(TEXT("meta lacks size"), Good16, Meta(TEXT("m3.json"), TEXT(R"({"quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("size"));
	Run(TEXT("meta lacks quad_m"), Good16, Meta(TEXT("m4.json"), TEXT(R"({"size": 255, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("quad_m"));
	Run(TEXT("meta lacks zscale"), Good16, Meta(TEXT("m5.json"), TEXT(R"({"size": 255, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0})")), TEXT("zscale"));
	Run(TEXT("meta lacks corner_m"), Good16, Meta(TEXT("m6.json"), TEXT(R"({"size": 255, "quad_m": 2.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("corner_m"));
	Run(TEXT("meta lacks actor_z_m"), Good16, Meta(TEXT("m7.json"), TEXT(R"({"size": 255, "quad_m": 2.0, "corner_m": -8128.0, "zscale": 160.0})")), TEXT("actor_z_m"));
	Run(TEXT("size is text"), Good16, Meta(TEXT("m8.json"), TEXT(R"({"size": "255", "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("size"));
	Run(TEXT("size 1000 is not components x 254 + 1"), F.PutBytes(Dir / TEXT("s1000.r16"), 1000 * 1000 * 2), Meta(TEXT("m9.json"), TEXT(R"({"size": 1000, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("size"));
	Run(TEXT("size 0"), Good16, Meta(TEXT("m10.json"), TEXT(R"({"size": 0, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("size"));
	Run(TEXT("size negative"), Good16, Meta(TEXT("m11.json"), TEXT(R"({"size": -255, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("size"));
	Run(TEXT("quad_m 0"), Good16, Meta(TEXT("m12.json"), TEXT(R"({"size": 255, "quad_m": 0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("quad_m"));
	Run(TEXT("zscale negative"), Good16, Meta(TEXT("m13.json"), TEXT(R"({"size": 255, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": -1})")), TEXT("zscale"));
	Run(TEXT("height map has the wrong length"), F.PutBytes(Dir / TEXT("short.r16"), 10), GoodMeta, TEXT("bytes"));
	Run(TEXT("huge size, tiny file (size x size x 2 does not fit 32 bits)"), F.PutBytes(Dir / TEXT("tiny.r16"), 10), Meta(TEXT("huge.json"), TEXT(R"({"size": 2159001, "quad_m": 2.0, "corner_m": -8128.0, "actor_z_m": 400.0, "zscale": 160.0})")), TEXT("bytes"));
	GMapBuildLibrary = NoLibrary;
	Run(TEXT("the library is missing"), Good16, GoodMeta, TEXT("not found"));
	GMapBuildLibrary = FakeLibrary;

	const bool bDialogSetting = GetDefault<ULandscapeSettings>()->bShowDialogForAutomaticLayerCreation;
	const FResult First = Succeeded(*this, TEXT("a valid replacement"), UHtsLevelTools::ReplaceLandscape(Good16, GoodMeta));
	TestFalse(TEXT("the landscape layer dialog is off while the library runs (a modal dialog waits for a click for ever)"), UHtsLevelToolsFake::bLayerDialogOnLastCall);
	TestTrue(TEXT("... and the setting is back afterwards"), GetDefault<ULandscapeSettings>()->bShowDialogForAutomaticLayerCreation == bDialogSetting);
	TestEqual(TEXT("the old landscape was removed"), First.Num(TEXT("landscape_actors_removed")), 1.0);
	TestEqual(TEXT("one landscape in the map"), CountOf<ALandscape>(W), 1);
	TestEqual(TEXT("the library got the numbers of the meta file"), UHtsLevelToolsFake::Calls.Num() == 1 ? UHtsLevelToolsFake::Calls[0] : FString(TEXT("(calls: ") + FString::FromInt(UHtsLevelToolsFake::Calls.Num()) + TEXT(")")),
		FString::Printf(TEXT("CreateLandscapeFromRaw(good.r16, 255, 127, 2, 200 200 160, -812800 -812800 40000, 2)")));
	TestEqual(TEXT("the brush managers of the removed and of the long gone landscape are removed"), First.Num(TEXT("orphan_brushes_removed")), 2.0);
	TestTrue(TEXT("... both of them"), !IsValid(OldBrush) && !IsValid(LostBrush) && CountOf<ALandscapeBlueprintBrushBase>(W) == 0);
	ALandscape* New = nullptr;
	for (TActorIterator<ALandscape> It(W); It; ++It) New = *It;
	ALandscapeBlueprintBrushBase* NewBrush = SpawnBrushManager(*this, W, New);
	UHtsLevelToolsFake::Calls.Reset();
	const FResult Second = Succeeded(*this, TEXT("the same replacement twice in a row"), UHtsLevelTools::ReplaceLandscape(Good16, GoodMeta));
	TestEqual(TEXT("the second run removes the landscape of the first"), Second.Num(TEXT("landscape_actors_removed")), 1.0);
	TestEqual(TEXT("still exactly one landscape"), CountOf<ALandscape>(W), 1);
	TestEqual(TEXT("the second run removes the brush manager of the first run's landscape"), Second.Num(TEXT("orphan_brushes_removed")), 1.0);
	TestFalse(TEXT("... it is gone"), IsValid(NewBrush));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- ImportFurniture / ImportVillageWalls (the same importer)

namespace HtsLevelToolsTests
{
	int32 CountStaticMeshActors(const FString& Folder)
	{
		int32 N = 0;
		for (const AActor* Actor : ActorSubsystem()->GetAllLevelActors()) if (Actor->IsA<AStaticMeshActor>() && InFolder(Actor, Folder)) ++N;
		return N;
	}

	const FString CellManifest = TEXT(R"({"slots": ["PARAPET"], "cells": [{"id": "c_0_0", "cx": 0, "cy": 0, "file": "RoadCell_0_0.hrc", "origin_m": [0, 0]}, {"id": "c_0_1", "cx": 0, "cy": 1, "file": "RoadCell_0_1.hrc", "origin_m": [0, 500]}]})");

	void CellImporterCases(FAutomationTestBase& T, bool bWalls)
	{
		FFixture F(T);
		if (!F.bReady) return;
		UWorld* W = F.World;
		const FString Label = bWalls ? TEXT("ImportVillageWalls") : TEXT("ImportFurniture");
		const FString Assets = bWalls ? WallCells : FurnCells;
		const FString ActorFolder = bWalls ? TEXT("VillageWalls") : TEXT("Roads_Furniture");
		const auto Call = [&](const FString& Dir) { return bWalls ? UHtsLevelTools::ImportVillageWalls(Dir) : UHtsLevelTools::ImportFurniture(Dir); };
		MarkDestructiveFolders(W);
		F.Asset(UCurveFloat::StaticClass(), Assets / TEXT("SM_RoadCell_9_9"));         // a stale cell: not in the manifest
		F.Asset(UCurveFloat::StaticClass(), Assets / TEXT("SM_RoadCell_0_0"));         // a cell of the manifest
		F.Asset(UCurveFloat::StaticClass(), Assets / TEXT("M_Other"));                 // no cell: must never be deleted
		const FSnapshot Before = Snapshot();
		int32 Serial = 0;
		const auto AssetsStay = [&](const FString& What)
		{
			T.TestTrue(*FString::Printf(TEXT("%s %s: the stale cell asset is still there"), *Label, *What), UEditorAssetLibrary::DoesAssetExist(Assets / TEXT("SM_RoadCell_9_9")));
			T.TestTrue(*FString::Printf(TEXT("%s %s: the other assets are still there"), *Label, *What), UEditorAssetLibrary::DoesAssetExist(Assets / TEXT("M_Other")) && UEditorAssetLibrary::DoesAssetExist(Assets / TEXT("SM_RoadCell_0_0")));
		};
		const auto Case = [&](const FString& What, const TCHAR* Manifest, const TCHAR* Contains = nullptr)
		{
			const FString Dir = F.TempDir(*FString::Printf(TEXT("cells%d"), ++Serial));
			if (Manifest) F.Put(Dir / TEXT("manifest.json"), Manifest);
			Refused(T, Label + TEXT(": ") + What, Call(Dir), Before, Contains);
			AssetsStay(What);
		};

		Refused(T, Label + TEXT(": folder missing"), Call(TEXT("D:/hts_test_nowhere")), Before);
		AssetsStay(TEXT("folder missing"));
		Case(TEXT("the materials of the furniture are missing"), *CellManifest, TEXT("material"));
		F.FurnitureMaterials();
		Case(TEXT("no manifest in the folder"), nullptr);
		Case(TEXT("manifest is not JSON"), TEXT("{{{"));
		Case(TEXT("manifest is {}"), TEXT("{}"), TEXT("cells"));
		Case(TEXT("manifest has no cells (would delete every cell mesh as stale)"), TEXT(R"({"cells": []})"), TEXT("cells"));
		Case(TEXT("cells are not objects"), TEXT(R"({"cells": [1, 2]})"), TEXT("cell"));
		Case(TEXT("cell without id, file and origin"), TEXT(R"({"cells": [{"cx": 0, "cy": 0}]})"), TEXT("cell"));
		Case(TEXT("cx is text"), TEXT(R"({"cells": [{"id": "a", "cx": "0", "cy": 0, "file": "f.hrc", "origin_m": [0, 0]}]})"), TEXT("cx"));
		Case(TEXT("origin_m has one number (the importer would read past it)"), TEXT(R"({"cells": [{"id": "a", "cx": 0, "cy": 0, "file": "f.hrc", "origin_m": [0]}]})"), TEXT("origin"));
		GRoadImportLibrary = NoLibrary;
		Case(TEXT("the importer library is missing"), *CellManifest, TEXT("not found"));
		GRoadImportLibrary = FakeLibrary;

		{	// the library fails in the middle: the old cells must stay (stale cells are deleted only after the import worked)
			const FString Dir = F.TempDir(TEXT("cells_fail"));
			F.Put(Dir / TEXT("manifest.json"), CellManifest);
			UHtsLevelToolsFake::FailFiles.Add(TEXT("cells_fail"));
			const FResult R = Parse(Call(Dir));
			T.TestFalse(*FString::Printf(TEXT("%s: a failing importer is reported (%s)"), *Label, *R.Text.Left(300)), R.bOk);
			T.TestFalse(*FString::Printf(TEXT("%s: ... with a reason"), *Label), R.Error.IsEmpty());
			AssetsStay(TEXT("importer fails"));
			UHtsLevelToolsFake::Reset();
		}

		const FString Dir = F.TempDir(TEXT("cells_ok"));
		F.Put(Dir / TEXT("manifest.json"), CellManifest);
		const FResult First = Succeeded(T, Label, Call(Dir));
		T.TestEqual(*(Label + TEXT(": two cell meshes")), First.Num(TEXT("cell_meshes")), 2.0);
		T.TestEqual(*(Label + TEXT(": two cell actors")), First.Num(TEXT("cell_actors")), 2.0);
		T.TestEqual(*(Label + TEXT(": one stale cell asset removed")), First.Num(TEXT("stale_cell_assets_removed")), 1.0);
		T.TestFalse(*(Label + TEXT(": the stale cell asset is gone")), UEditorAssetLibrary::DoesAssetExist(Assets / TEXT("SM_RoadCell_9_9")));
		T.TestTrue(*(Label + TEXT(": the cell of the manifest and the other asset stay")), UEditorAssetLibrary::DoesAssetExist(Assets / TEXT("SM_RoadCell_0_0")) && UEditorAssetLibrary::DoesAssetExist(Assets / TEXT("M_Other")));
		T.TestEqual(*(Label + TEXT(": two actors in the folder")), CountStaticMeshActors(ActorFolder), 2);
		int32 InRayTracing = 0, ShadowWrong = 0;
		for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
			if (AStaticMeshActor* Cell = Cast<AStaticMeshActor>(Actor)) if (InFolder(Actor, ActorFolder))
			{
				InRayTracing += Cell->GetStaticMeshComponent()->bVisibleInRayTracing ? 1 : 0;
				ShadowWrong += Cell->GetStaticMeshComponent()->CastShadow == bWalls ? 0 : 1;
			}
		T.TestEqual(*(Label + TEXT(": no cell actor in ray tracing")), InRayTracing, 0);
		T.TestEqual(*(Label + TEXT(": cast shadow as wanted (walls yes, furniture no)")), ShadowWrong, 0);
		UHtsLevelToolsFake::Calls.Reset();
		const FResult Second = Succeeded(T, Label + TEXT(" twice in a row"), Call(Dir));
		T.TestEqual(*(Label + TEXT(": the second run removes no stale asset")), Second.Num(TEXT("stale_cell_assets_removed")), 0.0);
		T.TestEqual(*(Label + TEXT(": still two actors, no duplicates")), CountStaticMeshActors(ActorFolder), 2);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsFurnitureTest, "Hts.LevelTools.ImportFurniture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsFurnitureTest::RunTest(const FString& Parameters) { CellImporterCases(*this, false); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsWallsTest, "Hts.LevelTools.ImportVillageWalls", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsWallsTest::RunTest(const FString& Parameters) { CellImporterCases(*this, true); return true; }

// ---------------------------------------------------------------------------------------------------------------------------------- ImportSigns

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsSignsTest, "Hts.LevelTools.ImportSigns", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsSignsTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	MarkDestructiveFolders(F.World);
	F.Mesh(KitFolder, TEXT("SM_HtsTest_A")); F.Mesh(KitFolder, TEXT("SM_HtsTest_B"));
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("signs"));
	const FString File = F.RegionFile(R, TEXT("signs_instances.json"));

	Refused(*this, TEXT("no signs file"), UHtsLevelTools::ImportSigns(R), Before);
	const auto Bad = [&](const FString& What, const TCHAR* Json, const TCHAR* Contains = nullptr) { F.Put(File, Json); Refused(*this, What, UHtsLevelTools::ImportSigns(R), Before, Contains); };
	Bad(TEXT("empty object (would empty the folder and spawn nothing)"), TEXT("{}"));
	Bad(TEXT("not JSON"), TEXT("{{{"));
	Bad(TEXT("an array instead of an object"), TEXT("[1, 2]"));
	Bad(TEXT("a mesh with a number instead of rows"), TEXT(R"({"SM_HtsTest_A": 5})"));
	Bad(TEXT("rows that are numbers"), TEXT(R"({"SM_HtsTest_A": [1, 2]})"));
	Bad(TEXT("a row with three numbers"), TEXT(R"({"SM_HtsTest_A": [[1, 2, 3]]})"));
	Bad(TEXT("a row with text"), TEXT(R"({"SM_HtsTest_A": [[1, 2, "x", 4]]})"));
	Bad(TEXT("a mesh without rows"), TEXT(R"({"SM_HtsTest_A": []})"));
	Bad(TEXT("a mesh that is not imported"), TEXT(R"({"SM_HtsTest_A": [[1, 2, 3, 4]], "SM_NotThere": [[1, 2, 3, 4]]})"), TEXT("SM_NotThere"));
	for (const TCHAR* BadRegion : { TEXT("../x"), TEXT("a/b"), TEXT("a\\b"), TEXT("a b"), TEXT("..") }) Refused(*this, FString::Printf(TEXT("region '%s'"), BadRegion), UHtsLevelTools::ImportSigns(BadRegion), Before, TEXT("region"));

	F.Put(File, Instances);
	GMapBuildLibrary = NoLibrary;
	Refused(*this, TEXT("the library is missing"), UHtsLevelTools::ImportSigns(R), Before, TEXT("not found"));
	GMapBuildLibrary = FakeLibrary;

	const FResult First = Succeeded(*this, TEXT("a valid file"), UHtsLevelTools::ImportSigns(R));
	TestEqual(TEXT("three rows in the file"), First.Num(TEXT("instances_in_file")), 3.0);
	TestEqual(TEXT("three spawned"), First.Num(TEXT("instances_spawned")), 3.0);
	TestEqual(TEXT("the library got the production arguments"), UHtsLevelToolsFake::Calls.Num() == 1 ? UHtsLevelToolsFake::Calls[0] : FString(TEXT("(no single call)")),
		FString::Printf(TEXT("SpawnInstancedPerCell(signs_instances.json, %s, Roads/Signs, 1000, 500, 900)"), *KitFolder));
	TestEqual(TEXT("the old sign actor was replaced by the cell actor"), CountIn(TEXT("Roads/Signs")), 1);
	UHtsLevelToolsFake::Calls.Reset();
	const FSnapshot AfterFirst = Snapshot();
	const FResult Second = Succeeded(*this, TEXT("the same file twice in a row"), UHtsLevelTools::ImportSigns(R));
	TestTrue(TEXT("nothing doubled"), Same(AfterFirst, Snapshot()));
	TestEqual(TEXT("the same numbers"), Second.Num(TEXT("instances_spawned")), 3.0);

	UHtsLevelToolsFake::Calls.Reset();
	UHtsLevelToolsFake::ForcedSpawnReturn = 2;                                    // the library spawns fewer instances than the file has rows
	const FResult Fewer = Parse(UHtsLevelTools::ImportSigns(R));
	TestFalse(TEXT("2 of 3 instances spawned is a failure"), Fewer.bOk);
	TestTrue(TEXT("... that says so"), Fewer.Error.Contains(TEXT("2")) && Fewer.Error.Contains(TEXT("3")));
	UHtsLevelToolsFake::Reset();
	UHtsLevelToolsFake::FailFiles.Add(TEXT("signs_instances"));                    // the library fails on the file
	const FResult Failing = Parse(UHtsLevelTools::ImportSigns(R));
	TestFalse(TEXT("a failing library is a failure"), Failing.bOk);
	TestFalse(TEXT("... with a reason"), Failing.Error.IsEmpty());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- ImportGantries

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsGantriesTest, "Hts.LevelTools.ImportGantries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsGantriesTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	MarkDestructiveFolders(F.World);
	F.Mesh(GantryKitFolder, TEXT("SM_HTS_Gantry_TestA")); F.Mesh(GantryKitFolder, TEXT("SM_HTS_GLetter_TestD"));
	F.Mesh(KitFolder, TEXT("SM_HTS_SignKit_Plate_TestB")); F.Mesh(KitFolder, TEXT("SM_HTS_Letter_TestC"));
	F.Put(Root() / TEXT("Data/Furniture/GantryKit/SM_HTS_Gantry_TestA.fbx"), TEXT("x")); F.Put(Root() / TEXT("Data/Furniture/GantryKit/SM_HTS_GLetter_TestD.fbx"), TEXT("x"));
	F.Put(Root() / TEXT("Data/Furniture/SignKit/SM_HTS_SignKit_Plate_TestB.fbx"), TEXT("x")); F.Put(Root() / TEXT("Data/Furniture/SignKit/SM_HTS_Letter_TestC.fbx"), TEXT("x"));
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("gantries"));
	const FString File = F.RegionFile(R, TEXT("gantry_instances.json"));
	const auto Bad = [&](const FString& What, const TCHAR* Json, const TCHAR* Contains = nullptr) { F.Put(File, Json); Refused(*this, What, UHtsLevelTools::ImportGantries(R), Before, Contains); };

	Refused(*this, TEXT("no gantry file"), UHtsLevelTools::ImportGantries(R), Before);
	Bad(TEXT("empty object"), TEXT("{}"));
	Bad(TEXT("not JSON"), TEXT("{{{"));
	Bad(TEXT("a mesh with a number instead of rows"), TEXT(R"({"SM_HTS_Gantry_TestA": 7})"));
	Bad(TEXT("a row with two numbers"), TEXT(R"({"SM_HTS_Gantry_TestA": [[1, 2]]})"));
	Bad(TEXT("a mesh without FBX"), TEXT(R"({"SM_HTS_Gantry_TestA": [[1, 2, 3, 4]], "SM_Nope": [[1, 2, 3, 4]]})"), TEXT("SM_Nope"));
	F.Put(Root() / TEXT("Data/Furniture/SignKit/SM_HTS_Gantry_OnlyKit.fbx"), TEXT("x"));
	Bad(TEXT("a gantry mesh that exists only in the sign kit"), TEXT(R"({"SM_HTS_Gantry_OnlyKit": [[1, 2, 3, 4]]})"), TEXT("SM_HTS_Gantry_OnlyKit"));
	F.Put(Root() / TEXT("Data/Furniture/GantryKit/SM_HTS_GLetter_NotImported.fbx"), TEXT("x"));
	Bad(TEXT("a mesh with FBX that is not imported as asset"), TEXT(R"({"SM_HTS_GLetter_NotImported": [[1, 2, 3, 4]]})"), TEXT("SM_HTS_GLetter_NotImported"));

	F.Put(File, TEXT(R"({"SM_HTS_Gantry_TestA": [[1, 2, 3, 4]], "SM_HTS_SignKit_Plate_TestB": [[1, 2, 3, 4], [5, 6, 7, 8]], "SM_HTS_Letter_TestC": [[1, 2, 3, 4]], "SM_HTS_GLetter_TestD": [[1, 2, 3, 4]]})"));
	const FResult First = Succeeded(*this, TEXT("a valid file"), UHtsLevelTools::ImportGantries(R));
	TestEqual(TEXT("five rows in the file"), First.Num(TEXT("instances_in_file")), 5.0);
	TestEqual(TEXT("five spawned"), First.Num(TEXT("instances_spawned")), 5.0);
	TestEqual(TEXT("one call per group"), UHtsLevelToolsFake::Calls.Num(), 4);
	const FString Calls = FString::Join(UHtsLevelToolsFake::Calls, TEXT("\n"));
	TestTrue(TEXT("structure: gantry kit, 1500 to 2000"), Calls.Contains(FString::Printf(TEXT("%s, Roads/Gantries/Structure, 1000, 1500, 2000)"), *GantryKitFolder)));
	TestTrue(TEXT("plates: sign kit, 1500 to 2000"), Calls.Contains(FString::Printf(TEXT("%s, Roads/Gantries/Plates, 1000, 1500, 2000)"), *KitFolder)));
	TestTrue(TEXT("lettering of the sign kit: 600 to 900"), Calls.Contains(FString::Printf(TEXT("%s, Roads/Gantries/Lettering_Kit, 1000, 600, 900)"), *KitFolder)));
	TestTrue(TEXT("lettering of the gantry kit: 600 to 900"), Calls.Contains(FString::Printf(TEXT("%s, Roads/Gantries/Lettering_Gantry, 1000, 600, 900)"), *GantryKitFolder)));
	UHtsLevelToolsFake::Calls.Reset();
	const FSnapshot AfterFirst = Snapshot();
	Succeeded(*this, TEXT("the same file twice in a row"), UHtsLevelTools::ImportGantries(R));
	TestTrue(TEXT("nothing doubled"), Same(AfterFirst, Snapshot()));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- ImportInfra

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsInfraTest, "Hts.LevelTools.ImportInfra", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsInfraTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	MarkDestructiveFolders(F.World);
	const FString TollFolder = TEXT("/Game/HimalayanTruckSim/Roads/Toll"), StationFolder = TEXT("/Game/HimalayanTruckSim/Landmarks/Station");
	F.Mesh(TollFolder, TEXT("SM_HTS_Toll_TestBooth")); F.Mesh(StationFolder, TEXT("SM_HTS_Stn_TestPlatform")); F.Mesh(KitFolder, TEXT("SM_HTS_SignGlyphK_UC_TestT"));
	F.Put(Root() / TEXT("Data/Furniture/TollKit/SM_HTS_Toll_TestBooth.fbx"), TEXT("x")); F.Put(Root() / TEXT("Data/Furniture/StationKit/SM_HTS_Stn_TestPlatform.fbx"), TEXT("x"));
	F.Put(Root() / TEXT("Data/Furniture/SignKit/SM_HTS_SignGlyphK_UC_TestT.fbx"), TEXT("x"));
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("infra"));
	const FString File = F.RegionFile(R, TEXT("infra_instances.json"));
	const auto Bad = [&](const FString& What, const TCHAR* Json, const TCHAR* Contains = nullptr) { F.Put(File, Json); Refused(*this, What, UHtsLevelTools::ImportInfra(R), Before, Contains); };

	Refused(*this, TEXT("no infrastructure file"), UHtsLevelTools::ImportInfra(R), Before);
	Bad(TEXT("empty object"), TEXT("{}"));
	Bad(TEXT("not JSON"), TEXT("{{{"));
	Bad(TEXT("a mesh with a number instead of rows"), TEXT(R"({"SM_HTS_Toll_TestBooth": 7})"));
	Bad(TEXT("a row with two numbers"), TEXT(R"({"SM_HTS_Toll_TestBooth": [[1, 2]]})"));
	Bad(TEXT("a toll mesh without FBX"), TEXT(R"({"SM_HTS_Toll_TestBooth": [[1, 2, 3, 4]], "SM_HTS_Toll_Nope": [[1, 2, 3, 4]]})"), TEXT("SM_HTS_Toll_Nope"));
	Bad(TEXT("a station mesh without FBX"), TEXT(R"({"SM_HTS_Stn_Nope": [[1, 2, 3, 4]]})"), TEXT("SM_HTS_Stn_Nope"));
	Bad(TEXT("a glyph without FBX"), TEXT(R"({"SM_HTS_SignGlyphK_UC_Nope": [[1, 2, 3, 4]]})"), TEXT("SM_HTS_SignGlyphK_UC_Nope"));
	F.Put(Root() / TEXT("Data/Furniture/TollKit/SM_HTS_Toll_NotImported.fbx"), TEXT("x"));
	Bad(TEXT("a mesh with FBX that is not imported as asset"), TEXT(R"({"SM_HTS_Toll_NotImported": [[1, 2, 3, 4]]})"), TEXT("SM_HTS_Toll_NotImported"));

	F.Put(File, TEXT(R"({"SM_HTS_Toll_TestBooth": [[1, 2, 3, 4, 1, -1, 1]], "SM_HTS_Stn_TestPlatform": [[1, 2, 3, 4], [5, 6, 7, 8]], "SM_HTS_SignGlyphK_UC_TestT": [[1, 2, 3, 4, 0.3, 0.3, 0.3]]})"));
	const FResult First = Succeeded(*this, TEXT("a valid file (a mirrored row with a negative scale is fine)"), UHtsLevelTools::ImportInfra(R));
	TestEqual(TEXT("four rows in the file"), First.Num(TEXT("instances_in_file")), 4.0);
	TestEqual(TEXT("four spawned"), First.Num(TEXT("instances_spawned")), 4.0);
	TestEqual(TEXT("one call per group"), UHtsLevelToolsFake::Calls.Num(), 3);
	const FString Calls = FString::Join(UHtsLevelToolsFake::Calls, TEXT("\n"));
	TestTrue(TEXT("toll: the toll folder, 1200 to 1800"), Calls.Contains(FString::Printf(TEXT("%s, Infra/Toll, 1000, 1200, 1800)"), *TollFolder)));
	TestTrue(TEXT("station: the station folder, 1500 to 2200"), Calls.Contains(FString::Printf(TEXT("%s, Infra/Station, 1000, 1500, 2200)"), *StationFolder)));
	TestTrue(TEXT("lettering: the sign kit, 400 to 700"), Calls.Contains(FString::Printf(TEXT("%s, Infra/Lettering, 1000, 400, 700)"), *KitFolder)));
	UHtsLevelToolsFake::Calls.Reset();
	const FSnapshot AfterFirst = Snapshot();
	Succeeded(*this, TEXT("the same file twice in a row"), UHtsLevelTools::ImportInfra(R));
	TestTrue(TEXT("nothing doubled"), Same(AfterFirst, Snapshot()));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- BakeForest / BakeRocks

namespace HtsLevelToolsTests
{
	AActor* MarkPcgVolume(UWorld* World)
	{
		UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/PCG.PCGVolume"));
		AActor* Volume = Class ? World->SpawnActor<AActor>(Class) : nullptr;
		if (Volume) Volume->SetActorLabel(TEXT("PCG_Forest_test"));
		return Volume;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsForestTest, "Hts.LevelTools.BakeForest", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsForestTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	const FString Trees = TEXT("/Game/HimalayanTruckSim/Vegetation/Trees");
	F.Mesh(Trees, TEXT("SM_HtsTest_A")); F.Mesh(Trees, TEXT("SM_HtsTest_B"));
	MarkDestructiveFolders(F.World);
	AActor* Volume = MarkPcgVolume(F.World);
	if (!Volume) AddInfo(TEXT("the PCG plugin is not loaded here: the PCG volume part of this test is skipped"));
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("forest"));
	const auto Bake = [&] { return UHtsLevelTools::BakeForest(R, 500.f, 2200.f, 2800.f); };
	const auto VolumeStays = [&](const FString& What) { if (Volume) TestTrue(*FString::Printf(TEXT("%s: the PCG volume is still there"), *What), IsValid(Volume)); };

	Refused(*this, TEXT("no forest folder"), Bake(), Before); VolumeStays(TEXT("no forest folder"));
	const FString Dir = F.GeneratedDir(R, TEXT("forest"));
	Refused(*this, TEXT("empty forest folder"), Bake(), Before, TEXT("forest")); VolumeStays(TEXT("empty forest folder"));
	F.Put(Dir / TEXT("forest_x_y.json"), Instances);
	F.Put(Dir / TEXT("notes.txt"), TEXT("x"));
	Refused(*this, TEXT("files whose names carry no cell"), Bake(), Before, TEXT("forest")); VolumeStays(TEXT("files whose names carry no cell"));
	F.Put(Dir / TEXT("forest_0_0.json"), Instances); F.Put(Dir / TEXT("forest_0_1.json"), Instances); F.Put(Dir / TEXT("forest_1_0.json"), Instances);
	const auto Poison = [&](const FString& What, const TCHAR* Json, const TCHAR* Contains = nullptr)
	{
		F.Put(Dir / TEXT("forest_0_1.json"), Json);
		Refused(*this, What, Bake(), Before, Contains); VolumeStays(What);                  // one bad file among three: nothing may be touched (all or nothing)
		F.Put(Dir / TEXT("forest_0_1.json"), Instances);
	};
	Poison(TEXT("one file is not JSON"), TEXT("{{{"), TEXT("forest_0_1"));
	Poison(TEXT("one file has a row with two numbers"), TEXT(R"({"SM_HtsTest_A": [[1, 2]]})"), TEXT("forest_0_1"));
	Poison(TEXT("one file names a mesh that is not imported"), TEXT(R"({"SM_NotThere": [[1, 2, 3, 4]]})"), TEXT("SM_NotThere"));
	Refused(*this, TEXT("cull end before cull start"), UHtsLevelTools::BakeForest(R, 500.f, 2800.f, 2200.f), Before);
	Refused(*this, TEXT("negative cull distance"), UHtsLevelTools::BakeForest(R, 500.f, -1.f, 2200.f), Before);
	Refused(*this, TEXT("NaN cull distance"), UHtsLevelTools::BakeForest(R, 500.f, std::numeric_limits<float>::quiet_NaN(), 2200.f), Before);
	GMapBuildLibrary = NoLibrary;
	Refused(*this, TEXT("the library is missing"), Bake(), Before, TEXT("not found")); VolumeStays(TEXT("the library is missing"));
	GMapBuildLibrary = FakeLibrary;

	const FResult First = Succeeded(*this, TEXT("three valid cell files"), Bake());
	TestEqual(TEXT("three files"), First.Num(TEXT("files")), 3.0);
	TestEqual(TEXT("nine trees"), First.Num(TEXT("trees")), 9.0);
	TestEqual(TEXT("one library call per file"), UHtsLevelToolsFake::Calls.Num(), 3);
	const FString Calls = FString::Join(UHtsLevelToolsFake::Calls, TEXT("\n"));
	for (const TCHAR* Cell : { TEXT("forest_0_0.json"), TEXT("forest_0_1.json"), TEXT("forest_1_0.json") })
	{
		const FString Folder = FString::Printf(TEXT("Forest/b_%02d_%02d"), FCString::Atoi(*FString(Cell).Mid(7, 1)), FCString::Atoi(*FString(Cell).Mid(9, 1)));
		TestTrue(*FString::Printf(TEXT("%s goes to %s with the cell size and culls of the old script"), Cell, *Folder), Calls.Contains(FString::Printf(TEXT("SpawnInstancedPerCell(%s, %s, %s, 500, 2200, 2800)"), Cell, *Trees, *Folder)));
	}
	if (Volume) TestFalse(TEXT("the PCG volume is gone after a successful bake"), IsValid(Volume));
	TestEqual(TEXT("one cell actor per file in Forest (the old marker was replaced)"), CountIn(TEXT("Forest")), 3);
	UHtsLevelToolsFake::Calls.Reset();
	const FSnapshot AfterFirst = Snapshot();
	const FResult Second = Succeeded(*this, TEXT("the same bake twice in a row"), Bake());
	TestTrue(TEXT("nothing doubled"), Same(AfterFirst, Snapshot()));
	TestEqual(TEXT("the same tree count"), Second.Num(TEXT("trees")), 9.0);
	UHtsLevelToolsFake::Reset();

	UHtsLevelToolsFake::FailFiles.Add(TEXT("forest_0_1"));                          // the library fails on the middle file
	const FResult Broken = Parse(Bake());
	TestFalse(TEXT("a failing file is a failure of the step"), Broken.bOk);
	TestTrue(TEXT("... that names the file"), Broken.Error.Contains(TEXT("forest_0_1")));
	TestEqual(TEXT("one file failed"), Broken.Num(TEXT("files_failed")), 1.0);
	TestEqual(TEXT("the other two were done"), Broken.Num(TEXT("files")), 2.0);
	TestEqual(TEXT("all three files were tried (an interrupted run goes on, the rerun finishes it)"), UHtsLevelToolsFake::Calls.Num(), 3);
	UHtsLevelToolsFake::Reset();
	const FResult Healed = Succeeded(*this, TEXT("the rerun after the failure"), Bake());
	TestEqual(TEXT("three files again"), Healed.Num(TEXT("files")), 3.0);
	TestEqual(TEXT("no duplicates after the rerun"), CountIn(TEXT("Forest")), 3);

	// the real data has meshes without instances in a cell (rocks_big_5_7.json: "RK_Large_03": []): an empty cell is fine, it spawns nothing and replaces what was there
	F.Put(Dir / TEXT("forest_2_2.json"), TEXT(R"({"SM_HtsTest_A": [], "SM_HtsTest_B": []})"));
	const FResult WithEmpty = Succeeded(*this, TEXT("a cell file whose meshes have no instances"), Bake());
	TestEqual(TEXT("four files done"), WithEmpty.Num(TEXT("files")), 4.0);
	TestEqual(TEXT("still nine trees"), WithEmpty.Num(TEXT("trees")), 9.0);
	TestEqual(TEXT("the empty cell has no actor"), CountIn(TEXT("Forest")), 3);
	const FString EmptyRegion = F.Region(TEXT("forest_empty"));
	F.Put(F.GeneratedDir(EmptyRegion, TEXT("forest")) / TEXT("forest_0_0.json"), TEXT("{}"));
	UHtsLevelToolsFake::Calls.Reset();
	const FSnapshot Intact = Snapshot();
	Refused(*this, TEXT("a forest folder where every file is empty (would remove every tree)"), UHtsLevelTools::BakeForest(EmptyRegion, 500.f, 2200.f, 2800.f), Intact, TEXT("empty"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsRocksTest, "Hts.LevelTools.BakeRocks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsRocksTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	const FString Rocks = TEXT("/Game/HimalayanTruckSim/Vegetation/Rocks");
	F.Mesh(Rocks, TEXT("SM_HtsTest_A")); F.Mesh(Rocks, TEXT("SM_HtsTest_B"));
	MarkDestructiveFolders(F.World);
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("rocks"));
	const auto Bake = [&] { return UHtsLevelTools::BakeRocks(R, 500.f, 2200.f, 2800.f, 700.f, 1000.f); };

	Refused(*this, TEXT("no rocks folder"), Bake(), Before);
	const FString Dir = F.GeneratedDir(R, TEXT("rocks"));
	Refused(*this, TEXT("empty rocks folder"), Bake(), Before, TEXT("rocks"));
	F.Put(Dir / TEXT("rocks_big_0_0.json"), Instances); F.Put(Dir / TEXT("rocks_small_0_0.json"), Instances); F.Put(Dir / TEXT("rocks_small_0_1.json"), TEXT("{{{"));
	Refused(*this, TEXT("one corrupt file"), Bake(), Before, TEXT("rocks_small_0_1"));
	F.Put(Dir / TEXT("rocks_small_0_1.json"), Instances);
	Refused(*this, TEXT("small cull end before cull start"), UHtsLevelTools::BakeRocks(R, 500.f, 2200.f, 2800.f, 1000.f, 700.f), Before);
	GMapBuildLibrary = NoLibrary;
	Refused(*this, TEXT("the library is missing"), Bake(), Before, TEXT("not found"));
	GMapBuildLibrary = FakeLibrary;

	const FResult First = Succeeded(*this, TEXT("three valid cell files"), Bake());
	TestEqual(TEXT("three files"), First.Num(TEXT("files")), 3.0);
	TestEqual(TEXT("nine instances"), First.Num(TEXT("instances")), 9.0);
	const FString Calls = FString::Join(UHtsLevelToolsFake::Calls, TEXT("\n"));
	TestTrue(TEXT("big rocks: Rocks/big/b_00_00, culled 2200 to 2800"), Calls.Contains(FString::Printf(TEXT("SpawnInstancedPerCell(rocks_big_0_0.json, %s, Rocks/big/b_00_00, 500, 2200, 2800)"), *Rocks)));
	TestTrue(TEXT("small rocks: Rocks/small/b_00_01, culled 700 to 1000"), Calls.Contains(FString::Printf(TEXT("SpawnInstancedPerCell(rocks_small_0_1.json, %s, Rocks/small/b_00_01, 500, 700, 1000)"), *Rocks)));
	UHtsLevelToolsFake::Calls.Reset();
	const FSnapshot AfterFirst = Snapshot();
	Succeeded(*this, TEXT("the same bake twice in a row"), Bake());
	TestTrue(TEXT("nothing doubled"), Same(AfterFirst, Snapshot()));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- BuildWaterBodies

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsWaterTest, "Hts.LevelTools.BuildWaterBodies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsWaterTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	// a landscape with its brush manager, and a brush manager whose landscape went with an earlier ReplaceLandscape: the water step removes that one only
	ALandscape* Ground = F.World->SpawnActor<ALandscape>();
	ALandscapeBlueprintBrushBase* KeepBrush = SpawnBrushManager(*this, F.World, Ground);
	ALandscapeBlueprintBrushBase* LostBrush = SpawnBrushManager(*this, F.World, nullptr);
	if (!Ground || !KeepBrush || !LostBrush) return true;
	MarkDestructiveFolders(F.World);
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("water"));
	const FString Rivers = F.GeneratedDir(R) / TEXT("kumaon_rivers.json"), Lakes = F.GeneratedDir(R) / TEXT("kumaon_lakes.json");
	const auto Water = [&] { return UHtsLevelTools::BuildWaterBodies(R); };
	const TCHAR* TwoRivers = TEXT(R"({"rivers": [{"name": "A", "width": 10, "pts": [[0, 0, 1, 10], [10, 10, 1, 10]]}, {"name": "B", "width": 10, "pts": [[0, 5, 1, 10], [10, 15, 1, 10]]}]})");
	const TCHAR* NoLakes = TEXT(R"({"lakes": []})");

	Refused(*this, TEXT("no rivers file"), Water(), Before);
	F.Put(Rivers, TwoRivers);
	Refused(*this, TEXT("no lakes file"), Water(), Before);
	F.Put(Lakes, TEXT("{{{"));
	Refused(*this, TEXT("lakes are not JSON"), Water(), Before);
	F.Put(Lakes, TEXT(R"({"ponds": []})"));
	Refused(*this, TEXT("lakes file has no 'lakes'"), Water(), Before, TEXT("lakes"));
	F.Put(Lakes, NoLakes);
	F.Put(Rivers, TEXT("{{{"));
	Refused(*this, TEXT("rivers are not JSON"), Water(), Before);
	F.Put(Rivers, TEXT(R"({"streams": []})"));
	Refused(*this, TEXT("rivers file has no 'rivers'"), Water(), Before, TEXT("rivers"));
	F.Put(Rivers, TEXT(R"({"rivers": []})"));
	Refused(*this, TEXT("rivers file has no river (would remove every river of the map)"), Water(), Before, TEXT("rivers"));
	F.Put(Rivers, TwoRivers);
	GMapBuildLibrary = NoLibrary;
	Refused(*this, TEXT("the library is missing"), Water(), Before, TEXT("not found"));
	GMapBuildLibrary = FakeLibrary;
	// 24 Dec 2026: the plugin's own river material is turquoise; without ours nothing is touched
	Refused(*this, TEXT("our river material is missing"), Water(), Before, TEXT("MI_HTS_River"));
	F.Asset(UMaterial::StaticClass(), TEXT("/Game/HimalayanTruckSim/Materials/Water/MI_HTS_River"));
	F.Asset(UMaterial::StaticClass(), TEXT("/Game/HimalayanTruckSim/Materials/Water/MI_HTS_River_LOD"));

	const bool bDialogSetting = GetDefault<ULandscapeSettings>()->bShowDialogForAutomaticLayerCreation;
	const FResult First = Succeeded(*this, TEXT("two rivers, no lakes"), Water());
	TestFalse(TEXT("the landscape layer dialog is off while the river and lake calls run (the real water step stood at \"Insert New Landscape Edit Layer\" for ever)"), UHtsLevelToolsFake::bLayerDialogOnLastCall);
	TestTrue(TEXT("... and the setting is back afterwards"), GetDefault<ULandscapeSettings>()->bShowDialogForAutomaticLayerCreation == bDialogSetting);
	TestEqual(TEXT("two rivers spawned"), First.Num(TEXT("rivers_spawned")), 2.0);
	TestEqual(TEXT("no lake"), First.Num(TEXT("lakes_spawned")), 0.0);
	TestEqual(TEXT("one water zone"), CountOf<AWaterZone>(F.World), 1);
	// 23 Dec 2026: rivers without water, then in patches
	const auto CheckVisible = [&](const TCHAR* When)
	{
		for (TActorIterator<AWaterZone> It(F.World); It; ++It)
		{
			const FBoolProperty* Ground = FindFProperty<FBoolProperty>(AWaterZone::StaticClass(), TEXT("bAutoIncludeLandscapesAsTerrain"));
			const FStructProperty* Texels = FindFProperty<FStructProperty>(AWaterZone::StaticClass(), TEXT("RenderTargetResolution"));
			if (!TestTrue(TEXT("the engine still has both zone settings"), Ground && Texels)) return;
			TestFalse(FString::Printf(TEXT("%s: the terrain is not drawn into the water info (coarse ground hides a river)"), When), Ground->GetPropertyValue_InContainer(*It));
			TestEqual(FString::Printf(TEXT("%s: 1 m per texel over the 2 km window"), When), Texels->ContainerPtrToValuePtr<FIntPoint>(*It)->X, 2048);
			const FStructProperty* Window = FindFProperty<FStructProperty>(AWaterZone::StaticClass(), TEXT("LocalTessellationExtent"));
			// 24 Dec 2026: with 4 km the rivers hung in the air past the ground that is loaded around the truck
			TestEqual(FString::Printf(TEXT("%s: the water reaches 1 km from the window's centre"), When), Window ? Window->ContainerPtrToValuePtr<FVector>(*It)->X : 0.0, 200000.0);
		}
		int32 Bodies = 0;
		for (TActorIterator<AWaterBody> It(F.World); It; ++It, ++Bodies)
		{
			const FObjectPropertyBase* Info = FindFProperty<FObjectPropertyBase>(AWaterBody::StaticClass(), TEXT("WaterInfoMeshComponent"));   // its class is private to the Water plugin
			const UStaticMeshComponent* Mesh = Info ? Cast<UStaticMeshComponent>(Info->GetObjectPropertyValue_InContainer(*It)) : nullptr;
			// the engine builds no river mesh under -nullrhi: the real water step must run with a renderer; the saved map is checked by mesh_check.py
			if (FApp::CanEverRender()) TestTrue(FString::Printf(TEXT("%s: the river has the mesh the zone draws"), When), Mesh && Mesh->GetStaticMesh());
			else AddInfo(TEXT("NOT CHECKED here: river meshes need a renderer"));
			const UWaterBodyComponent* Body = It->GetWaterBodyComponent();
			TestEqual(FString::Printf(TEXT("%s: the river wears our material"), When), GetNameSafe(Body ? Body->GetWaterMaterial() : nullptr), FString(TEXT("MI_HTS_River")));
			TestEqual(FString::Printf(TEXT("%s: ... and far away too"), When), GetNameSafe(Body ? Body->GetWaterStaticMeshMaterial() : nullptr), FString(TEXT("MI_HTS_River_LOD")));
			// 24 Dec 2026: without this material the zone's flow map stays 0, which reads as 1024 cm/s on both axes: every river ran north-west at 14 m/s, whatever its course
			const FObjectPropertyBase* Flow = FindFProperty<FObjectPropertyBase>(UWaterBodyComponent::StaticClass(), TEXT("WaterInfoMaterial"));
			TestEqual(FString::Printf(TEXT("%s: the river writes its flow into the zone's map"), When), GetNameSafe(Flow && Body ? Flow->GetObjectPropertyValue_InContainer(Body) : nullptr), FString(TEXT("DrawWaterInfo")));
			TestFalse(FString::Printf(TEXT("%s: no far mesh (the far hills are lower than the real bed: it hung in the air as a pale strip)"), When), Body && Body->GetWaterBodyStaticMeshSettings().bEnableWaterBodyStaticMesh);
		}
		TestEqual(FString::Printf(TEXT("%s: two bodies"), When), Bodies, 2);
	};
	CheckVisible(TEXT("first run"));
	// 24 Dec 2026: the zone of a map that had one kept its old window on disk: the new value was only in memory, nothing marked the actor as changed
	for (TActorIterator<AWaterZone> It(F.World); It; ++It)
	{
		It->GetPackage()->SetDirtyFlag(false);
		const FIntPoint Texels(256, 256); SetPropertyByName(*It, TEXT("RenderTargetResolution"), &Texels);
		TestTrue(TEXT("a changed zone is saved with the map"), It->GetPackage()->IsDirty());
	}
	// a zone somebody set back by hand is put right by the next run
	for (TActorIterator<AWaterZone> It(F.World); It; ++It) { const bool bOn = true; const FIntPoint Low(512, 512); SetPropertyByName(*It, TEXT("bAutoIncludeLandscapesAsTerrain"), &bOn); SetPropertyByName(*It, TEXT("RenderTargetResolution"), &Low); }
	TestEqual(TEXT("the brush manager without a landscape is removed"), First.Num(TEXT("orphan_brushes_removed")), 1.0);
	TestTrue(TEXT("... that one only: the landscape's own stays"), !IsValid(LostBrush) && IsValid(KeepBrush));
	const FSnapshot AfterFirst = Snapshot();
	UHtsLevelToolsFake::Calls.Reset();
	const FResult Second = Succeeded(*this, TEXT("the same run twice in a row"), Water());
	TestEqual(TEXT("still one water zone"), CountOf<AWaterZone>(F.World), 1);
	CheckVisible(TEXT("second run"));
	TestEqual(TEXT("the second run finds no orphan"), Second.Num(TEXT("orphan_brushes_removed")), 0.0);
	TestTrue(TEXT("nothing doubled"), Same(AfterFirst, Snapshot()));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- ImportVillages / ImportCells (the real importers of this module, bad input only)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsVillagesTest, "Hts.LevelTools.ImportVillages", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsVillagesTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	F.Asset(UMaterial::StaticClass(), TEXT("/Game/HimalayanTruckSim/Indian/Village/M_HTS_Village"));
	MarkDestructiveFolders(F.World);
	Mark(F.World, TEXT("Villages/Fill"), 2);
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("villages"));
	const FString File = F.RegionFile(R, TEXT("villages_instances.json"));
	Refused(*this, TEXT("no villages file"), UHtsLevelTools::ImportVillages(R, 500.f), Before);
	const auto Bad = [&](const FString& What, const TCHAR* Json) { F.Put(File, Json); Refused(*this, What, UHtsLevelTools::ImportVillages(R, 500.f), Before); };
	Bad(TEXT("empty object"), TEXT("{}"));
	Bad(TEXT("not JSON"), TEXT("{{{"));
	Bad(TEXT("an array"), TEXT("[1]"));
	Bad(TEXT("rows that are numbers"), TEXT(R"({"house": [1, 2]})"));
	Bad(TEXT("a row with three numbers"), TEXT(R"({"house": [[1, 2, 3]]})"));
	F.Put(File, Instances);
	Refused(*this, TEXT("cell size NaN"), UHtsLevelTools::ImportVillages(R, std::numeric_limits<float>::quiet_NaN()), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsCellsTest, "Hts.LevelTools.ImportCells", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsCellsTest::RunTest(const FString& Parameters)
{
	FFixture F(*this, false);
	if (!F.bReady) return true;
	MarkDestructiveFolders(F.World);
	const FSnapshot Before = Snapshot();
	Refused(*this, TEXT("folder missing"), UHtsLevelTools::ImportCells(TEXT("D:/hts_test_nowhere")), Before);
	Refused(*this, TEXT("empty folder"), UHtsLevelTools::ImportCells(F.TempDir(TEXT("c1"))), Before);
	const FString Corrupt = F.TempDir(TEXT("c2")); F.Put(Corrupt / TEXT("manifest.json"), TEXT("{{{"));
	Refused(*this, TEXT("manifest is not JSON"), UHtsLevelTools::ImportCells(Corrupt), Before);
	const FString NoCells = F.TempDir(TEXT("c3")); F.Put(NoCells / TEXT("manifest.json"), TEXT(R"({"cells": []})"));
	Refused(*this, TEXT("manifest without cells (nothing imported is not a success)"), UHtsLevelTools::ImportCells(NoCells), Before);
	const FString Missing = F.TempDir(TEXT("c4")); F.Put(Missing / TEXT("manifest.json"), CellManifest);
	Refused(*this, TEXT("manifest names cell files that are not there"), UHtsLevelTools::ImportCells(Missing), Before);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- the parameter blocks of the calls by name

namespace HtsLevelToolsTests
{
	struct FParamSpec { const TCHAR* Name; const TCHAR* Type; int32 Offset; };

	/** The tools call libraries by name with a struct that mirrors the UFUNCTION: names, types and offsets must match, or the call reads and writes the wrong memory. */
	void CheckSignature(FAutomationTestBase& T, const TCHAR* ClassPath, const TCHAR* FunctionName, int32 StructSize, std::initializer_list<FParamSpec> Expected)
	{
		UClass* Class = FindObject<UClass>(nullptr, ClassPath);
		if (!Class) { T.AddInfo(FString::Printf(TEXT("%s is not loaded here: %s is not checked"), ClassPath, FunctionName)); return; }
		UFunction* Function = Class->FindFunctionByName(FunctionName);
		if (!T.TestNotNull(*FString::Printf(TEXT("%s::%s exists"), ClassPath, FunctionName), Function)) return;
		T.TestTrue(*FString::Printf(TEXT("%s::%s: the tool's parameter block (%d bytes) holds the function's (%d bytes)"), ClassPath, FunctionName, StructSize, Function->ParmsSize), Function->ParmsSize <= StructSize);
		int32 Index = 0;
		for (TFieldIterator<FProperty> It(Function); It && (It->PropertyFlags & CPF_Parm); ++It, ++Index)
		{
			if (Index >= static_cast<int32>(Expected.size())) continue;
			const FParamSpec& E = *(Expected.begin() + Index);
			T.TestEqual(*FString::Printf(TEXT("%s::%s parameter %d: name"), ClassPath, FunctionName, Index), It->GetName(), FString(E.Name));
			T.TestEqual(*FString::Printf(TEXT("%s::%s parameter %s: type"), ClassPath, FunctionName, E.Name), It->GetClass()->GetName(), FString(E.Type));
			T.TestEqual(*FString::Printf(TEXT("%s::%s parameter %s: offset"), ClassPath, FunctionName, E.Name), It->GetOffset_ForUFunction(), E.Offset);
		}
		T.TestEqual(*FString::Printf(TEXT("%s::%s: number of parameters"), ClassPath, FunctionName), Index, static_cast<int32>(Expected.size()));
	}

	void CheckAllSignatures(FAutomationTestBase& T, const TCHAR* MapLibrary, const TCHAR* RoadLibrary)
	{
		CheckSignature(T, MapLibrary, TEXT("SpawnInstancedPerCell"), sizeof(FSpawnInstancedParams), {
			{ TEXT("JsonFile"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnInstancedParams, JsonFile) }, { TEXT("MeshFolder"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnInstancedParams, MeshFolder) },
			{ TEXT("Folder"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnInstancedParams, Folder) }, { TEXT("CellSizeM"), TEXT("FloatProperty"), STRUCT_OFFSET(FSpawnInstancedParams, CellSizeM) },
			{ TEXT("CullStartM"), TEXT("FloatProperty"), STRUCT_OFFSET(FSpawnInstancedParams, CullStartM) }, { TEXT("CullEndM"), TEXT("FloatProperty"), STRUCT_OFFSET(FSpawnInstancedParams, CullEndM) },
			{ TEXT("ReturnValue"), TEXT("IntProperty"), STRUCT_OFFSET(FSpawnInstancedParams, Return) } });
		CheckSignature(T, MapLibrary, TEXT("CreateLandscapeFromRaw"), sizeof(FCreateLandscapeParams), {
			{ TEXT("RawFile"), TEXT("StrProperty"), STRUCT_OFFSET(FCreateLandscapeParams, RawFile) }, { TEXT("Size"), TEXT("IntProperty"), STRUCT_OFFSET(FCreateLandscapeParams, Size) },
			{ TEXT("QuadsPerSection"), TEXT("IntProperty"), STRUCT_OFFSET(FCreateLandscapeParams, QuadsPerSection) }, { TEXT("SectionsPerComponent"), TEXT("IntProperty"), STRUCT_OFFSET(FCreateLandscapeParams, SectionsPerComponent) },
			{ TEXT("Scale"), TEXT("StructProperty"), STRUCT_OFFSET(FCreateLandscapeParams, Scale) }, { TEXT("CornerLocation"), TEXT("StructProperty"), STRUCT_OFFSET(FCreateLandscapeParams, CornerLocation) },
			{ TEXT("GridSizeComponents"), TEXT("IntProperty"), STRUCT_OFFSET(FCreateLandscapeParams, GridSizeComponents) }, { TEXT("Material"), TEXT("ObjectProperty"), STRUCT_OFFSET(FCreateLandscapeParams, Material) },
			{ TEXT("ReturnValue"), TEXT("StrProperty"), STRUCT_OFFSET(FCreateLandscapeParams, Return) } });
		CheckSignature(T, MapLibrary, TEXT("SpawnRiversFromJson"), sizeof(FRiversParams), {
			{ TEXT("JsonFile"), TEXT("StrProperty"), STRUCT_OFFSET(FRiversParams, JsonFile) }, { TEXT("DepthM"), TEXT("FloatProperty"), STRUCT_OFFSET(FRiversParams, DepthM) },
			{ TEXT("VelocityMps"), TEXT("FloatProperty"), STRUCT_OFFSET(FRiversParams, VelocityMps) }, { TEXT("Folder"), TEXT("StrProperty"), STRUCT_OFFSET(FRiversParams, Folder) },
			{ TEXT("ReturnValue"), TEXT("IntProperty"), STRUCT_OFFSET(FRiversParams, Return) } });
		CheckSignature(T, MapLibrary, TEXT("SpawnLakesFromJson"), sizeof(FLakesParams), {
			{ TEXT("JsonFile"), TEXT("StrProperty"), STRUCT_OFFSET(FLakesParams, JsonFile) }, { TEXT("Folder"), TEXT("StrProperty"), STRUCT_OFFSET(FLakesParams, Folder) },
			{ TEXT("ReturnValue"), TEXT("IntProperty"), STRUCT_OFFSET(FLakesParams, Return) } });
		CheckSignature(T, RoadLibrary, TEXT("ImportRoadCells"), sizeof(FImportRoadCellsParams), {
			{ TEXT("CellFolder"), TEXT("StrProperty"), STRUCT_OFFSET(FImportRoadCellsParams, CellFolder) }, { TEXT("AssetFolder"), TEXT("StrProperty"), STRUCT_OFFSET(FImportRoadCellsParams, AssetFolder) },
			{ TEXT("SlotMaterials"), TEXT("MapProperty"), STRUCT_OFFSET(FImportRoadCellsParams, SlotMaterials) }, { TEXT("bFlipWinding"), TEXT("BoolProperty"), STRUCT_OFFSET(FImportRoadCellsParams, bFlipWinding) },
			{ TEXT("OnlyCell"), TEXT("StrProperty"), STRUCT_OFFSET(FImportRoadCellsParams, OnlyCell) }, { TEXT("ReturnValue"), TEXT("IntProperty"), STRUCT_OFFSET(FImportRoadCellsParams, Return) } });
		CheckSignature(T, RoadLibrary, TEXT("SpawnRoadCellActors"), sizeof(FSpawnRoadCellActorsParams), {
			{ TEXT("CellFolder"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnRoadCellActorsParams, CellFolder) }, { TEXT("AssetFolder"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnRoadCellActorsParams, AssetFolder) },
			{ TEXT("ActorFolder"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnRoadCellActorsParams, ActorFolder) }, { TEXT("OnlyCell"), TEXT("StrProperty"), STRUCT_OFFSET(FSpawnRoadCellActorsParams, OnlyCell) },
			{ TEXT("ReturnValue"), TEXT("IntProperty"), STRUCT_OFFSET(FSpawnRoadCellActorsParams, Return) } });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsSignatureTest, "Hts.LevelTools.Signatures", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsSignatureTest::RunTest(const FString& Parameters)
{
	CheckAllSignatures(*this, GMapBuildLibrary, GRoadImportLibrary);                  // the real libraries (where they are loaded: the main project's editor)
	CheckAllSignatures(*this, FakeLibrary, FakeLibrary);                              // the stand-in the other tests use must look the same
	CheckSignature(*this, WorldPartitionLibrary, TEXT("GetActorDescs"), sizeof(FGetActorDescsParams), {
		{ TEXT("OutActorDescs"), TEXT("ArrayProperty"), STRUCT_OFFSET(FGetActorDescsParams, Descs) }, { TEXT("ReturnValue"), TEXT("BoolProperty"), STRUCT_OFFSET(FGetActorDescsParams, bReturn) } });
	CheckSignature(*this, WorldPartitionLibrary, TEXT("LoadActors"), sizeof(FActorGuidsParams), { { TEXT("InActorsToLoad"), TEXT("ArrayProperty"), STRUCT_OFFSET(FActorGuidsParams, Guids) } });
	CheckSignature(*this, WorldPartitionLibrary, TEXT("UnloadActors"), sizeof(FActorGuidsParams), { { TEXT("InActorsToUnload"), TEXT("ArrayProperty"), STRUCT_OFFSET(FActorGuidsParams, Guids) } });
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- a file another program holds open, a package that cannot be saved

#if PLATFORM_WINDOWS
namespace HtsLevelToolsTests
{
	/** Holds a file open without sharing, like an editor or an antivirus scanner does. */
	struct FFileLock
	{
		HANDLE Handle = INVALID_HANDLE_VALUE;
		explicit FFileLock(const FString& File) { Handle = CreateFileW(*File, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); }
		~FFileLock() { Release(); }
		bool IsLocked() const { return Handle != INVALID_HANDLE_VALUE; }
		void Release() { if (Handle != INVALID_HANDLE_VALUE) { CloseHandle(Handle); Handle = INVALID_HANDLE_VALUE; } }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsLockedTest, "Hts.LevelTools.LockedFiles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsLockedTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	MarkDestructiveFolders(F.World);
	F.Mesh(KitFolder, TEXT("SM_HtsTest_A")); F.Mesh(KitFolder, TEXT("SM_HtsTest_B"));
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("locked"));
	AddExpectedError(TEXT("Error saving|Error moving file|failed to save"), EAutomationExpectedErrorFlags::Contains, -1, true);   // the engine reports the package it cannot write

	const FString File = F.Put(F.RegionFile(R, TEXT("signs_instances.json")), Instances);
	{
		FFileLock Lock(File);
		if (TestTrue(TEXT("the test could lock the signs file"), Lock.IsLocked())) Refused(*this, TEXT("signs file held open by another program"), UHtsLevelTools::ImportSigns(R), Before, TEXT("cannot read"));
	}
	Succeeded(*this, TEXT("the same call after the lock is gone"), UHtsLevelTools::ImportSigns(R));

	// a package that cannot be written: SaveAll must not claim success
	const FString PackageName = TEXT("/Game/HtsLevelToolsTest/LockedAsset");
	UObject* Asset = F.Asset(UCurveFloat::StaticClass(), PackageName);
	const FString PackageFile = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
	F.Files.Add(PackageFile);
	F.Dirs.Add(FPaths::GetPath(PackageFile));
	F.World->GetOutermost()->ClearDirtyFlag();                                    // only the asset below is dirty: a dirty untitled map would ask where to save
	Asset->GetOutermost()->ClearDirtyFlag();
	bSkipSave = false;
	Asset->MarkPackageDirty();
	const bool bFirstSave = UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	TestTrue(TEXT("the asset package can be saved when nothing holds it"), bFirstSave && FPaths::FileExists(PackageFile));
	if (FPaths::FileExists(PackageFile))
	{
		FFileLock Lock(PackageFile);
		if (TestTrue(TEXT("the test could lock the package file"), Lock.IsLocked()))
		{
			Asset->MarkPackageDirty();
			const FResult Locked = Parse(UHtsLevelTools::SaveAll());
			TestFalse(*FString::Printf(TEXT("SaveAll does not say ok when a package could not be saved (answer: %s)"), *Locked.Text.Left(300)), Locked.bOk);
			TestFalse(TEXT("... and says why"), Locked.Error.IsEmpty());
		}
	}
	Asset->GetOutermost()->ClearDirtyFlag();
	bSkipSave = true;
	return true;
}
#endif


// ---------------------------------------------------------------------------------------------------------------------------------- the helpers (unit tests)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsUnitTest, "Hts.LevelTools.Units", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsUnitTest::RunTest(const FString& Parameters)
{
	AddExpectedError(TEXT("level tools:"), EAutomationExpectedErrorFlags::Contains, -1);
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsLevelToolsTests/units");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	struct FCleanup { FString D; ~FCleanup() { IFileManager::Get().DeleteDirectory(*D, false, true); } } Cleanup{ Dir };
	const auto Put = [&](const TCHAR* Name, const FString& Text) { FFileHelper::SaveStringToFile(Text, *(Dir / Name)); return Dir / Name; };

	{	// CellOfFile: the cell of a bake file
		int32 I = -1, J = -1;
		TestTrue(TEXT("forest_3_4.json"), CellOfFile(TEXT("forest_3_4.json"), I, J)); TestEqual(TEXT("i"), I, 3); TestEqual(TEXT("j"), J, 4);
		TestTrue(TEXT("rocks_big_12_7.json"), CellOfFile(TEXT("rocks_big_12_7.json"), I, J)); TestEqual(TEXT("i of rocks"), I, 12); TestEqual(TEXT("j of rocks"), J, 7);
		TestTrue(TEXT("forest_backup_old_5_6.json"), CellOfFile(TEXT("forest_backup_old_5_6.json"), I, J)); TestEqual(TEXT("i of backup"), I, 5);
		for (const TCHAR* Bad : { TEXT("forest_a_b.json"), TEXT("forest_3.json"), TEXT("forest.json"), TEXT("forest_3_x.json"), TEXT("forest_3_4_x.json"), TEXT("forest_-3_4.json"), TEXT("forest_1.5_2.json"),
			TEXT("forest_1234567_1.json"), TEXT("forest_99999999999999_1.json"), TEXT("forest__.json"), TEXT("") })
			TestFalse(*FString::Printf(TEXT("'%s' carries no cell"), Bad), CellOfFile(Bad, I, J));
	}
	{	// ParseFolders
		const TArray<FString> A = ParseFolders(TEXT("Villages, "));
		TestEqual(TEXT("'Villages, ' is one folder"), A.Num(), 1);
		TestEqual(TEXT("blank names only"), ParseFolders(TEXT(" , ,")).Num(), 0);
		TestEqual(TEXT("empty"), ParseFolders(TEXT("")).Num(), 0);
		TestEqual(TEXT("duplicates once"), ParseFolders(TEXT("A,B,A")).Num(), 2);
		TestEqual(TEXT("names are trimmed"), ParseFolders(TEXT("  Forest/b_01  ")).Num() == 1 ? ParseFolders(TEXT("  Forest/b_01  "))[0] : FString(), FString(TEXT("Forest/b_01")));
	}
	{	// region names and the region file
		for (const TCHAR* Good : { TEXT("uttarakhand"), TEXT("_hts_test_x"), TEXT("a-b_1"), TEXT("A") }) TestTrue(*FString::Printf(TEXT("region '%s'"), Good), ValidRegionName(Good));
		for (const TCHAR* Bad : { TEXT(""), TEXT("a b"), TEXT("../x"), TEXT(".."), TEXT("a/b"), TEXT("a\\b"), TEXT("C:"), TEXT("a.b"), TEXT("ट्रक") }) TestFalse(*FString::Printf(TEXT("region '%s' is invalid"), Bad), ValidRegionName(Bad));
		TestFalse(TEXT("a name of 65 characters"), ValidRegionName(FString::ChrN(65, TEXT('a'))));
		TestTrue(TEXT("a name of 64 characters"), ValidRegionName(FString::ChrN(64, TEXT('a'))));
		FString Out, Error;
		TestFalse(TEXT("region file missing"), ResolveRegionFile(TEXT(""), Dir / TEXT("nothing.json"), Out, Error));
		TestFalse(TEXT("region file is not JSON"), ResolveRegionFile(TEXT(""), Put(TEXT("r1.json"), TEXT("{{{")), Out, Error));
		TestFalse(TEXT("region file without region"), ResolveRegionFile(TEXT(""), Put(TEXT("r2.json"), TEXT("{}")), Out, Error)); TestTrue(TEXT("... says so"), Error.Contains(TEXT("region")));
		TestFalse(TEXT("region is empty"), ResolveRegionFile(TEXT(""), Put(TEXT("r3.json"), TEXT(R"({"region": ""})")), Out, Error));
		TestFalse(TEXT("region is a number"), ResolveRegionFile(TEXT(""), Put(TEXT("r4.json"), TEXT(R"({"region": 5})")), Out, Error));
		TestFalse(TEXT("region with a path"), ResolveRegionFile(TEXT(""), Put(TEXT("r5.json"), TEXT(R"({"region": "../x"})")), Out, Error));
		TestTrue(TEXT("a good region file"), ResolveRegionFile(TEXT(""), Put(TEXT("r6.json"), TEXT(R"({"region": "uttarakhand"})")), Out, Error)); TestEqual(TEXT("the region"), Out, FString(TEXT("uttarakhand")));
		TestTrue(TEXT("an argument beats the file"), ResolveRegionFile(TEXT("nepal"), Dir / TEXT("nothing.json"), Out, Error)); TestEqual(TEXT("the argument"), Out, FString(TEXT("nepal")));
		TestFalse(TEXT("a bad argument"), ResolveRegionFile(TEXT("a/b"), Dir / TEXT("nothing.json"), Out, Error));
	}
	{	// NumberField: a JSON number, not text
		TSharedPtr<FJsonObject> Json;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TEXT(R"({"n": 5, "t": "5", "z": null, "b": true})")), Json);
		double V = 0;
		TestTrue(TEXT("a number"), NumberField(Json, TEXT("n"), V)); TestEqual(TEXT("its value"), V, 5.0);
		TestFalse(TEXT("text"), NumberField(Json, TEXT("t"), V));
		TestFalse(TEXT("null"), NumberField(Json, TEXT("z"), V));
		TestFalse(TEXT("bool"), NumberField(Json, TEXT("b"), V));
		TestFalse(TEXT("missing"), NumberField(Json, TEXT("nope"), V));
	}
	{	// ReadInstanceFile
		FInstanceFile F;
		FString Error;
		TestTrue(TEXT("rows of 4, 5 and 7 numbers"), ReadInstanceFile(Put(TEXT("i1.json"), TEXT(R"({"A": [[1, 2, 3, 4], [1, 2, 3, 4, 5], [1, 2, 3, 4, 5, 6, 7]], "B": [[0, 0, 0, 0]]})")), F, Error));
		TestEqual(TEXT("four rows"), F.Rows, 4); TestEqual(TEXT("two meshes"), F.Meshes.Num(), 2);
		FInstanceFile Empty;
		TestTrue(TEXT("an empty object is a valid file with no rows (the callers decide)"), ReadInstanceFile(Put(TEXT("i0.json"), TEXT("{}")), Empty, Error)); TestEqual(TEXT("no rows"), Empty.Rows, 0);
		FInstanceFile Partly;
		TestTrue(TEXT("a mesh without instances next to a mesh with some"), ReadInstanceFile(Put(TEXT("i0b.json"), TEXT(R"({"A": [[1, 2, 3, 4]], "B": []})")), Partly, Error)); TestEqual(TEXT("one row"), Partly.Rows, 1); TestEqual(TEXT("only the mesh with rows is listed"), Partly.Meshes.Num(), 1);
		FInstanceFile Real;
		TestTrue(TEXT("extra columns after the seventh may be anything (villages carry 14 numbers)"), ReadInstanceFile(Put(TEXT("i2.json"), TEXT(R"({"A": [[1, 2, 3, 4, 1, 1, 1, 0.5, 0.6, "x", null]]})")), Real, Error));
		for (const TCHAR* Bad : { TEXT("[]"), TEXT(R"({"A": null})"), TEXT(R"({"A": {}})"), TEXT(R"({"A": [null]})"), TEXT(R"({"A": [[1, 2, 3, null]]})"), TEXT(R"({"A": [[1, 2, 3, 4, 5, "x"]]})"), TEXT(R"({"A": [["1", 2, 3, 4]]})") })
		{
			FInstanceFile Out;
			TestFalse(*FString::Printf(TEXT("instance file %s is refused"), Bad), ReadInstanceFile(Put(TEXT("i3.json"), Bad), Out, Error));
		}
		{	// a huge file: 200,000 rows
			FString Big = TEXT(R"({"SM_Big": [)");
			for (int32 I = 0; I < 200000; ++I) Big += FString::Printf(TEXT("%s[%d.5, 2.25, 3.125, 4.5, 1.0, 1.0, 1.0]"), I ? TEXT(", ") : TEXT(""), I);
			Big += TEXT("]}");
			const FString File = Put(TEXT("big.json"), Big);
			const double T0 = FPlatformTime::Seconds();
			FInstanceFile Out;
			TestTrue(TEXT("200,000 rows are read"), ReadInstanceFile(File, Out, Error));
			TestEqual(TEXT("all rows counted"), Out.Rows, 200000);
			AddInfo(FString::Printf(TEXT("200,000 rows (%.1f MB) read and checked in %.2f s"), Big.Len() / 1048576.0, FPlatformTime::Seconds() - T0));
		}
	}
	{	// ReadCellManifest
		TSet<FString> Names;
		int32 Count = 0;
		FString Error;
		TestTrue(TEXT("a manifest with a repeated cell"), ReadCellManifest(Put(TEXT("m1.json"), TEXT(R"({"cells": [{"id": "a", "cx": 1, "cy": 2, "file": "a.hrc", "origin_m": [0, 0]}, {"id": "b", "cx": 1, "cy": 2, "file": "b.hrc", "origin_m": [1, 1.5]}]})")), Names, Count, Error));
		TestEqual(TEXT("two entries"), Count, 2); TestEqual(TEXT("one name"), Names.Num(), 1); TestTrue(TEXT("the name of the cell mesh"), Names.Contains(TEXT("SM_RoadCell_1_2")));
		TestFalse(TEXT("origin with text"), ReadCellManifest(Put(TEXT("m2.json"), TEXT(R"({"cells": [{"id": "a", "cx": 1, "cy": 2, "file": "a.hrc", "origin_m": ["0", 0]}]})")), Names, Count, Error));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- the real data files (read only)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsRealDataTest, "Hts.LevelTools.RealData", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsRealDataTest::RunTest(const FString& Parameters)
{
	const FString Reg = Root() / TEXT("Data/Regions/uttarakhand"), Gen = Root() / TEXT("Data/Generated/uttarakhand");
	if (!FPaths::DirectoryExists(Reg) || !FPaths::DirectoryExists(Gen)) { AddInfo(TEXT("skipped: no Data/Regions/uttarakhand and Data/Generated/uttarakhand here (this check runs in the main project)")); return true; }
	// the checks of the tools must not refuse the files the pipeline really makes
	int32 Files = 0, Rows = 0;
	const auto Check = [&](const FString& File)
	{
		FInstanceFile Parsed;
		FString Error;
		const bool bRead = ReadInstanceFile(File, Parsed, Error);
		if (!TestTrue(*FString::Printf(TEXT("%s is accepted (%s)"), *FPaths::GetCleanFilename(File), *Error), bRead)) return;
		++Files; Rows += Parsed.Rows;
	};
	for (const TCHAR* Name : { TEXT("villages_instances.json"), TEXT("signs_instances.json"), TEXT("gantry_instances.json") }) if (FPaths::FileExists(Reg / Name)) Check(Reg / Name);
	const TArray<FString> Forest = CellFiles(Gen / TEXT("forest"), TEXT("forest_*_*.json")), Big = CellFiles(Gen / TEXT("rocks"), TEXT("rocks_big_*_*.json")), Small = CellFiles(Gen / TEXT("rocks"), TEXT("rocks_small_*_*.json"));
	for (const FString& File : Forest) Check(Gen / TEXT("forest") / File);
	for (const FString& File : Big) Check(Gen / TEXT("rocks") / File);
	for (const FString& File : Small) Check(Gen / TEXT("rocks") / File);
	AddInfo(FString::Printf(TEXT("%d instance files accepted, %d rows (forest %d, big rocks %d, small rocks %d cell files)"), Files, Rows, Forest.Num(), Big.Num(), Small.Num()));
	TestTrue(TEXT("there are forest cell files"), Forest.Num() > 0);
	{	// the landmark placements (the 15 temples)
		TArray<FPlacement> Temples;
		FString Error;
		const bool bRead = ReadPlacements(Gen / TEXT("landmark_placements.json"), Temples, Error);
		TestTrue(*FString::Printf(TEXT("landmark_placements.json is accepted (%s)"), *Error), bRead);
		TestEqual(TEXT("15 temples"), Temples.Num(), 15);
	}
	{	// rivers and lakes
		TSharedPtr<FJsonObject> Json;
		FString Error;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (TestTrue(TEXT("rivers are read"), ReadJsonFile(Gen / TEXT("kumaon_rivers.json"), Json, Error))) TestTrue(TEXT("rivers has a non-empty list"), Json->TryGetArrayField(TEXT("rivers"), List) && !List->IsEmpty());
		if (TestTrue(TEXT("lakes are read"), ReadJsonFile(Gen / TEXT("kumaon_lakes.json"), Json, Error))) TestTrue(TEXT("lakes has a list"), Json->TryGetArrayField(TEXT("lakes"), List));
	}
	{	// the landscape meta passes every check except the length of a height map (a 10 byte file is made for it)
		const FString Tmp = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsLevelToolsTests/tiny.r16");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Tmp), true);
		TArray<uint8> Ten; Ten.SetNumZeroed(10);
		FFileHelper::SaveArrayToFile(Ten, *Tmp);
		FLandscapePlan Plan;
		FString Error;
		TestFalse(TEXT("a tiny height map is refused"), ReadLandscapePlan(Tmp, Gen / TEXT("kumaon_base.json"), Plan, Error));
		TestTrue(*FString::Printf(TEXT("... only for its length: the meta file is fine (error: %s)"), *Error), Error.Contains(TEXT("bytes")));
		IFileManager::Get().Delete(*Tmp);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- the real Kumaon map, read only (run in the editor window with the map open)

namespace HtsLevelToolsTests
{
	bool IsRealKumaonOpen()
	{
		if (!GEditor || !GMapOverride.IsEmpty()) return false;
		UWorld* World = GEditor->GetEditorWorldContext().World();
		return World && World->GetOutermost()->GetName() == KumaonMap;
	}

	/** The counts of the loaded actors: the answer of ActorCounts without its seconds. */
	FString CountsOfLoadedActors(const FResult& Counts)
	{
		const TSharedPtr<FJsonObject>* Folders = nullptr;
		return Counts.Json.IsValid() && Counts.Json->TryGetObjectField(TEXT("folders"), Folders) ? FString::Printf(TEXT("%d actors: %s"), static_cast<int32>(Counts.Num(TEXT("actors"))), *FReport::Write(Folders->ToSharedRef())) : FString(TEXT("(no counts)"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsLiveTest, "Hts.LevelTools.Live.Refusals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsLiveTest::RunTest(const FString& Parameters)
{
	if (!IsRealKumaonOpen()) { AddInfo(TEXT("skipped: the Kumaon map is not the open map (live test: run it in the editor window with the map open)")); return true; }
	AddExpectedError(TEXT("level tools:"), EAutomationExpectedErrorFlags::Contains, -1);
	const FResult Counts = Parse(UHtsLevelTools::ActorCounts(false));
	TestTrue(TEXT("ActorCounts answers ok"), Counts.bOk);
	double Sum = 0.0;
	const TSharedPtr<FJsonObject>* Folders = nullptr;
	if (Counts.Json.IsValid() && Counts.Json->TryGetObjectField(TEXT("folders"), Folders)) for (const TPair<FString, TSharedPtr<FJsonValue>>& F : (*Folders)->Values) Sum += F.Value->AsNumber();
	TestEqual(TEXT("the folders add up to the actors"), Sum, Counts.Num(TEXT("actors")));
	const FString Before = CountsOfLoadedActors(Counts);
	AddInfo(FString::Printf(TEXT("loaded before: %s"), *Before.Left(600)));

	const auto Refuse = [&](const TCHAR* What, const FString& Answer) { const FResult R = Parse(Answer); TestFalse(*FString::Printf(TEXT("%s is refused (answer: %s)"), What, *Answer.Left(240)), R.bOk); TestFalse(*FString::Printf(TEXT("%s: with a reason"), What), R.Error.IsEmpty()); };
	Refuse(TEXT("CleanFolders(' ,')"), UHtsLevelTools::CleanFolders(TEXT(" ,")));
	Refuse(TEXT("ShowRegion(900, 3600, 0)"), UHtsLevelTools::ShowRegion(900.f, 3600.f, 0.f));
	Refuse(TEXT("ShowRegion(NaN)"), UHtsLevelTools::ShowRegion(std::numeric_limits<float>::quiet_NaN(), 3600.f, 100.f));
	Refuse(TEXT("ReplaceLandscape(nothing)"), UHtsLevelTools::ReplaceLandscape(TEXT("D:/hts_test_nowhere.r16"), TEXT("D:/hts_test_nowhere.json")));
	Refuse(TEXT("ReplaceLandscape(tiny height map)"), UHtsLevelTools::ReplaceLandscape(Root() / TEXT("Data/Generated/uttarakhand/kumaon_base.json"), Root() / TEXT("Data/Generated/uttarakhand/kumaon_base.json")));
	Refuse(TEXT("ImportCells(nothing)"), UHtsLevelTools::ImportCells(TEXT("D:/hts_test_nowhere")));
	Refuse(TEXT("ImportFurniture(nothing)"), UHtsLevelTools::ImportFurniture(TEXT("D:/hts_test_nowhere")));
	Refuse(TEXT("ImportVillageWalls(nothing)"), UHtsLevelTools::ImportVillageWalls(TEXT("D:/hts_test_nowhere")));
	Refuse(TEXT("ImportSigns(region without data)"), UHtsLevelTools::ImportSigns(TEXT("_hts_test_none")));
	Refuse(TEXT("ImportSigns(../x)"), UHtsLevelTools::ImportSigns(TEXT("../x")));
	Refuse(TEXT("ImportGantries(region without data)"), UHtsLevelTools::ImportGantries(TEXT("_hts_test_none")));
	Refuse(TEXT("ImportInfra(region without data)"), UHtsLevelTools::ImportInfra(TEXT("_hts_test_none")));
	Refuse(TEXT("ImportInfra(../x)"), UHtsLevelTools::ImportInfra(TEXT("../x")));
	Refuse(TEXT("BuildWaterBodies(region without data)"), UHtsLevelTools::BuildWaterBodies(TEXT("_hts_test_none")));
	Refuse(TEXT("ImportVillages(region without data)"), UHtsLevelTools::ImportVillages(TEXT("_hts_test_none"), 500.f));
	Refuse(TEXT("BakeForest(region without data)"), UHtsLevelTools::BakeForest(TEXT("_hts_test_none"), 500.f, 2200.f, 2800.f));
	Refuse(TEXT("BakeRocks(region without data)"), UHtsLevelTools::BakeRocks(TEXT("_hts_test_none"), 500.f, 2200.f, 2800.f, 700.f, 1000.f));
	Refuse(TEXT("PlaceLandmarks(region without data)"), UHtsLevelTools::PlaceLandmarks(TEXT("_hts_test_none")));
	Refuse(TEXT("PlaceLandmarks(../x)"), UHtsLevelTools::PlaceLandmarks(TEXT("../x")));

	const FString After = CountsOfLoadedActors(Parse(UHtsLevelTools::ActorCounts(false)));
	TestEqual(TEXT("not one loaded actor changed"), After, Before);
	return true;
}


// ---------------------------------------------------------------------------------------------------------------------------------- the toolset in the editor's registry (what the MCP sees)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsRegisteredTest, "Hts.LevelTools.Registered", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsRegisteredTest::RunTest(const FString& Parameters)
{
	AddExpectedError(TEXT("level tools:"), EAutomationExpectedErrorFlags::Contains, -1);
	// found live on 2026-10-24: registered in StartupModule the toolset never reached the MCP ("Editor is not available": the registry subsystem does not exist yet at that point)
	if (!TestTrue(TEXT("the toolset registry is available"), UToolsetRegistry::IsAvailable())) return true;
	TestTrue(TEXT("the toolset class is registered"), UToolsetRegistry::IsToolsetClassRegistered(UHtsLevelTools::StaticClass()));
	TestTrue(TEXT("the toolset is registered by name"), UToolsetRegistry::IsToolsetRegistered(TEXT("HtsWorldGenEditor.HtsLevelTools")));
	const FString Schema = UToolsetRegistry::GetToolsetJsonSchema(UHtsLevelTools::StaticClass());
	for (const TCHAR* Tool : { TEXT("ActorCounts"), TEXT("CleanEnvActors"), TEXT("CleanFolders"), TEXT("ImportSigns"), TEXT("ImportGantries"), TEXT("ImportInfra"), TEXT("ImportCells"), TEXT("ReplaceLandscape"), TEXT("ImportFurniture"),
		TEXT("BuildWaterBodies"), TEXT("ImportVillages"), TEXT("ImportVillageWalls"), TEXT("BakeForest"), TEXT("BakeRocks"), TEXT("ShowRegion"), TEXT("CreateVehicleAssets"), TEXT("ImportFuelStations"), TEXT("SaveAll") })
		TestTrue(*FString::Printf(TEXT("the registry lists %s"), Tool), Schema.Contains(Tool));
	// called the way the MCP calls it: a refused call (blank folder list) answers ok:false, changes nothing, whatever map is open
	UToolCallAsyncResultString* Result = UToolsetRegistry::ExecuteTool(TEXT("HtsWorldGenEditor.HtsLevelTools"), TEXT("CleanFolders"), TEXT(R"({"FoldersCsv": " "})"));
	if (TestNotNull(TEXT("ExecuteTool returns a result"), Result))
	{
		TestTrue(TEXT("the call completed (tools run synchronously)"), Result->bIsComplete);
		TestTrue(*FString::Printf(TEXT("no transport error (%s)"), *Result->Error), Result->Error.IsEmpty());
		TestTrue(*FString::Printf(TEXT("the answer is the tool's ok:false (%s)"), *Result->Value.Left(200)), Result->Value.Contains(TEXT("ok")) && Result->Value.Contains(TEXT("false")));
	}
	return true;
}


// ---------------------------------------------------------------------------------------------------------------------------------- PlaceLandmarks

namespace HtsLevelToolsTests
{
	const FString LandmarkModels = TEXT("/Game/HimalayanTruckSim/Landmarks");

	AStaticMeshActor* FindLandmark(const FString& Label)
	{
		for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
			if (AStaticMeshActor* Found = Cast<AStaticMeshActor>(Actor)) if (InFolder(Found, TEXT("Landmarks")) && Found->GetActorLabel() == Label) return Found;
		return nullptr;
	}

	const TCHAR* const TwoLandmarks = TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 1003.36, "y": 3035.12, "z": 155.23, "yaw": -56.2, "r": 13.0, "road": "", "road_dist": 57.2},
		{"name": "B", "model": "KIT_TestB", "x": -2827.15, "y": 1863.79, "z": 177.57, "yaw": 140.8, "r": 16.5, "road": "SH 58", "road_dist": 61.3}])");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsLandmarksTest, "Hts.LevelTools.PlaceLandmarks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsLandmarksTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	UWorld* W = F.World;
	F.Mesh(LandmarkModels / TEXT("LM_TestA"), TEXT("LM_TestA")); F.Mesh(LandmarkModels / TEXT("KIT_TestB"), TEXT("KIT_TestB"));
	MarkDestructiveFolders(W);
	for (const TCHAR* Label : { TEXT("LM Old1"), TEXT("LM Old2") })       // the temples of an earlier run
	{
		AStaticMeshActor* Old = W->SpawnActor<AStaticMeshActor>();
		Old->SetFolderPath(TEXT("Landmarks")); Old->SetActorLabel(Label);
	}
	Mark(W, TEXT("Landmarks/Sub"));
	const FSnapshot Before = Snapshot();
	const FString R = F.Region(TEXT("landmarks"));
	const FString File = F.GeneratedDir(R) / TEXT("landmark_placements.json");
	const auto Bad = [&](const FString& What, const TCHAR* Json, const TCHAR* Contains = nullptr) { F.Put(File, Json); Refused(*this, What, UHtsLevelTools::PlaceLandmarks(R), Before, Contains); };

	Refused(*this, TEXT("no placements file"), UHtsLevelTools::PlaceLandmarks(R), Before);
	Bad(TEXT("not JSON"), TEXT("[{{{"));
	Bad(TEXT("an object instead of a list"), TEXT(R"({"name": "A"})"));
	Bad(TEXT("an empty list (would remove every temple)"), TEXT("[]"), TEXT("no landmark"));
	Bad(TEXT("an entry that is a number"), TEXT("[1]"));
	Bad(TEXT("no model"), TEXT(R"([{"name": "A", "x": 1, "y": 2, "z": 3, "yaw": 4}])"), TEXT("model"));
	Bad(TEXT("a model with a path"), TEXT(R"([{"name": "A", "model": "../x", "x": 1, "y": 2, "z": 3, "yaw": 4}])"), TEXT("model"));
	Bad(TEXT("a model with a slash"), TEXT(R"([{"name": "A", "model": "a/b", "x": 1, "y": 2, "z": 3, "yaw": 4}])"), TEXT("model"));
	Bad(TEXT("an empty name"), TEXT(R"([{"name": "", "model": "LM_TestA", "x": 1, "y": 2, "z": 3, "yaw": 4}])"), TEXT("name"));
	Bad(TEXT("x is text"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": "1", "y": 2, "z": 3, "yaw": 4}])"), TEXT("x"));
	Bad(TEXT("z is missing"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 1, "y": 2, "yaw": 4}])"), TEXT("z"));
	Bad(TEXT("yaw is null"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 1, "y": 2, "z": 3, "yaw": null}])"), TEXT("yaw"));
	Bad(TEXT("a placement east of the map"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 9000, "y": 2, "z": 3, "yaw": 4}])"), TEXT("map"));
	Bad(TEXT("a placement south of the map"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 1, "y": -8129, "z": 3, "yaw": 4}])"), TEXT("map"));
	Bad(TEXT("two landmarks with one name"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 1, "y": 2, "z": 3, "yaw": 4}, {"name": "A", "model": "KIT_TestB", "x": 5, "y": 6, "z": 7, "yaw": 8}])"), TEXT("A"));
	Bad(TEXT("a model that is not in the project"), TEXT(R"([{"name": "A", "model": "LM_TestA", "x": 1, "y": 2, "z": 3, "yaw": 4}, {"name": "B", "model": "LM_Nope", "x": 5, "y": 6, "z": 7, "yaw": 8}])"), TEXT("LM_Nope"));
	for (const TCHAR* BadRegion : { TEXT("../x"), TEXT("a/b"), TEXT("..") }) Refused(*this, FString::Printf(TEXT("region '%s'"), BadRegion), UHtsLevelTools::PlaceLandmarks(BadRegion), Before, TEXT("region"));

	F.Put(File, TwoLandmarks);
	const FResult First = Succeeded(*this, TEXT("two landmarks"), UHtsLevelTools::PlaceLandmarks(R));
	TestEqual(TEXT("two placed"), First.Num(TEXT("placed")), 2.0);
	TestEqual(TEXT("the two old temples and the actor in a sub folder were removed"), First.Num(TEXT("old_removed")), 3.0);
	TestEqual(TEXT("two actors in Landmarks now"), CountIn(TEXT("Landmarks")), 2);
	TestTrue(TEXT("the old temples are gone"), !FindLandmark(TEXT("LM Old1")) && !FindLandmark(TEXT("LM Old2")));
	if (AStaticMeshActor* A = FindLandmark(TEXT("LM A")))
	{
		TestTrue(*FString::Printf(TEXT("A stands at (x, y, z - 0.45 m) in cm (at %s)"), *A->GetActorLocation().ToString()), A->GetActorLocation().Equals(FVector(100336.0, 303512.0, 15478.0), 0.01));
		TestTrue(*FString::Printf(TEXT("A faces yaw -56.2 (%.2f)"), A->GetActorRotation().Yaw), FMath::IsNearlyEqual(A->GetActorRotation().Yaw, -56.2, 0.01) && FMath::IsNearlyZero(A->GetActorRotation().Pitch) && FMath::IsNearlyZero(A->GetActorRotation().Roll));
		TestTrue(TEXT("A carries the model of the project"), A->GetStaticMeshComponent()->GetStaticMesh() && A->GetStaticMeshComponent()->GetStaticMesh()->GetName() == TEXT("LM_TestA"));
		TestEqual(TEXT("A sits in the folder Landmarks"), A->GetFolderPath().ToString(), FString(TEXT("Landmarks")));
	}
	else AddError(TEXT("no actor labelled 'LM A'"));
	if (AStaticMeshActor* B = FindLandmark(TEXT("LM B")))
	{
		TestTrue(*FString::Printf(TEXT("B stands at (-282715, 186379, 17712) cm (at %s)"), *B->GetActorLocation().ToString()), B->GetActorLocation().Equals(FVector(-282715.0, 186379.0, 17712.0), 0.01));
		TestTrue(TEXT("B carries its model"), B->GetStaticMeshComponent()->GetStaticMesh() && B->GetStaticMeshComponent()->GetStaticMesh()->GetName() == TEXT("KIT_TestB"));
	}
	else AddError(TEXT("no actor labelled 'LM B'"));

	const FSnapshot AfterFirst = Snapshot();
	const FResult Second = Succeeded(*this, TEXT("the same file twice in a row"), UHtsLevelTools::PlaceLandmarks(R));
	TestTrue(TEXT("no duplicates"), Same(AfterFirst, Snapshot()));
	TestEqual(TEXT("the second run removes the two temples of the first"), Second.Num(TEXT("old_removed")), 2.0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------- CreateVehicleAssets

namespace HtsLevelToolsTests
{
	const FString VehicleBase = TEXT("/Game/HtsTestVehicles");
	const FString VehicleMeshes = TEXT("/Game/HtsTestVehicleMeshes");

	/** The test classes, folders and catalogue file for CreateVehicleAssets; the globals are put back in the destructor. */
	struct FVehicleFixture
	{
		FFixture& F;
		FVehicleFixture(FFixture& InF) : F(InF)
		{
			GVehicleSpecClass = UHtsTestVehicleSpec::StaticClass(); GVehicleDefClass = UHtsTestVehicleDef::StaticClass(); GVehicleCatalogueClass = UHtsTestVehicleCatalogue::StaticClass();
			GVehicleBase = VehicleBase; GVehicleCatalogueFile = F.TempDir(TEXT("Vehicles")) / TEXT("catalogue.json"); GVehicleSaveFailAt = -1;
			for (const TCHAR* Name : { TEXT("Body"), TEXT("Body__Lv1"), TEXT("Tyre_FL"), TEXT("Tyre_FR"), TEXT("Steering_Wheel") }) F.Mesh(VehicleMeshes / TEXT("T"), Name);       // no Gauge_Gone
			for (const TCHAR* Name : { TEXT("Body"), TEXT("Tyre_FL"), TEXT("Tyre_FR"), TEXT("Tyre_RL"), TEXT("Tyre_RR") }) F.Mesh(VehicleMeshes / TEXT("C"), Name);
		}
		~FVehicleFixture()
		{
			GVehicleSpecClass = nullptr; GVehicleDefClass = nullptr; GVehicleCatalogueClass = nullptr; GVehicleBase.Reset(); GVehicleCatalogueFile.Reset(); GVehicleSaveFailAt = -1;
		}
		void Catalogue(const FString& Json) { F.Put(GVehicleCatalogueFile, Json); }
		static FString DefPath(const TCHAR* Id) { return VehicleBase / TEXT("Defs") / (FString(TEXT("DA_")) + Id); }
		static FString SpecPath(const TCHAR* Id) { return VehicleBase / TEXT("Specs") / (FString(TEXT("DS_")) + Id); }
		static FString CataloguePath() { return VehicleBase / TEXT("VehicleCatalogue"); }
		static bool Exists(const FString& Path) { return UEditorAssetLibrary::DoesAssetExist(Path); }
		bool NothingMade() const { return !Exists(DefPath(TEXT("t_truck"))) && !Exists(DefPath(TEXT("t_car"))) && !Exists(SpecPath(TEXT("t_truck"))) && !Exists(CataloguePath()); }
		/** the made assets are in-memory: the fixture deletes them */
		void Track()
		{
			for (const FString& Path : { DefPath(TEXT("t_truck")), DefPath(TEXT("t_car")), SpecPath(TEXT("t_truck")), CataloguePath() })
				if (UObject* O = LoadObject<UObject>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet)) F.Assets.AddUnique(O);
		}
	};

	/** a valid catalogue of two vehicles: a player truck with a spec (two axles, a part that does not exist) and a traffic car */
	const TCHAR* const ValidVehicles = TEXT(R"({"vehicles": [
 {"id": "t_truck", "folder": "T", "name": "Test Truck", "role": "PlayerTruck", "tier": 2, "description": "d", "drivable": true, "traffic_weight": 0.0,
  "body": "/Game/HtsTestVehicleMeshes/T/Body", "body_lod1": "/Game/HtsTestVehicleMeshes/T/Body__Lv1", "art_yaw": -90.0, "art_dir": "/Game/HtsTestVehicleMeshes/T/",
  "wheels": [{"mesh": "Tyre_FL", "hub": [2.0, -1.0, 0.5]}, {"mesh": "Tyre_FR", "hub": [2.0, 1.0, 0.5]}], "parts": ["Steering_Wheel", "Gauge_Gone"],
  "camera_eye": [1.0, -0.4, 2.2], "camera_hood": [2.0, 0.0, 2.6], "size_m": [8.0, 2.5, 3.0], "tris_lod0": 1000, "materials": 5, "source": "s", "notes": "n",
  "spec": {"DisplayName": "Test Truck", "bHasEngine": true, "KerbTonnes": 11.0, "BodyBoxSize": [1.0, 2.0, 3.0],
           "Axles": [{"X": 2.2, "HalfTrack": 1.1, "bSteered": true, "bDriven": false}, {"X": -1.5, "HalfTrack": 0.9, "bSteered": false, "bDriven": true}],
           "PeakTorqueNm": 1030.0, "StartGear": 2, "_unity": {"a": "b"}}},
 {"id": "t_car", "folder": "C", "name": "Test Car", "role": "TrafficCar", "tier": 0, "description": "", "drivable": false, "traffic_weight": 3.0, "traffic_role": "car",
  "body": "/Game/HtsTestVehicleMeshes/C/Body", "art_yaw": 0.0, "art_dir": "/Game/HtsTestVehicleMeshes/C/",
  "wheels": [{"mesh": "Tyre_FL", "hub": [1.0, -0.8, 0.3]}, {"mesh": "Tyre_FR", "hub": [1.0, 0.8, 0.3]}, {"mesh": "Tyre_RL", "hub": [-1.0, -0.8, 0.3]}, {"mesh": "Tyre_RR", "hub": [-1.0, 0.8, 0.3]}],
  "parts": [], "size_m": [3.4, 1.7, 1.5], "tris_lod0": 100, "materials": 2, "source": "", "notes": "", "spec": null}
]})");

	/** ValidVehicles with one piece replaced (it must be there once) */
	FString Variant(FAutomationTestBase& T, const TCHAR* Search, const TCHAR* Replace)
	{
		FString Text = ValidVehicles;
		T.TestEqual(*FString::Printf(TEXT("the test text has '%s' once"), Search), Text.ReplaceInline(Search, Replace), 1);
		return Text;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsVehicleAssetsTest, "Hts.LevelTools.VehicleAssets.Make", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsVehicleAssetsTest::RunTest(const FString& Parameters)
{
	FFixture F(*this, false);
	if (!F.bReady) return true;
	FVehicleFixture V(F);
	V.Catalogue(ValidVehicles);

	// a dry run counts and makes nothing
	const FResult Dry = Succeeded(*this, TEXT("dry run"), UHtsLevelTools::CreateVehicleAssets(false, true));
	TestEqual(TEXT("dry run: two vehicles"), Dry.Num(TEXT("vehicles")), 2.0);
	TestEqual(TEXT("dry run: one spec would be made"), Dry.Num(TEXT("specs_created")), 1.0);
	TestEqual(TEXT("dry run: two defs would be made"), Dry.Num(TEXT("defs_created")), 2.0);
	TestTrue(TEXT("dry run made nothing"), V.NothingMade());

	const FResult First = Succeeded(*this, TEXT("first run"), UHtsLevelTools::CreateVehicleAssets(false, false));
	V.Track();
	TestEqual(TEXT("two vehicles"), First.Num(TEXT("vehicles")), 2.0);
	TestEqual(TEXT("one spec made"), First.Num(TEXT("specs_created")), 1.0);
	TestEqual(TEXT("two defs made"), First.Num(TEXT("defs_created")), 2.0);
	TestEqual(TEXT("two catalogue entries"), First.Num(TEXT("catalogue_entries")), 2.0);
	TestEqual(TEXT("the missing part is counted"), First.Num(TEXT("parts_skipped")), 1.0);
	const auto LoadDef = [](const TCHAR* Id) { const FString P = FVehicleFixture::DefPath(Id); return LoadObject<UHtsTestVehicleDef>(nullptr, *(P + TEXT(".") + FPackageName::GetShortName(P))); };
	UHtsTestVehicleDef* Truck = LoadDef(TEXT("t_truck")); UHtsTestVehicleDef* Car = LoadDef(TEXT("t_car"));
	if (!TestNotNull(TEXT("the truck def exists"), Truck) || !TestNotNull(TEXT("the car def exists"), Car)) return true;
	TestEqual(TEXT("truck id"), Truck->VehicleId, FName(TEXT("t_truck")));
	TestEqual(TEXT("truck name"), Truck->DisplayName.ToString(), FString(TEXT("Test Truck")));
	TestEqual(TEXT("truck description"), Truck->Description.ToString(), FString(TEXT("d")));
	TestTrue(TEXT("truck role"), Truck->Role == EHtsTestVehicleRole::PlayerTruck);
	TestTrue(TEXT("car role"), Car->Role == EHtsTestVehicleRole::TrafficCar);
	TestEqual(TEXT("truck tier"), Truck->Tier, 2);
	TestTrue(TEXT("truck drivable"), Truck->bDrivable);
	TestFalse(TEXT("car not drivable"), Car->bDrivable);
	TestEqual(TEXT("car traffic weight"), Car->TrafficWeight, 3.f);
	TestEqual(TEXT("truck art yaw"), Truck->ArtYawDeg, -90.f);
	TestEqual(TEXT("truck body"), Truck->Body.ToSoftObjectPath().ToString(), FString(TEXT("/Game/HtsTestVehicleMeshes/T/Body.Body")));
	TestEqual(TEXT("truck body LOD1 (it exists)"), Truck->BodyLod1.ToSoftObjectPath().ToString(), FString(TEXT("/Game/HtsTestVehicleMeshes/T/Body__Lv1.Body__Lv1")));
	TestTrue(TEXT("truck body LOD2 (it does not exist) stays empty"), Truck->BodyLod2.IsNull());
	if (TestEqual(TEXT("truck wheels"), Truck->Wheels.Num(), 2))
	{
		TestEqual(TEXT("wheel 0 mesh"), Truck->Wheels[0].Mesh.ToSoftObjectPath().ToString(), FString(TEXT("/Game/HtsTestVehicleMeshes/T/Tyre_FL.Tyre_FL")));
		TestTrue(TEXT("wheel 1 hub"), Truck->Wheels[1].ArtHub.Equals(FVector(2.0, 1.0, 0.5), 1e-9));
		TestTrue(TEXT("wheel LODs that do not exist stay empty"), Truck->Wheels[0].MeshLod1.IsNull() && Truck->Wheels[0].MeshLod2.IsNull());
	}
	if (TestEqual(TEXT("truck parts (the one that exists)"), Truck->Parts.Num(), 1)) TestEqual(TEXT("part name"), Truck->Parts[0].Name, FName(TEXT("Steering_Wheel")));
	TestTrue(TEXT("truck camera eye"), Truck->CameraEye.Equals(FVector(1.0, -0.4, 2.2), 1e-9));
	TestTrue(TEXT("car keeps the default camera eye"), Car->CameraEye.Equals(FVector(2.0, -0.5, 2.4), 1e-9));
	TestTrue(TEXT("truck size"), Truck->SizeM.Equals(FVector(8.0, 2.5, 3.0), 1e-9));
	TestEqual(TEXT("truck triangles"), Truck->TrianglesLod0, 1000);
	TestEqual(TEXT("truck material slots"), Truck->MaterialSlots, 5);
	TestEqual(TEXT("truck source"), Truck->Source, FString(TEXT("s")));
	TestEqual(TEXT("truck notes"), Truck->Notes, FString(TEXT("n")));
	TestEqual(TEXT("truck spec path"), Truck->Spec.ToSoftObjectPath().ToString(), FString(TEXT("/Game/HtsTestVehicles/Specs/DS_t_truck.DS_t_truck")));
	TestTrue(TEXT("the car has no spec"), Car->Spec.IsNull());
	TestEqual(TEXT("car wheels"), Car->Wheels.Num(), 4);
	const FString SpecObj = FVehicleFixture::SpecPath(TEXT("t_truck")) + TEXT(".DS_t_truck");
	if (UHtsTestVehicleSpec* Spec = LoadObject<UHtsTestVehicleSpec>(nullptr, *SpecObj))
	{
		TestEqual(TEXT("spec name"), Spec->DisplayName.ToString(), FString(TEXT("Test Truck")));
		TestEqual(TEXT("spec kerb"), Spec->KerbTonnes, 11.f);
		TestTrue(TEXT("spec body box"), Spec->BodyBoxSize.Equals(FVector(1.0, 2.0, 3.0), 1e-9));
		TestEqual(TEXT("spec peak torque"), Spec->PeakTorqueNm, 1030.f);
		if (TestEqual(TEXT("two axles"), Spec->Axles.Num(), 2)) { TestTrue(TEXT("axle 0 steered, not driven"), Spec->Axles[0].bSteered && !Spec->Axles[0].bDriven); TestTrue(TEXT("axle 1 driven"), Spec->Axles[1].bDriven && FMath::IsNearlyEqual(Spec->Axles[1].X, -1.5f)); }
	}
	else AddError(TEXT("no spec asset"));
	UHtsTestVehicleCatalogue* Catalogue = LoadObject<UHtsTestVehicleCatalogue>(nullptr, *(FVehicleFixture::CataloguePath() + TEXT(".VehicleCatalogue")));
	if (TestNotNull(TEXT("the catalogue asset exists"), Catalogue) && TestEqual(TEXT("it lists both defs"), Catalogue->Vehicles.Num(), 2))
		TestEqual(TEXT("in the order of the file"), Catalogue->Vehicles[0].ToSoftObjectPath().ToString(), FVehicleFixture::DefPath(TEXT("t_truck")) + TEXT(".DA_t_truck"));

	// create-once: an artist's edit survives a second run; Force puts the defaults and the file back
	Truck->Tier = 7;
	const FResult Second = Succeeded(*this, TEXT("second run"), UHtsLevelTools::CreateVehicleAssets(false, false));
	TestEqual(TEXT("second run makes no def"), Second.Num(TEXT("defs_created")), 0.0);
	TestEqual(TEXT("second run keeps two defs"), Second.Num(TEXT("defs_kept")), 2.0);
	TestEqual(TEXT("the edit survives"), Truck->Tier, 7);
	TestEqual(TEXT("the catalogue still lists two"), Second.Num(TEXT("catalogue_entries")), 2.0);
	Car->CameraEye = FVector(9, 9, 9);                                       // a property the file does not name for the car
	const FResult Forced = Succeeded(*this, TEXT("forced run"), UHtsLevelTools::CreateVehicleAssets(true, false));
	TestEqual(TEXT("force remakes two defs"), Forced.Num(TEXT("defs_recreated")), 2.0);
	TestEqual(TEXT("the edit is gone"), Truck->Tier, 2);
	TestTrue(TEXT("a property the file does not name is back at its default"), Car->CameraEye.Equals(FVector(2.0, -0.5, 2.4), 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsVehicleAssetsRefusalsTest, "Hts.LevelTools.VehicleAssets.Refusals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsVehicleAssetsRefusalsTest::RunTest(const FString& Parameters)
{
	FFixture F(*this, false);
	if (!F.bReady) return true;
	FVehicleFixture V(F);
	const auto Bad = [&](const FString& What, const FString& Json, const TCHAR* Contains)
	{
		V.Catalogue(Json);
		const FString Answer = UHtsLevelTools::CreateVehicleAssets(false, false);
		V.Track();
		const FResult R = Parse(Answer);
		TestFalse(*FString::Printf(TEXT("%s: refused (answer: %s)"), *What, *Answer.Left(300)), R.bOk);
		TestTrue(*FString::Printf(TEXT("%s: the error mentions '%s' (error: %s)"), *What, Contains, *R.Error), R.Error.Contains(Contains));
		TestTrue(*FString::Printf(TEXT("%s: no asset was made"), *What), V.NothingMade());
	};
	// no file
	IFileManager::Get().Delete(*GVehicleCatalogueFile, false, true, true);
	{
		const FResult R = Parse(UHtsLevelTools::CreateVehicleAssets(false, false));
		TestFalse(TEXT("no catalogue file: refused"), R.bOk); TestTrue(TEXT("no file: made nothing"), V.NothingMade());
	}
	Bad(TEXT("not JSON"), TEXT("{{{"), TEXT("JSON"));
	Bad(TEXT("no vehicles array"), TEXT(R"({"x": 1})"), TEXT("vehicles"));
	Bad(TEXT("an empty list"), TEXT(R"({"vehicles": []})"), TEXT("vehicles"));
	Bad(TEXT("a vehicle that is a number"), TEXT(R"({"vehicles": [1]})"), TEXT("vehicle 0"));
	Bad(TEXT("no id"), Variant(*this, TEXT("\"id\": \"t_truck\", "), TEXT("")), TEXT("id"));
	Bad(TEXT("an id with a slash (a path)"), Variant(*this, TEXT("\"id\": \"t_truck\""), TEXT("\"id\": \"a/b\"")), TEXT("id"));
	Bad(TEXT("an empty id"), Variant(*this, TEXT("\"id\": \"t_truck\""), TEXT("\"id\": \"\"")), TEXT("id"));
	Bad(TEXT("two vehicles with one id"), Variant(*this, TEXT("\"id\": \"t_car\""), TEXT("\"id\": \"t_truck\"")), TEXT("duplicate"));
	Bad(TEXT("a role that does not exist"), Variant(*this, TEXT("\"role\": \"TrafficCar\""), TEXT("\"role\": \"Spaceship\"")), TEXT("role"));
	Bad(TEXT("tier is text"), Variant(*this, TEXT("\"tier\": 0"), TEXT("\"tier\": \"low\"")), TEXT("tier"));
	Bad(TEXT("tier with a fraction"), Variant(*this, TEXT("\"tier\": 0"), TEXT("\"tier\": 0.5")), TEXT("tier"));
	Bad(TEXT("drivable is a number"), Variant(*this, TEXT("\"drivable\": false"), TEXT("\"drivable\": 0")), TEXT("drivable"));
	Bad(TEXT("traffic weight is negative"), Variant(*this, TEXT("\"traffic_weight\": 3.0"), TEXT("\"traffic_weight\": -1.0")), TEXT("traffic_weight"));
	Bad(TEXT("traffic weight is text"), Variant(*this, TEXT("\"traffic_weight\": 3.0"), TEXT("\"traffic_weight\": \"3\"")), TEXT("traffic_weight"));
	Bad(TEXT("a size with two numbers"), Variant(*this, TEXT("\"size_m\": [3.4, 1.7, 1.5]"), TEXT("\"size_m\": [3.4, 1.7]")), TEXT("size_m"));
	Bad(TEXT("a wheel hub with two numbers"), Variant(*this, TEXT("\"hub\": [1.0, -0.8, 0.3]"), TEXT("\"hub\": [1.0, -0.8]")), TEXT("hub"));
	Bad(TEXT("a wheel hub with text"), Variant(*this, TEXT("\"hub\": [1.0, -0.8, 0.3]"), TEXT("\"hub\": [1.0, \"x\", 0.3]")), TEXT("hub"));
	Bad(TEXT("no wheels"), Variant(*this, TEXT("\"parts\": [], "), TEXT("\"parts\": [], \"wheels\": [], ")), TEXT("wheel"));
	Bad(TEXT("a body mesh that is not in the project"), Variant(*this, TEXT("\"body\": \"/Game/HtsTestVehicleMeshes/C/Body\""), TEXT("\"body\": \"/Game/HtsTestVehicleMeshes/C/Nope\"")), TEXT("Nope"));
	Bad(TEXT("a wheel mesh that is not in the project"), Variant(*this, TEXT("\"mesh\": \"Tyre_RR\""), TEXT("\"mesh\": \"Tyre_ZZ\"")), TEXT("Tyre_ZZ"));
	Bad(TEXT("an art dir without a slash at the end"), Variant(*this, TEXT("\"art_dir\": \"/Game/HtsTestVehicleMeshes/C/\""), TEXT("\"art_dir\": \"/Game/HtsTestVehicleMeshes/C\"")), TEXT("art_dir"));
	Bad(TEXT("a spec property the class does not have"), Variant(*this, TEXT("\"PeakTorqueNm\": 1030.0"), TEXT("\"PeakTorqueNm\": 1030.0, \"NoSuchProperty\": 1")), TEXT("NoSuchProperty"));
	Bad(TEXT("a spec number that is text"), Variant(*this, TEXT("\"KerbTonnes\": 11.0"), TEXT("\"KerbTonnes\": \"heavy\"")), TEXT("KerbTonnes"));
	Bad(TEXT("a spec bool that is a number"), Variant(*this, TEXT("\"bHasEngine\": true"), TEXT("\"bHasEngine\": 1")), TEXT("bHasEngine"));
	Bad(TEXT("a spec vector with two numbers"), Variant(*this, TEXT("\"BodyBoxSize\": [1.0, 2.0, 3.0]"), TEXT("\"BodyBoxSize\": [1.0, 2.0]")), TEXT("BodyBoxSize"));
	Bad(TEXT("an axle property the struct does not have"), Variant(*this, TEXT("\"bSteered\": true,"), TEXT("\"bSteered\": true, \"Wings\": 2,")), TEXT("Wings"));
	Bad(TEXT("an axle list that is an object"), Variant(*this, TEXT("\"Axles\": [{\"X\": 2.2, \"HalfTrack\": 1.1, \"bSteered\": true, \"bDriven\": false}, {\"X\": -1.5, \"HalfTrack\": 0.9, \"bSteered\": false, \"bDriven\": true}]"), TEXT("\"Axles\": {}")), TEXT("Axles"));
	Bad(TEXT("a spec that is a list"), Variant(*this, TEXT("\"spec\": null"), TEXT("\"spec\": []")), TEXT("spec"));
	// the classes of the game are looked up by name when the test does not give any: without the game module the answer is "not loaded"; with it (the main editor) this file still must not be
	// accepted: it names a property the real classes do not have, so nothing is made under the test folder either way
	GVehicleSpecClass = nullptr; GVehicleDefClass = nullptr; GVehicleCatalogueClass = nullptr;
	V.Catalogue(Variant(*this, TEXT("\"PeakTorqueNm\": 1030.0"), TEXT("\"PeakTorqueNm\": 1030.0, \"NoSuchProperty\": 1")));
	const FResult NoClasses = Parse(UHtsLevelTools::CreateVehicleAssets(false, false));
	TestFalse(*FString::Printf(TEXT("classes looked up by name: refused (answer: %s)"), *NoClasses.Text.Left(300)), NoClasses.bOk);
	TestFalse(TEXT("classes looked up by name: the answer says why"), NoClasses.Error.IsEmpty());
	TestTrue(TEXT("classes looked up by name: no asset was made"), V.NothingMade());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsVehicleAssetsSaveTest, "Hts.LevelTools.VehicleAssets.SaveFails", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsVehicleAssetsSaveTest::RunTest(const FString& Parameters)
{
	FFixture F(*this, false);
	if (!F.bReady) return true;
	FVehicleFixture V(F);
	V.Catalogue(ValidVehicles);
	GVehicleSaveFailAt = 1;                                                // the second save (the truck def) fails
	const FString Answer = UHtsLevelTools::CreateVehicleAssets(false, false);
	V.Track();
	const FResult R = Parse(Answer);
	TestFalse(*FString::Printf(TEXT("a failed save is not ok (answer: %s)"), *Answer.Left(300)), R.bOk);
	TestTrue(TEXT("the error says a save failed"), R.Error.Contains(TEXT("save")));
	TestEqual(TEXT("the counts of the work are in the answer: two defs made"), R.Num(TEXT("defs_created")), 2.0);
	TestEqual(TEXT("one asset could not be saved"), R.Num(TEXT("save_failures")), 1.0);
	// the way back: running it again (the failed asset is in memory and kept: create-once) must not lose the catalogue
	GVehicleSaveFailAt = -1;
	const FResult Again = Succeeded(*this, TEXT("run again after the failure"), UHtsLevelTools::CreateVehicleAssets(false, false));
	TestEqual(TEXT("catalogue lists both"), Again.Num(TEXT("catalogue_entries")), 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsVehicleAssetsRealTest, "Hts.LevelTools.VehicleAssets.RealData", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsVehicleAssetsRealTest::RunTest(const FString& Parameters)
{
	// the real Data/Vehicles/catalogue.json against the real classes of the game module (only the main editor has them), as a dry run: nothing is made
	if (!FindObject<UClass>(nullptr, TEXT("/Script/HimalayanTruckSim.HtsVehicleDef")) || !FindObject<UClass>(nullptr, TEXT("/Script/HimalayanTruckSim.HtsVehicleSpec")) || !FindObject<UClass>(nullptr, TEXT("/Script/HimalayanTruckSim.HtsVehicleCatalogue")))
	{
		AddInfo(TEXT("skipped: the game module is not in this editor (the private build copy); the main editor runs this test"));
		return true;
	}
	const FResult R = Parse(UHtsLevelTools::CreateVehicleAssets(false, true));
	TestTrue(*FString::Printf(TEXT("the real catalogue passes every check against the real classes (answer: %s)"), *R.Text.Left(400)), R.bOk);
	TestTrue(*FString::Printf(TEXT("at least the 22 vehicles of 2026-10-26 (%d)"), static_cast<int32>(R.Num(TEXT("vehicles")))), R.Num(TEXT("vehicles")) >= 22.0);
	return true;
}


// ---------------------------------------------------------------------------------------------------------------------------------- ImportFuelStations

namespace HtsLevelToolsTests
{
	const FString FuelMeshes = TEXT("/Game/HtsTestFuel");

	const TCHAR* const FuelKitText = TEXT(R"({"variants": {
 "town_2": {"kind": "town", "bays": 2, "x_min": -12, "x_max": 12, "rear_m": -12, "front_m": 12, "pieces": [
   {"piece": "FS_Slab", "x": 0, "y": 0}, {"piece": "FS_Island", "x": 3, "y": 0, "z": 0.19}, {"piece": "FS_Disp", "x": -3, "y": 5, "z": 0.19, "yaw": 90}, {"piece": "FS_Disp", "x": 3, "y": 0, "z": 0.19}]},
 "hill_2": {"kind": "hill", "bays": 2, "x_min": -12, "x_max": 12, "rear_m": -12, "front_m": 12, "pieces": [{"piece": "FS_Slab", "x": 0, "y": 0}]},
 "empty_1": {"kind": "town", "bays": 1, "x_min": -6, "x_max": 6, "rear_m": -6, "front_m": 6, "pieces": []},
 "gone_1": {"kind": "town", "bays": 1, "x_min": -6, "x_max": 6, "rear_m": -6, "front_m": 6, "pieces": [{"piece": "FS_Nope", "x": 0, "y": 0}]}}})");

	FHtsFuelStation FuelStation(const TCHAR* Id, const TCHAR* Variant, double X, double Y, double Z, double Yaw)
	{
		FHtsFuelStation S;
		S.Id = Id; S.Variant = Variant; S.Kind = TEXT("town"); S.Bays = 2; S.OsmId = 1; S.X = X; S.Y = Y; S.Z = Z; S.Yaw = Yaw; S.XMin = -12; S.XMax = 12; S.Rear = -12; S.Front = 12; S.PriceMultiplier = 1.0;
		return S;
	}

	/** the test kit (meshes, layout file) and a test region; the globals of the tool are put back in the destructor */
	struct FFuelFixture
	{
		FFixture& F;
		FString Region, Stations;
		FFuelFixture(FFixture& InF) : F(InF)
		{
			GFuelFolder = FuelMeshes; GFuelKitFile = F.TempDir(TEXT("Fuel")) / TEXT("fuel_kit.json");
			for (const TCHAR* Name : { TEXT("FS_Slab"), TEXT("FS_Island"), TEXT("FS_Disp") }) F.Mesh(FuelMeshes, Name);
			F.Put(GFuelKitFile, FuelKitText);
			Region = F.Region(TEXT("fuel"));
			Stations = F.GeneratedDir(Region) / TEXT("fuel_stations.json");
		}
		~FFuelFixture() { GFuelFolder.Reset(); GFuelKitFile.Reset(); }
		void Put(const TArray<FHtsFuelStation>& S) { FString Err; FHtsFuel::SaveStations(S, Stations, Err); F.Files.AddUnique(Stations); }
		static UInstancedStaticMeshComponent* Ism(AActor* A, const TCHAR* Mesh)
		{
			TArray<UInstancedStaticMeshComponent*> C; A->GetComponents(C);
			for (UInstancedStaticMeshComponent* I : C) if (I->GetStaticMesh() && I->GetStaticMesh()->GetName() == Mesh) return I;
			return nullptr;
		}
		static AActor* Find(const FString& Label)
		{
			for (AActor* A : ActorSubsystem()->GetAllLevelActors()) if (InFolder(A, TEXT("FuelStations")) && A->GetActorLabel() == Label) return A;
			return nullptr;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLevelToolsFuelStationsTest, "Hts.LevelTools.ImportFuelStations", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLevelToolsFuelStationsTest::RunTest(const FString& Parameters)
{
	FFixture F(*this);
	if (!F.bReady) return true;
	UWorld* W = F.World;
	FFuelFixture V(F);
	MarkDestructiveFolders(W);
	for (const TCHAR* Label : { TEXT("FS Old1"), TEXT("FS Old2") }) { AActor* Old = W->SpawnActor<AActor>(); Old->SetFolderPath(TEXT("FuelStations")); Old->SetActorLabel(Label); }     // the stations of an earlier run
	const FSnapshot Before = Snapshot();
	const auto Bad = [&](const FString& What, const TCHAR* Json, const TCHAR* Contains) { F.Put(V.Stations, Json); Refused(*this, What, UHtsLevelTools::ImportFuelStations(V.Region), Before, Contains); };

	IFileManager::Get().Delete(*V.Stations, false, true, true);
	Refused(*this, TEXT("no station file"), UHtsLevelTools::ImportFuelStations(V.Region), Before);
	Bad(TEXT("not JSON"), TEXT("{{{"), nullptr);
	Bad(TEXT("no stations list"), TEXT("{\"x\": 1}"), TEXT("stations"));
	Bad(TEXT("an empty list (would remove every station)"), TEXT("{\"stations\": []}"), TEXT("no station"));
	Bad(TEXT("a station without its numbers"), TEXT("{\"stations\": [{\"id\": \"FS_1\", \"variant\": \"town_2\"}]}"), TEXT("station 0"));
	for (const TCHAR* BadRegion : { TEXT("../x"), TEXT("a/b"), TEXT("..") }) Refused(*this, FString::Printf(TEXT("region '%s'"), BadRegion), UHtsLevelTools::ImportFuelStations(BadRegion), Before, TEXT("regio"));
	const auto Put = [&](std::initializer_list<FHtsFuelStation> L) { TArray<FHtsFuelStation> A; for (const FHtsFuelStation& S : L) A.Add(S); V.Put(A); };
	Put({ FuelStation(TEXT("FS_1"), TEXT("town_2"), 100, 200, 50, 90), FuelStation(TEXT("FS_2"), TEXT("nowhere_9"), 0, 0, 0, 0) });
	Refused(*this, TEXT("a variant the kit does not have"), UHtsLevelTools::ImportFuelStations(V.Region), Before, TEXT("nowhere_9"));
	Put({ FuelStation(TEXT("FS_1"), TEXT("town_2"), 100, 200, 50, 90), FuelStation(TEXT("FS_2"), TEXT("empty_1"), 0, 0, 0, 0) });
	Refused(*this, TEXT("a variant without pieces"), UHtsLevelTools::ImportFuelStations(V.Region), Before, TEXT("empty_1"));
	Put({ FuelStation(TEXT("FS_1"), TEXT("town_2"), 100, 200, 50, 90), FuelStation(TEXT("FS_2"), TEXT("gone_1"), 0, 0, 0, 0) });
	Refused(*this, TEXT("a piece that is not in the project"), UHtsLevelTools::ImportFuelStations(V.Region), Before, TEXT("FS_Nope"));
	Put({ FuelStation(TEXT("FS_1"), TEXT("town_2"), 100, 200, 50, 90), FuelStation(TEXT("FS_1"), TEXT("hill_2"), 0, 0, 0, 0) });
	Refused(*this, TEXT("two stations with one id"), UHtsLevelTools::ImportFuelStations(V.Region), Before, TEXT("FS_1"));
	{ const FString Keep = GFuelKitFile; GFuelKitFile += TEXT(".missing"); Refused(*this, TEXT("no kit file"), UHtsLevelTools::ImportFuelStations(V.Region), Before); GFuelKitFile = Keep; }

	Put({ FuelStation(TEXT("FS_1"), TEXT("town_2"), 100, 200, 50, 90), FuelStation(TEXT("FS_2"), TEXT("hill_2"), -300, 40, 120, 180) });
	const FResult First = Succeeded(*this, TEXT("two stations"), UHtsLevelTools::ImportFuelStations(V.Region));
	TestEqual(TEXT("two placed"), First.Num(TEXT("placed")), 2.0);
	TestEqual(TEXT("the two old stations and the marker actor of the folder were removed"), First.Num(TEXT("old_removed")), 3.0);
	TestEqual(TEXT("five instances (four of the town station, one of the hill station)"), First.Num(TEXT("instances")), 5.0);
	TestEqual(TEXT("two actors in FuelStations now"), CountIn(TEXT("FuelStations")), 2);
	TestTrue(TEXT("the old actors are gone"), !FFuelFixture::Find(TEXT("FS Old1")) && !FFuelFixture::Find(TEXT("FS Old2")));
	if (AActor* A = FFuelFixture::Find(TEXT("FS FS_1")))
	{
		TestTrue(*FString::Printf(TEXT("the station stands at (100, 200, 50) m (at %s)"), *A->GetActorLocation().ToString()), A->GetActorLocation().Equals(FVector(10000.0, 20000.0, 5000.0), 0.01));
		TestTrue(*FString::Printf(TEXT("with yaw 90 (%.2f)"), A->GetActorRotation().Yaw), FMath::IsNearlyEqual(A->GetActorRotation().Yaw, 90.0, 0.01));
		TArray<UInstancedStaticMeshComponent*> Comps; A->GetComponents(Comps);
		TestEqual(TEXT("one instanced component per piece type: slab, island, dispenser"), Comps.Num(), 3);
		if (UInstancedStaticMeshComponent* D = FFuelFixture::Ism(A, TEXT("FS_Disp")))
		{
			TestEqual(TEXT("two dispenser instances"), D->GetInstanceCount(), 2);
			FTransform T0, T1;
			if (D->GetInstanceCount() == 2 && D->GetInstanceTransform(0, T0, false) && D->GetInstanceTransform(1, T1, false))
			{
				TestTrue(*FString::Printf(TEXT("kit (-3, 5, 0.19) is engine local (-300, -500, 19) cm, the y is mirrored (at %s)"), *T0.GetLocation().ToString()), T0.GetLocation().Equals(FVector(-300.0, -500.0, 19.0), 0.01));
				TestTrue(*FString::Printf(TEXT("kit yaw 90 is engine yaw -90 (%.2f)"), T0.Rotator().Yaw), FMath::IsNearlyEqual(T0.Rotator().Yaw, -90.0, 0.01));
				TestTrue(TEXT("the second dispenser at kit (3, 0, 0.19)"), T1.GetLocation().Equals(FVector(300.0, 0.0, 19.0), 0.01));
			}
		}
		else AddError(TEXT("no instanced component of FS_Disp"));
	}
	else AddError(TEXT("no actor labelled 'FS FS_1'"));
	if (AActor* B = FFuelFixture::Find(TEXT("FS FS_2"))) TestTrue(TEXT("the hill station at (-300, 40, 120) m facing yaw 180"), B->GetActorLocation().Equals(FVector(-30000.0, 4000.0, 12000.0), 0.01) && FMath::IsNearlyEqual(FMath::Abs(B->GetActorRotation().Yaw), 180.0, 0.01));
	else AddError(TEXT("no actor labelled 'FS FS_2'"));
	const FSnapshot AfterFirst = Snapshot();
	const FResult Second = Succeeded(*this, TEXT("the same file twice in a row"), UHtsLevelTools::ImportFuelStations(V.Region));
	TestTrue(TEXT("no duplicates"), Same(AfterFirst, Snapshot()));
	TestEqual(TEXT("the second run removes the two stations of the first"), Second.Num(TEXT("old_removed")), 2.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
