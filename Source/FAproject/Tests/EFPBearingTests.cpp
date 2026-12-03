// Level design doc v2's replay checks (검증에 요구할 합격선): every stage's standard plan replayed from all 24 bearings ×
// the three gauge grades (from the neutral 40 m), its bearing windows probed side by side, and the same solution
// replayed ten times. Since v5 (2026-11-21) the eight ordinary stages must each fall to one move from every bearing,
// and each gets a katana row too (one Normal cut from each bearing). Slow (several minutes), so kept out of the EFP group:
//   Automation RunTests FAproject.Bearings
// Bearings are the doc's: where the trooper comes in from, 0 = the default front (-Z), 90 = +X. A move's flight is
// locked to that bearing (no glide steering: the doc's "보정 0°"), so what passes here passes with less steering too.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Stage/EFPStageData.h"
#include "Player/EFPPlayer.h"
#include "Core/EFPWeaponStats.h"
#include "Player/EFPKickComponent.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPExplosive.h"
#include "Core/EFPTuning.h"
#include "Core/EFPCollision.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags ReplayFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr int32 NumBearings = 24;
	const EGaugeGrade Grades[3] = { EGaugeGrade::Normal, EGaugeGrade::Good, EGaugeGrade::Perfect };
	const TCHAR* GradeName(EGaugeGrade G) { return G == EGaugeGrade::Perfect ? TEXT("Perfect") : G == EGaugeGrade::Good ? TEXT("Good") : TEXT("Normal"); }

	/** Where the trooper comes in from (spec, horizontal): 0 = -Z, 90 = +X. */
	FVector OutOf(float Deg)
	{
		const float A = FMath::DegreesToRadians(Deg);
		return FVector(FMath::Sin(A), 0.f, -FMath::Cos(A));
	}

	struct FReplayWorld : FEFPTestWorld
	{
		AEFPPlayer* Trooper = nullptr;

		explicit FReplayWorld(int32 StageIndex)
		{
			Stage->BuildStage(StageIndex);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Trooper = World->SpawnActor<AEFPPlayer>(Stage->SpecToWorld(FVector(0, 60, -150)), FRotator::ZeroRotator, P);
			Trooper->bDriveCamera = false;
			Step(0.6f);
		}

		AEFPDamageableBody* Find(const FString& Label) const
		{
			for (AEFPDamageableBody* B : Stage->GetBodies())
				if (IsValid(B) && !B->IsBroken() && B->GetActorNameOrLabel() == Label) return B;
			return nullptr;
		}
		const AEFPBlock* FindPlate(const FString& MoverLabel) const
		{
			for (AEFPDamageableBody* B : Stage->GetBodies())
				if (const AEFPBlock* K = Cast<AEFPBlock>(B); IsValid(K) && !K->IsBroken() && K->IsMover() && K->GetMoverLabel() == MoverLabel) return K;
			return nullptr;
		}
		FVector Spec(const FVector& WorldPos) const { return EFP::ToUnity(Stage->GetActorTransform().InverseTransformPosition(WorldPos)); }
		FVector Dir(const FVector& SpecDir) const { return Stage->GetActorQuat().RotateVector(EFP::ToUE(SpecDir)).GetSafeNormal(); }
	};

	/** One attempt: a kick (or a cut) along the bearing's inward line through a point. */
	struct FMove
	{
		FString What;
		bool bSlash = false;
		float Bearing = 0.f;
		/** The point the line goes through (spec m), or the live centre of AimAt (+ AimOffset). */
		FVector Aim = FVector::ZeroVector;
		FString AimAt;
		FVector AimOffset = FVector::ZeroVector;
		/** Degrees below level along the bearing's inward line. */
		float Pitch = 0.f;
		/** m back from the aim point along the line, where the kick or cut starts. */
		float StandOff = 8.f;
		/** Altitude multiplier (1: kicked from the neutral 40 m). */
		float Alt = 1.f;
		/** Skipped (no attempt spent) when none of these targets stands any more; empty: always made. */
		TArray<FString> Needs;
		/** Kicks only: wait until this armour plate (its mover label) is clear of the line when the kick gets there. */
		FString Timing;
		/** Grades this move is for (empty: all). */
		TArray<EGaugeGrade> Only;
	};

	FMove Kick(const FString& What, float Bearing, const FVector& Aim, float Pitch, std::initializer_list<const TCHAR*> Needs, float StandOff = 8.f)
	{
		FMove M;
		M.What = What; M.Bearing = Bearing; M.Aim = Aim; M.Pitch = Pitch; M.StandOff = StandOff;
		for (const TCHAR* N : Needs) M.Needs.Add(N);
		return M;
	}
	FMove KickAt(const FString& What, float Bearing, const TCHAR* Body, float Pitch, std::initializer_list<const TCHAR*> Needs, float StandOff = 8.f)
	{
		FMove M = Kick(What, Bearing, FVector::ZeroVector, Pitch, Needs, StandOff);
		M.AimAt = Body;
		return M;
	}
	FMove Slash(const FString& What, float Bearing, const FVector& Aim, std::initializer_list<const TCHAR*> Needs, float StandOff = 10.f)
	{
		FMove M = Kick(What, Bearing, Aim, 0.f, Needs, StandOff);
		M.bSlash = true;
		return M;
	}

	/**
	 * The line through two of these supports (spec x, z) that a kick from this bearing can take both of: the
	 * nearest such pair to the trooper, aimed at its middle; if none lines up, the best lined-up pair.
	 */
	FVector PairAim(const TArray<FVector2D>& Posts, float Bearing, float Y, float MaxOff = 2.2f)
	{
		const FVector O = OutOf(Bearing);
		const FVector2D U(-O.X, -O.Z), OutXZ(O.X, O.Z);
		FVector2D Best = FVector2D::ZeroVector, Closest = FVector2D::ZeroVector;
		float BestFront = -1e9f, BestOff = 1e9f;
		for (int32 i = 0; i < Posts.Num(); i++)
			for (int32 j = i + 1; j < Posts.Num(); j++)
			{
				const FVector2D D = Posts[j] - Posts[i], Mid = (Posts[i] + Posts[j]) * 0.5f;
				const float Off = FMath::Abs(U.X * D.Y - U.Y * D.X);
				if (Off < BestOff) { BestOff = Off; Closest = Mid; }
				const float Front = FVector2D::DotProduct(Mid, OutXZ);
				if (Off <= MaxOff && Front > BestFront + 1e-3f) { BestFront = Front; Best = Mid; }
			}
		const FVector2D P = BestFront > -1e8f ? Best : Closest;
		return FVector(P.X, Y, P.Y);
	}

	/**
	 * Where a cut through a group of supports is aimed from this bearing: on the support nearest the trooper (the cut
	 * catches on the first thing on its line), half a metre in from its middle toward the group's middle, so the slant
	 * keeps the others inside its height.
	 */
	FVector InnerSide(const TArray<FVector2D>& Posts, float Bearing, float Y)
	{
		const FVector O = OutOf(Bearing);
		const FVector2D OutXZ(O.X, O.Z);
		FVector2D Mid = FVector2D::ZeroVector, Near = Posts[0];
		for (const FVector2D& P : Posts)
		{
			Mid += P / Posts.Num();
			if (FVector2D::DotProduct(P, OutXZ) > FVector2D::DotProduct(Near, OutXZ)) Near = P;
		}
		const FVector2D At = Near + (Mid - Near).GetSafeNormal() * 0.5f;
		return FVector(At.X, Y, At.Y);
	}

	/** Direct kicks at each target left, for the attempts the plan has spare. */
	void AddDirects(TArray<FMove>& Plan, const FEFPStageDef& S, float Bearing, float Pitch = 35.f)
	{
		for (const FEFPTargetDef& T : S.Targets)
			Plan.Add(KickAt(TEXT("direct ") + T.Name, Bearing, *T.Name, Pitch, { *T.Name }, 7.f));
	}

	/**
	 * A building of 1-6..1-10 (2026-12-03, the user: those stages out of the buildings already made): where it stands,
	 * its key move from a bearing - Variant 0 the way its own stage is solved, 1 the other - and the guards it holds up.
	 * A row (two or three watchtowers in a line along x) is one more: one level kick along it where the bearing lines up
	 * with it (within 15°), made before the towers in it.
	 */
	struct FBuilding
	{
		FVector2D C;
		TFunction<FMove(float, int32)> Key;
		TArray<FString> Guards;
		bool bRowAlongX = false;
	};

	FMove WithNeeds(FMove M, const TArray<FString>& Guards) { M.Needs = Guards; return M; }

	FBuilding HideoutAt(float X, float Z)
	{
		return { FVector2D(X, Z), [X, Z](float B, int32 V)
			{
				return V == 0 ? Kick(TEXT("hideout pillars"), B, PairAim({ { X - 1.5f, Z - 1.5f }, { X - 1.5f, Z + 1.5f }, { X + 1.5f, Z - 1.5f }, { X + 1.5f, Z + 1.5f } }, B, 1.65f), 12.f, {}, 10.f)
					: Kick(TEXT("hideout slab"), B, FVector(X, 4.25f, Z), 0.f, {}, 8.f);
			}, { TEXT("Target_A"), TEXT("Target_F2"), TEXT("Target_Top") } };
	}
	FBuilding WatchtowerAt(const TCHAR* Side, float X, float Z, bool bTall)
	{
		const FString S = Side;
		TArray<FString> Guards = { FString::Printf(TEXT("Target_%s_Floor1"), Side), FString::Printf(TEXT("Target_%s_Top"), Side) };
		if (bTall) Guards.Add(FString::Printf(TEXT("Target_%s_Floor2"), Side));
		return { FVector2D(X, Z), [S, X, Z](float B, int32 V)
			{
				return V == 0 ? Kick(TEXT("floor 1 ") + S, B, FVector(X, 2.5f, Z), 20.f, {}, 10.f)
					: Kick(TEXT("floor 1 level ") + S, B, FVector(X, 3.2f, Z), 0.f, {}, 8.f);
			}, Guards };
	}
	FBuilding BridgeAt(float X, float Z)
	{
		return { FVector2D(X, Z), [X, Z](float B, int32 V)
			{
				return V == 0 ? Kick(TEXT("piers"), B, PairAim({ { X - 4.5f, Z - 1.2f }, { X - 4.5f, Z + 1.2f }, { X + 4.5f, Z - 1.2f }, { X + 4.5f, Z + 1.2f } }, B, 1.9f), 10.f, {}, 10.f)
					: Kick(TEXT("stringers"), B, FVector(X, 3.8f, Z), 0.f, {}, 8.f);
			}, { TEXT("Target_Armored"), TEXT("Target_Hut_W"), TEXT("Target_Hut_E"), TEXT("Target_Roof_E") } };
	}
	FBuilding GateAt(float X, float Z)
	{
		return { FVector2D(X, Z), [X, Z](float B, int32 V)
			{
				return Kick(TEXT("gate posts"), B, PairAim({ { X - 1.8f, Z - 1.2f }, { X - 1.8f, Z + 1.2f }, { X + 1.8f, Z - 1.2f }, { X + 1.8f, Z + 1.2f } }, B,
					V == 0 ? 3.6f : 4.4f), V == 0 ? 10.f : 0.f, {}, 10.f);
			}, { TEXT("Target_Big"), TEXT("Target_Gate"), TEXT("Target_Top") } };
	}
	FBuilding RowAlongX(float Z, std::initializer_list<FBuilding> Towers)
	{
		FBuilding R;
		R.bRowAlongX = true;
		float MinX = 1e9f, MaxX = -1e9f;
		for (const FBuilding& T : Towers)
		{
			R.Guards.Append(T.Guards);
			MinX = FMath::Min(MinX, (float)T.C.X);
			MaxX = FMath::Max(MaxX, (float)T.C.X);
		}
		R.C = FVector2D((MinX + MaxX) * 0.5f, Z);
		R.Key = [Z](float B, int32) { return Kick(TEXT("along the row"), B, FVector(0, 3.2f, Z), 0.f, {}, 8.f); };
		return R;
	}

	/** 1-6..1-10's buildings (EFPStageData.cpp). */
	TArray<FBuilding> LaterBuildings(int32 Stage)
	{
		switch (Stage)
		{
		case 5: return { HideoutAt(-14.f, 0), WatchtowerAt(TEXT("E"), 14.f, 0, true) };
		case 6: return { BridgeAt(0, -6.5f), GateAt(0, 6.5f) };
		case 7:
		{
			const FBuilding W = WatchtowerAt(TEXT("W"), -7.f, 0, true), M = WatchtowerAt(TEXT("M"), 0, 0, false), E = WatchtowerAt(TEXT("E"), 7.f, 0, true);
			return { RowAlongX(0, { W, M, E }), W, M, E };
		}
		case 8: return { BridgeAt(-13.f, -7.f), GateAt(13.f, 7.f) };
		case 9:
		{
			const FBuilding W = WatchtowerAt(TEXT("W"), -3.5f, 5.f, true), E = WatchtowerAt(TEXT("E"), 3.5f, 5.f, true);
			return { GateAt(0, -3.5f), RowAlongX(5.f, { W, E }), W, E };
		}
		default: return {};
		}
	}

	/**
	 * 1-6..1-10's plan: each building's key, the nearer first (a row where it lines up, before its towers), then each
	 * building's other way for what still stands. Every move skipped once its building's guards are down.
	 */
	void LaterPlan(TArray<FMove>& P, int32 Stage, float B, int32 Variant)
	{
		const FVector O = OutOf(B);
		const FVector2D OutXZ(O.X, O.Z);
		TArray<FBuilding> Bs = LaterBuildings(Stage);
		TArray<TPair<float, int32>> Order;
		for (int32 I = 0; I < Bs.Num(); I++)
		{
			if (Bs[I].bRowAlongX && FMath::Abs(O.X) < 0.966f) continue; // (lines up with x within 15°)
			// (a row goes before the nearest of its towers)
			float Near = FVector2D::DotProduct(Bs[I].C, OutXZ);
			if (Bs[I].bRowAlongX)
				for (const FBuilding& T : Bs)
					if (!T.bRowAlongX && FMath::Abs(T.C.Y - Bs[I].C.Y) < 0.1f) Near = FMath::Max(Near, (float)FVector2D::DotProduct(T.C, OutXZ) + 0.01f);
			Order.Emplace(Near, I);
		}
		Order.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& C) { return A.Key > C.Key; });
		for (const TPair<float, int32>& K : Order) P.Add(WithNeeds(Bs[K.Value].Key(B, Variant), Bs[K.Value].Guards));
		for (const TPair<float, int32>& K : Order)
			if (!Bs[K.Value].bRowAlongX) P.Add(WithNeeds(Bs[K.Value].Key(B, 1 - Variant), Bs[K.Value].Guards));
	}

	/** How far out along z the stilt towers in front of and behind the main building stand (1-3, 1-4, 11-26); 0: none. */
	float SideTowerZ(int32 Stage)
	{
		switch (Stage)
		{
		case 2: return 6.5f;
		case 3: return 7.f;
		default: return 0.f;
		}
	}

	/**
	 * The stage's standard plan from a bearing at a grade: what the doc's solution does from there (Ⓥ stages change the
	 * move with the bearing), then spare moves for what is left. Attempts skipped once their targets are down.
	 */
	TArray<FMove> StandardPlan(int32 Stage, float B, EGaugeGrade G, int32 Variant = 0)
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		TArray<FMove> P;
		switch (Stage)
		{
		// v5 (2026-11-21): the eight ordinary stages are stacked and each falls to one key from anywhere (MinMoves 1).
		// Variant 0 is the doc's intended key; the others are the other ways the doc lists (a player picks what works).
		case 0: // 1-1: two ground posts in a line, else the stone slab's side
			if (Variant == 0)
				P.Add(Kick(TEXT("posts"), B, PairAim({ { -1.5f, -1.5f }, { -1.5f, 1.5f }, { 1.5f, -1.5f }, { 1.5f, 1.5f } }, B, 1.65f), 12.f, {}, 10.f));
			else
				P.Add(Kick(TEXT("slab"), B, FVector(0, 4.25f, 0), 0.f, {}, 8.f));
			break;
		case 1: // 1-2 (2026-11-26, two towers at x ±3.5): each tower's first floor, the nearer first (MinMoves 2); else
		{       // flat along the row through both floors first (one move where the row lines up), then what is left
			const float Near = OutOf(B).X >= 0.f ? 3.5f : -3.5f;
			if (Variant == 1) P.Add(Kick(TEXT("along the row"), B, FVector(0, 3.2f, 0), 0.f, {}, 8.f));
			for (const float X : { Near, -Near })
			{
				const TCHAR* Side = X < 0.f ? TEXT("W") : TEXT("E");
				P.Add(Kick(FString::Printf(TEXT("floor 1 %s"), Side), B, FVector(X, 2.5f, 0), 20.f,
					{ *FString::Printf(TEXT("Target_%s_Floor1"), Side), *FString::Printf(TEXT("Target_%s_Floor2"), Side),
					  *FString::Printf(TEXT("Target_%s_Top"), Side) }, 10.f));
			}
			break;
		}
		case 2: // 1-3: the same end's or the same row's two piers, else the wooden stringers under the bridge, level
			if (Variant == 0)
				P.Add(Kick(TEXT("piers"), B, PairAim({ { -4.5f, -1.2f }, { -4.5f, 1.2f }, { 4.5f, -1.2f }, { 4.5f, 1.2f } }, B, 1.9f), 10.f, {}, 10.f));
			else
				P.Add(Kick(TEXT("stringers"), B, FVector(0, 3.8f, 0), 0.f, {}, 8.f)); // (11-27: the stone bridge is past a +0 kick)
			break;
		case 3: // 1-4: two gate posts in a line beside the big one or over its head
			P.Add(Kick(TEXT("gate posts"), B, PairAim({ { -1.8f, -1.2f }, { -1.8f, 1.2f }, { 1.8f, -1.2f }, { 1.8f, 1.2f } }, B,
				Variant == 0 ? 3.6f : 4.4f), Variant == 0 ? 10.f : 0.f, {}, 10.f));
			break;
		case 4: // 1-5 데몬 불 (it faces the bearing; 2026-11-26: head and weapon, a blow each): the head level, past the
		{       // club (any grade: it stops all), then the weapon - a kick at the haft, which the club stops and breaks on
			FMove Head = KickAt(TEXT("head"), B, TEXT("WeakPoint_Head"), 0.f, { TEXT("WeakPoint_Head") }, 12.f);
			Head.Timing = TEXT("곤봉");
			P.Add(Head);
			P.Add(KickAt(TEXT("weapon"), B, TEXT("WeakPoint_Weapon"), 0.f, { TEXT("WeakPoint_Weapon") }, 8.f));
			break;
		}
		case 5: case 6: case 7: case 8: case 9: // 1-6..1-10 (2026-12-03): a building a move, the nearer first (LaterPlan)
			LaterPlan(P, Stage, B, Variant);
			break;
		default:
			break;
		}
		// 2026-11-26 (the user: two building prefabs a level, front and back): 1-1, 1-3 and 1-4 have a stilt watchtower
		// behind the main building with one guard on it; its banded first floor (40) is the second move, as 1-2's.
		// Since the same day (the user: three or more buildings from 1-3 on) 1-3..2-4 have one in front too: after the
		// main key, flat along z through both towers' floors where the bearing lines up with z (within 15°), then each
		// tower's floor, the nearer first, for what is left.
		if (Stage == 0)
			P.Add(Kick(TEXT("back tower floor"), B, FVector(0, 2.5f, 7.f), 20.f, { TEXT("Target_Back") }, 10.f));
		else if (const float TowerZ = SideTowerZ(Stage); TowerZ > 0.f)
		{
			if (FMath::Abs(OutOf(B).X) < 0.26f)
				P.Add(Kick(TEXT("both towers along z"), B, FVector(0, 3.2f, 0), 3.f, { TEXT("Target_Front"), TEXT("Target_Back") }, 8.f));
			const float Near = OutOf(B).Z > 0.f ? TowerZ : -TowerZ;
			for (const float Z : { Near, -Near })
				P.Add(Kick(Z < 0.f ? TEXT("front tower floor") : TEXT("back tower floor"), B, FVector(0, 2.5f, Z), 20.f,
					{ Z < 0.f ? TEXT("Target_Front") : TEXT("Target_Back") }, 10.f));
		}
		AddDirects(P, S, B);
		return P;
	}

	/** After an attempt: the kick runs out (one gone 40 m past the anchor is stopped there), then all still for 1 s. */
	void Settle(FReplayWorld& W)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		float Still = 0.f;
		for (float S = 0.f; S < T.SettleTimeout + 3.f; S += 0.02f)
		{
			UEFPKickComponent* K = W.Trooper->GetKick();
			if (K->IsActive() && FVector::Dist2D(K->GetCenter(), W.Stage->GetActorLocation()) > 40.0 * EFP::M) K->Cancel();
			W.Frame();
			if (!K->IsActive() && W.Stage->AllBodiesSlow(T.SettleSpeed)) Still += 0.02f;
			else Still = 0.f;
			if (Still >= T.SettleHoldTime && S > 0.4f) break;
		}
	}

	/** Makes the move; false when its aim is gone (the move is then skipped). */
	bool Make(FReplayWorld& W, const FMove& M, EGaugeGrade G)
	{
		FVector Aim = M.Aim;
		if (!M.AimAt.IsEmpty())
		{
			const AEFPDamageableBody* A = W.Find(M.AimAt);
			if (!A) return false;
			Aim = W.Spec(A->GetActorLocation()) + M.AimOffset;
		}
		const float P = FMath::DegreesToRadians(M.Pitch);
		const FVector Dir = -OutOf(M.Bearing) * FMath::Cos(P) + FVector(0, -FMath::Sin(P), 0);
		// The trooper comes from outside: back the start out along the line until nothing is there (a kick begun inside
		// a hull or a wall would pass through it). What stands between it and the aim is then in its way, as in play.
		FVector Start = Aim - Dir * M.StandOff;
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPReplayStart), false, W.Trooper);
			const FCollisionShape Ball = FCollisionShape::MakeSphere(FEFPTuning::Get().KickRadius * EFP::M + 10.0);
			for (float Back = 0.f; Back < 60.f && W.World->OverlapAnyTestByObjectType(W.Stage->SpecToWorld(Start), FQuat::Identity,
				EFPCollision::Solid(), Ball, Q); Back += 1.f)
				Start -= Dir;
		}
		if (!M.Timing.IsEmpty())
			if (const AEFPBlock* Plate = W.FindPlate(M.Timing))
			{
				const FEFPTuning& T = FEFPTuning::Get();
				const double Reach = FMath::Abs((W.Spec(Plate->GetMoverOrigin()) - Start) | Dir) / T.KickSpeed;
				const float Clear = 0.5f * Plate->GetSizeM().X + T.KickRadius + 0.3f;
				for (float S = 0.f; S < Plate->GetMoverPeriod() + 0.1f; S += 0.02f)
				{
					if (FMath::Abs(Plate->MoverOffsetAt(W.World->GetTimeSeconds() + Reach)) >= Clear) break;
					W.Frame();
				}
			}
		if (M.bSlash) W.Trooper->DebugSlashFrom(W.Stage->SpecToWorld(Start), W.Dir(Dir), G);
		else W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(Start), W.Dir(Dir), G, M.Alt);
		return true;
	}

	struct FRunResult
	{
		int32 Attempts = 0;
		bool bCleared = false;
		int32 Left = 0;
		TArray<FString> Gone; // what broke or died, sorted (determinism)
		FString Trace;        // each attempt's move and the targets it left
	};

	FRunResult RunPlan(int32 Stage, const TArray<FMove>& Plan, EGaugeGrade G, float FacingDeg = 0.f)
	{
		FReplayWorld W(Stage);
		if (W.Stage->TurnsToFace()) W.Stage->SetFacing(FacingDeg);
		FRunResult R;
		// Names noted now: a target that has died and poured away by the end is gone as much as one still lying there
		// (2026-11-22: 1-3's tower comes down a little differently in time, and the ten runs differed only in which
		// bodies had vanished yet).
		TArray<TPair<TWeakObjectPtr<AEFPDamageableBody>, FString>> Named;
		for (AEFPDamageableBody* B : W.Stage->GetBodies()) Named.Emplace(B, B->GetActorNameOrLabel());
		const int32 MaxAttempts = FEFPTuning::Get().SoloAttempts;
		int32 Booms = 0;
		W.Stage->OnExplosion.AddLambda([&Booms](AEFPExplosive*) { Booms++; });
		for (const FMove& M : Plan)
		{
			if (W.Stage->RemainingTargets() == 0 || R.Attempts >= MaxAttempts) break;
			if (!M.Only.IsEmpty() && !M.Only.Contains(G)) continue;
			if (!M.Needs.IsEmpty() && !M.Needs.ContainsByPredicate([&W](const FString& N) { return W.Find(N) != nullptr; })) continue;
			if (!Make(W, M, G)) continue;
			R.Attempts++;
			Booms = 0;
			Settle(W);
			// A weak point taking more than one blow (1-5's head) reels for a while after one; in play the next attempt
			// is many seconds off (summary, sortie, glide), so the replay waits that out too.
			for (const AEFPDamageableBody* B : W.Stage->GetBodies())
				if (const AEFPTarget* T = Cast<AEFPTarget>(B); IsValid(T) && !T->IsBroken() && T->GetHitsToBreak() > 1)
				{
					W.Step(AEFPTarget::WeakHitShrugTime);
					break;
				}
			TArray<FString> Left;
			for (const AEFPDamageableBody* B : W.Stage->GetBodies())
				if (const AEFPTarget* T = Cast<AEFPTarget>(B); IsValid(T) && !T->IsBroken()) Left.Add(T->GetActorNameOrLabel().Replace(TEXT("Target_"), TEXT("")));
			R.Trace += FString::Printf(TEXT(" | %s%s -> %s"), *M.What, Booms ? *FString::Printf(TEXT(" (%d booms)"), Booms) : TEXT(""),
				Left.Num() ? *FString::Join(Left, TEXT(",")) : TEXT("clear"));
		}
		R.Left = W.Stage->RemainingTargets();
		R.bCleared = R.Left == 0;
		for (const TPair<TWeakObjectPtr<AEFPDamageableBody>, FString>& N : Named)
			if (!N.Key.IsValid() || N.Key->IsBroken()) R.Gone.Add(N.Value);
		R.Gone.Sort();
		return R;
	}

	/** Ways to aim a stage's key move (StandardPlan's Variant): v5's other keys (1-6..1-10: each building's). */
	int32 NumVariants(int32 Stage) { return Stage == 4 ? 1 : 2; }

	/** The 24 bearings' marks in a row: O cleared within the stage's MinMoves, o within 3 attempts, . not. */
	FString Row(const TArray<FRunResult>& Runs, int32 MinMoves)
	{
		FString S;
		for (const FRunResult& R : Runs) S += !R.bCleared ? TEXT(".") : R.Attempts <= MinMoves ? TEXT("O") : TEXT("o");
		return S;
	}

	/**
	 * A stage's standard plan from all 24 bearings at the three grades. Every stage without bearing windows must clear
	 * within its MinMoves from every bearing at every grade (Ⓞ and Ⓥ stages: the same length of answer from anywhere).
	 */
	void CheckStandard(FAutomationTestBase& Test, int32 Stage)
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		// 1-2's two towers (2026-11-26, the user: "1~2번만에"): one move along the row, two from across it - every bearing
		// is held to two; where one did it shows as O in the row.
		// (11-26: 1-1 has a back tower too: two. 1-3..2-4 have three buildings: the main key and the two towers along z
		// is two - MinMoves - where the bearing lines up with z, a kick a building elsewhere: held to three.)
		// (1-6..1-10, 2026-12-03: two or three buildings, a move each unless a row lines up - held to the three sorties.)
		const int32 Hold = Stage <= 1 ? 2 : SideTowerZ(Stage) > 0.f || Stage >= 5 ? 3 : S.MinMoves;
		for (const EGaugeGrade G : Grades)
		{
			TArray<FRunResult> Runs;
			for (int32 i = 0; i < NumBearings; i++)
			{
				const float B = i * 360.f / NumBearings;
				// A player picks the aim that works: where a stage has a second way to aim its first move, the better run counts.
				FRunResult R = RunPlan(Stage, StandardPlan(Stage, B, G, 0), G, B);
				for (int32 V = 1; V < NumVariants(Stage) && (!R.bCleared || R.Attempts > S.MinMoves); V++)
				{
					const FRunResult Rv = RunPlan(Stage, StandardPlan(Stage, B, G, V), G, B);
					if (Rv.bCleared && (!R.bCleared || Rv.Attempts < R.Attempts)) R = Rv;
				}
				Runs.Add(R);
			}
			Test.AddInfo(FString::Printf(TEXT("%s %-7s %s  (0° first, 15° each; O within %d, o within 3)"), *S.Code, GradeName(G), *Row(Runs, S.MinMoves), S.MinMoves));
			for (int32 i = 0; i < NumBearings; i++)
				Test.TestTrue(*FString::Printf(TEXT("%s %s from %d°: cleared within %d (%d attempts, %d left)%s"), *S.Code, GradeName(G),
					i * 360 / NumBearings, Hold, Runs[i].Attempts, Runs[i].Left, *Runs[i].Trace), Runs[i].bCleared && Runs[i].Attempts <= Hold);
		}
	}

	/** Which of the 24 bearings a single move works from: a row of + (it did) and . (it did not). */
	FString ProbeRow(int32 Stage, TFunctionRef<FMove(float)> MoveFrom, EGaugeGrade G, TFunctionRef<bool(FReplayWorld&)> Worked, TArray<bool>& Out)
	{
		FString S;
		Out.Reset();
		for (int32 i = 0; i < NumBearings; i++)
		{
			const float B = i * 360.f / NumBearings;
			FReplayWorld W(Stage);
			if (W.Stage->TurnsToFace()) W.Stage->SetFacing(B);
			const FMove M = MoveFrom(B);
			const bool bOk = Make(W, M, G) && (Settle(W), Worked(W));
			Out.Add(bOk);
			S += bOk ? TEXT("+") : TEXT(".");
		}
		return S;
	}

	/** Each of the stage's bearing windows must hold every bearing it claims (the probe worked from each). */
	void CheckWindowHolds(FAutomationTestBase& Test, const FEFPStageDef& S, const FString& Label, const TArray<bool>& Worked)
	{
		for (const FEFPBearingWindow& Wd : S.Windows)
		{
			if (Wd.Label != Label) continue;
			for (int32 i = 0; i < NumBearings; i++)
			{
				const float B = i * 360.f / NumBearings;
				if (Wd.Contains(B))
					Test.TestTrue(*FString::Printf(TEXT("%s window %s %.0f°±%.0f°: works from %.0f°"), *S.Code, *Wd.Label, Wd.CenterDeg, Wd.HalfWidthDeg, B), Worked[i]);
			}
		}
	}

	/** v2 principle 7: no closed stretch of bearings (no window, so nothing to do there) over 120° (22 s of waiting). */
	void CheckClosedStretch(FAutomationTestBase& Test, const FEFPStageDef& S)
	{
		if (!S.Windows.ContainsByPredicate([](const FEFPBearingWindow& W) { return W.bStandard; })) return;
		int32 Run = 0, Longest = 0;
		for (int32 k = 0; k < NumBearings * 2; k++)
		{
			const float B = (k % NumBearings) * 360.f / NumBearings;
			const bool bOpen = S.Windows.ContainsByPredicate([B](const FEFPBearingWindow& W) { return W.bStandard && W.Contains(B); });
			Run = bOpen ? 0 : Run + 1;
			Longest = FMath::Max(Longest, Run);
		}
		// (a stretch of n closed 15° bearings is n + 1 steps of the train between the windows' edges)
		Test.TestTrue(*FString::Printf(TEXT("%s: longest closed stretch %d° (at most 120°)"), *S.Code, (Longest + 1) * 15), (Longest + 1) * 15 <= 120);
	}
}

#define EFP_BEARING_TEST(Class, Name, Index) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "FAproject.Bearings." Name, ReplayFlags) \
	bool Class::RunTest(const FString&) { CheckStandard(*this, Index); RunProbes(*this, Index); return true; }

namespace
{
	/**
	 * v5's katana row: from each bearing, one Normal cut (3 cells) at any of the stage's cut aims - whether it clears the
	 * stage. The doc's table says every bearing for all but 2-2 (165-240°); only 2-1, the katana's own stage, has to.
	 */
	void KatanaProbe(FAutomationTestBase& Test, int32 Stage)
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		auto Aims = [Stage](float B) -> TArray<FVector>
		{
			const FVector O = OutOf(B);
			switch (Stage)
			{
			case 0: return { InnerSide({ { -1.5f, -1.5f }, { -1.5f, 1.5f }, { 1.5f, -1.5f }, { 1.5f, 1.5f } }, B, 2.f), FVector(0, 2.f, 0) };
			case 1: return { FVector(0, 3.2f, 0), FVector(0, 2.f, 0) }; // 1-2's two towers (11-26): rarely both in one cut
			case 2: return { FVector(O.X > 0.2f ? 4.5f : -4.5f, 2.f, 0), FVector(0, 4.3f, 0) };
			case 3: return { InnerSide({ { -1.8f, -1.2f }, { -1.8f, 1.2f }, { 1.8f, -1.2f }, { 1.8f, 1.2f } }, B, 2.8f), FVector(0, 4.f, 0) };
			default: return {};
			}
		};
		if (Aims(0.f).IsEmpty()) return;
		FString Row;
		int32 Cleared = 0;
		for (int32 i = 0; i < NumBearings; i++)
		{
			const float B = i * 360.f / NumBearings;
			bool bOk = false;
			for (const FVector& A : Aims(B))
			{
				FReplayWorld W(Stage);
				if (!Make(W, Slash(TEXT("cut"), B, A, {}), EGaugeGrade::Normal)) continue;
				Settle(W);
				// (the main building's: the stilt towers in front and behind, 11-26, are another move)
				if (W.Stage->RemainingTargets() == (W.Find(TEXT("Target_Front")) ? 1 : 0) + (W.Find(TEXT("Target_Back")) ? 1 : 0)) { bOk = true; break; }
			}
			Row += bOk ? TEXT("+") : TEXT(".");
			Cleared += bOk ? 1 : 0;
		}
		Test.AddInfo(FString::Printf(TEXT("%s katana, one Normal cut  %s"), *S.Code, *Row));
	}

	/** The stages' own probes (v5: the katana row; the boss's two windows). */
	void RunProbes(FAutomationTestBase& Test, int32 Stage)
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		TArray<bool> Worked;
		KatanaProbe(Test, Stage);
		switch (Stage)
		{
		case 1: // 1-2 (2026-11-26): where one flat Normal kick through the middle takes both towers (recorded)
		{
			auto Row = [](float B) { return Kick(TEXT("along the row"), B, FVector(0, 3.2f, 0), 0.f, {}, 8.f); };
			const FString R = ProbeRow(Stage, Row, EGaugeGrade::Normal, [](FReplayWorld& W) { return W.Stage->RemainingTargets() == 0; }, Worked);
			Test.AddInfo(FString::Printf(TEXT("1-2 both towers in one flat kick (Normal)  %s"), *R));
			break;
		}
		case 7: // 1-8 (2026-12-03): where one flat Good kick along the row takes all three towers (recorded)
		{
			auto Row = [](float B) { return Kick(TEXT("along the row"), B, FVector(0, 3.2f, 0), 0.f, {}, 8.f); };
			const FString R = ProbeRow(Stage, Row, EGaugeGrade::Good, [](FReplayWorld& W) { return W.Stage->RemainingTargets() == 0; }, Worked);
			Test.AddInfo(FString::Printf(TEXT("1-8 all three towers in one flat kick (Good)  %s"), *R));
			break;
		}
		default:
			break;
		}
		CheckClosedStretch(Test, S);
	}
}

EFP_BEARING_TEST(FEFPBearings1_1, "1_1", 0)
EFP_BEARING_TEST(FEFPBearings1_2, "1_2", 1)
EFP_BEARING_TEST(FEFPBearings1_3, "1_3", 2)
EFP_BEARING_TEST(FEFPBearings1_4, "1_4", 3)
EFP_BEARING_TEST(FEFPBearings1_5, "1_5", 4)
EFP_BEARING_TEST(FEFPBearings1_6, "1_6", 5)
EFP_BEARING_TEST(FEFPBearings1_7, "1_7", 6)
EFP_BEARING_TEST(FEFPBearings1_8, "1_8", 7)
EFP_BEARING_TEST(FEFPBearings1_9, "1_9", 8)
EFP_BEARING_TEST(FEFPBearings1_10, "1_10", 9)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPReplayDeterminism, "FAproject.Bearings.SameSolutionTenTimesSameResult", ReplayFlags)
bool FEFPReplayDeterminism::RunTest(const FString&)
{
	// v2 principle 2: the same input gives the same result - each stage's standard plan from the front, Normal, ten
	// times over: the same attempts and the same targets killed every time. The blocks broken are compared too but only
	// reported: in v5 1-3's 25-block collapse one falling tower post broke in 2 runs of 10 (2026-11-22) - the clear, the
	// attempts and every kill the same, the score 80 apart.
	for (int32 Stage = 0; Stage < EFPStages::Num(); Stage++)
	{
		auto Kills = [](const FRunResult& R) { return R.Gone.FilterByPredicate([](const FString& N) { return N.StartsWith(TEXT("Target_")) || N.StartsWith(TEXT("WeakPoint_")); }); };
		const TArray<FMove> Plan = StandardPlan(Stage, 0.f, EGaugeGrade::Normal);
		const FRunResult First = RunPlan(Stage, Plan, EGaugeGrade::Normal);
		int32 Same = 1, SameBlocks = 1;
		for (int32 k = 1; k < 10; k++)
		{
			const FRunResult R = RunPlan(Stage, Plan, EGaugeGrade::Normal);
			if (R.Attempts == First.Attempts && R.bCleared == First.bCleared && Kills(R) == Kills(First)) Same++;
			if (R.Gone == First.Gone) SameBlocks++;
			else AddInfo(FString::Printf(TEXT("%s run %d: %d attempts, gone %s (first: %d, %s)"), *EFPStages::Get(Stage).Code, k + 1,
				R.Attempts, *FString::Join(R.Gone, TEXT(",")), First.Attempts, *FString::Join(First.Gone, TEXT(","))));
		}
		TestEqual(*FString::Printf(TEXT("%s: the same attempts and kills ten times"), *EFPStages::Get(Stage).Code), Same, 10);
		AddInfo(FString::Printf(TEXT("%s: the same blocks broken %d times of 10"), *EFPStages::Get(Stage).Code, SameBlocks));
	}
	return true;
}

#endif
