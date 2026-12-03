// The settings screen (Esc, and the title's SETTINGS), 2026-12-03: the user, "우리 setting ui 이것도 좀...내 post 폴더에
// 있는 게임의 셋팅처럼 화면 구성을 다시 해보자" - laid out as Post's (Documents/GitHub/Post, UDBLSettingsWidget): one
// 1280 x 900 design grid scaled to fit, a striped edge along the top, the title, Main Menu / Quit Game at the top right
// (over the game only; a second press within ConfirmSeconds does it), four tabs (Game Play, Controls, Audio, Graphic),
// the page under them, and Back - a line - Reset / Apply along the bottom. In this game's own look: the navy circuit
// panel of MenuBuilderCarousel, the orange accent, Kenvector Future (it replaces SIMPLE GRAPHICS MENU's WBP_MenuSettings).
//
// What it sets is what the game had: the graphics the old menu set (window mode, resolution, frame rate limit,
// resolution scale, overall and per-group quality) plus VSync; the screen shake (H); the mouse look's speed and the
// master volume (UEFPRecords). The keys are listed, not rebound (the game's keys are fixed).
// Game Play and Audio changes are tried out at once and kept by Apply (Reset / Back / Esc put them back); graphics are
// applied and saved as they change (as Post's).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EFPSettingsWidget.generated.h"

class UButton;
class UTextBlock;
class UVerticalBox;
class UWidgetSwitcher;
class UFont;

/** Bridges the dynamic click / slider events to C++ lambdas. */
UCLASS()
class FAPROJECT_API UEFPSettingsEventProxy : public UObject
{
	GENERATED_BODY()
public:
	TFunction<void()> OnClick;
	TFunction<void(float)> OnValue;
	UFUNCTION() void Click() { if (OnClick) OnClick(); }
	UFUNCTION() void Value(float V) { if (OnValue) OnValue(V); }
};

UCLASS()
class FAPROJECT_API UEFPSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Runs once the screen has closed (the controller unpauses and gives the input back). */
	TFunction<void()> OnClosed;
	/** Over the game (not the title): Main Menu / Quit Game shown. */
	bool bInGame = true;

	/** Back / Esc: puts the unapplied Game Play / Audio values back, removes the screen and calls OnClosed. */
	void Close();
	/** 0 Game Play, 1 Controls, 2 Audio, 3 Graphic. */
	void ShowTab(int32 Index);
	int32 GetTab() const { return Tab; }
	/** Rewrites every row from the current values. */
	void RefreshAll();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	struct FSoft
	{
		int32 Shake = 2;
		float Mouse = 1.f;
		float Volume = 1.f;
		bool operator==(const FSoft& O) const { return Shake == O.Shake && FMath::IsNearlyEqual(Mouse, O.Mouse) && FMath::IsNearlyEqual(Volume, O.Volume); }
	};
	FSoft Capture() const;
	void Restore(const FSoft& V);
	void OnApply();
	void OnReset();
	void CheckPending();
	void SaveGraphics(bool bResolution);
	void PressLeave(int32 Which);

	// ---- pieces
	UTextBlock* MakeText(const FString& S, float Size, const FLinearColor& C, bool bDisplay = true);
	UButton* MakeButton(const FString& Label, float Size, TFunction<void()> Action, UTextBlock** OutText = nullptr);
	class UImage* MakeRect(const FLinearColor& C);
	void AddRow(UVerticalBox* Page, const FString& Label, class UWidget* Control);
	void AddHeader(UVerticalBox* Page, const FString& Title);
	void AddCycle(UVerticalBox* Page, const FString& Label, TArray<FString> Options, TFunction<int32()> Get, TFunction<void(int32)> Set);
	void AddSlider(UVerticalBox* Page, const FString& Label, float Min, float Max, TFunction<float()> Get, TFunction<void(float)> Set,
		TFunction<FString(float)> Format);
	void AddKeys(UVerticalBox* Page, const FString& Label, const TArray<FString>& Keys);
	void BuildGameplay(UVerticalBox* Page);
	void BuildControls(UVerticalBox* Page);
	void BuildAudio(UVerticalBox* Page);
	void BuildGraphic(UVerticalBox* Page);
	class AEFPGameMode* Mode() const;

	UPROPERTY() TArray<TObjectPtr<UEFPSettingsEventProxy>> Proxies;
	UPROPERTY() TArray<TObjectPtr<UButton>> Tabs;
	UPROPERTY() TObjectPtr<UWidgetSwitcher> Pages;
	UPROPERTY() TObjectPtr<UButton> BtnApply;
	UPROPERTY() TObjectPtr<UButton> BtnReset;
	UPROPERTY() TObjectPtr<UButton> BtnMainMenu;
	UPROPERTY() TObjectPtr<UButton> BtnQuit;
	UPROPERTY() TObjectPtr<UTextBlock> TxtMainMenu;
	UPROPERTY() TObjectPtr<UTextBlock> TxtQuit;
	UPROPERTY() TObjectPtr<UFont> DisplayFont;
	UPROPERTY() TObjectPtr<UFont> BodyFont;
	TArray<TFunction<void()>> Refreshers;
	TArray<FIntPoint> Resolutions;
	FSoft Applied;
	int32 Tab = 0;
	bool bRefreshing = false;
	bool bClosed = false;
	/** 0 none, 1 main menu, 2 quit: the button waiting for its second press, and since when (real s). */
	int32 PendingLeave = 0;
	double PendingLeaveAt = 0.0;
	static constexpr double ConfirmSeconds = 3.0;
};
