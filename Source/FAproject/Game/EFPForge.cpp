#include "Game/EFPForge.h"
#include "Game/EFPForgeNpcAnimInstance.h"
#include "Game/EFPCharacterLights.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Player/EFPLaunchRail.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

AEFPForge::AEFPForge()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Anvil = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Anvil"));
	Anvil->SetupAttachment(Root);
	Anvil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stand"));
	Stand->SetupAttachment(Root);
	Stand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NpcSpot = CreateDefaultSubobject<USceneComponent>(TEXT("NpcSpot"));
	NpcSpot->SetupAttachment(Root);
	Npc = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Npc"));
	Npc->SetupAttachment(NpcSpot);
	Npc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Npc->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Hammer = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hammer"));
	Hammer->SetupAttachment(Npc);
	Hammer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

FVector AEFPForge::AnvilTop() const
{
	return AnvilSpot + FVector(0.0, 0.0, AnvilHeight * FEFPTuning::Get().ForgeAnvilScale);
}

void AEFPForge::Build()
{
	if (bBuilt) return;
	bBuilt = true;
	const FEFPTuning& T = FEFPTuning::Get();
	// (the sparks' system loaded now, not at the first clank: a hitch there)
	if (!T.ForgeSparksSystem.IsEmpty()) SparksSystem = LoadObject<UNiagaraSystem>(nullptr, *T.ForgeSparksSystem);
	// On the deck top (it rises from 10 m on)
	auto OnDeck = [](float X, float Y) { return FVector(X * EFP::M, Y * EFP::M, AEFPLaunchRail::ProfileM(X) * EFP::M); };
	FVector Foot = FVector::ZeroVector; // (the mesh's own pivot to the middle of its foot)
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *T.ForgeAnvilMesh))
	{
		Anvil->SetStaticMesh(M);
		const FBox B = M->GetBoundingBox();
		Foot = FVector(B.GetCenter().X, B.GetCenter().Y, B.Min.Z) * T.ForgeAnvilScale;
		AnvilHeight = (float)(B.Max.Z - B.Min.Z);
	}
	const FVector Deck = OnDeck(T.ForgeAnvilX, T.ForgeAnvilY);
	AnvilSpot = Deck + FVector(0.0, 0.0, T.ForgeAnvilLift);
	// the stand under it, as tall as the lift
	if (UStaticMesh* SM = T.ForgeAnvilLift > 1.f ? LoadObject<UStaticMesh>(nullptr, *T.ForgeStandMesh) : nullptr)
	{
		Stand->SetStaticMesh(SM);
		const FBox B = SM->GetBoundingBox();
		const double H = FMath::Max(1.0, B.Max.Z - B.Min.Z);
		const double S = T.ForgeAnvilLift / H;
		StandScale = FVector(S * T.ForgeStandWidth, S * T.ForgeStandWidth, S);
		StandFoot = FVector(B.GetCenter().X, B.GetCenter().Y, B.Min.Z) * StandScale;
		StandSpot = Deck;
	}
	AnvilFoot = Foot;
	Anvil->SetRelativeLocation(AnvilSpot - Foot);
	AnvilScale = FVector(T.ForgeAnvilScale);
	// The NPC behind the anvil, facing the camera's side (-Y); a skeletal mesh faces its +Y, so turned 180.
	NpcSpot->SetRelativeLocation(OnDeck(T.ForgeAnvilX + T.ForgeNpcBehindX, T.ForgeAnvilY + T.ForgeNpcBehind));
	NpcSpot->SetRelativeRotation(FRotator(0.0, 180.0 + T.ForgeNpcYaw, 0.0));
	if (!T.ForgeNpcMesh.IsEmpty())
		if (USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, *T.ForgeNpcMesh))
		{
			Npc->SetSkeletalMeshAsset(M);
			if (T.ForgeNpcLook > 0.5f)
			{
				Npc->SetRenderCustomDepth(true);
				Npc->SetCustomDepthStencilValue(T.ForgeNpcLook > 1.5f ? (EFP::CharacterStencil | EFP::PlayerStencil) : EFP::CharacterStencil);
				if (T.ForgeNpcLook > 1.5f) AEFPCharacterLights::Receive(Npc);
			}
			Npc->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			Npc->SetAnimInstanceClass(UEFPForgeNpcAnimInstance::StaticClass());
			if (UEFPForgeNpcAnimInstance* A = Cast<UEFPForgeNpcAnimInstance>(Npc->GetAnimInstance()))
				A->Setup(T.ForgeNpcIdle.IsEmpty() ? nullptr : LoadObject<UAnimSequence>(nullptr, *T.ForgeNpcIdle));
			// the hammer in the arm that swings it, its handle in the fist and its head out past the thumb
			if (UStaticMesh* H = T.ForgeHammerMesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *T.ForgeHammerMesh))
			{
				Hammer->SetStaticMesh(H);
				const FBox B = H->GetBoundingBox();
				const double Len = FMath::Max(1.0, B.Max.Z - B.Min.Z);
				const float S = T.ForgeHammerLength / (float)Len;
				Hammer->AttachToComponent(Npc, FAttachmentTransformRules::KeepRelativeTransform, FName(*(TEXT("hand_") + T.ForgeHammerArm)));
				Hammer->SetRelativeScale3D(FVector(S));
				const FRotator R(T.ForgeHammerPitch, T.ForgeHammerYaw, T.ForgeHammerRoll);
				// the grip a share of the way up the handle sits in the palm
				const FVector Grip(B.GetCenter().X, B.GetCenter().Y, B.Min.Z + Len * T.ForgeHammerGrip);
				Hammer->SetRelativeRotation(R);
				Hammer->SetRelativeLocation(FVector(T.ForgeHammerOffX, T.ForgeHammerOffY, T.ForgeHammerOffZ) - R.RotateVector(Grip * S));
			}
		}
}

bool AEFPForge::HasNpcBody() const
{
	return Npc && Npc->GetSkeletalMeshAsset() != nullptr;
}

void AEFPForge::Pop()
{
	Build();
	PopStart = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	Tick(0.f);
}

void AEFPForge::Strike()
{
	if (!GetWorld()) return;
	StrikeStart = GetWorld()->GetRealTimeSeconds();
	StrikeSounds = 0;
	Strikes++;
}

float AEFPForge::PopScale(float Since)
{
	// up past full size and back (a "펑"): an ease-out to 1 + overshoot over 70 % of the time, then down to 1
	const FEFPTuning& T = FEFPTuning::Get();
	const float D = FMath::Max(0.01f, T.ForgePopTime);
	const float U = Since / D;
	if (U <= 0.f) return 0.f;
	if (U >= 1.f) return 1.f;
	const float Peak = 1.f + T.ForgePopOvershoot;
	if (U < 0.7f)
	{
		const float A = U / 0.7f;
		return Peak * (1.f - (1.f - A) * (1.f - A));
	}
	const float B = (U - 0.7f) / 0.3f;
	return FMath::Lerp(Peak, 1.f, B * B * (3.f - 2.f * B));
}

float AEFPForge::GetPopDone() const
{
	if (!GetWorld()) return 0.f;
	const FEFPTuning& T = FEFPTuning::Get();
	const float Since = (float)(GetWorld()->GetRealTimeSeconds() - PopStart);
	return FMath::Clamp(Since / FMath::Max(0.01f, T.ForgePopTime + T.ForgeNpcDelay), 0.f, 1.f);
}

void AEFPForge::UpdateHammer(double Now)
{
	UEFPForgeNpcAnimInstance* A = Cast<UEFPForgeNpcAnimInstance>(Npc->GetAnimInstance());
	if (!A || !HasNpcBody()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	// Two strikes: the hand raised overhead (Raise s), brought down to just over the anvil's top (Fall s: the hit and
	// its clank), back to how the idle holds it (Back s). Directions from the shoulder, in her mesh's space (facing +Y).
	const FName ShoulderBone(*(TEXT("upperarm_") + T.ForgeHammerArm));
	const FVector Shoulder = Npc->GetSocketTransform(ShoulderBone, RTS_Component).GetLocation();
	const FVector Target = Npc->GetComponentTransform().InverseTransformPosition(
		GetActorTransform().TransformPosition(AnvilTop() + FVector(0.0, 0.0, T.ForgeStrikeAimUp)));
	const FVector Up = FVector(0.0, -T.ForgeStrikeBack_Lean, 1.0).GetSafeNormal();
	const FVector Down = (Target - Shoulder).GetSafeNormal();
	const float Each = T.ForgeStrikeRaise + T.ForgeStrikeFall + T.ForgeStrikeBack;
	const float Since = (float)(Now - StrikeStart);
	FVector Dir = Up;
	float W = 0.f;
	if (Since >= 0.f && Since < Each * 2.f)
	{
		const int32 N = Since < Each ? 0 : 1;
		const float U = Since - N * Each;
		auto Ease = [](float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); };
		if (U < T.ForgeStrikeRaise)
		{
			W = Ease(U / T.ForgeStrikeRaise);
		}
		else if (U < T.ForgeStrikeRaise + T.ForgeStrikeFall)
		{
			const float K = (U - T.ForgeStrikeRaise) / T.ForgeStrikeFall; // (straight down: no ease)
			Dir = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Up, Down), K).RotateVector(Up);
			W = 1.f;
		}
		else
		{
			if (StrikeSounds <= N)
			{
				StrikeSounds = N + 1;
				Sparks();
				if (USoundBase* S = LoadObject<USoundBase>(nullptr, *T.ForgeStrikeSound))
					UGameplayStatics::PlaySoundAtLocation(this, S, GetActorTransform().TransformPosition(AnvilTop()), T.ForgeStrikeVolume);
			}
			Dir = Down;
			W = 1.f - Ease((U - T.ForgeStrikeRaise - T.ForgeStrikeFall) / T.ForgeStrikeBack);
		}
	}
	A->SetArm(Dir, W);
}

void AEFPForge::Sparks()
{
	const FEFPTuning& T = FEFPTuning::Get();
	SparksCount++;
	UNiagaraSystem* S = SparksSystem;
	if (!S || !GetWorld()) return;
	// Under the hammer's head (the far end of its handle), on the anvil's top; over the anvil's middle without a hammer.
	FVector At = AnvilTop();
	if (const UStaticMesh* H = Hammer->GetStaticMesh())
	{
		const FBox B = H->GetBoundingBox();
		const FVector Head = GetActorTransform().InverseTransformPosition(
			Hammer->GetComponentTransform().TransformPosition(FVector(B.GetCenter().X, B.GetCenter().Y, B.Max.Z)));
		At.X = Head.X;
		At.Y = Head.Y;
	}
	At.Z += T.ForgeSparksUp;
	// (attached: the anvil rides the train)
	UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAttached(S, Root, NAME_None, At, FRotator::ZeroRotator, FVector(T.ForgeSparksScale),
		EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None);
	if (C) SparksOut.Add({ C, GetWorld()->GetRealTimeSeconds() + T.ForgeSparksStop });
}

void AEFPForge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!GetWorld()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const double Now = GetWorld()->GetRealTimeSeconds();
	for (int32 i = SparksOut.Num() - 1; i >= 0; i--)
		if (!SparksOut[i].Fx.IsValid() || Now >= SparksOut[i].StopAt)
		{
			if (SparksOut[i].Fx.IsValid()) SparksOut[i].Fx->Deactivate(); // (no new bursts; the sparks out fly on)
			SparksOut.RemoveAtSwap(i);
		}
	const float Since = (float)(Now - PopStart);
	const float A = PopScale(Since), N = PopScale(Since - T.ForgeNpcDelay);
	Anvil->SetRelativeScale3D(AnvilScale * FMath::Max(A, 0.001f));
	Anvil->SetRelativeLocation(AnvilSpot - AnvilFoot * FMath::Max(A, 0.001f)); // (it grows from its foot)
	Anvil->SetVisibility(A > 0.001f);
	if (Stand->GetStaticMesh())
	{
		Stand->SetRelativeScale3D(StandScale * FMath::Max(A, 0.001f));
		Stand->SetRelativeLocation(StandSpot - StandFoot * FMath::Max(A, 0.001f));
		Stand->SetVisibility(A > 0.001f);
	}
	NpcSpot->SetRelativeScale3D(FVector(FMath::Max(N, 0.001f)));
	Npc->SetVisibility(N > 0.001f && HasNpcBody(), true);
	UpdateHammer(Now);
}

FTransform AEFPForge::KatanaRest() const
{
	// Lying on the anvil's face, its blade toward -X (the screen's right from the camera's side), flat side up.
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector At = AnvilTop() + FVector(T.ForgeKatanaX * EFP::M, T.ForgeKatanaY * EFP::M, T.ForgeKatanaUp);
	const FTransform Local(FRotator(T.ForgeKatanaPitch, 180.0 + T.ForgeKatanaYaw, T.ForgeKatanaRoll), At);
	return Local * GetActorTransform();
}

FVector AEFPForge::FootRest() const
{
	const FEFPTuning& T = FEFPTuning::Get();
	return GetActorTransform().TransformPosition(AnvilTop() + FVector(T.ForgeFootX * EFP::M, T.ForgeFootY * EFP::M, T.ForgeFootUp));
}

FTransform AEFPForge::KickerStand() const
{
	// Beside the anvil on the screen's left (+X), facing along -X over it (her foot goes out onto it).
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector At(AnvilSpot.X + T.ForgeKickerX * EFP::M, AnvilSpot.Y + T.ForgeKickerY * EFP::M, AnvilSpot.Z);
	return FTransform(FRotator(0.0, 180.0 + T.ForgeKickerYaw, 0.0), At) * GetActorTransform();
}

void AEFPForge::GetCamera(FVector& OutLocation, FQuat& OutRotation, float& OutFov) const
{
	// The reference's shot: close on the anvil from the camera's side (-Y), looking down at it at ForgeCamPitch, a
	// little tilted (ForgeCamRoll), nearer the higher the weapon's level.
	const FEFPTuning& T = FEFPTuning::Get();
	const FTransform& Tf = GetActorTransform();
	const FVector Look = AnvilTop() + FVector(T.ForgeLookX * EFP::M, T.ForgeLookY * EFP::M, T.ForgeLookUp * EFP::M);
	const FRotator View(-T.ForgeCamPitch, 90.0 + T.ForgeCamYaw, T.ForgeCamRoll);
	const float Dist = T.ForgeCamDist * FMath::Max(0.4f, 1.f - T.ForgeCamPushPerLevel * FMath::Clamp(Level, 0, 10)) * EFP::M;
	OutLocation = Tf.TransformPosition(Look - View.Vector() * Dist);
	OutRotation = Tf.GetRotation() * View.Quaternion();
	OutFov = T.ForgeFov;
}

FTransform AEFPForge::KickerPlaced() const
{
	const FEFPTuning& T = FEFPTuning::Get();
	return FTransform(T.ForgeKickerRot, AnvilSpot + T.ForgeKickerAt) * GetActorTransform();
}
