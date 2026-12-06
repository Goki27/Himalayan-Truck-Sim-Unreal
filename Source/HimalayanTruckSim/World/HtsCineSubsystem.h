// Plays a camera path of Data/Trailer/<name>.json (World/Core/HtsCinePath.h) for trailer shots: `hts.Cine.Play <name>` / `hts.Cine.Stop`. Not in Shipping.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/Core/HtsCinePath.h"
#include "HtsCineSubsystem.generated.h"

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsCineSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bPlaying; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsCineSubsystem, STATGROUP_Tickables); }
	bool Play(const FString& Name);
	void Stop();
	bool IsPlaying() const { return bPlaying; }

private:
	HtsCine::Path Path;
	double Clock = 0.0;
	bool bPlaying = false, bHidHud = false, bHudWas = true;
	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	TWeakObjectPtr<AActor> PrevTarget;
};
