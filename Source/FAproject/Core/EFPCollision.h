// Object channels standing in for the Unity layers. Declared in Config/DefaultEngine.ini
// ([/Script/Engine.CollisionProfile]); keep the two in step.
//   Ground    -> WorldStatic (terrain, rail top, static structure)
//   Block     -> GameTraceChannel1
//   Target    -> GameTraceChannel2
//   Explosive -> GameTraceChannel3
//   Debris    -> GameTraceChannel4 (touches Ground only)
//   Player    -> GameTraceChannel5 (moved kinematically; physics bodies ignore it)
//   Crusher   -> GameTraceChannel6 (kinematic copies of the blocks round a dead villain: only its ragdoll touches them,
//                so the blocks push the body about and never feel it; physics only, out of every query)

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "CollisionQueryParams.h"

namespace EFPCollision
{
	constexpr ECollisionChannel Ground = ECC_WorldStatic;
	constexpr ECollisionChannel Block = ECC_GameTraceChannel1;
	constexpr ECollisionChannel Target = ECC_GameTraceChannel2;
	constexpr ECollisionChannel Explosive = ECC_GameTraceChannel3;
	constexpr ECollisionChannel Debris = ECC_GameTraceChannel4;
	constexpr ECollisionChannel Player = ECC_GameTraceChannel5;
	constexpr ECollisionChannel Crusher = ECC_GameTraceChannel6;

	/** Layers that take damage: Block, Target, Explosive. */
	inline FCollisionObjectQueryParams Damageable()
	{
		FCollisionObjectQueryParams P;
		P.AddObjectTypesToQuery(Block);
		P.AddObjectTypesToQuery(Target);
		P.AddObjectTypesToQuery(Explosive);
		return P;
	}

	/** What the kick, the aim and the glide body test against: damageable + Ground. */
	inline FCollisionObjectQueryParams Solid()
	{
		FCollisionObjectQueryParams P = Damageable();
		P.AddObjectTypesToQuery(Ground);
		return P;
	}

	/** Physics body on one of the damageable channels: blocks the world and each other, ignores debris and player. */
	inline void SetupDamageableBody(class UPrimitiveComponent* C, ECollisionChannel Channel);
	/** Static undamageable geometry. */
	inline void SetupGround(class UPrimitiveComponent* C);
}

#include "Components/PrimitiveComponent.h"

inline void EFPCollision::SetupDamageableBody(UPrimitiveComponent* C, ECollisionChannel Channel)
{
	C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->SetCollisionObjectType(Channel);
	C->SetCollisionResponseToAllChannels(ECR_Block);
	C->SetCollisionResponseToChannel(Debris, ECR_Ignore);
	C->SetCollisionResponseToChannel(Player, ECR_Ignore);
	C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
}

inline void EFPCollision::SetupGround(UPrimitiveComponent* C)
{
	C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->SetCollisionObjectType(Ground);
	C->SetCollisionResponseToAllChannels(ECR_Block);
	C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
}
