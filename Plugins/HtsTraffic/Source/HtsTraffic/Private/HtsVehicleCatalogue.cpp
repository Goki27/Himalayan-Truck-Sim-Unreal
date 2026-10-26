#include "HtsVehicleCatalogue.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** "/Game/.../Body" -> "/Game/.../Body.Body": a soft object path needs the asset name repeated, the catalogue's own package path does not carry it. */
	FSoftObjectPath ToObjectPath(const FString& PackagePath)
	{
		return FSoftObjectPath(PackagePath + TEXT(".") + FPackageName::GetShortName(PackagePath));
	}

	/** The "vehicles" array of a catalogue text, null (logged) when it does not parse. */
	TSharedPtr<FJsonObject> ParseCatalogue(const FString& Text, const FString& Where)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: %s did not parse as JSON"), *Where);
			return nullptr;
		}
		if (!Root->HasTypedField<EJson::Array>(TEXT("vehicles")))
		{
			UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: %s has no \"vehicles\" array"), *Where);
			return nullptr;
		}
		return Root;
	}

	/** One catalogue entry as a part; false (logged) without a body or with a malformed wheel. */
	bool ReadPart(const FJsonObject& Obj, const FString& Id, FHtsCataloguePart& Part)
	{
		FString Body, ArtDir;
		const TArray<TSharedPtr<FJsonValue>>* Wheels = nullptr;
		if (!Obj.TryGetStringField(TEXT("body"), Body) || !Obj.TryGetStringField(TEXT("art_dir"), ArtDir) ||
			!Obj.TryGetArrayField(TEXT("wheels"), Wheels) || !Wheels || Wheels->Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: catalogue entry %s has no body or no wheels, skipped"), *Id);
			return false;
		}
		Part.Id = Id;
		Part.Body = TSoftObjectPtr<UStaticMesh>(ToObjectPath(Body));
		for (const TSharedPtr<FJsonValue>& WheelVal : *Wheels)
		{
			const TSharedPtr<FJsonObject>* WheelObj;
			FString MeshName;
			const TArray<TSharedPtr<FJsonValue>>* Hub = nullptr;
			if (!WheelVal->TryGetObject(WheelObj) || !(*WheelObj)->TryGetStringField(TEXT("mesh"), MeshName) ||
				!(*WheelObj)->TryGetArrayField(TEXT("hub"), Hub) || !Hub || Hub->Num() != 3)
			{
				UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: catalogue entry %s has a malformed wheel, skipped"), *Id);
				return false;
			}
			Part.WheelMeshes.Add(TSoftObjectPtr<UStaticMesh>(ToObjectPath(ArtDir + MeshName)));
			Part.HubsM.Add(FVector((*Hub)[0]->AsNumber(), (*Hub)[1]->AsNumber(), (*Hub)[2]->AsNumber()));
		}
		Obj.TryGetStringField(TEXT("role"), Part.Role);
		Obj.TryGetStringField(TEXT("traffic_role"), Part.TrafficRole);
		Obj.TryGetNumberField(TEXT("traffic_weight"), Part.Weight);
		return true;
	}

	bool PackageExists(const TSoftObjectPtr<UStaticMesh>& Mesh)
	{
		return FPackageName::DoesPackageExist(Mesh.ToSoftObjectPath().GetLongPackageName());
	}

	/** The parts of every entry Want accepts (it is given the entry and its id). */
	template <class FWant>
	TMap<FString, FHtsCataloguePart> ReadParts(const FString* Json, FWant&& Want)
	{
		TMap<FString, FHtsCataloguePart> Out;
		const FString Path = FPaths::ProjectDir() / TEXT("Data/Vehicles/catalogue.json");
		FString Text;
		if (Json) Text = *Json;
		else if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: could not read %s"), *Path);
			return Out;
		}
		const TSharedPtr<FJsonObject> Root = ParseCatalogue(Text, Json ? FString(TEXT("the given catalogue text")) : Path);
		if (!Root) return Out;
		for (const TSharedPtr<FJsonValue>& Entry : Root->GetArrayField(TEXT("vehicles")))
		{
			const TSharedPtr<FJsonObject>* Obj;
			FString Id;
			if (!Entry.IsValid() || !Entry->TryGetObject(Obj) || !(*Obj)->TryGetStringField(TEXT("id"), Id) || !Want(**Obj, Id)) continue;
			FHtsCataloguePart Part;
			if (ReadPart(**Obj, Id, Part)) Out.Add(Id, Part);
		}
		return Out;
	}
}

TMap<FString, FHtsCataloguePart> HtsVehicleCatalogue::LoadParts(const TArray<FString>& WantedIds)
{
	return ReadParts(nullptr, [&](const FJsonObject&, const FString& Id) { return WantedIds.Contains(Id); });
}

TMap<FString, FHtsCataloguePart> HtsVehicleCatalogue::LoadTrafficParts(const FString* Json, bool bCheckAssets)
{
	TMap<FString, FHtsCataloguePart> Parts = ReadParts(Json, [](const FJsonObject& Obj, const FString&) { FString Role; return Obj.TryGetStringField(TEXT("traffic_role"), Role) && !Role.IsEmpty(); });
	ApplyWheelRigs(Parts);
	if (!bCheckAssets) return Parts;
	for (auto It = Parts.CreateIterator(); It; ++It)
	{
		bool bAll = PackageExists(It.Value().Body);
		for (const TSoftObjectPtr<UStaticMesh>& W : It.Value().WheelMeshes) bAll = bAll && PackageExists(W);
		if (bAll) continue;
		UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: catalogue traffic model %s has a body or wheel mesh that does not exist, left out"), *It.Key());
		It.RemoveCurrent();
	}
	return Parts;
}

namespace
{
	bool ParseAxis(const FString& S, FVector& Out)
	{
		if (S == TEXT("+Y")) Out = FVector(0.0, 1.0, 0.0);
		else if (S == TEXT("-Y")) Out = FVector(0.0, -1.0, 0.0);
		else if (S == TEXT("+X")) Out = FVector(1.0, 0.0, 0.0);
		else if (S == TEXT("-X")) Out = FVector(-1.0, 0.0, 0.0);
		else return false;
		return true;
	}

	/** One record of the rigs file laid over Rig: only the fields it has. */
	void Overlay(const FJsonObject& O, const FString& Where, FHtsWheelRig& Rig)
	{
		FString Axis;
		if (O.TryGetStringField(TEXT("spin_axis"), Axis) && !ParseAxis(Axis, Rig.SpinAxis))
			UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: traffic_wheel_rigs.json %s: spin_axis \"%s\" is none of +Y -Y +X -X, kept"), *Where, *Axis);
		double N = 0.0;
		if (O.TryGetNumberField(TEXT("max_steer_deg"), N) && FMath::IsFinite(N)) Rig.MaxSteerDeg = static_cast<float>(FMath::Clamp(N, 0.0, 60.0));
		if (O.TryGetNumberField(TEXT("travel_m"), N) && FMath::IsFinite(N)) Rig.TravelM = static_cast<float>(FMath::Clamp(N, 0.0, 0.5));
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.TryGetArrayField(TEXT("front"), A))
		{
			Rig.Front.Reset();
			for (const TSharedPtr<FJsonValue>& V : *A) Rig.Front.Add(static_cast<int32>(V->AsNumber()));
		}
		if (O.TryGetArrayField(TEXT("radius_m"), A))
		{
			Rig.RadiusM.Reset();
			for (const TSharedPtr<FJsonValue>& V : *A) Rig.RadiusM.Add(static_cast<float>(V->AsNumber()));
		}
	}
}

void HtsVehicleCatalogue::ApplyWheelRigs(TMap<FString, FHtsCataloguePart>& Parts, const FString* RigsJson)
{
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Vehicles/traffic_wheel_rigs.json");
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (RigsJson) Text = *RigsJson;
	else if (!FFileHelper::LoadFileToString(Text, *Path)) UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: no %s, built-in wheel defaults for every model"), *Path);
	if (!Text.IsEmpty() && (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()))
	{
		UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: traffic_wheel_rigs.json did not parse, built-in wheel defaults for every model"));
		Root.Reset();
	}
	const TSharedPtr<FJsonObject>* Defaults = nullptr;
	const TSharedPtr<FJsonObject>* Models = nullptr;
	if (Root) { Root->TryGetObjectField(TEXT("defaults"), Defaults); Root->TryGetObjectField(TEXT("models"), Models); }
	for (TPair<FString, FHtsCataloguePart>& P : Parts)
	{
		FHtsWheelRig Rig;
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (Defaults && (*Defaults)->TryGetObjectField(TEXT("*"), O)) Overlay(**O, TEXT("defaults *"), Rig);
		if (Defaults && (*Defaults)->TryGetObjectField(P.Value.TrafficRole, O)) Overlay(**O, TEXT("defaults ") + P.Value.TrafficRole, Rig);
		if (Models && (*Models)->TryGetObjectField(P.Key, O)) Overlay(**O, P.Key, Rig);
		P.Value.Rig = Rig;
	}
}
