// Writes the game map /Game/EFP/Maps/EFP_Main: sun, sky, sky light and fog, with AEFPGameMode as the world's game
// mode (the stage, rail and trooper are spawned by the game mode at play). Re-running overwrites it.
//   UnrealEditor-Cmd.exe FAproject.uproject -run=EFPMakeMap
//   UnrealEditor-Cmd.exe FAproject.uproject -run=EFPMakeMap -Dev   (the dev test level, /Game/EFP/Maps/EFP_DevTest)

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "EFPMakeMapCommandlet.generated.h"

UCLASS()
class FAPROJECT_API UEFPMakeMapCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UEFPMakeMapCommandlet();
	virtual int32 Main(const FString& Params) override;

	static constexpr const TCHAR* MapPackage = TEXT("/Game/EFP/Maps/EFP_Main");
	/** -Dev: the dev test level (F1 every stage, F2 every 강화 level; AEFPGameMode::IsDevLevel). */
	static constexpr const TCHAR* DevMapPackage = TEXT("/Game/EFP/Maps/EFP_DevTest");
};
