#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Async/Future.h"
#include "SteeleDeep.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// The Delve: the trolls' mine and the Coil's old burrow under Steele Creek (2026-12-11, agent delve; Docs/SteeleDeepPlan.md, Docs/DelvePlan.md).
// Owner: "a system of caves underneath steel creek with a few quests ... similar to the extent we did caves in the mountain, except going
// underground. I want there to be trolls and goblins mining down there with pickaxes too."
//  - Four levels under the town (floors about -10, -24, -38, -52 m): the trolls' worked galleries on the upper two (straight, timbered,
//    torch-lit), the Coil's water-worn burrows on the lower two (bowed, mostly dark). Spiral ramps join the levels; nine rooms.
//  - Two mouths outside the palisade, each in a community mine-head model (a rock mound with a timber portal): a hidden frame inside the
//    mound (the "hood") holds the rock and the collision, the passage goes in at the portal and down under the ground.
//  - Built the way The Deeps is (DeepCaves.h), but in its own files: one signed field meshed by surface nets on a 75 cm grid, from the
//    finished height and fixed numbers, the same on the server and every machine (log JEEBDELVE all / mesh, hash). JeebDeep's public
//    queries (Field, CutsTri, Covered, Apron, InsideAt) answer for the Delve too, so the ground, grass, WorldEdge and the cave looks follow.
namespace JeebDelve
{
	enum class ERoom : uint8 { ShaftBottom, Gallery, Camp, OreHall, River, Warren, Silver, Hearth, Den, Num };
	const TCHAR* RoomName(ERoom K);

	struct FMouth
	{
		FString Name, Model;                       // Model: the mound's mesh (/Game/WorldProps/SM_<Model>)
		FVector At = FVector::ZeroVector;          // the floor's middle at the portal's face
		FVector2D D = FVector2D(1.f, 0.f);         // the way in
		float Yaw = 0.f, Scale = 1.f;              // the model's
		FVector ModelAt = FVector::ZeroVector;     // the model's origin (the middle of its foot)
		FVector HoodC = FVector::ZeroVector, HoodR = FVector(800.f);   // the hidden frame: an upright ellipsoid (radii along D, across, up), cut off at the portal's face
		float Front = 0.f, TunW = 0.f, TunH = 0.f;   // the model's own way in (the Old Adit's): its arch's face this far in front of At, this wide and high (open air in the frame)
		FBox Box = FBox(ForceInit);
		int32 Node = -1;
		FVector Outside = FVector::ZeroVector;     // a spot just outside (tests)
		FVector2D Lat() const { return FVector2D(-D.Y, D.X); }
	};
	struct FRoom { ERoom Kind = ERoom::Gallery; FVector C = FVector::ZeroVector; float Rx = 1000.f, Ry = 800.f, Yaw = 0.f, Ht = 700.f, Basin = 0.f; bool bLit = false, bWorked = false; int32 Level = 0, Node = -1; FBox Box = FBox(ForceInit); };
	struct FTunnel { TArray<FVector> P; float W = 220.f, Ht = 450.f; bool bLit = false; int32 A = -1, B = -1; uint8 Kind = 0; /* 0 gallery, 1 burrow, 2 spiral, 3 mouth */ };
	struct FNode { FVector P = FVector::ZeroVector; int32 Level = 0, Room = -1, Mouth = -1; bool bHelix = false; TArray<int32> Links; TArray<int32> Tun; };
	struct FSpot { FString Room, Kind, Note; FVector At = FVector::ZeroVector; float Yaw = 0.f; };
	struct FLightSrc { FVector At = FVector::ZeroVector; FLinearColor Col = FLinearColor::White; float Lumens = 1.f, Radius = 1.f; bool bFlicker = true; };
	struct FProp { FString Mesh, Mat; FTransform Xf; FLinearColor Col = FLinearColor::White; bool bCollide = false; float Glow = 0.f; };
	// a seam the players mine (an AMiningRock on the floor by the wall) and the miner who works it (looks only)
	struct FSeam { FVector At = FVector::ZeroVector; float Yaw = 0.f; int32 Ore = 0; /* 0 iron, 1 silver, 5 coal (as the quarry's RockDefs) */ int32 Room = -1; };
	struct FMiner { FVector At = FVector::ZeroVector; float Yaw = 0.f; uint8 Kind = 0; /* 0 troll miner, 1 tally goblin, 2 troll at rest */ int32 Room = -1; FString Name; };

	bool On();                    // (-NoDelve, test builds: none; give every machine of a test the same switch)
	void Prepare(UWorld* World);  // KnightGameState::BuildWorld, after JeebSmooth::Prepare and before any ground is built
	bool Ready();
	float Field(const FVector& P);       // the Delve's air (< 0) with its wall noise; 1e9 far from it
	bool CutsTri(const FVector& A, const FVector& B, const FVector& C);
	bool Covered(float X, float Y);      // under a mound or in front of its portal: no grass, trees or small life
	bool Apron(float X, float Y);        // the open ground round a mound: no trees, bushes or stones
	float InsideAt(const FVector& P);    // 0 outside .. 1 well inside (this machine's looks)
	bool Underground(const FVector& P);  // inside the Delve's box and more than 4 m under the ground (the town's tests ignore such a knight)
	const TArray<FMouth>& Mouths();
	const TArray<FRoom>& Rooms();
	const TArray<FTunnel>& Tunnels();
	const TArray<FSpot>& Spots();
	const TArray<FSeam>& Seams();
	const TArray<FMiner>& Miners();
	const TArray<FLightSrc>& Lights();
	const FRoom* FindRoom(ERoom K);
	bool SpotAt(const FString& Room, const FString& Kind, FVector& Out, float* Yaw = nullptr);   // (quests: "sdeep:<Room>:<kind>")
	bool Route(int32 FromMouth, int32 ToMouth, TArray<FVector>& Out);
	float FloorAt(const FVector& P);     // the floor under P (from the field; P inside the air)
	uint32 Hash();
	bool RockMade();
}

struct FDelveRockBuild;

UCLASS()
class ASteeleDeep : public AActor
{
	GENERATED_BODY()
public:
	ASteeleDeep();
	virtual void Tick(float Dt) override;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
private:
	void BuildRock(bool bServer);
	void MakeRock(FDelveRockBuild& B, bool bServer);
	void FinishRockNow(const TCHAR* Why);
	void BuildThings(bool bServer);
	void SpawnSeams();
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Rock;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Pool;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Sets;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Mounds;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RockMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HaloMat;
	TArray<JeebDelve::FLightSrc> Srcs;
	TArray<int32> PoolSrc;
	float PickIn = 0.f;
	bool bShown = true;
	TSharedPtr<FDelveRockBuild, ESPMode::ThreadSafe> Pending;
	TFuture<void> PendingTask;
	double PendingStart = 0.0;
};

// One of the Delve's peaceful workers (2026-12-11): a troll swinging a pickaxe at a seam, a troll at rest by the camp's fire, or a tally goblin
// counting the carts. Looks only: built on each player's machine from the Delve's fixed layout (JeebDelve::Miners), never replicated; the
// swing is timed by the server's clock, so every player sees the same blow at the same moment.
UCLASS()
class ADelveMiner : public AActor
{
	GENERATED_BODY()
public:
	ADelveMiner();
	virtual void Tick(float Dt) override;
	void Setup(const JeebDelve::FMiner& InMiner, int32 InIdx);
private:
	JeebDelve::FMiner Miner;
	int32 Idx = 0;
	float Period = 2.6f, Offset = 0.f;
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<class USkeletalMeshComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Pick;
};
