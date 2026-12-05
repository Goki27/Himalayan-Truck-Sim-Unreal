// UHtsWorldMapSubsystem: the world map and the career's start. Loads Data/World/world_map.json, the outline of India (Data/World/outline_ne10m_ind.geojson, a cut of the Natural Earth India point-of-view file) and progress_rules.json (plain C++ core, World/Core), keeps the progress of the career in a save slot (UHtsProgressSave),
// knows which regions and start areas are open (rules in data, not in code), remembers the start area the player chose, gives the spawn spot for it and shows the map screen (UI/HtsWorldMapWidget).
// Docs/WORLD_MAP.md. Flow: AHtsCareerGameMode holds the truck back until a start area is chosen; AHtsCareerPlayerController shows the map (key M shows it again in game).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "World/Core/HtsWorldMapModel.h"
#include "World/Core/HtsWorldProgress.h"
#include "HtsWorldMapSubsystem.generated.h"

class APlayerController;
class UHtsProgressSave;
class UHtsWorldMapWidget;

UENUM(BlueprintType)
enum class EHtsWorldMapMode : uint8
{
	/** The career has not started: pick one of the open start areas; the truck does not exist yet. */
	ChooseStart,
	/** In game: the whole map and where the truck is (key M). */
	View,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHtsStartSelected, FName, AreaId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHtsAreaUnlocked, FName, Id);

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsWorldMapSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** The subsystem of the game instance that owns this world (nullptr outside a game world). */
	static UHtsWorldMapSubsystem* Get(const UObject* WorldContext);

	// ---------------------------------------------------------------- data (read only)
	/** False when world_map.json or progress_rules.json could not be loaded: GetLoadProblem says why. */
	bool IsReady() const { return bReady; }
	/** For automation tests: loads the data files without a game instance (no save slot is read). */
	void InitializeForTesting() { LoadData(); }
	const FString& GetLoadProblem() const { return LoadProblem; }
	const HtsWorld::WorldMap& GetWorldMap() const { return Data; }
	const HtsWorld::RuleBook& GetRules() const { return Rules; }
	const HtsWorld::ProgressState& GetProgress() const { return Progress; }
	/** The projected map and its zoom (one screen at a time): the widget drives it. */
	HtsWorld::MapModel& GetModel() { return Model; }
	const HtsWorld::MapModel& GetModel() const { return Model; }
	/** The credit lines of the map data ("Made with Natural Earth ..."), one per line, for the credits screen. */
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	FString GetCreditsText() const;

	// ---------------------------------------------------------------- unlocks
	/** Open and playable: the player may choose it. */
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	bool IsAreaUnlocked(FName AreaId) const;
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	bool IsRegionUnlocked(FName RegionId) const;
	/** Opens an area for good (a story event, a debug command), whatever the rules say. False for an unknown id. */
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	bool UnlockArea(FName AreaId);
	/** Sets a stat the rules look at (reputation, licence, money ...) and opens whatever it now reaches. */
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	void SetStat(FName Stat, double Value);
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	void AddToStat(FName Stat, double Delta);
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	double GetStat(FName Stat) const;

	// ---------------------------------------------------------------- the start
	/** The career begins at this start area: it must be open. Remembers it, saves, and tells the listeners (the player controller then lets the truck appear). */
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	bool SelectStart(FName AreaId);
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	FName GetSelectedStart() const;
	/** True once after OpenGameMap changed the level: the front end of the new level carries on instead of waiting at the main menu. */
	bool TakeTravelled() { const bool b = bTravelled; bTravelled = false; return b; }
	bool bTravelled = false;
	/** Index (in GetWorldMap().Regions) of the region the career is in, -1 before the first start. */
	int32 GetCurrentRegionIndex() const { return Data.FindRegion(Progress.CurrentRegion); }
	/** The region of the level the player drives in (a region id, empty before the first start). */
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	FName GetCurrentRegion() const;
	/** True until the player has chosen a start area this session (or always, while hts.World.AlwaysChooseStart is 1, which is the default until the main menu has a Continue button). */
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	bool NeedsStartChoice() const;
	/** Where the truck appears: the last saved position of the career when there is one, else the spot of the chosen start area. Centimetres, the yaw in degrees; false before a start was chosen. */
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	bool GetSpawnTransform(FVector& OutLocationCm, FRotator& OutRotation) const;
	/** Opens the game level of the chosen start area's region with that start (nothing happens when the level is open already: the game mode then spawns the truck). False when there is no start or no level. */
	UFUNCTION(BlueprintCallable, Category = "Hts|World", meta = (WorldContext = "WorldContext"))
	bool OpenGameMap(UObject* WorldContext);
	/** The truck's position in the game frame of the loaded level's region; saved with the career. */
	void ReportPlayerPosition(const UWorld* ForWorld, const FVector& LocationCm, float YawDeg);

	// ---------------------------------------------------------------- the screen
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	UHtsWorldMapWidget* ShowWorldMap(APlayerController* Controller, EHtsWorldMapMode Mode);
	UFUNCTION(BlueprintCallable, Category = "Hts|World")
	void CloseWorldMap();
	UFUNCTION(BlueprintPure, Category = "Hts|World")
	bool IsWorldMapOpen() const { return OpenWidget != nullptr; }

	/** Index of the region whose game level is the one of this world (-1 when it is none of them), e.g. Kumaon is region uttarakhand. */
	int32 FindRegionOfWorld(const UWorld* ForWorld) const;

	// ---------------------------------------------------------------- saving
	void SaveProgress();
	/** A new career is being made: the progress is a fresh draft that is not saved until CommitDraftCareer; AbortDraftCareer brings the old progress back (the new-career form of the front end can be cancelled half way without losing a save). */
	void BeginDraftCareer();
	void CommitDraftCareer();
	void AbortDraftCareer();
	bool IsDraftCareer() const { return bDraft; }
	/** A career exists: a start area was chosen and saved (not while a draft is being made). */
	bool HasCareer() const { return bReady && !bDraft && !Progress.SelectedStart.empty(); }
	/** A new career: stats at their start values, nothing unlocked or chosen (the save slot is overwritten). */
	void ResetProgress();

	/** Esc or Back on the start choice (the front end listens: it goes back to the new-driver form). Nothing listens without the front end. */
	FSimpleMulticastDelegate OnChooseBackRequested;

	UPROPERTY(BlueprintAssignable, Category = "Hts|World")
	FHtsStartSelected OnStartSelected;
	UPROPERTY(BlueprintAssignable, Category = "Hts|World")
	FHtsAreaUnlocked OnUnlocked;

private:
	void LoadData();
	void LoadProgress();
	/** Opens whatever the stats now reach, tells the listeners, saves. */
	void RefreshAndSave();
	bool ReadProjectFile(const TCHAR* RelativePath, std::string& OutText) const;

	HtsWorld::WorldMap Data;
	HtsWorld::RuleBook Rules;
	HtsWorld::ProgressState Progress;
	HtsWorld::MapModel Model;
	FString LoadProblem;
	bool bReady = false;
	bool bStartChosenThisSession = false;
	bool bDraft = false;
	bool bDraftBackupStarted = false;
	HtsWorld::ProgressState DraftBackup;

	UPROPERTY(Transient)
	TObjectPtr<UHtsWorldMapWidget> OpenWidget;
};
