#include "KnightPlayerState.h"
#include "KnightPlayerController.h"

FString AKnightPlayerState::AccountKeyOf() const
{
	if (const AKnightPlayerController* PC = Cast<AKnightPlayerController>(GetOwner()))
		if (PC->bLoggedIn && !PC->AccountKey.IsEmpty()) return PC->AccountKey;
	return TEXT("local");
}
