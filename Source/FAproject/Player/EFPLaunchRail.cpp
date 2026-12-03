#include "Player/EFPLaunchRail.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Train/EFPTrain.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr int32 CurvePieces = 12; // 1 m chords

	/** A point on the deck top at S (m along) and Y (m across), H (m) out along the top's normal: rail-local cm. */
	FVector OnDeck(double S, double Y, double H)
	{
		const double Th = FMath::Atan((double)AEFPLaunchRail::SlopeAt((float)S));
		return FVector((S - FMath::Sin(Th) * H) * EFP::M, Y * EFP::M, (AEFPLaunchRail::ProfileM((float)S) + FMath::Cos(Th) * H) * EFP::M);
	}

	/** The deck top's tilt at S (deg, nose up). */
	double TiltDeg(double S)
	{
		return FMath::RadiansToDegrees(FMath::Atan((double)AEFPLaunchRail::SlopeAt((float)S)));
	}

	/** A flat plate lying on the deck top at S, Y (m): Along x Across x Thick (m), turned YawDeg on the deck, its
	 *  underside Lift (m) clear of the top. */
	FTransform Plate(double S, double Y, double Along, double Across, double Thick, double Lift = 0.006, double YawDeg = 0.0)
	{
		const FQuat Q = FRotator(TiltDeg(S), 0.0, 0.0).Quaternion() * FQuat(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
		return FTransform(Q, OnDeck(S, Y, Lift + Thick * 0.5), FVector(Along, Across, Thick));
	}

	/** A bar from A to B (rail-local cm), Wide x Deep (m) across it. */
	FTransform Bar(const FVector& A, const FVector& B, double Wide, double Deep)
	{
		const FVector D = B - A;
		return FTransform(D.Rotation(), (A + B) * 0.5, FVector(D.Size() / EFP::M, Wide, Deep));
	}

	// Curve height over the ski jump: y(u) = A u² + B u³, flat where it starts (y' = 0) and leaving the lip at
	// tan(TakeoffDeg) with the rise of LipRiseM over 12 m.
	void CurveCoefficients(double& A, double& B)
	{
		const double L = AEFPLaunchRail::CurveLengthM, H = AEFPLaunchRail::LipRiseM;
		const double S = FMath::Tan(FMath::DegreesToRadians((double)AEFPLaunchRail::TakeoffDeg));
		// A L² + B L³ = H;  2 A L + 3 B L² = S
		B = (S * L - 2.0 * H) / (L * L * L);
		A = (H - B * L * L * L) / (L * L);
	}
}

float AEFPLaunchRail::ProfileM(float S)
{
	if (S <= FlatLengthM) return 0.f;
	double A, B;
	CurveCoefficients(A, B);
	const double U = FMath::Min((double)S - FlatLengthM, (double)CurveLengthM);
	return (float)(A * U * U + B * U * U * U);
}

float AEFPLaunchRail::SlopeAt(float S)
{
	if (S <= FlatLengthM) return 0.f;
	double A, B;
	CurveCoefficients(A, B);
	const double U = FMath::Min((double)S - FlatLengthM, (double)CurveLengthM);
	return (float)(2.0 * A * U + 3.0 * B * U * U);
}

AEFPLaunchRail::AEFPLaunchRail()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("PadStart"));
	TurnMotor = CreateDefaultSubobject<UAudioComponent>(TEXT("TurnMotor"));
	TurnMotor->SetupAttachment(RootComponent);
	TurnMotor->bAutoActivate = false;
	TurnMotor->bAllowSpatialization = false;

	auto MakePiece = [this](const TCHAR* Name, double StartS, double EndS)
	{
		const double Z0 = ProfileM(StartS), Z1 = ProfileM(EndS);
		const FVector P0(StartS * EFP::M, 0, Z0 * EFP::M), P1(EndS * EFP::M, 0, Z1 * EFP::M);
		const FVector Along = (P1 - P0).GetSafeNormal();
		const FVector Normal(-Along.Z, 0, Along.X); // rail-top normal in the X-Z plane
		const double Len = (P1 - P0).Size() + 2.0; // 2 cm overlap so no seam opens between chords
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(EFPAssets::Cube());
		C->SetRelativeLocation((P0 + P1) * 0.5 - Normal * (ThicknessM * 0.5 * EFP::M));
		C->SetRelativeRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(Along.Z, Along.X)), 0, 0));
		C->SetRelativeScale3D(FVector(Len / EFP::M, WidthM, ThicknessM));
		EFPCollision::SetupGround(C);
		Pieces.Add(C);
	};

	MakePiece(TEXT("Flat"), -BehindStartM, FlatLengthM);
	for (int32 i = 0; i < CurvePieces; i++)
	{
		const double S0 = FlatLengthM + CurveLengthM * i / CurvePieces;
		const double S1 = FlatLengthM + CurveLengthM * (i + 1) / CurvePieces;
		MakePiece(*FString::Printf(TEXT("Jump_%02d"), i), S0, S1);
	}
}

void AEFPLaunchRail::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const FLinearColor Steel(0.32f, 0.34f, 0.38f);
	for (UStaticMeshComponent* C : Pieces) EFPAssets::Tint(C, Steel);
}

void AEFPLaunchRail::BeginPlay()
{
	Super::BeginPlay();
	BuildDressing();
	TurnMotor->SetSound(LoadObject<USoundBase>(nullptr, TEXT("/Game/EFP/Audio/SW_DeckTurn.SW_DeckTurn")));
	TurnStartSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/EFP/Audio/SW_DeckTurnStart.SW_DeckTurnStart"));
	TurnStopSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/EFP/Audio/SW_DeckTurnStop.SW_DeckTurnStop"));
}

UInstancedStaticMeshComponent* AEFPLaunchRail::AddGroup(UStaticMesh* Mesh, const FLinearColor& Color, bool bShadow)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(bShadow);
	C->RegisterComponent();
	if (Color.A > 0.f) EFPAssets::Tint(C, Color);
	return C;
}

void AEFPLaunchRail::BuildDressing()
{
	// Palette: the locomotive's dark steel for the structure, the stages' gold-and-black tape (EFPBlock::AddKeyBand)
	// for the edges and the lip, runway white for the markings.
	const FLinearColor Dark(0.07f, 0.075f, 0.09f), Gold(0.78f, 0.47f, 0.1f), Black(0.015f, 0.015f, 0.015f);
	const FLinearColor Seam(0.05f, 0.055f, 0.065f), White(0.86f, 0.86f, 0.82f), Red(0.6f, 0.05f, 0.04f);
	UInstancedStaticMeshComponent* DarkBox = AddGroup(EFPAssets::Cube(), Dark, true);
	UInstancedStaticMeshComponent* DarkRod = AddGroup(EFPAssets::Cylinder(), Dark, true);
	UInstancedStaticMeshComponent* GoldBox = AddGroup(EFPAssets::Cube(), Gold, false);
	UInstancedStaticMeshComponent* BlackBox = AddGroup(EFPAssets::Cube(), Black, false);
	UInstancedStaticMeshComponent* SeamBox = AddGroup(EFPAssets::Cube(), Seam, false);
	UInstancedStaticMeshComponent* WhiteBox = AddGroup(EFPAssets::Cube(), White, false);
	UInstancedStaticMeshComponent* RedBox = AddGroup(EFPAssets::Cube(), Red, true);

	const double HalfW = WidthM * 0.5, End = FlatLengthM + CurveLengthM;
	const double Inner = HalfW - 0.32; // the paint between the hazard edges

	// --- on the deck: plate seams, hazard edges, the start line, chevrons toward the island, the striped lip ---
	for (double S = 1.5; S < End - 1.0; S += 1.5)
		SeamBox->AddInstance(Plate(S, 0.0, 0.06, Inner * 2.0, 0.008)); // (3.5 cm broke into dashes from the run's camera)
	int32 K = 0;
	for (double S = -BehindStartM + 0.3; S < End - 0.5; S += 0.6, K++)
		for (double Side : { -1.0, 1.0 })
			(K % 2 ? BlackBox : GoldBox)->AddInstance(Plate(S, Side * (HalfW - 0.16), 0.6, 0.28, 0.012));
	WhiteBox->AddInstance(Plate(0.45, 0.0, 0.2, Inner * 2.0, 0.012));
	// Each chevron is a right-angle corner pointing at the island (2026-11-27, the user: the two bars met only on their
	// centre lines, 80 degrees apart - a notch at the tip and a step inside it). Two bars at 45 degrees: the first runs
	// right up to the tip, the second butts square against its side, so the outer and inner edges both meet in a point
	// and nothing overlaps. Tip: where the outer edges meet, on the deck's middle line.
	for (double Apex : { 3.0, 4.8, 6.6 })
	{
		const double C = FMath::Sqrt(0.5); // cos 45 = sin 45
		const double W = 0.2, Arm = 1.1;   // the bars' width, an arm's outer edge
		const double Tip = Apex + 0.1;
		// (+ side: from the tip back and out, its whole arm)
		WhiteBox->AddInstance(Plate(Tip - C * W * 0.5 - C * Arm * 0.5, -C * W * 0.5 + C * Arm * 0.5, Arm, W, 0.012, 0.006, -45.0));
		// (- side: from the first bar's inner edge on, an arm less the bar's width)
		const double Rest = Arm - W, Mid = W + Rest * 0.5;
		WhiteBox->AddInstance(Plate(Tip - C * W * 0.5 - C * Mid, C * W * 0.5 - C * Mid, Rest, W, 0.012, 0.006, 45.0));
	}
	const int32 LipBlocks = 8;
	for (int32 i = 0; i < LipBlocks; i++)
		(i % 2 ? BlackBox : GoldBox)->AddInstance(
			Plate(End - 0.35, -Inner + Inner * 2.0 * (i + 0.5) / LipBlocks, 0.7, Inner * 2.0 / LipBlocks, 0.012));

	// --- side boards: dark steel along both edges, 0.18 m proud of the deck and 0.6 m deep, chord by chord as the deck ---
	const double BoardUp = 0.18, BoardDown = 0.6, BoardT = 0.08;
	auto Board = [&](double S0, double S1)
	{
		for (double Side : { -1.0, 1.0 })
		{
			const double Y = Side * (HalfW + BoardT * 0.5);
			const FVector A = OnDeck(S0, Y, 0.0), B = OnDeck(S1, Y, 0.0);
			const FVector Along = (B - A).GetSafeNormal(), Normal(-Along.Z, 0.0, Along.X);
			const FVector Mid = (A + B) * 0.5 + Normal * ((BoardUp - BoardDown) * 0.5 * EFP::M);
			DarkBox->AddInstance(FTransform(Along.Rotation(), Mid, FVector((B - A).Size() / EFP::M + 0.02, BoardT, BoardUp + BoardDown)));
		}
	};
	Board(-BehindStartM, FlatLengthM);
	for (int32 i = 0; i < CurvePieces; i++)
		Board(FlatLengthM + CurveLengthM * i / CurvePieces, FlatLengthM + CurveLengthM * (i + 1) / CurvePieces);
	// end caps: dark at the back, gold over the lip's face (what the island sees)
	{
		const FVector Back = OnDeck(-BehindStartM, 0.0, (BoardUp - BoardDown) * 0.5) - FVector(BoardT * 0.5 * EFP::M, 0, 0);
		DarkBox->AddInstance(FTransform(FRotator::ZeroRotator, Back, FVector(BoardT, WidthM + 2.0 * BoardT, BoardUp + BoardDown)));
		const double Th = FMath::DegreesToRadians(TiltDeg(End));
		const FVector Lip = OnDeck(End, 0.0, -ThicknessM * 0.5) + FVector(FMath::Cos(Th), 0.0, FMath::Sin(Th)) * (0.03 * EFP::M);
		GoldBox->AddInstance(FTransform(FRotator(TiltDeg(End), 0.0, 0.0), Lip, FVector(0.05, WidthM + 2.0 * BoardT, ThicknessM + 0.04)));
	}

	// --- the cantilever trusses: the deck overhangs the flatcar by ~10 m both ways, so under each edge a Warren truss
	// runs out from the car, deepest at the car's side and tapering to the deck's ends, the side board its top chord ---
	const FBox Car = AEFPTrain::FlatcarLocal();
	const double CarHalf = Car.IsValid ? Car.GetSize().Y * 0.5 / EFP::M : 1.4; // the car's width lies along the deck
	const double Deep0 = 1.3, Deep1 = 0.35, Panel = 1.25, Member = 0.13;
	auto Truss = [&](double SFrom, double STo, bool bFromCar)
	{
		const int32 N = FMath::Max(2, FMath::RoundToInt((STo - SFrom) / Panel));
		for (double Side : { -1.0, 1.0 })
		{
			const double Y = Side * (HalfW - 0.1);
			auto TopAt = [&](double S) { return OnDeck(S, Y, -BoardDown); };
			auto BotAt = [&](double S)
			{
				const double U = (S - SFrom) / (STo - SFrom);
				const double Deep = bFromCar ? FMath::Lerp(Deep0, Deep1, U) : FMath::Lerp(Deep1, Deep0, U);
				return TopAt(S) - FVector(0, 0, Deep * EFP::M);
			};
			for (int32 i = 0; i <= N; i++)
			{
				const double S0 = FMath::Lerp(SFrom, STo, (double)i / N);
				DarkBox->AddInstance(Bar(TopAt(S0), BotAt(S0), Member, Member));
				if (i == N) break;
				const double S1 = FMath::Lerp(SFrom, STo, (double)(i + 1) / N);
				DarkBox->AddInstance(Bar(BotAt(S0), BotAt(S1), Member * 1.3, Member * 1.3));
				DarkBox->AddInstance(i % 2 ? Bar(BotAt(S0), TopAt(S1), Member * 0.8, Member * 0.8)
					: Bar(TopAt(S0), BotAt(S1), Member * 0.8, Member * 0.8));
				// a tie across to the other truss under every other panel
				if (Side > 0.0 && i % 2 == 0)
				{
					const FVector P = BotAt(S0);
					DarkBox->AddInstance(Bar(FVector(P.X, -P.Y, P.Z), P, Member, Member));
				}
			}
		}
	};
	Truss(-BehindStartM + 0.2, DeckMiddleM - CarHalf, false);
	Truss(DeckMiddleM + CarHalf, End - 0.3, true);

	// --- lamps on the boards: a flash sweeping toward the lip (M_EFP_Lamp, phase in custom data 0), red ones at the lip ---
	if (UMaterialInterface* LampMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_Lamp.M_EFP_Lamp")))
	{
		auto Lamps = [&](const FLinearColor& Color, float Base, float Speed, float Sharp)
		{
			UInstancedStaticMeshComponent* C = AddGroup(EFPAssets::Cylinder(), FLinearColor(0, 0, 0, 0), false);
			C->SetNumCustomDataFloats(1);
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LampMat, this);
			M->SetVectorParameterValue(TEXT("Color"), Color);
			M->SetScalarParameterValue(TEXT("Intensity"), 2.2f);
			M->SetScalarParameterValue(TEXT("Base"), Base);
			M->SetScalarParameterValue(TEXT("Speed"), Speed);
			M->SetScalarParameterValue(TEXT("Sharp"), Sharp);
			C->SetMaterial(0, M);
			return C;
		};
		// (lit between the flashes too: at a quarter they read as tan pucks, not lamps)
		UInstancedStaticMeshComponent* Run = Lamps(FLinearColor(1.f, 0.72f, 0.3f), 0.5f, 0.7f, 5.f);
		UInstancedStaticMeshComponent* LipLamps = Lamps(FLinearColor(1.f, 0.16f, 0.06f), 0.35f, 1.2f, 2.f);
		// (2026-11-27, the user: dark until the run - each pair has its unlit twin, a dull glass puck, in the same place;
		// SetLampsLit shows one or the other)
		UInstancedStaticMeshComponent* Unlit = AddGroup(EFPAssets::Cylinder(), FLinearColor(0.11f, 0.095f, 0.08f), false);
		DarkLamps = Unlit;
		LampPairs.Reset();
		auto Lamp = [&](UInstancedStaticMeshComponent* C, double S, double Phase)
		{
			FLampPair& Pair = LampPairs.AddDefaulted_GetRef();
			Pair.S = S;
			Pair.Lit = C;
			int32 K = 0;
			for (double Side : { -1.0, 1.0 })
			{
				Pair.At[K] = FTransform(FRotator(TiltDeg(S), 0.0, 0.0), OnDeck(S, Side * (HalfW + BoardT * 0.5), BoardUp + 0.05), FVector(0.2, 0.2, 0.09));
				Pair.LitIndex[K] = C->AddInstance(Pair.At[K]);
				C->SetCustomDataValue(Pair.LitIndex[K], 0, (float)Phase, true);
				Pair.DarkIndex[K] = Unlit->AddInstance(Pair.At[K]);
				K++;
			}
		};
		for (double S = 0.6; S < End - 1.0; S += 2.0) Lamp(Run, S, S / End * 0.85);
		Lamp(LipLamps, End - 0.4, 0.0);
		SetLampsLit(-1.0);
	}

	// --- two pennants on poles just outside the lip ---
	for (double Side : { -1.0, 1.0 })
	{
		const FVector Foot = OnDeck(End - 0.8, Side * (HalfW + BoardT + 0.12), -BoardDown);
		const double PoleH = 2.4;
		DarkRod->AddInstance(FTransform(FRotator::ZeroRotator, Foot + FVector(0, 0, PoleH * 0.5 * EFP::M), FVector(0.07, 0.07, PoleH)));
		RedBox->AddInstance(FTransform(FRotator(0.0, Side * -8.0, 0.0), Foot + FVector(-0.4 * EFP::M, 0, (PoleH - 0.27) * EFP::M),
			FVector(0.75, 0.015, 0.42)));
	}
}

void AEFPLaunchRail::PlaceAtBearing(const FVector& AnchorUE, float BearingDeg, float Turn)
{
	PlacedTrain = AEFPTrain::PoseAt(AnchorUE, BearingDeg);
	TurnNow = Turn;
	const FTransform Xf = PoseOnTrain(Turn) * PlacedTrain;
	SetActorLocationAndRotation(Xf.GetLocation(), Xf.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
}

FTransform AEFPLaunchRail::PoseOnTrain(float Turn)
{
	// On the flatcars' deck, the deck's middle over the pair's middle; the start line (the deck's back end, where the
	// trooper stands) half a deck back from it. Turned, that is away from the island - out past the cars' outer edge.
	const FBox Cars = AEFPTrain::FlatcarLocal();
	const FVector Mid(Cars.GetCenter().X, Cars.GetCenter().Y, Cars.Max.Z + DeckLiftM * EFP::M);
	// The island centre in the train frame is the same wherever on its circle the train is.
	FVector Way = AEFPTrain::PoseAt(FVector::ZeroVector, 180.f).InverseTransformPosition(FVector::ZeroVector) - Mid;
	Way.Z = 0.0;
	const double Yaw = FMath::Lerp(0.0, Way.Rotation().Yaw, (double)FMath::Clamp(Turn, 0.f, 1.f));
	const FRotator R(0.0, Yaw, 0.0);
	return FTransform(R, Mid - R.Vector() * (DeckMiddleM * EFP::M));
}

FTransform AEFPLaunchRail::TrainXf() const
{
	if (const AActor* P = GetAttachParentActor()) return P->GetActorTransform();
	return PlacedTrain;
}

void AEFPLaunchRail::SetLampsLit(double UpToM)
{
	bool bAny = false;
	for (FLampPair& Pair : LampPairs)
	{
		const bool bWant = Pair.S <= UpToM;
		if (bWant == Pair.bLit) continue;
		Pair.bLit = bWant;
		bAny = true;
		// (the one not shown: shrunk to nothing where it stands)
		for (int32 K = 0; K < 2; K++)
		{
			FTransform Gone = Pair.At[K];
			Gone.SetScale3D(FVector::ZeroVector);
			if (UInstancedStaticMeshComponent* C = Pair.Lit.Get()) C->UpdateInstanceTransform(Pair.LitIndex[K], bWant ? Pair.At[K] : Gone, false, false, true);
			if (UInstancedStaticMeshComponent* C = DarkLamps.Get()) C->UpdateInstanceTransform(Pair.DarkIndex[K], bWant ? Gone : Pair.At[K], false, false, true);
		}
	}
	if (!bAny) return;
	for (const FLampPair& Pair : LampPairs)
		if (UInstancedStaticMeshComponent* C = Pair.Lit.Get()) C->MarkRenderStateDirty();
	if (UInstancedStaticMeshComponent* C = DarkLamps.Get()) C->MarkRenderStateDirty();
}

double AEFPLaunchRail::AlongDeckM(const FVector& World) const
{
	return GetActorTransform().InverseTransformPosition(World).X / EFP::M;
}

int32 AEFPLaunchRail::GetLampPairsLit() const
{
	int32 N = 0;
	for (const FLampPair& Pair : LampPairs) N += Pair.bLit ? 1 : 0;
	return N;
}

void AEFPLaunchRail::SetTurn(float Turn)
{
	TurnNow = FMath::Clamp(Turn, 0.f, 1.f);
	const FTransform Xf = PoseOnTrain(TurnNow) * TrainXf();
	SetActorLocationAndRotation(Xf.GetLocation(), Xf.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
}

void AEFPLaunchRail::SetTurnMotor(float Level)
{
	if (!TurnMotor || !TurnMotor->Sound) return;
	const FEFPTuning& T = FEFPTuning::Get();
	if (Level <= 0.f)
	{
		if (TurnMotor->IsPlaying()) TurnMotor->FadeOut(T.DeckTurnFadeOut, 0.f);
		return;
	}
	Level = FMath::Min(Level, 1.f);
	if (!TurnMotor->IsPlaying()) TurnMotor->Play();
	TurnMotor->SetVolumeMultiplier(T.DeckTurnVolume * FMath::Lerp(T.DeckTurnIdleLevel, 1.f, Level));
	TurnMotor->SetPitchMultiplier(FMath::Lerp(T.DeckTurnPitch[0], T.DeckTurnPitch[1], Level));
}

void AEFPLaunchRail::TurnClunk(bool bStop)
{
	const FEFPTuning& T = FEFPTuning::Get();
	if (USoundBase* S = bStop ? TurnStopSound.Get() : TurnStartSound.Get())
		UGameplayStatics::PlaySound2D(this, S, bStop ? T.DeckTurnStopVolume : T.DeckTurnStartVolume);
}

FVector AEFPLaunchRail::GetAimStart() const
{
	return (PoseOnTrain(1.f) * TrainXf()).GetLocation();
}

FVector AEFPLaunchRail::GetAimForward() const
{
	FVector F = (PoseOnTrain(1.f) * TrainXf()).GetRotation().GetForwardVector();
	F.Z = 0.0;
	return F.GetSafeNormal();
}

FVector AEFPLaunchRail::GetPadStart() const
{
	return GetActorLocation();
}

FVector AEFPLaunchRail::GetPadEnd() const
{
	return GetActorTransform().TransformPosition(FVector((FlatLengthM + CurveLengthM) * EFP::M, 0, LipRiseM * EFP::M));
}

FVector AEFPLaunchRail::GetForward() const
{
	FVector F = GetActorForwardVector();
	F.Z = 0.0;
	return F.GetSafeNormal();
}

FEFPRampPath AEFPLaunchRail::BuildRidePath() const
{
	// Probe the rail's own top pieces straight down every 0.5 m (traced against these components directly, so it
	// works the same frame the rail was moved, before the scene's query structure catches up).
	const FVector Start = GetPadStart(), End = GetPadEnd();
	FVector Flat = End - Start;
	Flat.Z = 0.0;
	const int32 N = FMath::Max(2, FMath::CeilToInt(Flat.Size() / (FEFPTuning::Get().RampSampleSpacing * EFP::M)));
	const double Top = FMath::Max(Start.Z, End.Z) + 80.0 * EFP::M;
	TArray<FVector> Raw;
	Raw.Reserve(N + 1);
	for (int32 i = 0; i <= N; i++)
	{
		FVector P = FMath::Lerp(Start, End, (double)i / N);
		const FVector From(P.X, P.Y, Top), To(P.X, P.Y, P.Z - 50.0 * EFP::M);
		double Best = -UE_BIG_NUMBER;
		for (UStaticMeshComponent* C : Pieces)
		{
			FHitResult Hit;
			if (C->LineTraceComponent(Hit, From, To, FCollisionQueryParams(SCENE_QUERY_STAT(EFPRail), false)))
				Best = FMath::Max(Best, Hit.ImpactPoint.Z);
		}
		if (Best > -UE_BIG_NUMBER) P.Z = Best;
		Raw.Add(P);
	}
	return FEFPRampPath::FromPoints(Raw);
}
