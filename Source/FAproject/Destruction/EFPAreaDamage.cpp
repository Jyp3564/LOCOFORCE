#include "Destruction/EFPAreaDamage.h"
#include "Destruction/EFPDamageableBody.h"
#include "Destruction/EFPExplosive.h"
#include "Core/DamageMath.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTypes.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Components/PrimitiveComponent.h"

namespace EFPAreaDamage
{
	void Apply(UWorld* World, const FVector& CenterUE, float RadiusM, float CenterDamage, float ImpulseNs,
		AEFPDamageableBody* Ignore, bool bBlast)
	{
		if (!World || RadiusM <= 0.f) return;
		const float RadiusUE = RadiusM * EFP::M;
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByObjectType(Overlaps, CenterUE, FQuat::Identity, EFPCollision::Damageable(),
			FCollisionShape::MakeSphere(RadiusUE));

		// Resolve the set first: damage can destroy bodies (and chain), which must not disturb this pass.
		struct FEntry { TWeakObjectPtr<UPrimitiveComponent> Comp; TWeakObjectPtr<AEFPDamageableBody> Body; float DistM; FVector Dir; };
		TArray<FEntry> Entries;
		TSet<AActor*> Seen;
		for (const FOverlapResult& O : Overlaps)
		{
			UPrimitiveComponent* C = O.GetComponent();
			AActor* A = O.GetActor();
			if (!C || !A || Seen.Contains(A)) continue;
			Seen.Add(A);
			AEFPDamageableBody* B = Cast<AEFPDamageableBody>(A);
			if (B && (B == Ignore || B->IsBroken())) continue;

			FVector Closest;
			const float DistUE = C->GetClosestPointOnCollision(CenterUE, Closest);
			const float DistM = (DistUE < 0.f ? (C->GetComponentLocation() - CenterUE).Size() : DistUE) / EFP::M;
			const FVector Mass = C->IsSimulatingPhysics() ? C->GetCenterOfMass() : C->GetComponentLocation();
			Entries.Add({ C, B, DistM, (Mass - CenterUE).GetSafeNormal() });
		}

		for (const FEntry& E : Entries)
		{
			UPrimitiveComponent* C = E.Comp.Get();
			AEFPDamageableBody* B = E.Body.Get();
			// (a kick's shockwave - not a blast - meets a body's toughness against the weapons as the kick does: stone's)
			const float Tough = !bBlast && B ? B->GetWeaponToughness() : 1.f;
			const float Damage = EFPDamageMath::AreaDamage(CenterDamage, E.DistM, RadiusM) / Tough;
			// A drum this sets off (any damage does), or one already set off, goes off where it stands (2026-11-19, the
			// user): pushed, it flew 2-5 m in its 0.1 s fuse and carried a chain past where its 5 m reach said it ended.
			const AEFPExplosive* Drum = Cast<AEFPExplosive>(B);
			const bool bStaysPut = Drum && (Drum->IsFused() || Damage > 0.f);
			if (C && C->IsSimulatingPhysics() && !bStaysPut)
				C->AddRadialImpulse(CenterUE, RadiusUE, ImpulseNs / Tough * EFP::M, ERadialImpulseFalloff::RIF_Linear, false);
			if (B) B->ApplyAreaDamage(Damage, E.Dir, bBlast);
		}
	}
}
