#include "Destruction/EFPBoss.h"
#include "Destruction/EFPBossAnimInstance.h"
#include "Destruction/EFPTarget.h"
#include "Stage/EFPStage.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTypes.h"
#include "Core/EFPTuning.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/CommandLine.h"

namespace
{
	const TCHAR* const DemonMesh = TEXT("/Game/Assets/Characters/Demon/SK_Demon.SK_Demon");
	// The same model in three (Tools/Boss/make_demon_parts.py): the head and the weapon can be taken off it.
	const TCHAR* const DemonBody = TEXT("/Game/EFP/Boss/SK_DemonBody.SK_DemonBody");
	const TCHAR* const DemonParts[AEFPBoss::NumParts] = { TEXT("/Game/EFP/Boss/SK_DemonHead.SK_DemonHead"), TEXT("/Game/EFP/Boss/SK_DemonWeapon.SK_DemonWeapon") };
	// Where each part's sparks rise from.
	const FName PartBones[AEFPBoss::NumParts] = { TEXT("D_Head"), TEXT("B_Weapon01") };
	// Its steady idle (the model's own idle lifts the flail overhead halfway through) and the fall on its back.
	const TCHAR* const DemonIdle = TEXT("/Game/Assets/Animation/DemonAnims/AS_Demon_idle2.AS_Demon_idle2");
	const TCHAR* const DemonDeath = TEXT("/Game/Assets/Animation/DemonAnims/AS_Demon_death1.AS_Demon_death1");
	const FName HeadBone(TEXT("D_Head"));
	const FName CrownBone(TEXT("FX_Top"));
	constexpr float DeathBlendTime = 0.35f;
}

// ----- The club -----

void AEFPBossClub::BeginPlay()
{
	Super::BeginPlay();
	// Nothing to look at: the boss's own flail is the club (-EFPBossDebug shows the box, red).
	const bool bShow = FParse::Param(FCommandLine::Get(), TEXT("EFPBossDebug"));
	for (UStaticMeshComponent* L : Looks) if (L) L->DestroyComponent();
	Looks.Reset();
	for (UStaticMeshComponent* L : Trims) if (L) L->DestroyComponent();
	Trims.Reset();
	if (Mesh)
	{
		Mesh->SetVisibility(bShow);
		Mesh->SetCastShadow(false);
		if (bShow) EFPAssets::Tint(Mesh, FLinearColor(1.f, 0.08f, 0.05f));
	}
}

void AEFPBossClub::Tick(float DeltaSeconds)
{
	// Not the block's slide along its axis: the boss places it (AEFPBoss::UpdateGuard).
	AEFPDamageableBody::Tick(DeltaSeconds);
}

void AEFPBossClub::PlaceAt(const FVector& Center, const FQuat& Rotation)
{
	if (bRetired) return;
	SetActorLocationAndRotation(Center, Rotation, false, nullptr, ETeleportType::None);
}

void AEFPBossClub::SetRestFrame(const FVector& Middle, const FVector& Sideways)
{
	MoverOrigin = Middle;
	MoverAxis = Sideways.GetSafeNormal();
}

float AEFPBossClub::ReceiveKick(float Power, const FVector& Direction)
{
	// The kick stops here whatever its power; the weapon it met is broken by it.
	if (AEFPTarget* W = Weak.Get(); W && !W->IsBroken() && !bRetired) W->ApplyDamage(1.0e6f, Direction);
	return 0.f;
}

void AEFPBossClub::StruckByBlade(const FVector& Direction)
{
	if (AEFPTarget* W = Weak.Get(); W && !W->IsBroken() && !bRetired) W->ApplyDamage(1.0e6f, Direction);
}

void AEFPBossClub::Retire()
{
	if (bRetired) return;
	bRetired = true;
	MoverAmplitude = 0.f;
	SetActorEnableCollision(false);
}

// ----- The boss -----

AEFPBoss::AEFPBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the bodies' physics and the pose: the club and the head go where the bones are this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(UEFPBossAnimInstance::StaticClass());
	// Always posed, seen or not (headless tests too): the head's weak point and the club follow its bones.
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->bEnableUpdateRateOptimizations = false;
	// The model faces its +Y; the stage's front (where the trooper comes from) is the anchor's -X.
	Body->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	Body->SetRelativeScale3D(FVector(ModelScale));

	// The weak points' parts and their look, as BP_EFP_DemonBull shows and edits them.
	struct FFound
	{
		ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> BodyMesh, Head, Weapon;
		ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Overlay, Halo, Flames;
		FFound() : BodyMesh(DemonBody), Head(DemonParts[PartHead]), Weapon(DemonParts[PartWeapon])
			, Overlay(TEXT("/Game/EFP/Boss/MI_EFP_WeakPointOverlay_Noise.MI_EFP_WeakPointOverlay_Noise"))
			, Halo(TEXT("/Game/EFP/Boss/MI_EFP_WeakPointHalo.MI_EFP_WeakPointHalo"))
			, Flames(TEXT("/Game/EFP/Boss/MI_EFP_WeakPointFlames.MI_EFP_WeakPointFlames")) {}
	};
	static FFound Found;
	if (Found.BodyMesh.Get() && Found.Head.Get() && Found.Weapon.Get()) Body->SetSkeletalMeshAsset(Found.BodyMesh.Get());
	AuraOverlay = Found.Overlay.Get();
	AuraHalo = Found.Halo.Get();
	AuraFlames = Found.Flames.Get();
	auto MakePart = [this](const TCHAR* Name, USkeletalMesh* Mesh)
	{
		USkeletalMeshComponent* C = CreateDefaultSubobject<USkeletalMeshComponent>(Name);
		C->SetupAttachment(Body);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Body->GetSkeletalMeshAsset() == Found.BodyMesh.Get()) C->SetSkeletalMeshAsset(Mesh);
		// A character to the anime look, as the body is.
		C->SetRenderCustomDepth(true);
		C->SetCustomDepthStencilValue(EFP::CharacterStencil);
		return C;
	};
	HeadMesh = MakePart(TEXT("HeadMesh"), Found.Head.Get());
	WeaponMesh = MakePart(TEXT("WeaponMesh"), Found.Weapon.Get());
	// The copies of each part that glow round it (their materials are the aura's: DressParts).
	auto MakeShell = [this](const TCHAR* Name, USkeletalMeshComponent* Of)
	{
		USkeletalMeshComponent* C = CreateDefaultSubobject<USkeletalMeshComponent>(Name);
		C->SetupAttachment(Body);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetSkeletalMeshAsset(Of->GetSkeletalMeshAsset());
		return C;
	};
	HeadHalo = MakeShell(TEXT("HeadHalo"), HeadMesh);
	HeadFlames = MakeShell(TEXT("HeadFlames"), HeadMesh);
	WeaponHalo = MakeShell(TEXT("WeaponHalo"), WeaponMesh);
	WeaponFlames = MakeShell(TEXT("WeaponFlames"), WeaponMesh);
}
UEFPBossAnimInstance* AEFPBoss::GetBossAnim() const
{
	return Body ? Cast<UEFPBossAnimInstance>(Body->GetAnimInstance()) : nullptr;
}

float AEFPBoss::HeadToGripM()
{
	const FVector G = GripFromHead();
	return (float)(FVector(G.X, 0.0, G.Z).Size() * ModelScale / EFP::M);
}

void AEFPBoss::BeginPlay()
{
	Super::BeginPlay();
}

void AEFPBoss::Setup(AEFPStage* InStage, EEFPBossModel InModel, AEFPTarget* InHead, AEFPTarget* InWeapon, AEFPBossClub* InClub)
{
	Stage = InStage;
	Model = InModel;
	Head = InHead;
	Weapon = InWeapon;
	Club = InClub;
	bDebug = FParse::Param(FCommandLine::Get(), TEXT("EFPBossDebug"));

	// In three meshes when they are all there (the head and the weapon come off: the Blueprint's HeadMesh and
	// WeaponMesh), else the model whole.
	const bool bInParts = HeadMesh && HeadMesh->GetSkeletalMeshAsset() && WeaponMesh && WeaponMesh->GetSkeletalMeshAsset()
		&& Body->GetSkeletalMeshAsset();
	if (!bInParts)
	{
		if (USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, DemonMesh)) Body->SetSkeletalMeshAsset(Mesh);
		for (USkeletalMeshComponent* C : { HeadMesh.Get(), WeaponMesh.Get(), HeadHalo.Get(), HeadFlames.Get(), WeaponHalo.Get(), WeaponFlames.Get() })
			if (C) C->SetSkeletalMeshAsset(nullptr);
	}
	// The model faces its +Y; the stage's front (where the trooper comes from) is the anchor's -X.
	Body->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	Body->SetRelativeScale3D(FVector(ModelScale));
	// A character to the anime look (its silhouette does not show through walls: no hidden-target stencil).
	Body->SetRenderCustomDepth(true);
	Body->SetCustomDepthStencilValue(EFP::CharacterStencil);
	if (!Body->GetAnimInstance()) Body->InitAnim(true);
	if (UEFPBossAnimInstance* A = GetBossAnim())
		A->Setup(LoadObject<UAnimSequence>(nullptr, DemonIdle), LoadObject<UAnimSequence>(nullptr, DemonDeath));
	// Posed now, so the head and the club start where they belong.
	Body->TickAnimation(0.f, false);
	Body->RefreshBoneTransforms();

	if (AEFPTarget* H = Head.Get())
	{
		H->SetOrbShown(bDebug); // the head itself is the weak point (its aura marks it)
		H->OnBroken.AddUObject(this, &AEFPBoss::HandleHeadBroken);
	}
	if (AEFPTarget* W = Weapon.Get())
	{
		W->SetOrbShown(bDebug); // (the flail itself)
		W->OnBroken.AddUObject(this, &AEFPBoss::HandleWeaponBroken);
		if (AEFPBossClub* K = Club.Get()) K->SetWeakPoint(W);
	}

	// The body a kick stops on: capsules along the bones (not the head: that is the weak point).
	Segments = {
		{ TEXT("Bip001-Pelvis"), TEXT("Bip001-Spine1"), 55.f },
		{ TEXT("Bip001-Spine1"), TEXT("Bip001-Neck"), 55.f },
		{ TEXT("Bip001-L-Thigh"), TEXT("Bip001-L-Calf"), 30.f },
		{ TEXT("Bip001-L-Calf"), TEXT("Bip001-L-Foot"), 22.f },
		{ TEXT("Bip001-R-Thigh"), TEXT("Bip001-R-Calf"), 30.f },
		{ TEXT("Bip001-R-Calf"), TEXT("Bip001-R-Foot"), 22.f },
		{ TEXT("Bip001-L-UpperArm"), TEXT("Bip001-L-Forearm"), 20.f },
		{ TEXT("Bip001-L-Forearm"), TEXT("Bip001-L-Hand"), 18.f },
		{ TEXT("Bip001-R-UpperArm"), TEXT("Bip001-R-Forearm"), 20.f },
		{ TEXT("Bip001-R-Forearm"), TEXT("Bip001-R-Hand"), 18.f },
	};
	for (const FSegment& S : Segments)
	{
		UCapsuleComponent* C = NewObject<UCapsuleComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		EFPCollision::SetupGround(C);
		C->SetHiddenInGame(!bDebug);
		C->RegisterComponent();
		Colliders.Add(C);
	}
	UpdateGuard(0.f);
	UpdateColliders();
	StartAuras();
}

// ----- The weak points' auras -----

void AEFPBoss::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// (in the Blueprint editor this is the look that is seen and edited; in play Setup and Tick take over)
	DressParts(bPreviewHurt ? 1.f : 0.f, AuraGlow, 0.f);
}

void AEFPBoss::DressParts(float Hurt, float Glow, float Flash)
{
	Parts[PartHead].Mesh = HeadMesh;
	Parts[PartHead].Shells[0] = HeadHalo;
	Parts[PartHead].Shells[1] = HeadFlames;
	Parts[PartWeapon].Mesh = WeaponMesh;
	Parts[PartWeapon].Shells[0] = WeaponHalo;
	Parts[PartWeapon].Shells[1] = WeaponFlames;
	// Three layers of the pack's overlay on each part, from the skin out:
	//  - the overlay the part's own mesh wears: streaks of the colour running over it;
	//  - the halo: a copy of the part swollen a little, lit at its rim - a glowing outline round it;
	//  - the flames: a copy swollen further, the pack's noise tearing it into tongues that run up it, hotter (toward
	//    AuraHotColor).
	const FLinearColor Base = FMath::Lerp(AuraColor, AuraHurtColor, Hurt);
	auto Lit = [&](const FLinearColor& Colour, float Layer)
	{
		FLinearColor C = FMath::Lerp(Colour, FLinearColor::White, Flash * Flash) * (Glow * Layer * (1.f + 2.f * Flash));
		C.A = 1.f;
		return C;
	};
	UMaterialInterface* ShellMats[2] = { AuraHalo, AuraFlames };
	const FLinearColor ShellCols[2] = { Lit(Base, AuraHaloGlow), Lit(FMath::Lerp(Base, AuraHotColor, AuraHotMix), AuraFlamesGlow) };
	auto Wear = [this](TObjectPtr<UMaterialInstanceDynamic>& Mid, UMaterialInterface* Of)
	{
		if (Of && (!Mid || Mid->Parent != Of))
		{
			Mid = UMaterialInstanceDynamic::Create(Of, this);
			PartRefs.Add(Mid);
		}
		if (!Of) Mid = nullptr;
	};
	for (FPart& P : Parts)
	{
		if (!P.Mesh || !P.Mesh->GetSkeletalMeshAsset()) continue;
		if (P.Mesh->LeaderPoseComponent.Get() != Body) P.Mesh->SetLeaderPoseComponent(Body);
		Wear(P.Overlay, AuraOverlay);
		if (P.Mesh->GetOverlayMaterial() != P.Overlay) P.Mesh->SetOverlayMaterial(P.Overlay);
		if (P.Overlay) P.Overlay->SetVectorParameterValue(TEXT("Aura Color"), Lit(Base, 1.f));
		for (int32 S = 0; S < 2; S++)
		{
			USkeletalMeshComponent* Shell = P.Shells[S];
			if (!Shell || !Shell->GetSkeletalMeshAsset()) continue;
			if (Shell->LeaderPoseComponent.Get() != Body) Shell->SetLeaderPoseComponent(Body);
			Wear(P.ShellMats[S], ShellMats[S]);
			// (no material for it: the copy is not drawn at all)
			const bool bShow = P.ShellMats[S] != nullptr && P.Mesh->IsVisible();
			if (Shell->IsVisible() != bShow) Shell->SetVisibility(bShow);
			if (!P.ShellMats[S]) continue;
			for (int32 M = 0; M < Shell->GetNumMaterials(); M++)
				if (Shell->GetMaterial(M) != P.ShellMats[S]) Shell->SetMaterial(M, P.ShellMats[S]);
			P.ShellMats[S]->SetVectorParameterValue(TEXT("Aura Color"), ShellCols[S]);
		}
	}
}

void AEFPBoss::StartAuras()
{
	UpdateAuras(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
}

bool AEFPBoss::IsPartShown(EPart P) const
{
	return Parts[P].Mesh && Parts[P].Mesh->GetSkeletalMeshAsset() && Parts[P].Mesh->IsVisible();
}

void AEFPBoss::UpdateAuras(double Now)
{
	// Amber while both parts are whole, red on the one that is left; it beats, faster and harder then; white-hot for a
	// moment when the other is struck off.
	const float Hurt = GetAuraHurt();
	const float Hz = FMath::Lerp(AuraPulseHz, AuraHurtPulseHz, Hurt);
	const float Beat = FMath::Lerp(AuraPulse, AuraHurtPulse, Hurt);
	const float Glow = AuraGlow * (1.f + Beat * FMath::Sin((float)FMath::Fmod(Now * Hz, 1.0) * UE_TWO_PI));
	const float Flash = AuraFlashTime > 0.f ? FMath::Clamp(1.f - (float)(Now - HitAt) / AuraFlashTime, 0.f, 1.f) : 0.f;
	DressParts(Hurt, Glow, Flash);
}

FVector AEFPBoss::HeadCenterCS() const
{
	if (!Body || Body->GetBoneIndex(HeadBone) == INDEX_NONE) return FVector::ZeroVector;
	const FVector D = Body->GetBoneLocation(HeadBone, EBoneSpaces::ComponentSpace);
	const FVector T = Body->GetBoneLocation(CrownBone, EBoneSpaces::ComponentSpace);
	const FQuat Q = Body->GetBoneQuaternion(HeadBone, EBoneSpaces::ComponentSpace);
	return D + (T - D) * HeadUpShare + Q.RotateVector(FVector(0.f, HeadForwardCm, 0.f));
}

FVector AEFPBoss::GetHeadCenter() const
{
	return Body ? Body->GetComponentTransform().TransformPosition(HeadCenterCS()) : GetActorLocation();
}

void AEFPBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateGuard(DeltaSeconds);
	UpdateColliders();
	UpdateAuras(GetWorld()->GetTimeSeconds());
	// Dev: -EFPBossBlows=2,5 - a weak point takes a blow from the front at those game seconds, the head first and then
	// the weapon (-EFPBossBlowFirst=Weapon: the other way round); photos of the parts going and of the fall, with
	// -EFPPhotoAt=WeakPoint_Head.
	static TArray<float> Blows = []
	{
		TArray<float> Out;
		FString List;
		TArray<FString> V;
		if (FParse::Value(FCommandLine::Get(), TEXT("EFPBossBlows="), List, false) && List.ParseIntoArray(V, TEXT(",")) > 0)
			for (const FString& S : V) Out.Add(FCString::Atof(*S));
		return Out;
	}();
	const double Now = GetWorld()->GetTimeSeconds();
	if (bDown && Blows.Num() > 0 && FMath::FloorToInt(Now * 2.0) != FMath::FloorToInt((Now - DeltaSeconds) * 2.0))
		if (const UEFPBossAnimInstance* A = GetBossAnim())
			UE_LOG(LogTemp, Log, TEXT("EFP boss down: t %.2f, death %.2f s in, blend %.2f, guard %.2f"), Now, A->GetInput().DeathTime, A->GetInput().DeathBlend, A->GetInput().Guard);
	while (NextBlow < Blows.Num() && Now >= Blows[NextBlow])
	{
		static const bool bWeaponFirst = [] { FString F; return FParse::Value(FCommandLine::Get(), TEXT("EFPBossBlowFirst="), F) && F == TEXT("Weapon"); }();
		const bool bAtWeapon = (NextBlow % 2 == 0) == bWeaponFirst;
		NextBlow++;
		AEFPTarget* At = bAtWeapon ? Weapon.Get() : Head.Get();
		if (!At || At->IsBroken()) At = bAtWeapon ? Head.Get() : Weapon.Get();
		if (At && !At->IsBroken()) At->ApplyDamage(1.0e6f, GetActorQuat().RotateVector(FVector(1.0, 0.0, 0.0)));
	}
}

void AEFPBoss::UpdateGuard(float Dt)
{
	UEFPBossAnimInstance* A = GetBossAnim();
	UWorld* World = GetWorld();
	if (!A || !World || !Body->GetSkeletalMeshAsset()) return;
	const double Now = World->GetTimeSeconds();
	const FTransform Xf = Body->GetComponentTransform();
	const FVector H = HeadCenterCS();

	// The club's turn: the scout bar's offset (how far off the head's middle the haft passes) made an angle about the
	// way the demon faces, through the grip.
	AEFPBossClub* K = Club.Get();
	if (K && !K->IsRetired())
		ClubAngle = FMath::Asin(FMath::Clamp(K->MoverOffsetAt(Now) / HeadToGripM(), -1.f, 1.f));
	const FVector G = H + GripFromHead();
	const FVector ToHead = -GripFromHead();
	const FVector Rest = (FVector(ToHead.X, 0.0, ToHead.Z).GetSafeNormal() + FVector(0.0, ClubLean, 0.0)).GetSafeNormal();
	const FVector Forward(0.0, 1.0, 0.0);
	const FVector D = FQuat(Forward, ClubAngle).RotateVector(Rest);
	const float Above = HaftAboveGripCm * HaftScale, Below = HaftBelowGripCm * HaftScale;
	const FVector Top = G + D * Above;
	if (K && !K->IsRetired())
	{
		// The haft from butt to top, its length along its box's Z, its thin side facing the front.
		const FVector Mid = G + D * (0.5f * (Above - Below));
		const FVector MidRest = G + Rest * (0.5f * (Above - Below));
		const FVector FwdW = Xf.TransformVectorNoScale(Forward);
		K->PlaceAt(Xf.TransformPosition(Mid), FRotationMatrix::MakeFromZX(Xf.TransformVectorNoScale(D), FwdW).ToQuat());
		K->SetRestFrame(Xf.TransformPosition(MidRest), Xf.TransformVectorNoScale(FVector(1.0, 0.0, 0.0)));
		// The weapon's weak point rides the haft's middle (inside the club: what the club stops breaks it).
		if (AEFPTarget* WT = Weapon.Get(); WT && !WT->IsBroken())
			WT->SetActorLocation(Xf.TransformPosition(Mid), false, nullptr, ETeleportType::TeleportPhysics);
	}
	// The weak point on the head.
	if (AEFPTarget* HT = Head.Get(); HT && !HT->IsBroken())
		HT->SetActorLocation(Xf.TransformPosition(H), false, nullptr, ETeleportType::TeleportPhysics);

	StepChain(Dt, Top);

	// The layers: the guard (let go when the weapon is struck off, or as it goes down), the flinch after a blow, and
	// what losing a part does to it - at a loss without its head, nursing its hand on a knee without its weapon.
	float Guard = bDown ? FMath::Clamp(1.f - (float)(Now - DownAt) / DeathBlendTime, 0.f, 1.f) : 1.f;
	if (bWeaponLost) Guard = FMath::Min(Guard, FMath::Clamp(1.f - (float)(Now - WeaponLostAt) / GuardDropTime, 0.f, 1.f));
	auto Swell = [](double T, float In, float Hold, float Ease, float Rest)
	{
		if (T < 0.0) return 0.f;
		if (T < In) return FMath::InterpEaseOut(0.f, 1.f, (float)T / In, 2.f);
		if (T < In + Hold) return 1.f;
		return FMath::InterpEaseInOut(1.f, Rest, FMath::Clamp((float)(T - In - Hold) / Ease, 0.f, 1.f), 2.f);
	};
	const float Fluster = bHeadLost ? Swell(Now - HeadLostAt, FlusterIn, FlusterHold, FlusterEase, FlusterRest) : 0.f;
	const float Pain = bWeaponLost ? Swell(Now - WeaponLostAt, PainIn, PainHold, PainEase, 0.f) : 0.f;
	// (dying takes over from them)
	const float Alive = bDown ? FMath::Clamp(1.f - (float)(Now - DownAt) / DeathBlendTime, 0.f, 1.f) : 1.f;
	A->SetReactions(Fluster * Alive, (float)(Now - HeadLostAt), Pain * Alive, (float)(Now - WeaponLostAt), H);
	if (bDown) UpdateDying(Now);
	const float Since = (float)(Now - HitAt);
	float Flinch = 0.f;
	if (Since >= 0.f)
	{
		if (Since < FlinchRise) Flinch = FMath::InterpEaseOut(0.f, 1.f, Since / FlinchRise, 2.f);
		else if (Since < FlinchRise + FlinchHold) Flinch = 1.f;
		else Flinch = FMath::InterpEaseInOut(1.f, 0.f, FMath::Clamp((Since - FlinchRise - FlinchHold) / FlinchFall, 0.f, 1.f), 2.f);
	}
	// The elbow out to the right and down, under the haft.
	const FVector Elbow = G + FVector(-90.f, -60.f, 10.f);
	A->SetGuard(Guard, G, D, Elbow, Rope, HaftScale);
	A->SetFlinch(Flinch, HitDirCS);
}

void AEFPBoss::UpdateDying(double Now)
{
	UEFPBossAnimInstance* A = GetBossAnim();
	if (!A) return;
	const float T = (float)(Now - DownAt);
	// It rears up and back, then folds forward onto its knees and stays there.
	const float Rear = T < RearTime ? FMath::Sin(UE_PI * T / RearTime) : 0.f;
	const float Fall = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((T - FoldAt) / FoldTime, 0.f, 1.f), 2.2f);
	A->SetFall(Rear, Fall);
	// The back horns come off, the left then the right: each from where the body carried it, tumbling forward in an arc
	// to lie on the ground before it (mesh space: forward +Y, its left +X, the ground at 0).
	static const FName HornBones[2] = { TEXT("Clavicle_L"), TEXT("Clavicle_R") };
	for (int32 S = 0; S < 2; S++)
	{
		const float Since = T - HornOffAt - S * HornStagger;
		if (Since < 0.f || Body->GetBoneIndex(HornBones[S]) == INDEX_NONE) continue;
		if (!bHornOff[S])
		{
			bHornOff[S] = true;
			HornFrom[S] = Body->GetBoneLocation(HornBones[S], EBoneSpaces::ComponentSpace);
			HornFromRot[S] = Body->GetBoneQuaternion(HornBones[S], EBoneSpaces::ComponentSpace);
		}
		const float Side = S == 0 ? 1.f : -1.f;
		const float U = FMath::Clamp(Since / HornFallTime, 0.f, 1.f);
		const FVector To(HornFrom[S].X * 0.6 + Side * 70.0, HornFrom[S].Y + 230.0 + S * 45.0, 55.0); // (its bone is at its root: lower and the lying horn is half in the sand)
		// (a throw: out along the ground evenly, up a little first and then down faster and faster; a small bounce)
		FVector At = FMath::Lerp(HornFrom[S], To, U);
		At.Z = FMath::Lerp(HornFrom[S].Z, To.Z, U * U) + 45.f * FMath::Sin(UE_PI * U) * (1.f - U);
		const float After = Since - HornFallTime;
		if (After > 0.f && After < 0.35f) At.Z += 14.f * FMath::Sin(UE_PI * After / 0.35f);
		// Tipped over forward as it goes, to lie flat, turned a little outward.
		const FQuat Lie = FQuat(FVector::UpVector, FMath::DegreesToRadians(Side * 28.f)) * FQuat(FVector(1.0, 0.0, 0.0), FMath::DegreesToRadians(-78.f));
		A->SetHorn(S, At, FQuat::Slerp(HornFromRot[S], Lie * HornFromRot[S], FMath::Pow(U, 1.3f)).GetNormalized());
	}
}

void AEFPBoss::StepChain(float Dt, const FVector& Top)
{
	const UEFPBossAnimInstance* A = GetBossAnim();
	if (!A || !A->GetRig().bValid) return;
	const FEFPBossRig& R = A->GetRig();
	constexpr int32 N = FEFPBossRig::NumChain;
	if (!bRopeStarted)
	{
		bRopeStarted = true;
		Rope[0] = Top;
		for (int32 I = 1; I < N; I++) Rope[I] = Rope[I - 1] - FVector(0.0, 0.0, R.LinkLength[I - 1]);
		for (int32 I = 0; I < N; I++) RopeWas[I] = Rope[I];
		return;
	}
	// A rope of the links' lengths hung from the haft's top: gravity at the model's size (it swings as slowly as a
	// chain that big would), a little drag, the ground under it.
	const float Gz = 980.f / ModelScale;
	constexpr int32 Sub = 2;
	const float H = FMath::Min(Dt, 1.f / 30.f) / Sub;
	const FVector TopWas = Rope[0];
	for (int32 S = 1; S <= Sub; S++)
	{
		const FVector Pin = FMath::Lerp(TopWas, Top, (float)S / Sub);
		for (int32 I = 1; I < N; I++)
		{
			const FVector V = (Rope[I] - RopeWas[I]) * 0.985f;
			RopeWas[I] = Rope[I];
			Rope[I] += V + FVector(0.0, 0.0, -Gz * H * H);
		}
		for (int32 It = 0; It < 6; It++)
		{
			Rope[0] = Pin;
			for (int32 I = 0; I + 1 < N; I++)
			{
				const FVector Delta = Rope[I + 1] - Rope[I];
				const double Len = Delta.Size();
				if (Len < 1e-3) continue;
				const FVector Fix = Delta * ((Len - R.LinkLength[I]) / Len);
				if (I == 0) Rope[1] -= Fix;
				else { Rope[I] += Fix * 0.5; Rope[I + 1] -= Fix * 0.5; }
			}
			for (int32 I = 1; I < N; I++) Rope[I].Z = FMath::Max(Rope[I].Z, 10.0);
		}
		RopeWas[0] = Rope[0] = Pin;
	}
}

void AEFPBoss::UpdateColliders()
{
	if (!Body || !Body->GetSkeletalMeshAsset()) return;
	for (int32 I = 0; I < Segments.Num() && I < Colliders.Num(); I++)
	{
		UCapsuleComponent* C = Colliders[I];
		if (!C) continue;
		const FVector P = Body->GetBoneLocation(Segments[I].From, EBoneSpaces::WorldSpace);
		const FVector Q = Body->GetBoneLocation(Segments[I].To, EBoneSpaces::WorldSpace);
		const float R = Segments[I].RadiusCm * ModelScale;
		const FVector Along = Q - P;
		C->SetCapsuleSize(R, (float)(0.5 * Along.Size()) + R);
		C->SetWorldLocationAndRotation(0.5 * (P + Q), Along.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromZ(Along).ToQuat());
	}
}

void AEFPBoss::HandleHeadBroken(AEFPDamageableBody* B)
{
	if (bHeadLost) return;
	bHeadLost = true;
	HeadLostAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	LosePart(PartHead);
}

void AEFPBoss::HandleWeaponBroken(AEFPDamageableBody* B)
{
	if (bWeaponLost) return;
	bWeaponLost = true;
	WeaponLostAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// No club to guard with any more (no collision, no phase bar).
	if (AEFPBossClub* K = Club.Get()) K->Retire();
	LosePart(PartWeapon);
}

void AEFPBoss::LosePart(EPart P)
{
	// The part is gone with the blow, its aura with it; the body jolts back (away from the front, where the blows
	// come from).
	FPart& Part = Parts[P];
	if (Part.Mesh) Part.Mesh->SetVisibility(false);
	for (USkeletalMeshComponent* Shell : Part.Shells) if (Shell) Shell->SetVisibility(false);
	HitAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	HitDirCS = FVector(0.0, -1.0, 0.0);
	UE_LOG(LogTemp, Log, TEXT("EFP boss: lost its %s"), P == PartHead ? TEXT("head") : TEXT("weapon"));
	// Without a weak points' model to take apart (the meshes missing), the head alone still brings it down.
	const bool bBoth = bHeadLost && (bWeaponLost || !Weapon.IsValid());
	if (!bBoth || bDown) return;
	// Both gone: it goes down on its back.
	bDown = true;
	DownAt = HitAt;
	// (not the golem's fall on its back any more: UpdateDying plays the model's own death)
	UE_LOG(LogTemp, Log, TEXT("EFP boss: both its weak points broken, it goes down"));
	if (AEFPBossClub* K = Club.Get()) K->Retire();
	for (UCapsuleComponent* C : Colliders) if (C) C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
