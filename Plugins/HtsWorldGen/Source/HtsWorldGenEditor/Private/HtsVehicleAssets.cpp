#include "HtsVehicleAssets.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/EnumProperty.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UnrealType.h"

namespace
{
	using FJsonObjectPtr = TSharedPtr<FJsonObject>;
	using FJsonValuePtr = TSharedPtr<FJsonValue>;

	/** "/Game/A/B" -> "/Game/A/B.B": the object path a soft pointer needs. */
	FString ObjectPath(const FString& PackagePath) { return PackagePath + TEXT(".") + FPackageName::GetShortName(PackagePath); }

	bool IsNumber(const FJsonValuePtr& V, double& Out) { return V.IsValid() && V->Type == EJson::Number && V->TryGetNumber(Out) && FMath::IsFinite(Out); }

	bool SetValue(FProperty* P, void* Ptr, const FJsonValuePtr& V, const FString& Where, FString& Err);

	/** The JSON object's keys are property names of the struct (or class) at Container; a key without a property is an error. Keys starting with '_' are notes (the Unity numbers) and are skipped when bSkipNotes. */
	bool SetObjectProps(const UStruct* Struct, void* Container, const FJsonObjectPtr& Json, const FString& Where, bool bSkipNotes, FString& Err)
	{
		for (const TPair<FString, FJsonValuePtr>& Field : Json->Values)
		{
			if (bSkipNotes && Field.Key.StartsWith(TEXT("_"))) continue;
			FProperty* P = FindFProperty<FProperty>(Struct, FName(*Field.Key));
			if (!P) { Err = FString::Printf(TEXT("%s: '%s' is not a property of %s"), *Where, *Field.Key, *Struct->GetName()); return false; }
			if (!SetValue(P, P->ContainerPtrToValuePtr<void>(Container), Field.Value, Where + TEXT(".") + Field.Key, Err)) return false;
		}
		return true;
	}

	bool SetValue(FProperty* P, void* Ptr, const FJsonValuePtr& V, const FString& Where, FString& Err)
	{
		const auto Bad = [&](const TCHAR* Want) { Err = FString::Printf(TEXT("%s: needs %s"), *Where, Want); return false; };
		if (!V.IsValid()) return Bad(TEXT("a value"));
		double D = 0.0; FString S;
		if (const FBoolProperty* B = CastField<FBoolProperty>(P))
		{
			if (V->Type != EJson::Boolean) return Bad(TEXT("true or false"));
			B->SetPropertyValue(Ptr, V->AsBool()); return true;
		}
		if (const FEnumProperty* E = CastField<FEnumProperty>(P))
		{
			if (V->Type != EJson::String || !V->TryGetString(S)) return Bad(TEXT("the name of an enum value"));
			const int64 Value = E->GetEnum()->GetValueByNameString(S);
			if (Value == INDEX_NONE) { Err = FString::Printf(TEXT("%s: '%s' is not a value of %s"), *Where, *S, *E->GetEnum()->GetName()); return false; }
			E->GetUnderlyingProperty()->SetIntPropertyValue(Ptr, Value); return true;
		}
		if (const FNumericProperty* N = CastField<FNumericProperty>(P))
		{
			if (N->IsEnum())                                                       // a byte enum
			{
				if (V->Type != EJson::String || !V->TryGetString(S)) return Bad(TEXT("the name of an enum value"));
				const int64 Value = N->GetIntPropertyEnum()->GetValueByNameString(S);
				if (Value == INDEX_NONE) { Err = FString::Printf(TEXT("%s: '%s' is not a value of %s"), *Where, *S, *N->GetIntPropertyEnum()->GetName()); return false; }
				N->SetIntPropertyValue(Ptr, Value); return true;
			}
			if (!IsNumber(V, D)) return Bad(TEXT("a number"));
			if (N->IsFloatingPoint()) { N->SetFloatingPointPropertyValue(Ptr, D); return true; }
			if (D != FMath::RoundToDouble(D)) return Bad(TEXT("a whole number"));
			N->SetIntPropertyValue(Ptr, static_cast<int64>(D)); return true;
		}
		if (const FNameProperty* Nm = CastField<FNameProperty>(P))
		{
			if (V->Type != EJson::String || !V->TryGetString(S)) return Bad(TEXT("text"));
			Nm->SetPropertyValue(Ptr, FName(*S)); return true;
		}
		if (const FStrProperty* Str = CastField<FStrProperty>(P))
		{
			if (V->Type != EJson::String || !V->TryGetString(S)) return Bad(TEXT("text"));
			Str->SetPropertyValue(Ptr, S); return true;
		}
		if (const FTextProperty* T = CastField<FTextProperty>(P))
		{
			if (V->Type != EJson::String || !V->TryGetString(S)) return Bad(TEXT("text"));
			T->SetPropertyValue(Ptr, FText::FromString(S)); return true;
		}
		if (CastField<FSoftObjectProperty>(P))
		{
			if (V->Type != EJson::String || !V->TryGetString(S) || S.IsEmpty()) return Bad(TEXT("an asset path"));
			*static_cast<FSoftObjectPtr*>(Ptr) = FSoftObjectPtr(FSoftObjectPath(S)); return true;
		}
		if (const FStructProperty* St = CastField<FStructProperty>(P))
		{
			if (St->Struct == TBaseStructure<FVector>::Get())                      // [x, y, z]
			{
				const TArray<FJsonValuePtr>* A = nullptr;
				double X, Y, Z;
				if (V->Type != EJson::Array || !V->TryGetArray(A) || A->Num() != 3 || !IsNumber((*A)[0], X) || !IsNumber((*A)[1], Y) || !IsNumber((*A)[2], Z)) return Bad(TEXT("three numbers [x, y, z]"));
				*static_cast<FVector*>(Ptr) = FVector(X, Y, Z); return true;
			}
			const FJsonObjectPtr* O = nullptr;
			if (V->Type != EJson::Object || !V->TryGetObject(O)) return Bad(TEXT("an object"));
			return SetObjectProps(St->Struct, Ptr, *O, Where, false, Err);
		}
		if (const FArrayProperty* Arr = CastField<FArrayProperty>(P))
		{
			const TArray<FJsonValuePtr>* A = nullptr;
			if (V->Type != EJson::Array || !V->TryGetArray(A)) return Bad(TEXT("a list"));
			FScriptArrayHelper Helper(Arr, Ptr);
			Helper.EmptyAndAddValues(A->Num());
			for (int32 I = 0; I < A->Num(); ++I)
				if (!SetValue(Arr->Inner, Helper.GetRawPtr(I), (*A)[I], FString::Printf(TEXT("%s[%d]"), *Where, I), Err)) return false;
			return true;
		}
		Err = FString::Printf(TEXT("%s: the property type %s is not supported"), *Where, *P->GetClass()->GetName());
		return false;
	}

	/** An asset object back to the defaults of its class (what deleting and making it again gave in the old script): every editable property is copied from the class default object. */
	void ResetToDefaults(UObject* Object)
	{
		const UObject* CDO = Object->GetClass()->GetDefaultObject();
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
			if (It->HasAnyPropertyFlags(CPF_Edit)) It->CopyCompleteValue_InContainer(Object, CDO);
	}

	// ------------------------------------------------------------------------------------------------ the checked content of one vehicle
	struct FVehicle
	{
		FString Id;
		bool bHasSpec = false;
		FJsonObjectPtr Spec;       // property names -> values, without the notes
		FJsonObjectPtr Def;        // property names -> values
		int32 PartsSkipped = 0;
	};

	bool ReadVehicle(int32 Index, const FJsonValuePtr& Entry, const FHtsVehicleAssetClasses& Classes, const FHtsVehicleAssetEnv& Env, const FString& Base, FVehicle& Out, FString& Err)
	{
		const FJsonObjectPtr* Obj = nullptr;
		if (!Entry.IsValid() || Entry->Type != EJson::Object || !Entry->TryGetObject(Obj)) { Err = FString::Printf(TEXT("vehicle %d is not an object"), Index); return false; }
		const FJsonObjectPtr& V = *Obj;
		FString Name = FString::Printf(TEXT("vehicle %d"), Index);
		const auto Text = [&](const TCHAR* Key, bool bRequired, FString& Value) -> bool
		{
			const FJsonValuePtr F = V->TryGetField(Key);
			if (!F.IsValid() || F->IsNull()) { if (bRequired) { Err = FString::Printf(TEXT("%s: \"%s\" is missing"), *Name, Key); return false; } return true; }
			if (F->Type != EJson::String || !F->TryGetString(Value)) { Err = FString::Printf(TEXT("%s: \"%s\" must be text"), *Name, Key); return false; }
			return true;
		};
		const auto Number = [&](const TCHAR* Key, bool bRequired, bool bWhole, bool bNonNegative, double& Value) -> bool
		{
			const FJsonValuePtr F = V->TryGetField(Key);
			if (!F.IsValid() || F->IsNull()) { if (bRequired) { Err = FString::Printf(TEXT("%s: \"%s\" is missing"), *Name, Key); return false; } return true; }
			if (!IsNumber(F, Value) || (bWhole && Value != FMath::RoundToDouble(Value)) || (bNonNegative && Value < 0.0)) { Err = FString::Printf(TEXT("%s: \"%s\" must be %s number"), *Name, Key, bWhole ? TEXT("a whole") : bNonNegative ? TEXT("a non-negative") : TEXT("a")); return false; }
			return true;
		};
		const auto Triple = [&](const TCHAR* Key, bool bRequired, FJsonValuePtr& Value) -> bool
		{
			const FJsonValuePtr F = V->TryGetField(Key);
			if (!F.IsValid() || F->IsNull()) { if (bRequired) { Err = FString::Printf(TEXT("%s: \"%s\" is missing"), *Name, Key); return false; } return true; }
			const TArray<FJsonValuePtr>* A = nullptr; double X;
			if (F->Type != EJson::Array || !F->TryGetArray(A) || A->Num() != 3 || !IsNumber((*A)[0], X) || !IsNumber((*A)[1], X) || !IsNumber((*A)[2], X)) { Err = FString::Printf(TEXT("%s: \"%s\" must be three numbers"), *Name, Key); return false; }
			Value = F; return true;
		};
		FString Id; if (!Text(TEXT("id"), true, Id)) return false;
		bool bIdOk = !Id.IsEmpty();
		for (TCHAR C : Id) if (!(FChar::IsAlnum(C) || C == TEXT('_'))) bIdOk = false;
		if (!bIdOk) { Err = FString::Printf(TEXT("%s: the id '%s' must be letters, digits and '_'"), *Name, *Id); return false; }
		Name = FString::Printf(TEXT("vehicle %s"), *Id);
		FString DisplayName, Role, Desc, BodyPath, ArtDir, Source, Notes, Lod1, Lod2;
		if (!Text(TEXT("name"), true, DisplayName) || !Text(TEXT("role"), true, Role) || !Text(TEXT("description"), false, Desc) || !Text(TEXT("body"), true, BodyPath) || !Text(TEXT("art_dir"), true, ArtDir)
			|| !Text(TEXT("source"), false, Source) || !Text(TEXT("notes"), false, Notes) || !Text(TEXT("body_lod1"), false, Lod1) || !Text(TEXT("body_lod2"), false, Lod2)) return false;
		double Tier = 0, Yaw = 0, Weight = 0, Tris = 0, Mats = 0;
		if (!Number(TEXT("tier"), true, true, false, Tier) || !Number(TEXT("art_yaw"), true, false, false, Yaw) || !Number(TEXT("traffic_weight"), false, false, true, Weight)
			|| !Number(TEXT("tris_lod0"), false, true, true, Tris) || !Number(TEXT("materials"), false, true, true, Mats)) return false;
		const FJsonValuePtr Drivable = V->TryGetField(TEXT("drivable"));
		if (!Drivable.IsValid() || Drivable->Type != EJson::Boolean) { Err = FString::Printf(TEXT("%s: \"drivable\" must be true or false"), *Name); return false; }
		FJsonValuePtr Size, Eye, Hood;
		if (!Triple(TEXT("size_m"), true, Size) || !Triple(TEXT("camera_eye"), false, Eye) || !Triple(TEXT("camera_hood"), false, Hood)) return false;
		if (!ArtDir.EndsWith(TEXT("/")) || !BodyPath.StartsWith(TEXT("/"))) { Err = FString::Printf(TEXT("%s: \"art_dir\" must end with '/' and \"body\" must be an asset path"), *Name); return false; }
		const FJsonValuePtr Wheels = V->TryGetField(TEXT("wheels"));
		const TArray<FJsonValuePtr>* WheelList = nullptr;
		if (!Wheels.IsValid() || Wheels->Type != EJson::Array || !Wheels->TryGetArray(WheelList) || WheelList->Num() == 0) { Err = FString::Printf(TEXT("%s: \"wheels\" needs at least one wheel"), *Name); return false; }
		if (!Env.Exists(BodyPath)) { Err = FString::Printf(TEXT("%s: the body mesh %s is not in the project"), *Name, *BodyPath); return false; }

		Out.Id = Id; Out.Def = MakeShared<FJsonObject>();
		FJsonObject& D = *Out.Def;
		D.SetStringField(TEXT("VehicleId"), Id); D.SetStringField(TEXT("DisplayName"), DisplayName); D.SetStringField(TEXT("Description"), Desc);
		D.SetStringField(TEXT("Role"), Role); D.SetNumberField(TEXT("Tier"), Tier); D.SetBoolField(TEXT("bDrivable"), Drivable->AsBool());
		D.SetNumberField(TEXT("TrafficWeight"), Weight); D.SetNumberField(TEXT("ArtYawDeg"), Yaw);
		D.SetStringField(TEXT("Body"), ObjectPath(BodyPath));
		if (!Lod1.IsEmpty() && Env.Exists(Lod1)) D.SetStringField(TEXT("BodyLod1"), ObjectPath(Lod1));
		if (!Lod2.IsEmpty() && Env.Exists(Lod2)) D.SetStringField(TEXT("BodyLod2"), ObjectPath(Lod2));
		TArray<FJsonValuePtr> WheelOut;
		for (int32 I = 0; I < WheelList->Num(); ++I)
		{
			const FJsonObjectPtr* W = nullptr; FString Mesh; const TArray<FJsonValuePtr>* Hub = nullptr; double X;
			if ((*WheelList)[I]->Type != EJson::Object || !(*WheelList)[I]->TryGetObject(W) || !(*W)->TryGetStringField(TEXT("mesh"), Mesh) || Mesh.IsEmpty()) { Err = FString::Printf(TEXT("%s: wheel %d needs a \"mesh\""), *Name, I); return false; }
			if (!(*W)->TryGetArrayField(TEXT("hub"), Hub) || Hub->Num() != 3 || !IsNumber((*Hub)[0], X) || !IsNumber((*Hub)[1], X) || !IsNumber((*Hub)[2], X)) { Err = FString::Printf(TEXT("%s: wheel %d: \"hub\" must be three numbers"), *Name, I); return false; }
			const FString Path = ArtDir + Mesh;
			if (!Env.Exists(Path)) { Err = FString::Printf(TEXT("%s: the wheel mesh %s is not in the project"), *Name, *Path); return false; }
			TSharedRef<FJsonObject> Wh = MakeShared<FJsonObject>();
			Wh->SetStringField(TEXT("Mesh"), ObjectPath(Path));
			for (const TCHAR* Lod : { TEXT("__Lv1"), TEXT("__Lv2") })
				if (Env.Exists(Path + Lod)) Wh->SetStringField(FString(TEXT("MeshLod")) + (Lod[4] == TEXT('1') ? TEXT("1") : TEXT("2")), ObjectPath(Path + Lod));
			Wh->SetArrayField(TEXT("ArtHub"), *Hub);
			WheelOut.Add(MakeShared<FJsonValueObject>(Wh));
		}
		D.SetArrayField(TEXT("Wheels"), WheelOut);
		TArray<FJsonValuePtr> PartOut;
		const TArray<FJsonValuePtr>* PartList = nullptr;
		if (V->TryGetArrayField(TEXT("parts"), PartList))
			for (const FJsonValuePtr& Part : *PartList)
			{
				FString PartName;
				if (Part->Type != EJson::String || !Part->TryGetString(PartName) || PartName.IsEmpty()) { Err = FString::Printf(TEXT("%s: every part is a name"), *Name); return false; }
				if (!Env.Exists(ArtDir + PartName)) { ++Out.PartsSkipped; continue; }     // a part whose mesh is not imported: left out, as the old script did
				TSharedRef<FJsonObject> Pt = MakeShared<FJsonObject>();
				Pt->SetStringField(TEXT("Name"), PartName); Pt->SetStringField(TEXT("Mesh"), ObjectPath(ArtDir + PartName));
				PartOut.Add(MakeShared<FJsonValueObject>(Pt));
			}
		D.SetArrayField(TEXT("Parts"), PartOut);
		if (Eye.IsValid()) D.SetField(TEXT("CameraEye"), Eye);
		if (Hood.IsValid()) D.SetField(TEXT("CameraHood"), Hood);
		D.SetField(TEXT("SizeM"), Size);
		D.SetNumberField(TEXT("TrianglesLod0"), Tris); D.SetNumberField(TEXT("MaterialSlots"), Mats);
		D.SetStringField(TEXT("Source"), Source); D.SetStringField(TEXT("Notes"), Notes);
		const FJsonValuePtr Spec = V->TryGetField(TEXT("spec"));
		if (Spec.IsValid() && !Spec->IsNull())
		{
			const FJsonObjectPtr* SpecObj = nullptr;
			if (Spec->Type != EJson::Object || !Spec->TryGetObject(SpecObj)) { Err = FString::Printf(TEXT("%s: \"spec\" must be an object or null"), *Name); return false; }
			Out.bHasSpec = true; Out.Spec = *SpecObj;
			D.SetStringField(TEXT("Spec"), ObjectPath(Base / TEXT("Specs") / (FString(TEXT("DS_")) + Id)));
		}
		// the role, the properties of the spec and of the def: filled into throw-away objects of the classes, so every name and type is checked now
		{
			UObject* TmpDef = NewObject<UObject>(GetTransientPackage(), Classes.Def);
			if (!SetObjectProps(Classes.Def, TmpDef, Out.Def, Name + TEXT(" def"), false, Err)) return false;
			if (Out.bHasSpec)
			{
				UObject* TmpSpec = NewObject<UObject>(GetTransientPackage(), Classes.Spec);
				if (!SetObjectProps(Classes.Spec, TmpSpec, Out.Spec, Name + TEXT(" spec"), true, Err)) return false;
			}
		}
		return true;
	}
}

bool HtsCreateVehicleAssets(const FString& CatalogueText, const FHtsVehicleAssetClasses& Classes, const FHtsVehicleAssetEnv& Env, const FString& Base, bool bForce, bool bDryRun, FHtsVehicleAssetResult& Out)
{
	Out = FHtsVehicleAssetResult();
	FString& Err = Out.Error;
	if (!Classes.Spec || !Classes.Def || !Classes.Catalogue) { Err = TEXT("the vehicle classes (/Script/HimalayanTruckSim.HtsVehicleSpec, HtsVehicleDef, HtsVehicleCatalogue) are not loaded: is the game module built into this editor?"); return false; }
	if (!Env.Exists || !Env.Load || !Env.Create || !Env.Save) { Err = TEXT("internal: the asset functions are missing"); return false; }
	FJsonObjectPtr Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(CatalogueText), Root) || !Root.IsValid()) { Err = TEXT("the catalogue is not a valid JSON object"); return false; }
	const TArray<FJsonValuePtr>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("vehicles"), List) || List->Num() == 0) { Err = TEXT("the catalogue has no \"vehicles\" list (or an empty one): nothing to make"); return false; }

	// everything is checked first
	TArray<FVehicle> Vehicles;
	TSet<FString> Ids;
	for (int32 I = 0; I < List->Num(); ++I)
	{
		FVehicle Vehicle;
		if (!ReadVehicle(I, (*List)[I], Classes, Env, Base, Vehicle, Err)) return false;
		if (Ids.Contains(Vehicle.Id)) { Err = FString::Printf(TEXT("vehicle %s: duplicate id"), *Vehicle.Id); return false; }
		Ids.Add(Vehicle.Id);
		Vehicles.Add(MoveTemp(Vehicle));
	}
	if (!FindFProperty<FArrayProperty>(Classes.Catalogue, TEXT("Vehicles"))) { Err = FString::Printf(TEXT("%s has no \"Vehicles\" list"), *Classes.Catalogue->GetName()); return false; }

	Out.Vehicles = Vehicles.Num();
	const FString SpecDir = Base / TEXT("Specs"), DefDir = Base / TEXT("Defs");
	TArray<FJsonValuePtr> DefPaths;
	for (const FVehicle& Vehicle : Vehicles)
	{
		Out.PartsSkipped += Vehicle.PartsSkipped;
		const FString DefPath = DefDir / (FString(TEXT("DA_")) + Vehicle.Id);
		DefPaths.Add(MakeShared<FJsonValueString>(ObjectPath(DefPath)));
		struct FJob { FString Path; UClass* Class; FJsonObjectPtr Json; bool bSpec; };
		TArray<FJob> Jobs;
		if (Vehicle.bHasSpec) Jobs.Add({ SpecDir / (FString(TEXT("DS_")) + Vehicle.Id), Classes.Spec, Vehicle.Spec, true });
		Jobs.Add({ DefPath, Classes.Def, Vehicle.Def, false });
		for (const FJob& Job : Jobs)
		{
			UObject* Existing = Env.Exists(Job.Path) ? Env.Load(Job.Path) : nullptr;
			int32& Created = Job.bSpec ? Out.SpecsCreated : Out.DefsCreated;
			int32& Kept = Job.bSpec ? Out.SpecsKept : Out.DefsKept;
			int32& Recreated = Job.bSpec ? Out.SpecsRecreated : Out.DefsRecreated;
			if (Existing && !bForce) { ++Kept; continue; }
			if (bDryRun) { ++(Existing ? Recreated : Created); continue; }
			UObject* Asset = Existing;
			if (Asset) ResetToDefaults(Asset);
			else Asset = Env.Create(Job.Path, Job.Class);
			if (!Asset) { Err = FString::Printf(TEXT("could not create the asset %s"), *Job.Path); return false; }
			if (!SetObjectProps(Job.Class, Asset, Job.Json, Vehicle.Id, Job.bSpec, Err)) return false;       // cannot fail after the checks; if it does, the error says where
			++(Existing ? Recreated : Created);
			Out.Made.Add(FPackageName::GetShortName(Job.Path));
			if (!Env.Save(Asset)) ++Out.SaveFailures;
		}
	}
	Out.CatalogueEntries = Vehicles.Num();
	if (!bDryRun)
	{
		const FString CatPath = Base / TEXT("VehicleCatalogue");
		UObject* Cat = Env.Exists(CatPath) ? Env.Load(CatPath) : nullptr;
		if (!Cat) Cat = Env.Create(CatPath, Classes.Catalogue);
		if (!Cat) { Err = FString::Printf(TEXT("could not create the catalogue asset %s"), *CatPath); return false; }
		TSharedRef<FJsonObject> CatJson = MakeShared<FJsonObject>();
		CatJson->SetArrayField(TEXT("Vehicles"), DefPaths);
		if (!SetObjectProps(Classes.Catalogue, Cat, CatJson, TEXT("catalogue"), false, Err)) return false;
		if (!Env.Save(Cat)) ++Out.SaveFailures;
	}
	if (Out.SaveFailures > 0) { Err = FString::Printf(TEXT("%d asset(s) could not be saved (see the log): the assets are made in the open editor, fix the cause and call SaveAll"), Out.SaveFailures); return false; }
	return true;
}
