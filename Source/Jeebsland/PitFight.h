#pragma once

// Steele Creek's fighting ring and its PvP matches (owner, 2026-11-29: "rebuild the boxing ring in steele creek and change it so other
// players can view the fights from outside ... set up the pvp fighting mode and create a queue ... each player has 30 seconds in their
// gate ... to pick how many ingots they want to wager. The lower number of ingots is what they play for. After a match, the winning
// player stays and they get a pvp win.")
//  - ASteelePit is one replicated actor (spawned by the server in the world build, KnightGameState.cpp) standing on the old Fight pit
//    plot's level pad (SteeleCreek.h "FightPit"; the old sunken-looking pit model is no longer drawn). Every machine builds the same
//    flat, ground-level ring from constants in BeginPlay: an earth floor, rope sides on posts, bones outside, and two gate boxes on the
//    west and east sides with doors into the ring. Its walls are invisible pawn-only boxes (eye height and above stay open, so anyone
//    outside sees in); the doors' solids follow the replicated phase.
//  - The SERVER decides everything: who is in the queue (E at the join post, south side), who fights, the wagers, the stake, the knockout
//    and the payout. Clients only ask (AKnightCharacter::ServerPit) and draw (KnightHUDPit.cpp).
//  - Match: the two fighters are put in their gates (doors shut) and each has [PitFight] WagerSeconds to pick a wager from the ingots they
//    carry (mouse wheel, E locks). The stake is the lower of the two (clamped to what each still holds); the server takes it from both and
//    holds it. The doors open; blows between the two count (anywhere in Steele Creek's ring, PvP zone or not), nobody else can hurt them or be
//    hurt by them, and a fall to 0 health is a knockout, not a death (no sack, no item loss). The winner gets both stakes and a PvP win
//    (JeebLeaders_RecordPvpWin, PvpWins.h), stays as champion and the next in the queue enters the other gate. A fighter who logs out
//    forfeits (during the fight the other wins the pot; during the wager nothing was taken). Leaving Steele Creek drops you from the queue.
// Log JEEBPIT. Test: -PitTest (PitFight.cpp, Tools/pit_net.sh).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PitFight.generated.h"

class AKnightCharacter;
class UBoxComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

enum class EPitPhase : uint8 { Idle, Wager, Fight, Over };
enum class EPitOp : uint8 { Join, Leave, Wager, Lock };

UCLASS()
class ASteelePit : public AActor
{
	GENERATED_BODY()

public:
	ASteelePit();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ASteelePit* Get(const UWorld* World);
	static void Spawn(UWorld* World);   // (server, the world build; nothing when Steele Creek is off)

	// (server) a player's request (AKnightCharacter::ServerPit)
	void Ask(AKnightCharacter* K, EPitOp Op, int32 Value);
	// (server) K's health has reached 0 from a blow: true if that is a pit knockout (handled here: he does not die)
	bool Knockout(AKnightCharacter* K);
	// May From hurt To? -1 not the pit's business, 0 no, 1 yes (every machine; the server's word decides)
	int32 HurtRule(const AActor* From, const AActor* To) const;

	EPitPhase PhaseNow() const { return EPitPhase(Phase); }
	bool IsFighter(const AActor* A) const;
	int32 SlotOf(const AActor* A) const;
	AKnightCharacter* Fighter(int32 Slot) const { return Slot == 0 ? FighterA : FighterB; }
	int32 QueuePos(const AActor* A) const;   // 1-based, 0 not queued
	int32 QueueLen() const { return Queue.Num(); }
	float SecondsLeft() const;
	int32 WagerOf(int32 Slot) const { return Slot == 0 ? WagerA : WagerB; }
	bool LockedOf(int32 Slot) const { return Slot == 0 ? bLockA : bLockB; }
	int32 GetStake() const { return Stake; }
	const FString& LastResult() const { return Result; }
	int32 ChampionSlot() const { return int32(Champ) - 1; }
	int32 ChampionWins() const { return ChampWins; }

	// Places (world cm)
	FVector Centre() const { return FVector(C.X, C.Y, Z); }
	FVector JoinSpot() const;
	FVector GateSpot(int32 Slot) const;
	FVector OutSpot(int32 Which) const;
	bool InRing(const FVector& P, float Pad = 0.f) const;
	bool InGate(const FVector& P, int32 Slot, float Pad = 0.f) const;
	bool InArena(const FVector& P, float Pad = 0.f) const { return InRing(P, Pad) || InGate(P, 0, Pad) || InGate(P, 1, Pad); }
	bool NearJoin(const AActor* A, float Slack = 0.f) const;

	// sizes (cm)
	static constexpr float R = 550.f;        // the ring's half size (11 x 11 m)
	static constexpr float GateW = 260.f;    // a gate box's inside width, along the ring's side
	static constexpr float GateD = 250.f;    // and its depth out from the ring

	// (non-Shipping) the -PitTest drivers
	void TickTest(float Dt);
	void TickClientTest(float Dt);

private:
	UPROPERTY(Replicated) uint8 Phase = 0;
	UPROPERTY(Replicated) AKnightCharacter* FighterA = nullptr;   // the west gate
	UPROPERTY(Replicated) AKnightCharacter* FighterB = nullptr;   // the east gate
	UPROPERTY(Replicated) TArray<AKnightCharacter*> Queue;
	UPROPERTY(Replicated) float PhaseEnds = 0.f;   // server world seconds
	UPROPERTY(Replicated) int32 WagerA = 0;
	UPROPERTY(Replicated) int32 WagerB = 0;
	UPROPERTY(Replicated) bool bLockA = false;
	UPROPERTY(Replicated) bool bLockB = false;
	UPROPERTY(Replicated) int32 Stake = 0;
	UPROPERTY(Replicated) uint8 Champ = 0;   // 0 none, 1 A, 2 B
	UPROPERTY(Replicated) int32 ChampWins = 0;
	UPROPERTY(Replicated) FString Result;

	FVector2D C = FVector2D::ZeroVector;   // centre (world cm)
	float Z = 0.f;                         // floor (the pad's level)
	float Think = 0.f;
	float DoorOpen = 0.f;                  // 0 shut, 1 open (eased on every machine)
	UPROPERTY() USceneComponent* DoorHinge[2];
	UPROPERTY() UBoxComponent* DoorSolid[2];

	float Now() const;
	void BuildRing();
	void Place(AKnightCharacter* K, const FVector& At, float Yaw);
	void Heal(AKnightCharacter* K);
	void Say(AKnightCharacter* K, const FString& Text, const FColor& Col = FColor(255, 210, 120));
	void SetFighter(int32 Slot, AKnightCharacter* K) { if (Slot == 0) FighterA = K; else FighterB = K; }
	void StartWager();
	void StartFight();
	void EndMatch(int32 WinnerSlot, const TCHAR* How);
	void Forfeit(int32 Slot, const TCHAR* Why);
	void ServerThink();
	FString NameOf(const AKnightCharacter* K) const;
#if !UE_BUILD_SHIPPING
	float TestT = 0.f; int32 TestStage = 0; float StageAt = 0.f;
	TWeakObjectPtr<AKnightCharacter> TestDummy;
	int32 TestIngA = 0, TestIngB = 0; float TestWagerT0 = 0.f; float TestFirstAt = -1.f; bool bDummyB = false; TWeakObjectPtr<AKnightCharacter> TestA, TestB;
	bool bClientAsked = false; int32 ClientSent = -1;
	void Check(bool bOk, const FString& What);
#endif
};

namespace JeebPit
{
	bool LocalWagering(const AKnightCharacter* K);   // (this machine) K is choosing his wager: the wheel picks the amount, not a kick or roll
	bool LocalUseE(AKnightCharacter* K);             // (this machine) E belongs to the pit right now: lock in, leave, join; true if used
	bool Prompt(const AKnightCharacter* K, FString& Out);
}
