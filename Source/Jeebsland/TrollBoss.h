#pragma once

// The cave troll boss of Trollmaw Cave near Oak Hill (2026-12-05, Docs/TrollBossPlan.md; owner: "a side quest about having to go kill a giant
// troll in a cave ... I want the troll to be big and attack the players ... see how other video games handle boss battles").
//  - ATrollBoss is ONE replicated actor the server spawns in the boss cave's chamber (Caves.h, JeebCaves::Boss). The server runs his mind:
//    asleep until a living player stands in the chamber, then a roar and the fight: he walks at his target and picks one of three blows, each
//    with a slow wind-up and a red mark on the floor (the tell): the club SLAM (heavy within the circle, then a shockwave ring along the floor
//    that a jump clears), the SWEEP (everyone close in front is thrown back) and the CHARGE (a straight run across the room that knocks down
//    whoever is in the lane; reaching the wall leaves him stunned). At half health he roars and is ENRAGED: faster, and slams send two rings.
//  - He never leaves the chamber. Nobody alive in it for ResetSeconds: he walks home and heals. Beaten: he lies, and stands again after
//    RespawnSeconds. Everyone who did a fair share of the damage (by account, so a death or a relog keeps it) and is near gets the quest's
//    kill, the XP and their own roll of the loot straight into the pack (Foes.csv row TrollBoss).
//  - Players' machines get his place, state, the server time the state began, the blow's mark and the phase, and draw the body (Meshy model
//    /Game/TrollBoss, clips by UNpcAnimInstance), the floor marks and the shockwave from those alone. The HUD's boss bar is KnightHUDBoss.cpp.
// Numbers: Tuning.ini [TrollBoss]. Log JEEBBOSS. Tests: -TrollBossTest (Tools/boss_net.sh), jeeb.Test.GoBoss, jeeb.Test.BossDo.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HitBoxes.h"
#include "TrollBoss.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UHealthComponent;
class UAnimSequence;
class AKnightCharacter;

enum class EBossState : uint8 { Sleep, Wake, Chase, SlamWind, SlamHit, SweepWind, SweepHit, ChargeWind, Charging, Stunned, Enrage, Return, Dead };

USTRUCT()
struct FBossMove
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Loc = FVector::ZeroVector;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Speed = 0;
};

UCLASS()
class ATrollBoss : public AActor
{
	GENERATED_BODY()

public:
	ATrollBoss();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static void Spawn(UWorld* World);            // (server, KnightGameState's world build; nothing without the boss cave)
	static ATrollBoss* Get(const UWorld* World);

	EBossState StateNow() const { return EBossState(RepState); }
	bool IsAwake() const { return StateNow() != EBossState::Sleep && StateNow() != EBossState::Dead && StateNow() != EBossState::Return; }
	bool IsEnraged() const { return bPhase2; }
	float StateTime() const;                     // seconds since the state began, by the server's clock (every machine)
	FString BossName() const;
	UPROPERTY() UHealthComponent* Hp = nullptr;
	// Is this spot in the fight (the chamber's floor, the server's own test for a pawn's place; the same numbers on every machine)?
	static bool InArena(const FVector& P);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() USceneComponent* Root = nullptr;
	UPROPERTY() USkeletalMeshComponent* Body = nullptr;
	UPROPERTY() UStaticMeshComponent* Club = nullptr;
	UPROPERTY() class UPointLightComponent* FillLight = nullptr;   // a soft light of his own, so he reads in the dark middle of the chamber
	UPROPERTY() UMaterialInstanceDynamic* BodyMat = nullptr;
	UPROPERTY() UAnimSequence* Clips[7] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };   // Idle Walk Run Slam Sweep Roar Death
	UPROPERTY() UProceduralMeshComponent* MarkDisc = nullptr;   // the slam's filling circle
	UPROPERTY() UProceduralMeshComponent* MarkRing = nullptr;   // ... and its rim
	UPROPERTY() UProceduralMeshComponent* MarkFan = nullptr;    // the sweep's fan
	UPROPERTY() UProceduralMeshComponent* MarkLane = nullptr;   // the charge's lane
	UPROPERTY() UProceduralMeshComponent* Wave[2] = { nullptr, nullptr };   // the slam's shockwave rings

	UPROPERTY(ReplicatedUsing = OnRep_Move) FBossMove RepMove;
	UPROPERTY(Replicated) uint8 RepState = 0;
	UPROPERTY(Replicated) double RepStateAt = 0.0;               // server world seconds when the state began
	UPROPERTY(Replicated) float RepWind = 1.f;                    // this wind-up's length (s), so every machine times the clip alike
	UPROPERTY(Replicated) FVector_NetQuantize RepAim;             // the slam's spot / the charge's end
	UPROPERTY(Replicated) FVector_NetQuantize RepWave;            // the last slam's spot (the shockwave's middle)
	UPROPERTY(Replicated) double RepWaveAt = -100.0;             // server world seconds of that slam's hit
	UPROPERTY(Replicated) uint8 RepWaves = 1;                     // rings that slam sent (2 when enraged)
	UPROPERTY(Replicated) bool bPhase2 = false;
	UFUNCTION() void OnRep_Move();
	double MoveAt = 0.0;
	float Speed = 0.f, Yaw = 0.f;
	float FloorZ = 0.f;
	FVector2D Home = FVector2D::ZeroVector; float HomeYaw = 0.f;
	FVector2D ArenaC = FVector2D::ZeroVector; float ArenaR = 1000.f;
	double ServerNow() const;
	void BuildBody();
	void TickLook(float Dt);
	void GatherHurt(TArray<JeebHit::FCapsule>& Out) const;

	// ---- server
	struct FCredit { int32 Damage = 0; TWeakObjectPtr<AKnightCharacter> Last; double At = 0.0; };
	TMap<FString, FCredit> Credit;       // by account: who hurt him this fight, how much, and when last
	FRandomStream Rand;
	float Cool = 0.f, ChargeCool = 0.f, EmptyT = 0.f;
	int32 LastHp = 0;
	bool bHitDone = false, bHitWall = false;
	FVector2D ChargeDir = FVector2D::ZeroVector;
	TWeakObjectPtr<AKnightCharacter> Target;
	TSet<TWeakObjectPtr<AKnightCharacter>> HitSet;       // struck by the blow in hand
	struct FWave { FVector2D At; double From; float Last = 0.f; TSet<TWeakObjectPtr<AKnightCharacter>> Done; };
	TArray<FWave> Waves;
	int32 TestLoop = 0;                  // (jeeb.Test.BossDo: repeats one blow for pictures)
	void SetState(EBossState S, const TCHAR* Why);
	void TickMind(float Dt);
	void TickWaves();
	void Fighters(TArray<AKnightCharacter*>& Out) const;
	AKnightCharacter* PickTarget(const TArray<AKnightCharacter*>& In) const;
	bool Step(const FVector2D& To, float Want, float Dt);
	void Face(const FVector2D& To, float Rate, float Dt);
	void SendMove();
	void Strike(AKnightCharacter* K, float Damage, float Push, bool bDrop, const FVector2D& From);
	void SlamLands();
	void SweepLands();
	void StartFight(int32 Players);
	void Calm(const TCHAR* Why);
	void Beaten(AActor* From);
	void Rise();
	static FString KeyOf(const AKnightCharacter* K);
	friend struct FBossTest;
	friend void JeebBossTestTick(ATrollBoss* B, float Dt);
	friend class AKnightHUD;
};
