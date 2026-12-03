#include "Core/EFPGrowth.h"
#include "Core/EFPTuning.h"

namespace
{
	int32 Index(EEFPWeapon W) { return FMath::Clamp((int32)W, 0, EFPGrowth::NumWeapons - 1); }
	/** The order a run's clears hand the weapons out in (the kick is had from the start). */
	const EEFPWeapon WeaponOrder[] = { EEFPWeapon::Kick, EEFPWeapon::Katana };
}

// ----- Weapon stats -----

float FEFPWeaponStats::KickPowerFor(EGaugeGrade G) const
{
	return KickPower * FEFPTuning::Get().PowerMultiplier(G);
}

FEFPWeaponStats FEFPWeaponStats::Make(int32 KickLevel, int32 KatanaLevel, float Grow)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPWeaponStats S;
	// (each grows its weapon's nature - the user, 11-27: the kick wide and shoving, the katana cutting deep, narrowly)
	S.KickPower = T.KickBasePower * EFPGrowth::PowerScale(KickLevel);
	S.ShockRadius = T.ShockRadius * EFPGrowth::LevelScale(KickLevel, T.UpgradeShockPerLevel);
	S.KickRadius = T.KickRadius * EFPGrowth::LevelScale(KickLevel, T.UpgradeContactPerLevel);
	S.KickPush = EFPGrowth::LevelScale(KickLevel, T.UpgradePushPerLevel);
	S.KickFx = EFPGrowth::FxScale(KickLevel);
	// The katana: RyuPerf's growth makes its depth, its blade and the sword bigger.
	const float G = FMath::Max(0.01f, Grow);
	S.KatanaCutDepth = T.KatanaCutDepth * EFPGrowth::LevelScale(KatanaLevel, T.UpgradeDepthPerLevel) * G;
	S.KatanaBladeLength = T.KatanaBladeLength * EFPGrowth::LevelScale(KatanaLevel, T.UpgradeBladePerLevel) * G;
	const int32 Bonus = EFPGrowth::BudgetBonus(KatanaLevel);
	for (int32 i = 0; i < 3; i++) S.KatanaCutBudget[i] = T.KatanaCutBudget[i] + Bonus;
	S.KatanaSize = G;
	S.KatanaFx = EFPGrowth::FxScale(KatanaLevel);
	return S;
}
const FEFPWeaponStats& FEFPWeaponStats::Base()
{
	static const FEFPWeaponStats B = Make(0, 0, 1.f);
	return B;
}

const FEFPWeaponStats& FEFPWeaponStats::Of(const AActor* Owner)
{
	if (const AEFPPlayer* P = Cast<AEFPPlayer>(Owner)) return P->GetWeaponStats();
	return Base();
}

// ----- Rules -----

namespace EFPGrowth
{
	int32 KillCoins(ETargetKind Kind)
	{
		const int32 K = (int32)Kind;
		const FEFPTuning& T = FEFPTuning::Get();
		return K >= 0 && K < (int32)UE_ARRAY_COUNT(T.KillCoins) ? T.KillCoins[K] : 0;
	}

	int32 Scaled(int32 Coins, float Multiplier)
	{
		// 반올림: half up (37.5 -> 38, 12.5 -> 13)
		return FMath::FloorToInt(Coins * FMath::Max(0.f, Multiplier) + 0.5f + 1e-4f);
	}

	int32 ClearCoins(int32 AttemptsLeft)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		return T.ClearCoins + FMath::Max(0, AttemptsLeft) * T.AttemptLeftCoins;
	}

	int32 MaxLevel()
	{
		return FMath::Clamp(FEFPTuning::Get().UpgradeMaxLevel, 0, 10);
	}

	float LevelScale(int32 Level, float PerLevel)
	{
		return 1.f + PerLevel * FMath::Clamp(Level, 0, MaxLevel());
	}

	float PowerScale(int32 Level)
	{
		return LevelScale(Level, FEFPTuning::Get().UpgradePowerPerLevel);
	}

	float FxScale(int32 Level)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		return LevelScale(Level, T.UpgradeFxPerLevel) / FMath::Max(0.01f, 1.f + T.UpgradeFxPerLevel * T.UpgradeFxRefLevel);
	}

	int32 BudgetBonus(int32 Level)
	{
		int32 N = 0;
		for (const int32 At : FEFPTuning::Get().KatanaBudgetLevels)
			if (At > 0 && Level >= At) N++;
		return N;
	}
	float StepChance(int32 FromLevel)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		return FromLevel >= 0 && FromLevel < MaxLevel() ? FMath::Clamp(T.UpgradeChance[FromLevel], 0.f, 1.f) : 0.f;
	}

	int32 StepCost(int32 FromLevel, bool bSure)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		if (FromLevel < 0 || FromLevel >= MaxLevel()) return 0;
		return bSure ? T.UpgradeSureCost[FromLevel] : T.UpgradeCost[FromLevel];
	}

	EEFPAbility AbilityOf(const FString& CharacterId)
	{
		if (CharacterId == TEXT("Grandma")) return EEFPAbility::SlowTime;
		if (CharacterId == TEXT("RyuPerf")) return EEFPAbility::GrowWeapon;
		return EEFPAbility::None; // (Ryu will be taken out: no ability, the user)
	}

	const TCHAR* AbilityName(EEFPAbility A)
	{
		switch (A)
		{
		case EEFPAbility::SlowTime: return TEXT("Slow Time");
		case EEFPAbility::GrowWeapon: return TEXT("Giant Weapon");
		default: return TEXT("");
		}
	}

	float SlowTime(int32 AbilityLevel)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		return T.AbilitySlowTime + T.AbilitySlowPerLevel * FMath::Max(0, AbilityLevel);
	}

	float GrowScale(int32 AbilityLevel)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		return T.AbilityGrowScale + T.AbilityGrowPerLevel * FMath::Max(0, AbilityLevel);
	}

	const TCHAR* WeaponName(EEFPWeapon W)
	{
		return W == EEFPWeapon::Katana ? TEXT("Katana") : TEXT("Kick");
	}

	const TCHAR* RewardName(EEFPBossReward R)
	{
		switch (R)
		{
		case EEFPBossReward::Attempt: return TEXT("Tries +1");
		case EEFPBossReward::Ability: return TEXT("Ability +1");
		case EEFPBossReward::Weapon: return TEXT("Weapon +1");
		default: return TEXT("");
		}
	}
}

// ----- The run -----

void FEFPRun::Reset()
{
	*this = FEFPRun();
}

void FEFPRun::BeginStage()
{
	StageKillCoins = 0;
	bAbilityUsed = false;
}

bool FEFPRun::Has(EEFPWeapon W) const
{
	return Owned[Index(W)];
}

int32 FEFPRun::Level(EEFPWeapon W) const
{
	return Levels[Index(W)];
}

int32 FEFPRun::Attempts() const
{
	return FMath::Max(1, FEFPTuning::Get().SoloAttempts + BonusAttempts);
}

int32 FEFPRun::NumOwned() const
{
	int32 N = 0;
	for (const bool B : Owned) N += B ? 1 : 0;
	return N;
}

int32 FEFPRun::Kill(ETargetKind Kind, float Multiplier)
{
	const int32 C = EFPGrowth::Scaled(EFPGrowth::KillCoins(Kind), Multiplier);
	StageKillCoins += C;
	return C;
}

int32 FEFPRun::ExposedDirect(float Multiplier)
{
	const int32 C = EFPGrowth::Scaled(FEFPTuning::Get().ExposedDirectCoins, Multiplier);
	StageKillCoins += C;
	return C;
}

FEFPRun::FPayout FEFPRun::Settle(int32 AttemptsLeft)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FPayout P;
	P.Base = T.ClearCoins;
	P.Kills = StageKillCoins;
	P.AttemptsLeft = FMath::Max(0, AttemptsLeft);
	P.ForAttempts = P.AttemptsLeft * T.AttemptLeftCoins;
	Coins += P.Total();
	StageKillCoins = 0;
	return P;
}

bool FEFPRun::NextWeapon(EEFPWeapon& Out) const
{
	for (const EEFPWeapon W : WeaponOrder)
		if (!Has(W))
		{
			Out = W;
			return true;
		}
	return false;
}

bool FEFPRun::Grant(EEFPWeapon W)
{
	if (Has(W)) return false;
	Owned[Index(W)] = true;
	return true;
}

void FEFPRun::OnlyWeapon(EEFPWeapon W)
{
	for (int32 I = 0; I < EFPGrowth::NumWeapons; I++) Owned[I] = I == Index(W);
}

bool FEFPRun::CanUpgrade(EEFPWeapon W) const
{
	return Has(W) && Level(W) < EFPGrowth::MaxLevel();
}

EEFPUpgradeResult FEFPRun::Upgrade(EEFPWeapon W, bool bSure, float Roll01)
{
	if (!Has(W)) return EEFPUpgradeResult::NotOwned;
	int32& L = Levels[Index(W)];
	if (L >= EFPGrowth::MaxLevel()) return EEFPUpgradeResult::Maxed;
	const int32 Cost = EFPGrowth::StepCost(L, bSure);
	if (Coins < Cost) return EEFPUpgradeResult::NoCoins;
	Coins -= Cost;
	if (bSure || Roll01 < EFPGrowth::StepChance(L))
	{
		L++;
		return EEFPUpgradeResult::Success;
	}
	L = FMath::Max(0, L - 1);
	return EEFPUpgradeResult::Failed;
}

bool FEFPRun::CanTakeReward(EEFPBossReward R, EEFPWeapon W) const
{
	switch (R)
	{
	case EEFPBossReward::Attempt:
	case EEFPBossReward::Ability: return true;
	case EEFPBossReward::Weapon: return CanUpgrade(W);
	default: return false;
	}
}

bool FEFPRun::TakeReward(EEFPBossReward R, EEFPWeapon W)
{
	if (!CanTakeReward(R, W)) return false;
	switch (R)
	{
	case EEFPBossReward::Attempt: BonusAttempts += FMath::Max(0, FEFPTuning::Get().BossBonusAttempts); break;
	case EEFPBossReward::Ability: AbilityLevel++; break;
	case EEFPBossReward::Weapon: Levels[Index(W)]++; break;
	default: return false;
	}
	return true;
}

FEFPWeaponStats FEFPRun::Stats(float Grow) const
{
	return FEFPWeaponStats::Make(Level(EEFPWeapon::Kick), Level(EEFPWeapon::Katana), Grow);
}
