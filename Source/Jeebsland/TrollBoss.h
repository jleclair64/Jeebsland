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

enum class EBossState : uint8 { Sleep, Wake, Chase, SlamWind, SlamHit, SweepWind, SweepHit, ChargeWind, Charging, Stunned, Enrage, Return, Dead, RockWind, RockHit };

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
	bool IsEnraged() const { return Phase >= 3; }
	int32 PhaseNow() const { return Phase; }    // 1 .. 3 (2026-12-05b: angered at BossPhase2At, enraged at BossPhase3At)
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
	// The tells (2026-12-05b, the owner: "the red lines on the ground look kind of weird and unnatural"): no painted marks. A soft dark
	// shadow grows where a blow will land, the floor cracks open under the slam, dust rises and stones trickle from the roof; the shockwave
	// is a rolling ring of dust. Same spots and timings as before. Looks only, from the replicated state (M_BossFx, Tools/build_boss_fx.py).
	UPROPERTY() UProceduralMeshComponent* Shade[7] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };   // [0] the slam's spot, [1..6] the rockfall's
	UPROPERTY() UProceduralMeshComponent* FanShade = nullptr;   // the sweep's reach in front of him
	UPROPERTY() UProceduralMeshComponent* LaneShade = nullptr;  // the charge's lane (a scuffed furrow)
	UPROPERTY() UProceduralMeshComponent* Wave[2] = { nullptr, nullptr };   // the slam's shockwave rings (low rolling dust)
	UPROPERTY() UProceduralMeshComponent* Cracks = nullptr;     // the floor splitting under a slam
	UPROPERTY() class UInstancedStaticMeshComponent* Puffs = nullptr;    // dust (a pool of soft balls)
	UPROPERTY() class UInstancedStaticMeshComponent* Stones = nullptr;   // falling stones and the rockfall's boulders
	UPROPERTY() TArray<UStaticMeshComponent*> Ingots;                   // the gold that spills from him when he falls (looks: each share goes to the pack)
	struct FPuff { FVector P = FVector::ZeroVector, V = FVector::ZeroVector; float Born = -100.f, Life = 1.f, S0 = 50.f, S1 = 150.f; };
	struct FStone { FVector P0 = FVector::ZeroVector, V = FVector::ZeroVector; float Born = -100.f, Land = 1.f, Size = 20.f, Spin = 0.f, Lie = 3.f; FRotator R0 = FRotator::ZeroRotator; float FloorAt = 0.f; };
	TArray<FPuff> PuffList; TArray<FStone> StoneList;
	TArray<FTransform> PuffPrev, StonePrev;
	int32 NextPuff = 0, NextStone = 0;
	float StoneR = 50.f;                    // SM_TrollRock's own radius (cm)
	double FxStateAt = -1.0; uint8 FxState = 255;   // the state the looks last started
	float FxClock = 0.f, PuffDebt = 0.f, TrickleDebt = 0.f, WaveDebt = 0.f;
	uint32 CrackSeed = 0; float CrackFade = 0.f; FVector CrackAt = FVector::ZeroVector; float CrackBuilt = -1.f;
	float HitFlash = 0.f, Flinch = 0.f;
	bool bDeathDust = false, bIngotsOut = false, bPushDust = false, bRocksDown = false;
	// (playtest 2026-12-05) a body you can't walk into: blocks pawns only, on every machine (off while he lies dead)
	UPROPERTY() class UCapsuleComponent* Block = nullptr;
	// (playtest 2026-12-05) the club drops from his hand when he dies and settles on the floor (looks only, every machine)
	FTransform ClubRel = FTransform::Identity;
	// (2026-12-06) a real physics club: a capsule body with a copy of the mesh, made at the drop, gone when he stands (never replicated)
	UPROPERTY() class UCapsuleComponent* DropBody = nullptr;
	UPROPERTY() UStaticMeshComponent* DropMesh = nullptr;
	UPROPERTY() class UBoxComponent* DropFloor = nullptr;   // (the chamber's flat floor for the club alone, on players' machines)
	bool bClubDropped = false, bClubLogged = false;
	FVector ClubLast = FVector::ZeroVector;
	float ClubT = 0.f, ClubStill = 0.f;
	void ClearDrop();
	void TickClubDrop(float Dt, EBossState S, float St);
	// (playtest 2026-12-05) the roar: the local player's camera turns a little toward his head so it reads (looks only)
	void TickRoarCam(float Dt, EBossState S, float St);
	void BuildFx();
	void TickFx(float Dt);
	void Puff(const FVector& At, const FVector& Vel, float Life, float S0, float S1);
	void Stone(const FVector& From, const FVector& Vel, float FloorAt, float Size, float Lie);
	void DustBurst(const FVector& At, int32 N, float Speed, float Size);
	void RoofTrickle(const FVector& Mid, float Spread, int32 N, float Size);
	void BuildCracks(float Grow);

	UPROPERTY(ReplicatedUsing = OnRep_Move) FBossMove RepMove;
	UPROPERTY(Replicated) uint8 RepState = 0;
	UPROPERTY(Replicated) double RepStateAt = 0.0;               // server world seconds when the state began
	UPROPERTY(Replicated) float RepWind = 1.f;                    // this wind-up's length (s), so every machine times the clip alike
	UPROPERTY(Replicated) FVector_NetQuantize RepAim;             // the slam's spot / the charge's end
	UPROPERTY(Replicated) FVector_NetQuantize RepWave;            // the last slam's spot (the shockwave's middle)
	UPROPERTY(Replicated) double RepWaveAt = -100.0;             // server world seconds of that slam's hit
	UPROPERTY(Replicated) uint8 RepWaves = 1;                     // rings that slam sent (2 when enraged)
	UPROPERTY(Replicated) uint8 Phase = 1;                        // 1 .. 3 (2 angered: the rockfall, two rings; 3 enraged: faster, slams twice)
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> RepRocks;   // the rockfall's spots (up to 6)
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
	float Cool = 0.f, ChargeCool = 0.f, EmptyT = 0.f, RockCool = 0.f;
	bool bCombo = false;                 // (enraged) the second slam of a pair is under way
	TMap<TWeakObjectPtr<AKnightCharacter>, double> ToldOut;   // (told when their blow or arrow from outside his chamber did nothing)
	void RocksLand();
	void ToPhase(int32 P);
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
	void Strike(AKnightCharacter* K, float Damage, float Push, bool bDrop, const FVector2D& From, float Stun = 0.35f, bool bKnock = false);   // (bKnock: the slam and sweep knock him down, AKnightCharacter::BigKnock)   // (Stun 0.5 or more: the big flinch)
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
