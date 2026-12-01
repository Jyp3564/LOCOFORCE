#include "Game/EFPPoster.h"
#include "Game/EFPCharacterLights.h"
#include "Core/EFPAssets.h"
#include "Core/EFPTypes.h"
#include "Player/EFPTrooperAnimInstance.h"
#include "Train/EFPTrain.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

AEFPPosterScene::AEFPPosterScene()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // (after the train has moved)
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

namespace
{
	bool PosterNumbers(const FString& S, TArray<double>& Out)
	{
		TArray<FString> Parts;
		S.ParseIntoArray(Parts, TEXT(","));
		Out.Reset();
		for (const FString& P : Parts) Out.Add(FCString::Atod(*P));
		return Out.Num() > 0;
	}
}

void AEFPPosterScene::Build(AEFPTrain* InTrain)
{
	Train = InTrain;
	FString S;
	TArray<double> V;
	if (FParse::Value(FCommandLine::Get(), TEXT("EFPPosterCam="), S, false) && PosterNumbers(S, V) && V.Num() >= 6)
	{
		CamAt = FVector(V[0], V[1], V[2]);
		CamTurn = FRotator(V[4], V[3], V[5]);
		if (V.Num() > 6) CamFov = (float)V[6];
	}
	FString List;
	FParse::Value(FCommandLine::Get(), TEXT("EFPPosterFig="), List, false);
	TArray<FString> Entries;
	List.ParseIntoArray(Entries, TEXT(";"));
	for (const FString& E : Entries)
	{
		TArray<FString> F;
		E.ParseIntoArray(F, TEXT(":"));
		if (F.Num() < 5) continue;
		const int32 Char = EFPAssets::FindCharacter(F[0]);
		if (Char == INDEX_NONE) continue;
		USkeletalMeshComponent* B = NewObject<USkeletalMeshComponent>(this, *FString::Printf(TEXT("Figure_%d"), Figures.Num()));
		B->SetupAttachment(RootComponent);
		B->SetUsingAbsoluteLocation(true);
		B->SetUsingAbsoluteRotation(true);
		B->SetUsingAbsoluteScale(true);
		B->SetSkeletalMeshAsset(EFPAssets::CharacterMesh(Char));
		B->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		B->SetAnimInstanceClass(UEFPTrooperAnimInstance::StaticClass());
		B->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->bEnableUpdateRateOptimizations = false;
		// as the playable characters: out of the anime look, in their own lights
		B->SetRenderCustomDepth(true);
		B->SetCustomDepthStencilValue(EFP::CharacterStencil | EFP::PlayerStencil);
		AEFPCharacterLights::Receive(B);
		B->RegisterComponent();
		Meshes.Add(B);
		const bool bKatana = F.Num() > 5 && F[5].Equals(TEXT("Katana"), ESearchCase::IgnoreCase);
		if (UEFPTrooperAnimInstance* A = Cast<UEFPTrooperAnimInstance>(B->GetAnimInstance()))
		{
			if (UAnimSequence* Clip = EFPAssets::CharacterAnim(Char, *F[1]))
			{
				A->Play(Clip, false, 0.f, 0.f, false, true);
				A->SetTime(Clip, FCString::Atof(*F[2]));
			}
			else UE_LOG(LogTemp, Warning, TEXT("EFP poster: %s has no clip %s"), *F[0], *F[1]);
			// (the fist round the sword's grip, as the game closes it)
			A->SetGrip(bKatana ? EFPAssets::CharacterAnim(Char, TEXT("AS_Trooper_IdleKatana")) : nullptr);
		}
		if (bKatana)
		{
			UStaticMeshComponent* K = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Katana_%d"), Figures.Num()));
			K->SetupAttachment(B, EFPAssets::KatanaGripSocket());
			K->SetStaticMesh(EFPAssets::KatanaMesh());
			K->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			K->SetRelativeTransform(EFPAssets::KatanaInSocket());
			K->RegisterComponent();
			Props.Add(K);
		}
		FFigure& Fig = Figures.AddDefaulted_GetRef();
		Fig.Mesh = B;
		if (PosterNumbers(F[3], V) && V.Num() >= 3) Fig.At = FVector(V[0], V[1], V[2]);
		if (PosterNumbers(F[4], V) && V.Num() >= 3) Fig.Turn = FRotator(V[0], V[1], V[2]);
		if (F.Num() > 6) Fig.Scale = FCString::Atof(*F[6]);
	}
	UE_LOG(LogTemp, Log, TEXT("EFP poster: %d figures, camera %s %s fov %.0f"), Figures.Num(), *CamAt.ToCompactString(), *CamTurn.ToCompactString(), CamFov);
}

FTransform AEFPPosterScene::Camera() const
{
	const AEFPTrain* T = Train.Get();
	const USceneComponent* Car = T ? T->GetCarPivot(1) : nullptr;
	const FTransform Base = Car ? FTransform(Car->GetComponentQuat(), Car->GetComponentLocation()) : FTransform::Identity;
	return FTransform(CamTurn, CamAt * EFP::M) * Base;
}

void AEFPPosterScene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FTransform Cam = Camera();
	// (a skeletal mesh faces its +Y: turned so its front is the figure's forward)
	const FQuat MeshFix(FRotator(0.0, -90.0, 0.0));
	for (const FFigure& F : Figures)
	{
		if (!F.Mesh) continue;
		const FTransform Local(F.Turn.Quaternion() * MeshFix, F.At * EFP::M, FVector(F.Scale));
		F.Mesh->SetWorldTransform(Local * Cam);
	}
}

bool AEFPPosterScene::Pov(const UWorld* World, FVector& OutLocation, FQuat& OutRotation, float& OutFov)
{
	if (!World) return false;
	for (TActorIterator<AEFPPosterScene> It(World); It; ++It)
	{
		const FTransform Cam = It->Camera();
		OutLocation = Cam.GetLocation();
		OutRotation = Cam.GetRotation();
		OutFov = It->CamFov;
		return true;
	}
	return false;
}
