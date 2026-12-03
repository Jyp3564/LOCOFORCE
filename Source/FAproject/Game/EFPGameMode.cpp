#include "Game/EFPGameMode.h"
#include "Game/EFPPlayerController.h"
#include "Game/EFPHUD.h"
#include "Game/EFPRecords.h"
#include "Game/EFPToonLook.h"
#include "Game/EFPCharacterSelect.h"
#include "Game/EFPCharacterLights.h"
#include "Game/EFPTitleScene.h"
#include "Game/EFPForge.h"
#include "Game/EFPForgeNpcAnimInstance.h"
#include "Game/EFPPoster.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Core/EFPAssets.h"
#include "Misc/App.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Player/EFPLaunchRail.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKickComponent.h"
#include "Train/EFPTrain.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPBlockPiece.h"
#include "Destruction/EFPBodySlicer.h"
#include "Destruction/EFPExplosive.h"
#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTuning.h"
#include "Core/EFPSound.h"
#include "Components/AudioComponent.h"
#include "Core/EFPCollision.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "MaterialShared.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogEFPFlow, Log, All);

namespace
{
	const FLinearColor PopGreen(0.35f, 1.f, 0.45f), PopYellow(1.f, 0.85f, 0.2f), PopGrey(0.85f, 0.85f, 0.85f);
	const FLinearColor PopSea(0.4f, 0.8f, 1.f);
}

AEFPGameMode::AEFPGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PlayerControllerClass = AEFPPlayerController::StaticClass();
	HUDClass = AEFPHUD::StaticClass();
	DefaultPawnClass = nullptr;
}

void AEFPGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (UGameplayStatics::HasOption(Options, TEXT("Stage")))
		StartStage = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Stage"), 1) - 1, 0, EFPStages::Num() - 1);
	// the dev test level (PIE names the map UEDPIE_0_EFP_DevTest)
	bDevLevel = MapName.Contains(TEXT("EFP_DevTest")) || UGameplayStatics::HasOption(Options, TEXT("Dev"));
}

void AEFPGameMode::PreloadFx()
{
	EFPSound::Preload();
	// Loaded now rather than on first use (a hitch, and an empty first frame), held for the session, and each played
	// once far below the world and let go at once: that readies its shaders and leaves a component in the pool.
	const FEFPTuning& T = FEFPTuning::Get();
	const FString Paths[] = {
		T.KickBlastSystem, T.SonicBoomSystem, T.SonicBoomDistortion, T.LegTrailSystem,
		TEXT("/Game/SlashTrail_SoftTofu/Niagara/Wind/NS_Hit_Wind_Once.NS_Hit_Wind_Once"),
		TEXT("/Game/SlashTrail_SoftTofu/Niagara/Basic/NS_AuraFX_Basic.NS_AuraFX_Basic"),
	};
	for (const FString& P : Paths)
	{
		UNiagaraSystem* S = LoadObject<UNiagaraSystem>(nullptr, *P);
		if (!S) continue;
		PreloadedFx.Add(S);
		if (UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), S, FVector(0.0, 0.0, -1.0e6), FRotator::ZeroRotator,
			FVector(1), true, true, ENCPoolMethod::AutoRelease))
			C->DeactivateImmediate();
	}
}

void AEFPGameMode::AddReadabilityPostProcess()
{
	// Targets behind something show through it as a striped silhouette in their kind's colour (they render custom
	// depth with their kind as the stencil; Tools/Env/make_readability_materials.py). Low key and always on, rather
	// than an x-ray mode to hold (the report's Arkham lesson).
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_HiddenTargets.M_EFP_HiddenTargets"));
	// The briefing and scouting screens lay what is outside the work zone a little darker (spec 지역 배경, 2026-11-21;
	// Tools/Env/make_zone_dim_material.py): a dynamic instance, set per stage and faded in and out (UpdateZoneDim).
	UMaterialInterface* Dim = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_ZoneDim.M_EFP_ZoneDim"));
	if (!M && !Dim && !LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_SlowTime.M_EFP_SlowTime"))) return;
	FActorSpawnParameters P;
	P.Name = TEXT("EFP_ReadabilityPostProcess");
	P.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	APostProcessVolume* V = GetWorld()->SpawnActor<APostProcessVolume>(P);
	if (!V) return;
	V->bUnbound = true;
	V->Priority = 10.f;
	if (Dim)
	{
		ZoneDimMat = UMaterialInstanceDynamic::Create(Dim, this);
		ZoneDimMat->SetScalarParameterValue(TEXT("Amount"), 0.f);
		V->Settings.AddBlendable(ZoneDimMat, 1.f);
	}
	if (M) V->Settings.AddBlendable(M, 1.f);
	// Grandma's slow time on screen (the user, 2026-11-26; Tools/Env/make_slow_time.py): off (weight 0) until she uses it.
	if (UMaterialInterface* Slow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_SlowTime.M_EFP_SlowTime")))
	{
		SlowTimeMat = UMaterialInstanceDynamic::Create(Slow, this);
		// Its shaders ready now, at the start: a post-process material used before they are is drawn as the engine's
		// default one (a grey stone border round the screen) - seen once on the first use in an editor run, 2026-11-26.
#if WITH_EDITOR
		Slow->EnsureIsComplete();
#endif
		V->Settings.AddBlendable(SlowTimeMat, 0.f);
		SlowTimeVolume = V;
	}
}

void AEFPGameMode::SetZoneDimStage()
{
	// The zone's rectangle (spec x, z, m) in the world: its middle, the way its spec-x side runs, its half sizes.
	// (2026-12-03: a stage on two islands has a zone each - two rectangles, the sea between them dimmed too)
	const FEFPStageDef& S = EFPStages::Get(StageIndex);
	const TArray<FBox2D> Zones = AEFPStage::ZoneBoxes(S);
	bZoneDimStage = S.bZone && Zones.Num() > 0 && Zones[0].bIsValid && Stage;
	if (!ZoneDimMat || !bZoneDimStage) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector Along = Stage->GetActorQuat().RotateVector(EFP::ToUE(FVector(1, 0, 0))).GetSafeNormal2D();
	ZoneDimMat->SetVectorParameterValue(TEXT("ZoneAxis"), FLinearColor((float)Along.X, (float)Along.Y, 0.f));
	for (int32 I = 0; I < 2; I++)
	{
		const TCHAR* Center = I == 0 ? TEXT("ZoneCenter") : TEXT("Zone2Center");
		const TCHAR* HalfName = I == 0 ? TEXT("ZoneHalf") : TEXT("Zone2Half");
		if (!Zones.IsValidIndex(I) || !Zones[I].bIsValid)
		{
			ZoneDimMat->SetVectorParameterValue(HalfName, FLinearColor(0.f, 0.f, 0.f)); // (none)
			continue;
		}
		const FVector2D C = Zones[I].GetCenter(), Half = Zones[I].GetExtent();
		const FVector Mid = Stage->SpecToWorld(FVector(C.X, 0.f, C.Y));
		ZoneDimMat->SetVectorParameterValue(Center, FLinearColor((float)Mid.X, (float)Mid.Y, 0.f));
		// (the side square to the axis is the spec's z: the material turns the axis +90° for it)
		ZoneDimMat->SetVectorParameterValue(HalfName, FLinearColor((float)(Half.X * EFP::M), (float)(Half.Y * EFP::M), 0.f));
	}
	ZoneDimMat->SetScalarParameterValue(TEXT("Dim"), T.ZoneDimAmount);
	ZoneDimMat->SetScalarParameterValue(TEXT("Soft"), (float)(T.ZoneDimSoftEdge * EFP::M));
}

void AEFPGameMode::UpdateZoneDim()
{
	// In while the structure is shown off (the briefing look, scouting), out once the sortie starts; real time.
	const double Now = GetWorld()->GetRealTimeSeconds();
	const float Dt = ZoneDimLast > 0.0 ? (float)FMath::Min(Now - ZoneDimLast, 0.25) : 0.f;
	ZoneDimLast = Now;
	const bool bWant = bZoneDimStage && (Flow == EEFPFlowState::Observe || Flow == EEFPFlowState::Scout);
	ZoneDim = FMath::FInterpConstantTo(ZoneDim, bWant ? 1.f : 0.f, Dt, 1.f / FMath::Max(0.01f, FEFPTuning::Get().ZoneDimFadeTime));
	if (ZoneDimMat) ZoneDimMat->SetScalarParameterValue(TEXT("Amount"), ZoneDim);
}

void AEFPGameMode::BeginPlay()
{
	Super::BeginPlay();
	PreloadFx();
	AddReadabilityPostProcess();
	UWorld* World = GetWorld();
	Stage = World->SpawnActor<AEFPStage>(FVector::ZeroVector, FRotator::ZeroRotator);
	// The anime look: on unless -EFPToon=Off (photos of the realistic one); T toggles it in game.
	ToonLook = World->SpawnActor<AEFPToonLook>();
	{
		FString L;
		ToonLook->SetEnabled(!(FParse::Value(FCommandLine::Get(), TEXT("EFPToon="), L) && L.Equals(TEXT("Off"), ESearchCase::IgnoreCase)));
	}
	// the playable characters' own lights, following the camera
	World->SpawnActor<AEFPCharacterLights>();
	Rail = World->SpawnActor<AEFPLaunchRail>();
	// The train never stops; the rail rides on it, at its island side, always pointing at the island centre.
	Train = World->SpawnActor<AEFPTrain>();
	Train->SetOrbit(Stage->GetActorLocation(), FEFPTuning::Get().TrainStartBearing);
	Rail->PlaceAtBearing(Stage->GetActorLocation(), Train->GetBearingDeg());
	Rail->AttachToActor(Train, FAttachmentTransformRules::KeepWorldTransform);

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Trooper = World->SpawnActor<AEFPPlayer>(Rail->GetPadStart(), FRotator::ZeroRotator, P);
	// On the moving rail the trooper must step after the train has.
	Trooper->AddTickPrerequisiteActor(Train);
	Trooper->AddTickPrerequisiteActor(this); // (and after the deck has turned this frame)
	Trooper->OnLaunched.AddUObject(this, &AEFPGameMode::HandleLaunched);
	// Where to go from is picked by when: the train goes round until the trooper starts gathering power, then stops.
	Trooper->OnGaugeStarted.AddWeakLambda(this, [this]() { Train->SetHover(true, FEFPTuning::Get().TrainStopTime); });
	Trooper->OnAttemptEnded.AddWeakLambda(this, [this](EEFPAttemptEnd R) { HandleAttemptEnded((uint8)R); });
	Trooper->OnGaugeResolved.AddWeakLambda(this, [this](EGaugeGrade G)
	{
		AttemptGrade = G;
		if (G == EGaugeGrade::Perfect) Popup(TEXT("PERFECT!"), PopGreen, true);
		else if (G == EGaugeGrade::Good) Popup(TEXT("GOOD"), PopYellow, true);
		else Popup(TEXT("OK"), PopGrey, true);
	});
	// (No "고공 강타" popup any more, 2026-11-21: the power isn't written on screen; the momentum VFX show it.)
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) PC->Possess(Trooper);

	Stage->OnTargetKilled.AddUObject(this, &AEFPGameMode::HandleTargetKilled);
	// (A weak point pays when it breaks, as a kill: no coins for the blows before - the coins are per weak point.)
	Stage->OnBonusKill.AddWeakLambda(this, [this](AEFPTarget*)
	{
		if (Flow == EEFPFlowState::Result) return;
		Run.ExposedDirect(AttemptMultiplier());
		Popup(TEXT("BONUS!"), PopYellow);
	});
	Stage->OnRingOut.AddWeakLambda(this, [this](AEFPTarget*)
	{
		Popup(TEXT("SPLASH!"), PopSea);
	});
	// (blocks pay no coins)

	// The screen shake setting (H): the one kept from last time; -EFPShake=0|1|2 (dev) sets it for this run.
	{
		int32 Level = 2;
		if (!FParse::Value(FCommandLine::Get(), TEXT("EFPShake="), Level) && !GIsAutomationTesting && GetGameInstance())
			if (const UEFPRecords* R = UEFPRecords::Load()) Level = R->ShakeLevel;
		ShakeLevel = FMath::Clamp(Level, 0, 2);
		ApplyShakeLevel();
	}

	// Who plays: -EFPCharacter=<Id>, else the one picked last time, else the trooper; playing for real, the character
	// select comes before the first look at the structure.
	{
		FString Id;
		const bool bForced = FParse::Value(FCommandLine::Get(), TEXT("EFPCharacter="), Id);
		int32 Pick = bForced ? EFPAssets::FindCharacter(Id) : INDEX_NONE;
		if (!bForced && !GIsAutomationTesting && GetGameInstance())
			if (const UEFPRecords* R = UEFPRecords::Load()) Pick = EFPAssets::FindCharacter(R->Character);
		CharacterIndex = FMath::Max(0, Pick);
		Trooper->SetCharacter(CharacterIndex);
		// (her own weapon only, 2026-12-03 - ResetRun again when the select changes who)
		Run.OnlyWeapon(CharacterWeapon());
		PickedWeapon = CharacterWeapon();
		bSelectPending = !bForced && OffersSelect();
	}
#if !UE_BUILD_SHIPPING
	// Dev, a run part way along (photos of the 강화 aura and the upgrade screen): -EFPLevels=kick,katana (강화 levels; a
	// katana level gives the katana), -EFPCoins=n, -EFPAbilityLevel=n, -EFPBonusAttempts=n.
	{
		FString L;
		if (FParse::Value(FCommandLine::Get(), TEXT("EFPLevels="), L, false))
		{
			TArray<FString> Parts;
			L.ParseIntoArray(Parts, TEXT(","));
			if (Parts.Num() > 0) Run.Levels[0] = FMath::Clamp(FCString::Atoi(*Parts[0]), 0, EFPGrowth::MaxLevel());
			if (Parts.Num() > 1)
			{
				Run.Grant(EEFPWeapon::Katana);
				Run.Levels[1] = FMath::Clamp(FCString::Atoi(*Parts[1]), 0, EFPGrowth::MaxLevel());
			}
		}
		FParse::Value(FCommandLine::Get(), TEXT("EFPCoins="), Run.Coins);
		FParse::Value(FCommandLine::Get(), TEXT("EFPAbilityLevel="), Run.AbilityLevel);
		FParse::Value(FCommandLine::Get(), TEXT("EFPBonusAttempts="), Run.BonusAttempts);
	}
#endif
	bTitlePending = !bDevLevel && OffersTitle();
	LoadStage(StartStage);
#if !UE_BUILD_SHIPPING
	// Dev: -EFPPoster stages the cover picture (AEFPPosterScene; with -EFPNoTitle -EFPNoSelect and -EFPShots).
	if (FParse::Param(FCommandLine::Get(), TEXT("EFPPoster")))
	{
		FActorSpawnParameters PosterSpawn;
		PosterSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AEFPPosterScene* Poster = GetWorld()->SpawnActor<AEFPPosterScene>(FVector::ZeroVector, FRotator::ZeroRotator, PosterSpawn))
		{
			Poster->Build(Train);
			if (Trooper) Trooper->SetBodyShown(false);
		}
	}
#endif
}

// ----- The dev test level -----

EEFPWeapon AEFPGameMode::CharacterWeapon() const
{
	return EFPAssets::Character(CharacterIndex).bKatana ? EEFPWeapon::Katana : EEFPWeapon::Kick;
}

void AEFPGameMode::PlayAs(int32 InCharacterIndex)
{
	CharacterIndex = FMath::Clamp(InCharacterIndex, 0, EFPAssets::NumCharacters() - 1);
	if (Trooper) Trooper->SetCharacter(CharacterIndex);
	ResetRun();
	ApplyRun();
	if (Trooper) Trooper->SetWeapon(PickedWeapon);
}

void AEFPGameMode::ResetRun()
{
	const int32 Kick = Run.Levels[0], Katana = Run.Levels[1];
	Run.Reset();
	// Each character keeps her own weapon, the run through (the user, 2026-12-03: 무대 류 the kick, 할머니 the katana;
	// both to pick from on the train before). The dev level keeps its levels.
	Run.OnlyWeapon(CharacterWeapon());
	PickedWeapon = CharacterWeapon();
	if (!bDevLevel) return;
	Run.Levels[0] = Kick;
	Run.Levels[1] = Katana;
}

void AEFPGameMode::ToggleDevMenu(EDevMenu Menu)
{
	if (!bDevLevel) return;
	DevMenu = DevMenu == Menu ? EDevMenu::None : Menu;
	if (DevMenu == EDevMenu::Stages) DevStagePick = StageIndex;
	else if (DevMenu == EDevMenu::Levels) DevWeapon = Trooper && Run.Has(Trooper->GetWeapon()) ? Trooper->GetWeapon() : EEFPWeapon::Kick;
}

void AEFPGameMode::DevMenuStep(int32 DX, int32 DY)
{
	if (DevMenu == EDevMenu::Stages)
	{
		const int32 N = EFPStages::Num();
		DevStagePick = ((DevStagePick + DX + DY * DevStageColumns) % N + N) % N;
	}
	else if (DevMenu == EDevMenu::Levels)
	{
		if (DY != 0) DevPickWeapon(DevWeapon == EEFPWeapon::Kick ? EEFPWeapon::Katana : EEFPWeapon::Kick);
		if (DX != 0) DevSetLevel(DevWeapon, Run.Level(DevWeapon) + DX);
	}
}

void AEFPGameMode::DevMenuConfirm()
{
	if (DevMenu == EDevMenu::Stages) DevGoStage(DevStagePick);
	else CloseDevMenu();
}

void AEFPGameMode::DevGoStage(int32 Index)
{
	if (!bDevLevel || Index < 0 || Index >= EFPStages::Num()) return;
	CloseDevMenu();
	UE_LOG(LogEFPFlow, Log, TEXT("Dev: to stage %s"), *EFPStages::Get(Index).Code);
	LoadStage(Index);
}

void AEFPGameMode::DevPickWeapon(EEFPWeapon W)
{
	if (!bDevLevel || !Run.Has(W)) return;
	DevWeapon = W;
	// in hand where the game lets it change: scouting, and on the anvil
	if (Flow == EEFPFlowState::Upgrade) PickUpgradeWeapon(W);
	else ChooseWeapon(W);
}

void AEFPGameMode::DevSetLevel(EEFPWeapon W, int32 Level)
{
	if (!bDevLevel || !Run.Has(W)) return;
	DevPickWeapon(W);
	Level = FMath::Clamp(Level, 0, EFPGrowth::MaxLevel());
	if (Level == Run.Level(W)) return;
	Run.Levels[(int32)W] = Level;
	ApplyRun();
	if (Forge && Flow == EEFPFlowState::Upgrade) Forge->SetLevel(Run.Level(UpgradeWeapon));
	EFPSound::Play(this, EEFPSfx::Pop, 0.5f, 0.9f + 0.05f * Level);
	UE_LOG(LogEFPFlow, Log, TEXT("Dev: %s +%d"), EFPGrowth::WeaponName(W), Level);
}

bool AEFPGameMode::OffersTitle()
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Param(Cmd, TEXT("EFPTitle"))) return true; // (photos of it)
	return !FParse::Param(Cmd, TEXT("EFPNoTitle")) && PlayingForReal();
}

// ----- The title screen -----

const TCHAR* AEFPGameMode::TitleItemName(int32 Index)
{
	static const TCHAR* Names[] = { TEXT("MULTIPLAYER"), TEXT("SINGLE PLAYER"), TEXT("SETTINGS"), TEXT("QUIT") };
	return Names[FMath::Clamp(Index, 0, (int32)ETitleItem::Num - 1)];
}

void AEFPGameMode::EnterTitle()
{
	// The film flies the train itself (aerobatics, AEFPTitleScene takes it off its circle), the deck lying along the
	// flatcars (the user: not turned across), the trooper waits unseen.
	// (a film already running gives the train and the deck back first: the deck rides the flatcars' own pivot in it)
	if (TitleScene)
	{
		TitleScene->Destroy();
		TitleScene = nullptr;
	}
	Train->SetHover(false, 0.f);
	Rail->SetTurn(0.f);
	Trooper->SetCourse(Rail->BuildRidePath(), Stage->GetActorLocation(), Rail->GetRootComponent());
	Trooper->ResetToStart();
	Trooper->SetWeapon(EEFPWeapon::Kick);
	Trooper->SetBodyShown(false);
	if (!TitleScene)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		TitleScene = GetWorld()->SpawnActor<AEFPTitleScene>(Stage->GetActorLocation(), FRotator::ZeroRotator, P);
		TitleScene->Build(Train, Rail, Stage->GetActorLocation());
	}
	else TitleScene->Restart();
	EnterPhase(EEFPFlowState::Title);
	UE_LOG(LogEFPFlow, Log, TEXT("Title screen"));
}

void AEFPGameMode::StepTitle(int32 Step)
{
	const int32 N = (int32)ETitleItem::Num;
	if (Flow != EEFPFlowState::Title || Step == 0) return;
	// (past the greyed-out ones)
	int32 Next = TitlePick;
	for (int32 i = 0; i < N; i++)
	{
		Next = ((Next + Step) % N + N) % N;
		if (IsTitleItemEnabled(Next)) break;
	}
	PickTitle(Next);
}

bool AEFPGameMode::IsTitleItemEnabled(int32 Index)
{
	// 멀티 플레이 is there to see, greyed out, and can't be picked (the user, 2026-12-01).
	return Index != (int32)ETitleItem::Multi;
}

void AEFPGameMode::PickTitle(int32 Index)
{
	if (Flow != EEFPFlowState::Title || Index < 0 || Index >= (int32)ETitleItem::Num || Index == TitlePick || !IsTitleItemEnabled(Index)) return;
	TitlePick = Index;
	TitleChangeTime = GetWorld()->GetRealTimeSeconds(); // (no click: the title has the train running only, the user)
}

void AEFPGameMode::ChooseTitle(int32 Index)
{
	if (Flow != EEFPFlowState::Title || GetPhaseElapsed() < FEFPTuning::Get().TitleConfirmAfter) return;
	if (Index >= 0 && Index < (int32)ETitleItem::Num)
	{
		if (!IsTitleItemEnabled(Index)) return;
		TitlePick = Index;
	}
	if (!IsTitleItemEnabled(TitlePick)) return;
	TitleChangeTime = GetWorld()->GetRealTimeSeconds();
	switch ((ETitleItem)TitlePick)
	{
	case ETitleItem::Settings:
		if (AEFPPlayerController* PC = Cast<AEFPPlayerController>(GetWorld()->GetFirstPlayerController())) PC->OpenSettings();
		return;
	case ETitleItem::Quit:
		UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
		return;
	default:
		break;
	}
	// 싱글 플레이: on to the character select, as a game without the title starts
	bTitlePending = false;
	Popups.Reset();
	if (TitleScene)
	{
		TitleScene->Destroy();
		TitleScene = nullptr;
	}
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->ResetAll();
	UE_LOG(LogEFPFlow, Log, TEXT("Title: single play"));
	if (bSelectPending)
	{
		EnterSelect();
		return;
	}
	bFullSortie = true;
	BeginAttempt(true);
}

bool AEFPGameMode::OffersSelect()
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Param(Cmd, TEXT("EFPSelect"))) return true; // (photos of it)
	return !FParse::Param(Cmd, TEXT("EFPNoSelect")) && PlayingForReal();
}

bool AEFPGameMode::PlayingForReal()
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FApp::CanEverRender() || GIsAutomationTesting) return false;
	// dev runs that drive the game or the camera themselves
	for (const TCHAR* P : { TEXT("EFPAutoPlay"), TEXT("EFPShotsQuit"), TEXT("EFPPhotoRail"), TEXT("EFPHandCam"), TEXT("EFPSlashTest") })
		if (FParse::Param(Cmd, P)) return false;
	FString V;
	for (const TCHAR* K : { TEXT("EFPPhoto="), TEXT("EFPKillAt="), TEXT("EFPDeathDemo="), TEXT("EFPCutAt="), TEXT("EFPCutFrames="), TEXT("EFPCutShots="), TEXT("EFPKickFrames="), TEXT("EFPShockFrames=") })
		if (FParse::Value(Cmd, K, V)) return false;
	return true;
}

// ----- The character select -----

void AEFPGameMode::EnterSelect()
{
	// The train waits at the start; the trooper waits unseen at the rail start; the selectable characters sit in the
	// train's last car (2026-11-29), nobody picked yet.
	Train->SetHover(true, 0.f);
	Rail->SetTurn(1.f); // (the row stands on the deck turned across the cars)
	Trooper->SetCourse(Rail->BuildRidePath(), Stage->GetActorLocation(), Rail->GetRootComponent());
	Trooper->ResetToStart();
	Trooper->SetWeapon(EEFPWeapon::Kick); // (no sword showing either)
	Trooper->SetBodyShown(false);
	if (!CharacterSelect)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		USceneComponent* Car = Train->GetCarPivot(AEFPTrain::NumCars - 1);
		CharacterSelect = GetWorld()->SpawnActor<AEFPCharacterSelect>(Car->GetComponentLocation(), Car->GetComponentRotation(), P);
		CharacterSelect->AttachToComponent(Car, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		CharacterSelect->Build();
	}
	// (one the select doesn't offer - Ryu, remembered from before 2026-11-29 - gives way to the first that it does)
	if (EFPAssets::SelectSlotOf(CharacterIndex) == INDEX_NONE) CharacterIndex = EFPAssets::SelectableCharacter(0);
	bCharacterShown = false;
	CharacterSelect->SetPicked(INDEX_NONE);
	EnterPhase(EEFPFlowState::Select);
	UE_LOG(LogEFPFlow, Log, TEXT("Character select (%s picked)"), EFPAssets::Character(CharacterIndex).Id);
}

void AEFPGameMode::StepCharacter(int32 Step)
{
	const int32 N = EFPAssets::NumSelectable();
	if (Flow != EEFPFlowState::Select || Step == 0 || N <= 0) return;
	// (from the wide shot the first step shows the one remembered)
	const int32 Slot = FMath::Max(0, EFPAssets::SelectSlotOf(CharacterIndex));
	PickCharacter(bCharacterShown ? ((Slot + Step) % N + N) % N : Slot);
}

void AEFPGameMode::PickCharacter(int32 Slot)
{
	if (Flow != EEFPFlowState::Select || Slot < 0 || Slot >= EFPAssets::NumSelectable()) return;
	const int32 Index = EFPAssets::SelectableCharacter(Slot);
	if (Index == CharacterIndex && bCharacterShown) return;
	CharacterIndex = Index;
	bCharacterShown = true;
	CharacterChangeTime = GetWorld()->GetRealTimeSeconds();
	if (CharacterSelect) CharacterSelect->SetPicked(Slot);
	// (no sound on the pick, nor on going back: the thud didn't fit, the user 2026-11-29)
}

void AEFPGameMode::ShowAllCharacters()
{
	if (Flow != EEFPFlowState::Select || !bCharacterShown) return;
	bCharacterShown = false;
	CharacterChangeTime = GetWorld()->GetRealTimeSeconds();
	if (CharacterSelect) CharacterSelect->SetPicked(INDEX_NONE);
}

void AEFPGameMode::ConfirmCharacter()
{
	if (Flow != EEFPFlowState::Select || GetPhaseElapsed() < FEFPTuning::Get().SelectConfirmAfter) return;
	if (!bCharacterShown)
	{
		// nobody picked yet: the first Space shows the one remembered, the next starts with her
		PickCharacter(FMath::Max(0, EFPAssets::SelectSlotOf(CharacterIndex)));
		return;
	}
	bSelectPending = false;
	Trooper->SetCharacter(CharacterIndex);
	// the character is the run's from here (changing it means a new run)
	ResetRun();
	ApplyRun();
	Trooper->SetBodyShown(true);
	if (GetGameInstance() && !GIsAutomationTesting)
		if (UEFPRecords* R = UEFPRecords::Load())
		{
			R->Character = EFPAssets::Character(CharacterIndex).Id;
			R->Save();
		}
	if (CharacterSelect)
	{
		CharacterSelect->Destroy();
		CharacterSelect = nullptr;
	}
	// (no sound as the stage comes up any more - the weapon-draw "스릉" here; the user, 2026-12-03)
	UE_LOG(LogEFPFlow, Log, TEXT("Playing as %s"), EFPAssets::Character(CharacterIndex).Id);
	// on to the first look at the structure, as a game without the screen starts
	bFullSortie = true;
	BeginAttempt(true);
}

// ----- Stage and attempts -----

void AEFPGameMode::LoadStage(int32 Index, bool bRetry)
{
	StageIndex = FMath::Clamp(Index, 0, EFPStages::Num() - 1);
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->ResetAll();
	Stage->BuildStage(StageIndex);
	if (ToonLook) ToonLook->ApplyToStage(Stage); // the rebuilt sea wears the look's water
	SetZoneDimStage();
	// A stage starts with the train at the front again (and a boss that faces the sortie faces it).
	Train->SetOrbit(Stage->GetActorLocation(), FEFPTuning::Get().TrainStartBearing);
	if (Stage->TurnsToFace()) Stage->SetFacing(AEFPStage::DocBearingOfYaw(Train->GetBearingDeg()));
	AttemptsLeft = Run.Attempts();
	AttemptsUsed = 0;
	bCleared = false;
	Result = EResult::StageClear;
	Payout = FEFPRun::FPayout();
	bGotWeapon = false;
	bRewardPending = bRewardWeapon = false;
	bGrowActive = false;
	Run.BeginStage();
	UnstageUpgrade();
	if (Forge)
	{
		Forge->Destroy();
		Forge = nullptr;
	}
	if (!Run.Has(PickedWeapon)) PickedWeapon = CharacterWeapon();
	ApplyRun();
	Popups.Reset();
	KillPops.Reset();
	KillStops = 0;
	LastKillStop = -1e9;
	LastKill = nullptr;
	UE_LOG(LogEFPFlow, Log, TEXT("Stage %s loaded%s: %d targets"), *EFPStages::Get(StageIndex).Code, bRetry ? TEXT(" (retry)") : TEXT(""),
		Stage->RemainingTargets());
	// First time in: a look at the structure, then scouting and the full cut. R: straight to scouting, the short cut.
	bFullSortie = !bRetry;
	if (bTitlePending)
	{
		EnterTitle();
		return;
	}
	if (TitleScene)
	{
		TitleScene->Destroy();
		TitleScene = nullptr;
	}
	if (bSelectPending)
	{
		EnterSelect();
		return;
	}
	BeginAttempt(!bRetry);
}

void AEFPGameMode::RestartStage()
{
	LoadStage(StageIndex, true);
}

void AEFPGameMode::NextStage()
{
	if (Flow == EEFPFlowState::Result && IsRunOver())
	{
		StartNewRun();
		return;
	}
	if ((Flow == EEFPFlowState::Result || Flow == EEFPFlowState::Upgrade) && bCleared && !bRewardPending
		&& !IsLastStage())
		LoadStage(StageIndex + 1);
}

bool AEFPGameMode::IsLastStage() const
{
	return StageIndex >= FMath::Min(EFPGrowth::RunStages, EFPStages::Num()) - 1;
}

// ----- The run -----

void AEFPGameMode::ApplyRun()
{
	if (!Trooper) return;
	const float Grow = bGrowActive ? EFPGrowth::GrowScale(Run.AbilityLevel) : 1.f;
	Trooper->SetWeaponStats(Run.Stats(Grow));
	Trooper->SetAuraLevels(Run.Level(EEFPWeapon::Kick), Run.Level(EEFPWeapon::Katana));
}

void AEFPGameMode::StartNewRun()
{
	// Everything got is lost; the first stage again - and, playing for real, the character select before it (the
	// character is picked for the run, so this is where it can change).
	UE_LOG(LogEFPFlow, Log, TEXT("New run (the last one %s at %s)"), Result == EResult::RunCleared ? TEXT("cleared") : TEXT("ended"),
		*EFPStages::Get(StageIndex).Code);
	ResetRun();
	// (the dev level: the same stage again, the same character)
	bSelectPending = !bDevLevel && OffersSelect();
	LoadStage(bDevLevel ? StageIndex : 0);
}

bool AEFPGameMode::CanTakeReward(EEFPBossReward R) const
{
	if (!bRewardPending) return false;
	if (R == EEFPBossReward::Ability && GetAbility() == EEFPAbility::None) return false; // (nothing to level up)
	if (R != EEFPBossReward::Weapon) return Run.CanTakeReward(R, EEFPWeapon::Kick);
	return Run.CanUpgrade(EEFPWeapon::Kick) || Run.CanUpgrade(EEFPWeapon::Katana);
}

void AEFPGameMode::ChooseReward(EEFPBossReward R)
{
	if (Flow != EEFPFlowState::Result || !bRewardPending || bRewardWeapon || !CanTakeReward(R)) return;
	if (R == EEFPBossReward::Weapon)
	{
		// (on the character's own weapon - no "which weapon" step since 2026-12-03, each character keeps hers)
		bRewardWeapon = true;
		ChooseRewardWeapon(PickedWeapon);
		return;
	}
	Run.TakeReward(R, EEFPWeapon::Kick);
	bRewardPending = false;
	Popup(EFPGrowth::RewardName(R), PopGreen);
	UE_LOG(LogEFPFlow, Log, TEXT("Boss reward: %s"), EFPGrowth::RewardName(R));
	FinishClear();
	ApplyRun();
}

void AEFPGameMode::ChooseRewardWeapon(EEFPWeapon W)
{
	if (Flow != EEFPFlowState::Result || !bRewardPending || !bRewardWeapon || !Run.TakeReward(EEFPBossReward::Weapon, W)) return;
	bRewardPending = bRewardWeapon = false;
	Popup(FString::Printf(TEXT("%s +%d"), EFPGrowth::WeaponName(W), Run.Level(W)), PopGreen);
	UE_LOG(LogEFPFlow, Log, TEXT("Boss reward: %s +1 (now +%d)"), EFPGrowth::WeaponName(W), Run.Level(W));
	FinishClear();
	ApplyRun();
}

void AEFPGameMode::CancelRewardWeapon()
{
	bRewardWeapon = false;
}

void AEFPGameMode::FinishClear()
{
	if (IsLastStage()) Result = EResult::RunCleared;
}

bool AEFPGameMode::CanUpgradeNow() const
{
	return Flow == EEFPFlowState::Result && bCleared && !bRewardPending && Result == EResult::StageClear;
}

void AEFPGameMode::EnterUpgrade()
{
	if (!CanUpgradeNow()) return;
	// The camera goes to the deck; the anvil and the NPC pop onto it beside the trooper, back on the rail start holding
	// the weapon to upgrade (so its aura shows as it grows).
	Train->SetHover(true, 0.f);
	Rail->SetTurn(1.f);
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->ResetAll();
	Trooper->SetCourse(Rail->BuildRidePath(), Stage->GetActorLocation(), Rail->GetRootComponent());
	Trooper->ResetToStart();
	UpgradeWeapon = CharacterWeapon(); // (her own weapon, 2026-12-03)
	Trooper->SetWeapon(UpgradeWeapon);
	Trooper->SetBodyShown(true);
	if (!Forge)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Forge = GetWorld()->SpawnActor<AEFPForge>(Rail->GetActorLocation(), Rail->GetActorRotation(), P);
		Forge->AttachToActor(Rail, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	Forge->Pop();
	StageUpgradeWeapon();
	EFPSound::Play(this, EEFPSfx::Pop, 0.7f);
	Popups.Reset();
	EnterPhase(EEFPFlowState::Upgrade);
	UE_LOG(LogEFPFlow, Log, TEXT("Upgrade: %d coins, kick +%d, katana %s"), Run.Coins, Run.Level(EEFPWeapon::Kick),
		Run.Has(EEFPWeapon::Katana) ? *FString::Printf(TEXT("+%d"), Run.Level(EEFPWeapon::Katana)) : TEXT("not had"));
}

void AEFPGameMode::PickUpgradeWeapon(EEFPWeapon W)
{
	if (Flow != EEFPFlowState::Upgrade || !Run.Has(W) || W == UpgradeWeapon) return;
	UpgradeWeapon = W;
	Trooper->SetWeapon(W);
	StageUpgradeWeapon();
	if (W == EEFPWeapon::Katana) EFPSound::Play(this, EEFPSfx::Draw, 0.6f);
	else EFPSound::Play(this, EEFPSfx::Land, 0.55f, 1.15f);
}

EEFPUpgradeResult AEFPGameMode::Upgrade(bool bSure)
{
	if (Flow != EEFPFlowState::Upgrade) return EEFPUpgradeResult::NotOwned;
	const int32 Was = Run.Level(UpgradeWeapon);
	const float Roll = ForcedRoll >= 0.f ? ForcedRoll : FMath::FRand();
	ForcedRoll = -1.f;
	const EEFPUpgradeResult R = Run.Upgrade(UpgradeWeapon, bSure, Roll);
	LastUpgrade = R;
	LastUpgradeTime = GetWorld()->GetRealTimeSeconds();
	// her hammer comes down on it twice ("깡깡") - a 강화 tried (not a refused one)
	if (Forge && (R == EEFPUpgradeResult::Success || R == EEFPUpgradeResult::Failed)) Forge->Strike();
	const TCHAR* Name = EFPGrowth::WeaponName(UpgradeWeapon);
	switch (R)
	{
	case EEFPUpgradeResult::Success:
		Popup(FString::Printf(TEXT("Upgrade success! %s +%d"), Name, Run.Level(UpgradeWeapon)), PopGreen);
		EFPSound::Play(this, EEFPSfx::KickHit, 0.6f, 1.3f);
		break;
	case EEFPUpgradeResult::Failed:
		Popup(FString::Printf(TEXT("Upgrade failed... %s +%d"), Name, Run.Level(UpgradeWeapon)), FLinearColor(1.f, 0.35f, 0.3f));
		EFPSound::Play(this, EEFPSfx::Land, 0.8f, 0.7f);
		break;
	case EEFPUpgradeResult::NoCoins:
		Popup(TEXT("Not enough coins"), PopGrey);
		break;
	case EEFPUpgradeResult::Maxed:
		Popup(TEXT("Already at max level"), PopGrey);
		break;
	default:
		break;
	}
	UE_LOG(LogEFPFlow, Log, TEXT("Upgrade %s (%s, roll %.2f): +%d -> +%d, %d coins left"), Name, bSure ? TEXT("sure") : TEXT("chance"), Roll,
		Was, Run.Level(UpgradeWeapon), Run.Coins);
	if (Forge) Forge->SetLevel(Run.Level(UpgradeWeapon));
	ApplyRun();
	return R;
}

void AEFPGameMode::StageUpgradeWeapon()
{
	// The weapon to upgrade on the anvil (the user, 2026-11-26): the katana laid on it; for the kick the character puts
	// her foot on it. The camera comes nearer the higher its level.
	if (!Forge || !Trooper) return;
	Forge->SetLevel(Run.Level(UpgradeWeapon));
	if (UpgradeWeapon == EEFPWeapon::Katana)
	{
		Trooper->SetStaged(nullptr, 0.f, FTransform::Identity);
		const FTransform Rest = Forge->KatanaRest();
		Trooper->LayBlade(&Rest);
		return;
	}
	Trooper->LayBlade(nullptr);
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector Foot = Forge->FootRest();
	UAnimSequence* Pose = EFPAssets::CharacterAnim(CharacterIndex, *T.ForgeKickPose);
	if (T.bForgeKickerPlaced) Trooper->SetStaged(Pose, T.ForgeKickPoseTime, Forge->KickerPlaced(), nullptr, true);
	else Trooper->SetStaged(Pose, T.ForgeKickPoseTime, Forge->KickerStand(), &Foot);
}

void AEFPGameMode::UnstageUpgrade()
{
	if (!Trooper) return;
	Trooper->SetStaged(nullptr, 0.f, FTransform::Identity);
	Trooper->LayBlade(nullptr);
}

// ----- The character's ability (E in the glide) -----

EEFPAbility AEFPGameMode::GetAbility() const
{
	if (!EFPGrowth::bAbilitiesOn) return EEFPAbility::None;
	return EFPGrowth::AbilityOf(EFPAssets::Character(CharacterIndex).Id);
}

bool AEFPGameMode::CanUseAbility() const
{
	const EEFPAbility A = GetAbility();
	if (A == EEFPAbility::None || Run.bAbilityUsed || Flow != EEFPFlowState::InFlight || !Trooper) return false;
	if (Trooper->GetState() != EEFPPlayerState::Gliding) return false;
	// (RyuPerf's growth is for the weapons other than the kick: with the kick in hand there is nothing to grow)
	return A != EEFPAbility::GrowWeapon || Trooper->GetWeapon() != EEFPWeapon::Kick;
}

void AEFPGameMode::UseAbility()
{
	if (!CanUseAbility()) return;
	Run.bAbilityUsed = true;
	AbilityTime = GetWorld()->GetRealTimeSeconds();
	const FEFPTuning& T = FEFPTuning::Get();
	if (GetAbility() == EEFPAbility::SlowTime)
	{
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->AbilitySlow(EFPGrowth::SlowTime(Run.AbilityLevel), T.AbilitySlowScale);
	}
	else
	{
		bGrowActive = true;
		ApplyRun();
	}
	UE_LOG(LogEFPFlow, Log, TEXT("Ability: %s (level %d)"), EFPGrowth::AbilityName(GetAbility()), Run.AbilityLevel);
}

bool AEFPGameMode::IsAbilityActive() const
{
	if (GetAbility() == EEFPAbility::GrowWeapon) return bGrowActive;
	const UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this);
	return GetAbility() == EEFPAbility::SlowTime && Time && Time->IsAbilitySlowActive();
}

float AEFPGameMode::AbilityActiveFraction() const
{
	if (!IsAbilityActive()) return 0.f;
	if (GetAbility() == EEFPAbility::GrowWeapon) return 1.f;
	const UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this);
	return Time ? FMath::Clamp(Time->AbilitySlowLeft() / FMath::Max(0.01f, EFPGrowth::SlowTime(Run.AbilityLevel)), 0.f, 1.f) : 0.f;
}

void AEFPGameMode::BeginAttempt(bool bObserve)
{
	AttemptGrade = EGaugeGrade::Normal;
	// (RyuPerf's growth lasts to the end of the sortie it was used in)
	if (bGrowActive)
	{
		bGrowActive = false;
		ApplyRun();
	}
	// On round again - unless the summary decided the bearing: then it holds there (2026-11-25).
	if (bHoldBearing) Train->SetHover(true, 0.f);
	else Train->SetHover(false, FEFPTuning::Get().TrainStopTime);
	bHoldBearing = false;
	// The first look at a stage: the deck lies along the flatcars until Space turns it to the island (2026-11-25);
	// every later attempt finds it turned.
	Rail->SetTurn(bObserve ? 0.f : 1.f);
	Rail->SetTurnMotor(0.f);
	DeckTurnStart = -1.0;
	// The sortie leaves from wherever the train is, on the move: the ride line is held in the rail's space and the
	// trooper is carried along on it (probed after the stage is built so it finds the rail top, not leftovers).
	Trooper->SetCourse(Rail->BuildRidePath(), Stage->GetActorLocation(), Rail->GetRootComponent());
	Trooper->ResetToStart();
	Trooper->SetWeapon(PickedWeapon);
	if (bObserve) EnterPhase(EEFPFlowState::Observe);
	else EnterScout();
}

bool AEFPGameMode::HasWeaponSelect() const
{
	return Run.NumOwned() > 1;
}

bool AEFPGameMode::CanPickWeapon() const
{
	return Flow == EEFPFlowState::Scout && HasWeaponSelect();
}

void AEFPGameMode::ChooseWeapon(EEFPWeapon InWeapon)
{
	if (!CanPickWeapon() || InWeapon == PickedWeapon || !Run.Has(InWeapon)) return;
	PickedWeapon = InWeapon;
	WeaponChangeTime = GetWorld()->GetRealTimeSeconds();
	// Seen at once: the trooper on the flatcar takes up the weapon's stance (and the HUD chip pops).
	Trooper->SetWeapon(PickedWeapon);
	if (PickedWeapon == EEFPWeapon::Katana) EFPSound::Play(this, EEFPSfx::Draw, 0.6f);
	else EFPSound::Play(this, EEFPSfx::Land, 0.55f, 1.15f);
}

void AEFPGameMode::CycleWeapon(int32 Step)
{
	if (Flow == EEFPFlowState::Select)
	{
		StepCharacter(Step);
		return;
	}
	if (Flow == EEFPFlowState::Title)
	{
		StepTitle(Step);
		return;
	}
	if (Flow == EEFPFlowState::Upgrade)
	{
		if (Step != 0) PickUpgradeWeapon(UpgradeWeapon == EEFPWeapon::Kick ? EEFPWeapon::Katana : EEFPWeapon::Kick);
		return;
	}
	// (Each character has one weapon since 2026-12-03, so ChooseWeapon turns this down.)
	if (Step != 0) ChooseWeapon(PickedWeapon == EEFPWeapon::Kick ? EEFPWeapon::Katana : EEFPWeapon::Kick);
}

void AEFPGameMode::ConfirmSortie()
{
	if (Flow != EEFPFlowState::Scout || GetPhaseElapsed() < FEFPTuning::Get().ScoutConfirmAfter) return;
	// Where from is now: the train eases to a hover here, and the weapon in hand is the one.
	Train->SetHover(true, FEFPTuning::Get().TrainStopTime);
	Trooper->SetWeapon(PickedWeapon);
	EnterPhase(EEFPFlowState::Sortie);
}

void AEFPGameMode::EnterScout()
{
	EnterPhase(EEFPFlowState::Scout);
	if (Rail) Rail->SetTurnMotor(0.f);
	RefreshTargetViews();
}

void AEFPGameMode::EndSummary()
{
	// The next attempt: scouting again (the train held at the bearing picked on the summary's map), then the short cut.
	bFullSortie = false;
	bHoldBearing = true;
	BeginAttempt(false);
}

void AEFPGameMode::TurnTrain(float Axis, float Dt)
{
	if (Flow != EEFPFlowState::Summary || FMath::IsNearlyZero(Axis) || !Train) return;
	// A swings it to its own left as it faces the island (clockwise on the summary's map), D to its right.
	Train->SetHover(true, 0.f);
	Train->SetOrbit(Train->GetAnchor(), FMath::UnwindDegrees(Train->GetBearingDeg() - Axis * FEFPTuning::Get().SummaryTurnRate * Dt));
}

int32 AEFPGameMode::SectorOf(float BearingDeg)
{
	const float Step = 360.f / ExposureSectors;
	return ((int32)FMath::FloorToInt(FMath::Fmod(FMath::Fmod(BearingDeg, 360.f) + 360.f + Step * 0.5f, 360.f) / Step)) % ExposureSectors;
}

int32 AEFPGameMode::ExposedCount(int32 Sector) const
{
	int32 N = 0;
	for (const FEFPTargetView& V : TargetViews)
		if (V.Target.IsValid() && !V.Target->IsBroken() && (V.ExposedMask & (1u << Sector))) N++;
	return N;
}

void AEFPGameMode::RefreshTargetViews()
{
	TargetViews.Reset();
	if (!Stage || !GetWorld()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPExposure), false);
	if (Trooper) Q.AddIgnoredActor(Trooper);
	for (AEFPDamageableBody* B : Stage->GetBodies())
	{
		AEFPTarget* Tg = Cast<AEFPTarget>(B);
		if (!Tg || Tg->IsBroken()) continue;
		FEFPTargetView& V = TargetViews.AddDefaulted_GetRef();
		V.Target = Tg;
		// Its body and its head; from each side, from a dive line and from a low run-in.
		const FVector Mid = Tg->GetActorLocation();
		const double Half = Tg->GetBody() ? Tg->GetBody()->Bounds.BoxExtent.Z : 80.0;
		const FVector Points[2] = { Mid, Mid + FVector(0, 0, Half * 0.7) };
		FCollisionQueryParams QT = Q;
		QT.AddIgnoredActor(Tg);
		for (int32 S = 0; S < ExposureSectors; S++)
		{
			const FVector Out = FRotator(0.f, S * 360.f / ExposureSectors, 0.f).Vector();
			const FVector From[2] = {
				Mid + Out * (T.ExposureProbeFar * EFP::M) + FVector(0, 0, T.ExposureProbeFarUp * EFP::M),
				Mid + Out * (T.ExposureProbeNear * EFP::M) + FVector(0, 0, T.ExposureProbeNearUp * EFP::M) };
			bool bSeen = false;
			for (int32 F = 0; F < 2 && !bSeen; F++)
				for (int32 P = 0; P < 2 && !bSeen; P++)
				{
					FHitResult Hit;
					bSeen = !GetWorld()->LineTraceSingleByObjectType(Hit, From[F], Points[P], EFPCollision::Solid(), QT);
				}
			if (bSeen) V.ExposedMask |= 1u << S;
		}
	}
}

void AEFPGameMode::EnterPhase(EEFPFlowState Phase)
{
	Flow = Phase;
	PhaseStart = GetWorld()->GetRealTimeSeconds();
}

double AEFPGameMode::GetPhaseElapsed() const
{
	return GetWorld() ? GetWorld()->GetRealTimeSeconds() - PhaseStart : 0.0;
}

float AEFPGameMode::GetSortieDuration() const
{
	const FEFPTuning& T = FEFPTuning::Get();
	return bFullSortie ? T.SortieFullDuration : T.SortieShortDuration;
}

bool AEFPGameMode::CanSkip() const
{
	const FEFPTuning& T = FEFPTuning::Get();
	if (Flow == EEFPFlowState::Observe) return DeckTurnStart < 0.0 && GetPhaseElapsed() >= T.ObserveSkipAfter;
	if (Flow == EEFPFlowState::Sortie) return GetPhaseElapsed() >= T.SortieSkipAfter;
	if (Flow == EEFPFlowState::Summary) return GetPhaseElapsed() >= T.SummarySkipAfter;
	return false;
}

void AEFPGameMode::SkipCinematic()
{
	if (!CanSkip()) return;
	if (Flow == EEFPFlowState::Observe) StartDeckTurn();
	else if (Flow == EEFPFlowState::Summary) EndSummary();
	else StartReady();
}

void AEFPGameMode::StartDeckTurn()
{
	if (Flow != EEFPFlowState::Observe || DeckTurnStart >= 0.0) return;
	DeckTurnStart = GetWorld()->GetRealTimeSeconds();
	bDeckTurnLocked = false;
	if (Rail) Rail->TurnClunk(false);
}

void AEFPGameMode::StartReady()
{
	// Down into the crouch at once: the sortie was confirmed while scouting, so the gauge swings now until Space.
	EnterPhase(EEFPFlowState::Ready);
	Trooper->BeginReady();
	Trooper->PressGauge();
}

void AEFPGameMode::ToggleToonLook()
{
	if (!ToonLook) return;
	ToonLook->SetEnabled(!ToonLook->IsEnabled());
	Popup(ToonLook->IsEnabled() ? TEXT("Anime look: on") : TEXT("Anime look: off"), PopGrey);
}

float AEFPGameMode::AttemptMultiplier() const
{
	return FEFPTuning::Get().PowerMultiplier(AttemptGrade);
}

void AEFPGameMode::Popup(const FString& Text, const FLinearColor& Color, bool bGrade)
{
	Popups.Add({ Text, Color, GetWorld()->GetRealTimeSeconds(), bGrade });
	if (Popups.Num() > 8) Popups.RemoveAt(0);
}

FVector AEFPGameMode::GetLastKillLocation() const
{
	if (const AActor* A = LastKill.Get()) return A->GetActorLocation();
	return LastKillLocation;
}

void AEFPGameMode::HandleLaunched()
{
	// The attempt is spent the moment the trooper leaves the rail.
	AttemptsLeft = FMath::Max(0, AttemptsLeft - 1);
	AttemptsUsed++;
	EnterPhase(EEFPFlowState::InFlight);
	UE_LOG(LogEFPFlow, Log, TEXT("Attempt %d off the rail (%d left), grade %d"), AttemptsUsed, AttemptsLeft, (int32)AttemptGrade);
}

void AEFPGameMode::HandleAttemptEnded(uint8 Reason)
{
	if (Flow != EEFPFlowState::InFlight) return;
	UE_LOG(LogEFPFlow, Log, TEXT("Attempt %d ended (reason %d) at %s m"), AttemptsUsed, (int32)Reason, *EFP::ToUnity(Trooper->GetFeet()).ToString());
	// The way it came in: the attack's direction, or the glide's on a crash or a miss.
	FVector In = (EEFPAttemptEnd)Reason == EEFPAttemptEnd::KickFinished ? Trooper->GetKick()->GetDirection() : Trooper->GetHeading();
	In.Z = 0.0;
	if (!In.IsNearlyZero()) EntryDirection = In.GetSafeNormal();
	EnterPhase(EEFPFlowState::Watching);
	WatchStart = GetWorld()->GetTimeSeconds();
	SlowSince = -1.0;
}

void AEFPGameMode::HandleTargetKilled(AEFPTarget* T)
{
	// No coins after the stage has failed (the run is over).
	if (Flow == EEFPFlowState::Result && !bCleared) return;
	AddKillPop(T, Run.Kill(T->GetKind(), AttemptMultiplier()));
	const FEFPTuning& Tu = FEFPTuning::Get();
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this);
	// The kill's own beat (2026-11-26): the world held a moment as it goes down - with the player's camera on only, so
	// tests and replays run as they did (the pause changes no physics either way).
	const bool bBeat = Time && Trooper && Trooper->bDriveCamera;
	const double Real = GetWorld()->GetRealTimeSeconds();
	if (Stage->RemainingTargets() == 0 && Flow != EEFPFlowState::Finishing && Flow != EEFPFlowState::Result)
	{
		// The last one: held a beat, then slow motion and a close look at it, then the result.
		LastKill = T;
		LastKillLocation = T->GetActorLocation();
		const float Hold = bBeat ? FMath::Max(0.f, Tu.LastKillHitstop) : 0.f;
		if (Time)
		{
			if (Hold > 0.f)
			{
				Time->Hitstop(Hold, Tu.HitstopTimeScale);
				KillStops++;
			}
			Time->Slowmo(Tu.FinishSlowmoDuration + Hold, Tu.FinishSlowmoTimeScale);
		}
		EnterPhase(EEFPFlowState::Finishing);
		FinishUntil = Real + Tu.FinishSlowmoDuration + Hold;
	}
	else if (bBeat && Tu.KillHitstop > 0.f && Flow != EEFPFlowState::Result && !Time->IsSlowmoActive()
		&& Real - LastKillStop >= Tu.KillHitstopEvery)
	{
		// (not inside the katana's slow motion: that cut's timing is the user's own; and one beat for a row going down
		// together, not a stutter)
		LastKillStop = Real;
		KillStops++;
		Time->Hitstop(Tu.KillHitstop, Tu.HitstopTimeScale);
	}
}

void AEFPGameMode::AddKillPop(const AEFPTarget* T, int32 Points)
{
	if (!T || Points <= 0 || FEFPTuning::Get().KillPopLife <= 0.f) return;
	// Over its head, where it stood (the body is thrown clear; the number stays where the kill was)
	const double Half = T->GetBody() ? T->GetBody()->Bounds.BoxExtent.Z : 80.0;
	KillPops.Add({ T->GetActorLocation() + FVector(0, 0, Half + 30.0), Points, GetWorld()->GetRealTimeSeconds() });
	if (KillPops.Num() > 16) KillPops.RemoveAt(0);
}

const TCHAR* AEFPGameMode::ShakeLevelName(int32 Level)
{
	return Level >= 2 ? TEXT("100%") : Level == 1 ? TEXT("50%") : TEXT("Off");
}

void AEFPGameMode::ApplyShakeLevel()
{
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->ViewShakeScale = FMath::Clamp(ShakeLevel, 0, 2) * 0.5f;
}

void AEFPGameMode::SetShakeLevel(int32 Level, bool bSave)
{
	ShakeLevel = FMath::Clamp(Level, 0, 2);
	ApplyShakeLevel();
	if (bSave && GetGameInstance() && !GIsAutomationTesting)
		if (UEFPRecords* R = UEFPRecords::Load())
		{
			R->ShakeLevel = ShakeLevel;
			R->Save();
		}
}

void AEFPGameMode::CycleShake()
{
	// Full -> half -> off -> full
	ShakeLevel = (FMath::Clamp(ShakeLevel, 0, 2) + 2) % 3;
	ApplyShakeLevel();
	Popup(FString::Printf(TEXT("Screen shake: %s"), ShakeLevelName(ShakeLevel)), PopGrey);
	if (GetGameInstance() && !GIsAutomationTesting)
		if (UEFPRecords* R = UEFPRecords::Load())
		{
			R->ShakeLevel = ShakeLevel;
			R->Save();
		}
}

void AEFPGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FEFPTuning& T = FEFPTuning::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	if (const AActor* A = LastKill.Get()) LastKillLocation = A->GetActorLocation();
	UpdateZoneDim();
	UpdateSea(DeltaSeconds);
	UpdateSlowTimeFx();
	// The deck's lamps (the user, 2026-11-27): dark until the run, then lit a pair at a time just ahead of the trooper
	// as she goes by; all lit once she is off the lip, dark again when she is back at the start.
	if (Rail && Trooper)
	{
		const EEFPPlayerState St = Trooper->GetState();
		if (St == EEFPPlayerState::Burst) Rail->SetLampsLit(Rail->AlongDeckM(Trooper->GetFeet()) + T.RailLampLead);
		else if (St == EEFPPlayerState::Idle || St == EEFPPlayerState::Ready) Rail->SetLampsLit(-1.0);
		else Rail->SetLampsLit(1e9);
	}
	// Dev: -EFPShots=4,9,14 takes a game-viewport screenshot (HighResShot) at those seconds, -EFPShotsQuit quits after
	// the last; for checking the look from the command line.
	{
		static TArray<float> Shots;
		static bool bParsed = false;
		if (!bParsed)
		{
			bParsed = true;
			FString List;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPShots="), List, false))
			{
				TArray<FString> Parts;
				List.ParseIntoArray(Parts, TEXT(","));
				for (const FString& Pt : Parts) Shots.Add(FCString::Atof(*Pt));
			}
		}
		if (Shots.Num() > 0 && Now >= Shots[0])
		{
			Shots.RemoveAt(0);
			// (-EFPShotRes=1920x1080: at that size instead)
			static const FString Res = [] { FString R = TEXT("1280x720"); FParse::Value(FCommandLine::Get(), TEXT("EFPShotRes="), R); return R; }();
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->ConsoleCommand(FString::Printf(TEXT("HighResShot %s"), *Res));
			if (Shots.Num() == 0 && FParse::Param(FCommandLine::Get(), TEXT("EFPShotsQuit")))
			{
				FTimerHandle H; // (a moment for the shot to be written)
				GetWorld()->GetTimerManager().SetTimer(H, []() { FGenericPlatformMisc::RequestExit(false); }, 2.f, false);
			}
		}
	}

	// Dev: -EFPDevShot=s on the dev test level shoots its two menus with the HUD in (Saved/Screenshots/WindowsEditor/
	// EFPDev_Stages.png at s + 1, then on to stage 5 and scouting, EFPDev_Levels.png at s + 5 with kick +10 / katana +7) and quits.
	if (bDevLevel)
	{
		static const float ShotAt = [] { float S = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPDevShot="), S); return S; }();
		static int32 Step = 0;
		const double Real = GetWorld()->GetRealTimeSeconds();
		auto Shoot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / Name, true, false); };
		if (ShotAt >= 0.f)
		{
			if (Step == 0 && Real >= ShotAt) { ToggleDevMenu(EDevMenu::Stages); DevMenuStep(1, 1); Step = 1; }
			else if (Step == 1 && Real >= ShotAt + 1.0) { Shoot(TEXT("EFPDev_Stages.png")); Step = 2; }
			else if (Step == 2 && Real >= ShotAt + 2.0) { DevGoStage(4); Step = 3; }
			else if (Step == 3 && Real >= ShotAt + 3.0) { if (Flow == EEFPFlowState::Observe) StartDeckTurn(); Step = 4; }
			else if (Step == 4 && Real >= ShotAt + 6.0)
			{
				ToggleDevMenu(EDevMenu::Levels);
				DevSetLevel(EEFPWeapon::Kick, 10);
				DevSetLevel(EEFPWeapon::Katana, 7);
				Step = 5;
			}
			else if (Step == 5 && Real >= ShotAt + 8.0) { Shoot(TEXT("EFPDev_Levels.png")); Step = 6; }
			else if (Step == 6 && Real >= ShotAt + 9.5) { FGenericPlatformMisc::RequestExit(false); Step = 7; }
		}
	}

	// Dev: -EFPCutAt=3 cuts every block of the stage once, on a slant through its middle, at that second; for checking
	// what cut wood and stone look like (with -EFPPhoto / -EFPShots).
	{
		static float CutAt = -1.f;
		static bool bCutParsed = false;
		if (!bCutParsed)
		{
			bCutParsed = true;
			FParse::Value(FCommandLine::Get(), TEXT("EFPCutAt="), CutAt);
		}
		if (CutAt >= 0.f && Now >= CutAt && Stage)
		{
			CutAt = -1.f;
			for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(Stage->GetBodies()))
				if (EFPBodySlicer::CanSlice(B))
				{
					TArray<AEFPBlockPiece*> Parts;
					EFPBodySlicer::Slice(B, FEFPPlane(FVector(0.35, 0.25, 1.0).GetSafeNormal(), B->GetActorLocation()), 3.f, 0.3f, Parts);
				}
		}
	}

#if !UE_BUILD_SHIPPING
	// Dev, photos of the character select (with -EFPSelect -EFPShots): -EFPSelectStep=s steps to the next character
	// every s seconds, -EFPSelectGo=s starts with the picked one s seconds in.
	{
		static bool bSelParsed = false;
		static float SelStep = -1.f, SelGo = -1.f;
		static int32 SelSteps = 0;
		if (!bSelParsed)
		{
			bSelParsed = true;
			FParse::Value(FCommandLine::Get(), TEXT("EFPSelectStep="), SelStep);
			FParse::Value(FCommandLine::Get(), TEXT("EFPSelectGo="), SelGo);
		}
		if (Flow == EEFPFlowState::Select)
		{
			if (SelStep > 0.f && GetPhaseElapsed() >= (SelSteps + 1) * SelStep)
			{
				SelSteps++;
				StepCharacter(1);
			}
			if (SelGo >= 0.f && GetPhaseElapsed() >= SelGo) ConfirmCharacter();
		}
		// (-EFPTitleGo=s: single play s seconds into the title)
		static float TitleGo = [] { float S = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPTitleGo="), S); return S; }();
		if (Flow == EEFPFlowState::Title && TitleGo >= 0.f && GetPhaseElapsed() >= TitleGo) ChooseTitle((int32)ETitleItem::Single);
	}
#endif

#if !UE_BUILD_SHIPPING
	// Dev, for photos of the flow (with -EFPShots): -EFPWeapon=Kick|Katana starts with that weapon; -EFPAutoPlay
	// sorties 1.5 s into scouting and takes the gauge 0.5 s in (no steering: the glide goes straight on).
	// With it (photos of the HUD's LGUI layers, 2026-11-24): -EFPAutoGauge=s holds the gauge s seconds before the
	// second Space (0.9 lands on 1.0, Perfect); -EFPAutoPitch=deg turns the aim to that pitch at the launch;
	// -EFPAutoAttack=s clicks s seconds into the glide; -EFPAutoCut=s (katana) clicks again s seconds after the charge
	// comes into the blade's reach (without it the charge cuts what it runs into). -EFPAutoAim keeps the glide's aim on
	// the nearest target still standing, and -EFPAutoAttackAt=m clicks once it is that near (photos of hits landing).
	{
		static bool bDevParsed = false, bAutoPlay = false, bAutoAim = false;
		static float AutoGauge = -1.f, AutoPitch = 1000.f, AutoAttack = -1.f, AutoCut = -1.f, AutoAttackAt = -1.f;
		static bool bPitched = false;
		static double InReachAt = -1.0;
		if (!bDevParsed)
		{
			bDevParsed = true;
			FString W;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPWeapon="), W))
			{
				PickedWeapon = W.Equals(TEXT("Kick"), ESearchCase::IgnoreCase) ? EEFPWeapon::Kick : EEFPWeapon::Katana;
				Run.Grant(PickedWeapon); // (a dev run with the katana has it from the start)
				Trooper->SetWeapon(PickedWeapon);
			}
			bAutoPlay = FParse::Param(FCommandLine::Get(), TEXT("EFPAutoPlay"));
			FParse::Value(FCommandLine::Get(), TEXT("EFPAutoGauge="), AutoGauge);
			FParse::Value(FCommandLine::Get(), TEXT("EFPAutoPitch="), AutoPitch);
			FParse::Value(FCommandLine::Get(), TEXT("EFPAutoAttack="), AutoAttack);
			FParse::Value(FCommandLine::Get(), TEXT("EFPAutoCut="), AutoCut);
			FParse::Value(FCommandLine::Get(), TEXT("EFPAutoAttackAt="), AutoAttackAt);
			bAutoAim = FParse::Param(FCommandLine::Get(), TEXT("EFPAutoAim"));
		}
		if (bAutoPlay && Flow == EEFPFlowState::Scout && GetPhaseElapsed() >= 1.5) ConfirmSortie();
		if (bAutoPlay && Flow == EEFPFlowState::Ready && GetPhaseElapsed() >= 0.5
			&& (!Trooper->IsGaugeActive() || AutoGauge < 0.f || Now - Trooper->GetGaugeStartTime() >= AutoGauge))
			Trooper->PressGauge();
		if (bAutoPlay && Trooper->GetState() != EEFPPlayerState::Gliding && Flow != EEFPFlowState::InFlight) bPitched = false;
		if (bAutoPlay && Flow == EEFPFlowState::InFlight && Trooper->GetState() == EEFPPlayerState::Gliding)
		{
			if (!bPitched && AutoPitch < 999.f)
			{
				bPitched = true;
				Trooper->AddLook(0.f, (AutoPitch - T.GlideDefaultPitch) / T.MouseSensitivity);
			}
			if (AutoAttack >= 0.f && GetPhaseElapsed() >= AutoAttack) Trooper->PressAttack();
			const FVector From = Trooper->GetBodyCenter();
			const AActor* Near = nullptr;
			double NearD = 1e30;
			for (AEFPDamageableBody* B : Stage->GetBodies())
				if (const AEFPTarget* Tg = Cast<AEFPTarget>(B); Tg && !Tg->IsBroken())
					if (const double D = FVector::Dist(From, Tg->GetActorLocation()); D < NearD) { NearD = D; Near = Tg; }
			// -EFPAutoAimAt=x,y,z: aim at that spot instead (spec metres; e.g. a corner of the work zone).
			static TOptional<FVector> AimAt = []
			{
				FString S;
				TArray<FString> V;
				if (FParse::Value(FCommandLine::Get(), TEXT("EFPAutoAimAt="), S, false) && S.ParseIntoArray(V, TEXT(",")) == 3) // (false: the value has commas)
					return TOptional<FVector>(FVector(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2])));
				return TOptional<FVector>();
			}();
			// -EFPAutoAimFace=h:r: aim at the structure's face on the trooper's side - h m up, r m out from its middle
			// toward her (coming down from above, a spot in the middle meets the top storey first).
			static const FVector2D AimFace = []
			{
				FString S, H, R;
				if (FParse::Value(FCommandLine::Get(), TEXT("EFPAutoAimFace="), S) && S.Split(TEXT(":"), &H, &R))
					return FVector2D(FCString::Atof(*H), FCString::Atof(*R));
				return FVector2D(-1.0, 0.0);
			}();
			if (AimFace.X >= 0.0)
			{
				const FVector Mid = Stage->GetActorLocation();
				const USceneComponent* Eye = Trooper->GetCamera();
				const FVector Spot = Mid + (From - Mid).GetSafeNormal2D() * (AimFace.Y * EFP::M) + FVector(0.0, 0.0, AimFace.X * EFP::M);
				const FRotator Want = (Spot - (Eye ? Eye->GetComponentLocation() : From)).Rotation();
				const FRotator Have = Trooper->GetAimDirection().Rotation();
				Trooper->AddLook(FRotator::NormalizeAxis(Want.Yaw - Have.Yaw) / T.MouseSensitivity, (Want.Pitch - Have.Pitch) / T.MouseSensitivity);
			}
			else if ((bAutoAim && Near) || AimAt.IsSet())
			{
				// From the eye: the attack goes where the screen centre's ray lands (GetKickDirection).
				const USceneComponent* Eye = Trooper->GetCamera();
				const FVector Spot = AimAt.IsSet() ? Stage->SpecToWorld(AimAt.GetValue()) : Near->GetActorLocation() + FVector(0.0, 0.0, 60.0);
				const FRotator Want = (Spot - (Eye ? Eye->GetComponentLocation() : From)).Rotation();
				const FRotator Have = Trooper->GetAimDirection().Rotation();
				Trooper->AddLook(FRotator::NormalizeAxis(Want.Yaw - Have.Yaw) / T.MouseSensitivity, (Want.Pitch - Have.Pitch) / T.MouseSensitivity);
			}
			if (AutoAttackAt > 0.f && Near && NearD < AutoAttackAt * EFP::M) Trooper->PressAttack();
		}
		if (bAutoPlay && AutoCut >= 0.f && Trooper->GetState() == EEFPPlayerState::Charging)
		{
			if (!Trooper->IsKatanaInReach()) InReachAt = -1.0;
			else if (InReachAt < 0.0) InReachAt = Now;
			else if (Now - InReachAt >= AutoCut) Trooper->PressAttack();
		}
		// -EFPAimAll: every banded support and drum counts as aimed at for 2 s in each 4 (photos of the band pulse).
		static const bool bAimAll = FParse::Param(FCommandLine::Get(), TEXT("EFPAimAll"));
		if (bAimAll && FMath::Fmod(Now, 4.0) < 2.0)
			for (AEFPDamageableBody* B : Stage->GetBodies())
				if (B && B->HasAimGlow()) B->MarkAimed();
		// -EFPKillAt=s: every target is beaten where it stands at that second, as by a fall (no hit to fly from): photos
		// of the slump and the vanishing puff in the open.
		static float KillAt = -2.f;
		if (KillAt < -1.f) { KillAt = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPKillAt="), KillAt); }
		if (KillAt >= 0.f && Now >= KillAt)
		{
			KillAt = -1.f;
			for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(Stage->GetBodies()))
				if (AEFPTarget* Tg = Cast<AEFPTarget>(B); Tg && !Tg->IsBroken() && Tg->GetKind() != ETargetKind::WeakPoint)
					Tg->ApplyAreaDamage(1.0e6f, FVector::ZeroVector, true);
		}
		// -EFPDeathDemo=s:mode (photos of how they go down, 2026-11-19): at s every villain still standing
		//   drop  - has a 1.4 m stone block dropped on it from 4.5 m over its head (it looks up, guards, is crushed);
		//   throw - has a 0.9 m stone block thrown at its chest from 6 m off at 14 m/s (it guards its face, is struck);
		//   head | chest | hips | legs - is struck there by a direct blow going world yaw -EFPDeathYaw (deg, default 90).
		static FString DemoMode;
		static float DemoAt = -2.f, DemoYaw = 90.f;
		if (DemoAt < -1.f)
		{
			DemoAt = -1.f;
			FString Arg, S, M;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPDeathDemo="), Arg) && Arg.Split(TEXT(":"), &S, &M))
			{
				DemoAt = FCString::Atof(*S);
				DemoMode = M.ToLower();
			}
			FParse::Value(FCommandLine::Get(), TEXT("EFPDeathYaw="), DemoYaw);
		}
		if (DemoAt >= 0.f && Now >= DemoAt)
		{
			DemoAt = -1.f;
			const FVector Dir = FRotator(0.f, DemoYaw, 0.f).Vector();
			// (with -EFPPhotoAt, only the one being photographed; the blocks stay whole so they press the body down)
			FString Only;
			FParse::Value(FCommandLine::Get(), TEXT("EFPPhotoAt="), Only);
			for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(Stage->GetBodies()))
			{
				AEFPTarget* Tg = Cast<AEFPTarget>(B);
				if (!Tg || Tg->IsBroken() || Tg->GetKind() == ETargetKind::WeakPoint) continue;
				if (!Only.IsEmpty() && Tg->GetActorNameOrLabel() != Only) continue;
				const FVector Mid = Tg->GetActorLocation();
				const UCapsuleComponent* Cap = Cast<UCapsuleComponent>(Tg->GetBody());
				const double HH = Cap ? Cap->GetScaledCapsuleHalfHeight() : 80.0;
				AEFPBlock* Thrown = nullptr;
				if (DemoMode == TEXT("drop"))
					Thrown = AEFPTarget::LaunchBlock(Stage, Mid + FVector(0, 0, HH + 450.0), FVector(0, 0, -100.0), FVector(1.4f, 1.f, 1.4f), EBlockMaterial::Stone);
				else if (DemoMode == TEXT("throw"))
					Thrown = AEFPTarget::LaunchBlock(Stage, Mid - Dir * 600.0 + FVector(0, 0, 0.35 * HH + 90.0), Dir * 1400.0, FVector(0.9f), EBlockMaterial::Stone);
				if (Thrown) Thrown->DelayArming(30.f);
				else
				{
					const double F = DemoMode == TEXT("head") ? 0.82 : DemoMode == TEXT("hips") ? -0.05 : DemoMode == TEXT("legs") ? -0.6 : 0.35;
					Tg->StrikeAt(Mid + FVector(0, 0, F * HH) - Dir * 60.0, Dir);
				}
			}
		}
	}
#endif

#if !UE_BUILD_SHIPPING
	// Dev, a run played through by itself (with -EFPAutoPlay; 2026-11-26, checking the roguelike flow): -EFPAutoRun
	// takes a boss's first card it can (or -EFPAutoReward=0|1|2, the weapon card on the katana), presses 강화, does an
	// 일반 강화 on the kick, picks the katana and does a 확정 강화 on it, a second 일반 강화, then goes on; a failed run
	// starts again. -EFPAutoAbility=s uses the ability s seconds into the glide. -EFPAutoShots takes a screenshot at
	// each of those moments (EFPRun_<n>_<what>.png in Saved/Screenshots/WindowsEditor); -EFPAutoRunStages=n quits once
	// n stages are done.
	{
		static const bool bAutoRun = FParse::Param(FCommandLine::Get(), TEXT("EFPAutoRun"));
		static const bool bAutoShots = FParse::Param(FCommandLine::Get(), TEXT("EFPAutoShots"));
		static const float AutoAbility = [] { float S = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPAutoAbility="), S); return S; }();
		static const int32 AutoReward = [] { int32 R = -1; FParse::Value(FCommandLine::Get(), TEXT("EFPAutoReward="), R); return R; }();
		static const int32 QuitAfter = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("EFPAutoRunStages="), N); return N; }();
		static int32 ShotN = 0, Step = 0, StagesDone = 0;
		static EEFPFlowState LastFlow = EEFPFlowState::Loading;
		auto Shot = [this](const TCHAR* What)
		{
			if (!bAutoShots) return;
			const FString File = FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPRun_%02d_%s.png"), ShotN++, What);
			FScreenshotRequest::RequestScreenshot(File, true, false);
			UE_LOG(LogEFPFlow, Log, TEXT("Auto shot %s"), *File);
		};
		if (Flow != LastFlow) { Step = 0; LastFlow = Flow; }
		const double E = GetPhaseElapsed();
		// -EFPForgeAt=s: the stage counts as cleared s seconds into the first scouting (straight to the upgrade screen)
		static float ForgeAt = [] { float S = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPForgeAt="), S); return S; }();
		if (ForgeAt >= 0.f && Flow == EEFPFlowState::Observe && E >= 2.0)
			LoadStage(GetStageIndex(), true); // (the look-around waits for Space otherwise: straight to the scouting)
		if (ForgeAt >= 0.f && Flow == EEFPFlowState::Scout && E >= ForgeAt)
		{
			ForgeAt = -1.f;
			ShowResult(true);
		}
		// -EFPAuraCycle=s (with -EFPForgeAt): on the upgrade screen, the kick +1, +2 .. +10 in turn, s seconds each, a
		// screenshot of each (EFPKick_+NN.png in Saved/Screenshots/WindowsEditor), then quit - the 강화 look by level.
		static const float AuraCycle = [] { float S = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPAuraCycle="), S); return S; }();
		static int32 AuraShown = 0, AuraShot = 0;
		if (AuraCycle > 0.f && Flow == EEFPFlowState::Upgrade)
		{
			// (the shot a little before the next level: changing it starts the particles anew)
			if (AuraShot < AuraShown && E >= 1.5 + AuraCycle * AuraShown - 0.4)
			{
				AuraShot = AuraShown;
				const FString File = FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPKick_+%02d.png"), AuraShot);
				FScreenshotRequest::RequestScreenshot(File, false, false);
			}
			else if (E >= 1.5 + AuraCycle * AuraShown)
			{
				if (AuraShown >= 10) FGenericPlatformMisc::RequestExit(false);
				else
				{
					Run.Levels[0] = ++AuraShown;
					ApplyRun();
				}
			}
		}
		if (AutoAbility >= 0.f && Flow == EEFPFlowState::InFlight && Trooper->GetState() == EEFPPlayerState::Gliding && E >= AutoAbility && CanUseAbility())
		{
			UseAbility();
			Shot(TEXT("ability"));
		}
		if (bAutoRun && Flow == EEFPFlowState::Result)
		{
			if (Step == 0 && E >= 1.2) { Shot(IsRunOver() ? TEXT("run_over") : bRewardPending ? TEXT("boss_pick") : TEXT("clear")); Step = 1; }
			else if (Step == 1 && E >= 2.0)
			{
				Step = 2;
				if (bRewardPending)
				{
					if (AutoReward >= 0) ChooseReward((EEFPBossReward)AutoReward);
					else for (int32 i = 0; i < (int32)EEFPBossReward::Num && bRewardPending; i++) ChooseReward((EEFPBossReward)i);
					if (bRewardWeapon) ChooseRewardWeapon(Run.Has(EEFPWeapon::Katana) ? EEFPWeapon::Katana : EEFPWeapon::Kick);
				}
			}
			else if (Step == 2 && E >= 3.0)
			{
				Step = 3;
				Shot(TEXT("after_pick"));
				if (!IsRunOver()) EnterUpgrade();
				else if (QuitAfter > 0 && ++StagesDone >= QuitAfter) FGenericPlatformMisc::RequestExit(false);
				else NextStage();
			}
		}
		// -EFPForgeDump (with -EFPForgeAt): the upgrade scene as it stands 1 s in - the deck, the anvil, the NPC and her
		// hammer, the character posed on it, the katana laid on it, the camera - written to Saved/ForgeScene.json in the
		// rail's own frame, then quit. Tools/Forge/make_forge_cam_level.py lays it out as a level (EFP_ForgeCam) for the
		// user to place the camera by hand.
		static bool bDumped = false;
		if (!bDumped && Flow == EEFPFlowState::Upgrade && GetPhaseElapsed() >= 1.0 && Forge && FParse::Param(FCommandLine::Get(), TEXT("EFPForgeDump")))
		{
			bDumped = true;
			const FTransform Frame = Rail->GetActorTransform();
			auto Xf = [&Frame](const FTransform& W)
			{
				const FTransform L = W.GetRelativeTransform(Frame);
				const FVector P = L.GetLocation(), S = L.GetScale3D();
				const FRotator R = L.Rotator();
				TArray<TSharedPtr<FJsonValue>> A;
				for (double V : { P.X, P.Y, P.Z, (double)R.Pitch, (double)R.Yaw, (double)R.Roll, S.X, S.Y, S.Z }) A.Add(MakeShared<FJsonValueNumber>(V));
				return A;
			};
			TArray<TSharedPtr<FJsonValue>> Items;
			auto AddMesh = [&](const FString& Kind, UObject* Asset, const FTransform& W, UMaterialInterface* Mat, const FString& Anim, float AnimTime)
			{
				if (!Asset) return;
				TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetStringField(TEXT("kind"), Kind);
				O->SetStringField(TEXT("asset"), Asset->GetPathName());
				O->SetArrayField(TEXT("xf"), Xf(W));
				if (const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mat))
				{
					O->SetStringField(TEXT("material"), MID->Parent ? MID->Parent->GetPathName() : FString());
					FLinearColor C;
					if (MID->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), C))
						O->SetArrayField(TEXT("color"), { MakeShared<FJsonValueNumber>(C.R), MakeShared<FJsonValueNumber>(C.G), MakeShared<FJsonValueNumber>(C.B), MakeShared<FJsonValueNumber>(C.A) });
				}
				else if (Mat) O->SetStringField(TEXT("material"), Mat->GetPathName());
				if (!Anim.IsEmpty())
				{
					O->SetStringField(TEXT("anim"), Anim);
					O->SetNumberField(TEXT("animTime"), AnimTime);
				}
				Items.Add(MakeShared<FJsonValueObject>(O));
			};
			// the deck (and its dressing's instances), the anvil, the hammer
			for (AActor* A : TArray<AActor*>{ Rail, Forge })
			{
				TInlineComponentArray<UStaticMeshComponent*> Comps(A);
				for (UStaticMeshComponent* C : Comps)
				{
					if (!C || !C->GetStaticMesh() || !C->IsVisible()) continue;
					if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C))
					{
						for (int32 k = 0; k < I->GetInstanceCount(); k++)
						{
							FTransform W;
							I->GetInstanceTransform(k, W, true);
							AddMesh(TEXT("static"), I->GetStaticMesh(), W, I->GetMaterial(0), FString(), 0.f);
						}
					}
					else AddMesh(TEXT("static"), C->GetStaticMesh(), C->GetComponentTransform(), C->GetNumOverrideMaterials() > 0 ? C->GetMaterial(0) : nullptr, FString(), 0.f);
				}
			}
			// the NPC in her idle, the character in her pose, the katana where it would lie
			const FEFPTuning& Tu = FEFPTuning::Get();
			if (USkeletalMeshComponent* N = Cast<USkeletalMeshComponent>(Forge->GetNpcSpot()->GetChildComponent(0)))
				AddMesh(TEXT("npc"), N->GetSkeletalMeshAsset(), N->GetComponentTransform(), nullptr, Tu.ForgeNpcIdle, 0.f);
			if (USkeletalMeshComponent* Body = Trooper->GetModel())
				AddMesh(TEXT("character"), Body->GetSkeletalMeshAsset(), Body->GetComponentTransform(), nullptr,
					EFPAssets::CharacterAnim(CharacterIndex, *Tu.ForgeKickPose) ? EFPAssets::CharacterAnim(CharacterIndex, *Tu.ForgeKickPose)->GetPathName() : FString(), Tu.ForgeKickPoseTime);
			AddMesh(TEXT("katana"), EFPAssets::KatanaMesh(), Forge->KatanaRest(), nullptr, FString(), 0.f);
			// the camera as the game has it now
			FVector CamAt;
			FQuat CamRot;
			float Fov = 50.f;
			Forge->GetCamera(CamAt, CamRot, Fov);
			TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
			Root->SetArrayField(TEXT("items"), Items);
			Root->SetArrayField(TEXT("camera"), Xf(FTransform(CamRot, CamAt)));
			Root->SetNumberField(TEXT("fov"), Fov);
			Root->SetArrayField(TEXT("forge"), Xf(Forge->GetActorTransform()));
			FString Out;
			const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
			FJsonSerializer::Serialize(Root.ToSharedRef(), W);
			FFileHelper::SaveStringToFile(Out, *(FPaths::ProjectSavedDir() / TEXT("ForgeScene.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogEFPFlow, Log, TEXT("Forge scene dumped: %d items"), Items.Num());
			FGenericPlatformMisc::RequestExit(false);
		}
		if (bAutoRun && Flow == EEFPFlowState::Upgrade)
		{
			struct FStep { double At; int32 Do; };
			static const FStep Steps[] = { { 1.2, 0 }, { 2.0, 1 }, { 3.0, 2 }, { 3.8, 3 }, { 4.6, 4 }, { 5.6, 5 } };
			static const float Slow = [] { float K = 1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPAutoRunSlow="), K); return K; }();
			if (Step < (int32)UE_ARRAY_COUNT(Steps) && E >= Steps[Step].At * Slow)
			{
				switch (Steps[Step].Do)
				{
				case 0: Shot(TEXT("forge")); break;
				case 1:
				{
					PickUpgradeWeapon(FParse::Param(FCommandLine::Get(), TEXT("EFPStrikeKatana")) ? EEFPWeapon::Katana : EEFPWeapon::Kick);
					Upgrade(false);
					// (and the hammer coming down, a moment later)
					// (-EFPStrikeFilm=dt: a shot every dt s through both strikes instead, strike_f00, f01, ...)
					const FEFPForgeStrikeTimes Tm = FEFPForgeStrikeTimes::Get();
					float FilmDt = 0.f;
					if (FParse::Value(FCommandLine::Get(), TEXT("EFPStrikeFilm="), FilmDt) && FilmDt > 0.005f)
					{
						static TArray<FString> FilmNames;
						for (int32 k = 0; k * FilmDt < Tm.Total() + 0.1f; k++)
						{
							FilmNames.Add(FString::Printf(TEXT("strike_f%02d"), k));
							FTimerHandle H;
							const int32 Idx = FilmNames.Num() - 1;
							GetWorld()->GetTimerManager().SetTimer(H, [Shot, Idx]() { Shot(*FilmNames[Idx]); }, FMath::Max(0.001f, k * FilmDt), false);
						}
						break;
					}
					const float At[3] = { Tm.Raise, Tm.HitAt(0) + 0.01f, Tm.HitAt(0) + Tm.Bounce + Tm.Again * 0.5f };
					const TCHAR* Names[3] = { TEXT("strike_up"), TEXT("strike_hit"), TEXT("strike_back") };
					for (int32 k = 0; k < 3; k++)
					{
						FTimerHandle H;
						const TCHAR* Nm = Names[k];
						GetWorld()->GetTimerManager().SetTimer(H, [Shot, Nm]() { Shot(Nm); }, At[k], false);
					}
					break;
				}
				case 2: PickUpgradeWeapon(EEFPWeapon::Katana); Upgrade(true); Shot(TEXT("katana_sure")); break;
				case 3: Upgrade(false); Shot(TEXT("katana_up")); break;
				case 4: Shot(TEXT("forge_end")); break;
				default:
					if (QuitAfter > 0 && ++StagesDone >= QuitAfter) FGenericPlatformMisc::RequestExit(false);
					else NextStage();
					break;
				}
				Step++;
			}
		}
	}
#endif

	// A boss that faces the sortie (1-5) turns slowly towards the train while it is looked at and scouted, and holds
	// still from the sortie on (v2). As it turns, what shows from where changes: the map's views follow twice a second.
	if (Stage->TurnsToFace() && (Flow == EEFPFlowState::Observe || Flow == EEFPFlowState::Scout))
	{
		Stage->TurnToward(AEFPStage::DocBearingOfYaw(Train->GetBearingDeg()), DeltaSeconds, T.BossTurnRate);
		if (Flow == EEFPFlowState::Scout && Now >= NextViewsRefresh)
		{
			NextViewsRefresh = Now + 0.5;
			RefreshTargetViews();
		}
	}

	switch (Flow)
	{
	case EEFPFlowState::Observe:
		// Playing for real the look holds until Space; dev runs and tests turn the deck after ObserveDuration.
		if (DeckTurnStart < 0.0)
		{
			if (!PlayingForReal() && GetPhaseElapsed() >= T.ObserveDuration) StartDeckTurn();
		}
		else
		{
			const double A = (GetWorld()->GetRealTimeSeconds() - DeckTurnStart) / FMath::Max(0.01f, T.DeckTurnTime);
			const float U = (float)FMath::Min(A, 1.0);
			Rail->SetTurn(U * U * (3.f - 2.f * U));
			// the turntable's motor while it goes (smoothstep's speed 6u(1-u), 1.5 at the middle), its knock locking in
			if (U < 1.f) Rail->SetTurnMotor(6.f * U * (1.f - U) / 1.5f);
			else if (!bDeckTurnLocked)
			{
				bDeckTurnLocked = true;
				Rail->SetTurnMotor(0.f);
				Rail->TurnClunk(true);
			}
			if (A >= 1.0 + T.DeckTurnHold / FMath::Max(0.01f, T.DeckTurnTime)) EnterScout();
		}
		break;
	case EEFPFlowState::Summary:
		// (no time-out any more, 2026-11-25: the bearing is picked here with A / D, and Space decides it)
		break;
	case EEFPFlowState::Sortie:
		if (GetPhaseElapsed() >= GetSortieDuration()) StartReady();
		break;
	case EEFPFlowState::Watching:
		// Judge once everything has stayed under 0.2 m/s for 1 s, or after 5 s.
		if (Stage->AllBodiesSlow(T.SettleSpeed))
		{
			if (SlowSince < 0.0) SlowSince = Now;
		}
		else SlowSince = -1.0;
		if ((SlowSince >= 0.0 && Now - SlowSince >= T.SettleHoldTime) || Now - WatchStart >= T.SettleTimeout) Evaluate();
		break;
	case EEFPFlowState::Finishing:
		if (GetWorld()->GetRealTimeSeconds() >= FinishUntil) ShowResult(true);
		break;
	default:
		break;
	}
}

void AEFPGameMode::Evaluate()
{
	if (Stage->RemainingTargets() == 0) { ShowResult(true); return; }
	if (AttemptsLeft > 0)
	{
		// What is left, from above, and from which side each shows: the failed attempt turns into the next plan.
		EnterPhase(EEFPFlowState::Summary);
		RefreshTargetViews();
		// The train stands still on the map (only A / D move it there, TurnTrain); it already is after a real sortie.
		Train->SetHover(true, 0.f);
		return;
	}
	ShowResult(false);
}

void AEFPGameMode::ShowResult(bool bClear)
{
	EnterPhase(EEFPFlowState::Result);
	bCleared = bClear;
	bGotWeapon = false;
	bRewardPending = bRewardWeapon = false;
	const FEFPStageDef& S = EFPStages::Get(StageIndex);
	if (!bClear)
	{
		// The sorties ran out: the run is over - everything got is lost (StartNewRun, on Enter).
		Result = EResult::RunFailed;
		UE_LOG(LogEFPFlow, Log, TEXT("Stage %s FAILED: the run ends (%d coins, kick +%d, katana +%d lost)"), *S.Code, Run.Coins,
			Run.Level(EEFPWeapon::Kick), Run.Level(EEFPWeapon::Katana));
		return;
	}
	Result = EResult::StageClear;
	// The coins: the clear's base, the kills so far, the sorties left.
	Payout = Run.Settle(AttemptsLeft);
	// (No new weapon on a clear any more: each character has her own, the run through - the user, 2026-12-03.)
	// A boss: one of three first.
	if (S.bBoss) bRewardPending = true;
	else FinishClear();
	ApplyRun();
	UE_LOG(LogEFPFlow, Log, TEXT("Stage %s CLEAR in %d: +%d coins (base %d, kills %d, %d left %d) = %d%s%s"), *S.Code, AttemptsUsed, Payout.Total(),
		Payout.Base, Payout.Kills, Payout.AttemptsLeft, Payout.ForAttempts, Run.Coins,
		bGotWeapon ? *FString::Printf(TEXT(", got the %s"), EFPGrowth::WeaponName(NewWeapon)) : TEXT(""),
		bRewardPending ? TEXT(", boss pick waits") : TEXT(""));
}

void AEFPGameMode::UpdateSlowTimeFx()
{
	// Grandma's slow time (the user, 2026-11-26, after a reference of anime time-stops): as it starts the picture turns
	// negative and a zoom blur spreads out from her over the screen (SlowFxIntro s), then the colours come back darker
	// and duller with faint white wavy lines drifting across; as it ends (its last SlowFxOutro s) the start runs
	// backwards - negative again, the blur gathering back into her - and the picture is itself again as time runs.
	if (!SlowTimeMat || !SlowTimeVolume.IsValid()) return;
	const UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this);
	// (never drawn before its shaders are ready: the engine's default material would stand in for it)
	bool bReady = false;
	if (UMaterial* Base = SlowTimeMat->GetMaterial())
		if (const FMaterialResource* Res = Base->GetMaterialResource(GMaxRHIShaderPlatform))
			bReady = Res->IsGameThreadShaderMapComplete();
	const bool bOn = bReady && Time && GetAbility() == EEFPAbility::SlowTime && Time->IsAbilitySlowActive();
	float Invert = 0.f, Blur = 0.f, Spread = 0.f, Dim = 0.f, Waves = 0.f;
	if (bOn)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const float Left = Time->AbilitySlowLeft();
		const float Since = EFPGrowth::SlowTime(Run.AbilityLevel) - Left;
		auto Ease = [](float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); };
		if (Since < T.SlowFxIntro)
		{
			Invert = Blur = 1.f;
			Spread = Ease(Since / FMath::Max(0.01f, T.SlowFxIntro));
		}
		else if (Left < T.SlowFxOutro)
		{
			Invert = Blur = 1.f;
			Spread = 1.f - Ease(1.f - Left / FMath::Max(0.01f, T.SlowFxOutro));
		}
		else Dim = Waves = Ease((Since - T.SlowFxIntro) / FMath::Max(0.01f, T.SlowFxSettle));
		// the blur's middle: her on the screen
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Trooper)
		{
			FVector2D S;
			int32 W = 0, H = 0;
			PC->GetViewportSize(W, H);
			if (W > 0 && H > 0 && PC->ProjectWorldLocationToScreen(Trooper->GetBodyCenter(), S, true))
				SlowTimeMat->SetVectorParameterValue(TEXT("Center"), FLinearColor(S.X / W, S.Y / H, 0.f, 0.f));
		}
	}
	SlowTimeMat->SetScalarParameterValue(TEXT("Invert"), Invert);
	SlowTimeMat->SetScalarParameterValue(TEXT("Blur"), Blur);
	SlowTimeMat->SetScalarParameterValue(TEXT("Spread"), Spread);
	SlowTimeMat->SetScalarParameterValue(TEXT("Dim"), Dim);
	SlowTimeMat->SetScalarParameterValue(TEXT("Waves"), Waves);
#if !UE_BUILD_SHIPPING
	// Dev: -EFPSlowShots=0.2,0.5,... screenshots that long (real s) after the slow starts (EFPSlow_<ms>.png)
	{
		static TArray<float> Shots = [] { TArray<float> L; FString S; if (FParse::Value(FCommandLine::Get(), TEXT("EFPSlowShots="), S, false)) { TArray<FString> P; S.ParseIntoArray(P, TEXT(",")); for (const FString& X : P) L.Add(FCString::Atof(*X)); } return L; }();
		if (bOn && Shots.Num() > 0 && GetWorld()->GetRealTimeSeconds() - AbilityTime >= Shots[0])
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPSlow_%04d.png"), FMath::RoundToInt(Shots[0] * 1000.f)), true, false);
			Shots.RemoveAt(0);
		}
	}
#endif
	SlowFxShown = bOn;
	for (FWeightedBlendable& B : SlowTimeVolume->Settings.WeightedBlendables.Array)
		if (B.Object == SlowTimeMat) B.Weight = bOn ? 1.f : 0.f;
}

void AEFPGameMode::UpdateSea(float Dt)
{
	// The island stages' sea (the user's recording, 2026-12-03: "stage 1에 들어갈 환경 음악"): under every region-1 stage,
	// from the first look at it to the anvil; not on the title (its film has the train alone) or the character select.
	const FEFPTuning& T = FEFPTuning::Get();
	const bool bOn = Flow != EEFPFlowState::Loading && Flow != EEFPFlowState::Title && Flow != EEFPFlowState::Select
		&& EFPStages::Get(StageIndex).Region == 1;
	SeaLevel = FMath::FInterpConstantTo(SeaLevel, bOn ? 1.f : 0.f, Dt, 1.f / FMath::Max(0.05f, T.SeaFadeTime));
	if (!Sea)
	{
		USoundBase* S = EFPSound::SeaWaves();
		if (!S) return;
		Sea = NewObject<UAudioComponent>(this, TEXT("Sea"));
		Sea->bAutoActivate = false;
		Sea->bAllowSpatialization = false;
		Sea->SetSound(S);
		Sea->RegisterComponent();
	}
	if (SeaLevel > 0.f)
	{
		if (!Sea->IsPlaying()) Sea->Play(FMath::FRandRange(0.f, 80.f)); // (a different stretch of the waves each time)
		Sea->SetVolumeMultiplier(SeaLevel * T.SeaVolume);
	}
	else if (Sea->IsPlaying()) Sea->Stop();
}
