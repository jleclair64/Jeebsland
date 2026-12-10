#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Terrain.h"
#include "Outposts.generated.h"

class AFoeKnight;
class AHouseInterior;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;

// The outposts in the PvP lands and the walk-in stone watchtower (2026-12-09, agent outposts; Docs/OutpostsPlan.md). Owner: "make this tower
// bigger so the players can fit in the doorway, and add a spiral staircase inside that goes up to the floor ... some of these in the PvP areas
// too, along with the wooden forts ... arm the wooden forts with hostile NPCs that attack players and have chests inside with valuable goods".
//  - The tower is one model, SM_TL_WatchtowerOpen (Tools/watchtower_open.py: Oak Hill's Meshy watchtower 1.65 times bigger, its doorway cut,
//    a stone spiral stair inside up to the balcony, a well with a rail in the balcony floor), with a solid copy built from plain shapes
//    (SM_TL_WatchtowerOpen_Col) that every machine has. Its door is AHouseInterior's real door (bDoorOnly). Oak Hill's own watchtower is the
//    same model (ATownLabTown hangs the same door through JeebOutposts::SpawnTowerDoor).
//  - Content/Data/Outposts.csv lists the outposts: towers and log forts (Oak Hill's SM_TL_Fort with the open gate). JeebOutposts::Prepare
//    settles each on the nearest good ground to its spot inside a PvP zone, a pure function of the fixed world (log JEEBOUTPOST, hash), and
//    gives it a level pad through the roadside houses' pad list; trees, grass and the ground's smoothing keep off through JeebRoad::OnBuilding.
//  - AOutposts (one, on every machine) draws them and builds their solids, doors and hoard chests (JeebHouseLoot, tier 4: the server
//    decides who gets what and when a chest is full again). The server garrisons them with Foes.csv foes (AFoeKnight, the bandits' brain),
//    who sleep while no player is near, as the camps' do, and stand again after their row's Respawn.
// Switches: jeeb.Outposts.Foes 0 (server, read when the world is built) leaves the garrisons out; -NoOutposts leaves the outposts out
// altogether (test builds, both sides alike); -OutpostTest runs the online test (Tools/outpost_net.sh).
namespace JeebOutposts
{
	enum EKind : uint8 { Tower, Fort };

	// The tower's measures, cm in its own frame (Unreal's: the door on +Y), as Tools/watchtower_open.py builds it (its WTOPEN lines)
	namespace TowerDims
	{
		constexpr float Scale = 1.65f;                 // against the old SM_TL_Watchtower (baked into the model: it is drawn at 1)
		constexpr float DoorHalf = 83.f, DoorTall = 262.f;
		constexpr float DoorInnerY = 286.f;            // the lining's inner end (the door hangs here)
		constexpr float DoorOuterY = 373.f;            // the stone arch's face
		constexpr float BalconyZ = 1179.f;             // the balcony floor's top
		constexpr float WellR = 218.f;                 // the stair well in the balcony floor
		constexpr float BalconyR = 420.f;              // inside the balcony's own railing
		constexpr float InnerR0 = 314.f, InnerRTop = 220.f;   // the inner wall's radius at the floor and under the balcony
		// the stair: StairSteps steps turning toward bigger angles (degrees from +X toward +Y; the door is at 90), StairTurns whole turns and on to StairEndDeg
		constexpr int32 StairSteps = 65, StairTurns = 3;
		constexpr float StairStartDeg = 125.f, StairEndDeg = 293.f, LandingEndDeg = 333.f;
		constexpr float ChestAngle = 90.f;             // where the hoard chest stands on the balcony, between two roof posts, at ChestR
		constexpr float ChestR = 292.f;
	}

	struct FSite
	{
		FName Key;
		FString Name;
		EKind Kind = Tower;
		int32 Zone = INDEX_NONE;                       // JeebPvp::Zones() index
		FVector2D Centre = FVector2D::ZeroVector;      // the model's origin (world cm)
		float Yaw = 0.f, DoorYaw = 0.f;                // the model's turn; the way its door (the fort's gate) faces
		float Scale = 1.f;
		FVector2D WallLo = FVector2D::ZeroVector, WallHi = FVector2D::ZeroVector;   // the walls' box in the model's frame (cm, scaled)
		float Level = 0.f;                             // its pad's level
		float Reach = 0.f;
		TArray<int32> Foes;                            // JeebFoes::Foes() rows
		int32 Chests = 1;
		FVector2D ToWorld(float Lx, float Ly) const;   // a spot in the model's frame
	};

	// Works the outposts out (KnightGameState, after the roadside houses and before the ground's smoothing): the first call places them, every
	// call puts their pads on the ground. Reset takes the pads off again while the world's other plans are worked out from the bare ground.
	void Reset();
	void Prepare();
	const TArray<FSite>& Sites();
	bool OnBuilding(float X, float Y, float MarginM = 0.f);
	// A spot Out cm in front of its door or gate
	FVector2D DoorSpot(const FSite& S, float Out);

	// The tower's door: an AHouseInterior with nothing but a door, hung in the doorway of a tower standing at Xf (yaw and place; the model is
	// drawn at its own size). Every machine calls it where it builds a tower.
	AHouseInterior* SpawnTowerDoor(AActor* Owner, const FString& Id, const FTransform& Xf);
}

UCLASS()
class AOutposts : public AActor
{
	GENERATED_BODY()

public:
	AOutposts();
	virtual void Tick(float DeltaSeconds) override;

	struct FPost
	{
		int32 Site = INDEX_NONE;
		float Z = 0.f;                                 // where the model stands
		TArray<FVector2D> Spots;                       // the garrison's posts
		TArray<TWeakObjectPtr<AFoeKnight>> Foes;       // (server)
		bool bAwake = true;
	};
	const TArray<FPost>& GetPosts() const { return Posts; }

	static constexpr float SleepRange = 9000.f;        // cm from an outpost: no player nearer, its garrison sleeps

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;

private:
	TArray<FPost> Posts;
	UPROPERTY() TArray<UStaticMeshComponent*> Drawn;
	UPROPERTY() TMap<FString, UInstancedStaticMeshComponent*> Solids;
	UPROPERTY() TArray<UPointLightComponent*> Lights;
	UPROPERTY() TArray<AHouseInterior*> Doors;
	float SleepClock = 0.f;
	void Build();
	void SpawnFoes();
	void TickSleep();
#if !UE_BUILD_SHIPPING
	void TestTick(float Dt);
	int32 TestStage = 0;
	float TestClock = 0.f, TestNext = 0.f;
	bool bTest = false;
#endif
};
