#include "Player/EFPKickComponent.h"
#include "Destruction/EFPDamageableBody.h"
#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPAreaDamage.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTuning.h"
#include "Core/EFPWeaponStats.h"
#include "Core/EFPSound.h"
#include "Core/EFPTypes.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

int32 UEFPKickComponent::ContactCount = 0;

void UEFPKickComponent::Begin(const FVector& CenterUE, const FVector& Dir, float InPower, EGaugeGrade InGrade)
{
	bActive = true;
	Grade = InGrade;
	Center = StartCenter = CenterUE;
	Direction = Dir.GetSafeNormal();
	Power = InitialPower = InPower;
	Elapsed = 0.f;
	Hitstops = 0;
	ShakenAt = -1.f;
	HitBlasts = 0;
	ContactStamp = -1.0;
	bContacted = false;
	bBlasted = false;
	bWhiffed = false;
	bStoppedByBody = false;
	BodiesDestroyed = 0;
	BodiesShoved = 0;
	Processed.Reset();
}

bool UEFPKickComponent::Step(float Dt)
{
	if (!bActive) return false;
	const FEFPTuning& T = FEFPTuning::Get();
	UWorld* World = GetWorld();
	Elapsed += Dt;
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(FEFPWeaponStats::Of(GetOwner()).KickRadius * EFP::M);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, EFPCollision::Solid(), Sphere);
	for (const FOverlapResult& O : Overlaps)
		if (Resolve(O.GetComponent(), Center)) { End(); return true; }

	const double Travel = T.KickSpeed * EFP::M * Dt;
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, Center, Center + Direction * Travel, FQuat::Identity, EFPCollision::Solid(), Sphere);
	Hits.Sort([](const FHitResult& A, const FHitResult& B) { return A.Distance < B.Distance; });
	for (const FHitResult& H : Hits)
	{
		if (H.bStartPenetrating) continue; // overlapping at the start: handled above
		if (Resolve(H.GetComponent(), Center + Direction * H.Distance))
		{
			Center += Direction * H.Distance;
			End();
			return true;
		}
	}

	Center += Direction * Travel;
	// No range (2026-11-25, the user: "허공에 박치기"): it goes until it meets something, as the katana's charge does
	// (the player ends it on leaving the play area). It used to stop after 3 s / 180 m and go off there - the impact
	// frame, the hitstop and the boom - in the empty air: clicked early in the glide, it rammed nothing just short of
	// the structure. This cap only catches a kick that somehow never leaves (straight up); it ends quietly.
	if (T.KickMaxDuration > 0.f && Elapsed >= T.KickMaxDuration)
	{
		Whiff();
		return true;
	}
	return false;
}

void UEFPKickComponent::Whiff()
{
	if (!bActive) return;
	bActive = false;
	bWhiffed = true;
	UE_LOG(LogTemp, Log, TEXT("EFP kick: met nothing, ended at %s m after %.1f m"), *EFP::ToUnity(Center).ToString(),
		FVector::Dist(Center, StartCenter) / EFP::M);
}

bool UEFPKickComponent::Resolve(UPrimitiveComponent* Comp, const FVector& At)
{
	AEFPDamageableBody* Body = Comp ? Cast<AEFPDamageableBody>(Comp->GetOwner()) : nullptr;
	if (!Body)
	{
		// ground or static geometry (logged: a kick stopped short in the air was hard to place, 2026-11-25)
		UE_LOG(LogTemp, Log, TEXT("EFP kick: stopped by %s (%s, %s) at %s m, %.1f m after %.2f s"), Comp ? *Comp->GetName() : TEXT("none"),
			Comp && Comp->GetOwner() ? *Comp->GetOwner()->GetName() : TEXT("-"), Comp ? *Comp->GetClass()->GetName() : TEXT("-"),
			*EFP::ToUnity(At).ToString(), FVector::Dist(At, StartCenter) / EFP::M, Elapsed);
		return true;
	}
	if (Body->IsBroken() || Processed.Contains(Body)) return false;
	Processed.Add(Body);

	if (!bContacted)
	{
		bContacted = true;
		ContactStamp = GetWorld()->GetRealTimeSeconds();
		ContactCount++;
		// The hit's sound by the grade: a crack, a boom and a low drop under them, each deeper and louder up the grades.
		const FEFPTuning& T = FEFPTuning::Get();
		const int32 G = (int32)Grade;
		EFPSound::Play(this, EEFPSfx::KickHit, T.KickHitVolume[G], T.KickHitPitch[G]);
		EFPSound::Play(this, EEFPSfx::KickBoom, T.KickBoomVolume[G], T.KickBoomPitch[G]); // "쾅!"
		if (T.KickSubVolume[G] > 0.f) EFPSound::Play(this, EEFPSfx::KickSub, T.KickSubVolume[G], T.KickSubPitch);
		if (T.KickHitBlastScale[G] > 0.f)
		{
			SpawnBlast(At, T.KickHitBlastScale[G]);
			HitBlasts++;
		}
		FeedbackHit();
	}

	const float PowerIn = Power;
	Body->NoteKickAt(At, Direction);
	// (stone takes KickStoneDurability of a kick's power to break, not its own 90 - the user, 11-27: a strong enough
	// kick breaks it; AEFPBlock gives stone that toughness against the weapons)
	const float Tough = Body->GetWeaponToughness();
	Power = Body->ReceiveKick(Power / Tough, Direction) * Tough;
	if (Body->IsBroken())
	{
		BodiesDestroyed++;
		PushAround(At);
	}
	const bool bPassesThrough = Body->IsBroken() || Body->IsA<AEFPExplosive>();
	// Hybrid rule: what the kick can't break it shoves with the power it had left (stone walls tip over, armour and
	// big ones get knocked back, off the quay into the sea if it's close).
	if (!bPassesThrough)
	{
		Shove(Body, At, PowerIn);
		// ... and it shakes in place through the hitstop this stop sets off (End): the struck side's own answer.
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this); Time && Body->IsA<AEFPBlock>())
		{
			const FEFPTuning& T = FEFPTuning::Get();
			Time->Jolt(Body, Direction, T.KickJolt[(int32)Grade], T.KickHitstop[(int32)Grade]);
		}
	}
	const bool bStops = !bPassesThrough || Power <= 0.f;
	if (bStops) bStoppedByBody = true; // spent on a body: no end shockwave (End)
	return bStops;
}

void UEFPKickComponent::Shove(AEFPDamageableBody* Body, const FVector& At, float PowerIn)
{
	UPrimitiveComponent* C = Body->GetBody();
	if (!C || !C->IsSimulatingPhysics() || PowerIn <= 0.f) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const float Push = FEFPWeaponStats::Of(GetOwner()).KickPush; // (the level's shove: +5% a level)
	const float Impulse = FMath::Min(PowerIn * T.KickPushImpulsePerPower, C->GetMass() * T.KickPushMaxSpeed * Push); // N·s
	C->WakeRigidBody();
	C->AddImpulseAtLocation(Direction * (Impulse * EFP::M), At);
	BodiesShoved++;
}

void UEFPKickComponent::PushAround(const FVector& At)
{
	const FEFPTuning& T = FEFPTuning::Get();
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, At, FQuat::Identity, EFPCollision::Damageable(),
		FCollisionShape::MakeSphere(T.BreakPushRadius * EFP::M));
	TSet<UPrimitiveComponent*> Pushed;
	for (const FOverlapResult& O : Overlaps)
	{
		UPrimitiveComponent* C = O.GetComponent();
		if (!C || !C->IsSimulatingPhysics() || Pushed.Contains(C)) continue;
		// Blocks and drums only (2026-11-19, the user): a 30 kg grunt took 10 m/s off it and died against a wall or off
		// a floor's edge, so a kick down one line took everyone beside it; and one on the ground by a support was
		// flung clear of the collapse. A drum already set off stays where it is (it goes off in place).
		const AActor* Owner = C->GetOwner();
		if (Owner && Owner->IsA<AEFPTarget>()) continue;
		if (const AEFPExplosive* E = Cast<AEFPExplosive>(Owner); E && E->IsFused()) continue;
		Pushed.Add(C);
		C->WakeRigidBody();
		C->AddImpulse(Direction * (T.BreakPushImpulse * FEFPWeaponStats::Of(GetOwner()).KickPush * EFP::M));
	}
}

void UEFPKickComponent::FeedbackHit()
{
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this);
	if (!Time) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const int32 G = (int32)Grade;
	if (Hitstops < T.MaxHitstopsPerKick) { Time->Hitstop(T.KickHitstop[G], T.HitstopTimeScale); Hitstops++; }
	// One shake per step: a kick that stops in the body it first hit ends in the same step, and two shakes' trauma
	// would top every grade out at full (the grades' difference lost).
	if (Elapsed != ShakenAt) Time->Shake(T.KickShake[G], T.KickRumble[G]);
	ShakenAt = Elapsed;
}

void UEFPKickComponent::SpawnBlast(const FVector& At, float Scale)
{
	// The Easy Impact Frames hit, facing back along the kick (a one-shot: it plays once and goes back to the pool)
	static TWeakObjectPtr<UNiagaraSystem> Blast;
	if (!Blast.IsValid()) Blast = LoadObject<UNiagaraSystem>(nullptr, *FEFPTuning::Get().KickBlastSystem);
	// (drawn at the level's effect size: as tuned at +8 - the user, 11-27)
	Scale *= FEFPWeaponStats::Of(GetOwner()).KickFx;
	if (Blast.IsValid())
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Blast.Get(), At, (-Direction).Rotation(), FVector(Scale),
			true, true, ENCPoolMethod::AutoRelease);
}

void UEFPKickComponent::End()
{
	bActive = false;
	const FEFPTuning& T = FEFPTuning::Get();
	// The end shockwave goes off only where the kick slams into the ground or static scenery (2026-11-19, the user;
	// a kick that meets nothing ends quietly, Whiff): spent on a block or stopped by an armoured or big one, it has none. Where a blocked kick
	// stopped, the shockwave used to finish the block it stopped in (1-1's second post), set off drums behind walls and
	// slam a stone floor down on its pillars. Its size is still the start power's: a high dive into the ground pays.
	if (!bStoppedByBody)
	{
		EFPAreaDamage::Apply(GetWorld(), Center, FEFPWeaponStats::Of(GetOwner()).ShockRadius, InitialPower * T.ShockDamageRatio, InitialPower * T.ShockImpulsePerPower);
		// The impact frame, where the shockwave goes off
		SpawnBlast(Center, T.KickBlastScale);
		bBlasted = true;
		if (!bContacted) EFPSound::Play(this, EEFPSfx::KickBoom, 0.8f); // slammed into the ground: the shockwave's boom
	}
	FeedbackHit();
}
