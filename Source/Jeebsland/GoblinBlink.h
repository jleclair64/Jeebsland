#pragma once

// The goblin club's goblin blinks (2026-11-28, owner: "Can you make its eyes blink in the game?"). SM_GoblinClub is one static mesh, so two small
// goblin-green lids (squashed engine spheres) sit over its eyes, hidden; every 3-6 s at random they drop shut for about 0.13 s. Local looks only,
// nothing replicated. JeebProps::MakeStatic adds one to every SM_GoblinClub it makes (held, on the ground, on a gear wall).
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GoblinBlink.generated.h"

class UStaticMeshComponent;

UCLASS()
class JEEBSLAND_API UGoblinBlink : public USceneComponent
{
	GENERATED_BODY()
public:
	UGoblinBlink();
	// Adds the lids under ClubComp (an SM_GoblinClub component); null when Club is null
	static UGoblinBlink* AddTo(UStaticMeshComponent* ClubComp);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lids;
	TWeakObjectPtr<UStaticMeshComponent> Club;   // (when the club goes, the lids go with it: a destroyed parent would leave them floating)
	float Clock = 0.f, NextBlink = 2.f;
	void SetShut(float Amount);   // 0 open (hidden), 1 shut
};
