#include "Game/EFPMakeMapCommandlet.h"
#include "Game/EFPGameMode.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "GameFramework/WorldSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogEFPMakeMap, Log, All);

UEFPMakeMapCommandlet::UEFPMakeMapCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

namespace
{
	// A real sky over the sea (the user, 11-18): volumetric clouds in the atmosphere (the engine's simple cloud layer,
	// 2-6 km up), and a thin sea haze that softens the horizon where the sea meets the sky.
	void AddSkyAndHaze(UWorld* World, const FActorSpawnParameters& P)
	{
		if (AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator, P))
		{
			if (UVolumetricCloudComponent* C = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
			{
				C->SetLayerBottomAltitude(2.f);
				C->SetLayerHeight(4.f);
			}
#if WITH_EDITOR
			Clouds->SetActorLabel(TEXT("VolumetricClouds"));
#endif
		}
		if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, -200), FRotator::ZeroRotator, P))
			if (UExponentialHeightFogComponent* F = Fog->GetComponent())
			{
				F->SetFogDensity(0.004f);
				F->SetFogHeightFalloff(0.12f);
				F->SetStartDistance(30000.f); // clear around the island and the train, hazy toward the horizon
				F->SetFogInscatteringColor(FLinearColor(0.45f, 0.6f, 0.75f));
			}
	}
}

int32 UEFPMakeMapCommandlet::Main(const FString& Params)
{
	// -Dev: the dev test level (the same sky; AEFPGameMode knows it by its name and gives it the F1 / F2 menus).
	const bool bDev = FParse::Param(*Params, TEXT("Dev"));
	const TCHAR* Map = bDev ? DevMapPackage : UEFPMakeMapCommandlet::MapPackage;
	// The map exists: bring its sky up to date in place (fog and clouds replaced), keeping everything else in it.
	const FString Existing = FPackageName::LongPackageNameToFilename(Map, FPackageName::GetMapPackageExtension());
	if (FPaths::FileExists(Existing))
	{
		UPackage* Pkg = LoadPackage(nullptr, Map, LOAD_None);
		UWorld* World = Pkg ? UWorld::FindWorldInPackage(Pkg) : nullptr;
		if (!World)
		{
			UE_LOG(LogEFPMakeMap, Error, TEXT("Could not load %s"), Map);
			return 1;
		}
		World->WorldType = EWorldType::Editor;
		World->AddToRoot();
		if (!World->bIsWorldInitialized)
			World->InitWorld(UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false)
				.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).EnableTraceCollision(false).SetTransactional(false)
				.CreateFXSystem(false));
		World->UpdateWorldComponents(true, true);
		TArray<AActor*> Old;
		for (AActor* A : World->PersistentLevel->Actors)
			if (A && (A->IsA<AExponentialHeightFog>() || A->IsA<AVolumetricCloud>())) Old.Add(A);
		for (AActor* A : Old) World->DestroyActor(A);
		FActorSpawnParameters P;
		P.ObjectFlags = RF_Transactional;
		AddSkyAndHaze(World, P);
		Pkg->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GError;
		const bool bSaved = UPackage::SavePackage(Pkg, World, *Existing, Args);
		UE_LOG(LogEFPMakeMap, Display, TEXT("%s %s (sky updated: %d old actors replaced)"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Existing, Old.Num());
		World->RemoveFromRoot();
		return bSaved ? 0 : 1;
	}

	UPackage* Pkg = CreatePackage(Map);
	Pkg->FullyLoad();
	UWorld* World = UWorld::CreateWorld(EWorldType::Inactive, false, FName(*FPackageName::GetShortName(Map)), Pkg);
	if (!World)
	{
		UE_LOG(LogEFPMakeMap, Error, TEXT("Could not create the world"));
		return 1;
	}
	World->SetFlags(RF_Public | RF_Standalone);

	FActorSpawnParameters P;
	P.ObjectFlags = RF_Transactional;

	// Sun: high afternoon light from behind the rail's left, so the structure reads from the front bearing.
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 5000), FRotator(-45.f, 35.f, 0.f), P);
	if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(8.f);
		L->SetAtmosphereSunLight(true);
	}

	AActor* Sky = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	USkyAtmosphereComponent* Atmo = NewObject<USkyAtmosphereComponent>(Sky, TEXT("SkyAtmosphere"), RF_Transactional);
	Sky->SetRootComponent(Atmo);
	Sky->AddInstanceComponent(Atmo);
	Atmo->RegisterComponent();
#if WITH_EDITOR
	Sky->SetActorLabel(TEXT("SkyAtmosphere"));
#endif

	ASkyLight* SkyLight = World->SpawnActor<ASkyLight>(FVector(0, 0, 1000), FRotator::ZeroRotator, P);
	if (USkyLightComponent* S = SkyLight->GetLightComponent())
	{
		S->SetMobility(EComponentMobility::Movable);
		S->bRealTimeCapture = true;
	}

	AddSkyAndHaze(World, P);

	World->GetWorldSettings()->DefaultGameMode = AEFPGameMode::StaticClass();

	FAssetRegistryModule::AssetCreated(World);
	Pkg->MarkPackageDirty();
	const FString File = FPackageName::LongPackageNameToFilename(Map, FPackageName::GetMapPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.Error = GError;
	const bool bSaved = UPackage::SavePackage(Pkg, World, *File, Args);
	UE_LOG(LogEFPMakeMap, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
	World->DestroyWorld(false);
	return bSaved ? 0 : 1;
}
