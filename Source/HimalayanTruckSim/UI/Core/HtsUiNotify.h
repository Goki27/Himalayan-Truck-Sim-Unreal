// Notifications and the loading screen model: the two small queues every screen shares. No Unreal types (Docs/UI_SYSTEM.md).
//   Notifier   a message such as "Fuel is low" or "Game saved" with a priority, a time on screen, a duplicate filter and a cool-down, so that a warning that fires every frame shows once; at most N are visible, the rest wait and
//              their time only runs while they are seen; the history keeps the last ones for the messages list.
//   LoadingModel  the stages of a load with weights, a progress bar that never goes back, a minimum time on screen (no flash), tips that do not repeat until all were shown, and a failure state with a reason.
#pragma once

#include <deque>
#include <string>
#include <vector>

namespace HtsUi
{
	enum class NoteKind : int { Info, Success, Warning, Alert };

	struct NoteSpec
	{
		std::string Key;                 // a string key of strings.json
		std::vector<std::string> Args;
		NoteKind Kind = NoteKind::Info;
		int Priority = 0;                // higher is shown first and kept when the queue is full
		double Duration = 4.0;           // seconds on screen (0.5 .. 30)
		bool bSticky = false;            // stays until dismissed (a fuel-empty alert, a damaged-truck warning)
		std::string DedupeKey;           // notes with the same dedupe key are one note with a count; empty = the key and the arguments
		double Cooldown = 0.0;           // seconds after the note ended during which the same one is not shown again
	};

	struct Note
	{
		int Id = 0;
		NoteSpec Spec;
		double Age = 0.0;                // seconds it has been visible
		int Count = 1;                   // how many times it was posted while it was active
	};

	class Notifier
	{
	public:
		explicit Notifier(int MaxVisibleNotes = 3, int MaxQueued = 20, int MaxHistory = 50);

		/** Posts a note; returns its id, or 0 when it was dropped (a cool-down is running, the key is empty or the queue is full of more important notes). A repeat of an active note raises its count and restarts its time. */
		int Post(const NoteSpec& Spec);
		void Dismiss(int Id);
		void Clear();
		/** Advances the time of the visible notes (a negative or non-finite step is ignored). */
		void Update(double Dt);

		/** The notes on screen, most important first (same priority: the oldest first). */
		std::vector<const Note*> Visible() const;
		size_t ActiveCount() const { return Active.size(); }
		const std::deque<Note>& History() const { return Past; }

	private:
		std::string DedupeOf(const NoteSpec& S) const;
		void Retire(size_t Index);

		int MaxVisible, MaxActive, MaxPast;
		int NextId = 1;
		double Clock = 0.0;
		std::vector<Note> Active;
		std::deque<Note> Past;
		std::vector<std::pair<std::string, double>> Ended;   // dedupe key and the clock time it ended, for the cool-downs
	};

	struct LoadStageDef
	{
		std::string Key;      // string key of the stage text ("loading.stage.world")
		double Weight = 1.0;  // share of the bar
	};

	class LoadingModel
	{
	public:
		/** Starts a load. MinShowSeconds: the screen stays at least this long (a flash of a loading screen looks like a bug); bWaitForKey: after the load the player presses a key (the shaders and the first frame are ready). */
		void Begin(const std::vector<LoadStageDef>& Stages, double MinShowSeconds, bool bWaitForKey);
		/** Progress of one stage, 0 .. 1. It never goes down; a stage index that does not exist is ignored. */
		void SetStageProgress(int Stage, double Progress);
		void CompleteStage(int Stage) { SetStageProgress(Stage, 1.0); }
		void Fail(const std::string& Reason);
		void Tick(double Dt);
		void PressKey();

		/** Weighted progress, 0 .. 1, never going back. With no stages it is 1. */
		double Progress() const;
		/** Index of the first stage that is not complete (-1 when all are). */
		int CurrentStage() const;
		const std::string& CurrentStageKey() const;
		bool IsComplete() const;
		bool HasFailed() const { return bFailed; }
		const std::string& FailReason() const { return Reason; }
		/** The screen may close: complete, shown long enough, and the key pressed when one is wanted. Never true after a failure. */
		bool CanClose() const;
		bool NeedsKey() const { return bWaitForKey && IsComplete() && !bFailed && Elapsed >= MinShow && !bKey; }
		double ElapsedSeconds() const { return Elapsed; }

		/** The tips to rotate: every tip is shown once, in a seed-dependent order, before any is shown again; EverySeconds is how long one stays. */
		void SetTips(const std::vector<std::string>& TipKeys, unsigned Seed, double EverySeconds);
		/** Key of the tip on screen ("" when there are no tips). */
		const std::string& CurrentTip() const;

	private:
		struct Stage
		{
			LoadStageDef Def;
			double Value = 0.0;
		};
		void ShuffleTips();

		std::vector<Stage> Stages;
		double Elapsed = 0.0, MinShow = 0.0;
		bool bWaitForKey = false, bKey = false, bFailed = false;
		std::string Reason;
		double HighWater = 0.0;
		std::vector<std::string> Tips;
		std::vector<size_t> Order;
		size_t TipIndex = 0;
		double TipEvery = 8.0, TipClock = 0.0;
		unsigned TipSeed = 1;
	};
}
