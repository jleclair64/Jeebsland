#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "KnightGameState.generated.h"

// A cottage door the server has changed (open, or unlocked), sent to every player
USTRUCT()
struct FDoorState
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Loc = FVector::ZeroVector;
	UPROPERTY() bool bOpen = false;
	UPROPERTY() bool bLocked = false;
};

// One rock, tree or fishing spot that is not full (online: the server's count, sent to every player)
USTRUCT()
struct FNodeCharge
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Loc = FVector::ZeroVector;
	UPROPERTY() int32 Charges = 0;
};

// Builds the world. The game state exists on the server AND on every client (the game mode lives only on the server), so
// each machine builds its own copy of the procedural world here, the same way every time (fixed random seeds).
// Rule for multiplayer: anything built here is LOCAL to each machine. Things players change or fight (rocks, trees, enemies,
// drops, the horse) must later become server-owned replicated actors; for now each machine has its own copy of those.
UCLASS()
class AKnightGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AKnightGameState();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Online, every machine has its own copy of the rocks, trees and fishing spots, but the server's charges are the real ones.
	// The server lists every node that is not full here; each player's machine sets its copies to match.
	void SetNodeCharges(const FVector& Loc, int32 Charges, int32 Max);
	// Cottage doors: the server's are the real ones; players' machines copy them (OnRep_Doors)
	void SyncDoor(class ACottage* Hut);
	// The open houses' doors (HouseInterior.h) share the list, keyed by their hinge
	void SyncDoor(class AHouseInterior* House);
	bool FindDoor(const FVector& Loc, bool& bOutOpen) const;

	// The trading post's stock this hour, as the server has it (so everyone sees the same "3 left")
	UPROPERTY(Replicated) int64 StoreHour = -1;
	UPROPERTY(Replicated) TArray<int32> StoreLeft;
	// The stone circles' test wake (StoneCircle.h; set by the server only through jeeb.Stones.WakeNow or -StoneWakeIn, not Shipping): its noon on the server clock, -1 none
	UPROPERTY(Replicated) double StoneTestNoon = -1.0;
	UPROPERTY(Replicated) int32 StoneTestCircle = -1;
	void SyncStore();                        // server: after a sale

	// A floating damage number, from the server to every player (see JeebCombat::AddNumber)
	UFUNCTION(NetMulticast, Unreliable) void MulticastNumber(FVector_NetQuantize Loc, int32 Amount, uint8 Type);
	static void ApplyStore(UWorld* World);   // a player's machine: puts the server's counts into its own store list
	static inline float FogScale = 1.f;   // (TownLab's new look thickens the haze; 1 everywhere else)
	// (2026-12-11, agent worldload) A player's machine builds the world over several frames behind a loading screen (BuildWorld's steps):
	// true until the last step has run. A world server and standalone tests build at once and are never loading after BeginPlay.
	bool IsWorldLoading() const { return (!bBuildStarted && GetNetMode() == NM_Client) || (bStagedLoad && LoadNext < LoadSteps.Num()); }
	float LoadProgress() const { return LoadSteps.Num() ? float(LoadNext) / float(LoadSteps.Num()) : 1.f; }
	const TCHAR* LoadStepName() const { return LoadSteps.IsValidIndex(LoadNext) ? LoadSteps[LoadNext].Key : TEXT(""); }
	// whether this world is still being built here (a player's machine before its world's GameState arrives counts as loading too)
	static bool WorldLoading(const UObject* WorldContext);
	// whether an actor is part of the world itself: placed in the map, or made by one of BuildWorld's steps (tagged as it is spawned).
	// Builders that look round the world (the fill's scan of solids) count only these: a player's machine builds its world over frames
	// and meanwhile gets other things (players' gear, things the server sends), which the server never saw when it built the same world.
	static bool IsWorldPiece(const AActor* A);

protected:
	virtual void BeginPlay() override;

private:
	void BuildWorld();
	// the world's build steps, in order (BuildWorld), and how far this machine has got
	TArray<TPair<const TCHAR*, TFunction<void()>>> LoadSteps;
	int32 LoadNext = 0;
	bool bStagedLoad = false;
	double LoadStartTime = 0.0, LoadStepsMs = 0.0, LoadLongestMs = 0.0, LoadLongestFrameMs = 0.0;
	const TCHAR* LoadLongestStep = TEXT("");
	int32 LoadFrames = 0;
	bool bFinishMeshes = false;
	bool bBuildStarted = false;
	bool bLoadPhysicsWas = true;
	uint64 LoadBeginFrame = 0;
	double BuildStartTime = 0.0, LoadLastTick = 0.0;
	FString LoadPlansNote;
	TArray<TWeakObjectPtr<class UCharacterMovementComponent>> HeldMovers;
	TArray<TPair<TWeakObjectPtr<UObject>, bool>> LoadPaused;   // (actors and components the steps made, held still while loading, with their own tick switch)
	void BeginStagedLoad();
	void RunLoadSteps(double BudgetMs, int32 StopAt = MAX_int32);
	void FinishStagedLoad();
	void HoldStillWhileLoading();
	TSet<TWeakObjectPtr<AActor>> LoadHeld;
	void HoldLocalKnights(bool bHold);

	void BuildMoveLab();     // the MoveLab map: a small flat test area for working on moves
	void SetupShotMode();    // -JeebShot test pictures

	UPROPERTY(ReplicatedUsing = OnRep_Nodes) TArray<FNodeCharge> NodeCharges;
	UFUNCTION() void OnRep_Nodes();
	UPROPERTY(ReplicatedUsing = OnRep_Doors) TArray<FDoorState> Doors;
	UFUNCTION() void OnRep_Doors();
	void OnRep_DoorsApply();

	TWeakObjectPtr<class AExponentialHeightFog> FogActor;
	float FogNow = 0.012f;

	// Test screenshot mode (-JeebShot, single player only)
	bool bShotMode = false;
	bool bShotTaken = false;
	float ShotClock = 0.f;
	FRotator ShotRot = FRotator::ZeroRotator;
	FString ShotName = TEXT("shot");
	// -ShotMove=jab: instead of one picture, the knight (turned -ShotFacing degrees from the camera, 90 = side-on) does that
	// move and a picture is saved every other frame (run with -benchmark -fps=30 for even steps): Saved/Shots/<name>_000.png ...
	FString ShotMove;
	float ShotFacing = 90.f, ShotMoveClock = -1.f;
	int32 ShotFrame = 0;};
