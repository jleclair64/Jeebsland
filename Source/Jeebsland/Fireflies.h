#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Fireflies.generated.h"

// Fireflies (rewritten 2026-11-22, agent critters; owner: "bring fireflies back: night only, sparse and spread out, only in woods and grassland,
// never on snow, sand or rock"). Until then a single swarm of 36 turned up in the meadow by day or night for a minute or two and was easy to miss.
// Now the world is divided into 18 m squares; each square, by a fixed hash (the same on every machine, so a firefly lives in the same spot every
// night), holds none, one or two fireflies. They exist only within 45 m of the player's pawn, only while the night is on (ADayNight::Night), and only
// over ground that is grass or woods: not snow, sand, rock, mud, water, roads or roofs. Each drifts in a slow loop round its own home 0.7-2.4 m up
// and pulses on and off. (2026-12-06, owner: "50% dimmer, about 10x as many, in clumps sporadically around the wooded areas and fields, not evenly distributed")
// The squares are now 70 m and each holds none or one clump of 50 to 110 bugs spread over 8 to 18 m, its place and size from the same fixed hash; woods hold
// clumps more often. Only the lit bugs are drawn, packed into the instances. Visual only: never built on a dedicated server. `jeeb.Critters 0` turns the fireflies and the frogs off.
UCLASS()
class AFireflies : public AActor
{
	GENERATED_BODY()

public:
	AFireflies();
	virtual void Tick(float DeltaSeconds) override;

	static constexpr int32 MaxBugs = 200;         // instances: only the bugs lit right now take one (about a quarter of them)
	static constexpr float CellSize = 7000.f;     // cm: one square, holding none or one clump (2026-12-06: was 18 m squares of one or two bugs)
	static constexpr float Reach = 8500.f;        // cm: bugs this near the player are alive

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() UInstancedStaticMeshComponent* Bugs = nullptr;
	struct FBug { FVector Home; float Phase, Rate, Blink, Radius, Rise; };
	TMap<int64, TArray<FBug>> Cells;   // squares worked out so far (their fireflies, maybe none)
	TArray<FTransform> NowT, PrevT;   // this and last frame's transform of every instance (motion vectors for TSR)
	TArray<uint32> SlotId;            // which firefly fills each instance, so a slot that changes bug does not smear
	float Fade = 0.f;
	float CellTimer = 0.f;
	float LastDensity = 1.f;
	bool bShown = false;
	void WorkOutCell(int32 I, int32 J);
	static bool GoodGround(float X, float Y, float& OutZ);
};
