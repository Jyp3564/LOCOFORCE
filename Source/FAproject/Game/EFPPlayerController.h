// Keys from the spec's 조작 table, read with plain key bindings for now. Any key or a left click skips the observe
// shot and the sortie cut; on the character select and the result screen the cursor comes out for the HUD's
// bodies and buttons (the character select also takes A / D, the arrows, Q / E, the wheel, 1-3, Space and Enter). Esc pauses and opens the settings screen (UEFPSettingsWidget, Post's layout; 2026-12-03).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "EFPPlayerController.generated.h"

UCLASS()
class FAPROJECT_API AEFPPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AEFPPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void Gauge();
	void PickKick();
	void PickKatana();
	void PrevWeapon();
	void NextWeapon();
	void KeyE();
	void Attack();
	void AnyKey(FKey Key);
	void Restart();
	void Next();
	void ToggleMenu();
	void JumpTo(int32 Index);
	void ToggleToonLook();
	void CycleShake();
	/** The character select: step along the row (A / D, the arrows), pick by number (1-3). */
	void StepCharacter(int32 Step);
	void PickCharacter(int32 Index);
	void ApplyCursor(bool bFree);

	/** The title screen: up / down the menu (W / S, the arrows). */
	void StepTitle(int32 Step);

public:
	bool IsMenuOpen() const { return SettingsMenu != nullptr; }
	class UEFPSettingsWidget* GetSettings() const { return SettingsMenu; }
	/** The title's 설정: the Esc menu (closed again with Esc). */
	void OpenSettings() { if (!IsMenuOpen()) ToggleMenu(); }

private:
	/** Esc: the settings screen (UEFPSettingsWidget, Post's layout, 2026-12-03) over the paused game; Esc again closes it. */
	UPROPERTY(Transient)
	TObjectPtr<class UEFPSettingsWidget> SettingsMenu;
	/** The screen has gone: unpause, the input back. */
	void CloseSettingsDone();
	bool bCursorFree = false;
};
