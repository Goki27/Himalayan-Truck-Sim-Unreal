// The screen flow of the game as a state machine with no Unreal types (Docs/UI_SYSTEM.md, section "flow"):
//   boot -> main menu -> profile (new / load) -> world map and start town -> depot (hub) -> job board -> truck and trailer -> drive -> pause / delivery -> back to the depot.
// The flow decides which screen is current, which questions are asked first (quit, discard, delete, abandon, restart) and what the game has to DO (save, load a level, pause, switch the input mode): it returns a list of effects and the engine side
// executes them. Because nothing here touches the engine, every path (also cancelling half way, a missing save, no job) is proven in Tests/UiCore.
#pragma once

#include <string>
#include <vector>

namespace HtsUi
{
	enum class Screen : int
	{
		Boot, MainMenu, Settings, Credits, ProfileSelect, ProfileCreate, WorldMap, Hub, JobBoard, Prep, Garage, Loading, Drive, Pause, Delivery, Fuel,
		Count
	};

	enum class Modal : int
	{
		None, ConfirmQuit, ConfirmDiscard, ConfirmDelete, ConfirmAbandon, ConfirmRestart, ConfirmMenu, ConfirmDisplay,
		Count
	};

	enum class FlowEvent : int
	{
		BootDone,
		Continue, NewCareer, LoadCareer, OpenSettings, OpenCredits, Quit,
		Back, ConfirmYes, ConfirmNo,
		ProfilePicked, ProfileDelete, ProfileConfirmed,
		StartChosen,
		OpenJobBoard, OpenGarage, OpenMap, JobAccepted, TruckChosen, StartDrive, FreeDrive,
		LoadingDone,
		PauseKey, Resume, RestartJob, AbandonJob, ToMenu,
		Arrived, JobFailed, DeliveryContinue,
		OpenFuel,
		DisplayChanged,
		Count
	};

	enum class Effect : int
	{
		SaveCareer, SaveSettings, LoadCareer, CreateCareer, DeleteSlot, DiscardDraft,
		AcceptJob, UnacceptJob, StartJob, DeliverJob, AbandonJob, RestartJob, ReturnToDepot,
		PauseGame, ResumeGame, InputMenu, InputGame,
		ShowLoading, LoadMenuLevel, QuitApp, RevertDisplay, KeepDisplay,
		ReadyTruck,   // a drive begins from the menu: the truck is made ready (engine running, handbrake off) when the player has that setting on
		Count
	};

	/** What the game knows when an event arrives; the flow decides with it and never keeps a copy. */
	struct FlowContext
	{
		bool bHasSave = false;        // at least one saved career exists
		bool bNameValid = false;      // the new driver has a usable name
		bool bDraftDirty = false;     // the new career form has something typed in
		bool bCareerCreated = false;  // the career of this session exists (it was created at the first start choice or loaded)
		bool bStartChosen = false;    // a start town is chosen
		bool bJobOffered = false;     // a job is on the board and the player picked one
		bool bJobAccepted = false;    // a job is accepted (the truck is being prepared or is on the road with it)
		bool bTruckReady = false;     // the truck and trailer fit the cargo and the tank has fuel
	};

	struct FlowResult
	{
		bool bHandled = false;               // the event did something
		std::vector<Effect> Effects;         // what the game has to do, in order
		std::string Refusal;                 // a string key that tells the player why it did not (e.g. "menu.no_save"); empty when the event simply does not apply here
	};

	class Flow
	{
	public:
		Flow() = default;

		Screen Current() const { return Cur; }
		Modal CurrentModal() const { return Mod; }
		/** Where the loading screen leads (only meaningful while Current() == Loading). */
		Screen LoadingTarget() const { return Target; }
		/** The game world is paused (the pause menu and the screens opened from it). */
		bool IsPaused() const { return bPaused; }
		/** The last delivery screen reports a failed or abandoned job. */
		bool LastDeliveryFailed() const { return bFailed; }
		/** The screens one Back goes through (oldest first). */
		const std::vector<Screen>& History() const { return Stack; }

		FlowResult Dispatch(FlowEvent E, const FlowContext& C);

	private:
		FlowResult Done(std::vector<Effect> Effects) const;
		FlowResult Refuse(const char* Key) const;
		FlowResult Push(Screen To, std::vector<Effect> Effects = {});
		FlowResult Pop(std::vector<Effect> Effects = {});
		FlowResult Replace(Screen To, std::vector<Effect> Effects = {});
		FlowResult GoLoading(Screen Then, std::vector<Effect> Effects);
		FlowResult AskModal(Modal M);
		FlowResult AnswerModal(bool bYes, const FlowContext& C);
		FlowResult OnMainMenu(FlowEvent E, const FlowContext& C);
		FlowResult OnProfile(FlowEvent E, const FlowContext& C);
		FlowResult OnHub(FlowEvent E, const FlowContext& C);
		FlowResult OnDrive(FlowEvent E, const FlowContext& C);
		FlowResult OnPause(FlowEvent E, const FlowContext& C);
		std::vector<Effect> InputEffect(Screen S) const;

		Screen Cur = Screen::Boot;
		Modal Mod = Modal::None;
		Screen Target = Screen::Hub;
		std::vector<Screen> Stack;
		bool bPaused = false;
		bool bFailed = false;
	};

	/** True when the screen takes the keyboard, mouse and gamepad for itself (the driving input is off); false only while driving. */
	bool ScreenUsesMenuInput(Screen S);
	const char* ScreenName(Screen S);
	const char* EventName(FlowEvent E);
	const char* EffectName(Effect E);
}
