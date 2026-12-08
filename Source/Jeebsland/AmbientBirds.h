#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AmbientBirds.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Ambient birds (2026-12-08, agent lights; the owner's nature list: "birds or ambient life, if it's cheap"). Small flocks (5 to 8 birds
// each) wheel over the woods and meadows by day: each flock drifts round its own home on a slow looping path 12 to 26 m over the
// ground, every bird circling the flock's middle on its own loop, banking into its turns and beating its wings in short bursts between
// glides. They are the eagle's flying model at 0.28 of its size (crow-sized) (/Game/Animals/SM_EagleFly with its wing-beat material, each bird its
// own phase), so no new asset. Homes from a fixed seed (the same on every machine); the flight is this machine's own (looks only: no
// collision, nothing to shoot, never on a dedicated server). Only flocks within 300 m of the camera are drawn and moved; none at night.
// Live: jeeb.Birds (0 none, 1 on), jeeb.Birds.Size. Log JEEBBIRDS.
UCLASS()
class AAmbientBirds : public AActor
{
	GENERATED_BODY()
public:
	AAmbientBirds();
	virtual void Tick(float DeltaSeconds) override;
	static TArray<FVector> Homes;   // (for test pictures) each flock's home, at its flying height
protected:
	virtual void BeginPlay() override;
private:
	struct FBird { float Radius = 500.f, Speed = 0.5f, Phase = 0.f, Bob = 0.f, Tilt = 0.f, FlapPhase = 0.f; FVector Last = FVector::ZeroVector; float Bank = 0.f; float Flap = 0.f; bool bFresh = true; };
	struct FFlock { FVector2D Home; float Height = 2500.f, Ground = 0.f, R1 = 6000.f, R2 = 4000.f, W = 0.03f, Phase = 0.f; int32 First = 0, Num = 0; bool bOn = false; };
	TArray<FFlock> Flocks;
	TArray<FBird> Birds;
	UPROPERTY() TArray<UStaticMeshComponent*> Bodies;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> Mats;
};
