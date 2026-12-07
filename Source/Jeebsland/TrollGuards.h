#pragma once

// Steele Creek's troll guards (2026-11-28, owner: "Two troll guard NPCs stationed outside each entrance that occasionally go on patrol.
// They do not let knights in, and attack knights that try to sneak by, but wizards can enter freely" and "some troll guard NPCs patrolling
// inside of Steele Creek looking for knights and goblins").
//  - ATrollGuard is one guard, the SERVER's: it stands at its post (two outside each of the four bone gates) or walks its beat (four inside,
//    back and forth along the town's lanes). Gate pairs leave on a short walk along the outside of the palisade every few minutes, each
//    gate at its own time (seeded), and come back.
//  - Knights (the knight class: not a troll, not a wizard; the server's own class flags) near a gate from outside are warned; a knight
//    inside the palisade ring is hunted by any guard who sees him (gate guards within GateSight, patrols within PatrolSight), chased and
//    struck (a windup, then a heavy blow through AKnightCharacter::Hurt and TakeReact, like the bandits). Wizards and trolls are ignored.
//  - Guards also chase and swat the pickpocket goblins they spot near them (Goblins.h); goblins run from guards as they run from a swing.
//  - Guards can be beaten (they have health); a beaten guard drops out of sight and is back at his post after RespawnSecs.
// Players' machines get where each guard is, its facing, speed and state and glide it on their own ground (as the goblins do). The body is
// the TrollWarrior (People.csv), played by UNpcAnimInstance. Log JEEBGUARD. Tests: -TrollGuardTest (TrollGuards.cpp, Tools/guard_net.sh).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HitBoxes.h"
#include "TrollGuards.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UHealthComponent;
class AKnightCharacter;
class AGoblin;

namespace JeebTrollGuards
{
	void Spawn(UWorld* World);   // (server, KnightGameState's world build)
	// The palisade ring's inside (Steele Creek's own ring, SteeleCreek.h), with a margin in metres (positive: a little outside counts too)
	bool InTown(const FVector2D& P, float MarginM = 0.f);
	bool ShopRefuses(const class AKnightCharacter* K);   // (server) a knight inside Steele Creek: its traders won't deal with him
}

enum class EGuardState : uint8 { Post, Patrol, Return, Chase, Windup, Strike, Down };

USTRUCT()
struct FGuardMove
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Loc = FVector::ZeroVector;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Speed = 0;
};

UCLASS()
class ATrollGuard : public AActor
{
	GENERATED_BODY()

public:
	ATrollGuard();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EGuardState StateNow() const { return EGuardState(RepState); }
	bool IsDown() const { return StateNow() == EGuardState::Down; }
	UPROPERTY() UHealthComponent* Hp = nullptr;

	// (server, before FinishSpawning) a gate guard: its gate, its side (-1/1), its post and the walk it takes; or a patrol: its beat
	int32 Idx = 0, Gate = -1;
	TArray<FVector2D> Beat;      // world cm: a gate guard's outside walk (there and back), a patrol's lane (back and forth)
	FVector2D PostAt = FVector2D::ZeroVector;
	float PostYaw = 0.f;
	float FirstWalk = 60.f;      // seconds until a gate pair first walks (staggered per gate)
	bool bPatrol = false;
	FString LastWhy;
	AActor* TargetNow() const { return Target.Get(); }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() USceneComponent* Root = nullptr;
	UPROPERTY() USkeletalMeshComponent* Body = nullptr;
	UPROPERTY(ReplicatedUsing = OnRep_Move) FGuardMove RepMove;
	UPROPERTY(Replicated) uint8 RepState = 0;
	UFUNCTION() void OnRep_Move();
	double MoveAt = 0.0;
	float Speed = 0.f, Yaw = 0.f, BodyYaw = 0.f, Lean = 0.f;
	bool bRunLegs = false;   // (local look) the chase run clip is playing (TickLook)
	UPROPERTY() UStaticMeshComponent* Club = nullptr;   // (looks only: his club, on the right hand)
	uint8 LookState = 255; float LookT = 0.f;          // (every machine: how long the state it shows has lasted, for the blow's pose)
	void BuildBody();
	void TickLook(float Dt);
	void GatherHurt(TArray<JeebHit::FCapsule>& Out) const;

	// server
	FRandomStream Rand;
	float StateT = 0.f, SenseT = 0.f, WalkClock = 0.f, BlockedT = 0.f, Cool = 0.f;
	int32 BeatAt = 0, BeatDir = 1;
	bool bOut = false;   // (a gate guard on his walk)
	TWeakObjectPtr<AActor> Target;
	TMap<TWeakObjectPtr<AKnightCharacter>, double> Warned;
	void SetState(EGuardState S, const TCHAR* Why);
	void TickMind(float Dt);
	bool Step(const FVector2D& To, float Want, float Dt);   // true when there
	void SendMove();
	AActor* Spot();          // a knight or a goblin he should go after now (null: nobody)
	bool Wanted(const AActor* A, float Sight) const;
	void Strike();
	void Beaten(AActor* From);
	void Rise();
	friend struct FGuardTest;
};
