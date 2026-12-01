#include "Game/EFPCharacterLights.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AEFPCharacterLights::AEFPCharacterLights()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // after the camera has moved this frame
	PrimaryActorTick.bTickEvenWhenPaused = true;    // the camera still moves through a hitstop
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Rig"));
	// key warm white, fill a touch cooler and soft, rim cool
	Key = MakeLight(TEXT("Key"), FLinearColor(1.f, 0.95f, 0.9f));
	Fill = MakeLight(TEXT("Fill"), FLinearColor(0.92f, 0.95f, 1.f));
	Rim = MakeLight(TEXT("Rim"), FLinearColor(0.85f, 0.92f, 1.f));
}

UDirectionalLightComponent* AEFPCharacterLights::MakeLight(const TCHAR* Name, const FLinearColor& Color)
{
	UDirectionalLightComponent* L = CreateDefaultSubobject<UDirectionalLightComponent>(Name);
	L->SetupAttachment(RootComponent);
	L->SetMobility(EComponentMobility::Movable);
	L->SetUsingAbsoluteRotation(true);
	L->SetLightColor(Color);
	L->SetCastShadows(false);
	L->SetAtmosphereSunLight(false);
	L->bAffectTranslucentLighting = true;
	L->IndirectLightingIntensity = 0.f;
	L->VolumetricScatteringIntensity = 0.f;
	L->LightingChannels.bChannel0 = false;
	L->LightingChannels.bChannel1 = true;
	// below the sun (priority 0): the sun stays the one directional light for forward shading / translucency / fog (with
	// all at 0 the engine wrote "directional lights are competing ... ForwardShadingPriority" on screen, the user saw it)
	L->ForwardShadingPriority = -1;
	return L;
}

void AEFPCharacterLights::Receive(UPrimitiveComponent* C)
{
	if (C) C->SetLightingChannels(true, true, false);
}

void AEFPCharacterLights::Directions(const FRotator& View, FVector& OutKey, FVector& OutFill, FVector& OutRim)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector Fwd = FRotator(0.0, View.Yaw, 0.0).Vector();
	const FVector Right(-Fwd.Y, Fwd.X, 0.0);
	// From the camera's side (Back), Az degrees round toward its right, El up.
	auto From = [&](const FVector& Back, float Az, float El)
	{
		const double A = FMath::DegreesToRadians(Az), E = FMath::DegreesToRadians(El);
		return ((Back * FMath::Cos(A) + Right * FMath::Sin(A)) * FMath::Cos(E) + FVector::UpVector * FMath::Sin(E)).GetSafeNormal();
	};
	OutKey = From(-Fwd, T.CharKeySide, T.CharKeyUp);
	OutFill = From(-Fwd, T.CharFillSide, T.CharFillUp);
	OutRim = From(Fwd, T.CharRimSide, T.CharRimUp); // behind the subject, as the camera sees it
}

void AEFPCharacterLights::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const FEFPTuning& T = FEFPTuning::Get();
	FVector K, F, R;
	Directions(PC->PlayerCameraManager->GetCameraRotation(), K, F, R);
	// (a directional light shines along its forward: from the light's side toward the subject)
	Key->SetWorldRotation((-K).Rotation());
	Fill->SetWorldRotation((-F).Rotation());
	Rim->SetWorldRotation((-R).Rotation());
	Key->SetIntensity(T.CharKeyLux);
	Fill->SetIntensity(T.CharFillLux);
	Rim->SetIntensity(T.CharRimLux);
}
