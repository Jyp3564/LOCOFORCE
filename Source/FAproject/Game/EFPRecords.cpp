#include "Game/EFPRecords.h"
#include "Kismet/GameplayStatics.h"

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
