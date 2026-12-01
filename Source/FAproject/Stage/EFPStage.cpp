#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPDebrisPool.h"
#include "Destruction/EFPBoss.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Core/EFPSound.h"
#include "Core/EFPTimeSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"

AEFPStage::AEFPStage()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Anchor"));
	// The structure's anchor never moves, and the backdrop pieces hung on it are static: a movable anchor can't hold
	// static children (each attach was refused, with a warning, every stage build).
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AEFPStage::BeginPlay()
{
	Super::BeginPlay();
	if (BuildOnBeginPlay >= 0) BuildStage(BuildOnBeginPlay);
}

FVector AEFPStage::SpecToWorld(const FVector& UnityM) const
{
	return GetActorTransform().TransformPosition(EFP::ToUE(UnityM));
}

bool AEFPStage::TurnsToFace() const
{
	const FEFPStageDef* S = GetStageDef();
	return S && S->bFacesSortie;
}

FVector AEFPStage::FacingToSpec(const FVector& P) const
{
	// Turned about the spec's up (Y) so that the default front (-Z, the doc's 0°) points at the doc bearing: 90° is +X.
	const float A = FMath::DegreesToRadians(FacingDeg);
	const float C = FMath::Cos(A), S = FMath::Sin(A);
	return FVector(P.X * C - P.Z * S, P.Y, P.X * S + P.Z * C);
}

void AEFPStage::SetFacing(float DocBearingDeg)
{
	FacingDeg = FMath::UnwindDegrees(DocBearingDeg);
	if (FacingParts.Num() == 0) return;
	// The spec's turn by β about its up is the Unreal yaw -β (Unreal X = spec z, Y = spec x).
	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(-FacingDeg));
	for (const FFacingPart& P : FacingParts)
	{
		const FVector At = FacingToSpec(P.BaseCenter);
		if (USceneComponent* Comp = P.Comp.Get())
		{
			Comp->SetRelativeLocationAndRotation(EFP::ToUE(At), Yaw);
			continue;
		}
		AActor* A = P.Actor.Get();
		const AEFPDamageableBody* Body = Cast<AEFPDamageableBody>(A);
		if (!A || (Body && Body->IsBroken())) continue;
		const FQuat Turned = GetActorQuat() * Yaw;
		if (AEFPBlock* B = Cast<AEFPBlock>(A); B && B->IsMover())
		{
			// A plate keeps sliding on its timing, along its turned axis round its turned middle.
			B->SetActorRotation(Turned, ETeleportType::TeleportPhysics);
			B->SetMoverFrame(SpecToWorld(At), GetActorQuat().RotateVector(EFP::ToUE(FacingToSpec(P.BaseAxis))));
		}
		else A->SetActorLocationAndRotation(SpecToWorld(At), Turned, false, nullptr, ETeleportType::TeleportPhysics);
	}
	// A boss model's head and club go with it now, not on its next tick (what aims at the head right after the turn).
	if (IsValid(Boss)) Boss->PlaceParts();
}

void AEFPStage::TurnToward(float DocBearingDeg, float Dt, float RateDegPerSec)
{
	const float Delta = FMath::FindDeltaAngleDegrees(FacingDeg, DocBearingDeg);
	if (FMath::Abs(Delta) < 1e-3f) return;
	const float Step = FMath::Clamp(Delta, -RateDegPerSec * Dt, RateDegPerSec * Dt);
	SetFacing(FacingDeg + Step);
}

const FEFPStageDef* AEFPStage::GetStageDef() const
{
	return StageIndex >= 0 && StageIndex < EFPStages::Num() ? &EFPStages::Get(StageIndex) : nullptr;
}

void AEFPStage::ClearStage()
{
	for (AEFPDamageableBody* B : Bodies)
		if (IsValid(B)) B->Destroy();
	Bodies.Reset();
	for (UPrimitiveComponent* C : SceneryComps)
		if (IsValid(C)) C->DestroyComponent();
	SceneryComps.Reset();
	if (IsValid(Boss)) Boss->Destroy();
	Boss = nullptr;
	if (Debris) Debris->Clear();
	StageIndex = -1;
	bAnyDamage = false;
	FacingParts.Reset();
	FacingDeg = 0.f;
}

void AEFPStage::BuildStage(int32 Index)
{
	ClearStage();
	UWorld* World = GetWorld();
	if (!World || Index < 0 || Index >= EFPStages::Num()) return;
	StageIndex = Index;
	const FEFPStageDef& S = EFPStages::Get(Index);

	if (!Debris)
	{
		FActorSpawnParameters P;
		P.Owner = this;
		Debris = World->SpawnActor<AEFPDebrisPool>(GetActorLocation(), FRotator::ZeroRotator, P);
	}

	BuildBackdrop(S);
	if (S.bZone) PaintZone(S);
	// A structure that turns to face the sortie (1-5): its statics are movable, and everything of it is remembered
	// with where the stage data has it, to be turned about the anchor (SetFacing).
	const bool bTurns = S.bFacesSortie;
	for (const FEFPStaticDef& D : S.Statics)
	{
		UStaticMeshComponent* C = AddBox(D.Name, D.Center, D.Size, D.Color, D.bCollision, true, nullptr, bTurns);
		if (bTurns) FacingParts.Add({ C, nullptr, D.Center, FVector::ZeroVector });
	}

	const FQuat Rot = GetActorQuat();
	// A boss model's own parts: its club and the weak points on it (the boss places them, not the facing turn).
	AEFPBossClub* BossClub = nullptr;
	AEFPTarget* BossHead = nullptr;
	AEFPTarget* BossWeapon = nullptr;
	for (const FEFPBlockDef& D : S.Blocks)
	{
		// The spawn transform's scale is what FinishSpawning applies, so it carries the block's size.
		const FTransform Xf(Rot, SpecToWorld(D.Center), EFP::SizeToScale(D.Size));
		AEFPBlock* B = World->SpawnActorDeferred<AEFPBlock>(D.bBossClub ? AEFPBossClub::StaticClass() : AEFPBlock::StaticClass(), Xf, this);
		B->Init(D.Material, D.Size);
		B->SetKeyMark(D.bKey);
		// (what stands under and on it, for the island's timber framing, and what hangs on it)
		B->SetFraming(EFPStages::Framing(S, (int32)(&D - S.Blocks.GetData())), D.Dress);
		if (D.bMover)
		{
			B->SetMover(Rot.RotateVector(EFP::ToUE(D.MoverAxis).GetSafeNormal()), D.MoverAmplitude, D.MoverPeriod, D.MoverPhase);
			B->SetMoverLabel(D.MoverLabel);
		}
		B->Bind(this);
		B->FinishSpawning(Xf);
#if WITH_EDITOR
		B->SetActorLabel(D.Name);
#endif
		Track(B);
		if (D.bBossClub) BossClub = Cast<AEFPBossClub>(B);
		else if (bTurns) FacingParts.Add({ nullptr, B, D.Center, D.MoverAxis });
	}
	for (const FEFPTargetDef& D : S.Targets)
	{
		const FVector At = D.Kind == ETargetKind::WeakPoint ? D.Position
			: D.Position + FVector(0, AEFPTarget::CenterHeightM(D.Kind), 0);
		const FTransform Xf(Rot, SpecToWorld(At));
		AEFPTarget* T = World->SpawnActorDeferred<AEFPTarget>(AEFPTarget::StaticClass(), Xf, this);
		T->Bind(this); // (first: the region picks the crew)
		T->Init(D.Kind, D.Radius, S.Targets.IndexOfByPredicate([&D](const FEFPTargetDef& X) { return &X == &D; }));
		T->SetHitsToBreak(D.Hits);
		// (a boss's parts break on one whole blow, as its head did on two: nothing light, nothing chipped off)
		T->SetCountsBlows(D.bOnBoss || D.bBossWeapon);
		T->FinishSpawning(Xf);
		if (D.bBossWeapon) BossWeapon = T;
		else if (D.bOnBoss) BossHead = T;
		else if (bTurns) FacingParts.Add({ nullptr, T, At, FVector::ZeroVector });
#if WITH_EDITOR
		T->SetActorLabel(D.Name);
#endif
		T->OnBonusKill.AddWeakLambda(this, [this](AEFPTarget* X) { OnBonusKill.Broadcast(X); });
		T->OnRingOut.AddWeakLambda(this, [this](AEFPTarget* X) { OnRingOut.Broadcast(X); });
		T->OnWeakHit.AddWeakLambda(this, [this](AEFPTarget* X) { OnWeakPointHit.Broadcast(X); });
		Track(T);
	}
	for (const FEFPExplosiveDef& D : S.Explosives)
	{
		const FTransform Xf(Rot, SpecToWorld(D.Center));
		AEFPExplosive* E = World->SpawnActorDeferred<AEFPExplosive>(AEFPExplosive::StaticClass(), Xf, this);
		E->Bind(this);
		E->FinishSpawning(Xf);
#if WITH_EDITOR
		E->SetActorLabel(D.Name);
#endif
		E->OnExploded.AddWeakLambda(this, [this](AEFPExplosive* X) { OnExplosion.Broadcast(X); });
		Track(E);
	}
	// The boss model (1-5's Demon Bull): it stands at BossAt facing the front, carries its head and swings its club;
	// it turns with the structure (the head and club with it).
	if (S.Boss != EEFPBossModel::None)
	{
		FActorSpawnParameters P;
		P.Owner = this;
		// (the Blueprint is where its weak points' look is edited; without it, the class as it is in code)
		UClass* BossClass = LoadClass<AEFPBoss>(nullptr, TEXT("/Game/EFP/Boss/BP_EFP_DemonBull.BP_EFP_DemonBull_C"));
		Boss = World->SpawnActor<AEFPBoss>(BossClass ? BossClass : AEFPBoss::StaticClass(), SpecToWorld(S.BossAt), Rot.Rotator(), P);
		if (Boss)
		{
#if WITH_EDITOR
			Boss->SetActorLabel(TEXT("Boss"));
#endif
			Boss->Setup(this, S.Boss, BossHead, BossWeapon, BossClub);
			if (bTurns) FacingParts.Add({ nullptr, Boss, S.BossAt, FVector::ZeroVector });
		}
	}
}

void AEFPStage::AdoptBody(AEFPDamageableBody* B)
{
	if (!B) return;
	B->Bind(this);
	Track(B);
}

void AEFPStage::Track(AEFPDamageableBody* B)
{
	Bodies.Add(B);
	B->OnBroken.AddUObject(this, &AEFPStage::HandleBroken);
}

void AEFPStage::HandleBroken(AEFPDamageableBody* B)
{
	bAnyDamage = true;
	SoundBreak(B);
	if (AEFPTarget* T = Cast<AEFPTarget>(B)) OnTargetKilled.Broadcast(T);
	else if (AEFPBlock* K = Cast<AEFPBlock>(B)) OnBlockBroken.Broadcast(K);
}

void AEFPStage::SoundBreak(const AEFPDamageableBody* B)
{
	// The sound of it (2026-11-25, docs/타격감보고서.md 2순위): presentation only, nothing here touches a body.
	const FEFPTuning& T = FEFPTuning::Get();
	if (B->IsA<AEFPTarget>())
	{
		// A chain climbs (2026-11-26): each kill soon after the one before sounds a step higher.
		const double KillAt = GetWorld()->GetRealTimeSeconds();
		KillChain = KillAt - LastKillAt <= T.KillChainWindow ? FMath::Min(KillChain + 1, T.KillChainMax) : 0;
		LastKillAt = KillAt;
		EFPSound::Play(this, EEFPSfx::Kill, T.KillVolume, 1.f + T.KillChainPitch * KillChain);
		return;
	}
	if (B->IsA<AEFPExplosive>())
	{
		EFPSound::Play(this, EEFPSfx::Blast, T.BlastVolume);
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->Rumble(0.7f, 0.3f);
		return;
	}
	const AEFPBlock* K = Cast<AEFPBlock>(B);
	if (!K) return;
	const int32 M = FMath::Clamp((int32)K->GetMaterialKind(), 0, 2);
	static const EEFPSfx BySfx[3] = { EEFPSfx::BreakGlass, EEFPSfx::BreakWood, EEFPSfx::BreakStone };
	EFPSound::Play(this, BySfx[M], T.BreakVolume[M], T.BreakPitch[M] * FMath::FRandRange(0.92f, 1.08f));

	// Many coming down at once: one low rumble of debris under it all.
	const double Now = GetWorld()->GetRealTimeSeconds();
	RecentBreaks.RemoveAll([&](double At) { return Now - At > T.CollapseWindow; });
	RecentBreaks.Add(Now);
	if (RecentBreaks.Num() >= T.CollapseBreaks && Now - LastCollapse >= T.CollapseEvery)
	{
		LastCollapse = Now;
		CollapseCount++;
		EFPSound::Play(this, EEFPSfx::Collapse, T.CollapseVolume, T.CollapsePitch);
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->Rumble(0.3f, 0.6f);
	}
}

int32 AEFPStage::RemainingTargets() const
{
	int32 N = 0;
	for (const AEFPDamageableBody* B : Bodies)
		if (IsValid(B) && !B->IsBroken() && B->IsA<AEFPTarget>()) N++;
	return N;
}

int32 AEFPStage::CountDamaged() const
{
	int32 N = 0;
	for (const AEFPDamageableBody* B : Bodies)
		if (IsValid(B) && B->GetDurability() < B->GetMaxDurability() - 1e-4f) N++;
	return N;
}

bool AEFPStage::AllBodiesSlow(float SpeedMS) const
{
	for (const AEFPDamageableBody* B : Bodies)
	{
		if (!IsValid(B) || B->IsBroken()) continue;
		const UPrimitiveComponent* C = B->GetBody();
		if (!C || !C->IsSimulatingPhysics()) continue;
		if (C->GetPhysicsLinearVelocity().Size() / EFP::M >= SpeedMS) return false;
	}
	return true;
}

FBox2D AEFPStage::ZoneBounds(const FEFPStageDef& S)
{
	// Spec (x, z) extent of everything in the stage, plus the painted margin.
	FBox2D B(ForceInit);
	auto Add = [&B](const FVector& C, float HalfX, float HalfZ)
	{
		B += FVector2D(C.X - HalfX, C.Z - HalfZ);
		B += FVector2D(C.X + HalfX, C.Z + HalfZ);
	};
	for (const FEFPBlockDef& D : S.Blocks) Add(D.Center, D.Size.X * 0.5f, D.Size.Z * 0.5f);
	for (const FEFPTargetDef& D : S.Targets)
	{
		const float R = D.Kind == ETargetKind::WeakPoint ? D.Radius : 0.5f * AEFPTarget::SizeMultiplier(D.Kind);
		Add(D.Position, R, R);
	}
	for (const FEFPExplosiveDef& D : S.Explosives) Add(D.Center, 0.5f, 0.5f);
	if (!B.bIsValid) return B;
	B = B.ExpandBy(ZoneMarginM);
	// On the quay the paint stops inside the water's edge lines (0.3 m): at the quay edge, or a pier's sides and end.
	if (S.Region >= 2)
	{
		const float Line = 0.3f;
		if (S.PierHalfWidth > 0.f)
		{
			B.Min.X = FMath::Max(B.Min.X, Line - S.PierHalfWidth); B.Max.X = FMath::Min(B.Max.X, S.PierHalfWidth - Line);
			B.Max.Y = FMath::Min(B.Max.Y, S.PierEndZ - Line);
		}
		else B.Max.Y = FMath::Min(B.Max.Y, S.QuayEdgeZ - Line);
	}
	return B;
}

void AEFPStage::PaintZone(const FEFPStageDef& S)
{
	// A work zone painted on the ground round the structure (2026-11-18): a slightly darker pad and a yellow border,
	// flat and without collision. It frames what the player is meant to hit; everything outside is scenery. On the
	// island the pad is packed, darker sand.
	const FBox2D B = ZoneBounds(S);
	if (!B.bIsValid) return;
	const FVector2D C = B.GetCenter(), Sz = B.GetSize();
	const float W = 0.35f; // border width
	const FLinearColor Pad = S.Region <= 1 ? FLinearColor(0.36f, 0.3f, 0.22f) : FLinearColor(0.4f, 0.41f, 0.43f);
	// (golden like the posts' tape, EFPBlock::AddKeyBand; a touch more saturated so it still frames the zone on the sand)
	const FLinearColor Paint(0.82f, 0.5f, 0.06f);
	// Pad 0..6 mm over the quay top, paint 6..12 mm (above the pad, so neither fights it).
	AddBox(TEXT("Zone_Pad"), FVector(C.X, 0.003f, C.Y), FVector(Sz.X, 0.006f, Sz.Y), Pad, false);
	const float PY = 0.009f, PH = 0.006f;
	AddBox(TEXT("Zone_Line_Front"), FVector(C.X, PY, B.Min.Y + W * 0.5f), FVector(Sz.X, PH, W), Paint, false);
	AddBox(TEXT("Zone_Line_Back"), FVector(C.X, PY, B.Max.Y - W * 0.5f), FVector(Sz.X, PH, W), Paint, false);
	AddBox(TEXT("Zone_Line_Left"), FVector(B.Min.X + W * 0.5f, PY, C.Y), FVector(W, PH, Sz.Y - 2.f * W), Paint, false);
	AddBox(TEXT("Zone_Line_Right"), FVector(B.Max.X - W * 0.5f, PY, C.Y), FVector(W, PH, Sz.Y - 2.f * W), Paint, false);

	// The border shines (2026-11-26, the user: the yellow square should glow so it shows from far away, "vfx로 처리").
	// On each painted line stands a curtain of light, brightest at the paint and gone ZoneGlowHeight up, breathing,
	// with thin bands of light climbing it (M_EFP_ZoneGlow, Tools/Env/make_zone_glow.py: additive, unlit, drawn after
	// the anime look); over the paint lies a flat glow, and a fainter halo either side of it, for the view from
	// above. No collision, no shadow, nothing for a kick or the aim to meet: light only.
	const FEFPTuning& T = FEFPTuning::Get();
	UMaterialInterface* Glow = T.ZoneGlowIntensity > 0.f
		? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_ZoneGlow.M_EFP_ZoneGlow")) : nullptr;
	if (!Glow) return;
	const FLinearColor Light(1.f, 0.62f, 0.08f);
	auto Shine = [&](const TCHAR* Name, const FVector& At, const FVector& Size, float Intensity, float HeightM)
	{
		UStaticMeshComponent* G = AddBox(Name, At, Size, Light, false);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Glow, this);
		M->SetVectorParameterValue(TEXT("Color"), Light);
		M->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		M->SetScalarParameterValue(TEXT("BaseZ"), (float)GetActorLocation().Z);
		M->SetScalarParameterValue(TEXT("Height"), HeightM * (float)EFP::M);
		G->SetMaterial(0, M);
		G->SetCastShadow(false);
		G->SetAffectDynamicIndirectLighting(false); // (Lumen has no business with it: toon-look gotcha)
		G->SetAffectDistanceFieldLighting(false);
	};
	struct FSide { const TCHAR* Name; FVector2D At; bool bAlongX; float Len; };
	const FSide Sides[] = {
		{ TEXT("Front"), FVector2D(C.X, B.Min.Y + W * 0.5f), true, (float)Sz.X }, { TEXT("Back"), FVector2D(C.X, B.Max.Y - W * 0.5f), true, (float)Sz.X },
		{ TEXT("Left"), FVector2D(B.Min.X + W * 0.5f, C.Y), false, (float)Sz.Y }, { TEXT("Right"), FVector2D(B.Max.X - W * 0.5f, C.Y), false, (float)Sz.Y },
	};
	const float H = FMath::Max(0.2f, T.ZoneGlowHeight), Halo = FMath::Max(0.f, T.ZoneGlowHalo), NoFade = 1.0e6f;
	for (const FSide& S2 : Sides)
	{
		auto Box = [&](float Across, float Up) { return S2.bAlongX ? FVector(S2.Len, Up, Across) : FVector(Across, Up, S2.Len); };
		// (the curtain a little thinner than the line, so its two faces stand inside the paint's width)
		Shine(*FString::Printf(TEXT("ZoneGlow_Curtain_%s"), S2.Name), FVector(S2.At.X, PY + PH + H * 0.5f, S2.At.Y), Box(W * 0.5f, H), T.ZoneGlowIntensity, H);
		Shine(*FString::Printf(TEXT("ZoneGlow_Line_%s"), S2.Name), FVector(S2.At.X, PY + PH + 0.004f, S2.At.Y), Box(W, 0.004f), T.ZoneGlowFlat, NoFade);
		if (Halo > 0.f)
			Shine(*FString::Printf(TEXT("ZoneGlow_Halo_%s"), S2.Name), FVector(S2.At.X, PY + PH + 0.01f, S2.At.Y), Box(W + 2.f * Halo, 0.004f), T.ZoneGlowFlat * 0.3f, NoFade);
	}
}

// ----- Backdrop (spec: 지역 배경). Sea always; region 1 the island, region 2 the harbour. -----

UStaticMeshComponent* AEFPStage::AddBox(const FString& Name, const FVector& CenterM, const FVector& SizeM,
	const FLinearColor& Color, bool bCollision, bool bVisible, UStaticMesh* Mesh, bool bMovable)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *Name);
	C->SetStaticMesh(Mesh ? Mesh : EFPAssets::Cube()); // (before it is made static: a static one can't change mesh)
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocation(EFP::ToUE(CenterM));
	C->SetRelativeScale3D(EFP::SizeToScale(SizeM));
	// (movable only for a structure that turns to face the sortie; a movable child of the static anchor is allowed)
	C->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	if (bCollision) EFPCollision::SetupGround(C);
	else C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetVisibility(bVisible);
	C->SetHiddenInGame(!bVisible);
	C->RegisterComponent();
	EFPAssets::Tint(C, Color);
	SceneryComps.Add(C);
	return C;
}

UStaticMeshComponent* AEFPStage::AddCylinder(const FString& Name, const FVector& CenterM, float DiameterM, float HeightM,
	const FLinearColor& Color, bool bCollision)
{
	return AddBox(Name, CenterM, FVector(DiameterM, HeightM, DiameterM), Color, bCollision, true, EFPAssets::Cylinder());
}

void AEFPStage::BuildBackdrop(const FEFPStageDef& S)
{
	const FLinearColor Sea(0.05f, 0.25f, 0.4f);

	// Sea: 20 x 20 km out to the horizon, top at y -2, Ground; open-sea water (Tools/Env/make_ocean_material.py), the
	// flat colour if that material is missing.
	UStaticMeshComponent* SeaBox = AddBox(TEXT("Sea"), FVector(0, -7, 0), FVector(20000, 10, 20000), Sea, true);
	if (UMaterialInterface* Ocean = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_Ocean.M_EFP_Ocean")))
		SeaBox->SetMaterial(0, Ocean);

	// Region 1 is a desert island again (2026-11-18, the user: "지역 1 항구 대체"); region 2 the harbour.
	if (S.Region <= 1) BuildIsland();
	else BuildHarbour(S);
}

void AEFPStage::BuildHarbour(const FEFPStageDef& S)
{
	// Only the quays, the pier and the edge lines, all of it ground (2026-11-21): the container stacks, warehouse and
	// gantry were boxes made without art and read like things to hit, so they are gone - scenery comes back only as
	// real art that plainly reads as scenery (spec 지역 배경). Nothing here is red or yellow (red is the drums', gold
	// the supports' to kick), and the decor gas tanks are long gone (a tank is always a drum that goes off).
	const FLinearColor Concrete(0.6f, 0.6f, 0.58f), EdgePaint(0.86f, 0.87f, 0.85f);

	// Front quay, top 0, 6 thick, from its water edge (z 4.5 by default) 34.5 m back; water from the edge to z 30;
	// far quay z 30..70. A pier (2-3) runs out from the edge into the water.
	const float FrontEdge = S.QuayEdgeZ, Back = FrontEdge - 34.5f;
	AddBox(TEXT("Quay_Front"), FVector(0, -3, (FrontEdge + Back) * 0.5f), FVector(120, 6, FrontEdge - Back), Concrete, true);
	AddBox(TEXT("Quay_Far"), FVector(0, -3, 50), FVector(120, 6, 40), Concrete, true);
	// A painted line on the water edges only (no kerb, so pushed bodies go over).
	const float Line = 0.3f, LineY = 0.005f, LineH = 0.01f;
	const float HW = S.PierHalfWidth;
	if (HW > 0.f)
	{
		const float PierLen = S.PierEndZ - FrontEdge;
		AddBox(TEXT("Quay_Pier"), FVector(0, -3, (FrontEdge + S.PierEndZ) * 0.5f), FVector(2.f * HW, 6, PierLen), Concrete, true);
		for (const float Sign : { -1.f, 1.f })
		{
			AddBox(FString::Printf(TEXT("Quay_Edge_Line_%s"), Sign < 0 ? TEXT("L") : TEXT("R")),
				FVector(Sign * (HW + 60.f) * 0.5f, LineY, FrontEdge - Line * 0.5f), FVector(60.f - HW, LineH, Line), EdgePaint, false);
			AddBox(FString::Printf(TEXT("Pier_Edge_Line_%s"), Sign < 0 ? TEXT("L") : TEXT("R")),
				FVector(Sign * (HW - Line * 0.5f), LineY, (FrontEdge + S.PierEndZ) * 0.5f), FVector(Line, LineH, PierLen), EdgePaint, false);
		}
		AddBox(TEXT("Pier_Edge_Line_End"), FVector(0, LineY, S.PierEndZ - Line * 0.5f), FVector(2.f * HW, LineH, Line), EdgePaint, false);
	}
	else
		AddBox(TEXT("Quay_Edge_Line"), FVector(0, LineY, FrontEdge - Line * 0.5f), FVector(120, LineH, Line), EdgePaint, false);
}

// ----- The desert island (region 1) -----

namespace
{
	/** How far the beach reaches out at this bearing, as a share of the usual: the coast wobbles. */
	float CoastStretch(float Theta)
	{
		return 1.f + 0.35f * FMath::Sin(3.f * Theta + 0.7f) + 0.2f * FMath::Sin(5.f * Theta + 2.1f);
	}

	/** Beach height (spec y, m) D metres (stretch-scaled) beyond the flat: easing off the flat, then 1 in 5. */
	float BeachHeightM(float D)
	{
		if (D <= 0.f) return 0.f;
		const float H = D < 5.f ? -0.02f * D * D : -0.5f - 0.2f * (D - 5.f);
		return FMath::Max(H, -7.5f);
	}

	const TCHAR* const Palm = TEXT("/Game/Cabin_Lake/Meshes/Plants/SM_palm_tree_01.SM_palm_tree_01");
	const TCHAR* const RockA = TEXT("/Game/Cabin_Lake/Meshes/rocks/SM_rock_01.SM_rock_01");
	const TCHAR* const RockB = TEXT("/Game/Cabin_Lake/Meshes/rocks/SM_rock_02.SM_rock_02");
	const TCHAR* const Bushes[] = {
		TEXT("/Game/Cabin_Lake/Meshes/Plants/SM_plants_02.SM_plants_02"),
		TEXT("/Game/Cabin_Lake/Meshes/Plants/SM_plants_03.SM_plants_03"),
		TEXT("/Game/Cabin_Lake/Meshes/Plants/SM_plants_07.SM_plants_07"),
		TEXT("/Game/Cabin_Lake/Meshes/Plants/SM_plants_01.SM_plants_01"),
	};
}

float AEFPStage::IslandHeightM(float XM, float ZM)
{
	const float R = FMath::Sqrt(XM * XM + ZM * ZM);
	if (R <= IslandFlatM) return 0.f;
	return BeachHeightM((R - IslandFlatM) / CoastStretch(FMath::Atan2(ZM, XM)));
}

UStaticMeshComponent* AEFPStage::AddProp(const FString& Name, UStaticMesh* Mesh, float XM, float ZM, float YawDeg, float Scale,
	float SinkM, float TiltDeg)
{
	if (!Mesh) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *Name);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	// Its bottom on the ground there (less the sink), leaning TiltDeg.
	const float Ground = IslandHeightM(XM, ZM) - SinkM;
	const double Bottom = Mesh->GetBoundingBox().Min.Z * Scale;
	C->SetRelativeLocation(EFP::ToUE(FVector(XM, Ground, ZM)) - FVector(0, 0, Bottom));
	C->SetRelativeRotation(FRotator(TiltDeg, YawDeg, 0.f));
	C->SetRelativeScale3D(FVector(Scale));
	C->SetMobility(EComponentMobility::Static);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->RegisterComponent();
	SceneryComps.Add(C);
	return C;
}

void AEFPStage::BuildIsland()
{
	// A sand island (2026-11-18): flat within 30 m of the structure (everything of every region-1 stage stands within
	// 19 m, the kaiju included), then a beach easing into the sea, its coast wobbling between about 5 and 19 m
	// further out. Pushed off the flat, a body slides down the sand into the water: below y -1 it's a ring-out.
	// One procedural mesh, colliding as Ground (complex as simple), sand from the Pirate Stilt Village Island pack
	// laid in world space (M_EFP_Sand, Tools/Env/make_island_kit.py), wet toward the waterline (vertex red).
	const int32 Seg = 128;
	const float FlatRings[] = { 10.f, 20.f, 26.f, IslandFlatM };
	const float BeachRings[] = { 1.f, 2.f, 3.5f, 5.f, 7.f, 9.5f, 12.5f, 16.f, 21.f, 28.f, 38.f };
	TArray<FVector> V, N;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	TArray<int32> T;
	auto AddVert = [&](float X, float Y, float Z)
	{
		const FVector P = EFP::ToUE(FVector(X, Y, Z));
		V.Add(P);
		UV.Add(FVector2D(P.X, P.Y) / 300.0);
		const float Wet = FMath::Clamp((-Y - 0.3f) / 1.4f, 0.f, 1.f);
		Col.Add(FLinearColor(Wet, 0.f, 0.f, 1.f));
	};
	AddVert(0.f, 0.f, 0.f); // centre
	int32 Rings = 0;
	auto AddRing = [&](float FlatR, float D)
	{
		for (int32 J = 0; J < Seg; J++)
		{
			const float Theta = UE_TWO_PI * J / Seg;
			const float R = D > 0.f ? IslandFlatM + D * CoastStretch(Theta) : FlatR;
			AddVert(R * FMath::Cos(Theta), BeachHeightM(D), R * FMath::Sin(Theta));
		}
		Rings++;
	};
	for (const float R : FlatRings) AddRing(R, 0.f);
	for (const float D : BeachRings) AddRing(0.f, D);

	// Triangles facing up: Unreal draws a triangle's front where cross(c - a, b - a) points (its axes are left-handed)
	auto Tri = [&](int32 A, int32 B, int32 C)
	{
		if (FVector::CrossProduct(V[C] - V[A], V[B] - V[A]).Z < 0.0) Swap(B, C);
		T.Add(A); T.Add(B); T.Add(C);
	};
	auto Ring = [Seg](int32 K, int32 J) { return 1 + K * Seg + (J % Seg); };
	for (int32 J = 0; J < Seg; J++) Tri(0, Ring(0, J), Ring(0, J + 1));
	for (int32 K = 0; K + 1 < Rings; K++)
		for (int32 J = 0; J < Seg; J++)
		{
			Tri(Ring(K, J), Ring(K + 1, J), Ring(K + 1, J + 1));
			Tri(Ring(K, J), Ring(K + 1, J + 1), Ring(K, J + 1));
		}

	// Smooth normals from the faces round each vertex; tangents along world X (the sand's U).
	N.Init(FVector::ZeroVector, V.Num());
	for (int32 I = 0; I < T.Num(); I += 3)
	{
		const FVector F = FVector::CrossProduct(V[T[I + 2]] - V[T[I]], V[T[I + 1]] - V[T[I]]);
		N[T[I]] += F; N[T[I + 1]] += F; N[T[I + 2]] += F;
	}
	for (int32 I = 0; I < V.Num(); I++)
	{
		N[I] = N[I].GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		Tan.Add(FProcMeshTangent((FVector::XAxisVector - N[I] * N[I].X).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector), false));
	}

	UProceduralMeshComponent* Island = NewObject<UProceduralMeshComponent>(this, TEXT("Island"));
	Island->SetupAttachment(RootComponent);
	Island->bUseComplexAsSimpleCollision = true;
	Island->CreateMeshSection_LinearColor(0, V, T, N, UV, Col, Tan, true);
	EFPCollision::SetupGround(Island);
	Island->RegisterComponent();
	if (UMaterialInterface* Sand = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_Sand.M_EFP_Sand")))
		Island->SetMaterial(0, Sand);
	else if (UMaterialInterface* M = EFPAssets::BaseMaterial())
	{
		UMaterialInstanceDynamic* Tinted = UMaterialInstanceDynamic::Create(M, this);
		Tinted->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.76f, 0.66f, 0.47f));
		Island->SetMaterial(0, Tinted);
	}
	SceneryComps.Add(Island);

	// Scenery, none of it colliding (it never stops a body or the trooper, and the aim ray goes through): palms round
	// the edge of the flat, 30..34 m out (well clear of every work zone and of the close-up cameras), rocks at the
	// waterline, bushes at the palms' feet and a few on the sand.
	struct FPalmAt { float X, Z, Yaw, Scale, Tilt; };
	const FPalmAt Palms[] = {
		{ -29, 7, 20, 1.f, 6 }, { -32, -11, 140, 0.85f, 4 }, { -23, -25, 75, 1.1f, 7 }, { -7, -32, 200, 0.9f, 3 },
		{ 13, -30, 310, 1.05f, 6 }, { 28, -18, 35, 0.8f, 5 }, { 32, 4, 250, 1.f, 8 }, { 26, 23, 120, 0.9f, 4 },
		{ 10, 31, 330, 1.15f, 6 }, { -13, 30, 60, 0.95f, 5 }, { -29, 22, 180, 1.05f, 7 },
	};
	UStaticMesh* PalmMesh = LoadObject<UStaticMesh>(nullptr, Palm);
	UStaticMesh* BushMeshes[UE_ARRAY_COUNT(Bushes)];
	for (int32 I = 0; I < UE_ARRAY_COUNT(Bushes); I++) BushMeshes[I] = LoadObject<UStaticMesh>(nullptr, Bushes[I]);
	int32 Count = 0;
	for (const FPalmAt& P : Palms)
	{
		AddProp(FString::Printf(TEXT("Palm_%d"), Count + 1), PalmMesh, P.X, P.Z, P.Yaw, P.Scale, 0.1f, P.Tilt);
		AddProp(FString::Printf(TEXT("Bush_Palm_%d"), Count + 1), BushMeshes[Count % 3], P.X + 1.8f, P.Z + 1.2f, P.Yaw * 2.f,
			1.f + 0.1f * (Count % 4), 0.05f);
		Count++;
	}
	struct FRockAt { float X, Z, Yaw, Scale, Sink; bool bBoulder; };
	const FRockAt Rocks[] = {
		{ -37, -3, 30, 1.3f, 0.4f, false }, { 16, -36, 110, 1.f, 0.6f, true }, { 36, -14, 200, 1.5f, 0.5f, false },
		{ -9, 38, 300, 1.2f, 0.8f, true }, { 31, 26, 60, 0.9f, 0.3f, false }, { -27, -29, 160, 1.1f, 0.7f, true },
		{ -34, 17, 250, 0.8f, 0.3f, false },
	};
	UStaticMesh* RockMeshes[2] = { LoadObject<UStaticMesh>(nullptr, RockA), LoadObject<UStaticMesh>(nullptr, RockB) };
	Count = 0;
	for (const FRockAt& R : Rocks)
		AddProp(FString::Printf(TEXT("Rock_%d"), ++Count), RockMeshes[R.bBoulder ? 1 : 0], R.X, R.Z, R.Yaw, R.Scale, R.Sink);
	const FVector2D Scattered[] = { { -18, 4 }, { 16, -10 }, { 5, -19 }, { -9, 17 }, { 19, 12 }, { -15, -14 } };
	Count = 0;
	for (const FVector2D& B : Scattered)
	{
		AddProp(FString::Printf(TEXT("Bush_%d"), Count + 1), BushMeshes[(Count + 1) % UE_ARRAY_COUNT(Bushes)], B.X, B.Y,
			47.f * Count, 0.8f + 0.15f * (Count % 3), 0.05f);
		Count++;
	}
}
