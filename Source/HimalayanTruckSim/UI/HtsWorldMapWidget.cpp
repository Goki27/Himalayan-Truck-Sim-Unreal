#include "UI/HtsWorldMapWidget.h"

#include "GameFramework/PlayerController.h"
#include "UI/SHtsWorldMapView.h"

void UHtsWorldMapWidget::Setup(UHtsWorldMapSubsystem* InSubsystem, EHtsWorldMapMode InMode)
{
	Subsystem = InSubsystem;
	Mode = InMode;
}

TSharedRef<SWidget> UHtsWorldMapWidget::RebuildWidget()
{
	View = SNew(SHtsWorldMapView)
		.Subsystem(Subsystem.Get())
		.Controller(GetOwningPlayer())
		.Mode(Mode)
		.OnCloseRequested(FSimpleDelegate::CreateWeakLambda(this, [this]()
		{
			if (Subsystem) Subsystem->CloseWorldMap();
		}));
	return View.ToSharedRef();
}

void UHtsWorldMapWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	View.Reset();
}
