#include "Game/EFPTitleScene.h"
#include "Core/EFPAssets.h"
#include "Core/EFPTimeSubsystem.h"
#include "Game/EFPCharacterLights.h"
#include "Player/EFPTrooperAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Player/EFPLaunchRail.h"
#include "Train/EFPTrain.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace
{
	constexpr double M = EFP::M;

	// The flight (title clock, real s).
	constexpr float SurgeAt = 0.8f, SurgeTime = 0.8f;      // the engine yanks the train up to speed
	constexpr float SlalomStart = 3.2f, SlalomTime = 3.6f; // banked S-turns
	constexpr float DiveStart = 6.8f, DiveTime = 3.8f;     // at the sea and out again
	constexpr float LoopStart = 11.4f, LoopTime = 5.0f; // (4.2 s at 40 m/s: too tight for the cars, they stood apart)
	constexpr float FilmEnd = 18.6f;
	constexpr float FadeIn = 0.5f, FadeOut = 0.6f;
	// The shots (cuts), the train's and the passengers' by turns: approach; Grandma's tumbling pass off the deck (wide,
	// through the S-turns); RyuPerf flailing as it dives; the pull-out (low over the sea); both of them as the loop begins; the loop
	// (wide); Grandma at its top; the loop again; the flyby.
	enum class EShot : uint8 { Approach, GrandmaTumble, RyuFlail, Dive, Both, LoopA, GrandmaTop, LoopB, Flyby, Num };
	constexpr float ShotEnds[] = { 2.4f, 7.4f, 8.6f, 10.6f, 12.4f, 13.6f, 14.9f, 16.4f, FilmEnd };
	// Grandma's tumbling pass off the deck (in her wide shot: its salto leaves at clip 4.22 s, ~6.95), her drop back in
	// (in the shot of both) and her second pass (from the cut to the loop on)
	// (the pass is made to loop - it ends mid-stride as it began - so the second follows the drop's last frame at once:
	// held, that frame stood frozen in a stride, the user)
	constexpr float GrandmaTumbleAt = 2.73f, GrandmaDropAt = 10.95f, GrandmaAgainAt = GrandmaDropAt + (5.25f - 4.30f);
	constexpr float GrandmaRestAt = GrandmaAgainAt + 5.25f;
	constexpr float FlybyAt = 17.6f;
	constexpr float Step = 1.f / 240.f;
	constexpr double BackLength = 150.0 * EFP::M; // the path straight back before the start

	/** How far a clip's root has travelled by clip time At (rail frame, m), the body turned to FaceYaw. */
	FVector2D RootTravel(const UAnimSequence* Clip, float FaceYaw, float At)
	{
		if (!Clip) return FVector2D::ZeroVector;
		const FVector R = Clip->ExtractRootTrackTransform(FAnimExtractContext((double)At), nullptr).GetTranslation();
		const FVector V = FRotator(0.0, FaceYaw - 90.0, 0.0).RotateVector(FVector(R.X, R.Y, 0.0)) / EFP::M;
		return FVector2D(V.X, V.Y);
	}

	float Smooth(float A)
	{
		A = FMath::Clamp(A, 0.f, 1.f);
		return A * A * (3.f - 2.f * A);
	}

	float Span(float T, float From, float To)
	{
		return FMath::Clamp((T - From) / FMath::Max(0.001f, To - From), 0.f, 1.f);
	}

	FQuat LookAt(const FVector& From, const FVector& To, float RollDeg = 0.f)
	{
		return (To - From).Rotation().Quaternion() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(RollDeg));
	}

	/** m/s: slow at first, yanked up to speed, faster down the dive, braking hard out of it, a little up for the loop. */
	float SpeedAt(float T)
	{
		const FEFPTuning& Tu = FEFPTuning::Get();
		float S = FMath::Lerp(Tu.TitleStartSpeed, Tu.TitleTrainSpeed, Smooth(Span(T, SurgeAt, SurgeAt + SurgeTime)));
		S += (Tu.TitleDiveSpeed - Tu.TitleTrainSpeed) * Smooth(Span(T, DiveStart, DiveStart + DiveTime * 0.5f));
		S -= (Tu.TitleDiveSpeed - Tu.TitlePullSpeed) * Smooth(Span(T, DiveStart + DiveTime * 0.5f, DiveStart + DiveTime * 0.9f));
		S += (Tu.TitleLoopSpeed - Tu.TitlePullSpeed) * Smooth(Span(T, DiveStart + DiveTime, LoopStart));
		return S;
	}

	/** Turn rate (deg/s, + to the right) through the S-turns. */
	float YawRateAt(float T)
	{
		const float U = Span(T, SlalomStart, SlalomStart + SlalomTime);
		if (U <= 0.f || U >= 1.f) return 0.f;
		return FEFPTuning::Get().TitleSlalomTurn * FMath::Sin(2.f * PI * 1.5f * U) * FMath::Sin(PI * U);
	}

	/** Nose up (deg): the dive (down, held, pulled out) and the loop (a full turn up and over). */
	float PitchAt(float T)
	{
		const FEFPTuning& Tu = FEFPTuning::Get();
		const float D = Span(T, DiveStart, DiveStart + DiveTime);
		float P = 0.f;
		if (D > 0.f && D < 1.f)
			P = -Tu.TitleDiveAngle * (D < 0.2f ? Smooth(D / 0.2f) : D < 0.5f ? 1.f : 1.f - Smooth((D - 0.5f) / 0.35f));
		const float L = Span(T, LoopStart, LoopStart + LoopTime);
		if (L > 0.f && L < 1.f) P = 360.f * (L - FMath::Sin(2.f * PI * L) / (2.f * PI));
		return P;
	}
}

AEFPTitleScene::AEFPTitleScene()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Film"));
}

float AEFPTitleScene::Length()
{
	return FilmEnd;
}

FQuat AEFPTitleScene::Level(const FQuat& Q)
{
	FVector F = Q.GetForwardVector();
	F.Z = 0.0;
	if (F.SizeSquared() < 1e-4)
	{
		F = Q.GetUpVector() * (Q.GetForwardVector().Z > 0.0 ? -1.0 : 1.0); // (straight up or down in the loop)
		F.Z = 0.0;
	}
	return FRotationMatrix::MakeFromXZ(F.GetSafeNormal(), FVector::UpVector).ToQuat();
}

void AEFPTitleScene::BuildPath()
{
	// Heading (yaw, from the turn rate), pitch (the dive, the loop) and the bank a turn at that speed calls for, in fixed
	// steps; then the whole path lifted or lowered so the skim out of the dive runs TitleSkimHeight m over the sea.
	const FEFPTuning& T = FEFPTuning::Get();
	Path.Reset();
	const int32 Steps = FMath::CeilToInt(FilmEnd / Step) + 1;
	TArray<FSample> Fwd;
	Fwd.Reserve(Steps);
	FSample F;
	F.Pos = Island + FVector(-T.TitleStartBack, T.TitleStartSide, T.TrainAltitude) * M;
	float Yaw = 0.f;
	for (int32 I = 0; I < Steps; I++)
	{
		const float Time = I * Step;
		const float Speed = SpeedAt(Time);
		const float Turn = YawRateAt(Time);
		const float Bank = FMath::RadiansToDegrees(FMath::Atan(Speed * FMath::DegreesToRadians(Turn) / 9.8f));
		F.Time = Time;
		F.Speed = Speed;
		F.Q = FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)) * FQuat(FVector::RightVector, -FMath::DegreesToRadians(PitchAt(Time)))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Bank));
		Fwd.Add(F);
		// on to the next step
		F.Pos += F.Q.GetForwardVector() * (Speed * M * Step);
		F.S += Speed * M * Step;
		Yaw += Turn * Step;
	}
	// the height: the lowest point between the dive and the loop's top at TitleSkimHeight m over the sea (the island's height)
	double Low = TNumericLimits<double>::Max();
	for (const FSample& X : Fwd)
		if (X.Time > DiveStart && X.Time < LoopStart + LoopTime * 0.25f) Low = FMath::Min(Low, X.Pos.Z);
	const double Lift = Island.Z + T.TitleSkimHeight * M - Low;
	// straight back before the start, for the cars behind the engine
	const FSample& First = Fwd[0];
	const int32 Back = FMath::CeilToInt(BackLength / (First.Speed * M * Step));
	for (int32 I = Back; I > 0; I--)
	{
		FSample B = First;
		B.S = -I * First.Speed * M * Step;
		B.Pos = First.Pos + First.Q.GetForwardVector() * B.S;
		B.Time = -I * Step;
		Path.Add(B);
	}
	PathStart = Path.Num();
	Path.Append(Fwd);
	for (FSample& X : Path) X.Pos.Z += Lift;
}

AEFPTitleScene::FSample AEFPTitleScene::AtTime(float T) const
{
	const float F = FMath::Clamp(T, 0.f, FilmEnd) / Step;
	const int32 I = FMath::Clamp(PathStart + FMath::FloorToInt(F), 0, Path.Num() - 2);
	const float A = FMath::Clamp(F - FMath::FloorToFloat(F), 0.f, 1.f);
	FSample R = Path[I];
	const FSample& N = Path[I + 1];
	R.Time = T;
	R.S = FMath::Lerp(R.S, N.S, (double)A);
	R.Pos = FMath::Lerp(R.Pos, N.Pos, (double)A);
	R.Q = FQuat::Slerp(R.Q, N.Q, A);
	R.Speed = FMath::Lerp(R.Speed, N.Speed, A);
	return R;
}

AEFPTitleScene::FSample AEFPTitleScene::AtDistance(double S) const
{
	// (binary search: the path's distance only grows)
	int32 Lo = 0, Hi = Path.Num() - 1;
	if (S <= Path[Lo].S) return Path[Lo];
	if (S >= Path[Hi].S) return Path[Hi];
	while (Hi - Lo > 1)
	{
		const int32 Mid = (Lo + Hi) / 2;
		if (Path[Mid].S <= S) Lo = Mid;
		else Hi = Mid;
	}
	const double A = (S - Path[Lo].S) / FMath::Max(1e-6, Path[Hi].S - Path[Lo].S);
	FSample R = Path[Lo];
	R.S = S;
	R.Pos = FMath::Lerp(Path[Lo].Pos, Path[Hi].Pos, A);
	R.Q = FQuat::Slerp(Path[Lo].Q, Path[Hi].Q, (float)A);
	return R;
}

void AEFPTitleScene::Build(AEFPTrain* InTrain, AEFPLaunchRail* InRail, const FVector& IslandCentre)
{
	Train = InTrain;
	Rail = InRail;
	Island = IslandCentre;
	BuildPath();
	// The train running: a loop of its own (/Game/EFP/Audio/SW_TrainRunning, Tools/Audio/make_train_running.py), the
	// only sound in the film; quicker and higher the faster it goes.
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/EFP/Audio/SW_TrainRunning.SW_TrainRunning")))
	{
		Running = NewObject<UAudioComponent>(this, TEXT("Running"));
		Running->SetupAttachment(RootComponent);
		Running->bAutoActivate = false;
		Running->bAllowSpatialization = false;
		Running->SetSound(Sound);
		Running->RegisterComponent();
	}
	// The passengers (rail frame, m: X down the deck toward the lip, Y the train's right). Grandma (the user; no walking):
	// stands at her ease, throws a tumbling pass back down the deck (AS_Title_Backflips) timed so its last salto pushes
	// off right at the deck's back end - she leaps off the train and is gone; later drops in out of nowhere with that
	// salto, lands, and throws the whole pass again up the deck (through the loop, upside down at its top).
	using EKind = FSegment::EKind;
	const float Back = -AEFPLaunchRail::BehindStartM + 0.25f;
	AddPassenger(TEXT("Grandma"), {
		{ 0.0f, TEXT("M_Idle_Anim"), 1.f, {}, {}, 180.f, 0.f, EKind::Move, 0.f, 0.f, 0.f, true },
		{ GrandmaTumbleAt, TEXT("AS_Title_Backflips"), 1.f, {}, { Back, -0.9 }, 180.f, 0.f, EKind::Tumble, 0.f, 4.22f },
		{ GrandmaTumbleAt + 4.9f, nullptr, 1.f, {}, {}, 0.f, 0.f, EKind::Gone },
		{ GrandmaDropAt, TEXT("AS_Title_Backflips"), 1.f, { 4.6, -0.9 }, { 4.6, -0.9 }, 0.f, 0.f, EKind::Drop, 4.30f, 4.87f, 5.f },
		{ GrandmaAgainAt, TEXT("AS_Title_Backflips"), 1.f, {}, {}, 0.f, 0.f, EKind::Tumble, 0.f, 0.f, 0.f, true },
		{ GrandmaRestAt, TEXT("M_Idle_Anim"), 1.f, {}, {}, 0.f, 0.f, EKind::Move, 0.f, 0.f, 0.f, true },
	});
	// RyuPerf, flustered: hurrying this way and that, thrown by the engine's yank and the dive (arms windmilling: an
	// airborne clip played standing, lowered), crouched and clinging through the turns and the loop.
	AddPassenger(TEXT("RyuPerf"), {
		{ 0.0f, TEXT("Walk_InPlace_Anim"), 1.55f, { 10.0, 0.9 }, { 8.8, 1.1 } },
		{ 0.8f, TEXT("Fall_Loop_B_Anim"), 1.3f, { 8.8, 1.1 }, { 8.8, 1.1 }, 180.f, -0.2f },
		{ 1.7f, TEXT("Quick_Land_Recov_Anim"), 0.6f, { 8.8, 1.1 }, { 8.8, 1.1 }, 180.f },
		{ 2.3f, TEXT("Walk_InPlace_Anim"), 1.6f, { 8.8, 1.1 }, { 6.0, 0.8 } },
		{ 3.6f, TEXT("Grind_Rail_Anim"), 1.f, { 6.0, 0.8 }, { 6.0, 0.8 }, 160.f },
		{ 6.6f, TEXT("Fall_Loop_B_Anim"), 1.4f, { 6.0, 0.8 }, { 6.0, 0.8 }, 160.f, -0.2f },
		{ 8.6f, TEXT("Quick_Land_Recov_Anim"), 0.5f, { 6.0, 0.8 }, { 6.0, 0.8 }, 160.f },
		{ 9.1f, TEXT("Walk_InPlace_Anim"), 1.7f, { 6.0, 0.8 }, { 5.6, 1.2 } },
		{ 9.8f, TEXT("Grind_Rail_Anim"), 1.f, { 5.6, 1.2 }, { 5.6, 1.2 }, 200.f },
		{ 16.6f, TEXT("Fall_Loop_B_Anim"), 1.2f, { 5.6, 1.2 }, { 5.6, 1.2 }, 180.f, -0.2f },
	});
	Restart();
}

void AEFPTitleScene::Restart()
{
	const UWorld* W = GetWorld();
	LastReal = W ? W->GetRealTimeSeconds() : 0.0;
	Clock = 0.f;
	Shot = -1;
	for (int32 I = 0; I < 3; I++) Slack[I] = SlackRate[I] = 0.f;
	for (FPassenger& P : Passengers) P.Current = -1;
	if (Train)
	{
		Train->SetScripted(true);
		// the deck rides the flatcars (they move on their own now)
		if (Rail && Rail->GetAttachParentActor() == Train)
			Rail->AttachToComponent(Train->GetCarPivot(2), FAttachmentTransformRules::KeepWorldTransform);
	}
	PlaceCars(0.f);
	if (Running && !Running->IsPlaying()) Running->Play();

	const FEFPTuning& T = FEFPTuning::Get();
	{
		// hung off its right a little under, where it will be TitleApproachPassAt s in
		const FSample A = AtTime(T.TitleApproachPassAt);
		const FQuat L = Level(A.Q);
		ApproachCam = A.Pos + L.GetRightVector() * (T.TitleApproachSide * M) + FVector(0.0, 0.0, T.TitleApproachUp * M);
	}
	{
		// low over the sea off the right of where it pulls out of the dive, a little ahead
		FSample Low = AtTime(DiveStart);
		for (float Time = DiveStart; Time < LoopStart; Time += 0.05f)
			if (const FSample X = AtTime(Time); X.Pos.Z < Low.Pos.Z) Low = X;
		const FQuat L = Level(Low.Q);
		DiveCam = Low.Pos + L.GetRightVector() * (T.TitleDiveCamSide * M) + L.GetForwardVector() * (25.0 * M);
		DiveCam.Z = Island.Z + T.TitleDiveCamUp * M;
	}
	{
		// off the loop's side, low over the sea: the whole loop in the picture
		const FSample Bottom = AtTime(LoopStart);
		const FSample Top = AtTime(LoopStart + LoopTime * 0.5f);
		LoopCentre = (Bottom.Pos + Top.Pos) * 0.5;
		const FQuat L = Level(Bottom.Q);
		LoopCam = LoopCentre + L.GetRightVector() * (T.TitleLoopCamSide * M) - L.GetForwardVector() * (20.0 * M);
		LoopCam.Z = FMath::Max(Bottom.Pos.Z - 2.0 * M, Island.Z + 3.0 * M);
	}
	{
		// just under its path, a little to the side: it rushes overhead
		const FSample Over = AtTime(FlybyAt);
		FlybyCam = Over.Pos + Level(Over.Q).GetRightVector() * (6.0 * M) - FVector(0.0, 0.0, T.TitleFlybyUnder * M);
	}
}

void AEFPTitleScene::EndPlay(const EEndPlayReason::Type Reason)
{
	// back on its circle for the game, the deck on the train again
	if (Train)
	{
		Train->SetScripted(false);
		if (Rail) Rail->AttachToActor(Train, FAttachmentTransformRules::KeepWorldTransform);
	}
	if (Running) Running->Stop();
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this)) Time->ResetAll();
	Super::EndPlay(Reason);
}

void AEFPTitleScene::PlaceCars(float Dt)
{
	if (!Train || Path.Num() < 2) return;
	const FEFPTuning& T = FEFPTuning::Get();
	const FSample Engine = AtTime(Clock);
	// The couplers' slack, driven by how hard the engine speeds up or slows down (cm/s²): a spring that stretches when
	// it pulls, closes up when it brakes, and rings; it knocks against the buffers (closed up) and bounces back.
	const float Accel = (SpeedAt(Clock + 0.02f) - SpeedAt(Clock - 0.02f)) / 0.04f * (float)M;
	const float K = FMath::Square(2.f * PI * T.TitleCouplerHz), C = 2.f * T.TitleCouplerDamping * FMath::Sqrt(K);
	constexpr int32 Sub = 4;
	for (int32 Car = 1; Car < AEFPTrain::NumCars; Car++)
		for (int32 I = 0; I < Sub; I++)
		{
			const float H = Dt / Sub;
			const float Push = T.TitleCouplerGain * Accel * (Car == 2 ? 1.3f : 1.f);
			SlackRate[Car] += (Push - K * Slack[Car] - C * SlackRate[Car]) * H;
			Slack[Car] += SlackRate[Car] * H;
			if (Slack[Car] > T.TitleCouplerStretch) { Slack[Car] = T.TitleCouplerStretch; SlackRate[Car] = FMath::Min(SlackRate[Car], 0.f); }
			if (Slack[Car] < -T.TitleCouplerClose) { Slack[Car] = -T.TitleCouplerClose; SlackRate[Car] = -0.5f * SlackRate[Car]; }
		}
	// The engine where the clock has it; each car's two ends on the path, its front where the one in front ends (and the
	// slack), the car a straight chord between them - so the couplers stay together round the loop (set by its middle
	// on the path, the cars stood apart there).
	double Front0, Back0;
	AEFPTrain::CarSpan(0, Front0, Back0);
	double FrontS = Engine.S + (Front0 - AEFPTrain::CarRest(0).X);
	for (int32 Car = 0; Car < AEFPTrain::NumCars; Car++)
	{
		double Front, Back;
		AEFPTrain::CarSpan(Car, Front, Back);
		if (Car > 0) FrontS -= Slack[Car];
		const FSample A = AtDistance(FrontS), B = AtDistance(FrontS - (Front - Back));
		const FVector X = (A.Pos - B.Pos).GetSafeNormal();
		const FVector Up = (A.Q.GetUpVector() + B.Q.GetUpVector()).GetSafeNormal();
		const FQuat Q = FRotationMatrix::MakeFromXZ(X.IsNearlyZero() ? A.Q.GetForwardVector() : X, Up).ToQuat();
		// the pivot (the car's middle) on the chord
		const FVector Pivot = (A.Pos + B.Pos) * 0.5 + Q.RotateVector(FVector(AEFPTrain::CarRest(Car).X - (Front + Back) * 0.5, 0.0, 0.0));
		if (Car == 0) Train->SetScriptedPose(FTransform(Q, Pivot - Q.RotateVector(AEFPTrain::CarRest(0))));
		else Train->SetCarPose(Car, FTransform(Q, Pivot));
		FrontS -= Front - Back;
	}
}

FVector AEFPTitleScene::CarWorld(int32 Car) const
{
	const USceneComponent* P = Train ? Train->GetCarPivot(Car) : nullptr;
	return P ? P->GetComponentLocation() : GetActorLocation();
}

void AEFPTitleScene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* W = GetWorld();
	if (!W) return;
	// The film's clock: real time, but a hitch (loading, a screenshot) doesn't skip any of it.
	const double RealNow = W->GetRealTimeSeconds();
	const float Dt = (float)FMath::Clamp(RealNow - LastReal, 0.0, 0.05);
	LastReal = RealNow;
	Clock += Dt;
	for (FPassenger& P : Passengers) P.Blink.Tick(P.Mesh, Dt);
	if (Clock >= FilmEnd)
	{
		Restart();
		return;
	}
#if !UE_BUILD_SHIPPING
	// Dev: -EFPTitleShots=1,4.5,... screenshots (EFPTitle_NN.png) at those film seconds, first run only;
	// -EFPTitleShotsQuit quits after the last.
	{
		static TArray<float> Shots = []
		{
			TArray<float> L;
			FString S;
			TArray<FString> Parts;
			if (FParse::Value(FCommandLine::Get(), TEXT("EFPTitleShots="), S, false)) S.ParseIntoArray(Parts, TEXT(","));
			for (const FString& P : Parts) L.Add(FCString::Atof(*P));
			return L;
		}();
		static int32 Taken = 0;
		if (Shots.Num() > 0 && Clock >= Shots[0])
		{
			UE_LOG(LogTemp, Display, TEXT("EFP title shot %d at %.2f s (shot %d, engine %.1f m over the sea, slack %.0f / %.0f cm)"), Taken,
				Shots[0], Shot, (CarWorld(0).Z - Island.Z) / M, Slack[1], Slack[2]);
			Shots.RemoveAt(0);
			static const FString Res = [] { FString R = TEXT("1280x720"); FParse::Value(FCommandLine::Get(), TEXT("EFPShotRes="), R); return R; }();
			if (APlayerController* PC = W->GetFirstPlayerController())
				PC->ConsoleCommand(FString::Printf(TEXT("HighResShot %s filename=EFPTitle_%02d"), *Res, Taken));
			Taken++;
			if (Shots.Num() == 0 && FParse::Param(FCommandLine::Get(), TEXT("EFPTitleShotsQuit")))
			{
				FTimerHandle H;
				GetWorld()->GetTimerManager().SetTimer(H, []() { FGenericPlatformMisc::RequestExit(false); }, 2.f, true);
			}
		}
	}
#endif
	Shot = 0;
	while (Shot < (int32)EShot::Num - 1 && Clock >= ShotEnds[Shot]) Shot++;
	PlaceCars(Dt);
	PosePassengers();
#if !UE_BUILD_SHIPPING
	// Dev: -EFPSoundLog also lists, once a second, every audio component playing (with EFPSound's own log of one-shots).
	if (FMath::FloorToInt(Clock) != FMath::FloorToInt(Clock - Dt) && FParse::Param(FCommandLine::Get(), TEXT("EFPSoundLog")))
	{
		UE_LOG(LogTemp, Display, TEXT("EFP audio waves at %.1f:"), Clock);
		if (GEngine) GEngine->Exec(GetWorld(), TEXT("au.Debug.ListWaves"));
	}
	if (FMath::FloorToInt(Clock) != FMath::FloorToInt(Clock - Dt) && FParse::Param(FCommandLine::Get(), TEXT("EFPSoundLog")))
		for (TObjectIterator<UAudioComponent> It; It; ++It)
			if (It->GetWorld() == W && It->IsActive())
				UE_LOG(LogTemp, Display, TEXT("EFP audio at %.1f: %s on %s (%s)"), Clock, It->Sound ? *It->Sound->GetName() : TEXT("-"),
					It->GetOwner() ? *It->GetOwner()->GetName() : TEXT("-"), *It->GetName());
#endif
	if (Running)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const float Speed = AtTime(Clock).Speed;
		Running->SetVolumeMultiplier(T.TitleRunningVolume * (1.f - GetFade()));
		Running->SetPitchMultiplier(FMath::GetMappedRangeValueClamped(FVector2f(T.TitleStartSpeed, T.TitleDiveSpeed), FVector2f(0.8f, 1.25f), Speed));
	}
}

float AEFPTitleScene::GetFade() const
{
	if (Clock < FadeIn) return 1.f - Smooth(Clock / FadeIn);
	if (Clock > FilmEnd - FadeOut) return Smooth((Clock - (FilmEnd - FadeOut)) / FadeOut);
	return 0.f;
}

void AEFPTitleScene::GetCamera(FVector& OutLocation, FQuat& OutRotation, float& OutFov) const
{
	const FEFPTuning& T = FEFPTuning::Get();
	const FVector Middle = CarWorld(1); // (the tender: the train's middle)
	const float U = Smooth(Span(Clock, Shot > 0 ? ShotEnds[Shot - 1] : 0.f, ShotEnds[FMath::Max(0, Shot)]));
	switch ((EShot)FMath::Max(0, Shot))
	{
	case EShot::Approach:
		// Still in the sky off its right, a little under: it comes on slow, the engine yanks the cars, and it sweeps past.
		OutLocation = ApproachCam;
		OutRotation = LookAt(OutLocation, Middle, FMath::Lerp(8.f, 3.f, U));
		OutFov = FMath::Lerp(40.f, 32.f, U);
		return;
	case EShot::GrandmaTumble:
	{
		// Wide from off the deck's left side, travelling with her: Grandma throws her tumbling pass down the deck, the
		// camera settling short of the back end so the last salto leaps off it into the open; the deck banking through
		// the S-turns, RyuPerf beyond her.
		const FVector Her = Rail ? Rail->GetActorTransform().InverseTransformPosition(PassengerPoint(0, 0.0)) / M : FVector::ZeroVector;
		const double X = FMath::Max(Her.X + 0.8, (double)T.TitleTumbleStopX);
		OutLocation = Deck(X, -T.TitleTumbleCamSide, 2.0);
		OutRotation = LookAt(OutLocation, Deck(X, 0.0, 0.9));
		OutFov = 58.f;
		return;
	}
	case EShot::RyuFlail:
	{
		// On the deck, low, hand-held: RyuPerf thrown about as the nose goes down.
		const FVector Him = Rail ? Rail->GetActorTransform().InverseTransformPosition(PassengerPoint(1, 0.0)) / M : FVector::ZeroVector;
		OutLocation = Deck(Him.X - 2.2, Him.Y + 2.4, Him.Z + 0.9);
		const float Shake = T.TitleHandheld;
		const FRotator Jitter(Shake * FMath::PerlinNoise1D(Clock * 3.1f), Shake * FMath::PerlinNoise1D(Clock * 2.7f + 11.f), Shake * FMath::PerlinNoise1D(Clock * 2.3f + 23.f));
		OutRotation = LookAt(OutLocation, PassengerPoint(1, 1.0), 6.f) * Jitter.Quaternion();
		OutFov = 46.f;
		return;
	}
	case EShot::Dive:
		// Still and low over the sea: it dives at the water and pulls out past the camera.
		OutLocation = DiveCam;
		OutRotation = LookAt(OutLocation, Middle, -4.f);
		OutFov = 46.f;
		return;
	case EShot::Both:
	{
		// From the deck's back end: RyuPerf crouched and clinging, the engine ahead pulling up into the loop - and Grandma
		// dropping in out of nowhere with a salto, landing, and standing there at her ease.
		// (looking at a fixed spot between them: Grandma drops in from above the picture)
		OutLocation = Deck(-0.6, 0.3, 1.8);
		OutRotation = LookAt(OutLocation, Deck(5.0, 0.1, 1.0));
		OutFov = 52.f;
		return;
	}
	case EShot::GrandmaTop:
	{
		// At the top of the loop, Grandma's handsprings go on upside down, the sea overhead; from the deck's side.
		const FVector Her = Rail ? Rail->GetActorTransform().InverseTransformPosition(PassengerPoint(0, 0.0)) / M : FVector::ZeroVector;
		OutLocation = Deck(Her.X + 0.6, -4.2, Her.Z + 1.3);
		OutRotation = LookAt(OutLocation, PassengerPoint(0, 0.9));
		OutFov = 50.f;
		return;
	}
	case EShot::LoopA:
	case EShot::LoopB:
		// The loop off the water, wide and still from its side, following the train a little.
		OutLocation = LoopCam;
		OutRotation = LookAt(OutLocation, FMath::Lerp(LoopCentre, Middle, 0.7), 3.f);
		OutFov = 40.f;
		return;
	default:
		// Just under its path: it rushes overhead.
		OutLocation = FlybyCam;
		OutRotation = LookAt(OutLocation, CarWorld(0), -6.f);
		OutFov = 62.f;
		return;
	}
}

FVector AEFPTitleScene::Deck(double X, double Y, double Z) const
{
	return Rail ? Rail->GetActorTransform().TransformPosition(FVector(X, Y, Z) * M) : GetActorLocation();
}

FVector AEFPTitleScene::PassengerPoint(int32 Index, double Up) const
{
	if (!Passengers.IsValidIndex(Index) || !Passengers[Index].Mesh) return GetActorLocation();
	const USkeletalMeshComponent* B = Passengers[Index].Mesh;
	return B->GetComponentLocation() + B->GetUpVector() * (Up * M);
}

void AEFPTitleScene::AddPassenger(const TCHAR* Id, TArray<FSegment>&& Segments)
{
	const int32 Char = EFPAssets::FindCharacter(Id);
	if (Char == INDEX_NONE || !Rail) return;
	USkeletalMeshComponent* B = NewObject<USkeletalMeshComponent>(this, *FString::Printf(TEXT("Passenger_%s"), Id));
	B->SetupAttachment(Rail->GetRootComponent());
	B->SetSkeletalMeshAsset(EFPAssets::CharacterMesh(Char));
	B->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	B->SetAnimInstanceClass(UEFPTrooperAnimInstance::StaticClass());
	B->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	B->bEnableUpdateRateOptimizations = false;
	// as the playable characters: out of the anime look, in their own lights
	B->SetRenderCustomDepth(true);
	B->SetCustomDepthStencilValue(EFP::CharacterStencil | EFP::PlayerStencil);
	AEFPCharacterLights::Receive(B);
	B->RegisterComponent();
	PassengerMeshes.Add(B);
	FPassenger& P = Passengers.AddDefaulted_GetRef();
	P.Mesh = B;
	P.Character = Char;
	P.Segments = MoveTemp(Segments);
	// Where each tumble starts: a take-off one so that its push-off comes at To; a chained one where the one before left
	// off; a chained stand where the tumble after it starts.
	using EKind = FSegment::EKind;
	TArray<FSegment>& S = P.Segments;
	for (int32 I = 0; I < S.Num(); I++)
	{
		FSegment& G = S[I];
		const UAnimSequence* Clip = G.Clip ? EFPAssets::CharacterAnim(Char, G.Clip) : nullptr;
		if (G.Kind == EKind::Tumble && G.LandClip > 0.f)
			G.From = G.To + RootTravel(Clip, G.FaceYaw, G.ClipFrom) - RootTravel(Clip, G.FaceYaw, G.LandClip);
		else if (G.bChain && I > 0 && S[I - 1].Kind == EKind::Drop)
		{
			const FSegment& D = S[I - 1];
			const UAnimSequence* DClip = EFPAssets::CharacterAnim(Char, D.Clip);
			const float End = FMath::Min(D.ClipFrom + (G.Start - D.Start), DClip ? DClip->GetPlayLength() : 0.f);
			G.From = G.To = D.To + RootTravel(DClip, D.FaceYaw, End) - RootTravel(DClip, D.FaceYaw, D.LandClip);
		}
		else if (G.bChain && G.Kind == EKind::Move && I > 0 && S[I - 1].Kind == EKind::Tumble && S[I - 1].LandClip <= 0.f)
		{
			// standing where a tumbling pass came to its end
			const FSegment& Tb = S[I - 1];
			const UAnimSequence* TClip = EFPAssets::CharacterAnim(Char, Tb.Clip);
			const float End = FMath::Min(Tb.ClipFrom + (G.Start - Tb.Start), TClip ? TClip->GetPlayLength() : 0.f);
			G.From = G.To = Tb.From + RootTravel(TClip, Tb.FaceYaw, End) - RootTravel(TClip, Tb.FaceYaw, Tb.ClipFrom);
		}
	}
	for (int32 I = S.Num() - 2; I >= 0; I--)
		if (S[I].bChain && S[I].Kind == EKind::Move && !(I > 0 && S[I - 1].Kind == EKind::Tumble)) S[I].From = S[I].To = S[I + 1].From;
}

void AEFPTitleScene::PosePassengers()
{
	using EKind = FSegment::EKind;
	for (FPassenger& P : Passengers)
	{
		if (!P.Mesh || P.Segments.Num() == 0) continue;
		int32 I = 0;
		while (I + 1 < P.Segments.Num() && Clock >= P.Segments[I + 1].Start) I++;
		const FSegment& G = P.Segments[I];
		UAnimSequence* Clip = G.Clip ? EFPAssets::CharacterAnim(P.Character, G.Clip) : nullptr;
		UEFPTrooperAnimInstance* A = Cast<UEFPTrooperAnimInstance>(P.Mesh->GetAnimInstance());
		const bool bByHand = G.Kind == EKind::Tumble || G.Kind == EKind::Drop; // (the clip's time set here, rate 0)
		if (I != P.Current)
		{
			P.Current = I;
			if (A && Clip) A->Play(Clip, !bByHand, Clock < 0.05f ? 0.f : (bByHand ? 0.1f : 0.2f), bByHand ? 0.f : G.Rate, false, bByHand);
		}
		P.Mesh->SetVisibility(G.Kind != EKind::Gone);
		if (G.Kind == EKind::Gone) continue;
		// (the mesh faces its +Y: turned to a yaw that is less 90°)
		auto Place = [&P](const FVector2D& At, double Z, float Yaw)
		{
			P.Mesh->SetRelativeLocationAndRotation(FVector(At.X, At.Y, Z) * M, FRotator(0.0, Yaw - 90.0, 0.0));
		};
		if (bByHand && Clip)
		{
			// the clip's root travel (its mesh +Y, turned to FaceYaw) carries it on the deck
			const float C = FMath::Min(G.ClipFrom + (Clock - G.Start), Clip->GetPlayLength());
			if (A) A->SetTime(Clip, C);
			const FRotator Turn(0.0, G.FaceYaw - 90.0, 0.0);
			auto Travel = [&](float At)
			{
				const FVector R = Clip->ExtractRootTrackTransform(FAnimExtractContext((double)At), nullptr).GetTranslation();
				const FVector V = Turn.RotateVector(FVector(R.X, R.Y, 0.0)) / M;
				return FVector2D(V.X, V.Y);
			};
			if (G.Kind == EKind::Tumble)
			{
				const FVector2D At = G.From + Travel(C) - Travel(G.ClipFrom);
				if (G.LandClip > 0.f && C > G.LandClip)
				{
					// off the deck's end with the salto: up a little, then falling away
					const float Tau = C - G.LandClip;
					Place(At, AEFPLaunchRail::ProfileM((float)G.To.X) + FEFPTuning::Get().TitleLeapLift * Tau - 4.9 * Tau * Tau, G.FaceYaw);
				}
				else Place(At, AEFPLaunchRail::ProfileM((float)FMath::Max(At.X, -(double)AEFPLaunchRail::BehindStartM)), G.FaceYaw);
			}
			else
			{
				// falling in from above to land at To as the clip comes down (at LandClip), then on with the clip
				const FVector2D At = G.To + Travel(C) - Travel(G.LandClip);
				const float Tau = C - G.ClipFrom, Land = FMath::Max(0.05f, G.LandClip - G.ClipFrom);
				const double Down = (G.DropHeight - 4.9 * Land * Land) / Land; // the speed it comes in at (m/s)
				const double Z = Tau < Land ? G.DropHeight - Down * Tau - 4.9 * Tau * Tau : 0.0;
				Place(At, AEFPLaunchRail::ProfileM((float)At.X) + FMath::Max(0.0, Z), G.FaceYaw);
			}
			continue;
		}
		const float End = I + 1 < P.Segments.Num() ? P.Segments[I + 1].Start : FilmEnd;
		const FVector2D At = FMath::Lerp(G.From, G.To, (double)Span(Clock, G.Start, End));
		const FVector2D Way = G.To - G.From;
		Place(At, AEFPLaunchRail::ProfileM((float)At.X) + G.ZOffset, Way.SizeSquared() > 1e-4 ? FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)) : G.FaceYaw);
	}
}
