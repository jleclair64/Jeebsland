#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "AmbientBirds.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;

// Ambient birds (2026-12-08, agent lights; round 2 the same day, agent water). Small flocks wheel over the woods, meadows and towns by
// day, and now and then come down: onto a roof or another high perch (a building, a wall, a big rock) or onto open ground (best a road
// or path, where the grass is short), where they hop and peck for a while and then fly on. Come within 12 m of a flock on the ground
// and it bursts up and away, beating hard, and wheels again. The birds (round 2, Tools/BuildBirds.ps1, Art/Birds/Sources.md): Meshy
// models, a glossy crow (SM_CrowFly made for us, SM_CrowPerch from the community library) and a songbird (SM_SongFly, a colourful
// songbird in flight, and SM_SongPerch, a house sparrow; both CC0), each with its own painted texture (MI_<name> of M_BirdTex, which
// beats the wings in the material by Time, so the motion vectors carry it); half the flocks crows and half songbirds (at 0.55 the
// size, beating faster). Each bird steers toward where its flock wants it (a loop round the flock's middle when wheeling, its
// own spot when landing, up and away when scared), so every change of mind is a smooth turn, never a jump; it banks into its turns.
// Homes from a fixed seed plus one flock at each town (the same on every machine); flight, landing spots and scaring are this
// machine's own (looks only: no collision, nothing to shoot, never on a dedicated server; the player's pawn is read null-checked, for
// looks only). Only flocks within 300 m of the camera are drawn and moved; none at night.
// Live: jeeb.Birds (0 none), jeeb.Birds.Size, jeeb.Birds.Scare (m), jeeb.Birds.Land (0 never land), jeeb.Birds.Test (1 a flock wheels in
// front of the camera, 2 it lands 14 m ahead). Log JEEBBIRDS.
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
	enum class EState : uint8 { Fly, Land, Ground, Scatter };
	struct FBird
	{
		float Radius = 500.f, Speed = 0.5f, Phase = 0.f, Bob = 0.f, Tilt = 0.f, FlapPhase = 0.f;
		bool bSong = false;   // (a songbird: its own meshes)
		FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector, Slot = FVector::ZeroVector;
		float Bank = 0.f, Flap = 0.f, Yaw = 0.f, Pitch = 0.f, Rate = 24.f;
		float NextAct = 0.f, ActT = -1.f, ActLen = 0.f; int32 Act = 0; FVector HopFrom = FVector::ZeroVector, HopTo = FVector::ZeroVector;
		bool bFresh = true, bPerched = false;
	};
	struct FFlock
	{
		FVector2D Home; float Height = 2500.f, Ground = 0.f, R1 = 6000.f, R2 = 4000.f, W = 0.03f, Phase = 0.f;
		int32 First = 0, Num = 0; bool bOn = false, bSmall = false, bTown = false;
		EState State = EState::Fly; float Until = 0.f; FVector Spot = FVector::ZeroVector; FVector Away = FVector::ZeroVector; bool bRoof = false;
		// (2026-12-09, owner: "more intricate", flocks that wheel and swerve together, not loops) the flock's middle is flown, not drawn on a
		// fixed loop: a heading that wanders, holds a wheel for a while or swerves hard, and is turned back toward home at its range's edge
		FVector2D Mid = FVector2D::ZeroVector; float Head = 0.f, TurnRate = 0.f, TurnWant = 0.f, NextTurn = 0.f, Wave = 0.f; bool bMidSet = false;
		FRandomStream Rs;
	};
	bool ChooseSpot(FFlock& F, const FVector& Mid, const FVector& Cam, const FRotator& CamRot, bool bTestSpot);
	void SetPerched(int32 Bird, bool bPerched);
	TArray<FFlock> Flocks;
	TArray<FBird> Birds;
	UPROPERTY() TArray<UStaticMeshComponent*> Bodies;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> Mats;
	UPROPERTY() UStaticMesh* FlyMesh = nullptr;
	UPROPERTY() UStaticMesh* PerchMesh = nullptr;
	UPROPERTY() UStaticMesh* SongFlyMesh = nullptr;
	UPROPERTY() UStaticMesh* SongPerchMesh = nullptr;
	int32 LastTest = 0;
};
