#include "HtsCarver.h"
#include "HtsInfraMaterials.h"

#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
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
