#include "HtsCarver.h"
#include "HtsInfraMaterials.h"

#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

// Automation tests of the editor side of the infrastructure stage (toll plazas, railway stations): the materials of the two kits and the pads that the terrain carve reads. The plain-C++ core has its own
// tests (Tests/InfraCore/run_infra_tests.bat); the level import is tested with the level tools (Hts.LevelTools.ImportInfra). Everything stays in memory: nothing is saved into the project.

namespace HtsInfraTests
{
	const FString TextureFolder = TEXT("/Game/HtsInfraTest/Textures");

	/** A 4 x 4 texture in a package of its own (not saved). */
	UTexture2D* MakeTexture(const FString& Name)
	{
		UPackage* Pkg = CreatePackage(*(TextureFolder / Name));
		UTexture2D* T = NewObject<UTexture2D>(Pkg, FName(*Name), RF_Public | RF_Standalone);
		TArray<FColor> Pixels;
		Pixels.Init(FColor(128, 128, 128, 255), 16);
		T->Source.Init(4, 4, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
		T->SRGB = true;
		T->UpdateResource();
		return T;
	}

	void MakeAllTextures(int32 LeaveOut = -1)
	{
		int32 I = 0;
		for (const FString& S : HtsInfraMaterials::Sets())
			for (const TCHAR* Suffix : { TEXT("A"), TEXT("N"), TEXT("ORM") })
			{
				const FString Name = FString::Printf(TEXT("T_HTS_Infra_%s_%s"), *S, Suffix);
				if (I++ != LeaveOut) MakeTexture(Name);
				else if (UTexture2D* Old = FindObject<UTexture2D>(CreatePackage(*(TextureFolder / Name)), *Name)) Old->Rename(*MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass()).ToString(), GetTransientPackage());
			}
	}

	UMaterial* Mat(const FString& Dest, const FString& Name) { return FindObject<UMaterial>(CreatePackage(*(Dest / Name)), *Name); }
}

using namespace HtsInfraTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsInfraMaterialsTest, "Hts.Infra.Materials", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsInfraMaterialsTest::RunTest(const FString& Parameters)
{
	const FString Dest = TEXT("/Game/HtsInfraTest/Mat1");
	HtsInfraMaterials::FResult R;
	FString Err;

	// refusals: nothing is made
	TestFalse(TEXT("a destination that is not a content folder"), HtsInfraMaterials::Make(TEXT("C:/x"), TextureFolder, false, R, Err, false));
	TestFalse(TEXT("a destination with .."), HtsInfraMaterials::Make(TEXT("/Game/../x"), TextureFolder, false, R, Err, false));
	TestFalse(TEXT("a destination with a backslash"), HtsInfraMaterials::Make(TEXT("/Game\\x"), TextureFolder, false, R, Err, false));
	TestFalse(TEXT("a texture folder that is not a content folder"), HtsInfraMaterials::Make(Dest, TEXT("D:/textures"), false, R, Err, false));
	TestFalse(TEXT("the textures are not imported yet"), HtsInfraMaterials::Make(Dest, TEXT("/Game/HtsInfraTest/NoSuchFolder"), false, R, Err, false));
	TestTrue(TEXT("the error names the missing texture"), Err.Contains(TEXT("T_HTS_Infra_Concrete_A")));
	TestNull(TEXT("no material was made by a refused call"), Mat(Dest, TEXT("M_HTS_Infra_Concrete")));

	// one texture missing (the last one of the last set): ALL input is checked first, so not one material exists afterwards
	MakeAllTextures(17);
	TestFalse(TEXT("one of the 18 textures is missing"), HtsInfraMaterials::Make(Dest, TextureFolder, false, R, Err, false));
	TestTrue(TEXT("the error names it"), Err.Contains(TEXT("T_HTS_Infra_Rubber_ORM")));
	for (const FString& N : HtsInfraMaterials::Names()) TestNull(*FString::Printf(TEXT("%s was not made"), *N), Mat(Dest, N));

	MakeAllTextures();
	TestTrue(TEXT("a valid run"), HtsInfraMaterials::Make(Dest, TextureFolder, false, R, Err, false));
	TestEqual(TEXT("14 materials made"), R.Created, HtsInfraMaterials::Names().Num());
	TestEqual(TEXT("none kept"), R.Kept, 0);
	TestTrue(TEXT("the normal and ORM textures of the six sets were switched (12)"), R.Textures == 12);
	for (const FString& N : HtsInfraMaterials::Names()) TestNotNull(*FString::Printf(TEXT("%s exists"), *N), Mat(Dest, N));

	// the textured sets: base colour = albedo x vertex colour, ORM drives occlusion / roughness / metallic, the normal map is wired, the textures are set up
	UMaterial* Concrete = Mat(Dest, TEXT("M_HTS_Infra_Concrete"));
	if (TestNotNull(TEXT("concrete"), Concrete))
	{
		UMaterialEditorOnlyData* E = Concrete->GetEditorOnlyData();
		TestTrue(TEXT("base colour is connected"), E->BaseColor.Expression != nullptr);
		TestTrue(TEXT("normal is connected"), E->Normal.Expression != nullptr);
		TestTrue(TEXT("roughness comes from the green channel of the ORM texture"), E->Roughness.Expression && E->Roughness.OutputIndex == 2);
		TestTrue(TEXT("metallic comes from the blue channel"), E->Metallic.Expression && E->Metallic.OutputIndex == 3);
		TestTrue(TEXT("occlusion comes from the red channel"), E->AmbientOcclusion.Expression && E->AmbientOcclusion.OutputIndex == 1);
		const UMaterialExpressionTextureSample* Orm = Cast<UMaterialExpressionTextureSample>(E->Roughness.Expression);
		TestTrue(TEXT("the ORM sample is a mask sample of the ORM texture"), Orm && Orm->SamplerType == SAMPLERTYPE_Masks && Orm->Texture && Orm->Texture->GetName() == TEXT("T_HTS_Infra_Concrete_ORM"));
		const UMaterialExpressionTextureSample* Nrm = Cast<UMaterialExpressionTextureSample>(E->Normal.Expression);
		TestTrue(TEXT("the normal sample is a normal sample of the N texture"), Nrm && Nrm->SamplerType == SAMPLERTYPE_Normal && Nrm->Texture && Nrm->Texture->GetName() == TEXT("T_HTS_Infra_Concrete_N"));
		if (Nrm && Nrm->Texture) TestTrue(TEXT("the normal texture is a normal map without sRGB"), Nrm->Texture->CompressionSettings == TC_Normalmap && !Nrm->Texture->SRGB);
		if (Orm && Orm->Texture) TestTrue(TEXT("the ORM texture is a mask without sRGB"), Orm->Texture->CompressionSettings == TC_Masks && !Orm->Texture->SRGB);
	}
	UMaterial* Glass = Mat(Dest, TEXT("M_HTS_Infra_Glass_Clear"));
	TestTrue(TEXT("the glass is translucent and has an opacity"), Glass && Glass->BlendMode == BLEND_Translucent && Glass->GetEditorOnlyData()->Opacity.Expression);
	for (const TCHAR* L : { TEXT("M_HTS_Infra_Lamp_Red"), TEXT("M_HTS_Infra_Lamp_Green"), TEXT("M_HTS_Infra_Lamp_Amber"), TEXT("M_HTS_Infra_Lamp_White") })
	{
		UMaterial* Lamp = Mat(Dest, L);
		TestTrue(*FString::Printf(TEXT("%s is emissive"), L), Lamp && Lamp->GetEditorOnlyData()->EmissiveColor.Expression);
	}
	UMaterial* Display = Mat(Dest, TEXT("M_HTS_Infra_Display"));
	TestTrue(TEXT("the blank display is emissive through a texture parameter"), Display && Display->GetEditorOnlyData()->EmissiveColor.Expression);

	// usage flags: a material without them is the engine's grey checker material in a Play session and in a build (found 2026-10-27 in the first Play at a plaza:
	// the editor viewport sets the flags in memory when it first draws a mesh, the saved asset keeps none). Nanite draws opaque / masked only, every one is drawn as instances
	for (const FString& N : HtsInfraMaterials::Names())
	{
		const UMaterial* M = Mat(Dest, N);
		if (!M) continue;
		TestTrue(*FString::Printf(TEXT("%s is usable with instanced static meshes"), *N), M->bUsedWithInstancedStaticMeshes);
		TestEqual(*FString::Printf(TEXT("%s is usable with Nanite exactly when it is not translucent"), *N), M->bUsedWithNanite, M->BlendMode != BLEND_Translucent);
	}

	// a second run keeps everything (an artist's edit would stay); Replace remakes them
	HtsInfraMaterials::FResult Again;
	TestTrue(TEXT("the same run twice"), HtsInfraMaterials::Make(Dest, TextureFolder, false, Again, Err, false));
	TestEqual(TEXT("everything is kept"), Again.Kept, HtsInfraMaterials::Names().Num());
	TestEqual(TEXT("nothing is made again"), Again.Created, 0);
	HtsInfraMaterials::FResult Replaced;
	TestTrue(TEXT("Replace"), HtsInfraMaterials::Make(Dest, TextureFolder, true, Replaced, Err, false));
	TestEqual(TEXT("Replace makes them all again"), Replaced.Created, HtsInfraMaterials::Names().Num());
	UMaterial* Concrete2 = Mat(Dest, TEXT("M_HTS_Infra_Concrete"));
	TestTrue(TEXT("after Replace the wiring is still complete"), Concrete2 && Concrete2->GetEditorOnlyData()->BaseColor.Expression && Concrete2->GetEditorOnlyData()->Roughness.Expression);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsInfraCarveInputTest, "Hts.Infra.CarveInput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsInfraCarveInputTest::RunTest(const FString& Parameters)
{
	// the flat discs of the plazas and stations (infra_pads.json, the landmark schema) are read by the carve like the temples and the fuel pads
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsInfraTest/carve");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	FHtsCarveInputs In;
	FString Err;
	TestTrue(TEXT("an empty folder is fine (none of that kind)"), In.LoadDirectory(Dir, Err));
	TestEqual(TEXT("no landmarks"), In.Landmarks.Num(), 0);
	FFileHelper::SaveStringToFile(TEXT(R"([{"name": "Toll T1", "x": 100.5, "y": -200.25, "z": 310.0, "r": 7.5}, {"name": "Station S2", "x": 10, "y": 20, "z": 30, "r": 12}])"), *(Dir / TEXT("infra_pads.json")));
	FHtsCarveInputs In2;
	TestTrue(TEXT("a valid pads file"), In2.LoadDirectory(Dir, Err));
	if (TestEqual(TEXT("two discs"), In2.Landmarks.Num(), 2))
	{
		TestEqual(TEXT("x"), In2.Landmarks[0].X, 100.5); TestEqual(TEXT("y"), In2.Landmarks[0].Y, -200.25); TestEqual(TEXT("z"), In2.Landmarks[0].Z, 310.0); TestEqual(TEXT("r"), In2.Landmarks[0].R, 7.5);
		TestEqual(TEXT("name"), In2.Landmarks[0].Name, FString(TEXT("Toll T1")));
	}
	// they are ADDED to the temples and the fuel pads, not instead of them
	FFileHelper::SaveStringToFile(TEXT(R"([{"name": "Temple", "x": 1, "y": 2, "z": 3, "r": 4}])"), *(Dir / TEXT("landmark_placements.json")));
	FHtsCarveInputs In3;
	TestTrue(TEXT("temples and pads together"), In3.LoadDirectory(Dir, Err));
	TestEqual(TEXT("three discs"), In3.Landmarks.Num(), 3);
	// a broken file is an error with a reason, not a silent empty list
	FFileHelper::SaveStringToFile(TEXT("{\"not\": \"an array\"}"), *(Dir / TEXT("infra_pads.json")));
	FHtsCarveInputs In4;
	TestFalse(TEXT("a pads file that is not a list"), In4.LoadDirectory(Dir, Err));
	TestTrue(TEXT("the error names the file"), Err.Contains(TEXT("infra_pads.json")));
	FFileHelper::SaveStringToFile(TEXT("[{\"x\": 1,"), *(Dir / TEXT("infra_pads.json")));
	FHtsCarveInputs In5;
	TestFalse(TEXT("a pads file cut in the middle"), In5.LoadDirectory(Dir, Err));
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

// The imported kits against their manifests (size, mirror of y by the FBX import, collision boxes, material slots resolved, Nanite on). Skips (with a message, no failure) when the kits are not imported in this project.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsInfraRealAssetsTest, "Hts.Infra.RealAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsInfraRealAssetsTest::RunTest(const FString& Parameters)
{
	struct FKit { const TCHAR* Folder; const TCHAR* Content; const TCHAR* Manifest; };
	const FKit Kits[] = { { TEXT("TollKit"), TEXT("/Game/HimalayanTruckSim/Roads/Toll"), TEXT("toll_kit_manifest.json") }, { TEXT("StationKit"), TEXT("/Game/HimalayanTruckSim/Landmarks/Station"), TEXT("station_kit_manifest.json") } };
	int32 Checked = 0;
	for (const FKit& K : Kits)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Furniture") / K.Folder / K.Manifest))) { AddInfo(FString::Printf(TEXT("%s: no manifest in this project, skipped"), K.Folder)); continue; }
		TSharedPtr<FJsonObject> Doc;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) || !Doc.IsValid() || !Doc->HasTypedField<EJson::Object>(TEXT("pieces"))) { AddError(FString::Printf(TEXT("%s: the manifest does not parse"), K.Folder)); continue; }
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : Doc->GetObjectField(TEXT("pieces"))->Values)
		{
			const TSharedPtr<FJsonObject> Piece = P.Value->AsObject();
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), K.Content, *P.Key, *P.Key));
			if (!Mesh) { AddInfo(FString::Printf(TEXT("%s not imported, skipped"), *P.Key)); continue; }
			++Checked;
			// the manifest box is in Blender axes; the FBX import turns Blender +y into -y of the engine
			TArray<TSharedPtr<FJsonValue>> B = Piece->GetArrayField(TEXT("bbox"));
			// GetBoundingBox() is the model itself (the render bounds of the engine are padded by about 6 cm)
			const FBox Box = Mesh->GetBoundingBox();
			const double Want[6] = { B[0]->AsNumber(), B[1]->AsNumber(), -B[3]->AsNumber(), -B[2]->AsNumber(), B[4]->AsNumber(), B[5]->AsNumber() };
			const double Got[6] = { Box.Min.X / 100.0, Box.Max.X / 100.0, Box.Min.Y / 100.0, Box.Max.Y / 100.0, Box.Min.Z / 100.0, Box.Max.Z / 100.0 };
			for (int32 I = 0; I < 6; ++I) TestTrue(*FString::Printf(TEXT("%s: bounds %d (%.3f against %.3f m)"), *P.Key, I, Got[I], Want[I]), FMath::Abs(Got[I] - Want[I]) < 0.03);
			const int32 Boxes = static_cast<int32>(Piece->GetNumberField(TEXT("collision_boxes")));
			const UBodySetup* Body = Mesh->GetBodySetup();
			TestEqual(*FString::Printf(TEXT("%s: collision shapes (the UCX_ boxes become convex hulls)"), *P.Key), Body ? Body->AggGeom.ConvexElems.Num() + Body->AggGeom.BoxElems.Num() : 0, Boxes);
			if (Body && Body->AggGeom.GetElementCount() != Boxes) AddInfo(FString::Printf(TEXT("%s: %d box, %d convex, %d sphere, %d capsule shapes, trace flag %d, wanted %d"), *P.Key, Body->AggGeom.BoxElems.Num(), Body->AggGeom.ConvexElems.Num(), Body->AggGeom.SphereElems.Num(), Body->AggGeom.SphylElems.Num(), static_cast<int32>(Body->CollisionTraceFlag), Boxes));
			TArray<TSharedPtr<FJsonValue>> Slots = Piece->GetArrayField(TEXT("slots"));
			TestEqual(*FString::Printf(TEXT("%s: material slots"), *P.Key), Mesh->GetStaticMaterials().Num(), Slots.Num());
			// rule 12: static kit pieces are Nanite meshes; the glass companions are not (Nanite draws no translucency)
			const bool bGlassPiece = Piece->GetStringField(TEXT("group")) == TEXT("glass");
			TestEqual(*FString::Printf(TEXT("%s: Nanite %s"), *P.Key, bGlassPiece ? TEXT("off (glass)") : TEXT("on")), Mesh->NaniteSettings.bEnabled, !bGlassPiece);
			// the dirt and wear of the kit are in the vertex colour (the materials multiply the albedo by it): a mesh without colour data is drawn clean white
			bool bColoured = false;
			FMeshDescription Md;
			if (Mesh->CloneMeshDescription(0, Md))
			{
				const TVertexInstanceAttributesConstRef<FVector4f> Colours = FStaticMeshConstAttributes(Md).GetVertexInstanceColors();
				int32 Instances = 0;
				for (const FVertexInstanceID V : Md.VertexInstances().GetElementIDs()) { ++Instances; if (Colours[V] != FVector4f(1.f, 1.f, 1.f, 1.f)) { bColoured = true; break; } }
				if (!bColoured) AddInfo(FString::Printf(TEXT("%s: %d vertex instances in the source mesh, every colour white"), *P.Key, Instances));
			}
			else AddInfo(FString::Printf(TEXT("%s: no source mesh description to read the colour from"), *P.Key));
			TestTrue(*FString::Printf(TEXT("%s: the vertex colour (dirt, wear) came through the import"), *P.Key), bColoured);
			for (int32 I = 0; I < Slots.Num() && I < Mesh->GetStaticMaterials().Num(); ++I)
			{
				const UMaterialInterface* Mat = Mesh->GetStaticMaterials()[I].MaterialInterface;
				TestTrue(*FString::Printf(TEXT("%s: slot %s has its material"), *P.Key, *Slots[I]->AsString()), Mat && Mat->GetName() == Slots[I]->AsString());
				// the saved flags (not CheckMaterialUsage, which would set them in memory): without them a Play session and a build draw the grey checker material
				const UMaterial* Base = Mat ? Mat->GetMaterial() : nullptr;
				if (Base) TestTrue(*FString::Printf(TEXT("%s: slot %s is saved as usable with instanced meshes%s"), *P.Key, *Slots[I]->AsString(), Mesh->NaniteSettings.bEnabled ? TEXT(" and Nanite") : TEXT("")), Base->bUsedWithInstancedStaticMeshes && (!Mesh->NaniteSettings.bEnabled || Base->bUsedWithNanite));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d imported kit meshes checked"), Checked));
	return true;
}
