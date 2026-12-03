#include "Game/EFPToonLook.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "UObject/UObjectIterator.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h" // AVolumetricCloud
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"

namespace
{
	const TCHAR* PostPath = TEXT("/Game/EFP/Materials/Anime/M_EFP_AnimePost.M_EFP_AnimePost");
	const TCHAR* SkyPath = TEXT("/Game/EFP/Materials/Anime/M_EFP_AnimeSky.M_EFP_AnimeSky");
	const TCHAR* AnimeSeaPath = TEXT("/Game/EFP/Materials/Anime/M_EFP_AnimeOcean.M_EFP_AnimeOcean");
	const TCHAR* RealSeaPath = TEXT("/Game/EFP/Materials/M_EFP_Ocean.M_EFP_Ocean");
	const TCHAR* AnimeSandPath = TEXT("/Game/EFP/Materials/Anime/M_EFP_AnimeSand.M_EFP_AnimeSand");
	const TCHAR* RealSandPath = TEXT("/Game/EFP/Materials/M_EFP_Sand.M_EFP_Sand");

	// The sky sphere (the engine's 1 m sphere) at 40 km: past the 20 km sea's edge, so the gap between where the sea
	// ends and the painted horizon stays under a tenth of a degree from the train.
	constexpr float SkySphereScale = 80000.f;

	/** A mesh that is only scenery: no collision, no shadow, out of Lumen and distance fields. */
	void MakeScenery(UStaticMeshComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetVisibleInRayTracing(false);
		C->bReceivesDecals = false;
		C->SetMobility(EComponentMobility::Movable);
	}
}

AEFPToonLook::AEFPToonLook()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AEFPToonLook::SetEnabled(bool bOn)
{
	bEnabled = bOn;
	if (!Volume)
	{
		FActorSpawnParameters P;
		P.Name = TEXT("EFP_AnimeLook");
		P.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
		Volume = GetWorld()->SpawnActor<APostProcessVolume>(P);
		if (!Volume) return;
		Volume->bUnbound = true;
		Volume->Priority = 5.f; // under the readability volume (10), which only adds its silhouettes
		FPostProcessSettings& S = Volume->Settings;
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, PostPath)) S.AddBlendable(M, 1.f);
		// The colours the look writes are display colours: no film curve, no gamut expansion or blue shift on them.
		S.bOverride_ToneCurveAmount = true;     S.ToneCurveAmount = 0.f;
		S.bOverride_ExpandGamut = true;         S.ExpandGamut = 0.f;
		S.bOverride_BlueCorrection = true;      S.BlueCorrection = 0.f;
		// and no local exposure: the project default (0.8, Config/DefaultEngine.ini) pressed wide bright areas - a
		// whole beach in view - down to grey, so the same sand came out white close up and dull from afar
		S.bOverride_LocalExposureHighlightContrastScale = true; S.LocalExposureHighlightContrastScale = 1.f;
		S.bOverride_LocalExposureShadowContrastScale = true;    S.LocalExposureShadowContrastScale = 1.f;
		// and a fixed exposure: under auto exposure, once it had settled (~20 s in) the shown image sat ~0.7 of what
		// the look writes - sea, sand and sky alike - so the colours went dull a while into every session. Fixed, the
		// pre-exposure is the exposure and every colour lands as written; only pass-through effects see the value.
		S.bOverride_AutoExposureMethod = true;  S.AutoExposureMethod = AEM_Manual;
		S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
		S.bOverride_AutoExposureBias = true;    S.AutoExposureBias = -1.f;
		// Clean cel shading: no screen-space darkening, no lens dirt.
		S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.f;
		S.bOverride_VignetteIntensity = true;   S.VignetteIntensity = 0.f;
		S.bOverride_FilmGrainIntensity = true;  S.FilmGrainIntensity = 0.f;
		S.bOverride_BloomIntensity = true;      S.BloomIntensity = 0.3f;
	}
	Volume->bEnabled = bOn;
	ApplySky(bOn);
	if (AActor* St = LastStage.Get()) ApplyToStage(St);
}

void AEFPToonLook::ApplyToStage(AActor* Stage)
{
	LastStage = Stage;
	if (!Stage) return;
	UMaterialInterface* RealSea = LoadObject<UMaterialInterface>(nullptr, RealSeaPath);
	UMaterialInterface* AnimeSea = LoadObject<UMaterialInterface>(nullptr, AnimeSeaPath);
	UMaterialInterface* RealSand = LoadObject<UMaterialInterface>(nullptr, RealSandPath);
	UMaterialInterface* AnimeSand = LoadObject<UMaterialInterface>(nullptr, AnimeSandPath);
	TInlineComponentArray<UMeshComponent*> Comps(Stage);
	// The island puts the sea's shallows and surf round it - or the two middle-sized ones round each (2026-12-03).
	bool bIsland = false;
	for (const UMeshComponent* C : Comps)
		bIsland |= C && C->GetName().StartsWith(TEXT("Island"));
	for (UMeshComponent* C : Comps)
	{
		if (!C) continue;
		UMaterialInterface* Now = C->GetMaterial(0);
		if (C->GetName() == TEXT("Sea") && AnimeSea && RealSea)
		{
			const bool bAnime = Now && Now->GetMaterial() == AnimeSea->GetMaterial();
			if (bEnabled && !bAnime)
			{
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(AnimeSea, C);
				M->SetScalarParameterValue(TEXT("IslandOn"), bIsland ? 1.f : 0.f);
				// (each island's centre in the world, its flat radius, beach scale and coast phase; a second one or none)
				TArray<FEFPIslandDef> Isles;
				if (const AEFPStage* St = Cast<AEFPStage>(Stage); St && St->GetStageDef()) Isles = AEFPStage::IslandsOf(*St->GetStageDef());
				if (Isles.Num() == 0) Isles.Add(FEFPIslandDef());
				for (int32 I = 0; I < 2; I++)
				{
					const FEFPIslandDef Isle = Isles.IsValidIndex(I) ? Isles[I] : FEFPIslandDef();
					const FString Pre = I == 0 ? TEXT("Island") : TEXT("Island2");
					const FVector At = Stage->GetActorTransform().TransformPosition(EFP::ToUE(FVector(Isle.X, 0, Isle.Z)));
					M->SetVectorParameterValue(*(Pre + TEXT("Center")), FLinearColor(At));
					M->SetScalarParameterValue(*(Pre + TEXT("Flat")), Isle.FlatM);
					M->SetScalarParameterValue(*(Pre + TEXT("Beach")), Isle.BeachScale);
					M->SetScalarParameterValue(*(Pre + TEXT("Phase")), Isle.Phase);
				}
				M->SetScalarParameterValue(TEXT("Island2On"), Isles.Num() > 1 ? 1.f : 0.f);
				C->SetMaterial(0, M);
				// The painted sea is unlit, so Lumen took it for a light: in Lumen's own captures its exposure-divided
				// colour blew up, and the bad light spread over the beach and palm undersides as black blotches that
				// grew the longer the game ran. It lights nothing in the look.
				C->SetAffectDynamicIndirectLighting(false);
			}
			else if (!bEnabled && bAnime)
			{
				C->SetMaterial(0, RealSea);
				C->SetAffectDynamicIndirectLighting(true);
			}
		}
		else if (C->GetName().StartsWith(TEXT("Island")) && AnimeSand && RealSand)
		{
			if (bEnabled && Now == RealSand) C->SetMaterial(0, AnimeSand);
			else if (!bEnabled && Now == AnimeSand) C->SetMaterial(0, RealSand);
		}
	}
}

void AEFPToonLook::ApplySky(bool bOn)
{
	UWorld* World = GetWorld();
	UMaterialInterface* M = bOn ? LoadObject<UMaterialInterface>(nullptr, SkyPath) : nullptr;
	if (M && !SkySphere)
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			SkySphere = NewObject<UStaticMeshComponent>(this, TEXT("AnimeSky"));
			SkySphere->SetStaticMesh(Sphere);
			MakeScenery(SkySphere);
			SkySphere->SetupAttachment(RootComponent);
			SkySphere->RegisterComponent();
			SkySphere->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
			SkySphere->SetWorldScale3D(FVector(SkySphereScale));
		}
	if (SkySphere)
	{
		if (M) SkySphere->SetMaterial(0, M);
		SkySphere->SetVisibility(M != nullptr);
	}

	// The volumetric clouds would draw over the painting (and, merely hidden, still cast their shadows in blotches
	// over the island) and the sea haze would grey it out: their components go invisible and the sun stops casting
	// cloud shadows while the look is on.
	auto ShowSkyExtras = [](AActor* A, bool bShow)
	{
		A->SetActorHiddenInGame(!bShow);
		TInlineComponentArray<USceneComponent*> Comps(A);
		for (USceneComponent* C : Comps)
			if (C && (C->IsA<UVolumetricCloudComponent>() || C->IsA<UExponentialHeightFogComponent>())) C->SetVisibility(bShow);
	};
	if (M && HiddenForSky.Num() == 0)
		for (TActorIterator<AActor> It(World); It; ++It)
			if (It->IsA<AVolumetricCloud>() || It->IsA<AExponentialHeightFog>())
			{
				ShowSkyExtras(*It, false);
				HiddenForSky.Add(*It);
			}
	if (!M)
	{
		for (AActor* A : HiddenForSky)
			if (A) ShowSkyExtras(A, true);
		HiddenForSky.Reset();
	}
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
		if (It->GetWorld() == World)
		{
			if (M && It->bCastCloudShadows) { It->bCastCloudShadows = false; It->MarkRenderStateDirty(); NoCloudShadow.Add(*It); }
			else if (!M && NoCloudShadow.Contains(*It)) { It->bCastCloudShadows = true; It->MarkRenderStateDirty(); }
		}
	if (!M) NoCloudShadow.Reset();

	// No aerial perspective: a cartoon draws the far sea and island as crisp as the near ones.
	for (TActorIterator<AActor> It(World); It; ++It)
		if (USkyAtmosphereComponent* Atmo = It->FindComponentByClass<USkyAtmosphereComponent>())
		{
			if (M && SavedAerialScale < 0.f) SavedAerialScale = Atmo->AerialPespectiveViewDistanceScale;
			if (M) Atmo->SetAerialPespectiveViewDistanceScale(0.f);
			else if (SavedAerialScale >= 0.f) Atmo->SetAerialPespectiveViewDistanceScale(SavedAerialScale);
		}
	if (!M) SavedAerialScale = -1.f;
}
