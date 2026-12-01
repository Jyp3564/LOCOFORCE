// Sets up the katana grip for adjusting by hand (the user, 2026-11-24):
//  - the KatanaGrip socket on the trooper's skeleton (on hand_r, started from the grip worked out of the reference pose;
//    an existing one is kept unless -ResetGrip), the game's sword hangs from it;
//  - the katana pinned to that socket as the skeleton's preview attachment, so in SK_Tester's skeleton / mesh editor the
//    sword moves as the socket is moved;
//  - the level /Game/EFP/Maps/EFP_KatanaGrip (kept if it exists, unless -ResetMap): a floor and light and three
//    BP_KatanaGripRig (Tools/Anim/make_katana_grip_bp.py) in the katana stance, the glide and the strike.
//   UnrealEditor-Cmd.exe FAproject.uproject -run=EFPMakeKatanaGrip [-ResetGrip] [-ResetMap]

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "EFPMakeKatanaGripCommandlet.generated.h"

UCLASS()
class FAPROJECT_API UEFPMakeKatanaGripCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UEFPMakeKatanaGripCommandlet();
	virtual int32 Main(const FString& Params) override;

	static constexpr const TCHAR* MapPackage = TEXT("/Game/EFP/Maps/EFP_KatanaGrip");
	static constexpr const TCHAR* RigClass = TEXT("/Game/EFP/Dev/BP_KatanaGripRig.BP_KatanaGripRig_C");
};
