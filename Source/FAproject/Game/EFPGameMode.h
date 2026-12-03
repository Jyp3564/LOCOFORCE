// The stage loop (spec: 한 판 흐름): build the stage, the train, its rail and the trooper; each of three attempts goes
// (first time in: observe) -> scout on the train -> sortie cut -> gauge -> run -> glide -> attack -> watch until
// everything settles -> (targets left: a top-down summary) -> the next scout; clear when no target is left, fail when
// the attempts run out. Since 2026-11-26 a run of the stages is the game (the roguelike rules, EFPGrowth: FEFPRun):
// a clear pays coins and gives the next weapon, the anvil (EEFPFlowState::Upgrade, AEFPForge on the deck) spends
// them, a boss gives one of three; a stage not cleared ends the run and it starts again from the first stage.
// The flying train circles the island; while scouting it goes round and the camera looks from it at the structure,
// so when the player confirms (Space) is where from. The weapon is toggled in the same phase (no select screen:
// the 2026-11-19 readability report), and the confirm takes both. The camera (AEFPCameraManager) and the HUD (AEFPHUD)
// read their state from here.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/EFPTypes.h"
#include "Core/EFPGrowth.h"
#include "Player/EFPPlayer.h"
#include "EFPGameMode.generated.h"

class AEFPStage;
class AEFPLaunchRail;
class AEFPPlayer;
class AEFPTarget;
class AEFPTrain;

UENUM(BlueprintType)
enum class EEFPFlowState : uint8
{
	Loading,
	Title,     // the title screen (2026-11-25): the menu over RyuPerf's film on the flying train (AEFPTitleScene)
	Select,    // before the first stage: who plays (the character select, 2026-11-24: AEFPCharacterSelect)
	Observe,   // first time in: a look at the structure, close-up then high behind the rail, the deck lying along the
	           // train; Space turns it to the island, then scouting (dev runs and tests turn it themselves after 2 s)
	Scout,     // on the circling train: the structure seen from where the train is, weapon toggle; Space sorties from here
	Sortie,    // the cut to the trooper on the stopped rail: wide train shot -> rail shot (3.5 s first attempt, else 0.8 s)
	Ready,     // on the rail gathering power: the gauge swings until Space, then the burst and the run
	InFlight,  // off the lip: glide and attack
	Watching,  // attempt over, waiting for the structure to settle
	Summary,   // targets left: a top-down look at what is left and from where it shows (1.5 s, skippable)
	Finishing, // last target down, slow motion
	Result,    // the stage cleared (coins, the new weapon, a boss's pick of three), or the run over
	Upgrade,   // 강화: the camera on the deck, the anvil and its NPC popped onto it (AEFPForge), Enter goes on
};

/** A line the HUD pops up in the middle of the screen (판정, 보너스!, 풍덩!). */
struct FEFPPopup
{
	FString Text;
	FLinearColor Color = FLinearColor::White;
	double Time = 0.0; // world real time
	/** The gauge's judgement (PERFECT!/GOOD/OK, in English since 2026-11-24): the LGUI gauge over the trooper shows it there instead (EFPHud3D). */
	bool bGrade = false;
};

/** A kill's points, shown for a moment over where the villain stood (HUD, FEFPTuning KillPop*). */
struct FEFPKillPop
{
	FVector Where = FVector::ZeroVector;
	int32 Points = 0;
	double Time = 0.0; // world real time
};

/** A target still standing and the bearings (sectors round the island) it can be hit straight from. */
struct FEFPTargetView
{
	TWeakObjectPtr<AEFPTarget> Target;
	/** Bit i: seen from bearing sector i (i × 360 / ExposureSectors degrees, the train's bearing yaw). */
	uint32 ExposedMask = 0;
};

UCLASS()
class FAPROJECT_API AEFPGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AEFPGameMode();

	/** Loads a stage from its first attempt: observe, then scout. bRetry: straight to the scout. */
	UFUNCTION(BlueprintCallable, Category = "EFP")
	void LoadStage(int32 Index, bool bRetry = false);
	/** The whole stage again from attempt 1, the run as it is (tests and dev only since the roguelike rules: the
	 *  player's R is gone, 2026-11-26). */
	UFUNCTION(BlueprintCallable, Category = "EFP")
	void RestartStage();
	/** Enter / N on the result screen or the upgrade screen: the next stage (once a boss's pick is made); after the run
	 *  is over, a new run (the character select first, when playing for real). */
	UFUNCTION(BlueprintCallable, Category = "EFP")
	void NextStage();

	// ----- The run (the roguelike rules, 2026-11-26) -----
	const FEFPRun& GetRun() const { return Run; }
	/** Tests and dev: the run to change by hand (re-applied to the trooper with ApplyRun). */
	FEFPRun& EditRun() { return Run; }
	/** The run's weapons onto the trooper: their stats (강화, RyuPerf's growth if on) and the aura's levels. */
	void ApplyRun();
	/** A new run: the kick only, no coins; back to the first stage (through the character select playing for real). */
	void StartNewRun();
	/** What the result screen shows. */
	enum class EResult : uint8 { StageClear, RunFailed, RunCleared };
	EResult GetResult() const { return Result; }
	/** The clear's coins (the result screen). */
	const FEFPRun::FPayout& GetPayout() const { return Payout; }
	/** The weapon this clear gave, if any. */
	bool GotWeapon(EEFPWeapon& Out) const { Out = NewWeapon; return bGotWeapon; }
	/** The run is over (failed, or the last stage cleared). */
	bool IsRunOver() const { return Result != EResult::StageClear && Flow == EEFPFlowState::Result; }
	/** The stage just cleared is the last one: its boss ends the run. */
	bool IsLastStage() const;

	/** A boss cleared: the pick of three waits (1 / 2 / 3, or a click); the 무기 강화 +1 card then asks which weapon. */
	bool IsRewardPending() const { return bRewardPending; }
	bool IsRewardPickingWeapon() const { return bRewardWeapon; }
	bool CanTakeReward(EEFPBossReward R) const;
	void ChooseReward(EEFPBossReward R);
	/** ...the weapon for 무기 강화 +1 (Kick / Katana); cancel goes back to the three. */
	void ChooseRewardWeapon(EEFPWeapon W);
	void CancelRewardWeapon();

	/** The result screen's 강화 button: the camera to the deck, the anvil and its NPC pop in (a stage cleared, any boss pick made). */
	void EnterUpgrade();
	bool CanUpgradeNow() const;
	/** On the upgrade screen: the weapon picked (1 / 2, a click on its row) and 일반 / 확정 강화 on it. */
	void PickUpgradeWeapon(EEFPWeapon W);
	EEFPWeapon GetUpgradeWeapon() const { return UpgradeWeapon; }
	EEFPUpgradeResult Upgrade(bool bSure);
	/** Tests: the next 일반 강화's roll (0..1; a success under the chance), once. */
	void ForceUpgradeRoll(float Roll) { ForcedRoll = Roll; }
	/** The last 강화's outcome and its real time (the HUD's flash). */
	EEFPUpgradeResult GetLastUpgrade() const { return LastUpgrade; }
	double GetLastUpgradeTime() const { return LastUpgradeTime; }
	class AEFPForge* GetForge() const { return Forge; }

	/** E in the glide: the character's ability, once a stage (Grandma slows time, RyuPerf grows the weapon). */
	void UseAbility();
	EEFPAbility GetAbility() const;
	bool CanUseAbility() const;
	/** The ability is working now (Grandma's slow; RyuPerf's growth to the end of the sortie). */
	bool IsAbilityActive() const;
	/** 0..1 of Grandma's slow left (1 the rest of the sortie for RyuPerf's growth). */
	float AbilityActiveFraction() const;
	/** Real time it was last used (the HUD's pop). */
	double GetAbilityTime() const { return AbilityTime; }
	/** Any key / left click: skips the observe shot or the sortie cut; Space also decides the summary (after a short
	 *  moment). The summary waits for Space now (2026-11-25): it is where the next bearing is picked (TurnTrain). */
	void SkipCinematic();
	/** The observe shot: the deck is turning to the island (it lies along the train until Space, 2026-11-25). */
	bool IsDeckTurning() const { return Flow == EEFPFlowState::Observe && DeckTurnStart >= 0.0; }
	/** The summary (2026-11-25, the user): A / D (Axis -1 / +1) swing the hovering train round the island fast, so the
	 *  next attempt's bearing is picked on the map; Space decides it and the train holds there through the scouting. */
	void TurnTrain(float Axis, float Dt);
	/** Scouting: take this weapon (1 / 2), or the next / previous one (Q / E, the wheel). Seen in hand at once. */
	void ChooseWeapon(EEFPWeapon InWeapon);
	void CycleWeapon(int32 Step);
	/** Scouting: Space - sortie from where the train is now, with the weapon in hand (not in the first 0.2 s). */
	void ConfirmSortie();
	bool CanPickWeapon() const;
	EEFPWeapon GetPickedWeapon() const { return PickedWeapon; }
	/** Real time of the last weapon change (the HUD's chip pops). */
	double GetWeaponChangeTime() const { return WeaponChangeTime; }
	/** More than one weapon had in the run (the kick to start with; the katana from the first clear on). */
	bool HasWeaponSelect() const;
	/** The playing character's one weapon (2026-12-03: 무대 류 the kick, 할머니 the katana). */
	EEFPWeapon CharacterWeapon() const;
	/** Tests and dev: play as this character from here - her body, her weapon, a fresh run. */
	void PlayAs(int32 InCharacterIndex);

	/**
	 * The character select, before the first stage (the user, 2026-11-24): A / D, the arrows, Q / E or the wheel step
	 * along the row, 1-3 or a click on a body pick one, Space / Enter (or a click on the picked one, or the button)
	 * starts with it. The pick is kept for next time (UEFPRecords::Character); -EFPCharacter=<Id> skips the screen.
	 */
	/** The character select (slots: EFPAssets::SelectableCharacter). Nobody is shown at first (the wide shot of the
	 *  car's bench); a pick shows that one close up, ConfirmCharacter then starts with her (with nobody shown it shows
	 *  the one remembered), ShowAllCharacters goes back to the wide shot. */
	void StepCharacter(int32 Step);
	void PickCharacter(int32 Slot);
	void ConfirmCharacter();
	void ShowAllCharacters();
	bool IsCharacterShown() const { return bCharacterShown; }
	/** The character in play (while selecting: the one picked so far). */
	int32 GetCharacter() const { return CharacterIndex; }
	class AEFPCharacterSelect* GetCharacterSelect() const { return CharacterSelect; }
	/** Real time of the last pick on the select screen (the HUD's name pops). */
	double GetCharacterChangeTime() const { return CharacterChangeTime; }

	/**
	 * The title screen (the user, 2026-11-25), first thing when playing for real: 멀티 플레이 / 싱글 플레이 / 설정 /
	 * 게임 종료 over the film (AEFPTitleScene). W / S, the arrows, the wheel or the mouse move along it, 1-4 pick,
	 * Space / Enter / a click choose. Single play goes on to the character select (or the stage); multiplayer isn't
	 * made yet (a popup says so); settings opens the Esc menu; quit quits. -EFPTitle forces it, -EFPNoTitle skips it.
	 */
	enum class ETitleItem : uint8 { Multi, Single, Settings, Quit, Num };
	static const TCHAR* TitleItemName(int32 Index);
	/** False for the items shown greyed out that can't be picked (멀티 플레이). */
	static bool IsTitleItemEnabled(int32 Index);
	void StepTitle(int32 Step);
	void PickTitle(int32 Index);
	/** Chooses an item (INDEX_NONE: the one picked). */
	void ChooseTitle(int32 Index = INDEX_NONE);
	int32 GetTitlePick() const { return TitlePick; }
	double GetTitleChangeTime() const { return TitleChangeTime; }
	class AEFPTitleScene* GetTitleScene() const { return TitleScene; }

	EEFPFlowState GetFlowState() const { return Flow; }
	/** Real seconds since the current flow phase began. */
	double GetPhaseElapsed() const;
	bool IsFullSortie() const { return bFullSortie; }
	float GetSortieDuration() const;
	bool CanSkip() const;
	int32 GetStageIndex() const { return StageIndex; }
	int32 GetAttemptsLeft() const { return AttemptsLeft; }
	int32 GetAttemptsUsed() const { return AttemptsUsed; }
	/** Sorties this stage has (the tuning's, plus the boss's 출격 횟수 +1). */
	int32 GetAttempts() const { return Run.Attempts(); }
	bool IsCleared() const { return bCleared; }
	AEFPStage* GetStage() const { return Stage; }
	AEFPPlayer* GetTrooper() const { return Trooper; }
	AEFPLaunchRail* GetRail() const { return Rail; }
	AEFPTrain* GetTrain() const { return Train; }
	const TArray<TObjectPtr<class UNiagaraSystem>>& GetPreloadedFx() const { return PreloadedFx; }
	/** Flat direction the last attempt ended going (the attack's, or the glide's on a crash): the watch shot's. */
	FVector GetEntryDirection() const { return EntryDirection; }
	/** Where the last target went down (the last-kill shot looks there). */
	FVector GetLastKillLocation() const;
	const TArray<FEFPPopup>& GetPopups() const { return Popups; }
	const TArray<FEFPKillPop>& GetKillPops() const { return KillPops; }
	/** Kills that held the world for a beat this stage (KillHitstop; tests). */
	int32 GetKillStops() const { return KillStops; }

	/**
	 * H (2026-11-26): the screen shake full, half or off - the camera's share of every hit (UEFPTimeSubsystem::
	 * ViewShakeScale); kept for next time (UEFPRecords::ShakeLevel). Works in the Esc menu too, which shows the line.
	 */
	void CycleShake();
	/** 2 full, 1 half, 0 off. */
	int32 GetShakeLevel() const { return ShakeLevel; }
	static const TCHAR* ShakeLevelName(int32 Level);
	/** The settings screen (2026-12-03): sets it (no popup); bSave keeps it for next time. */
	void SetShakeLevel(int32 Level, bool bSave);

	/** The minimap's and the summary's view of what is left (worked out when scouting or the summary begins). */
	static constexpr int32 ExposureSectors = 24;
	const TArray<FEFPTargetView>& GetTargetViews() const { return TargetViews; }
	/** Sector of a bearing (deg, the train's bearing yaw). */
	static int32 SectorOf(float BearingDeg);
	/** Targets left that show from that sector. */
	int32 ExposedCount(int32 Sector) const;
	/** Works the views out again now (tests; the game does it on entering scout and summary). */
	void RefreshTargetViews();

	/** T: the anime look (AEFPToonLook) off / on, for comparison; the popup says which. */
	void ToggleToonLook();
	/** How far outside the work zone is laid darker now (0..1; the briefing look and scouting, stages with a zone). */
	float GetZoneDim() const { return ZoneDim; }
	/** The dimming material is in (M_EFP_ZoneDim). */
	bool HasZoneDimMaterial() const { return ZoneDimMat != nullptr; }

	// ----- The dev test level (/Game/EFP/Maps/EFP_DevTest, the user 2026-11-27: for filming) -----
	// Only on that map (or "?Dev" on the URL): no title, both weapons had from the start, a failed stage loads the same
	// stage again with the 강화 levels kept. F1 opens the list of every stage (the arrows / WASD, Enter or a click goes
	// there), F2 the 강화 levels of the kick and the katana (+0..+10: W / S the weapon, A / D or a click the level, taken
	// at once so the aura shows). Esc or the same key closes.
	enum class EDevMenu : uint8 { None, Stages, Levels };
	static constexpr int32 DevStageColumns = 5;
	bool IsDevLevel() const { return bDevLevel; }
	EDevMenu GetDevMenu() const { return DevMenu; }
	bool IsDevMenuOpen() const { return DevMenu != EDevMenu::None; }
	/** Opens Menu, or closes it when it is the one open. */
	void ToggleDevMenu(EDevMenu Menu);
	void CloseDevMenu() { DevMenu = EDevMenu::None; }
	/** The arrows: the stage picked / the weapon row (DY) and its level (DX). */
	void DevMenuStep(int32 DX, int32 DY);
	/** Enter / Space: goes to the stage picked (the levels menu just closes). */
	void DevMenuConfirm();
	void DevGoStage(int32 Index);
	/** The levels menu's row (the weapon comes to hand where it can be changed). */
	void DevPickWeapon(EEFPWeapon W);
	void DevSetLevel(EEFPWeapon W, int32 Level);
	int32 GetDevStagePick() const { return DevStagePick; }
	EEFPWeapon GetDevWeapon() const { return DevWeapon; }

	/** Stage to load first (also "?Stage=N" on the URL, 1-based). */
	UPROPERTY(EditAnywhere, Category = "EFP")
	int32 StartStage = 0;

protected:
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** The island stages' sea (2026-12-03, the user's recording for stage 1): SW_SeaWaves, 2D, looped, faded in once a
	 *  region-1 stage is up and out on the title and the character select. */
	UPROPERTY()
	TObjectPtr<class UAudioComponent> Sea;
	float SeaLevel = 0.f;
	void UpdateSea(float Dt);
public:
	float GetSeaLevel() const { return SeaLevel; }
private:
	bool bDevLevel = false;
	EDevMenu DevMenu = EDevMenu::None;
	int32 DevStagePick = 0;
	EEFPWeapon DevWeapon = EEFPWeapon::Kick;
	/** A new run's reset - on the dev level the 강화 levels stay and the katana is had. */
	void ResetRun();
	/** The title: the train going round, the deck along it, the film on it; the trooper waits unseen. */
	void EnterTitle();
	static bool OffersTitle();
	bool bTitlePending = false;
	int32 TitlePick = (int32)ETitleItem::Single;
	double TitleChangeTime = -100.0;
	UPROPERTY(Transient)
	TObjectPtr<class AEFPTitleScene> TitleScene;
	/** The row on the deck of the stopped train, the camera on it (instead of the first look at the structure). */
	void EnterSelect();
	/** Playing for real (rendering, not a test, not a dev run that drives itself, not -EFPNoSelect) - or -EFPSelect. */
	static bool OffersSelect();
	/** Rendering, not a test, not a dev run that drives the game or the camera itself. */
	static bool PlayingForReal();
	/** The observe shot: starts the deck turning from along the train to the island; scouting follows. */
	void StartDeckTurn();
	/** Real time the deck began turning (-1: not yet). */
	double DeckTurnStart = -1.0;
	/** The deck has locked in place this turn (its knock played). */
	bool bDeckTurnLocked = false;
	UPROPERTY(Transient)
	TObjectPtr<class AEFPCharacterSelect> CharacterSelect;
	int32 CharacterIndex = 0;
	/** The select screen comes before the first attempt (LoadStage goes there instead). */
	bool bSelectPending = false;
	double CharacterChangeTime = -100.0;
	bool bCharacterShown = false;

	void BeginAttempt(bool bObserve);
	/** The summary decided the bearing: the next attempt starts with the train holding there (not going round). */
	bool bHoldBearing = false;
	void EnterPhase(EEFPFlowState Phase);
	void EnterScout();
	void StartReady();
	void EndSummary();
	void HandleLaunched();
	void HandleAttemptEnded(uint8 Reason);
	void HandleTargetKilled(AEFPTarget* T);
	void Evaluate();
	void ShowResult(bool bClear);
	/** After a clear and any boss pick: the run cleared if that was the last stage. */
	void FinishClear();
	/** The upgrade scene: the weapon picked on the anvil (the katana laid there, or the kick's foot), and back. */
	void StageUpgradeWeapon();
	void UnstageUpgrade();
	float AttemptMultiplier() const;
	FEFPRun Run;
	EResult Result = EResult::StageClear;
	FEFPRun::FPayout Payout;
	bool bGotWeapon = false;
	EEFPWeapon NewWeapon = EEFPWeapon::Kick;
	bool bRewardPending = false;
	bool bRewardWeapon = false;
	EEFPWeapon UpgradeWeapon = EEFPWeapon::Kick;
	float ForcedRoll = -1.f;
	EEFPUpgradeResult LastUpgrade = EEFPUpgradeResult::Success;
	double LastUpgradeTime = -100.0;
	UPROPERTY(Transient)
	TObjectPtr<class AEFPForge> Forge;
	/** RyuPerf's growth is on (to the end of the sortie). */
	bool bGrowActive = false;
	double AbilityTime = -100.0;
	void Popup(const FString& Text, const FLinearColor& Color, bool bGrade = false);
	/** The see-through-walls silhouette of hidden targets (a post-process material on an unbound volume), and the
	 *  work-zone dimming beside it. */
	void AddReadabilityPostProcess();
	/** The loaded stage's work zone into the dimming material. */
	void SetZoneDimStage();
	/** Fades the dimming in (briefing look, scouting) and out (everything else). */
	void UpdateZoneDim();
	/** Grandma's slow time on screen (M_EFP_SlowTime): the start, the hold and the end run backwards. */
	void UpdateSlowTimeFx();
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> SlowTimeMat;
	TWeakObjectPtr<class APostProcessVolume> SlowTimeVolume;
	bool SlowFxShown = false;
public:
	/** The slow time's look is on now (tests). */
	bool IsSlowTimeFxShown() const { return SlowFxShown; }
private:
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> ZoneDimMat;
	float ZoneDim = 0.f;
	double ZoneDimLast = 0.0;
	bool bZoneDimStage = false;

	UPROPERTY(Transient)
	TObjectPtr<AEFPStage> Stage;
	UPROPERTY(Transient)
	TObjectPtr<AEFPLaunchRail> Rail;
	UPROPERTY(Transient)
	TObjectPtr<AEFPPlayer> Trooper;
	UPROPERTY(Transient)
	TObjectPtr<AEFPTrain> Train;
	UPROPERTY(Transient)
	TObjectPtr<class AEFPToonLook> ToonLook;
	/** The one-off effects, loaded at the start and kept, each played once out of sight so the first real one shows at once. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UNiagaraSystem>> PreloadedFx;
	void PreloadFx();

	EEFPFlowState Flow = EEFPFlowState::Loading;
	double PhaseStart = 0.0;
	bool bFullSortie = true;
	int32 StageIndex = 0;
	int32 AttemptsLeft = 3;
	int32 AttemptsUsed = 0;
	bool bCleared = false;
	EGaugeGrade AttemptGrade = EGaugeGrade::Normal;
	double WatchStart = 0.0;
	double SlowSince = -1.0;
	double FinishUntil = 0.0;
	FVector EntryDirection = FVector::ForwardVector;
	EEFPWeapon PickedWeapon = EEFPWeapon::Kick;
	double WeaponChangeTime = -100.0;
	TWeakObjectPtr<AActor> LastKill;
	FVector LastKillLocation = FVector::ZeroVector;
	TArray<FEFPPopup> Popups;
	TArray<FEFPKillPop> KillPops;
	void AddKillPop(const AEFPTarget* T, int32 Points);
	double LastKillStop = -1e9; // real s
	int32 KillStops = 0;
	int32 ShakeLevel = 2;
	void ApplyShakeLevel();
	TArray<FEFPTargetView> TargetViews;
	/** Game time the map's views are worked out again while a boss turns to face the train. */
	double NextViewsRefresh = 0.0;
};
