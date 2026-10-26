// The menu screens of the front end in Slate (Docs/UI_SYSTEM.md): the main menu, the depot (hub), the new-driver form, the credits and the pause menu.
// Each one is a left panel in the truck-art style that melts into the 3D world on the right (the live level behind the menu is part of the picture), with a band at the top and the bottom and the key hints below.
// They draw and send events (UHtsUiSubsystem::Post); what happens next is decided by the screen flow in the UI core.
#pragma once

#include "CoreMinimal.h"
#include "UI/SHtsUiRoot.h"

class SEditableText;

class SHtsMainMenu : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsMainMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool WantsBack() const override { return false; }
};

class SHtsHub : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsHub) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

class SHtsProfileCreate : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsProfileCreate) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Esc inside the name field must still go back (the text field would keep the key). */
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TSharedPtr<SEditableText> NameBox;
};

class SHtsCredits : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsCredits) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

class SHtsPauseMenu : public SHtsScreenBase
{
public:
	SLATE_BEGIN_ARGS(SHtsPauseMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHtsUiSubsystem>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The pause key (Esc, P, the Menu button) also resumes. */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
};
