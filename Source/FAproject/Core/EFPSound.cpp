#include "Core/EFPSound.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "Core/EFPTuning.h"
#include "UObject/Package.h"
#include "Misc/CommandLine.h"
#include "Engine/World.h"

namespace
{
	struct FTakes
	{
		TArray<USoundBase*> Sounds;
		int32 Last = -1;
		int32 Count = 0;
		float Volume = 1.f;
		USoundConcurrency* Concurrency = nullptr; // shared voice limit (null: none)
	};
	FTakes GTakes[(int32)EEFPSfx::Num];
	USoundBase* GWind = nullptr;
	USoundBase* GGauge = nullptr;
	USoundBase* GAttackCue = nullptr;
	USoundBase* GTrain = nullptr;
	USoundBase* GSea = nullptr;

	USoundBase* Keep(const TCHAR* Path)
	{
		USoundBase* S = LoadObject<USoundBase>(nullptr, Path);
		if (S) S->AddToRoot();
		return S;
	}
	bool GLoaded = false;

	void AddNumbered(FTakes& T, const TCHAR* Folder, const TCHAR* Stem, int32 N)
	{
		for (int32 i = 1; i <= N; i++)
		{
			const FString Name = FString::Printf(TEXT("%s_%02d"), Stem, i);
			if (USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), Folder, *Name, *Name)))
			{
				S->AddToRoot();
				T.Sounds.Add(S);
			}
		}
	}

	void AddOne(FTakes& T, const TCHAR* Path)
	{
		if (USoundBase* S = LoadObject<USoundBase>(nullptr, Path))
		{
			S->AddToRoot();
			T.Sounds.Add(S);
		}
	}

	FTakes& Takes(EEFPSfx Sfx) { return GTakes[(int32)Sfx]; }
}

void EFPSound::Preload()
{
	if (GLoaded) return;
	GLoaded = true;
	const TCHAR* Foley = TEXT("/Game/Audio/Foley/SoundWaves/Sneaker/Concrete");
	// Steel deck under the feet: Footsteps Volume 02's metal steps
	for (int32 i = 1; i <= 7; i++)
		AddOne(Takes(EEFPSfx::Step), *FString::Printf(TEXT("/Game/Footsteps_Volume_02/Cues/Footstep_Metal_%02d_Cue.Footstep_Metal_%02d_Cue"), i, i));
	AddNumbered(Takes(EEFPSfx::Jump), Foley, TEXT("Foley_fs_1p_sneaker_concrete_jump"), 17);
	AddNumbered(Takes(EEFPSfx::Land), Foley, TEXT("Foley_fs_1p_sneaker_concrete_land"), 20);
	const FString Shock = TEXT("/Game/Vefects/Easy_Shockwaves_VFX/Audio/Cues/");
	AddOne(Takes(EEFPSfx::Pop), *(Shock + TEXT("SFX_Vefects_Shockwave_03_500ms_Cue.SFX_Vefects_Shockwave_03_500ms_Cue")));
	AddOne(Takes(EEFPSfx::SonicBoom), *(Shock + TEXT("SFX_Vefects_Shockwave_07_1s_Cue.SFX_Vefects_Shockwave_07_1s_Cue")));
	AddOne(Takes(EEFPSfx::SpeedBreak), *(Shock + TEXT("SFX_Vefects_Shockwave_01_1s_Cue.SFX_Vefects_Shockwave_01_1s_Cue")));
	for (const TCHAR* N : { TEXT("05"), TEXT("06"), TEXT("09") })
		AddOne(Takes(EEFPSfx::SpeedRing), *(Shock + FString::Printf(TEXT("SFX_Vefects_Shockwave_%s_500ms_Cue.SFX_Vefects_Shockwave_%s_500ms_Cue"), N, N)));
	const FString Slash = TEXT("/Game/SlashTrail_SoftTofu/Resource/Audio/");
	AddOne(Takes(EEFPSfx::Rush), *(Slash + TEXT("Wind/SC_Wind_Slash_Cue.SC_Wind_Slash_Cue")));
	const FString Free = TEXT("/Game/Free_Sounds_Pack/cue/");
	AddOne(Takes(EEFPSfx::KickHit), *(Free + TEXT("Rock_Impact_37_Cue.Rock_Impact_37_Cue")));
	AddOne(Takes(EEFPSfx::KickHit), *(Free + TEXT("Rock_Impact_11_Cue.Rock_Impact_11_Cue")));
	AddOne(Takes(EEFPSfx::KickBoom), *(Free + TEXT("Explosion_Medium_2-1_Cue.Explosion_Medium_2-1_Cue")));
	AddOne(Takes(EEFPSfx::KickBoom), *(Free + TEXT("Explosion_Large_1-1_Cue.Explosion_Large_1-1_Cue")));
	AddOne(Takes(EEFPSfx::KickSub), *(Free + TEXT("Explosion_Large_1-1_Cue.Explosion_Large_1-1_Cue")));
	AddOne(Takes(EEFPSfx::Whoosh), *(Free + TEXT("Whoosh_1-1_Cue.Whoosh_1-1_Cue")));
	AddOne(Takes(EEFPSfx::Whoosh), *(Free + TEXT("Whoosh_4-1_Cue.Whoosh_4-1_Cue")));
	GWind = Keep(TEXT("/Game/EFP/Audio/SW_FlightWind.SW_FlightWind"));
	if (!GWind) GWind = Keep(*(Free + TEXT("Ambient_Wind_Loop_1_Cue.Ambient_Wind_Loop_1_Cue")));
	// (the gauge's own sound and the attack cue: paths in FEFPTuning, empty = none; 2026-12-03 SW_GaugeCharge is out)
	if (!FEFPTuning::Get().GaugeChargeSound.IsEmpty()) GGauge = Keep(*FEFPTuning::Get().GaugeChargeSound);
	if (!FEFPTuning::Get().AttackCueSound.IsEmpty()) GAttackCue = Keep(*FEFPTuning::Get().AttackCueSound);
	GTrain = Keep(TEXT("/Game/EFP/Audio/SW_TrainRunning.SW_TrainRunning"));
	GSea = Keep(TEXT("/Game/EFP/Audio/SW_SeaWaves.SW_SeaWaves"));
	AddOne(Takes(EEFPSfx::Slash), *(Slash + TEXT("SharpSlash/SC_Basic_Slash_Cue.SC_Basic_Slash_Cue")));
	AddOne(Takes(EEFPSfx::Draw), *(Free + TEXT("Draw_Weapon_Metal_1-1_Cue.Draw_Weapon_Metal_1-1_Cue")));
	AddOne(Takes(EEFPSfx::BreakGlass), *(Free + TEXT("Shield_Metal_Impact_1-3_Cue.Shield_Metal_Impact_1-3_Cue")));
	AddOne(Takes(EEFPSfx::BreakWood), *(Free + TEXT("Wood_14-8_Cue.Wood_14-8_Cue")));
	AddOne(Takes(EEFPSfx::BreakWood), *(Free + TEXT("Shield_Wood_Impact_2-1_Cue.Shield_Wood_Impact_2-1_Cue")));
	AddOne(Takes(EEFPSfx::BreakWood), *(Free + TEXT("Wood_Chop_1-4_Cue.Wood_Chop_1-4_Cue")));
	AddOne(Takes(EEFPSfx::BreakStone), *(Free + TEXT("Rock_Impact_11_Cue.Rock_Impact_11_Cue")));
	AddOne(Takes(EEFPSfx::BreakStone), *(Free + TEXT("Rock_Impact_37_Cue.Rock_Impact_37_Cue")));
	AddOne(Takes(EEFPSfx::BreakStone), *(Free + TEXT("Rock_Large_Debris_1-3_Cue.Rock_Large_Debris_1-3_Cue")));
	AddOne(Takes(EEFPSfx::Kill), *(Free + TEXT("Punch_2-1_Cue.Punch_2-1_Cue")));
	AddOne(Takes(EEFPSfx::Kill), *(Free + TEXT("Hit_Generic_5-1_Cue.Hit_Generic_5-1_Cue")));
	AddOne(Takes(EEFPSfx::KillThud), *(Free + TEXT("Punch_2-1_Cue.Punch_2-1_Cue")));
	AddOne(Takes(EEFPSfx::Blast), *(Free + TEXT("Explosion_Medium_2-1_Cue.Explosion_Medium_2-1_Cue")));
	AddOne(Takes(EEFPSfx::Blast), *(Free + TEXT("Explosion_Large_1-1_Cue.Explosion_Large_1-1_Cue")));
	AddOne(Takes(EEFPSfx::Collapse), *(Free + TEXT("Rock_Large_Debris_1-3_Cue.Rock_Large_Debris_1-3_Cue")));
	// A collapse breaks many blocks in a few frames: their breaks share a few voices, the oldest cut (as do kills).
	auto Voices = [](int32 Max)
	{
		USoundConcurrency* C = NewObject<USoundConcurrency>(GetTransientPackage());
		C->Concurrency.MaxCount = FMath::Max(1, Max);
		C->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
		C->AddToRoot();
		return C;
	};
	USoundConcurrency* Breaks = Voices(FEFPTuning::Get().BreakVoices);
	Takes(EEFPSfx::BreakGlass).Concurrency = Takes(EEFPSfx::BreakWood).Concurrency = Takes(EEFPSfx::BreakStone).Concurrency = Breaks;
	Takes(EEFPSfx::Kill).Concurrency = Voices(4);
	Takes(EEFPSfx::KillThud).Concurrency = Voices(3);
	Takes(EEFPSfx::Collapse).Concurrency = Voices(1);
	Takes(EEFPSfx::SpeedRing).Concurrency = Voices(2); // (at 60 m/s one every 0.2 s: they never pile up)
	// Footsteps sit under the rest
	Takes(EEFPSfx::Step).Volume = 0.9f;
	Takes(EEFPSfx::KickBoom).Volume = 1.f;
	Takes(EEFPSfx::Rush).Volume = 0.9f;
}

void EFPSound::Play(const UObject* WorldContext, EEFPSfx Sfx, float Volume, float Pitch)
{
	Preload();
	FTakes& T = Takes(Sfx);
	T.Count++;
#if !UE_BUILD_SHIPPING
	// Dev: -EFPSoundLog logs every sound played and who played it (hunting a stray one on the title, 2026-11-25).
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("EFPSoundLog"));
	if (bLog)
		UE_LOG(LogTemp, Display, TEXT("EFP sound %d by %s (vol %.2f, pitch %.2f) at %.2f"), (int32)Sfx, WorldContext ? *WorldContext->GetName() : TEXT("-"),
			Volume, Pitch, WorldContext && WorldContext->GetWorld() ? WorldContext->GetWorld()->GetRealTimeSeconds() : 0.0);
#endif
	if (T.Sounds.Num() == 0 || !WorldContext) return;
	int32 Pick = FMath::RandRange(0, T.Sounds.Num() - 1);
	if (T.Sounds.Num() > 1 && Pick == T.Last) Pick = (Pick + 1) % T.Sounds.Num();
	T.Last = Pick;
	// As a "UI sound", which only means it plays through a pause (2026-11-26): the hitstop is a world pause, and the
	// audio device starts no other sound until the game ticks again (AudioDevice.cpp StartSources) - the kick's crack
	// and boom came out when the freeze lifted, up to 0.135 s after the impact frame on a Perfect kick, and a boom
	// already sounding stuttered through the kick's second hitstop. Now the hit sounds on the frame it lands.
	UGameplayStatics::PlaySound2D(WorldContext, T.Sounds[Pick], Volume * T.Volume, Pitch, 0.f, T.Concurrency, nullptr, true);
}

int32 EFPSound::NumTakes(EEFPSfx Sfx)
{
	Preload();
	return Takes(Sfx).Sounds.Num();
}

USoundBase* EFPSound::FlightWind()
{
	Preload();
	return GWind;
}

USoundBase* EFPSound::GaugeCharge()
{
	Preload();
	return GGauge;
}

USoundBase* EFPSound::AttackCue()
{
	Preload();
	return GAttackCue;
}

USoundBase* EFPSound::TrainRunning()
{
	Preload();
	return GTrain;
}

USoundBase* EFPSound::SeaWaves()
{
	Preload();
	return GSea;
}

int32 EFPSound::PlayCount(EEFPSfx Sfx)
{
	return Takes(Sfx).Count;
}
