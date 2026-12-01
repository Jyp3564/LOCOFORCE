// Sets up the 강화 NPC's hammer for adjusting by hand (the user, 2026-12-01), as EFPMakeKatanaGrip does the katana:
//  - the ForgeHammer socket on her skeleton, on the hammer hand, started from where the code held the hammer (its
//    grip, turn and size: AEFPForgeNpcRig::DefaultSocket); an existing one is KEPT unless -ResetSocket;
//  - the hammer pinned to that socket as the skeleton's preview attachment, so in her skeleton / mesh editor the
//    hammer moves as the socket is moved;
//  - the level /Game/EFP/Maps/EFP_ForgeNpc (kept if it exists, unless -ResetMap): a floor, light, a block as tall as
//    the anvil's top and one BP_ForgeNpcRig (Tools/Forge/make_forge_npc_bp.py; run that first) playing the strikes.
//   UnrealEditor-Cmd.exe FAproject.uproject -run=EFPMakeForgeNpc [-ResetSocket] [-ResetMap]

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "EFPMakeForgeNpcCommandlet.generated.h"

UCLASS()
class FAPROJECT_API UEFPMakeForgeNpcCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UEFPMakeForgeNpcCommandlet();
	virtual int32 Main(const FString& Params) override;

	static constexpr const TCHAR* MapPackage = TEXT("/Game/EFP/Maps/EFP_ForgeNpc");
};
