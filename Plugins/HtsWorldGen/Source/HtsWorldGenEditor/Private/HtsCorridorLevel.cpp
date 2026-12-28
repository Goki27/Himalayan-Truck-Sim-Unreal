#include "HtsCorridorLevel.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

#include "HtsWorldGenCore.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "PhysicsEngine/BodySetup.h"
#include "HtsCellImport.h"
#include "HtsCorridorMaterial.h"
#include "HtsTreeCover.h"
#include "HtsCorridorTrees.h"
#include "HtsCorridorWater.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeDataAccess.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "LandscapeStreamingProxy.h"
#include "LandscapeSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "LandscapeEditTypes.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "RenderingThread.h"
#include "TextureCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"

static const TCHAR* const LevBridgeKit = TEXT("/Game/HimalayanTruckSim/Bridges/Kit");   // the bridge-builder's import of 31 Oct (f94b2f558): 144 kit meshes
static const TCHAR* const LevGameMode = TEXT("/Script/HimalayanTruckSim.HtsCareerGameMode");   // G12 (producer, 31 Oct 2026): the corridor is the default map (bd583eeae); without a game-mode override Play gives no truck
const TCHAR* const HtsCorridorLevel::MapFolder = TEXT("/Game/HimalayanTruckSim/Maps/Corridor/");

namespace
{
	// the Kumaon landscape's layout (HtsLevelTools ReplaceLandscape -> HtsMapBuildLibrary::CreateLandscapeFromRaw): 2 x 127-quad sections per component, 2 x 2 components per streaming proxy
	constexpr int32 LevQuadsPerSection = 127, LevSectionsPerComponent = 2, LevGridComponents = 2;
	constexpr int32 LevQuadsPerComponent = LevQuadsPerSection * LevSectionsPerComponent;
	constexpr double LevStartAboveM = 2.0;

	bool LevNumber(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double& Out)
	{
		const TSharedPtr<FJsonValue> V = O->TryGetField(Key);
		if (!V.IsValid() || V->Type != EJson::Number) return false;
		Out = V->AsNumber();
		return FMath::IsFinite(Out);
	}

	/** Terrain height (m) at a grid point: bilinear over the four vertices around it, clamped to the square. */
	double LevTerrainM(const HtsCorridorLevel::FPlan& P, const TArray<uint16>& H, double X, double Y)
	{
		const double Cf = FMath::Clamp((X - P.X0) / P.QuadM, 0.0, double(P.Verts - 1)), Rf = FMath::Clamp((P.Y0 - Y) / P.QuadM, 0.0, double(P.Verts - 1));
		const int32 C0 = FMath::Min(int32(Cf), P.Verts - 2), R0 = FMath::Min(int32(Rf), P.Verts - 2);
		const double A = Cf - C0, B = Rf - R0;
		const auto V = [&](int32 C, int32 R) { return double(H[int64(R) * P.Verts + C]); };
		const double Val = (V(C0, R0) * (1.0 - A) + V(C0 + 1, R0) * A) * (1.0 - B) + (V(C0, R0 + 1) * (1.0 - A) + V(C0 + 1, R0 + 1) * A) * B;
		return P.ActorZM + (Val - 32768.0) * P.ZScale / 12800.0;
	}

	/** Content folder of a map's one-file-per-actor packages (World Partition): a left-over folder of an earlier map of the same name would put its actors into the new map. */
	/**
	 * The RENDERED height value at a landscape vertex: the merged heightmap (not an edit layer), which the game draws. With edit layers the merge runs on the GPU; a commandlet
	 * without rendering never merges and the landscape draws flat while its collision and its layer data are right (frames of 30 Oct: roads over a blue nothing).
	 */
	bool LevRenderedHeight(ULandscapeInfo* Info, int32 Col, int32 Row, int32 Verts, uint16& Out)
	{
		if (!Info) return false;
		const int32 MaxKey = (Verts - 1) / LevQuadsPerComponent - 1;
		const FIntPoint Key(FMath::Min(Col / LevQuadsPerComponent, MaxKey), FMath::Min(Row / LevQuadsPerComponent, MaxKey));
		ULandscapeComponent* Comp = Info->XYtoComponentMap.FindRef(Key);
		if (!Comp) return false;
		FLandscapeComponentDataInterface Data(Comp, 0, /*bWorkOnEditingLayer*/ false);
		Out = Data.GetHeight(Col - Key.X * LevQuadsPerComponent, Row - Key.Y * LevQuadsPerComponent);
		return true;
	}

	constexpr double LevGrassMaxGapCm = 20.0;      // design value: grass 20 cm off the ground starts to show

	/** Largest height gap (cm, signed) between a component's saved grass map and the heightmap it draws; MAX_dbl without a grass map, bEmpty when it holds no grass at all. */
	double LevGrassGapCm(ULandscapeComponent* C, double& OutMean, int32& OutOver20, bool& bEmpty)
	{
		OutMean = 0.0; OutOver20 = 0; bEmpty = false;
		const FLandscapeComponentGrassData& G = *C->GrassData;
		const int32 Side = C->ComponentSizeQuads + 1;
		if (G.NumElements < 0) return MAX_dbl;
		if (G.HeightWeightData.IsEmpty()) { bEmpty = true; return 0.0; }
		if (G.NumElements != Side * Side || G.HeightWeightData.Num() < G.NumElements * 2) return MAX_dbl;
		const uint16* H = reinterpret_cast<const uint16*>(G.HeightWeightData.GetData());
		const double CmPerStep = C->GetLandscapeProxy()->GetActorScale3D().Z * LANDSCAPE_ZSCALE;
		FLandscapeComponentDataInterface Ground(C, 0, /*bWorkOnEditingLayer*/ false);
		double Max = 0.0;
		for (int32 y = 0; y < Side; ++y) for (int32 x = 0; x < Side; ++x)
		{
			const double Gap = (double(H[y * Side + x]) - double(Ground.GetHeight(x, y))) * CmPerStep;
			if (FMath::Abs(Gap) > FMath::Abs(Max)) Max = Gap;
			OutMean += Gap / G.NumElements; OutOver20 += FMath::Abs(Gap) > 20.0;
		}
		return Max;
	}

	/**
	 * Right grass maps before the ground is saved. The engine works out where the quarters of a component lie in its height texture once, when the component's draw object is made, from
	 * UTexture2D::GetSizeX() (LandscapeRender.cpp, HeightmapSubsectionOffsetU), and a texture that is still being compiled answers with the size of its stand-in. The grass map drawn then is right in the
	 * first quarter and a flat shelf in the other three, and its hash calls it current for ever (539 of 1,024 components of the corridor, found 28 Dec 2026). So: finish the textures, make
	 * the draw objects again, then redo every map that is off the ground or out of date. OutTouched: the proxies that got new maps. Returns the number still off (0 is the check).
	 */
	int32 LevSettleGrass(UWorld* World, double MaxGapCm, int32& OutRedone, TSet<ALandscapeProxy*>& OutTouched)
	{
		FTextureCompilingManager::Get().FinishAllCompilation();
		TArray<ALandscapeProxy*> Proxies;
		for (TActorIterator<ALandscapeProxy> It(World); It; ++It) Proxies.Add(*It);
		for (ALandscapeProxy* Pr : Proxies) for (ULandscapeComponent* C : Pr->LandscapeComponents) if (C) C->MarkRenderStateDirty();
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
		int32 Left = 0; double Mean; int32 Over; bool bEmpty;
		for (ALandscapeProxy* Pr : Proxies)
		{
			TSet<ULandscapeComponent*> Redo;
			for (ULandscapeComponent* C : Pr->LandscapeComponents) if (C && (FMath::Abs(LevGrassGapCm(C, Mean, Over, bEmpty)) > MaxGapCm || C->ComputeGrassMapGenerationHash() != C->GrassData->GenerationHash)) Redo.Add(C);
			if (Redo.Num() == 0) continue;
			Pr->FlushGrassComponents(&Redo, /*bFlushGrassMaps*/ true);
			Pr->BuildGrassMaps();
			OutRedone += Redo.Num(); OutTouched.Add(Pr);
			for (ULandscapeComponent* C : Redo) Left += FMath::Abs(LevGrassGapCm(C, Mean, Over, bEmpty)) > MaxGapCm;
		}
		return Left;
	}

	/** Worst |rendered - .r16| (cm) over 5 x 5 vertices (offset by Shift), and how many had no component. */
	double LevRenderedWorstCm(ULandscapeInfo* Info, const HtsCorridorLevel::FPlan& P, const TArray<uint16>& H, int32 Shift, int32& OutSamples, int32& OutMissing)
	{
		double Worst = 0.0; OutSamples = 0; OutMissing = 0;
		for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
		{
			const int32 Col = FMath::Min(i * (P.Verts - 1) / 4 + Shift, P.Verts - 1), Row = FMath::Min(j * (P.Verts - 1) / 4 + Shift, P.Verts - 1);
			uint16 V = 0;
			++OutSamples;
			if (!LevRenderedHeight(Info, Col, Row, P.Verts, V)) { ++OutMissing; continue; }
			Worst = FMath::Max(Worst, FMath::Abs((double(V) - double(H[int64(Row) * P.Verts + Col])) * P.ZScale / 128.0));
		}
		return Worst;
	}

	FString LevExternalDir(const TCHAR* Kind, const FString& Map) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / Kind / Map.RightChop(6)); }    // "/Game/" -> Content/

	/**
	 * D-EDGE1 (1 Nov): the road edge's band and bank (and the vertical faces left) in the landscape's own bare soil. MI_HTS_Road_SKIRT is the gravel_road scan on all four layers: a
	 * terracotta strip beside every road once the edge turned into a band (look26). A child of the SKIRT instance (its mesh UVs, full dirt) with the STF dirt of the corridor landscape's
	 * bare layer (Tools/kumaon/ue_landscape_material.py: T_ground_dirt_01, DirtTileM 6 m), tinted by the corridor instance's DirtTint (the measured albedo, HtsCorridorMaterial::SetAlbedo).
	 * Returns the instance's path, or empty (the edge keeps SKIRT) when a source does not load.
	 */
	FString LevVergeMaterial()
	{
		const FString Path = TEXT("/Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_VERGE"), Short = FPackageName::GetShortName(Path);
		const FString Stf = TEXT("/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Landscape/Landscape/T_ground_dirt_01_");
		auto Tex = [&Stf](const TCHAR* Suf) { const FString N = Stf + Suf; return LoadObject<UTexture>(nullptr, *(N + TEXT(".") + FPackageName::GetShortName(N)), nullptr, LOAD_NoWarn | LOAD_Quiet); };
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_SKIRT.MI_HTS_Road_SKIRT"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UTexture* Bc = Tex(TEXT("diffuse")); UTexture* Nm = Tex(TEXT("normal")); UTexture* Ro = Tex(TEXT("roughness"));
		if (!Parent || !Bc || !Nm || !Ro) { UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor level: the verge material needs MI_HTS_Road_SKIRT and the STF dirt textures (%d %d %d %d): the edge keeps SKIRT"), Parent != nullptr, Bc != nullptr, Nm != nullptr, Ro != nullptr); return FString(); }
		FLinearColor Tint(1.0f, 0.92f, 0.82f);      // the parent landscape's default DirtTint
		const FString Land = HtsCorridorMaterial::InstancePath;
		if (const UMaterialInterface* L = LoadObject<UMaterialInterface>(nullptr, *(Land + TEXT(".") + FPackageName::GetShortName(Land)), nullptr, LOAD_NoWarn | LOAD_Quiet)) L->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(TEXT("DirtTint"))), Tint);
		UPackage* Pkg = CreatePackage(*Path);
		UMaterialInstanceConstant* MI = LoadObject<UMaterialInstanceConstant>(nullptr, *(Path + TEXT(".") + Short), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const bool bNew = MI == nullptr;
		if (bNew) MI = NewObject<UMaterialInstanceConstant>(Pkg, *Short, RF_Public | RF_Standalone | RF_Transactional);
		MI->SetParentEditorOnly(Parent);
		for (const TCHAR* Layer : { TEXT("Asphalt"), TEXT("Worn"), TEXT("Dirt"), TEXT("Stone") })
		{
			MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(FString(Layer) + TEXT("BC"))), Bc);
			MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(FString(Layer) + TEXT("N"))), Nm);
			MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(FString(Layer) + TEXT("R"))), Ro);
		}
		for (const TCHAR* Tile : { TEXT("TileM"), TEXT("WornTileM"), TEXT("DirtTileM"), TEXT("StoneTileM") }) MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(Tile)), 6.0f);
		for (const TCHAR* T : { TEXT("AsphaltTint"), TEXT("WornTint"), TEXT("DirtTint"), TEXT("StoneTint") }) MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(T)), Tint);
		MI->PostEditChange();
		MI->MarkPackageDirty();
		if (bNew) FAssetRegistryModule::AssetCreated(MI);
		if (!UEditorLoadingAndSavingUtils::SavePackages({ Pkg }, false)) { UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor level: %s could not be saved: the edge keeps SKIRT"), *Path); return FString(); }
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: verge material %s %s (STF dirt, tint %.3f %.3f %.3f)"), *Path, bNew ? TEXT("made") : TEXT("updated"), Tint.R, Tint.G, Tint.B);
		return Path;
	}
}

FVector HtsCorridorLevel::FPlan::CornerCm() const { return GridToWorldCm(X0, Y0, ActorZM); }
FVector HtsCorridorLevel::FPlan::ScaleCm() const { return FVector(QuadM * 100.0, QuadM * 100.0, ZScale); }

FVector HtsCorridorLevel::GridToWorldCm(double X, double Y, double Z) { return FVector(X * 100.0, -Y * 100.0, Z * 100.0); }

double HtsCorridorLevel::GridYawDeg(double Dx, double Dy) { return FMath::RadiansToDegrees(FMath::Atan2(-Dy, Dx)); }

HtsCorridorLevel::ETraceVerdict HtsCorridorLevel::TraceVerdict(bool bHitRoad, double HitZCm, double SampleZCm, double TolCm)
{
	if (bHitRoad) return ETraceVerdict::Road;
	return FMath::Abs(HitZCm - SampleZCm) <= TolCm ? ETraceVerdict::Tie : ETraceVerdict::Other;
}

namespace
{
	bool LevVec3(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || !A || A->Num() != 3) return false;
		double V[3];
		for (int32 i = 0; i < 3; ++i) if (!(*A)[i].IsValid() || !(*A)[i]->TryGetNumber(V[i])) return false;
		Out = FVector(V[0], V[1], V[2]);
		return true;
	}
}

bool HtsCorridorLevel::ReadBridgeInstances(const FString& File, TArray<FBridgePlacement>& Out, FString& OutError)
{
	Out.Reset(); OutError.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { OutError = FString::Printf(TEXT("%s is not JSON: %s"), *File, *Reader->GetErrorMessage()); return false; }
	FString Schema;
	if (!Root->TryGetStringField(TEXT("schema"), Schema) || Schema != TEXT("hts_bridge_instances_game/1")) { OutError = FString::Printf(TEXT("%s: schema '%s' is not hts_bridge_instances_game/1"), *File, *Schema); return false; }
	const TArray<TSharedPtr<FJsonValue>>* Bridges = nullptr;
	if (!Root->TryGetArrayField(TEXT("bridges"), Bridges) || !Bridges) { OutError = FString::Printf(TEXT("%s has no bridges list"), *File); return false; }
	for (const TSharedPtr<FJsonValue>& BV : *Bridges)
	{
		const TSharedPtr<FJsonObject>* BO = nullptr;
		if (!BV.IsValid() || !BV->TryGetObject(BO) || !BO) { OutError = FString::Printf(TEXT("%s: a bridge entry is not an object"), *File); Out.Reset(); return false; }
		FBridgePlacement B;
		double Way = 0.0; (*BO)->TryGetNumberField(TEXT("way"), Way); B.Way = int64(Way);
		(*BO)->TryGetStringField(TEXT("type"), B.Type);
		(*BO)->TryGetBoolField(TEXT("built"), B.bBuilt);
		FVector OriginM; if (LevVec3(*BO, TEXT("origin_m"), OriginM)) B.OriginCm = OriginM * 100.0;
		(*BO)->TryGetNumberField(TEXT("yaw_deg"), B.YawDeg);
		const TArray<TSharedPtr<FJsonValue>>* Inst = nullptr;
		if ((*BO)->TryGetArrayField(TEXT("instances"), Inst) && Inst)
		{
			for (const TSharedPtr<FJsonValue>& IV : *Inst)
			{
				const TSharedPtr<FJsonObject>* IO = nullptr;
				if (!IV.IsValid() || !IV->TryGetObject(IO) || !IO) { OutError = FString::Printf(TEXT("%s: way %lld: an instance is not an object"), *File, B.Way); Out.Reset(); return false; }
				FBridgeInstance I;
				FVector Loc, Scale(1.0, 1.0, 1.0);
				if (!(*IO)->TryGetStringField(TEXT("piece"), I.Piece) || !LevVec3(*IO, TEXT("loc_cm"), Loc)) { OutError = FString::Printf(TEXT("%s: way %lld: an instance without piece or loc_cm"), *File, B.Way); Out.Reset(); return false; }
				LevVec3(*IO, TEXT("scale"), Scale);
				const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
				FVector R[3]; bool bRows = (*IO)->TryGetArrayField(TEXT("rot_rows"), Rows) && Rows && Rows->Num() == 3;
				for (int32 k = 0; bRows && k < 3; ++k)
				{
					const TArray<TSharedPtr<FJsonValue>>* Rk = nullptr; double V[3];
					bRows = (*Rows)[k].IsValid() && (*Rows)[k]->TryGetArray(Rk) && Rk && Rk->Num() == 3;
					for (int32 j = 0; bRows && j < 3; ++j) bRows = (*Rk)[j].IsValid() && (*Rk)[j]->TryGetNumber(V[j]);
					if (bRows) R[k] = FVector(V[0], V[1], V[2]);
				}
				if (bRows)
				{
					// the rows are the piece's local axes in the game frame: UE's FMatrix holds them as rows too (row vectors, v' = v * M), so the matrix is exactly the file's
					const FMatrix M(FPlane(R[0].X, R[0].Y, R[0].Z, 0.0), FPlane(R[1].X, R[1].Y, R[1].Z, 0.0), FPlane(R[2].X, R[2].Y, R[2].Z, 0.0), FPlane(Loc.X, Loc.Y, Loc.Z, 1.0));
					I.Xf = FTransform(M);
				}
				else
				{
					FVector Rd; if (!LevVec3(*IO, TEXT("rot_deg"), Rd)) Rd = FVector::ZeroVector;   // [roll, pitch, yaw]
					I.Xf = FTransform(FRotator(Rd.Y, Rd.Z, Rd.X), Loc);
				}
				I.Xf.SetScale3D(Scale);
				B.Instances.Add(MoveTemp(I));
			}
		}
		Out.Add(MoveTemp(B));
	}
	return true;
}

FString HtsCorridorLevel::BridgePieceAsset(const FString& Piece, const FString& KitFolder)
{
	return KitFolder / Piece + TEXT(".") + Piece;
}

bool HtsCorridorLevel::PlaceBridges(UWorld* World, const TArray<FBridgePlacement>& Bridges, const FString& KitFolder, int32& OutActors, int64& OutInstances, TArray<FString>& OutMissing, const FString& Folder, const FVector& OffsetCm)
{
	OutActors = 0; OutInstances = 0; OutMissing.Reset();
	if (!World) return false;
	TMap<FString, UStaticMesh*> Meshes;
	for (const FBridgePlacement& B : Bridges)
	{
		if (!B.bBuilt || B.Instances.Num() == 0) continue;
		AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(B.OriginCm + OffsetCm));
		if (!A) continue;
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root"));
		Root->SetMobility(EComponentMobility::Static);
		A->SetRootComponent(Root);
		Root->RegisterComponent();
		A->AddInstanceComponent(Root);
		A->SetActorLocation(B.OriginCm + OffsetCm);
		A->SetActorLabel(FString::Printf(TEXT("Bridge_%lld"), B.Way));
		A->SetFolderPath(FName(*Folder));
		TMap<FString, UInstancedStaticMeshComponent*> ByPiece;
		for (const FBridgeInstance& I : B.Instances)
		{
			UInstancedStaticMeshComponent* C = ByPiece.FindRef(I.Piece);
			if (!C)
			{
				UStaticMesh** Found = Meshes.Find(I.Piece);
				UStaticMesh* Mesh = Found ? *Found : nullptr;
				if (!Found) { Mesh = LoadObject<UStaticMesh>(nullptr, *BridgePieceAsset(I.Piece, KitFolder)); Meshes.Add(I.Piece, Mesh); if (!Mesh) OutMissing.AddUnique(I.Piece); }
				if (!Mesh) continue;
				C = NewObject<UInstancedStaticMeshComponent>(A, FName(*I.Piece));
				C->SetStaticMesh(Mesh);
				C->SetMobility(EComponentMobility::Static);
				C->SetupAttachment(Root);
				C->RegisterComponent();
				A->AddInstanceComponent(C);
				ByPiece.Add(I.Piece, C);
			}
			FTransform Xf = I.Xf; Xf.AddToTranslation(OffsetCm);      // G14n (31 Oct): the instances are world-space, so the frame offset goes on each of them, not only on the actor (G14k): the kit stood 4 m off in world Y (bridge-builder: the probe's hits were the wing caps at the deck edge)
			C->AddInstance(Xf, /*bWorldSpace*/ true);
			++OutInstances;
		}
		++OutActors;
	}
	return true;
}

bool HtsCorridorLevel::CheckMapPath(const FString& Map, FString& OutError)
{
	const FString Folder(MapFolder);
	const FString Name = Map.StartsWith(Folder, ESearchCase::IgnoreCase) ? Map.RightChop(Folder.Len()) : FString();
	bool bName = !Name.IsEmpty() && Name.Len() <= 64;
	for (const TCHAR Ch : Name) bName &= (Ch < 128 && FChar::IsAlnum(Ch)) || Ch == TEXT('_');
	if (bName) return true;
	OutError = FString::Printf(TEXT("map %s: the corridor level must be one name (letters, digits, _) directly in %s; Kumaon and every other folder are refused"), *Map, MapFolder);
	return false;
}

bool HtsCorridorLevel::ReadPlan(const FString& TerrainJson, const FString& Map, FPlan& Out, FString& OutError)
{
	Out = FPlan();
	if (!CheckMapPath(Map, OutError)) return false;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *TerrainJson)) { OutError = FString::Printf(TEXT("cannot read %s"), *TerrainJson); return false; }
	TSharedPtr<FJsonObject> O;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O.IsValid()) { OutError = FString::Printf(TEXT("%s is not JSON"), *TerrainJson); return false; }
	double Verts = 0.0;
	if (!LevNumber(O, TEXT("verts"), Verts) || !LevNumber(O, TEXT("quad_m"), Out.QuadM) || !LevNumber(O, TEXT("x0_m"), Out.X0) || !LevNumber(O, TEXT("y0_m"), Out.Y0)
		|| !LevNumber(O, TEXT("actor_z_m"), Out.ActorZM) || !LevNumber(O, TEXT("z_scale"), Out.ZScale))
	{
		OutError = FString::Printf(TEXT("%s: verts, quad_m, x0_m, y0_m, actor_z_m and z_scale must all be numbers (the file of -Task=CorridorBuild)"), *TerrainJson);
		return false;
	}
	if (Verts != FMath::FloorToDouble(Verts) || Verts < LevQuadsPerComponent + 1.0 || Verts > 46340.0 || FMath::Fmod(Verts - 1.0, double(LevQuadsPerComponent)) != 0.0)
	{
		OutError = FString::Printf(TEXT("%s: verts %.0f is not %d k + 1 (255, 509, ..., 8129): the landscape is built of %d-quad components"), *TerrainJson, Verts, LevQuadsPerComponent, LevQuadsPerComponent);
		return false;
	}
	if (Out.QuadM <= 0.0 || Out.QuadM > 1000.0) { OutError = FString::Printf(TEXT("%s: quad_m %g must be above 0 and at most 1000"), *TerrainJson, Out.QuadM); return false; }
	if (Out.ZScale <= 0.0) { OutError = FString::Printf(TEXT("%s: z_scale %g must be above 0"), *TerrainJson, Out.ZScale); return false; }
	Out.Verts = int32(Verts);
	Out.R16 = FPaths::ChangeExtension(TerrainJson, TEXT("r16"));
	const int64 Want = int64(Out.Verts) * Out.Verts * 2, Got = IFileManager::Get().FileSize(*Out.R16);
	if (Got != Want)
	{
		OutError = Got < 0 ? FString::Printf(TEXT("height map %s not found"), *Out.R16) : FString::Printf(TEXT("height map %s has %lld bytes, %lld bytes are needed for %d x %d vertices"), *Out.R16, Got, Want, Out.Verts, Out.Verts);
		return false;
	}
	O->TryGetStringField(TEXT("name"), Out.Name);
	const TSharedPtr<FJsonObject>* St = nullptr;
	if (O->TryGetObjectField(TEXT("start"), St))
	{
		double Dx = 0.0, Dy = 0.0;
		if (!LevNumber(*St, TEXT("x"), Out.StartGrid.X) || !LevNumber(*St, TEXT("y"), Out.StartGrid.Y) || !LevNumber(*St, TEXT("z"), Out.StartGrid.Z) || !LevNumber(*St, TEXT("dx"), Dx) || !LevNumber(*St, TEXT("dy"), Dy) || (Dx == 0.0 && Dy == 0.0))
		{
			OutError = FString::Printf(TEXT("%s: \"start\" needs the numbers x, y, z, dx, dy (a direction that is not 0, 0)"), *TerrainJson);
			return false;
		}
		Out.bStart = true;
		Out.StartYawDeg = GridYawDeg(Dx, Dy);
	}
	Out.Map = Map;
	return true;
}

FString HtsCorridorLevel::RoadAssetFolder(const FString& Map) { return FString(TEXT("/Game/HimalayanTruckSim/Roads/Corridor/")) + FPackageName::GetShortName(Map); }

/** What every import of a corridor's road cells shares: the asset folder and the materials of the roadside furniture (HtsFurniture), which travels in the road cells under its own slots. */
static FHtsImportSettings LevRoadImport(const HtsCorridorLevel::FPlan& P)
{
	FHtsImportSettings S;
	S.AssetFolder = HtsCorridorLevel::RoadAssetFolder(P.Map);
	S.SlotMaterials.Add(HtsSlots::Parapet, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Stone"));
	S.SlotMaterials.Add(HtsSlots::Concrete, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Stone"));
	S.SlotMaterials.Add(HtsSlots::Steel, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Steel"));
	S.SlotMaterials.Add(HtsSlots::Rock, TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Furn_Rock"));
	return S;
}

HtsCorridorRoads::FFrame HtsCorridorLevel::FrameOf(const FPlan& P)
{
	HtsCorridor::FTerrain T;
	T.Verts = P.Verts; T.QuadM = P.QuadM; T.X0 = P.X0; T.Y0 = P.Y0; T.ActorZM = P.ActorZM; T.ZScale = P.ZScale;
	return HtsCorridorRoads::MakeFrame(T);
}

bool HtsCorridorLevel::ReadRoads(const FPlan& P, const FString& RoadsDir, TUniquePtr<FHtsMeshCells>& Out, FString& OutError)
{
	Out.Reset();
	const HtsCorridorRoads::FFrame F = FrameOf(P);
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(RoadsDir / TEXT("report.json")))) { OutError = FString::Printf(TEXT("%s has no report.json (the roads folder of -Task=CorridorBuild -Roads carries its frame there)"), *RoadsDir); return false; }
	TSharedPtr<FJsonObject> O;
	const TArray<TSharedPtr<FJsonValue>>* Off = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O.IsValid() || !O->TryGetArrayField(TEXT("offset_m"), Off) || Off->Num() != 2) { OutError = FString::Printf(TEXT("%s/report.json has no offset_m [x, y]"), *RoadsDir); return false; }
	const double Ox = (*Off)[0]->AsNumber(), Oy = (*Off)[1]->AsNumber();
	if (!(FMath::Abs(Ox - F.OffX) <= 1e-3) || !(FMath::Abs(Oy - F.OffY) <= 1e-3))
	{
		OutError = FString::Printf(TEXT("the roads in %s were meshed for another square (frame offset %.3f, %.3f m; this terrain's is %.3f, %.3f m)"), *RoadsDir, Ox, Oy, F.OffX, F.OffY);
		return false;
	}
	Out = MakeUnique<FHtsMeshCells>(F.Geo);
	if (!Out->ReadHrc(RoadsDir, OutError)) { Out.Reset(); return false; }
	return true;
}

bool HtsCorridorLevel::UpdateRoads(const FPlan& P, const FString& RoadsDir, FString& OutReport, FString& OutError)
{
	TUniquePtr<FHtsMeshCells> Roads;
	if (!ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	FHtsImportSettings S = LevRoadImport(P);
	S.bSpawnActors = false;
	S.SlotMaterials.Add(HtsSlots::Skirt, TEXT("/Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_VERGE"));      // as CreateLevel left it
	if (Roads->CellCount() == 0) { OutError = FString::Printf(TEXT("no road cell in %s"), *RoadsDir); return false; }
	for (const TPair<FIntPoint, FHtsMeshCells::FCell>& C : Roads->All())
	{
		const FString Asset = S.AssetFolder / FString::Printf(TEXT("SM_RoadCell_%d_%d"), C.Key.X, C.Key.Y);
		if (!FPackageName::DoesPackageExist(Asset)) { OutError = FString::Printf(TEXT("%s is not in the project: a new cell needs its actor too (CreateCorridorLevel)"), *Asset); return false; }
	}
	const int32 Built = FHtsCellImporter::Import(*Roads, S);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"cells\":%d,\"meshes\":%d}"), *P.Map, Roads->CellCount(), Built);
	if (Built != Roads->CellCount()) { OutError = FString::Printf(TEXT("%d of %d road cells were built (see the log)"), Built, Roads->CellCount()); return false; }
	return true;
}

FVector HtsCorridorLevel::VertexWorldCm(const FPlan& P, int32 Col, int32 Row, uint16 V)
{
	return P.CornerCm() + FVector(Col * P.QuadM * 100.0, Row * P.QuadM * 100.0, (double(V) - 32768.0) * P.ZScale / 128.0);
}

FVector HtsCorridorLevel::StartWorldCm(const FPlan& P, const TArray<uint16>& Heights)
{
	const bool bTerrain = P.Verts >= 2 && Heights.Num() == int64(P.Verts) * P.Verts;
	const double Z = FMath::Max(P.StartGrid.Z, bTerrain ? LevTerrainM(P, Heights, P.StartGrid.X, P.StartGrid.Y) : P.StartGrid.Z) + LevStartAboveM;
	return GridToWorldCm(P.StartGrid.X, P.StartGrid.Y, Z);
}


	/** A data texture beside the maps: BGRA8 source, linear, BC7 with a mip chain, bilinear, never streamed (Kumaon's ue_import_biome.py). Made or overwritten; not saved. */
	UTexture2D* LevDataTexture(const FString& Name, int32 Size, const TArray64<uint8>& Bgra, bool& bOutNew)
	{
		const FString Path = FString(HtsCorridorLevel::MapFolder) + Name;
		UPackage* Pkg = CreatePackage(*Path);
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, *(Path + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		bOutNew = T == nullptr;
		if (!T) T = NewObject<UTexture2D>(Pkg, *Name, RF_Public | RF_Standalone | RF_Transactional);
		T->PreEditChange(nullptr);
		T->Source.Init(Size, Size, 1, 1, TSF_BGRA8, Bgra.GetData());
		T->SRGB = false;
		T->CompressionSettings = TC_BC7;
		T->MipGenSettings = TMGS_SimpleAverage;
		T->Filter = TF_Bilinear;
		T->NeverStream = true;
		T->PostEditChange();
		T->MarkPackageDirty();
		if (bOutNew) FAssetRegistryModule::AssetCreated(T);
		return T;
	}

	/** The corridor's ground-use texture (T_<map>_GroundUse beside the map) from CorridorBuild's ground_use files beside the .r16, and the landscape material instance's GroundTex /
	 *  DataOffsetM / DataSizeM set to it, both saved (G1, 31 Oct: without the layer the instance's grass weight was 1 on the carriageway and grass grew through the road, t8_hairpin_near).
	 *  Refuses a missing layer, a layer of another square, a material that is not an instance, a parent without the square parameters, and a verge rule that is off. */
	bool LevGroundUseTexture(const HtsCorridorLevel::FPlan& P, UMaterialInterface* Material, FString& OutInfo, FString& OutError)
	{
		HtsCorridorRoads::FGroundUse G;
		if (!HtsCorridorRoads::LoadGroundUse(FPaths::GetPath(P.R16) / TEXT("ground_use.json"), G, OutError)) { OutError = FString::Printf(TEXT("ground use: %s (a build older than the ground-use layer of 31 Oct: run -Task=CorridorBuild again)"), *OutError); return false; }
		const double SideM = (P.Verts - 1) * P.QuadM;
		if (!FMath::IsNearlyEqual(G.X0, P.X0, 1e-3) || !FMath::IsNearlyEqual(G.Y0, P.Y0, 1e-3) || !FMath::IsNearlyEqual(G.TexelM * G.Size, SideM, 1e-3)) { OutError = TEXT("ground use: the layer's square is not the terrain's"); return false; }
		UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(Material);
		if (!MI) { OutError = TEXT("ground use: the landscape material must be the corridor's instance (-Task=CorridorMaterial): the layer is set on it"); return false; }
		UMaterial* Parent = MI->GetMaterial();
		FLinearColor OffDef; float SizeDef = 0.f, VergeBare = 0.f;
		if (!Parent || !Parent->GetVectorParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("DataOffsetM"))), OffDef) || !Parent->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("DataSizeM"))), SizeDef))
		{
			OutError = TEXT("ground use: the parent material has no DataOffsetM / DataSizeM: regenerate M_HTS_LandscapeAuto with Tools/kumaon/ue_landscape_material.py (the data textures' square is a parameter since 31 Oct)"); return false;
		}
		if (!MI->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("VergeBareM"))), VergeBare) || VergeBare < 2.0) { OutError = FString::Printf(TEXT("ground use: the instance's VergeBareM is %.1f (the verge rule is off): run -Task=CorridorMaterial again"), VergeBare); return false; }
		TArray64<uint8> Bgra; Bgra.SetNumUninitialized(G.Rgba.Num());
		for (int64 i = 0; i + 3 < G.Rgba.Num(); i += 4) { Bgra[i] = G.Rgba[i + 2]; Bgra[i + 1] = G.Rgba[i + 1]; Bgra[i + 2] = G.Rgba[i]; Bgra[i + 3] = G.Rgba[i + 3]; }
		const FString Name = TEXT("T_") + P.Name + TEXT("_GroundUse"), Path = FString(HtsCorridorLevel::MapFolder) + Name;
		bool bNew = false;
		UTexture2D* T = LevDataTexture(Name, G.Size, Bgra, bNew);
		UPackage* Pkg = T->GetOutermost();
		MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("GroundTex"))), T);
		MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("DataOffsetM"))), FLinearColor(float(-P.X0), float(P.Y0), 0.f, 1.f));     // game x = grid x, game y = -grid y: v = 0 at the north edge y0
		MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("DataSizeM"))), float(SideM));
		MI->PostEditChange();
		MI->MarkPackageDirty();
		if (!UEditorLoadingAndSavingUtils::SavePackages({ Pkg, MI->GetOutermost() }, false)) { OutError = TEXT("ground use: the texture or the material instance could not be saved (see the log)"); return false; }
		OutInfo = FString::Printf(TEXT("%s: %d x %d texels of %.3f m, %lld road, %lld bare face; %s GroundTex -> it, DataOffsetM (%.0f, %.0f), DataSizeM %.0f, VergeBareM %.1f"), *Path, G.Size, G.Size, G.TexelM, G.RoadTexels, G.BareTexels, *MI->GetPathName(), -P.X0, P.Y0, SideM, VergeBare);
		return true;
	}

	/** A point (game metres) inside a road surface triangle (the strips' carriageway and the junction surfaces) of the cells. */
	bool LevOnRoadSurface(const FHtsMeshCells& Roads, double X, double Y)
	{
		const FHtsMeshCells::FCell* Cell = Roads.All().Find(Roads.KeyOf(X, Y));
		if (!Cell) return false;
		for (const auto& Sl : Cell->TrisBySlot)
		{
			const bool bSurface = Sl.Key < HtsSlots::Skirt || (Sl.Key >= HtsSlots::JunctionNH && Sl.Key <= HtsSlots::JunctionTRK);
			if (!bSurface) continue;
			for (int32 t = 0; t + 2 < Sl.Value.Num(); t += 3)
			{
				const FVector3d& A = Cell->P[Sl.Value[t]]; const FVector3d& B = Cell->P[Sl.Value[t + 1]]; const FVector3d& Cc = Cell->P[Sl.Value[t + 2]];
				const double D1 = (B.X - A.X) * (Y - A.Y) - (B.Y - A.Y) * (X - A.X), D2 = (Cc.X - B.X) * (Y - B.Y) - (Cc.Y - B.Y) * (X - B.X), D3 = (A.X - Cc.X) * (Y - Cc.Y) - (A.Y - Cc.Y) * (X - Cc.X);
				if ((D1 >= 0.0 && D2 >= 0.0 && D3 >= 0.0) || (D1 <= 0.0 && D2 <= 0.0 && D3 <= 0.0)) return true;
			}
		}
		return false;
	}
bool HtsCorridorLevel::ReadGrid(const FString& TerrainJson, HtsGeodesy::FTransverseMercator& Out, FString& OutError)
{
	FString Text, Kind;
	TSharedPtr<FJsonObject> O;
	const TSharedPtr<FJsonObject>* G = nullptr;
	HtsGeodesy::FTransverseMercator T;
	if (!FFileHelper::LoadFileToString(Text, *TerrainJson) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O.IsValid() || !O->TryGetObjectField(TEXT("grid"), G)
		|| !(*G)->TryGetStringField(TEXT("kind"), Kind) || Kind != TEXT("transverse_mercator_ground") || !(*G)->TryGetNumberField(TEXT("lat0"), T.Lat0Deg) || !(*G)->TryGetNumberField(TEXT("lon0"), T.Lon0Deg) || !(*G)->TryGetNumberField(TEXT("k0"), T.K0)
		|| !(FMath::Abs(T.Lat0Deg) <= 84.0 && FMath::Abs(T.Lon0Deg) <= 180.0 && T.K0 > 0.9 && T.K0 < 1.1))
	{
		OutError = FString::Printf(TEXT("%s has no usable \"grid\" (transverse_mercator_ground with lat0, lon0, k0)"), *TerrainJson);
		return false;
	}
	Out = T;
	return true;
}

/** The tree share of the square from the land-cover tile (WorldCover class 10 = tree cover), Size x Size, row 0 = north. */
static bool LevTreeCover(const HtsCorridorLevel::FPlan& P, const FString& TerrainJson, const FString& Tif, int32 Size, TArray<uint8>& Cover, HtsTreeCover::FClassMap& Map, FString& OutError)
{
	HtsGeodesy::FTransverseMercator Grid;
	if (!HtsCorridorLevel::ReadGrid(TerrainJson, Grid, OutError)) return false;
	const double SideM = (P.Verts - 1) * P.QuadM;
	double LatMin, LatMax, LonMin, LonMax;
	HtsTreeCover::SquareBox(Grid, P.X0, P.Y0, SideM, LatMin, LatMax, LonMin, LonMax);
	// 0.001 deg of margin (about 100 m): the box is taken from points along the edges
	if (!HtsTreeCover::ReadGeoTiffWindow(Tif, LatMin - 0.001, LatMax + 0.001, LonMin - 0.001, LonMax + 0.001, Map, OutError)) return false;
	return HtsTreeCover::BuildCover(Map, Grid, P.X0, P.Y0, SideM, Size, 2, 10, Cover, OutError);
}

bool HtsCorridorLevel::BuildTrees(const FPlan& P, const FString& TerrainJson, const FString& LandCoverTif, const FString& FixturesJson, const FBox2d& Box, const FString& OutDir, FString& OutInfo, FString& OutError, const FString& WaterDir)
{
	if (OutDir.IsEmpty()) { OutError = TEXT("trees: no output folder"); return false; }
	HtsCorridorRoads::FGroundUse Ground;
	if (!HtsCorridorRoads::LoadGroundUse(FPaths::GetPath(P.R16) / TEXT("ground_use.json"), Ground, OutError)) { OutError = TEXT("trees: ") + OutError; return false; }
	FString Fixtures; TArray<FVector> KeepOut;
	if (!FFileHelper::LoadFileToString(Fixtures, *FixturesJson)) { OutError = TEXT("trees: the fixtures file does not read: ") + FixturesJson; return false; }
	if (!HtsCorridorTrees::KeepOutFromSites(Fixtures, KeepOut, OutError)) return false;
	if (!WaterDir.IsEmpty())
	{
		FString Rivers, Lakes;
		if (!FFileHelper::LoadFileToString(Rivers, *(WaterDir / TEXT("water_rivers.json"))) || !FFileHelper::LoadFileToString(Lakes, *(WaterDir / TEXT("water_lakes.json")))) { OutError = TEXT("trees: no water level files in ") + WaterDir; return false; }
		if (!HtsCorridorTrees::KeepOutFromWater(Rivers, Lakes, KeepOut, OutError)) return false;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = TEXT("trees: the .r16 does not read"); return false; }
	TArray<uint16> Heights; Heights.SetNumUninitialized(P.Verts * P.Verts);
	FMemory::Memcpy(Heights.GetData(), Bytes.GetData(), Bytes.Num());
	TArray<uint8> Cover; HtsTreeCover::FClassMap Map;
	if (!LevTreeCover(P, TerrainJson, LandCoverTif, 4096, Cover, Map, OutError)) return false;
	HtsCorridor::FTerrain T; T.Verts = P.Verts; T.QuadM = P.QuadM; T.X0 = P.X0; T.Y0 = P.Y0; T.ActorZM = P.ActorZM; T.ZScale = P.ZScale;
	FHtsEnvInstances Trees;
	if (!HtsCorridorTrees::Place(T, Heights, Cover, 4096, Ground, Box, KeepOut, Trees, OutError)) return false;
	IFileManager::Get().MakeDirectory(*OutDir, true);
	TArray<FString> Old;
	IFileManager::Get().FindFiles(Old, *(OutDir / TEXT("forest_*.json")), true, false);
	for (const FString& F : Old) IFileManager::Get().Delete(*(OutDir / F));
	for (const TPair<FIntPoint, FHtsInstanceFile>& B : Trees.Blocks)
		if (!FHtsEnvGen::SaveBlock(B.Value, OutDir / FString::Printf(TEXT("forest_%d_%d.json"), B.Key.X, B.Key.Y), OutError)) return false;
	int64 Conifer = 0;
	for (const TPair<FString, int64>& M : Trees.PerMesh) if (M.Key.StartsWith(TEXT("CO_"))) Conifer += M.Value;
	const double AreaHa = (Box.Max.X - Box.Min.X) * (Box.Max.Y - Box.Min.Y) / 10000.0;
	OutInfo = FString::Printf(TEXT("%lld trees (%lld conifer) in %.0f ha, %d meshes, %d files in %s"), Trees.Total, Conifer, AreaHa, Trees.PerMesh.Num(), Trees.Blocks.Num(), *OutDir);
	return true;
}

bool HtsCorridorLevel::SetTreeCover(const FPlan& P, const FString& TerrainJson, const FString& LandCoverTif, const FString& MaterialPath, FString& OutInfo, FString& OutError)
{
	UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(LoadObject<UMaterialInterface>(nullptr, *MaterialPath));
	UMaterial* Parent = MI ? MI->GetMaterial() : nullptr;
	FLinearColor OffDef; float SizeDef = 0.f; UTexture* TexDef = nullptr;
	if (!Parent || !Parent->GetVectorParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("DataOffsetM"))), OffDef) || !Parent->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("DataSizeM"))), SizeDef)
		|| !Parent->GetTextureParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("BiomeTex"))), TexDef))
	{
		OutError = FString::Printf(TEXT("tree cover: %s must be the corridor's material instance (-Task=CorridorMaterial)"), *MaterialPath);
		return false;
	}
	const double SideM = (P.Verts - 1) * P.QuadM;
	constexpr int32 Size = 4096;                  // 7.9 m on the 32.5 km square: the data is 10 m
	TArray<uint8> Cover; HtsTreeCover::FClassMap Map;
	if (!LevTreeCover(P, TerrainJson, LandCoverTif, Size, Cover, Map, OutError)) return false;
	TArray64<uint8> Bgra; Bgra.SetNumZeroed(int64(Size) * Size * 4);
	double Sum = 0.0;
	for (int64 i = 0; i < Cover.Num(); ++i) { Bgra[i * 4 + 2] = Cover[i]; Bgra[i * 4 + 3] = 255; Sum += Cover[i]; }          // R = tree cover (the material takes max(R, G))
	bool bNew = false;
	const FString Name = TEXT("T_") + P.Name + TEXT("_TreeCover");
	UTexture2D* T = LevDataTexture(Name, Size, Bgra, bNew);
	MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("BiomeTex"))), T);
	MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("DataOffsetM"))), FLinearColor(float(-P.X0), float(P.Y0), 0.f, 1.f));
	MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("DataSizeM"))), float(SideM));
	for (const HtsCorridorMaterial::FParam& Pm : HtsCorridorMaterial::Params())
		for (const TCHAR* Forest : { TEXT("RockUnderForest"), TEXT("ForestFloorAmount"), TEXT("ForestStartAltM"), TEXT("ForestFullAltM"), TEXT("CanopyNearM"), TEXT("CanopyFarM") })
			if (FCString::Strcmp(Pm.Name, Forest) == 0) MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(Pm.Name)), float(Pm.Value));
	MI->PostEditChange();
	MI->MarkPackageDirty();
	if (!UEditorLoadingAndSavingUtils::SavePackages({ T->GetOutermost(), MI->GetOutermost() }, false)) { OutError = TEXT("tree cover: the texture or the material instance could not be saved (see the log)"); return false; }
	OutInfo = FString::Printf(TEXT("%s: %d x %d texels of %.2f m, %.1f %% tree cover (WorldCover window %d x %d); %s BiomeTex -> it"), *T->GetPathName(), Size, Size, SideM / Size, 100.0 * Sum / (255.0 * Cover.Num()), Map.W, Map.H, *MI->GetPathName());
	return true;
}

bool HtsCorridorLevel::SetGroundUse(const FPlan& P, const FString& MaterialPath, FString& OutInfo, FString& OutError)
{
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
	if (!Material) { OutError = FString::Printf(TEXT("ground use: the material %s does not load"), *MaterialPath); return false; }
	return LevGroundUseTexture(P, Material, OutInfo, OutError);
}

bool HtsCorridorLevel::CreateLevel(const FPlan& P, const FString& MaterialPath, const FString& RoadsDir, bool bReplace, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	// everything is checked before the new map exists
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	TUniquePtr<FHtsMeshCells> Roads;
	if (!RoadsDir.IsEmpty() && !ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	const FString RoadDir = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(RoadAssetFolder(P.Map) + TEXT("/")));
	const FString MapFile = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(P.Map, FPackageName::GetMapPackageExtension()));
	// a World Partition map writes its default HLOD layers beside itself: <Name>_HLODLayer_Instanced / _Merged
	TArray<FString> Hlod;
	IFileManager::Get().FindFiles(Hlod, *(FPaths::GetPath(MapFile) / (FPackageName::GetShortName(P.Map) + TEXT("_HLODLayer_*.uasset"))), true, false);
	for (FString& F : Hlod) F = FPaths::GetPath(MapFile) / F;
	if (bReplace)
	{
		for (const FString& F : Hlod)
		{
			if (!IFileManager::Get().Delete(*F, false, true, true)) { OutError = FString::Printf(TEXT("replace: %s could not be deleted"), *F); return false; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: replace: deleted %s"), *F);
		}
		Hlod.Reset();
		// only what this tool made under this one name (the map path was checked: one name directly in the corridor folder)
		if (IFileManager::Get().FileExists(*MapFile)) { if (!IFileManager::Get().Delete(*MapFile, false, true, true)) { OutError = FString::Printf(TEXT("replace: %s could not be deleted"), *MapFile); return false; } UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: replace: deleted %s"), *MapFile); }
		for (const FString& Dir : { LevExternalDir(TEXT("__ExternalActors__"), P.Map), LevExternalDir(TEXT("__ExternalObjects__"), P.Map), RoadDir })
		{
			if (!IFileManager::Get().DirectoryExists(*Dir)) continue;
			if (!IFileManager::Get().DeleteDirectory(*Dir, false, true)) { OutError = FString::Printf(TEXT("replace: %s could not be deleted (open in another program?)"), *Dir); return false; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: replace: deleted %s"), *Dir);
		}
	}
	// (after a replace the file system decides: the package cache of this process still lists the deleted map; found by the replace break run, which then made no map at all)
	if ((!bReplace && FPackageName::DoesPackageExist(P.Map)) || IFileManager::Get().FileExists(*MapFile)) { OutError = FString::Printf(TEXT("map %s exists already: this tool only makes new maps (pick another -Map name, or -Replace)"), *P.Map); return false; }
	if (Hlod.Num() > 0) { OutError = FString::Printf(TEXT("%s is left over from an earlier map of that name (pick another -Map name, or -Replace)"), *Hlod[0]); return false; }
	for (const TCHAR* Kind : { TEXT("__ExternalActors__"), TEXT("__ExternalObjects__") })
	{
		const FString Dir = LevExternalDir(Kind, P.Map);
		if (IFileManager::Get().DirectoryExists(*Dir)) { OutError = FString::Printf(TEXT("%s is left over from an earlier map of that name: its actors would join the new map (remove it or pick another -Map name)"), *Dir); return false; }
	}
	if (Roads.IsValid())
	{
		TArray<FString> Left;
		IFileManager::Get().FindFilesRecursive(Left, *RoadDir, TEXT("*.uasset"), true, false);
		if (Left.Num() > 0) { OutError = FString::Printf(TEXT("%s holds %d road assets of an earlier run (pick another -Map name, or -Replace)"), *RoadDir, Left.Num()); return false; }
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	UMaterialInterface* Material = MaterialPath.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
	if (!MaterialPath.IsEmpty() && !Material) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor level: material %s not found: the landscape gets the engine default"), *MaterialPath);
	// the ground-use layer: the material's road-distance field over this square (the texture beside the map, the instance set to it), before the map is made
	FString GroundInfo;
	if (!LevGroundUseTexture(P, Material, GroundInfo, OutError)) return false;
	UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: ground use: %s"), *GroundInfo);

	UWorld* World = GEditor->NewMap(/*bIsPartitionedWorld*/ true);
	if (!World || !World->GetWorldPartition()) { OutError = TEXT("the editor did not make a World Partition map"); return false; }
	// G12: the map's own game mode, set on every build (a -Replace makes a new map); the class is the game module's, loaded by path since the plugin does not link it
	{
		UClass* Gm = LoadClass<AGameModeBase>(nullptr, LevGameMode);
		if (!Gm) { OutError = FString::Printf(TEXT("the game mode class %s does not load: the map would play without a truck"), LevGameMode); return false; }
		World->GetWorldSettings()->DefaultGameMode = Gm;
		World->GetWorldSettings()->MarkPackageDirty();
	}

	TMap<FGuid, TArray<uint16>> HeightLayers;
	HeightLayers.Add(FGuid(), H);
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayers;
	MaterialLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
	ALandscape* Landscape = World->SpawnActor<ALandscape>(P.CornerCm(), FRotator::ZeroRotator);
	if (!Landscape) { OutError = TEXT("the landscape actor could not be spawned"); return false; }
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorRelativeScale3D(P.ScaleCm());
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((P.Verts * P.Verts) / (2048 * 2048) + 1), (uint32)2);
	Landscape->Import(FGuid::NewGuid(), 0, 0, P.Verts - 1, P.Verts - 1, LevSectionsPerComponent, LevQuadsPerSection, HeightLayers, *P.R16, MaterialLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!Info) { OutError = TEXT("no landscape info after the import"); return false; }
	Info->UpdateLayerInfoMap(Landscape);
	const FString Short = FPackageName::GetShortName(P.Map);
	Landscape->SetActorLabel(Short + TEXT("_Landscape"));
	// as Kumaon (Docs/ARTIST_GUIDE.md): edit layer 0 belongs to the pipeline, artists sculpt on the layer above
	if (Landscape->GetLayerIndex(FName(TEXT("Artist_Sculpt"))) == INDEX_NONE) Landscape->CreateLayer(FName(TEXT("Artist_Sculpt")));
	if (ULandscapeSubsystem* LS = World->GetSubsystem<ULandscapeSubsystem>()) if (LS->IsGridBased()) LS->ChangeGridSize(Info, LevGridComponents);
	// the edit layers are merged on the GPU into the heightmap the game draws (LevRenderedHeight). A run that cannot render (a -nullrhi commandlet) leaves that to MergeLayers
	// in the editor (hts.Corridor.MergeLayers); CheckLevel fails until it is done. (With -AllowCommandletRendering the merge of the 32 km landscape crashed in the renderer, 30 Oct.)
	const bool bMerge = FApp::CanEverRender();
	if (bMerge) Landscape->ForceLayersFullUpdate();
	int32 RenderSamples = 0, RenderMissing = 0;
	const double RenderWorstCm = bMerge ? LevRenderedWorstCm(Info, P, H, 0, RenderSamples, RenderMissing) : -1.0;
	if (!bMerge) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor level: the landscape's edit layers are not merged here (no rendering): the game draws it flat until hts.Corridor.MergeLayers runs in the editor"));

	FVector StartCm = FVector::ZeroVector;
	if (P.bStart)
	{
		StartCm = StartWorldCm(P, H);
		APlayerStart* Start = World->SpawnActor<APlayerStart>(StartCm, FRotator(0.0, P.StartYawDeg, 0.0));
		if (!Start) { OutError = TEXT("the player start could not be spawned"); return false; }
		Start->SetActorLabel(Short + TEXT("_RouteStart"));
	}

	// read-back: the collision heights (what a wheel stands on) at 5 x 5 vertices against the .r16, before and independent of the save
	int32 Samples = 0, Missing = 0;
	double WorstCm = 0.0;
	for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
	{
		const int32 Col = FMath::Min(i * (P.Verts - 1) / 4, P.Verts - 2), Row = FMath::Min(j * (P.Verts - 1) / 4, P.Verts - 2);
		const FVector W = VertexWorldCm(P, Col, Row, H[int64(Row) * P.Verts + Col]);
		const TOptional<float> Got = Landscape->GetHeightAtLocation(FVector(W.X, W.Y, 0.0), EHeightfieldSource::Editor);
		++Samples;
		if (!Got.IsSet()) { ++Missing; continue; }
		WorstCm = FMath::Max(WorstCm, FMath::Abs(double(Got.GetValue()) - W.Z));
	}
	int32 Proxies = 0, Components = 0;
	for (TActorIterator<ALandscapeStreamingProxy> It(World); It; ++It) { ++Proxies; Components += It->LandscapeComponents.Num(); }

	bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	// the roads go into the saved map (their actors get the map's external packages), then the map is saved again
	int32 RoadMeshes = 0, RoadActors = 0, BridgesInFile = 0, BridgeActors = 0; int64 BridgeInstances = 0; TArray<FString> BridgeMissing;
	if (bSaved && Roads.IsValid())
	{
		if (GEditor->GetEditorWorldContext().World() != World) { OutError = TEXT("the editor world is not the new map: no road actors are spawned"); return false; }
		const HtsCorridorRoads::FFrame F = FrameOf(P);
		FHtsImportSettings S = LevRoadImport(P);
		S.ActorFolder = TEXT("Roads_Corridor");
		S.OriginOffsetM = FVector2d(F.OffX, F.OffY);
		const FString Verge = LevVergeMaterial();
		if (!Verge.IsEmpty()) S.SlotMaterials.Add(HtsSlots::Skirt, Verge);
		RoadMeshes = FHtsCellImporter::Import(*Roads, S);
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) RoadActors += It->GetFolderPath().ToString().StartsWith(S.ActorFolder) ? 1 : 0;
		// R6 step 4 (31 Oct 2026): the bridge kit's pieces per bridge road (roads/bridge_instances.json from HtsBridgeGlue): one actor per built bridge, an instanced static mesh component per piece
		const FString BFile = RoadsDir / TEXT("bridge_instances.json");
		if (FPaths::FileExists(BFile))
		{
			TArray<FBridgePlacement> Br; FString Be;
			if (!ReadBridgeInstances(BFile, Br, Be)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor level: bridges: %s"), *Be); }
			else
			{
				for (const FBridgePlacement& B : Br) BridgesInFile += B.bBuilt ? 1 : 0;
				PlaceBridges(World, Br, LevBridgeKit, BridgeActors, BridgeInstances, BridgeMissing, TEXT("Bridges_Corridor"), FVector(F.OffX * 100.0, F.OffY * 100.0, 0.0));      // G14k (31 Oct): the kit stands where the road cells stand: the frame offset too (it was placed 4 m beside the deck on this square: the bridge-builder's "a deck beside the kit")
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level: bridges: %d built bridges in the file, %d actors with %lld kit-piece instances, %d pieces missing from %s%s%s"), BridgesInFile, BridgeActors, BridgeInstances, BridgeMissing.Num(), LevBridgeKit, BridgeMissing.Num() ? TEXT(": ") : TEXT(""), *FString::Join(BridgeMissing, TEXT(", ")));
			}
		}
		bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	}
	TArray<FString> ActorFiles;
	IFileManager::Get().FindFilesRecursive(ActorFiles, *LevExternalDir(TEXT("__ExternalActors__"), P.Map), TEXT("*.uasset"), true, false);
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);          // one height step, at least 1 cm (float precision at 2 km is 0.02 cm)
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"saved\":%s,\"actor_files\":%d,\"road_cells\":%d,\"road_meshes\":%d,\"road_actors\":%d,\"verts\":%d,\"quad_m\":%g,\"extent_m\":%.1f,\"components\":%d,\"streaming_proxies\":%d,\"material\":\"%s\",")
		TEXT("\"start_cm\":[%.1f,%.1f,%.1f],\"start_yaw_deg\":%.2f,\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"rendered\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f},\"seconds\":%.1f}"),
		*P.Map, bSaved ? TEXT("true") : TEXT("false"), ActorFiles.Num(), Roads.IsValid() ? Roads->CellCount() : 0, RoadMeshes, RoadActors, P.Verts, P.QuadM, (P.Verts - 1) * P.QuadM, Components, Proxies, Material ? *Material->GetPathName() : TEXT("none"),
		StartCm.X, StartCm.Y, StartCm.Z, P.StartYawDeg, Samples, Missing, WorstCm, TolCm, RenderSamples, RenderMissing, RenderWorstCm, FPlatformTime::Seconds() - T0);
	if (OutReport.EndsWith(TEXT("}"))) OutReport.InsertAt(OutReport.Len() - 1, FString::Printf(TEXT(",\"bridges\":{\"in_file\":%d,\"actors\":%d,\"instances\":%lld,\"missing_pieces\":%d}"), BridgesInFile, BridgeActors, BridgeInstances, BridgeMissing.Num()));
	if (!bSaved) { OutError = TEXT("the map or one of its actor packages could not be saved (see the log)"); return false; }
	if (BridgeMissing.Num() > 0) { OutError = FString::Printf(TEXT("bridge kit pieces missing from %s: %s"), LevBridgeKit, *FString::Join(BridgeMissing, TEXT(", "))); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("read-back: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	if (bMerge && (RenderMissing > 0 || RenderWorstCm > TolCm)) { OutError = FString::Printf(TEXT("the RENDERED heightmap (the merged edit layers) is not the terrain: %d of %d vertices missing, worst %.1f cm off: the game would draw it flat (run with -AllowCommandletRendering, not -nullrhi)"), RenderMissing, RenderSamples, RenderWorstCm); return false; }
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components in streaming proxies, %d expected"), Components, WantComponents); return false; }
	if (Roads.IsValid() && (RoadMeshes != Roads->CellCount() || RoadActors != Roads->CellCount())) { OutError = FString::Printf(TEXT("roads: %d cells, %d meshes built, %d actors placed"), Roads->CellCount(), RoadMeshes, RoadActors); return false; }
	return true;
}

bool HtsCorridorLevel::AddTile(const FPlan& P, const FString& MaterialPath, const FString& RoadsDir, const FString& Tile, double DxM, double DyM, bool bReplaceTile, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (Tile.IsEmpty() || Tile.Len() > 24 || !Tile.StartsWith(TEXT("T_"))) { OutError = FString::Printf(TEXT("tile: the name must be T_<i>_<j> (got %s)"), *Tile); return false; }
	for (TCHAR C : Tile) if (!FChar::IsAlnum(C) && C != TEXT('_') && C != TEXT('-')) { OutError = FString::Printf(TEXT("tile: letters, digits, _ and - only (got %s)"), *Tile); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist: CreateCorridorLevel makes it (tile 0, 0), AddCorridorTile adds to it"), *P.Map); return false; }
	TUniquePtr<FHtsMeshCells> Roads;
	if (!RoadsDir.IsEmpty() && !ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	const FString Short = FPackageName::GetShortName(P.Map);
	// the tile's own material instance (the ground-use texture and its square are per tile), a child of the corridor instance, beside the map
	UMaterialInterface* Parent = MaterialPath.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
	if (!Parent) { OutError = FString::Printf(TEXT("tile: the material %s does not load (the corridor instance of -Task=CorridorMaterial)"), *MaterialPath); return false; }
	const FString MiName = TEXT("MI_") + Short + TEXT("_") + Tile, MiPath = FString(MapFolder) + MiName;
	UMaterialInstanceConstant* MI = LoadObject<UMaterialInstanceConstant>(nullptr, *(MiPath + TEXT(".") + MiName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!MI)
	{
		UPackage* MiPkg = CreatePackage(*MiPath);
		MI = NewObject<UMaterialInstanceConstant>(MiPkg, *MiName, RF_Public | RF_Standalone | RF_Transactional);
		MI->SetParentEditorOnly(Parent);
		MI->PostEditChange(); MI->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(MI);
	}
	FString GroundInfo;
	if (!LevGroundUseTexture(P, MI, GroundInfo, OutError)) return false;
	UE_LOG(LogHtsWorldGen, Log, TEXT("corridor tile %s: ground use: %s"), *Tile, *GroundInfo);
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { AActor::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	const FString LandscapeLabel = Short + TEXT("_") + Tile + TEXT("_Landscape"), Prefix = Tile + TEXT("/");
	// what the tile holds already
	int32 Old = 0;
	TArray<AActor*> OldActors;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		const bool bFolder = A->GetFolderPath().ToString().StartsWith(Prefix);
		const bool bLand = (A->IsA<ALandscape>() && A->GetActorLabel() == LandscapeLabel) || (A->IsA<ALandscapeStreamingProxy>() && Cast<ALandscapeStreamingProxy>(A)->GetLandscapeActor() && Cast<ALandscapeStreamingProxy>(A)->GetLandscapeActor()->GetActorLabel() == LandscapeLabel);
		if (bFolder || bLand) { ++Old; OldActors.Add(A); }
	}
	if (Old > 0 && !bReplaceTile) { OutError = FString::Printf(TEXT("tile %s holds %d actors already (pick -Replace=tile to rebuild it)"), *Tile, Old); return false; }
	for (AActor* A : OldActors) World->DestroyActor(A);
	if (Old > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor tile %s: replace: %d actors removed"), *Tile, Old);
	const FVector OffsetCm(DxM * 100.0, DyM * 100.0, 0.0);
	TMap<FGuid, TArray<uint16>> HeightLayers;
	HeightLayers.Add(FGuid(), H);
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayers;
	MaterialLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
	ALandscape* Landscape = World->SpawnActor<ALandscape>(P.CornerCm() + OffsetCm, FRotator::ZeroRotator);
	if (!Landscape) { OutError = TEXT("the landscape actor could not be spawned"); return false; }
	Landscape->LandscapeMaterial = MI;
	Landscape->SetActorRelativeScale3D(P.ScaleCm());
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((P.Verts * P.Verts) / (2048 * 2048) + 1), (uint32)2);
	Landscape->Import(FGuid::NewGuid(), 0, 0, P.Verts - 1, P.Verts - 1, LevSectionsPerComponent, LevQuadsPerSection, HeightLayers, *P.R16, MaterialLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!Info) { OutError = TEXT("no landscape info after the import"); return false; }
	Info->UpdateLayerInfoMap(Landscape);
	Landscape->SetActorLabel(LandscapeLabel);
	if (Landscape->GetLayerIndex(FName(TEXT("Artist_Sculpt"))) == INDEX_NONE) Landscape->CreateLayer(FName(TEXT("Artist_Sculpt")));
	if (ULandscapeSubsystem* LS = World->GetSubsystem<ULandscapeSubsystem>()) if (LS->IsGridBased()) LS->ChangeGridSize(Info, LevGridComponents);
	if (!FApp::CanEverRender()) UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor tile %s: the landscape's edit layers are not merged here (no rendering): hts.Corridor.MergeLayers in the editor"), *Tile);
	int32 Samples = 0, Missing = 0;
	double WorstCm = 0.0;
	for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
	{
		const int32 Col = FMath::Min(i * (P.Verts - 1) / 4, P.Verts - 2), Row = FMath::Min(j * (P.Verts - 1) / 4, P.Verts - 2);
		const FVector W = VertexWorldCm(P, Col, Row, H[int64(Row) * P.Verts + Col]) + OffsetCm;
		const TOptional<float> Got = Landscape->GetHeightAtLocation(FVector(W.X, W.Y, 0.0), EHeightfieldSource::Editor);
		++Samples;
		if (!Got.IsSet()) { ++Missing; continue; }
		WorstCm = FMath::Max(WorstCm, FMath::Abs(double(Got.GetValue()) - W.Z));
	}
	int32 Proxies = 0, Components = 0;
	for (TActorIterator<ALandscapeStreamingProxy> It(World); It; ++It) if (It->GetLandscapeActor() == Landscape) { ++Proxies; Components += It->LandscapeComponents.Num(); }
	bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	int32 RoadMeshes = 0, RoadActors = 0, BridgesInFile = 0, BridgeActors = 0; int64 BridgeInstances = 0; TArray<FString> BridgeMissing;
	if (bSaved && Roads.IsValid())
	{
		if (GEditor->GetEditorWorldContext().World() != World) { OutError = TEXT("the editor world is not the map: no road actors are spawned"); return false; }
		const HtsCorridorRoads::FFrame F = FrameOf(P);
		FHtsImportSettings Sx = LevRoadImport(P);
		Sx.AssetFolder /= Tile;
		Sx.ActorFolder = Prefix + TEXT("Roads_Corridor");
		Sx.OriginOffsetM = FVector2d(F.OffX + DxM, F.OffY + DyM);
		const FString Verge = LevVergeMaterial();
		if (!Verge.IsEmpty()) Sx.SlotMaterials.Add(HtsSlots::Skirt, Verge);
		RoadMeshes = FHtsCellImporter::Import(*Roads, Sx);
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) RoadActors += It->GetFolderPath().ToString().StartsWith(Sx.ActorFolder) ? 1 : 0;
		const FString BFile = RoadsDir / TEXT("bridge_instances.json");
		if (FPaths::FileExists(BFile))
		{
			TArray<FBridgePlacement> Br; FString Be;
			if (!ReadBridgeInstances(BFile, Br, Be)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor tile %s: bridges: %s"), *Tile, *Be); }
			else
			{
				for (const FBridgePlacement& B : Br) BridgesInFile += B.bBuilt ? 1 : 0;
				PlaceBridges(World, Br, LevBridgeKit, BridgeActors, BridgeInstances, BridgeMissing, Prefix + TEXT("Bridges_Corridor"), OffsetCm + FVector(F.OffX * 100.0, F.OffY * 100.0, 0.0));      // G14k: the tile offset AND the frame offset, as the cells
			}
		}
		bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, P.Map) && UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	}
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"tile\":\"%s\",\"offset_m\":[%.1f,%.1f],\"saved\":%s,\"replaced_actors\":%d,\"road_cells\":%d,\"road_meshes\":%d,\"road_actors\":%d,\"verts\":%d,\"quad_m\":%g,\"components\":%d,\"proxies\":%d,\"material\":\"%s\",\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"bridges\":{\"in_file\":%d,\"actors\":%d,\"instances\":%lld,\"missing_pieces\":%d},\"seconds\":%.1f}"),
		*P.Map, *Tile, DxM, DyM, bSaved ? TEXT("true") : TEXT("false"), Old, Roads.IsValid() ? Roads->CellCount() : 0, RoadMeshes, RoadActors, P.Verts, P.QuadM, Components, Proxies, *MiPath, Samples, Missing, WorstCm, TolCm, BridgesInFile, BridgeActors, BridgeInstances, BridgeMissing.Num(), FPlatformTime::Seconds() - T0);
	if (!bSaved) { OutError = TEXT("the map or one of its actor packages could not be saved (see the log)"); return false; }
	if (BridgeMissing.Num() > 0) { OutError = FString::Printf(TEXT("bridge kit pieces missing from %s: %s"), LevBridgeKit, *FString::Join(BridgeMissing, TEXT(", "))); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("read-back: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components in this tile's streaming proxies, %d expected"), Components, WantComponents); return false; }
	if (Roads.IsValid() && (RoadMeshes != Roads->CellCount() || RoadActors != Roads->CellCount())) { OutError = FString::Printf(TEXT("roads: %d cells, %d meshes built, %d actors placed"), Roads->CellCount(), RoadMeshes, RoadActors); return false; }
	return true;
}

bool HtsCorridorLevel::CheckLevel(const FPlan& P, const FString& RoadsDir, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *P.Map); return false; }
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	TUniquePtr<FHtsMeshCells> Roads;
	if (!RoadsDir.IsEmpty() && !ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	// the streaming proxies, the player start, the road cells and the bridge actors are spatially loaded: load every actor and keep them loaded for the samples
	// (look15, 31 Oct 07:43: with only three classes listed the 74 saved bridge actors, plain AActors, were never loaded and the check counted 0)
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { AActor::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	// G12: the map's game mode as saved (the producer's order: HtsCareerGameMode on the default map)
	const UClass* GmSaved = World->GetWorldSettings() ? World->GetWorldSettings()->DefaultGameMode.Get() : nullptr;
	const FString GmName = GmSaved ? GmSaved->GetName() : TEXT("none");
	ALandscape* Landscape = nullptr;
	int32 Landscapes = 0, Proxies = 0, Components = 0, Starts = 0;
	FVector StartCm = FVector::ZeroVector;
	for (TActorIterator<ALandscape> It(World); It; ++It) { ++Landscapes; Landscape = *It; }
	for (TActorIterator<ALandscapeStreamingProxy> It(World); It; ++It) { ++Proxies; Components += It->LandscapeComponents.Num(); }
	for (TActorIterator<APlayerStart> It(World); It; ++It) { ++Starts; StartCm = It->GetActorLocation(); }
	int32 Samples = 0, Missing = 0;
	double WorstCm = 0.0;
	if (Landscape)
	{
		for (int32 i = 0; i <= 4; ++i) for (int32 j = 0; j <= 4; ++j)
		{
			const int32 Col = FMath::Min(i * (P.Verts - 1) / 4 + 37, P.Verts - 2), Row = FMath::Min(j * (P.Verts - 1) / 4 + 53, P.Verts - 2);    // other vertices than CreateLevel's
			const FVector W = VertexWorldCm(P, Col, Row, H[int64(Row) * P.Verts + Col]);
			const TOptional<float> Got = Landscape->GetHeightAtLocation(FVector(W.X, W.Y, 0.0), EHeightfieldSource::Editor);
			++Samples;
			if (!Got.IsSet()) { ++Missing; continue; }
			WorstCm = FMath::Max(WorstCm, FMath::Abs(double(Got.GetValue()) - W.Z));
		}
	}
	// the roads: one actor per cell in the outliner folder, and the collision is the mesh: a trace onto a surface point taken from the cells lands on a road cell at that point's height
	int32 RoadActors = 0, Traces = 0, TraceMiss = 0, TraceOther = 0, TraceTie = 0, TraceOff = 0, Overlaps = 0, NanBounds = 0;
	double TraceWorstCm = 0.0, OverWorstCm = 0.0;
	if (Roads.IsValid())
	{
		// a map opened in a commandlet does not tick: the road meshes' triangle collision is built here (from the saved assets) and their bodies made, as a running game does on load
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			if (!It->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor"))) continue;
			UStaticMeshComponent* Comp = It->GetStaticMeshComponent();
			UStaticMesh* Mesh = Comp ? Comp->GetStaticMesh() : nullptr;
			if (!Mesh || !Mesh->GetBodySetup()) continue;
			Mesh->GetBodySetup()->CreatePhysicsMeshes();
			Comp->RecreatePhysicsState();
		}
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) RoadActors += It->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor")) ? 1 : 0;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			if (!It->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor"))) continue;
			const UStaticMesh* Msh = It->GetStaticMeshComponent() ? It->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
			if (!Msh) { ++NanBounds; continue; }
			const FBoxSphereBounds Bnd = Msh->GetBounds();
			if (Bnd.ContainsNaN() || !FMath::IsFinite(Bnd.SphereRadius) || Bnd.BoxExtent.GetAbsMax() > 1.0e7 || Msh->bDoFastBuild) { if (++NanBounds <= 5) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: %s has bounds that are not finite or a fast-build flag (extent %s, fast build %d)"), *Msh->GetPathName(), *Bnd.BoxExtent.ToString(), Msh->bDoFastBuild ? 1 : 0); }
		}
		const HtsCorridorRoads::FFrame F = FrameOf(P);
		TArray<FIntPoint> Keys; Roads->All().GetKeys(Keys);
		Keys.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		FCollisionQueryParams Q(FName(TEXT("HtsCorridorRoadCheck")), /*bTraceComplex*/ true);
		for (const FIntPoint& K : Keys)
		{
			const FHtsMeshCells::FCell& Cell = Roads->All()[K];
			for (const auto& Sl : Cell.TrisBySlot)
			{
				const bool bSurface = Sl.Key < HtsSlots::Skirt || (Sl.Key >= HtsSlots::JunctionNH && Sl.Key <= HtsSlots::JunctionTRK);
				if (!bSurface || Sl.Value.Num() < 3) continue;
				const TArray<int32>& I = Sl.Value;
				for (int32 t : { 0, (I.Num() / 3 / 2) * 3 })                  // the first triangle and one from the middle, per surface slot and cell
				{
					const FVector3d Cg = (Cell.P[I[t]] + Cell.P[I[t + 1]] + Cell.P[I[t + 2]]) / 3.0;
					const FVector W((Cg.X + F.OffX) * 100.0, (Cg.Y + F.OffY) * 100.0, Cg.Z * 100.0);
					FHitResult Hit;
					++Traces;
					if (!World->LineTraceSingleByChannel(Hit, W + FVector(0, 0, 1.0), W - FVector(0, 0, 200.0), ECC_Visibility, Q)) { if (++TraceMiss <= 3) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: trace at (%.0f, %.0f, %.0f) cm hit nothing"), W.X, W.Y, W.Z); continue; }
					const AActor* A = Hit.GetActor();
					const bool bRoadHit = A && A->IsA<AStaticMeshActor>() && A->GetFolderPath().ToString().StartsWith(TEXT("Roads_Corridor"));
					const ETraceVerdict Verdict = TraceVerdict(bRoadHit, Hit.ImpactPoint.Z, W.Z, 2.0);
					if (Verdict == ETraceVerdict::Tie) { if (++TraceTie <= 6) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: tie: trace at (%.0f, %.0f, %.1f) cm hit %s at z %.1f cm (%+.1f cm, within the 2 cm tolerance: counted, not a failure)"), W.X, W.Y, W.Z, A ? *A->GetActorNameOrLabel() : TEXT("nothing named"), Hit.ImpactPoint.Z, Hit.ImpactPoint.Z - W.Z); continue; }
					if (Verdict == ETraceVerdict::Other) { if (++TraceOther <= 3) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: trace at (%.0f, %.0f, %.0f) cm hit %s at z %.0f cm"), W.X, W.Y, W.Z, A ? *A->GetActorNameOrLabel() : TEXT("nothing named"), Hit.ImpactPoint.Z); continue; }
					TraceWorstCm = FMath::Max(TraceWorstCm, FMath::Abs(Hit.ImpactPoint.Z - W.Z));
					if (FMath::Abs(Hit.ImpactPoint.Z - W.Z) > 2.0 && ++TraceOff <= 8) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: slot %s, cell %d %d, trace at (%.0f, %.0f, %.1f) cm hit %s at z %.1f cm (%+.1f cm)"), HtsSlots::Name(Sl.Key), K.X, K.Y, W.X, W.Y, W.Z, *A->GetActorNameOrLabel(), Hit.ImpactPoint.Z, Hit.ImpactPoint.Z - W.Z);
					// overlaps: another road surface over this one (a junction surface over a strip end, two strips at a joint) is reported, the collision check above is the pass / fail
					FHitResult Up;
					if (World->LineTraceSingleByChannel(Up, W + FVector(0, 0, 200.0), W - FVector(0, 0, 200.0), ECC_Visibility, Q) && Up.ImpactPoint.Z - W.Z > 2.0)
					{
						OverWorstCm = FMath::Max(OverWorstCm, Up.ImpactPoint.Z - W.Z);
						if (++Overlaps <= 8) UE_LOG(LogHtsWorldGen, Log, TEXT("road check: overlap: slot %s at (%.0f, %.0f, %.1f) cm has %s %.1f cm above it"), HtsSlots::Name(Sl.Key), W.X, W.Y, W.Z, Up.GetActor() ? *Up.GetActor()->GetActorNameOrLabel() : TEXT("?"), Up.ImpactPoint.Z - W.Z);
					}
				}
			}
		}
	}
	// the ground-use layer (G1): the saved instance reads the level's texture over this square with the verge rule on, the texture holds the file, and no road surface point reads
	// farther than VergeBareM from a road edge (where the material would let grass grow)
	int32 GuTexels = 0, GuMismatch = 0, GuPoints = 0, GuGrassPossible = 0; double GuWorst = -1e9; float GuVergeBare = 0.f; FString GuTexture, GuWhy;
	{
		HtsCorridorRoads::FGroundUse G;
		UMaterialInstanceConstant* MI = Landscape ? Cast<UMaterialInstanceConstant>(Landscape->LandscapeMaterial.Get()) : nullptr;
		UTexture* Tex = nullptr; FLinearColor Off(0, 0, 0, 0); float SizeM = 0.f;
		const double SideM = (P.Verts - 1) * P.QuadM;
		if (!HtsCorridorRoads::LoadGroundUse(FPaths::GetPath(P.R16) / TEXT("ground_use.json"), G, GuWhy)) {}
		else if (!MI) GuWhy = TEXT("the landscape material is not a material instance");
		else if (!MI->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("GroundTex"))), Tex) || !Tex || !Tex->GetPathName().Contains(TEXT("T_") + P.Name + TEXT("_GroundUse"))) GuWhy = FString::Printf(TEXT("GroundTex is %s, not this terrain's ground-use texture (T_<terrain name>_GroundUse)"), Tex ? *Tex->GetPathName() : TEXT("none"));
		else if (!MI->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(TEXT("DataOffsetM"))), Off) || !MI->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("DataSizeM"))), SizeM)
			|| !FMath::IsNearlyEqual(double(Off.R), -P.X0, 0.01) || !FMath::IsNearlyEqual(double(Off.G), P.Y0, 0.01) || !FMath::IsNearlyEqual(double(SizeM), SideM, 0.01))
			GuWhy = FString::Printf(TEXT("the instance's data square (%.1f, %.1f, %.1f) is not the plan's (%.1f, %.1f, %.1f)"), Off.R, Off.G, SizeM, -P.X0, P.Y0, SideM);
		else if (!MI->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("VergeBareM"))), GuVergeBare) || GuVergeBare < 2.0) GuWhy = FString::Printf(TEXT("VergeBareM %.1f: the verge rule is off"), GuVergeBare);
		else
		{
			GuTexture = Tex->GetPathName();
			UTexture2D* T2 = Cast<UTexture2D>(Tex); TArray64<uint8> Src;
			if (T2 && T2->Source.IsValid() && T2->Source.GetFormat() == TSF_BGRA8 && T2->Source.GetSizeX() == G.Size && T2->Source.GetSizeY() == G.Size && T2->Source.GetMipData(Src, 0) && Src.Num() == G.Rgba.Num())
				for (int64 i = 0; i + 3 < Src.Num(); i += 4 * 61) { ++GuTexels; GuMismatch += (Src[i + 2] != G.Rgba[i] || Src[i + 3] != G.Rgba[i + 3]) ? 1 : 0; }      // every 61st texel: R and A of the saved source against the file
			else GuWhy = TEXT("the texture's source is not the layer (size, format or data)");
			if (Roads.IsValid())
			{
				const HtsCorridorRoads::FFrame F = FrameOf(P);
				for (const auto& Cell : Roads->All()) for (const auto& Sl : Cell.Value.TrisBySlot)
				{
					const bool bSurface = Sl.Key < HtsSlots::Skirt || (Sl.Key >= HtsSlots::JunctionNH && Sl.Key <= HtsSlots::JunctionTRK);
					if (!bSurface) continue;
					for (int32 t = 0; t + 2 < Sl.Value.Num(); t += 3)
					{
						const FVector3d Pts[4] = { Cell.Value.P[Sl.Value[t]], Cell.Value.P[Sl.Value[t + 1]], Cell.Value.P[Sl.Value[t + 2]], (Cell.Value.P[Sl.Value[t]] + Cell.Value.P[Sl.Value[t + 1]] + Cell.Value.P[Sl.Value[t + 2]]) / 3.0 };
						for (const FVector3d& Pg : Pts)
						{
							const FVector3d Gd = F.GameToGrid(Pg);
							const double D = G.DistAt(Gd.X, Gd.Y);
							++GuPoints; GuWorst = FMath::Max(GuWorst, D);
							if (D > GuVergeBare && ++GuGrassPossible <= 5) UE_LOG(LogHtsWorldGen, Log, TEXT("ground use: the road surface point at grid (%.1f, %.1f) reads %.2f m from a road edge, over VergeBareM %.1f: grass possible there"), Gd.X, Gd.Y, D, GuVergeBare);
						}
					}
				}
			}
		}
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level check: ground use: texture %s, %d texels compared (%d differ), %d road surface points read at most %.2f m from a road edge (VergeBareM %.1f), %d could grow grass%s%s"), *GuTexture, GuTexels, GuMismatch, GuPoints, GuWorst, GuVergeBare, GuGrassPossible, GuWhy.IsEmpty() ? TEXT("") : TEXT("; "), *GuWhy);
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);
	// the heightmap the game draws (the merged edit layers), at 25 other vertices: the collision alone passed while the game drew the corridor flat (30 Oct)
	int32 RenderSamples = 0, RenderMissing = 0;
	const double RenderWorstCm = Landscape ? LevRenderedWorstCm(Landscape->GetLandscapeInfo(), P, H, 37, RenderSamples, RenderMissing) : 1e9;
	UE_LOG(LogHtsWorldGen, Log, TEXT("corridor level check: rendered heightmap: %d samples, %d missing, worst %.3f cm (tolerance %.3f cm)"), RenderSamples, RenderMissing, RenderWorstCm, TolCm);
	const FVector WantStart = P.bStart ? StartWorldCm(P, H) : FVector::ZeroVector;
	const double StartOffCm = P.bStart ? (StartCm - WantStart).Size() : 0.0;
	const int32 WantComponents = FMath::Square((P.Verts - 1) / LevQuadsPerComponent);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"landscapes\":%d,\"streaming_proxies\":%d,\"components\":%d,\"player_starts\":%d,\"start_off_cm\":%.2f,\"readback\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f,\"tol_cm\":%.3f},\"roads\":{\"cells\":%d,\"actors\":%d,\"traces\":%d,\"missed\":%d,\"hit_other\":%d,\"hit_other_tie\":%d,\"off_over_2cm\":%d,\"worst_cm\":%.3f,\"overlaps\":%d,\"overlap_worst_cm\":%.1f,\"nan_bounds\":%d},\"ground_use\":{\"texture\":\"%s\",\"texels_compared\":%d,\"texels_differ\":%d,\"surface_points\":%d,\"worst_dist_m\":%.2f,\"verge_bare_m\":%.1f,\"grass_possible\":%d,\"why\":\"%s\"},\"seconds\":%.1f}"),
		*P.Map, Landscapes, Proxies, Components, Starts, StartOffCm, Samples, Missing, WorstCm, TolCm, Roads.IsValid() ? Roads->CellCount() : 0, RoadActors, Traces, TraceMiss, TraceOther, TraceTie, TraceOff, TraceWorstCm, Overlaps, OverWorstCm, NanBounds, *GuTexture, GuTexels, GuMismatch, GuPoints, GuWorst, GuVergeBare, GuGrassPossible, *GuWhy.Replace(TEXT("\""), TEXT("'")), FPlatformTime::Seconds() - T0);
	if (Landscapes != 1) { OutError = FString::Printf(TEXT("%d landscapes in the map, 1 expected"), Landscapes); return false; }
	if (Components != WantComponents) { OutError = FString::Printf(TEXT("%d landscape components loaded, %d expected"), Components, WantComponents); return false; }
	if (Missing > 0 || WorstCm > TolCm) { OutError = FString::Printf(TEXT("after reload: %d of %d collision heights missing, worst %.3f cm off (tolerance %.3f cm)"), Missing, Samples, WorstCm, TolCm); return false; }
	if (RenderMissing > 0 || RenderWorstCm > TolCm) { OutError = FString::Printf(TEXT("after reload: the RENDERED heightmap is not the terrain (%d of %d missing, worst %.1f cm): the game draws it flat"), RenderMissing, RenderSamples, RenderWorstCm); return false; }
	if (P.bStart && (Starts != 1 || StartOffCm > 1.0)) { OutError = FString::Printf(TEXT("%d player starts, %.1f cm from the planned spot"), Starts, StartOffCm); return false; }
	if (Roads.IsValid() && RoadActors != Roads->CellCount()) { OutError = FString::Printf(TEXT("%d road actors for %d cells"), RoadActors, Roads->CellCount()); return false; }
	if (Roads.IsValid() && (Traces == 0 || TraceMiss > 0 || TraceOther > 0 || TraceWorstCm > 2.0)) { OutError = FString::Printf(TEXT("road collision: %d traces, %d missed, %d hit something else first, worst %.2f cm off the mesh (2 cm)"), Traces, TraceMiss, TraceOther, TraceWorstCm); return false; }
	// R6 step 4: the bridge actors and their kit-piece instances against the file; a trace on each built deck 5 m from its start must find the road mesh, not a kit piece
	int32 BridgeActors = 0, BridgesInFile = 0, DeckTraces = 0, KitFirst = 0, DeckOther = 0, BridgeByLabel = 0, IsmActors = 0, KitNoCollision = 0, DeckKitOk = 0, DeckKitOff = 0, DeckRoad = 0; double DeckWorstCm = 0.0; int64 BridgeInstances = 0; FString FirstBridgeFolder; TSet<const UStaticMesh*> KitSeen;
	int32 DeckSeams = 0, DeckSeamsOver = 0, DeckSeamPads = 0; double DeckSeamWorstCm = 0.0;      // G14e: the seam at every deck / road joint (roads/deck_joints.json): the step between the deck and the road or pad 10 cm each side of the line
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		// look15 (31 Oct 07:43) found 0 bridge actors by folder although the level had saved 74: the label and the component count are counted too, so the next run says where they went
		const bool bLabel = It->GetActorNameOrLabel().StartsWith(TEXT("Bridge_"));
		bool bIsm = false;
		for (UActorComponent* Cmp : It->GetComponents()) if (Cast<UInstancedStaticMeshComponent>(Cmp)) { bIsm = true; break; }
		if (bLabel) { ++BridgeByLabel; if (FirstBridgeFolder.IsEmpty()) FirstBridgeFolder = It->GetFolderPath().ToString() + TEXT(" / ") + It->GetClass()->GetName(); }
		if (bIsm) ++IsmActors;
		if (!It->GetFolderPath().ToString().StartsWith(TEXT("Bridges_Corridor"))) continue;
		++BridgeActors;
		for (UActorComponent* Cmp : It->GetComponents()) if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(Cmp))
		{
			BridgeInstances += I->GetInstanceCount();
			// G8 (bridge-builder, 31 Oct): the kit meshes carry UCX hulls, but the engine cooks a mesh's collision asynchronously and a commandlet never ticks, so a trace right after the load
			// meets nothing; the physics meshes are created and the component's physics state recreated first, as the road cells get above
			if (UStaticMesh* PM = I->GetStaticMesh()) if (UBodySetup* PB = PM->GetBodySetup()) PB->CreatePhysicsMeshes();
			I->RecreatePhysicsState();
			// the kit meshes a trace can meet: a body setup with simple collision, or complex-as-simple (look15: every deck trace fell through the pieces to the landscape)
			if (const UStaticMesh* KM = I->GetStaticMesh()) if (!KitSeen.Contains(KM))
			{
				KitSeen.Add(KM);
				const UBodySetup* BS = KM->GetBodySetup();
				const bool bCollides = BS && (BS->AggGeom.GetElementCount() > 0 || BS->CollisionTraceFlag == CTF_UseComplexAsSimple);
				if (!bCollides) { ++KitNoCollision; if (KitNoCollision <= 3) UE_LOG(LogHtsWorldGen, Log, TEXT("bridge check: the kit mesh %s has no collision a trace can meet (%d simple shapes, trace flag %d)"), *KM->GetName(), BS ? BS->AggGeom.GetElementCount() : -1, BS ? int32(BS->CollisionTraceFlag) : -1); }
			}
		}
	}
	if (BridgeByLabel != BridgeActors || IsmActors != BridgeActors) UE_LOG(LogHtsWorldGen, Log, TEXT("bridge check: %d actors in the Bridges_Corridor folder, %d labelled Bridge_* (the first in folder '%s'), %d actors with instanced static mesh components"), BridgeActors, BridgeByLabel, *FirstBridgeFolder, IsmActors);
	{
		TArray<FBridgePlacement> Br; FString Be;
		if (!RoadsDir.IsEmpty() && FPaths::FileExists(RoadsDir / TEXT("bridge_instances.json")) && ReadBridgeInstances(RoadsDir / TEXT("bridge_instances.json"), Br, Be))
		{
			// G11: the road profile along every way from corridor.json beside the template (its "derived.centre" = the processed centreline in the grid frame, z = the profile), in the game frame
			// in cm; the probe takes its height from it at the chainage, so a sloping deck is read against the road it continues (look16e: 147 of 222 probes had read the start's height)
			TMap<int64, TArray<FVector3d>> WayProfileCm;
			{
				const HtsCorridorRoads::FFrame Frame = FrameOf(P);
				const FString CorridorJson = FPaths::GetPath(RoadsDir) / TEXT("corridor.json");
				FString Js; TSharedPtr<FJsonObject> Root;
				if (FFileHelper::LoadFileToString(Js, *CorridorJson)) { const TSharedRef<TJsonReader<>> Rd = TJsonReaderFactory<>::Create(Js); FJsonSerializer::Deserialize(Rd, Root); }
				const TArray<TSharedPtr<FJsonValue>>* RoadsArr = nullptr;
				if (Root.IsValid() && Root->TryGetArrayField(TEXT("roads"), RoadsArr))
				{
					for (const TSharedPtr<FJsonValue>& Rv : *RoadsArr)
					{
						const TSharedPtr<FJsonObject>* Ro = nullptr; const TSharedPtr<FJsonObject>* Src = nullptr; const TSharedPtr<FJsonObject>* Der = nullptr;
						if (!Rv.IsValid() || !Rv->TryGetObject(Ro) || !(*Ro)->TryGetObjectField(TEXT("source"), Src) || !(*Ro)->TryGetObjectField(TEXT("derived"), Der)) continue;
						int64 WayId = 0; const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
						if (!(*Src)->TryGetNumberField(TEXT("way"), WayId) || !(*Der)->TryGetArrayField(TEXT("centre"), Pts)) continue;
						TArray<FVector3d>& Line = WayProfileCm.Add(WayId);
						for (const TSharedPtr<FJsonValue>& Pv : *Pts)
						{
							const TArray<TSharedPtr<FJsonValue>>* Xyz = nullptr;
							if (!Pv.IsValid() || !Pv->TryGetArray(Xyz) || Xyz->Num() < 3) continue;
							Line.Add(Frame.GridToGame(FVector3d((*Xyz)[0]->AsNumber(), (*Xyz)[1]->AsNumber(), (*Xyz)[2]->AsNumber())) * 100.0);
						}
					}
				}
				else UE_LOG(LogHtsWorldGen, Warning, TEXT("bridge check: %s has no road profiles: the probes take the bridge start's height at every chainage"), *CorridorJson);
			}
			// the profile's z at a 2D chainage from the way's first point, or the start's z when the way is unknown
			auto ProfileZ = [&WayProfileCm](int64 WayId, double ChainCm, double StartZ) -> double
			{
				const TArray<FVector3d>* Line = WayProfileCm.Find(WayId);
				if (!Line || Line->Num() < 2) return StartZ;
				double Acc = 0.0;
				for (int32 i = 0; i + 1 < Line->Num(); ++i)
				{
					const double Seg = FVector2d::Distance(FVector2d((*Line)[i].X, (*Line)[i].Y), FVector2d((*Line)[i + 1].X, (*Line)[i + 1].Y));
					if (Acc + Seg >= ChainCm || i + 2 == Line->Num()) { const double T = Seg > 1e-6 ? FMath::Clamp((ChainCm - Acc) / Seg, 0.0, 1.0) : 0.0; return (*Line)[i].Z + ((*Line)[i + 1].Z - (*Line)[i].Z) * T; }
					Acc += Seg;
				}
				return Line->Last().Z;
			};
			FCollisionQueryParams Qb(SCENE_QUERY_STAT(HtsBridgeCheck), false);      // simple traces, as the truck's wheel / ground / contact queries (HtsTruckPawn.cpp): a complex one drops between the Bailey chess planks
				// G9b / G11: the shape around a probe that met the wrong thing: a 5 x 5 grid of traces, 2 m pitch, along (rows) and across (columns) the deck; each cell = the first hit's offset
			// from the probe's height in cm (r road cell, k kit piece, o other, - nothing): a flat plateau = a pad at a junction's mean height, a wedge = a strip end cap or a miter
			// G13b: the material under a hit (a road cell holds the road surface and the furniture in one mesh: M_HTS_Furn_* = a parapet, a W-beam, a stone; MI_HTS_Road_* = the surface)
			auto HitMat = [](const FHitResult& H) -> FString
			{
				const UPrimitiveComponent* Pc = H.GetComponent();
				if (!Pc) return FString(TEXT("?"));
				int32 Sec = 0; const UMaterialInterface* Mi = Pc->GetMaterialFromCollisionFaceIndex(H.FaceIndex, Sec);
				if (!Mi && Pc->GetNumMaterials() > 0) Mi = Pc->GetMaterial(0);
				return Mi ? Mi->GetName() : FString(TEXT("none"));
			};
			auto Grid = [World, &Qb, &HitMat](int64 WayId, const FVector& At, const FVector& Dir)
			{
				const FVector Across(-Dir.Y, Dir.X, 0.0);
				for (int32 Ia = -2; Ia <= 2; ++Ia)
				{
					FString Row;
					for (int32 Ic = -2; Ic <= 2; ++Ic)
					{
						const FVector G = At + Dir * (Ia * 200.0) + Across * (Ic * 200.0);
						FHitResult Hg;
						if (!World->LineTraceSingleByChannel(Hg, G + FVector(0, 0, 300.0), G - FVector(0, 0, 1000.0), ECC_Visibility, Qb)) { Row += TEXT("    -   "); continue; }
						const AActor* Ag = Hg.GetActor(); const FString Fg = Ag ? Ag->GetFolderPath().ToString() : FString();
						const FString Mg = Fg.StartsWith(TEXT("Roads_Corridor")) ? HitMat(Hg) : FString();
						Row += FString::Printf(TEXT(" %c%+5.0f "), Fg.StartsWith(TEXT("Roads_Corridor")) ? (Mg.Contains(TEXT("Furn")) ? TEXT('p') : TEXT('r')) : (Fg.StartsWith(TEXT("Bridges_Corridor")) ? TEXT('k') : TEXT('o')), Hg.ImpactPoint.Z - At.Z);
					}
					UE_LOG(LogHtsWorldGen, Log, TEXT("bridge check: way %lld: grid along %+d m: %s"), WayId, Ia * 2, *Row);
				}
			};
			for (const FBridgePlacement& B : Br)
			{
				if (!B.bBuilt) continue;
				++BridgesInFile;
				// C20 (head 31 Oct; G9): probes at 25 / 50 / 75 % of the bridge's length along the deck (the instances' extent from the origin along the yaw; one probe at 50 % under 6 m), from 3 m
				// above the road profile 13 m down: the FIRST hit must be a kit piece or a road cell within 30 cm of the profile (the deck top is the road surface by the bridge frame; a bridge way
				// that carries a road mesh is driven on that mesh). The G5 probe 1.5 m along could fall on an abutment: look16d met the landscape there on 5 bridges.
				const double Yaw = FMath::DegreesToRadians(B.YawDeg);
				const FVector Dir(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0);
				// G11b (bridge-builder): the probes span the DRIVE SURFACE's extent along the deck (the pieces a wheel rolls on), not every instance: a box culvert's cells cover 3.64-5.64 m
				// of a 9 m way and the rest is embankment, where a landscape hit is right; wing walls and aprons reach past the deck on every type
				double LoCm = TNumericLimits<double>::Max(), HiCm = -TNumericLimits<double>::Max(), AllHiCm = 0.0;
				for (const FBridgeInstance& In : B.Instances)
				{
					const double Ch = FVector::DotProduct(In.Xf.GetLocation() - B.OriginCm, Dir);
					AllHiCm = FMath::Max(AllHiCm, Ch);
					if (In.Piece.Contains(TEXT("DeckWear")) || In.Piece.Contains(TEXT("DeckSlab")) || In.Piece.Contains(TEXT("SolidSlab")) || In.Piece.Contains(TEXT("BoxCell")) || In.Piece.Contains(TEXT("WalkDeck")) || In.Piece.Contains(TEXT("CauseSlab")) || In.Piece.Contains(TEXT("CauseVent")))
					{ LoCm = FMath::Min(LoCm, Ch); HiCm = FMath::Max(HiCm, Ch); }
				}
				if (HiCm < LoCm) { LoCm = 0.0; HiCm = AllHiCm; }      // no drive piece known by name: every instance, as before
				const double LenCm = HiCm - LoCm;
				TArray<double> Fr; if (LenCm < 600.0) Fr.Add(0.5); else { Fr.Add(0.25); Fr.Add(0.5); Fr.Add(0.75); }
				for (const double F : Fr)
				{
					const HtsCorridorRoads::FFrame Fb = FrameOf(P);      // G14o (1 Nov): the probe in the level's world = the network-frame origin + the frame offset (as the kit stands since G14n and the seam probe always did); look24 found the landscape beside the deck on half the width
					FVector At = B.OriginCm + FVector(Fb.OffX * 100.0, Fb.OffY * 100.0, 0.0) + Dir * (LoCm + LenCm * F);
					At.Z = ProfileZ(B.Way, LoCm + LenCm * F, B.OriginCm.Z);
					FHitResult Hit;
					++DeckTraces;
					if (!World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300.0), At - FVector(0, 0, 1000.0), ECC_Visibility, Qb)) { if (++DeckOther <= 6) UE_LOG(LogHtsWorldGen, Log, TEXT("bridge check: way %lld: the probe at %.0f %% of the %.0f m deck, (%.0f, %.0f, %.0f) cm, hit nothing"), B.Way, F * 100.0, LenCm / 100.0, At.X, At.Y, At.Z); continue; }
					const AActor* A = Hit.GetActor();
					const FString Folder = A ? A->GetFolderPath().ToString() : FString();
					const double DzCm = Hit.ImpactPoint.Z - At.Z;
					const bool bKit = Folder.StartsWith(TEXT("Bridges_Corridor")), bRoad = Folder.StartsWith(TEXT("Roads_Corridor"));
					if (bKit || bRoad)
					{
						DeckWorstCm = FMath::Max(DeckWorstCm, FMath::Abs(DzCm));
						if (FMath::Abs(DzCm) <= 30.0) { if (bKit) ++DeckKitOk; else ++DeckRoad; }
						else if (++DeckKitOff <= 6)
						{
							UE_LOG(LogHtsWorldGen, Log, TEXT("bridge check: way %lld: %s %s (%s) is %.0f cm from the road profile at %.0f %% of the %.0f m deck (limit 30; p = furniture in the grid)"), B.Way, bKit ? TEXT("the deck piece") : TEXT("the road cell"), *A->GetActorNameOrLabel(), *HitMat(Hit), DzCm, F * 100.0, LenCm / 100.0);
							Grid(B.Way, At, Dir);
						}
					}
					else if (++DeckOther <= 6) { UE_LOG(LogHtsWorldGen, Log, TEXT("bridge check: way %lld: the probe at %.0f %% of the %.0f m deck hit %s (%s) at z %.0f (%.0f cm from the profile), not a kit piece or a road cell"), B.Way, F * 100.0, LenCm / 100.0, A ? *A->GetActorNameOrLabel() : TEXT("?"), A ? *A->GetClass()->GetName() : TEXT("?"), Hit.ImpactPoint.Z, DzCm); Grid(B.Way, At, Dir); }
				}
			}
		}
	}
	// G14e: the seam at every deck / road joint (roads/deck_joints.json, game metres): 10 cm into the deck and 10 cm along the road from the node, simple traces, the step between the two
	// first hits in cm; over 2 cm is a bump a truck feels (head 31 Oct): C20 fails. A joint whose corner got a junction surface (pad: true) is reported as such
	{
		const FString JFile = RoadsDir / TEXT("deck_joints.json");
		FString Jt; TSharedPtr<FJsonObject> Jj; const TArray<TSharedPtr<FJsonValue>>* Ja = nullptr;
		if (!RoadsDir.IsEmpty() && FPaths::FileExists(JFile) && FFileHelper::LoadFileToString(Jt, *JFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Jt), Jj) && Jj.IsValid() && Jj->TryGetArrayField(TEXT("joints"), Ja))
		{
			FCollisionQueryParams Qs(SCENE_QUERY_STAT(HtsDeckSeam), false);
			const HtsCorridorRoads::FFrame Fs = FrameOf(P);      // G14i: the joints are in the network's game frame; the level stands at that plus the frame offset (look18 probed 4 m beside every node)
			// K33c (31 Oct): the frozen terrain's height at a probe point, to tell a stale landscape from a seat that never happened (look22: the landscape read 25.7 cm above deck 684410131 at its
			// abutment line while the template's R16 holds it 54 cm below the deck). The level's world = grid (x east, y north) with y mirrored; a probe point is network game + the frame offset
			TArray<uint8> R16Bytes; const bool bR16 = FFileHelper::LoadFileToArray(R16Bytes, *P.R16) && R16Bytes.Num() == int64(P.Verts) * int64(P.Verts) * 2;
			auto R16At = [&](const FVector2d& Pn) -> double
			{
				if (!bR16 || P.QuadM <= 0.0) return -1e30;      // (no height: the R16 missing or the point outside it)
				const double Gx = Pn.X + Fs.OffX, Gy = -(Pn.Y + Fs.OffY);
				const double C = (Gx - P.X0) / P.QuadM, Rw = (P.Y0 - Gy) / P.QuadM;
				const int32 C0 = FMath::FloorToInt32(C), R0 = FMath::FloorToInt32(Rw);
				if (C0 < 0 || R0 < 0 || C0 + 1 >= P.Verts || R0 + 1 >= P.Verts) return -1e30;      // (no height: the R16 missing or the point outside it)
				const uint16* V = reinterpret_cast<const uint16*>(R16Bytes.GetData());
				auto H = [&](int32 Rr, int32 Cc) { return P.ActorZM + (double(V[int64(Rr) * P.Verts + Cc]) - 32768.0) * P.ZScale / 12800.0; };
				const double Fc = C - C0, Fr = Rw - R0;
				return (H(R0, C0) * (1.0 - Fc) + H(R0, C0 + 1) * Fc) * (1.0 - Fr) + (H(R0 + 1, C0) * (1.0 - Fc) + H(R0 + 1, C0 + 1) * Fc) * Fr;
			};
			int32 Logged = 0;
			for (const TSharedPtr<FJsonValue>& V : *Ja)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject(); if (!O.IsValid()) continue;
				const TArray<TSharedPtr<FJsonValue>>* At = nullptr; const TArray<TSharedPtr<FJsonValue>>* In = nullptr; const TArray<TSharedPtr<FJsonValue>>* Ro = nullptr;
				if (!O->TryGetArrayField(TEXT("at"), At) || !O->TryGetArrayField(TEXT("into"), In) || !O->TryGetArrayField(TEXT("road_out"), Ro) || At->Num() < 2 || In->Num() < 2 || Ro->Num() < 2) continue;
				const FVector2d A2((*At)[0]->AsNumber(), (*At)[1]->AsNumber()), I2((*In)[0]->AsNumber(), (*In)[1]->AsNumber()), R2((*Ro)[0]->AsNumber(), (*Ro)[1]->AsNumber());
				const int64 DeckWay = int64(O->GetNumberField(TEXT("deck_way"))), RoadWay = int64(O->GetNumberField(TEXT("road_way")));
				const bool bPad = O->HasTypedField<EJson::Boolean>(TEXT("pad")) && O->GetBoolField(TEXT("pad"));
				const double Bend = O->HasTypedField<EJson::Number>(TEXT("bend_deg")) ? O->GetNumberField(TEXT("bend_deg")) : 0.0;
				auto HitZ = [&](const FVector2d& P, double& OutZcm, FString& OutWhat) -> bool
				{
					FHitResult H;
					const FVector Top((P.X + Fs.OffX) * 100.0, (P.Y + Fs.OffY) * 100.0, 500000.0), Bot((P.X + Fs.OffX) * 100.0, (P.Y + Fs.OffY) * 100.0, -500000.0);
					if (!World->LineTraceSingleByChannel(H, Top, Bot, ECC_Visibility, Qs)) return false;
					OutZcm = H.ImpactPoint.Z; OutWhat = H.GetActor() ? H.GetActor()->GetActorNameOrLabel() : TEXT("?");
					if (H.GetComponent()) OutWhat += FString::Printf(TEXT(" / %s%s"), *H.GetComponent()->GetName(), H.Item >= 0 ? *FString::Printf(TEXT(" #%d"), H.Item) : TEXT(""));      // G14m: the component and the instance (the bridge-builder asks which kit piece a +10 cm hit is)
					return true;
				};
				double Zd = 0.0, Zr = 0.0; FString Wd, Wr;
				if (!HitZ(A2 + I2 * 0.1, Zd, Wd) || !HitZ(A2 + R2 * 0.1, Zr, Wr)) { if (++Logged <= 6) UE_LOG(LogHtsWorldGen, Log, TEXT("deck seam: deck %lld / road %lld: no surface 10 cm from the node"), DeckWay, RoadWay); continue; }
				const double StepCm = FMath::Abs(Zd - Zr);
				++DeckSeams; DeckSeamPads += bPad; DeckSeamWorstCm = FMath::Max(DeckSeamWorstCm, StepCm);
				FString LsNote;      // K33c: a landscape hit against the frozen R16 there
				if (Wd.Contains(TEXT("Landscape"))) { const double Rz = R16At(A2 + I2 * 0.1); if (Rz > -1e29) LsNote += FString::Printf(TEXT("; deck side: the landscape %+.1f cm against the frozen R16"), Zd - Rz * 100.0); }
				if (Wr.Contains(TEXT("Landscape"))) { const double Rz = R16At(A2 + R2 * 0.1); if (Rz > -1e29) LsNote += FString::Printf(TEXT("; road side: the landscape %+.1f cm against the frozen R16"), Zr - Rz * 100.0); }
				if (StepCm > 2.0) { ++DeckSeamsOver; if (++Logged <= 30) UE_LOG(LogHtsWorldGen, Log, TEXT("deck seam: deck %lld / road %lld (bend %.0f deg%s): %.1f cm step at the abutment line (%s %.0f cm | %s %.0f cm)%s"), DeckWay, RoadWay, Bend, bPad ? TEXT(", pad") : TEXT(""), StepCm, *Wd, Zd, *Wr, Zr, *LsNote); }
				else if (bPad && ++Logged <= 30) UE_LOG(LogHtsWorldGen, Log, TEXT("deck seam: deck %lld / road %lld (bend %.0f deg, pad): %.1f cm, flush"), DeckWay, RoadWay, Bend, StepCm);
			}
		}
	}
	if (OutReport.EndsWith(TEXT("}"))) OutReport.InsertAt(OutReport.Len() - 1, FString::Printf(TEXT(",\"bridges\":{\"in_file\":%d,\"actors\":%d,\"instances\":%lld,\"deck_probes\":%d,\"deck_kit_ok\":%d,\"deck_road_ok\":%d,\"deck_off\":%d,\"deck_other\":%d,\"deck_worst_cm\":%.1f,\"kit_meshes\":%d,\"kit_no_collision\":%d,\"deck_seams\":%d,\"deck_seams_over_2cm\":%d,\"deck_seam_worst_cm\":%.1f,\"deck_seam_pads\":%d}"), BridgesInFile, BridgeActors, BridgeInstances, DeckTraces, DeckKitOk, DeckRoad, DeckKitOff, DeckOther, DeckWorstCm, KitSeen.Num(), KitNoCollision, DeckSeams, DeckSeamsOver, DeckSeamWorstCm, DeckSeamPads));
	if (OutReport.EndsWith(TEXT("}"))) OutReport.InsertAt(OutReport.Len() - 1, FString::Printf(TEXT(",\"game_mode\":\"%s\""), *GmName));
	if (GmName != TEXT("HtsCareerGameMode")) { OutError = FString::Printf(TEXT("game mode: the map's DefaultGameMode is %s, not HtsCareerGameMode (G12): Play on it gives no truck"), *GmName); return false; }
	if (DeckSeamsOver > 0) { OutError = FString::Printf(TEXT("deck seams (C20): %d of %d deck / road joints step more than 2 cm at the abutment line (worst %.1f cm): a bump a truck feels, not a seam"), DeckSeamsOver, DeckSeams, DeckSeamWorstCm); return false; }
	if (BridgesInFile > 0 && (BridgeActors != BridgesInFile || DeckKitOk + DeckRoad != DeckTraces)) { OutError = FString::Printf(TEXT("bridges (C20): %d built in the file, %d actors in the map, %d of %d deck probes meet a kit piece or a road cell within 30 cm of the road profile (%d kit, %d road, %d off, %d other; %d of %d kit meshes have no collision): the corridor is not drivable across its bridges"), BridgesInFile, BridgeActors, DeckKitOk + DeckRoad, DeckTraces, DeckKitOk, DeckRoad, DeckKitOff, DeckOther, KitNoCollision, KitSeen.Num()); return false; }
	if (Roads.IsValid() && NanBounds > 0) { OutError = FString::Printf(TEXT("road meshes: %d of %d have bounds that are not finite or still carry the fast-build flag (the cook would ship them empty or with NaN bounds)"), NanBounds, RoadActors); return false; }
	if (!GuWhy.IsEmpty() || GuTexels == 0 || GuMismatch > 0 || (Roads.IsValid() && GuPoints == 0) || GuGrassPossible > 0) { OutError = FString::Printf(TEXT("ground use: %s%d of %d texels differ from the file, %d of %d road surface points could grow grass (over VergeBareM %.1f)"), GuWhy.IsEmpty() ? TEXT("") : *(GuWhy + TEXT("; ")), GuMismatch, GuTexels, GuGrassPossible, GuPoints, GuVergeBare); return false; }
	return true;
}

bool HtsCorridorLevel::MergeLayers(const FPlan& P, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (!FApp::CanEverRender()) { OutError = TEXT("this run cannot render: the edit layers are merged on the GPU (run hts.Corridor.MergeLayers in the editor)"); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *P.Map); return false; }
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *P.R16) || Bytes.Num() != int64(P.Verts) * P.Verts * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *P.R16, P.Verts, P.Verts); return false; }
	TArray<uint16> H; H.SetNumUninitialized(int64(P.Verts) * P.Verts);
	for (int64 i = 0; i < H.Num(); ++i) H[i] = uint16(Bytes[2 * i] | (Bytes[2 * i + 1] << 8));
	Bytes.Empty();
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World || World->GetOutermost()->GetName() != P.Map) World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);       // only this one map is opened (never Kumaon: CheckMapPath)
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	ALandscape* Landscape = nullptr; int32 Landscapes = 0;
	for (TActorIterator<ALandscape> It(World); It; ++It) { ++Landscapes; Landscape = *It; }
	if (Landscapes != 1 || !Landscape) { OutError = FString::Printf(TEXT("%d landscapes in %s, 1 expected"), Landscapes, *P.Map); return false; }
	int32 S0 = 0, M0 = 0;
	const double Before = LevRenderedWorstCm(Landscape->GetLandscapeInfo(), P, H, 11, S0, M0);
	Landscape->ForceLayersFullUpdate();
	int32 S1 = 0, M1 = 0;
	const double After = LevRenderedWorstCm(Landscape->GetLandscapeInfo(), P, H, 11, S1, M1);
	int32 GrassRedone = 0; TSet<ALandscapeProxy*> GrassTouched;
	if (const int32 GrassOff = LevSettleGrass(World, LevGrassMaxGapCm, GrassRedone, GrassTouched)) { OutError = FString::Printf(TEXT("%d grass maps are still off the ground: not saved"), GrassOff); return false; }
	const double TolCm = FMath::Max(P.ZScale / 128.0, 1.0);
	// the merge rewrites the heightmap textures without marking anything dirty (a "save dirty" saved 0 packages and the reload was flat again): every proxy's own package
	// (World Partition: one per streaming proxy) is marked and saved explicitly
	TArray<UPackage*> Pkgs;
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It) { It->MarkPackageDirty(); Pkgs.AddUnique(It->GetPackage()); }
	const bool bSaved = Pkgs.Num() > 0 && UEditorLoadingAndSavingUtils::SavePackages(Pkgs, false);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"rendered_before\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f},\"rendered_after\":{\"samples\":%d,\"missing\":%d,\"worst_cm\":%.3f},\"tol_cm\":%.3f,\"saved\":%s,\"packages\":%d,\"seconds\":%.1f}"),
		*P.Map, S0, M0, Before, S1, M1, After, TolCm, bSaved ? TEXT("true") : TEXT("false"), Pkgs.Num(), FPlatformTime::Seconds() - T0);
	if (M1 > 0 || After > TolCm) { OutError = FString::Printf(TEXT("after the merge the rendered heightmap is still not the terrain (%d missing, worst %.1f cm)"), M1, After); return false; }
	if (!bSaved) { OutError = TEXT("saving failed (see the log)"); return false; }
	return true;
}

bool HtsCorridorLevel::GrassAudit(const FPlan& P, const FString& RoadsDir, const TArray<FVector2d>& SpotsM, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (!GEditor) { OutError = TEXT("no editor"); return false; }
	if (!FApp::CanEverRender()) { OutError = TEXT("this run cannot render: the grass maps come from the material on the GPU (run hts.Corridor.GrassAudit in the editor)"); return false; }
	if (SpotsM.Num() == 0) { OutError = TEXT("no spots"); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *P.Map); return false; }
	TUniquePtr<FHtsMeshCells> Roads;
	if (!ReadRoads(P, RoadsDir, Roads, OutError)) return false;
	HtsCorridorRoads::FGroundUse G; FString GuErr;
	const bool bGu = HtsCorridorRoads::LoadGroundUse(FPaths::GetPath(P.R16) / TEXT("ground_use.json"), G, GuErr);
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World || World->GetOutermost()->GetName() != P.Map) World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);       // only this one map is opened (never Kumaon: CheckMapPath)
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	ALandscape* Landscape = nullptr;
	for (TActorIterator<ALandscape> It(World); It; ++It) Landscape = *It;
	if (!Landscape) { OutError = TEXT("no landscape in the map"); return false; }
	float VergeBare = 0.f;
	if (UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(Landscape->LandscapeMaterial.Get())) MI->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("VergeBareM"))), VergeBare);
	TArray<ALandscapeProxy*> Proxies;
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It) Proxies.Add(*It);
	// the grass maps (the material's grass weights per landscape vertex) are rendered first; the amortized builder of the subsystem would need ticks
	if (ULandscapeSubsystem* LS = World->GetSubsystem<ULandscapeSubsystem>()) LS->BuildGrassMaps(UE::Landscape::EBuildFlags::None);
	const HtsCorridorRoads::FFrame F = FrameOf(P);
	int32 TotalInstances = 0, TotalOnRoad = 0, TotalInBand = 0; FString Spots;
	for (const FVector2d& S : SpotsM)
	{
		for (ALandscapeProxy* Pr : Proxies) Pr->FlushGrassComponents(nullptr, false);
		FVector Cam(S.X * 100.0, S.Y * 100.0, 0.0);
		const TOptional<float> Z = Landscape->GetHeightAtLocation(Cam, EHeightfieldSource::Editor);
		Cam.Z = Z.IsSet() ? Z.GetValue() + 200.0 : 0.0;
		for (ALandscapeProxy* Pr : Proxies) Pr->UpdateGrass(TArray<FVector>{ Cam }, /*bForceSync*/ true);
		int32 Inst = 0, Road = 0, Band = 0, Comps = 0;
		for (ALandscapeProxy* Pr : Proxies) for (UHierarchicalInstancedStaticMeshComponent* Hc : Pr->FoliageComponents)
		{
			if (!Hc) continue;
			++Comps;
			const int32 N = Hc->GetInstanceCount();
			for (int32 i = 0; i < N; ++i)
			{
				FTransform Tf;
				if (!Hc->GetInstanceTransform(i, Tf, /*bWorldSpace*/ true)) continue;
				const double X = Tf.GetLocation().X / 100.0, Y = Tf.GetLocation().Y / 100.0;
				++Inst;
				if (LevOnRoadSurface(*Roads, X, Y) && ++Road <= 5) UE_LOG(LogHtsWorldGen, Log, TEXT("grass audit: a grass instance stands on a road surface at (%.1f, %.1f) m (grid %.1f, %.1f)"), X, Y, F.GameToGrid(FVector3d(X, Y, 0.0)).X, F.GameToGrid(FVector3d(X, Y, 0.0)).Y);
				if (bGu) { const FVector3d Gd = F.GameToGrid(FVector3d(X, Y, 0.0)); if (G.DistAt(Gd.X, Gd.Y) <= VergeBare) ++Band; }
			}
		}
		TotalInstances += Inst; TotalOnRoad += Road; TotalInBand += Band;
		Spots += FString::Printf(TEXT("%s{\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"components\":%d,\"instances\":%d,\"on_road\":%d,\"in_bare_band\":%d}"), Spots.IsEmpty() ? TEXT("") : TEXT(","), S.X, S.Y, Cam.Z / 100.0, Comps, Inst, Road, Band);
		UE_LOG(LogHtsWorldGen, Log, TEXT("grass audit: spot (%.1f, %.1f) m: %d grass components, %d instances, %d on a road surface, %d inside the bare band (VergeBareM %.1f)"), S.X, S.Y, Comps, Inst, Road, Band, VergeBare);
	}
	for (ALandscapeProxy* Pr : Proxies) Pr->FlushGrassComponents(nullptr, false);
	OutReport = FString::Printf(TEXT("{\"map\":\"%s\",\"spots\":[%s],\"instances\":%d,\"on_road\":%d,\"in_bare_band\":%d,\"verge_bare_m\":%.1f,\"ground_use\":%s,\"seconds\":%.1f}"), *P.Map, *Spots, TotalInstances, TotalOnRoad, TotalInBand, VergeBare, bGu ? TEXT("true") : TEXT("false"), FPlatformTime::Seconds() - T0);
	if (TotalInstances == 0) { OutError = TEXT("no grass instance was made at any spot (the grass maps did not render, or the grass types are off): nothing proven"); return false; }
	if (TotalOnRoad > 0) { OutError = FString::Printf(TEXT("%d grass instances stand on a road surface (producer rule R8: nothing in a drivable lane)"), TotalOnRoad); return false; }
	return true;
}

bool HtsCorridorLevel::RebuildGrass(const FString& Map, FString& OutReport, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(Map, OutError)) return false;
	if (!GEditor || !FApp::CanEverRender()) { OutError = TEXT("needs the editor with rendering: the grass maps are drawn on the GPU"); return false; }
	if (!FPackageName::DoesPackageExist(Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *Map); return false; }
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(Map);
	if (!World || World->GetOutermost()->GetName() != Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *Map); return false; }
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	int32 Redone = 0; TSet<ALandscapeProxy*> Touched;
	const int32 Off = LevSettleGrass(World, LevGrassMaxGapCm, Redone, Touched);
	TArray<UPackage*> Pkgs;
	for (ALandscapeProxy* Pr : Touched) { Pr->MarkPackageDirty(); Pkgs.AddUnique(Pr->GetPackage()); }
	const bool bSaved = Off == 0 && Pkgs.Num() > 0 && UEditorLoadingAndSavingUtils::SavePackages(Pkgs, false);      // a wrong result is not saved
	OutReport = FString::Printf(TEXT("{\"redone\":%d,\"still_off\":%d,\"packages\":%d,\"saved\":%s,\"seconds\":%.0f}"), Redone, Off, Pkgs.Num(), bSaved ? TEXT("true") : TEXT("false"), FPlatformTime::Seconds() - T0);
	if (Off > 0) { OutError = FString::Printf(TEXT("%d grass maps are still off the ground: not saved"), Off); return false; }
	if (Pkgs.Num() > 0 && !bSaved) { OutError = TEXT("saving failed (see the log)"); return false; }
	return true;
}

bool HtsCorridorLevel::GrassHeights(const FString& Map, double MaxGapCm, const FString& OutCsv, FString& OutReport, FString& OutError)
{
	if (!CheckMapPath(Map, OutError)) return false;
	if (!FPackageName::DoesPackageExist(Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *Map); return false; }
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(Map);
	if (!World || World->GetOutermost()->GetName() != Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *Map); return false; }
	int32 Comps = 0, NoMap = 0, NoGrass = 0, Bad = 0, BadCurrent = 0, Outdated = 0; double Worst = 0.0;
	FString Csv = TEXT("actor,component,x_m,y_m,max_gap_cm,mean_gap_cm,over_20cm,hash_current\n");
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.ActorClasses = { ALandscapeProxy::StaticClass() };
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [&](const FWorldPartitionActorDescInstance* Desc)
	{
		ALandscapeProxy* Proxy = Cast<ALandscapeProxy>(Desc->GetActor());
		if (!Proxy) return true;
		for (ULandscapeComponent* C : Proxy->LandscapeComponents)
		{
			if (!C) continue;
			++Comps;
			double Mean = 0.0; int32 Over = 0; bool bEmpty = false;
			const double Max = LevGrassGapCm(C, Mean, Over, bEmpty);
			if (Max == MAX_dbl) { ++NoMap; continue; }
			if (bEmpty) { ++NoGrass; continue; }
			const bool bCurrent = C->ComputeGrassMapGenerationHash() == C->GrassData->GenerationHash, bBad = FMath::Abs(Max) > MaxGapCm;
			Outdated += !bCurrent; Bad += bBad; BadCurrent += bBad && bCurrent; Worst = FMath::Max(Worst, FMath::Abs(Max));
			const FVector At = C->GetComponentTransform().TransformPosition(FVector(C->ComponentSizeQuads * 0.5, C->ComponentSizeQuads * 0.5, 0.0));
			Csv += FString::Printf(TEXT("%s,%s,%.0f,%.0f,%.0f,%.1f,%d,%d\n"), *Proxy->GetActorLabel(), *C->GetName(), At.X / 100.0, At.Y / 100.0, Max, Mean, Over, bCurrent ? 1 : 0);
		}
		return true;
	}, Params);
	if (!OutCsv.IsEmpty() && !FFileHelper::SaveStringToFile(Csv, *OutCsv)) { OutError = TEXT("cannot write ") + OutCsv; return false; }
	OutReport = FString::Printf(TEXT("{\"components\":%d,\"no_grass_map\":%d,\"no_grass\":%d,\"bad\":%d,\"bad_but_hash_current\":%d,\"hash_outdated\":%d,\"worst_cm\":%.0f}"), Comps, NoMap, NoGrass, Bad, BadCurrent, Outdated, Worst);
	if (Comps == 0 || NoMap + NoGrass == Comps) { OutError = TEXT("no grass map was read: nothing proven"); return false; }
	if (Bad > 0) { OutError = FString::Printf(TEXT("%d of %d landscape components hold grass heights more than %.0f cm off the ground"), Bad, Comps, MaxGapCm); return false; }
	return true;
}

bool HtsCorridorLevel::LowerBeds(const FPlan& Before, const FPlan& P, FString& OutReport, FString& OutError, bool bAlsoRaise)
{
	const double T0 = FPlatformTime::Seconds();
	if (!CheckMapPath(P.Map, OutError)) return false;
	if (Before.Verts != P.Verts || Before.ZScale != P.ZScale || Before.ActorZM != P.ActorZM || Before.X0 != P.X0 || Before.Y0 != P.Y0) { OutError = TEXT("the two terrains are not the same square"); return false; }
	if (!GEditor || !FApp::CanEverRender()) { OutError = TEXT("needs the editor with rendering"); return false; }
	if (!FPackageName::DoesPackageExist(P.Map)) { OutError = FString::Printf(TEXT("map %s does not exist"), *P.Map); return false; }
	const int64 Count = int64(P.Verts) * P.Verts;
	auto Load = [Count, &OutError](const FString& File, TArray<uint16>& H)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || Bytes.Num() != Count * 2) { OutError = TEXT("cannot read ") + File; return false; }
		H.SetNumUninitialized(Count); FMemory::Memcpy(H.GetData(), Bytes.GetData(), Bytes.Num());
		return true;
	};
	TArray<uint16> Old, New;
	if (!Load(Before.R16, Old) || !Load(P.R16, New)) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World || World->GetOutermost()->GetName() != P.Map) World = UEditorLoadingAndSavingUtils::LoadMap(P.Map);
	if (!World || World->GetOutermost()->GetName() != P.Map || !World->GetWorldPartition()) { OutError = FString::Printf(TEXT("%s did not open as a World Partition map"), *P.Map); return false; }
	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	Params.bKeepReferences = true;
	Params.ActorClasses = { ALandscapeStreamingProxy::StaticClass() };
	FWorldPartitionHelpers::FForEachActorWithLoadingResult Loaded;
	FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [](const FWorldPartitionActorDescInstance*) { return true; }, Params, Loaded);
	ALandscape* Landscape = nullptr; int32 Landscapes = 0;
	for (TActorIterator<ALandscape> It(World); It; ++It) { ++Landscapes; Landscape = *It; }
	if (Landscapes != 1 || !Landscape || !Landscape->GetEditLayerConst(0)) { OutError = FString::Printf(TEXT("%d landscapes with an edit layer in %s, 1 expected"), Landscapes, *P.Map); return false; }
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	const double TolV = 8.0;                          // 8 height steps: the merge's rounding (design value)

	// refused twice: most changed vertices already at the new ground means the beds are in
	int64 Probe = 0, Already = 0;
	for (const int64 i : HtsCorridorWater::LowerProbes(Old, New, int32(4 * TolV)))
	{
		uint16 V = 0;
		if (LevRenderedHeight(Info, int32(i % P.Verts), int32(i / P.Verts), P.Verts, V)) { ++Probe; Already += FMath::Abs(double(V) - New[i]) <= TolV; }
	}
	if (Probe == 0) { OutError = TEXT("nothing to lower, or the landscape could not be read"); return false; }
	if (Already * 2 > Probe) { OutError = FString::Printf(TEXT("the beds are already in this map (%lld of %lld probes): not dug twice"), Already, Probe); return false; }

	TArray<TPair<FIntPoint, uint16>> Want;
	int64 Changed = 0; int32 Tiles = 0;
	{
		FLandscapeEditDataInterface Edit(Info, Landscape->GetEditLayerConst(0)->GetGuid());
		constexpr int32 Tile = 256;                   // tiles that share no vertex, so none is lowered twice
		TArray<uint16> Cur, A, B;
		for (int32 Y0 = 0; Y0 < P.Verts; Y0 += Tile)
			for (int32 X0 = 0; X0 < P.Verts; X0 += Tile)
			{
				const int32 X1 = FMath::Min(X0 + Tile, P.Verts) - 1, Y1 = FMath::Min(Y0 + Tile, P.Verts) - 1, W = X1 - X0 + 1, Hh = Y1 - Y0 + 1;
				A.SetNumUninitialized(W * Hh); B.SetNumUninitialized(W * Hh);
				bool bAny = false;
				for (int32 r = 0; r < Hh; ++r) for (int32 c = 0; c < W; ++c) { const int64 i = int64(Y0 + r) * P.Verts + X0 + c; A[r * W + c] = Old[i]; B[r * W + c] = New[i]; bAny |= New[i] < Old[i] || (bAlsoRaise && New[i] > Old[i]); }
				if (!bAny) continue;
				Cur.SetNumZeroed(W * Hh);
				Edit.GetHeightDataFast(X0, Y0, X1, Y1, Cur.GetData(), W);
				Changed += HtsCorridorWater::LowerOnly(Cur, A, B, bAlsoRaise);
				for (int32 k = 0; k < W * Hh; ++k) if ((B[k] < A[k] || (bAlsoRaise && B[k] > A[k])) && k % 31 == 0) Want.Emplace(FIntPoint(X0 + k % W, Y0 + k / W), Cur[k]);
				Edit.SetHeightData(X0, Y0, X1, Y1, Cur.GetData(), W, /*InCalcNormals*/ false);
				++Tiles;
			}
		Edit.Flush();
	}
	Landscape->ForceLayersFullUpdate();
	int64 Off = 0; double Worst = 0.0;
	for (const TPair<FIntPoint, uint16>& S : Want)
	{
		uint16 V = 0;
		if (!LevRenderedHeight(Info, S.Key.X, S.Key.Y, P.Verts, V)) { ++Off; continue; }
		const double D = FMath::Abs(double(V) - double(S.Value));
		Worst = FMath::Max(Worst, D); Off += D > TolV;
	}
	int32 GrassRedone = 0; TSet<ALandscapeProxy*> GrassTouched;
	if (const int32 GrassOff = LevSettleGrass(World, LevGrassMaxGapCm, GrassRedone, GrassTouched)) { OutError = FString::Printf(TEXT("%d grass maps are still off the ground: not saved"), GrassOff); return false; }
	TArray<UPackage*> Pkgs;
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It) { It->MarkPackageDirty(); Pkgs.AddUnique(It->GetPackage()); }
	const bool bOk = Want.Num() > 0 && Off == 0;
	const bool bSaved = bOk && UEditorLoadingAndSavingUtils::SavePackages(Pkgs, false);      // a wrong result is not saved
	OutReport = FString::Printf(TEXT("{\"changed\":%lld,\"tiles\":%d,\"samples\":%d,\"off\":%lld,\"worst_steps\":%.0f,\"saved\":%s,\"seconds\":%.0f}"), Changed, Tiles, Want.Num(), Off, Worst, bSaved ? TEXT("true") : TEXT("false"), FPlatformTime::Seconds() - T0);
	if (!bOk) { OutError = TEXT("after the merge the ground is not what was asked: not saved"); return false; }
	if (!bSaved) { OutError = TEXT("saving failed (see the log)"); return false; }
	return true;
}
