#include "World/HtsVillageTier.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarVillageQuality(TEXT("hts.VillageQuality"), -1,
		TEXT("Quality tier of the villages: -1 follows sg.ViewDistanceQuality (0 low .. 3 epic); 0 core buildings only; 1 core and fill; 2 and more all three tiers (core, fill, detail)."), ECVF_Scalability);

	TSet<UHtsVillageTierHISM*>& Live()
	{
		static TSet<UHtsVillageTierHISM*> Set;
		return Set;
	}

	void SinkChanged()
	{
		static int32 Last = -2;
		const int32 Now = UHtsVillageTierHISM::CurrentQuality();
		if (Now == Last) return;
		Last = Now;
		UHtsVillageTierHISM::ApplyAll();
	}

	FAutoConsoleVariableSink GVillageSink(FConsoleCommandDelegate::CreateStatic(&SinkChanged));
}

int32 UHtsVillageTierHISM::CurrentQuality()
{
	const int32 V = CVarVillageQuality.GetValueOnAnyThread();
	if (V >= 0) return V;
	static IConsoleVariable* View = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ViewDistanceQuality"));
	return View ? View->GetInt() : 3;
}

void UHtsVillageTierHISM::Apply()
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;                         // the editor shows every tier
	const int32 Q = CurrentQuality();
	const bool bShown = Tier <= 0 || (Tier == 1 && Q >= 1) || (Tier >= 2 && Q >= 2);
	SetVisibility(bShown);
	SetHiddenInGame(!bShown);
}

void UHtsVillageTierHISM::OnRegister()
{
	Super::OnRegister();
	Live().Add(this);
	Apply();
}

void UHtsVillageTierHISM::OnUnregister()
{
	Live().Remove(this);
	Super::OnUnregister();
}

void UHtsVillageTierHISM::ApplyAll()
{
	for (UHtsVillageTierHISM* C : Live()) { if (IsValid(C)) C->Apply(); }
}
