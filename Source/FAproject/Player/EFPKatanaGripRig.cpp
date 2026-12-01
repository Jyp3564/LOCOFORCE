#include "Player/EFPKatanaGripRig.h"
#include "Player/EFPTrooperAnimInstance.h"
#include "Core/EFPAssets.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

AEFPKatanaGripRig::AEFPKatanaGripRig()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetSkeletalMeshAsset(EFPAssets::TrooperMesh());
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(UEFPTrooperAnimInstance::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
#if WITH_EDITOR
	Body->SetUpdateAnimationInEditor(true); // (the pose shows in the level editor, not only in play)
#endif

	Katana = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Katana"));
	Katana->SetupAttachment(Body, EFPAssets::KatanaGripSocket());
	Katana->SetStaticMesh(EFPAssets::KatanaMesh());
	Katana->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PreviewAnim = EFPAssets::TrooperAnim(TEXT("AS_Trooper_IdleKatana"));
}

void AEFPKatanaGripRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UEFPTrooperAnimInstance* Anim = Body ? Cast<UEFPTrooperAnimInstance>(Body->GetAnimInstance()) : nullptr;
	if (!Anim) return;
	if (PreviewAnim)
	{
		if (!Anim->IsPlaying(PreviewAnim)) Anim->Play(PreviewAnim, true, 0.f);
		Anim->SetRate(PreviewAnim, bPlay ? 1.f : 0.f);
		if (!bPlay) Anim->SetTime(PreviewAnim, PreviewTime);
	}
	Anim->SetGrip(bFist ? EFPAssets::TrooperAnim(TEXT("AS_Trooper_IdleKatana")) : nullptr);

#if !UE_BUILD_SHIPPING
	// Dev: -EFPGripShots (playing EFP_KatanaGrip) looks at each rig's right hand in turn from its front right, takes a
	// screenshot of each (EFPGrip_<label>.png) and quits. Run by the rig nearest -Y.
	static const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("EFPGripShots"));
	UWorld* World = GetWorld();
	if (!bShots || !World || !World->IsGameWorld()) return;
	TArray<AEFPKatanaGripRig*> Rigs;
	for (TActorIterator<AEFPKatanaGripRig> It(World); It; ++It) Rigs.Add(*It);
	Rigs.Sort([](const AEFPKatanaGripRig& A, const AEFPKatanaGripRig& B) { return A.GetActorLocation().Y < B.GetActorLocation().Y; });
	if (Rigs.Num() == 0 || Rigs[0] != this) return;
	static int32 Step = 0;
	static double Next = 1.5;
	static TWeakObjectPtr<ACameraActor> Cam;
	const double Now = World->GetTimeSeconds();
	if (Now < Next) return;
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC) return;
	if (!Cam.IsValid()) Cam = World->SpawnActor<ACameraActor>();
	const int32 RigIndex = Step / 2;
	if (RigIndex >= Rigs.Num())
	{
		FGenericPlatformMisc::RequestExit(false);
		return;
	}
	const AEFPKatanaGripRig* R = Rigs[RigIndex];
	if (Step % 2 == 0)
	{
		const FVector Hand = R->Body->GetSocketLocation(TEXT("hand_r"));
		const FVector At = Hand + R->Body->GetComponentQuat().RotateVector(FVector(-60.0, 55.0, 20.0));
		Cam->SetActorLocationAndRotation(At, (Hand - At).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(40.f);
		PC->SetViewTarget(Cam.Get());
		Next = Now + 0.3;
	}
	else
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPGrip_%s.png"), *R->GetActorNameOrLabel()), false, false);
		Next = Now + 0.5;
	}
	Step++;
#endif
}
