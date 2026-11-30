#pragma once

// One PvP win (2026-11-29): called by the server once for every match won in Steele Creek's ring (PitFight.cpp), so the leaderboard can
// count it. The leaderboard replaces PvpWins.cpp; keep this signature. The account is the player's controller (AKnightPlayerController:
// AccountKey is the account's file name; there is no AKnightPlayerState in this game). Never null when called.
class AKnightPlayerController;
void JeebLeaders_RecordPvpWin(class AKnightPlayerController* Winner);
