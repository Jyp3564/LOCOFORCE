#include "Game/EFPRecords.h"
#include "Kismet/GameplayStatics.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"

UEFPRecords* UEFPRecords::Load()
{
	if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
		if (UEFPRecords* R = Cast<UEFPRecords>(UGameplayStatics::LoadGameFromSlot(Slot, 0)))
			return R;
	return Cast<UEFPRecords>(UGameplayStatics::CreateSaveGameObject(UEFPRecords::StaticClass()));
}

void UEFPRecords::Save()
{
	UGameplayStatics::SaveGameToSlot(this, Slot, 0);
}

float& UEFPRecords::LiveMouseSensitivity()
{
	static float V = 1.f;
	return V;
}

float& UEFPRecords::LiveMasterVolume()
{
	static float V = 1.f;
	return V;
}

void UEFPRecords::ApplyMasterVolume(float Volume)
{
	LiveMasterVolume() = FMath::Clamp(Volume, 0.f, 1.f);
	if (GEngine)
		if (FAudioDeviceHandle Device = GEngine->GetMainAudioDevice())
			Device->SetTransientPrimaryVolume(LiveMasterVolume());
}
