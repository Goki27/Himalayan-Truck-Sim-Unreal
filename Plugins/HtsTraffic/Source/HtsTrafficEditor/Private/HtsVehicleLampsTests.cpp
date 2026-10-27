#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureLightProfile.h"
#include "Engine/World.h"
#include "HtsLamps.h"
#include "HtsVehicleLampsComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "TextureResource.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

// The player's lamps in the engine (the rules themselves: Tests/Test_Lamps.cpp in the core): the measured layout against the lens faces of
// every drivable truck, and the lamp component on a real body in a scratch world.

namespace
{
	struct FLensCluster { FVector Sum = FVector::ZeroVector; FVector Normal = FVector::ZeroVector; double Area = 0.0; FBox Box = FBox(ForceInit); };

	/** The lens faces of a mesh (material slots whose name has Light or Lamp) grouped into lamps: faces closer than JoinCm belong to one lamp. Mesh space, cm. */
	TArray<FLensCluster> HtsLensClusters(const UStaticMesh& Mesh, double JoinCm, const TArray<FString>& SlotWords = { TEXT("Light"), TEXT("Lamp") }, const FBox& Region = FBox(FVector(-1e9), FVector(1e9)))
	{
		TArray<FLensCluster> Out;
		const FStaticMeshRenderData* RD = Mesh.GetRenderData();
		if (!RD || RD->LODResources.Num() == 0) return Out;
		const FStaticMeshLODResources& L = RD->LODResources[0];
		const FPositionVertexBuffer& P = L.VertexBuffers.PositionVertexBuffer;
		const FIndexArrayView Idx = L.IndexBuffer.GetArrayView();
		TArray<FVector> C, N; TArray<double> A;
		for (const FStaticMeshSection& S : L.Sections)
		{
			const FName Slot = Mesh.GetStaticMaterials().IsValidIndex(S.MaterialIndex) ? Mesh.GetStaticMaterials()[S.MaterialIndex].MaterialSlotName : NAME_None;
			const FString Name = Slot.ToString();
			if (!SlotWords.ContainsByPredicate([&](const FString& W) { return Name.Contains(W); })) continue;
			for (uint32 t = 0; t < S.NumTriangles; ++t)
			{
				const uint32 i0 = Idx[S.FirstIndex + 3 * t], i1 = Idx[S.FirstIndex + 3 * t + 1], i2 = Idx[S.FirstIndex + 3 * t + 2];
				const FVector a(P.VertexPosition(i0)), b(P.VertexPosition(i1)), c(P.VertexPosition(i2));
				const FVector X = FVector::CrossProduct(b - a, c - a);
				if (!Region.IsInside((a + b + c) / 3.0)) continue;
				C.Add((a + b + c) / 3.0); N.Add(X.GetSafeNormal()); A.Add(0.5 * X.Size());
			}
		}
		// union of faces closer than JoinCm (a few thousand faces at most: the quadratic pass is fine in a test)
		TArray<int32> Parent; Parent.SetNum(C.Num());
		for (int32 i = 0; i < C.Num(); ++i) Parent[i] = i;
		TFunction<int32(int32)> Root = [&](int32 i) { while (Parent[i] != i) i = Parent[i] = Parent[Parent[i]]; return i; };
		for (int32 i = 0; i < C.Num(); ++i)
			for (int32 j = i + 1; j < C.Num(); ++j)
				if (FVector::DistSquared(C[i], C[j]) < JoinCm * JoinCm) Parent[Root(i)] = Root(j);
		TMap<int32, int32> Slot;
		for (int32 i = 0; i < C.Num(); ++i)
		{
			int32& K = Slot.FindOrAdd(Root(i), INDEX_NONE);
			if (K == INDEX_NONE) K = Out.AddDefaulted();
			FLensCluster& G = Out[K];
			G.Sum += C[i] * A[i]; G.Normal += N[i] * A[i]; G.Area += A[i]; G.Box += C[i];
		}
		Out.Sort([](const FLensCluster& X, const FLensCluster& Y) { return X.Area > Y.Area; });
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLampProbeTest, "Hts.Lamps.Debug.ProbePlayerTruckLenses", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsLampProbeTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250/Body.Body"), TEXT("/Game/HimalayanTruckSim/Vehicles/Magirus290/Body.Body"), TEXT("/Game/HimalayanTruckSim/Vehicles/CT680/Body.Body"), TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250Dump/Body.Body"), TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250Mixer/Body.Body") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!TestNotNull(Path, Mesh)) continue;
		const FBox B = Mesh->GetBoundingBox();
		FString Slots;
		for (const FStaticMaterial& M : Mesh->GetStaticMaterials()) Slots += M.MaterialSlotName.ToString() + TEXT(" ");
		AddInfo(FString::Printf(TEXT("%s bounds min %s max %s slots: %s"), Path, *B.Min.ToString(), *B.Max.ToString(), *Slots));
		for (const FLensCluster& G : HtsLensClusters(*Mesh, 6.0))
		{
			if (G.Area < 20.0) continue; // under 20 cm2: a screw head, not a lamp
			const FVector At = G.Sum / G.Area, Nn = G.Normal.GetSafeNormal();
			AddInfo(FString::Printf(TEXT("  lens %.0f cm2 at (%.1f, %.1f, %.1f) size (%.0f, %.0f, %.0f) facing (%.2f, %.2f, %.2f)"), G.Area, At.X, At.Y, At.Z,
				G.Box.GetSize().X, G.Box.GetSize().Y, G.Box.GetSize().Z, Nn.X, Nn.Y, Nn.Z));
		}
	}
	// the CT680 has no lamp material: its lenses may be glass or trim faces at the very front and back, at lamp height
	if (const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/HimalayanTruckSim/Vehicles/CT680/Body.Body")))
		for (const FBox& Region : { FBox(FVector(-200, 300, 40), FVector(200, 400, 200)), FBox(FVector(-200, -460, 40), FVector(200, -380, 200)) })
			for (const FLensCluster& G : HtsLensClusters(*Mesh, 4.0, { TEXT("Glass"), TEXT("Trim"), TEXT("Body") }, Region))
			{
				if (G.Area < 40.0) continue;
				const FVector At = G.Sum / G.Area;
				AddInfo(FString::Printf(TEXT("  CT680 face group %.0f cm2 at (%.1f, %.1f, %.1f) size (%.0f, %.0f, %.0f)"), G.Area, At.X, At.Y, At.Z, G.Box.GetSize().X, G.Box.GetSize().Y, G.Box.GetSize().Z));
			}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsLampLayoutTest, "Hts.Lamps.LayoutMatchesTheLenses", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsLampLayoutTest::RunTest(const FString&)
{
	// every lamp of the table sits on a lens of its truck's model (within 8 cm of a lens' centre), and the table's forward is the catalogue's
	// art_yaw (-90 for all of these: the model's +Y is the vehicle's nose)
	struct FCase { const char* Id; const TCHAR* Body; };
	for (const FCase& C : { FCase{ "heavy_yak", TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250/Body.Body") }, FCase{ "heavy_yak_dump", TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250Dump/Body.Body") },
		FCase{ "heavy_yak_tanker", TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250Tanker/Body.Body") }, FCase{ "heavy_yak_cement", TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250Cement/Body.Body") },
		FCase{ "heavy_yak_mixer", TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250Mixer/Body.Body") }, FCase{ "heavy_markhor", TEXT("/Game/HimalayanTruckSim/Vehicles/Magirus290/Body.Body") } })
	{
		Hts::LampLayout L;
		if (!TestTrue(FString::Printf(TEXT("%hs has a lamp layout"), C.Id), Hts::PlayerLampLayout(C.Id, L))) continue;
		TestTrue(FString::Printf(TEXT("%hs: forward is the catalogue's art_yaw -90"), C.Id), FVector(L.Forward[0], L.Forward[1], L.Forward[2]).Equals(FRotator(0.0, -90.0, 0.0).UnrotateVector(FVector::ForwardVector), 1e-6));
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, C.Body);
		if (!TestNotNull(C.Body, Mesh)) continue;
		TArray<FVector> Lenses;
		for (const FLensCluster& G : HtsLensClusters(*Mesh, 6.0)) if (G.Area >= 20.0) Lenses.Add(G.Sum / G.Area);
		const TPair<const TCHAR*, const double*> Lamps[] = { { TEXT("head L"), L.HeadL }, { TEXT("head R"), L.HeadR }, { TEXT("tail L"), L.TailL }, { TEXT("tail R"), L.TailR },
			{ TEXT("indicator FL"), L.IndFL }, { TEXT("indicator FR"), L.IndFR }, { TEXT("indicator RL"), L.IndRL }, { TEXT("indicator RR"), L.IndRR } };
		for (const TPair<const TCHAR*, const double*>& P : Lamps)
		{
			const FVector At(P.Value[0], P.Value[1], P.Value[2]);
			double Best = 1e9;
			for (const FVector& X : Lenses) Best = FMath::Min(Best, FVector::Dist(X, At));
			TestTrue(FString::Printf(TEXT("%hs %s at %s is on a lens of %s (nearest %.1f cm)"), C.Id, P.Key, *At.ToString(), C.Body, Best), Best <= 8.0);
		}
	}
	// the CT680 has no lamp material: its headlamps are flat lens faces among the glass, trim and body faces; its estimated rear lamps are at
	// least at the back end of the model
	Hts::LampLayout M;
	const UStaticMesh* Ct = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/HimalayanTruckSim/Vehicles/CT680/Body.Body"));
	if (TestTrue(TEXT("artic_monal has a lamp layout"), Hts::PlayerLampLayout("artic_monal", M)) && TestNotNull(TEXT("the CT680 body"), Ct))
	{
		const TArray<FLensCluster> Faces = HtsLensClusters(*Ct, 4.0, { TEXT("Glass"), TEXT("Trim"), TEXT("Body") }, FBox(FVector(-200, 300, 40), FVector(200, 400, 200)));
		for (const double* At : { M.HeadL, M.HeadR })
		{
			double Best = 1e9;
			for (const FLensCluster& G : Faces) if (G.Area >= 40.0) Best = FMath::Min(Best, FVector::Dist(G.Sum / G.Area, FVector(At[0], At[1], At[2])));
			TestTrue(FString::Printf(TEXT("artic_monal headlamp on its lens face (nearest %.1f cm)"), Best), Best <= 8.0);
		}
		const FBox B = Ct->GetBoundingBox();
		TestTrue(TEXT("artic_monal rear lamps at the back end"), M.TailL[1] < B.Min.Y + 10.0 && M.TailR[1] < B.Min.Y + 10.0);
	}
	return true;
}

namespace
{
	/** A scratch world with the Yak's body at the origin turned as the pawn turns it (art_yaw -90), carrying the lamps. */
	struct FHtsLampRig
	{
		UPackage* Package = nullptr;
		UWorld* World = nullptr;
		UStaticMeshComponent* Body = nullptr;
		UHtsVehicleLampsComponent* Lamps = nullptr;
		Hts::LampLayout Layout;

		bool Make(FAutomationTestBase& Test)
		{
			const FString Name = FString::Printf(TEXT("HtsLampTest_%s"), *FGuid::NewGuid().ToString());
			Package = CreatePackage(*(TEXT("/Temp/") + Name));
			World = UWorld::CreateWorld(EWorldType::Editor, false, FName(*Name), Package);
			if (!Test.TestNotNull(TEXT("a scratch world"), World)) return false;
			FActorSpawnParameters Params; Params.ObjectFlags = RF_Transient;
			AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator(0.0, -90.0, 0.0), Params);
			if (!Test.TestNotNull(TEXT("the body actor"), A)) return false;
			Body = A->GetStaticMeshComponent();
			Body->SetMobility(EComponentMobility::Movable);
			Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/HimalayanTruckSim/Vehicles/Kraz250/Body.Body")));
			if (!Test.TestTrue(TEXT("the Yak's layout"), Hts::PlayerLampLayout("heavy_yak", Layout))) return false;
			Lamps = NewObject<UHtsVehicleLampsComponent>(A, TEXT("Lamps"), RF_Transient);
			Lamps->Setup(Body, Layout);
			return true;
		}
		~FHtsLampRig()
		{
			if (World) { World->DestroyWorld(false); World->RemoveFromRoot(); }
			if (Package) Package->MarkAsGarbage();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsPlayerLampsTest, "Hts.Lamps.ThePlayersLampsBurnAtTheLenses", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsPlayerLampsTest::RunTest(const FString&)
{
	FHtsLampRig Rig;
	if (!Rig.Make(*this)) return false;
	UHtsVehicleLampsComponent& L = *Rig.Lamps;
	const FTransform BodyToWorld = Rig.Body->GetComponentTransform();
	const FVector Nose = FVector::ForwardVector; // the actor's yaw -90 turns the model's +Y to world +X

	// the two beam profiles: made, 256 x 256 half floats, a shape only (the light's intensity is the peak), the peaks those of the core
	for (const bool bMain : { false, true })
	{
		UTextureLightProfile* P = L.GetProfile(bMain);
		if (!TestNotNull(TEXT("a beam profile"), P)) return false;
		TestEqual(TEXT("profile size"), P->GetSizeX(), Hts::ProfileSize);
		TestEqual(TEXT("profile format"), P->GetPixelFormat(), PF_FloatRGBA);
		TestTrue(TEXT("a profile is a shape: its own brightness is unused"), P->Brightness <= 0.0f && P->TextureMultiplier == 1.0f);
		if (FApp::CanEverRender()) TestNotNull(TEXT("the profile has its texture resource"), P->GetResource()); // a headless run (-nullrhi) makes none
		TestTrue(TEXT("the profile carries its pixels"), P->GetPlatformData() && P->GetPlatformData()->Mips.Num() == 1);
		const double Want = bMain ? Hts::MainBeam().Candela : Hts::DippedBeam(1.192).Candela;
		TestTrue(FString::Printf(TEXT("beam peak %.0f cd (want about %.0f)"), L.GetBeamPeak(bMain), Want), FMath::IsNearlyEqual(L.GetBeamPeak(bMain), Want, Want * 0.02));
	}
	TestTrue(TEXT("the Yak's cut-off: R48 aim for a lamp over 1 m"), FMath::IsNearlyEqual(L.GetCutoffDownDeg(), Hts::DippedBeam(1.192).AimDownDeg, 1e-6));

	// made: two headlamps, two rear lights, four indicators, eight lenses with their mesh and material; all dark
	for (int32 I = 0; I < 2; ++I)
	{
		UPointLightComponent* H = L.GetHeadLight(I);
		if (!TestNotNull(TEXT("a headlamp light"), H)) return false;
		const double* At = I == 0 ? Rig.Layout.HeadL : Rig.Layout.HeadR;
		const FVector Lens = BodyToWorld.TransformPosition(FVector(At[0], At[1], At[2]));
		const FVector Off = H->GetComponentLocation() - Lens;
		TestTrue(FString::Printf(TEXT("headlamp %d stands just ahead of its lens (%.1f cm ahead, %.1f cm off)"), I, FVector::DotProduct(Off, Nose), FVector::VectorPlaneProject(Off, Nose).Size()),
			FVector::VectorPlaneProject(Off, Nose).Size() < 1.0 && FVector::DotProduct(Off, Nose) > 5.0);
		// the frame the profile is written for: the light's X straight down, its up axis along the nose
		TestTrue(TEXT("the headlamp light points straight down"), H->GetForwardVector().Equals(-FVector::UpVector, 1e-3));
		TestTrue(TEXT("its up axis runs along the nose"), H->GetUpVector().Equals(Nose, 1e-3));
		TestTrue(TEXT("headlamps cast shadows"), H->CastShadows);
		TestEqual(TEXT("in candela"), H->IntensityUnits, ELightUnits::Candelas);
		TestFalse(TEXT("dark at first"), H->IsVisible());
	}
	TestTrue(TEXT("the left headlamp is on the left (world -Y)"), L.GetHeadLight(0)->GetComponentLocation().Y < L.GetHeadLight(1)->GetComponentLocation().Y);
	for (int32 I = 0; I < 2; ++I)
	{
		USpotLightComponent* R = L.GetRearLight(I);
		if (!TestNotNull(TEXT("a rear light"), R)) return false;
		TestTrue(FString::Printf(TEXT("the rear light faces back and a little down (%s)"), *R->GetForwardVector().ToString()), R->GetForwardVector().X < -0.95 && R->GetForwardVector().Z < -0.1);
		TestFalse(TEXT("signal lights cast no shadow"), R->CastShadows);
	}
	TestTrue(TEXT("a front indicator faces forward"), L.GetIndicatorLight(0)->GetForwardVector().X > 0.95);
	TestTrue(TEXT("a rear indicator faces back"), L.GetIndicatorLight(2)->GetForwardVector().X < -0.95);
	for (int32 I = 0; I < 8; ++I)
	{
		UStaticMeshComponent* C = L.GetLens(I);
		if (!TestNotNull(TEXT("a lens"), C)) continue;
		TestNotNull(TEXT("the lens has its disc mesh"), C->GetStaticMesh().Get());
		TestNotNull(TEXT("the lens has its glowing material"), Cast<UMaterialInstanceDynamic>(C->GetMaterial(0)));
		TestFalse(TEXT("a lens is dark at first"), C->IsVisible());
		TestFalse(TEXT("a lens casts no shadow"), C->CastShadow);
	}

	// night: dipped beam, position lamps
	Hts::LampState S; S.bDipped = true; S.bPosition = true;
	L.SetState(S);
	for (int32 I = 0; I < 2; ++I)
	{
		UPointLightComponent* H = L.GetHeadLight(I);
		TestTrue(TEXT("dipped: on"), H->IsVisible());
		TestTrue(TEXT("dipped: the dipped profile"), H->IESTexture == L.GetProfile(false));
		TestEqual(TEXT("dipped: the beam's peak"), H->Intensity, static_cast<float>(L.GetBeamPeak(false)));
		TestTrue(TEXT("dipped: the profile shapes it, its own brightness is not used"), !H->bUseIESBrightness);
		TestEqual(TEXT("dipped: drawn to 1 lux"), H->AttenuationRadius, static_cast<float>(Hts::DippedBeam(1.192).RangeM * 100.0));
	}
	TestTrue(TEXT("position: the rear lamps glow"), L.GetRearLight(0)->IsVisible() && L.GetRearLight(1)->IsVisible());
	TestEqual(TEXT("position: 10 cd"), L.GetRearLight(0)->Intensity, static_cast<float>(Hts::SignalLampOf(Hts::SignalLampKind::Position).Candela));
	TestTrue(TEXT("position: a glow of at most 4 m"), L.GetRearLight(0)->AttenuationRadius <= 400.0f);
	TestTrue(TEXT("the rear lamps are behind the truck's middle"), L.GetRearLight(0)->GetComponentLocation().X < -300.0);
	{
		FLinearColor E;
		UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(L.GetLens(0)->GetMaterial(0));
		TestTrue(TEXT("the head lens glows"), L.GetLens(0)->IsVisible() && M && M->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveColor")), E));
		const double Nits = Hts::LensCandela(false, L.GetCutoffDownDeg()) / (PI * 0.25 * 0.14 * 0.14);
		TestTrue(FString::Printf(TEXT("the head lens shows the intensity seen from aside over its area (%.0f cd/m2, want %.0f)"), E.GetMax(), Nits), FMath::IsNearlyEqual(E.GetMax(), Nits, Nits * 0.01));
	}
	// main beam: the main profile, its peak, drawn further
	S.bMain = true; L.SetState(S);
	TestTrue(TEXT("main: the main profile"), L.GetHeadLight(0)->IESTexture == L.GetProfile(true));
	TestEqual(TEXT("main: the main peak"), L.GetHeadLight(0)->Intensity, static_cast<float>(L.GetBeamPeak(true)));
	TestTrue(TEXT("main: reaches further"), L.GetHeadLight(0)->AttenuationRadius > Hts::DippedBeam(1.192).RangeM * 100.0);
	// back to dipped: the dipped profile again
	S.bMain = false; L.SetState(S);
	TestTrue(TEXT("dipped again"), L.GetHeadLight(1)->IESTexture == L.GetProfile(false) && L.GetHeadLight(1)->Intensity == static_cast<float>(L.GetBeamPeak(false)));
	// braking: the stop lamps, stronger and a little further
	S.bStop = true; L.SetState(S);
	TestEqual(TEXT("stop: 130 cd"), L.GetRearLight(1)->Intensity, static_cast<float>(Hts::SignalLampOf(Hts::SignalLampKind::Stop).Candela));
	TestTrue(TEXT("stop: at most 6 m"), L.GetRearLight(1)->AttenuationRadius <= 600.0f && L.GetRearLight(1)->AttenuationRadius > 400.0f);
	// the left indicator lit: only the left two lights and lenses
	S.bIndicatorLeft = true; L.SetState(S);
	TestTrue(TEXT("left indicators lit"), L.GetIndicatorLight(0)->IsVisible() && L.GetIndicatorLight(2)->IsVisible() && L.GetLens(4)->IsVisible() && L.GetLens(6)->IsVisible());
	TestTrue(TEXT("right indicators dark"), !L.GetIndicatorLight(1)->IsVisible() && !L.GetIndicatorLight(3)->IsVisible() && !L.GetLens(5)->IsVisible() && !L.GetLens(7)->IsVisible());
	TestTrue(TEXT("the front left indicator is at the front left"), L.GetIndicatorLight(0)->GetComponentLocation().X > 300.0 && L.GetIndicatorLight(0)->GetComponentLocation().Y < 0.0);
	// day: all dark again
	L.SetState(Hts::LampState());
	for (int32 I = 0; I < 2; ++I) TestFalse(TEXT("day: headlamp dark"), L.GetHeadLight(I)->IsVisible());
	for (int32 I = 0; I < 8; ++I) TestFalse(TEXT("day: lens dark"), L.GetLens(I)->IsVisible());
	TestFalse(TEXT("day: rear dark"), L.GetRearLight(0)->IsVisible());
	// the lamps sway with the body: move the body, the lamps follow
	const FVector Before = L.GetHeadLight(0)->GetComponentLocation();
	Rig.Body->SetWorldLocation(FVector(0.0, 0.0, 50.0));
	TestTrue(TEXT("the lamps move with the body"), FMath::IsNearlyEqual((L.GetHeadLight(0)->GetComponentLocation() - Before).Z, 50.0, 0.01));
	// a second Setup changes nothing (no doubled lights); a state before Setup and a Setup without a body do not crash
	const int32 Children = L.GetNumChildrenComponents();
	L.Setup(Rig.Body, Rig.Layout);
	TestEqual(TEXT("Setup twice makes nothing new"), L.GetNumChildrenComponents(), Children);
	UHtsVehicleLampsComponent* Loose = NewObject<UHtsVehicleLampsComponent>(Rig.Body->GetOwner(), NAME_None, RF_Transient);
	Loose->SetState(S);
	Loose->Setup(nullptr, Rig.Layout);
	TestNull(TEXT("no body: no lights"), Loose->GetHeadLight(0));
	return true;
}

#endif
