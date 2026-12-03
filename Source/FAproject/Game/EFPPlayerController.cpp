#include "Game/EFPPlayerController.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPCameraManager.h"
#include "Player/EFPPlayer.h"
#include "Components/InputComponent.h"
#include "Blueprint/UserWidget.h"
#include "Game/EFPSettingsWidget.h"
#include "Game/EFPRecords.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "Widgets/SWindow.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"

namespace
{
	AEFPGameMode* Mode(const AActor* A)
	{
		return A && A->GetWorld() ? A->GetWorld()->GetAuthGameMode<AEFPGameMode>() : nullptr;
	}

	// Flying: the mouse held by the game, the cursor hidden. A click that finds the viewport without the mouse captured
	// (after the Esc menu, a result screen, the window losing focus, ...) still counts: FInputModeGameOnly's default
	// (bConsumeCaptureMouseDown) spent that click on taking the capture back - the attack click that "did nothing"
	// (playtest 2026-12-03: "마우스를 막 움직인 직후 클릭하면 발사가 안 됨"). SceneViewport.cpp OnMouseButtonDown.
	FInputModeGameOnly GameInputMode()
	{
		return FInputModeGameOnly().SetConsumeCaptureMouseDown(false);
	}
}

AEFPPlayerController::AEFPPlayerController()
{
	PlayerCameraManagerClass = AEFPCameraManager::StaticClass();
	bEnableClickEvents = true;
}

void AEFPPlayerController::BeginPlay()
{
	Super::BeginPlay();
	// the settings screen's saved mouse speed and volume (2026-12-03)
	if (IsLocalController() && !GIsAutomationTesting)
		if (const UEFPRecords* R = UEFPRecords::Load())
		{
			UEFPRecords::LiveMouseSensitivity() = FMath::Clamp(R->MouseSensitivity, 0.25f, 3.f);
			UEFPRecords::ApplyMasterVolume(R->MasterVolume);
		}
	bCursorFree = false;
	bShowMouseCursor = false;
	SetInputMode(GameInputMode());
}

void AEFPPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AEFPPlayerController::Gauge);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AEFPPlayerController::Attack);
	// (R, the stage again, is gone with the roguelike rules, 2026-11-26: a stage not cleared ends the run.)
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &AEFPPlayerController::Next);
	InputComponent->BindKey(EKeys::N, IE_Pressed, this, &AEFPPlayerController::Next);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AEFPPlayerController::ToggleMenu).bExecuteWhenPaused = true;
	// 1 / 2, Q / E and the wheel: the menus (title, character select, boss cards, dev). They picked the weapon while
	// scouting until 2026-12-03 - each character keeps her own now (the user), so there they do nothing.
	for (const FKey& K : { EKeys::One, EKeys::NumPadOne })
		InputComponent->BindKey(K, IE_Pressed, this, &AEFPPlayerController::PickKick);
	for (const FKey& K : { EKeys::Two, EKeys::NumPadTwo })
		InputComponent->BindKey(K, IE_Pressed, this, &AEFPPlayerController::PickKatana);
	for (const FKey& K : { EKeys::Q, EKeys::MouseScrollUp })
		InputComponent->BindKey(K, IE_Pressed, this, &AEFPPlayerController::PrevWeapon);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AEFPPlayerController::NextWeapon);
	// E: in the glide the character's ability (2026-11-26), else the next weapon
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AEFPPlayerController::KeyE);
	// The character select: A / D and the arrows step along the row (A / D steer otherwise: read as held, not pressed),
	// 3 picks the third (1 and 2 go through PickKick / PickKatana).
	auto Bind = [this](const FKey& K, void (AEFPPlayerController::*Fn)(int32), int32 Arg)
	{
		FInputKeyBinding B(FInputChord(K), IE_Pressed);
		B.bConsumeInput = false; // (A / D still steer, read as held)
		B.KeyDelegate.GetDelegateForManualSet().BindUObject(this, Fn, Arg);
		InputComponent->KeyBindings.Add(B);
	};
	for (const FKey& K : { EKeys::A, EKeys::Left }) Bind(K, &AEFPPlayerController::StepCharacter, -1);
	for (const FKey& K : { EKeys::D, EKeys::Right }) Bind(K, &AEFPPlayerController::StepCharacter, 1);
	for (const FKey& K : { EKeys::Three, EKeys::NumPadThree }) Bind(K, &AEFPPlayerController::PickCharacter, 2);
	for (const FKey& K : { EKeys::Four, EKeys::NumPadFour }) Bind(K, &AEFPPlayerController::PickCharacter, 3);
	// The title: W / S and the arrows up and down the menu (W / S steer otherwise, read as held).
	for (const FKey& K : { EKeys::W, EKeys::Up }) Bind(K, &AEFPPlayerController::StepTitle, -1);
	for (const FKey& K : { EKeys::S, EKeys::Down }) Bind(K, &AEFPPlayerController::StepTitle, 1);
	// T: the anime look (AEFPToonLook) off / on, for comparison.
	InputComponent->BindKey(EKeys::T, IE_Pressed, this, &AEFPPlayerController::ToggleToonLook);
	// H: the screen shake full / half / off (2026-11-26) - in the Esc menu too (the game is paused there).
	InputComponent->BindKey(EKeys::H, IE_Pressed, this, &AEFPPlayerController::CycleShake).bExecuteWhenPaused = true;
	// Any other key skips the observe shot / sortie cut / summary (the keys above still do their own thing as well;
	// Space does its own: skip, sortie or the gauge, never two at once).
	FInputKeyBinding Any(FInputChord(EKeys::AnyKey), IE_Pressed);
	Any.bConsumeInput = false;
	Any.KeyDelegate.GetDelegateWithKeyForManualSet().BindUObject(this, &AEFPPlayerController::AnyKey);
	InputComponent->KeyBindings.Add(Any);
	// F1..F10: stage shortcuts (development). Not in the shipped game (the user, 2026-12-01: they jumped a player
	// straight to any stage).
#if !UE_BUILD_SHIPPING
	const FKey FKeys[] = { EKeys::F1, EKeys::F2, EKeys::F3, EKeys::F4, EKeys::F5, EKeys::F6, EKeys::F7, EKeys::F8, EKeys::F9, EKeys::F10 };
	for (int32 i = 0; i < 10; i++)
	{
		FInputKeyBinding B(FInputChord(FKeys[i]), IE_Pressed);
		B.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &AEFPPlayerController::JumpTo, i);
		InputComponent->KeyBindings.Add(B);
	}
#endif
}

void AEFPPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	// The cursor comes out on the result screen (its buttons) and in the Esc menu.
	const AEFPGameMode* M = Mode(this);
	ApplyCursor(IsMenuOpen() || (M && (M->IsDevMenuOpen() || M->GetFlowState() == EEFPFlowState::Result || M->GetFlowState() == EEFPFlowState::Select
		|| M->GetFlowState() == EEFPFlowState::Title || M->GetFlowState() == EEFPFlowState::Upgrade)));

	AEFPPlayer* P = Cast<AEFPPlayer>(GetPawn());
	if (!P || IsMenuOpen()) return;
	if (M && M->IsDevMenuOpen())
	{
		// (the dev menus take the keys: nothing steers under them)
		P->SetSteer(FVector2D::ZeroVector);
		return;
	}
	const float X = (IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::A) ? 1.f : 0.f);
	float Y = (IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::S) ? 1.f : 0.f);
#if !UE_BUILD_SHIPPING
	// Dev: -EFPAutoDive=a:b holds W from a to b seconds into the flight (a dev run's dive: the glide comes in lower).
	{
		static const FVector2D Dive = []
		{
			FString S, A, B;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPAutoDive="), S) && S.Split(TEXT(":"), &A, &B)) return FVector2D(FCString::Atof(*A), FCString::Atof(*B));
			return FVector2D(-1.0, -1.0);
		}();
		if (Dive.Y > 0.0 && M && M->GetFlowState() == EEFPFlowState::InFlight && P->GetState() == EEFPPlayerState::Gliding
			&& M->GetPhaseElapsed() >= Dive.X && M->GetPhaseElapsed() < Dive.Y)
			Y = 1.f;
	}
#endif
	P->SetSteer(FVector2D(X, Y));
	// The summary: A / D swing the train round to the next bearing (Space decides it).
	if (AEFPGameMode* GM = Mode(this); GM && GM->GetFlowState() == EEFPFlowState::Summary) GM->TurnTrain(X, DeltaTime);
	float DX = 0.f, DY = 0.f;
	GetInputMouseDelta(DX, DY);
	if (!bCursorFree) P->AddLook(DX * UEFPRecords::LiveMouseSensitivity(), DY * UEFPRecords::LiveMouseSensitivity());
}

void AEFPPlayerController::ApplyCursor(bool bFree)
{
	if (bFree == bCursorFree) return;
	bCursorFree = bFree;
	bShowMouseCursor = bFree;
	if (bFree) SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	else SetInputMode(GameInputMode());
}

namespace
{
	/** 1 / 2 / 3 on the result screen (a boss's pick of three, then the weapon for 무기 강화 +1) and on the upgrade
	 *  screen (the weapon). True when taken there. */
	bool NumberKey(AEFPGameMode* M, int32 Index)
	{
		if (M->GetFlowState() == EEFPFlowState::Upgrade)
		{
			if (Index < 2) M->PickUpgradeWeapon(Index == 0 ? EEFPWeapon::Kick : EEFPWeapon::Katana);
			return true;
		}
		if (M->GetFlowState() == EEFPFlowState::Result && M->IsRewardPending())
		{
			if (M->IsRewardPickingWeapon()) { if (Index < 2) M->ChooseRewardWeapon(Index == 0 ? EEFPWeapon::Kick : EEFPWeapon::Katana); }
			else M->ChooseReward((EEFPBossReward)Index);
			return true;
		}
		return false;
	}
}

void AEFPPlayerController::PickKick()
{
	if (AEFPGameMode* M = Mode(this))
	{
		if (M->IsDevMenuOpen()) { M->DevPickWeapon(EEFPWeapon::Kick); return; }
		if (NumberKey(M, 0)) return;
		if (M->GetFlowState() == EEFPFlowState::Select) M->PickCharacter(0);
		else if (M->GetFlowState() == EEFPFlowState::Title) M->PickTitle(0);
		else M->ChooseWeapon(EEFPWeapon::Kick);
	}
}

void AEFPPlayerController::PickKatana()
{
	if (AEFPGameMode* M = Mode(this))
	{
		if (M->IsDevMenuOpen()) { M->DevPickWeapon(EEFPWeapon::Katana); return; }
		if (NumberKey(M, 1)) return;
		if (M->GetFlowState() == EEFPFlowState::Select) M->PickCharacter(1);
		else if (M->GetFlowState() == EEFPFlowState::Title) M->PickTitle(1);
		else M->ChooseWeapon(EEFPWeapon::Katana);
	}
}

void AEFPPlayerController::StepCharacter(int32 Step)
{
	if (AEFPGameMode* M = Mode(this))
	{
		if (M->IsDevMenuOpen()) { if (!IsMenuOpen()) M->DevMenuStep(Step, 0); }
		else M->StepCharacter(Step);
	}
}

void AEFPPlayerController::PickCharacter(int32 Index)
{
	if (AEFPGameMode* M = Mode(this))
	{
		if (M->IsDevMenuOpen()) return;
		if (NumberKey(M, Index)) return;
		if (M->GetFlowState() == EEFPFlowState::Title) M->PickTitle(Index);
		else M->PickCharacter(Index);
	}
}

void AEFPPlayerController::StepTitle(int32 Step)
{
	if (AEFPGameMode* M = Mode(this); M && !IsMenuOpen())
	{
		if (M->IsDevMenuOpen()) M->DevMenuStep(0, Step);
		else if (M->GetFlowState() == EEFPFlowState::Select) M->ShowAllCharacters(); // (W / S: back to the wide shot of the bench)
		else M->StepTitle(Step);
	}
}

void AEFPPlayerController::PrevWeapon()
{
	if (AEFPGameMode* M = Mode(this); M && !M->IsDevMenuOpen()) M->CycleWeapon(-1);
}

void AEFPPlayerController::NextWeapon()
{
	if (AEFPGameMode* M = Mode(this); M && !M->IsDevMenuOpen()) M->CycleWeapon(1);
}

void AEFPPlayerController::KeyE()
{
	// (E in the glide is the character's ability, 2026-11-26; on the train it still steps the weapon)
	if (AEFPGameMode* M = Mode(this); M && !M->IsDevMenuOpen())
	{
		if (M->GetFlowState() == EEFPFlowState::InFlight) M->UseAbility();
		else M->CycleWeapon(1);
	}
}

void AEFPPlayerController::Gauge()
{
	// Space: skips a cut, sorties from the train, or (on the rail) judges the gauge - one of them per press.
	if (AEFPGameMode* M = Mode(this))
	{
		if (M->IsDevMenuOpen()) { M->DevMenuConfirm(); return; }
		switch (M->GetFlowState())
		{
		case EEFPFlowState::Select: M->ConfirmCharacter(); return;
		case EEFPFlowState::Title: M->ChooseTitle(); return;
		case EEFPFlowState::Scout: M->ConfirmSortie(); return;
		case EEFPFlowState::Observe:
		case EEFPFlowState::Sortie:
		case EEFPFlowState::Summary: M->SkipCinematic(); return;
		default: break;
		}
	}
	if (AEFPPlayer* P = Cast<AEFPPlayer>(GetPawn())) P->PressGauge();
}

void AEFPPlayerController::Attack()
{
	// (a click under a dev menu is the menu's: the HUD's hit boxes)
	if (const AEFPGameMode* M = Mode(this); M && M->IsDevMenuOpen()) return;
	if (AEFPPlayer* P = Cast<AEFPPlayer>(GetPawn())) P->PressAttack();
}

void AEFPPlayerController::AnyKey(FKey Key)
{
	if (Key == EKeys::Escape || Key == EKeys::SpaceBar || (Key.IsMouseButton() && Key != EKeys::LeftMouseButton)) return;
	// (the dev level: its menus take the keys, and F1 / F2 open them without skipping anything)
	if (const AEFPGameMode* M = Mode(this); M && M->IsDevLevel() && (M->IsDevMenuOpen() || Key == EKeys::F1 || Key == EKeys::F2)) return;
	// (not the summary: A / D pick the bearing there, and only Space decides it)
	if (AEFPGameMode* M = Mode(this); M && M->GetFlowState() != EEFPFlowState::Summary) M->SkipCinematic();
}

void AEFPPlayerController::Restart()
{
	if (AEFPGameMode* M = Mode(this); M && M->GetFlowState() != EEFPFlowState::Select && M->GetFlowState() != EEFPFlowState::Title)
		M->RestartStage();
}

void AEFPPlayerController::Next()
{
	if (AEFPGameMode* M = Mode(this))
	{
		if (M->IsDevMenuOpen()) M->DevMenuConfirm();
		else if (M->GetFlowState() == EEFPFlowState::Select) M->ConfirmCharacter();
		else if (M->GetFlowState() == EEFPFlowState::Title) M->ChooseTitle();
		else M->NextStage();
	}
}

void AEFPPlayerController::JumpTo(int32 Index)
{
	AEFPGameMode* M = Mode(this);
	if (!M || IsMenuOpen()) return;
	// The dev test level: F1 the stage list, F2 the 강화 levels (the other F keys do nothing there).
	if (M->IsDevLevel())
	{
		if (Index == 0) M->ToggleDevMenu(AEFPGameMode::EDevMenu::Stages);
		else if (Index == 1) M->ToggleDevMenu(AEFPGameMode::EDevMenu::Levels);
		return;
	}
	M->LoadStage(Index);
}

void AEFPPlayerController::ToggleToonLook()
{
	if (AEFPGameMode* M = Mode(this)) M->ToggleToonLook();
}

void AEFPPlayerController::CycleShake()
{
	if (AEFPGameMode* M = Mode(this)) M->CycleShake();
}

void AEFPPlayerController::ToggleMenu()
{
	// (Esc closes a dev menu first)
	if (AEFPGameMode* M = Mode(this); M && M->IsDevMenuOpen() && !SettingsMenu)
	{
		M->CloseDevMenu();
		return;
	}
	if (SettingsMenu)
	{
		// (Close puts back what was not applied, then calls CloseSettingsDone)
		SettingsMenu->Close();
		return;
	}
	if (!IsLocalController()) return;
	// The rows show the window as it is now (a -windowed run is not fullscreen, whatever was saved).
	if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		if (GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid() && GEngine->GameViewport->Viewport)
		{
			GUS->SetFullscreenMode(GEngine->GameViewport->GetWindow()->GetWindowMode());
			GUS->SetScreenResolution(GEngine->GameViewport->Viewport->GetSizeXY());
		}
	// 2026-12-03: our own screen laid out as Post's (UEFPSettingsWidget), in place of SIMPLE GRAPHICS MENU's
	SettingsMenu = CreateWidget<UEFPSettingsWidget>(this, UEFPSettingsWidget::StaticClass());
	if (!SettingsMenu) return;
	const AEFPGameMode* M = Mode(this);
	SettingsMenu->bInGame = !(M && (M->GetFlowState() == EEFPFlowState::Title));
	SettingsMenu->OnClosed = [this]() { CloseSettingsDone(); };
	SettingsMenu->AddToViewport(100);
	SetPause(true);
	ApplyCursor(true);
}

void AEFPPlayerController::CloseSettingsDone()
{
	SettingsMenu = nullptr;
	SetPause(false);
	const AEFPGameMode* M = Mode(this);
	const bool bFree = M && (M->GetFlowState() == EEFPFlowState::Result || M->GetFlowState() == EEFPFlowState::Title
		|| M->GetFlowState() == EEFPFlowState::Select || M->GetFlowState() == EEFPFlowState::Upgrade);
	bCursorFree = !bFree; // so ApplyCursor sets the input mode again
	ApplyCursor(bFree);
}
