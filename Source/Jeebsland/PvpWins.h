#pragma once

#include "CoreMinimal.h"

// The PvP wins boards (2026-11-29, JeebRecords.h): weekly (from Monday 00:00 US Central) and all time, across every world.
// Server only: call when a fight is won (the Steele Creek fight pit). Ignored on a client or with no controller.
void JeebLeaders_RecordPvpWin(class AKnightPlayerController* Winner);
