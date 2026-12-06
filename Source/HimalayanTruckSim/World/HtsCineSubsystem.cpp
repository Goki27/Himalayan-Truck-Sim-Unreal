#include "World/HtsCineSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsCine, Log, All);

bool UHtsCineSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
#endif
}

bool UHtsCineSubsystem::Play(const FString& Name)
{
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC) return false;
	FString Text;
	const FString File = FPaths::ProjectDir() / TEXT("Data/Trailer") / (Name + TEXT(".json"));
	if (!FFileHelper::LoadFileToString(Text, *File)) { UE_LOG(LogHtsCine, Warning, TEXT("no path file %s"), *File); return false; }
	HtsCine::Path P; std::string Why;
	if (!HtsCine::Load(std::string(TCHAR_TO_UTF8(*Text)), P, Why)) { UE_LOG(LogHtsCine, Warning, TEXT("%s: %s"), *File, UTF8_TO_TCHAR(Why.c_str())); return false; }
	Stop();
	Path = MoveTemp(P);
	Clock = 0.0;
	if (!Camera)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = W->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
	}
	if (!Camera) return false;
	PrevTarget = PC->GetViewTarget();
	if (Path.bHideHud && PC->GetHUD()) { bHudWas = PC->GetHUD()->bShowHUD; PC->GetHUD()->bShowHUD = false; bHidHud = true; }
	bPlaying = true;
	PC->SetViewTarget(Camera);
	Tick(0.f);
	UE_LOG(LogHtsCine, Log, TEXT("playing %s (%.1f s)"), *Name, Path.Duration());
	return true;
}

void UHtsCineSubsystem::Stop()
{
	if (!bPlaying) return;
	bPlaying = false;
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (PC)
	{
		if (PrevTarget.IsValid()) PC->SetViewTarget(PrevTarget.Get());
		if (bHidHud && PC->GetHUD()) PC->GetHUD()->bShowHUD = bHudWas;
	}
	bHidHud = false;
}

void UHtsCineSubsystem::Tick(float DeltaTime)
{
	if (!bPlaying || !Camera) return;
	Clock += DeltaTime;
	UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const HtsCine::Pose S = Path.Sample(Clock);
	FVector Loc(S.X, S.Y, S.Z);
	double Yaw = S.Yaw;
	if (Path.bTruckFrame)
	{
		if (!Pawn) { Stop(); return; }
		const FRotator R(0.0, Pawn->GetActorRotation().Yaw, 0.0);
		Loc = Pawn->GetActorLocation() / 100.0 + R.RotateVector(FVector(S.X, S.Y, S.Z));
		Yaw += R.Yaw;
	}
	Camera->SetActorLocationAndRotation(Loc * 100.0, FRotator(S.Pitch, Yaw, 0.0));
	if (UCameraComponent* C = Camera->GetCameraComponent()) C->SetFieldOfView(static_cast<float>(S.Fov));
	if (Clock > Path.Duration() + 0.05) { UE_LOG(LogHtsCine, Log, TEXT("path finished")); Stop(); }
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs GCinePlay(TEXT("hts.Cine.Play"), TEXT("hts.Cine.Play <name of Data/Trailer/<name>.json>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (World && Args.Num() >= 1) if (UHtsCineSubsystem* S = World->GetSubsystem<UHtsCineSubsystem>()) S->Play(Args[0]);
}));
static FAutoConsoleCommandWithWorld GCineStop(TEXT("hts.Cine.Stop"), TEXT("Stops the camera path."), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (World) if (UHtsCineSubsystem* S = World->GetSubsystem<UHtsCineSubsystem>()) S->Stop();
}));
#endif
