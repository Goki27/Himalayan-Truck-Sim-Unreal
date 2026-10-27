// Hts.Ui.Atlas: the world map screen drawn offscreen in the real renderer, in the views the player sees, and saved as pictures (claude_temp/out/ui_shots/atlas_*.png). The checks: the baked relief and roads are found and loaded,
// the pictures are not flat, and the open region shows more than the flat land (the picture of the home view has many more colours than one of the same view without the relief would).
// Run in the editor with a renderer: AutomationTestToolset > RunTests "Hts.Ui.Atlas".
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/HtsWorldMapAtlas.h"
#include "UI/SHtsWorldMapView.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "World/HtsWorldMapSubsystem.h"

namespace
{
	UGameInstance* AtlasTestGameInstance()
	{
		static TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
		return Instance.Get();
	}

	/** Draws a widget twice (the first frame lets wrapped text find its width), saves a PNG and returns the number of different colours seen. */
	int32 AtlasShoot(const TSharedRef<SWidget>& Widget, FIntPoint Size, const FString& File)
	{
		FWidgetRenderer Renderer(true, true);
		Renderer.DrawWidget(Widget, FVector2D(Size.X, Size.Y));
		UTextureRenderTarget2D* Target = Renderer.DrawWidget(Widget, FVector2D(Size.X, Size.Y));
		if (!Target) return -1;
		FlushRenderingCommands();
		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Size.X * Size.Y) return -1;
		TSet<uint32> Seen;
		for (int32 I = 0; I < Pixels.Num() && Seen.Num() < 60000; I += 5) Seen.Add(Pixels[I].DWColor() & 0x00F8F8F8u);   // five bits a channel: shades, not noise
		for (FColor& P : Pixels) P.A = 255;
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		FFileHelper::SaveArrayToFile(Png, *File);
		return Seen.Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiAtlasTest, "Hts.Ui.Atlas", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiAtlasTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddWarning(TEXT("no renderer in this run: the atlas was not drawn"));
		return true;
	}
	UHtsUiSubsystem* Ui = NewObject<UHtsUiSubsystem>(AtlasTestGameInstance());
	Ui->AddToRoot();
	Ui->InitializeForTesting();
	UHtsWorldMapSubsystem* Map = NewObject<UHtsWorldMapSubsystem>(AtlasTestGameInstance());
	Map->AddToRoot();
	Map->InitializeForTesting();
	if (!Map->IsReady()) { AddError(Map->GetLoadProblem()); Map->RemoveFromRoot(); Ui->RemoveFromRoot(); return false; }
	FHtsAtlas::Get().Ensure(Map->GetWorldMap());
	const FHtsAtlasRegion* Uttarakhand = FHtsAtlas::Get().Find(TEXT("uttarakhand"));
	if (!TestNotNull(TEXT("the atlas of Uttarakhand is loaded"), Uttarakhand)) { Map->RemoveFromRoot(); Ui->RemoveFromRoot(); return false; }
	TestTrue(TEXT("its relief is a texture"), Uttarakhand->HasRelief());
	TestTrue(TEXT("it has many roads"), Uttarakhand->Roads.Num() > 1000);
	TestEqual(TEXT("the relief picture is 1016 cells wide"), Uttarakhand->Relief.W, 1016);
	for (const FHtsAtlasRoad& Road : Uttarakhand->Roads)
	{
		if (!ensure(Road.Plane.Num() >= 2 && Road.Cls >= 0 && Road.Cls <= 2)) { AddError(TEXT("a road of the atlas is not usable")); break; }
	}

	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../claude_temp/out/ui_shots/atlas")));
	const TWeakObjectPtr<UHtsWorldMapSubsystem> Weak(Map);
	const FIntPoint Size(1920, 1080);
	TSharedRef<SHtsWorldMapView> View = SNew(SHtsWorldMapView).Subsystem(Weak).Controller(nullptr).Mode(EHtsWorldMapMode::ChooseStart);
	const TSharedRef<SWidget> Framed = SNew(SOverlay) + SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(FLinearColor::Black)).Padding(0.f) ] + SOverlay::Slot()[ View ];   // an opaque page behind the map, as in the game
	HtsWorld::MapModel& Model = Map->GetModel();
	AtlasShoot(Framed, Size, FPaths::Combine(Root, TEXT("opening.png")));   // the first frame: the model learns the size of the screen and the opening zoom starts

	const auto Shot = [&](const TCHAR* Name, const HtsWorld::MapView& V, int32 MinColours)
	{
		Model.SetView(V);
		const int32 Colours = AtlasShoot(Framed, Size, FPaths::Combine(Root, FString(Name) + TEXT(".png")));
		TestTrue(FString::Printf(TEXT("%s is drawn (%d colours)"), Name, Colours), Colours >= MinColours);
	};
	const int32 Region = Map->GetWorldMap().FindRegion("uttarakhand");
	Shot(TEXT("world"), Model.ViewOfWorld(), 150);
	Shot(TEXT("home"), Model.ViewHome(), 350);                       // real hills: many shades
	if (Region >= 0) Shot(TEXT("region"), Model.ViewOfRegion(Region), 500);
	// a pin picked with the keyboard, the map close on its region
	const FKeyEvent Tab(EKeys::Tab, FModifierKeysState(), 0, false, 0, 0);
	View->OnKeyDown(FGeometry(), Tab);
	Shot(TEXT("picked"), Model.ViewHome(), 350);
	if (Region >= 0)
	{
		HtsWorld::MapView Close = Model.ViewOfRegion(Region);
		Close.PixelsPerMetre *= 2.6;
		Shot(TEXT("close"), Close, 500);                             // roads show at this zoom
	}
	Map->RemoveFromRoot();
	Ui->RemoveFromRoot();
	return true;
}

#endif
