#include "PvpWins.h"
#include "KnightPlayerController.h"
#include "GameFramework/PlayerState.h"

// Stub (the leaderboard agent replaces this file): only logs the win.
void JeebLeaders_RecordPvpWin(AKnightPlayerController* Winner)
{
	if (!Winner) return;
	const FString Name = Winner->PlayerState && !Winner->PlayerState->GetPlayerName().IsEmpty() ? Winner->PlayerState->GetPlayerName() : Winner->AccountKey;
	UE_LOG(LogTemp, Log, TEXT("JEEBPVP win %s"), *Name);
}
