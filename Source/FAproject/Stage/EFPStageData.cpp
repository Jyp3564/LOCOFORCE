#include "Stage/EFPStageData.h"
#include "Core/EFPTuning.h"
#include "Core/EFPGrowth.h"

namespace
{
	using EM = EBlockMaterial;
	using TK = ETargetKind;

	struct FBuilder
	{
		FEFPStageDef& S;

		FEFPBlockDef& Block(const TCHAR* Name, EM Mat, FVector C, FVector Size)
		{
			FEFPBlockDef& B = S.Blocks.AddDefaulted_GetRef();
			B.Name = Name; B.Material = Mat; B.Center = C; B.Size = Size;
			return B;
		}
		void Target(const TCHAR* Name, TK Kind, FVector Feet)
		{
			FEFPTargetDef& T = S.Targets.AddDefaulted_GetRef();
			T.Name = Name; T.Kind = Kind; T.Position = Feet;
		}
		void WeakPoint(const TCHAR* Name, FVector Center, float Radius)
		{
			FEFPTargetDef& T = S.Targets.AddDefaulted_GetRef();
			T.Name = Name; T.Kind = TK::WeakPoint; T.Position = Center; T.Radius = Radius;
		}
		void Explosive(const TCHAR* Name, FVector C)
		{
			FEFPExplosiveDef& E = S.Explosives.AddDefaulted_GetRef();
			E.Name = Name; E.Center = C;
		}
		void Static(const TCHAR* Name, FVector C, FVector Size, FLinearColor Color, bool bCollision = true)
		{
			FEFPStaticDef& D = S.Statics.AddDefaulted_GetRef();
			D.Name = Name; D.Center = C; D.Size = Size; D.Color = Color; D.bCollision = bCollision;
		}
		/** A support the player is meant to hit. */
		FEFPBlockDef& Key(const TCHAR* Name, EM Mat, FVector C, FVector Size)
		{
			FEFPBlockDef& B = Block(Name, Mat, C, Size);
			B.bKey = true;
			return B;
		}
		void Mover(FEFPBlockDef& B, float Amplitude, float Period, float Phase, const TCHAR* Label)
		{
			B.bMover = true; B.MoverAxis = FVector(1, 0, 0); B.MoverLabel = Label;
			B.MoverAmplitude = Amplitude; B.MoverPeriod = Period; B.MoverPhase = Phase;
		}

		// ----- Region 1's timber frames (2026-11-26, the user: decks hung in the air over posts that did not reach
		// them - "말이 되는 구조" - and the structures may be more intricate: the trooper has the power for it).
		// A storey is post and beam: four posts, two girders lying across their tops, the deck on the girders. -----

		/** Four alike round (Cx, Cz), OffX and OffZ out, numbered _1.._4 (x first, then z). */
		void Four(const FString& Name, float Cx, float Cz, float OffX, float OffZ, float Y, FVector Size, bool bKey = false)
		{
			int32 N = 0;
			for (float X : { -OffX, OffX })
				for (float Z : { -OffZ, OffZ })
					Block(*FString::Printf(TEXT("%s_%d"), *Name, ++N), EM::Wood, FVector(Cx + X, Y, Cz + Z), Size).bKey = bKey;
		}
		/** Two girders Off either side of (Cx, Cz), lying along x (or along z): Long by Thick (up) by Wide. */
		void Girders(const FString& Name, float Cx, float Cz, float Off, float Y, float Long, float Thick, float Wide, bool bAlongZ = false)
		{
			int32 N = 0;
			for (float O : { -Off, Off })
				Block(*FString::Printf(TEXT("%s_%d"), *Name, ++N), EM::Wood,
					bAlongZ ? FVector(Cx + O, Y, Cz) : FVector(Cx, Y, Cz + O), bAlongZ ? FVector(Wide, Thick, Long) : FVector(Long, Thick, Wide));
		}
		// Building prefabs (2026-11-26, the user: "건물 프리팹을 더 추가 제작하고 다수의 건물을 배치"): from 1-2 on a
		// stage is several buildings, all standing on what the stage's key holds up - so the key still drops the lot.

		/**
		 * A post-and-beam storey on BaseY round (Cx, Cz): four posts OffX / OffZ out, two girders across their tops
		 * (0.3 m proud of the deck at each end; along x, or along z), the deck (x, thickness, z) on the girders.
		 * A watchtower is two of these, one on the other; a lookout one small one. Returns the deck's top.
		 * Blocks: <Name>_Post_1..4, <Name>_Girder_1..2, <Name>_Deck.
		 */
		float Storey(const FString& Name, float Cx, float Cz, float BaseY, float OffX, float OffZ, float PostW, float PostH,
			FVector Deck, float GirderThick = 0.3f, bool bAlongZ = false)
		{
			Four(Name + TEXT("_Post"), Cx, Cz, OffX, OffZ, BaseY + PostH * 0.5f, FVector(PostW, PostH, PostW));
			Girders(Name + TEXT("_Girder"), Cx, Cz, bAlongZ ? OffX : OffZ, BaseY + PostH + GirderThick * 0.5f,
				(bAlongZ ? Deck.Z : Deck.X) + 0.6f, GirderThick, FMath::Max(PostW * 0.8f, 0.4f), bAlongZ);
			const float DeckY = BaseY + PostH + GirderThick + Deck.Y * 0.5f;
			Block(*(Name + TEXT("_Deck")), EM::Wood, FVector(Cx, DeckY, Cz), Deck);
			return DeckY + Deck.Y * 0.5f;
		}
		/**
		 * A stilt watchtower standing on the ground behind (or in front of) a stage's main building (2026-11-26, the
		 * user: two or more building prefabs a level, "앞 뒤로 설치"): 1-2's tower - four legs, a banded first floor
		 * (the key: 40), a post-and-beam storey on it, girders along z so a line through the middle stays open. OffX is
		 * how far its legs stand either side. Returns the top deck's height (6.3). Its own ladder up the back.
		 */
		float StiltTower(const FString& Name, float Cx, float Cz, float OffX = 1.5f, bool bHut = false, int32 LadderSide = 2)
		{
			Four(Name + TEXT("_Leg"), Cx, Cz, OffX, 1.5f, 1.5f, FVector(0.9f, 3, 0.9f));
			Key(*(Name + TEXT("_Floor")), EM::Wood, FVector(Cx, 3.2f, Cz), FVector(2.f * OffX + 1.6f, 0.4f, 4.6f));
			// (No storey on it after all: the 24-bearing replay showed a storey can come to rest on the legs when the floor
			// goes, its guard still standing, and that it stands in the lines to the main building from behind. So the
			// guard stands on the banded floor itself - gone with it - in a guard hut, or in the open where a hut would
			// block the lines down a gate. Returns the floor's top.)
			if (bHut) Hut(Name + TEXT("_Hut"), Cx, Cz, 3.4f);
			Ladder(*(Name + TEXT("_Floor")), LadderSide, 0.f, 0.f, 0.9f);
			return 3.4f;
		}
		/**
		 * Three or more buildings a stage from 1-3 on (2026-11-26, the user: "1-3부터 3개 이상으로 늘리자"): a stilt
		 * watchtower in front of the main building and one behind it, both on the z axis through the middle, a guard
		 * on each (Target_Front, Target_Back). Their legs stand OffX either side, so the lines to the main building's
		 * key pass between them under the floor; their two banded floors in one line along z (x 0, about 3.2 m up) are
		 * 80, a Normal kick for both once the main building is down. So the stage is two moves (MinMoves 2): the main
		 * key, then the towers - three when the towers are taken one by one.
		 */
		void FrontAndBack(float Z, float OffX, float BackZ = 0.f)
		{
			Target(TEXT("Target_Front"), ETargetKind::Grunt, FVector(0, StiltTower(TEXT("Front"), 0, -Z, OffX, false, 3), -Z));
			const float Zb = BackZ > 0.f ? BackZ : Z;
			Target(TEXT("Target_Back"), ETargetKind::Grunt, FVector(0, StiltTower(TEXT("Back"), 0, Zb, OffX), Zb));
			S.MinMoves = 2;
		}
		/**
		 * A guard hut on BaseY: four slender posts and a plank roof straight on them, Wide square. Someone stands in
		 * it or on it. Returns the roof's top. Blocks: <Name>_Post_1..4, <Name>_Roof.
		 */
		float Hut(const FString& Name, float Cx, float Cz, float BaseY, float PostH = 1.8f, float Wide = 1.8f)
		{
			const float Off = Wide * 0.5f - 0.2f;
			Four(Name + TEXT("_Post"), Cx, Cz, Off, Off, BaseY + PostH * 0.5f, FVector(0.4f, PostH, 0.4f));
			Block(*(Name + TEXT("_Roof")), EM::Wood, FVector(Cx, BaseY + PostH + 0.15f, Cz), FVector(Wide, 0.3f, Wide));
			return BaseY + PostH + 0.3f;
		}

		/**
		 * A ladder up to a deck (look only: FEFPDressDef): its top at the deck's edge on a side (0 +x, 1 -x, 2 +z,
		 * 3 -z), Along m off that edge's middle, its foot Lean m further out on what lies below at FootY.
		 */
		void Ladder(const TCHAR* Deck, int32 Side, float Along, float FootY, float Lean)
		{
			FEFPBlockDef* D = S.Blocks.FindByPredicate([Deck](const FEFPBlockDef& B) { return B.Name == Deck; });
			if (!ensure(D)) return;
			const bool bX = Side < 2;
			const FVector Out = bX ? FVector(Side == 0 ? 1 : -1, 0, 0) : FVector(0, 0, Side == 2 ? 1 : -1);
			const FVector Tangent = bX ? FVector(0, 0, 1) : FVector(1, 0, 0);
			const float Edge = (bX ? D->Size.X : D->Size.Z) * 0.5f + 0.08f;
			const FVector Top = Out * Edge + Tangent * Along + FVector(0, D->Size.Y * 0.5f, 0);
			const FVector Foot = Out * (Edge + Lean) + Tangent * Along + FVector(0, FootY - D->Center.Y, 0);
			FEFPDressDef& L = D->Dress.AddDefaulted_GetRef();
			L.Kind = FEFPDressDef::EKind::Ladder;
			L.From = Foot;
			L.To = Top + (Top - Foot).GetSafeNormal() * 0.35f; // (a little proud of the deck, to step off)
			L.Width = 0.55f;
		}

		// ----- The region's building prefabs, placed anywhere (2026-12-03, the user: 1-6..1-10 out of the buildings
		// already made, two or more a stage). Each builds what its stage first had - 1-1's hideout, 1-2's watchtower,
		// 1-3's stone bridge, 1-4's stone gate - round (Cx, Cz), its blocks' and targets' names prefixed with P (none
		// in the stage it came from, so those stages are what they were). -----

		/** 1-1's three hideouts stacked: four banded wood pillars (two in a line, 80, drop it all), the wood slab, two
		 *  post-and-beam storeys (decks at 7.7 and 10.4 m), ladders up the back. Blocks only: HideoutGuards puts its three. */
		void Hideout(const FString& P, float Cx, float Cz)
		{
			Four(P + TEXT("Pillar_Wood"), Cx, Cz, 1.5f, 1.5f, 2, FVector(1, 4, 1), true);
			Block(*(P + TEXT("Slab_Wood")), EM::Wood, FVector(Cx, 4.25f, Cz), FVector(5, 0.5f, 5));
			Four(P + TEXT("Post_F2"), Cx, Cz, 1.2f, 1.2f, 5.75f, FVector(0.8f, 2.5f, 0.8f));
			Girders(P + TEXT("Girder_F2"), Cx, Cz, 1.2f, 7.175f, 4.2f, 0.35f, 0.6f);
			Block(*(P + TEXT("Roof_F2")), EM::Wood, FVector(Cx, 7.525f, Cz), FVector(3.4f, 0.35f, 3.4f));
			Four(P + TEXT("Post_F3"), Cx, Cz, 0.95f, 0.95f, 8.75f, FVector(0.6f, 2.1f, 0.6f));
			Girders(P + TEXT("Girder_F3"), Cx, Cz, 0.95f, 9.95f, 3.4f, 0.3f, 0.45f);
			Block(*(P + TEXT("Roof_F3")), EM::Wood, FVector(Cx, 10.25f, Cz), FVector(2.7f, 0.3f, 2.7f));
			Ladder(*(P + TEXT("Slab_Wood")), 2, 0.f, 0.f, 1.1f);
			Ladder(*(P + TEXT("Roof_F2")), 2, -0.9f, 4.5f, 0.6f);
			Ladder(*(P + TEXT("Roof_F3")), 2, 0.7f, 7.7f, 0.25f);
		}
		void HideoutGuards(const FString& P, float Cx, float Cz)
		{
			Target(*(P + TEXT("Target_A")), TK::Grunt, FVector(Cx - 1.9f, 4.5f, Cz));
			Target(*(P + TEXT("Target_F2")), TK::Grunt, FVector(Cx, 7.7f, Cz));
			Target(*(P + TEXT("Target_Top")), TK::Grunt, FVector(Cx, 10.4f, Cz));
		}

		/**
		 * 1-2's stilt watchtower (Side "W" / "E" names it): four lashed-log legs, the banded first floor (40) at 3.2 m,
		 * a post-and-beam storey, girders along z. Tall: a second floor and a glass deck on top (8.55 m), three guards;
		 * else the glass deck on the first storey, two. Turn (+1 / -1) mirrors where the guards and ladders stand.
		 */
		void Watchtower(const FString& P, const TCHAR* Side, float X, float Z, float Turn, bool bTall)
		{
			const auto Name = [&](const TCHAR* What) { return FString::Printf(TEXT("%s%s_%s"), *P, What, Side); };
			const auto Guard = [&](const TCHAR* Where) { return FString::Printf(TEXT("%sTarget_%s_%s"), *P, Side, Where); };
			const int32 Away = Turn > 0.f ? 3 : 2, Toward = Turn > 0.f ? 2 : 3; // (the ladder sides: -z / +z)
			Four(Name(TEXT("Leg")), X, Z, 1.5f, 1.5f, 1.5f, FVector(0.9f, 3, 0.9f));
			Key(*Name(TEXT("Floor1")), EM::Wood, FVector(X, 3.2f, Z), FVector(4.6f, 0.4f, 4.6f));
			Four(Name(TEXT("Post")), X, Z, 1.3f, 1.3f, 4.55f, FVector(0.6f, 2.3f, 0.6f));
			Girders(Name(TEXT("Girder1")), X, Z, 1.3f, 5.85f, 4.4f, 0.3f, 0.45f, true);
			Ladder(*Name(TEXT("Floor1")), Away, 0.f, 0.f, 0.9f);
			// (two towers mirror their targets across the row so neither side of it is empty)
			Target(*Guard(TEXT("Floor1")), TK::Grunt, FVector(X, 3.4f, Z + 1.6f * Turn));
			if (bTall)
			{
				Block(*Name(TEXT("Floor2")), EM::Wood, FVector(X, 6.2f, Z), FVector(3.8f, 0.4f, 3.8f));
				Four(Name(TEXT("PostTop")), X, Z, 1.f, 1.f, 7.25f, FVector(0.5f, 1.7f, 0.5f));
				Girders(Name(TEXT("Girder2")), X, Z, 1.f, 8.25f, 3.8f, 0.3f, 0.4f, true);
				Block(*Name(TEXT("Deck")), EM::Glass, FVector(X, 8.55f, Z), FVector(3.2f, 0.3f, 3.2f));
				Ladder(*Name(TEXT("Floor2")), Away, -0.6f, 3.4f, 0.3f);
				Ladder(*Name(TEXT("Deck")), Toward, 0.f, 6.4f, 0.2f);
				Target(*Guard(TEXT("Floor2")), TK::Grunt, FVector(X, 6.4f, Z - 0.9f * Turn));
				Target(*Guard(TEXT("Top")), TK::Grunt, FVector(X, 8.7f, Z + 0.6f * Turn));
			}
			else
			{
				Block(*Name(TEXT("Deck")), EM::Glass, FVector(X, 6.15f, Z), FVector(3.8f, 0.3f, 3.8f));
				Ladder(*Name(TEXT("Deck")), Away, 0.6f, 3.4f, 0.3f);
				Target(*Guard(TEXT("Top")), TK::Exposed, FVector(X, 6.3f, Z + 0.6f * Turn));
			}
		}

		/**
		 * 1-3's stone bridge along x: four banded wood piers at x ±4.5, z ±1.2 (two in a line, 80), a wooden stringer
		 * under each row (a level kick down one drops that side), the stone deck (10.6 × 3.6 m, 4.3 m up), a two-storey
		 * watchtower in its middle with the armoured one on its roof 9.8 m up, a guard hut either end. Four guards.
		 */
		void Bridge(const FString& P, float Cx, float Cz)
		{
			for (float X : { -4.5f, 4.5f })
				for (float Z : { -1.2f, 1.2f })
					Key(*FString::Printf(TEXT("%sPier_%s%s"), *P, X < 0 ? TEXT("L") : TEXT("R"), Z < 0 ? TEXT("F") : TEXT("B")),
						EM::Wood, FVector(Cx + X, 1.8f, Cz + Z), FVector(1, 3.6f, 1));
			for (float Z : { -1.2f, 1.2f })
				Key(*FString::Printf(TEXT("%sStringer_%s"), *P, Z < 0 ? TEXT("F") : TEXT("B")), EM::Wood, FVector(Cx, 3.8f, Cz + Z), FVector(10.6f, 0.4f, 0.6f));
			Block(*(P + TEXT("Bridge_Stone")), EM::Stone, FVector(Cx, 4.3f, Cz), FVector(10.6f, 0.6f, 3.6f));
			const float TowerFloor = Storey(P + TEXT("Tower"), Cx, Cz, 4.6f, 1.2f, 1.2f, 0.6f, 2.1f, FVector(3, 0.3f, 3));
			Storey(P + TEXT("Tower_Up"), Cx, Cz, TowerFloor, 1.f, 1.f, 0.5f, 1.9f, FVector(2.6f, 0.3f, 2.6f));
			Hut(P + TEXT("Hut_W"), Cx - 3.4f, Cz, 4.6f);
			Hut(P + TEXT("Hut_E"), Cx + 3.4f, Cz, 4.6f);
			Ladder(*(P + TEXT("Bridge_Stone")), 0, 0.f, 0.f, 1.f);
			Ladder(*(P + TEXT("Tower_Deck")), 3, 0.f, 4.6f, 0.2f);
			Ladder(*(P + TEXT("Tower_Up_Deck")), 2, 0.6f, 7.3f, 0.1f);
			Ladder(*(P + TEXT("Hut_E_Roof")), 3, 0.f, 4.6f, 0.5f);
			Target(*(P + TEXT("Target_Armored")), TK::Armored, FVector(Cx, 9.8f, Cz));
			Target(*(P + TEXT("Target_Hut_W")), TK::Grunt, FVector(Cx - 3.4f, 4.6f, Cz));
			Target(*(P + TEXT("Target_Hut_E")), TK::Grunt, FVector(Cx + 3.4f, 4.6f, Cz));
			Target(*(P + TEXT("Target_Roof_E")), TK::Grunt, FVector(Cx + 3.4f, 6.7f, Cz));
		}

		/**
		 * 1-4's stone gate: four banded wood gate posts at x ±1.8, z ±1.2, 5.6 m (two in a line, 80), the rock-filled
		 * stone lintel (8 m) on them, a two-storey watchtower on it (its lower deck stone), the big one standing in the
		 * gateway underneath - the lintel comes down on it. Three: the big one, the gate guard, the top guard.
		 */
		void Gate(const FString& P, float Cx, float Cz)
		{
			for (float X : { -1.8f, 1.8f })
				for (float Z : { -1.2f, 1.2f })
					Key(*FString::Printf(TEXT("%sGate_Post_%s%s"), *P, X < 0 ? TEXT("L") : TEXT("R"), Z < 0 ? TEXT("F") : TEXT("B")),
						EM::Wood, FVector(Cx + X, 2.8f, Cz + Z), FVector(1, 5.6f, 1));
			Block(*(P + TEXT("Lintel_Stone")), EM::Stone, FVector(Cx, 6.1f, Cz), FVector(8, 1, 3.4f));
			const float WatchFloor = Storey(P + TEXT("Watch"), Cx, Cz, 6.6f, 1.4f, 1.f, 0.6f, 2.1f, FVector(3.4f, 0.3f, 2.6f));
			// (2026-11-27, the user: region 1 wood first, stone a little more from 1-3 to the boss - the watchtower's
			// lower deck is stone too, two stone pieces with the lintel; the keys are still the wooden gate posts)
			const FString WatchDeck = P + TEXT("Watch_Deck");
			if (FEFPBlockDef* Deck = S.Blocks.FindByPredicate([&WatchDeck](const FEFPBlockDef& D) { return D.Name == WatchDeck; }))
				Deck->Material = EM::Stone;
			Storey(P + TEXT("Top"), Cx, Cz, WatchFloor, 1.f, 1.f, 0.45f, 1.8f, FVector(2.5f, 0.25f, 2.4f), 0.25f);
			Ladder(*(P + TEXT("Lintel_Stone")), 2, 1.9f, 0.f, 1.3f);
			Ladder(*(P + TEXT("Watch_Deck")), 2, -1.2f, 6.6f, 0.3f);
			Ladder(*(P + TEXT("Top_Deck")), 3, 0.f, 9.3f, 0.02f);
			Target(*(P + TEXT("Target_Big")), TK::Big, FVector(Cx, 0, Cz));
			Target(*(P + TEXT("Target_Gate")), TK::Grunt, FVector(Cx + 3.05f, 6.6f, Cz));
			Target(*(P + TEXT("Target_Top")), TK::Grunt, FVector(Cx, 11.6f, Cz));
		}
	};

	// (No hint line any more: the stages used to carry one shown under the title, which spelt out the solution;
	// taken out 2026-11-19 at the user's word.)
	// Only a stage whose solution takes more than one attempt (the bosses) sets MinMoves.
	FEFPStageDef& NewStage(TArray<FEFPStageDef>& All, const TCHAR* Code, const TCHAR* Name)
	{
		FEFPStageDef& S = All.AddDefaulted_GetRef();
		S.Code = Code; S.DisplayName = Name;
		S.Region = Code[0] == TEXT('1') ? 1 : 2;
		return S;
	}

	TArray<FEFPStageDef> BuildAll()
	{
		TArray<FEFPStageDef> All;
		// v5 layouts (docs/스테이지배치.md, 2026-11-21). The ordinary stages no longer spread their structures out
		// side by side: they stack them, two or three storeys, with a target on every storey's floor, so cutting one
		// key - the two bottom posts in a line, a lower floor, a tank, the katana's three posts - brings everything above
		// down. A Normal gauge does it in one go from any of the 24 bearings (MinMoves 1: every one is a Strike stage).
		// The pieces keep their v2/v3 sizes; the bosses are v2's. Every block plays: a support (its fall is the
		// solution), a floor, or a drum; the ones that do their share on their own wear hazard bands (bKey). A painted
		// work zone frames each stage but the bosses. Bearings in the comments are the doc's: 0° = the default front
		// (-Z), 90° = +X, 180° = +Z, 270° = -X.

		// ----- 1-1 무인도 은신처 (introduce: one move from anywhere) -----
		{
			// Three hideouts stacked (v2's and two small ones): the ground floor's stone slab carries the first storey,
			// its roof the second. Two ground posts in a line (80) drop all three storeys; so does a kick into the
			// slab's side (90, the widest target); a Normal cut takes the posts too. No drum, no palisade any more.
			// 2026-11-26 (the user: structures that make sense, and more intricate): the ground storey is as it was -
			// the four banded pillars and the stone-laden slab, the keys every test line goes by - and the two storeys on
			// it are post and beam now: posts, two girders across their tops (along x), the deck on the girders. The
			// decks' tops are 7.7 and 10.4 m (19 blocks). Ladders run up the back (+z), slab to deck to deck.
			FBuilder B{ NewStage(All, TEXT("1-1"), TEXT("무인도 은신처")) };
			B.S.bZone = true;
			// (the slab wood since 2026-11-27, the user: "처음에는 나무 위주로 넣고 1-3부터 돌 조금씩" - a +0 kick can't break stone)
			B.Hideout(TEXT(""), 0, 0);
			B.Target(TEXT("Target_A"), TK::Grunt, FVector(-1.9f, 4.5f, 0));
			// (2026-11-26, the user: two building prefabs a level, front and back: a stilt watchtower 7 m behind the
			// hideout, and the second slab guard stands on it - Target_Back, a second move unless the first takes both)
			B.Target(TEXT("Target_Back"), TK::Grunt, FVector(0, B.StiltTower(TEXT("Back"), 0, 7.f, 3.f), 7.f)); // (legs 3 m out: clear of the lines down the pillars)
			B.Target(TEXT("Target_F2"), TK::Grunt, FVector(0, 7.7f, 0));
			B.Target(TEXT("Target_Top"), TK::Grunt, FVector(0, 10.4f, 0));
		}

		// ----- 1-2 해안 망루 (apply: height pierces floors) -----
		{
			// Two stilt watchtowers in a row along x (2026-11-26, the user: the rock "posts" under wooden storeys looked
			// absurd - the tower must look like it stands on what holds it up - and from 1-2 on, two similar towers in a
			// line, cleared in one or two moves). All wood, built like one: thick lashed-log stilts, each storey narrower
			// and on slimmer posts than the one below (4.6 -> 3.8 -> 3.2 m). The west tower has three storeys, the east
			// one two (the same tower a storey short: 25 blocks keeps the star bands apart). Each tower's banded first
			// floor (40) drops what stands on it; the two at the same height in one line along x are 80, so a Normal kick
			// (100) along the row takes both towers at once - the one-move answer (MinMoves 1: ★3) - and from across the
			// row it is a kick a tower (★2). Diving down through the west top - glass 15, a grunt 10, floor 2 40, floor 1
			// 40 - is 105, a hands-off glide's height (×1.06). The floor-1 grunts stand off the row's middle line so the
			// kick along it doesn't pay for them.
			FBuilder B{ NewStage(All, TEXT("1-2"), TEXT("해안 망루")) };
			B.S.bZone = true;
			// 2026-11-26, later the same day (the user: structures that make sense, more intricate): every storey above
			// the banded first floor is post and beam - the posts 0.3 m shorter and two girders across their tops under
			// the deck, so every floor and deck stays where it was (31 blocks). The girders lie along z, across the
			// row: the dive through the west top comes down between them (it slants 1.4 m along z on its way down).
			// Ladders go up between the girder ends, clear of each floor's grunt. (FBuilder::Watchtower)
			B.Watchtower(TEXT(""), TEXT("W"), -3.5f, 0.f, 1.f, true);
			B.Watchtower(TEXT(""), TEXT("E"), 3.5f, 0.f, -1.f, false);
		}

		// ----- 1-3 돌다리 (twist: the armoured on top) -----
		{
			// v2's bridge with a two-storey watchtower in its middle, the armoured one on its roof 9.8 m up, and v3's two
			// huts either side. The same end's two piers (80, from 0°/180°), the same row's two (80, from 90°/270°) or the
			// bridge's side (90) drop the lot; the armoured one dies of the 10 m fall. The catch: kick the armoured one
			// on top and the kick stops there.
			FBuilder B{ NewStage(All, TEXT("1-3"), TEXT("돌다리")) };
			B.S.bZone = true;
			B.Bridge(TEXT(""), 0, 0); // (FBuilder::Bridge: what follows is how it came to be)
			// (2026-11-27, the user: a +0 kick can't break stone, and from the sides - 75°/105°/255°/285° - no two piers
			// line up: "나무 받침 추가". The bridge now lies on two wooden stringers, one along each row of piers, the piers
			// 0.4 m shorter under them - so a kick from the side runs down a stringer and drops that side.)
			// 2026-11-26 (the user: structures that make sense and more intricate, then "다수의 건물을 배치"): the bridge
			// is 14.6 m now, 4 m longer on the same four piers (its ends run 2.3 m out past them, braced), and carries
			// five buildings in a row: the post-and-beam watchtower in the middle (two storeys, its decks at 7.3 and
			// 9.8 m as before, the armoured one on top) and four guard huts, the inner pair taller. Someone in or on
			// every one (39 blocks). The piers and so every solution line are where they were. A ladder up the east
			// end, up the tower, and to the two roofs that are stood on.
			// (Later the same day, the user: two or more building prefabs a level, front and back. The bridge is 10.6 m
			// again with the tower and two huts - the score budget has no room for five buildings and a second prefab -
			// and a stilt watchtower stands 6.5 m behind it with the fifth guard on top: Target_Back.)
			// (2026-11-26, the user: three or more buildings from 1-3 on - a second stilt tower in front, mirroring the
			// back one: the pier lines run outside its legs, x ±4.5 against its floor's ±2.3)
			B.FrontAndBack(6.5f, 1.5f);
		}

		// ----- 1-4 돌문 요새 (combine: the big one under the weight) -----
		{
			// A four-post gatehouse: a stone lintel (about 2,000 kg) on four banded posts with a watchtower on it, the big
			// one right in the middle underneath. Two posts in a line - the side pairs pass beside the big one, the
			// front and back pairs over its head (3.3-5.0 m) - and lintel and tower come down on it; the three above
			// fall. The catch: kick the big one and the kick stops (two direct hits kill it). v3/v4's barracks, drum
			// and armoured guards are gone.
			FBuilder B{ NewStage(All, TEXT("1-4"), TEXT("돌문 요새")) };
			B.S.bZone = true;
			B.Gate(TEXT(""), 0, 0); // (FBuilder::Gate: what follows is how it came to be)
			// 2026-11-26 (the user: structures that make sense and more intricate, then "다수의 건물을 배치"): the lintel
			// is a rock-filled log crib 8 m long now (about 3,300 kg), 3 m longer on the same four posts, and carries
			// three buildings: the post-and-beam watchtower in the middle, two storeys (decks at 9.3 and 11.6 m), and a
			// lookout turret on each end (a small storey of the same make, its deck at 8.8 m). One guard under the east
			// turret, one on the west turret, one on the tower's top (33 blocks). The gate posts and so every solution
			// line are where they were. Ladders up the back, clear of the gateway.
			// (2026-11-27, the user: region 1 wood first, stone a little more from 1-3 to the boss - 1-4's watchtower's
			// lower deck is stone too, two stone pieces with the lintel; the keys are still the wooden gate posts)
			// (Later the same day, the user: two or more building prefabs a level, front and back. The turrets gave
			// their share of the score budget to a wide stilt watchtower 7 m behind the gate - its legs 3 m either side,
			// clear of the lines down the gate posts - with one guard on top: Target_Back.)
			// (2026-11-26, the user: three or more buildings from 1-3 on - the same wide tower in front too; the lines
			// to the gate posts pass between its legs, over its floor)
			B.FrontAndBack(7.f, 3.f);
		}

		// ----- 1-5 데몬 불 (boss) -----
		// 2026-11-25, the user: the first boss is the Demon Bull (PolyReady's, brought over from NobleThief with its
		// retargeted clips). Its weak point is its head, and two blows to it bring it down; what guards the head is
		// the demon itself, swinging its club to and fro before its face. (Before: the v2 kaiju stand-in, a chest and
		// a shell weak point behind sliding stone plates.)
		{
			FEFPStageDef& S = NewStage(All, TEXT("1-5"), TEXT("데몬 불"));
			S.bBoss = true;
			// 2026-11-26, the user: the two blows are no longer both the head's. Its weak points are its head and its
			// weapon, one blow each, in either order; the part that is struck vanishes (the demon reels: at a loss
			// without its head, nursing its hand on one knee without its weapon) and it goes down when both are gone.
			// The club still swings before the face and still stops a kick - but a kick that meets it breaks it.
			S.MinMoves = 2; // one blow for the weapon, one for the head
			// It turns to face the train while scouting and holds still from the sortie on (v2): the head is always
			// towards the trooper, the same answer from every side (AEFPStage::TurnToward).
			S.bFacesSortie = true;
			S.Boss = EEFPBossModel::DemonBull;
			S.BossAt = FVector(0, 0, 4.5f);
			FBuilder B{ S };
			// Where its head is at rest (the boss puts it on the head bone from then on: AEFPBoss); 17 m tall to the
			// horn tips, the head 10.5 m up, hunched 9 m out in front of its hips.
			B.WeakPoint(TEXT("WeakPoint_Head"), FVector(-0.07f, 10.55f, -4.43f), 1.2f);
			S.Targets.Last().bOnBoss = true;
			// The weapon's weak point rides the haft's middle, inside the club's box (the boss puts it there).
			B.WeakPoint(TEXT("WeakPoint_Weapon"), FVector(-0.07f, 8.f, -6.5f), 0.4f);
			S.Targets.Last().bBossWeapon = true;
			// The club: the length of its haft (8.9 m), 1 m wide; swung before the face so that it passes up to 2.6 m to
			// either side of the head's middle - the head shows when it is 1.7 m off (half its width and the head's
			// radius), about half the time, twice a swing.
			FEFPBlockDef& Club = B.Block(TEXT("Club"), EM::Stone, FVector(-0.07f, 8.f, -6.5f), FVector(1.f, 8.9f, 0.9f));
			B.Mover(Club, 2.6f, 4.5f, 0.f, TEXT("곤봉"));
			Club.bBossClub = true;
		}

		// ----- 1-6 .. 1-10 (2026-12-03, the user: after the 1-5 boss the run goes on to 1-10, every stage two or more
		// of the buildings already made, the island theme kept, some on two middle-sized islands; 1-10 an ordinary
		// stage). Each building falls to its own key as in the stage it came from, so a stage is a move a building
		// (MinMoves) unless a line takes two; three attempts are the budget. -----
		auto MiddleIsland = [](float X, float Z, float FlatM, float Phase)
		{
			FEFPIslandDef I;
			I.X = X; I.Z = Z; I.FlatM = FlatM; I.BeachScale = 0.25f; I.Phase = Phase;
			return I;
		};

		// ----- 1-6 쌍둥이 섬 (two islands: a building each) -----
		{
			// 1-1's hideout on the west island, 1-2's tall watchtower on the east one, 28 m apart over open water. Two
			// moves: the hideout's two pillars in a line (80), the tower's banded first floor (40). Pushed off its island
			// a guard rings out in the sea.
			FBuilder B{ NewStage(All, TEXT("1-6"), TEXT("쌍둥이 섬")) };
			B.S.bZone = true;
			B.S.MinMoves = 2;
			B.S.Islands = { MiddleIsland(-14.f, 0.f, 6.5f, 0.f), MiddleIsland(14.f, 0.f, 6.5f, 2.4f) };
			B.Hideout(TEXT(""), -14.f, 0.f);
			B.HideoutGuards(TEXT(""), -14.f, 0.f);
			B.Watchtower(TEXT(""), TEXT("E"), 14.f, 0.f, -1.f, true);
		}

		// ----- 1-7 다리 건너 성문 (the big island: bridge in front, gate behind) -----
		{
			// 1-3's stone bridge 6.5 m in front, 1-4's stone gate 6.5 m behind, both along x. Two moves: two piers in a
			// line (or the stringers), two gate posts in a line over or beside the big one.
			FBuilder B{ NewStage(All, TEXT("1-7"), TEXT("다리 건너 성문")) };
			B.S.bZone = true;
			B.S.MinMoves = 2;
			B.Bridge(TEXT(""), 0.f, -6.5f);
			B.Gate(TEXT(""), 0.f, 6.5f);
		}

		// ----- 1-8 세 망루 (1-2's row, one tower longer) -----
		{
			// Three watchtowers in a row along x, 7 m apart (1-2's spacing): tall, short, tall. Their three banded first
			// floors in one line are 120 - a Good kick along the row takes all three (MinMoves 1), a Normal one two; from
			// across the row it is a kick a tower.
			FBuilder B{ NewStage(All, TEXT("1-8"), TEXT("세 망루")) };
			B.S.bZone = true;
			B.Watchtower(TEXT(""), TEXT("W"), -7.f, 0.f, 1.f, true);
			B.Watchtower(TEXT(""), TEXT("M"), 0.f, 0.f, -1.f, false);
			B.Watchtower(TEXT(""), TEXT("E"), 7.f, 0.f, 1.f, true);
		}

		// ----- 1-9 건너편 섬 (two islands: the bridge and the gate) -----
		{
			// 1-3's bridge on the south-west island, 1-4's gate on the north-east one, 30 m apart corner to corner (flat wide enough for each one's work zone). Two
			// moves, one an island.
			FBuilder B{ NewStage(All, TEXT("1-9"), TEXT("건너편 섬")) };
			B.S.bZone = true;
			B.S.MinMoves = 2;
			B.S.Islands = { MiddleIsland(-13.f, -7.f, 8.8f, 1.1f), MiddleIsland(13.f, 7.f, 7.8f, 3.3f) };
			B.Bridge(TEXT(""), -13.f, -7.f);
			B.Gate(TEXT(""), 13.f, 7.f);
		}

		// ----- 1-10 최후의 요새 (the run's last stage: ordinary, the user 2026-12-03) -----
		{
			// 1-4's gate in front and 1-2's two watchtowers in a row behind it (x ±3.5, 7 m back). The gate posts, then
			// the towers - both in one Normal kick along their row, else one each: two or three moves.
			FBuilder B{ NewStage(All, TEXT("1-10"), TEXT("최후의 요새")) };
			B.S.bZone = true;
			B.S.MinMoves = 2;
			B.Gate(TEXT(""), 0.f, -3.5f);
			B.Watchtower(TEXT(""), TEXT("W"), -3.5f, 5.f, 1.f, true);
			B.Watchtower(TEXT(""), TEXT("E"), 3.5f, 5.f, -1.f, true);
		}

		return All;
	}
}

int32 FEFPStageDef::ExposedCount() const
{
	int32 N = 0;
	for (const FEFPTargetDef& T : Targets) if (T.Kind == ETargetKind::Exposed) N++;
	return N;
}

namespace
{
	float TopOf(const FEFPBlockDef& D) { return D.Center.Y + D.Size.Y * 0.5f; }
	float BottomOf(const FEFPBlockDef& D) { return D.Center.Y - D.Size.Y * 0.5f; }
	/** Whether (X, Z) lies over the block's footprint. */
	bool Over(const FEFPBlockDef& D, double X, double Z)
	{
		return FMath::Abs(X - D.Center.X) <= D.Size.X * 0.5 && FMath::Abs(Z - D.Center.Z) <= D.Size.Z * 0.5;
	}
	bool FootprintsMeet(const FEFPBlockDef& A, const FEFPBlockDef& B)
	{
		return FMath::Abs(A.Center.X - B.Center.X) < (A.Size.X + B.Size.X) * 0.5 && FMath::Abs(A.Center.Z - B.Center.Z) < (A.Size.Z + B.Size.Z) * 0.5;
	}
}

namespace EFPStages
{
	FEFPFraming Framing(const FEFPStageDef& Stage, int32 Index)
	{
		FEFPFraming F;
		if (!Stage.Blocks.IsValidIndex(Index)) return F;
		const FEFPBlockDef& B = Stage.Blocks[Index];
		if (B.bMover || B.bBossClub) return F;
		const float Touch = 0.03f; // (one stands on the other)
		if (EFPShape::IsPost(B.Size))
		{
			// A post: braces up to what stands on it, each way that runs on far enough from the post's side. Under a
			// girder that is along the girder only; under a deck or a slab, every way there is room.
			for (const FEFPBlockDef& A : Stage.Blocks)
			{
				if (&A == &B || FMath::Abs(BottomOf(A) - TopOf(B)) > Touch || !Over(A, B.Center.X, B.Center.Z)) continue;
				const float Reach = FMath::Clamp(B.Size.Y * 0.3f, 0.4f, 0.9f);
				const float Room[4] = {
					(A.Center.X + A.Size.X * 0.5f) - (B.Center.X + B.Size.X * 0.5f), (B.Center.X - B.Size.X * 0.5f) - (A.Center.X - A.Size.X * 0.5f),
					(A.Center.Z + A.Size.Z * 0.5f) - (B.Center.Z + B.Size.Z * 0.5f), (B.Center.Z - B.Size.Z * 0.5f) - (A.Center.Z - A.Size.Z * 0.5f) };
				// (and no further than two fifths of the way to the next post under the same thing: two braces never cross)
				float Clear[4] = { 1e6f, 1e6f, 1e6f, 1e6f };
				for (const FEFPBlockDef& P : Stage.Blocks)
				{
					if (&P == &B || !EFPShape::IsPost(P.Size) || FMath::Abs(TopOf(P) - TopOf(B)) > Touch) continue;
					const float Dx = P.Center.X - B.Center.X, Dz = P.Center.Z - B.Center.Z;
					const float GapX = FMath::Abs(Dx) - (P.Size.X + B.Size.X) * 0.5f, GapZ = FMath::Abs(Dz) - (P.Size.Z + B.Size.Z) * 0.5f;
					if (FMath::Abs(Dz) < 0.5f && GapX > 0.f) Clear[Dx > 0.f ? 0 : 1] = FMath::Min(Clear[Dx > 0.f ? 0 : 1], GapX);
					if (FMath::Abs(Dx) < 0.5f && GapZ > 0.f) Clear[Dz > 0.f ? 2 : 3] = FMath::Min(Clear[Dz > 0.f ? 2 : 3], GapZ);
				}
				for (int32 I = 0; I < 4; I++)
				{
					const float Can = FMath::Min3(Reach, Room[I], Clear[I] * 0.4f);
					F.Brace[I] = Can >= 0.35f ? Can : 0.f;
				}
				break;
			}
			return F;
		}
		// A deck or a slab: on girders (its joists then cross them), or straight on posts (its own girders run over them,
		// along its longer side).
		auto AddOnce = [](TArray<float>& At, float V)
		{
			for (const float Have : At) if (FMath::Abs(Have - V) < 0.1f) return;
			At.Add(V);
		};
		TArray<float> AtX, AtZ;
		for (const FEFPBlockDef& P : Stage.Blocks)
		{
			if (&P == &B || FMath::Abs(TopOf(P) - BottomOf(B)) > Touch) continue;
			if (EFPShape::IsPost(P.Size))
			{
				if (!Over(B, P.Center.X, P.Center.Z)) continue;
				AddOnce(AtX, P.Center.X - B.Center.X);
				AddOnce(AtZ, P.Center.Z - B.Center.Z);
			}
			else if (EFPShape::IsBeam(P.Size) && FootprintsMeet(P, B))
			{
				F.bGirdersAlongZ = P.Size.Z > P.Size.X;
				return F;
			}
		}
		F.bGirdersAlongZ = B.Size.Z > B.Size.X;
		F.Girders = F.bGirdersAlongZ ? AtX : AtZ;
		return F;
	}

	const TArray<FEFPStageDef>& All()
	{
		static const TArray<FEFPStageDef> Stages = BuildAll();
		return Stages;
	}

	int32 Num() { return All().Num(); }

	const FEFPStageDef& Get(int32 Index) { return All()[FMath::Clamp(Index, 0, All().Num() - 1)]; }

	const FEFPStageDef* Find(const FString& Code)
	{
		return All().FindByPredicate([&Code](const FEFPStageDef& S) { return S.Code == Code; });
	}
}
