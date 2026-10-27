#include "World/HtsFrameStats.h"

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsFrameStats, Log, All);

HtsFrameStats::FSummary HtsFrameStats::Summarise(const TArray<double>& InMs)
{
	TArray<double> V;
	V.Reserve(InMs.Num());
	for (const double X : InMs) if (FMath::IsFinite(X) && X >= 0.0) V.Add(X);
	FSummary S;
	S.Frames = V.Num();
	if (V.IsEmpty()) return S;
	V.Sort();
	double Sum = 0.0;
	for (const double X : V) Sum += X;
	auto Rank = [&V](double P) { return V[FMath::Clamp(FMath::CeilToInt(P * V.Num()) - 1, 0, V.Num() - 1)]; };      // nearest rank: the smallest value with at least P of the frames at or below it
	S.MeanMs = Sum / V.Num();
	S.P50Ms = Rank(0.50);
	S.P95Ms = Rank(0.95);
	S.P99Ms = Rank(0.99);
	S.MaxMs = V.Last();
	return S;
}

bool UHtsFrameStatsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
#endif
}

TStatId UHtsFrameStatsSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsFrameStatsSubsystem, STATGROUP_Tickables); }

void UHtsFrameStatsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
#if !UE_BUILD_SHIPPING
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json")))) return;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	if (!Root->TryGetStringField(TEXT("frame_log"), File) || File.IsEmpty()) return;
	double F = 5.0, T = 20.0;
	Root->TryGetNumberField(TEXT("frame_from"), F);
	Root->TryGetNumberField(TEXT("frame_to"), T);
	if (!FMath::IsFinite(F) || !FMath::IsFinite(T) || F < 0.0 || T <= F || T - F > 600.0) { UE_LOG(LogHtsFrameStats, Warning, TEXT("frame_from %g / frame_to %g are not a window of 0 to 600 s: using 5 to 20"), F, T); F = 5.0; T = 20.0; }
	From = F; To = T;
	BeginReal = FPlatformTime::Seconds();
	bActive = true;
	UE_LOG(LogHtsFrameStats, Log, TEXT("frame stats: %.1f to %.1f s after begin play into %s"), From, To, *File);
#endif
}

void UHtsFrameStatsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bActive || bDone) return;
	const double Now = FPlatformTime::Seconds() - BeginReal;
	if (Now < From) return;
	if (Now >= To) { Finish(); return; }
	Ms.Add(FApp::GetDeltaTime() * 1000.0);
	GameSum += FPlatformTime::ToMilliseconds(GGameThreadTime);
	RenderSum += FPlatformTime::ToMilliseconds(GRenderThreadTime);
}

void UHtsFrameStatsSubsystem::Finish()
{
	bDone = true;
	bActive = false;
	const HtsFrameStats::FSummary S = HtsFrameStats::Summarise(Ms);
	const double N = FMath::Max(1, Ms.Num());
	const FString Line = FString::Printf(TEXT("FRAMESTATS frames=%d window=%.0f-%.0fs delta_ms mean=%.2f p50=%.2f p95=%.2f p99=%.2f max=%.2f game_thread_ms=%.2f render_thread_ms=%.2f fps=%.1f\n"),
		S.Frames, From, To, S.MeanMs, S.P50Ms, S.P95Ms, S.P99Ms, S.MaxMs, GameSum / N, RenderSum / N, S.MeanMs > 0.0 ? 1000.0 / S.MeanMs : 0.0);
	UE_LOG(LogHtsFrameStats, Log, TEXT("%s"), *Line.TrimEnd());
	if (!FFileHelper::SaveStringToFile(Line, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) UE_LOG(LogHtsFrameStats, Warning, TEXT("cannot write %s"), *File);
}
