#pragma once

// The three quest bosses of The Deeps (2026-12-07, agent creatures; Docs/Quests/NewQuests.md; owner: "develop 3 new quests similar to the
// troll in the cave quest"). One class, three kinds, each fighting in its own room of The Deeps (DeepCaves.h):
//  - the Hollow Warden (a spirit, the Shrine): Grave Lances (rings that fill, then spears of light), the Wail (a cone in front), the Toll (a
//    wide ring round him; stand CLOSE), and in his second phase the Hollowing (he fades, cold mist gathers behind his man, he steps out of it
//    and wails at once);
//  - the Shardheart Construct (a crystal golem, the crystal grotto): the Prism Beam (a line that widens, then a beam; a fan of three later),
//    Shard Eruption (patches under everyone, then spikes), the Shatter Pulse (a circle round him; get away), after which he vents: his heart
//    glows red and he takes double damage;
//  - Grubnik the Gilded, the Goblin King (the Lair): Bomb Toss (circles where the bombs will land, the bombs arc in), Smoke and Stab (he
//    vanishes; a mark glows behind his man; he pops out there and stabs), the Tantrum (a spin round him) and, once, the Greedy Gulp (hurt
//    him enough while he drinks and he chokes; else he heals).
// ONE replicated actor per boss, spawned by the server (AQuestPeople, once the world is built). The server runs the mind, the damage, the
// credit (by account, like ATrollBoss), the loot (Foes.csv rows HollowWarden, ShardheartConstruct, GoblinKing) and the quest's kill step
// (UQuestComponent::OnFoeBeaten). Players' machines get his place, state, move, the server time it began, its wind-up and its spots, and
// draw the body, the tells and the effects from those alone. The floor under the tells comes from the Deeps' rock field (JeebDeep::Field),
// the same on every machine. Numbers: Tuning.ini [QuestBosses]. Log JEEBQBOSS. Tests: -QuestBossTest=<Warden|Construct|Goblin> (server and
// two clients, Tools/qboss_net.sh), jeeb.Test.QBossGo / jeeb.Test.QBossDo (single player), -JeebQuestRun (QuestTest.cpp).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HitBoxes.h"
#include "QuestBoss.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UHealthComponent;
class UPointLightComponent;
class UCapsuleComponent;
class AKnightCharacter;
class UAnimSequence;

enum class EQBKind : uint8 { Warden, Construct, Goblin, Gnawer, Num };   // (Gnawer 2026-12-11: Grindmaw the Rockgnawer in the Delve under Steele Creek; it fights as the Construct does, in its own rock body)
enum class EQBState : uint8 { Sleep, Wake, Chase, Wind, Act, Phase, Vent, Stunned, Return, Dead };
enum class EQBMove : uint8 { None, Lances, Wail, Toll, Blink, Beam, Erupt, Pulse, Bombs, Smoke, Spin, Drink, Num };

USTRUCT()
struct FQBossPlace
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Loc = FVector::ZeroVector;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Speed = 0;
};

UCLASS()
class AQuestBoss : public AActor
{
	GENERATED_BODY()

public:
	AQuestBoss();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static void SpawnAll(UWorld* World);                       // (server; nothing without The Deeps)
	static AQuestBoss* Find(const UWorld* World, EQBKind Kind);
	static AQuestBoss* RoomOf(const UWorld* World, const FVector& P);   // the boss whose room this spot is in (the HUD's bar; null if none)
	static const TCHAR* KindName(EQBKind K);                  // Warden, Construct, Goblin (tests, logs)

	EQBKind KindNow() const { return EQBKind(RepKind); }
	EQBState StateNow() const { return EQBState(RepState); }
	EQBMove MoveNow() const { return EQBMove(RepMove); }
	bool IsAwake() const { const EQBState S = StateNow(); return S != EQBState::Sleep && S != EQBState::Dead && S != EQBState::Return; }
	bool IsWeak() const { return StateNow() == EQBState::Vent || StateNow() == EQBState::Stunned; }
	int32 PhaseNow() const { return Phase; }
	float StateTime() const;                 // seconds since the state began, by the server's clock (every machine)
	float WindLen() const { return RepWind; }
	FString BossName() const;
	FString QuestTitle() const;              // the quest that sends you here (the HUD's line under his name)
	FName FoeKey() const;                    // Foes.csv row and the quest's kill target
	float PhaseShare() const;                // health share where his second phase begins (the bar's notch)
	FString Callout() const;                 // what the HUD says as the phase turns, or while he is weak ("" none)
	bool InArena(const FVector& P) const;    // in his room (on every machine: the room's shape and height, never collision)
	FVector ArenaMid() const { return FVector(ArenaC, FloorZ); }
	UPROPERTY() UHealthComponent* Hp = nullptr;

protected:
	virtual void BeginPlay() override;

private:
	// ---- replicated
	UPROPERTY(Replicated) uint8 RepKind = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Place) FQBossPlace RepPlace;
	UPROPERTY(Replicated) uint8 RepState = 0;
	UPROPERTY(Replicated) uint8 RepMove = 0;
	UPROPERTY(Replicated) double RepStateAt = 0.0;
	UPROPERTY(Replicated) float RepWind = 1.f;
	UPROPERTY(Replicated) FVector_NetQuantize RepAim;
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> RepSpots;
	UPROPERTY(Replicated) uint8 Phase = 1;
	UPROPERTY(Replicated) int32 RepNum = 0;      // (the gulp: the health he had as he began to drink)
	UFUNCTION() void OnRep_Place();
	double PlaceAt = 0.0;

	// ---- every machine
	FVector2D ArenaC = FVector2D::ZeroVector, Home = FVector2D::ZeroVector;
	float ArenaR = 700.f, FloorZ = 0.f, HomeYaw = 0.f, Yaw = 0.f, Speed = 0.f;
	float RoomRx = 1000.f, RoomRy = 800.f, RoomYaw = 0.f, RoomHt = 800.f;
	bool bRoom = false;
	TArray<float> FloorGrid; int32 GridN = 0; float GridStep = 100.f; FVector2D GridO = FVector2D::ZeroVector;
	bool SetupArena();
	void BuildFloor();
	float FloorAt(float X, float Y) const;   // the room's floor here (cm), from the rock field
	double ServerNow() const;
	float Scale() const;                     // the body's size
	float Hover() const;                     // cm his origin floats over the floor
	void GatherHurt(TArray<JeebHit::FCapsule>& Out) const;
	float WindFor(EQBMove M) const;
	float ActFor(EQBMove M) const;

	// ---- the server's mind
	struct FCredit { int32 Damage = 0; TWeakObjectPtr<AKnightCharacter> Last; double At = 0.0; };
	TMap<FString, FCredit> Credit;
	FRandomStream Rand;
	TWeakObjectPtr<AKnightCharacter> Target;
	float Cool = 0.f, EmptyT = 0.f;
	float Cd[int32(EQBMove::Num)] = {};
	int32 LastHp = 0;
	bool bHitDone = false, bDrank = false;
	int32 TestLoop = 0;
	TMap<TWeakObjectPtr<AKnightCharacter>, double> ToldOut;
	void SetState(EQBState S, EQBMove M, const TCHAR* Why);
	void Wind(EQBMove M, const TCHAR* Why, float Len = -1.f);
	void TickMind(float Dt);
	void Land(EQBMove M, const TArray<AKnightCharacter*>& F);
	bool PickMove(const TArray<AKnightCharacter*>& F, AKnightCharacter* K);
	void Fighters(TArray<AKnightCharacter*>& Out) const;
	AKnightCharacter* PickTarget(const TArray<AKnightCharacter*>& In) const;
	bool Step(const FVector2D& To, float Want, float Stop, float Dt);
	void Face(const FVector2D& To, float Rate, float Dt);
	void PlaceAtXY(const FVector2D& At);
	void SendPlace();
	void Strike(AKnightCharacter* K, float Damage, float Push, const FVector2D& From, float Stun, bool bDown);
	void MakeSpots(const TArray<AKnightCharacter*>& F, int32 Extra, float Apart);
	FVector2D Behind(const AKnightCharacter* K, float Back) const;
	FVector2D InRoom(const FVector2D& P, float Margin) const;
	void StartFight(int32 Players);
	void Calm(const TCHAR* Why);
	void Beaten(AActor* From);
	void Rise();
	float BaseHealth() const;
	float ExtraHealth() const;
	static FString KeyOf(const AKnightCharacter* K);

	// ---- looks (players' machines; a listen server or single player too)
	UPROPERTY() USceneComponent* Root = nullptr;
	UPROPERTY() UCapsuleComponent* Block = nullptr;
	UPROPERTY() USkeletalMeshComponent* Body = nullptr;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> BodyMats;
	UPROPERTY() UStaticMeshComponent* Held = nullptr;          // (the lantern, the club)
	UPROPERTY() UStaticMeshComponent* Held2 = nullptr;         // (the goblin's pot crown)
	UPROPERTY() UStaticMeshComponent* Potion = nullptr;
	UPROPERTY() TArray<UProceduralMeshComponent*> Shards;      // (the Construct's crystals)
	UPROPERTY() TArray<UMaterialInstanceDynamic*> ShardMats;
	UPROPERTY() UStaticMeshComponent* Heart = nullptr;
	UPROPERTY() UMaterialInstanceDynamic* HeartMat = nullptr;
	UPROPERTY() UPointLightComponent* Glow = nullptr;          // his own light (the dark rooms)
	UPROPERTY() TArray<UPointLightComponent*> RoomLights;      // (the goblin's torches)
	UPROPERTY() TArray<UStaticMeshComponent*> RoomBits;
	UPROPERTY() TArray<UProceduralMeshComponent*> Tells;       // the floor marks, a pool (immediate: drawn again every frame)
	UPROPERTY() TArray<UStaticMeshComponent*> Fx;              // spears, beams, spikes, bombs: a pool
	UPROPERTY() TArray<UMaterialInstanceDynamic*> FxMats;
	UPROPERTY() UInstancedStaticMeshComponent* Puffs = nullptr;
	UPROPERTY() TArray<UAnimSequence*> Clips;                  // Idle Walk Talk
	UPROPERTY() UMaterialInterface* TellMat = nullptr;
	struct FTellShape { int32 Shape = -1, NU = 0, NV = 0; };
	TArray<FTellShape> TellShapes;
	struct FPuff { FVector P = FVector::ZeroVector, V = FVector::ZeroVector; float Born = -100.f, Life = 1.f, S0 = 50.f, S1 = 150.f; };
	TArray<FPuff> PuffList; TArray<FTransform> PuffPrev; int32 NextPuff = 0;
	float FxClock = 0.f, HitFlash = 0.f, FadeShown = 1.f, SpinYaw = 0.f, Bob = 0.f, BodyYaw = -90.f;
	uint8 FxState = 255, FxMove = 255; double FxAt = -1.0;
	int32 NumTells = 0, NumFx = 0;
	struct FShardRest { FVector Rest = FVector::ZeroVector; FRotator Rot = FRotator::ZeroRotator; float Phase0 = 0.f; int32 Group = 0; FVector Fall = FVector::ZeroVector; };
	TArray<FShardRest> ShardRest;
	void BuildLooks();
	void BuildWarden();
	void BuildConstruct();
	void BuildGoblin();
	void BuildPools();
	USkeletalMeshComponent* MakeBody(const TCHAR* Model, float Sc);
	UStaticMeshComponent* AttachTo(UStaticMesh* Mesh, const TCHAR* Bone, const FTransform& Rel);
	void TickLooks(float Dt);
	void TickBody(float Dt, EQBState S, EQBMove M, float St);
	void TickTells(EQBState S, EQBMove M, float St);
	void TickEffects(float Dt, EQBState S, EQBMove M, float St);
	void OnStateSeen(EQBState S, EQBMove M);
	void Puff(const FVector& At, const FVector& Vel, float Life, float S0, float S1);
	void Burst(const FVector& At, int32 N, float Spd, float Size);
	// a floor mark: 0 disc (R1), 1 ring (R0 .. R1), 2 fan (R1 reach, Ang half-angle degrees), 3 lane (R1 long, R0 half-wide). Fill 0..1
	// grows from the middle (disc, fan), the inner edge (ring) or the line (lane); Alpha its opacity; Col its colour
	void Tell(int32 Shape, const FVector2D& At, float YawDeg, float R0, float R1, float Ang, float Fill, float Alpha, const FLinearColor& Col);
	void ShowFx(UStaticMesh* Mesh, const FTransform& Xf, const FLinearColor& Col, float Bright, float Opacity = 1.f);
	FLinearColor Tint(int32 Which) const;
	FVector2D Fwd2() const { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))); }
	friend struct FQBossTest;
	friend struct FQuestRunDriver;
	friend void JeebQBossTestTick(AQuestBoss* B, float Dt);
};
