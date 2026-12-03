#pragma once

#include "CoreMinimal.h"

class AKnightCharacter;

// PvP zones (owner, 2026-11-23): the places where players may hurt each other. Everywhere else a blow, an arrow or a spell from another
// player does nothing. The rectangles are in Content/Data/PvpZones.csv (the first is the snowy north); the server decides every hit from them
// (AKnightCharacter::Hurt and the hit loops), and every machine reads the same file to draw the warning signs (PvpSigns.h), the red title and
// the icon on entering (KnightHUD.cpp). Other systems call IsInPvpZone.
//
// IsInPvpZone(Location): is this world position inside any PvP zone. (JeebPvp::MayHurt also lets players hurt each other in MoveLab, the move test area.)
bool IsInPvpZone(const FVector& Location);

namespace JeebPvp
{
	struct FZone
	{
		FString Name, Title;
		FVector2D Min, Max;   // cm, world X (north) and Y (east): the rectangle, or the outline's bounding box
		float SignEvery = 0.f;   // cm between the warning signs along its edge, 0 none
		TArray<FVector2D> Poly;   // (2026-12-02) the outline, cm, from Content/Data/PvpZonePoints.csv; empty: the rectangle Min..Max
		bool Contains(float X, float Y) const;   // the box first, then the outline (even-odd test)
		// The edge as a closed loop of corners, wound so that +90 degrees yaw from each step points out of the zone
		TArray<FVector2D> Loop() const;
		// A spot well inside (40 m from the edge in every direction), the nearest such to the middle of its box (tests)
		FVector2D Inside() const;
	};
	const TArray<FZone>& Zones();
	// The zone this spot lies in (X, Y in cm), or INDEX_NONE; the index is into Zones()
	int32 ZoneAt(float X, float Y);
	// May a player's blow, arrow or spell from From hurt To? Both must stand in a PvP zone (MoveLab: always). Null From: yes (not a player's blow).
	bool MayHurt(const AKnightCharacter* From, const AKnightCharacter* To);
}
