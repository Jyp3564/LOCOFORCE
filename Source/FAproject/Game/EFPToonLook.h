// The game's anime look (the user, 2026-11-19, with a reference picture: "이 카툰풍을 제대로 만들어줘" - our own
// shaders, the Fab toon packs only as references). Tools/Env/make_anime_look.py builds the three materials:
// - M_EFP_AnimePost on an unbound volume: two flat light tones, simplified albedo, ink lines (see the script);
// - M_EFP_AnimeSky on a sky sphere: cobalt gradient, crisp cumulus, cirrus;
// - M_EFP_AnimeOcean on the stage's sea in place of M_EFP_Ocean (shallows and surf round the island, worked out from
//   the island's own height formula), and M_EFP_AnimeSand on the island in place of M_EFP_Sand;
// - characters (EFP::CharacterStencil: the trooper, standing villains) get bolder lines, warm shade and a rim.
// The volume also drops the film tone curve, AO, vignette and grain, so the colours land as written; the sea haze,
// the volumetric clouds and the atmosphere's aerial perspective are off while the look is on.
// On by default; T toggles it for comparison; -EFPToon=Off starts without it.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPToonLook.generated.h"

class APostProcessVolume;
class UStaticMeshComponent;

UCLASS()
class FAPROJECT_API AEFPToonLook : public AActor
{
	GENERATED_BODY()

public:
	AEFPToonLook();

	void SetEnabled(bool bOn);
	bool IsEnabled() const { return bEnabled; }
	/** After the stage is (re)built: its sea takes the look's water (or the realistic one back). */
	void ApplyToStage(AActor* Stage);

private:
	void ApplySky(bool bOn);

	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> Volume;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SkySphere;
	/** The map's volumetric clouds and sea haze, hidden while the look is on. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> HiddenForSky;
	/** Suns whose cloud shadows were turned off for the look (turned back on with it). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UDirectionalLightComponent>> NoCloudShadow;
	TWeakObjectPtr<AActor> LastStage;

	bool bEnabled = false;
	/** The atmosphere's aerial perspective scale from before (-1: none saved). */
	float SavedAerialScale = -1.f;
};
