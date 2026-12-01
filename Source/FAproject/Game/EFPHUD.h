// The HUD and the result screen (spec: HUD와 결과 화면), drawn on the canvas in the spec's 1920×1080 layout scaled
// to the screen (width and height matched half and half). Text is Noto Sans KR (/Game/EFP/UI/Fonts, OFL); numbers
// and Latin headings use Kenvector Future (3D Platformer Game Bundle, Fab) with Noto Sans KR as its fallback.
//
// Always: attempts (top left) and weapon under them, the stage name (top middle; no hint line), targets left and the
// coins (top right, swelling a moment when they grow - since 2026-11-26 the score's place; the coins are paid on a clear).
// In play the character's ability icon (bottom middle). The upgrade screen's panel on the right (DrawUpgrade). Scouting on the train: two small weapon chips under
// the trooper beside "[Space] 출격", and a round map (top right) of the structure with the targets seen / hidden from
// where the train is. On the rail: the gauge bar with the chips beside it; running: speed lines. Gliding: the aim
// dot (no height or power line since 2026-11-21: the momentum VFX show it; the predicted hit disc is in the world:
// EFPPlayer) and edge arrows to targets off screen. Between attempts: the map big in the middle. Middle: popups
// (판정, 보너스!, 풍덩!).
// Observe / sortie / summary: "skip" hint. Result: the panel with its buttons.
// (The 400×220 weapon cards and their screen are gone: the 2026-11-19 readability report.)
//
// Key prompts are written inline as "[Space] 기 모으기" and drawn with the keycaps of the PC Keyboard & Mouse Icon
// Pack (Fab); keys the pack has no picture for (Space, Esc, Enter) get a blank wide keycap with the name on it.
// Panels take the background and the glowing edge line of Menu Builder Carousel (Fab).
//
// Since 2026-11-24 the aim dot, the gauge bar and the gauge's judgement popup are LGUI layers (EFPHud3D): weapon
// reticles that react to the attack, and the gauge as an arc over the trooper in the world. The canvas versions here
// are the fallback when those layers aren't there (no rendering, or LGUI missing).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Fonts/SlateFontInfo.h"
#include "Player/EFPPlayer.h"
#include "EFPHUD.generated.h"

class AEFPGameMode;
class UFont;
class UFontFace;
class UTexture2D;

UCLASS()
class FAPROJECT_API AEFPHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	virtual void NotifyHitBoxClick(FName BoxName) override;

protected:
	/** Spawns the LGUI layers (EFPHud3D): the reticles and the gauge arc. */
	virtual void BeginPlay() override;

private:
	TWeakObjectPtr<class AEFPReticleUI> ReticleUI;
	TWeakObjectPtr<class AEFPGaugeUI> GaugeUI;
	TWeakObjectPtr<class AEFPAbilityUI> AbilityUI;

	enum class EAnchor : uint8 { TopLeft, Top, TopRight, Center, BottomLeft, Bottom, BottomRight };
	enum class EAlign : uint8 { Left, Center, Right };

	/** Reference (1920×1080) point from an anchor -> screen pixels. */
	FVector2D At(EAnchor A, float X, float Y) const;
	FSlateFontInfo Font(float Px, bool bDisplay = false) const;
	FVector2D Measure(const FString& S, float Px, bool bDisplay = false) const;
	void Text(const FString& S, EAnchor A, float X, float Y, float Px, const FLinearColor& C, EAlign Align = EAlign::Left, bool bShadow = true, bool bDisplay = false);
	/** Text with its top left at screen pixel P. */
	void TextAt(const FVector2D& P, const FString& S, float Px, const FLinearColor& C, bool bShadow, bool bDisplay = false);
	void Box(EAnchor A, float X, float Y, float W, float H, const FLinearColor& C);
	void BoxPx(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& C);

	// ----- Fab UI art -----
	UTexture2D* Tex(const TCHAR* Path);
	void Image(UTexture2D* T, const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Tint,
		const FVector2D& UV0 = FVector2D(0, 0), const FVector2D& UV1 = FVector2D(1, 1), bool bAdditive = false);
	void Silhouette(UTexture2D* T, const FVector2D& Pos, const FVector2D& Size, const FLinearColor& C,
		const FVector2D& UV0 = FVector2D(0, 0), const FVector2D& UV1 = FVector2D(1, 1));
	/** A keycap for Key ("A", "1", "Space", "LMB", "Mouse"...) at screen pixel Pos (left, vertical middle); its width. */
	float KeyCap(const FString& Key, const FVector2D& Pos, float Px, float Alpha, bool bDraw = true);
	/** A line with [Key] marks drawn as keycaps; width in screen pixels. */
	float PromptWidth(const FString& Line, float Px);
	void Prompt(const FString& Line, EAnchor A, float X, float Y, float Px, const FLinearColor& C, EAlign Align = EAlign::Left, bool bShadow = true);
	void PromptAt(FVector2D P, const FString& Line, float Px, const FLinearColor& C, bool bShadow);
	/** Menu Builder's dark patterned panel with glowing edge lines in Accent. */
	void Panel(EAnchor A, float X, float Y, float W, float H, const FLinearColor& Accent, float Opacity = 0.86f);
	/** Menu Builder's glowing line, centered on X. */
	void EdgeLine(EAnchor A, float X, float Y, float W, const FLinearColor& C);
	/** The same with its left end at screen pixel P, W screen pixels long. */
	void EdgeLinePx(const FVector2D& P, float W, const FLinearColor& C);

	// ----- Shapes (screen pixels; filled ones are triangle fans, so convex only) -----
	void Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Col);
	void Poly(const TArray<FVector2D>& Points, const FLinearColor& Col);
	void Disc(const FVector2D& C, float R, const FLinearColor& Col, int32 Sides = 28);
	void RingPx(const FVector2D& C, float R, float Thick, const FLinearColor& Col, int32 Sides = 40);
	/** A band of the ring between radii R0 and R1 from screen angle A0 to A1 (rad, 0 = up, clockwise). */
	void ArcBand(const FVector2D& C, float R0, float R1, float A0, float A1, const FLinearColor& Col);
	void LinePx(const FVector2D& A, const FVector2D& B, float Thick, const FLinearColor& Col);
	/** The weapon's little picture in a box Size across: a flying boot / a katana. */
	void WeaponGlyph(EEFPWeapon W, const FVector2D& Center, float Size, const FLinearColor& Col);
	/** The weapon chip by the gauge (80×80): picked one framed in its colour, the other at half opacity. */
	void WeaponChip(EEFPWeapon W, const FVector2D& Center, float Pop, bool bPicked, bool bLocked);

	/**
	 * A stat chip in the weapon chips' look (dark fill, thin light rim): a small label over a big value, or over a row
	 * of Pips little bars (the first PipsLit orange). Its right edge at RightX, top at Top (screen px); returns its width.
	 */
	float StatChip(float RightX, float Top, const FString& Label, const FString& Value, const FLinearColor& ValueC,
		float ValueScale = 1.f, int32 Pips = 0, int32 PipsLit = 0);
	/** The stage code over its glowing line, and top right the chips: attempts, targets left, score. */
	void DrawTop(const AEFPGameMode& M);
	/** On the train and on the rail: the two weapon chips beside the Space prompt (scouting) or the gauge (gathering). */
	void DrawLaunch(const AEFPGameMode& M);
	/** The round map: the structure from above, the targets (filled: seen from where the train is; hollow: hidden),
	 *  the bearings round it lit by how many targets show from there, and the train on its rim. */
	void DrawMap(const AEFPGameMode& M, const FVector2D& Center, float RadiusPx, bool bBig);
	/** Scouting a boss: a bar per armour plate over a weak point, the next full cycle left to right, lit where the
	 *  weak point is uncovered (v2: when it opens shows before the sortie). Top left corner at TopLeft; returns the height. */
	float DrawArmourBars(const AEFPGameMode& M, const FVector2D& TopLeft, float Width);
	/** Between attempts: the map big in the middle - what is left and which side to come from. */
	void DrawSummary(const AEFPGameMode& M);
	/** Gliding: a small arrow at the screen edge, in its kind's colour, for each target off screen. */
	void DrawOffscreenArrows(const AEFPGameMode& M);
	/** Each kill's points for a moment over where the villain stood (AEFPGameMode::GetKillPops). */
	void DrawKillPops(const AEFPGameMode& M);
	void DrawAim(const AEFPGameMode& M);
	void DrawPopup(const AEFPGameMode& M);
	/** The gauge's grade word over its LGUI arc (where EFPHud3D puts it in the world). */
	void DrawGradeWord();
	void DrawSpeedLines(const AEFPGameMode& M);
	void DrawHints(const AEFPGameMode& M);
	void DrawResult(const AEFPGameMode& M);
	/** A boss cleared: its three cards (1 / 2 / 3, clicks) in the result panel, then the two weapons for 무기 강화 +1. */
	void DrawRewardCards(const AEFPGameMode& M, float Top);
	/** The upgrade screen (the user, 2026-11-26): on the right a panel - the coins, the weapons had (▶ the one picked,
	 *  its level), the next level's chance and the two buttons (일반 / 확정 with their costs), [Enter] 다음 스테이지. */
	void DrawUpgrade(const AEFPGameMode& M);
	/** In play, bottom middle (the user: like Overwatch's ultimate): the character's ability as a round icon with [E] -
	 *  lit while it can be used this stage, its ring running down while it works, dark once spent. */
	void DrawAbility(const AEFPGameMode& M);
	/** The character select: the title, each one's number and name under its feet (the picked one bigger, in orange,
	 *  over a glowing line), a click box over each body and the start button. */
	void DrawSelect(const AEFPGameMode& M);
	/** The title screen (2026-11-25): thin film bars top and bottom, the film's white fades, and on the left over a dark
	 *  wash the four items (멀티 플레이, 싱글 플레이, 설정, 게임 종료), the picked one bigger in orange over a glowing
	 *  line; hovering an item picks it, a click chooses it. */
	void DrawTitle(const AEFPGameMode& M);
	virtual void NotifyHitBoxBeginCursorOver(FName BoxName) override;
	/** The dev test level's menus over everything (AEFPGameMode::EDevMenu): F1 every stage as a grid of cells, F2 a row
	 *  of +0..+10 for the kick and one for the katana; a click on a cell takes it. */
	void DrawDevMenu(const AEFPGameMode& M);
	void Button(const FString& Label, EAnchor A, float X, float Y, float W, float H, const FLinearColor& C, FName Hit);

	float Scale = 1.f;
	/** Runtime UFonts over the Noto Sans KR face and over Kenvector Future (canvas text needs a UFont). */
	UPROPERTY(Transient)
	TObjectPtr<UFont> KoreanFont;
	UPROPERTY(Transient)
	TObjectPtr<UFont> DisplayFont;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> Textures;
	int32 LastCoins = 0;
	double CoinBumpAt = -100.0;
};
