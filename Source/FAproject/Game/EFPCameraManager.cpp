#include "Game/EFPCameraManager.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPCharacterSelect.h"
#include "Game/EFPForge.h"
#include "Game/EFPTitleScene.h"
#include "Game/EFPPoster.h"
#include "Stage/EFPStage.h"
#include "Destruction/EFPDamageableBody.h"
#include "Destruction/EFPTarget.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Player/EFPLaunchRail.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKickComponent.h"
#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Core/EFPCollision.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"

namespace
{
	const FVector Up = FVector::UpVector;

	FQuat LookAt(const FVector& From, const FVector& To)
	{
		return (To - From).Rotation().Quaternion();
	}

	FEFPCameraPov Pov(const FVector& From, const FVector& To, float Fov)
	{
		return { From, LookAt(From, To), Fov };
	}

	/** Unity's "turn by A degrees" about the vertical is the same sign as an Unreal yaw (both: +X toward the right). */
	FVector Turn(const FVector& V, float Deg)
	{
		return V.RotateAngleAxis(Deg, Up);
	}

	float Smooth(float A)
	{
		A = FMath::Clamp(A, 0.f, 1.f);
		return A * A * (3.f - 2.f * A);
	}

	/**
	 * Dev: -EFPPhoto=yaw:dist:height[:fov];... holds fixed cameras on the structure (m, yaw 0 = from the front, where
	 * the trooper comes in, + turns right), the next one every PhotoEvery seconds of game time; with -EFPShots to
	 * capture them. The HUD is hidden. With -EFPPhotoRail they circle the launch deck's middle instead (yaw 0 from the
	 * island side).
	 */
	struct FPhotoCam { float Yaw, Dist, Height, Fov; };
	constexpr float PhotoEvery = 2.f;
	const TArray<FPhotoCam>& PhotoCams()
	{
		static TArray<FPhotoCam> Cams;
		static bool bParsed = false;
		if (!bParsed)
		{
			bParsed = true;
			FString List;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPPhoto="), List, false))
			{
				TArray<FString> Entries;
				List.ParseIntoArray(Entries, TEXT(";"));
				for (const FString& E : Entries)
				{
					TArray<FString> V;
					E.ParseIntoArray(V, TEXT(":"));
					if (V.Num() < 3) continue;
					Cams.Add({ FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2]), V.Num() > 3 ? FCString::Atof(*V[3]) : 50.f });
				}
			}
		}
		return Cams;
	}
}

AEFPCameraManager::AEFPCameraManager()
{
	DefaultFOV = 70.f;
	// Keep the shake and blends going through the hitstop pause (with Tick below; a camera manager doesn't tick of
	// itself - its controller drives it).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AEFPCameraManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// The world skips the camera update while it is paused (UWorld::Tick: unless the controller ticks fully when
	// paused), so through a hitstop - and the katana cut's hold - the view stood still: the shake, the blends and the
	// staged cut never moved in it. Update it here then.
	if (const UWorld* W = GetWorld(); W && W->IsPaused() && PCOwner && !PCOwner->ShouldPerformFullTickWhenPaused())
		UpdateCamera(DeltaTime);
}

void AEFPCameraManager::ScreenTangents(float Fov, double& OutTanX, double& OutTanY)
{
	// The engine keeps the vertical angle (the project's MaintainYFOV aspect constraint) of the view's own 4:3 frame
	// (the POV's default aspect, never changed here): on the 16:9 screen the sides open wider than Fov says. Every
	// shot's Fov is in those terms.
	OutTanY = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5)) * 3.0 / 4.0;
	OutTanX = OutTanY * 16.0 / 9.0;
}

EEFPShot AEFPCameraManager::PickShot(const AEFPGameMode& Mode)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const AEFPPlayer* P = Mode.GetTrooper();
	switch (Mode.GetFlowState())
	{
	case EEFPFlowState::Title:
		return Mode.GetTitleScene() ? EEFPShot::Title : EEFPShot::Observe;
	case EEFPFlowState::Select:
		return Mode.GetCharacterSelect() ? EEFPShot::Select : EEFPShot::Observe;
	case EEFPFlowState::Observe:
		// (Space in the close-up: on to the high shot at once, to watch the deck turn)
		return Mode.GetPhaseElapsed() < T.ObserveCloseupDuration && !Mode.IsDeckTurning() ? EEFPShot::ObserveClose : EEFPShot::Observe;
	case EEFPFlowState::Scout:
		return EEFPShot::Scout;
	case EEFPFlowState::Sortie:
		if (Mode.IsFullSortie() && Mode.GetPhaseElapsed() < Mode.GetSortieDuration() * T.SortieWideShare) return EEFPShot::SortieWide;
		return EEFPShot::SortieRail;
	case EEFPFlowState::Ready:
	case EEFPFlowState::InFlight:
		if (!P) return EEFPShot::Run;
		switch (P->GetState())
		{
		case EEFPPlayerState::Gliding: return EEFPShot::Glide;
		case EEFPPlayerState::Kicking:
		case EEFPPlayerState::Charging:
		case EEFPPlayerState::Slashing: return EEFPShot::Attack;
		case EEFPPlayerState::Done: return EEFPShot::Watch;
		default: return EEFPShot::Run;
		}
	case EEFPFlowState::Watching:
	case EEFPFlowState::Summary:
		return EEFPShot::Watch;
	case EEFPFlowState::Finishing:
		return EEFPShot::LastKill;
	case EEFPFlowState::Result:
		return Mode.IsCleared() ? EEFPShot::LastKill : EEFPShot::Watch;
	case EEFPFlowState::Upgrade:
		return Mode.GetForge() ? EEFPShot::Forge : EEFPShot::Observe;
	default:
		return EEFPShot::Run;
	}
}

float AEFPCameraManager::BlendInto(EEFPShot To, EEFPShot From)
{
	const FEFPTuning& T = FEFPTuning::Get();
	if (From == EEFPShot::None) return 0.f;
	switch (To)
	{
	case EEFPShot::ObserveClose: return 0.f;
	case EEFPShot::Observe: return T.BlendObserve;
	case EEFPShot::Scout: return T.BlendScout;
	case EEFPShot::SortieWide: return 0.f;
	case EEFPShot::SortieRail: return From == EEFPShot::SortieWide ? T.SortieRailBlend : 0.f;
	case EEFPShot::Run: return T.BlendRun;
	case EEFPShot::Glide: return T.BlendGlide;
	case EEFPShot::Attack: return T.BlendAttack;
	case EEFPShot::Watch: return T.BlendWatch;
	case EEFPShot::LastKill: return T.BlendLastKill;
	case EEFPShot::Forge: return T.ForgeBlend;
	default: return 0.f;
	}
}

FEFPCameraPov AEFPCameraManager::ShotPov(EEFPShot InShot, const AEFPGameMode& Mode)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const double M = EFP::M;
	const AEFPStage* Stage = Mode.GetStage();
	const AEFPLaunchRail* Rail = Mode.GetRail();
	const AEFPPlayer* P = Mode.GetTrooper();
	const FVector S = Stage ? Stage->GetActorLocation() : FVector::ZeroVector;
	const FVector F = Rail ? Rail->GetForward() : FVector::ForwardVector;
	const FVector RailStart = Rail ? Rail->GetPadStart() : S;
	const FVector RailEnd = Rail ? Rail->GetPadEnd() : S;
	const FVector AimF = Rail ? Rail->GetAimForward() : F;
	const FVector AimStart = Rail ? Rail->GetAimStart() : RailStart;
	const FVector Look = S + Up * (2.0 * M);

	switch (InShot)
	{
	case EEFPShot::Title:
		if (const AEFPTitleScene* C = Mode.GetTitleScene())
		{
			FEFPCameraPov V;
			C->GetCamera(V.Location, V.Rotation, V.Fov);
			return V;
		}
		return Pov(RailStart - F * (5.0 * M) + Up * (T.ObserveCameraHeight * M), Look, 70.f);
	case EEFPShot::Forge:
		if (const AEFPForge* C = Mode.GetForge())
		{
			FEFPCameraPov V;
			C->GetCamera(V.Location, V.Rotation, V.Fov);
			return V;
		}
		return Pov(RailStart - F * (5.0 * M) + Up * (T.ObserveCameraHeight * M), Look, 70.f);
	case EEFPShot::Select:
		if (const AEFPCharacterSelect* C = Mode.GetCharacterSelect())
		{
			FEFPCameraPov V;
			C->GetCamera(V.Location, V.Rotation, V.Fov);
			return V;
		}
		return Pov(RailStart - F * (5.0 * M) + Up * (T.ObserveCameraHeight * M), Look, 70.f);
	case EEFPShot::ObserveClose:
		// S + (-F turned -30°) × 14 + up 6, looking at S + up 2
		// (framed on the deck as it will point: it lies along the train until it turns)
		return Pov(S + Turn(-AimF, -30.f) * (14.0 * M) + Up * (6.0 * M), Look, 60.f);
	case EEFPShot::Observe:
		// High behind the rail start (where it will be once the deck has turned to the island)
		return Pov(AimStart - AimF * (5.0 * M) + Up * (T.ObserveCameraHeight * M), Look, 70.f);
	case EEFPShot::Scout:
	{
		// A long lens from behind the trooper at the structure: it turns as the train goes round; the trooper (his
		// stance shows the weapon) stands low on the left, the structure high in the middle, so the line to it clears
		// the flatcar he stands out past. Solved on the spec's 16:9 screen for both to land where tuned: the camera
		// ScoutCameraDistance back along the ray to his chest, its view turned until the structure's ray is right.
		const FVector Target = S + Up * (2.5 * M);
		const FVector Chest = (P ? P->GetBodyCenter() : RailStart + Up * (0.9 * M)) + Up * (0.25 * M);
		double TanX, TanY;
		ScreenTangents(T.ScoutFov, TanX, TanY);
		FVector View = (Target - Chest).GetSafeNormal(), From = Chest;
		for (int32 Pass = 0; Pass < 6; Pass++)
		{
			const FVector Right = FVector::CrossProduct(Up, View).GetSafeNormal();
			const FVector CamUp = FVector::CrossProduct(View, Right);
			const FVector ToChest = (View + Right * (T.ScoutTrooperScreen.X * TanX) + CamUp * (T.ScoutTrooperScreen.Y * TanY)).GetSafeNormal();
			From = Chest - ToChest * (T.ScoutCameraDistance * M);
			const FVector ToTarget = (Target - From).GetSafeNormal();
			View = (ToTarget - Right * (T.ScoutStructureScreen.X * TanX) - CamUp * (T.ScoutStructureScreen.Y * TanY)).GetSafeNormal();
		}
		return { From, View.Rotation().Quaternion(), T.ScoutFov };
	}
	case EEFPShot::SortieWide:
	{
		// The train side-on and low, 95 m off, looking 4 m under the rail's middle; swinging from the side (80° off
		// behind) round toward behind (45°) and rising -2 -> +12 m over the wide part.
		const float Span = Mode.GetSortieDuration() * T.SortieWideShare;
		const float A = Smooth((float)Mode.GetPhaseElapsed() / FMath::Max(0.01f, Span));
		const FVector Mid = (RailStart + RailEnd) * 0.5;
		const FVector Target = Mid - Up * (4.0 * M);
		const FVector Dir = Turn(-F, FMath::Lerp(80.f, 45.f, A));
		return Pov(Target + Dir * (95.0 * M) + Up * ((4.0 + FMath::Lerp(-2.0, 12.0, (double)A)) * M), Target, 45.f);
	}
	case EEFPShot::SortieRail:
	{
		// Closing in on the trooper: behind 10 -> 4.5 m, up 4.5 -> 1.8 m, aside 3 -> 0 m, looking 3 m ahead of him
		// and 1 m up (eased).
		const float Begin = Mode.IsFullSortie() ? Mode.GetSortieDuration() * T.SortieWideShare : 0.f;
		const float Span = FMath::Max(0.01f, Mode.GetSortieDuration() - Begin);
		const float A = Smooth(((float)Mode.GetPhaseElapsed() - Begin) / Span);
		const FVector Feet = P ? P->GetFeet() : RailStart;
		const FVector Right = Turn(F, 90.f);
		const FVector From = Feet - F * (FMath::Lerp(10.0, 4.5, (double)A) * M) + Up * (FMath::Lerp(4.5, 1.8, (double)A) * M)
			+ Right * (FMath::Lerp(3.0, 0.0, (double)A) * M);
		return Pov(From, Feet + F * (3.0 * M) + Up * (1.0 * M), 60.f);
	}
	case EEFPShot::Run:
	case EEFPShot::Glide:
	case EEFPShot::Attack:
		// The trooper's own camera: run / glide (the aim) / attack, worked out in EFPPlayer::UpdateCamera.
		if (P && P->GetCamera())
		{
			const UCameraComponent* C = P->GetCamera();
			return { C->GetComponentLocation(), C->GetComponentQuat(), C->FieldOfView };
		}
		return Pov(RailStart - F * (4.0 * M) + Up * (1.6 * M), RailStart + F * (3.0 * M), 70.f);
	case EEFPShot::Watch:
	case EEFPShot::LastKill:
	{
		// S + (the way it came in, reversed and turned 45°) × 25 + up 10
		const FVector In = Mode.GetEntryDirection().IsNearlyZero() ? F : Mode.GetEntryDirection();
		const FVector From = S + Turn(-In, 45.f) * (25.0 * M) + Up * (10.0 * M);
		if (InShot == EEFPShot::LastKill) return Pov(From, Mode.GetLastKillLocation(), 35.f);
		return Pov(From, Look, 60.f);
	}
	default:
		return Pov(RailStart - F * (4.0 * M) + Up * (1.6 * M), Look, 70.f);
	}
}

void AEFPCameraManager::OnShake(float Amplitude, float Duration)
{
	// Strength s (Amplitude = s × ShakeAmplitude) adds TraumaPerShake × s; the trauma's drain sets how long it lasts.
	const FEFPTuning& T = FEFPTuning::Get();
	const float Strength = T.ShakeAmplitude > 0.f ? Amplitude / T.ShakeAmplitude : 0.f;
	Trauma.Add(T.TraumaPerShake * Strength, GetWorld()->GetRealTimeSeconds());
}

void AEFPCameraManager::PlanCutAngle(const AEFPPlayer& P)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const double M = EFP::M;
	const FVector Body = P.GetBodyCenter();
	const FVector Centre = P.GetCutCentre();
	FVector Flat = P.GetCutDirection();
	Flat.Z = 0.0;
	if (Flat.SizeSquared() < 1e-4) Flat = P.GetHeading();
	Flat.Normalize();
	const FVector Right = FVector::CrossProduct(Up, Flat).GetSafeNormal(); // the sword arm's side
	// Locked on the stretch between the trooper and the cut; the farther off the cut, the wider it stands.
	const double Gap = FVector::Dist(Body, Centre) / M;
	CutFocus = FMath::Lerp(Body, Centre, (double)T.KatanaCamFocus);
	const double Side = T.KatanaCamSide + T.KatanaCamSpread * Gap;
	const double Back = T.KatanaCamBack + T.KatanaCamSpread * 0.5 * Gap;
	// Off the sword arm's side unless that is walled in (a stack beside the trooper): then the other, if freer; and if
	// both are, up over his shoulder. Swept from the body (in the open air; the focus may sit against the cut face),
	// pulled in short of the first solid thing.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPCutCam), false, &P);
	auto Place = [&](const FVector& Want, FVector& OutAt) -> double
	{
		const FVector Ray = Want - Body;
		const double Full = Ray.Size();
		TArray<FHitResult> Hits;
		double Free = Full;
		GetWorld()->SweepMultiByObjectType(Hits, Body, Want, FQuat::Identity, EFPCollision::Solid(), FCollisionShape::MakeSphere(0.25 * M), Q);
		for (const FHitResult& H : Hits)
			if (!H.bStartPenetrating) { Free = FMath::Max(0.0, H.Distance - 0.3 * M); break; }
		OutAt = Body + Ray.GetSafeNormal() * Free;
		return Full > 1.0 ? Free / Full : 0.0;
	};
	auto SideAt = [&](double Sign) { return Body - Flat * (Back * M) + Right * (Sign * Side * M) + Up * (T.KatanaCamUp * M); };
	FVector AtRight = FVector::ZeroVector, AtLeft = FVector::ZeroVector, AtOver = FVector::ZeroVector;
	const double FreeRight = Place(SideAt(1.0), AtRight);
	FVector At = AtRight;
	double FreeLeft = -1.0;
	if (FreeRight < 0.7)
	{
		FreeLeft = Place(SideAt(-1.0), AtLeft);
		if (FreeLeft > FreeRight) At = AtLeft;
		if (FMath::Max(FreeRight, FreeLeft) < 0.5
			&& Place(Body - Flat * (Back * M) + Right * (0.4 * Side * M) + Up * (0.8 * Side * M), AtOver) > FMath::Max(FreeRight, FreeLeft))
			At = AtOver;
	}
	CutCamDir = (At - CutFocus).GetSafeNormal();
	CutCamDist = FMath::Max(1.2 * M, FVector::Dist(At, CutFocus));
	if (CutCamDir.IsNearlyZero()) CutCamDir = (Right - Flat * 0.4).GetSafeNormal();
	UE_LOG(LogTemp, Display, TEXT("EFP cut cam: focus %s, at %s (%.1f m, %s; free right %.2f left %.2f), from %s"), *CutFocus.ToString(),
		*(CutFocus + CutCamDir * CutCamDist).ToString(), CutCamDist / M, At == AtRight ? TEXT("right") : At == AtLeft ? TEXT("left") : TEXT("over"),
		FreeRight, FreeLeft, *Last.Location.ToString());
}

bool AEFPCameraManager::StageCut(const AEFPPlayer& P, double Now, FEFPCameraPov& InOut)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const double Cut = P.GetCutTime();
	if (Cut < 0.0) return false;
	if (Cut != StagedCut)
	{
		// A new cut: from wherever the camera was (the attack shot), to an angle worked out once - the world is frozen
		// through the hold, so nothing it frames moves meanwhile.
		StagedCut = Cut;
		CutFrom = CutHeldAt = Last;
		PlanCutAngle(P);
	}
	auto Mix = [](const FEFPCameraPov& A, const FEFPCameraPov& B, float W)
	{
		return FEFPCameraPov{ FMath::Lerp(A.Location, B.Location, (double)W), FQuat::Slerp(A.Rotation, B.Rotation, W), FMath::Lerp(A.Fov, B.Fov, W) };
	};
	const double Release = P.GetCutReleaseTime();
	if (Release < 0.0)
	{
		// The hold: cut in fast, then creep closer while everything stands still.
		const double Since = Now - Cut;
		const float Creep = Smooth((float)(Since / FMath::Max(0.01f, T.KatanaHoldTime)));
		const FVector Pos = CutFocus + CutCamDir * (CutCamDist * (1.0 - T.KatanaCamPush * Creep));
		const FEFPCameraPov Side{ Pos, LookAt(Pos, CutFocus), T.KatanaCamFov };
		const float In = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp((float)(Since / FMath::Max(0.01f, T.KatanaCamInTime)), 0.f, 1.f), 2.f);
		InOut = Mix(CutFrom, Side, In);
		CutHeldAt = InOut;
		return true;
	}
	// The release: whip round behind him as the swing goes through (fastest in the middle, so it smears), swung round
	// him rather than straight through him and the cut, to a follow-through angle over his shoulder on the side the
	// hold was on - off the line he lunges down (the trooper's own camera rides that line, 3 m back, right through the
	// cut and its burst a moment later) - set where he was at the release and held there, only turning to keep him and
	// the cut in view as he lunges on (riding along at 28 m/s smeared the whole follow-through).
	const FVector Pivot = P.GetBodyCenter();
	const double M = EFP::M;
	if (CutFollowFor != Cut)
	{
		CutFollowFor = Cut;
		FVector Flat = P.GetCutDirection();
		Flat.Z = 0.0;
		if (Flat.SizeSquared() < 1e-4) Flat = P.GetHeading();
		Flat.Normalize();
		const FVector Right = FVector::CrossProduct(Up, Flat).GetSafeNormal();
		const double SideSign = (CutCamDir | Right) >= 0.0 ? 1.0 : -1.0;
		CutFollowAt = Pivot - P.GetCutDirection() * (T.KatanaFollowBack * M) + Up * (T.KatanaFollowUp * M) + Right * (SideSign * T.KatanaFollowSide * M);
	}
	const FEFPCameraPov Follow{ CutFollowAt, LookAt(CutFollowAt, FMath::Lerp(Pivot, P.GetCutCentre(), 0.4)), T.KatanaFollowFov };
	const float W = FMath::Clamp((float)((Now - Release) / FMath::Max(0.01f, T.KatanaCamWhipTime)), 0.f, 1.f);
	const float A = FMath::InterpEaseInOut(0.f, 1.f, W, 3.f);
	const FVector D0 = CutHeldAt.Location - Pivot, D1 = Follow.Location - Pivot;
	const FQuat Swing = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(D0, D1), A);
	FEFPCameraPov Whip = Mix(CutHeldAt, Follow, A);
	Whip.Location = Pivot + Swing.RotateVector(D0.GetSafeNormal()) * FMath::Lerp(D0.Size(), D1.Size(), (double)A);
	InOut = Whip;
	return true;
}

void AEFPCameraManager::DevCutShots(const AEFPPlayer* P, double Now)
{
	// (-EFPCutFrames=N instead: every frame for N frames, named by the real ms since the slash - when frames run slow,
	// timed shots land on whatever frame comes next.)
	static TArray<float> Offsets;
	static int32 QuitAfter = 0, EveryFrame = 0;
	static bool bParsed = false;
	if (!bParsed)
	{
		bParsed = true;
		FString List;
		if (FParse::Value(FCommandLine::Get(), TEXT("EFPCutShots="), List, false))
		{
			TArray<FString> Parts;
			List.ParseIntoArray(Parts, TEXT(","));
			for (const FString& Pt : Parts) Offsets.Add(FCString::Atof(*Pt));
		}
		FParse::Value(FCommandLine::Get(), TEXT("EFPCutFrames="), EveryFrame);
		for (int32 i = 0; i < EveryFrame; i++) Offsets.Add(0.f);
		FParse::Value(FCommandLine::Get(), TEXT("EFPCutShotsQuit="), QuitAfter);
	}
	if (!P || Offsets.Num() == 0) return;
	if (P->GetSlashCount() != ShotSlash)
	{
		ShotSlash = P->GetSlashCount();
		ShotBase = P->GetSlashStamp();
		NextShot = 0;
	}
	if (ShotBase < 0.0 || NextShot >= Offsets.Num() || Now - ShotBase < Offsets[NextShot]) return;
	const int32 Ms = FMath::RoundToInt((Now - ShotBase) * 1000.0);
	FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPCut_%02d_%04d.png"), ShotSlash, Ms), false, false);
	UE_LOG(LogTemp, Display, TEXT("EFP cut shot %d: +%d ms, shot %d, release %+.0f ms"), NextShot, Ms, (int32)Shot,
		P->GetCutReleaseTime() < 0.0 ? -1.0 : (P->GetCutReleaseTime() - ShotBase) * 1000.0);
	if (++NextShot == Offsets.Num() && QuitAfter > 0 && ShotSlash >= QuitAfter)
	{
		FTimerHandle H; // (a moment for the shot to be written)
		GetWorld()->GetTimerManager().SetTimer(H, []() { FGenericPlatformMisc::RequestExit(false); }, 1.5f, false);
	}
}

void AEFPCameraManager::DevKickShots(const AEFPPlayer* P, double Now)
{
	// Dev: -EFPKickFrames=N screenshots every frame for N frames from each kick's first contact (EFPKick_<kick>_<real
	// ms>.png); -EFPKickShotsQuit=K quits after K kicks. Taken at the end of the view update, so the shake is in them.
	static int32 Frames = -1, QuitAfter = 0;
	if (Frames < 0)
	{
		Frames = 0;
		FParse::Value(FCommandLine::Get(), TEXT("EFPKickFrames="), Frames);
		FParse::Value(FCommandLine::Get(), TEXT("EFPKickShotsQuit="), QuitAfter);
	}
	const UEFPKickComponent* K = P ? P->GetKick() : nullptr;
	if (Frames <= 0 || !K || K->GetContactStamp() < 0.0) return;
	if (UEFPKickComponent::ContactCount != KickShotKick) { KickShotKick = UEFPKickComponent::ContactCount; KickShotsTaken = 0; }
	if (KickShotsTaken >= Frames) return;
	const int32 Ms = FMath::RoundToInt((Now - K->GetContactStamp()) * 1000.0);
	FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPKick_%02d_%04d.png"), KickShotKick, Ms), false, false);
	if (++KickShotsTaken == Frames && QuitAfter > 0 && KickShotKick >= QuitAfter)
	{
		FTimerHandle H; // (a moment for the shot to be written)
		GetWorld()->GetTimerManager().SetTimer(H, []() { FGenericPlatformMisc::RequestExit(false); }, 1.5f, false);
	}
}

void AEFPCameraManager::DevShockShots(const AEFPPlayer* P)
{
	// Dev: -EFPShockFrames=N screenshots N frames (every EFPShockEvery-th frame, default 1) from each speed shockwave
	// ring (EFPShock_<ring>_<frame>.png); -EFPShockShotsQuit=K quits after K rings' shots.
	static int32 Frames = -1, Every = 1, QuitAfter = 0;
	if (Frames < 0)
	{
		Frames = 0;
		FParse::Value(FCommandLine::Get(), TEXT("EFPShockFrames="), Frames);
		FParse::Value(FCommandLine::Get(), TEXT("EFPShockEvery="), Every);
		FParse::Value(FCommandLine::Get(), TEXT("EFPShockShotsQuit="), QuitAfter);
		Every = FMath::Max(1, Every);
	}
	if (Frames <= 0 || !P || P->GetSpeedShockRings() == 0) return;
	if (P->GetSpeedShockRings() != ShockShotRing) { ShockShotRing = P->GetSpeedShockRings(); ShockShotsTaken = 0; }
	if (ShockShotsTaken >= Frames * Every) return;
	if (ShockShotsTaken % Every == 0)
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("EFPShock_%02d_%02d.png"), ShockShotRing, ShockShotsTaken), false, false);
	if (++ShockShotsTaken == Frames * Every && QuitAfter > 0 && ShockShotRing >= QuitAfter)
	{
		FTimerHandle H; // (a moment for the shot to be written)
		GetWorld()->GetTimerManager().SetTimer(H, []() { FGenericPlatformMisc::RequestExit(false); }, 1.5f, false);
	}
}

namespace
{
	const FString& FilmName()
	{
		static const FString Name = [] { FString N; FParse::Value(FCommandLine::Get(), TEXT("EFPFilm="), N); return N; }();
		return Name;
	}

	/** -EFPFilmMode=game: the game's own screen all the way; cine: the film's angles all the way; else (mix) the
	 *  angles with the game's screen cut in. The milestones and the length are the same in all three. */
	enum class EFilmMode : uint8 { Mix, Game, Cine };
	EFilmMode FilmMode()
	{
		static const EFilmMode Mode = []
		{
			FString M;
			FParse::Value(FCommandLine::Get(), TEXT("EFPFilmMode="), M);
			return M.Equals(TEXT("game"), ESearchCase::IgnoreCase) ? EFilmMode::Game : M.Equals(TEXT("cine"), ESearchCase::IgnoreCase) ? EFilmMode::Cine : EFilmMode::Mix;
		}();
		return Mode;
	}

	/** -EFPFilmAudio: the game's sound from the film's start to its end goes to Saved/Film/<name>.wav (a run in real
	 *  time, with -EFPFilmDry; the frames come from a -benchmark run of the same sortie and the two are put together). */
	bool FilmAudio()
	{
		static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("EFPFilmAudio"));
		return bOn;
	}
}

bool AEFPCameraManager::FilmPov(const AEFPGameMode& Mode, double Now, FEFPCameraPov& Out)
{
	const AEFPPlayer* P = Mode.GetTrooper();
	const AEFPLaunchRail* Rail = Mode.GetRail();
	const AEFPStage* Stage = Mode.GetStage();
	if (FilmName().IsEmpty() || !P || !Rail || !Stage) return false;
	const EEFPFlowState Flow = Mode.GetFlowState();
	const EEFPPlayerState St = P->GetState();
	// (the milestones, with the wall clock: a real-time run and a filmed one can be laid side by side)
	auto Mark = [this, Now](const TCHAR* What)
	{
		UE_LOG(LogTemp, Display, TEXT("EFP film mark %s: frame %d, world %.3f s, wall %.3f s"), What, FMath::Max(0, FilmFrames), Now - FilmStart,
			FPlatformTime::Seconds() - FilmWallStart);
	};
	if (FilmStart < 0.0)
	{
		if (PCOwner && PCOwner->GetHUD()) PCOwner->GetHUD()->bShowHUD = false;
		if (Flow != EEFPFlowState::Ready) return false;
		FilmStart = Now;
		FilmWallStart = FPlatformTime::Seconds();
		Mark(TEXT("start"));
		if (FilmAudio())
		{
			// (the engine mutes itself while its window isn't the one in front: the 2026-11-28 takes came out silent,
			// recorded behind another window)
			FApp::SetUnfocusedVolumeMultiplier(1.f);
			UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 30.f);
		}
	}
	const EFilmMode FMode = FilmMode();
	// The game's own screen cut in between the film's angles (the user, 2026-11-27): its camera and its HUD, as played.
	auto Game = [this]()
	{
		if (PCOwner && PCOwner->GetHUD()) PCOwner->GetHUD()->bShowHUD = true;
		bFilmGameNow = true;
		return false;
	};
	if (PCOwner && PCOwner->GetHUD()) PCOwner->GetHUD()->bShowHUD = false;
	bFilmGameNow = false;
	const double M = EFP::M;
	const FVector Body = P->GetBodyCenter();
	const FVector F = Rail->GetForward();
	const FVector Right = FVector::CrossProduct(Up, F).GetSafeNormal();
	const FVector S = Stage->GetActorLocation();

	// The attack (the user, 2026-11-27: no clear screen to end on - the cut seen from the monster's side, then the
	// structure coming down from one angle after another).
	const bool bDashing = St == EEFPPlayerState::Kicking || St == EEFPPlayerState::Charging;
	// (struck: the katana's slash, or the kick's first contact)
	const bool bStruck = St == EEFPPlayerState::Slashing || St == EEFPPlayerState::Done || P->GetCutTime() >= 0.0
		|| (St == EEFPPlayerState::Kicking && P->GetKick() && P->GetKick()->GetContactStamp() >= 0.0);
	if (bDashing || bStruck)
	{
		FVector D = P->GetAttackDirection();
		D.Z = 0.0;
		if (!D.Normalize()) D = F;
		const FVector Side = FVector::CrossProduct(Up, D).GetSafeNormal();
		if (FilmDashStart < 0.0)
		{
			FilmDashStart = Now;
			Mark(TEXT("dash"));
			// The monster watching her come: the one farthest along her line (1-1: the guard on the back tower, who sees her through the hideout's posts). The camera stands just behind its head.
			double Best = -1e30;
			FVector Head = S + Up * (5.0 * M);
			for (const AEFPDamageableBody* B : Stage->GetBodies())
				if (const AEFPTarget* Tg = Cast<AEFPTarget>(B); Tg && !Tg->IsBroken())
				{
					const FVector To = Tg->GetActorLocation() - Body;
					const double Off = To | D;
					if (Off > Best) { Best = Off; Head = Tg->GetActorLocation() + Up * (1.5 * M); }
				}
			FilmDashAt = Head + D * (0.9 * M) + Side * (0.45 * M) + Up * (0.35 * M);
			FilmWideAt = S + Side * (13.0 * M) - D * (15.0 * M) + Up * (5.0 * M);
			FilmCutAt = S + Side * (5.5 * M) - D * (7.0 * M) + Up * (0.5 * M); // (on the ground by its foot, looking up)
			FilmCutLook = S + Up * (5.0 * M) + D * (9.0 * M) - Side * (4.0 * M) + Up * (4.0 * M); // (behind and above, for the last look)
		}
		if (bStruck && FilmCutStart < 0.0)
		{
			FilmCutStart = Now;
			FilmEnd = Now + 5.6;
			Mark(TEXT("cut"));
		}
		const double Ts = FilmCutStart < 0.0 ? -1.0 : Now - FilmCutStart;
		if (FMode == EFilmMode::Game)
		{
			// (the game's screen ends before its result panel comes up: no "STAGE CLEAR" in the take - the user)
			if (Flow == EEFPFlowState::Result && FilmEnd > Now) FilmEnd = Now;
			return Game();
		}
		// 5. The first of the dash: under her, ahead, looking back up at her against the sky.
		if (Ts < 0.0 && Now - FilmDashStart < 0.5)
		{
			Out = Pov(Body + P->GetAttackDirection() * (6.5 * M) + Side * (2.2 * M) - Up * (1.8 * M), Body, 50.f);
			return true;
		}
		// 6. From behind the monster's head: she comes in and cuts (the game's own slow motion plays in it).
		if (Ts < 1.1)
		{
			Out = Pov(FilmDashAt, Body, 38.f);
			return true;
		}
		// 7. The structure coming down: from the ground by its foot, looking up...
		if (Ts < 2.2)
		{
			const float A = Smooth((float)((Ts - 1.1) / 1.1));
			Out = Pov(FilmCutAt, S + Up * (FMath::Lerp(7.5, 5.0, (double)A) * M), 62.f);
			return true;
		}
		// ...wide from the side...
		if (Ts < 3.9)
		{
			const float A = Smooth((float)((Ts - 2.2) / 1.7));
			Out = Pov(FilmWideAt + Up * (1.5 * M * A), S + Up * (3.0 * M), FMath::Lerp(46.f, 40.f, A));
			return true;
		}
		// ...and from above behind it, down on what is left.
		const float A = Smooth((float)((Ts - 3.9) / 1.7));
		Out = Pov(FilmCutLook + Up * (2.0 * M * A), S + Up * (1.5 * M), 50.f);
		return true;
	}
	if (St == EEFPPlayerState::Gliding)
	{
		if (FilmGlideStart < 0.0)
		{
			FilmGlideStart = Now;
			Mark(TEXT("glide"));
		}
		const double Tg = Now - FilmGlideStart;
		FVector H = P->GetHeading();
		H.Z = 0.0;
		if (!H.Normalize()) H = F;
		const FVector HR = FVector::CrossProduct(Up, H).GetSafeNormal();
		if (FMode == EFilmMode::Game) return Game();
		// (the rest of the glide on the game's screen: the aim, the commands, the dive - or, all angles, from straight
		// above her, the island coming up under her)
		if (Tg >= 2.3)
		{
			if (FMode != EFilmMode::Cine) return Game();
			const float A = Smooth((float)((Tg - 2.3) / 1.3));
			const FVector At = Body + Up * (FMath::Lerp(7.0, 11.0, (double)A) * M) - H * (1.0 * M);
			Out = Pov(At, Body + H * (2.5 * M), 60.f);
			return true;
		}
		if (Tg >= 0.75)
		{
			// 3. In front of her, flying backwards, swinging round from her front to her side.
			const float A = Smooth((float)((Tg - 0.75) / 1.55));
			const float Ang = FMath::DegreesToRadians(FMath::Lerp(20.f, 85.f, A));
			const FVector At = Body + (H * FMath::Cos(Ang) + HR * FMath::Sin(Ang)) * (FMath::Lerp(4.2, 6.0, (double)A) * M)
				+ Up * (FMath::Lerp(-0.9, 0.6, (double)A) * M);
			Out = Pov(At, Body + Up * (0.2 * M), 52.f);
			return true;
		}
	}
	if (FMode == EFilmMode::Game) return Game();
	// 2. The leap: a camera hung in the air past the lip, low; she runs at it, leaps over and is watched away.
	const FVector Lip = Rail->GetPadEnd();
	const double Along = ((P->GetFeet() - Rail->GetPadStart()) | F) / FMath::Max(1.0, (Lip - Rail->GetPadStart()) | F);
	if (bFilmLip || St == EEFPPlayerState::Gliding || (St == EEFPPlayerState::Burst && Along >= 0.5))
	{
		if (!bFilmLip)
		{
			bFilmLip = true;
			FilmLipAt = Lip + F * (5.5 * M) + Right * (2.6 * M) - Up * (0.6 * M);
		}
		Out = Pov(FilmLipAt, Body, 58.f);
		return true;
	}
	if (St == EEFPPlayerState::Burst)
	{
		// 1b. The run: alongside, a little ahead, low.
		Out = Pov(Body + Right * (5.0 * M) + F * (3.0 * M) - Up * (0.3 * M), Body + F * (0.6 * M), 46.f);
		return true;
	}
	// 1. Gathering power: low in front of her, pushing in - then the game's screen, the gauge swinging to its Space.
	if (Now - FilmStart >= 0.4 && FMode != EFilmMode::Cine) return Game();
	const float A = Smooth((float)((Now - FilmStart) / (FMode == EFilmMode::Cine ? 1.0 : 0.5)));
	const FVector At = Body + F * (FMath::Lerp(3.8, 2.7, (double)A) * M) + Right * (1.5 * M) - Up * (0.55 * M);
	Out = Pov(At, Body + Up * (0.25 * M), 40.f);
	return true;
}

void AEFPCameraManager::FilmFrame(double Now)
{
	if (FilmStart < 0.0 || GFrameCounter == FilmLastFrame) return;
	FilmLastFrame = GFrameCounter;
	// -EFPFilmSpeed=0.8 (the real-time sound pass): frames held back so the game runs that much slower by the wall
	// clock, each still a fixed 1/50 s step - as it does in the editor when it can't keep 50 fps, which is the speed the
	// user plays it at (measured from their capture, 2026-11-28: about 0.8). The picture pass does the same with
	// -benchmark -fps=60/0.8.
	{
		static const float Speed = [] { float S = 1.f; FParse::Value(FCommandLine::Get(), TEXT("EFPFilmSpeed="), S); return FMath::Clamp(S, 0.2f, 1.f); }();
		static double NextFrame = 0.0;
		if (Speed < 0.999f)
		{
			const double Step = 0.02 / Speed;
			const double T0 = FPlatformTime::Seconds();
			if (NextFrame <= 0.0 || T0 - NextFrame > 0.25) NextFrame = T0;
			while (FPlatformTime::Seconds() < NextFrame) FPlatformProcess::SleepNoStats(0.0005f);
			NextFrame += Step;
		}
	}
	if (FilmEnd >= 0.0 && Now >= FilmEnd)
	{
		if (FilmFrames >= 0)
		{
			UE_LOG(LogTemp, Display, TEXT("EFP film %s: %d frames"), *FilmName(), FilmFrames);
			FilmFrames = -1;
			UE_LOG(LogTemp, Display, TEXT("EFP film mark end: world %.3f s, wall %.3f s"), Now - FilmStart, FPlatformTime::Seconds() - FilmWallStart);
			// (a moment for the last frame to be written; the sound is recorded on through it - the recorder drops its
			// last second or so when it stops - and cut to the picture's length when the two are put together)
			FTimerHandle H;
			TWeakObjectPtr<AEFPCameraManager> Self(this);
			GetWorld()->GetTimerManager().SetTimer(H, [Self]()
			{
				if (FilmAudio() && Self.IsValid())
					UAudioMixerBlueprintLibrary::StopRecordingOutput(Self.Get(), EAudioRecordingExportType::WavFile, FilmName(),
						FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Film") / TEXT("audio")));
				FGenericPlatformMisc::RequestExit(false);
			}, 1.5f, false);
		}
		return;
	}
	if (FilmFrames < 0) return;
	// (the first frame back on a film angle after the game's screen is left out: the HUD's world-space gauge arc is
	// hidden a frame late, and stood in it huge and dark)
	const bool bCutFromGame = bFilmWasGame && !bFilmGameNow;
	bFilmWasGame = bFilmGameNow;
	if (bCutFromGame) return;
	// (-EFPFilmDry: the frames counted, none written - for timing a run in real time)
	static const bool bDry = FParse::Param(FCommandLine::Get(), TEXT("EFPFilmDry"));
	if (bDry) { FilmFrames++; return; }
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Film") / FilmName() / FString::Printf(TEXT("f_%05d.png"), FilmFrames++), false, false);
}

void AEFPCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	UWorld* World = GetWorld();
	const AEFPGameMode* Mode = World ? World->GetAuthGameMode<AEFPGameMode>() : nullptr;
	if (!Mode || !Mode->GetStage())
	{
		Super::UpdateViewTarget(OutVT, DeltaTime);
		return;
	}
	if (!bShakeBound)
		if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this))
		{
			Time->OnShake.AddUObject(this, &AEFPCameraManager::OnShake);
			Time->OnSnap.AddWeakLambda(this, [this](FVector2D Dir, float Degrees, float Duration)
			{
				SnapDir = Dir;
				SnapDegrees = Degrees;
				SnapDuration = Duration;
				SnapStart = GetWorld()->GetRealTimeSeconds();
			});
			bShakeBound = true;
		}

	const double Now = World->GetRealTimeSeconds();
	const EEFPShot Want = PickShot(*Mode);
	if (Want != Shot)
	{
		BlendTime = BlendInto(Want, Shot);
		From = Last;
		BlendStart = Now;
		Shot = Want;
	}

	FEFPCameraPov Out = ShotPov(Shot, *Mode);
	// Scouting: the right mouse held narrows the long lens onto the structure (the scout cam of a golf game).
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const bool bZoom = Shot == EEFPShot::Scout && PCOwner && PCOwner->IsInputKeyDown(EKeys::RightMouseButton);
		ScoutZoom = Shot != EEFPShot::Scout ? 0.f
			: FMath::FInterpConstantTo(ScoutZoom, bZoom ? 1.f : 0.f, (float)(Now - LastUpdate), 1.f / FMath::Max(0.01f, T.ScoutZoomTime));
		if (Shot == EEFPShot::Scout)
		{
			// Narrower, and turned onto the structure (it sits high in the plain shot) so it fills the middle.
			const float Z = ScoutZoom * ScoutZoom * (3.f - 2.f * ScoutZoom);
			Out.Fov = FMath::Lerp(Out.Fov, T.ScoutZoomFov, Z);
			if (Z > 0.f)
				Out.Rotation = FQuat::Slerp(Out.Rotation, LookAt(Out.Location, Mode->GetStage()->GetActorLocation() + Up * (2.5 * EFP::M)), Z);
		}
		LastUpdate = Now;
	}
	if (BlendTime > 0.f)
	{
		const float A = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((float)((Now - BlendStart) / BlendTime), 0.f, 1.f), 2.f);
		if (A < 1.f)
		{
			Out.Location = FMath::Lerp(From.Location, Out.Location, (double)A);
			Out.Rotation = FQuat::Slerp(From.Rotation, Out.Rotation, A);
			Out.Fov = FMath::Lerp(From.Fov, Out.Fov, A);
		}
	}
	if (const AEFPPlayer* P = Mode->GetTrooper(); P && Shot == EEFPShot::Attack) StageCut(*P, Now, Out);
#if !UE_BUILD_SHIPPING
	// Dev: -EFPHandCam holds a close camera on the trooper's right hand (front right of it) the whole way: how the
	// sword sits in the fist, in every pose. -EFPHandCamFrom=x,y,z puts it elsewhere (mesh space cm: +X the
	// character's left, +Y forward, +Z up).
	{
		static const bool bHandCam = FParse::Param(FCommandLine::Get(), TEXT("EFPHandCam"));
		static const FVector HandFrom = []
		{
			FString S;
			TArray<FString> V;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPHandCamFrom="), S) && S.ParseIntoArray(V, TEXT(",")) == 3)
				return FVector(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2]));
			return FVector(-60.0, 55.0, 20.0);
		}();
		if (bHandCam)
			if (const AEFPPlayer* P = Mode->GetTrooper(); P && P->GetModel())
			{
				const USkeletalMeshComponent* M = P->GetModel();
				const FVector Hand = M->GetSocketLocation(TEXT("hand_r"));
				const FVector At = Hand + M->GetComponentQuat().RotateVector(HandFrom);
				Out = Pov(At, Hand, 40.f);
			}
	}
#endif
#if !UE_BUILD_SHIPPING
	DevCutShots(Mode->GetTrooper(), Now);
	DevKickShots(Mode->GetTrooper(), Now);
	DevShockShots(Mode->GetTrooper());
#endif
	Last = Out;
#if !UE_BUILD_SHIPPING
	// (the film's angle over the game's - after Last, so the game's own camera and its blends go on untouched under it
	// for when the film cuts back to the game's screen)
	FilmPov(*Mode, Now, Out);
	FilmFrame(Now);
#endif

#if !UE_BUILD_SHIPPING
	// (-EFPPoster: the cover picture's own camera, AEFPPosterScene)
	static const bool bPoster = FParse::Param(FCommandLine::Get(), TEXT("EFPPoster"));
	if (FVector PAt; bPoster)
	{
		FQuat PRot;
		float PFov = 45.f;
		if (AEFPPosterScene::Pov(World, PAt, PRot, PFov))
		{
			if (PCOwner && PCOwner->GetHUD()) PCOwner->GetHUD()->bShowHUD = false;
			OutVT.POV.Location = PAt;
			OutVT.POV.Rotation = PRot.Rotator();
			OutVT.POV.FOV = PFov;
			return;
		}
	}
#endif
	if (const TArray<FPhotoCam>& Cams = PhotoCams(); Cams.Num() > 0)
	{
		const FPhotoCam& C = Cams[FMath::Clamp((int32)(World->GetTimeSeconds() / PhotoEvery), 0, Cams.Num() - 1)];
		const AEFPStage* St = Mode->GetStage();
		// (-EFPPhotoRail: round the launch deck's middle instead, yaw 0 from the island side, looking at its lip)
		static const bool bOnRail = FParse::Param(FCommandLine::Get(), TEXT("EFPPhotoRail"));
		const AEFPLaunchRail* PhotoRail = bOnRail ? Mode->GetRail() : nullptr;
		FVector S = PhotoRail ? PhotoRail->GetActorTransform().TransformPosition(FVector(AEFPLaunchRail::DeckMiddleM * EFP::M, 0, 0))
			: St->GetActorLocation();
		double LookUp = PhotoRail ? 0.5 : 2.5;
		// (-EFPPhotoAt=<body's label>: round that body instead - where it first stood - looking at its middle; e.g. a
		// villain, for its brace and its death)
		static FString PhotoAt = [] { FString L; FParse::Value(FCommandLine::Get(), TEXT("EFPPhotoAt="), L); return L; }();
		static TOptional<FVector> PhotoAtWhere;
		if (!PhotoAt.IsEmpty() && !PhotoRail)
		{
			if (!PhotoAtWhere.IsSet())
				for (const AEFPDamageableBody* B : St->GetBodies())
					if (B && B->GetActorNameOrLabel() == PhotoAt) { PhotoAtWhere = B->GetActorLocation(); break; }
			if (PhotoAtWhere.IsSet()) { S = PhotoAtWhere.GetValue(); LookUp = 0.0; }
		}
		const FVector Front = PhotoRail ? Turn(PhotoRail->GetForward(), C.Yaw) : Turn(St->GetActorQuat().RotateVector(FVector(-1, 0, 0)), C.Yaw);
		Out = Pov(S + Front * (C.Dist * EFP::M) + Up * (C.Height * EFP::M), S + Up * (LookUp * EFP::M), C.Fov);
		if (PCOwner && PCOwner->GetHUD()) PCOwner->GetHUD()->bShowHUD = false;
		OutVT.POV.Location = Out.Location;
		OutVT.POV.Rotation = Out.Rotation.Rotator();
		OutVT.POV.FOV = Out.Fov;
		return;
	}

	// Shake on the output only: trauma² of a smooth noise, mostly a turn of the camera (Core/EFPTrauma.h).
	const FEFPTuning& Tu = FEFPTuning::Get();
	Trauma.Drain(Now, Tu.TraumaDecay);
	FRotator Turn;
	FVector Offset;
	Trauma.Sample(Now, Tu.ShakeMaxTurn, Tu.ShakeMaxRoll, Tu.ShakeMaxOffset * (float)EFP::M, Tu.ShakeFrequency, Turn, Offset);
	// The snap (the katana's stroke): the picture pushed SnapDir and back, half a sine. A camera turning up moves the
	// picture down, turning right moves it left.
	if (SnapDuration > 0.f && Now >= SnapStart && Now < SnapStart + SnapDuration)
	{
		const float Push = SnapDegrees * FMath::Sin(PI * (float)((Now - SnapStart) / SnapDuration));
		Turn.Pitch += SnapDir.Y * Push;
		Turn.Yaw -= SnapDir.X * Push;
	}

	OutVT.POV.Location = Out.Location + Out.Rotation.RotateVector(Offset);
	OutVT.POV.Rotation = (Out.Rotation * Turn.Quaternion()).Rotator();
	OutVT.POV.FOV = Out.Fov;
	// Frozen (a hitstop, the cut's hold): no motion blur. The renderer keeps the last running frame's view as the
	// previous one, so every frozen frame smeared by the whole camera move since.
	const bool bFrozen = World->IsPaused();
	// Flying fast in a Perfect glide (the flight vapour, AEFPPlayer::UpdateFlightVapor): the world going by smears more.
	const AEFPPlayer* Flyer = Mode->GetTrooper();
	const float SpeedBlur = Flyer && !bFrozen ? Flyer->GetVaporLevel() : 0.f;
	const bool bSpeedBlur = SpeedBlur > 0.01f;
	OutVT.POV.PostProcessSettings.bOverride_MotionBlurAmount = bFrozen || bSpeedBlur;
	OutVT.POV.PostProcessSettings.MotionBlurAmount = bFrozen ? 0.f : FMath::Lerp(0.5f, Tu.VaporBlurAmount, SpeedBlur);
	OutVT.POV.PostProcessSettings.bOverride_MotionBlurMax = bSpeedBlur;
	OutVT.POV.PostProcessSettings.MotionBlurMax = FMath::Lerp(5.f, Tu.VaporBlurMax, SpeedBlur);
	// The title's film: shallow focus on the face close-up and round the salto.
	float FocusCm = 0.f, Fstop = 4.f;
	if (const AEFPTitleScene* TS = Mode->GetTitleScene(); TS && Shot == EEFPShot::Title) TS->GetFocus(FocusCm, Fstop);
	const bool bFocus = FocusCm > 0.f;
	OutVT.POV.PostProcessSettings.bOverride_DepthOfFieldFocalDistance = bFocus;
	OutVT.POV.PostProcessSettings.bOverride_DepthOfFieldFstop = bFocus;
	OutVT.POV.PostProcessSettings.DepthOfFieldFocalDistance = FocusCm;
	OutVT.POV.PostProcessSettings.DepthOfFieldFstop = Fstop;
	OutVT.POV.PostProcessBlendWeight = bFrozen || bFocus || bSpeedBlur ? 1.f : 0.f;
}
