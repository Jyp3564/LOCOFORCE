// The 강화 NPC with her hammer in hand, for setting the grip by hand (the user, 2026-12-01: "npc bp로 손 소켓과 망치
// 준비해 내가 조절할테니까"), as AEFPKatanaGripRig is for the katana:
//  - the ForgeHammer socket on her skeleton (on the hammer hand; made by -run=EFPMakeForgeNpc from the numbers the
//    code placed the hammer by, then the user's): where the hammer sits in the hand, how it is turned, how big it is;
//  - this actor, as BP_ForgeNpcRig (Tools/Forge/make_forge_npc_bp.py): her body in the pack's idle and the Hammer
//    component on that socket. The component's own mesh and its place on the socket can be changed in the Blueprint.
// The game (AEFPForge) hangs the same mesh on the same socket with the same offset, and her strike brings the head of
// wherever the hammer then is down onto the anvil - so what is set here is what the game shows.
// PreviewTime scrubs through the two strikes (-1: the idle), bPlay loops them.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPForgeNpcRig.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;

UCLASS()
class FAPROJECT_API AEFPForgeNpcRig : public AActor
{
	GENERATED_BODY()

public:
	AEFPForgeNpcRig();

	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Forge")
	TObjectPtr<USkeletalMeshComponent> Body;
	/** The hammer, on the ForgeHammer socket. Its mesh and its place on the socket are what the game uses. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Forge")
	TObjectPtr<UStaticMeshComponent> Hammer;

	/** Seconds into the two strikes to hold her at (0.3 cocked, 0.42 the blow, 0.51 the bounce...); under 0: the idle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge")
	float PreviewTime = -1.f;
	/** The two strikes over and over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge")
	bool bPlay = false;
	/** Where the hammer's head lands, from her feet (her own space: +Y in front of her, cm). The game: the anvil's top. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge")
	FVector PreviewTarget = FVector(0.0, 55.0, 141.0);

	static FName SocketName() { return TEXT("ForgeHammer"); }
	static constexpr const TCHAR* RigClass = TEXT("/Game/EFP/Dev/BP_ForgeNpcRig.BP_ForgeNpcRig_C");
	/** The hammer's mesh and its place on the socket as the Blueprint has them (the C++ defaults without it). */
	static void HammerOnSocket(UStaticMesh*& OutMesh, FTransform& OutOnSocket);
	/** The socket the code's own numbers (FEFPTuning ForgeHammer*) give, in the hammer hand's space - its start. */
	static FTransform DefaultSocket(const UStaticMesh* HammerMesh);
	/** The far end of the hammer's head, in its mesh's space (its handle runs along +Z). */
	static FVector HeadPoint(const UStaticMesh* HammerMesh);
	/** The hammer's head from the hammer hand's bone, in the bone's space, as the two stand now (zero: not known). */
	static FVector MeasureHead(const USkeletalMeshComponent* InBody, const UStaticMeshComponent* InHammer);

private:
	float Played = 0.f;
};
