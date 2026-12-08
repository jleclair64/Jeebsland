#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Waterfalls.generated.h"

class UProceduralMeshComponent;
class ULocalFogVolumeComponent;
class UMaterialInstanceDynamic;

// Waterfalls (2026-12-08, agent lights; the owner's nature list: "one or two waterfalls where the terrain drops"; Roadmap: "Head of the
// river: a waterfall"). The rivers lie level, so a fall can only be where high ground stands over a river: walking each river in 2 m
// steps, every spot where its middle turns from under high ground to open water is a candidate, and the ground behind it gives the drop
// and how steep it is. Only where a river runs IN under a hill (walking upstream), so the face stands open over the water: where one
// comes OUT, a rock dome covers the mouth (drawn, but neither in the terrain's heights nor solid) and the first try ran inside it. The
// best (drop x steepness; at least 6 m, rising at least 0.7 m a metre; the water leaves the face at 40 m at most; up to two, 150 m apart)
// get a fall: a curtain of water that runs over the top for 3 m, leaves the lip and drops under gravity, hugging the rock wherever the
// face is less steep than its fall, plunging into the river, a disc of white water round its foot and a little spray mist (a local fog
// volume, only within 250 m). M_Waterfall (Tools/water_material.py): unlit, see-through, streaks of foam running down at two speeds, lit
// by the light of the hour (ADayNight::TrailLight). Found from the terrain's own heights, so every player's machine finds the same falls;
// visual only (no collision, nothing for swimming): clients build it, never a dedicated server. Today one fall qualifies: on the main
// river where it runs in under the eastern mountainside below its spring (the river's very start is flat ground, no fall there).
// Live: jeeb.Fall.Show (0 hides), jeeb.Fall.Bright, jeeb.Fall.Mist. Log JEEBFALL (every candidate, the chosen falls and the build time;
// -FallDump: the ground along every river every 20 m).
UCLASS()
class AWaterfalls : public AActor
{
	GENERATED_BODY()
public:
	AWaterfalls();
	virtual void Tick(float DeltaSeconds) override;
	// (for test pictures) the chosen falls' feet and lips, in order
	static TArray<FVector> Feet, Lips;
protected:
	virtual void BeginPlay() override;
private:
	void Build();
	UPROPERTY() TArray<UProceduralMeshComponent*> Meshes;
	UPROPERTY() TArray<ULocalFogVolumeComponent*> Mists;
	UPROPERTY() UMaterialInstanceDynamic* Mid = nullptr;
	float LookAge = 1.f;
	int32 ShowNow = -1;
	float MistNow = -1.f;
};
