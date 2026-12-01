#include "Destruction/EFPBlock.h"
#include "Destruction/EFPDebrisPool.h"
#include "Destruction/EFPLookMesh.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

AEFPBlock::AEFPBlock(const FObjectInitializer& ObjectInitializer)
{
	// Optional so a cut piece (AEFPBlockPiece) can leave the cube out and build its own hull.
	Mesh = CreateOptionalDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	if (!Mesh) return;
	RootComponent = Mesh;
	Body = Mesh;
	Mesh->SetStaticMesh(EFPAssets::Cube());
	EFPCollision::SetupDamageableBody(Mesh, EFPCollision::Block);
	Mesh->SetSimulatePhysics(true);
	Mesh->BodyInstance.bStartAwake = false;
	Mesh->BodyInstance.bUseCCD = true;
}

FEFPPolyhedron AEFPBlock::WorldHull() const
{
	// The cube mesh is 100 cm on a side around the pivot; the actor's scale and turn make it the block.
	FEFPPolyhedron Hull = EFPConvexSlicer::Box(FVector::ZeroVector, FVector(100.0));
	const FTransform Xf = GetActorTransform();
	for (FEFPPolygon& Face : Hull)
		for (FVector& P : Face) P = Xf.TransformPosition(P);
	return Hull;
}

void AEFPBlock::Init(EBlockMaterial InMaterial, const FVector& InSizeM)
{
	Material = InMaterial;
	SizeM = InSizeM;
	const float Volume = FMath::Abs(SizeM.X * SizeM.Y * SizeM.Z);
	if (Mesh) Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(0.1f, Volume * FEFPMaterialSpec::Get(Material).Density), true);
	// Stone takes KickStoneDurability of a kick's power (the user, 11-27: a strong enough kick breaks it; +0 never does)
	if (Material == EBlockMaterial::Stone)
		SetWeaponToughness(FEFPTuning::Get().KickStoneDurability / FMath::Max(1.f, FEFPMaterialSpec::Get(Material).Durability));
}

void AEFPBlock::SetMover(const FVector& AxisUE, float AmplitudeM, float Period, float Phase)
{
	bMover = true;
	MoverAxis = AxisUE.GetSafeNormal();
	MoverAmplitude = AmplitudeM;
	MoverPeriod = FMath::Max(0.01f, Period);
	MoverPhase = Phase;
	if (!Mesh) return;
	Mesh->SetSimulatePhysics(false);
	Mesh->SetMobility(EComponentMobility::Movable);
}

void AEFPBlock::SetMoverFrame(const FVector& OriginUE, const FVector& AxisUE)
{
	if (!bMover) return;
	MoverOrigin = OriginUE;
	MoverAxis = AxisUE.GetSafeNormal();
	if (GetWorld()) SetActorLocation(MoverOrigin + MoverAxis * (MoverOffsetAt(GetWorld()->GetTimeSeconds()) * EFP::M), false, nullptr, ETeleportType::TeleportPhysics);
}

float AEFPBlock::MoverOffsetAt(double WorldTime) const
{
	if (!bMover) return 0.f;
	const double T = WorldTime - MoverStart;
	return MoverAmplitude * (float)FMath::Sin((T / MoverPeriod + MoverPhase) * UE_DOUBLE_TWO_PI);
}

namespace
{
	UStaticMesh* Kit(const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr, Path); }

	const TCHAR* const LogBundle = TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/PillarLog3.PillarLog3");
	const TCHAR* const SingleLog = TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/PillarLog1.PillarLog1");
	const TCHAR* const LogDeck = TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/Platform3.Platform3");
	const TCHAR* const Crate = TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/Box1.Box1");
	const TCHAR* const WoodWall = TEXT("/Game/ContainersHouseCH/StaticMesh/SM_Wall_Wood_3m.SM_Wall_Wood_3m");
	const TCHAR* const RoofWindow = TEXT("/Game/ContainersHouseCH/StaticMesh/SM_Roof_Windows_Metal_A1.SM_Roof_Windows_Metal_A1");
	const TCHAR* const Window = TEXT("/Game/ContainersHouseCH/StaticMesh/SM_Windows_Metal_3m.SM_Windows_Metal_3m");
	const TCHAR* const SteelFloor = TEXT("/Game/SD_Art/Industrial_Infrastructure/Assets/Floor/SM_Floor_4x4M.SM_Floor_4x4M");
	const TCHAR* const SteelColumn = TEXT("/Game/SD_Art/Industrial_Infrastructure/Assets/Support_Columns/SM_Column_Medium_5M.SM_Column_Medium_5M");
	const TCHAR* const SteelWall = TEXT("/Game/SD_Art/Industrial_Infrastructure/Assets/Wall_Panels/SM_Wall_Panel_Beams_4x4M.SM_Wall_Panel_Beams_4x4M");
	// The desert island (region 1), from the Pirate Stilt Village Island pack (/Game/Cabin_Lake)
	const TCHAR* const IslandDeck = TEXT("/Game/Cabin_Lake/Meshes/Modules/SM_Modules_plank_04.SM_Modules_plank_04");
	const TCHAR* const FlatRock = TEXT("/Game/Cabin_Lake/Meshes/rocks/SM_rock_01.SM_rock_01");
	const TCHAR* const Boulder = TEXT("/Game/Cabin_Lake/Meshes/rocks/SM_rock_02.SM_rock_02");
	const TCHAR* const LadderKit = TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/Ladder.Ladder");

	/** A turn that lays a rock's long side (its X) along the box's longest side and its thin side (Z) along the thinnest. */
	FRotator LongThinTo(const FVector& Box)
	{
		auto Axis = [](int32 I) { return I == 0 ? FVector::XAxisVector : I == 1 ? FVector::YAxisVector : FVector::ZAxisVector; };
		int32 Long = 0, Thin = 0;
		for (int32 I = 1; I < 3; I++)
		{
			if (Box[I] > Box[Long]) Long = I;
			if (Box[I] < Box[Thin]) Thin = I;
		}
		if (Long == Thin) return FRotator::ZeroRotator; // a cube: any way round
		return FRotationMatrix::MakeFromXZ(Axis(Long), Axis(Thin)).Rotator();
	}
}

bool AEFPBlock::OnIsland() const
{
	const FEFPStageDef* S = Stage ? Stage->GetStageDef() : nullptr;
	return S && S->Region == 1;
}

bool AEFPBlock::GatherWorldLook(TArray<FEFPLookSection>& Out) const
{
	Out.Reset();
	if (Looks.Num() == 0) return false;
	for (const UStaticMeshComponent* L : Looks)
		if (!L || !EFPLookMesh::IsCuttable(L->GetStaticMesh())) return false;
	return EFPLookMesh::FromStaticMeshes(Looks, Out);
}

UStaticMeshComponent* AEFPBlock::AddPiece(UStaticMesh* KitMesh, const FRotator& Rot, const FVector& CenterCm, const FVector& SizeCm,
	TArray<TObjectPtr<UStaticMeshComponent>>& Into)
{
	if (!KitMesh || !Mesh) return nullptr;
	// The piece takes its scale straight (absolute), not through the block's: a parent's non-uniform scale is applied
	// along the child's own axes, so a piece turned 90° came out with its sides swapped (a 0.5 × 4 m glass wall drew
	// 4 m thick). Each of the piece's own axes spans the box along whichever block axis it is turned onto.
	// (by the box its vertices fill: the island's plank deck stores bounds far longer than its planks)
	const FBox KB = EFPLookMesh::GeometryBox(KitMesh);
	const FVector KS = KB.GetSize().ComponentMax(FVector(1.0));
	const FVector S = Rot.UnrotateVector(SizeCm).GetAbs() / KS;
	const FVector Parent = GetActorScale3D().GetAbs().ComponentMax(FVector(UE_KINDA_SMALL_NUMBER));
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(KitMesh);
	C->SetupAttachment(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetUsingAbsoluteScale(true);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(S);
	// (the location still goes through the block's scale)
	C->SetRelativeLocation((CenterCm - Rot.RotateVector(KB.GetCenter() * S)) / Parent);
	C->RegisterComponent();
	Into.Add(C);
	return C;
}

void AEFPBlock::TileLook(UStaticMesh* KitMesh, const FRotator& Rot, const FVector& BoxCm, double TileCm)
{
	const int32 NX = FMath::Max(1, FMath::RoundToInt(BoxCm.X / TileCm));
	const int32 NY = FMath::Max(1, FMath::RoundToInt(BoxCm.Y / TileCm));
	const FVector Cell(BoxCm.X / NX, BoxCm.Y / NY, BoxCm.Z);
	for (int32 I = 0; I < NX; I++)
		for (int32 J = 0; J < NY; J++)
			AddPiece(KitMesh, Rot, FVector(Cell.X * (I + 0.5) - BoxCm.X * 0.5, Cell.Y * (J + 0.5) - BoxCm.Y * 0.5, 0.0), Cell, Looks);
}

void AEFPBlock::TileLayer(UStaticMesh* KitMesh, const FRotator& Rot, const FVector& BoxCm, double TileCm, double ZCm, double HeightCm, bool bTurnOdd)
{
	const int32 NX = FMath::Max(1, FMath::RoundToInt(BoxCm.X / TileCm));
	const int32 NY = FMath::Max(1, FMath::RoundToInt(BoxCm.Y / TileCm));
	const FVector Cell(BoxCm.X / NX, BoxCm.Y / NY, HeightCm);
	// (half round about the block's up: the tile still fills its cell, and two of the same rock side by side differ)
	const FRotator Turned = (FQuat(FVector::UpVector, UE_DOUBLE_PI) * Rot.Quaternion()).Rotator();
	for (int32 I = 0; I < NX; I++)
		for (int32 J = 0; J < NY; J++)
			AddPiece(KitMesh, bTurnOdd && ((I + J) & 1) ? Turned : Rot,
				FVector(Cell.X * (I + 0.5) - BoxCm.X * 0.5, Cell.Y * (J + 0.5) - BoxCm.Y * 0.5, ZCm), Cell, Looks);
}

UStaticMeshComponent* AEFPBlock::AddOriented(UStaticMesh* KitMesh, const FQuat& Rot, const FVector& CenterCm, const FVector& KitSizeCm,
	TArray<TObjectPtr<UStaticMeshComponent>>& Into)
{
	if (!KitMesh || !Mesh) return nullptr;
	// As AddPiece (absolute scale, the place through the block's), but the size is given along the kit's own axes, so
	// the piece can lie at any angle (a knee brace, a leaning ladder).
	const FBox KB = EFPLookMesh::GeometryBox(KitMesh);
	const FVector S = KitSizeCm / KB.GetSize().ComponentMax(FVector(1.0));
	const FVector Parent = GetActorScale3D().GetAbs().ComponentMax(FVector(UE_KINDA_SMALL_NUMBER));
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(KitMesh);
	C->SetupAttachment(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetUsingAbsoluteScale(true);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(S);
	C->SetRelativeLocation((CenterCm - Rot.RotateVector(KB.GetCenter() * S)) / Parent);
	C->RegisterComponent();
	Into.Add(C);
	return C;
}

void AEFPBlock::AddLog(const FVector& FromCm, const FVector& ToCm, double ThickCm, TArray<TObjectPtr<UStaticMeshComponent>>& Into)
{
	// The single log (3.4 m) from end to end; a long run is spliced from equal lengths, as a builder would.
	const FVector D = ToCm - FromCm;
	const double Len = D.Size();
	if (Len < 1.0) return;
	const FQuat Rot = FRotationMatrix::MakeFromZ(D).ToQuat(); // (the log's length is its Z)
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 420.0));
	for (int32 I = 0; I < N; I++)
		AddOriented(Kit(SingleLog), Rot, FromCm + D * ((I + 0.5) / N), FVector(ThickCm, ThickCm, Len / N), Into);
}

void AEFPBlock::AddBeam(const FVector& BoxCm)
{
	// A girder: the lashed log bundle laid along the box's longer side (its length is its Z), spliced when long.
	const bool bAlongX = BoxCm.X > BoxCm.Y;
	const FRotator Rot = bAlongX ? FRotator(90.0, 0.0, 0.0) : FRotator(0.0, 0.0, 90.0);
	const double Len = bAlongX ? BoxCm.X : BoxCm.Y;
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 450.0));
	for (int32 I = 0; I < N; I++)
	{
		const double At = Len * ((I + 0.5) / N - 0.5);
		AddPiece(Kit(LogBundle), Rot, bAlongX ? FVector(At, 0, 0) : FVector(0, At, 0),
			bAlongX ? FVector(Len / N, BoxCm.Y, BoxCm.Z) : FVector(BoxCm.X, Len / N, BoxCm.Z), Looks);
	}
}

void AEFPBlock::AddFloorFrame(const FVector& BoxCm, double DepthCm)
{
	// What holds a deck up, drawn inside the bottom of its own box: a rim log along every edge, a girder over each
	// line of posts under it (FEFPFraming, worked out by the stage), and joists across the girders about every
	// 1.1 m. The posts meet these logs; the planks (or the rocks) lie on them. In the block's frame X is the spec's z
	// and Y its x.
	const bool bAlongX = Framing.bGirdersAlongZ;
	const double L = bAlongX ? BoxCm.X : BoxCm.Y, W = bAlongX ? BoxCm.Y : BoxCm.X;
	const double D = DepthCm, Z = -BoxCm.Z * 0.5 + D * 0.5;
	auto At = [&](double Along, double Across) { return bAlongX ? FVector(Along, Across, Z) : FVector(Across, Along, Z); };
	auto Run = [&](double Across) { AddLog(At(-L * 0.5, Across), At(L * 0.5, Across), D, Looks); };
	auto Cross = [&](double Along) { AddLog(At(Along, -W * 0.5), At(Along, W * 0.5), D, Looks); };
	const double RimW = (W - D) * 0.5, RimL = (L - D) * 0.5;
	Run(-RimW);
	Run(RimW);
	for (const float G : Framing.Girders)
		if (FMath::Abs(G * EFP::M) < RimW - D) Run(G * EFP::M); // (a line of posts under the rim has the rim for girder)
	Cross(-RimL);
	Cross(RimL);
	const int32 Bays = FMath::Max(1, FMath::RoundToInt(2.0 * RimL / 110.0));
	for (int32 I = 1; I < Bays; I++) Cross(-RimL + 2.0 * RimL * I / Bays);
}

void AEFPBlock::BuildIslandStone(const FVector& Box, bool bFlat)
{
	// Stone that carries storeys reads as built, not as a boulder balanced on posts (the user, 2026-11-26): a slab is
	// flat rocks laid on a log frame, anything thicker a log crib filled with rock - a frame under it, a rim of logs
	// round its top. All of it cuttable kit, inside the block's own box.
	const double Frame = bFlat ? FMath::Min(Box.Z * 0.45, 26.0) : FMath::Min(Box.Z * 0.3, 28.0);
	AddFloorFrame(Box, Frame);
	const double Bottom = -Box.Z * 0.5 + Frame * 0.7; // (the rocks bed into the frame a little)
	const double Height = Box.Z * 0.5 - Bottom;
	TileLayer(Kit(FlatRock), FRotator::ZeroRotator, Box, 260.0, Bottom + Height * 0.5, Height, true);
	// A smaller rock over every joint between two of them, turned a quarter round: the rocks' ragged outlines leave
	// gaps at the joints, and a load of stone has no holes to see the sand through.
	const int32 NX = FMath::Max(1, FMath::RoundToInt(Box.X / 260.0)), NY = FMath::Max(1, FMath::RoundToInt(Box.Y / 260.0));
	const FVector Cell(Box.X / NX, Box.Y / NY, Height * 0.9);
	const FVector Fill(Cell.X * 0.62, Cell.Y * 0.62, Cell.Z);
	const double FillZ = Bottom + Fill.Z * 0.5;
	for (int32 I = 0; I < NX; I++)
		for (int32 J = 0; J < NY; J++)
		{
			const FVector At(Cell.X * (I + 0.5) - Box.X * 0.5, Cell.Y * (J + 0.5) - Box.Y * 0.5, FillZ);
			if (I + 1 < NX) AddPiece(Kit(FlatRock), FRotator(0.0, 90.0, 0.0), At + FVector(Cell.X * 0.5, 0, 0), Fill, Looks);
			if (J + 1 < NY) AddPiece(Kit(FlatRock), FRotator(0.0, 90.0, 0.0), At + FVector(0, Cell.Y * 0.5, 0), Fill, Looks);
		}
	if (bFlat) return;
	const double Rim = 20.0, Z = Box.Z * 0.5 - Rim * 0.5;
	const double X = (Box.X - Rim) * 0.5, Y = (Box.Y - Rim) * 0.5;
	AddLog(FVector(-Box.X * 0.5, -Y, Z), FVector(Box.X * 0.5, -Y, Z), Rim, Looks);
	AddLog(FVector(-Box.X * 0.5, Y, Z), FVector(Box.X * 0.5, Y, Z), Rim, Looks);
	AddLog(FVector(-X, -Box.Y * 0.5, Z), FVector(-X, Box.Y * 0.5, Z), Rim, Looks);
	AddLog(FVector(X, -Box.Y * 0.5, Z), FVector(X, Box.Y * 0.5, Z), Rim, Looks);
}

void AEFPBlock::BuildDress(const FVector& Box, bool bPost)
{
	// Knee braces: from the post's side up at 45 degrees to the underside of what it carries, each way the stage
	// found room (spec +x, -x, +z, -z; here Y is the spec's x and X its z). Single logs, a quarter of the post through.
	if (bPost)
	{
		const FVector Dirs[4] = { FVector(0, 1, 0), FVector(0, -1, 0), FVector(1, 0, 0), FVector(-1, 0, 0) };
		const double Thick = FMath::Clamp(FMath::Min(Box.X, Box.Y) * 0.28, 12.0, 22.0);
		for (int32 I = 0; I < 4; I++)
		{
			const double Reach = Framing.Brace[I] * EFP::M;
			if (Reach <= 0.0) continue;
			const double Half = (I < 2 ? Box.Y : Box.X) * 0.5;
			const FVector High = Dirs[I] * (Half + Reach) + FVector(0, 0, Box.Z * 0.5 - Thick * 0.7);
			const FVector Low = Dirs[I] * (Half - Thick * 0.4) + FVector(0, 0, High.Z - Reach - Thick * 0.4);
			AddLog(Low, High, Thick, Dress);
		}
	}
	for (const FEFPDressDef& D : DressDefs)
	{
		const FVector From = EFP::ToUE(D.From), To = EFP::ToUE(D.To);
		if (D.Kind == FEFPDressDef::EKind::Log)
		{
			AddLog(From, To, D.Width * EFP::M, Dress);
			continue;
		}
		// A ladder: its length is the kit's Z, its width the kit's Y (kept level), 9 cm through; in runs of about 4 m.
		const FVector Run = To - From;
		const double Len = Run.Size();
		if (Len < 1.0) continue;
		FVector Side = FVector::CrossProduct(FVector::UpVector, Run).GetSafeNormal();
		if (Side.IsNearlyZero()) Side = FVector::YAxisVector;
		const FQuat Rot = FRotationMatrix::MakeFromZY(Run, Side).ToQuat();
		const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 420.0));
		for (int32 I = 0; I < N; I++)
			AddOriented(Kit(LadderKit), Rot, From + Run * ((I + 0.5) / N), FVector(9.0, D.Width * EFP::M, Len / N), Dress);
	}
}

void AEFPBlock::AddKeyBand(const FVector& BoxCm)
{
	// Hazard tape round the middle of the post: yellow, black, yellow, a little wider than the post. The supports
	// the player is meant to kick read at a glance from the glide.
	// (a golden safety yellow: the 2026-11-19 reference painted it (224,179,88); the lemon (1, 0.62, 0.02) came out
	// greenish under the anime look's lift)
	const FLinearColor Yellow(0.78f, 0.47f, 0.1f), Black(0.015f, 0.015f, 0.015f);
	const FLinearColor Colors[3] = { Yellow, Black, Yellow };
	if (BoxCm.Z < FMath::Min(BoxCm.X, BoxCm.Y))
	{
		// A banded floor (v5 1-2, 2-4: the floor is the key): the tape runs round its edge, the three stripes stacked
		// up its thickness, 3 cm proud of each side (a ring round a slab would be a disc hiding it).
		const double T = 3.0;
		const double Share[3] = { 0.36, 0.28, 0.36 };
		double Z = -BoxCm.Z * 0.5;
		for (int32 K = 0; K < 3; K++)
		{
			const double H = BoxCm.Z * Share[K] + (K == 1 ? 0.0 : 0.5);
			const double Mid = Z + BoxCm.Z * Share[K] * 0.5;
			const FVector Sides[4][2] = {
				{ FVector((BoxCm.X + T) * 0.5, 0, Mid), FVector(T, BoxCm.Y + 2.0 * T, H) },
				{ FVector(-(BoxCm.X + T) * 0.5, 0, Mid), FVector(T, BoxCm.Y + 2.0 * T, H) },
				{ FVector(0, (BoxCm.Y + T) * 0.5, Mid), FVector(BoxCm.X, T, H) },
				{ FVector(0, -(BoxCm.Y + T) * 0.5, Mid), FVector(BoxCm.X, T, H) },
			};
			for (const FVector* S : Sides)
				if (UStaticMeshComponent* C = AddPiece(EFPAssets::Cube(), FRotator::ZeroRotator, S[0], S[1], Trims))
				{
					EFPAssets::Tint(C, Colors[K]);
					C->SetCastShadow(false);
					if (K != 1) AddAimGlow(C, FLinearColor(1.f, 0.7f, 0.1f));
				}
			Z += BoxCm.Z * Share[K];
		}
		return;
	}
	const double D = FMath::Max(BoxCm.X, BoxCm.Y) * 1.1;
	const double Heights[3] = { 18.0, 14.0, 18.0 };
	double Z = -(Heights[0] + Heights[1] + Heights[2]) * 0.5;
	for (int32 K = 0; K < 3; K++)
	{
		if (UStaticMeshComponent* C = AddPiece(EFPAssets::Cylinder(), FRotator::ZeroRotator, FVector(0, 0, Z + Heights[K] * 0.5),
			FVector(D, D, Heights[K]), Trims))
		{
			EFPAssets::Tint(C, Colors[K]);
			C->SetCastShadow(false);
			// The yellow stripes glow faintly, and pulse bright while the aim is on the post (the 2026-11-19 report).
			if (K != 1) AddAimGlow(C, FLinearColor(1.f, 0.7f, 0.1f));
		}
		Z += Heights[K];
	}
}

void AEFPBlock::BuildLook()
{
	// The structure the troopers stand on, dressed in kit pieces fitted to the block's own box (which keeps colliding,
	// breaking and being cut exactly as before, only hidden); a cut piece or debris keeps the plain tinted look.
	// Wood: posts are lashed log bundles (a single log for slender legs), decks the log-framed platform, cubes a crate
	// (WoodenProps, 2026-11-18), anything else Containers House wood panels. Stone is Industrial Infrastructure's
	// steel (floor plates tiled about 4 m, columns, beamed wall panels); glass the metal-framed windows.
	if (!Mesh) return;
	const FVector Box = GetActorScale3D().GetAbs() * 100.0; // the block's box in its own frame (cm): the unit cube scaled
	const double Thin = FMath::Min(Box.X, Box.Y);
	const bool bFlat = Box.Z <= Thin && Box.Z < 75.0;
	// (short slender ones too: v5 1-3's hut posts are 0.4 × 1.8 m)
	const bool bPost = !bFlat && Box.X < 110.0 && Box.Y < 110.0 && (Box.Z > 200.0 || Box.Z >= 3.0 * FMath::Max(Box.X, Box.Y));
	const bool bCube = !bFlat && !bPost && Box.GetMax() < 1.5 * Box.GetMin();
	const FRotator None = FRotator::ZeroRotator;
	// Panels are thin along their own X: turn them so that lies along the block's thinner side.
	const FRotator Panel = Box.Y < Box.X ? FRotator(0.0, 90.0, 0.0) : None;
	// The desert island (region 1, 2026-11-18): stone is rock - flat rocks for slabs, tiled about 5.5 m along a long
	// bridge, a boulder for anything else - and wood decks are the island's plank deck; posts stay lashed logs.
	// 2026-11-26 (the user: decks hung in the air with no post under them - "말이 되는 구조" - and more detail): the
	// island's structures are drawn as timber frames. A deck is a log frame (rim, girders over its posts, joists) with
	// the planks laid on it, all inside its own box; a slender lying block is a girder (the log bundle on its side); a
	// post has knee braces up to what it carries; stone is rocks on a log frame or in a log crib (BuildIslandStone).
	const bool bIsland = OnIsland();
	const FVector Spec(Box.Y / EFP::M, Box.Z / EFP::M, Box.X / EFP::M);
	const bool bBeam = bIsland && Material == EBlockMaterial::Wood && !bPost && EFPShape::IsBeam(Spec);
	if (bIsland && Material == EBlockMaterial::Stone)
	{
		// (a standing stone - none in the stages now, and the boss's club takes its look off again - stays a boulder)
		if (bPost) AddPiece(Kit(Boulder), LongThinTo(Box), FVector::ZeroVector, Box, Looks);
		else BuildIslandStone(Box, bFlat);
		if (bKey) AddKeyBand(Box);
		BuildDress(Box, false);
		if (Looks.Num() > 0) Mesh->SetVisibility(false, false);
		return;
	}
	switch (Material)
	{
	case EBlockMaterial::Wood:
		if (bPost) AddPiece(Kit(Box.Z > 6.0 * Thin ? SingleLog : LogBundle), None, FVector::ZeroVector, Box, Looks);
		else if (bBeam) AddBeam(Box);
		else if (bFlat && bIsland)
		{
			// The frame in the lower half, the planks on it (they run the way the girders do, across the joists).
			const double Frame = FMath::Min(Box.Z * 0.5, 24.0), Planks = Box.Z - Frame * 0.8;
			AddFloorFrame(Box, Frame);
			TileLayer(Kit(IslandDeck), Framing.bGirdersAlongZ ? FRotator(0.0, 90.0, 0.0) : None, Box, 500.0,
				(Box.Z - Planks) * 0.5, Planks, false);
		}
		else if (bFlat) TileLook(Kit(LogDeck), None, Box, 500.0);
		else if (bCube) AddPiece(Kit(Crate), None, FVector::ZeroVector, Box, Looks);
		else AddPiece(Kit(WoodWall), Panel, FVector::ZeroVector, Box, Looks);
		break;
	case EBlockMaterial::Glass:
		if (bFlat)
		{
			// The roof window is longer one way: lay that along the block's longer side.
			UStaticMesh* K = Kit(RoofWindow);
			const FVector KS = K ? K->GetBoundingBox().GetSize() : FVector::OneVector;
			AddPiece(K, (KS.Y > KS.X) != (Box.Y > Box.X) ? FRotator(0.0, 90.0, 0.0) : None, FVector::ZeroVector, Box, Looks);
		}
		else AddPiece(Kit(Window), Panel, FVector::ZeroVector, Box, Looks);
		break;
	default:
		if (bFlat) TileLook(Kit(SteelFloor), None, Box, 400.0);
		else if (bPost) AddPiece(Kit(SteelColumn), FRotator(90.0, 0.0, 0.0), FVector::ZeroVector, Box, Looks); // stood up
		else AddPiece(Kit(SteelWall), Panel, FVector::ZeroVector, Box, Looks);
		break;
	}
	if (bKey) AddKeyBand(Box);
	if (bIsland) BuildDress(Box, bPost && Material == EBlockMaterial::Wood);
	if (Looks.Num() > 0) Mesh->SetVisibility(false, false); // the box stays for collision, breaking and cutting
}

void AEFPBlock::BeginPlay()
{
	if (Mesh) EFPAssets::Tint(Mesh, FEFPMaterialSpec::Get(Material).Color);
	BuildLook();
	Super::BeginPlay();
	MoverOrigin = GetActorLocation();
	MoverStart = GetWorld()->GetTimeSeconds();
}

void AEFPBlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bMover || bBroken || !Mesh || Mesh->IsSimulatingPhysics()) return;
	const double T = GetWorld()->GetTimeSeconds() - MoverStart;
	const double S = FMath::Sin((T / MoverPeriod + MoverPhase) * UE_DOUBLE_TWO_PI);
	SetActorLocation(MoverOrigin + MoverAxis * (MoverAmplitude * EFP::M * S), false, nullptr, ETeleportType::None);
}

float AEFPBlock::InitialDurability() const
{
	return FEFPMaterialSpec::Get(Material).Durability;
}

float AEFPBlock::ImpulseThreshold() const
{
	return FEFPMaterialSpec::Get(Material).ImpulseThreshold;
}

void AEFPBlock::OnBreak(const FVector& HitDirection)
{
	const FEFPTuning& T = Tuning();
	const FEFPMaterialSpec& Spec = FEFPMaterialSpec::Get(Material);
	if (Stage && Stage->GetDebris())
	{
		const float Chunk = FMath::Clamp(FMath::Min3(SizeM.X, SizeM.Y, SizeM.Z) * Spec.DebrisScale, 0.12f, 0.6f);
		const int32 Count = FMath::RandRange(T.DebrisPerBlockMin, T.DebrisPerBlockMax);
		const FVector BaseVel = GetVelocityMS() + HitDirection * 6.f;
		Stage->GetDebris()->Spawn(GetActorLocation(), GetActorQuat(), EFP::SizeToScale(SizeM) * EFP::M, Chunk,
			Spec.Color, BaseVel, Count);
	}
	Destroy();
}
