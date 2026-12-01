#include "Game/EFPCharacterSelect.h"
#include "Core/EFPAssets.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Player/EFPTrooperAnimInstance.h"
#include "Train/EFPTrain.h"
#include "Game/EFPCharacterLights.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

AEFPCharacterSelect::AEFPCharacterSelect()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Bench"));
}

FVector AEFPCharacterSelect::SeatSpot(int32 Slot) const
{
	// The lounge's row of chairs, the first on the left as the camera sees it (it looks at the train's left wall: its
	// right is the train's forward), spread over the row (two: the outer chairs, the middle one empty). The spot is the
	// floor under her hips, SelectSeatIn cm from the chair's middle (the seat back's face is 14 cm behind it).
	const FEFPTuning& T = FEFPTuning::Get();
	const int32 N = FMath::Max(1, Bodies.Num()), Last = FEFPCoachLounge::Chairs - 1;
	const int32 Chair = N > 1 ? FMath::Clamp(FMath::RoundToInt((float)Slot * Last / (N - 1)), 0, Last) : Last / 2;
	return FVector(FEFPCoachLounge::ChairX[Chair], FEFPCoachLounge::ChairY + T.SelectSeatIn, FEFPCoachLounge::FloorZ);
}

void AEFPCharacterSelect::Build()
{
	if (Bodies.Num() > 0) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const int32 N = EFPAssets::NumSelectable();
	for (int32 I = 0; I < N; I++)
	{
		USkeletalMeshComponent* B = NewObject<USkeletalMeshComponent>(this, *FString::Printf(TEXT("Body%d"), I));
		B->SetupAttachment(RootComponent);
		B->SetSkeletalMeshAsset(EFPAssets::CharacterMesh(EFPAssets::SelectableCharacter(I)));
		B->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		B->SetAnimInstanceClass(UEFPTrooperAnimInstance::StaticClass());
		B->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// left out of the anime look, as the trooper (EFP::PlayerStencil)
		B->SetRenderCustomDepth(true);
		B->SetCustomDepthStencilValue(EFP::CharacterStencil | EFP::PlayerStencil);
		AEFPCharacterLights::Receive(B);
		B->RegisterComponent();
		Bodies.Add(B);
	}
	for (int32 I = 0; I < N; I++)
	{
		// facing across the car (the mesh faces its +Y, the bench faces the train's right)
		Bodies[I]->SetRelativeLocationAndRotation(SeatSpot(I), FRotator::ZeroRotator);
		PlayStance(I, I == Picked);
		// out of step with each other
		const int32 Char = EFPAssets::SelectableCharacter(I);
		if (UEFPTrooperAnimInstance* A = Cast<UEFPTrooperAnimInstance>(Bodies[I]->GetAnimInstance()))
			if (UAnimSequence* Idle = EFPAssets::CharacterAnim(Char, TEXT("AS_Sit_Idle")))
				A->SetTime(Idle, FMath::Fmod(I * 1.9f, FMath::Max(0.1f, Idle->GetPlayLength())));
	}
	// The camera stands where the lounge's round desk and near chairs are: out of the way while the select is up.
	if (AEFPTrain* Train = Cast<AEFPTrain>(GetAttachParentActor())) Train->SetCoachLoungeFrontShown(false);
	// Lamps down the middle of the lounge's ceiling: warm, no shadows (the pack's fittings are meshes; unlit, the anime
	// look paints the room dark and blotchy).
	const double Mid = FEFPCoachLounge::ChairX[FEFPCoachLounge::Chairs / 2];
	for (const double X : { Mid - 260.0, Mid - 90.0, Mid + 90.0, Mid + 260.0 })
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetRelativeLocation(FVector(X, 25.0, FEFPCoachLounge::CeilingZ - 60.0));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(T.SelectLampCandela);
		L->SetLightColor(FLinearColor(1.f, 0.86f, 0.68f));
		L->SetAttenuationRadius(900.f);
		L->SetSourceRadius(30.f);
		L->SetSoftSourceRadius(60.f);
		L->SetSpecularScale(0.2f);
		L->SetCastShadows(false);
		L->RegisterComponent();
		Lamps.Add(L);
	}
	Tick(0.f);
}

void AEFPCharacterSelect::PlayStance(int32 Slot, bool bPicked)
{
	USkeletalMeshComponent* B = GetBody(Slot);
	UEFPTrooperAnimInstance* A = B ? Cast<UEFPTrooperAnimInstance>(B->GetAnimInstance()) : nullptr;
	if (!A) return;
	const int32 Char = EFPAssets::SelectableCharacter(Slot);
	// Picked: her own business (Tools/Anim/make_seat_clips.py); the rest sit. Before the clips are made: the standing idle.
	UAnimSequence* Clip = EFPAssets::CharacterAnim(Char, bPicked ? TEXT("AS_Sit_Show") : TEXT("AS_Sit_Idle"));
	if (!Clip) Clip = EFPAssets::CharacterAnim(Char, TEXT("M_Idle_Anim"));
	// (Grandma's thumping hand is a fist: the sword grip's fingers over the clip's open hand)
	UAnimSequence* Fist = bPicked && FCString::Stricmp(EFPAssets::Character(Char).Id, TEXT("Grandma")) == 0
		? EFPAssets::CharacterAnim(Char, TEXT("AS_Trooper_IdleKatana")) : nullptr;
	if (Clip) Clips.AddUnique(Clip);
	if (Fist) Clips.AddUnique(Fist);
	A->Play(Clip, true, 0.3f, 1.f, false, bPicked);
	A->SetGrip(Fist);
}

void AEFPCharacterSelect::SetPicked(int32 Slot)
{
	if (Slot != INDEX_NONE) Slot = FMath::Clamp(Slot, 0, FMath::Max(0, Bodies.Num() - 1));
	if (Slot == Picked) return;
	const int32 Was = Picked;
	Picked = Slot;
	if (Was != INDEX_NONE) PlayStance(Was, false);
	if (Picked != INDEX_NONE) PlayStance(Picked, true);
}

FVector AEFPCharacterSelect::GetFeet(int32 Slot) const
{
	const FVector Seat = SeatSpot(Slot);
	return GetActorTransform().TransformPosition(FVector(Seat.X, FEFPCoachLounge::ChairY + 80.0, Seat.Z));
}

void AEFPCharacterSelect::Shot(int32 Slot, FVector& OutAt, FVector& OutLook, float& OutFov) const
{
	const FEFPTuning& T = FEFPTuning::Get();
	const double Floor = FEFPCoachLounge::FloorZ;
	const double Mid = FEFPCoachLounge::ChairX[FEFPCoachLounge::Chairs / 2];
	if (!Bodies.IsValidIndex(Slot))
	{
		// From the far wall, square on to the row of chairs under the windows (the user's subway photo).
		OutAt = FVector(Mid, FEFPCoachLounge::FarWallY - T.SelectWideOffWall * EFP::M, Floor + T.SelectWideUp * EFP::M);
		OutLook = FVector(Mid, FEFPCoachLounge::ChairY - 14.0, Floor + T.SelectWideLookUp * EFP::M);
		OutFov = T.SelectWideFov;
		return;
	}
	// In on her: from across the aisle, a little to her outer side (toward the bench's end), just under her head's
	// height, looking at her chest.
	const FVector Seat = SeatSpot(Slot);
	const double Side = (Seat.X < Mid ? -1.0 : 1.0) * T.SelectCloseSide * EFP::M;
	const double Head = HeadZ.IsValidIndex(Slot) && HeadZ[Slot] > Floor ? HeadZ[Slot] : Floor + FEFPCoachLounge::SeatUp + 65.0;
	OutLook = FVector(Seat.X, Seat.Y + 8.0, Head - T.SelectCloseLookDrop * EFP::M);
	OutAt = FVector(Seat.X + Side, FMath::Min(Seat.Y + T.SelectCloseBack * EFP::M, FEFPCoachLounge::FarWallY - 10.0), Head - T.SelectCloseCamDrop * EFP::M);
	OutFov = T.SelectCloseFov;
}

void AEFPCharacterSelect::GetCamera(FVector& OutLocation, FQuat& OutRotation, float& OutFov) const
{
	const FTransform& Tf = GetActorTransform();
	FVector At = CamAt, Look = CamLook;
	float Fov = CamFov;
	if (!bCamSet) Shot(Picked, At, Look, Fov);
	OutLocation = Tf.TransformPosition(At);
	OutRotation = (Tf.TransformPosition(Look) - OutLocation).Rotation().Quaternion();
	OutFov = Fov;
}

void AEFPCharacterSelect::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FEFPTuning& T = FEFPTuning::Get();
	const UWorld* W = GetWorld();
	const double Now = W ? W->GetRealTimeSeconds() : 0.0;
	const float RDt = LastReal < 0.0 ? 0.f : FMath::Clamp((float)(Now - LastReal), 0.f, 0.1f);
	LastReal = Now;
	// Each one's head height on her seat (they differ: Grandma is small), followed slowly so a nod doesn't rock the shot.
	const FTransform Tf = GetActorTransform();
	Blinks.SetNum(Bodies.Num());
	HeadZ.SetNum(Bodies.Num());
	for (int32 I = 0; I < Bodies.Num(); I++)
	{
		Blinks[I].Tick(Bodies[I], RDt);
		const double Z = Tf.InverseTransformPosition(Bodies[I]->GetSocketLocation(TEXT("head"))).Z;
		HeadZ[I] = HeadZ[I] <= FEFPCoachLounge::FloorZ || RDt <= 0.f ? Z : FMath::FInterpTo(HeadZ[I], Z, RDt, 1.5f);
	}
	FVector At, Look;
	float Fov;
	Shot(Picked, At, Look, Fov);
	if (!bCamSet || T.SelectCamEase <= 0.f)
	{
		CamAt = At;
		CamLook = Look;
		CamFov = Fov;
		bCamSet = true;
	}
	else
	{
		const float Speed = 1.f / T.SelectCamEase;
		CamAt = FMath::VInterpTo(CamAt, At, RDt, Speed);
		CamLook = FMath::VInterpTo(CamLook, Look, RDt, Speed);
		CamFov = FMath::FInterpTo(CamFov, Fov, RDt, Speed);
	}
	for (UPointLightComponent* L : Lamps)
		if (L) L->SetIntensity(T.SelectLampCandela);
}

void AEFPCharacterSelect::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AEFPTrain* Train = Cast<AEFPTrain>(GetAttachParentActor())) Train->SetCoachLoungeFrontShown(true);
	Super::EndPlay(Reason);
}
