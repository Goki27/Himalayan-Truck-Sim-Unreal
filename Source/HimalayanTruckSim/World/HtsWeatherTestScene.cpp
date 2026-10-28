// A small synthetic scene for looking at the sky and the weather without the Kumaon level (a "sky lab"): a road with the weather surface material, a green plain, hills round the horizon, a few trees, a truck-sized box
// with two headlights and a camera. Console (not in a shipping build):
//   hts.wx.testscene                 build it (once), put the view on its camera
//   hts.wx.cam <height m> <pitch deg> <yaw deg> [fov deg] [altitude real m]   move the camera (yaw 0 = east, 90 = south, 180 = west)
// The ground stands at a real altitude of 1,200 m (game height 120 m) so that the snow line, the cloud base and the road bands of the weather system see a hill road. Used by the headless screenshots
// (claude_temp/scripts/wx_headless_shots.sh) and by anybody who wants to check a sky in an empty map.
#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HtsVehicleLampsComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const FName CameraTag(TEXT("HtsWeatherLabCamera"));
	const FName SceneTag(TEXT("HtsWeatherLab"));
	constexpr float GroundZ = 12000.f;   // cm: 120 m game = 1,200 m real with the 1:10 squeeze

	UStaticMesh* Mesh(const TCHAR* Name) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name)); }

	AStaticMeshActor* Spawn(UWorld* W, UStaticMesh* M, const FVector& Where, const FVector& Scale, const FRotator& Rot, UMaterialInterface* Mat, const FLinearColor* Tint)
	{
		if (!M) return nullptr;
		AStaticMeshActor* A = W->SpawnActor<AStaticMeshActor>(Where, Rot);
		if (!A) return nullptr;
		A->Tags.Add(SceneTag);
		UStaticMeshComponent* C = A->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(M);
		C->SetWorldScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Mat)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Mat, A);
			if (Tint) D->SetVectorParameterValue(TEXT("Color"), *Tint);
			C->SetMaterial(0, D);
		}
		return A;
	}

	void SetCamera(UWorld* W, float HeightM, float PitchDeg, float YawDeg, float Fov, float AltitudeRealM, float XM = -18.f, float YM = 0.f)
	{
		for (TActorIterator<ACameraActor> It(W); It; ++It)
		{
			if (!It->ActorHasTag(CameraTag)) continue;
			const float Z = static_cast<float>(AltitudeRealM * 0.1 * 100.0) + HeightM * 100.f;   // real altitude / 10 = game metres
			It->SetActorLocation(FVector(XM * 100.f, YM * 100.f, Z));
			It->SetActorRotation(FRotator(PitchDeg, YawDeg, 0.f));
			It->GetCameraComponent()->SetFieldOfView(Fov);
			It->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}

	void BuildScene(UWorld* W)
	{
		if (!W) return;
		for (TActorIterator<AActor> It(W); It; ++It) if (It->ActorHasTag(SceneTag)) return;   // already there
		UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Weather/M_HTS_WeatherSurfaceTestGround.M_HTS_WeatherSurfaceTestGround"));
		UMaterialInterface* Road = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Weather/M_HTS_WeatherSurfaceTest.M_HTS_WeatherSurfaceTest"));
		const FLinearColor Green(0.05f, 0.11f, 0.03f), Rock(0.12f, 0.1f, 0.09f), Tree(0.02f, 0.07f, 0.02f), Body(0.55f, 0.1f, 0.05f);
		UStaticMesh* Plane = Mesh(TEXT("Plane"));
		UStaticMesh* Sphere = Mesh(TEXT("Sphere"));
		UStaticMesh* Cone = Mesh(TEXT("Cone"));
		UStaticMesh* Cube = Mesh(TEXT("Cube"));

		Spawn(W, Plane, FVector(0, 0, GroundZ - 5.f), FVector(4000.f, 4000.f, 1.f), FRotator::ZeroRotator, Plain ? Plain : Basic, Plain ? nullptr : &Green);                          // 4 km of plain
		Spawn(W, Plane, FVector(0, 0, GroundZ), FVector(1200.f, 0.75f, 1.f), FRotator::ZeroRotator, Road ? Road : Basic, nullptr);                  // the road: 1.2 km x 7.5 m
		for (int32 K = 0; K < 14; ++K)                                                                                                              // hills round the horizon, 2-6 km away
		{
			const float A = FMath::DegreesToRadians(K * (360.f / 14.f) + 11.f), R = 200000.f + 180000.f * ((K * 7) % 5) / 4.f;
			const float W2 = 120000.f + 60000.f * ((K * 3) % 4), H = 22000.f + 14000.f * ((K * 5) % 4);
			Spawn(W, Sphere, FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, GroundZ - 3000.f), FVector(W2 / 100.f, W2 / 100.f, H / 50.f), FRotator::ZeroRotator, Basic, &Rock);
		}
		for (int32 K = 0; K < 60; ++K)                                                                                                              // trees along the road, a few metres off the edge
		{
			const float X = -60000.f + 2000.f * K, Side = (K % 2) ? 1.f : -1.f, Off = 700.f + 350.f * ((K * 13) % 7);
			Spawn(W, Cone, FVector(X, Side * Off, GroundZ + 600.f), FVector(4.f, 4.f, 12.f), FRotator::ZeroRotator, Basic, &Tree);
		}
		// a truck-sized box and its headlights
		Spawn(W, Cube, FVector(0, 200.f, GroundZ + 175.f), FVector(8.f, 2.5f, 3.5f), FRotator::ZeroRotator, Basic, &Body);
		for (float Side : { -90.f, 90.f })
		{
			ASpotLight* L = W->SpawnActor<ASpotLight>(FVector(405.f, 200.f + Side, GroundZ + 90.f), FRotator(-2.f, 0.f, 0.f));
			if (!L) continue;
			L->Tags.Add(SceneTag);
			USpotLightComponent* S = Cast<USpotLightComponent>(L->GetLightComponent());
			S->SetMobility(EComponentMobility::Movable);
			S->SetIntensityUnits(ELightUnits::Candelas);
			S->SetIntensity(60000.f);
			S->SetOuterConeAngle(32.f);
			S->SetInnerConeAngle(8.f);
			S->SetAttenuationRadius(12000.f);
		}
		ACameraActor* Cam = W->SpawnActor<ACameraActor>(FVector(-1800.f, 0.f, GroundZ + 150.f), FRotator(2.f, 0.f, 0.f));
		if (Cam)
		{
			Cam->Tags.Add(SceneTag);
			Cam->Tags.Add(CameraTag);
			SetCamera(W, 1.6f, 4.f, 0.f, 70.f, 1200.f);
			if (APlayerController* PC = W->GetFirstPlayerController()) PC->SetViewTarget(Cam);
		}
		UE_LOG(LogTemp, Log, TEXT("hts.wx.testscene: built (ground at real altitude 1,200 m)"));
	}

	/** The player's real lamp component (UHtsVehicleLampsComponent, what the pawn uses) on the lab truck instead of the two lab spot lights: to see its beams on the road at night. */
	void BuildLamps(UWorld* W)
	{
		if (!W) return;
		for (TActorIterator<ASpotLight> It(W); It; ++It) if (It->ActorHasTag(SceneTag)) It->Destroy();
		AStaticMeshActor* Body = Spawn(W, Mesh(TEXT("Cube")), FVector(0, 200.f, GroundZ), FVector(1.f), FRotator::ZeroRotator, nullptr, nullptr);   // unscaled parent at ground level: lamp positions are metres above the road
		if (!Body) return;
		Body->GetStaticMeshComponent()->SetVisibility(false);
		Hts::LampLayout L;
		auto Put = [](double* P, double X, double Y, double Z) { P[0] = X; P[1] = Y; P[2] = Z; };
		Put(L.HeadL, 400, -90, 105); Put(L.HeadR, 400, 90, 105); Put(L.TailL, -400, -90, 110); Put(L.TailR, -400, 90, 110);
		Put(L.IndFL, 400, -110, 95); Put(L.IndFR, 400, 110, 95); Put(L.IndRL, -400, -110, 100); Put(L.IndRR, -400, 110, 100);
		L.HeadLensCm = 18; L.TailLensCm = 10; L.IndicatorLensCm = 8;
		UHtsVehicleLampsComponent* Lamps = NewObject<UHtsVehicleLampsComponent>(Body, TEXT("Lamps"));
		Lamps->Setup(Body->GetStaticMeshComponent(), L);
		Hts::LampState S;
		S.bDipped = true; S.bPosition = true;
		Lamps->SetState(S);
		UE_LOG(LogTemp, Log, TEXT("hts.wx.lamps: the player's lamp component is on the lab truck, dipped beam on"));
	}

	FAutoConsoleCommandWithWorldAndArgs GTestLamps(TEXT("hts.wx.lamps"), TEXT("hts.wx.lamps: put the player's lamp component (dipped beam on) on the lab truck in place of the lab spot lights"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { BuildLamps(World); }));

	FAutoConsoleCommandWithWorldAndArgs GTestScene(TEXT("hts.wx.testscene"), TEXT("hts.wx.testscene: build a small test scene (road, plain, hills, trees, a truck-sized box with headlights, a camera) to look at the sky and the weather in an empty map"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { BuildScene(World); }));

	FAutoConsoleCommandWithWorldAndArgs GTestCam(TEXT("hts.wx.cam"), TEXT("hts.wx.cam <height m> <pitch deg> <yaw deg> [fov deg] [real altitude m] [x m] [y m]: move the test scene's camera (yaw 0 = east, 90 = south, 180 = west)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (World && Args.Num() >= 3) SetCamera(World, FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Args.Num() > 3 ? FCString::Atof(*Args[3]) : 70.f, Args.Num() > 4 ? FCString::Atof(*Args[4]) : 1200.f, Args.Num() > 5 ? FCString::Atof(*Args[5]) : -18.f, Args.Num() > 6 ? FCString::Atof(*Args[6]) : 0.f);
		}));
}

#endif
