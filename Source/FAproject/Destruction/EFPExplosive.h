// A fuel drum. Goes off on a kick, a katana cut, any area damage, or a collision above the trigger impulse,
// after a short game-time delay (so hitstop holds the chain too).

#pragma once

#include "CoreMinimal.h"
#include "Destruction/EFPDamageableBody.h"
#include "EFPExplosive.generated.h"

class UStaticMeshComponent;
class AEFPExplosive;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPExplosion, AEFPExplosive*);

UCLASS()
class FAPROJECT_API AEFPExplosive : public AEFPDamageableBody
{
	GENERATED_BODY()

public:
	AEFPExplosive();

	bool IsFused() const { return bFused; }
	/** Raised the moment it goes off (before the blast is applied). */
	FOnEFPExplosion OnExploded;

	virtual void ApplyDamage(float Amount, const FVector& Direction) override;
	virtual float ReceiveKick(float Power, const FVector& Direction) override;
	void Fuse();

protected:
	virtual void BeginPlay() override;
	virtual float InitialDurability() const override { return 1.f; }
	virtual float ImpulseThreshold() const override;
	virtual void OnImpact(float Total, float AlreadyCounted) override;
	virtual void OnBreak(const FVector& HitDirection) override;

	void Detonate();

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Mesh;

	bool bFused = false;
	FTimerHandle FuseTimer;
};
