// The run's growth (the roguelike rules, 2026-11-26: coins, the anvil's 강화, weapons got, the boss's pick, the
// character abilities) - the pure rules (EFPGrowth) and the game flow round them. Run: Automation RunTests EFP.Growth

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Core/EFPAssets.h"
#include "Tests/EFPTestWorld.h"
#include "Core/EFPGrowth.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTimeSubsystem.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPCameraManager.h"
#include "Game/EFPForge.h"
#include "Player/EFPPlayer.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Destruction/EFPTarget.h"
#include "Player/EFPWeaponAura.h"
#include "NiagaraSystem.h"
#include "Engine/StaticMesh.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags RuleFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext
		| EAutomationTestFlags::EngineFilter;
	constexpr EAutomationTestFlags FlowFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FEFPRunWorld : FEFPTestWorld
	{
		AEFPGameMode* Mode = nullptr;

		FEFPRunWorld()
		{
			Stage->ClearStage();
			Stage->Destroy();
			Mode = World->SpawnActor<AEFPGameMode>();
			Stage = Mode->GetStage();
			// (as 무대 류, the kick: each character keeps her own weapon since 2026-12-03 and character 0 is 할머니, the katana)
			Mode->PlayAs(EFPAssets::FindCharacter(TEXT("RyuPerf")));
			Mode->GetTrooper()->bDriveCamera = true;
		}

		/** Every target still standing beaten where it stands (a kill each); the stage then clears. */
		void KillAll()
		{
			for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(Stage->GetBodies()))
				if (AEFPTarget* T = Cast<AEFPTarget>(B); T && !T->IsBroken()) T->ApplyDamage(1.0e6f, FVector::ForwardVector);
		}
	};
}

// ----- The rules -----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthCoins, "EFP.Growth.Rules.KillsPayByKindTimesTheGauge", RuleFlags)
bool FEFPGrowthCoins::RunTest(const FString&)
{
	using namespace EFPGrowth;
	TestEqual(TEXT("grunt"), KillCoins(ETargetKind::Grunt), 5);
	TestEqual(TEXT("exposed"), KillCoins(ETargetKind::Exposed), 5);
	TestEqual(TEXT("armored"), KillCoins(ETargetKind::Armored), 8);
	TestEqual(TEXT("big"), KillCoins(ETargetKind::Big), 15);
	TestEqual(TEXT("boss weak point"), KillCoins(ETargetKind::WeakPoint), 30);
	TestEqual(TEXT("Normal ×1"), Scaled(5, 1.f), 5);
	TestEqual(TEXT("Good: 6.25 -> 6"), Scaled(5, 1.25f), 6);
	TestEqual(TEXT("Good: 12.5 -> 13 (half up)"), Scaled(10, 1.25f), 13);
	TestEqual(TEXT("Perfect: 7.5 -> 8"), Scaled(5, 1.5f), 8);
	TestEqual(TEXT("Perfect: 22.5 -> 23"), Scaled(15, 1.5f), 23);
	TestEqual(TEXT("Good: 37.5 -> 38"), Scaled(30, 1.25f), 38);
	TestEqual(TEXT("clear with none left"), ClearCoins(0), 30);
	TestEqual(TEXT("clear with two left"), ClearCoins(2), 70);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthSettle, "EFP.Growth.Rules.AClearPaysItsBaseItsKillsAndItsSortiesLeft", RuleFlags)
bool FEFPGrowthSettle::RunTest(const FString&)
{
	FEFPRun R;
	R.BeginStage();
	TestEqual(TEXT("a grunt at Normal"), R.Kill(ETargetKind::Grunt, 1.f), 5);
	TestEqual(TEXT("an exposed one at Perfect"), R.Kill(ETargetKind::Exposed, 1.5f), 8);
	TestEqual(TEXT("...by a direct blow"), R.ExposedDirect(1.5f), 15);
	TestEqual(TEXT("a big one at Good"), R.Kill(ETargetKind::Big, 1.25f), 19);
	TestEqual(TEXT("not paid yet"), R.Coins, 0);
	const FEFPRun::FPayout P = R.Settle(1);
	TestEqual(TEXT("base"), P.Base, 30);
	TestEqual(TEXT("kills"), P.Kills, 5 + 8 + 15 + 19);
	TestEqual(TEXT("a sortie left"), P.ForAttempts, 20);
	TestEqual(TEXT("paid"), R.Coins, 30 + 47 + 20);
	TestEqual(TEXT("the stage's kill coins are spent"), R.StageKillCoins, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthStats, "EFP.Growth.Rules.LevelsGrowEachWeaponsNature", RuleFlags)
bool FEFPGrowthStats::RunTest(const FString&)
{
	// +0 is the game as tuned; a level grows the kick wide and shoving, the katana deep and (a little) long (the user, 11-27)
	const FEFPWeaponStats& B = FEFPWeaponStats::Base();
	TestNearlyEqual(TEXT("kick power at +0"), B.KickPower, 100.f, 1e-3f);
	TestNearlyEqual(TEXT("shock at +0"), B.ShockRadius, 4.f, 1e-4f);
	TestNearlyEqual(TEXT("contact at +0"), B.KickRadius, 0.6f, 1e-4f);
	TestTrue(TEXT("budget at +0: 3 / 4 / 5"), B.KatanaCutBudget[0] == 3 && B.KatanaCutBudget[1] == 4 && B.KatanaCutBudget[2] == 5);
	TestNearlyEqual(TEXT("blade at +0"), B.KatanaBladeLength, 6.f, 1e-4f);
	const FEFPWeaponStats Top = FEFPWeaponStats::Make(10, 10);
	TestNearlyEqual(TEXT("kick power +10: 150"), Top.KickPower, 150.f, 1e-3f);
	TestNearlyEqual(TEXT("shockwave +10: 6 m"), Top.ShockRadius, 6.f, 1e-4f);
	TestNearlyEqual(TEXT("kick contact +10: 0.72 m"), Top.KickRadius, 0.72f, 1e-4f);
	TestNearlyEqual(TEXT("push +10: x1.5"), Top.KickPush, 1.5f, 1e-4f);
	TestNearlyEqual(TEXT("cut depth +10: 9 m"), Top.KatanaCutDepth, 9.f, 1e-4f);
	TestNearlyEqual(TEXT("blade +10: 7.2 m"), Top.KatanaBladeLength, 7.2f, 1e-4f);
	TestTrue(TEXT("budget +10: 6 / 7 / 8"), Top.KatanaCutBudget[0] == 6 && Top.KatanaCutBudget[1] == 7 && Top.KatanaCutBudget[2] == 8);
	TestEqual(TEXT("budget +2 unchanged"), FEFPWeaponStats::Make(0, 2).KatanaBudget(EGaugeGrade::Normal), 3);
	TestEqual(TEXT("budget +3: one more"), FEFPWeaponStats::Make(0, 3).KatanaBudget(EGaugeGrade::Normal), 4);
	TestEqual(TEXT("budget +6: two"), FEFPWeaponStats::Make(0, 6).KatanaBudget(EGaugeGrade::Perfect), 7);
	// the effects look as tuned at +8, a little smaller below (what shows a reach follows the reach)
	TestNearlyEqual(TEXT("effects as tuned at +8"), FEFPWeaponStats::Make(8, 8).KickFx, 1.f, 1e-4f);
	TestTrue(TEXT("...smaller at +0"), B.KickFx < 0.8f && B.KatanaFx < 0.8f);
	const FEFPWeaponStats Five = FEFPWeaponStats::Make(5, 0);
	TestNearlyEqual(TEXT("kick +5: power x1.25"), Five.KickPower, 125.f, 1e-3f);
	TestNearlyEqual(TEXT("kick +5: shockwave x1.25"), Five.ShockRadius, 5.f, 1e-4f);
	TestNearlyEqual(TEXT("the katana untouched by the kick's level"), Five.KatanaBladeLength, 6.f, 1e-4f);
	TestNearlyEqual(TEXT("Perfect kick +5"), Five.KickPowerFor(EGaugeGrade::Perfect), 187.5f, 1e-3f);
	// RyuPerf's growth: the katana 1.5 times, the kick not
	const FEFPWeaponStats Grown = FEFPWeaponStats::Make(0, 0, EFPGrowth::GrowScale(0));
	TestNearlyEqual(TEXT("blade x1.5"), Grown.KatanaBladeLength, 9.f, 1e-4f);
	TestNearlyEqual(TEXT("depth x1.5"), Grown.KatanaCutDepth, 9.f, 1e-4f);
	TestNearlyEqual(TEXT("the sword drawn x1.5"), Grown.KatanaSize, 1.5f, 1e-4f);
	TestNearlyEqual(TEXT("the kick is not grown"), Grown.KickRadius, 0.6f, 1e-4f);
	// A kick breaks stone only past KickStoneDurability: never at +0 (100 x 1.5 x 1.5 = 225), from +2 high and Perfect
	const FEFPTuning& T = FEFPTuning::Get();
	const float MaxAt0 = T.KickBasePower * T.PowerMultipliers[2] * T.AltitudeMaxMultiplier;
	TestTrue(TEXT("no +0 kick breaks stone"), MaxAt0 < T.KickStoneDurability);
	TestTrue(TEXT("a +2 Perfect one from up high does"), FEFPWeaponStats::Make(2, 0).KickPowerFor(EGaugeGrade::Perfect) * T.AltitudeMaxMultiplier >= T.KickStoneDurability);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthTable, "EFP.Growth.Rules.TheUpgradeTable", RuleFlags)
bool FEFPGrowthTable::RunTest(const FString&)
{
	using namespace EFPGrowth;
	const float Chance[10] = { 1.f, 0.8f, 0.65f, 0.5f, 0.4f, 0.3f, 0.22f, 0.15f, 0.1f, 0.05f }; // (much harder, 2026-12-01)
	const int32 Cost[10] = { 20, 25, 30, 40, 50, 60, 75, 90, 110, 130 };
	const int32 Sure[10] = { 20, 40, 70, 160, 220, 270, 320, 360, 400, 430 };
	TestEqual(TEXT("ten levels"), MaxLevel(), 10);
	for (int32 L = 0; L < 10; L++)
	{
		TestNearlyEqual(*FString::Printf(TEXT("+%d chance"), L + 1), StepChance(L), Chance[L], 1e-5f);
		TestEqual(*FString::Printf(TEXT("+%d cost"), L + 1), StepCost(L, false), Cost[L]);
		TestEqual(*FString::Printf(TEXT("+%d sure cost"), L + 1), StepCost(L, true), Sure[L]);
	}
	TestEqual(TEXT("nothing past +10"), StepCost(10, false), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthUpgrade, "EFP.Growth.Rules.UpgradeTakesOrFailsAndDropsALevel", RuleFlags)
bool FEFPGrowthUpgrade::RunTest(const FString&)
{
	FEFPRun R;
	R.Coins = 1000;
	TestEqual(TEXT("+1 is sure even on the worst roll"), (int32)R.Upgrade(EEFPWeapon::Kick, false, 0.999f), (int32)EEFPUpgradeResult::Success);
	TestEqual(TEXT("+2 takes under 0.8"), (int32)R.Upgrade(EEFPWeapon::Kick, false, 0.79f), (int32)EEFPUpgradeResult::Success);
	TestTrue(TEXT("at +2, 45 spent"), R.Level(EEFPWeapon::Kick) == 2 && R.Coins == 955);
	TestEqual(TEXT("+3 fails over 0.65"), (int32)R.Upgrade(EEFPWeapon::Kick, false, 0.66f), (int32)EEFPUpgradeResult::Failed);
	TestTrue(TEXT("a failure drops a level and keeps the coins"), R.Level(EEFPWeapon::Kick) == 1 && R.Coins == 925);
	TestEqual(TEXT("sure at +1 -> +2"), (int32)R.Upgrade(EEFPWeapon::Kick, true, 0.999f), (int32)EEFPUpgradeResult::Success);
	TestEqual(TEXT("sure at +2 -> +3 always takes"), (int32)R.Upgrade(EEFPWeapon::Kick, true, 0.999f), (int32)EEFPUpgradeResult::Success);
	TestTrue(TEXT("at +3, 40 + 70 more"), R.Level(EEFPWeapon::Kick) == 3 && R.Coins == 815);
	TestEqual(TEXT("+4 under its chance takes"), (int32)R.Upgrade(EEFPWeapon::Kick, false, 0.49f), (int32)EEFPUpgradeResult::Success);
	// levels are per weapon (the katana is had from the start, 2026-12-01)
	TestFalse(TEXT("the katana is had already"), R.Grant(EEFPWeapon::Katana));
	R.Upgrade(EEFPWeapon::Katana, true, 0.f);
	TestTrue(TEXT("each its own level"), R.Level(EEFPWeapon::Katana) == 1 && R.Level(EEFPWeapon::Kick) == 4);
	R.Coins = 10;
	TestEqual(TEXT("too few coins"), (int32)R.Upgrade(EEFPWeapon::Kick, false, 0.f), (int32)EEFPUpgradeResult::NoCoins);
	TestEqual(TEXT("and nothing taken"), R.Coins, 10);
	R.Levels[0] = 10;
	R.Coins = 5000;
	TestEqual(TEXT("+10 is the top"), (int32)R.Upgrade(EEFPWeapon::Kick, true, 0.f), (int32)EEFPUpgradeResult::Maxed);
	// a failure at +1... can't happen (100%); at 0 nothing to drop below
	FEFPRun Z;
	Z.Coins = 100;
	TestTrue(TEXT("+1 at 100%"), Z.Upgrade(EEFPWeapon::Kick, false, 1.f - 1e-6f) == EEFPUpgradeResult::Success);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthWeapons, "EFP.Growth.Rules.TheKickFirstThenTheKatana", RuleFlags)
bool FEFPGrowthWeapons::RunTest(const FString&)
{
	FEFPRun R;
	// (The name is the old rule's. Since 2026-12-01 both are had from 1-1.)
	TestTrue(TEXT("the kick and the katana to start with"), R.Has(EEFPWeapon::Kick) && R.Has(EEFPWeapon::Katana) && R.NumOwned() == 2);
	EEFPWeapon W = EEFPWeapon::Kick;
	TestFalse(TEXT("no weapon left for a clear to give"), R.NextWeapon(W));
	// (2026-12-03: the game keeps one, the character's - FEFPRun::OnlyWeapon)
	{
		FEFPRun One;
		One.OnlyWeapon(EEFPWeapon::Katana);
		TestTrue(TEXT("only the katana"), One.Has(EEFPWeapon::Katana) && !One.Has(EEFPWeapon::Kick) && One.NumOwned() == 1);
	}
	R.Coins = 99;
	R.Levels[1] = 4;
	R.Reset();
	TestTrue(TEXT("a new run loses the coins and levels, not the katana"), R.Coins == 0 && R.Has(EEFPWeapon::Katana) && R.Level(EEFPWeapon::Katana) == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthRewards, "EFP.Growth.Rules.TheBossPickOfThree", RuleFlags)
bool FEFPGrowthRewards::RunTest(const FString&)
{
	FEFPRun R;
	TestEqual(TEXT("three sorties"), R.Attempts(), 3);
	TestTrue(TEXT("출격 횟수 +1"), R.TakeReward(EEFPBossReward::Attempt, EEFPWeapon::Kick) && R.Attempts() == 4);
	TestTrue(TEXT("능력 강화 +1"), R.TakeReward(EEFPBossReward::Ability, EEFPWeapon::Kick) && R.AbilityLevel == 1);
	TestTrue(TEXT("무기 강화 +1 on the kick, no coins"), R.TakeReward(EEFPBossReward::Weapon, EEFPWeapon::Kick) && R.Level(EEFPWeapon::Kick) == 1 && R.Coins == 0);
	R.Levels[0] = 10;
	TestFalse(TEXT("not past +10"), R.CanTakeReward(EEFPBossReward::Weapon, EEFPWeapon::Kick));
	R.BeginStage();
	TestEqual(TEXT("the sortie lasts the run"), R.Attempts(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthAbilities, "EFP.Growth.Rules.TheCharacterAbilities", RuleFlags)
bool FEFPGrowthAbilities::RunTest(const FString&)
{
	using namespace EFPGrowth;
	TestEqual(TEXT("Grandma slows time"), (int32)AbilityOf(TEXT("Grandma")), (int32)EEFPAbility::SlowTime);
	TestEqual(TEXT("RyuPerf grows the weapon"), (int32)AbilityOf(TEXT("RyuPerf")), (int32)EEFPAbility::GrowWeapon);
	TestEqual(TEXT("Ryu has none"), (int32)AbilityOf(TEXT("Ryu")), (int32)EEFPAbility::None);
	TestNearlyEqual(TEXT("2.5 s"), SlowTime(0), 2.5f, 1e-5f);
	TestNearlyEqual(TEXT("+0.5 s a level"), SlowTime(2), 3.5f, 1e-5f);
	TestNearlyEqual(TEXT("30 %"), FEFPTuning::Get().AbilitySlowScale, 0.3f, 1e-5f);
	TestNearlyEqual(TEXT("×1.5"), GrowScale(0), 1.5f, 1e-5f);
	TestNearlyEqual(TEXT("+0.25 a level"), GrowScale(1), 1.75f, 1e-5f);
	FEFPRun R;
	R.bAbilityUsed = true;
	R.BeginStage();
	TestFalse(TEXT("back each stage"), R.bAbilityUsed);
	return true;
}

// ----- In the game -----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthClear, "EFP.Growth.Flow.AClearPaysGivesTheKatanaAndTheAnvilSpends", FlowFlags)
bool FEFPGrowthClear::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPRunWorld W;
	AEFPGameMode& M = *W.Mode;
	W.Step(0.6f);
	TestEqual(TEXT("a run starts on 1-1"), M.GetStageIndex(), 0);
	// (2026-12-03, the user: each character keeps her own weapon - 무대 류 the kick, nothing to pick)
	TestTrue(TEXT("her own weapon only"), M.GetRun().NumOwned() == 1 && M.GetRun().Has(EEFPWeapon::Kick) && !M.HasWeaponSelect());
	TestEqual(TEXT("in hand"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Kick);
	const int32 Targets = W.Stage->RemainingTargets();
	W.KillAll();
	if (!TestTrue(TEXT("the result"), W.StepUntil(T.FinishSlowmoDuration + 3.f, [&] { return M.GetFlowState() == EEFPFlowState::Result; }))) return false;
	TestTrue(TEXT("cleared"), M.IsCleared() && M.GetResult() == AEFPGameMode::EResult::StageClear);
	const FEFPRun::FPayout& P = M.GetPayout();
	TestEqual(TEXT("base"), P.Base, 30);
	TestEqual(TEXT("1-1's grunts at Normal"), P.Kills, Targets * 5);
	TestEqual(TEXT("three sorties left"), P.ForAttempts, 3 * 20);
	TestEqual(TEXT("held"), M.GetRun().Coins, P.Total());
	EEFPWeapon Got = EEFPWeapon::Kick;
	TestTrue(TEXT("no weapon from a clear"), !M.GotWeapon(Got) && !M.GetRun().Has(EEFPWeapon::Katana));
	TestFalse(TEXT("no boss: no pick"), M.IsRewardPending());

	// 강화: the camera to the deck, the anvil pops in
	M.EnterUpgrade();
	if (!TestEqual(TEXT("the upgrade screen"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Upgrade)) return false;
	if (!TestNotNull(TEXT("the anvil and its NPC's spot"), M.GetForge())) return false;
	TestEqual(TEXT("the deck camera"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::Forge);
	W.Step(1.f);
	TestNearlyEqual(TEXT("popped in"), M.GetForge()->GetPopDone(), 1.f, 1e-3f);
	TestTrue(TEXT("on the deck, near the trooper"), FVector::Dist(M.GetForge()->GetAnvil()->GetComponentLocation(), M.GetTrooper()->GetFeet()) < 5.0 * EFP::M);
	const int32 Coins = M.GetRun().Coins;
	M.ForceUpgradeRoll(0.999f);
	TestEqual(TEXT("+1 takes"), (int32)M.Upgrade(false), (int32)EEFPUpgradeResult::Success);
	TestNearlyEqual(TEXT("the trooper's kick is stronger"), M.GetTrooper()->GetWeaponStats().KickPower, 105.f, 1e-3f);
	TestNearlyEqual(TEXT("...and its shockwave wider"), M.GetTrooper()->GetWeaponStats().ShockRadius, 4.2f, 1e-4f);
	M.PickUpgradeWeapon(EEFPWeapon::Katana);
	TestEqual(TEXT("no katana to pick: the kick stays on the anvil"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Kick);
	TestEqual(TEXT("sure +2"), (int32)M.Upgrade(true), (int32)EEFPUpgradeResult::Success);
	M.ForceUpgradeRoll(0.97f);
	TestEqual(TEXT("+3 fails on a bad roll"), (int32)M.Upgrade(false), (int32)EEFPUpgradeResult::Failed);
	TestEqual(TEXT("down a level"), M.GetRun().Level(EEFPWeapon::Kick), 1);
	TestEqual(TEXT("coins spent: 20 + 40 + 30"), M.GetRun().Coins, Coins - 90);
	TestNearlyEqual(TEXT("the trooper follows the drop"), M.GetTrooper()->GetWeaponStats().KickPower, 105.f, 1e-3f);

	// on: the next stage keeps it all
	M.NextStage();
	TestEqual(TEXT("1-2"), M.GetStageIndex(), 1);
	TestTrue(TEXT("kept"), M.GetRun().Coins == Coins - 90 && M.GetRun().Level(EEFPWeapon::Kick) == 1);
	TestNull(TEXT("the anvil gone"), M.GetForge());
	TestFalse(TEXT("still nothing to pick"), M.HasWeaponSelect());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthRunEnds, "EFP.Growth.Flow.SortiesRunOutTheRunStartsAgain", FlowFlags)
bool FEFPGrowthRunEnds::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPRunWorld W;
	AEFPGameMode& M = *W.Mode;
	// A run part way along with 할머니 (her katana, 2026-12-03): the katana +3, coins; on 1-2 with one sortie (so one miss ends it)
	M.PlayAs(EFPAssets::FindCharacter(TEXT("Grandma")));
	FEFPRun& R = M.EditRun();
	R.Levels[1] = 3;
	R.Coins = 250;
	R.BonusAttempts = 1 - T.SoloAttempts;
	M.LoadStage(1, true);
	TestEqual(TEXT("one sortie"), M.GetAttemptsLeft(), 1);
	M.GetTrooper()->DebugKickFrom(M.GetStage()->GetActorLocation() + FVector(-150.0 * EFP::M, 0, 10.0 * EFP::M), FVector(0, 1, -0.2).GetSafeNormal(), EGaugeGrade::Normal, 1.f);
	if (!TestTrue(TEXT("the result"), W.StepUntil(T.KickMaxDuration + T.SettleTimeout + 2.f, [&] { return M.GetFlowState() == EEFPFlowState::Result; }))) return false;
	TestTrue(TEXT("the run failed"), !M.IsCleared() && M.GetResult() == AEFPGameMode::EResult::RunFailed && M.IsRunOver());
	M.NextStage(); // Enter: from the start
	TestEqual(TEXT("1-1 again"), M.GetStageIndex(), 0);
	TestTrue(TEXT("coins and levels lost"), M.GetRun().Coins == 0 && M.GetRun().Has(EEFPWeapon::Katana) && M.GetRun().Level(EEFPWeapon::Katana) == 0);
	TestEqual(TEXT("three sorties again"), M.GetAttemptsLeft(), T.SoloAttempts);
	TestNearlyEqual(TEXT("the trooper's weapons back to the start"), M.GetTrooper()->GetWeaponStats().KatanaBladeLength, FEFPWeaponStats::Base().KatanaBladeLength, 1e-4f);
	return true;
}

// The kick's aura (the user, 2026-11-27: the aura only): while the kick is in hand at a level the body carries the
// glow's stencil bit (M_EFP_BodyGlow tints the body and draws a thin rim round that outline), and not at +0.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthKickGlow, "EFP.Growth.Flow.TheKickGlowsRoundTheBodyAtALevel", FlowFlags)
bool FEFPGrowthKickGlow::RunTest(const FString&)
{
	FEFPRunWorld W;
	AEFPGameMode& M = *W.Mode;
	UEFPWeaponAura* Aura = M.GetTrooper()->GetAura();
	if (!TestNotNull(TEXT("the aura"), Aura)) return false;
	auto At = [&](int32 Level)
	{
		M.EditRun().Levels[0] = Level;
		M.ApplyRun();
		int32 N = 0;
		W.StepUntil(0.5f, [&] { return ++N > 5; });
	};
	auto Bit = [&] { return (M.GetTrooper()->GetModel()->CustomDepthStencilValue & EFP::GlowStencil) != 0; };
	At(0);
	TestFalse(TEXT("+0: no glow"), Aura->IsBodyGlowOn() || Bit());
	At(4);
	TestTrue(TEXT("+4: glowing"), Aura->IsBodyGlowOn() && Bit());
	TestTrue(TEXT("...the character's own stencil bits kept"), (M.GetTrooper()->GetModel()->CustomDepthStencilValue & EFP::PlayerStencil) != 0);
	At(0);
	TestFalse(TEXT("back to +0: gone"), Aura->IsBodyGlowOn() || Bit());
	return true;
}

// The attack effects' point colours follow the weapon's 강화 colours (the user, 2026-11-27), at the effect's own
// brightness; +0 keeps the effect's own colour; an even level's second colour where there is a second place.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthAttackColour, "EFP.Growth.Rules.AttackColoursFollowTheLevel", RuleFlags)
bool FEFPGrowthAttackColour::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const FLinearColor Red = T.KatanaTrailTint;
	TestTrue(TEXT("+0: its own"), AEFPPlayer::AttackColourAt(Red, 0, 0).Equals(Red));
	const FLinearColor G = AEFPPlayer::AttackColourAt(Red, 1, 0);
	TestTrue(TEXT("+1 green"), G.G > G.R && G.G > G.B);
	TestTrue(TEXT("...as bright as it was"), FMath::IsNearlyEqual(FMath::Max3(G.R, G.G, G.B), FMath::Max3(Red.R, Red.G, Red.B), 0.01f));
	const FLinearColor B4 = AEFPPlayer::AttackColourAt(Red, 4, 0), P4 = AEFPPlayer::AttackColourAt(Red, 4, 1);
	TestTrue(TEXT("+4: blue first, purple second"), B4.B > B4.R && P4.R > B4.R);
	const FLinearColor Y = AEFPPlayer::AttackColourAt(Red, 10, 0);
	TestTrue(TEXT("+10 yellow"), Y.R > Y.B && Y.G > Y.B);
	return true;
}

// ...and it grows with the level (the user, 2026-11-27: thickness and the rest by +1..+10, showier going up, the
// wavering only from the middle levels on): never smaller a level up, a calm still band at +1, wavering at +10.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthKickGlowGrows, "EFP.Growth.Rules.TheKickAuraGrowsWithTheLevel", RuleFlags)
bool FEFPGrowthKickGlowGrows::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	for (int32 I = 1; I < 10; ++I)
	{
		TestTrue(FString::Printf(TEXT("+%d no thinner than +%d"), I + 1, I), T.AuraGlowRadiusAt[I] >= T.AuraGlowRadiusAt[I - 1]);
		TestTrue(FString::Printf(TEXT("+%d reaches no lower"), I + 1), T.AuraGlowUpAt[I] >= T.AuraGlowUpAt[I - 1]);
		TestTrue(FString::Printf(TEXT("+%d no dimmer"), I + 1), T.AuraGlowIntensityAt[I] >= T.AuraGlowIntensityAt[I - 1]);
		TestTrue(FString::Printf(TEXT("+%d wavers no less"), I + 1), T.AuraGlowWaverAt[I] >= T.AuraGlowWaverAt[I - 1]);
	}
	TestTrue(TEXT("+10 wider, higher and brighter than +1"), T.AuraGlowRadiusAt[9] > T.AuraGlowRadiusAt[0]
		&& T.AuraGlowUpAt[9] > T.AuraGlowUpAt[0] && T.AuraGlowIntensityAt[9] > T.AuraGlowIntensityAt[0]);
	TestTrue(TEXT("+1 calm"), T.AuraGlowWaverAt[0] == 0.f && T.AuraGlowRiseSpeedAt[0] == 0.f);
	TestTrue(TEXT("+10 wavers and flows"), T.AuraGlowWaverAt[9] > 0.f && T.AuraGlowRiseSpeedAt[9] > 0.f);
	// (the user, 11-27: two colours inside and out; in flight it must not hide the aim - thinner, dimmer, nothing tinted)
	TestEqual(TEXT("two colours: the first inside, the second out"), T.AuraGlowSplit, 0.f);
	TestTrue(TEXT("in flight: thinner, the view less tinted"), T.AuraGlowFlightWidth < 1.f && T.AuraGlowFlightTint < T.AuraGlowTint);
	// (...but still there - the user, 11-27: it vanished once the run started): a few pixels at least, a dark rim
	TestTrue(TEXT("in flight: never under a few pixels at 720p"), (T.AuraGlowFlightMinScreen + T.AuraGlowFlightMinPerLevel) * 720.f >= 4.f);
	TestTrue(TEXT("in flight: a dark rim for bright ground"), T.AuraGlowFlightEdge > 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthBoss, "EFP.Growth.Flow.ABossOffersOneOfThreeBeforeGoingOn", FlowFlags)
bool FEFPGrowthBoss::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPRunWorld W;
	AEFPGameMode& M = *W.Mode;
	M.LoadStage(4, true); // 1-5, the Demon Bull
	W.Step(0.5f);
	W.KillAll();
	if (!TestTrue(TEXT("the result"), W.StepUntil(T.FinishSlowmoDuration + 3.f, [&] { return M.GetFlowState() == EEFPFlowState::Result; }))) return false;
	TestTrue(TEXT("cleared"), M.IsCleared());
	TestEqual(TEXT("its two weak points pay 30 each"), M.GetPayout().Kills, 60);
	TestTrue(TEXT("the pick waits"), M.IsRewardPending());
	TestFalse(TEXT("no 강화 before it"), M.CanUpgradeNow());
	M.NextStage();
	TestEqual(TEXT("nor going on"), M.GetStageIndex(), 4);
	M.ChooseReward(EEFPBossReward::Attempt);
	TestFalse(TEXT("taken"), M.IsRewardPending());
	TestEqual(TEXT("four sorties a stage now"), M.GetRun().Attempts(), T.SoloAttempts + 1);
	// 1-5 no longer ends the run (2026-12-03, the user: on to 1-10 after it): a stage clear, then 1-6
	TestTrue(TEXT("not the last stage"), !M.IsLastStage() && M.GetResult() == AEFPGameMode::EResult::StageClear && !M.IsRunOver());
	M.NextStage();
	TestEqual(TEXT("on to 1-6"), M.GetStageIndex(), 5);
	// 1-10 ends it, an ordinary stage: nothing to upgrade for, Enter starts a new run
	M.LoadStage(9, true);
	W.Step(0.5f);
	W.KillAll();
	W.KillAll(); // (the big one under the gate takes two blows)
	if (!TestTrue(TEXT("1-10's result"), W.StepUntil(T.FinishSlowmoDuration + 3.f, [&] { return M.GetFlowState() == EEFPFlowState::Result; }))) return false;
	TestTrue(TEXT("the run is cleared"), M.IsLastStage() && M.GetResult() == AEFPGameMode::EResult::RunCleared && M.IsRunOver());
	TestFalse(TEXT("no pick after an ordinary stage"), M.IsRewardPending());
	TestFalse(TEXT("no 강화 after the last"), M.CanUpgradeNow());
	M.NextStage();
	TestEqual(TEXT("1-1 again"), M.GetStageIndex(), 0);
	TestEqual(TEXT("a new run: three sorties"), M.GetAttemptsLeft(), T.SoloAttempts);

	// once more, the weapon card: straight onto her own weapon (2026-12-03: no weapon to pick)
	M.LoadStage(4, true);
	W.Step(0.5f);
	W.KillAll();
	if (!TestTrue(TEXT("the result again"), W.StepUntil(T.FinishSlowmoDuration + 3.f, [&] { return M.GetFlowState() == EEFPFlowState::Result; }))) return false;
	M.ChooseReward(EEFPBossReward::Weapon);
	TestTrue(TEXT("the kick +1 for nothing"), !M.IsRewardPending() && M.GetRun().Level(EEFPWeapon::Kick) == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthAbilityOnce, "EFP.Growth.Flow.TheAbilityIsOnceAStageInTheGlide", FlowFlags)
bool FEFPGrowthAbilityOnce::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPRunWorld W;
	AEFPGameMode& M = *W.Mode;
	if (!EFPGrowth::bAbilitiesOn)
	{
		// Taken out for now (2026-12-01): nobody has one, E does nothing in the glide, the boss's card can't be picked.
		TestEqual(TEXT("no ability in the game"), (int32)M.GetAbility(), (int32)EEFPAbility::None);
		M.RestartStage();
		W.Step(0.25f);
		M.ConfirmSortie();
		if (!TestTrue(TEXT("on the rail"), W.StepUntil(2.f, [&] { return M.GetFlowState() == EEFPFlowState::Ready && M.GetTrooper()->IsGaugeActive(); }))) return false;
		W.Step(0.2f);
		M.GetTrooper()->DebugPressGauge(0.5f);
		if (!TestTrue(TEXT("gliding"), W.StepUntil(6.f, [&] { return M.GetTrooper()->GetState() == EEFPPlayerState::Gliding; }))) return false;
		TestFalse(TEXT("nothing to use in the glide"), M.CanUseAbility());
		M.UseAbility();
		TestFalse(TEXT("E does nothing"), M.GetRun().bAbilityUsed || M.IsAbilityActive());
		return true;
	}
	if (!TestEqual(TEXT("Grandma plays (the first character)"), (int32)M.GetAbility(), (int32)EEFPAbility::SlowTime)) return false;
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
	M.RestartStage();
	W.Step(0.25f);
	TestFalse(TEXT("not on the train"), M.CanUseAbility());
	M.ConfirmSortie();
	if (!TestTrue(TEXT("on the rail"), W.StepUntil(2.f, [&] { return M.GetFlowState() == EEFPFlowState::Ready && M.GetTrooper()->IsGaugeActive(); }))) return false;
	W.Step(0.2f);
	M.GetTrooper()->DebugPressGauge(0.5f);
	if (!TestTrue(TEXT("gliding"), W.StepUntil(6.f, [&] { return M.GetTrooper()->GetState() == EEFPPlayerState::Gliding; }))) return false;
	TestTrue(TEXT("now it can"), M.CanUseAbility());
	M.UseAbility();
	TestTrue(TEXT("time slows"), Time && Time->IsAbilitySlowActive() && FMath::IsNearlyEqual(Time->CurrentScale(), T.AbilitySlowScale));
	TestTrue(TEXT("used"), M.GetRun().bAbilityUsed && M.IsAbilityActive() && !M.CanUseAbility());
	// still steered in it: the glide goes on taking input (A held turns it)
	const FVector Before = M.GetTrooper()->GetHeading();
	M.GetTrooper()->SetSteer(FVector2D(1.f, 0.f));
	W.Step(0.5f);
	M.GetTrooper()->SetSteer(FVector2D::ZeroVector);
	TestTrue(TEXT("still steered"), (M.GetTrooper()->GetHeading() - Before).Size() > 1e-3);
	// over after 2.5 s (real)
	TestTrue(TEXT("and over"), W.StepUntil(4.f, [&] { return !Time->IsAbilitySlowActive(); }));
	TestNearlyEqual(TEXT("time back"), Time->CurrentScale(), 1.f, 1e-4f);
	// the next attempt: still spent this stage
	M.RestartStage();
	TestFalse(TEXT("back for a new stage"), M.GetRun().bAbilityUsed);
	return true;
}

// The 강화 aura (the user's table, 2026-11-26): +2/+4/+6/+8/+10 wear V1_01..V5_01 of the new pack, the odd levels
// colour only (the next level's look, no sparks/trail/smoke); +10 glowing yellow (11-27, no longer V3_10's look); the
// pack systems' own parameters read off the assets.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGrowthAuraTable, "EFP.Growth.Rules.EvenLevelsWearThePickedPackSystems", RuleFlags)
bool FEFPGrowthAuraTable::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const TCHAR* Picked[5] = { TEXT("NS_StylizedWeapon_V1_01"), TEXT("NS_StylizedWeapon_V2_01"), TEXT("NS_StylizedWeapon_V3_01"),
		TEXT("NS_StylizedWeapon_V4_01"), TEXT("NS_StylizedWeapon_V5_01") };
	for (int32 L = 1; L <= 10; L++)
	{
		if (L % 2)
		{
			// colour only: no system of its own, the next level's for its colour
			TestTrue(FString::Printf(TEXT("+%d: no system of its own"), L), T.AuraSystem[L - 1].IsEmpty());
			bool bTint = false;
			const UNiagaraSystem* Next = UEFPWeaponAura::SystemFor(L, bTint);
			TestTrue(FString::Printf(TEXT("+%d: the next level's, colour only"), L), bTint && Next && Next->GetName() == Picked[L / 2]);
			TestTrue(FString::Printf(TEXT("+%d: one colour"), L), T.AuraColour1[L - 1].Equals(T.AuraColour2[L - 1]));
			continue;
		}
		const UNiagaraSystem* S = LoadObject<UNiagaraSystem>(nullptr, *T.AuraSystem[L - 1]);
		TestNotNull(FString::Printf(TEXT("+%d's system is there"), L), S);
		if (S) TestEqual(FString::Printf(TEXT("+%d wears"), L), S->GetName(), FString(Picked[L / 2 - 1]));
		TestNotNull(FString::Printf(TEXT("+%d's overlay read off it"), L), UEFPWeaponAura::SystemObject(S, TEXT("02 - Material -> Weapon Overlay")));
	}
	TestTrue(TEXT("+10 in its own system's look"), T.AuraLookFrom[9].IsEmpty());
	const FLinearColor Y = T.AuraColour1[9];
	TestTrue(TEXT("+10 yellow, one colour"), Y.Equals(T.AuraColour2[9]) && Y.R > 0.9f && Y.G > 0.65f && Y.B < 0.3f);
	TestTrue(TEXT("...clear of +9's orange"), Y.G - T.AuraColour1[8].G > 0.3f);
	FLinearColor Tint;
	const UNiagaraSystem* Pack = LoadObject<UNiagaraSystem>(nullptr, *T.AuraSystem[9]);
	TestTrue(TEXT("a tint read off a pack system"), UEFPWeaponAura::SystemColour(Pack, TEXT("03 - Color -> Overlay"), Tint));
	TestNotNull(TEXT("the katana stood up"), LoadObject<UStaticMesh>(nullptr, *T.AuraKatanaUpMesh));
	return true;
}

#endif
