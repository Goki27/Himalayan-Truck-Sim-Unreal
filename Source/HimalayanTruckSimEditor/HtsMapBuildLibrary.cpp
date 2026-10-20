#include "HtsMapBuildLibrary.h"

#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "LandscapeSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/HtsRoad.h"
#include "RoadScene.h"
#include "RoadActor.h"
#include "RoadLane.h"
#include "RoadCurve.h"
#include "RoadBoundary.h"
#include "LaneShape.h"
#include "LaneMarkStyle.h"
#include "Kismet/GameplayStatics.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "WaterBodyRiverActor.h"
#include "WaterBodyRiverComponent.h"
#include "WaterSplineComponent.h"
#include "WaterSplineMetadata.h"
#include "WaterBodyLakeActor.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsMap, Log, All);

bool UHtsMapBuildLibrary::NewPartitionedMap(const FString& AssetPath)
{
	if (!GEditor) return false;
	UWorld* World = GEditor->NewMap(/*bIsPartitionedWorld*/ true);
	if (!World) return false;
	const bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, AssetPath);
	UE_LOG(LogHtsMap, Log, TEXT("NewPartitionedMap %s saved=%d"), *AssetPath, bSaved ? 1 : 0);
	return bSaved;
}

FString UHtsMapBuildLibrary::CreateLandscapeFromRaw(const FString& RawFile, int32 Size, int32 QuadsPerSection, int32 SectionsPerComponent,
	FVector Scale, FVector CornerLocation, int32 GridSizeComponents, UMaterialInterface* Material)
{
	if (!GEditor) return TEXT("ERROR no editor");
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return TEXT("ERROR no world");
	const int32 QuadsPerComponent = QuadsPerSection * SectionsPerComponent;
	if (QuadsPerComponent <= 0 || (Size - 1) % QuadsPerComponent != 0)
		return FString::Printf(TEXT("ERROR size %d is not components x %d quads + 1"), Size, QuadsPerComponent);

	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *RawFile)) return TEXT("ERROR cannot read ") + RawFile;
	const int64 Expected = int64(Size) * Size * 2;
	if (Bytes.Num() != Expected) return FString::Printf(TEXT("ERROR %s has %d bytes, expected %lld"), *RawFile, Bytes.Num(), Expected);

	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Size * Size);
	FMemory::Memcpy(Heights.GetData(), Bytes.GetData(), Bytes.Num());
	Bytes.Empty();

	TMap<FGuid, TArray<uint16>> HeightDataPerLayers;
	HeightDataPerLayers.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayers;
	MaterialLayerDataPerLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	const double T0 = FPlatformTime::Seconds();
	ALandscape* Landscape = World->SpawnActor<ALandscape>(CornerLocation, FRotator::ZeroRotator);
	if (!Landscape) return TEXT("ERROR spawn failed");
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorRelativeScale3D(Scale);
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((Size * Size) / (2048 * 2048) + 1), (uint32)2);
	Landscape->Import(FGuid::NewGuid(), 0, 0, Size - 1, Size - 1, SectionsPerComponent, QuadsPerSection, HeightDataPerLayers, *RawFile,
		MaterialLayerDataPerLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());

	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!Info) return TEXT("ERROR no landscape info after import");
	Info->UpdateLayerInfoMap(Landscape);
	Landscape->SetActorLabel(TEXT("Kumaon_Landscape"));
	// Edit layer 0 ("Layer") belongs to the pipeline and is replaced on every rebuild; artists sculpt on the layer
	// above it, which a rebuild never touches (Docs/ARTIST_GUIDE.md).
	if (Landscape->GetLayerIndex(FName(TEXT("Artist_Sculpt"))) == INDEX_NONE) Landscape->CreateLayer(FName(TEXT("Artist_Sculpt")));

	if (ULandscapeSubsystem* LS = World->GetSubsystem<ULandscapeSubsystem>())
	{
		if (LS->IsGridBased() && GridSizeComponents > 0) LS->ChangeGridSize(Info, GridSizeComponents);
	}
	UE_LOG(LogHtsMap, Log, TEXT("CreateLandscapeFromRaw %s: %d x %d in %.1f s"), *RawFile, Size, Size, FPlatformTime::Seconds() - T0);
	return Landscape->GetPathName();
}

int32 UHtsMapBuildLibrary::BuildRoadsFromJson(const FString& JsonFile, UMaterialInterface* RoadMaterial, UMaterialInterface* ShoulderMaterial)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return -1;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *JsonFile)) { UE_LOG(LogHtsMap, Error, TEXT("cannot read %s"), *JsonFile); return -1; }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;
	const TArray<TSharedPtr<FJsonValue>>* Roads = nullptr;
	if (!Root->TryGetArrayField(TEXT("roads"), Roads)) return -1;

	TArray<AHtsRoad*> Old;
	for (TActorIterator<AHtsRoad> It(World); It; ++It) Old.Add(*It);
	for (AHtsRoad* R : Old) World->EditorDestroyActor(R, true);

	const double T0 = FPlatformTime::Seconds();
	int32 Count = 0;
	static const TCHAR* ClassFolder[] = { TEXT("Roads/NH"), TEXT("Roads/SH"), TEXT("Roads/ODR") };
	for (const TSharedPtr<FJsonValue>& V : *Roads)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& Pts = O->GetArrayField(TEXT("pts"));
		if (Pts.Num() < 2) continue;
		TArray<FVector> World3; World3.Reserve(Pts.Num());
		for (const TSharedPtr<FJsonValue>& P : Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = P->AsArray();
			World3.Add(FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) * 100.0);
		}
		const FVector Origin = World3[0];
		FActorSpawnParameters SP; SP.bDeferConstruction = true;
		AHtsRoad* Road = World->SpawnActor<AHtsRoad>(AHtsRoad::StaticClass(), FTransform(Origin), SP);
		if (!Road) continue;
		for (FVector& P : World3) P -= Origin;
		Road->Points = MoveTemp(World3);
		Road->RoadClass = (int32)O->GetNumberField(TEXT("cls"));
		Road->WidthM = (float)O->GetNumberField(TEXT("width"));
		Road->Ref = O->GetStringField(TEXT("ref"));
		Road->RoadName = O->GetStringField(TEXT("name"));
		Road->RealLengthM = (float)O->GetNumberField(TEXT("real_m"));
		Road->RoadMaterial = RoadMaterial;
		Road->ShoulderMaterial = ShoulderMaterial;
		Road->FinishSpawning(FTransform(Origin));
		Road->SetFolderPath(FName(ClassFolder[FMath::Clamp(Road->RoadClass, 0, 2)]));
		Road->SetActorLabel(FString::Printf(TEXT("Road_%s_%04d"), Road->Ref.IsEmpty() ? TEXT("ODR") : *Road->Ref.Replace(TEXT(" "), TEXT("")), Count));
		++Count;
	}
	const TArray<TSharedPtr<FJsonValue>>* Junctions = nullptr;
	int32 Pads = 0;
	if (Root->TryGetArrayField(TEXT("junctions"), Junctions))
	{
		for (const TSharedPtr<FJsonValue>& V : *Junctions)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			const FVector At(O->GetNumberField(TEXT("x")) * 100.0, O->GetNumberField(TEXT("y")) * 100.0, O->GetNumberField(TEXT("z")) * 100.0);
			FActorSpawnParameters SP; SP.bDeferConstruction = true;
			AHtsRoad* Pad = World->SpawnActor<AHtsRoad>(AHtsRoad::StaticClass(), FTransform(At), SP);
			if (!Pad) continue;
			Pad->bJunctionPad = true;
			Pad->PadRadiusM = (float)O->GetNumberField(TEXT("r"));
			Pad->RoadMaterial = RoadMaterial;
			Pad->ShoulderMaterial = ShoulderMaterial;
			Pad->FinishSpawning(FTransform(At));
			Pad->SetFolderPath(FName(TEXT("Roads/Junctions")));
			Pad->SetActorLabel(FString::Printf(TEXT("Junction_%04d"), Pads));
			++Pads;
		}
	}
	UE_LOG(LogHtsMap, Log, TEXT("BuildRoadsFromJson: %d roads, %d junction pads in %.1f s"), Count, Pads, FPlatformTime::Seconds() - T0);
	return Count;
}

namespace
{
	// Douglas-Peucker on XY (cm): the corner points RoadBuilder fits its arcs and spirals between
	void SimplifyDP(const TArray<FVector>& P, int32 A, int32 B, double Tol, TArray<bool>& Keep)
	{
		if (B <= A + 1) return;
		const FVector2D PA(P[A]), PB(P[B]);
		const FVector2D AB = PB - PA; const double L = AB.Size();
		int32 Best = -1; double BestD = Tol;
		for (int32 i = A + 1; i < B; ++i)
		{
			const FVector2D Q = FVector2D(P[i]) - PA;
			const double D = L > 1e-6 ? FMath::Abs(Q.X * AB.Y - Q.Y * AB.X) / L : Q.Size();
			if (D > BestD) { BestD = D; Best = i; }
		}
		if (Best >= 0) { Keep[Best] = true; SimplifyDP(P, A, Best, Tol, Keep); SimplifyDP(P, Best, B, Tol, Keep); }
	}
}

int32 UHtsMapBuildLibrary::BuildRoadBuilderScene(const FString& JsonFile, UObject* StyleNH, UObject* StyleSH, UObject* StyleODR,
	FVector2D CentreM, float RadiusM, float CornerToleranceM, float MaxRadiusM, bool bJunctions)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *JsonFile)) return -1;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;
	const TArray<TSharedPtr<FJsonValue>>* Roads = nullptr;
	if (!Root->TryGetArrayField(TEXT("roads"), Roads)) return -1;

	ARoadScene* Scene = Cast<ARoadScene>(UGameplayStatics::GetActorOfClass(World, ARoadScene::StaticClass()));
	if (!Scene) { Scene = World->SpawnActor<ARoadScene>(); Scene->SetActorLabel(TEXT("RoadScene_Kumaon")); }
	URoadStyle* Styles[3] = { Cast<URoadStyle>(StyleNH), Cast<URoadStyle>(StyleSH), Cast<URoadStyle>(StyleODR) };
	const double T0 = FPlatformTime::Seconds();

	// junction nodes: road ends keyed by the OSM node (a = start, b = end)
	struct FEnd { ARoadActor* Road; bool bStart; };
	TMap<FString, TArray<FEnd>> Ends;
	int32 Built = 0;
	for (const TSharedPtr<FJsonValue>& V : *Roads)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& Pts = O->GetArrayField(TEXT("pts"));
		if (Pts.Num() < 2) continue;
		TArray<FVector> P; P.Reserve(Pts.Num());
		for (const TSharedPtr<FJsonValue>& J : Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = J->AsArray();
			P.Add(FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) * 100.0);
		}
		if (RadiusM > 0.f)
		{
			bool bNear = false;
			for (const FVector& Q : P) if (FVector2D::Distance(FVector2D(Q) / 100.0, CentreM) < RadiusM) { bNear = true; break; }
			if (!bNear) continue;
		}
		const int32 Cls = FMath::Clamp((int32)O->GetNumberField(TEXT("cls")), 0, 2);
		URoadStyle* Style = Styles[Cls] ? Styles[Cls] : Styles[1];
		if (!Style) continue;

		// corner points
		TArray<bool> Keep; Keep.Init(false, P.Num()); Keep[0] = Keep.Last() = true;
		SimplifyDP(P, 0, P.Num() - 1, CornerToleranceM * 100.0, Keep);
		ARoadActor* Road = Scene->AddRoad(Style, P[0].Z);
		Road->RoadPoints.Reset();
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (!Keep[i]) continue;
			FRoadPoint RP; RP.Pos = FVector2D(P[i]); RP.MaxRadius = MaxRadiusM * 100.0; RP.CurvatureBlend = 0.5;
			Road->RoadPoints.Add(RP);
		}
		Road->UpdateCurve();
		// heights every ~40 m along our profile, scaled onto the fitted curve's length
		double PolyLen = 0; TArray<double> Cum; Cum.Add(0);
		for (int32 i = 1; i < P.Num(); ++i) { PolyLen += FVector2D::Distance(FVector2D(P[i]), FVector2D(P[i - 1])); Cum.Add(PolyLen); }
		const double CurveLen = Road->Length();
		Road->HeightPoints.Reset();
		const int32 NH = FMath::Max(2, FMath::CeilToInt(PolyLen / 4000.0) + 1);
		for (int32 k = 0; k < NH; ++k)
		{
			const double D = PolyLen * k / (NH - 1);
			int32 i = 1; while (i < Cum.Num() - 1 && Cum[i] < D) ++i;
			const double T = (D - Cum[i - 1]) / FMath::Max(1e-6, Cum[i] - Cum[i - 1]);
			FHeightPoint HP; HP.Dist = CurveLen * (PolyLen > 0 ? D / PolyLen : 0); HP.Height = FMath::Lerp(P[i - 1].Z, P[i].Z, T); HP.Range = 2000;
			Road->HeightPoints.Add(HP);
		}
		Road->UpdateCurve();
		const TArray<TSharedPtr<FJsonValue>>& KA = O->GetArrayField(TEXT("a"));
		const TArray<TSharedPtr<FJsonValue>>& KB = O->GetArrayField(TEXT("b"));
		Ends.FindOrAdd(FString::Printf(TEXT("%.7f,%.7f"), KA[0]->AsNumber(), KA[1]->AsNumber())).Add({ Road, true });
		Ends.FindOrAdd(FString::Printf(TEXT("%.7f,%.7f"), KB[0]->AsNumber(), KB[1]->AsNumber())).Add({ Road, false });
		++Built;
	}
	int32 Joins = 0;
	if (bJunctions)
	{
		for (TPair<FString, TArray<FEnd>>& KV : Ends)
		{
			TArray<FEnd>& L = KV.Value;
			if (L.Num() < 2) continue;
			for (int32 i = 1; i < L.Num(); ++i)
			{
				Scene->AddJunction(L[0].Road, L[0].bStart ? 0.0 : L[0].Road->Length(), L[i].Road, L[i].bStart ? 0.0 : L[i].Road->Length());
				++Joins;
			}
		}
	}
	Scene->Rebuild();
	UE_LOG(LogHtsMap, Log, TEXT("BuildRoadBuilderScene: %d roads, %d junction links in %.1f s"), Built, Joins, FPlatformTime::Seconds() - T0);
	return Built;
}

namespace
{
	ARoadActor* MakeRoadBuilderRoad(ARoadScene* Scene, URoadStyle* Style, const TArray<FVector>& P, double CornerTolCm, double MaxRadiusCm)
	{
		TArray<bool> Keep; Keep.Init(false, P.Num()); Keep[0] = Keep.Last() = true;
		SimplifyDP(P, 0, P.Num() - 1, CornerTolCm, Keep);
		ARoadActor* Road = Scene->AddRoad(Style, P[0].Z);
		Road->RoadPoints.Reset();
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (!Keep[i]) continue;
			FRoadPoint RP; RP.Pos = FVector2D(P[i]); RP.MaxRadius = MaxRadiusCm; RP.CurvatureBlend = 0.5;
			Road->RoadPoints.Add(RP);
		}
		Road->UpdateCurve();
		double PolyLen = 0; TArray<double> Cum; Cum.Add(0);
		for (int32 i = 1; i < P.Num(); ++i) { PolyLen += FVector2D::Distance(FVector2D(P[i]), FVector2D(P[i - 1])); Cum.Add(PolyLen); }
		const double CurveLen = Road->Length();
		Road->HeightPoints.Reset();
		const int32 NH = FMath::Max(2, FMath::CeilToInt(PolyLen / 4000.0) + 1);
		for (int32 k = 0; k < NH; ++k)
		{
			const double D = PolyLen * k / (NH - 1);
			int32 i = 1; while (i < Cum.Num() - 1 && Cum[i] < D) ++i;
			const double T = (D - Cum[i - 1]) / FMath::Max(1e-6, Cum[i] - Cum[i - 1]);
			FHeightPoint HP; HP.Dist = CurveLen * (PolyLen > 0 ? D / PolyLen : 0); HP.Height = FMath::Lerp(P[i - 1].Z, P[i].Z, T); HP.Range = 2000;
			Road->HeightPoints.Add(HP);
		}
		Road->UpdateCurve();
		return Road;
	}
}

int32 UHtsMapBuildLibrary::BuildRoadBuilderStrokes(const FString& JsonFile, UObject* StyleNH, UObject* StyleSH, UObject* StyleODR,
	FVector2D CentreM, float RadiusM, float CornerToleranceM, float MaxRadiusM, float MinLengthM)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *JsonFile)) return -1;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;
	const TArray<TSharedPtr<FJsonValue>>* Strokes = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Conns = nullptr;
	if (!Root->TryGetArrayField(TEXT("strokes"), Strokes) || !Root->TryGetArrayField(TEXT("connections"), Conns)) return -1;

	ARoadScene* Scene = Cast<ARoadScene>(UGameplayStatics::GetActorOfClass(World, ARoadScene::StaticClass()));
	if (!Scene) { Scene = World->SpawnActor<ARoadScene>(); Scene->SetActorLabel(TEXT("RoadScene_Kumaon")); }
	URoadStyle* Styles[3] = { Cast<URoadStyle>(StyleNH), Cast<URoadStyle>(StyleSH), Cast<URoadStyle>(StyleODR) };
	const double T0 = FPlatformTime::Seconds();
	TMap<int32, ARoadActor*> Built;
	for (int32 si = 0; si < Strokes->Num(); ++si)
	{
		const TSharedPtr<FJsonObject> O = (*Strokes)[si]->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& Pts = O->GetArrayField(TEXT("pts"));
		if (Pts.Num() < 2) continue;
		TArray<FVector> P; P.Reserve(Pts.Num());
		double Len = 0;
		for (const TSharedPtr<FJsonValue>& J : Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = J->AsArray();
			P.Add(FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) * 100.0);
			if (P.Num() > 1) Len += FVector2D::Distance(FVector2D(P.Last()), FVector2D(P[P.Num() - 2])) / 100.0;
		}
		if (Len < MinLengthM) continue;
		if (RadiusM > 0.f)
		{
			bool bNear = false;
			for (const FVector& Q : P) if (FVector2D::Distance(FVector2D(Q) / 100.0, CentreM) < RadiusM) { bNear = true; break; }
			if (!bNear) continue;
		}
		const int32 Cls = FMath::Clamp((int32)O->GetNumberField(TEXT("cls")), 0, 2);
		URoadStyle* Style = Styles[Cls] ? Styles[Cls] : Styles[1];
		if (!Style) continue;
		ARoadActor* Road = MakeRoadBuilderRoad(Scene, Style, P, CornerToleranceM * 100.0, MaxRadiusM * 100.0);
		if (Road->Length() < 100.0) { Scene->DestroyRoad(Road); continue; }
		Road->SetActorLabel(FString::Printf(TEXT("RB_%s_%04d"), O->GetStringField(TEXT("ref")).IsEmpty() ? TEXT("ODR") : *O->GetStringField(TEXT("ref")).Replace(TEXT(" "), TEXT("")), si));
		Built.Add(si, Road);
		if (Built.Num() % 50 == 0) UE_LOG(LogHtsMap, Log, TEXT("BuildRoadBuilderStrokes: %d / %d strokes, %d roads, %.0f s"), si + 1, Strokes->Num(), Built.Num(), FPlatformTime::Seconds() - T0);
	}
	UE_LOG(LogHtsMap, Log, TEXT("BuildRoadBuilderStrokes: %d roads laid in %.0f s, connecting branches"), Built.Num(), FPlatformTime::Seconds() - T0);
	int32 Joined = 0;
	for (const TSharedPtr<FJsonValue>& V : *Conns)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		ARoadActor** Child = Built.Find((int32)O->GetNumberField(TEXT("child")));
		ARoadActor** Parent = Built.Find((int32)O->GetNumberField(TEXT("parent")));
		if (!Child || !Parent || *Child == *Parent) continue;
		const int32 End = (int32)O->GetNumberField(TEXT("child_end"));
		if ((*Child)->ConnectedParents[End] != nullptr || (*Child)->RoadPoints.Num() < 2) continue;
		const FVector2D EndPos = End ? (*Child)->RoadPoints.Last().Pos : (*Child)->RoadPoints[0].Pos;
		FVector2D UV = (*Parent)->GetUV(EndPos);
		if (UV.X < 1.0 || UV.X > (*Parent)->Length() - 1.0) continue;     // parent ends here too: no T junction to make
		UV.Y = 0.0;
		(*Child)->AddDirPoint(End);
		(*Child)->ConnectTo(*Parent, UV, End);
		(*Child)->UpdateCurve();
		++Joined;
	}
	UE_LOG(LogHtsMap, Log, TEXT("BuildRoadBuilderStrokes: %d branches connected at %.0f s, rebuilding the scene (junctions)"), Joined, FPlatformTime::Seconds() - T0);
	Scene->Rebuild();
	UE_LOG(LogHtsMap, Log, TEXT("BuildRoadBuilderStrokes: %d roads, %d branch connections, %d junctions in %.1f s"), Built.Num(), Joined, Scene->Junctions.Num(), FPlatformTime::Seconds() - T0);
	return Built.Num();
}

int32 UHtsMapBuildLibrary::ExportRoadBuilderScene(const FString& JsonOut)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return -1;
	FString Out = TEXT("{\"roads\":[");
	int32 N = 0;
	auto Poly = [](URoadBoundary* B, FString& S)
	{
		S += TEXT("[");
		if (B)
		{
			const TArray<FPolyPoint>& Pts = B->Curve.Points;
			for (int32 i = 0; i < Pts.Num(); ++i)
				S += FString::Printf(TEXT("%s[%.2f,%.2f,%.2f]"), i ? TEXT(",") : TEXT(""), Pts[i].Pos.X / 100.0, Pts[i].Pos.Y / 100.0, Pts[i].Pos.Z / 100.0);
		}
		S += TEXT("]");
	};
	for (TActorIterator<ARoadActor> It(World); It; ++It)
	{
		ARoadActor* Road = *It;
		if (!Road->BaseCurve || Road->BaseCurve->Curve.Points.Num() < 2) continue;
		Out += N ? TEXT(",{\"c\":") : TEXT("{\"c\":");
		Poly(Road->BaseCurve, Out);
		Out += TEXT(",\"l\":"); Poly(Road->GetRoadEdge(RD_LEFT), Out);
		Out += TEXT(",\"r\":"); Poly(Road->GetRoadEdge(RD_RIGHT), Out);
		Out += FString::Printf(TEXT(",\"junction_link\":%s}"), Road->GetAttachParentActor() && Road->GetAttachParentActor()->IsA<AJunctionActor>() ? TEXT("true") : TEXT("false"));
		++N;
	}
	Out += TEXT("]}");
	FFileHelper::SaveStringToFile(Out, *JsonOut);
	UE_LOG(LogHtsMap, Log, TEXT("ExportRoadBuilderScene: %d roads -> %s"), N, *JsonOut);
	return N;
}

FString UHtsMapBuildLibrary::DescribeRoadStyle(UObject* StyleObj)
{
	URoadStyle* Style = Cast<URoadStyle>(StyleObj);
	if (!Style) return TEXT("not a URoadStyle");
	FString S;
	auto Dump = [&S](const TCHAR* Side, const TArray<FRoadLaneStyle>& Lanes)
	{
		for (const FRoadLaneStyle& L : Lanes)
			S += FString::Printf(TEXT("%s type=%d width=%.0f shape=%s mark=%s | "), Side, (int32)L.LaneType, L.Width,
				L.LaneShape ? *L.LaneShape->GetName() : TEXT("-"), L.LaneMarking ? *L.LaneMarking->GetName() : TEXT("-"));
	};
	Dump(TEXT("L"), Style->LeftLanes); Dump(TEXT("R"), Style->RightLanes);
	S += FString::Printf(TEXT("centre mark=%s ground=%d"), Style->BaseCurveMark ? *Style->BaseCurveMark->GetName() : TEXT("-"), Style->bHasGround ? 1 : 0);
	return S;
}

bool UHtsMapBuildLibrary::ConfigureRoadStyle(UObject* StyleObj, int32 LanesPerSide, float DrivingWidthCm, float ShoulderWidthCm,
	UObject* DrivingShape, UObject* ShoulderShape)
{
	URoadStyle* Style = Cast<URoadStyle>(StyleObj);
	if (!Style || LanesPerSide < 1) return false;
	auto Pick = [](const TArray<FRoadLaneStyle>& A, const TArray<FRoadLaneStyle>& B, ELaneType T) -> FRoadLaneStyle
	{
		for (const FRoadLaneStyle& L : A) if (L.LaneType == T) return L;
		for (const FRoadLaneStyle& L : B) if (L.LaneType == T) return L;
		for (const FRoadLaneStyle& L : A) if (L.LaneType == ELaneType::Driving) return L;
		for (const FRoadLaneStyle& L : B) if (L.LaneType == ELaneType::Driving) return L;
		return FRoadLaneStyle();
	};
	FRoadLaneStyle Drive = Pick(Style->RightLanes, Style->LeftLanes, ELaneType::Driving);
	FRoadLaneStyle Shoulder = Pick(Style->RightLanes, Style->LeftLanes, ELaneType::Shoulder);
	Drive.LaneType = ELaneType::Driving; Drive.Width = DrivingWidthCm;
	if (ULaneShape* S = Cast<ULaneShape>(DrivingShape)) Drive.LaneShape = S;
	Shoulder.LaneType = ELaneType::Shoulder; Shoulder.Width = ShoulderWidthCm;
	if (ULaneShape* S = Cast<ULaneShape>(ShoulderShape)) Shoulder.LaneShape = S;
	if (!Shoulder.LaneShape) Shoulder.LaneShape = Drive.LaneShape;
	Style->Modify();
	for (TArray<FRoadLaneStyle>* Side : { &Style->LeftLanes, &Style->RightLanes })
	{
		Side->Reset();
		for (int32 i = 0; i < LanesPerSide; ++i) Side->Add(Drive);
		if (ShoulderWidthCm > 0.f) Side->Add(Shoulder);
	}
	Style->MarkPackageDirty();
	return true;
}

bool UHtsMapBuildLibrary::SetLaneShapeMaterial(UObject* ShapeObj, UMaterialInterface* Material, FVector2D UVScale)
{
	ULaneShape* Shape = Cast<ULaneShape>(ShapeObj);
	if (!Shape || !Material) return false;
	Shape->Modify();
	bool bAny = false;
	for (FLaneCrossSection& CS : Shape->CrossSections)
		if (CS.Alignment == ELaneAlignment::Up) { CS.Material = Material; CS.UVScale = UVScale; bAny = true; }
	Shape->MarkPackageDirty();
	return bAny;
}

bool UHtsMapBuildLibrary::SetRoadStyleMarkings(UObject* StyleObj, UObject* CentreMark, UObject* EdgeMark, bool bClearCentre, bool bClearEdge)
{
	URoadStyle* Style = Cast<URoadStyle>(StyleObj);
	if (!Style) return false;
	Style->Modify();
	if (ULaneMarkStyle* C = Cast<ULaneMarkStyle>(CentreMark)) Style->BaseCurveMark = C;
	else if (bClearCentre) Style->BaseCurveMark = nullptr;
	ULaneMarkStyle* E = Cast<ULaneMarkStyle>(EdgeMark);
	if (E || bClearEdge)
	{
		for (TArray<FRoadLaneStyle>* Side : { &Style->LeftLanes, &Style->RightLanes })
		{
			int32 Last = INDEX_NONE;
			for (int32 i = 0; i < Side->Num(); ++i) if ((*Side)[i].LaneType == ELaneType::Driving) Last = i;
			if (Last != INDEX_NONE) (*Side)[Last].LaneMarking = E;
		}
	}
	Style->MarkPackageDirty();
	return true;
}

int32 UHtsMapBuildLibrary::SpawnInstancedFromJson(const FString& JsonFile, const FString& MeshFolder, const FString& Folder, float CellSizeM,
	float CullStartM, float CullEndM)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *JsonFile)) return -1;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;

	TArray<AActor*> Old;
	for (TActorIterator<AActor> It(World); It; ++It) if (It->GetFolderPath().ToString().StartsWith(Folder)) Old.Add(*It);
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	int32 Total = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : Root->Values)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(MeshFolder / KV.Key + TEXT(".") + KV.Key));
		if (!Mesh) { UE_LOG(LogHtsMap, Warning, TEXT("SpawnInstancedFromJson: no mesh %s"), *KV.Key); continue; }
		TMap<FIntPoint, TArray<FTransform>> Cells;
		for (const TSharedPtr<FJsonValue>& V : KV.Value->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			const FVector P(A[0]->AsNumber() * 100.0, A[1]->AsNumber() * 100.0, A[2]->AsNumber() * 100.0);
			const FIntPoint C(FMath::FloorToInt(P.X / (CellSizeM * 100.0)), FMath::FloorToInt(P.Y / (CellSizeM * 100.0)));
			const FVector S = A.Num() >= 7 ? FVector(A[4]->AsNumber(), A[5]->AsNumber(), A[6]->AsNumber()) : FVector::OneVector;
			Cells.FindOrAdd(C).Add(FTransform(FRotator(0.0, A[3]->AsNumber(), 0.0), P, S));
		}
		for (TPair<FIntPoint, TArray<FTransform>>& Cell : Cells)
		{
			const FVector Centre((Cell.Key.X + 0.5) * CellSizeM * 100.0, (Cell.Key.Y + 0.5) * CellSizeM * 100.0, Cell.Value[0].GetLocation().Z);
			AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Centre));
			if (!Actor) continue;
			UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, *(KV.Key + TEXT("_Instances")));
			Actor->SetRootComponent(H);
			H->SetMobility(EComponentMobility::Static);
			H->RegisterComponent();
			Actor->AddInstanceComponent(H);
			Actor->SetActorLocation(Centre);
			H->SetStaticMesh(Mesh);
			H->SetCullDistances(FMath::RoundToInt(CullStartM * 100.f), FMath::RoundToInt(CullEndM * 100.f));
			H->AddInstances(Cell.Value, false, true);
			Actor->SetFolderPath(FName(*Folder));
			Actor->SetActorLabel(FString::Printf(TEXT("%s_%d_%d"), *KV.Key, Cell.Key.X, Cell.Key.Y));
			Total += Cell.Value.Num();
		}
	}
	UE_LOG(LogHtsMap, Log, TEXT("SpawnInstancedFromJson: %d instances"), Total);
	return Total;
}

int32 UHtsMapBuildLibrary::SpawnInstancedPerCell(const FString& JsonFile, const FString& MeshFolder, const FString& Folder, float CellSizeM, float CullStartM, float CullEndM)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *JsonFile)) return -1;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;

	TArray<AActor*> Old;
	for (TActorIterator<AActor> It(World); It; ++It) if (It->GetFolderPath().ToString().StartsWith(Folder)) Old.Add(*It);
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	const double CellCm = static_cast<double>(CellSizeM) * 100.0;
	TMap<FIntPoint, TMap<FString, TArray<FTransform>>> Cells;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : Root->Values)
	{
		for (const TSharedPtr<FJsonValue>& V : KV.Value->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			if (A.Num() < 4) continue;
			const FVector P(A[0]->AsNumber() * 100.0, A[1]->AsNumber() * 100.0, A[2]->AsNumber() * 100.0);
			const FIntPoint C(FMath::FloorToInt(P.X / CellCm), FMath::FloorToInt(P.Y / CellCm));
			const FVector S = A.Num() >= 7 ? FVector(A[4]->AsNumber(), A[5]->AsNumber(), A[6]->AsNumber()) : FVector::OneVector;
			Cells.FindOrAdd(C).FindOrAdd(KV.Key).Add(FTransform(FRotator(0.0, A[3]->AsNumber(), 0.0), P, S));
		}
	}

	TMap<FString, UStaticMesh*> Meshes;
	int32 Total = 0, NumActors = 0;
	for (TPair<FIntPoint, TMap<FString, TArray<FTransform>>>& Cell : Cells)
	{
		const FVector Centre((Cell.Key.X + 0.5) * CellCm, (Cell.Key.Y + 0.5) * CellCm, 0.0);
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Centre));
		if (!Actor) continue;
		USceneComponent* Anchor = NewObject<USceneComponent>(Actor, TEXT("Anchor"));
		Actor->SetRootComponent(Anchor);
		Anchor->SetMobility(EComponentMobility::Static);
		Anchor->RegisterComponent();
		Actor->AddInstanceComponent(Anchor);
		Actor->SetActorLocation(Centre);
		int32 InCell = 0;
		for (TPair<FString, TArray<FTransform>>& M : Cell.Value)
		{
			UStaticMesh** Found = Meshes.Find(M.Key);
			UStaticMesh* Mesh = Found ? *Found : LoadObject<UStaticMesh>(nullptr, *(MeshFolder / M.Key + TEXT(".") + M.Key));
			if (!Found) Meshes.Add(M.Key, Mesh);
			if (!Mesh) { UE_LOG(LogHtsMap, Warning, TEXT("SpawnInstancedPerCell: no mesh %s"), *M.Key); continue; }
			UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, *(M.Key + TEXT("_Instances")));
			H->SetupAttachment(Anchor);
			H->SetMobility(EComponentMobility::Static);
			H->RegisterComponent();
			Actor->AddInstanceComponent(H);
			H->SetStaticMesh(Mesh);
			H->SetCullDistances(FMath::RoundToInt(CullStartM * 100.f), FMath::RoundToInt(CullEndM * 100.f));
			H->AddInstances(M.Value, false, true);
			InCell += M.Value.Num();
		}
		Actor->SetFolderPath(FName(*Folder));
		Actor->SetActorLabel(FString::Printf(TEXT("Cell_%d_%d"), Cell.Key.X, Cell.Key.Y));
		Total += InCell;
		++NumActors;
	}
	UE_LOG(LogHtsMap, Log, TEXT("SpawnInstancedPerCell: %d instances in %d actors"), Total, NumActors);
	return Total;
}

int32 UHtsMapBuildLibrary::SpawnRiversFromJson(const FString& JsonFile, float DepthM, float VelocityMps, const FString& Folder)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *JsonFile)) return -1;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;
	const TArray<TSharedPtr<FJsonValue>>* Rivers = nullptr;
	if (!Root->TryGetArrayField(TEXT("rivers"), Rivers)) return -1;

	TArray<AActor*> Old;
	for (TActorIterator<AWaterBodyRiver> It(World); It; ++It) if (It->GetFolderPath().ToString().StartsWith(Folder)) Old.Add(*It);
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	// the water brush must not touch the landscape: the pipeline carves the river beds itself (carve.py)
	FBoolProperty* AffectsLandscape = FindFProperty<FBoolProperty>(UWaterBodyComponent::StaticClass(), TEXT("bAffectsLandscape"));
	const double T0 = FPlatformTime::Seconds();
	int32 Count = 0;
	for (int32 ri = 0; ri < Rivers->Num(); ++ri)
	{
		const TSharedPtr<FJsonObject> O = (*Rivers)[ri]->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& Pts = O->GetArrayField(TEXT("pts"));
		if (Pts.Num() < 2) continue;
		TArray<FVector> P; TArray<float> W;
		for (const TSharedPtr<FJsonValue>& J : Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = J->AsArray();
			P.Add(FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) * 100.0);
			W.Add((float)(A.Num() > 3 ? A[3]->AsNumber() : O->GetNumberField(TEXT("width"))) * 100.f);
		}
		const FVector Origin = P[0];
		for (FVector& Q : P) Q -= Origin;
		AWaterBodyRiver* River = World->SpawnActor<AWaterBodyRiver>(AWaterBodyRiver::StaticClass(), FTransform(Origin));
		if (!River) continue;
		UWaterBodyComponent* Body = River->GetWaterBodyComponent();
		if (AffectsLandscape) AffectsLandscape->SetPropertyValue_InContainer(Body, false);
		Body->GetWaterSpline()->ResetSpline(P);
		if (UWaterBodyRiverComponent* RC = Cast<UWaterBodyRiverComponent>(Body))
		{
			for (int32 i = 0; i < P.Num(); ++i)
			{
				RC->SetRiverWidthAtSplineInputKey((float)i, W[i]);
				RC->SetRiverDepthAtSplineInputKey((float)i, DepthM * 100.f);
				RC->SetWaterVelocityAtSplineInputKey((float)i, VelocityMps * 100.f);
			}
		}
		FOnWaterBodyChangedParams Params;
		Params.bShapeOrPositionChanged = true;
		Body->UpdateAll(Params);
		FString Name = O->GetStringField(TEXT("name")).Replace(TEXT(" "), TEXT(""));
		if (Name.IsEmpty() || Name == TEXT("?")) Name = TEXT("Stream");
		River->SetFolderPath(FName(*Folder));
		River->SetActorLabel(FString::Printf(TEXT("RV_%s_%03d"), *Name, ri));
		++Count;
		if (Count % 25 == 0) UE_LOG(LogHtsMap, Log, TEXT("SpawnRiversFromJson: %d / %d rivers, %.0f s"), Count, Rivers->Num(), FPlatformTime::Seconds() - T0);
	}
	UE_LOG(LogHtsMap, Log, TEXT("SpawnRiversFromJson: %d rivers in %.1f s"), Count, FPlatformTime::Seconds() - T0);
	return Count;
}

int32 UHtsMapBuildLibrary::ApplyRoadMarkings(UObject* CentreMark, UObject* EdgeMark, float MinLaneWidthForCentreCm)
{
	// IRC:35 / SP:48 in short: a centre line only where the carriageway is two lanes (each >= MinLaneWidthForCentreCm;
	// 275 cm = the 5.5 m intermediate lane), edge lines on those roads, nothing on single-lane roads. Applied to the
	// roads RoadBuilder has already built (their boundaries hold the marks), each road's mesh rebuilt in place.
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return -1;
	ARoadScene* Scene = Cast<ARoadScene>(UGameplayStatics::GetActorOfClass(World, ARoadScene::StaticClass()));
	if (!Scene) return -1;
	ULaneMarkStyle* Centre = Cast<ULaneMarkStyle>(CentreMark);
	ULaneMarkStyle* Edge = Cast<ULaneMarkStyle>(EdgeMark);
	const double T0 = FPlatformTime::Seconds();
	int32 Count = 0, TwoLane = 0;
	for (ARoadActor* Road : Scene->Roads)
	{
		if (!Road || !Road->BaseCurve) continue;
		if (Road->GetAttachParentActor() && Road->GetAttachParentActor()->IsA<AJunctionActor>()) continue;   // junction links: no marks
		double MinWidth = TNumericLimits<double>::Max();
		URoadLane* Outer[2] = { nullptr, nullptr };
		for (int32 Side = 0; Side < 2; ++Side)
		{
			TArray<URoadLane*> Driving = Road->GetLanes(Side, { ELaneType::Driving });
			if (Driving.Num() == 0) continue;
			Outer[Side] = Driving.Last();
			for (URoadLane* L : Driving) MinWidth = FMath::Min(MinWidth, L->GetWidth(L->Length() * 0.5));
		}
		const bool bTwoLane = Outer[0] && Outer[1] && MinWidth >= MinLaneWidthForCentreCm;
		Road->Modify();
		for (FBoundarySegment& S : Road->BaseCurve->Segments) S.LaneMarking = bTwoLane ? Centre : nullptr;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (!Outer[Side]) continue;
			if (URoadBoundary* B = Side == 0 ? Outer[Side]->RightBoundary : Outer[Side]->LeftBoundary)
				for (FBoundarySegment& S : B->Segments) S.LaneMarking = bTwoLane ? Edge : nullptr;
		}
		Road->BuildMesh(Scene->GetJunctionSlots(Road));
		++Count;
		if (bTwoLane) ++TwoLane;
		if (Count % 100 == 0) UE_LOG(LogHtsMap, Log, TEXT("ApplyRoadMarkings: %d roads, %.0f s"), Count, FPlatformTime::Seconds() - T0);
	}
	UE_LOG(LogHtsMap, Log, TEXT("ApplyRoadMarkings: %d roads (%d with centre + edge lines) in %.1f s"), Count, TwoLane, FPlatformTime::Seconds() - T0);
	return Count;
}

int32 UHtsMapBuildLibrary::SpawnLakesFromJson(const FString& JsonFile, const FString& Folder)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *JsonFile)) return -1;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return -1;
	const TArray<TSharedPtr<FJsonValue>>* Lakes = nullptr;
	if (!Root->TryGetArrayField(TEXT("lakes"), Lakes)) return -1;

	TArray<AActor*> Old;
	for (TActorIterator<AWaterBodyLake> It(World); It; ++It) if (It->GetFolderPath().ToString().StartsWith(Folder)) Old.Add(*It);
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	FBoolProperty* AffectsLandscape = FindFProperty<FBoolProperty>(UWaterBodyComponent::StaticClass(), TEXT("bAffectsLandscape"));
	const double T0 = FPlatformTime::Seconds();
	int32 Count = 0;
	for (int32 li = 0; li < Lakes->Num(); ++li)
	{
		const TSharedPtr<FJsonObject> O = (*Lakes)[li]->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& Pts = O->GetArrayField(TEXT("pts"));
		if (Pts.Num() < 3) continue;
		const double Level = O->GetNumberField(TEXT("z")) * 100.0;
		const float DepthCm = (float)O->GetNumberField(TEXT("depth")) * 100.f;
		TArray<FVector> P;
		for (const TSharedPtr<FJsonValue>& J : Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = J->AsArray();
			P.Add(FVector(A[0]->AsNumber() * 100.0, A[1]->AsNumber() * 100.0, Level));
		}
		FVector Origin(0, 0, Level);
		for (const FVector& Q : P) Origin += FVector(Q.X, Q.Y, 0) / P.Num();
		for (FVector& Q : P) Q -= Origin;
		AWaterBodyLake* Lake = World->SpawnActor<AWaterBodyLake>(AWaterBodyLake::StaticClass(), FTransform(Origin));
		if (!Lake) continue;
		UWaterBodyComponent* Body = Lake->GetWaterBodyComponent();
		if (AffectsLandscape) AffectsLandscape->SetPropertyValue_InContainer(Body, false);
		UWaterSplineComponent* Spline = Body->GetWaterSpline();
		Spline->ResetSpline(P);
		Spline->SetClosedLoop(true, true);
		if (UWaterSplineMetadata* Md = Cast<UWaterSplineMetadata>(Spline->GetSplinePointsMetadata()))
			for (FInterpCurvePoint<float>& K : Md->Depth.Points) K.OutVal = DepthCm;
		FOnWaterBodyChangedParams Params;
		Params.bShapeOrPositionChanged = true;
		Body->UpdateAll(Params);
		FString Name = O->GetStringField(TEXT("name")).Replace(TEXT(" "), TEXT(""));
		if (Name.IsEmpty()) Name = TEXT("Lake");
		Lake->SetFolderPath(FName(*Folder));
		Lake->SetActorLabel(FString::Printf(TEXT("LK_%s_%03d"), *Name, li));
		++Count;
	}
	UE_LOG(LogHtsMap, Log, TEXT("SpawnLakesFromJson: %d lakes in %.1f s"), Count, FPlatformTime::Seconds() - T0);
	return Count;
}
