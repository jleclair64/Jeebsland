#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "KnightPlayerState.generated.h"

// The player state of a knight (2026-11-29). Nothing of its own yet: it gives game code one type for "a player" (the PvP wins board,
// PvpWins.h, takes one). The account is on the owning AKnightPlayerController (AccountKey, server only); AccountKeyOf reads it.
UCLASS()
class AKnightPlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	// (server) The logged-in account's key, else "local" (single player or not logged in)
	FString AccountKeyOf() const;
};
