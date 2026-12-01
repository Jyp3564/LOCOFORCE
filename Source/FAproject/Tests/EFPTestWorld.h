// A throwaway headless game world for the play tests, stepped at the fixed 0.02 s the game runs at.

#pragma once

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Stage/EFPStage.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPExplosive.h"

#if WITH_DEV_AUTOMATION_TESTS

struct FEFPTestWorld
{
	UWorld* World = nullptr;
	AEFPStage* Stage = nullptr;

	FEFPTestWorld()
	{
		World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("EFPTestWorld"));
		World->bShouldSimulatePhysics = true;
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		// No game instance or game mode here, so nothing starts play: do what the game mode's StartPlay does,
		// otherwise spawned actors never get BeginPlay.
		if (!World->HasBegunPlay()) World->GetWorldSettings()->NotifyBeginPlay();
		check(World->HasBegunPlay());
		Stage = World->SpawnActor<AEFPStage>(FVector::ZeroVector, FRotator::ZeroRotator);
	}

	~FEFPTestWorld()
	{
		if (Stage) Stage->ClearStage();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		// Purge this world now. Left to pile up, a dozen dead test worlds got purged in one go during a later test's
		// tick, and the Water plugin (mounted by an engine plugin) crashed on a null callback there (2026-11-18).
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}

	void Step(float Seconds, float Dt = 0.02f)
	{
		for (float T = 0.f; T < Seconds - 1e-4f; T += Dt) Frame(Dt);
	}

	/** One frame. Each is an engine frame of its own: the physics scene only advances once per frame number. */
	void Frame(float Dt = 0.02f)
	{
		++GFrameCounter;
		World->Tick(LEVELTICK_All, Dt);
	}

	/**
	 * A target of the test's own on the built stage (spec feet position), spawned the way the stage spawns its own.
	 * The v5 stages (2026-11-21) stand everyone on the structure and have no drum on the ground, so the tests that
	 * want a grunt alone on the sand (falls, stumbles, the drum) bring their own.
	 */
	// (Variant picks the crew member: 2 is v2 1-1's Target_C, the third of its stage, the villain the death tests were tuned on)
	AEFPTarget* AddTarget(ETargetKind Kind, const FVector& SpecFeet, const TCHAR* Label, int32 Variant = 2)
	{
		const FVector At = SpecFeet + FVector(0, AEFPTarget::CenterHeightM(Kind), 0);
		const FTransform Xf(Stage->GetActorQuat(), Stage->SpecToWorld(At));
		AEFPTarget* T = World->SpawnActorDeferred<AEFPTarget>(AEFPTarget::StaticClass(), Xf, Stage);
		T->Bind(Stage);
		T->Init(Kind, 1.1f, Variant);
		T->FinishSpawning(Xf);
#if WITH_EDITOR
		T->SetActorLabel(Label);
#endif
		Stage->AdoptBody(T);
		return T;
	}

	/** A drum of the test's own (spec centre); its blast is reported as the stage's. */
	AEFPExplosive* AddDrum(const FVector& SpecCenter, const TCHAR* Label = TEXT("Explosive"))
	{
		const FTransform Xf(Stage->GetActorQuat(), Stage->SpecToWorld(SpecCenter));
		AEFPExplosive* E = World->SpawnActorDeferred<AEFPExplosive>(AEFPExplosive::StaticClass(), Xf, Stage);
		E->Bind(Stage);
		E->FinishSpawning(Xf);
#if WITH_EDITOR
		E->SetActorLabel(Label);
#endif
		AEFPStage* S = Stage;
		E->OnExploded.AddLambda([S](AEFPExplosive* X) { if (IsValid(S)) S->OnExplosion.Broadcast(X); });
		Stage->AdoptBody(E);
		return E;
	}

	/** Steps until Pred is true or Seconds run out. Returns whether it became true. */
	template <typename F>
	bool StepUntil(float Seconds, F&& Pred, float Dt = 0.02f)
	{
		for (float T = 0.f; T < Seconds; T += Dt)
		{
			if (Pred()) return true;
			Frame(Dt);
		}
		return Pred();
	}
};

#endif
