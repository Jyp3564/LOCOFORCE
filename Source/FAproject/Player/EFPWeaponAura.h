// The 강화 aura (the user, 2026-11-26, on the new Melee Weapon Aura pack): at each 강화 level the weapon wears that
// level's pack system whole, as the pack made it (FEFPTuning AuraSystem) - nothing taken apart - in the user's
// colours for the level (AuraColour1/2, split per AuraColourSplit) or in another system's look (AuraLookFrom). The odd
// levels are colour only (the user): the next level's overlay in the level's colour, no sparks, trail or smoke
// (AuraTintWay: as the sword's overlay material, or the next system with only its weapon and overlay emitters).
//  - katana: on the sword itself (the system fed the katana stood up, SM_Katana_Up, and turned along the blade);
//  - kick: an aura on the whole body (the user, 2026-11-27: the aura only) - a faint tint over the body and a thin,
//    bright rim hugging its outline (M_EFP_BodyGlow, a post-process material reading the body's stencil), in the
//    level's colours. No pack system on the body.

// Only the weapon in hand shows its aura; nothing at level 0 or at a level with no system yet. The colours go on the
// running component only (user parameters and dynamic copies of the overlay materials): no pack asset is changed.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Player/EFPPlayer.h"
#include "EFPWeaponAura.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMesh;

UCLASS()
class FAPROJECT_API UEFPWeaponAura : public UActorComponent
{
	GENERATED_BODY()

public:
	UEFPWeaponAura();

	/** Each weapon's 강화 level (0..10). */
	void SetLevels(int32 KickLevel, int32 KatanaLevel);
	/** The weapon in hand: only its aura shows. */
	void SetWeapon(EEFPWeapon InWeapon);
	int32 GetLevel(EEFPWeapon W) const { return W == EEFPWeapon::Katana ? KatanaLevel : KickLevel; }
	/** The system worn now (tests; null = none). */
	UNiagaraSystem* GetShownSystem() const;



	/** The pack system's own user parameter (an object one: a mesh or a material), read off the asset. */
	static UObject* SystemObject(const UNiagaraSystem* Sys, const TCHAR* Name);
	/** Level's system; an odd level (none of its own) gets the next level's, bOutTintOnly (its colour only). */
	static UNiagaraSystem* SystemFor(int32 Level, bool& bOutTintOnly);
	static bool SystemColour(const UNiagaraSystem* Sys, const TCHAR* Name, FLinearColor& Out);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Refresh();
	/** Puts level Level's look on C (its system already set). */
	void Dress(UNiagaraComponent* C, int32 Level);

	int32 KickLevel = 0;
	int32 KatanaLevel = 0;
	EEFPWeapon Weapon = EEFPWeapon::Kick;
	bool bDirty = true;
	int32 DressedLevel = -1;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> BladeFx;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;

	/** The kick's aura: M_EFP_BodyGlow on a post-process volume of its own, the body's
	 *  stencil carrying EFP::GlowStencil while it is on. Every frame (its reach follows the camera's distance). */
	void UpdateBodyGlow(class AEFPPlayer* P);
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMid;
	TWeakObjectPtr<class APostProcessVolume> GlowVolume;
	bool bGlowOn = false;
	/** 0 standing .. 1 in flight (the burst, the glide, the attack): how far the glow has stepped back. */
	float GlowFlight = 0.f;
public:
	/** The kick's aura showing (tests). */
	bool IsBodyGlowOn() const { return bGlowOn; }
	float GetGlowFlight() const { return GlowFlight; }
	/** The aura's colours at a level (ColorA, ColorB; +10 white to near black). */
	static void GlowColours(int32 Level, FLinearColor& OutA, FLinearColor& OutB);
private:
	/** An odd level's colour on the sword (AuraTintWay 0: its overlay material). */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TintMid;
	int32 TintLevel = -1;
};
