#include "Game/EFPHud3D.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPPlayerController.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKatanaComponent.h"
#include "Core/EFPTuning.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
// LGUI (engine Marketplace plugin)
#include "Core/ActorComponent/UIItem.h"
#include "Core/ActorComponent/LGUICanvas.h"
#include "Core/ActorComponent/UIProceduralRect.h"
#include "Layout/LGUICanvasScaler.h"

namespace
{
	// The canvas HUD's colours (EFPHUD), written as they look.
	const FLinearColor Orange(1.f, 0.55f, 0.12f), Sky(0.45f, 0.78f, 1.f), White(0.95f, 0.95f, 0.95f), Grey(0.78f, 0.78f, 0.8f);
	const FLinearColor Navy(0.02f, 0.03f, 0.06f), SpentC(0.3f, 0.36f, 0.42f), Black(0.f, 0.f, 0.f);
	const FLinearColor GaugeGrey(0.62f, 0.62f, 0.66f), GaugeYellow(1.f, 0.82f, 0.15f), GaugeGreen(0.3f, 0.9f, 0.35f);

	/** The cut's screen diagonal: 40° under the horizontal, upper left to lower right (0 = up, clockwise). */
	constexpr float CutDeg = 130.f;
	/** The gauge arc (cm on its world canvas): 240° over the top, 0 at the lower left, 1 at the lower right. */
	constexpr float ArcRadius = 50.f, ArcSpan = 240.f, ArcLiftM = 0.62f, ArcToCameraM = 0.35f;
	/** LGUI's radial fill measures from 3 o'clock, clockwise on screen (its quad's v runs down). */
	constexpr bool bFillClockwise = true;

	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1.f - (1.f - T) * (1.f - T) * (1.f - T); }
	float Clamp01(float T) { return FMath::Clamp(T, 0.f, 1.f); }

	/** A colour as the canvas HUD draws it (its values are what shows: no sRGB step) with Alpha on top of its own. */
	FColor Col(const FLinearColor& C, float Alpha)
	{
		FLinearColor L = C;
		L.A = Clamp01(C.A * Alpha);
		return L.ToFColor(false);
	}

	/** Unit direction at Deg (0 = up, clockwise) in UI space (y up). */
	FVector2D Dir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Sin(R), FMath::Cos(R));
	}

	bool HudOn(UWorld* W)
	{
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (!PC || !PC->GetHUD() || !PC->GetHUD()->bShowHUD) return false;
		if (const AEFPPlayerController* E = Cast<AEFPPlayerController>(PC); E && E->IsMenuOpen()) return false;
		return true;
	}

	UUIItem* NewItem(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, float W, float H)
	{
		UUIItem* I = NewObject<UUIItem>(Owner, Name);
		I->SetupAttachment(Parent);
		I->RegisterComponent();
		Owner->AddInstanceComponent(I);
		I->SetWidth(W);
		I->SetHeight(H);
		return I;
	}

	/** A procedural rect (LGUI's SDF shape: soft edges, border, radial fill, outer glow), fully rounded. */
	UUIProceduralRect* NewRect(AActor* Owner, USceneComponent* Parent, const FString& Name)
	{
		UUIProceduralRect* R = NewObject<UUIProceduralRect>(Owner, *Name);
		R->SetupAttachment(Parent);
		R->RegisterComponent();
		Owner->AddInstanceComponent(R);
		R->SetRaycastTarget(false);
		R->SetSoftEdge(true);
		R->SetCornerRadiusUnitMode(EUIProceduralRectUnitMode::Percentage);
		R->SetCornerRadius(FVector4(100.0, 100.0, 100.0, 100.0));
		R->SetBorderWidthUnitMode(EUIProceduralRectUnitMode::Value);
		R->SetRadialFillCenterUnitMode(EUIProceduralRectUnitMode::Percentage);
		R->SetRadialFillCenter(FVector2D(50.0, 50.0));
		R->SetOuterShadowSizeUnitMode(EUIProceduralRectUnitMode::Value);
		R->SetOuterShadowBlurUnitMode(EUIProceduralRectUnitMode::Value);
		R->SetOuterShadowDistanceUnitMode(EUIProceduralRectUnitMode::Value);
		R->SetOuterShadowSize(0.f);
		R->SetOuterShadowDistance(0.f);
		R->SetEnableOuterShadow(false);
		return R;
	}

	void Show(UUIItem* I, bool bOn)
	{
		if (I && I->GetIsUIActiveSelf() != bOn) I->SetIsUIActive(bOn);
	}

	void Glow(UUIProceduralRect* R, const FLinearColor& C, float Alpha, float Blur)
	{
		const bool bOn = Alpha > 0.01f;
		R->SetEnableOuterShadow(bOn);
		if (!bOn) return;
		R->SetOuterShadowColor(Col(C, Alpha));
		R->SetOuterShadowBlur(Blur);
	}

	/** A ring arc: a border-only circle (radius to the band's middle, Thick wide) cut by the radial fill to the angles
	 *  A0 .. A0 + Sweep (degrees, 0 = up, clockwise). Hidden at no alpha or no sweep. */
	void Arc(UUIProceduralRect* R, const FVector2D& At, float Radius, float Thick, float A0, float Sweep, const FLinearColor& C, float Alpha)
	{
		const bool bOn = Alpha > 0.004f && Sweep > 0.2f && Radius > 0.f;
		Show(R, bOn);
		if (!bOn) return;
		const float D = 2.f * (Radius + Thick * 0.5f);
		R->SetAnchoredPosition(At);
		R->SetWidth(D);
		R->SetHeight(D);
		R->SetRelativeRotation(FRotator::ZeroRotator);
		R->SetEnableBody(false);
		R->SetEnableBorder(true);
		R->SetBorderWidth(Thick);
		R->SetBorderColor(Col(C, Alpha));
		const bool bPart = Sweep < 359.5f;
		R->SetEnableRadialFill(bPart);
		if (bPart)
		{
			R->SetRadialFillRotation(bFillClockwise ? A0 - 90.f : 90.f - A0 - Sweep);
			R->SetRadialFillAngle(Sweep);
		}
	}

	/** A pill Len long and Thick wide centred at At, its long axis along Deg (0 = up, clockwise; a positive roll turns
	 *  a UI item clockwise as seen). Len == Thick makes a disc. */
	void Pill(UUIProceduralRect* R, const FVector2D& At, float Len, float Thick, float Deg, const FLinearColor& C, float Alpha)
	{
		const bool bOn = Alpha > 0.004f && Len > 0.1f;
		Show(R, bOn);
		if (!bOn) return;
		R->SetAnchoredPosition(At);
		R->SetWidth(Thick);
		R->SetHeight(Len);
		R->SetRelativeRotation(FRotator(0.0, 0.0, Deg));
		R->SetEnableBorder(false);
		R->SetEnableRadialFill(false);
		R->SetEnableBody(true);
		R->SetBodyColor(Col(C, Alpha));
	}
}

// ----- The reticle (screen space) -----

AEFPReticleUI::AEFPReticleUI()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<UUIItem>(TEXT("Root"));
	RootComponent = Root;
	Canvas = CreateDefaultSubobject<ULGUICanvas>(TEXT("Canvas"));
	Scaler = CreateDefaultSubobject<ULGUICanvasScaler>(TEXT("Scaler"));
}

void AEFPReticleUI::BeginPlay()
{
	Super::BeginPlay();
	// The spec's 1920×1080, matched half by width and half by height (as the canvas HUD's Scale).
	Canvas->SetRenderMode(ELGUIRenderMode::ScreenSpaceOverlay);
	Canvas->SetSortOrder(10);
	Scaler->SetUIScaleMode(ELGUICanvasScaleMode::ScaleWithScreenSize);
	Scaler->SetReferenceResolution(FVector2D(1920.0, 1080.0));
	Scaler->SetMatchFromWidthToHeight(0.5f);

	// Back to front.
	for (int32 i = 0; i < 4; i++) Brackets.Add(NewRect(this, Root, FString::Printf(TEXT("KickBracket%d"), i)));
	TargetRing = NewRect(this, Root, TEXT("KatanaTargetRing"));
	ApproachRing = NewRect(this, Root, TEXT("KatanaApproachRing"));
	for (int32 i = 0; i < 7; i++) Pips.Add(NewRect(this, Root, FString::Printf(TEXT("KatanaPip%d"), i))); // (the budget reaches 7 at +8, the 강화)
	CutLine = NewRect(this, Root, TEXT("KatanaCutLine"));
	for (int32 i = 0; i < 2; i++) CutTicks.Add(NewRect(this, Root, FString::Printf(TEXT("KatanaCutTick%d"), i)));
	Dot = NewRect(this, Root, TEXT("AimDot"));
	Show(Root, false);
	bShown = false;
	bBuilt = true;
}

void AEFPReticleUI::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* W = GetWorld();
	if (!bBuilt || !W) return;
	const double Now = W->GetRealTimeSeconds();
	const float RDt = LastReal < 0.0 ? 0.f : FMath::Clamp((float)(Now - LastReal), 0.f, 0.1f);
	LastReal = Now;
	const AEFPGameMode* M = W->GetAuthGameMode<AEFPGameMode>();
	const AEFPPlayer* P = M ? M->GetTrooper() : nullptr;
	if (!P) return;

	const EEFPPlayerState S = P->GetState();
	const EEFPPlayerState Prev = (EEFPPlayerState)PrevState;
	if (S == EEFPPlayerState::Idle || S == EEFPPlayerState::Ready || S == EEFPPlayerState::Burst)
	{
		// A new attempt: forget the last one's moments.
		KickAt = SlashAt = ReachAt = DoneAt = -100.0;
		Reach = 0.f;
		Approach = 1.f;
		bWasInReach = false;
	}
	if (S == EEFPPlayerState::Done && Prev != EEFPPlayerState::Done) DoneAt = Now;

	const EEFPFlowState F = M->GetFlowState();
	const bool bFlight = F == EEFPFlowState::InFlight || F == EEFPFlowState::Watching || F == EEFPFlowState::Finishing;
	const bool bState = S == EEFPPlayerState::Gliding || S == EEFPPlayerState::Kicking || S == EEFPPlayerState::Charging
		|| S == EEFPPlayerState::Slashing || (S == EEFPPlayerState::Done && Now - DoneAt < 0.7);
	const bool bShow = bFlight && bState && HudOn(W);
	if (bShow != bShown)
	{
		Show(Root, bShow);
		bShown = bShow;
	}

	UpdateKick(*P, Now, RDt);
	UpdateKatana(*P, Now, RDt);
	PrevState = (uint8)S;
	if (!bShow) return;

	// The aim dot (both weapons): white with a dark halo so it reads on the sky and on white walls.
	const float Fade = S == EEFPPlayerState::Done ? 1.f - Clamp01((float)(Now - DoneAt) / 0.5f) : 1.f;
	Pill(Dot, FVector2D::ZeroVector, 7.f, 7.f, 0.f, White, Fade);
	Glow(Dot, Black, 0.55f * Fade, 4.f);
}

void AEFPReticleUI::UpdateKick(const AEFPPlayer& P, double Now, float RDt)
{
	const EEFPPlayerState S = P.GetState();
	const EEFPPlayerState Prev = (EEFPPlayerState)PrevState;
	if (S == EEFPPlayerState::Kicking && Prev != EEFPPlayerState::Kicking) KickAt = Now;

	const bool bOn = bShown && P.GetWeapon() == EEFPWeapon::Kick;
	if (!bOn)
	{
		for (UUIProceduralRect* B : Brackets) Show(B, false);
		return;
	}
	const float Fade = S == EEFPPlayerState::Done ? 1.f - Clamp01((float)(Now - DoneAt) / 0.5f) : 1.f;
	const bool bGliding = S == EEFPPlayerState::Gliding;
	const bool bKicked = KickAt > 0.0;

	// The brackets: in the glide grey, wide and turning while a kick would land on nothing; orange, tight and square
	// once the red disc shows where it would. The kick punches them out.
	if (!bKicked) Reach = FMath::FInterpTo(Reach, bGliding && P.IsAimMarkerShown() ? 1.f : 0.f, RDt, 16.f); // (held through the punch)
	if (bGliding) Spin = FMath::Fmod(Spin + RDt * 45.f * (1.f - Reach), 360.f);
	const float Turn = FMath::Lerp(Spin, FMath::RoundToFloat(Spin / 90.f) * 90.f, Reach);
	float R = FMath::Lerp(40.f, 27.f, Reach), Th = FMath::Lerp(3.5f, 4.5f, Reach), A = FMath::Lerp(0.85f, 1.f, Reach) * Fade;
	const float Sweep = FMath::Lerp(36.f, 56.f, Reach);
	const FLinearColor KickC = P.HudColour(EEFPWeapon::Kick, Orange, 1); // (its 강화 colour if HudLevelColours says so)
	FLinearColor C = FMath::Lerp(Grey, KickC, Reach);
	float GlowA = FMath::Lerp(0.4f, 0.5f, Reach);
	FLinearColor GlowC = FMath::Lerp(Black, KickC, Reach); // a dark halo keeps the grey ones readable on the sky
	if (bKicked)
	{
		const float T = Clamp01((float)(Now - KickAt) / 0.14f);
		R = 27.f + 30.f * Ease(T);
		Th = 3.5f;
		A = 1.f - T;
		C = KickC;
		GlowC = KickC;
		GlowA = 0.5f * A;
	}
	for (int32 i = 0; i < Brackets.Num(); i++)
	{
		Arc(Brackets[i], FVector2D::ZeroVector, R, Th, Turn + 45.f + 90.f * i - Sweep * 0.5f, Sweep, C, A);
		Glow(Brackets[i], GlowC, GlowA, 6.f);
	}
	// (No power ring after the punch any more, 2026-11-24: the user had it taken out with all that went with it - the
	// bump per body broken, the drain, the blast ring / grey snap at the end. The kick leaves only the dot.)
}

void AEFPReticleUI::UpdateKatana(const AEFPPlayer& P, double Now, float RDt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const FLinearColor KatC = P.HudColour(EEFPWeapon::Katana, Sky, 1); // (its 강화 colour if HudLevelColours says so)
	const EEFPPlayerState S = P.GetState();
	const EEFPPlayerState Prev = (EEFPPlayerState)PrevState;
	const UEFPKatanaComponent* K = P.GetKatana();
	if (S == EEFPPlayerState::Slashing && Prev != EEFPPlayerState::Slashing && K)
	{
		SlashAt = Now;
		bWhiffed = K->Whiffed();
		Spent = K->GetBudgetSpent();
	}
	const bool bIn = P.IsKatanaInReach();
	if (S == EEFPPlayerState::Charging && bIn && !bWasInReach) ReachAt = Now;
	bWasInReach = S == EEFPPlayerState::Charging && bIn;

	const bool bOn = bShown && P.GetWeapon() == EEFPWeapon::Katana;
	if (!bOn)
	{
		Show(CutLine, false);
		for (UUIProceduralRect* R : CutTicks) Show(R, false);
		for (UUIProceduralRect* R : Pips) Show(R, false);
		Show(TargetRing, false);
		Show(ApproachRing, false);
		return;
	}
	const float Fade = S == EEFPPlayerState::Done ? 1.f - Clamp01((float)(Now - DoneAt) / 0.5f) : 1.f;
	const bool bSlashed = SlashAt > 0.0;
	const float SinceSlash = (float)(Now - SlashAt);
	Reach = FMath::FInterpTo(Reach, bIn ? 1.f : 0.f, RDt, 18.f);

	// The cut's diagonal through the aim; long and sky blue with the blade's ends when a charge would cut.
	const float Len = FMath::Lerp(40.f, 88.f, Reach);
	const float LineA = (bSlashed ? 0.f : FMath::Lerp(0.65f, 1.f, Reach)) * Fade;
	Pill(CutLine, FVector2D::ZeroVector, Len, FMath::Lerp(3.5f, 4.5f, Reach), CutDeg, FMath::Lerp(Grey, KatC, Reach), LineA);
	Glow(CutLine, FMath::Lerp(Black, KatC, Reach), FMath::Lerp(0.4f, 0.6f, Reach) * LineA, FMath::Lerp(3.f, 8.f, Reach));
	for (int32 k = 0; k < CutTicks.Num(); k++)
		Pill(CutTicks[k], Dir(CutDeg) * (Len * 0.5f) * (k == 0 ? -1.f : 1.f), 14.f, 3.f, CutDeg - 90.f, KatC, Reach * LineA);

	// The budget's cells under it ("\" like the cut); the cut's go dark one after another.
	const int32 N = FMath::Min(Pips.Num(), P.GetWeaponStats().KatanaBudget(P.GetGrade()));
	const float Gap = 14.f, X0 = -(N - 1) * Gap * 0.5f;
	for (int32 i = 0; i < Pips.Num(); i++)
	{
		if (i >= N)
		{
			Show(Pips[i], false);
			continue;
		}
		FLinearColor PC = KatC;
		float PA = FMath::Lerp(0.5f, 0.95f, Reach);
		if (bSlashed)
		{
			PA = 0.95f;
			if (i < Spent)
			{
				const float E = (SinceSlash - 0.05f * i) / 0.14f;
				if (E > 0.f)
				{
					PC = FMath::Lerp(White, SpentC, Clamp01(E));
					PA = FMath::Lerp(1.f, 0.4f, Clamp01(E));
				}
			}
		}
		Pill(Pips[i], FVector2D(X0 + i * Gap, -50.f), 17.f, 4.5f, CutDeg, PC, PA * Fade);
		Glow(Pips[i], Black, 0.4f * PA * Fade, 3.f);
	}

	// Charging: the inner ring, and a ring closing in on it as the first cuttable thing ahead nears the blade's reach.
	if (S == EEFPPlayerState::Charging && K)
	{
		constexpr float Lead = 46.f; // m before the reach it shows from (0.84 s of a 55 m/s charge)
		float D = -1.f;
		FHitResult Hit;
		if (bIn) D = 0.f;
		else if (K->Probe(K->GetCenter(), K->GetDirection(), Hit, T.KatanaRange + Lead)) D = (float)(Hit.Distance / EFP::M);
		const float Want = D < 0.f ? 1.f : Clamp01((D - T.KatanaRange) / Lead);
		Approach = D < 0.f ? 1.f : FMath::FInterpTo(Approach, Want, RDt, 20.f);
		const float Flash = Clamp01(1.f - (float)(Now - ReachAt) / 0.18f);
		Arc(TargetRing, FVector2D::ZeroVector, 33.f, FMath::Lerp(2.f, 4.f, Reach), 0.f, 360.f, FMath::Lerp(White, KatC, Reach), FMath::Lerp(0.35f, 0.95f, Reach));
		// (unlit, a dark halo keeps the thin rings readable on sand and white walls; lit, a sky-blue glow)
		const float Lit = FMath::Max(Reach, Flash);
		Glow(TargetRing, FMath::Lerp(Black, KatC, Lit), FMath::Max(0.35f, FMath::Max(0.45f * Reach, Flash)), FMath::Lerp(3.f, 6.f, Lit) + 10.f * Flash);
		const float ApproachA = D >= 0.f && !bIn ? FMath::Lerp(1.f, 0.25f, Approach) : 0.f;
		Arc(ApproachRing, FVector2D::ZeroVector, FMath::Lerp(33.f, 130.f, Approach), 3.5f, 0.f, 360.f, KatC, ApproachA);
		Glow(ApproachRing, Black, 0.3f * ApproachA, 3.f);
	}
	else
	{
		Show(TargetRing, false);
		Show(ApproachRing, false);
	}
	// (The cut's white-and-sky swing line across the screen was deleted 2026-11-25 at the user's word: the flash of the
	// cut is the red SlashTrail streaks in the world, AEFPPlayer::PlaceSlashTrails.)
}

// ----- The gauge (world space, over the trooper) -----

AEFPGaugeUI::AEFPGaugeUI()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<UUIItem>(TEXT("Root"));
	RootComponent = Root;
	Canvas = CreateDefaultSubobject<ULGUICanvas>(TEXT("Canvas"));
}

void AEFPGaugeUI::BeginPlay()
{
	Super::BeginPlay();
	// LGUI's own renderer: after the post process (the toon look's outlines and grading leave it alone), and drawn
	// over the scene so the train's rails can't cut through it.
	Canvas->SetRenderMode(ELGUIRenderMode::WorldSpace_LGUI);
	Canvas->SetEnableDepthTest(false);
	Root->SetWidth(400.f);
	Root->SetHeight(400.f);

	ArcGroup = NewItem(this, Root, TEXT("GaugeArc"), 400.f, 400.f);
	Backing = NewRect(this, ArcGroup, TEXT("GaugeBacking"));
	for (int32 i = 0; i < 3; i++) Zones.Add(NewRect(this, ArcGroup, FString::Printf(TEXT("GaugeZone%d"), i)));
	for (int32 i = 0; i < 2; i++) Ticks.Add(NewRect(this, ArcGroup, FString::Printf(TEXT("GaugeTick%d"), i)));
	for (int32 i = 0; i < 3; i++) Trail.Add(NewRect(this, ArcGroup, FString::Printf(TEXT("GaugeTrail%d"), i)));
	Marker = NewRect(this, ArcGroup, TEXT("GaugeMarker"));
	Show(Root, false);
	bShown = false;
	bBuilt = true;
}

void AEFPGaugeUI::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* W = GetWorld();
	if (!bBuilt || !W) return;
	const double Now = W->GetRealTimeSeconds();
	const AEFPGameMode* M = W->GetAuthGameMode<AEFPGameMode>();
	const AEFPPlayer* P = M ? M->GetTrooper() : nullptr;
	if (!P) return;
	const FEFPTuning& T = FEFPTuning::Get();

	const bool bGauge = M->GetFlowState() == EEFPFlowState::Ready && P->GetState() == EEFPPlayerState::Ready && P->IsGaugeActive();
	if (bGauge)
	{
		bWasGauge = true;
		JudgeAt = -100.0;
	}
	else if (bWasGauge && P->IsGaugeJudged())
	{
		bWasGauge = false;
		JudgeAt = Now;
		Grade = (uint8)P->GetGrade();
	}
	else if (!P->IsGaugeJudged())
		bWasGauge = false;
	const float SinceJudge = (float)(Now - JudgeAt);
	const bool bJudging = JudgeAt > 0.0 && SinceJudge < 0.95f;
	const bool bShow = (bGauge || bJudging) && HudOn(W);
	if (bShow != bShown)
	{
		Show(Root, bShow);
		bShown = bShow;
	}
	if (!bShow) return;

	// Over the crouched trooper, pulled a little toward the camera, facing it (its up the camera's up); it stays where
	// it was judged (the train hovers then) while the trooper bursts away.
	if (bGauge)
		if (APlayerController* PC = W->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
		{
			const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
			const FQuat CamRot = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
			FVector C = P->GetFeet() + FVector::UpVector * (ArcLiftM * 100.0);
			C += (Cam - C).GetSafeNormal() * (ArcToCameraM * 100.0);
			Frozen = FTransform(FRotationMatrix::MakeFromXZ(C - Cam, CamRot.GetUpVector()).ToQuat(), C);
		}
	SetActorTransform(Frozen);

	const float V = Clamp01(P->GetGaugeValue());
	if (bGauge)
	{
		if (FMath::Abs(V - LastValue) > 1e-4f) Motion = V > LastValue ? 1.f : -1.f;
		LastValue = V;
	}
	auto Angle = [](float Value) { return -ArcSpan * 0.5f + ArcSpan * Value; };
	const float Theta = Angle(V);
	const int32 Here = V >= T.PerfectThreshold ? 2 : V >= T.GoodThreshold ? 1 : 0;
	const float Bounds[4] = { 0.f, T.GoodThreshold, T.PerfectThreshold, 1.f };
	const FLinearColor ZoneC[3] = { GaugeGrey, GaugeYellow, GaugeGreen };

	// Judged: the arc blooms out and fades, the zone it stopped in flashes white and swells.
	float GroupScale = 1.f, GroupA = 1.f, Flash = 0.f;
	if (bJudging)
	{
		GroupScale = 1.f + 0.2f * Ease(SinceJudge / 0.45f);
		GroupA = 1.f - Clamp01((SinceJudge - 0.05f) / 0.3f);
		Flash = Clamp01(1.f - SinceJudge / 0.12f);
	}
	ArcGroup->SetRelativeScale3D(FVector(1.0, GroupScale, GroupScale));
	Arc(Backing, FVector2D::ZeroVector, ArcRadius, 16.f, Angle(0.f) - 3.f, ArcSpan + 6.f, Navy, 0.45f * GroupA);
	for (int32 z = 0; z < 3; z++)
	{
		const bool bHere = z == Here;
		float Th = bHere ? 10.f : 7.f;
		FLinearColor C = ZoneC[z];
		if (bJudging && bHere)
		{
			Th = FMath::Lerp(10.f, 18.f, Ease(SinceJudge / 0.3f));
			C = FMath::Lerp(C, White, Flash);
		}
		const float A0 = Angle(Bounds[z]), A1 = Angle(Bounds[z + 1]);
		Arc(Zones[z], FVector2D::ZeroVector, ArcRadius, Th, A0 + 0.6f, A1 - A0 - 1.2f, C, (bHere ? 1.f : 0.6f) * GroupA);
		// The green zone breathes; the one the marker is in glows.
		const float GlowA = z == 2 ? 0.3f + 0.2f * FMath::Sin((float)Now * 7.f) : bHere ? 0.45f : 0.f;
		Glow(Zones[z], ZoneC[z], FMath::Max(GlowA, bHere ? Flash : 0.f) * GroupA, 10.f + 14.f * (bHere ? Flash : 0.f));
	}
	for (int32 k = 0; k < Ticks.Num(); k++)
	{
		const float A = Angle(k == 0 ? T.GoodThreshold : T.PerfectThreshold);
		Pill(Ticks[k], Dir(A) * ArcRadius, 18.f, 2.5f, A, White, 0.85f * GroupA);
	}
	const float Spans[3] = { 7.f, 14.f, 24.f }, TrailA[3] = { 0.55f, 0.3f, 0.14f };
	for (int32 i = 0; i < Trail.Num(); i++)
		Arc(Trail[i], FVector2D::ZeroVector, ArcRadius, 7.f, Motion > 0.f ? Theta - Spans[i] : Theta, Spans[i], White, bJudging ? 0.f : TrailA[i]);
	Pill(Marker, Dir(Theta) * ArcRadius, 26.f, 6.f, Theta, White, GroupA);
	Glow(Marker, White, (0.6f + 0.4f * Flash) * GroupA, 8.f + 16.f * Flash);
}

bool AEFPGaugeUI::GetGradeWord(FVector& OutWorld, FString& OutText, FLinearColor& OutColor, float& OutScale, float& OutAlpha) const
{
	const UWorld* W = GetWorld();
	if (!bBuilt || !W || JudgeAt <= 0.0 || !HudOn(const_cast<UWorld*>(W))) return false;
	// Rises over the arc: pops in at 1.5×, settles in 0.15 s, fades over its last 0.3 s.
	const float Since = (float)(W->GetRealTimeSeconds() - JudgeAt);
	if (Since < 0.f || Since > 0.9f) return false;
	const EGaugeGrade G = (EGaugeGrade)Grade;
	OutText = G == EGaugeGrade::Perfect ? TEXT("PERFECT!") : G == EGaugeGrade::Good ? TEXT("GOOD") : TEXT("OK");
	OutColor = G == EGaugeGrade::Perfect ? FLinearColor(0.35f, 0.9f, 0.4f) : G == EGaugeGrade::Good ? FLinearColor(1.f, 0.82f, 0.2f) : Grey;
	OutScale = FMath::Lerp(1.5f, 1.f, Clamp01(Since / 0.15f));
	OutAlpha = 1.f - Clamp01((Since - 0.6f) / 0.3f);
	// The canvas's local Z is up on its face.
	OutWorld = Frozen.TransformPosition(FVector(0.0, 0.0, ArcRadius + 30.f + 20.f * Ease(Since / 0.9f)));
	return true;
}

// ----- The ability (world space, beside the trooper) -----

namespace
{
	/** The ability's arc (cm on its world canvas): down the body's left side, 0 = up, clockwise. */
	constexpr float AbRadius = 82.f, AbFrom = 208.f, AbSpan = 124.f, AbToCameraM = 0.3f;
	constexpr float AbCapAt = AbRadius + 40.f, AbCap = 30.f;
	const FLinearColor SlowC(0.55f, 0.85f, 1.f), GrowC(1.f, 0.45f, 0.75f);
}

AEFPAbilityUI::AEFPAbilityUI()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<UUIItem>(TEXT("Root"));
	RootComponent = Root;
	Canvas = CreateDefaultSubobject<ULGUICanvas>(TEXT("Canvas"));
}

void AEFPAbilityUI::BeginPlay()
{
	Super::BeginPlay();
	// (as the gauge: after the post process, over the scene)
	Canvas->SetRenderMode(ELGUIRenderMode::WorldSpace_LGUI);
	Canvas->SetEnableDepthTest(false);
	Root->SetWidth(400.f);
	Root->SetHeight(400.f);
	Track = NewRect(this, Root, TEXT("AbilityTrack"));
	Fill = NewRect(this, Root, TEXT("AbilityFill"));
	for (int32 i = 0; i < 2; i++) Ends.Add(NewRect(this, Root, FString::Printf(TEXT("AbilityEnd%d"), i)));
	for (int32 i = 0; i < 3; i++) Notches.Add(NewRect(this, Root, FString::Printf(TEXT("AbilityNotch%d"), i)));
	Stem = NewRect(this, Root, TEXT("AbilityStem"));
	Burst = NewRect(this, Root, TEXT("AbilityBurst"));
	Cap = NewRect(this, Root, TEXT("AbilityCap"));
	Cap->SetCornerRadius(FVector4(24.0, 24.0, 24.0, 24.0)); // a key cap: a rounded square
	Show(Root, false);
	bShown = false;
	bBuilt = true;
}

void AEFPAbilityUI::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* W = GetWorld();
	if (!bBuilt || !W) return;
	const double Now = W->GetRealTimeSeconds();
	const float RDt = LastReal < 0.0 ? 0.f : FMath::Clamp((float)(Now - LastReal), 0.f, 0.1f);
	LastReal = Now;
	const AEFPGameMode* M = W->GetAuthGameMode<AEFPGameMode>();
	const AEFPPlayer* P = M ? M->GetTrooper() : nullptr;
	if (!P) return;

	const EEFPAbility A = M->GetAbility();
	const EEFPFlowState F = M->GetFlowState();
	const bool bActive = M->IsAbilityActive();
	// From the launch on; not while scouting, in the sortie or at the gauge.
	const bool bPhase = F == EEFPFlowState::InFlight || (F == EEFPFlowState::Watching && bActive);
	const bool bShow = A != EEFPAbility::None && !M->IsDevLevel() && bPhase && HudOn(W);
	if (bShow != bShown)
	{
		Show(Root, bShow);
		bShown = bShow;
	}
	LabelAlpha = 0.f;
	if (!bShow) return;

	// Beside the body, pulled a little toward the camera, facing it (its up the camera's up).
	if (APlayerController* PC = W->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
		const FQuat CamRot = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
		FVector C = P->GetBodyCenter();
		C += (Cam - C).GetSafeNormal() * (AbToCameraM * 100.0);
		SetActorTransform(FTransform(FRotationMatrix::MakeFromXZ(C - Cam, CamRot.GetUpVector()).ToQuat(), C));
	}

	const bool bSpent = M->GetRun().bAbilityUsed && !bActive;
	const bool bNow = M->CanUseAbility();
	const FLinearColor C = A == EEFPAbility::SlowTime ? SlowC : GrowC;
	const float Since = (float)(Now - M->GetAbilityTime());
	const float Pop = Since >= 0.f && Since < 0.3f ? 1.f - Since / 0.3f : 0.f; // the moment E is pressed
	const float Breath = bNow ? 0.5f + 0.5f * FMath::Sin((float)Now * 5.f) : 0.f;
	// The arc's level: full until it is used, then what is left of its working time, then nothing.
	const float Want = bActive ? Clamp01(M->AbilityActiveFraction()) : bSpent ? 0.f : 1.f;
	Level = bActive ? Want : FMath::FInterpTo(Level, Want, RDt, 12.f);
	const float Mid = AbFrom + AbSpan * 0.5f;

	Arc(Track, FVector2D::ZeroVector, AbRadius, 11.f, AbFrom - 2.f, AbSpan + 4.f, Navy, 0.55f);
	Glow(Track, Black, 0.35f, 5.f);
	// (what is left sits at the arc's lower end)
	const float Thick = 6.f + 1.5f * Breath + 5.f * Pop;
	Arc(Fill, FVector2D::ZeroVector, AbRadius, Thick, AbFrom, AbSpan * Level, FMath::Lerp(C, White, Pop), 1.f);
	Glow(Fill, C, Level > 0.01f ? 0.35f + 0.35f * Breath + 0.3f * Pop : 0.f, 8.f + 6.f * Breath + 14.f * Pop);
	for (int32 k = 0; k < Ends.Num(); k++)
	{
		const float At = k == 0 ? AbFrom - 2.f : AbFrom + AbSpan + 2.f;
		Pill(Ends[k], Dir(At) * AbRadius, 17.f, 2.5f, At, bSpent ? SpentC : White, 0.9f);
	}
	// quarter notches across the track, as on a dial
	for (int32 k = 0; k < Notches.Num(); k++)
	{
		const float At = AbFrom + AbSpan * (k + 1) / (Notches.Num() + 1);
		Pill(Notches[k], Dir(At) * AbRadius, 11.f, 1.5f, At, Navy, 0.9f);
	}
	// The key cap out beyond the arc's middle, on a short stem.
	const FLinearColor Edge = bSpent ? SpentC : C;
	Pill(Stem, Dir(Mid) * (AbRadius + 15.f), 14.f, 2.f, Mid, Edge, bSpent ? 0.5f : 0.9f);
	const FVector2D CapAt = Dir(Mid) * AbCapAt;
	const float CapSize = AbCap * (1.f + 0.18f * Pop + 0.04f * Breath);
	Show(Cap, true);
	Cap->SetAnchoredPosition(CapAt);
	Cap->SetWidth(CapSize);
	Cap->SetHeight(CapSize);
	Cap->SetEnableRadialFill(false);
	Cap->SetEnableBody(true);
	Cap->SetBodyColor(Col(FMath::Lerp(Navy, C, 0.55f * Pop), 0.86f));
	Cap->SetEnableBorder(true);
	Cap->SetBorderWidth(2.5f);
	Cap->SetBorderColor(Col(FMath::Lerp(Edge, White, Pop), bSpent ? 0.6f : 1.f));
	Glow(Cap, bSpent ? Black : C, bSpent ? 0.3f : 0.3f + 0.3f * Breath + 0.4f * Pop, 6.f + 10.f * Pop);
	// pressed: a ring bursts out of the cap
	Arc(Burst, CapAt, AbCap * 0.6f + 34.f * Ease(1.f - Pop), 2.5f, 0.f, 360.f, C, Pop);

	LabelColor = bSpent ? Grey : FMath::Lerp(C, White, Pop);
	LabelAlpha = bSpent ? 0.55f : 1.f;
}

bool AEFPAbilityUI::GetLabels(FVector& OutKey, FVector& OutKeyTop, FVector& OutName, FLinearColor& OutColor, float& OutAlpha) const
{
	if (!bBuilt || !bShown || LabelAlpha <= 0.f) return false;
	// (the canvas's local Y is right and Z up on its face)
	const FVector2D CapAt = Dir(AbFrom + AbSpan * 0.5f) * AbCapAt;
	const FTransform Tf = GetActorTransform();
	OutKey = Tf.TransformPosition(FVector(0.0, CapAt.X, CapAt.Y));
	OutKeyTop = Tf.TransformPosition(FVector(0.0, CapAt.X, CapAt.Y + AbCap * 0.5));
	OutName = Tf.TransformPosition(FVector(0.0, CapAt.X, CapAt.Y - AbCap * 0.5 - 7.0));
	OutColor = LabelColor;
	OutAlpha = LabelAlpha;
	return true;
}
