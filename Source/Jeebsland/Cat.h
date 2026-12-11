#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Cat.generated.h"

class UStaticMeshComponent;

// A cat that roams near the town. It strolls to a spot, sits for a while (tail flicking), and trots off if you come close.
// Built from simple shapes; its colours are set by the spawner.
UCLASS()
class ACat : public AActor
{
	GENERATED_BODY()

public:
	ACat();
	virtual void Tick(float DeltaSeconds) override;
	// InFloorZ: a cave cat's level floor (it keeps to it, inside its roam circle); left out, it walks the open ground
	void Setup(const FVector2D& InHome, float InRoamRadius, const FLinearColor& InFur, const FLinearColor& InBelly, int32 Seed, float InFloorZ = -1.0e9f);
	// (2026-12-09, owner: 30 cats in all the towns and caves) every machine puts the same cats in the same places from fixed seeds
	// (looks only: never on a dedicated server, nothing the server decides). Logs JEEBCAT.
	static void SpawnAll(UWorld* World);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() USceneComponent* Root = nullptr;
	UPROPERTY() USceneComponent* BodyPivot = nullptr;
	UPROPERTY() USceneComponent* HeadPivot = nullptr;
	UPROPERTY() USceneComponent* TailPivot = nullptr;
	UPROPERTY() USceneComponent* LegFL = nullptr;
	UPROPERTY() USceneComponent* LegFR = nullptr;
	UPROPERTY() USceneComponent* LegBL = nullptr;
	UPROPERTY() USceneComponent* LegBR = nullptr;
	TArray<TPair<UStaticMeshComponent*, int32>> Parts;   // component and its colour role (0 fur, 1 belly, 2 eyes, 3 nose and ears)

	FVector2D Home = FVector2D::ZeroVector;
	float RoamRadius = 800.f;
	FLinearColor Fur = FLinearColor(0.8f, 0.45f, 0.15f), Belly = FLinearColor(0.95f, 0.9f, 0.8f);
	FRandomStream Rand;

	enum class EState : uint8 { Sit, Walk, Flee };
	EState State = EState::Sit;
	float StateT = 0.f;
	FVector2D Goal = FVector2D::ZeroVector;
	float Phase = 0.f, Walking = 0.f, SitAlpha = 0.f;

	float FloorZ = -1.0e9f, SettleT = 2.f;
	bool bFar = false, bSettled = false;
	float ZAt(const FVector2D& P) const;
	bool Free(const FVector2D& P) const;      // nothing solid stands there
	bool Way(const FVector2D& From, const FVector2D& To) const;   // nothing solid between
	bool Open(const FVector2D& P) const;
	void PickGoal();
};
