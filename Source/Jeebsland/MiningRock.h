#pragma once

#include "CoreMinimal.h"
#include "ResourceNode.h"
#include "Components/StaticMeshComponent.h"
#include "MiningRock.generated.h"

// A rock with 5 mines in it, holding one fixed ore (copper, tin, coal, iron, silver, gold, emerald or diamond; set by the world builder).
// Looks (2026-12-11, agent minerocks; Docs/Polish/MineRocks.md): one of three shared stone bodies (or a wall seam in the Delve), its ore
// drawn as veins or pockets by M_OreRock from custom primitive data, plus nuggets or crystals standing out of it (M_OreAccent). The ore
// fades and the nuggets shrink as it is mined; an empty rock is bare stone. The body, its size and where the nuggets sit come from the
// rock's own spot, so every machine draws the same rock.
UCLASS()
class AMiningRock : public AResourceNode
{
	GENERATED_BODY()

public:
	AMiningRock();
	// Each rock always holds the same ore, like RuneScape's (chosen by the world builder; the same on every machine)
	void SetOre(EItemType T) { FixedOre = T; bFixedOre = true; }
	// A seam in a cave wall (the Delve): the rock's +X points into the wall; call before FinishSpawning
	void SetSeam() { bSeam = true; }
	virtual float ReachRadius() const override { return 190.f; }   // (close enough for the swing to land on it)
	virtual float SurfaceRadius(float Z) const override   // (the boulder: about 59 across, its middle 31 above its foot and 46 from there to its top; never less than a blow on its top needs)
	{
		const float Sc = GetActorScale3D().X, Up = FMath::Clamp((Z / FMath::Max(Sc, 0.1f) - 31.f) / 46.f, -1.f, 1.f);
		return FMath::Max(59.f * Sc * FMath::Sqrt(1.f - Up * Up), 22.f * Sc);
	}
	virtual float SurfaceAlong(const FVector& From, float Z) const override;
	// Test pictures (-MineLineup=X_Y, not in Shipping): every ore on every body, wall seams and emptied rocks in rows at that spot
	static void SpawnLineup(UWorld* World, float X, float Y);

protected:
	virtual void BeginPlay() override;
	virtual void OnChargesChanged(int32 Remaining, int32 Max) override;

private:
	UPROPERTY() UStaticMeshComponent* Body;          // the stone (collision; its ore drawn on it)
	UPROPERTY() TArray<UStaticMeshComponent*> Bits;  // nuggets or crystals standing out of it (no collision)

	TArray<FVector> BitScale;
	TArray<float> BitRadius;   // (each one's size, for SurfaceAlong)
	bool bGem = false;         // a gem rock (emerald, diamond): crystals instead of nuggets
	bool bSeam = false;
	EItemType FixedOre = EItemType::TinOre;   // set by the world builder before the rock begins play
	bool bFixedOre = false;
	int32 BitMisses = 0;     // (log: anchors skipped as too close)
	FName BodyKey;           // (MineBodyA..C or MineSeam: its anchors)
	int32 TestKind = -1;     // (the lineup: this body, 3 = the seam)
	float TestFill = -1.f;   // (the lineup: shown this full, 0 = empty)

	void PlaceBits();
	void RollOre();
	void UpdateVisuals(int32 Remaining, int32 Max);
};
