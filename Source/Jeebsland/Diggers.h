#pragma once

// Nackle's Grabber diggers in the Delve's Goblin Warren (2026-12-11, agent grabbers; Docs/SteeleDeepPlan.md section 2, World Bible 4.4).
// Owner: "trolls and goblins mining down there with pickaxes"; the plan: "Grabber diggers (8-10, hostile): Nackle's gang in the Goblin
// Warren on L2, stealing troll ore. When a player comes within 12 m they shout; some run into the crawls, some throw rocks. Beatable."
//  - ADigger is one goblin digger, the SERVER's: it digs at the warren's wall (a pickaxe swung on the server's clock), and when a player
//    comes within Sight (Foes.csv GoblinDigger, 12 m) it shouts; the gang near it shouts too. Throwers (even numbers) keep 5-15 m off and
//    lob rocks (the server flies each rock and decides the hit); runners (odd numbers, and a thrower hurt below half) run into the
//    warren's side passages, crouch there and come back to dig when nobody is near. Beaten: the killer gets the Foes.csv loot (laid
//    where it fell), Attack XP and quest credit (kill step "GoblinDigger", the quest Short Carts).
//  - Asleep (nothing runs on the server, back at their wall) while no player is underground within [Diggers] DiggerWake (60 m).
//  - ADiggerBand (server only) finds the warren (JeebDelve::FindRoom), its floor on a 1 m grid from the Delve's own rock field (the same
//    numbers on every machine), the dig spots along its wall and the hiding spots in its passages; spawns DiggerCount diggers.
// Players' machines are sent where each digger is, its facing, speed, state, shout time, the throw's wind-up and each rock's flight, and
// play the goblin body (People.csv "Goblin") with the troll miners' pickaxe blow (NpcBody.h DriveBlow).
// Numbers: Foes.csv row GoblinDigger (health, rock damage, speed, sight, leash, wind-up, throw gaps, respawn, XP, loot) and Tuning.ini
// [Diggers]. Lines: Chatter.csv kinds "digger" (muttered while digging) and "diggershout". Tests: Tools/digger_net.sh, Tools/digger_lab.sh.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HitBoxes.h"
#include "Diggers.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UHealthComponent;
class AKnightCharacter;
class ADiggerBand;

namespace JeebDiggers { void SpawnBand(UWorld* World); }   // (server, KnightGameState's world build)

enum class EDigState : uint8 { Dig, Alert, Flee, Hide, Throw, Return, Dead };

USTRUCT()
struct FDigMove
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Loc = FVector::ZeroVector;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Speed = 0;
};

// One thrown rock: where it left the hand, its velocity, the server's clock then, and how long it flew (set again when it stops)
USTRUCT()
struct FDigThrow
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize Vel = FVector::ZeroVector;
	UPROPERTY() float At = -100.f;
	UPROPERTY() float Life = 0.f;
};

UCLASS()
class ADigger : public AActor
{
	GENERATED_BODY()

public:
	ADigger();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EDigState StateNow() const { return EDigState(RepState); }
	bool IsDown() const { return StateNow() == EDigState::Dead; }
	FString DiggerName() const;
	// (HUD, players' machines) a shout for 2.5 s after it spots someone, else now and then a mutter while digging
	bool SayShown(FString& OutLine, float& OutAlpha) const;
	UPROPERTY() UHealthComponent* Hp = nullptr;

	int32 Idx = 0;
	TWeakObjectPtr<ADiggerBand> Band;
	FVector Home = FVector::ZeroVector;   // its dig spot (floor) and the way it faces the wall
	float HomeYaw = 0.f;
	bool bAwake = false;
	bool bTestHold = false;   // (tests) stands, never throws or runs
	int32 Thrown = 0, RockHits = 0;   // (server, tests)
	float MaxSpeedSeen = 0.f;
	FString LastWhy;
#if !UE_BUILD_SHIPPING
	int32 LabRole = -1;   // (-DiggerLab) 0 runs laps, 1 throws at LabB
	FVector2D LabA = FVector2D::ZeroVector, LabB = FVector2D::ZeroVector;
#endif

	// (server) asleep: back at its wall, digging, nothing runs
	void Sleep();
	// (server) someone came near: shout, then throw or run
	void Alarm(AKnightCharacter* K, float Delay);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() USceneComponent* Root = nullptr;
	UPROPERTY() USkeletalMeshComponent* Body = nullptr;
	UPROPERTY() UStaticMeshComponent* Pick = nullptr;
	UPROPERTY() UStaticMeshComponent* HandRock = nullptr;
	UPROPERTY() UStaticMeshComponent* FlyRock = nullptr;
	UPROPERTY(ReplicatedUsing = OnRep_Move) FDigMove RepMove;
	UPROPERTY(Replicated) uint8 RepState = 0;
	UPROPERTY(Replicated) uint8 RepIdx = 0;
	UPROPERTY(Replicated) float RepShoutAt = -100.f;   // the server's clock when it last shouted
	UPROPERTY(Replicated) float RepWindAt = -100.f;    // ... when its last throw's wind-up began
	UPROPERTY(Replicated) FDigThrow RepThrow;
	UFUNCTION() void OnRep_Move();
	double MoveAt = 0.0;
	float BodyYaw = 0.f, Crouch = 0.f, Lean = 0.f, Spin = 0.f;
	void BuildBody();
	void TickLook(float Dt);
	void GatherHurt(TArray<JeebHit::FCapsule>& Out) const;
	double Now() const;

	// server
	FRandomStream Rand;
	float StateT = 0.f, Speed = 0.f, Yaw = 0.f, BlockedT = 0.f, CoolT = 0.f, LostT = 0.f, AlarmDelay = 0.f;
	bool bRunner = false, bWinding = false, bRockLive = false;
	float RockTPrev = 0.f;
	FVector2D Goal = FVector2D::ZeroVector, ThreatAt = FVector2D::ZeroVector;
	TWeakObjectPtr<AKnightCharacter> Target;
	void SetState(EDigState S, const TCHAR* Why);
	void TickMind(float Dt);
	bool Step(const FVector2D& To, float Want, float Dt);   // true when there
	void Face(const FVector2D& P, float Dt);
	void SendMove();
	void Release(AKnightCharacter* K);
	void TickRock();
	void Hurt(AActor* From);
	void Die(AActor* From);
	void Rise();
	AKnightCharacter* Nearest(float Range) const;
	friend class ADiggerBand;
	friend struct FDiggerTest;
};

UCLASS()
class ADiggerBand : public AActor
{
	GENERATED_BODY()
public:
	ADiggerBand();
	virtual void Tick(float DeltaSeconds) override;
	TArray<TWeakObjectPtr<ADigger>> Diggers;
	TArray<FVector> Crawls;   // hiding spots in the warren's side passages (floor)
	FVector2D C = FVector2D::ZeroVector;
	float Rmax = 1000.f, FloorZ = 0.f;
	bool bBuilt = false, bAwake = false;
	float FloorAt(float X, float Y) const;
	bool Walkable(float X, float Y) const;
	// the hiding spot farthest from Threat that is not past it
	FVector2D CrawlAway(const FVector2D& From, const FVector2D& Threat, const ADigger* Self) const;
	bool PlayerNear(const FVector& P, float Range) const;   // an alive player underground this close
protected:
	virtual void BeginPlay() override;
private:
	float BuildClock = 0.f, WakeT = 0.f;
	int32 GridN = 0;
	FVector2D GridO = FVector2D::ZeroVector;
	TArray<float> Floor;
	TArray<uint8> Walk;
	void Build();
	void BuildGrid();
};
