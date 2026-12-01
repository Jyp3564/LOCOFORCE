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
		// Region 2's ship (2026-11-19, v2): steel greys and a navy waterline. Red and gold are kept for the drums and
		// the supports to kick (v2 principle 1), so the hull wears neither.
		const FLinearColor Hull(0.42f, 0.46f, 0.5f), Steel(0.55f, 0.57f, 0.6f), Waterline(0.13f, 0.2f, 0.32f);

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
			B.Four(TEXT("Pillar_Wood"), 0, 0, 1.5f, 1.5f, 2, FVector(1, 4, 1), true);
			// (wood since 2026-11-27, the user: "처음에는 나무 위주로 넣고 1-3부터 돌 조금씩" - a +0 kick can't break stone)
		B.Block(TEXT("Slab_Wood"), EM::Wood, FVector(0, 4.25f, 0), FVector(5, 0.5f, 5));
			B.Four(TEXT("Post_F2"), 0, 0, 1.2f, 1.2f, 5.75f, FVector(0.8f, 2.5f, 0.8f));
			B.Girders(TEXT("Girder_F2"), 0, 0, 1.2f, 7.175f, 4.2f, 0.35f, 0.6f);
			B.Block(TEXT("Roof_F2"), EM::Wood, FVector(0, 7.525f, 0), FVector(3.4f, 0.35f, 3.4f));
			B.Four(TEXT("Post_F3"), 0, 0, 0.95f, 0.95f, 8.75f, FVector(0.6f, 2.1f, 0.6f));
			B.Girders(TEXT("Girder_F3"), 0, 0, 0.95f, 9.95f, 3.4f, 0.3f, 0.45f);
			B.Block(TEXT("Roof_F3"), EM::Wood, FVector(0, 10.25f, 0), FVector(2.7f, 0.3f, 2.7f));
			B.Ladder(TEXT("Slab_Wood"), 2, 0.f, 0.f, 1.1f);
			B.Ladder(TEXT("Roof_F2"), 2, -0.9f, 4.5f, 0.6f);
			B.Ladder(TEXT("Roof_F3"), 2, 0.7f, 7.7f, 0.25f);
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
			struct FTower { const TCHAR* Side; float X; float Turn; bool bTall; };
			// 2026-11-26, later the same day (the user: structures that make sense, more intricate): every storey above
			// the banded first floor is post and beam - the posts 0.3 m shorter and two girders across their tops under
			// the deck, so every floor and deck stays where it was (31 blocks). The girders lie along z, across the
			// row: the dive through the west top comes down between them (it slants 1.4 m along z on its way down).
			// Ladders go up between the girder ends, clear of each floor's grunt.
			for (const FTower& T : { FTower{ TEXT("W"), -3.5f, 1.f, true }, FTower{ TEXT("E"), 3.5f, -1.f, false } })
			{
				const auto Name = [&](const TCHAR* What) { return FString::Printf(TEXT("%s_%s"), What, T.Side); };
				const int32 Away = T.Turn > 0.f ? 3 : 2, Toward = T.Turn > 0.f ? 2 : 3; // (the ladder sides: -z / +z)
				B.Four(Name(TEXT("Leg")), T.X, 0, 1.5f, 1.5f, 1.5f, FVector(0.9f, 3, 0.9f));
				B.Key(*Name(TEXT("Floor1")), EM::Wood, FVector(T.X, 3.2f, 0), FVector(4.6f, 0.4f, 4.6f));
				B.Four(Name(TEXT("Post")), T.X, 0, 1.3f, 1.3f, 4.55f, FVector(0.6f, 2.3f, 0.6f));
				B.Girders(Name(TEXT("Girder1")), T.X, 0, 1.3f, 5.85f, 4.4f, 0.3f, 0.45f, true);
				B.Ladder(*Name(TEXT("Floor1")), Away, 0.f, 0.f, 0.9f);
				// (the two towers mirror their targets across the row so neither side of it is empty)
				B.Target(*FString::Printf(TEXT("Target_%s_Floor1"), T.Side), TK::Grunt, FVector(T.X, 3.4f, 1.6f * T.Turn));
				if (T.bTall)
				{
					B.Block(*Name(TEXT("Floor2")), EM::Wood, FVector(T.X, 6.2f, 0), FVector(3.8f, 0.4f, 3.8f));
					B.Four(Name(TEXT("PostTop")), T.X, 0, 1.f, 1.f, 7.25f, FVector(0.5f, 1.7f, 0.5f));
					B.Girders(Name(TEXT("Girder2")), T.X, 0, 1.f, 8.25f, 3.8f, 0.3f, 0.4f, true);
					B.Block(*Name(TEXT("Deck")), EM::Glass, FVector(T.X, 8.55f, 0), FVector(3.2f, 0.3f, 3.2f));
					B.Ladder(*Name(TEXT("Floor2")), Away, -0.6f, 3.4f, 0.3f);
					B.Ladder(*Name(TEXT("Deck")), Toward, 0.f, 6.4f, 0.2f);
					B.Target(*FString::Printf(TEXT("Target_%s_Floor2"), T.Side), TK::Grunt, FVector(T.X, 6.4f, -0.9f * T.Turn));
					B.Target(*FString::Printf(TEXT("Target_%s_Top"), T.Side), TK::Grunt, FVector(T.X, 8.7f, 0.6f * T.Turn));
				}
				else
				{
					B.Block(*Name(TEXT("Deck")), EM::Glass, FVector(T.X, 6.15f, 0), FVector(3.8f, 0.3f, 3.8f));
					B.Ladder(*Name(TEXT("Deck")), Away, 0.6f, 3.4f, 0.3f);
					B.Target(*FString::Printf(TEXT("Target_%s_Top"), T.Side), TK::Exposed, FVector(T.X, 6.3f, 0.6f * T.Turn));
				}
			}
		}

		// ----- 1-3 돌다리 (twist: the armoured on top) -----
		{
			// v2's bridge with a two-storey watchtower in its middle, the armoured one on its roof 9.8 m up, and v3's two
			// huts either side. The same end's two piers (80, from 0°/180°), the same row's two (80, from 90°/270°) or the
			// bridge's side (90) drop the lot; the armoured one dies of the 10 m fall. The catch: kick the armoured one
			// on top and the kick stops there.
			FBuilder B{ NewStage(All, TEXT("1-3"), TEXT("돌다리")) };
			B.S.bZone = true;
			for (float X : { -4.5f, 4.5f })
				for (float Z : { -1.2f, 1.2f })
					B.Key(*FString::Printf(TEXT("Pier_%s%s"), X < 0 ? TEXT("L") : TEXT("R"), Z < 0 ? TEXT("F") : TEXT("B")),
						EM::Wood, FVector(X, 1.8f, Z), FVector(1, 3.6f, 1));
			// (2026-11-27, the user: a +0 kick can't break stone, and from the sides - 75°/105°/255°/285° - no two piers
			// line up: "나무 받침 추가". The bridge now lies on two wooden stringers, one along each row of piers, the piers
			// 0.4 m shorter under them - so a kick from the side runs down a stringer and drops that side.)
			for (float Z : { -1.2f, 1.2f })
				B.Key(*FString::Printf(TEXT("Stringer_%s"), Z < 0 ? TEXT("F") : TEXT("B")), EM::Wood, FVector(0, 3.8f, Z), FVector(10.6f, 0.4f, 0.6f));
			// 2026-11-26 (the user: structures that make sense and more intricate, then "다수의 건물을 배치"): the bridge
			// is 14.6 m now, 4 m longer on the same four piers (its ends run 2.3 m out past them, braced), and carries
			// five buildings in a row: the post-and-beam watchtower in the middle (two storeys, its decks at 7.3 and
			// 9.8 m as before, the armoured one on top) and four guard huts, the inner pair taller. Someone in or on
			// every one (39 blocks). The piers and so every solution line are where they were. A ladder up the east
			// end, up the tower, and to the two roofs that are stood on.
			// (Later the same day, the user: two or more building prefabs a level, front and back. The bridge is 10.6 m
			// again with the tower and two huts - the score budget has no room for five buildings and a second prefab -
			// and a stilt watchtower stands 6.5 m behind it with the fifth guard on top: Target_Back.)
			B.Block(TEXT("Bridge_Stone"), EM::Stone, FVector(0, 4.3f, 0), FVector(10.6f, 0.6f, 3.6f));
			const float TowerFloor = B.Storey(TEXT("Tower"), 0, 0, 4.6f, 1.2f, 1.2f, 0.6f, 2.1f, FVector(3, 0.3f, 3));
			B.Storey(TEXT("Tower_Up"), 0, 0, TowerFloor, 1.f, 1.f, 0.5f, 1.9f, FVector(2.6f, 0.3f, 2.6f));
			B.Hut(TEXT("Hut_W"), -3.4f, 0, 4.6f);
			B.Hut(TEXT("Hut_E"), 3.4f, 0, 4.6f);
			B.Ladder(TEXT("Bridge_Stone"), 0, 0.f, 0.f, 1.f);
			B.Ladder(TEXT("Tower_Deck"), 3, 0.f, 4.6f, 0.2f);
			B.Ladder(TEXT("Tower_Up_Deck"), 2, 0.6f, 7.3f, 0.1f);
			B.Ladder(TEXT("Hut_E_Roof"), 3, 0.f, 4.6f, 0.5f);
			B.Target(TEXT("Target_Armored"), TK::Armored, FVector(0, 9.8f, 0));
			B.Target(TEXT("Target_Hut_W"), TK::Grunt, FVector(-3.4f, 4.6f, 0));
			B.Target(TEXT("Target_Hut_E"), TK::Grunt, FVector(3.4f, 4.6f, 0));
			B.Target(TEXT("Target_Roof_E"), TK::Grunt, FVector(3.4f, 6.7f, 0));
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
			for (float X : { -1.8f, 1.8f })
				for (float Z : { -1.2f, 1.2f })
					B.Key(*FString::Printf(TEXT("Gate_Post_%s%s"), X < 0 ? TEXT("L") : TEXT("R"), Z < 0 ? TEXT("F") : TEXT("B")),
						EM::Wood, FVector(X, 2.8f, Z), FVector(1, 5.6f, 1));
			// 2026-11-26 (the user: structures that make sense and more intricate, then "다수의 건물을 배치"): the lintel
			// is a rock-filled log crib 8 m long now (about 3,300 kg), 3 m longer on the same four posts, and carries
			// three buildings: the post-and-beam watchtower in the middle, two storeys (decks at 9.3 and 11.6 m), and a
			// lookout turret on each end (a small storey of the same make, its deck at 8.8 m). One guard under the east
			// turret, one on the west turret, one on the tower's top (33 blocks). The gate posts and so every solution
			// line are where they were. Ladders up the back, clear of the gateway.
			B.Block(TEXT("Lintel_Stone"), EM::Stone, FVector(0, 6.1f, 0), FVector(8, 1, 3.4f));
			const float WatchFloor = B.Storey(TEXT("Watch"), 0, 0, 6.6f, 1.4f, 1.f, 0.6f, 2.1f, FVector(3.4f, 0.3f, 2.6f));
			// (2026-11-27, the user: region 1 wood first, stone a little more from 1-3 to the boss - 1-4's watchtower's
			// lower deck is stone too, two stone pieces with the lintel; the keys are still the wooden gate posts)
			if (FEFPBlockDef* Deck = B.S.Blocks.FindByPredicate([](const FEFPBlockDef& D) { return D.Name == TEXT("Watch_Deck"); }))
				Deck->Material = EM::Stone;
			B.Storey(TEXT("Top"), 0, 0, WatchFloor, 1.f, 1.f, 0.45f, 1.8f, FVector(2.5f, 0.25f, 2.4f), 0.25f);
			// (Later the same day, the user: two or more building prefabs a level, front and back. The turrets gave
			// their share of the score budget to a wide stilt watchtower 7 m behind the gate - its legs 3 m either side,
			// clear of the lines down the gate posts - with one guard on top: Target_Back.)
			B.Ladder(TEXT("Lintel_Stone"), 2, 1.9f, 0.f, 1.3f);
			B.Ladder(TEXT("Watch_Deck"), 2, -1.2f, 6.6f, 0.3f);
			B.Ladder(TEXT("Top_Deck"), 3, 0.f, 9.3f, 0.02f);
			B.Target(TEXT("Target_Big"), TK::Big, FVector(0, 0, 0));
			B.Target(TEXT("Target_Gate"), TK::Grunt, FVector(3.05f, 6.6f, 0));
			B.Target(TEXT("Target_Top"), TK::Grunt, FVector(0, 11.6f, 0));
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

		// Region 2: every stage but the boss has its work zone (stopping inside the water's edge line); the harbour's
		// backdrop is only the quays (EFPStage::BuildHarbour).

		// ----- 2-1 돌지붕 막사 (introduce the katana) -----
		{
			// Two barracks stacked: the ground floor's stone roof carries the upper barracks (three posts and a stone
			// roof), two on each roof. One Normal cut (3 cells) through the three ground posts drops both storeys; a kick
			// lines up two posts at most (it tilts), but the ground roof's side (90) breaks it. The posts keep v2's tight
			// triangle (2026-11-19: a cut starts on the first post it meets and its 40° slant has to keep the others
			// inside its height from any side) and 4 m height (below 3.6 m a cut through their middle reached the roof).
			// (The doc's open question: the roof-side kick weakens the katana lesson; glass round the roof's edge or a
			// doubled roof would put a kick over 100.)
			FBuilder B{ NewStage(All, TEXT("2-1"), TEXT("돌지붕 막사")) };
			B.S.bZone = true;
			const FVector2D Tri[3] = { { -1.f, -0.9f }, { 1.f, -0.9f }, { 0.f, 1.f } };
			const TCHAR* TriName[3] = { TEXT("FL"), TEXT("FR"), TEXT("B") };
			for (int32 i = 0; i < 3; i++)
				B.Key(*FString::Printf(TEXT("Post_%s"), TriName[i]), EM::Wood, FVector(Tri[i].X, 2.f, Tri[i].Y), FVector(0.8f, 4.f, 0.8f));
			B.Block(TEXT("Roof_Stone"), EM::Stone, FVector(0, 4.3f, 0), FVector(5.6f, 0.6f, 4.6f));
			for (int32 i = 0; i < 3; i++)
				B.Block(*FString::Printf(TEXT("Post_Up_%s"), TriName[i]), EM::Wood, FVector(Tri[i].X, 6.1f, Tri[i].Y), FVector(0.6f, 3.f, 0.6f));
			B.Block(TEXT("Roof_Stone_Up"), EM::Stone, FVector(0, 7.85f, 0), FVector(4.4f, 0.5f, 3.6f));
			B.Target(TEXT("Target_L"), TK::Grunt, FVector(-2.2f, 4.6f, 0));
			B.Target(TEXT("Target_R"), TK::Grunt, FVector(2.2f, 4.6f, 0));
			B.Target(TEXT("Target_Up_L"), TK::Grunt, FVector(-1.2f, 8.1f, 0));
			B.Target(TEXT("Target_Up_R"), TK::Grunt, FVector(1.2f, 8.1f, 0));
			// (2026-11-26, the user: three or more buildings from 1-3 on: stilt towers in front and behind, legs 3 m out
			// so the cuts and kicks at the posts pass between them; the quay reaches 4 m further back to hold the back one.
			// A level cut from 15° or 330-345° catches on the front tower first: 21 bearings of 24 cut the barracks in one.
			// Legs 4.5 m out only moved the misses - 19 - since the blade is 6 m wide.)
			B.S.QuayEdgeZ = 12.f;
			B.FrontAndBack(7.f, 3.f);
		}

		// ----- 2-2 가스 저장소 (apply: chains) -----
		{
			// A three-storey pipe rack with a tank on every level (ground 1 -> deck 1 -> deck 2 -> deck 3, 2.9-3.0 m apart
			// so each sets off the next), a pump house beside it and the armoured one on the ground. Any tank (1) sets
			// off all four: the chain breaks the rack's three storeys and the pump house and its blasts take the four
			// grunts and the armoured one. The top tank (10.7 m) shows from every side. v4's bund is gone.
			FBuilder B{ NewStage(All, TEXT("2-2"), TEXT("가스 저장소")) };
			B.S.bZone = true;
			const float DeckY[3] = { 3.2f, 6.6f, 10.f };
			for (int32 F = 0; F < 3; F++)
			{
				int32 N = 0;
				for (float X : { -1.3f, 1.3f })
					for (float Z : { -1.f, 1.f })
						B.Block(*FString::Printf(TEXT("Rack_Post_%d_%d"), F + 1, ++N), EM::Wood, FVector(X, DeckY[F] - 1.7f, Z), FVector(0.8f, 3, 0.8f));
				B.Block(*FString::Printf(TEXT("Deck_%d"), F + 1), EM::Wood, FVector(0, DeckY[F], 0), FVector(3.4f, 0.4f, 2.8f));
			}
			int32 N = 0;
			for (float X : { 3.f, 5.f })
				for (float Z : { -1.f, 1.f })
					B.Block(*FString::Printf(TEXT("Pump_Post_%d"), ++N), EM::Wood, FVector(X, 1.75f, Z), FVector(0.8f, 3.5f, 0.8f));
			B.Block(TEXT("Pump_Roof"), EM::Wood, FVector(4, 3.7f, 0), FVector(2.8f, 0.4f, 2.8f));
			B.Target(TEXT("Target_Deck_1"), TK::Grunt, FVector(-1, 3.4f, 0));
			B.Target(TEXT("Target_Deck_2"), TK::Grunt, FVector(1, 6.8f, 0));
			B.Target(TEXT("Target_Deck_3"), TK::Grunt, FVector(-1, 10.2f, 0));
			B.Target(TEXT("Target_Pump"), TK::Grunt, FVector(4, 3.9f, 0));
			B.Target(TEXT("Target_Armored"), TK::Armored, FVector(-2.6f, 0, 0));
			B.Explosive(TEXT("Tank_1"), FVector(0, 0.5f, 0));
			B.Explosive(TEXT("Tank_2"), FVector(0.6f, 3.9f, 0));
			B.Explosive(TEXT("Tank_3"), FVector(-0.6f, 7.3f, 0));
			B.Explosive(TEXT("Tank_4"), FVector(0.6f, 10.7f, 0));
			// (2026-11-26, three or more buildings: stilt towers in front and behind, their floors 4.7 m out - past a
			// tank's 3 m that breaks wood - so the chain shakes them without taking them)
			B.S.QuayEdgeZ = 12.f;
			B.FrontAndBack(7.f, 3.f);
		}

		// ----- 2-3 크레인 부두 (twist: the big one under the cab) -----
		{
			// The crane in two tiers at the end of the pier (x ±7, out to z 6), the stone cab (about 950 kg) on top at
			// 10.1 m. Two legs in a line over the big one's head (80) and the tower comes down near enough straight
			// (v2), the cab landing on the big one 11 m below; the lower deck (40) drops the upper tier and the cab too.
			// The armoured one and a grunt ride the lower deck, the exposed one the upper. v4's containers, light mast and
			// drum are gone, and with them the ring-out ★3 (it would need the tower to fall seaward).
			FBuilder B{ NewStage(All, TEXT("2-3"), TEXT("크레인 부두")) };
			B.S.bZone = true;
			B.S.QuayEdgeZ = -12.f;
			B.S.PierHalfWidth = 7.f;
			B.S.PierEndZ = 6.f;
			for (float X : { -1.f, 1.f })
				for (float Z : { -1.f, 1.f })
					B.Key(*FString::Printf(TEXT("Leg_%s%s"), X < 0 ? TEXT("L") : TEXT("R"), Z < 0 ? TEXT("F") : TEXT("B")),
						EM::Wood, FVector(X, 3.5f, Z), FVector(0.7f, 7, 0.7f));
			B.Block(TEXT("Platform"), EM::Wood, FVector(0, 7.2f, 0), FVector(3.4f, 0.4f, 3.4f));
			int32 N = 0;
			for (float X : { -1.2f, 1.2f })
				for (float Z : { -1.2f, 1.2f })
					B.Block(*FString::Printf(TEXT("Upper_Post_%d"), ++N), EM::Wood, FVector(X, 8.6f, Z), FVector(0.5f, 2.4f, 0.5f));
			B.Block(TEXT("Upper_Deck"), EM::Wood, FVector(0, 9.95f, 0), FVector(3.4f, 0.3f, 3.4f));
			B.Block(TEXT("Cab_Stone"), EM::Stone, FVector(0, 11.1f, 0.3f), FVector(2.2f, 2, 1.8f));
			B.Target(TEXT("Target_Big"), TK::Big, FVector(0, 0, 0));
			B.Target(TEXT("Target_Deck"), TK::Grunt, FVector(0, 7.4f, 0));
			B.Target(TEXT("Target_Armored"), TK::Armored, FVector(0, 7.4f, -1.2f));
			B.Target(TEXT("Target_Exposed"), TK::Exposed, FVector(0, 10.1f, -1.15f));
			// (2026-11-26, three or more buildings: stilt towers in front and behind on the pier, which runs 6 m further
			// out to hold the back one)
			B.S.PierEndZ = 12.f;
			B.FrontAndBack(7.f, 3.f);
		}

		// ----- 2-4 유리 관제탑 (combine: the kick's power is a budget) -----
		{
			// Two glass rooms stacked on 7 m stone pillars: wooden first floor (banded) -> glass room -> wooden second
			// floor -> glass room -> glass roof, three on each floor. The first floor kicked through its glass (15 + 40
			// = 55), or straight at its side (40), drops both rooms 7 m; a dive in through the roof (15), the second floor
			// and the first (95) does too, if it misses the grunts. The stone pillars (90) are 180 a pair. v4's stone
			// trunk, double glass and radar are gone.
			FBuilder B{ NewStage(All, TEXT("2-4"), TEXT("유리 관제탑")) };
			B.S.bZone = true;
			for (float X : { -2.3f, 2.3f })
				for (float Z : { -2.3f, 2.3f })
					B.Block(*FString::Printf(TEXT("Pillar_%s%s"), X < 0 ? TEXT("L") : TEXT("R"), Z < 0 ? TEXT("F") : TEXT("B")),
						EM::Stone, FVector(X, 3.5f, Z), FVector(1, 7, 1));
			B.Key(TEXT("Floor_1"), EM::Wood, FVector(0, 7.25f, 0), FVector(5.6f, 0.5f, 5.6f));
			B.Block(TEXT("Floor_2"), EM::Wood, FVector(0, 10.1f, 0), FVector(5.6f, 0.4f, 5.6f));
			struct FRoom { int32 Floor; float Y, H; };
			for (const FRoom R : { FRoom{ 1, 8.7f, 2.4f }, FRoom{ 2, 11.3f, 2.f } })
			{
				B.Block(*FString::Printf(TEXT("Glass_%d_Front"), R.Floor), EM::Glass, FVector(0, R.Y, -2.65f), FVector(5.6f, R.H, 0.3f));
				B.Block(*FString::Printf(TEXT("Glass_%d_Back"), R.Floor), EM::Glass, FVector(0, R.Y, 2.65f), FVector(5.6f, R.H, 0.3f));
				B.Block(*FString::Printf(TEXT("Glass_%d_Left"), R.Floor), EM::Glass, FVector(-2.65f, R.Y, 0), FVector(0.3f, R.H, 5));
				B.Block(*FString::Printf(TEXT("Glass_%d_Right"), R.Floor), EM::Glass, FVector(2.65f, R.Y, 0), FVector(0.3f, R.H, 5));
			}
			B.Block(TEXT("Roof_Glass"), EM::Glass, FVector(0, 12.45f, 0), FVector(5.6f, 0.3f, 5.6f));
			B.Target(TEXT("Target_1_L"), TK::Grunt, FVector(-1.6f, 7.5f, -1.6f));
			B.Target(TEXT("Target_1_R"), TK::Grunt, FVector(1.6f, 7.5f, -1.6f));
			B.Target(TEXT("Target_1_B"), TK::Grunt, FVector(0, 7.5f, 1.6f));
			B.Target(TEXT("Target_2_L"), TK::Grunt, FVector(-1.6f, 10.3f, 1.6f));
			B.Target(TEXT("Target_2_R"), TK::Grunt, FVector(1.6f, 10.3f, 1.6f));
			B.Target(TEXT("Target_2_F"), TK::Grunt, FVector(0, 10.3f, -1.6f));
			// (2026-11-26, three or more buildings: stilt towers in front and behind, clear of the stone pillars)
			B.S.QuayEdgeZ = 12.f;
			B.FrontAndBack(7.5f, 3.f);
		}

		// ----- 2-5 강습 상륙함 (boss, two bearing windows) -----
		{
			// The bridge's two weak points show only from the front (0° window, through its glass, 115 in one line);
			// the hull's sits on the far (+Z) side behind its plate, so the second window is 180°. The ship lies off
			// the end of the quay (edge pulled back to z 1) so the far side is open water to come in over.
			FEFPStageDef& S = NewStage(All, TEXT("2-5"), TEXT("강습 상륙함"));
			S.bBoss = true;
			S.MinMoves = 2; // the bridge's two from the front, the hull's from the far side
			S.QuayEdgeZ = 1.f;
			// Windows measured by the 24-bearing replay (FAproject.Bearings.2_5): the bridge line opens 330..30° (the doc
			// guessed ±15°), the hull 105..255°; the closed stretches between are 75° each.
			S.Windows = { { 0.f, 30.f, TEXT("함교"), true }, { 180.f, 75.f, TEXT("함체"), true } };
			FBuilder B{ S };
			B.Static(TEXT("Hull"), FVector(0, 2, 6), FVector(24, 8, 9), Hull);
			B.Static(TEXT("Bow"), FVector(13.5f, 1.5f, 6), FVector(3, 7, 7), Hull);
			B.Static(TEXT("Waterline_Front"), FVector(0, 0.6f, 1.45f), FVector(24.1f, 0.8f, 0.1f), Waterline, false);
			B.Static(TEXT("Waterline_Back"), FVector(0, 0.6f, 10.55f), FVector(24.1f, 0.8f, 0.1f), Waterline, false);
			B.Static(TEXT("Bridge_Left"), FVector(3.25f, 9, 7), FVector(0.5f, 6, 5), Steel);
			B.Static(TEXT("Bridge_Right"), FVector(8.75f, 9, 7), FVector(0.5f, 6, 5), Steel);
			B.Static(TEXT("Bridge_Back"), FVector(6, 9, 9.25f), FVector(6, 6, 0.5f), Steel);
			B.Static(TEXT("Bridge_Roof"), FVector(6, 12.25f, 7), FVector(6, 0.5f, 5), Steel);
			B.Static(TEXT("Bridge_Sill"), FVector(6, 6.75f, 4.6f), FVector(6, 1.5f, 0.3f), Steel);
			B.Block(TEXT("Bridge_Glass"), EM::Glass, FVector(6, 9.2f, 4.6f), FVector(5, 3.4f, 0.3f));
			B.Static(TEXT("Mast"), FVector(6, 14.5f, 8), FVector(0.4f, 4, 0.4f), Steel);
			B.WeakPoint(TEXT("WeakPoint_Bridge_Front"), FVector(6, 9.2f, 5.6f), 0.9f);
			B.WeakPoint(TEXT("WeakPoint_Bridge_Back"), FVector(6, 9.2f, 8.2f), 0.9f);
			// The hull's weak point and its plate, mirrored from the front (z 1.3 / -0.6) to the far side.
			// (2026-11-27: both 0.8 m further off the hull - z 10.7 -> 11.5 and 12.6 -> 13.4. Since a kick needs 240 to break
			// stone, a kick from 105-150° came in along the hull's side and scraped it before it reached a weak point sunk
			// that far in; Perfect used to get it by smashing the plate. The user: "배치를 손본다" - the window as charted.)
			B.WeakPoint(TEXT("WeakPoint_Hull"), FVector(-6, 3.2f, 11.5f), 1.1f);
			B.Mover(B.Block(TEXT("Armor_Hull"), EM::Stone, FVector(-6, 3.2f, 13.4f), FVector(3.4f, 3.4f, 0.8f)), 3.6f, 4.f, 0.f, TEXT("함체 장갑"));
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
