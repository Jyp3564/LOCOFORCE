#include "Game/EFPHUD.h"
#include "Destruction/EFPBoss.h"
#include "Game/EFPHud3D.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPCharacterSelect.h"
#include "Game/EFPTitleScene.h"
#include "Core/EFPAssets.h"
#include "Components/SkeletalMeshComponent.h"
#include "Game/EFPPlayerController.h"
#include "Game/EFPSettingsWidget.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Player/EFPPlayer.h"
#include "Train/EFPTrain.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPTarget.h"
#include "Camera/PlayerCameraManager.h"
#include "Core/EFPTuning.h"
#include "Core/EFPGrowth.h"
#include "Core/EFPAssets.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "CanvasItem.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"

namespace
{
	const FLinearColor Orange(1.f, 0.55f, 0.12f), Dim(0.35f, 0.35f, 0.38f, 0.6f), White(0.95f, 0.95f, 0.95f);
	const FLinearColor Grey(0.75f, 0.75f, 0.78f), Red(0.95f, 0.25f, 0.2f), Green(0.35f, 0.9f, 0.4f), Gold(1.f, 0.82f, 0.2f);
	const FLinearColor Sky(0.45f, 0.78f, 1.f), Shadow(0.f, 0.f, 0.f, 0.65f);

	FString Thousands(int32 N)
	{
		return FText::AsNumber(N).ToString();
	}

	// Fab UI art
	const TCHAR* NotoFace = TEXT("/Game/EFP/UI/Fonts/NotoSansKR.NotoSansKR");
	const TCHAR* KenvectorFace = TEXT("/Game/3DPlatformerGameBundle/Fonts/Kenvector_Future_FontFace.Kenvector_Future_FontFace");
	const TCHAR* PanelTex = TEXT("/Game/MenuBuilderCarousel/Textures/T_MainMenuBg2.T_MainMenuBg2");
	const TCHAR* EdgeTex = TEXT("/Game/MenuBuilderCarousel/Textures/T_MainMenuBorder2.T_MainMenuBorder2");
	const TCHAR* WideKeyTex = TEXT("/Game/PCKeyboardMouseIconPack/Textures/T_KeyboardLargeShift.T_KeyboardLargeShift");

	/** The icon pack's picture for a key, or empty when it has none (then a blank wide keycap is drawn). */
	/** Square: a keycap filling 16..112 of its 128 px picture. Mouse: the clicking mouse, 33..95 × 12..112.
	 *  MouseMove: the mouse with arrows round it, 14..114 × 1..127. */
	enum class EKeyArt : uint8 { Square, Mouse, MouseMove };

	FString KeyTexturePath(const FString& Key, EKeyArt& Art)
	{
		Art = EKeyArt::Square;
		FString Name;
		if (Key.Len() == 1 && FChar::IsAlnum(Key[0])) Name = TEXT("T_Keyboard") + Key.ToUpper();
		else if (Key == TEXT("Left")) Name = TEXT("T_KeyboardLeftArrow");
		else if (Key == TEXT("Right")) Name = TEXT("T_KeyboardRightArrow");
		else if (Key == TEXT("Up")) Name = TEXT("T_KeyboardUpArrow");
		else if (Key == TEXT("Down")) Name = TEXT("T_KeyboardDownArrow");
		else if (Key == TEXT("Tab")) Name = TEXT("T_KeyboardTab");
		else if (Key == TEXT("Shift")) Name = TEXT("T_KeyboardShift");
		else if (Key == TEXT("LMB")) { Name = TEXT("T_MouseLeftClick"); Art = EKeyArt::Mouse; }
		else if (Key == TEXT("RMB")) { Name = TEXT("T_MouseRightClick"); Art = EKeyArt::Mouse; }
		else if (Key == TEXT("Mouse")) { Name = TEXT("T_MouseMoveMoveAllDirections"); Art = EKeyArt::MouseMove; }
		if (Name.IsEmpty()) return FString();
		return FString::Printf(TEXT("/Game/PCKeyboardMouseIconPack/Textures/%s.%s"), *Name, *Name);
	}

	struct FPromptSeg { bool bKey; FString S; };

	/** "[A][D] 선회 · [W] 다이브" -> key A, key D, text " 선회 · ", key W, text " 다이브". */
	TArray<FPromptSeg> ParsePrompt(const FString& Line)
	{
		TArray<FPromptSeg> Out;
		int32 i = 0;
		while (i < Line.Len())
		{
			const int32 Open = Line.Find(TEXT("["), ESearchCase::CaseSensitive, ESearchDir::FromStart, i);
			const int32 Close = Open == INDEX_NONE ? INDEX_NONE : Line.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
			if (Open == INDEX_NONE || Close == INDEX_NONE)
			{
				Out.Add({ false, Line.Mid(i) });
				break;
			}
			if (Open > i) Out.Add({ false, Line.Mid(i, Open - i) });
			Out.Add({ true, Line.Mid(Open + 1, Close - Open - 1) });
			i = Close + 1;
		}
		return Out;
	}
}

// ----- Layout helpers -----

FVector2D AEFPHUD::At(EAnchor A, float X, float Y) const
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	switch (A)
	{
	case EAnchor::TopLeft: return FVector2D(X * Scale, Y * Scale);
	case EAnchor::Top: return FVector2D(W * 0.5f + X * Scale, Y * Scale);
	case EAnchor::TopRight: return FVector2D(W - X * Scale, Y * Scale);
	case EAnchor::Center: return FVector2D(W * 0.5f + X * Scale, H * 0.5f + Y * Scale);
	case EAnchor::BottomLeft: return FVector2D(X * Scale, H - Y * Scale);
	case EAnchor::Bottom: return FVector2D(W * 0.5f + X * Scale, H - Y * Scale);
	default: return FVector2D(W - X * Scale, H - Y * Scale);
	}
}

FSlateFontInfo AEFPHUD::Font(float Px, bool bDisplay) const
{
	// Slate sizes are points at 96 dpi: 1 pt = 4/3 px.
	const int32 Pt = FMath::Max(4, FMath::RoundToInt(Px * Scale * 0.75f));
	if (bDisplay && DisplayFont) return FSlateFontInfo(DisplayFont, Pt, TEXT("Regular"));
	if (KoreanFont) return FSlateFontInfo(KoreanFont, Pt, TEXT("Regular"));
	return FSlateFontInfo(GEngine->GetLargeFont(), Pt);
}

FVector2D AEFPHUD::Measure(const FString& S, float Px, bool bDisplay) const
{
	if (FSlateApplication::IsInitialized())
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, Font(Px, bDisplay));
	return FVector2D(S.Len() * Px * Scale * 0.6f, Px * Scale);
}

void AEFPHUD::Text(const FString& S, EAnchor A, float X, float Y, float Px, const FLinearColor& C, EAlign Align, bool bShadow, bool bDisplay)
{
	FVector2D P = At(A, X, Y);
	if (Align != EAlign::Left)
	{
		const float Wd = Measure(S, Px, bDisplay).X;
		P.X -= Align == EAlign::Center ? Wd * 0.5f : Wd;
	}
	TextAt(P, S, Px, C, bShadow, bDisplay);
}

void AEFPHUD::TextAt(const FVector2D& P, const FString& S, float Px, const FLinearColor& C, bool bShadow, bool bDisplay)
{
	const FSlateFontInfo F = Font(Px, bDisplay);
	if (bShadow)
	{
		FCanvasTextItem Sh(P + FVector2D(2.f, 2.f) * Scale, FText::FromString(S), F, Shadow * FLinearColor(1, 1, 1, C.A));
		Canvas->DrawItem(Sh);
	}
	// The variable font draws at its lightest weight here; a second pass a pixel over thickens the strokes.
	const float Thick = FMath::Max(1.f, Px * Scale / 28.f);
	for (float Dx = 0.f; Dx <= Thick + 0.01f; Dx += 0.75f)
	{
		FCanvasTextItem T(P + FVector2D(Dx, 0.f), FText::FromString(S), F, C);
		Canvas->DrawItem(T);
	}
}

void AEFPHUD::BoxPx(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& C)
{
	FCanvasTileItem T(Pos, Size, C);
	T.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(T);
}

void AEFPHUD::Box(EAnchor A, float X, float Y, float W, float H, const FLinearColor& C)
{
	BoxPx(At(A, X, Y), FVector2D(W, H) * Scale, C);
}

// ----- Fab UI art -----

UTexture2D* AEFPHUD::Tex(const TCHAR* Path)
{
	if (const TObjectPtr<UTexture2D>* Found = Textures.Find(Path)) return *Found;
	UTexture2D* T = LoadObject<UTexture2D>(nullptr, Path);
	Textures.Add(Path, T); // a miss is remembered too (nullptr): the HUD falls back to plain boxes and text
	return T;
}

void AEFPHUD::Image(UTexture2D* T, const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Tint,
	const FVector2D& UV0, const FVector2D& UV1, bool bAdditive)
{
	if (!T || !T->GetResource()) return;
	FCanvasTileItem Item(Pos, T->GetResource(), Size, UV0, UV1, Tint);
	Item.BlendMode = bAdditive ? SE_BLEND_Additive : SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AEFPHUD::Silhouette(UTexture2D* T, const FVector2D& Pos, const FVector2D& Size, const FLinearColor& C,
	const FVector2D& UV0, const FVector2D& UV1)
{
	// The picture's shape (its alpha) filled with C: the light rim round the dark keycaps.
	if (!T || !T->GetResource()) return;
	FCanvasTileItem Item(Pos, T->GetResource(), Size, UV0, UV1, C);
	Item.BlendMode = SE_BLEND_TranslucentAlphaOnly;
	Canvas->DrawItem(Item);
}

float AEFPHUD::KeyCap(const FString& Key, const FVector2D& Pos, float Px, float Alpha, bool bDraw)
{
	// Keycaps stand a little taller than the text; a faint light rim keeps the dark caps readable on dark panels.
	const float H = Px * 1.2f * Scale;
	const FVector2D Mid(Pos.X, Pos.Y - H * 0.5f);
	const FLinearColor Rim(1.f, 1.f, 1.f, 0.45f * Alpha), Body(1.f, 1.f, 1.f, Alpha);
	const float R = FMath::Max(1.f, 1.5f * Scale);
	EKeyArt Art = EKeyArt::Square;
	const FString Path = KeyTexturePath(Key, Art);
	if (UTexture2D* T = Path.IsEmpty() ? nullptr : Tex(*Path))
	{
		FVector2D UV0(16.f, 16.f), UV1(112.f, 112.f);
		float W = H;
		if (Art == EKeyArt::Mouse) { UV0 = FVector2D(33.f, 12.f); UV1 = FVector2D(95.f, 112.f); W = H * 0.62f; }
		else if (Art == EKeyArt::MouseMove) { UV0 = FVector2D(14.f, 1.f); UV1 = FVector2D(114.f, 127.f); W = H * 0.8f; }
		UV0 /= 128.f;
		UV1 /= 128.f;
		if (bDraw)
		{
			// The mouse pictures are a dark shape with no cap round them: a bolder light rim keeps them visible
			// over the sea and the night.
			const bool bMouseArt = Art != EKeyArt::Square;
			const float RimR = bMouseArt ? R * 1.8f : R;
			const FLinearColor RimC = bMouseArt ? FLinearColor(1.f, 1.f, 1.f, 0.85f * Alpha) : Rim;
			Silhouette(T, Mid - FVector2D(RimR, RimR), FVector2D(W, H) + FVector2D(RimR, RimR) * 2.f, RimC, UV0, UV1);
			Image(T, Mid, FVector2D(W, H), Body, UV0, UV1);
		}
		return W;
	}
	// No picture: the wide Shift cap cut in three (its plain ends, a stretched plain strip) with the name on it.
	FString Label = Key.ToUpper();
	if (Key == TEXT("LMB")) Label = TEXT("CLICK");
	const float LabelPx = Px * 0.66f;
	const float LabelW = Measure(Label, LabelPx).X;
	const float CapW = H * 27.f / 46.f;
	const float W = FMath::Max(H * 1.6f, LabelW + H * 0.9f);
	if (bDraw)
	{
		UTexture2D* T = Tex(WideKeyTex);
		const float V0 = 41.f / 128.f, V1 = 87.f / 128.f;
		// The rim: each slice grown by R outward only (left end to the left, right end to the right), so no seams.
		auto Slice = [&](float X, float Wd, float U0, float U1, float GrowL, float GrowR)
		{
			Silhouette(T, FVector2D(X - GrowL, Mid.Y - R), FVector2D(Wd + GrowL + GrowR, H + R * 2.f), Rim, FVector2D(U0, V0), FVector2D(U1, V1));
		};
		Slice(Mid.X, CapW, 13.f / 128.f, 40.f / 128.f, R, 0.f);
		Slice(Mid.X + CapW, W - CapW * 2.f, 40.f / 128.f, 46.f / 128.f, 0.f, 0.f);
		Slice(Mid.X + W - CapW, CapW, 87.f / 128.f, 114.f / 128.f, 0.f, R);
		Image(T, Mid, FVector2D(CapW, H), Body, FVector2D(13.f, 41.f) / 128.f, FVector2D(40.f, 87.f) / 128.f);
		Image(T, Mid + FVector2D(CapW, 0.f), FVector2D(W - CapW * 2.f, H), Body, FVector2D(40.f, 41.f) / 128.f, FVector2D(46.f, 87.f) / 128.f);
		Image(T, Mid + FVector2D(W - CapW, 0.f), FVector2D(CapW, H), Body, FVector2D(87.f, 41.f) / 128.f, FVector2D(114.f, 87.f) / 128.f);
		if (!T) BoxPx(Mid, FVector2D(W, H), FLinearColor(0.12f, 0.12f, 0.12f, Alpha));
		const FVector2D LS = Measure(Label, LabelPx);
		TextAt(FVector2D(Mid.X + (W - LS.X) * 0.5f, Pos.Y - LS.Y * 0.5f), Label, LabelPx, FLinearColor(1.f, 1.f, 1.f, Alpha), false);
	}
	return W;
}

float AEFPHUD::PromptWidth(const FString& Line, float Px)
{
	const float Gap = Px * 0.2f * Scale;
	float W = 0.f;
	for (const FPromptSeg& G : ParsePrompt(Line))
		W += G.bKey ? KeyCap(G.S, FVector2D::ZeroVector, Px, 1.f, false) + Gap : Measure(G.S, Px).X;
	return W;
}

void AEFPHUD::PromptAt(FVector2D P, const FString& Line, float Px, const FLinearColor& C, bool bShadow)
{
	const float Gap = Px * 0.2f * Scale;
	const float MidY = P.Y + Measure(TEXT("가"), Px).Y * 0.5f;
	for (const FPromptSeg& G : ParsePrompt(Line))
	{
		if (G.bKey)
		{
			P.X += KeyCap(G.S, FVector2D(P.X, MidY), Px, C.A) + Gap;
			continue;
		}
		TextAt(P, G.S, Px, C, bShadow);
		P.X += Measure(G.S, Px).X;
	}
}

void AEFPHUD::Prompt(const FString& Line, EAnchor A, float X, float Y, float Px, const FLinearColor& C, EAlign Align, bool bShadow)
{
	FVector2D P = At(A, X, Y);
	if (Align != EAlign::Left)
	{
		const float Wd = PromptWidth(Line, Px);
		P.X -= Align == EAlign::Center ? Wd * 0.5f : Wd;
	}
	PromptAt(P, Line, Px, C, bShadow);
}

void AEFPHUD::Panel(EAnchor A, float X, float Y, float W, float H, const FLinearColor& Accent, float Opacity)
{
	const FVector2D P = At(A, X, Y), S = FVector2D(W, H) * Scale;
	if (UTexture2D* Bg = Tex(PanelTex))
	{
		// The grey pattern tinted to a deep navy; the centre of the 16:9 picture cropped to the panel's shape.
		BoxPx(P, S, FLinearColor(0.01f, 0.015f, 0.03f, Opacity * 0.6f));
		const float Aspect = (W / H) / (16.f / 9.f);
		const FVector2D Half = Aspect >= 1.f ? FVector2D(0.5f, 0.5f / Aspect) : FVector2D(0.5f * Aspect, 0.5f);
		Image(Bg, P, S, FLinearColor(0.32f, 0.38f, 0.55f, Opacity), FVector2D(0.5f, 0.5f) - Half, FVector2D(0.5f, 0.5f) + Half);
	}
	else
		BoxPx(P, S, FLinearColor(0.03f, 0.04f, 0.07f, Opacity));
	EdgeLinePx(FVector2D(P.X, P.Y - 3.f * Scale), S.X, Accent);
	EdgeLinePx(FVector2D(P.X, P.Y + S.Y - 3.f * Scale), S.X, Accent * FLinearColor(1.f, 1.f, 1.f, 0.6f));
}

void AEFPHUD::EdgeLine(EAnchor A, float X, float Y, float W, const FLinearColor& C)
{
	EdgeLinePx(At(A, X - W * 0.5f, Y), W * Scale, C);
}

void AEFPHUD::EdgeLinePx(const FVector2D& P, float W, const FLinearColor& C)
{
	// The 2048×16 line: dark at the ends, glowing in the middle; added on top so it lights what is under it.
	if (UTexture2D* T = Tex(EdgeTex))
		Image(T, P, FVector2D(W, 6.f * Scale), C * FLinearColor(1.6f, 1.6f, 1.6f, C.A), FVector2D(0, 0), FVector2D(1, 1), true);
	else
		BoxPx(P + FVector2D(W * 0.2f, 2.f * Scale), FVector2D(W * 0.6f, 2.f * Scale), C);
}

// ----- Draw -----

void AEFPHUD::BeginPlay()
{
	Super::BeginPlay();
	// The LGUI layers only where something is drawn (headless tests run with -nullrhi).
	if (!FApp::CanEverRender() || !GetWorld()) return;
	FActorSpawnParameters P;
	P.Owner = this;
	P.ObjectFlags |= RF_Transient;
	ReticleUI = GetWorld()->SpawnActor<AEFPReticleUI>(P);
	GaugeUI = GetWorld()->SpawnActor<AEFPGaugeUI>(P);
	AbilityUI = GetWorld()->SpawnActor<AEFPAbilityUI>(P);
}

void AEFPHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	const AEFPGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<AEFPGameMode>() : nullptr;
	if (!M || !M->GetStage() || !M->GetTrooper()) return;

	// The spec's reference 1920×1080, matched half by width and half by height.
	Scale = FMath::Sqrt((Canvas->ClipX / 1920.f) * (Canvas->ClipY / 1080.f));
	if (!KoreanFont)
		if (const UFontFace* Face = LoadObject<UFontFace>(nullptr, NotoFace))
		{
			// Canvas text draws through a UFont (it reads the cache type off it), so wrap the face in a runtime one.
			KoreanFont = NewObject<UFont>(this, TEXT("HUDFont"), RF_Transient);
			KoreanFont->FontCacheType = EFontCacheType::Runtime;
			FTypefaceEntry& E = KoreanFont->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
			E.Name = TEXT("Regular");
			E.Font = FFontData(Face);

			// Numbers and Latin in Kenvector Future; whatever it has no glyph for (한글, ·, ×) falls back to Noto.
			if (const UFontFace* Display = LoadObject<UFontFace>(nullptr, KenvectorFace))
			{
				DisplayFont = NewObject<UFont>(this, TEXT("HUDDisplayFont"), RF_Transient);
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

#if !UE_BUILD_SHIPPING
	// Dev: -EFPMenuAt=s opens the Esc menu s real seconds in, takes a screenshot of it (the widget and all,
	// Saved/Screenshots/WindowsEditor/EFPMenu.png) a second later and quits a second after that. (Here, not on a
	// timer or a tick: the menu pauses the game, and the HUD is still drawn.)
	{
		static const float MenuAt = [] { float S = -1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPMenuAt="), S); return S; }();
		static int32 MenuStep = 0;
		const double Real = GetWorld()->GetRealTimeSeconds();
		if (AEFPPlayerController* PC = Cast<AEFPPlayerController>(GetOwningPlayerController()); PC && MenuAt >= 0.f)
		{
			if (MenuStep == 0 && Real >= MenuAt)
			{
				PC->OpenSettings();
				// (-EFPMenuTab=n: that tab, 0 Game Play .. 3 Graphic)
				int32 MenuTab = 0;
				if (FParse::Value(FCommandLine::Get(), TEXT("EFPMenuTab="), MenuTab) && PC->GetSettings()) PC->GetSettings()->ShowTab(MenuTab);
				MenuStep = 1;
			}
			else if (MenuStep == 1 && Real >= MenuAt + 1.0) { FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("EFPMenu.png"), true, false); MenuStep = 2; }
			else if (MenuStep == 2 && Real >= MenuAt + 2.0) { FGenericPlatformMisc::RequestExit(false); MenuStep = 3; }
		}
	}
#endif
	// Esc menu open: the settings screen (UEFPSettingsWidget) dims the game itself and has the screen shake row - the HUD
	// steps aside (2026-12-03; it drew a backdrop and the [H] line under the old pack menu).
	if (const AEFPPlayerController* PC = Cast<AEFPPlayerController>(GetOwningPlayerController()); PC && PC->IsMenuOpen()) return;

	// (the dev test level's F1 / F2 menus go over whatever the phase draws)
	ON_SCOPE_EXIT { if (M->IsDevMenuOpen()) DrawDevMenu(*M); };

	if (M->GetFlowState() == EEFPFlowState::Title)
	{
		DrawTitle(*M);
		return;
	}
	if (M->GetFlowState() == EEFPFlowState::Select)
	{
		DrawSelect(*M);
		return;
	}
	DrawSpeedLines(*M);
	if (M->GetFlowState() == EEFPFlowState::Result)
	{
		DrawTop(*M);
		DrawResult(*M);
		return;
	}
	if (M->GetFlowState() == EEFPFlowState::Upgrade)
	{
		DrawUpgrade(*M);
		DrawPopup(*M);
		return;
	}
	if (M->GetFlowState() == EEFPFlowState::Summary)
	{
		DrawTop(*M);
		DrawSummary(*M);
		DrawHints(*M);
		return;
	}
	DrawTop(*M);
	DrawOffscreenArrows(*M);
	// (no brackets and "약점" round a boss's head any more: taken out 2026-11-26 at the user's word - the aura on the
	// head itself marks it, AEFPBoss::StartHeadAura)
	DrawKillPops(*M);
	DrawLaunch(*M);
	DrawAbility(*M);
	if (M->GetFlowState() == EEFPFlowState::Scout)
	{
		const FVector2D MapC = At(EAnchor::TopRight, 40.f + 125.f, 140.f + 125.f);
		DrawMap(*M, MapC, 125.f * Scale, false);
		const bool bWindows = !EFPStages::Get(M->GetStageIndex()).Windows.IsEmpty();
		DrawArmourBars(*M, MapC + FVector2D(-125.f, 125.f + (bWindows ? 40.f : 18.f)) * Scale, 250.f * Scale);
	}
	if (M->GetFlowState() == EEFPFlowState::Scout && FParse::Param(FCommandLine::Get(), TEXT("EFPScoutLog")))
	{
		// Dev: where the scout shot really puts the trooper's chest on screen (-1..1)
		static double NextLog = 0.0;
		const double Now = GetWorld()->GetRealTimeSeconds();
		APlayerController* PC = GetOwningPlayerController();
		if (Now >= NextLog && PC && PC->PlayerCameraManager)
		{
			NextLog = Now + 1.0;
			FVector2D S;
			PC->ProjectWorldLocationToScreen(M->GetTrooper()->GetBodyCenter() + FVector(0, 0, 25.0), S, true);
			UE_LOG(LogTemp, Display, TEXT("EFP scout: fov %.1f, chest on screen (%.2f, %.2f)"), PC->PlayerCameraManager->GetFOVAngle(),
				S.X / (Canvas->ClipX * 0.5) - 1.0, 1.0 - S.Y / (Canvas->ClipY * 0.5));
		}
	}
	DrawAim(*M);
	DrawGradeWord();
	DrawPopup(*M);
	DrawHints(*M);
}

// ----- Shapes -----

void AEFPHUD::Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Col)
{
	FCanvasTriangleItem T(A, B, C, GWhiteTexture);
	T.TriangleList[0].V0_Color = T.TriangleList[0].V1_Color = T.TriangleList[0].V2_Color = Col;
	T.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(T);
}

void AEFPHUD::Poly(const TArray<FVector2D>& Points, const FLinearColor& Col)
{
	if (Points.Num() < 3) return;
	TArray<FCanvasUVTri> Tris;
	for (int32 i = 1; i + 1 < Points.Num(); i++)
	{
		FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
		T.V0_Pos = Points[0];
		T.V1_Pos = Points[i];
		T.V2_Pos = Points[i + 1];
		T.V0_Color = T.V1_Color = T.V2_Color = Col;
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AEFPHUD::Disc(const FVector2D& C, float R, const FLinearColor& Col, int32 Sides)
{
	TArray<FVector2D> P;
	for (int32 i = 0; i < Sides; i++)
	{
		const float A = 2.f * PI * i / Sides;
		P.Add(C + FVector2D(FMath::Sin(A), -FMath::Cos(A)) * R);
	}
	Poly(P, Col);
}

void AEFPHUD::ArcBand(const FVector2D& C, float R0, float R1, float A0, float A1, const FLinearColor& Col)
{
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(A1 - A0) / (PI / 24.f)));
	TArray<FCanvasUVTri> Tris;
	for (int32 i = 0; i < Steps; i++)
	{
		const float Aa = FMath::Lerp(A0, A1, (float)i / Steps), Ab = FMath::Lerp(A0, A1, (float)(i + 1) / Steps);
		const FVector2D Da(FMath::Sin(Aa), -FMath::Cos(Aa)), Db(FMath::Sin(Ab), -FMath::Cos(Ab));
		const FVector2D P[4] = { C + Da * R0, C + Da * R1, C + Db * R1, C + Db * R0 };
		for (int32 k = 0; k < 2; k++)
		{
			FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
			T.V0_Pos = P[0];
			T.V1_Pos = P[k + 1];
			T.V2_Pos = P[k + 2];
			T.V0_Color = T.V1_Color = T.V2_Color = Col;
		}
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AEFPHUD::RingPx(const FVector2D& C, float R, float Thick, const FLinearColor& Col, int32 Sides)
{
	ArcBand(C, R - Thick * 0.5f, R + Thick * 0.5f, 0.f, 2.f * PI, Col);
}

void AEFPHUD::LinePx(const FVector2D& A, const FVector2D& B, float Thick, const FLinearColor& Col)
{
	const FVector2D D = (B - A).GetSafeNormal();
	const FVector2D N(-D.Y * Thick * 0.5f, D.X * Thick * 0.5f);
	Poly({ A + N, B + N, B - N, A - N }, Col);
}

void AEFPHUD::WeaponGlyph(EEFPWeapon W, const FVector2D& Center, float Size, const FLinearColor& Col)
{
	// Drawn in a unit box (-0.5..0.5, y down) turned by Rot, then scaled to Size.
	auto Map = [&](float X, float Y, float RotDeg)
	{
		const float R = FMath::DegreesToRadians(RotDeg), Cs = FMath::Cos(R), Sn = FMath::Sin(R);
		return Center + FVector2D(X * Cs - Y * Sn, X * Sn + Y * Cs) * Size;
	};
	const FLinearColor Dark = FLinearColor(Col.R * 0.45f, Col.G * 0.45f, Col.B * 0.45f, Col.A);
	if (W == EEFPWeapon::Katana)
	{
		// Hilt low left, guard, a slim blade curving up to the tip at top right.
		const float Rot = -45.f;
		auto P = [&](float X, float Y) { return Map(X, Y, Rot); };
		Poly({ P(-0.56f, -0.045f), P(-0.26f, -0.045f), P(-0.26f, 0.045f), P(-0.56f, 0.045f) }, Dark); // hilt
		Poly({ P(-0.25f, -0.11f), P(-0.2f, -0.11f), P(-0.2f, 0.11f), P(-0.25f, 0.11f) }, Col);        // guard
		// The blade as a strip of quads along its bow (back and edge), narrowing to the point.
		constexpr int32 N = 8;
		FVector2D Back[N + 1], Edge[N + 1];
		for (int32 i = 0; i <= N; i++)
		{
			const float T = (float)i / N;
			const float X = FMath::Lerp(-0.2f, 0.58f, T);
			const float Bow = -0.07f * FMath::Sin(PI * T * 0.85f);
			const float Half = 0.05f * (1.f - FMath::Pow(T, 1.6f));
			Back[i] = P(X, Bow - Half);
			Edge[i] = P(X, Bow + Half);
		}
		for (int32 i = 0; i < N; i++) Poly({ Back[i], Back[i + 1], Edge[i + 1], Edge[i] }, Col);
		return;
	}
	// The kick: a boot in profile, toe leading down to the right, three speed lines behind it.
	const float Rot = 32.f;
	auto P = [&](float X, float Y) { return Map(X, Y, Rot); };
	Poly({ P(-0.2f, -0.5f), P(0.02f, -0.5f), P(0.02f, 0.2f), P(-0.2f, 0.2f) }, Col);               // shin
	Poly({ P(0.02f, 0.0f), P(0.3f, 0.02f), P(0.38f, 0.1f), P(0.38f, 0.2f), P(0.02f, 0.2f) }, Col); // foot and toe
	Poly({ P(-0.22f, 0.2f), P(0.4f, 0.2f), P(0.4f, 0.28f), P(-0.22f, 0.28f) }, Dark);             // sole
	for (int32 i = 0; i < 3; i++)
	{
		const float Y = -0.42f + i * 0.2f;
		LinePx(P(-0.62f - i * 0.04f, Y), P(-0.3f, Y), FMath::Max(1.5f, Size * 0.05f), Col * FLinearColor(1, 1, 1, 0.8f));
	}
}

float AEFPHUD::StatChip(float RightX, float Top, const FString& Label, const FString& Value, const FLinearColor& ValueC,
	float ValueScale, int32 Pips, int32 PipsLit)
{
	const float H = 68.f * Scale, Pad = 16.f * Scale;
	const float LabelPx = 15.f, ValuePx = 30.f;
	const float PipW = 11.f * Scale, PipH = 22.f * Scale, PipGap = 6.f * Scale;
	const FVector2D LabelS = Measure(Label, LabelPx);
	const float ContentW = Pips > 0 ? Pips * PipW + (Pips - 1) * PipGap : Measure(Value, ValuePx, true).X;
	const float W = FMath::Max(84.f * Scale, FMath::Max(LabelS.X, ContentW) + Pad * 2.f);
	const FVector2D TL(RightX - W, Top);
	// the weapon chip's body and rim (unpicked look)
	BoxPx(TL, FVector2D(W, H), FLinearColor(0.02f, 0.03f, 0.06f, 0.82f));
	const float B = 1.5f * Scale;
	const FLinearColor Rim(0.75f, 0.75f, 0.78f, 0.7f);
	BoxPx(TL, FVector2D(W, B), Rim);
	BoxPx(TL + FVector2D(0, H - B), FVector2D(W, B), Rim);
	BoxPx(TL, FVector2D(B, H), Rim);
	BoxPx(TL + FVector2D(W - B, 0), FVector2D(B, H), Rim);
	const float CX = TL.X + W * 0.5f;
	TextAt(FVector2D(CX - LabelS.X * 0.5f, TL.Y + 6.f * Scale), Label, LabelPx, Grey, false);
	const float ValueMidY = TL.Y + H * 0.64f;
	if (Pips > 0)
	{
		float X = CX - ContentW * 0.5f;
		for (int32 i = 0; i < Pips; i++, X += PipW + PipGap)
			BoxPx(FVector2D(X, ValueMidY - PipH * 0.5f), FVector2D(PipW, PipH), i < PipsLit ? Orange : Dim);
	}
	else
	{
		const float Px = ValuePx * ValueScale;
		const FVector2D VS = Measure(Value, Px, true);
		TextAt(FVector2D(CX - VS.X * 0.5f, ValueMidY - VS.Y * 0.5f), Value, Px, ValueC, false, true);
	}
	return W;
}

void AEFPHUD::DrawTop(const AEFPGameMode& M)
{
	// 2026-11-19, the user: the stage code alone (no name); nothing top left (the weapon shows on its chips, Esc needs no
	// telling); top right in the look of the weapon chips - attempts, targets left, coins.
	const FEFPTuning& T = FEFPTuning::Get();
	const FEFPStageDef& S = EFPStages::Get(M.GetStageIndex());
	const FString Title = FString::Printf(TEXT("STAGE %s"), *S.Code);
	Text(Title, EAnchor::Top, 0.f, 26.f, 38.f, S.bBoss ? Red : White, EAlign::Center, true, true);
	EdgeLine(EAnchor::Top, 0.f, 76.f, 420.f, S.bBoss ? Red : Orange);

	// The coins (the score's place since 2026-11-26) swell 0.25 s and go gold when they grow (a clear pays them).
	const double Now = GetWorld()->GetRealTimeSeconds();
	const int32 CoinsNow = M.GetRun().Coins;
	if (CoinsNow > LastCoins) CoinBumpAt = Now;
	LastCoins = CoinsNow;
	const float Bump = FMath::Clamp(1.f - (float)((Now - CoinBumpAt) / T.ScoreBumpTime), 0.f, 1.f);
	const float Gap = 10.f * Scale, Top = 26.f * Scale;
	float Right = Canvas->ClipX - 40.f * Scale;
	Right -= StatChip(Right, Top, TEXT("COINS"), Thousands(CoinsNow), FMath::Lerp(White, Gold, Bump), 1.f + 0.2f * Bump) + Gap;
	Right -= StatChip(Right, Top, TEXT("TARGETS"), FString::FromInt(M.GetStage()->RemainingTargets()), White) + Gap;
	StatChip(Right, Top, TEXT("TRIES"), FString(), White, 1.f, M.GetAttempts(), M.GetAttemptsLeft());
}

void AEFPHUD::DrawLaunch(const AEFPGameMode& M)
{
	const AEFPPlayer* P = M.GetTrooper();
	const bool bScout = M.GetFlowState() == EEFPFlowState::Scout;
	const bool bGauge = M.GetFlowState() == EEFPFlowState::Ready && P->GetState() == EEFPPlayerState::Ready && P->IsGaugeActive();
	if (!bScout && !bGauge) return;
	// By the trooper's feet: the Space prompt or the timing bar (the two weapon chips before it went 2026-12-03, the
	// user: each character keeps her own weapon, nothing to pick). Scouting he
	// stands low on the left of the long lens, so the row runs out to the right of his feet (kept clear of the hint
	// line); gathering, the camera is over his back and the row sits just under him.
	FVector2D Under(Canvas->ClipX * (bScout ? 0.23f : 0.5f), Canvas->ClipY * (bScout ? 0.9f : 0.72f));
	if (APlayerController* PC = GetOwningPlayerController())
	{
		FVector2D S;
		if (PC->ProjectWorldLocationToScreen(P->GetFeet() - FVector(0, 0, 15.0), S, true)
			&& S.X > 0.f && S.Y > 0.f && S.X < Canvas->ClipX && S.Y < Canvas->ClipY - (bScout ? 0.f : 120.f * Scale))
			Under = S;
	}
	const FEFPTuning& T = FEFPTuning::Get();
	// (the dev test level, the user 2026-11-27, for filming: a bigger Space; 2026-12-03 the user: "버튼 크기도 조금만
	// 더 키울 것" - 26 -> 31, 38 -> 44)
	const float SpacePx = M.IsDevLevel() ? 44.f : 31.f;
	const FString Line = TEXT("[Space] Launch");
	// Gathering with the LGUI arc (EFPHud3D) over the trooper: only the Space keycap under him.
	const bool bArc = !bScout && GaugeUI.IsValid();
	const float RightW = bScout ? PromptWidth(Line, 32.f) : bArc ? KeyCap(TEXT("Space"), FVector2D::ZeroVector, SpacePx, 1.f, false) : 300.f * Scale;
	const float RowW = RightW;
	const float MidY = bScout ? FMath::Min(Under.Y - 25.f * Scale, Canvas->ClipY - 120.f * Scale) : Under.Y + 62.f * Scale;
	float X = bScout ? Under.X + 45.f * Scale : Under.X - RowW * 0.5f;
	if (bScout)
	{
		PromptAt(FVector2D(X, MidY - Measure(TEXT("가"), 32.f).Y * 0.5f), Line, 32.f, Gold, true);
		return;
	}
	if (bArc)
	{
		// The Space keycap pulsing (the gauge itself is the arc in the world), about its own middle (2026-12-03 the user:
		// "space 버튼 중앙 기준으로 커지게" - it grew from its left edge).
		const float Pulse = 1.f + 0.08f * FMath::Sin((float)GetWorld()->GetRealTimeSeconds() * 12.f);
		const float PulsedW = KeyCap(TEXT("Space"), FVector2D::ZeroVector, SpacePx * Pulse, 1.f, false);
		KeyCap(TEXT("Space"), FVector2D(X + RowW * 0.5f - PulsedW * 0.5f, MidY), SpacePx * Pulse, 1.f);
		return;
	}
	// Gathering power: the timing bar swinging, as in the reference clip (grey to 0.7, yellow to 0.9, green to the
	// end; the white marker goes back and forth).
	const float W = 300.f * Scale, H = 12.f * Scale;
	const FVector2D TL(X, MidY - H * 0.5f - 10.f * Scale);
	BoxPx(TL - FVector2D(3, 3) * Scale, FVector2D(W, H) + FVector2D(6, 6) * Scale, FLinearColor(0, 0, 0, 0.55f));
	BoxPx(TL, FVector2D(W * T.GoodThreshold, H), FLinearColor(0.45f, 0.45f, 0.48f, 0.9f));
	BoxPx(TL + FVector2D(W * T.GoodThreshold, 0), FVector2D(W * (T.PerfectThreshold - T.GoodThreshold), H), FLinearColor(1.f, 0.82f, 0.15f, 0.95f));
	BoxPx(TL + FVector2D(W * T.PerfectThreshold, 0), FVector2D(W * (1.f - T.PerfectThreshold), H), FLinearColor(0.3f, 0.9f, 0.35f, 0.95f));
	BoxPx(TL + FVector2D(W * P->GetGaugeValue() - 2.f * Scale, -6.f * Scale), FVector2D(4.f * Scale, H + 12.f * Scale), White);
	// The Space keycap under the bar, pulsing a little.
	const float Pulse = 1.f + 0.08f * FMath::Sin((float)GetWorld()->GetRealTimeSeconds() * 12.f);
	const float KeyW = KeyCap(TEXT("Space"), FVector2D::ZeroVector, SpacePx * Pulse, 1.f, false);
	KeyCap(TEXT("Space"), TL + FVector2D(W * 0.5f - KeyW * 0.5f, H + 26.f * Scale), SpacePx * Pulse, 1.f);
}

void AEFPHUD::DrawAim(const AEFPGameMode& M)
{
	const AEFPPlayer* P = M.GetTrooper();
	if (P->GetState() != EEFPPlayerState::Gliding || ReticleUI.IsValid()) return;
	// (Fallback: the LGUI reticles, EFPHud3D, draw the aim.) Aim dot, 10×10 in the middle (sky blue when the katana's charge would cut something). The height and power line
	// beside it is gone (2026-11-21): the power shows in the air round the trooper (EFPPlayer, the momentum VFX).
	Box(EAnchor::Center, -5.f, -5.f, 10.f, 10.f, P->IsKatanaInReach() ? Sky : White);
}

void AEFPHUD::DrawPopup(const AEFPGameMode& M)
{
	const TArray<FEFPPopup>& Pops = M.GetPopups();
	if (Pops.Num() == 0) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const FEFPPopup& Pop = Pops.Last();
	if (Pop.bGrade && GaugeUI.IsValid()) return; // the grade word rises over the gauge arc instead (DrawGradeWord)
	const float Age = (float)(GetWorld()->GetRealTimeSeconds() - Pop.Time);
	if (Age < 0.f || Age > T.PopupLife) return;
	// Pops in at 1.6× and settles in 0.15 s, fades over its last 0.25 s
	const float Grow = FMath::Lerp(1.6f, 1.f, FMath::Clamp(Age / T.PopupShrink, 0.f, 1.f));
	FLinearColor C = Pop.Color;
	C.A = FMath::Clamp((T.PopupLife - Age) / 0.25f, 0.f, 1.f);
	Text(Pop.Text, EAnchor::Center, 0.f, 170.f - 30.f * Grow, 60.f * Grow, C, EAlign::Center);
}

void AEFPHUD::DrawKillPops(const AEFPGameMode& M)
{
	// Each kill's coins (its points before 2026-11-26's roguelike rules) over where the villain stood (2026-11-26): pops in big, settles, drifts up and fades - the
	// kill read on the spot, not only on the score chip in the corner.
	APlayerController* PC = GetOwningPlayerController();
	const FEFPTuning& T = FEFPTuning::Get();
	if (!PC || T.KillPopLife <= 0.f) return;
	const double Now = GetWorld()->GetRealTimeSeconds();
	for (const FEFPKillPop& K : M.GetKillPops())
	{
		const float Age = (float)(Now - K.Time);
		if (Age < 0.f || Age > T.KillPopLife) continue;
		FVector2D P;
		if (!PC->ProjectWorldLocationToScreen(K.Where, P, true)) continue;
		if (P.X < 0.f || P.Y < 0.f || P.X > Canvas->ClipX || P.Y > Canvas->ClipY) continue;
		const float Grow = FMath::Lerp(1.5f, 1.f, FMath::Clamp(Age / T.PopupShrink, 0.f, 1.f));
		const float Px = T.KillPopSize * Grow;
		const FString Line = FString::Printf(TEXT("+%s"), *Thousands(K.Points));
		const FVector2D Size = Measure(Line, Px, true);
		FLinearColor C = Gold;
		C.A = FMath::Clamp((T.KillPopLife - Age) / 0.25f, 0.f, 1.f);
		const float Rise = T.KillPopRise * Scale * FMath::Sqrt(Age / T.KillPopLife);
		// (kept under the stage code and its line at the top: the watch shot puts a tower's top right there)
		TextAt(FVector2D(P.X - Size.X * 0.5f, FMath::Max(P.Y - Size.Y - Rise, 92.f * Scale)), Line, Px, C, true, true);
	}
}

void AEFPHUD::DrawGradeWord()
{
	// The gauge's judgement over its LGUI arc in the world (EFPHud3D), in the HUD's own font: the canvas text reads
	// better than LGUI's SDF text over the variable Noto face.
	FVector World;
	FString Word;
	FLinearColor C;
	float Grow = 1.f, Alpha = 0.f;
	if (!GaugeUI.IsValid() || !GaugeUI->GetGradeWord(World, Word, C, Grow, Alpha)) return;
	APlayerController* PC = GetOwningPlayerController();
	FVector2D P;
	if (!PC || !PC->ProjectWorldLocationToScreen(World, P, true)) return;
	const float Px = 52.f * Grow;
	const FVector2D Size = Measure(Word, Px);
	C.A = Alpha;
	TextAt(P - Size * 0.5f, Word, Px, C, true);
}

void AEFPHUD::DrawSpeedLines(const AEFPGameMode& M)
{
	const AEFPPlayer* P = M.GetTrooper();
	if (P->GetState() != EEFPPlayerState::Burst) return;
	const FEFPTuning& T = FEFPTuning::Get();
	// Strong just after the burst, fading to a light streaming while running: 32 strokes in from the screen edge
	const float Since = (float)(GetWorld()->GetTimeSeconds() - P->GetBurstStartTime());
	const float Strength = FMath::Lerp(1.f, 0.35f, FMath::Clamp(Since / T.BurstCatchupTime, 0.f, 1.f));
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float R = C.Size();
	const double Now = GetWorld()->GetRealTimeSeconds();
	for (int32 i = 0; i < 32; i++)
	{
		const float Seed = FMath::Frac(FMath::Sin(i * 12.9898f + FMath::FloorToFloat((float)Now * 20.f) * 78.233f) * 43758.5453f);
		const float A = (i + Seed * 0.6f) / 32.f * 2.f * PI;
		const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
		const float Inner = R * FMath::Lerp(0.95f, 0.62f, Strength * (0.6f + 0.4f * Seed));
		FCanvasLineItem L(C + Dir * Inner, C + Dir * R * 1.02f);
		L.LineThickness = (1.5f + 2.5f * Strength) * Scale;
		L.SetColor(FLinearColor(1, 1, 1, 0.25f + 0.45f * Strength));
		Canvas->DrawItem(L);
	}
}

void AEFPHUD::DrawHints(const AEFPGameMode& M)
{
	// One line at the bottom right. The control lines along the bottom are gone (2026-11-19, the user: scouting, the
	// gauge's "초록일 때 [Space] 완벽", the glide's controls and the kick / charge / slash calls - all of it); in their
	// place only what A / D do where they do something (2026-11-25, the user): pick the bearing on the summary, turn
	// in the glide, steer the attack. Elsewhere the skip note.
	const EEFPFlowState F = M.GetFlowState();
	const EEFPPlayerState S = M.GetTrooper()->GetState();
	const bool bFlight = F == EEFPFlowState::InFlight;
	const bool bDash = S == EEFPPlayerState::Kicking || S == EEFPPlayerState::Charging;
	if (bFlight && (S == EEFPPlayerState::Gliding || bDash))
	{
		// The glide (the user, 2026-11-27, every level): its commands one under another at the bottom right, each line
		// written across, the keycaps in one column. The attack's dash the same way with its own (the steering of
		// EFPDashSteer; the katana's charge also cuts where it is on a second click).
		TArray<FString> Lines;
		if (bDash)
		{
			Lines = { TEXT("[A] [D] Steer"), TEXT("[W] Nose up"), TEXT("[S] Nose down") };
			if (S == EEFPPlayerState::Charging) Lines.Add(TEXT("[LMB] Slash"));
		}
		else
		{
			Lines = { TEXT("[A] [D] Turn"), TEXT("[W] Dive"), TEXT("[S] Slow down"), TEXT("[Mouse] Aim"), TEXT("[LMB] Attack") };
			// (no [E] ability line: the user took it out, 2026-11-27)
		}
		const float Px = 26.f, Step = 46.f * Scale;
		float Wide = 0.f;
		for (const FString& L : Lines) Wide = FMath::Max(Wide, PromptWidth(L, Px));
		FVector2D P = At(EAnchor::BottomRight, 40.f, 70.f);
		P.X -= Wide;
		P.Y -= Step * (Lines.Num() - 1);
		for (const FString& L : Lines)
		{
			PromptAt(P, L, Px, Grey, true);
			P.Y += Step;
		}
		return;
	}
	const TCHAR* Keys = nullptr;
	if (F == EEFPFlowState::Summary) Keys = TEXT("[A] [D] Move around");
	else if (F == EEFPFlowState::Observe && M.CanSkip()) Keys = TEXT("[Space] Turn the deck"); // (the deck lies along the train, 11-25)
	if (Keys) Prompt(Keys, EAnchor::BottomRight, 40.f, 70.f, 26.f, Grey, EAlign::Right);
	else if (M.CanSkip()) Text(TEXT("Press any key to skip"), EAnchor::BottomRight, 40.f, 70.f, 26.f, Grey, EAlign::Right);
}

void AEFPHUD::Button(const FString& Label, EAnchor A, float X, float Y, float W, float H, const FLinearColor& C, FName Hit)
{
	Box(A, X, Y, W, H, C);
	EdgeLine(A, X + W * 0.5f, Y + H - 4.f, W, FLinearColor(1.f, 1.f, 1.f, 0.5f));
	Prompt(Label, A, X + W * 0.5f, Y + H * 0.5f - 17.f, 28.f, FLinearColor(0.05f, 0.05f, 0.05f), EAlign::Center, false);
	const FVector2D P = At(A, X, Y);
	AddHitBox(P, FVector2D(W, H) * Scale, Hit, true);
}

void AEFPHUD::DrawResult(const AEFPGameMode& M)
{
	const FEFPStageDef& S = EFPStages::Get(M.GetStageIndex());
	const FEFPRun& Run = M.GetRun();
	const AEFPGameMode::EResult R = M.GetResult();
	const bool bFail = R == AEFPGameMode::EResult::RunFailed;
	const bool bPick = M.IsRewardPending();
	const FLinearColor Accent = bFail ? Red : Green;

	// 720×560 panel
	Panel(EAnchor::Center, -360.f, -280.f, 720.f, 560.f, Accent, 0.9f);
	float Y = -250.f;
	const FString Title = bFail ? FString(TEXT("RUN FAILED"))
		: (R == AEFPGameMode::EResult::RunCleared && !bPick) ? FString(TEXT("RUN CLEARED!"))
		: FString::Printf(TEXT("STAGE %s CLEAR!"), *S.Code);
	Text(Title, EAnchor::Center, 0.f, Y, 52.f, Accent, EAlign::Center);
	EdgeLine(EAnchor::Center, 0.f, Y + 72.f, 560.f, Accent);
	Y += 96.f;

	const float BW = 250.f, BH = 64.f, BY = 190.f;
	if (bFail)
	{
		// The sorties ran out: everything got this run is lost; a new run from the first stage.
		Text(FString::Printf(TEXT("Out of tries at %s"), *S.Code), EAnchor::Center, 0.f, Y, 32.f, White, EAlign::Center);
		Y += 56.f;
		Text(TEXT("Weapons, upgrades and coins are lost"), EAnchor::Center, 0.f, Y, 28.f, Grey, EAlign::Center);
		Button(TEXT("[Enter] Start over"), EAnchor::Center, -BW * 0.5f, BY, BW, BH, Orange, TEXT("Next"));
		return;
	}

	if (!bPick && R == AEFPGameMode::EResult::RunCleared)
	{
		Text(TEXT("The last boss is down"), EAnchor::Center, 0.f, Y, 32.f, White, EAlign::Center);
		Button(TEXT("[Enter] Start over"), EAnchor::Center, -BW * 0.5f, BY, BW, BH, Green, TEXT("Next"));
		return;
	}

	// The coins this clear: base, kills (× each sortie's gauge), sorties left; then what is held now.
	const FEFPRun::FPayout& P = M.GetPayout();
	const float L = -250.f, Rt = 250.f;
	auto Line = [&](const FString& Label, const FString& Value, const FLinearColor& C, float Px)
	{
		Text(Label, EAnchor::Center, L, Y, Px, C);
		Text(Value, EAnchor::Center, Rt, Y, Px, C, EAlign::Right, true, true);
		Y += Px + 10.f;
	};
	if (!bPick)
	{
		Line(TEXT("Clear"), FString::Printf(TEXT("+%d"), P.Base), Grey, 26.f);
		Line(TEXT("Kills"), FString::Printf(TEXT("+%d"), P.Kills), Grey, 26.f);
		Line(FString::Printf(TEXT("Tries left x%d"), P.AttemptsLeft), FString::Printf(TEXT("+%d"), P.ForAttempts), Grey, 26.f);
		EdgeLine(EAnchor::Center, 0.f, Y - 2.f, 500.f, FLinearColor(1.f, 1.f, 1.f, 0.25f));
		Y += 8.f;
		Line(TEXT("Coins"), FString::Printf(TEXT("+%d  (%s)"), P.Total(), *Thousands(Run.Coins)), Gold, 34.f);
		// 강화 and on (no key for 강화: a click)
		Button(TEXT("Upgrade"), EAnchor::Center, -BW - 20.f, BY, BW, BH, Gold, TEXT("Upgrade"));
		Button(TEXT("[Enter] Next stage"), EAnchor::Center, 20.f, BY, BW, BH, Green, TEXT("Next"));
		return;
	}
	// A boss: the coins in one line, then the three to choose from.
	Text(FString::Printf(TEXT("Coins +%d (clear %d · kills %d · tries left %d) · total %s"), P.Total(), P.Base, P.Kills, P.ForAttempts, *Thousands(Run.Coins)),
		EAnchor::Center, 0.f, Y, 22.f, Gold, EAlign::Center);
	Y += 34.f;
	DrawRewardCards(M, Y + 4.f);
}

void AEFPHUD::DrawRewardCards(const AEFPGameMode& M, float Top)
{
	const FEFPRun& Run = M.GetRun();
	const float CW = 200.f, CH = 200.f, Gap = 20.f;
	// (no "which weapon" step after 무기 강화 +1 since 2026-12-03: it goes on the character's own weapon)
	{
		Text(TEXT("Boss reward: pick one"), EAnchor::Center, 0.f, Top, 28.f, White, EAlign::Center);
		const float Y = Top + 46.f;
		for (int32 i = 0; i < (int32)EEFPBossReward::Num; i++)
		{
			const EEFPBossReward R = (EEFPBossReward)i;
			const bool bCan = M.CanTakeReward(R);
			const float X = -1.5f * CW - Gap + i * (CW + Gap);
			const FLinearColor C = bCan ? (i == 0 ? Orange : i == 1 ? Sky : Gold) : Dim;
			Panel(EAnchor::Center, X, Y, CW, CH, C, 0.95f);
			KeyCap(FString::FromInt(i + 1), At(EAnchor::Center, X + 12.f, Y + 24.f), 22.f, bCan ? 1.f : 0.4f);
			// the card's line in two rows: what, and the +1
			FString A = EFPGrowth::RewardName(R), B;
			A.Split(TEXT(" +"), &A, &B);
			Text(A, EAnchor::Center, X + CW * 0.5f, Y + 50.f, 24.f, bCan ? White : Grey, EAlign::Center);
			Text(TEXT("+") + B, EAnchor::Center, X + CW * 0.5f, Y + 86.f, 40.f, C, EAlign::Center, true, true);
			// what it does now
			FString Now;
			if (R == EEFPBossReward::Attempt)
				Now = FString::Printf(TEXT("%d → %d tries a stage"), M.GetAttempts(), M.GetAttempts() + FEFPTuning::Get().BossBonusAttempts);
			else if (R == EEFPBossReward::Ability)
				Now = M.GetAbility() == EEFPAbility::None ? FString(EFPGrowth::bAbilitiesOn ? TEXT("(this character has no ability)") : TEXT("(not available)"))
					: FString::Printf(TEXT("%s Lv %d → %d"), EFPGrowth::AbilityName(M.GetAbility()), Run.AbilityLevel + 1, Run.AbilityLevel + 2);
			else Now = FString::Printf(TEXT("%s +%d → +%d"), EFPGrowth::WeaponName(M.GetPickedWeapon()), Run.Level(M.GetPickedWeapon()),
				FMath::Min(Run.Level(M.GetPickedWeapon()) + 1, EFPGrowth::MaxLevel()));
			Text(Now, EAnchor::Center, X + CW * 0.5f, Y + 150.f, 18.f, Grey, EAlign::Center);
			if (bCan) AddHitBox(At(EAnchor::Center, X, Y), FVector2D(CW, CH) * Scale, FName(*FString::Printf(TEXT("Reward_%d"), i)), true);
		}
	}
}

void AEFPHUD::DrawUpgrade(const AEFPGameMode& M)
{
	// The user's layout (2026-11-26): the deck on the left (the anvil, the NPC, the trooper with the weapon), on the
	// right a panel - the coins on top, the weapons had (▶ the picked one, its level), the next level's chance, the
	// two buttons with their costs, and [Enter] 다음 스테이지. (Reference px from the screen's top left: the panel's
	// left edge PL, its top PT.)
	const FEFPRun& Run = M.GetRun();
	const float RefW = Canvas->ClipX / Scale, RefH = Canvas->ClipY / Scale;
	const float W = 460.f, H = 640.f;
	const float PL = RefW - 40.f - W, PT = FMath::Max(100.f, (RefH - H) * 0.5f);
	const float In = 28.f, Right = PL + W - In;
	Panel(EAnchor::TopLeft, PL, PT, W, H, Gold, 0.9f);
	float Row = PT + 22.f;
	Text(TEXT("UPGRADE"), EAnchor::TopLeft, PL + In, Row, 40.f, Gold);
	Text(FString::Printf(TEXT("COINS %s"), *Thousands(Run.Coins)), EAnchor::TopLeft, Right, Row + 8.f, 30.f, Gold, EAlign::Right, true, true);
	Row += 64.f;
	EdgeLine(EAnchor::TopLeft, PL + W * 0.5f, Row, W - 40.f, Gold);
	Row += 20.f;

	// The weapon: the character's own, the only one (2026-12-03, the user - no picking between two any more)
	const EEFPWeapon Picked = M.GetUpgradeWeapon();
	{
		const FLinearColor C = Picked == EEFPWeapon::Katana ? Sky : Orange;
		Box(EAnchor::TopLeft, PL + 16.f, Row - 6.f, W - 32.f, 58.f, FLinearColor(C.R, C.G, C.B, 0.18f));
		Text(EFPGrowth::WeaponName(Picked), EAnchor::TopLeft, PL + In, Row + 4.f, 32.f, C);
		Text(FString::Printf(TEXT("+%d"), Run.Level(Picked)), EAnchor::TopLeft, Right, Row + 2.f, 36.f, White, EAlign::Right, true, true);
		Row += 66.f;
	}
	Row += 8.f;
	EdgeLine(EAnchor::TopLeft, PL + W * 0.5f, Row, W - 40.f, FLinearColor(1.f, 1.f, 1.f, 0.25f));
	Row += 22.f;

	// The next level of the picked weapon
	const int32 Lv = Run.Level(Picked);
	const float BW = (W - In * 2.f - 16.f) * 0.5f, BH = 70.f;
	if (Lv >= EFPGrowth::MaxLevel())
		Text(TEXT("MAX LEVEL"), EAnchor::TopLeft, PL + W * 0.5f, Row + 40.f, 34.f, Gold, EAlign::Center);
	else
	{
		Text(FString::Printf(TEXT("+%d → +%d"), Lv, Lv + 1), EAnchor::TopLeft, PL + In, Row, 32.f, White, EAlign::Left, true, true);
		Text(FString::Printf(TEXT("Success %d%%"), FMath::RoundToInt(EFPGrowth::StepChance(Lv) * 100.f)), EAnchor::TopLeft, Right, Row + 2.f, 30.f,
			White, EAlign::Right);
		Row += 46.f;
		Text(TEXT("A failed normal upgrade loses the coins and one level"), EAnchor::TopLeft, PL + In, Row, 17.f, Grey);
		Row += 36.f;
		const int32 Cost = EFPGrowth::StepCost(Lv, false), Sure = EFPGrowth::StepCost(Lv, true);
		Button(FString::Printf(TEXT("Normal %d"), Cost), EAnchor::TopLeft, PL + In, Row, BW, BH, Run.Coins >= Cost ? Orange : Dim, TEXT("UpNormal"));
		Button(FString::Printf(TEXT("Sure %d"), Sure), EAnchor::TopLeft, PL + In + BW + 16.f, Row, BW, BH, Run.Coins >= Sure ? Gold : Dim, TEXT("UpSure"));
		Row += BH + 8.f;
		Text(TEXT("A sure upgrade never fails"), EAnchor::TopLeft, PL + In + BW + 16.f + BW * 0.5f, Row, 17.f, Grey, EAlign::Center);
	}
	// The last 강화's outcome flashes the panel's edges (green / red)
	const float Since = (float)(GetWorld()->GetRealTimeSeconds() - M.GetLastUpgradeTime());
	if (Since >= 0.f && Since < 0.6f && (M.GetLastUpgrade() == EEFPUpgradeResult::Success || M.GetLastUpgrade() == EEFPUpgradeResult::Failed))
	{
		const FLinearColor F = (M.GetLastUpgrade() == EEFPUpgradeResult::Success ? Green : Red) * FLinearColor(1.f, 1.f, 1.f, 1.f - Since / 0.6f);
		EdgeLine(EAnchor::TopLeft, PL + W * 0.5f, PT + 2.f, W, F);
		EdgeLine(EAnchor::TopLeft, PL + W * 0.5f, PT + H - 4.f, W, F);
	}
	// On
	Button(TEXT("[Enter] Next stage"), EAnchor::TopLeft, PL + In, PT + H - 22.f - BH, W - In * 2.f, BH, Green, TEXT("Next"));
}

void AEFPHUD::DrawAbility(const AEFPGameMode& M)
{
	const EEFPAbility A = M.GetAbility();
	const EEFPFlowState F = M.GetFlowState();
	if (A == EEFPAbility::None || M.IsDevLevel()) return; // (not on the dev test level: the user, for filming)
	// Only from the launch on (the user, 2026-11-29: not while the launch is being prepared - scouting, the sortie, the
	// gauge): in flight, and after it while the ability still works.
	if (F != EEFPFlowState::InFlight && !(F == EEFPFlowState::Watching && M.IsAbilityActive())) return;
	// The 3D one beside the body (AEFPAbilityUI, 2026-11-29) draws the arc and the key cap; here only its words, in the
	// HUD's font, sized with the cap as it shows on screen: E in the cap, the name under it.
	if (AbilityUI.IsValid())
	{
		FVector Key, KeyTop, NameAt;
		FLinearColor LC;
		float LA = 0.f;
		APlayerController* PC = GetOwningPlayerController();
		FVector2D K, KT, NP;
		if (!PC || !AbilityUI->GetLabels(Key, KeyTop, NameAt, LC, LA)) return;
		if (!PC->ProjectWorldLocationToScreen(Key, K, true) || !PC->ProjectWorldLocationToScreen(KeyTop, KT, true)
			|| !PC->ProjectWorldLocationToScreen(NameAt, NP, true)) return;
		const float CapPx = 2.f * (float)(K - KT).Size(); // the cap's side on screen
		if (CapPx < 6.f) return;
		LC.A = LA;
		const float KeyPx = CapPx * 0.62f / Scale;
		const FVector2D KS = Measure(TEXT("E"), KeyPx);
		TextAt(K - KS * 0.5f, TEXT("E"), KeyPx, FLinearColor(1.f, 1.f, 1.f, LA), true);
		const FString Label = EFPGrowth::AbilityName(A);
		const float NamePx = FMath::Max(CapPx * 0.5f / Scale, 13.f);
		const FVector2D LS = Measure(Label, NamePx);
		TextAt(FVector2D(NP.X - LS.X * 0.5f, NP.Y), Label, NamePx, LC, true);
		return;
	}
	// (Fallback, no LGUI layer:) A round icon bottom middle (the user: like Overwatch's ultimate): lit in the ability's colour while it can still
	// be used this stage (breathing in the glide, where E uses it), its ring running down while it works, dark once spent.
	const FEFPRun& Run = M.GetRun();
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bActive = M.IsAbilityActive();
	const bool bSpent = Run.bAbilityUsed && !bActive;
	const bool bNow = M.CanUseAbility();
	const FLinearColor C = A == EEFPAbility::SlowTime ? FLinearColor(0.55f, 0.85f, 1.f) : FLinearColor(1.f, 0.45f, 0.75f);
	const FVector2D Ctr = At(EAnchor::Bottom, 0.f, 110.f);
	const float Since = (float)(Now - M.GetAbilityTime());
	const float Pop = Since >= 0.f && Since < 0.25f ? FMath::Sin(PI * Since / 0.25f) : 0.f;
	const float R = 44.f * Scale * (1.f + 0.2f * Pop);
	const float Breath = bNow ? 0.5f + 0.5f * FMath::Sin((float)Now * 5.f) : 0.f;
	Disc(Ctr, R, FLinearColor(0.02f, 0.03f, 0.06f, 0.85f), 40);
	if (bActive)
	{
		RingPx(Ctr, R, 3.f * Scale, FLinearColor(C.R, C.G, C.B, 0.25f));
		ArcBand(Ctr, R - 6.f * Scale, R, 0.f, 2.f * PI * M.AbilityActiveFraction(), C);
	}
	else if (bSpent) RingPx(Ctr, R, 2.f * Scale, Dim);
	else RingPx(Ctr, R, (3.f + 3.f * Breath) * Scale, C * FLinearColor(1.f, 1.f, 1.f, 0.75f + 0.25f * Breath));
	// the glyph: an hourglass (time slowed) or a big sword over a small one (the weapon grown)
	const FLinearColor G = bSpent ? Dim : C;
	const float S = R * 0.45f;
	if (A == EEFPAbility::SlowTime)
	{
		Tri(Ctr + FVector2D(-S, -S), Ctr + FVector2D(S, -S), Ctr, G);
		Tri(Ctr + FVector2D(-S, S), Ctr + FVector2D(S, S), Ctr, G);
		LinePx(Ctr + FVector2D(-S * 1.25f, -S), Ctr + FVector2D(S * 1.25f, -S), 3.f * Scale, G);
		LinePx(Ctr + FVector2D(-S * 1.25f, S), Ctr + FVector2D(S * 1.25f, S), 3.f * Scale, G);
	}
	else
	{
		WeaponGlyph(EEFPWeapon::Katana, Ctr + FVector2D(-S * 0.45f, S * 0.3f), R * 0.7f, G * FLinearColor(1.f, 1.f, 1.f, 0.45f));
		WeaponGlyph(EEFPWeapon::Katana, Ctr + FVector2D(S * 0.2f, -S * 0.1f), R * 1.2f, G);
	}
	// [E] on its rim, the name under it
	KeyCap(TEXT("E"), Ctr + FVector2D(R * 0.6f, R * 0.75f), 18.f, bSpent ? 0.4f : 1.f);
	const FString Name = EFPGrowth::AbilityName(A);
	const FVector2D NS = Measure(Name, 18.f);
	TextAt(FVector2D(Ctr.X - NS.X * 0.5f, Ctr.Y + R + 6.f * Scale), Name, 18.f, bSpent ? Grey : C, true);
}

void AEFPHUD::DrawDevMenu(const AEFPGameMode& M)
{
	const FEFPRun& Run = M.GetRun();
	if (M.GetDevMenu() == AEFPGameMode::EDevMenu::Stages)
	{
		// Every stage, five to a row (a region a row): its code big, its name under it; the one in play marked.
		const int32 N = EFPStages::Num(), Cols = AEFPGameMode::DevStageColumns, Rows = (N + Cols - 1) / Cols;
		const float CW = 250.f, CH = 130.f, Gap = 14.f, In = 36.f;
		const float W = In * 2.f + Cols * CW + (Cols - 1) * Gap, H = 110.f + Rows * (CH + Gap) + 56.f;
		const float L = -W * 0.5f, T = -H * 0.5f;
		Panel(EAnchor::Center, L, T, W, H, Orange, 0.94f);
		Text(TEXT("STAGES"), EAnchor::Center, L + In, T + 22.f, 38.f, Orange);
		Text(TEXT("DEV TEST LEVEL"), EAnchor::Center, L + W - In, T + 34.f, 22.f, Grey, EAlign::Right);
		for (int32 i = 0; i < N; i++)
		{
			const FEFPStageDef& S = EFPStages::Get(i);
			const float X = L + In + (i % Cols) * (CW + Gap), Y = T + 96.f + (i / Cols) * (CH + Gap);
			const bool bOn = i == M.GetDevStagePick(), bHere = i == M.GetStageIndex();
			const FLinearColor C = S.bBoss ? Red : Orange;
			Box(EAnchor::Center, X, Y, CW, CH, bOn ? FLinearColor(C.R, C.G, C.B, 0.35f) : FLinearColor(0.f, 0.f, 0.f, 0.45f));
			if (bOn) EdgeLine(EAnchor::Center, X + CW * 0.5f, Y + CH - 6.f, CW, C);
			Text(S.Code, EAnchor::Center, X + 16.f, Y + 10.f, 44.f, bOn ? White : Grey, EAlign::Left, true, true);
			if (S.bBoss) Text(TEXT("BOSS"), EAnchor::Center, X + CW - 14.f, Y + 18.f, 22.f, Red, EAlign::Right);
			else if (bHere) Text(TEXT("NOW"), EAnchor::Center, X + CW - 14.f, Y + 18.f, 22.f, Green, EAlign::Right);
			Text(S.DisplayName, EAnchor::Center, X + 16.f, Y + 78.f, 22.f, bOn ? White : Grey);
			AddHitBox(At(EAnchor::Center, X, Y), FVector2D(CW, CH) * Scale, FName(*FString::Printf(TEXT("DevStage_%d"), i)), true);
		}
		Prompt(TEXT("[W][A][S][D] Select · [Enter] Go · [F1] Close"), EAnchor::Center, 0.f, T + H - 50.f, 24.f, Grey, EAlign::Center);
		return;
	}

	// The 강화 levels: a row of +0..+10 for each weapon, in the level's own colour; the one on lit.
	const int32 Max = EFPGrowth::MaxLevel();
	const FEFPTuning& Tune = FEFPTuning::Get();
	const float CW = 84.f, CH = 70.f, Gap = 8.f, In = 36.f, Label = 190.f;
	const float W = In * 2.f + Label + (Max + 1) * CW + Max * Gap, H = 110.f + EFPGrowth::NumWeapons * (CH + 26.f) + 50.f;
	const float L = -W * 0.5f;
	// (at the top under the stage name: scouting, the character stands bottom left and the aura must stay in sight)
	const float T = -Canvas->ClipY * 0.5f / Scale + 96.f;
	Panel(EAnchor::Center, L, T, W, H, Gold, 0.9f);
	Text(TEXT("UPGRADE LEVELS"), EAnchor::Center, L + In, T + 22.f, 38.f, Gold);
	Text(TEXT("DEV TEST LEVEL"), EAnchor::Center, L + W - In, T + 34.f, 22.f, Grey, EAlign::Right);
	for (int32 r = 0; r < EFPGrowth::NumWeapons; r++)
	{
		const EEFPWeapon Wp = (EEFPWeapon)r;
		const float Y = T + 96.f + r * (CH + 26.f);
		const bool bRow = Wp == M.GetDevWeapon();
		const FLinearColor WC = Wp == EEFPWeapon::Katana ? Sky : Orange;
		if (bRow) Box(EAnchor::Center, L + 14.f, Y - 8.f, W - 28.f, CH + 16.f, FLinearColor(WC.R, WC.G, WC.B, 0.14f));
		KeyCap(FString::FromInt(r + 1), At(EAnchor::Center, L + In, Y + CH * 0.5f), 20.f, 1.f);
		Text(FString::Printf(TEXT("%s%s"), bRow ? TEXT("▶ ") : TEXT(""), EFPGrowth::WeaponName(Wp)), EAnchor::Center, L + In + 44.f, Y + 16.f, 30.f,
			bRow ? WC : Grey);
		AddHitBox(At(EAnchor::Center, L + 14.f, Y - 8.f), FVector2D(In + Label - 14.f, CH + 16.f) * Scale, FName(*FString::Printf(TEXT("DevRow_%d"), r)), true);
		for (int32 lv = 0; lv <= Max; lv++)
		{
			const float X = L + In + Label + lv * (CW + Gap);
			const bool bOn = lv == Run.Level(Wp);
			// the level's colour (the aura's first one), brought into 0..1; +0 has none
			FLinearColor C = Grey;
			if (lv > 0)
			{
				C = Tune.AuraColour1[FMath::Min(lv, 10) - 1];
				const float Peak = FMath::Max3(C.R, C.G, C.B);
				if (Peak > 1.f) C = C * (1.f / Peak);
				C.A = 1.f;
			}
			Box(EAnchor::Center, X, Y, CW, CH, bOn ? FLinearColor(C.R, C.G, C.B, 0.55f) : FLinearColor(0.f, 0.f, 0.f, 0.45f));
			Box(EAnchor::Center, X, Y + CH - 6.f, CW, 6.f, FLinearColor(C.R, C.G, C.B, bOn ? 1.f : 0.6f));
			Text(FString::Printf(TEXT("+%d"), lv), EAnchor::Center, X + CW * 0.5f, Y + 14.f, 34.f, bOn ? White : Grey, EAlign::Center, true, true);
			AddHitBox(At(EAnchor::Center, X, Y), FVector2D(CW, CH) * Scale, FName(*FString::Printf(TEXT("DevLv_%d_%d"), r, lv)), true);
		}
	}
	Prompt(TEXT("[W][S] Weapon · [A][D] Level · [F2] Close"), EAnchor::Center, 0.f, T + H - 46.f, 24.f, Grey, EAlign::Center);
}

void AEFPHUD::NotifyHitBoxClick(FName BoxName)
{
	Super::NotifyHitBoxClick(BoxName);
	AEFPGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<AEFPGameMode>() : nullptr;
	if (!M) return;
	const FString B = BoxName.ToString();
	// (a dev menu open: only its own boxes take the click, not the screen's under it)
	if (M->IsDevMenuOpen())
	{
		if (B.StartsWith(TEXT("DevStage_"))) M->DevGoStage(FCString::Atoi(*B.RightChop(9)));
		else if (B.StartsWith(TEXT("DevRow_"))) M->DevPickWeapon((EEFPWeapon)FCString::Atoi(*B.RightChop(7)));
		else if (B.StartsWith(TEXT("DevLv_")))
		{
			FString R, Lv;
			if (B.RightChop(6).Split(TEXT("_"), &R, &Lv)) M->DevSetLevel((EEFPWeapon)FCString::Atoi(*R), FCString::Atoi(*Lv));
		}
		return;
	}
	if (BoxName == TEXT("Next")) M->NextStage();
	else if (BoxName == TEXT("Upgrade")) M->EnterUpgrade();
	else if (BoxName == TEXT("UpNormal")) M->Upgrade(false);
	else if (BoxName == TEXT("UpSure")) M->Upgrade(true);
	else if (B.StartsWith(TEXT("Reward_"))) M->ChooseReward((EEFPBossReward)FCString::Atoi(*B.RightChop(7)));
	else if (BoxName == TEXT("SelectGo")) M->ConfirmCharacter();
	else if (BoxName == TEXT("SelectBack")) M->ShowAllCharacters();
	else if (B.StartsWith(TEXT("Title_"))) M->ChooseTitle(FCString::Atoi(*B.RightChop(6)));
	else if (B.StartsWith(TEXT("Char_")))
	{
		// a click on a body picks it (the camera goes in on her); on the one shown, starts with her
		const int32 I = FCString::Atoi(*B.RightChop(5));
		if (M->IsCharacterShown() && EFPAssets::SelectableCharacter(I) == M->GetCharacter()) M->ConfirmCharacter();
		else M->PickCharacter(I);
	}
}

void AEFPHUD::NotifyHitBoxBeginCursorOver(FName BoxName)
{
	Super::NotifyHitBoxBeginCursorOver(BoxName);
	AEFPGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<AEFPGameMode>() : nullptr;
	if (M && !M->IsDevMenuOpen() && BoxName.ToString().StartsWith(TEXT("Title_"))) M->PickTitle(FCString::Atoi(*BoxName.ToString().RightChop(6)));
}

void AEFPHUD::DrawTitle(const AEFPGameMode& M)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const float W = Canvas->ClipX / Scale, H = Canvas->ClipY / Scale; // the screen in reference px
	// the film's white (its end and its start), under the menu
	if (const AEFPTitleScene* Film = M.GetTitleScene())
		if (const float Fade = Film->GetFade(); Fade > 0.f) Box(EAnchor::TopLeft, 0.f, 0.f, W, H, FLinearColor(1.f, 1.f, 1.f, Fade));
	// film bars
	const float Bar = H * 0.075f;
	Box(EAnchor::TopLeft, 0.f, 0.f, W, Bar, FLinearColor::Black);
	Box(EAnchor::TopLeft, 0.f, H - Bar, W, Bar, FLinearColor::Black);
	// a dark wash on the left under the menu, fading out to the right
	// (a few quads with the alpha on their corners, the GPU blending across: boxes side by side showed as stripes)
	{
		const float WashPx = 760.f * Scale, Y0 = Bar * Scale, Y1 = Canvas->ClipY - Bar * Scale;
		constexpr int32 Steps = 8;
		TArray<FCanvasUVTri> Tris;
		auto Alpha = [](float U) { return 0.62f * FMath::Square(1.f - U); };
		for (int32 I = 0; I < Steps; I++)
		{
			const float U0 = (float)I / Steps, U1 = (float)(I + 1) / Steps;
			const FLinearColor C0(0.f, 0.f, 0.02f, Alpha(U0)), C1(0.f, 0.f, 0.02f, Alpha(U1));
			const FVector2D A(WashPx * U0, Y0), B(WashPx * U1, Y0), C(WashPx * U1, Y1), D(WashPx * U0, Y1);
			FCanvasUVTri& T0 = Tris.AddDefaulted_GetRef();
			T0.V0_Pos = A; T0.V1_Pos = B; T0.V2_Pos = C;
			T0.V0_Color = C0; T0.V1_Color = C1; T0.V2_Color = C1;
			FCanvasUVTri& T1 = Tris.AddDefaulted_GetRef();
			T1.V0_Pos = A; T1.V1_Pos = C; T1.V2_Pos = D;
			T1.V0_Color = C0; T1.V1_Color = C1; T1.V2_Color = C0;
		}
		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}

	// the menu
	const float Since = (float)(GetWorld()->GetRealTimeSeconds() - M.GetTitleChangeTime());
	const float Pop = Since < T.WeaponPopTime * 2.f ? 1.f + 0.12f * FMath::Sin(PI * Since / (T.WeaponPopTime * 2.f)) : 1.f;
	const float Left = 150.f, Step = 96.f;
	const float Top = H * 0.5f - Step * 1.5f;
	for (int32 I = 0; I < (int32)AEFPGameMode::ETitleItem::Num; I++)
	{
		const bool bPicked = I == M.GetTitlePick();
		const FString Name = AEFPGameMode::TitleItemName(I);
		const float Y = Top + I * Step;
		const float Px = bPicked ? 50.f * Pop : 40.f;
		const FVector2D Size = Measure(Name, Px) / Scale;
		const float Lead = bPicked ? 26.f : 0.f; // the picked one stands out a little to the right
		if (bPicked)
		{
			// a short orange bar before it and the glowing line under it
			Box(EAnchor::TopLeft, Left - 34.f, Y + Size.Y * 0.5f - 22.f, 8.f, 44.f, Orange);
			EdgeLine(EAnchor::TopLeft, Left + Lead + Size.X * 0.5f, Y + Size.Y + 2.f, Size.X + 80.f, Orange);
		}
		const bool bEnabled = AEFPGameMode::IsTitleItemEnabled(I);
		Text(Name, EAnchor::TopLeft, Left + Lead, Y, Px, bPicked ? Orange : bEnabled ? FLinearColor(0.92f, 0.92f, 0.95f, 0.82f) : FLinearColor(0.55f, 0.56f, 0.6f, 0.4f));
		if (bEnabled) AddHitBox(At(EAnchor::TopLeft, Left - 40.f, Y - 14.f), FVector2D(460.f, Step - 8.f) * Scale, FName(*FString::Printf(TEXT("Title_%d"), I)), true);
	}
	DrawPopup(M);
}

void AEFPHUD::DrawSelect(const AEFPGameMode& M)
{
	const AEFPCharacterSelect* Row = M.GetCharacterSelect();
	APlayerController* PC = GetOwningPlayerController();
	if (!Row || !PC) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const bool bShown = M.IsCharacterShown() && Row->GetPicked() != INDEX_NONE;
	// 2026-12-03 the user: "고를 때 나오는 UI 또한 우리 좀 더 세련된 디자인 있잖아 기존에 들고 있는거 적극적으로 활용해" -
	// the title menu's and the clear / upgrade panels' look (film bars, the orange marker and glowing line, the navy
	// circuit panel of MenuBuilderCarousel, the icon pack's keycaps, the display face) instead of flat boxes.
	const float RefW = Canvas->ClipX / Scale, RefH = Canvas->ClipY / Scale;
	const float Bar = RefH * 0.06f;
	Box(EAnchor::TopLeft, 0.f, 0.f, RefW, Bar, FLinearColor(0.f, 0.f, 0.f, 0.85f));
	Box(EAnchor::TopLeft, 0.f, RefH - Bar, RefW, Bar, FLinearColor(0.f, 0.f, 0.f, 0.85f));
	{
		// the heading as the title menu's picked line: a short orange bar before it, the glowing line under it
		const float HL = 80.f, HY = Bar + 34.f;
		const FVector2D HS = Measure(TEXT("SELECT CHARACTER"), 40.f, true) / Scale;
		Box(EAnchor::TopLeft, HL - 30.f, HY + HS.Y * 0.5f - 20.f, 8.f, 40.f, Orange);
		Text(TEXT("SELECT CHARACTER"), EAnchor::TopLeft, HL, HY, 40.f, White, EAlign::Left, true, true);
		EdgeLine(EAnchor::TopLeft, HL + HS.X * 0.5f, HY + HS.Y + 4.f, HS.X + 80.f, Orange);
		// which of how many, with the keys that step along the row
		const FString Count = FString::Printf(TEXT("%d / %d"), FMath::Max(Row->GetPicked() + 1, 0), Row->Num());
		const float CY = HY + HS.Y + 34.f;
		const FVector2D KA = At(EAnchor::TopLeft, HL, CY + 14.f);
		const float AW = KeyCap(TEXT("A"), KA, 24.f, 0.9f);
		Text(Row->GetPicked() == INDEX_NONE ? FString(TEXT("-")) : Count, EAnchor::TopLeft, HL + AW / Scale + 14.f, CY, 24.f, Grey, EAlign::Left, true, true);
		const float CW = Measure(Row->GetPicked() == INDEX_NONE ? FString(TEXT("-")) : Count, 24.f, true).X / Scale;
		KeyCap(TEXT("D"), At(EAnchor::TopLeft, HL + AW / Scale + 28.f + CW, CY + 14.f), 24.f, 0.9f);
	}

	// Each body's box on screen is its click target. The wide shot (nobody picked) writes each name on the floor before
	// her seat; the close shot writes the picked one's big under her, swelling a moment as it changes.
	const float Since = (float)(GetWorld()->GetRealTimeSeconds() - M.GetCharacterChangeTime());
	const float Pop = Since < T.WeaponPopTime * 2.f ? 1.f + 0.15f * FMath::Sin(PI * Since / (T.WeaponPopTime * 2.f)) : 1.f;
	for (int32 I = 0; I < Row->Num(); I++)
	{
		const USkeletalMeshComponent* B = Row->GetBody(I);
		if (!B) continue;
		const FBox Body = B->Bounds.GetBox();
		FVector2D Lo(1e9, 1e9), Hi(-1e9, -1e9);
		bool bOn = false;
		for (int32 K = 0; K < 8; K++)
		{
			const FVector Corner((K & 1) ? Body.Max.X : Body.Min.X, (K & 2) ? Body.Max.Y : Body.Min.Y, (K & 4) ? Body.Max.Z : Body.Min.Z);
			FVector2D S;
			if (!PC->ProjectWorldLocationToScreen(Corner, S, true)) continue;
			Lo = FVector2D(FMath::Min(Lo.X, S.X), FMath::Min(Lo.Y, S.Y));
			Hi = FVector2D(FMath::Max(Hi.X, S.X), FMath::Max(Hi.Y, S.Y));
			bOn = true;
		}
		if (!bOn) continue;
		Lo = FVector2D(FMath::Max(Lo.X, 0.0), FMath::Max(Lo.Y, 130.0 * Scale));
		Hi = FVector2D(FMath::Min(Hi.X, (double)Canvas->ClipX), FMath::Min(Hi.Y, Canvas->ClipY - 190.0 * Scale));
		if (Hi.X > Lo.X && Hi.Y > Lo.Y) AddHitBox(Lo, Hi - Lo, FName(*FString::Printf(TEXT("Char_%d"), I)), true);
		if (bShown) continue;
		FVector2D Feet;
		if (!PC->ProjectWorldLocationToScreen(Row->GetFeet(I), Feet, true)) continue;
		// A nameplate under her: the navy panel, her number's keycap, the name in the display face, a glowing line
		// (the floor before the bench runs off the bottom of the wide shot: it stays on screen under her)
		const FString Name = EFPAssets::Character(EFPAssets::SelectableCharacter(I)).Name;
		// (as wide as the name needs, with room either side: GRANDMA filled the old fixed 250 to its edge - the user,
		// 2026-12-03: "할머니 버튼이 되게 널널하지 못하거든")
		const float PH = 62.f, Pad = 30.f, Gap = 16.f;
		const float KW = KeyCap(FString::FromInt(I + 1), FVector2D::ZeroVector, 30.f, 1.f, false) / Scale;
		const FVector2D NS = Measure(Name, 30.f, true) / Scale;
		const float PW = FMath::Max(250.f, Pad + KW + Gap + NS.X + Pad);
		const float PX = Feet.X / Scale - PW * 0.5f;
		const float PY = FMath::Min((float)Feet.Y / Scale + 6.f, RefH - Bar - PH - 18.f);
		Panel(EAnchor::TopLeft, PX, PY, PW, PH, Orange, 0.88f);
		// (the keycap and the name centred together in the plate)
		const float CX = PX + (PW - (KW + Gap + NS.X)) * 0.5f;
		KeyCap(FString::FromInt(I + 1), At(EAnchor::TopLeft, CX, PY + PH * 0.5f), 30.f, 1.f);
		Text(Name, EAnchor::TopLeft, CX + KW + Gap, PY + (PH - NS.Y) * 0.5f, 30.f, White, EAlign::Left, true, true);
	}
	if (!bShown) return;

	// The picked one: a panel on the right as the upgrade screen's - her name, her weapon, her ability, the two buttons.
	const int32 Char = M.GetCharacter();
	const EFPAssets::FCharacterDef& Def = EFPAssets::Character(Char);
	const EEFPWeapon Weapon = Def.bKatana ? EEFPWeapon::Katana : EEFPWeapon::Kick;
	const FLinearColor WeaponC = Def.bKatana ? Sky : Orange;
	// (her ability is not shown here for now - the user, 2026-12-03: "능력 일단 보여주지 말아 제외해"; put
	// EFPGrowth::AbilityOf(Def.Id) back to show its row again)
	const EEFPAbility Ability = EEFPAbility::None;
	const float W = 440.f, H = Ability != EEFPAbility::None ? 470.f : 390.f;
	const float PL = RefW - 60.f - W, PT = FMath::Max(Bar + 30.f, (RefH - H) * 0.5f);
	const float In = 28.f, Right = PL + W - In;
	Panel(EAnchor::TopLeft, PL, PT, W, H, Orange, 0.9f);
	float Y = PT + 22.f;
	Text(TEXT("CHARACTER"), EAnchor::TopLeft, PL + In, Y, 24.f, Grey, EAlign::Left, true, true);
	Text(FString::Printf(TEXT("%d / %d"), Row->GetPicked() + 1, Row->Num()), EAnchor::TopLeft, Right, Y, 24.f, Grey, EAlign::Right, true, true);
	Y += 38.f;
	const float Px = 60.f * Pop;
	Text(Def.Name, EAnchor::TopLeft, PL + In, Y, Px, Orange, EAlign::Left, true, true);
	Y += 82.f;
	EdgeLine(EAnchor::TopLeft, PL + W * 0.5f, Y, W - 40.f, Orange);
	Y += 22.f;
	// her weapon: its glyph and name on a band of its colour
	Box(EAnchor::TopLeft, PL + 16.f, Y - 6.f, W - 32.f, 62.f, FLinearColor(WeaponC.R, WeaponC.G, WeaponC.B, 0.18f));
	WeaponGlyph(Weapon, At(EAnchor::TopLeft, PL + In + 22.f, Y + 25.f), 40.f * Scale, WeaponC);
	Text(TEXT("WEAPON"), EAnchor::TopLeft, Right, Y + 12.f, 20.f, Grey, EAlign::Right, true, true);
	Text(EFPGrowth::WeaponName(Weapon), EAnchor::TopLeft, PL + In + 56.f, Y + 6.f, 32.f, WeaponC);
	Y += 74.f;
	if (Ability != EEFPAbility::None)
	{
		// her ability, behind its key
		Box(EAnchor::TopLeft, PL + 16.f, Y - 6.f, W - 32.f, 62.f, FLinearColor(1.f, 1.f, 1.f, 0.06f));
		const float EW = KeyCap(TEXT("E"), At(EAnchor::TopLeft, PL + In + 4.f, Y + 25.f), 30.f, 1.f);
		Text(TEXT("ABILITY"), EAnchor::TopLeft, Right, Y + 12.f, 20.f, Grey, EAlign::Right, true, true);
		Text(EFPGrowth::AbilityName(Ability), EAnchor::TopLeft, PL + In + 4.f + EW / Scale + 16.f, Y + 6.f, 32.f, White);
		Y += 74.f;
	}
	EdgeLine(EAnchor::TopLeft, PL + W * 0.5f, Y + 4.f, W - 40.f, FLinearColor(1.f, 1.f, 1.f, 0.25f));
	// the buttons: back (the wide shot again) and start
	const float BH = 70.f, BW = (W - In * 2.f - 16.f) * 0.5f;
	Button(TEXT("[S] Back"), EAnchor::TopLeft, PL + In, PT + H - 22.f - BH, BW * 0.8f, BH, Grey, TEXT("SelectBack"));
	Button(TEXT("[Space] Start"), EAnchor::TopLeft, PL + In + BW * 0.8f + 16.f, PT + H - 22.f - BH, W - In * 2.f - BW * 0.8f - 16.f, BH, Orange,
		TEXT("SelectGo"));
}

// ----- Reading the structure: the map, the summary, the edge arrows -----

namespace
{
	FLinearColor MaterialInk(EBlockMaterial Mat)
	{
		switch (Mat)
		{
		case EBlockMaterial::Glass: return FLinearColor(0.55f, 0.85f, 1.f, 0.55f);
		case EBlockMaterial::Wood: return FLinearColor(0.62f, 0.42f, 0.24f, 0.95f);
		default: return FLinearColor(0.6f, 0.62f, 0.66f, 0.95f);
		}
	}
}

void AEFPHUD::DrawMap(const AEFPGameMode& M, const FVector2D& C, float R, bool bBig)
{
	const AEFPStage* St = M.GetStage();
	const AEFPTrain* Train = M.GetTrain();
	if (!St) return;
	const FEFPStageDef& S = EFPStages::Get(M.GetStageIndex());
	const FVector Anchor = St->GetActorLocation();
	// Scale: the work zone (everything in the stage) fills the inner disc. Map up = the stage's +X (away from its
	// front), right = +Y: the way a top view of the level reads, front at the bottom.
	double RangeM = 10.0;
	const FBox2D Z = AEFPStage::ZoneBounds(S);
	if (Z.bIsValid)
		for (const FVector2D& K : { Z.Min, Z.Max, FVector2D(Z.Min.X, Z.Max.Y), FVector2D(Z.Max.X, Z.Min.Y) })
			RangeM = FMath::Max(RangeM, K.Size() + 1.0);
	const float Inner = R * 0.8f;
	const double PxPerCm = Inner / (RangeM * EFP::M);
	auto ToMap = [&](const FVector& W) { const FVector D = W - Anchor; return C + FVector2D(D.Y, -D.X) * PxPerCm; };
	auto BearingDir = [](float Deg) { const float A = FMath::DegreesToRadians(Deg); return FVector2D(FMath::Sin(A), -FMath::Cos(A)); };

	Disc(C, R, FLinearColor(0.01f, 0.03f, 0.07f, bBig ? 0.86f : 0.72f), 48);
	// The sand: the one big island fills the inner disc; middle-sized islands (2026-12-03) are drawn where and as big
	// as they are (flat top plus about the first 6 m of beach).
	const FLinearColor Sand(0.55f, 0.46f, 0.31f, 0.45f);
	if (S.Islands.Num() == 0) Disc(C, Inner * 1.08f, Sand, 40);
	for (const FEFPIslandDef& I : S.Islands)
		Disc(ToMap(St->SpecToWorld(FVector(I.X, 0, I.Z))), (float)((I.FlatM + 6.f * I.BeachScale) * EFP::M * PxPerCm), Sand, 32);
	if (S.bZone)
	for (const FBox2D& ZB : AEFPStage::ZoneBoxes(S))
	{
		if (!ZB.bIsValid) continue;
		const FVector2D A = ToMap(St->SpecToWorld(FVector(ZB.Min.X, 0, ZB.Min.Y))), B = ToMap(St->SpecToWorld(FVector(ZB.Max.X, 0, ZB.Max.Y)));
		const FVector2D Lo(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)), Hi(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y));
		const FLinearColor Paint(1.f, 0.66f, 0.04f, 0.6f);
		const float Th = FMath::Max(1.f, 1.5f * Scale);
		LinePx(Lo, FVector2D(Hi.X, Lo.Y), Th, Paint);
		LinePx(FVector2D(Hi.X, Lo.Y), Hi, Th, Paint);
		LinePx(Hi, FVector2D(Lo.X, Hi.Y), Th, Paint);
		LinePx(FVector2D(Lo.X, Hi.Y), Lo, Th, Paint);
	}
	// Fixed scenery inside the structure (hulls, stands), turned as the structure is (a boss that faces the sortie)
	for (const FEFPStaticDef& D : S.Statics)
	{
		if (!D.bCollision) continue;
		TArray<FVector2D> Q;
		for (const FVector2D& K : { FVector2D(-0.5, -0.5), FVector2D(0.5, -0.5), FVector2D(0.5, 0.5), FVector2D(-0.5, 0.5) })
			Q.Add(ToMap(St->SpecToWorld(St->FacingToSpec(D.Center + FVector(K.X * D.Size.X, 0, K.Y * D.Size.Z)))));
		Poly(Q, FLinearColor(0.3f, 0.32f, 0.36f, 0.85f));
	}
	// The blocks from above, low ones first so what stands on top is drawn over them; higher ones lighter. The banded
	// supports are rimmed in hazard yellow, the drums are red dots.
	TArray<const AEFPDamageableBody*> Bodies;
	for (const AEFPDamageableBody* B : St->GetBodies())
		if (B && !B->IsBroken() && !B->IsA<AEFPTarget>()) Bodies.Add(B);
	Bodies.Sort([](const AEFPDamageableBody& A, const AEFPDamageableBody& B) { return A.GetActorLocation().Z < B.GetActorLocation().Z; });
	for (const AEFPDamageableBody* B : Bodies)
	{
		if (const AEFPBlock* Bl = Cast<AEFPBlock>(B))
		{
			const FTransform X = Bl->GetActorTransform();
			TArray<FVector2D> Q;
			for (const FVector& K : { FVector(-50, -50, 0), FVector(50, -50, 0), FVector(50, 50, 0), FVector(-50, 50, 0) })
				Q.Add(ToMap(X.TransformPosition(K)));
			const float Lift = FMath::Clamp((float)((Bl->GetActorLocation().Z - Anchor.Z) / (8.0 * EFP::M)), 0.f, 1.f);
			FLinearColor Ink = MaterialInk(Bl->GetMaterialKind());
			Ink = FLinearColor(Ink.R * (0.65f + 0.45f * Lift), Ink.G * (0.65f + 0.45f * Lift), Ink.B * (0.65f + 0.45f * Lift), Ink.A);
			Poly(Q, Ink);
			if (Bl->IsKeyMarked())
				for (int32 k = 0; k < 4; k++) LinePx(Q[k], Q[(k + 1) % 4], FMath::Max(1.5f, 2.f * Scale), FLinearColor(1.f, 0.72f, 0.05f, 0.95f));
		}
		else if (B->IsA<AEFPExplosive>())
			Disc(ToMap(B->GetActorLocation()), FMath::Max(3.f * Scale, (float)(0.5 * EFP::M * PxPerCm)), FLinearColor(0.95f, 0.12f, 0.06f, 0.95f), 12);
	}
	// The bearings round it, each lit by how many of the targets left show from there.
	int32 Total = 0;
	for (const FEFPTargetView& V : M.GetTargetViews()) if (V.Target.IsValid() && !V.Target->IsBroken()) Total++;
	const int32 Sectors = AEFPGameMode::ExposureSectors;
	const float Step = 2.f * PI / Sectors;
	for (int32 i = 0; i < Sectors; i++)
	{
		const float Share = Total > 0 ? (float)M.ExposedCount(i) / Total : 0.f;
		const FLinearColor Col = FMath::Lerp(FLinearColor(0.25f, 0.27f, 0.3f, 0.55f), FLinearColor(0.35f, 1.f, 0.45f, 0.95f), Share);
		// Sector i is centred on bearing i × 15°; a bearing's screen angle (0 up, clockwise) is the bearing itself.
		const float A = i * Step;
		ArcBand(C, R * 0.86f, R * 0.97f, A - Step * 0.46f, A + Step * 0.46f, Col);
	}
	// The stage's bearing windows (v2 방위 설계: where its standard solution or a Strike opens), as light arcs just
	// outside the rim with what opens there. Not hidden: a closed side means waiting for the train to come round.
	for (const FEFPBearingWindow& Wd : S.Windows)
	{
		const float A = FMath::DegreesToRadians(180.f - Wd.CenterDeg); // the doc's bearing -> the train's yaw = screen angle
		const float H = FMath::DegreesToRadians(Wd.HalfWidthDeg);
		ArcBand(C, R * 0.975f, R * 1.075f, A - H, A + H, FLinearColor(0.f, 0.f, 0.f, 0.7f));
		ArcBand(C, R * 0.99f, R * 1.06f, A - H, A + H, FLinearColor(0.96f, 0.96f, 0.9f, 0.9f));
		if (!Wd.Label.IsEmpty())
		{
			const float Px = bBig ? 22.f : 15.f;
			const FVector2D D(FMath::Sin(A), -FMath::Cos(A)), LS = Measure(Wd.Label, Px);
			TextAt(C + D * (R * 1.06f + LS.Y * 0.75f + 2.f * Scale) - LS * 0.5f, Wd.Label, Px, White, true);
		}
	}
	// The targets: filled where they show from the train's side now, hollow where something hides them.
	const int32 Here = Train ? AEFPGameMode::SectorOf(Train->GetBearingDeg()) : 0;
	for (const FEFPTargetView& V : M.GetTargetViews())
	{
		const AEFPTarget* Tg = V.Target.Get();
		if (!Tg || Tg->IsBroken()) continue;
		const bool bSeen = (V.ExposedMask & (1u << Here)) != 0;
		const FVector2D P = ToMap(Tg->GetActorLocation());
		const float Rad = (bBig ? 9.f : 6.f) * Scale * (Tg->GetKind() == ETargetKind::Big ? 1.35f : 1.f);
		const FLinearColor Col = AEFPTarget::GlowColor(Tg->GetKind());
		Disc(P, Rad + 2.f * Scale, FLinearColor(0.f, 0.f, 0.f, 0.75f), 16);
		if (bSeen) Disc(P, Rad, Col, 16);
		else RingPx(P, Rad - 1.f * Scale, 2.5f * Scale, Col, 16);
	}
	// The train on the rim, pointing in, and its line of sight
	if (Train)
	{
		const FVector2D D = BearingDir(Train->GetBearingDeg());
		const FVector2D Tip = C + D * (R * 0.84f), Back = C + D * (R * 1.04f);
		const FVector2D N(-D.Y, D.X);
		LinePx(Tip, C + D * (Inner * 0.2f), FMath::Max(1.f, 1.5f * Scale), FLinearColor(1.f, 0.55f, 0.12f, 0.3f));
		Tri(Back + N * (9.f * Scale) + D * (2.f * Scale), Back - N * (9.f * Scale) + D * (2.f * Scale), Tip - D * (2.f * Scale), FLinearColor(0.f, 0.f, 0.f, 0.8f));
		Tri(Back + N * (7.f * Scale), Back - N * (7.f * Scale), Tip, Orange);
	}
	// (no "지금 방위에서 보이는 목표 n / m" under it any more: taken out 2026-11-19 at the user's word - the rim says it)
}

float AEFPHUD::DrawArmourBars(const AEFPGameMode& M, const FVector2D& TopLeft, float Width)
{
	// v2 (principle 10): a boss's sliding armour shows its phase while scouting - when the weak point behind each plate
	// is uncovered, over the next full cycle. Left is now; the green runs left as the time comes.
	const AEFPStage* St = M.GetStage();
	if (!St || !GetWorld()) return 0.f;
	const double Now = GetWorld()->GetTimeSeconds();
	float Y = TopLeft.Y;
	for (const AEFPDamageableBody* Body : St->GetBodies())
	{
		const AEFPBlock* Plate = Cast<AEFPBlock>(Body);
		if (!Plate || Plate->IsBroken() || !Plate->IsMover() || Plate->GetMoverAmplitudeM() <= 0.f) continue;
		// The weak point it slides over: the nearest one still there (none left: no bar).
		const AEFPTarget* Weak = nullptr;
		double Best = TNumericLimits<double>::Max();
		for (const AEFPDamageableBody* Other : St->GetBodies())
			if (const AEFPTarget* Tg = Cast<AEFPTarget>(Other); Tg && !Tg->IsBroken() && Tg->GetKind() == ETargetKind::WeakPoint
				&& !(St->GetBoss() && St->GetBoss()->GetWeapon() == Tg)) // (not a boss's weapon: that one rides the club itself)
			{
				const double D = FVector::DistSquared(Tg->GetActorLocation(), Plate->GetMoverOrigin());
				if (D < Best) { Best = D; Weak = Tg; }
			}
		if (!Weak) continue;
		// Uncovered once the plate's edge has slid past the weak point: off its middle by more than half the plate
		// (plates slide along their own x) and the weak point's radius.
		const float Clear = 0.5f * Plate->GetSizeM().X + Weak->GetSimpleCollisionRadius() / EFP::M;
		const float Period = Plate->GetMoverPeriod();
		auto IsOpen = [Plate, Clear](double T) { return FMath::Abs(Plate->MoverOffsetAt(T)) >= Clear; };
		const bool bOpenNow = IsOpen(Now);
		FString State = TEXT("Closed");
		if (bOpenNow) State = TEXT("Open");
		else
			for (double Dt = 0.02; Dt <= Period; Dt += 0.02)
				if (IsOpen(Now + Dt)) { State = FString::Printf(TEXT("Opens in %.1fs"), Dt); break; }
		const float Px = 18.f;
		TextAt(FVector2D(TopLeft.X, Y), Plate->GetMoverLabel().IsEmpty() ? FString(TEXT("Armor")) : Plate->GetMoverLabel(), Px, White, true);
		const FVector2D SS = Measure(State, Px);
		TextAt(FVector2D(TopLeft.X + Width - SS.X, Y), State, Px, bOpenNow ? Green : Grey, true);
		Y += SS.Y + 4.f * Scale;
		// The bar: the next full cycle, now at its left end; lit where the weak point is uncovered.
		const float H = 12.f * Scale;
		BoxPx(FVector2D(TopLeft.X - 2.f * Scale, Y - 2.f * Scale), FVector2D(Width + 4.f * Scale, H + 4.f * Scale), FLinearColor(0.f, 0.f, 0.f, 0.7f));
		constexpr int32 N = 72;
		for (int32 i = 0; i < N; i++)
		{
			const bool bOpen = IsOpen(Now + Period * (i + 0.5) / N);
			BoxPx(FVector2D(TopLeft.X + Width * i / N, Y), FVector2D(Width / N + 0.5f, H),
				bOpen ? FLinearColor(0.35f, 1.f, 0.45f, 0.95f) : FLinearColor(0.3f, 0.32f, 0.36f, 0.9f));
		}
		BoxPx(FVector2D(TopLeft.X - 1.5f * Scale, Y - 4.f * Scale), FVector2D(3.f * Scale, H + 8.f * Scale), Orange);
		Y += H + 14.f * Scale;
	}
	return Y - TopLeft.Y;
}

void AEFPHUD::DrawSummary(const AEFPGameMode& M)
{
	// What is left, from above, and from which side each shows (the failed try turns into the next plan).
	const float In = FMath::Clamp((float)M.GetPhaseElapsed() / 0.2f, 0.f, 1.f);
	BoxPx(FVector2D::ZeroVector, FVector2D(Canvas->ClipX, Canvas->ClipY), FLinearColor(0.f, 0.f, 0.f, 0.35f * In));
	const int32 Left = M.GetStage()->RemainingTargets();
	// Only the count over the map (2026-11-25, the user: the line explaining the rim and the hollow marks is gone).
	Text(FString::Printf(TEXT("TARGETS LEFT %d"), Left), EAnchor::Center, 0.f, -400.f, 44.f, White, EAlign::Center, true, true);
	DrawMap(M, At(EAnchor::Center, 0.f, 20.f), 290.f * Scale * FMath::Lerp(0.85f, 1.f, In), true);
	Text(FString::Printf(TEXT("TRIES LEFT %d"), M.GetAttemptsLeft()), EAnchor::Center, 0.f, 330.f, 28.f, Orange, EAlign::Center);
	// A / D swing the train round (the hint at the bottom right); Space decides where from.
	Prompt(TEXT("[Space] Confirm"), EAnchor::Center, 0.f, 378.f, 28.f, White, EAlign::Center);
}

void AEFPHUD::DrawOffscreenArrows(const AEFPGameMode& M)
{
	const AEFPPlayer* P = M.GetTrooper();
	if (P->GetState() != EEFPPlayerState::Gliding) return;
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FVector2D Mid(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float Inset = 64.f * Scale;
	for (const AEFPDamageableBody* B : M.GetStage()->GetBodies())
	{
		const AEFPTarget* Tg = Cast<AEFPTarget>(B);
		if (!Tg || Tg->IsBroken()) continue;
		FVector2D S;
		const bool bProj = PC->ProjectWorldLocationToScreen(Tg->GetActorLocation(), S, true);
		if (bProj && S.X >= 0.f && S.Y >= 0.f && S.X <= Canvas->ClipX && S.Y <= Canvas->ClipY) continue; // on screen
		// Off screen (or behind): which way to turn, as seen from the camera.
		const FVector L = CamRot.UnrotateVector(Tg->GetActorLocation() - CamLoc);
		FVector2D D(L.Y, -L.Z);
		if (D.IsNearlyZero()) D = FVector2D(0.f, 1.f);
		D.Normalize();
		const float Tx = FMath::Abs(D.X) > 1e-3f ? (Mid.X - Inset) / FMath::Abs(D.X) : 1e9f;
		const float Ty = FMath::Abs(D.Y) > 1e-3f ? (Mid.Y - Inset) / FMath::Abs(D.Y) : 1e9f;
		const FVector2D Pos = Mid + D * FMath::Min(Tx, Ty);
		const FVector2D N(-D.Y, D.X);
		const float Sz = 13.f * Scale;
		Tri(Pos + D * (Sz * 1.35f), Pos - D * (Sz * 0.75f) + N * (Sz * 1.05f), Pos - D * (Sz * 0.75f) - N * (Sz * 1.05f), FLinearColor(0.f, 0.f, 0.f, 0.6f));
		Tri(Pos + D * Sz, Pos - D * (Sz * 0.5f) + N * (Sz * 0.8f), Pos - D * (Sz * 0.5f) - N * (Sz * 0.8f), AEFPTarget::GlowColor(Tg->GetKind()));
	}
}
