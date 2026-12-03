// The run's growth (the user's 기획서, 2026-11-26, first demo scope), pure so it is tested without a world. Stars, the
// stage score and the records are gone: a run is cleared stage by stage, and a stage not cleared in its sorties ends
// it - the weapons, their 강화 and the coins are lost and it starts again from the first stage.
//  - Coins: paid when a stage is cleared - its base, each kill (× the gauge multiplier of the sortie it came in, rounded
//    half up), an exposed one killed by a direct blow on top, and each sortie left. Blocks pay nothing.
//  - Weapons: the kick to start with; each stage cleared gives the next one not yet had (the katana on the first).
//  - 강화 (the anvil): ten levels per weapon, each raising its attack and range; 일반 강화 takes by chance (a failure
//    costs the coins and drops a level), 확정 강화 costs more and always takes.
//  - The boss's pick: a sortie more a stage, the character's ability a level up, or a weapon a level up for nothing.
// Every number is FEFPTuning's (first drafts).

#pragma once

#include "CoreMinimal.h"
#include "Core/EFPTypes.h"
#include "Core/EFPWeaponStats.h"
#include "Player/EFPPlayer.h"

enum class EEFPUpgradeResult : uint8
{
	Success,
	Failed,   // 일반 강화 that didn't take: the coins are gone and the level dropped one
	NoCoins,
	Maxed,
	NotOwned,
};

/** The boss's three (the one picked is the reward). */
enum class EEFPBossReward : uint8
{
	Attempt, // 출격 횟수 +1 for the rest of the run
	Ability, // 캐릭터 능력 강화 +1
	Weapon,  // 무기 강화 +1 on a weapon the player picks, no coins
	Num,
};

/** The character's E ability. */
enum class EEFPAbility : uint8
{
	None,
	SlowTime,   // Grandma
	GrowWeapon, // RyuPerf
};

namespace EFPGrowth
{
	/** The characters' E abilities (Grandma's slow time, RyuPerf's giant weapon) are taken out for now (the user,
	 *  2026-12-01): nobody has one in the game, their HUD is gone, the boss's 능력 강화 card can't be picked. The rules
	 *  (AbilityOf, the levels) stay; true puts them back. */
	constexpr bool bAbilitiesOn = false;
	constexpr int32 NumWeapons = 2;
	/** A run is the first this many stages: 1-1 .. 1-10 (2026-12-03 the user: after the 1-5 boss the run goes on to
	 *  1-10, an ordinary stage that ends it; was 5 from 2026-12-01). */
	constexpr int32 RunStages = 10;

	/** Coins a kill pays at ×1. */
	FAPROJECT_API int32 KillCoins(ETargetKind Kind);
	/** Coins × the gauge multiplier, rounded half up (반올림). */
	FAPROJECT_API int32 Scaled(int32 Coins, float Multiplier);
	/** A clear's base and its sorties left. */
	FAPROJECT_API int32 ClearCoins(int32 AttemptsLeft);
	/** What a level multiplies attack and range by (1 at level 0). */
	/** 1 + PerLevel x Level (Level clamped to the max): what a weapon number grows to at that level. */
	FAPROJECT_API float LevelScale(int32 Level, float PerLevel);
	/** The kick's power (and the katana's depth) at a level: LevelScale with UpgradePowerPerLevel. */
	FAPROJECT_API float PowerScale(int32 Level);
	/** How big the attack effects are drawn at a level, apart from their reach (+8 = as tuned). */
	FAPROJECT_API float FxScale(int32 Level);
	/** The katana's cut budget at a level, over its base. */
	FAPROJECT_API int32 BudgetBonus(int32 Level);
	/** The step from FromLevel to FromLevel + 1: 일반 강화's chance and cost, 확정 강화's cost. */
	FAPROJECT_API float StepChance(int32 FromLevel);
	FAPROJECT_API int32 StepCost(int32 FromLevel, bool bSure);
	FAPROJECT_API int32 MaxLevel();

	/** Each playable character's ability (EFPAssets::Character Id): Grandma slows time, RyuPerf grows the weapon. */
	FAPROJECT_API EEFPAbility AbilityOf(const FString& CharacterId);
	FAPROJECT_API const TCHAR* AbilityName(EEFPAbility A);
	/** Grandma's slow at an ability level: how long (real s). */
	FAPROJECT_API float SlowTime(int32 AbilityLevel);
	/** RyuPerf's growth at an ability level (×). */
	FAPROJECT_API float GrowScale(int32 AbilityLevel);

	FAPROJECT_API const TCHAR* WeaponName(EEFPWeapon W);
	FAPROJECT_API const TCHAR* RewardName(EEFPBossReward R);
}

/** One run: what the player has got so far, and this stage's coins not paid yet. Lives in AEFPGameMode. */
struct FAPROJECT_API FEFPRun
{
	int32 Coins = 0;
	int32 Levels[EFPGrowth::NumWeapons] = { 0, 0 };
	// (Both from 1-1, the user, 2026-12-01 for the Game Off build; before: the kick only, the katana on the first clear.)
	bool Owned[EFPGrowth::NumWeapons] = { true, true };
	/** Sorties a stage over the tuning's (the boss's 출격 횟수 +1). */
	int32 BonusAttempts = 0;
	int32 AbilityLevel = 0;
	/** This stage: the kills' coins so far (paid on the clear), and whether the ability has been used. */
	int32 StageKillCoins = 0;
	bool bAbilityUsed = false;

	/** A new run: the kick only, nothing else. */
	void Reset();
	/** A stage begins: no kill coins yet, the ability back. */
	void BeginStage();

	bool Has(EEFPWeapon W) const;
	int32 Level(EEFPWeapon W) const;
	int32 Attempts() const;
	int32 NumOwned() const;

	/** A kill this stage (× the sortie's gauge multiplier); returns the coins. */
	int32 Kill(ETargetKind Kind, float Multiplier);
	/** An exposed one killed by a direct blow, on top of its kill; returns the coins. */
	int32 ExposedDirect(float Multiplier);

	struct FPayout
	{
		int32 Base = 0;
		int32 Kills = 0;
		int32 AttemptsLeft = 0;
		int32 ForAttempts = 0;
		int32 Total() const { return Base + Kills + ForAttempts; }
	};
	/** The stage is cleared: its coins are paid. */
	FPayout Settle(int32 AttemptsLeft);

	/** The weapon a clear gives (the first in the order not had yet), if any is left. */
	bool NextWeapon(EEFPWeapon& Out) const;
	/** Gives it; false if it was had already. */
	bool Grant(EEFPWeapon W);
	/** The run's one weapon: W and no other (2026-12-03, the user: each character keeps her own). */
	void OnlyWeapon(EEFPWeapon W);

	bool CanUpgrade(EEFPWeapon W) const;
	/** 일반 강화 (bSure false; Roll01 in [0, 1), a success when under the chance) or 확정 강화. */
	EEFPUpgradeResult Upgrade(EEFPWeapon W, bool bSure, float Roll01);

	/** The boss's pick. Weapon: on W (owned, under the top level). False if it can't be taken. */
	bool CanTakeReward(EEFPBossReward R, EEFPWeapon W) const;
	bool TakeReward(EEFPBossReward R, EEFPWeapon W);

	/** The weapons now, the katana grown Grow times. */
	FEFPWeaponStats Stats(float Grow = 1.f) const;
};
