#include "Game/EFPSettingsWidget.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPRecords.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

namespace
{
	FLinearColor RGB(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B));
		C.A = A;
		return C;
	}
	// The game's HUD palette (EFPHUD.cpp): orange accent, near-white text, the navy of its panels.
	FLinearColor Orange() { return FLinearColor(1.f, 0.55f, 0.12f); }
	FLinearColor Ink() { return FLinearColor(0.95f, 0.95f, 0.95f); }
	FLinearColor Muted() { return FLinearColor(0.62f, 0.66f, 0.74f); }
	FLinearColor Navy(float A = 1.f) { return RGB(16, 22, 38, A); }
	FLinearColor NavyLight(float A = 1.f) { return RGB(30, 40, 64, A); }

	const TCHAR* NotoFace = TEXT("/Game/EFP/UI/Fonts/NotoSansKR.NotoSansKR");
	const TCHAR* KenvectorFace = TEXT("/Game/3DPlatformerGameBundle/Fonts/Kenvector_Future_FontFace.Kenvector_Future_FontFace");
	const TCHAR* PanelTex = TEXT("/Game/MenuBuilderCarousel/Textures/T_MainMenuBg2.T_MainMenuBg2");
	const TCHAR* EdgeTex = TEXT("/Game/MenuBuilderCarousel/Textures/T_MainMenuBorder2.T_MainMenuBorder2");

	constexpr float DesignW = 1280.f, DesignH = 900.f;

	FSlateBrush Rounded(const FLinearColor& C, float Radius = 8.f, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineW = 0.f)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::RoundedBox;
		B.TintColor = C;
		B.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
		B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		B.OutlineSettings.Color = Outline;
		B.OutlineSettings.Width = OutlineW;
		return B;
	}

	const TCHAR* QualityNames[] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC"), TEXT("ULTRA") };

	UGameUserSettings* GUS() { return GEngine ? GEngine->GetGameUserSettings() : nullptr; }
}

// ------------------------------------------------------------------------------------------------ build

void UEFPSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);

	// Fonts: the HUD's (EFPHUD) - Kenvector Future for words, Noto Sans KR behind it for what it has no glyph for.
	if (const UFontFace* Face = LoadObject<UFontFace>(nullptr, NotoFace))
	{
		BodyFont = NewObject<UFont>(this, NAME_None, RF_Transient);
		BodyFont->FontCacheType = EFontCacheType::Runtime;
		FTypefaceEntry& E = BodyFont->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
		E.Name = TEXT("Regular");
		E.Font = FFontData(Face);
		if (const UFontFace* Display = LoadObject<UFontFace>(nullptr, KenvectorFace))
		{
			DisplayFont = NewObject<UFont>(this, NAME_None, RF_Transient);
			DisplayFont->FontCacheType = EFontCacheType::Runtime;
			FCompositeFont& CF = DisplayFont->GetMutableInternalCompositeFont();
			FTypefaceEntry& D = CF.DefaultTypeface.Fonts.AddDefaulted_GetRef();
			D.Name = TEXT("Regular");
			D.Font = FFontData(Display);
			FTypefaceEntry& Fb = CF.FallbackTypeface.Typeface.Fonts.AddDefaulted_GetRef();
			Fb.Name = TEXT("Regular");
			Fb.Font = FFontData(Face);
		}
	}

	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	Applied = Capture();

	// The game dimmed behind, the design grid scaled to fit.
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0.f, 0.f, 0.01f, 0.62f));
	Backdrop->SetPadding(FMargin(24.f));
	WidgetTree->RootWidget = Backdrop;
	UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Backdrop->SetContent(Fit);
	USizeBox* Design = WidgetTree->ConstructWidget<USizeBox>();
	Design->SetWidthOverride(DesignW);
	Design->SetHeightOverride(DesignH);
	Fit->AddChild(Design);
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	Design->AddChild(Root);
	auto Place = [Root](UWidget* W, float X, float Y, float Width, float Height)
	{
		UCanvasPanelSlot* S = Root->AddChildToCanvas(W);
		S->SetPosition(FVector2D(X, Y));
		S->SetSize(FVector2D(Width, Height));
	};
	auto Rect = [&](float X, float Y, float Width, float Height, const FLinearColor& C, float Radius)
	{
		UImage* I = WidgetTree->ConstructWidget<UImage>();
		I->SetBrush(Rounded(C, Radius));
		I->SetVisibility(ESlateVisibility::HitTestInvisible);
		Place(I, X, Y, Width, Height);
	};
	auto Glow = [&](float X, float Y, float Width, const FLinearColor& C)
	{
		// the 2048 x 16 line, dark at the ends and glowing in the middle (the HUD's EdgeLine)
		UImage* I = WidgetTree->ConstructWidget<UImage>();
		if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, EdgeTex))
		{
			FSlateBrush B;
			B.SetResourceObject(T);
			B.ImageSize = FVector2D(Width, 6.f);
			I->SetBrush(B);
			I->SetColorAndOpacity(C * FLinearColor(1.6f, 1.6f, 1.6f, 1.f));
		}
		else
			I->SetBrush(Rounded(C, 0.f));
		I->SetVisibility(ESlateVisibility::HitTestInvisible);
		Place(I, X, Y, Width, 6.f);
	};

	// The sheet: the navy circuit panel (the clear / upgrade panels' picture, cropped to the grid's shape)
	Rect(0.f, 0.f, DesignW, DesignH, Navy(0.96f), 18.f);
	if (UTexture2D* Bg = LoadObject<UTexture2D>(nullptr, PanelTex))
	{
		UImage* I = WidgetTree->ConstructWidget<UImage>();
		FSlateBrush B;
		B.SetResourceObject(Bg);
		B.ImageSize = FVector2D(DesignW, DesignH);
		const float Aspect = (DesignW / DesignH) / (16.f / 9.f);
		const FVector2f Half = Aspect >= 1.f ? FVector2f(0.5f, 0.5f / Aspect) : FVector2f(0.5f * Aspect, 0.5f);
		B.SetUVRegion(FBox2f(FVector2f(0.5f) - Half, FVector2f(0.5f) + Half));
		I->SetBrush(B);
		I->SetColorAndOpacity(FLinearColor(0.32f, 0.38f, 0.55f, 0.55f));
		I->SetVisibility(ESlateVisibility::HitTestInvisible);
		Place(I, 0.f, 0.f, DesignW, DesignH);
	}
	// the striped top edge (Post's; here the launch deck's hazard edge: orange and dark)
	for (int32 I = 0; I < 20; I++) Rect(24.f + I * 62.f, 16.f, 38.f, 7.f, I % 2 ? NavyLight() : Orange(), 0.f);
	Place(MakeText(TEXT("SETTINGS"), 34.f, Ink()), 64.f, 51.f, 600.f, 58.f);
	Glow(64.f, 104.f, 360.f, Orange());
	// Main Menu / Quit Game, top right (over the game only)
	BtnMainMenu = MakeButton(TEXT("MAIN MENU"), 17.f, [this]() { PressLeave(1); });
	TxtMainMenu = Cast<UTextBlock>(BtnMainMenu->GetChildAt(0));
	Place(BtnMainMenu, 780.f, 56.f, 210.f, 48.f);
	BtnQuit = MakeButton(TEXT("QUIT GAME"), 17.f, [this]() { PressLeave(2); });
	TxtQuit = Cast<UTextBlock>(BtnQuit->GetChildAt(0));
	Place(BtnQuit, 1006.f, 56.f, 210.f, 48.f);

	// the tabs
	const TCHAR* Labels[] = { TEXT("GAME PLAY"), TEXT("CONTROLS"), TEXT("AUDIO"), TEXT("GRAPHIC") };
	for (int32 I = 0; I < 4; I++)
	{
		UButton* B = MakeButton(Labels[I], 20.f, [this, I]() { ShowTab(I); });
		Tabs.Add(B);
		Place(B, 64.f + I * 290.f, 132.f, 278.f, 56.f);
	}
	// the page
	Rect(48.f, 208.f, 1184.f, 574.f, FLinearColor(0.02f, 0.03f, 0.06f, 0.55f), 14.f);
	Pages = WidgetTree->ConstructWidget<UWidgetSwitcher>();
	Pages->SetClipping(EWidgetClipping::ClipToBounds);
	Place(Pages, 80.f, 226.f, 1120.f, 540.f);
	TFunction<void(UVerticalBox*)> Builders[] = {
		[this](UVerticalBox* P) { BuildGameplay(P); }, [this](UVerticalBox* P) { BuildControls(P); },
		[this](UVerticalBox* P) { BuildAudio(P); }, [this](UVerticalBox* P) { BuildGraphic(P); } };
	for (TFunction<void(UVerticalBox*)>& Build : Builders)
	{
		UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Scroll->SetScrollBarVisibility(ESlateVisibility::Visible);
		UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>();
		Scroll->AddChild(Page);
		Pages->AddChild(Scroll);
		Build(Page);
	}
	// the bottom row
	for (int32 I = 0; I < 47; I++) Rect(64.f + I * 25.f, 800.f, 13.f, 2.f, Muted() * FLinearColor(1.f, 1.f, 1.f, 0.5f), 0.f);
	Place(MakeButton(TEXT("BACK"), 20.f, [this]() { Close(); }), 64.f, 824.f, 160.f, 48.f);
	Place(MakeText(TEXT("Apply keeps Game Play and Audio; graphics save at once"), 15.f, Muted(), false), 250.f, 838.f, 590.f, 32.f);
	BtnReset = MakeButton(TEXT("RESET"), 20.f, [this]() { OnReset(); });
	Place(BtnReset, 864.f, 824.f, 160.f, 48.f);
	BtnApply = MakeButton(TEXT("APPLY"), 20.f, [this]() { OnApply(); });
	Place(BtnApply, 1040.f, 824.f, 176.f, 48.f);
	{
		// Apply in the accent colour
		FButtonStyle S = BtnApply->GetStyle();
		S.SetNormal(Rounded(Orange(), 8.f));
		S.SetHovered(Rounded(RGB(255, 170, 70), 8.f));
		S.SetPressed(Rounded(RGB(220, 120, 20), 8.f));
		S.SetDisabled(Rounded(NavyLight(0.6f), 8.f));
		BtnApply->SetStyle(S);
		if (UTextBlock* T = Cast<UTextBlock>(BtnApply->GetChildAt(0))) T->SetColorAndOpacity(FSlateColor(Navy()));
	}

	ShowTab(0);
	RefreshAll();
}

void UEFPSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	const bool bLeave = bInGame;
	BtnMainMenu->SetVisibility(bLeave ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	BtnQuit->SetVisibility(bLeave ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	SetKeyboardFocus();
}

AEFPGameMode* UEFPSettingsWidget::Mode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AEFPGameMode>() : nullptr;
}

UTextBlock* UEFPSettingsWidget::MakeText(const FString& S, float Size, const FLinearColor& C, bool bDisplay)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(S));
	UFont* F = bDisplay && DisplayFont ? DisplayFont.Get() : BodyFont.Get();
	FSlateFontInfo Info = F ? FSlateFontInfo(F, FMath::RoundToInt(Size), TEXT("Regular")) : T->GetFont();
	if (!F) Info.Size = FMath::RoundToInt(Size);
	T->SetFont(Info);
	T->SetColorAndOpacity(FSlateColor(C));
	T->SetClipping(EWidgetClipping::ClipToBounds);
	return T;
}

UButton* UEFPSettingsWidget::MakeButton(const FString& Label, float Size, TFunction<void()> Action, UTextBlock** OutText)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	UTextBlock* T = MakeText(Label, Size, Ink());
	T->SetJustification(ETextJustify::Center);
	B->AddChild(T);
	FButtonStyle S = B->GetStyle();
	S.SetNormal(Rounded(NavyLight(0.95f), 8.f, Orange() * FLinearColor(1, 1, 1, 0.35f), 1.f));
	S.SetHovered(Rounded(RGB(60, 52, 48), 8.f, Orange(), 1.5f));
	S.SetPressed(Rounded(RGB(90, 60, 30), 8.f, Orange(), 2.f));
	S.SetDisabled(Rounded(Navy(0.6f), 8.f));
	B->SetStyle(S);
	B->SetClipping(EWidgetClipping::ClipToBounds);
	UEFPSettingsEventProxy* P = NewObject<UEFPSettingsEventProxy>(this);
	P->OnClick = MoveTemp(Action);
	Proxies.Add(P);
	B->OnClicked.AddDynamic(P, &UEFPSettingsEventProxy::Click);
	if (OutText) *OutText = T;
	return B;
}

UImage* UEFPSettingsWidget::MakeRect(const FLinearColor& C)
{
	UImage* I = WidgetTree->ConstructWidget<UImage>();
	I->SetBrush(Rounded(C, 6.f));
	return I;
}

void UEFPSettingsWidget::AddHeader(UVerticalBox* Page, const FString& Title)
{
	UVerticalBoxSlot* S = Page->AddChildToVerticalBox(MakeText(Title, 18.f, Orange()));
	S->SetPadding(FMargin(8.f, Page->GetChildrenCount() > 1 ? 18.f : 4.f, 8.f, 6.f));
}

void UEFPSettingsWidget::AddRow(UVerticalBox* Page, const FString& Label, UWidget* Control)
{
	// a band per row (every other one a little lighter), the label on the left, the control in a 460 wide box right
	UBorder* Band = WidgetTree->ConstructWidget<UBorder>();
	Band->SetBrush(Rounded(Page->GetChildrenCount() % 2 ? FLinearColor(1.f, 1.f, 1.f, 0.035f) : FLinearColor(1.f, 1.f, 1.f, 0.07f), 6.f));
	Band->SetPadding(FMargin(16.f, 6.f));
	UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>();
	Band->SetContent(H);
	UHorizontalBoxSlot* L = H->AddChildToHorizontalBox(MakeText(Label, 19.f, Ink(), false));
	L->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	L->SetVerticalAlignment(VAlign_Center);
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(460.f);
	Box->SetHeightOverride(40.f);
	Box->AddChild(Control);
	UHorizontalBoxSlot* C = H->AddChildToHorizontalBox(Box);
	C->SetVerticalAlignment(VAlign_Center);
	UVerticalBoxSlot* S = Page->AddChildToVerticalBox(Band);
	S->SetPadding(FMargin(0.f, 3.f, 18.f, 3.f));
}

void UEFPSettingsWidget::AddCycle(UVerticalBox* Page, const FString& Label, TArray<FString> Options, TFunction<int32()> Get, TFunction<void(int32)> Set)
{
	// chevron, the value, chevron (Post's toggles and cycles). The chevrons and the values in the body font: Kenvector
	// has no < > and its 5 / K / X read as S / H / H.
	auto Chevron = [this](UButton* B)
	{
		if (UTextBlock* T = Cast<UTextBlock>(B->GetChildAt(0)); T && BodyFont)
		{
			FSlateFontInfo F = T->GetFont();
			F.FontObject = BodyFont;
			T->SetFont(F);
		}
		return B;
	};
	UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* Value = MakeText(TEXT(""), 21.f, Ink(), false);
	Value->SetJustification(ETextJustify::Center);
	auto Step = [this, Options, Get, Set](int32 D)
	{
		if (Options.Num() == 0) return;
		const int32 Now = Get();
		Set(((Now < 0 ? 0 : Now) + D + Options.Num()) % Options.Num());
		RefreshAll();
	};
	USizeBox* LB = WidgetTree->ConstructWidget<USizeBox>();
	LB->SetWidthOverride(52.f);
	LB->AddChild(Chevron(MakeButton(TEXT("<"), 22.f, [Step]() { Step(-1); })));
	H->AddChildToHorizontalBox(LB);
	UBorder* Mid = WidgetTree->ConstructWidget<UBorder>();
	Mid->SetBrush(Rounded(FLinearColor(0.f, 0.f, 0.f, 0.3f), 6.f));
	Mid->SetHorizontalAlignment(HAlign_Center);
	Mid->SetVerticalAlignment(VAlign_Center);
	Mid->SetContent(Value);
	UHorizontalBoxSlot* MS = H->AddChildToHorizontalBox(Mid);
	MS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	MS->SetPadding(FMargin(8.f, 0.f));
	USizeBox* RB = WidgetTree->ConstructWidget<USizeBox>();
	RB->SetWidthOverride(52.f);
	RB->AddChild(Chevron(MakeButton(TEXT(">"), 22.f, [Step]() { Step(1); })));
	H->AddChildToHorizontalBox(RB);
	AddRow(Page, Label, H);
	Refreshers.Add([Value, Options, Get]()
	{
		const int32 I = Get();
		Value->SetText(FText::FromString(Options.IsValidIndex(I) ? Options[I] : FString(TEXT("CUSTOM"))));
	});
}

void UEFPSettingsWidget::AddSlider(UVerticalBox* Page, const FString& Label, float Min, float Max, TFunction<float()> Get, TFunction<void(float)> Set,
	TFunction<FString(float)> Format)
{
	UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>();
	USizeBox* VB = WidgetTree->ConstructWidget<USizeBox>();
	VB->SetWidthOverride(90.f);
	UTextBlock* Value = MakeText(TEXT(""), 21.f, Orange(), false);
	VB->AddChild(Value);
	UHorizontalBoxSlot* VS = H->AddChildToHorizontalBox(VB);
	VS->SetVerticalAlignment(VAlign_Center);
	USlider* S = WidgetTree->ConstructWidget<USlider>();
	S->SetMinValue(Min);
	S->SetMaxValue(Max);
	S->SetStepSize((Max - Min) / 100.f);
	S->SetSliderBarColor(FLinearColor(1.f, 1.f, 1.f, 0.35f));
	S->SetSliderHandleColor(Orange());
	UHorizontalBoxSlot* SS = H->AddChildToHorizontalBox(S);
	SS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SS->SetVerticalAlignment(VAlign_Center);
	UEFPSettingsEventProxy* P = NewObject<UEFPSettingsEventProxy>(this);
	P->OnValue = [this, Set, Value, Format](float V)
	{
		if (bRefreshing) return;
		Set(V);
		Value->SetText(FText::FromString(Format(V)));
		CheckPending();
	};
	Proxies.Add(P);
	S->OnValueChanged.AddDynamic(P, &UEFPSettingsEventProxy::Value);
	AddRow(Page, Label, H);
	Refreshers.Add([S, Value, Get, Format]()
	{
		S->SetValue(Get());
		Value->SetText(FText::FromString(Format(Get())));
	});
}

void UEFPSettingsWidget::AddKeys(UVerticalBox* Page, const FString& Label, const TArray<FString>& Keys)
{
	// the keys as caps: dark boxes with a light rim, right-aligned
	UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* Gap = H->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>());
	Gap->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	for (const FString& K : Keys)
	{
		UBorder* Cap = WidgetTree->ConstructWidget<UBorder>();
		Cap->SetBrush(Rounded(RGB(22, 24, 30), 6.f, FLinearColor(1.f, 1.f, 1.f, 0.5f), 1.5f));
		Cap->SetPadding(FMargin(14.f, 4.f));
		Cap->SetVerticalAlignment(VAlign_Center);
		Cap->SetContent(MakeText(K, 16.f, Ink()));
		UHorizontalBoxSlot* S = H->AddChildToHorizontalBox(Cap);
		S->SetPadding(FMargin(6.f, 2.f, 0.f, 2.f));
	}
	AddRow(Page, Label, H);
}

// ------------------------------------------------------------------------------------------------ pages

void UEFPSettingsWidget::BuildGameplay(UVerticalBox* Page)
{
	AddHeader(Page, TEXT("CAMERA"));
	AddCycle(Page, TEXT("Screen shake"), { TEXT("OFF"), TEXT("50%"), TEXT("100%") },
		[this]() { const AEFPGameMode* M = Mode(); return M ? M->GetShakeLevel() : 2; },
		[this](int32 V) { if (AEFPGameMode* M = Mode()) M->SetShakeLevel(V, false); });
	AddHeader(Page, TEXT("MOUSE"));
	AddSlider(Page, TEXT("Mouse sensitivity"), 0.25f, 3.f, []() { return UEFPRecords::LiveMouseSensitivity(); },
		[](float V) { UEFPRecords::LiveMouseSensitivity() = V; }, [](float V) { return FString::Printf(TEXT("%.2fx"), V); });
}

void UEFPSettingsWidget::BuildControls(UVerticalBox* Page)
{
	// The game's own keys (EFPPlayerController), shown - they are fixed.
	AddHeader(Page, TEXT("FLIGHT"));
	AddKeys(Page, TEXT("Launch / stop the timing gauge"), { TEXT("SPACE") });
	AddKeys(Page, TEXT("Aim"), { TEXT("MOUSE") });
	AddKeys(Page, TEXT("Steer"), { TEXT("W"), TEXT("A"), TEXT("S"), TEXT("D") });
	AddKeys(Page, TEXT("Attack (katana: click again to cut)"), { TEXT("LEFT CLICK") });
	AddKeys(Page, TEXT("Ability"), { TEXT("E") });
	AddHeader(Page, TEXT("MENUS"));
	AddKeys(Page, TEXT("Character select: pick"), { TEXT("A"), TEXT("D"), TEXT("1"), TEXT("2") });
	AddKeys(Page, TEXT("Character select: start / back"), { TEXT("SPACE"), TEXT("S") });
	AddKeys(Page, TEXT("Next stage"), { TEXT("ENTER") });
	AddKeys(Page, TEXT("Screen shake"), { TEXT("H") });
	AddKeys(Page, TEXT("Settings"), { TEXT("ESC") });
}

void UEFPSettingsWidget::BuildAudio(UVerticalBox* Page)
{
	AddHeader(Page, TEXT("VOLUME"));
	AddSlider(Page, TEXT("Master volume"), 0.f, 1.f, []() { return UEFPRecords::LiveMasterVolume(); },
		[](float V) { UEFPRecords::ApplyMasterVolume(V); }, [](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f)); });
}

void UEFPSettingsWidget::BuildGraphic(UVerticalBox* Page)
{
	AddHeader(Page, TEXT("DISPLAY"));
	AddCycle(Page, TEXT("Window mode"), { TEXT("FULLSCREEN"), TEXT("BORDERLESS"), TEXT("WINDOWED") },
		[]() { const UGameUserSettings* G = GUS(); return G ? (int32)G->GetFullscreenMode() : (int32)0; },
		[this](int32 V) { if (UGameUserSettings* G = GUS()) { G->SetFullscreenMode((EWindowMode::Type)V); SaveGraphics(true); } });
	TArray<FString> Res;
	for (const FIntPoint& R : Resolutions) Res.Add(FString::Printf(TEXT("%d x %d"), R.X, R.Y));
	AddCycle(Page, TEXT("Resolution"), Res,
		[this]() { const UGameUserSettings* G = GUS(); return G ? Resolutions.IndexOfByKey(G->GetScreenResolution()) : INDEX_NONE; },
		[this](int32 V) { if (UGameUserSettings* G = GUS(); G && Resolutions.IsValidIndex(V)) { G->SetScreenResolution(Resolutions[V]); SaveGraphics(true); } });
	AddCycle(Page, TEXT("VSync"), { TEXT("OFF"), TEXT("ON") },
		[]() { const UGameUserSettings* G = GUS(); return G && G->IsVSyncEnabled() ? 1 : 0; },
		[this](int32 V) { if (UGameUserSettings* G = GUS()) { G->SetVSyncEnabled(V == 1); SaveGraphics(false); } });
	static const float Limits[] = { 30.f, 60.f, 120.f, 144.f, 0.f };
	AddCycle(Page, TEXT("Frame rate limit"), { TEXT("30"), TEXT("60"), TEXT("120"), TEXT("144"), TEXT("UNLIMITED") },
		[]()
		{
			const UGameUserSettings* G = GUS();
			const float L = G ? G->GetFrameRateLimit() : 0.f;
			for (int32 I = 0; I < UE_ARRAY_COUNT(Limits); I++) if (FMath::IsNearlyEqual(L, Limits[I])) return I;
			return (int32)INDEX_NONE;
		},
		[this](int32 V) { if (UGameUserSettings* G = GUS()) { G->SetFrameRateLimit(Limits[FMath::Clamp(V, 0, 4)]); SaveGraphics(false); } });
	AddSlider(Page, TEXT("Resolution scale"), 50.f, 100.f,
		[]()
		{
			float Norm = 1.f, Value = 100.f, Min = 50.f, Max = 100.f;
			if (const UGameUserSettings* G = GUS()) G->GetResolutionScaleInformationEx(Norm, Value, Min, Max);
			// (never set, the saved value reads 0: the game draws at full resolution then)
			return Value > 0.f ? Value : 100.f;
		},
		[this](float V) { if (UGameUserSettings* G = GUS()) { G->SetResolutionScaleValueEx(V); SaveGraphics(false); } },
		[](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V)); });

	TArray<FString> Q;
	for (const TCHAR* N : QualityNames) Q.Add(N);
	AddHeader(Page, TEXT("QUALITY"));
	AddCycle(Page, TEXT("Overall quality"), Q,
		[]() { const UGameUserSettings* G = GUS(); return G ? G->GetOverallScalabilityLevel() : INDEX_NONE; },
		[this](int32 V) { if (UGameUserSettings* G = GUS()) { G->SetOverallScalabilityLevel(V); SaveGraphics(false); } });
	struct FGroup
	{
		const TCHAR* Label;
		int32 (UGameUserSettings::*Get)() const;
		void (UGameUserSettings::*Set)(int32);
	};
	static const FGroup Groups[] = {
		{ TEXT("View distance"), &UGameUserSettings::GetViewDistanceQuality, &UGameUserSettings::SetViewDistanceQuality },
		{ TEXT("Anti-aliasing"), &UGameUserSettings::GetAntiAliasingQuality, &UGameUserSettings::SetAntiAliasingQuality },
		{ TEXT("Shadows"), &UGameUserSettings::GetShadowQuality, &UGameUserSettings::SetShadowQuality },
		{ TEXT("Global illumination"), &UGameUserSettings::GetGlobalIlluminationQuality, &UGameUserSettings::SetGlobalIlluminationQuality },
		{ TEXT("Reflections"), &UGameUserSettings::GetReflectionQuality, &UGameUserSettings::SetReflectionQuality },
		{ TEXT("Post processing"), &UGameUserSettings::GetPostProcessingQuality, &UGameUserSettings::SetPostProcessingQuality },
		{ TEXT("Textures"), &UGameUserSettings::GetTextureQuality, &UGameUserSettings::SetTextureQuality },
		{ TEXT("Effects"), &UGameUserSettings::GetVisualEffectQuality, &UGameUserSettings::SetVisualEffectQuality },
		{ TEXT("Foliage"), &UGameUserSettings::GetFoliageQuality, &UGameUserSettings::SetFoliageQuality },
		{ TEXT("Shading"), &UGameUserSettings::GetShadingQuality, &UGameUserSettings::SetShadingQuality },
	};
	for (const FGroup& Gr : Groups)
	{
		const FGroup* P = &Gr;
		AddCycle(Page, Gr.Label, Q, [P]() { const UGameUserSettings* G = GUS(); return G ? (G->*(P->Get))() : INDEX_NONE; },
			[this, P](int32 V) { if (UGameUserSettings* G = GUS()) { (G->*(P->Set))(V); SaveGraphics(false); } });
	}
}

// ------------------------------------------------------------------------------------------------ behaviour

void UEFPSettingsWidget::ShowTab(int32 Index)
{
	Tab = FMath::Clamp(Index, 0, Pages ? Pages->GetNumWidgets() - 1 : 0);
	if (Pages) Pages->SetActiveWidgetIndex(Tab);
	for (int32 I = 0; I < Tabs.Num(); I++)
	{
		const bool bOn = I == Tab;
		FButtonStyle S = Tabs[I]->GetStyle();
		S.SetNormal(bOn ? Rounded(Orange(), 8.f) : Rounded(NavyLight(0.95f), 8.f, Orange() * FLinearColor(1, 1, 1, 0.35f), 1.f));
		S.SetHovered(bOn ? Rounded(RGB(255, 170, 70), 8.f) : Rounded(RGB(60, 52, 48), 8.f, Orange(), 1.5f));
		Tabs[I]->SetStyle(S);
		if (UTextBlock* T = Cast<UTextBlock>(Tabs[I]->GetChildAt(0))) T->SetColorAndOpacity(FSlateColor(bOn ? Navy() : Ink()));
	}
}

UEFPSettingsWidget::FSoft UEFPSettingsWidget::Capture() const
{
	FSoft V;
	if (const AEFPGameMode* M = Mode()) V.Shake = M->GetShakeLevel();
	V.Mouse = UEFPRecords::LiveMouseSensitivity();
	V.Volume = UEFPRecords::LiveMasterVolume();
	return V;
}

void UEFPSettingsWidget::Restore(const FSoft& V)
{
	if (AEFPGameMode* M = Mode()) M->SetShakeLevel(V.Shake, false);
	UEFPRecords::LiveMouseSensitivity() = V.Mouse;
	UEFPRecords::ApplyMasterVolume(V.Volume);
}

void UEFPSettingsWidget::RefreshAll()
{
	bRefreshing = true;
	for (TFunction<void()>& R : Refreshers) R();
	bRefreshing = false;
	CheckPending();
}

void UEFPSettingsWidget::CheckPending()
{
	const bool bPending = !(Capture() == Applied);
	if (BtnApply) BtnApply->SetIsEnabled(bPending);
	if (BtnReset) BtnReset->SetIsEnabled(bPending);
}

void UEFPSettingsWidget::OnApply()
{
	const FSoft V = Capture();
	if (AEFPGameMode* M = Mode()) M->SetShakeLevel(V.Shake, true);
	if (!GIsAutomationTesting)
		if (UEFPRecords* R = UEFPRecords::Load())
		{
			R->ShakeLevel = V.Shake;
			R->MouseSensitivity = V.Mouse;
			R->MasterVolume = V.Volume;
			R->Save();
		}
	Applied = V;
	RefreshAll();
}

void UEFPSettingsWidget::OnReset()
{
	Restore(Applied);
	RefreshAll();
}

void UEFPSettingsWidget::SaveGraphics(bool bResolution)
{
	UGameUserSettings* G = GUS();
	if (!G) return;
	if (bResolution) G->ApplyResolutionSettings(false);
	G->ApplyNonResolutionSettings();
	G->SaveSettings();
}

void UEFPSettingsWidget::PressLeave(int32 Which)
{
	const double Now = FPlatformTime::Seconds();
	if (PendingLeave == Which && Now - PendingLeaveAt <= ConfirmSeconds)
	{
		APlayerController* PC = GetOwningPlayer();
		if (Which == 2)
		{
			UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
			return;
		}
		// the main menu: the level afresh - it opens on the title
		Restore(Applied);
		const FString Level = UGameplayStatics::GetCurrentLevelName(this, true);
		if (PC) PC->SetPause(false);
		UGameplayStatics::OpenLevel(this, FName(*Level));
		return;
	}
	PendingLeave = Which;
	PendingLeaveAt = Now;
}

void UEFPSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// a leave button waiting for its second press says so; the screen shake can change under it (H)
	if (PendingLeave && FPlatformTime::Seconds() - PendingLeaveAt > ConfirmSeconds) PendingLeave = 0;
	if (TxtMainMenu) TxtMainMenu->SetText(FText::FromString(PendingLeave == 1 ? TEXT("PRESS AGAIN") : TEXT("MAIN MENU")));
	if (TxtQuit) TxtQuit->SetText(FText::FromString(PendingLeave == 2 ? TEXT("PRESS AGAIN") : TEXT("QUIT GAME")));
	static int32 LastShake = -1;
	if (const AEFPGameMode* M = Mode(); M && M->GetShakeLevel() != LastShake)
	{
		LastShake = M->GetShakeLevel();
		RefreshAll();
	}
}

FReply UEFPSettingsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UEFPSettingsWidget::Close()
{
	if (bClosed) return;
	bClosed = true;
	Restore(Applied);
	RemoveFromParent();
	if (OnClosed) OnClosed();
}
