#include "Game/EFPForgeNpcRig.h"
#include "Game/EFPForgeNpcAnimInstance.h"
#include "Core/EFPTuning.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

AEFPForgeNpcRig::AEFPForgeNpcRig()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	const FEFPTuning& T = FEFPTuning::Get();

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	if (!T.ForgeNpcMesh.IsEmpty()) Body->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr, *T.ForgeNpcMesh));
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(UEFPForgeNpcAnimInstance::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
#if WITH_EDITOR
	Body->SetUpdateAnimationInEditor(true); // (the pose shows in the level editor, not only in play)
#endif

	// (on the socket itself: the socket carries the grip, the turn and the size)
	Hammer = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hammer"));
	Hammer->SetupAttachment(Body, SocketName());
	if (!T.ForgeHammerMesh.IsEmpty()) Hammer->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *T.ForgeHammerMesh));
	Hammer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AEFPForgeNpcRig::HammerOnSocket(UStaticMesh*& OutMesh, FTransform& OutOnSocket)
{
	// (read each time it is asked for: once a forge, and the blueprint may have been saved since)
	static TWeakObjectPtr<UClass> Rig;
	if (!Rig.IsValid()) Rig = LoadClass<AEFPForgeNpcRig>(nullptr, RigClass);
	const AEFPForgeNpcRig* Default = Cast<AEFPForgeNpcRig>((Rig.IsValid() ? Rig.Get() : AEFPForgeNpcRig::StaticClass())->GetDefaultObject());
	OutMesh = Default && Default->Hammer ? Default->Hammer->GetStaticMesh() : nullptr;
	OutOnSocket = Default && Default->Hammer ? Default->Hammer->GetRelativeTransform() : FTransform::Identity;
}

FTransform AEFPForgeNpcRig::DefaultSocket(const UStaticMesh* HammerMesh)
{
	// The handle in the fist and the head out past the thumb, ForgeHammerLength cm long, gripped ForgeHammerGrip of the
	// way up the handle: what AEFPForge worked out for itself before the socket.
	const FEFPTuning& T = FEFPTuning::Get();
	const FRotator R(T.ForgeHammerPitch, T.ForgeHammerYaw, T.ForgeHammerRoll);
	const FVector Off(T.ForgeHammerOffX, T.ForgeHammerOffY, T.ForgeHammerOffZ);
	if (!HammerMesh) return FTransform(R, Off);
	const FBox B = HammerMesh->GetBoundingBox();
	const double Len = FMath::Max(1.0, B.Max.Z - B.Min.Z);
	const double S = T.ForgeHammerLength / Len;
	const FVector Grip(B.GetCenter().X, B.GetCenter().Y, B.Min.Z + Len * T.ForgeHammerGrip);
	return FTransform(R, Off - R.RotateVector(Grip * S), FVector(S));
}

FVector AEFPForgeNpcRig::HeadPoint(const UStaticMesh* HammerMesh)
{
	if (!HammerMesh) return FVector::ZeroVector;
	const FBox B = HammerMesh->GetBoundingBox();
	return FVector(B.GetCenter().X, B.GetCenter().Y, B.Max.Z);
}

FVector AEFPForgeNpcRig::MeasureHead(const USkeletalMeshComponent* InBody, const UStaticMeshComponent* InHammer)
{
	if (!InBody || !InHammer || !InHammer->GetStaticMesh()) return FVector::ZeroVector;
	const FName Hand(*(TEXT("hand_") + FEFPTuning::Get().ForgeHammerArm));
	if (InBody->GetBoneIndex(Hand) == INDEX_NONE) return FVector::ZeroVector;
	// (rigid whatever her pose: the hammer rides the hand)
	const FVector Head = InHammer->GetComponentTransform().TransformPosition(HeadPoint(InHammer->GetStaticMesh()));
	return InBody->GetSocketTransform(Hand, RTS_World).InverseTransformPosition(Head);
}

void AEFPForgeNpcRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UEFPForgeNpcAnimInstance* Anim = Body ? Cast<UEFPForgeNpcAnimInstance>(Body->GetAnimInstance()) : nullptr;
	if (!Anim) return;
	const FEFPTuning& T = FEFPTuning::Get();
	if (!Anim->IsSetUp()) Anim->Setup(T.ForgeNpcIdle.IsEmpty() ? nullptr : LoadObject<UAnimSequence>(nullptr, *T.ForgeNpcIdle));
	Anim->SetHammer(MeasureHead(Body, Hammer));
	float Time = PreviewTime;
	if (bPlay)
	{
		// (a breath in the idle between the pairs)
		Played = FMath::Fmod(Played + DeltaSeconds, FEFPForgeStrikeTimes::Get().Total() + 0.6f);
		Time = Played;
	}
#if !UE_BUILD_SHIPPING
	// Dev: -EFPForgeNpcShots=0.3,0.42,... (playing EFP_ForgeNpc) holds her at each of those strike times in turn, looks
	// at her from the front on the hammer's side, takes a screenshot of each (EFPForgeNpc_<n>.png) and quits.
	static const TArray<float> Shots = []
	{
		TArray<float> Out;
		FString S;
		TArray<FString> Parts;
		if (FParse::Value(FCommandLine::Get(), TEXT("EFPForgeNpcShots="), S, false)) S.ParseIntoArray(Parts, TEXT(","));
		for (const FString& P : Parts) Out.Add(FCString::Atof(*P));
		return Out;
	}();
	UWorld* World = GetWorld();
	if (Shots.Num() > 0 && World && World->IsGameWorld())
	{
		static int32 Step = 0;
		static double Next = 3.0;
		static TWeakObjectPtr<ACameraActor> Cam;
		const int32 Index = Step / 2;
		Time = Shots[FMath::Min(Index, Shots.Num() - 1)];
		const double Now = World->GetTimeSeconds();
		APlayerController* PC = World->GetFirstPlayerController();
		if (Now >= Next && PC)
		{
			if (Index >= Shots.Num()) FGenericPlatformMisc::RequestExit(false);
			else if (Step % 2 == 0)
			{
				if (!Cam.IsValid()) Cam = World->SpawnActor<ACameraActor>();
				const FVector Look = GetActorTransform().TransformPosition(FVector(-10.0, 25.0, 140.0));
				const FVector At = GetActorTransform().TransformPosition(FVector(-130.0, 190.0, 165.0));
				Cam->SetActorLocationAndRotation(At, (Look - At).Rotation());
				Cam->GetCameraComponent()->SetFieldOfView(40.f);
				Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
				PC->SetViewTarget(Cam.Get());
				Next = Now + 0.4;
			}
			else
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPForgeNpc_%d.png"), Index), false, false);
				Next = Now + 0.5;
			}
			Step++;
		}
	}
#endif
	Anim->SetStrike(Time, PreviewTarget);
}
