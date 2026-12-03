#include "Player/EFPPlayer.h"
#include "Player/EFPKickComponent.h"
#include "Destruction/EFPDamageableBody.h"
#include "Core/DamageMath.h"
#include "Core/EFPAssets.h"
#include "Core/ConvexSlicer.h"
#include "DrawDebugHelpers.h"
#include "ProceduralMeshComponent.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTuning.h"
#include "Core/EFPSound.h"
#include "Components/AudioComponent.h"
#include "Player/EFPTrooperAnimInstance.h"
#include "Player/EFPKatanaComponent.h"
#include "Player/EFPWeaponAura.h"
#include "Game/EFPCharacterLights.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Animation/AnimSequence.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"

namespace
{
	const FVector Up = FVector::UpVector;
	/** The mesh faces +Y; turning it by this makes it face the actor's +X. */
	const FQuat MeshFix = FRotator(0.0, -90.0, 0.0).Quaternion();
}

AEFPPlayer::AEFPPlayer()
{
	PrimaryActorTick.bCanEverTick = true;
	// Like Unity's FixedUpdate: move before physics steps.
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Feet"));
	RootComponent = Root;

	// The body: the user's own character, animated by code-driven clips (no Animation Blueprint). Its origin is at the
	// feet and it faces mesh +Y; UpdateModel places and turns it every frame.
	Model = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Model"));
	Model->SetupAttachment(Root);
	Model->SetSkeletalMeshAsset(EFPAssets::TrooperMesh());
	Model->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Model->SetAnimInstanceClass(UEFPTrooperAnimInstance::StaticClass());
	Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetUsingAbsoluteLocation(true);
	Model->SetUsingAbsoluteRotation(true);
	// a playable character to the anime look (EFP::PlayerStencil: left out of it; kind 0, so no hidden-target silhouette)
	Model->SetRenderCustomDepth(true);
	Model->SetCustomDepthStencilValue(EFP::CharacterStencil | EFP::PlayerStencil);
	AEFPCharacterLights::Receive(Model); // its own flattering lights (AEFPCharacterLights)

	Camera =CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->SetFieldOfView(70.f);

	Kick = CreateDefaultSubobject<UEFPKickComponent>(TEXT("Kick"));

	// A red disc 1.2 m across, laid on whatever the kick would hit now (gliding only).
	AimMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimMarker"));
	AimMarker->SetupAttachment(Root);
	AimMarker->SetStaticMesh(EFPAssets::Cylinder());
	AimMarker->SetUsingAbsoluteLocation(true);
	AimMarker->SetUsingAbsoluteRotation(true);
	AimMarker->SetUsingAbsoluteScale(true);
	AimMarker->SetWorldScale3D(FVector(FEFPTuning::Get().KickRadius * 2.0, FEFPTuning::Get().KickRadius * 2.0, 0.03));
	AimMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AimMarker->SetCastShadow(false);
	AimMarker->SetHiddenInGame(true);

	WeaponStats = FEFPWeaponStats::Base();
	Katana = CreateDefaultSubobject<UEFPKatanaComponent>(TEXT("Katana"));
	// The sword (the user's katana model), put in the right fist each frame (UpdateKatanaProp).
	auto Piece = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(EFPAssets::Cube());
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetHiddenInGame(true);
		return C;
	};
	Blade = Piece(TEXT("Blade"));
	Blade->SetStaticMesh(EFPAssets::KatanaMesh());
	Blade->SetWorldScale3D(FVector::OneVector);
	Blade->SetCastShadow(true);
	Blade->SetRenderCustomDepth(true);
	Blade->SetCustomDepthStencilValue(EFP::CharacterStencil | EFP::PlayerStencil);
	AEFPCharacterLights::Receive(Blade);
	Aura = CreateDefaultSubobject<UEFPWeaponAura>(TEXT("Aura"));
	// The strip the blade sweeps while it swings, fixed to the body (UpdateSwingTrail draws it).
	SwingTrail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SwingTrail"));
	SwingTrail->SetupAttachment(Model);
	SwingTrail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SwingTrail->SetCastShadow(false);
	SwingTrail->SetHiddenInGame(true);
	SlashArc = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SlashArc"));
	SlashArc->SetupAttachment(Root);
	SlashArc->SetUsingAbsoluteLocation(true);
	SlashArc->SetUsingAbsoluteRotation(true);
	SlashArc->SetUsingAbsoluteScale(true);
	SlashArc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SlashArc->SetCastShadow(false);
	SlashArc->SetHiddenInGame(true);

	// Gathering power on the rail: the pack's basic aura swirling round the crouched body.
	ChargeAura = CreateDefaultSubobject<UNiagaraComponent>(TEXT("ChargeAura"));
	ChargeAura->SetupAttachment(Model, TEXT("pelvis"));
	ChargeAura->SetAutoActivate(false);
	ChargeAura->SetAsset(LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/SlashTrail_SoftTofu/Niagara/Basic/NS_AuraFX_Basic.NS_AuraFX_Basic")));
	// The air tearing past in flight: a wind loop that swells and rises with the speed (UpdateFlightWind)
	FlightWind = CreateDefaultSubobject<UAudioComponent>(TEXT("FlightWind"));
	FlightWind->SetupAttachment(Root);
	FlightWind->bAutoActivate = false;
	FlightWind->bIsUISound = false;
	FlightWind->bAllowSpatialization = false;
	GaugeHum = CreateDefaultSubobject<UAudioComponent>(TEXT("GaugeHum"));
	GaugeHum->SetupAttachment(Root);
	GaugeHum->bAutoActivate = false;
	GaugeHum->bAllowSpatialization = false;
}

namespace
{
	/** The burst's blast of wind and the dust kicked up behind the first strides (SlashTrail pack, Wind). */
	void Puff(UWorld* World, const FVector& At, const FRotator& Facing, float Scale)
	{
		static TWeakObjectPtr<UNiagaraSystem> Wind;
		if (!Wind.IsValid()) Wind = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/SlashTrail_SoftTofu/Niagara/Wind/NS_Hit_Wind_Once.NS_Hit_Wind_Once"));
		if (World && Wind.IsValid())
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Wind.Get(), At, Facing, FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
	}
}

void AEFPPlayer::SetWeapon(EEFPWeapon InWeapon)
{
	Weapon = InWeapon;
	if (Aura) Aura->SetWeapon(InWeapon);
	UpdateKatanaProp();
}

void AEFPPlayer::SetWeaponStats(const FEFPWeaponStats& InStats)
{
	WeaponStats = InStats;
	// The kick's disc is its contact sphere's size; the sword is drawn as big as the ability makes it (its blade length and
	// cut depth grow with it in the numbers).
	AimMarker->SetWorldScale3D(FVector(WeaponStats.KickRadius * 2.0, WeaponStats.KickRadius * 2.0, 0.03));
	Blade->SetWorldScale3D(FVector(FMath::Max(0.01f, WeaponStats.KatanaSize)));
}

void AEFPPlayer::SetAuraLevels(int32 KickLevel, int32 KatanaLevel)
{
	if (Aura) Aura->SetLevels(KickLevel, KatanaLevel);
}

void AEFPPlayer::SetStaged(UAnimSequence* Clip, float Time, const FTransform& Where, const FVector* FootAt, bool bWhereIsBody)
{
	bStagedBody = bWhereIsBody;
	StagedClip = Clip;
	StagedTime = Time;
	StagedWhere = Where;
	bStagedFoot = FootAt != nullptr;
	if (FootAt) StagedFoot = *FootAt;
	bShownOnce = false; // (the state's own clip again once let go)
}

void AEFPPlayer::LayBlade(const FTransform* At)
{
	if (At)
	{
		bBladeLaid = true;
		bBladeInHand = false;
		Blade->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Blade->SetUsingAbsoluteLocation(true);
		Blade->SetUsingAbsoluteRotation(true);
		Blade->SetWorldLocationAndRotation(At->GetLocation(), At->GetRotation());
		Blade->SetHiddenInGame(false);
		return;
	}
	if (!bBladeLaid) return;
	bBladeLaid = false;
	bBladeInHand = false;
	UpdateKatanaProp();
}

void AEFPPlayer::SetCharacter(int32 Index)
{
	Index = FMath::Clamp(Index, 0, EFPAssets::NumCharacters() - 1);
	USkeletalMesh* Mesh = EFPAssets::CharacterMesh(Index);
	if (!Mesh || (Index == CharacterIndex && Model->GetSkeletalMeshAsset() == Mesh)) return;
	StopRagdoll();
	CharacterIndex = Index;
	// Another skeleton: the engine makes the anim instance anew, so every clip is that character's own (its folder
	// under /Game/EFP/Anims), loaded again on the next frame; the sword goes into the new hand (its KatanaGrip).
	Model->SetSkeletalMeshAsset(Mesh);
	ClipRefs.Reset();
	Clips = FClips();
	Finisher = nullptr;
	bShownOnce = false;
	bBladeInHand = false;
	SwingSamples.Reset();
	UpdateKatanaProp();
}

void AEFPPlayer::SetBodyShown(bool bShown)
{
	// (the sword hangs off the body once in hand: propagated to it)
	Model->SetVisibility(bShown, true);
}

FVector AEFPPlayer::GetAttackDirection() const
{
	if (State == EEFPPlayerState::Kicking) return Kick->GetDirection();
	if (State == EEFPPlayerState::Charging || State == EEFPPlayerState::Slashing) return Katana->GetDirection();
	return Heading;
}

void AEFPPlayer::UpdateKatanaProp()
{
	if (bBladeLaid) return; // (on the anvil: AEFPForge)
	const USkeletalMesh* Mesh = Model ? Model->GetSkeletalMeshAsset() : nullptr;
	const bool bShow = Weapon == EEFPWeapon::Katana && Mesh;
	Blade->SetHiddenInGame(!bShow);
	if (!bShow || bBladeInHand) return;
	// Held in the right fist, fixed to it once so the engine carries it with the hand as each pose is drawn (placed
	// each frame from the bones it trailed the hand by a frame: in a fast swing the sword came loose from the fist).
	// It hangs from the skeleton's KatanaGrip socket - set by hand in the skeleton editor, where the katana is pinned
	// to it (-run=EFPMakeKatanaGrip, the user 2026-11-24) - or, without one, from the grip worked out of the
	// reference pose on hand_r (across the knuckles, the blade out past the index, the edge toward the fingers).
	Blade->SetUsingAbsoluteLocation(false);
	Blade->SetUsingAbsoluteRotation(false);
	if (Model->DoesSocketExist(EFPAssets::KatanaGripSocket()))
	{
		Blade->AttachToComponent(Model, FAttachmentTransformRules::KeepRelativeTransform, EFPAssets::KatanaGripSocket());
		// (on the socket where the user put it in BP_KatanaGripRig, 2026-11-27)
		const FTransform InSocket = EFPAssets::KatanaInSocket();
		Blade->SetRelativeLocationAndRotation(InSocket.GetLocation(), InSocket.GetRotation());
	}
	else
	{
		FTransform InHand;
		if (!EFPAssets::KatanaGripFromHand(Mesh, FEFPTuning::Get().KatanaGripAlongPalm, InHand)) return;
		Blade->AttachToComponent(Model, FAttachmentTransformRules::KeepRelativeTransform, TEXT("hand_r"));
		Blade->SetRelativeLocationAndRotation(InHand.GetLocation(), InHand.GetRotation());
	}
	bBladeInHand = true;
}

bool AEFPPlayer::IsAimMarkerShown() const
{
	return AimMarker && !AimMarker->bHiddenInGame;
}

FVector AEFPPlayer::GetAimMarkerLocation() const
{
	return AimMarker ? AimMarker->GetComponentLocation() : FVector::ZeroVector;
}

void AEFPPlayer::UpdateAimMarker()
{
	UpdateKatanaProp();
	AimedActor = nullptr;
	const bool bCharging = State == EEFPPlayerState::Charging;
	const bool bAiming = State == EEFPPlayerState::Gliding || bCharging;
	if (!bAiming || Weapon != EEFPWeapon::Kick) AimMarker->SetHiddenInGame(true);
	if (!bAiming || Weapon != EEFPWeapon::Katana) bKatanaInReach = false;
	if (!bAiming) return;
	// Whatever the aim lies on is told so: a banded support or a drum lights its hazard band up (Shadow of the
	// Colossus's sigil, brightening as the sword points at it).
	auto Mark = [this](AActor* A)
	{
		AimedActor = A;
		if (AEFPDamageableBody* B = Cast<AEFPDamageableBody>(A)) B->MarkAimed();
	};
	if (Weapon == EEFPWeapon::Katana)
	{
		// Whether a charge down the aim would cut something (the aim dot turns sky blue) - and during the charge,
		// whether a click now would (the cut is the player's call: no auto-cut). The sky-blue cut line once laid on its
		// surface is gone (2026-11-21, a stopgap until a better tell is found).
		FVector A, B;
		AActor* On = nullptr;
		bKatanaInReach = bCharging ? Katana->Preview(Katana->GetCenter(), Katana->GetDirection(), A, B, FEFPTuning::Get().KatanaRange, &On)
			: Katana->Preview(GetBodyCenter(), GetKickDirection(), A, B, -1.f, &On);
		if (bKatanaInReach) Mark(On);
		return;
	}
	if (!AimMarker->GetMaterial(0) || !AimMarker->GetMaterial(0)->IsA<UMaterialInstanceDynamic>())
		EFPAssets::Tint(AimMarker, FLinearColor(1.f, 0.08f, 0.05f));
	// The kick's own sweep: its sphere from the body centre down the aim, as far as the aim ray reaches (the kick has no
	// range of its own any more: it goes until it meets something).
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector From = GetBodyCenter();
	const FVector Dir = GetKickDirection();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPAimMarker), false, this);
	const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, From, From + Dir * (T.AimRayLength * EFP::M),
		FQuat::Identity, EFPCollision::Solid(), FCollisionShape::MakeSphere(WeaponStats.KickRadius * EFP::M), Q);
	AimMarker->SetHiddenInGame(!bHit);
	if (bHit)
	{
		AimMarker->SetWorldLocationAndRotation(Hit.ImpactPoint + Hit.ImpactNormal * 3.0, FRotationMatrix::MakeFromZ(Hit.ImpactNormal).ToQuat());
		Mark(Hit.GetActor());
	}
}

// ----- Course and reset -----

void AEFPPlayer::SetCourse(const FEFPRampPath& Path, const FVector& StructureAnchor, USceneComponent* Frame)
{
	Ramp = Path;
	CourseFrame = Frame;
	RampLocal = Path;
	if (Frame)
	{
		const FTransform F = Frame->GetComponentTransform();
		for (FVector& P : RampLocal.Points) P = F.InverseTransformPosition(P);
	}
	BoundsCenter = StructureAnchor;
	RampForward = CourseForward();
}

FVector AEFPPlayer::CoursePoint(double Distance, FVector& OutTangent) const
{
	const USceneComponent* Frame = CourseFrame.Get();
	if (!Frame) return Ramp.Evaluate(Distance, OutTangent);
	const FTransform F = Frame->GetComponentTransform();
	FVector LocalTangent;
	const FVector P = F.TransformPosition(RampLocal.Evaluate(Distance, LocalTangent));
	OutTangent = F.TransformVectorNoScale(LocalTangent);
	return P;
}

FVector AEFPPlayer::CourseForward() const
{
	if (!Ramp.IsValid()) return RampForward;
	FVector T0;
	FVector F = CoursePoint(Ramp.Length, T0) - CoursePoint(0.0, T0);
	F.Z = 0.0;
	return F.GetSafeNormal();
}

void AEFPPlayer::RideAlong()
{
	if (!CourseFrame.IsValid() || !Ramp.IsValid()) return;
	Feet = CoursePoint(0.0, RideDirection);
	Heading = CourseForward();
	SetActorLocation(Feet);
}

void AEFPPlayer::ResetToStart()
{
	StopRagdoll();
	Kick->Cancel();
	Katana->Cancel();
	bSlashRequested = false;
	CutTime = CutReleaseTime = -1.0; // (a cut held when the attempt was reset never lets go)
	bCutPending = bTrailsArmed = false;
	SwingSamples.Reset();
	State = EEFPPlayerState::Idle;
	Grade = EGaugeGrade::Normal;
	bGaugeJudged = bGaugeActive = bBurstRequested = bAttackRequested = false;
	bSonicBoomed = false;
	SonicBoomRings = ShockRings = 0;
	SpeedShockRings = 0;
	bSpeedShockArmed = bOverShockSpeed = false;
	SpeedShockTravel = 0.0;
	DashSteer = FEFPDashSteer();
	AttackStartTime = -100.0;
	GaugeValue = 0.f;
	RideDistance = 0.0;
	RideSpeed = ForwardSpeed = VerticalSpeed = 0.f;
	SteerInput = FVector2D::ZeroVector;
	Tilt = 0.f;
	Heading = RampForward = CourseForward();
	if (Ramp.IsValid()) Teleport(CoursePoint(0.0, RideDirection));
	CameraFollow = Feet;
	AimYaw = Heading.Rotation().Yaw;
	AimPitch = FEFPTuning::Get().GlideDefaultPitch;
	Model->SetVisibility(true);
}

void AEFPPlayer::BeginReady()
{
	if (State != EEFPPlayerState::Idle) return;
	State = EEFPPlayerState::Ready;
	ReadyStart = GetWorld()->GetTimeSeconds();
}

void AEFPPlayer::Teleport(const FVector& NewFeet)
{
	Feet = NewFeet;
	SetActorLocation(Feet, false, nullptr, ETeleportType::TeleportPhysics);
}

// ----- Input -----

void AEFPPlayer::PressGauge()
{
	if (State != EEFPPlayerState::Ready || bGaugeJudged) return;
	if (!bGaugeActive)
	{
		// The first Space: down into the crouch, gathering power; the gauge starts swinging.
		bGaugeActive = true;
		GaugeStart = GetWorld()->GetTimeSeconds();
		GaugeValue = 0.f;
		OnGaugeStarted.Broadcast();
		return;
	}
	// The second: judged where the gauge is, and off ("팡!").
	Judge(GaugeValue);
}

void AEFPPlayer::PressAttack()
{
	if (State == EEFPPlayerState::Gliding) bAttackRequested = true;
	// A second click during the katana's charge cuts right where it is.
	else if (State == EEFPPlayerState::Charging) bSlashRequested = true;
}

void AEFPPlayer::AddLook(float DX, float DY)
{
	if (State != EEFPPlayerState::Gliding) return;
	const FEFPTuning& T = FEFPTuning::Get();
	AimYaw += DX * T.MouseSensitivity;
	AimPitch = FMath::Clamp(AimPitch + DY * T.MouseSensitivity, T.GlidePitchMin, T.GlidePitchMax);
}

// ----- Queries -----

FVector AEFPPlayer::GetBodyCenter() const
{
	return Feet + Up * (FEFPTuning::Get().BodyCenterHeight * EFP::M);
}

float AEFPPlayer::GetAltitudeM() const
{
	const FVector From = GetBodyCenter();
	FCollisionObjectQueryParams Ground;
	Ground.AddObjectTypesToQuery(EFPCollision::Ground);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, From, From - Up * (500.0 * EFP::M), Ground))
		return Hit.Distance / EFP::M;
	return From.Z / EFP::M + 2.f;
}

float AEFPPlayer::GetAltitudeMultiplier() const
{
	return FEFPTuning::Get().AltitudeMultiplier(GetAltitudeM());
}

float AEFPPlayer::GetKickPower() const
{
	return WeaponStats.KickPowerFor(Grade);
}

FVector AEFPPlayer::GetAimDirection() const
{
	return FRotator(AimPitch, AimYaw, 0.f).Vector();
}

FVector AEFPPlayer::GetKickDirection() const
{
	if (bDebugDirection) return DebugDirection;
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector From = Camera->GetComponentLocation();
	const FVector Fwd = Camera->GetForwardVector();
	FVector AimPoint = From + Fwd * (T.AimFallbackDistance * EFP::M);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPAim), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Fwd * (T.AimRayLength * EFP::M), EFPCollision::Solid(), Q))
		AimPoint = Hit.ImpactPoint;
	const FVector Dir = (AimPoint - GetBodyCenter()).GetSafeNormal();
	return Dir.IsNearlyZero() ? Heading : Dir;
}

// ----- Step -----

void AEFPPlayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FEFPTuning& T = FEFPTuning::Get();
	const float Dt = DeltaSeconds; // one fixed step (0.02 s × time dilation)
	if (bDebugPressSpace)
	{
		bDebugPressSpace = false;
		PressGauge();
	}
	// The staged cut's hold is over: this is the first frame the world runs again (nothing ticks here while it is held).
	if (bCutPending) ReleaseCut();

	switch (State)
	{
	case EEFPPlayerState::Idle:
		RideAlong();
		break;
	case EEFPPlayerState::Ready:
		RideAlong();
		// Standing on the rail until the player starts (Space); then the gauge swings back and forth until the second
		// press - no time limit (the train goes round meanwhile, so when also picks where from).
		if (!bGaugeJudged && bGaugeActive)
			GaugeValue = EFPDamageMath::GaugePingPong((float)(GetWorld()->GetTimeSeconds() - GaugeStart), T.GaugeSweepDuration);
		if (bBurstRequested) StartBurst();
		break;
	case EEFPPlayerState::Burst:
		RideStep(Dt);
		break;
	case EEFPPlayerState::Gliding:
		if (bAttackRequested)
		{
			// the cue going into the attack (FEFPTuning::AttackCueSound; 2026-12-03 the user's list)
			if (USoundBase* Cue = EFPSound::AttackCue())
				UGameplayStatics::PlaySound2D(this, Cue, FEFPTuning::Get().AttackCueVolume, FEFPTuning::Get().AttackCuePitch);
			if (Weapon == EEFPWeapon::Katana) StartCharge();
			else StartKick();
		}
		else GlideStep(Dt);
		break;
	case EEFPPlayerState::Kicking:
		KickStep(Dt);
		break;
	case EEFPPlayerState::Charging:
		ChargeStep(Dt);
		break;
	case EEFPPlayerState::Slashing:
		SlashStep(Dt);
		break;
	case EEFPPlayerState::Done:
		if (bRagdoll) RagdollStep(Dt);
		else AfterFallStep(Dt);
		break;
	default:
		break;
	}

	UpdateModel(DeltaSeconds);
	UpdateFlightWind(DeltaSeconds);
	UpdateGaugeHum(DeltaSeconds);
	UpdateSpeedShock(DeltaSeconds);
	UpdateFlightVapor(DeltaSeconds);
	if (bDriveCamera) UpdateCamera(DeltaSeconds);
	UpdateAimMarker();
	UpdateSwingTrail();
	UpdateSlashArc();
	UpdateSlashTrails();
	SlashTestTick();
}

void AEFPPlayer::Judge(float Value)
{
	Grade = FEFPTuning::Get().GradeFor(Value);
	bGaugeJudged = true;
	bGaugeActive = false;
	OnGaugeResolved.Broadcast(Grade);
	bBurstRequested = true;
}

void AEFPPlayer::StartBurst()
{
	const FEFPTuning& T = FEFPTuning::Get();
	bBurstRequested = false;
	State = EEFPPlayerState::Burst;
	// "팡!": popped off the deck at part of the launch speed; the run then builds it up to the full speed at the lip.
	RideSpeed = T.LaunchSpeed(Grade) * T.BurstStartSpeedRatio;
	BurstStartTime = GetWorld()->GetTimeSeconds();
	const float Strength = Grade == EGaugeGrade::Perfect ? 1.f : Grade == EGaugeGrade::Good ? 0.75f : 0.5f;
	EFPSound::Play(this, EEFPSfx::Pop, 0.6f + 0.4f * Strength, 1.1f - 0.1f * Strength);
	EFPSound::Play(this, EEFPSfx::Jump, 1.f, 0.9f);
	bFootDown[0] = bFootDown[1] = true; // both on the deck at the start: the first step is the first one down again
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this))
	{
		Time->Hitstop(T.BurstHitstop, T.HitstopTimeScale);
		Time->Shake(Strength);
	}
	// The momentum shows in the air from here (spec 킥 연출): Good a shock ring off the deck, Perfect a sonic boom.
	FVector Along;
	CoursePoint(RideDistance, Along);
	BurstRing(GetBodyCenter(), Along.IsNearlyZero() ? Heading : Along);
	OnBurst.Broadcast();
}

void AEFPPlayer::RideStep(float Dt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	// Faster with every metre: from the pop's speed to the launch speed at the lip
	const float Run01 = Ramp.Length > 0.0 ? FMath::Clamp((float)(RideDistance / Ramp.Length), 0.f, 1.f) : 1.f;
	RideSpeed = T.LaunchSpeed(Grade) * FMath::Lerp(T.BurstStartSpeedRatio, 1.f, Run01);
	RideDistance += RideSpeed * EFP::M * Dt;
	FVector Tangent;
	if (RideDistance >= Ramp.Length)
	{
		Feet = CoursePoint(Ramp.Length, Tangent);
		RideDirection = Tangent;
		SetActorLocation(Feet);
		Launch();
		return;
	}
	Feet = CoursePoint(RideDistance, Tangent);
	RideDirection = Tangent;
	SetActorLocation(Feet);
}

void AEFPPlayer::Launch()
{
	const FEFPTuning& T = FEFPTuning::Get();
	const float Speed = T.LaunchSpeed(Grade);
	const float Pitch = FMath::DegreesToRadians(T.LaunchPitch);
	// Along the rail as it points now (at the island centre); the train's own speed is not added, so the launch
	// numbers stay the spec's.
	Heading = RampForward = CourseForward();
	ForwardSpeed = Speed * FMath::Cos(Pitch);
	VerticalSpeed = Speed * FMath::Sin(Pitch);
	State = EEFPPlayerState::Gliding;
	LaunchTime = GetWorld()->GetTimeSeconds();
	AimYaw = Heading.Rotation().Yaw;
	AimPitch = T.GlideDefaultPitch;
	DiveCam = 0.f;
	// (no sound at the leap any more: the user, 2026-11-28 - it was the jump grunt and the rush)
	OnLaunched.Broadcast();
}

void AEFPPlayer::GlideStep(float Dt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const bool bDive = SteerInput.Y > 0.5f;
	const bool bFlare = SteerInput.Y < -0.5f;

	Heading = Heading.RotateAngleAxis(SteerInput.X * T.TurnRate * Dt, Up).GetSafeNormal();

	float Gravity = bFlare ? T.FlareGravity : T.GlideGravity;
	// (a dive first cuts what is left of the launch's climb)
	if (bDive) Gravity += T.DiveExtraGravity + (VerticalSpeed > 0.f ? T.DiveClimbCut : 0.f);
	const float MaxFall = bDive ? T.DiveMaxFallSpeed : T.MaxFallSpeed;
	VerticalSpeed -= Gravity * Dt;
	if (VerticalSpeed < -MaxFall)
		VerticalSpeed = FMath::FInterpConstantTo(VerticalSpeed, -MaxFall, Dt, T.FallSpeedRecovery);

	if (bDive) ForwardSpeed = FMath::Min(ForwardSpeed + T.DiveForwardAcceleration * Dt, FMath::Max(ForwardSpeed, T.DiveMaxForwardSpeed));
	if (bFlare) ForwardSpeed = FMath::Max(T.MinForwardSpeed, ForwardSpeed - T.FlareForwardDeceleration * Dt);
	// (past the glide's top speed only in a dive; let go, it eases back down)
	if (!bDive && ForwardSpeed > T.MaxForwardSpeed)
		ForwardSpeed = FMath::FInterpConstantTo(ForwardSpeed, T.MaxForwardSpeed, Dt, T.DiveForwardAcceleration);

	const FVector Delta = (Heading * ForwardSpeed + Up * VerticalSpeed) * (EFP::M * Dt);
	const FVector Dir = Delta.GetSafeNormal();
	const FVector Center = GetBodyCenter();
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(T.BodyRadius * EFP::M);
	UWorld* World = GetWorld();

	TArray<FOverlapResult> Overlaps;
	if (World->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, EFPCollision::Solid(), Sphere) && Overlaps.Num() > 0)
	{
		Contact(Overlaps[0].GetComponent(), Dir);
		return;
	}
	FHitResult Hit;
	if (World->SweepSingleByObjectType(Hit, Center, Center + Delta, FQuat::Identity, EFPCollision::Solid(), Sphere))
	{
		Feet += Dir * Hit.Distance;
		SetActorLocation(Feet);
		Contact(Hit.GetComponent(), Dir);
		return;
	}

	Feet += Delta;
	SetActorLocation(Feet);

	FVector Flat = Feet - BoundsCenter;
	Flat.Z = 0.0;
	if (Feet.Z < T.OutOfBoundsMinY * EFP::M || Flat.Size() > T.OutOfBoundsDistance * EFP::M)
		EndAttempt(EEFPAttemptEnd::OutOfBounds);
}

void AEFPPlayer::Contact(UPrimitiveComponent* Comp, const FVector& Dir)
{
	if (AEFPDamageableBody* Body = Comp ? Cast<AEFPDamageableBody>(Comp->GetOwner()) : nullptr)
		Body->ApplyDamage(GetKickPower() * FEFPTuning::Get().NoKickImpactPowerRatio, Dir);
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->Shake(0.5f);
	const float Speed = FMath::Sqrt(ForwardSpeed * ForwardSpeed + VerticalSpeed * VerticalSpeed);
	EndAttempt(EEFPAttemptEnd::Collided);
	// Flown into it without attacking (the user, 2026-12-03): she goes limp
	StartRagdoll(Dir, Speed);
}

void AEFPPlayer::StartRagdoll(const FVector& Dir, float SpeedMS)
{
	if (bRagdoll || !Model || !Model->GetPhysicsAsset()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	bRagdoll = true;
	RagdollStill = 0.f;
	bLanded = false;
	Model->SetCollisionObjectType(ECC_PhysicsBody);
	Model->SetCollisionResponseToAllChannels(ECR_Ignore);
	Model->SetCollisionResponseToChannel(EFPCollision::Ground, ECR_Block);
	Model->SetCollisionResponseToChannel(EFPCollision::Block, ECR_Block);
	Model->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Model->SetAllBodiesSimulatePhysics(true);
	Model->SetSimulatePhysics(true); // (detaches it from the root: AttachToComponent again in StopRagdoll)
	Model->SetAllMassScale(T.RagdollMassScale);
	Model->bBlendPhysics = true;
	// Thrown back off what it hit, a little up, tumbling
	const FVector Back = -Dir.GetSafeNormal();
	const FVector V = (Back * FMath::Min(SpeedMS * T.RagdollBounce, T.RagdollMaxBack) + Up * T.RagdollPop) * EFP::M;
	Model->SetAllPhysicsLinearVelocity(V);
	const FVector Axis = FVector::CrossProduct(Dir, Up).GetSafeNormal();
	Model->SetAllPhysicsAngularVelocityInRadians(Axis * T.RagdollSpin);
	Model->WakeAllRigidBodies();
}

void AEFPPlayer::StopRagdoll()
{
	if (!bRagdoll) return;
	bRagdoll = false;
	Model->SetSimulatePhysics(false);
	Model->SetAllBodiesSimulatePhysics(false);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->bBlendPhysics = false;
	Model->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
	Model->SetUsingAbsoluteLocation(true);
	Model->SetUsingAbsoluteRotation(true);
}

void AEFPPlayer::RagdollStep(float Dt)
{
	// The actor (and so the camera and the rest that read Feet) follows the limp body's pelvis; still for a moment, or
	// into the sea, it has landed.
	const FEFPTuning& T = FEFPTuning::Get();
	const FName Pelvis = Model->DoesSocketExist(TEXT("pelvis")) ? FName(TEXT("pelvis")) : NAME_None;
	const FVector At = Pelvis.IsNone() ? Model->Bounds.Origin : Model->GetSocketLocation(Pelvis);
	Feet = At - Up * (T.BodyCenterHeight * EFP::M);
	SetActorLocation(Feet);
	const float Speed = (Pelvis.IsNone() ? Model->GetPhysicsLinearVelocity() : Model->GetPhysicsLinearVelocity(Pelvis)).Size() / EFP::M;
	RagdollStill = Speed < T.RagdollRestSpeed ? RagdollStill + Dt : 0.f;
	if (!bLanded && (RagdollStill > 0.4f || At.Z < T.OutOfBoundsMinY * EFP::M))
	{
		bLanded = true;
		EFPSound::Play(this, EEFPSfx::Land, 0.7f, 0.8f);
	}
	// (gone under the sea: held there rather than falling for ever)
	if (At.Z < (T.OutOfBoundsMinY - 20.f) * EFP::M && Model->IsSimulatingPhysics()) Model->SetAllBodiesSimulatePhysics(false);
}

void AEFPPlayer::StartKick()
{
	bAttackRequested = false;
	FVector Dir = GetKickDirection();
	if (Dir.SizeSquared() < 0.001) Dir = Heading;
	LastKickAltitudeMultiplier = DebugAltitudeMultiplier >= 0.f ? DebugAltitudeMultiplier : GetAltitudeMultiplier();
	DebugAltitudeMultiplier = -1.f;
	LastKickPower = GetKickPower() * LastKickAltitudeMultiplier;
	Kick->Begin(GetBodyCenter(), Dir, LastKickPower, Grade);
	DashSteer.Begin(Dir, SteerInput);
	State = EEFPPlayerState::Kicking;
	AttackStartTime = GetWorld()->GetTimeSeconds();
	SonicBoom(GetBodyCenter(), Dir);
	OnKickStarted.Broadcast();
}

void AEFPPlayer::KickStep(float Dt)
{
	// A/D/W turn the dash a little (spec 돌진 중 미세 조향): turned first, then swept along the new way. With no key
	// pressed since it started it goes dead straight (the solve tests' kicks).
	if (Kick->IsActive())
	{
		const FVector D = DashSteer.Step(SteerInput, Dt);
		if (DashSteer.IsTurned()) Kick->SteerTo(D);
	}
	const FEFPTuning& T = FEFPTuning::Get();
	bool bEnded = Kick->Step(Dt);
	Feet = Kick->GetCenter() - Up * (T.BodyCenterHeight * EFP::M);
	SetActorLocation(Feet);
	// No range any more (spec 킥, 2026-11-25): it goes until it meets something, and leaving the play area ends it as a
	// glide out of it does - quietly, with nothing hit.
	if (!bEnded)
	{
		FVector Flat = Feet - BoundsCenter;
		Flat.Z = 0.0;
		if (Feet.Z < T.OutOfBoundsMinY * EFP::M || Flat.Size() > T.OutOfBoundsDistance * EFP::M)
		{
			Kick->Whiff();
			EndAttempt(EEFPAttemptEnd::OutOfBounds);
			return;
		}
	}
	if (bEnded) EndAttempt(EEFPAttemptEnd::KickFinished);
}

// ----- Katana -----

void AEFPPlayer::StartCharge()
{
	bAttackRequested = false;
	bSlashRequested = false;
	FVector Dir = GetKickDirection();
	if (Dir.SizeSquared() < 0.001) Dir = Heading;
	bKatanaInReach = false;
	CutTime = CutReleaseTime = -1.0;
	bCutPending = false;
	bChargeContact = false;
	Katana->BeginCharge(GetBodyCenter(), Dir);
	DashSteer.Begin(Dir, SteerInput);
	State = EEFPPlayerState::Charging;
	AttackStartTime = GetWorld()->GetTimeSeconds();
	SonicBoom(GetBodyCenter(), Dir);
	OnKickStarted.Broadcast();
}

void AEFPPlayer::ChargeStep(float Dt)
{
	// The cut is the player's second click - or the moment the charge actually runs into something it can cut (a
	// target, a block, a barrel: whatever is in the way of what was aimed at, the user 11-18). Running into the ground
	// or the sea stops it there, and the trooper drops and lands. No time limit: it goes until it meets something
	// (leaving the play area ends it as a glide out of it does).
	if (bSlashRequested)
	{
		bSlashRequested = false;
		Katana->EndCharge();
		StartSlash(Katana->GetDirection()); // (the way the charge goes now, steered or not: the cut lies along it)
		return;
	}
	// A/D/W turn the charge a little, as the kick (spec 돌진 중 미세 조향); turned first, then moved.
	{
		const FVector D = DashSteer.Step(SteerInput, Dt);
		if (DashSteer.IsTurned()) Katana->SteerCharge(D);
	}
	const EEFPChargeStep Step = Katana->StepCharge(Dt);
	Feet = Katana->GetCenter() - Up * (FEFPTuning::Get().BodyCenterHeight * EFP::M);
	SetActorLocation(Feet);
	if (Step == EEFPChargeStep::Moving)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		FVector Flat = Feet - BoundsCenter;
		Flat.Z = 0.0;
		if (Feet.Z < T.OutOfBoundsMinY * EFP::M || Flat.Size() > T.OutOfBoundsDistance * EFP::M)
		{
			Katana->EndCharge();
			EndAttempt(EEFPAttemptEnd::OutOfBounds);
		}
		return;
	}
	Katana->EndCharge();
	bChargeContact = true; // (the swing that follows - or the landing, if there's nothing to cut - is the strike's end)
	UPrimitiveComponent* Hit = Katana->GetContactComponent();
	const AEFPDamageableBody* Body = Hit ? Cast<AEFPDamageableBody>(Hit->GetOwner()) : nullptr;
	if (Body && !Body->IsBroken()) StartSlash(Katana->GetDirection()); // touched something cuttable: cut it
	else Contact(Hit, Katana->GetDirection());
}

void AEFPPlayer::StartSlash(const FVector& Dir)
{
	const FEFPTuning& T = FEFPTuning::Get();
	bAttackRequested = false;
	bKatanaInReach = false;
	State = EEFPPlayerState::Slashing;
	// The cut itself is made here, on contact, as it always was (physics and replays don't change)...
	Katana->Begin(GetBodyCenter(), Dir, Grade);
	CutCentre = Katana->GetSlashCentre();
	CutDir = Katana->GetDirection();
	bCutHit = !Katana->Whiffed();
	SlashStamp = GetWorld()->GetRealTimeSeconds();
	SlashCount++;
	UE_LOG(LogTemp, Display, TEXT("EFP cut: body %s centre %s (%.1f m off) dir %s hit %d"), *GetBodyCenter().ToString(),
		*CutCentre.ToString(), FVector::Dist(GetBodyCenter(), CutCentre) / EFP::M, *CutDir.ToString(), bCutHit ? 1 : 0);
	// ...but when it meets something and the player's camera is on, the bare hitstop gives way to a moment of slow
	// motion (the user, 2026-11-24: the camera stays as it is, the cut goes slow), the slash drawing slowly through it.
	// (bKatanaCutCamera instead stages it after the user's finisher clip: the world frozen a while longer, the camera
	// cut in to the side - AEFPCameraManager - and the swing going off on the release, the first frame the world runs
	// again: Tick.)
	if (bCutHit && bDriveCamera && T.bKatanaCutCamera && T.KatanaHoldTime > 0.f)
	{
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->Hitstop(T.KatanaHoldTime, T.HitstopTimeScale);
		CutTime = SlashStamp;
		CutReleaseTime = -1.0;
		bCutPending = true;
		PlaceSlashTrails(CutCentre, CutDir); // (waiting at the line's start, unlit, through the hold)
		return;
	}
	if (bCutHit && bDriveCamera && T.KatanaSlowTime > 0.f)
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this))
		{
			Time->ClearHitstop();
			Time->Slowmo(T.KatanaSlowTime, T.KatanaSlowScale);
		}
	ReleaseCut();
}

void AEFPPlayer::ReleaseCut()
{
	const FEFPTuning& T = FEFPTuning::Get();
	bCutPending = false;
	if (CutTime >= 0.0 && CutReleaseTime < 0.0) CutReleaseTime = GetWorld()->GetRealTimeSeconds();
	EFPSound::Play(this, EEFPSfx::Slash);
	if (bCutHit)
	{
		// The weight of it: a low thud under the slash, and the shake (the hit's own, moved here from the cut)
		if (T.KatanaImpactVolume > 0.f) EFPSound::Play(this, EEFPSfx::KickHit, T.KatanaImpactVolume, T.KatanaImpactPitch);
		if (T.KatanaImpactSubVolume > 0.f) EFPSound::Play(this, EEFPSfx::KickSub, T.KatanaImpactSubVolume, T.KickSubPitch);
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this))
		{
			if (T.KatanaReleaseShake > 0.f) Time->Shake(T.KatanaReleaseShake);
			// One push along the stroke: the cut line runs from upper left to lower right on the screen
			// (KatanaCutAngle below the horizontal), and the picture moves that way with the blade.
			const float A = FMath::DegreesToRadians(T.KatanaCutAngle);
			const float Scale = FMath::Max(0.05f, Time->CurrentScale()); // game s -> real s (the slow motion)
			Time->Snap(FVector2D(FMath::Cos(A), FMath::Sin(A)), T.KatanaSnapTurn, T.KatanaSnapTime / Scale);
			Time->Rumble(1.f, 0.3f);
		}
	}
	PlaySlashFx(CutCentre, CutDir, bCutHit);
}

namespace
{
	/** Dev: -EFPSlashTrails=Mystic,LightSaber,... (and -EFPSlashHits=... for the bursts, else the same) - the SlashTrail
	 *  pack's styles to use instead, one per slash in turn. */
	const TArray<FString>& DevSlashStyles(bool bHit)
	{
		static TArray<FString> Styles[2];
		static bool bParsed = false;
		if (!bParsed)
		{
			bParsed = true;
			FString List;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPSlashTrails="), List, false)) List.ParseIntoArray(Styles[0], TEXT(","));
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPSlashHits="), List, false)) List.ParseIntoArray(Styles[1], TEXT(","));
			else Styles[1] = Styles[0];
		}
		return Styles[bHit ? 1 : 0];
	}

	/** The slash's trail (or, bHit, its hit burst) for the Index-th slash. */
	UNiagaraSystem* SlashSystem(int32 Index, bool bHit)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		FString Path = bHit ? T.KatanaHitSystem : T.KatanaTrailSystem;
		if (const TArray<FString>& Styles = DevSlashStyles(bHit); Styles.Num() > 0)
		{
			const FString& S = Styles[FMath::Max(0, Index) % Styles.Num()];
			const FString Name = bHit ? FString::Printf(TEXT("NS_Hit_%s_Once"), *S) : FString::Printf(TEXT("NS_SlashTrail_%s"), *S);
			Path = FString::Printf(TEXT("/Game/Assets/VFX/SlashTrail_SoftTofu/Niagara/%s/%s.%s"), *S, *Name, *Name);
		}
		return Path.IsEmpty() ? nullptr : LoadObject<UNiagaraSystem>(nullptr, *Path);
	}

	/**
	 * Tints a SlashTrail pack system: its colour parameters (Color, Color_, Color2) take Colour as whatever type each
	 * really is. (The trails' Color_ is a Vector3: set as a LinearColor it only added a parameter nothing read, and the
	 * pack's own colour stayed.)
	 */
	void TintFx(UNiagaraComponent* C, const FLinearColor& Colour)
	{
		static const FName Names[] = { TEXT("User.Color"), TEXT("User.Color_"), TEXT("User.Color2") };
		for (const FNiagaraVariableWithOffset& V : TArray<FNiagaraVariableWithOffset>(C->GetOverrideParameters().ReadParameterVariables()))
		{
			const FName Name = V.GetName();
			if (Name != Names[0] && Name != Names[1] && Name != Names[2]) continue;
			const FName Short(*Name.ToString().RightChop(5)); // (without "User.")
			if (V.GetType() == FNiagaraTypeDefinition::GetColorDef()) C->SetVariableLinearColor(Short, Colour);
			else if (V.GetType() == FNiagaraTypeDefinition::GetVec3Def()) C->SetVariableVec3(Short, FVector(Colour.R, Colour.G, Colour.B));
			else if (V.GetType() == FNiagaraTypeDefinition::GetVec4Def()) C->SetVariableVec4(Short, FVector4(Colour.R, Colour.G, Colour.B, Colour.A));
		}
	}

	/** MixedVFX's Lightning hit burst (sparks, flash, smoke; copied from the user's NobleThief project): the crescent's. */
	UNiagaraSystem* CrescentHitSystem()
	{
		static TWeakObjectPtr<UNiagaraSystem> S;
		if (!S.IsValid())
			S = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Assets/VFX/MixedVFX/Particles/Slashes/SeparateParts/Hits/NS_LightningSlash_Hit.NS_LightningSlash_Hit"));
		return S.Get();
	}
}

void AEFPPlayer::PlaySlashFx(const FVector& Centre, const FVector& Dir, bool bHit)
{
	const FEFPTuning& T = FEFPTuning::Get();
	UWorld* World = GetWorld();
	if (!World) return;
	// The cut plane holds the aim, so from the camera behind the trooper the cut shows as a line across the screen:
	// the blade-length line along Sweep (upper left to lower right).
	FVector Sweep, Normal;
	EFPKatanaMath::BladeAxes(Dir, T.KatanaCutAngle, Sweep, Normal);
	if (T.bKatanaCrescent)
	{
		PlaySlashCrescent(Centre, Sweep, Normal);
		if (bHit)
			if (UNiagaraSystem* Hit = CrescentHitSystem())
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Hit, Centre, Dir.Rotation(), FVector(1.0), true, true, ENCPoolMethod::AutoRelease);
		return;
	}

	// The reference's streaks (placed at the cut already when it was staged). Lit now if they have stood there a frame,
	// else on the next: a trail lit in the frame it was moved draws a streak from where it stood before (the world's
	// origin, the first time - a beam across the whole stage).
	if (TrailsPlacedFor != SlashCount) PlaceSlashTrails(Centre, Dir);
	if (GFrameCounter > TrailsPlacedFrame) LightSlashTrails();
	else bTrailsArmed = true;

	const int32 Index = SlashCount - 1;
	// (its size follows the blade's reach: KatanaFxScale, 1 at +8)
	const float HitScale = T.KatanaHitScale * KatanaFxScale();
	if (bHit && HitScale > 0.f)
		if (UNiagaraSystem* Hit = SlashSystem(Index, true))
			if (UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Hit, Centre, Dir.Rotation(), FVector(HitScale), true, true, ENCPoolMethod::AutoRelease))
			{
				// (the pack pulls its burst toward the camera; the attack camera rides 3 m behind, right on top of it)
				C->SetVariableFloat(TEXT("Camera Offset Amount"), T.KatanaHitCameraOffset);
				C->SetVariableFloat(TEXT("CameraOffsetAmount"), T.KatanaHitCameraOffset);
				// Its sprites keep their own size whatever the component's scale (LightSaber's flare stood as a beam
				// across the whole screen at ×0.3): scaled down with it.
				for (const TCHAR* SizeName : { TEXT("Size_Flare"), TEXT("Size_Spark"), TEXT("Size_Lightning") })
				{
					const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), FName(FString(TEXT("User.")) + SizeName));
					const float Size = C->GetOverrideParameters().GetParameterValueOrDefault<float>(Var, -1.f);
					if (Size > 0.f) C->SetVariableFloat(FName(SizeName), Size * HitScale);
				}
				// The flare: the thin red line through the cut (User.Size_Flare, a Vector2 - Basic's 8 × 900, width ×
				// length - so the float pass above never touched it). The user, 2026-11-25: that red flash big enough to
				// slice the screen. Set from the cut's distance to the camera: FlareScreenLength × it long (past both
				// edges), FlareScreenWidth × it thick, over the component's scale (the sprite takes it).
				if (T.KatanaHitFlareScreenLength > 0.f)
				{
					const FNiagaraVariable Var(FNiagaraTypeDefinition::GetVec2Def(), TEXT("User.Size_Flare"));
					const FVector2f Size = C->GetOverrideParameters().GetParameterValueOrDefault<FVector2f>(Var, FVector2f(-1.f));
					const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
					if (Size.X > 0.f && Cam)
					{
						const float D = (float)FVector::Dist(Cam->GetCameraLocation(), Centre) / FMath::Max(0.01f, HitScale);
						C->SetVariableVec2(TEXT("Size_Flare"), FVector2D(FMath::Max(Size.X, D * T.KatanaHitFlareScreenWidth * KatanaFxScale()),
							FMath::Max(Size.Y, D * T.KatanaHitFlareScreenLength)));
					}
				}
				if (T.KatanaHitTint.A > 0.f) TintFx(C, AttackColour(T.KatanaHitTint, -1));
			}
}

void AEFPPlayer::PlaceSlashTrails(const FVector& Centre, const FVector& Dir)
{
	// The pack's sword trail carried down the cut line, start to end, the ribbon it leaves laid in the world. The trail
	// is the surface its blade sweeps (the component's X, SwordLength long - how the user's NobleThief hangs it on a
	// sword). Laid across the line (along Normal: across it on screen, KatanaTrailBlade 1) the band it leaves faces the
	// camera behind the trooper - a stroke down the cut line; laid along the way the cut went (0) it lies in the cut
	// plane, edge-on from behind. TrailCount of them side by side across the line, each a little shorter and a beat
	// later than the one before; bowing out toward -Normal (up and right of the line on screen, the outside of a swing
	// from the upper left).
	const FEFPTuning& T = FEFPTuning::Get();
	FVector Sweep, Normal;
	EFPKatanaMath::BladeAxes(Dir, T.KatanaCutAngle, Sweep, Normal);
	TrailsPlacedFor = SlashCount;
	TrailsPlacedFrame = GFrameCounter;
	bTrailsArmed = false;
	UNiagaraSystem* Trail = SlashSystem(SlashCount - 1, false);
	const int32 N = Trail ? FMath::Clamp(T.KatanaTrailCount, 1, 4) : 0;
	TrailsCount = N;
	while (SlashTrails.Num() < N)
	{
		UNiagaraComponent* C = NewObject<UNiagaraComponent>(this);
		C->SetAutoActivate(false);
		C->SetupAttachment(Root);
		C->SetAbsolute(true, true, true);
		C->RegisterComponent();
		SlashTrails.Add(C);
	}
	const double Half = WeaponStats.KatanaBladeLength * 0.5 * (1.0 + T.KatanaTrailOvershoot) * EFP::M;
	const FVector BladeAxis = T.KatanaTrailBlade == 1 ? Normal : Dir.GetSafeNormal();
	const FQuat Rot = FRotationMatrix::MakeFromXY(BladeAxis, Sweep).ToQuat();
	const float Fx = KatanaFxScale(); // (the streaks' thickness follows the blade's reach, 1 at +8)
	const FVector Hilt = -BladeAxis * (T.KatanaTrailSword * Fx * 0.5); // (cm: the blade's middle on the line)
	TrailFrom.SetNum(N);
	TrailTo.SetNum(N);
	TrailBow = -Normal * (T.KatanaTrailBulge * EFP::M);
	for (int32 i = 0; i < SlashTrails.Num(); i++)
	{
		UNiagaraComponent* C = SlashTrails[i];
		if (!C) continue;
		if (i >= N)
		{
			C->Deactivate();
			continue;
		}
		const double Across = (i - (N - 1) * 0.5) * T.KatanaTrailGap * EFP::M;
		const double Len = Half * (1.0 - 0.2 * i);
		const FVector Mid = Centre + Normal * Across + Hilt;
		TrailFrom[i] = Mid - Sweep * Len;
		TrailTo[i] = Mid + Sweep * Len;
		if (C->IsActive()) C->Deactivate(); // (a last slash still drawing stops where it is)
		if (C->GetAsset() != Trail) C->SetAsset(Trail);
		C->SetWorldLocationAndRotation(TrailFrom[i], Rot);
		C->SetVariableFloat(TEXT("SwordLength"), T.KatanaTrailSword * Fx * (i == 0 ? 1.f : 0.6f));
		C->SetVariableFloat(TEXT("Lifetime_SlashTrail"), T.KatanaTrailLife);
		const float Width = T.KatanaTrailWidth * Fx * (i == 0 ? 1.f : 0.5f);
		C->SetVariableFloat(TEXT("TrailWidth"), Width);
		C->SetVariableFloat(TEXT("Trail Width"), Width);
		if (T.KatanaTrailTint.A > 0.f) TintFx(C, AttackColour(T.KatanaTrailTint, i == 0 ? 0 : 1)); // (a level's two colours: one a streak)
		// Started here at once with its spawn rate at nothing (LightSlashTrails gives it back): a ribbon's first
		// particles are spread from where the system last ticked - the last slash's end, or the world's origin the
		// first time - so lit cold it drew a streak right across the stage to here.
		if (TrailRates.Num() <= i) TrailRates.SetNum(i + 1);
		TrailRates[i] = { NAME_None, 0.f };
		for (const TCHAR* RateName : { TEXT("SpawnRate_SlashTrail"), TEXT("SpawnRate_Trail") })
		{
			const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), FName(FString(TEXT("User.")) + RateName));
			const float Rate = C->GetOverrideParameters().GetParameterValueOrDefault<float>(Var, -1.f);
			if (Rate < 0.f) continue;
			TrailRates[i] = { FName(RateName), Rate };
			C->SetVariableFloat(FName(RateName), 0.f);
			C->Activate(true);
			break;
		}
	}
}

void AEFPPlayer::LightSlashTrails()
{
	bTrailsArmed = false;
	for (int32 i = 0; i < TrailsCount && i < SlashTrails.Num(); i++)
		if (UNiagaraComponent* C = SlashTrails[i])
		{
			if (i < TrailRates.Num() && !TrailRates[i].Key.IsNone())
			{
				C->SetVariableFloat(TrailRates[i].Key, TrailRates[i].Value);
				if (!C->IsActive()) C->Activate(true);
			}
			else C->Activate(true);
		}
	TrailStart = TrailsCount > 0 && GetWorld() ? GetWorld()->GetTimeSeconds() : -1.0;
}

void AEFPPlayer::UpdateSlashTrails()
{
	if (bTrailsArmed && GFrameCounter > TrailsPlacedFrame)
	{
		LightSlashTrails();
		return; // (they set off down the line from the next frame)
	}
	if (TrailStart < 0.0 || !GetWorld()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	// Game time: the cut's slow motion slows the stroke with the ribbons it leaves (Niagara runs in game time).
	const float E = (float)(GetWorld()->GetTimeSeconds() - TrailStart);
	bool bAnyRunning = false;
	for (int32 i = 0; i < SlashTrails.Num() && i < TrailFrom.Num(); i++)
	{
		UNiagaraComponent* C = SlashTrails[i];
		if (!C || !C->IsActive()) continue;
		// Quick off the mark, slowing at the end of the stroke; the second one a beat behind.
		const float A = FMath::Clamp((E - 0.02f * i) / FMath::Max(0.01f, T.KatanaTrailSweepTime), 0.f, 1.f);
		const float Eased = 1.f - (1.f - A) * (1.f - A);
		C->SetWorldLocation(FMath::Lerp(TrailFrom[i], TrailTo[i], (double)Eased) + TrailBow * FMath::Sin(PI * Eased));
		if (A >= 1.f) C->Deactivate(); // the ribbon already drawn fades out on its own
		else bAnyRunning = true;
	}
	if (!bAnyRunning) TrailStart = -1.0;
}

void AEFPPlayer::UpdateSwingTrail()
{
	// The blade's swing (the user, 2026-11-24: its trail only while the blade swings - the cut's swing and its play-out
	// after the lunge). Each frame of the swing keeps where the blade's inner end and tip are in the body mesh's own
	// space; the strip between the samples of the last SwingTrailLife s is drawn on a mesh fixed to the body, newest
	// solid, older ones fading. (In the world the lunge drags any trail out along the line the attack camera rides 3 m
	// back: it stood up the middle of the screen as a beam.)
	const FEFPTuning& T = FEFPTuning::Get();
	UWorld* World = GetWorld();
	if (!SwingTrail || !World || !Model) return;
	const double Now = World->GetTimeSeconds();
	const bool bSwinging = Weapon == EEFPWeapon::Katana && Blade && !Blade->bHiddenInGame
		&& (State == EEFPPlayerState::Slashing || (State == EEFPPlayerState::Done && Finisher));
	if (bSwinging)
	{
		const FTransform BladeTf = Blade->GetComponentTransform();
		const FTransform BodyTf = Model->GetComponentTransform();
		FSwingSample S;
		S.Base = BodyTf.InverseTransformPosition(BladeTf.TransformPosition(FVector(T.KatanaSwingTrailFromX, 0.0, 0.0)));
		S.Tip = BodyTf.InverseTransformPosition(BladeTf.TransformPosition(FVector(T.KatanaBladeTipX, 0.0, 0.0)));
		S.Time = Now;
		SwingSamples.Add(S);
	}
	const double Life = FMath::Max(0.01f, T.KatanaSwingTrailLife);
	SwingSamples.RemoveAll([Now, Life](const FSwingSample& S) { return Now - S.Time > Life || Now < S.Time; });
	const int32 N = SwingSamples.Num();
	if (N < 2)
	{
		SwingTrail->SetHiddenInGame(true);
		return;
	}
	TArray<FVector> Verts;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;
	TArray<FVector> Normals;
	TArray<int32> Tris;
	Verts.Reserve(N * 2);
	for (int32 i = 0; i < N; i++)
	{
		const FSwingSample& S = SwingSamples[i];
		const double Along = (double)i / (N - 1);
		const uint8 Alpha = (uint8)FMath::Clamp(FMath::RoundToInt(255.0 * (1.0 - (Now - S.Time) / Life)), 0, 255);
		Verts.Add(S.Base);
		Verts.Add(S.Tip);
		UVs.Add(FVector2D(0.0, Along));
		UVs.Add(FVector2D(1.0, Along));
		Colors.Add(FColor(255, 255, 255, Alpha));
		Colors.Add(FColor(255, 255, 255, Alpha));
		Normals.Add(FVector::UpVector);
		Normals.Add(FVector::UpVector);
		if (i > 0)
		{
			const int32 A = (i - 1) * 2, B = i * 2;
			Tris.Append({ A, A + 1, B + 1, A, B + 1, B });
		}
	}
	SwingTrail->CreateMeshSection(0, Verts, Tris, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	if (!SwingTrailMat)
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Weapons/Katana/M_KatanaSwingTrail.M_KatanaSwingTrail")))
		{
			SwingTrailMat = UMaterialInstanceDynamic::Create(M, this);
			SwingTrailMat->SetVectorParameterValue(TEXT("Color"), T.KatanaSwingTrailColor);
			SwingTrailMat->SetScalarParameterValue(TEXT("Intensity"), T.KatanaSwingTrailIntensity);
			SwingTrailMat->SetScalarParameterValue(TEXT("Opacity"), T.KatanaSwingTrailOpacity);
		}
	SwingTrail->SetMaterial(0, SwingTrailMat);
	SwingTrail->SetHiddenInGame(false);
}

void AEFPPlayer::PlaySlashCrescent(const FVector& Centre, const FVector& Sweep, const FVector& Normal)
{
	const FEFPTuning& T = FEFPTuning::Get();
	// The crescent lies face-on to the camera with its two ends on the cut line's two ends, bowing Bulge across it and
	// Width thick at its middle. (MixedVFX's own slash systems keep their ring level in world space, so they can't take
	// this tilt.)
	const double L = WeaponStats.KatanaBladeLength * 0.5 * EFP::M;
	const double S = FMath::Max(1.0, T.KatanaSlashBulge * EFP::M);
	const double W = T.KatanaSlashWidth * EFP::M;
	const double R = (L * L + S * S) / (2.0 * S); // the circle through both ends and the bulge's tip
	const double Alpha = FMath::Asin(FMath::Min(1.0, L / R));
	constexpr int32 Segments = 32;
	TArray<FVector> Verts;
	TArray<FVector2D> UVs;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	for (int32 i = 0; i <= Segments; i++)
	{
		// Local X along the line (the swing runs -L -> +L), Y across it toward the bulge.
		const double Along = (double)i / Segments;
		const double Th = FMath::Lerp(-Alpha, Alpha, Along);
		const FVector Radial(FMath::Sin(Th), FMath::Cos(Th), 0.0);
		const FVector Outer(R * Radial.X, R * Radial.Y + (S - R), 0.0);
		const FVector Inner = Outer - Radial * (W * FMath::Sin(PI * Along));
		Verts.Add(Inner);
		Verts.Add(Outer);
		UVs.Add(FVector2D(0.0, Along));
		UVs.Add(FVector2D(1.0, Along));
		Normals.Add(FVector::UpVector);
		Normals.Add(FVector::UpVector);
		if (i > 0)
		{
			const int32 A = (i - 1) * 2, B = i * 2;
			Tris.Append({ A, A + 1, B + 1, A, B + 1, B });
		}
	}
	SlashArc->CreateMeshSection(0, Verts, Tris, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	if (!SlashArcMat)
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Weapons/Katana/M_KatanaSlash.M_KatanaSlash")))
			SlashArcMat = UMaterialInstanceDynamic::Create(M, this);
	SlashArc->SetMaterial(0, SlashArcMat);
	// Bowing toward -Normal: up and to the right of the line on screen, the outside of a swing from the upper left.
	SlashArc->SetWorldLocationAndRotation(Centre, FRotationMatrix::MakeFromXY(Sweep, -Normal).ToQuat());
	SlashArc->SetHiddenInGame(false);
	SlashArcStart = GetWorld()->GetRealTimeSeconds();
	UpdateSlashArc();
}

void AEFPPlayer::UpdateSlashArc()
{
	if (SlashArcStart < 0.0 || !GetWorld()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	// Real time: the hitstop slows the world, not the slash.
	const float E = (float)(GetWorld()->GetRealTimeSeconds() - SlashArcStart);
	if (E > T.KatanaSlashSweepTime + T.KatanaSlashFadeTime)
	{
		SlashArc->SetHiddenInGame(true);
		SlashArcStart = -1.0;
		return;
	}
	if (!SlashArcMat) return;
	SlashArcMat->SetScalarParameterValue(TEXT("Reveal"), FMath::Clamp(E / FMath::Max(0.01f, T.KatanaSlashSweepTime), 0.f, 1.f) * 1.1f);
	SlashArcMat->SetScalarParameterValue(TEXT("Fade"), 1.f - FMath::Clamp((E - T.KatanaSlashSweepTime) / FMath::Max(0.01f, T.KatanaSlashFadeTime), 0.f, 1.f));
}

void AEFPPlayer::SlashTestTick()
{
	// Dev: -EFPSlashTest plays the slash every 1.6 s half a blade ahead while standing on the rail, the cut line drawn.
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("EFPSlashTest"));
	if (!bTest || State != EEFPPlayerState::Ready || !GetWorld()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector Dir = Heading.GetSafeNormal();
	const FVector Centre = GetBodyCenter() + Dir * (WeaponStats.KatanaBladeLength * 0.5 * EFP::M);
	FVector Sweep, Normal;
	EFPKatanaMath::BladeAxes(Dir, T.KatanaCutAngle, Sweep, Normal);
	const FVector Half = Sweep * (WeaponStats.KatanaBladeLength * 0.5 * EFP::M);
	DrawDebugLine(GetWorld(), Centre - Half, Centre + Half, FColor::Cyan, false, -1.f, 0, 2.f);
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now < NextSlashTest) return;
	NextSlashTest = Now + 1.6;
	SlashStamp = Now;
	SlashCount++;
	PlaySlashFx(Centre, Dir, true);
}

void AEFPPlayer::SlashStep(float Dt)
{
	const bool bEnded = Katana->Step(Dt);
	Feet = Katana->GetCenter() - Up * (FEFPTuning::Get().BodyCenterHeight * EFP::M);
	SetActorLocation(Feet);
	if (bEnded) EndAttempt(EEFPAttemptEnd::KickFinished);
}

void AEFPPlayer::DebugAirborne(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade)
{
	Kick->Cancel();
	Katana->Cancel();
	CutTime = CutReleaseTime = -1.0;
	bCutPending = false;
	bChargeContact = false;
	Grade = InGrade;
	bGaugeJudged = true;
	const FVector Flat(Direction.X, Direction.Y, 0.0);
	Heading = Flat.SizeSquared() > 0.001 ? Flat.GetSafeNormal() : RampForward;
	Teleport(CenterUE - Up * (FEFPTuning::Get().BodyCenterHeight * EFP::M));
	State = EEFPPlayerState::Gliding;
	OnLaunched.Broadcast();
	SetWeapon(EEFPWeapon::Katana);
}

void AEFPPlayer::DebugChargeFrom(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade)
{
	DebugAirborne(CenterUE, Direction, InGrade);
	bDebugDirection = true;
	DebugDirection = Direction.GetSafeNormal();
	StartCharge();
	bDebugDirection = false;
}

void AEFPPlayer::DebugSlashFrom(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade)
{
	DebugAirborne(CenterUE, Direction, InGrade);
	StartSlash(Direction.GetSafeNormal());
}

void AEFPPlayer::AfterFallStep(float Dt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	if (bLanded)
	{
		// Landed - but on what? A storey that then comes down left her standing in the air where it had been (seen in
		// the 2026-11-28 film: a figure hanging over the fallen tower). While something is still under her feet she
		// stays on it (and goes down with it as it settles); when nothing is, she falls again.
		if (Feet.Z < T.OutOfBoundsMinY * EFP::M) return; // (in the sea)
		FCollisionQueryParams Under(SCENE_QUERY_STAT(EFPAfterStand), false, this);
		FHitResult Ground;
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Feet + Up * 30.0, Feet - Up * 25.0, EFPCollision::Solid(), Under))
		{
			Feet = Ground.ImpactPoint;
			SetActorLocation(Feet);
			return;
		}
		bLanded = false;
		AfterFallSpeed = 0.f;
	}
	AfterFallSpeed = FMath::Min(AfterFallSpeed + T.AfterFallGravity * Dt, T.AfterFallMaxSpeed);
	const double Drop = AfterFallSpeed * Dt * EFP::M;
	// Feet first onto whatever is below: the island, the structure, rubble, a target
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPAfterFall), false, this);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Feet + Up * 30.0, Feet - Up * (Drop + 1.0), EFPCollision::Solid(), Q))
	{
		Feet = Hit.ImpactPoint;
		bLanded = true;
		EFPSound::Play(this, EEFPSfx::Land, FMath::Clamp(AfterFallSpeed / 12.f, 0.5f, 1.f));
	}
	else
	{
		Feet -= Up * Drop;
		if (Feet.Z < T.OutOfBoundsMinY * EFP::M) bLanded = true; // into the sea
	}
	SetActorLocation(Feet);
}

void AEFPPlayer::EndAttempt(EEFPAttemptEnd Reason)
{
	if (State == EEFPPlayerState::Done) return;
	State = EEFPPlayerState::Done;
	LastEnd = Reason;
	bLanded = false;
	AfterFallSpeed = 0.f;
	bAttackRequested = false;
	OnAttemptEnded.Broadcast(Reason);
}

// ----- Presentation -----

UEFPTrooperAnimInstance* AEFPPlayer::GetTrooperAnim() const
{
	return Model ? Cast<UEFPTrooperAnimInstance>(Model->GetAnimInstance()) : nullptr;
}

void AEFPPlayer::LoadClips()
{
	if (ClipRefs.Num() > 0) return;
	auto Load = [this](const TCHAR* Name)
	{
		UAnimSequence* A = EFPAssets::CharacterAnim(CharacterIndex, Name);
		if (A) ClipRefs.Add(A);
		return A;
	};
	Clips.Idle = Load(TEXT("M_Idle_Anim"));
	Clips.IdleKick = Load(TEXT("AS_Trooper_IdleKick"));     // Tools/Anim/make_trooper_stances.py
	Clips.IdleKatana = Load(TEXT("AS_Trooper_IdleKatana"));
	Clips.Ready = Load(TEXT("Jump_Anim"));          // its first frame: crouched to spring
	Clips.Sprint = Load(TEXT("Sprint_Anim"));
	Clips.Flip = Load(TEXT("Spin_Anim"));           // tucked into a ball for the somersault off the lip
	Clips.Glide = Load(TEXT("Dive_Forward_A_Anim")); // flat out, arms ahead
	Clips.Dive = Load(TEXT("Dive_Downward_A_Anim")); // head down (W)
	Clips.Flare = Load(TEXT("Dive_Upward_A_Anim"));  // upright (S)
	Clips.KickStart = Load(TEXT("AS_Trooper_KickStart"));
	Clips.KickHold = Load(TEXT("AS_Trooper_KickHold"));
	Clips.Fall = Load(TEXT("Fall_Loop_A_Anim"));
	Clips.Hit = Load(TEXT("Hit_Anim"));
	Clips.Land = Load(TEXT("Land_Recovery_1A_Anim")); // down on the feet, absorbing it, then up
	Clips.Charge = Load(TEXT("AS_Trooper_Charge"));
	Clips.Run = Load(TEXT("GASP_Sprint_Loop_F")); // Game Animation Sample's forward sprint, retargeted (Tools/Anim/retarget_gasp_sprint_to_tester.py)
	Clips.Dash = Load(TEXT("Dash_Forward_A_Anim"));
	Clips.DashStart = Load(TEXT("Dash_Start__Forward_Anim"));
	Clips.Slash = Load(TEXT("AS_Trooper_Slash"));
	// Sword_Animations, retargeted (Tools/Anim/retarget_sword_air_to_tester.py)
	Clips.AirDodge = Load(TEXT("AS_Trooper_AirDodge"));
	Clips.AirStrikeStart = Load(TEXT("AS_Trooper_AirStrikeStart"));
	Clips.AirStrikeLoop = Load(TEXT("AS_Trooper_AirStrikeLoop"));
	Clips.AirStrikeEnd = Load(TEXT("AS_Trooper_AirStrikeEnd"));
	Clips.AirCombo = Load(TEXT("AS_Trooper_AirCombo"));
	Clips.SwordIdle = Load(TEXT("AS_Trooper_SwordIdle"));
	Clips.SwordChargeStart = Load(TEXT("AS_Trooper_SwordChargeStart"));
	Clips.SwordChargeLoop = Load(TEXT("AS_Trooper_SwordChargeLoop"));
	Clips.SwordRun = Load(TEXT("AS_Trooper_SwordRun"));
}

FQuat AEFPPlayer::KickFacing(const FVector& Direction, const FVector& InHeading)
{
	// In the actor's frame (X forward, Z up) the kick pose's leg points forward and Drop below; square to it,
	// forward and up, is where its knee and chest face. Turn that frame onto (kick direction, sky square to it).
	const double Drop = FMath::DegreesToRadians(FEFPTuning::Get().KickPoseDrop);
	const FVector Leg(FMath::Cos(Drop), 0.0, -FMath::Sin(Drop));
	const FVector Front(FMath::Sin(Drop), 0.0, FMath::Cos(Drop));
	const FVector D = Direction.GetSafeNormal();
	FVector Sky = Up - D * (Up | D);
	if (Sky.SizeSquared() < 1e-4) Sky = InHeading - D * (InHeading | D); // straight down: chest to the heading
	const FQuat Pose = FRotationMatrix::MakeFromXZ(Leg, Front).ToQuat();
	const FQuat World = FRotationMatrix::MakeFromXZ(D, Sky.GetSafeNormal()).ToQuat();
	return World * Pose.Inverse();
}

float AEFPPlayer::AttackSpin(float Since, float SpinTime)
{
	if (SpinTime <= 0.f || Since >= SpinTime) return 0.f; // done: a whole turn is no turn
	const float A = FMath::Clamp(Since / SpinTime, 0.f, 1.f);
	return 2.f * PI * (1.f - (1.f - A) * (1.f - A) * (1.f - A)); // ease out: snapped round, settling onto the line
}

float AEFPPlayer::GetAttackSpin() const
{
	if (State != EEFPPlayerState::Kicking && State != EEFPPlayerState::Charging) return 0.f;
	return AttackSpin((float)(GetWorld()->GetTimeSeconds() - AttackStartTime), FEFPTuning::Get().AttackSpinTime);
}

void AEFPPlayer::SpawnRing(const FVector& At, const FVector& Direction, float Scale, bool bHaze)
{
	// The pack's ring (and its heat-haze), laid square to the line (the rings lie flat in their own space, so their
	// up is turned onto the line).
	const FEFPTuning& T = FEFPTuning::Get();
	static TWeakObjectPtr<UNiagaraSystem> Ring, Haze;
	if (!Ring.IsValid()) Ring = LoadObject<UNiagaraSystem>(nullptr, *T.SonicBoomSystem);
	if (!Haze.IsValid()) Haze = LoadObject<UNiagaraSystem>(nullptr, *T.SonicBoomDistortion);
	const FRotator Square = FRotationMatrix::MakeFromZ(Direction.GetSafeNormal()).Rotator();
	for (UNiagaraSystem* S : { Ring.Get(), bHaze ? Haze.Get() : nullptr })
		if (S) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), S, At, Square, FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
	LastRingTime = GetWorld()->GetTimeSeconds();
}

void AEFPPlayer::SonicBoom(const FVector& At, const FVector& Direction)
{
	// The air breaking as the attack goes: at Perfect the sonic-boom ring and haze (spec 킥 연출, 2026-11-21), at Normal
	// and Good a puff of wind off the body. Its size follows the height, like the rest of the momentum.
	const FEFPTuning& T = FEFPTuning::Get();
	// (no sound on the attack's click any more: the user, 2026-11-28 - it was the sonic boom and a whoosh. The time is
	// still kept, so the speed break's own sound doesn't go off in its place right here.)
	LastBoomSoundTime = GetWorld()->GetTimeSeconds();
	// (the attack's own start: sized by the weapon's reach too, 1 at +8)
	const float Size = GetAltitudeMultiplier() * AttackFxScale();
	if (Grade == EGaugeGrade::Perfect)
	{
		SpawnRing(At, Direction, T.SonicBoomScale * Size, true);
		SonicBoomRings++;
	}
	else
	{
		static TWeakObjectPtr<UNiagaraSystem> Wind;
		if (!Wind.IsValid()) Wind = LoadObject<UNiagaraSystem>(nullptr, *T.AttackPuffSystem);
		if (Wind.IsValid())
			if (UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Wind.Get(), At, Direction.Rotation(), FVector(T.AttackPuffScale * Size),
				true, true, ENCPoolMethod::AutoRelease))
			{
				const FLinearColor Colour = AttackColour(T.AttackPuffColour, -1);
				C->SetVariableVec3(TEXT("Color"), FVector(Colour.R, Colour.G, Colour.B)); // (the pack's own at +0)
			}
	}
	bSonicBoomed = true;
}

void AEFPPlayer::BurstRing(const FVector& At, const FVector& Direction)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const float Size = GetAltitudeMultiplier();
	if (Grade == EGaugeGrade::Perfect)
	{
		SpawnRing(At, Direction, T.SonicBoomScale * Size, true);
		SonicBoomRings++;
	}
	else if (Grade == EGaugeGrade::Good)
	{
		SpawnRing(At, Direction, T.LaunchRingScale * Size, false);
		ShockRings++;
	}
}

void AEFPPlayer::UpdateSpeedShock(float Dt)
{
	// Speed you can see (the user 2026-11-25): how fast the body really moved this frame, in the glide and the attack.
	// Past SpeedShockSpeed the air breaks (the sonic-boom ring and haze), then a smaller ring every SpeedShockSpacing
	// metres while it stays that fast - square to the way it moves and a little ahead (SpeedShockLead), so the body and
	// then the camera burst through each one as it spreads.
	const FEFPTuning& T = FEFPTuning::Get();
	const bool bFlying = State == EEFPPlayerState::Gliding || State == EEFPPlayerState::Kicking || State == EEFPPlayerState::Charging;
	const FVector Center = GetBodyCenter();
	if (!bFlying)
	{
		bSpeedShockArmed = bOverShockSpeed = false;
		return;
	}
	const FVector Step = Center - SpeedShockLast;
	SpeedShockLast = Center;
	const bool bWasArmed = bSpeedShockArmed;
	bSpeedShockArmed = true;
	// (The first frame in the air has nothing to measure from; a frame that didn't move - the attack's first, the
	// world held - says nothing about the speed either.)
	if (!bWasArmed || Dt <= 0.f || Step.SizeSquared() < 1.0) return;
	const float Speed = (float)(Step.Size() / EFP::M) / Dt;
	if (Speed < T.SpeedShockSpeed * (bOverShockSpeed ? T.SpeedShockDropOut : 1.f))
	{
		bOverShockSpeed = false;
		return;
	}
	const FVector Dir = Step.GetSafeNormal();
	const float Size = GetAltitudeMultiplier();
	const FVector At = Center + Dir * ((Speed * T.SpeedShockLead + T.SpeedShockAhead) * EFP::M);
	if (!bOverShockSpeed)
	{
		bOverShockSpeed = true;
		SpeedShockTravel = 0.0;
		// The attack's own sonic boom (Perfect) may have just gone off right here: that one is the break then.
		if (GetWorld()->GetTimeSeconds() - LastRingTime > 0.2)
		{
			SpawnRing(At, Dir, T.SpeedShockBreakScale * Size, true);
			SpeedShockRings++;
		}
		// (no sound with the sonic boom's rings any more, the user 2026-12-03: the flight's wind carries the speed)
		return;
	}
	SpeedShockTravel += Step.Size();
	const double Spacing = FMath::Max(1.f, T.SpeedShockSpacing) * EFP::M;
	if (SpeedShockTravel >= Spacing)
	{
		SpeedShockTravel = FMath::Fmod(SpeedShockTravel, Spacing);
		SpawnRing(At, Dir, T.SpeedShockScale * Size, false);
		SpeedShockRings++;
	}
}

FLinearColor AEFPPlayer::AttackColourAt(const FLinearColor& Base, int32 Level, int32 Slot)
{
	const FEFPTuning& T = FEFPTuning::Get();
	if (!T.bAttackLevelColours || Level <= 0) return Base;
	FLinearColor A, B;
	UEFPWeaponAura::GlowColours(Level, A, B); // (odd levels: one colour; +10 yellow)
	const FLinearColor C = Slot == 0 ? A : Slot == 1 ? B
		: T.AttackColourSingle == 1 ? B : T.AttackColourSingle == 2 ? (A + B) * 0.5f : A;
	// at the effect's own brightness: its brightest channel kept
	const float Peak = FMath::Max3(Base.R, Base.G, Base.B);
	const float Own = FMath::Max(0.001f, FMath::Max3(C.R, C.G, C.B));
	FLinearColor Out = C * (Peak / Own);
	Out.A = Base.A;
	return Out;
}

float AEFPPlayer::KickFxScale() const
{
	return WeaponStats.KickFx;
}

float AEFPPlayer::KatanaFxScale() const
{
	return WeaponStats.KatanaFx;
}

FLinearColor AEFPPlayer::HudColour(EEFPWeapon W, const FLinearColor& Base, int32 Need) const
{
	if (FEFPTuning::Get().HudLevelColours < Need || !Aura) return Base;
	return AttackColourAt(Base, Aura->GetLevel(W), -1);
}

FLinearColor AEFPPlayer::AttackColour(const FLinearColor& Base, int32 Slot) const
{
	return AttackColourAt(Base, Aura ? Aura->GetLevel(Weapon) : 0, Slot);
}

bool AEFPPlayer::WantsFlightVapor(EEFPPlayerState InState, EGaugeGrade InGrade)
{
	// At speed: the burst, the glide, the attack (where the two wind lines used to run - the user 2026-11-27: the same
	// as in the glide there, the old effect gone)
	const bool bAtSpeed = InState == EEFPPlayerState::Burst || InState == EEFPPlayerState::Gliding || InState == EEFPPlayerState::Kicking
		|| InState == EEFPPlayerState::Charging || InState == EEFPPlayerState::Slashing;
	return bAtSpeed && InGrade != EGaugeGrade::Normal;
}

int32 AEFPPlayer::VaporLineCount(EGaugeGrade InGrade)
{
	// (the user 2026-11-27: "normal에선 제거, good에선 손, perfect에선 손,발" - the streaks are made hands first)
	return InGrade == EGaugeGrade::Perfect ? 4 : InGrade == EGaugeGrade::Good ? 2 : 0;
}

float AEFPPlayer::VaporLevelFor(float Speed)
{
	const FEFPTuning& T = FEFPTuning::Get();
	return FMath::SmoothStep(T.VaporSpeedMin, FMath::Max(T.VaporSpeedFull, T.VaporSpeedMin + 0.1f), Speed);
}

int32 AEFPPlayer::GetLiveMistPuffs() const
{
	int32 N = 0;
	for (const FMistPuff& P : MistState) N += P.Age >= 0.f ? 1 : 0;
	return N;
}

void AEFPPlayer::UpdateFlightVapor(float Dt)
{
	// The user 2026-11-27, after a UE5 flight clip: the air off the hands and feet, and what shows when it flies fast -
	// then "normal에선 제거, good에선 손, perfect에선 손,발". At speed (the burst, the glide, the attack - "활공 중과
	// 똑같이", in place of the two wind lines, which are gone): a thin white streak off each hand at Good, off
	// each hand and foot at Perfect (vapour wisps - the old ribbon read as the old VFX, 11-27 later), none at Normal; and at Perfect
	// only ("perfect일 때만"), the faster the body really moves, a white mist streaming back from behind the legs - soft
	// camera-facing puffs that hang on the body's wake, growing and thinning - and more motion blur (the camera
	// manager reads GetVaporLevel).
	const FEFPTuning& T = FEFPTuning::Get();
	const bool bWant = WantsFlightVapor(State, Grade) && Model;
	const bool bMist = bWant && Grade == EGaugeGrade::Perfect;
	const FVector Center = GetBodyCenter();
	float Speed = 0.f;
	if (bWant && bVaporArmed && Dt > 0.f)
	{
		const FVector Step = Center - VaporLast;
		Speed = (float)(Step.Size() / EFP::M) / Dt;
		if (Step.SizeSquared() > 1.0) VaporDirection = Step.GetSafeNormal();
	}
	else if (bWant) VaporDirection = Heading;
	VaporLast = Center;
	bVaporArmed = bWant;
	VaporLevel = FMath::FInterpTo(VaporLevel, bMist ? VaporLevelFor(Speed) : 0.f, Dt, 6.f);

	// The wisps off the hands and feet (11-27 later, the user: air friction, not the old ribbon): puffs left in the air
	// every VaporWispSpacing m along each limb's path (sub-frame, so a fast frame leaves no gaps), each growing from
	// VaporLineWidth to VaporWispGrow cm and thinning out over its life - shorter in the attack, where the camera rides
	// closer (3 m; 6 m in the glide) - and fading out before it reaches the camera.
	static const FName Ends[4] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") };
	const bool bAttack = State == EEFPPlayerState::Kicking || State == EEFPPlayerState::Charging || State == EEFPPlayerState::Slashing;
	const float WispLife = FMath::Max(0.02f, bAttack ? T.VaporLineAttackLifetime : T.VaporLineLifetime);
	const int32 Running = bWant ? VaporLineCount(Grade) : 0; // (hands, then feet)
	VaporLinesRunning = Running;
	bVaporLinesOn = Running > 0;
	const int32 WispPool = 96;
	for (int32 l = 0; l < 4; l++)
	{
		const FVector Now = Model ? Model->GetSocketLocation(Ends[l]) : Center;
		const FVector From = bWispArmed ? WispFrom[l] : Now;
		WispFrom[l] = Now;
		if (l >= Running) { WispCarry[l] = 0.f; continue; }
		const double Gap = FMath::Max(0.05, (double)T.VaporWispSpacing) * EFP::M;
		const double Len = FVector::Dist(From, Now);
		double d = Gap - WispCarry[l];
		for (; d <= Len; d += Gap)
		{
			int32 Slot = WispState.IndexOfByPredicate([](const FWisp& W) { return W.Age < 0.f; });
			if (Slot == INDEX_NONE && WispState.Num() < WispPool)
			{
				UStaticMeshComponent* C = nullptr;
				UMaterialInstanceDynamic* M = nullptr;
				if (!MakeVaporPuff(C, M)) break;
				WispPuffs.Add(C);
				WispMats.Add(M);
				Slot = WispState.AddDefaulted();
			}
			if (Slot == INDEX_NONE) break;
			FWisp& W = WispState[Slot];
			// (one laid nearer the start of the step is that much older)
			W.At = Len > 0.0 ? FMath::Lerp(From, Now, d / Len) : Now;
			W.Age = Len > 0.0 ? (float)((1.0 - d / Len) * Dt) : 0.f;
			W.Life = WispLife;
			W.Turn = FMath::FRandRange(0.f, 2.f * PI);
		}
		WispCarry[l] = (float)FMath::Max(0.0, Len - (d - Gap));
	}
	bWispArmed = bWant;
	if (WispState.Num() > 0)
	{
		const APlayerCameraManager* WCam = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const FVector WEye = WCam ? WCam->GetCameraLocation() : Center - Heading * (6.0 * EFP::M);
		for (int32 i = 0; i < WispState.Num(); i++)
		{
			FWisp& W = WispState[i];
			if (W.Age < 0.f) continue;
			W.Age += Dt;
			const float U = W.Age / W.Life;
			if (U >= 1.f)
			{
				W.Age = -1.f;
				WispPuffs[i]->SetVisibility(false);
				continue;
			}
			const float Size = FMath::Lerp(T.VaporLineWidth, T.VaporWispGrow, FMath::Sqrt(U)) / 100.f; // (the plane is 1 m)
			const FQuat Face = FRotationMatrix::MakeFromZ(WEye - W.At).ToQuat() * FQuat(FVector::UpVector, W.Turn);
			WispPuffs[i]->SetWorldTransform(FTransform(Face, W.At, FVector(Size)));
			WispPuffs[i]->SetVisibility(true);
			const float Near = FMath::SmoothStep(T.VaporWispNear, FMath::Max(T.VaporWispFar, T.VaporWispNear + 0.1f), (float)(FVector::Dist(WEye, W.At) / EFP::M));
			const float Fade = FMath::SmoothStep(0.f, 0.1f, U) * FMath::Pow(1.f - U, 1.3f) * Near;
			WispMats[i]->SetScalarParameterValue(TEXT("Opacity"), T.VaporWispOpacity * Fade);
			WispMats[i]->SetScalarParameterValue(TEXT("Brightness"), T.VaporMistBrightness);
			WispMats[i]->SetScalarParameterValue(TEXT("Shade"), T.VaporShade);
		}
	}

	// The mist behind the legs
	const int32 Pool = 24;
	if (bMist && VaporLevel > 0.02f)
	{
		MistDebt += T.VaporMistRate * VaporLevel * Dt;
		for (; MistDebt >= 1.f; MistDebt -= 1.f)
		{
			int32 Slot = MistState.IndexOfByPredicate([](const FMistPuff& P) { return P.Age < 0.f; });
			if (Slot == INDEX_NONE && MistState.Num() < Pool)
			{
				UStaticMeshComponent* C = nullptr;
				UMaterialInstanceDynamic* M = nullptr;
				if (!MakeVaporPuff(C, M)) { MistDebt = 0.f; break; }
				MistPuffs.Add(C);
				MistMats.Add(M);
				Slot = MistState.AddDefaulted();
			}
			if (Slot == INDEX_NONE) { MistDebt = 0.f; break; }
			FMistPuff& P = MistState[Slot];
			P.Age = 0.f;
			const float A = FMath::FRandRange(0.f, 2.f * PI);
			P.Off = FVector2D(FMath::Cos(A), FMath::Sin(A)) * FMath::Sqrt(FMath::FRand());
			P.Turn = FMath::FRandRange(0.f, 2.f * PI);
		}
	}
	else MistDebt = 0.f;
	if (MistState.Num() == 0) return;
	const FVector Dir = VaporDirection;
	FVector Side = FVector::CrossProduct(Dir, Up);
	if (Side.SizeSquared() < 1e-4) Side = FVector::CrossProduct(Heading, Up);
	Side.Normalize();
	const FVector Over = FVector::CrossProduct(Side, Dir).GetSafeNormal();
	// From behind the legs in the glide (they trail there); elsewhere from just behind the body - in the kick the foot
	// leads it
	const FVector FeetMid = Model && State == EEFPPlayerState::Gliding
		? (Model->GetSocketLocation(Ends[2]) + Model->GetSocketLocation(Ends[3])) * 0.5 : Center - Dir * (T.WakeBehind * EFP::M);
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Eye = Cam ? Cam->GetCameraLocation() : Center - Dir * (6.0 * EFP::M);
	const float Life = FMath::Max(0.05f, T.VaporMistLife);
	for (int32 i = 0; i < MistState.Num(); i++)
	{
		FMistPuff& P = MistState[i];
		if (P.Age < 0.f) continue;
		P.Age += Dt;
		const float U = P.Age / Life;
		if (U >= 1.f || !bMist)
		{
			P.Age = -1.f;
			MistPuffs[i]->SetVisibility(false);
			continue;
		}
		const double Out = FMath::Lerp(0.15, 1.0, (double)U) * T.VaporMistSpread * EFP::M;
		const FVector At = FeetMid - Dir * (T.VaporMistDrift * P.Age * EFP::M) + (Side * P.Off.X + Over * P.Off.Y) * Out;
		const float Size = FMath::Lerp(T.VaporMistSize, T.VaporMistGrow, FMath::Sqrt(U)); // m (the plane is 1 m)
		const FQuat Face = FRotationMatrix::MakeFromZ(Eye - At).ToQuat() * FQuat(FVector::UpVector, P.Turn);
		MistPuffs[i]->SetWorldTransform(FTransform(Face, At, FVector(Size)));
		MistPuffs[i]->SetVisibility(true);
		// In quickly, thinning out the rest of its life; fainter while the body is only just fast enough
		const float Fade = FMath::SmoothStep(0.f, 0.15f, U) * FMath::Pow(1.f - U, 1.5f);
		MistMats[i]->SetScalarParameterValue(TEXT("Opacity"), T.VaporMistOpacity * Fade * FMath::Clamp(VaporLevel * 1.5f, 0.f, 1.f));
		MistMats[i]->SetScalarParameterValue(TEXT("Brightness"), T.VaporMistBrightness);
		MistMats[i]->SetScalarParameterValue(TEXT("Shade"), T.VaporShade);
	}
}

bool AEFPPlayer::MakeVaporPuff(UStaticMeshComponent*& OutC, UMaterialInstanceDynamic*& OutM)
{
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_Vapor.M_EFP_Vapor"));
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!Mat || !Plane) return false;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Plane);
	C->SetupAttachment(Root);
	C->SetAbsolute(true, true, true);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetAffectDynamicIndirectLighting(false);
	C->SetAffectDistanceFieldLighting(false);
	C->SetVisibility(false);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Mat, this);
	M->SetScalarParameterValue(TEXT("Seed"), FMath::FRand());
	C->SetMaterial(0, M);
	C->RegisterComponent();
	OutC = C;
	OutM = M;
	return true;
}

int32 AEFPPlayer::GetLiveWisps() const
{
	int32 N = 0;
	for (const FWisp& W : WispState) N += W.Age >= 0.f ? 1 : 0;
	return N;
}

void AEFPPlayer::UpdateFlightWind(float Dt)
{
	// In the air (gliding, diving, attacking): a wind loop, louder and higher the faster the trooper goes - dropping
	// from that height it roars. Off the rest of the time.
	// (2026-12-03, the user: a skydiving roar like a battle-royale drop, from the burst off the rail on - SW_FlightWind)
	const FEFPTuning& T = FEFPTuning::Get();
	const bool bAir = State == EEFPPlayerState::Burst || State == EEFPPlayerState::Gliding || State == EEFPPlayerState::Kicking
		|| State == EEFPPlayerState::Charging || State == EEFPPlayerState::Slashing
		|| (State == EEFPPlayerState::Done && !bLanded);
	float Speed = FMath::Sqrt(ForwardSpeed * ForwardSpeed + VerticalSpeed * VerticalSpeed);
	if (State == EEFPPlayerState::Burst) Speed = FMath::Max(Speed, 30.f);
	if (State == EEFPPlayerState::Kicking || State == EEFPPlayerState::Charging) Speed = FMath::Max(Speed, 50.f);
	if (State == EEFPPlayerState::Done) Speed = AfterFallSpeed;
	WindLevel = FMath::FInterpTo(WindLevel, bAir ? FMath::Clamp((Speed - 10.f) / 40.f, 0.2f, 1.f) : 0.f, Dt, 4.f);
	if (!FlightWind->Sound) FlightWind->SetSound(EFPSound::FlightWind());
	if (WindLevel > 0.02f)
	{
		if (!FlightWind->IsPlaying()) FlightWind->Play();
		FlightWind->SetVolumeMultiplier(WindLevel * T.FlightWindVolume);
		FlightWind->SetPitchMultiplier(FMath::Lerp(T.FlightWindPitch[0], T.FlightWindPitch[1], WindLevel));
	}
	else if (FlightWind->IsPlaying()) FlightWind->Stop();
	// Tipping into a dive (W): a whoosh as the air tears
	const bool bDiving = State == EEFPPlayerState::Gliding && SteerInput.Y > 0.5f;
	// (no whoosh on tipping into the dive any more: the user, 2026-11-28)
	bWasDiving = bDiving;
}

void AEFPPlayer::UpdateGaugeHum(float Dt)
{
	// The gauge swinging between the first and second Space (2026-12-03, the user: a sound that goes with it rising and
	// falling): a charged tone, its pitch riding the gauge, faded in quickly and cut short at the judgement.
	const FEFPTuning& T = FEFPTuning::Get();
	// 2026-12-03 the user: that tone removed, a weloveindies.com sound in its place (FEFPTuning::GaugeChargeSound;
	// none: silent), looped with the pitch riding the gauge or played once as the swing starts (bGaugeChargeLoops).
	const bool bOn = State == EEFPPlayerState::Ready && bGaugeActive && !bGaugeJudged;
	const bool bStarted = bOn && GaugeHumLevel <= 0.f;
	GaugeHumLevel = bOn ? FMath::FInterpTo(GaugeHumLevel, 1.f, Dt, 12.f) : FMath::FInterpTo(GaugeHumLevel, 0.f, Dt, 25.f);
	if (!bOn && GaugeHumLevel <= 0.01f) GaugeHumLevel = 0.f;
	if (!GaugeHum->Sound) GaugeHum->SetSound(EFPSound::GaugeCharge());
	if (!GaugeHum->Sound) return;
	if (!T.bGaugeChargeLoops)
	{
		// once, from the start of the swing; cut at the judgement like the loop
		if (bStarted)
		{
			GaugeHum->SetVolumeMultiplier(T.GaugeHumVolume);
			GaugeHum->SetPitchMultiplier(1.f);
			GaugeHum->Play();
		}
		if (GaugeHumLevel <= 0.f && GaugeHum->IsPlaying()) GaugeHum->Stop();
		return;
	}
	if (GaugeHumLevel > 0.01f)
	{
		if (!GaugeHum->IsPlaying()) GaugeHum->Play();
		GaugeHum->SetVolumeMultiplier(GaugeHumLevel * T.GaugeHumVolume);
		GaugeHum->SetPitchMultiplier(FMath::Lerp(T.GaugeHumPitch[0], T.GaugeHumPitch[1], FMath::Clamp(GaugeValue, 0.f, 1.f)));
	}
	else
	{
		GaugeHumLevel = 0.f;
		if (GaugeHum->IsPlaying()) GaugeHum->Stop();
	}
}

void AEFPPlayer::EndPlay(const EEndPlayReason::Type Reason)
{
	for (UStaticMeshComponent* C : WispPuffs)
		if (IsValid(C)) C->DestroyComponent();
	WispPuffs.Reset();
	WispMats.Reset();
	WispState.Reset();
	for (UStaticMeshComponent* C : MistPuffs)
		if (IsValid(C)) C->DestroyComponent();
	MistPuffs.Reset();
	MistMats.Reset();
	MistState.Reset();
	Super::EndPlay(Reason);
}

void AEFPPlayer::UpdateModel(float Dt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	LoadClips();
	UEFPTrooperAnimInstance* Anim = GetTrooperAnim();
	const bool bEntered = !bShownOnce || State != ShownState;
	// The upgrade scene holds the body in a pose where AEFPForge wants it (the foot on the anvil).
	if (StagedClip)
	{
		if (Anim)
		{
			if (!Anim->IsPlaying(StagedClip)) Anim->Play(StagedClip, true, 0.25f, 0.f);
			Anim->SetTime(StagedClip, StagedTime);
			Anim->SetGrip(nullptr);
		}
		FVector Loc = StagedWhere.GetLocation();
		const FQuat Rot = bStagedBody ? StagedWhere.GetRotation() : StagedWhere.GetRotation() * MeshFix;
		if (bStagedFoot && Model->DoesSocketExist(TEXT("foot_r")))
		{
			// (the pose as drawn last frame, at this frame's place: the foot's offset from the feet holds still)
			const FVector Off = Model->GetSocketLocation(TEXT("foot_r")) - Model->GetComponentLocation();
			Loc = StagedFoot - Off;
		}
		Model->SetWorldLocationAndRotation(Loc, Rot);
		ShownState = State;
		return;
	}
	bShownOnce = true;
	ShownState = State;
	if (State != EEFPPlayerState::Slashing && State != EEFPPlayerState::Done) Finisher = nullptr;
	// With the sword, the right hand stays closed round its grip whatever the body does (the glide's clip flies with
	// the hands flat: the sword sat on an open palm) - the fist from the katana stance, made round this very grip.
	if (Anim) Anim->SetGrip(Weapon == EEFPWeapon::Katana ? Clips.IdleKatana : nullptr);
	const float Now = GetWorld()->GetTimeSeconds();
	// The aura while gathering power on the rail
	const bool bAura = State == EEFPPlayerState::Ready && bGaugeActive;
	if (ChargeAura->GetAsset() && bAura != bAuraOn)
	{
		bAuraOn = bAura;
		if (bAura) ChargeAura->Activate(true);
		else ChargeAura->Deactivate();
	}

	// Where the mesh goes: its origin (the feet) on Pivot, or turned about a point PivotUp above it
	FQuat Facing = Heading.Rotation().Quaternion();
	FVector Pivot = Feet;
	double PivotUp = 0.0;

	switch (State)
	{
	case EEFPPlayerState::Idle:
		// Waiting on the train: the weapon's stance (loosening the legs with the kick, the sword on the shoulder),
		// changing over as the weapon is toggled.
		// (The swordsman's: Sword_Animations' combat idle, 2026-11-24.)
		if (Anim)
		{
			UAnimSequence* Stance = Weapon == EEFPWeapon::Katana ? (Clips.SwordIdle ? Clips.SwordIdle : Clips.IdleKatana) : Clips.IdleKick;
			UAnimSequence* Want = Stance ? Stance : Clips.Idle;
			if (!Anim->IsPlaying(Want)) Anim->Play(Want, true, bEntered ? 0.3f : 0.22f);
		}
		break;
	case EEFPPlayerState::Ready:
		// Standing until the first Space; then down into the deep crouch, gathering power, until the second. The
		// swordsman stands in his combat idle and gathers it in the power attack's charge: into the stance, then held.
		if (Anim && bGaugeActive && Weapon == EEFPWeapon::Katana && Clips.SwordChargeStart && Clips.SwordChargeLoop)
		{
			if (!Anim->IsPlaying(Clips.SwordChargeStart) && !Anim->IsPlaying(Clips.SwordChargeLoop))
				Anim->Play(Clips.SwordChargeStart, false, 0.12f, 1.f, false, true);
			else if (Anim->IsPlaying(Clips.SwordChargeStart) && Anim->HasFinished(Clips.SwordChargeStart))
				Anim->Play(Clips.SwordChargeLoop, true, 0.08f);
		}
		else if (Anim)
		{
			UAnimSequence* Standing = Weapon == EEFPWeapon::Katana && Clips.SwordIdle ? Clips.SwordIdle : Clips.Idle;
			UAnimSequence* Want = bGaugeActive && Clips.Charge ? Clips.Charge : Standing;
			if (!Anim->IsPlaying(Want)) Anim->Play(Want, true, bGaugeActive ? 0.12f : 0.3f);
		}
		break;
	case EEFPPlayerState::Burst:
	{
		Facing = FRotationMatrix::MakeFromXZ(RideDirection, Up).ToQuat();
		// (The swordsman runs Sword_Animations' fast run with the sword, 2026-11-24.)
		UAnimSequence* RunClip = Weapon == EEFPWeapon::Katana && Clips.SwordRun ? Clips.SwordRun : Clips.Run ? Clips.Run : Clips.Sprint;
		if (Anim)
		{
			if (bEntered) Anim->Play(RunClip, true, 0.05f);
			// The legs turn over faster with the speed, within what still reads as running
			Anim->SetRate(RunClip, FMath::Clamp(RideSpeed / 14.f, 1.f, 2.2f));
		}
		// A footstep each time a foot comes down onto the deck: quicker, brighter and louder as the run builds
		for (int32 i = 0; i < 2; i++)
		{
			const double H = (Model->GetSocketLocation(i == 0 ? TEXT("foot_l") : TEXT("foot_r")) - Feet) | Up;
			const bool bDown = H < T.FootStepHeight * EFP::M;
			if (bDown && !bFootDown[i])
			{
				const float Pace = FMath::Clamp((RideSpeed / T.LaunchSpeed(Grade) - T.BurstStartSpeedRatio) / (1.f - T.BurstStartSpeedRatio), 0.f, 1.f);
				EFPSound::Play(this, EEFPSfx::Step, FMath::Lerp(0.75f, 1.f, Pace), FMath::Lerp(0.95f, 1.15f, Pace));
				StepsTaken++;
			}
			bFootDown[i] = bDown;
		}
		// "팡!": a blast of wind off the rail at the start, then dust kicked up behind the first second of strides.
		const double Since = Now - BurstStartTime;
		if (bEntered)
		{
			Puff(GetWorld(), Feet, Facing.Rotator(), 1.6f);
			LastDustPuff = Now;
		}
		else if (Since < 1.0 && Now - LastDustPuff >= 0.07)
		{
			Puff(GetWorld(), Feet - RideDirection * 40.0, Facing.Rotator(), FMath::Lerp(1.2f, 0.5f, (float)Since));
			LastDustPuff = Now;
		}
		break;
	}
	case EEFPPlayerState::Gliding:
	{
		// Lean into W/S: nose down for a dive, up for a flare.
		Tilt = FMath::Lerp(Tilt, SteerInput.Y * (SteerInput.Y > 0.f ? T.DiveModelTilt : T.MaxModelTilt), 1.f - FMath::Exp(-8.f * Dt));
		Facing = (Heading.Rotation() + FRotator(-Tilt, 0, 0)).Quaternion();
		Pivot = GetBodyCenter();
		PivotUp = T.BodyCenterHeight * EFP::M;
		const float Since = Now - LaunchTime;
		if (Weapon == EEFPWeapon::Katana && Clips.Dash)
		{
			// The swordsman flies in the katana's old charge pose - flat out down the line, the sword back - the whole
			// way; the dash's start (a fresh kick forward) instead of the somersault off the lip, and again every
			// KatanaFlightDashEvery s (the user, 2026-11-24).
			if (bEntered) FlightDashBeat = -1;
			const int32 Beat = FMath::FloorToInt(Since / FMath::Max(0.1f, T.KatanaFlightDashEvery));
			if (Anim && Clips.DashStart && Beat != FlightDashBeat)
			{
				FlightDashBeat = Beat;
				Anim->Play(Clips.DashStart, false, 0.1f, 1.f, false, true);
			}
			else if (Anim && !Anim->IsPlaying(Clips.Dash) && (!Anim->IsPlaying(Clips.DashStart) || Anim->HasFinished(Clips.DashStart)))
				Anim->Play(Clips.Dash, true, 0.15f);
		}
		else if (Since < T.TakeoffFlipTime)
		{
			// Off the lip: tucked, one forward somersault about the body centre, then flat out.
			if (Anim && !Anim->IsPlaying(Clips.Flip)) Anim->Play(Clips.Flip, true, 0.08f);
			const float A = FMath::Clamp(Since / T.TakeoffFlipTime, 0.f, 1.f);
			const float Turn = 2.f * PI * (A * A * (3.f - 2.f * A));
			Facing = Facing * FQuat(FVector::YAxisVector, -Turn); // (+ about Y is nose up in Unreal)
		}
		else if (Anim)
			// (The kicker's glide. The swordsman tried Sword_Animations' air dodge and this glide on 2026-11-24 before
			// the dash pose above; Clips.AirDodge is left loaded.)
		{
			if (!Anim->IsPlaying(Clips.Glide))
			{
				Anim->Play(Clips.Glide, true, 0.2f);
				Anim->Play(Clips.Dive, true, 0.2f, 1.f, true);
				Anim->Play(Clips.Flare, true, 0.2f, 1.f, true);
			}
			Anim->SetShare(Clips.Dive, FMath::Clamp(Tilt / T.DiveModelTilt, 0.f, 1.f) * T.GlidePoseDiveShare);
			Anim->SetShare(Clips.Flare, FMath::Max(0.f, -Tilt / T.MaxModelTilt) * T.GlidePoseFlareShare);
		}
		break;
	}
	case EEFPPlayerState::Kicking:
	{
		// The rider kick: snapped into a tuck, the leg shot out down the kick line, held while it travels. The body
		// is turned so the straight leg lies along the kick and placed so the sole leads the kick sphere.
		if (Anim)
		{
			if (bEntered) Anim->Play(Clips.KickStart, false, 0.05f, 1.f, false, true);
			else if (Anim->HasFinished(Clips.KickStart)) Anim->Play(Clips.KickHold, true, 0.06f);
		}
		const FVector D = Kick->GetDirection();
		// One turn about the kick line on the way in: the sole stays on the line, so it spins like a drill
		const FQuat MeshRot = FQuat(D, GetAttackSpin()) * KickFacing(D, Heading) * MeshFix;
		const FVector Sole = Kick->GetCenter() + D * (WeaponStats.KickRadius * EFP::M);
		// (the kicking foot in this character's kick pose: the tuned trooper's, or measured on its own clip)
		const FVector KickFoot = CharacterIndex == 0 || EFPAssets::Character(CharacterIndex).KickPoseFoot.IsZero()
			? T.KickPoseFoot : EFPAssets::Character(CharacterIndex).KickPoseFoot;
		Model->SetWorldLocationAndRotation(Sole - MeshRot.RotateVector(KickFoot), MeshRot);
		return;
	}
	case EEFPPlayerState::Charging:
	case EEFPPlayerState::Slashing:
	{
		// The charge: the air strike's start, then its loop, down the aim. The cut: run into something, the strike's end;
		// made in the air (the second click), the air combo's last swing - either played out into the fall (Done). The
		// body pitched half as far for the cut. (Without the Sword_Animations clips: the old dash and diagonal swing.)
		const bool bCharge = State == EEFPPlayerState::Charging;
		if (Anim && bCharge && Clips.AirStrikeStart && Clips.AirStrikeLoop)
		{
			if (bEntered) Anim->Play(Clips.AirStrikeStart, false, 0.08f, 1.f, false, true);
			else if (Anim->IsPlaying(Clips.AirStrikeStart) && Anim->HasFinished(Clips.AirStrikeStart)) Anim->Play(Clips.AirStrikeLoop, true, 0.06f);
		}
		else if (Anim && bEntered)
		{
			UAnimSequence* Swing = bChargeContact ? Clips.AirStrikeEnd : Clips.AirCombo;
			if (bCharge) Anim->Play(Clips.Dash, true, 0.08f);
			else if (Swing)
			{
				// Started at its strike, so the blade comes through with the cut and its trail (the user: from the top
				// it cut first and swung after - End's blade comes down 0.05-0.2 s in, the combo's 0.18-0.33 s).
				Anim->Play(Swing, false, 0.04f, 1.f, false, true);
				Anim->SetTime(Swing, Swing == Clips.AirStrikeEnd ? T.KatanaEndStrikeAt : T.KatanaComboStrikeAt);
				Finisher = Swing;
			}
			else Anim->Play(Clips.Slash ? Clips.Slash : Clips.Dash, false, 0.04f, 1.f, false, true);
		}
		FRotator R = Katana->GetDirection().Rotation();
		if (!bCharge) R.Pitch *= 0.5f;
		Facing = R.Quaternion();
		if (bCharge) Facing = FQuat(Katana->GetDirection(), GetAttackSpin()) * Facing; // the turn into the charge
		Pivot = GetBodyCenter();
		PivotUp = T.BodyCenterHeight * EFP::M;
		break;
	}
	case EEFPPlayerState::Done:
	{
		// Limp after flying into something (StartRagdoll): physics has the body, nothing here moves it.
		if (bRagdoll) return;
		// Where it ended: knocked back by a wall or the kick spent, it drops (falling), lands (the landing recovery)
		// and stands. The body turns upright out of the attack pose on the way down.
		// The katana's last swing plays out first: a charge that ran into what it can't cut (the ground, the sea) lands in
		// the air strike's end too; the cut's swing (AirStrikeEnd / AirCombo, from Slashing) carries on into here.
		if (Anim && bEntered && Weapon == EEFPWeapon::Katana && bChargeContact && LastEnd == EEFPAttemptEnd::Collided && Clips.AirStrikeEnd)
		{
			Anim->Play(Clips.AirStrikeEnd, false, 0.05f, 1.f, false, true);
			Finisher = Clips.AirStrikeEnd;
		}
		else if (Anim && bEntered && Finisher && !Anim->IsPlaying(Finisher))
			Finisher = nullptr;
		if (Anim && Finisher)
		{
			if (Anim->HasFinished(Finisher))
			{
				// Still in the air: the fall; down already: the strike's end has landed on its own (stand), the air
				// combo hasn't (the landing recovery, then stand).
				if (!bLanded) Anim->Play(Clips.Fall, true, 0.25f);
				else if (Finisher == Clips.AirStrikeEnd) Anim->Play(Clips.Idle, true, 0.3f);
				else Anim->Play(Clips.Land, false, 0.06f, 1.f, false, true);
				Finisher = nullptr;
			}
		}
		else if (Anim)
		{
			if (bEntered) Anim->Play(LastEnd == EEFPAttemptEnd::Collided ? Clips.Hit : Clips.Fall, LastEnd != EEFPAttemptEnd::Collided, 0.15f);
			else if (!bLanded && LastEnd == EEFPAttemptEnd::Collided && Anim->HasFinished(Clips.Hit)) Anim->Play(Clips.Fall, true, 0.3f);
			else if (bLanded && Clips.Land && !Anim->IsPlaying(Clips.Land) && !Anim->IsPlaying(Clips.Idle))
				Anim->Play(Clips.Land, false, 0.06f, 1.f, false, true);
			else if (bLanded && Anim->IsPlaying(Clips.Land) && Anim->HasFinished(Clips.Land)) Anim->Play(Clips.Idle, true, 0.3f);
		}
		const FQuat Want = Heading.Rotation().Quaternion() * MeshFix;
		const FQuat Rot = FQuat::Slerp(Model->GetComponentQuat(), Want, 1.f - FMath::Exp(-10.f * Dt));
		Model->SetWorldLocationAndRotation(Feet, Rot);
		return;
	}
	}

	const FQuat MeshRot = Facing * MeshFix;
	Model->SetWorldLocationAndRotation(Pivot - MeshRot.RotateVector(FVector(0.0, 0.0, PivotUp)), MeshRot);
}

void AEFPPlayer::UpdateCamera(float Dt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FVector Pos, LookAt;
	float Fov = 70.f;
	const FVector Body = GetBodyCenter();
	switch (State)
	{
	case EEFPPlayerState::Gliding:
	{
		const FVector Aim = GetAimDirection();
		// In a dive (W) the view widens and rises over the body: the trooper drops away under the reticle.
		DiveCam = FMath::Lerp(DiveCam, SteerInput.Y > 0.5f ? 1.f : 0.f, 1.f - FMath::Exp(-T.DiveCamEase * Dt));
		Pos = Body - Aim * (6.0 * EFP::M) + Up * ((2.0 + T.DiveCamRise * DiveCam) * EFP::M);
		LookAt = Pos + Aim * EFP::M;
		Fov = 75.f + T.DiveCamFov * DiveCam;
		break;
	}
	case EEFPPlayerState::Kicking:
	case EEFPPlayerState::Charging:
	case EEFPPlayerState::Slashing:
	{
		// Riding the attack line 3 m back, looking down it - the aim (the reticle, mid-screen) dead ahead. Raised
		// AttackCamUp along the view's own up (not the world's: in a steep dive that would slide it along the line), so
		// the trooper sits low on the screen under the reticle instead of on it (the user, 2026-11-25).
		const FVector D = GetAttackDirection();
		FVector ViewUp = Up - D * FVector::DotProduct(Up, D);
		ViewUp = ViewUp.SizeSquared() > 1e-4 ? ViewUp.GetSafeNormal() : FVector::CrossProduct(D, FVector::RightVector).GetSafeNormal();
		Pos = Body - D * (3.0 * EFP::M) + ViewUp * (T.AttackCamUp * EFP::M);
		LookAt = Pos + D * EFP::M;
		Fov = 95.f;
		break;
	}
	case EEFPPlayerState::Done:
		return; // hold the last shot
	default:
	{
		// Run shot, after the user's reference clip: standing, it sits behind; gathering power, it closes in over the
		// crouched back and looks down at it; at the burst it stays where it was (lagging 0.35 s, catching up over
		// 1.3 s) so the rider shoots away from it, then follows farther back and lower.
		auto Smooth = [](float A) { A = FMath::Clamp(A, 0.f, 1.f); return A * A * (3.f - 2.f * A); };
		const float Now = GetWorld()->GetTimeSeconds();
		float Back = 4.f, Height = 1.6f, LookUp = 1.f, LookAhead = 3.f;
		float Lag = 0.f;
		if (State == EEFPPlayerState::Ready && bGaugeActive)
		{
			const float C = Smooth((float)(Now - GaugeStart) / 0.5f);
			Back = FMath::Lerp(4.f, 2.6f, C);
			Height = FMath::Lerp(1.6f, 2.0f, C);
			LookUp = FMath::Lerp(1.f, 0.45f, C);
			LookAhead = FMath::Lerp(3.f, 1.8f, C);
			Fov = FMath::Lerp(70.f, 60.f, C);
		}
		else if (State == EEFPPlayerState::Burst)
		{
			const float Since = Now - BurstStartTime;
			Lag = T.BurstCameraLag * FMath::Clamp(1.f - Since / T.BurstCatchupTime, 0.f, 1.f);
			const float Speed01 = Ramp.Length > 0.0 ? FMath::Clamp((float)(RideDistance / Ramp.Length), 0.f, 1.f) : 1.f; // widens as it builds
			Fov = FMath::Lerp(82.f, 95.f, Speed01) + T.BurstFovPunch * FMath::Clamp(1.f - Since / T.BurstCatchupTime, 0.f, 1.f);
			const float F = Smooth(Since / 0.6f);
			Back = FMath::Lerp(2.6f, 6.5f, F);
			Height = FMath::Lerp(2.0f, 1.3f, F);
			LookUp = FMath::Lerp(0.45f, 0.8f, F);
		}
		CameraFollow = Lag > 0.f ? FMath::Lerp(CameraFollow, Feet, 1.f - FMath::Exp(-Dt / Lag)) : Feet;
		const FVector Dir = RideDirection.IsNearlyZero() ? Heading : RideDirection;
		Pos = CameraFollow - Dir * (Back * EFP::M) + Up * (Height * EFP::M);
		LookAt = Feet + Up * (LookUp * EFP::M) + Dir * (LookAhead * EFP::M);
		break;
	}
	}
	Camera->SetWorldLocationAndRotation(Pos, (LookAt - Pos).Rotation());
	Camera->SetFieldOfView(Fov);
}

// ----- Test hooks -----

void AEFPPlayer::DebugKickFrom(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade, float AltitudeMultiplier)
{
	Kick->Cancel();
	Katana->Cancel();
	SetWeapon(EEFPWeapon::Kick);
	DebugAltitudeMultiplier = AltitudeMultiplier;
	Grade = InGrade;
	bGaugeJudged = true;
	const FVector Flat(Direction.X, Direction.Y, 0.0);
	Heading = Flat.SizeSquared() > 0.001 ? Flat.GetSafeNormal() : RampForward;
	Teleport(CenterUE - Up * (FEFPTuning::Get().BodyCenterHeight * EFP::M));
	State = EEFPPlayerState::Gliding;
	OnLaunched.Broadcast();
	bDebugDirection = true;
	DebugDirection = Direction.GetSafeNormal();
	StartKick();
	bDebugDirection = false;
}

void AEFPPlayer::DebugPressGauge(float Value)
{
	if (State == EEFPPlayerState::Ready && !bGaugeJudged)
	{
		GaugeValue = Value;
		Judge(Value);
	}
}
