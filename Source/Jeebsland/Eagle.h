#pragma once
// Eagles (2026-11-26, Docs/AnimalsPlan2.md): a few birds that circle high over the wild herds, now and then perch on a tree top for a while,
// and drop onto a fresh hunting kill nearby to peck at it for a few seconds (the window to shoot one; it can be shot in flight too). A downed
// eagle falls, drops Eagle Feathers and gives Hunting XP. The server decides everything; players' machines glide the bird to where the
// server says it is. Two still bodies (no rig): wings spread in the air, the perched bird on a branch or the ground.
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HitBoxes.h"
#include "Eagle.generated.h"

class UStaticMeshComponent;
class UHealthComponent;
class UMaterialInstanceDynamic;

enum class EEagleState : uint8 { Circle, Land, Perch, Peck, Leave, Fall, Down };   // (Circle: in the air, flying its moves)
// (server, 2026-12-09) the move a bird in the air is flying (Eagle.cpp "the flight")
enum class EEagleFlight : uint8 { Thermal, Glide, Eight, Swoop, Stoop, Contour };

UCLASS()
class AEagle : public AActor
{
	GENERATED_BODY()
public:
	AEagle();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// (server) every eagle in the world, over the wild herds' homes; and the test lab's birds (-DeerLab, -EagleLab)
	static void SpawnAll(UWorld* World, const TArray<FVector2D>& Homes);
	static void SpawnLab(UWorld* World, const FVector2D& At, const FVector2D& Fw);
	// (server) a hunted animal fell here: the nearest free eagle may come down to it
	static void OnKill(UWorld* World, const FVector& Body);

	EEagleState StateNow() const { return EEagleState(RepState); }
	UPROPERTY() UHealthComponent* Hp = nullptr;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() USceneComponent* Root = nullptr;
	UPROPERTY() UStaticMeshComponent* FlyBody = nullptr;
	UPROPERTY() UStaticMeshComponent* SitBody = nullptr;
	UPROPERTY() USceneComponent* JBody = nullptr;   // (arrows stick to the nearest joint)

	UPROPERTY(Replicated) FVector_NetQuantize RepLoc;
	UPROPERTY(Replicated) FVector_NetQuantize RepVel;
	UPROPERTY(Replicated) uint16 RepYaw = 0;
	UPROPERTY(ReplicatedUsing = OnRep_State) uint8 RepState = 0;
	UFUNCTION() void OnRep_State();

	FVector2D Home = FVector2D::ZeroVector;
	float Radius = 5000.f, Height = 4500.f, CircleA = 0.f, CircleDir = 1.f;
	FVector Goal = FVector::ZeroVector, KillAt = FVector::ZeroVector, Vel = FVector::ZeroVector;
	float StateT = 0.f, StateFor = 0.f, PerchClock = 60.f, SleepClock = 0.f, RespawnT = 0.f, Bank = 0.f, LastYaw = 0.f, LeanTurn = 0.f;   // (LeanTurn: the smoothed yaw rate the bank follows, 2026-12-11)
	bool bSleeping = false, bLab = false;
	UPROPERTY() UMaterialInstanceDynamic* FlapMat = nullptr;   // (looks) the flying body's own copy of its material: Amp is how far the wing tips beat
	float FlapAmp = 0.f;                                      // 0 gliding .. 1 full beats
	int32 PendingFeathers = 0;   // (server) the feathers a bird that was shot down in the air drops where it lands
	void DropFeathers(const FVector& At);
	FRandomStream Rand;
	double RepAt = 0.0;

	void SetState(EEagleState S, const TCHAR* Why);
	void TickServer(float Dt);
	void TickLook(float Dt);
	bool Fly(const FVector& To, float Want, float Dt);   // steers toward To; true when there
	// (server, 2026-12-09) the flight: a chain of moves steered by one rule
	EEagleFlight Mode = EEagleFlight::Thermal;
	float ModeT = 0.f, ModeFor = 20.f, OrbitR = 4000.f, OrbitDir = 1.f, Turned = 0.f, TurnRate = 0.f, SpeedNow = 1100.f, Vz = 0.f, WindA = 0.f, ContourT = 0.f;
	int32 Phase = 0, Lobe = 0, MoveCount = 0;
	bool bLogMoves = false;
	FVector2D ColA = FVector2D::ZeroVector, ColB = FVector2D::ZeroVector, Wind = FVector2D::ZeroVector, ContourDir = FVector2D(1.f, 0.f);
	FVector Aim = FVector::ZeroVector, Aim2 = FVector::ZeroVector;
	void TickFlight(float Dt);
	void StartMove(EEagleFlight M);
	void NextMove();
	void Steer(const FVector2D& Dir, float WantZ, float WantSpeed, float MaxTurn, float MaxClimb, float MaxSink, float Clear, float Dt);
	FVector2D OrbitDirAt(const FVector2D& C, float R, float Way) const;
	FVector2D SpotNear(const FVector2D& From, float Lo, float Hi);
	// (players' machines) the smoothed copy of the sent velocity it is carried on at, and how old the last sent place is
	FVector SmVel = FVector::ZeroVector, LastRepLoc = FVector::ZeroVector;
	float RepAge = 0.f, LookPitch = 0.f;
	// (test pictures, -EagleStand) the first lab bird flies its moves but is drawn held at one spot, like a bird in a wind tunnel, so a
	// still camera beside it sees its lean, tilt and wing beat through every move; SimLoc is where it really is
	bool bStand = false;
	FVector SimLoc = FVector::ZeroVector, StandAt = FVector::ZeroVector;
	float PathLogT = 0.f;
	bool FindPerch(FVector& Out);
	void OnHurt(AActor* From);
	void Die(AActor* From);
	void GatherHurt(TArray<JeebHit::FCapsule>& Out) const;
	bool Flying() const { const EEagleState S = StateNow(); return S == EEagleState::Circle || S == EEagleState::Land || S == EEagleState::Leave || S == EEagleState::Fall; }
};
