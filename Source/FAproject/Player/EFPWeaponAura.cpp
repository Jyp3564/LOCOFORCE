#include "Player/EFPWeaponAura.h"
#include "Core/EFPTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraParameterStore.h"
#include "Engine/PostProcessVolume.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Core/EFPTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogEFPAura, Log, All);

namespace
{
	// The pack's user parameters (NS_StylizedWeapon_*; read off the assets, 2026-11-26)
	const TCHAR* const PMesh = TEXT("01 - Mesh -> Weapon");
	const TCHAR* const POverlay = TEXT("02 - Material -> Weapon Overlay");
	const TCHAR* const PNoise = TEXT("02 - Material -> Weapon Overlay Noise");
	const TCHAR* const TOverlay = TEXT("03 - Color -> Overlay");
	const TCHAR* const TNoise = TEXT("03 - Color -> Overlay Noise");

	const FNiagaraVariableWithOffset* FindUser(const UNiagaraSystem* Sys, const TCHAR* Name)
	{
		if (!Sys) return nullptr;
		const FName Want(*(FString(TEXT("User.")) + Name));
		for (const FNiagaraVariableWithOffset& V : Sys->GetExposedParameters().ReadParameterVariables())
			if (V.GetName() == Want) return &V;
		return nullptr;
	}

	FString LevelString(const FString* Table, int32 Level)
	{
		return Level >= 1 && Level <= 10 ? Table[Level - 1] : FString();
	}
}

UEFPWeaponAura::UEFPWeaponAura()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

UObject* UEFPWeaponAura::SystemObject(const UNiagaraSystem* Sys, const TCHAR* Name)
{
	const FNiagaraVariableWithOffset* V = FindUser(Sys, Name);
	if (!V || !V->GetType().IsUObject()) return nullptr;
	return Sys->GetExposedParameters().GetUObject(V->Offset);
}

bool UEFPWeaponAura::SystemColour(const UNiagaraSystem* Sys, const TCHAR* Name, FLinearColor& Out)
{
	const FNiagaraVariableWithOffset* V = FindUser(Sys, Name);
	if (!V || V->GetType() != FNiagaraTypeDefinition::GetColorDef()) return false;
	Out = Sys->GetExposedParameters().GetParameterValueFromOffset<FLinearColor>(V->Offset);
	return true;
}

void UEFPWeaponAura::SetLevels(int32 InKick, int32 InKatana)
{
	if (InKick == KickLevel && InKatana == KatanaLevel) return;
	KickLevel = InKick;
	KatanaLevel = InKatana;
	bDirty = true;
}

void UEFPWeaponAura::SetWeapon(EEFPWeapon InWeapon)
{
	if (InWeapon == Weapon) return;
	Weapon = InWeapon;
	bDirty = true;
}

UNiagaraSystem* UEFPWeaponAura::GetShownSystem() const
{
	return BladeFx && BladeFx->IsActive() ? BladeFx->GetAsset() : nullptr;
}

void UEFPWeaponAura::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// (the sword comes and goes with the weapon in hand and the upgrade scene: follow it)
	if (const AEFPPlayer* P = Cast<AEFPPlayer>(GetOwner()))
	{
		bool bTintOnly = false;
		const bool bWant = Weapon == EEFPWeapon::Katana && P->GetBlade() && !P->GetBlade()->bHiddenInGame
			&& SystemFor(KatanaLevel, bTintOnly) != nullptr;
		const bool bShown = (BladeFx && BladeFx->IsActive()) || (TintMid && P->GetBlade()->GetOverlayMaterial() == TintMid);
		if (bWant != bShown) bDirty = true;
	}
	if (bDirty) Refresh();
	if (AEFPPlayer* P = Cast<AEFPPlayer>(GetOwner())) UpdateBodyGlow(P);
}

void UEFPWeaponAura::Dress(UNiagaraComponent* C, int32 Level)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const FString From = LevelString(T.AuraLookFrom, Level);
	if (!From.IsEmpty())
	{
		// another system's look: its overlay materials and tints as they are
		const UNiagaraSystem* Look = LoadObject<UNiagaraSystem>(nullptr, *From);
		if (UMaterialInterface* M = Cast<UMaterialInterface>(SystemObject(Look, POverlay))) C->SetVariableMaterial(POverlay, M);
		if (UMaterialInterface* M = Cast<UMaterialInterface>(SystemObject(Look, PNoise))) C->SetVariableMaterial(PNoise, M);
		FLinearColor Tint;
		if (SystemColour(Look, TOverlay, Tint)) C->SetVariableLinearColor(TOverlay, Tint);
		if (SystemColour(Look, TNoise, Tint)) C->SetVariableLinearColor(TNoise, Tint);
		return;
	}
	if (T.AuraColourSplit < 0) return; // the pack's own colours
	const FLinearColor C1 = T.AuraColour1[Level - 1];
	const FLinearColor C2 = T.AuraColour2[Level - 1];
	const bool bGradient = T.AuraColourSplit == 0;
	// the system's own overlay materials, copied so their two colours can be set (the assets stay as they are)
	const UNiagaraSystem* Sys = C->GetAsset();
	for (const TCHAR* P : { POverlay, PNoise })
	{
		UMaterialInterface* Base = Cast<UMaterialInterface>(SystemObject(Sys, P));
		if (!Base) continue;
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
		Mid->SetVectorParameterValue(TEXT("Color 1"), bGradient ? C1 : FLinearColor::White);
		Mid->SetVectorParameterValue(TEXT("Color 2"), bGradient ? C2 : FLinearColor::White);
		Mids.Add(Mid);
		C->SetVariableMaterial(P, Mid);
	}
	C->SetVariableLinearColor(TOverlay, bGradient ? FLinearColor::White : C1);
	C->SetVariableLinearColor(TNoise, bGradient ? FLinearColor::White : C2);
}

UNiagaraSystem* UEFPWeaponAura::SystemFor(int32 Level, bool& bOutTintOnly)
{
	// a level's own system; an odd level (none of its own) takes the next level's for its colour only
	const FEFPTuning& T = FEFPTuning::Get();
	bOutTintOnly = false;
	FString Path = LevelString(T.AuraSystem, Level);
	if (Path.IsEmpty() && Level >= 1 && Level < 10)
	{
		Path = LevelString(T.AuraSystem, Level + 1);
		bOutTintOnly = true;
	}
	return Path.IsEmpty() ? nullptr : LoadObject<UNiagaraSystem>(nullptr, *Path);
}

void UEFPWeaponAura::Refresh()
{
	bDirty = false;
	AEFPPlayer* P = Cast<AEFPPlayer>(GetOwner());
	if (!P || !GetWorld()) return;
	const FEFPTuning& T = FEFPTuning::Get();
	UStaticMeshComponent* Blade = P->GetBlade();
	if (!Blade) return;

	// the katana: its level's look on the sword itself
	const int32 Level = KatanaLevel;
	bool bTintOnly = false;
	UNiagaraSystem* Sys = SystemFor(Level, bTintOnly);
	const bool bOn = Sys && Weapon == EEFPWeapon::Katana && !Blade->bHiddenInGame;
	const bool bOverlay = bOn && bTintOnly && T.AuraTintWay == 0; // colour only, as the sword's own overlay material
	const bool bFx = bOn && !bOverlay;

	// colour only (way 0): the next level's overlay material, a copy in the level's colour, on the sword - no Niagara
	if (bOverlay)
	{
		if (!TintMid || TintLevel != Level)
		{
			TintMid = nullptr;
			if (UMaterialInterface* Base = Cast<UMaterialInterface>(SystemObject(Sys, POverlay)))
			{
				TintMid = UMaterialInstanceDynamic::Create(Base, this);
				TintMid->SetVectorParameterValue(TEXT("Color 1"), T.AuraColour1[Level - 1]);
				TintMid->SetVectorParameterValue(TEXT("Color 2"), T.AuraColour2[Level - 1]);
			}
			TintLevel = Level;
		}
		if (TintMid && Blade->GetOverlayMaterial() != TintMid) Blade->SetOverlayMaterial(TintMid);
	}
	else if (TintMid && Blade->GetOverlayMaterial() == TintMid) Blade->SetOverlayMaterial(nullptr);

	if (bFx && !BladeFx)
	{
		BladeFx = NewObject<UNiagaraComponent>(GetOwner(), TEXT("KatanaAura"));
		BladeFx->SetAutoActivate(false);
		BladeFx->SetupAttachment(Blade);
		BladeFx->RegisterComponent();
		// the pack lays its weapon along its own Z: turned so Z runs along the sword (its +X)
		BladeFx->SetRelativeRotation(FRotator(T.AuraKatanaPitch, 0.f, 0.f));
	}
	if (!BladeFx) return;
	if (!bFx)
	{
		// At once, with what it has already spawned: Deactivate() only stops new particles, and the pack's weapon overlay is
		// one that never dies - a new run (levels back to +0) kept showing the last run's 강화 on the sword (the user, 2026-12-01).
		BladeFx->DeactivateImmediate();
		return;
	}
	const int32 Key = Level * 2 + (bTintOnly ? 1 : 0);
	if (BladeFx->GetAsset() != Sys || DressedLevel != Key)
	{
		BladeFx->SetAsset(Sys);
		if (UStaticMesh* Up = LoadObject<UStaticMesh>(nullptr, *T.AuraKatanaUpMesh)) BladeFx->SetVariableStaticMesh(PMesh, Up); // (typed: SetVariableObject misses a static mesh parameter)
		Dress(BladeFx, Level);
		DressedLevel = Key;
		UE_LOG(LogEFPAura, Log, TEXT("Katana +%d wears %s%s"), Level, *GetNameSafe(Sys), bTintOnly ? TEXT(" (weapon and overlay only)") : TEXT(""));
	}
	if (!BladeFx->IsActive()) BladeFx->Activate(true);
	// colour only (way 1): the sparks, trail and smoke off (after Activate: a reset turns every emitter back on)
	for (const TCHAR* E : { TEXT("Trail_Ribbon"), TEXT("Smoke"), TEXT("Sparks"), TEXT("Sparks001") })
		BladeFx->SetEmitterEnable(E, !bTintOnly);
}
void UEFPWeaponAura::GlowColours(int32 Level, FLinearColor& OutA, FLinearColor& OutB)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const int32 I = FMath::Clamp(Level, 1, 10) - 1;
	OutA = T.AuraColour1[I];
	OutB = Level % 2 ? T.AuraColour1[I] : T.AuraColour2[I];
}

void UEFPWeaponAura::UpdateBodyGlow(AEFPPlayer* P)
{
	const FEFPTuning& T = FEFPTuning::Get();
	USkeletalMeshComponent* Body = P->GetModel();
	const bool bOn = Weapon == EEFPWeapon::Kick && KickLevel > 0 && Body && Body->IsVisible();
	// the body's stencil carries the glow bit only while it glows (the material blurs that outline outward)
	if (Body)
	{
		const int32 S = Body->CustomDepthStencilValue;
		const int32 Want = bOn ? (S | EFP::GlowStencil) : (S & ~EFP::GlowStencil);
		if (Want != S) Body->SetCustomDepthStencilValue(Want);
	}
	if (bOn && !GlowMid)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *T.AuraGlowMaterial))
		{
			GlowMid = UMaterialInstanceDynamic::Create(M, this);
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			if (APostProcessVolume* V = GetWorld()->SpawnActor<APostProcessVolume>(SP))
			{
				V->bUnbound = true;
				V->Priority = 11.f;
				V->Settings.AddBlendable(GlowMid, 0.f);
				GlowVolume = V;
			}
		}
	}
	bGlowOn = bOn && GlowMid != nullptr;
	if (!GlowMid || !GlowVolume.IsValid()) return;
	FPostProcessSettings& S = GlowVolume->Settings;
	for (FWeightedBlendable& B : S.WeightedBlendables.Array)
		if (B.Object == GlowMid) B.Weight = bGlowOn ? 1.f : 0.f;
	if (!bGlowOn) return;
	// its reach: the level's width in cm at the body's distance, in screen heights
	const int32 L = FMath::Clamp(KickLevel, 1, 10) - 1;
	float Radius = 0.03f, Top = 0.2f, Bottom = 0.8f;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		// where the body stands on screen, feet to head (viewport 0..1) - an even level's two colours turn over its middle
		FVector2D Head, Feet;
		const FVector O = Body->Bounds.Origin, Z(0, 0, Body->Bounds.BoxExtent.Z);
		int32 W = 0, H = 0;
		PC->GetViewportSize(W, H);
		if (H > 0 && PC->ProjectWorldLocationToScreen(O + Z, Head) && PC->ProjectWorldLocationToScreen(O - Z, Feet) && Feet.Y > Head.Y)
		{
			Top = (float)(Head.Y / H);
			Bottom = (float)(Feet.Y / H);
		}
	}
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const float Dist = FMath::Max(50.f, (float)FVector::Dist(Cam->GetCameraLocation(), Body->Bounds.Origin));
		float Aspect = 16.f / 9.f;
		if (GEngine && GEngine->GameViewport)
		{
			FVector2D Size;
			GEngine->GameViewport->GetViewportSize(Size);
			if (Size.Y > 1.0) Aspect = (float)(Size.X / Size.Y);
		}
		const float TanV = FMath::Tan(FMath::DegreesToRadians(Cam->GetFOVAngle() * 0.5f)) / Aspect;
		Radius = T.AuraGlowRadiusAt[L] * T.AuraGlowRadius / (2.f * Dist * FMath::Max(0.01f, TanV));
	}
	// In flight it steps back (thinner, dimmer, nothing under it tinted) so the aim and the targets stay in view
	const bool bFlying = AEFPPlayer::WantsFlightVapor(P->GetState(), EGaugeGrade::Perfect);
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	GlowFlight = T.AuraGlowFlightEase > 0.f ? FMath::FInterpConstantTo(GlowFlight, bFlying ? 1.f : 0.f, Dt, 1.f / T.AuraGlowFlightEase) : (bFlying ? 1.f : 0.f);
	const float F = GlowFlight;
	Radius *= FMath::Lerp(1.f, T.AuraGlowFlightWidth, F);
	// (never under a few pixels in flight, however far back the camera rides)
	Radius = FMath::Max(Radius, F * (T.AuraGlowFlightMinScreen + T.AuraGlowFlightMinPerLevel * (L + 1)));
	FLinearColor A, B;
	GlowColours(KickLevel, A, B);
	GlowMid->SetScalarParameterValue(TEXT("Radius"), Radius);
	GlowMid->SetScalarParameterValue(TEXT("Up"), T.AuraGlowUpAt[L] * T.AuraGlowUp);
	GlowMid->SetScalarParameterValue(TEXT("Intensity"), T.AuraGlowIntensityAt[L] * T.AuraGlowIntensity * FMath::Lerp(1.f, T.AuraGlowFlightBright, F));
	GlowMid->SetScalarParameterValue(TEXT("Tint"), FMath::Lerp(T.AuraGlowTint, T.AuraGlowFlightTint, F));
	GlowMid->SetScalarParameterValue(TEXT("Split"), T.AuraGlowSplit);
	GlowMid->SetScalarParameterValue(TEXT("SplitBlend"), T.AuraGlowSplitBlend);
	GlowMid->SetScalarParameterValue(TEXT("Top"), Top);
	GlowMid->SetScalarParameterValue(TEXT("Bottom"), Bottom);
	GlowMid->SetScalarParameterValue(TEXT("Fill"), T.AuraGlowFill * FMath::Lerp(1.f, T.AuraGlowFlightFill, F));
	GlowMid->SetScalarParameterValue(TEXT("Waver"), T.AuraGlowWaverAt[L] * T.AuraGlowWaver * FMath::Lerp(1.f, T.AuraGlowFlightWaver, F));
	GlowMid->SetScalarParameterValue(TEXT("Edge"), T.AuraGlowFlightEdge * F);
	GlowMid->SetScalarParameterValue(TEXT("SplitAt"), FMath::Lerp(T.AuraGlowSplitAt, T.AuraGlowFlightSplitAt, F));
	GlowMid->SetScalarParameterValue(TEXT("RiseSpeed"), T.AuraGlowRiseSpeedAt[L] * T.AuraGlowRiseSpeed);
	GlowMid->SetVectorParameterValue(TEXT("ColorA"), A);
	GlowMid->SetVectorParameterValue(TEXT("ColorB"), B);
}