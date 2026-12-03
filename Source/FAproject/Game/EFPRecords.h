// What the game keeps between sessions: the character picked last and the screen shake setting. (The per-stage best
// stars and scores are gone with the roguelike rules, 2026-11-26; saves that have them load fine and drop them.)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "EFPRecords.generated.h"

UCLASS()
class FAPROJECT_API UEFPRecords : public USaveGame
{
	GENERATED_BODY()

public:
	/** The character picked last on the select screen (EFPAssets character Id; empty: the first). */
	UPROPERTY()
	FString Character;

	/** The screen shake setting (H): 2 full, 1 half, 0 off. Saves from before it have none and read as full. */
	UPROPERTY()
	int32 ShakeLevel = 2;

	/** The settings screen's (2026-12-03, Post's layout): the mouse look's speed (x the tuned one) and the master volume
	 *  (0..1). Saves from before have neither and read as 1. */
	UPROPERTY()
	float MouseSensitivity = 1.f;
	UPROPERTY()
	float MasterVolume = 1.f;

	/** What the game uses now (set from the save at start, and by the settings screen). */
	static float& LiveMouseSensitivity();
	static float& LiveMasterVolume();
	/** Puts the master volume on the audio device. */
	static void ApplyMasterVolume(float Volume);

	static constexpr const TCHAR* Slot = TEXT("EFPRecords");

	/** The saved settings, or a fresh set. */
	static UEFPRecords* Load();
	void Save();
};
