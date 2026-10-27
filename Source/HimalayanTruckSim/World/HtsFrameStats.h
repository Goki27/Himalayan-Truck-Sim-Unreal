// UHtsFrameStatsSubsystem: frame times of a recorded run (not in a shipping build). {"frame_log": "<file>", "frame_from": 5, "frame_to": 20} in Data/Generated/ue_drive_args.json: from `frame_from` to
// `frame_to` real seconds after the world began play every frame's time is kept, then one summary line goes to the log and the file: frames, game thread delta ms (mean, p50, p95, p99, max), and the mean game /
// render / GPU thread ms of the engine's own stat unit counters. Made for the before / after of the forest (Docs/HTS_WORLDGEN_PLUGIN.md I129): same spot, same camera, same seconds.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HtsFrameStats.generated.h"

namespace HtsFrameStats
{
	struct FSummary
	{
		int32 Frames = 0;
		double MeanMs = 0.0, P50Ms = 0.0, P95Ms = 0.0, P99Ms = 0.0, MaxMs = 0.0;
	};

	/** Mean, median, 95th, 99th percentile (nearest rank) and maximum of frame times in ms. Values that are not finite or are negative are left out (a hitch of the clock must not poison the run). */
	HIMALAYANTRUCKSIM_API FSummary Summarise(const TArray<double>& Ms);
}

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsFrameStatsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bActive; }
	virtual TStatId GetStatId() const override;

private:
	bool bActive = false;
	bool bDone = false;
	FString File;
	double From = 5.0, To = 20.0, BeginReal = 0.0;
	TArray<double> Ms;
	double GameSum = 0.0, RenderSum = 0.0, GpuSum = 0.0;
	void Finish();
};
