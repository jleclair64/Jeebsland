#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HouseInterior.generated.h"

class UPointLightComponent;
class APostProcessVolume;
class UStaticMesh;
class UStaticMeshComponent;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class APawn;

// The walk-in thatched house (2026-11-21, owner: House_CLS1 behind the church; Docs/TownLab/InteriorPlan.md). ATownLabTown draws that
// plot with SM_TL_HouseOpen (the doorway cut through the shell and its solid copy, Tools/interior_house_open.py) and spawns one of
// these at the house's own transform (yaw and place, not its scale). Everything in the room comes from that house's own list,
// Content/Data/Interior_<PlotId>.csv (mesh, spot in the house's frame in cm from the floor at the model's middle, yaw, scale, solid,
// shadow, light): the room shell (Stylized Medieval Tavern floor, walls and beams, the hearth), the furniture and props, and the
// lights. Tools/interior_rooms.py writes all ten Oak Hill lists (the shell they share and each house's furnishing; 2026-11-21).
//  - Fixed geometry built the same on every machine (JEEBINT hash in the log); the solid pieces collide on the server too (a box from
//    each mesh's bounds), so the server decides where he walks.
//  - The lights (one shadowed fire, a few shadowless candles and lanterns) are on only while the local player is within
//    jeeb.Interior.LightReach of the door; a post-process box inside lifts the exposure (jeeb.Interior.Exposure).
//  - The door (2026-11-21, agent doors): a real door in the doorway (the tavern pack's SM_Door_001), shut by default, opened and
//    shut with E. The server decides (EInvOp::HouseDoor, range checked), the state goes to everyone through AKnightGameState's Doors
//    list, and every machine swings its own copy. The server shuts it by itself jeeb.Interior.DoorClose seconds after the doorway
//    is clear, and it is solid while shut.
//  - On demand: the room's meshes, lights and exposure box exist only on a player's machine while that player's own knight (or
//    camera) is within jeeb.Interior.LoadReach of the door, built on the way in so nothing pops when the door opens, and removed
//    again past jeeb.Interior.UnloadReach. A dedicated server never builds them; every machine keeps the solid boxes and the door.
//  - The third-person camera: KnightCharacterBow.cpp shortens the arm while he stands inside (CamScaleAt; jeeb.Interior.Cam).
UCLASS()
class AHouseInterior : public AActor
{
	GENERATED_BODY()

public:
	AHouseInterior();
	// The camera arm's share for someone standing at World: 1 outside every open house, jeeb.Interior.Cam inside one
	static float CamScaleAt(const UWorld* World, const FVector& At);
	// Whether this plot's thatched house is a walk-in one: it has a room list, Content/Data/Interior_<PlotId>.csv (2026-11-21: every
	// thatched house in Oak Hill)
	static bool HasRoom(const TCHAR* PlotId);
	// The open-house door within E reach of this knight (the doorway's middle within 2 m, either side), or null
	static AHouseInterior* DoorInReach(const AActor* Knight, bool bFacing = false);   // bFacing: only if he faces it
	// Server: open or shut it (false, refused: shutting it on someone standing in its swing)
	bool ToggleDoor();
	// From the Doors list (players' machines)
	void SetDoorOpen(bool bOpen);
	bool IsDoorOpen() const { return bDoorOpen; }
	// The door's hinge in the world (its key in the Doors list) and the doorway's middle at handle height (the E prompt)
	FVector DoorKey() const;
	FVector DoorHandle() const;
	bool IsRoomLoaded() const { return bLoaded; }
	// Set by ATownLabTown before FinishSpawning: which house this is
	FString PlotId;
	// (2026-12-06, wizard and troll rooms) the room list to read, Content/Data/Interior_<RoomFile>.csv; empty: the PlotId's own. Buildings share a design this way
	FString RoomFile;
	// (2026-12-06) A step-through room for a building drawn outside ATownLabTown (Silver Point, the roadside houses, Steele Creek). Id is the room's
	// own name (SP_Store, SR3, SC_House1), File its list (a trailing * picks one of File_A, File_B ... that exist, by the Id), Model the building's
	// JeebOakHill::Models() row (its painted door: PaintedDoorX), Centre and Yaw where it stands, Scale its drawn scale. Null: no list, or the
	// model's door is not measured. Spawned on every machine, as ATownLabTown spawns the Oak Hill ones.
	static AHouseInterior* SpawnPortal(AActor* Owner, const FString& Id, const FString& File, const TCHAR* Model, const FVector2D& Centre, float Yaw, float Scale);
	// (2026-12-09, agent banker: walk-in rooms in any building, Docs/Interiors/WalkIn.md) A room fitted inside a building's shell by
	// Tools/interior_fit.py (Content/Data/InteriorFits.csv: where its painted door is, the room box that fits behind it) and cut open by
	// Tools/interior_open.py (the model's ...Open mesh and _Col). FFit holds one design's row; WalkInMesh says which mesh to draw and
	// make solid instead of the closed one (empty: none, or -PortalRooms); SpawnWalkIn puts the room behind the door of the building drawn at
	// MeshXf (its door, keeper and solid boxes on every machine). The room list is written in the standard frame (door middle X 27, the front
	// wall's room face Y 230, the planks' top Z 3: Tools/interior_walkin.py), so the door code is shared with Oak Hill's house.
	struct FFit { FString Model, Mesh; float SideYaw = 0.f, DoorX = 0.f, FaceY = 0.f, Floor = 0.f, DoorW = 138.f, DoorH = 216.f, Scale = 1.f; FBox Room = FBox(ForceInit); };
	// (2026-12-11, agent rooms2: a fit is measured at the scale its building is drawn at, the row's Scale; a building drawn at another
	// scale has no fit and keeps its step-through room. Scale 0: any)
	static const FFit* FindFit(const TCHAR* Model, float Scale = 0.f);
	static bool UseWalkIn();
	static FString WalkInMesh(const TCHAR* Model, float Scale = 0.f);
	static AHouseInterior* SpawnWalkIn(AActor* Owner, const FString& Id, const FString& File, const TCHAR* Model, const FTransform& MeshXf);
	void SetDoorSize(float W, float H);   // (before FinishSpawning; default Oak Hill's 138 x 216)
	// (2026-12-06, interiors plan proof, Docs/InteriorsPlan.md option b) a RuneScape-style room: the house in town stays a closed shell,
	// this room floats PortalLift cm straight above it, out of sight; E at the shell's front door (PortalOuter, on the street) puts
	// him inside the room's door, E at the room's door puts him back on the street. The server moves him (EInvOp::HouseDoor); the
	// room's own door never opens. Set by ATownLabTown before FinishSpawning (corner houses with a room list).
	bool bPortal = false;
	float LightScale = 1.f;   // (a walk-in room's fill and window lumens against the standard room's, by floor area: BuildWindowView)
	bool bWalkIn = false;   // (SpawnWalkIn: a room fitted in a building's shell, InteriorFits.csv; the Oak Hill house's is false too, it was built round its room)
	FVector PortalOuter = FVector::ZeroVector;   // the street spot in front of the shell's door (ground height)
	float PortalOutYaw = 0.f;                    // yaw from the shell's door out to the street
	float WalkFaceY = 0.f, WalkDoorW = 0.f;      // (walk-in rooms: the shell door's outer face in the room's frame (Y) and its width: BuildStepRamp)
	static constexpr float PortalLift = 60000.f;
	FVector OuterHandle() const { return PortalOuter + FVector(0.f, 0.f, 105.f); }
	// Which door this knight is at: true for the street door of a portal room
	bool AtOuter(const FVector& At) const { return bPortal && FMath::Abs(At.Z - PortalOuter.Z) < 400.f; }
	// Server: move this knight through a portal room's door (in from the street, or out again); false if he is at neither door
	bool PortalMove(APawn* Knight) const;
	// (2026-12-06, phase 1) His own machine: E at a portal door. The screen fades to black first, then the request goes to the server
	// (EInvOp::HouseDoor); once the server has moved him and the room is built, it fades back in (the room's Tick). The server decides.
	static void PortalAsk(class AKnightCharacter* Knight, const AHouseInterior* Room);
	// Whether this spot is inside a portal room (with a margin): no brooms or horses there (KnightCharacterBroom.cpp IsIndoorsOrCave)
	static bool InPortalRoom(const UWorld* World, const FVector& At);
	// A portal room whose street door is within RadiusCm of this ground spot (the shops' old street counters stand down for it)
	static bool PortalNear(const UWorld* World, const FVector2D& At, float RadiusCm);
	// (phase 2) The shop keeper's spot in this plot's room (a KEEPER row in its list: X, Y, Z, Yaw in the room's frame), in the world
	static bool KeeperSpot(const UWorld* World, const FString& PlotId, FVector& OutAt, float& OutYaw);
	bool bHasKeeper = false;
	FVector KeeperLocal = FVector::ZeroVector;
	float KeeperYaw = 0.f;
	// (2026-12-09, outposts) The door, in the house's frame (cm): its hinge, size, the doorway's middle, and the zones where someone stops it shutting (its swing) or
	// keeps it open. The defaults are the thatched house's (see HouseInterior.cpp); the stone watchtower sets its own before FinishSpawning (Outposts.cpp).
	// bDoorOnly: a door and nothing else (no room list needed): the tower's inside is part of its own model.
	FVector DoorHinge = FVector(96.f, 228.f, 0.f);
	float DoorW = 138.f, DoorH = 216.f;
	FVector DoorMid = FVector(27.f, 262.f, 0.f);
	FBox SwingZone = FBox(FVector(-60.f, 70.f, -60.f), FVector(110.f, 320.f, 260.f));
	FBox ClearZone = FBox(FVector(-100.f, 40.f, -60.f), FVector(150.f, 420.f, 260.f));
	bool bDoorOnly = false;
	// The house's floor height above its foot, in the house's frame (cm): the props' Z is from here
	float FloorZ = 0.f;
	// The doorway in the room's frame (cm; SetDoorSize): the door hangs at the front wall's room face, hinged on its +X post, and swings
	// into the room along that side. SwingZone: nobody in it when it shuts; ClearZone: it shuts once nobody has been in it a while.
	// (The door members themselves are declared above, shared with the outposts' watchtower.)
	uint32 Hash = 2166136261u;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float Dt) override;

private:
	void Build();
	void BuildFrom(const FString& File, int32& Pieces, int32& Solids, int32& Missing);
	void TestTick(float Dt);
	void BuildStepRamp();   // (2026-12-11, agent doorsteps: a hidden ramp over a walk-in door's outside steps, from the drawn shell and ground)
	static void WalkInTour(UWorld* World, class APlayerController* Pc, APawn* Me);   // (-WalkInTour: test builds, Docs/Interiors/WalkIn.md)
	void NetTestTick(float Dt);
	void LoadRoom();
	void UnloadRoom();
	void BuildDoor();
	void TickDoor(float Dt);
	bool SomeoneIn(const FBox& LocalZone) const;
	struct FRow { FString Mesh, Mat; FTransform Xf; bool bShadow = false, bFire = false, bMesh = true; float Lm = 0.f, Rad = 350.f; FVector LightAt = FVector::ZeroVector; };
	TArray<FRow> Rows;
	UPROPERTY() TArray<UStaticMeshComponent*> Pieces;
	UPROPERTY() TMap<FString, UStaticMesh*> MeshCache;   // (kept after the first visit, so coming back needs no loading)
	UPROPERTY() USceneComponent* DoorPivot = nullptr;
	UPROPERTY() UStaticMeshComponent* DoorMesh = nullptr;
	UPROPERTY() UBoxComponent* DoorSolid = nullptr;
	bool bDoorOpen = false;
	float DoorAngle = 0.f;
	float DoorOpenFor = 0.f, DoorClearFor = 0.f;
	bool bLoaded = false;
	float NetClock = 0.f, NetAskAt = -1.f;
	bool bNetMoved = false, bNetAsked = false;
	TWeakObjectPtr<APawn> NetKnight;
	TSet<TWeakObjectPtr<AActor>> NetPlaced;
	TMap<TWeakObjectPtr<AActor>, float> NetSeen;
	void PortalNetTest(float Dt, const FVector& Outside);
	float TestClock = 0.f;
	float GuardT = 0.f;   // (server: the check that nobody is loose up here outside a room)
	void GuardTick(float Dt);
	void FadeTick(class APlayerController* Pc, APawn* Me);
	UPROPERTY() TArray<UPointLightComponent*> Lights;
	TArray<float> LightBase;
	// (2026-12-11) a shadowed twin for each shadow-casting light (null for the rest), how much of the light it carries now (0 to 1) and
	// whether it is among the nearest few this frame (jeeb.Room.ShadowLights, PickShadows); local visuals only
	UPROPERTY() TArray<UPointLightComponent*> ShadowTwins;
	TArray<float> ShadowMix;
	TArray<uint8> ShadowPicked;
	bool bRoomChannel = false;   // (jeeb.Room.Channel when the room was built: its shadowless lights on lighting channel 1)
	static void PickShadows(UWorld* World, const FVector& Eye, const FVector& Fwd, float Dt);
	// (2026-11-22, owner: "each candle light up"): a small bright flame and a soft halo at every wick (Content/Data/InteriorFlames.csv:
	// each fixture mesh's wicks in its own frame), each flickering on its own; a fixture's one real light follows its flames' average
	UPROPERTY() UInstancedStaticMeshComponent* FlameCones = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* FlameHalos = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* FireTongues = nullptr;   // (2026-12-07: the hearth (FIRE rows) burns modelled flames, the torches' SM_TorchWallFlame, not cones)
	float TongueH = 25.f, TongueZ0 = 0.f; FVector2D TongueC = FVector2D::ZeroVector;   // (that mesh's height, its foot below its pivot and its middle off the pivot, cm: the torch's flame sits 30 cm out from the torch's pivot)
	struct FFlame { FVector At; float Size; float Phase; int32 Light; int32 Tongue = -1; };   // (Tongue: its instance in FireTongues, the hearth's modelled flames; -1 a cone)
	TArray<FFlame> Flames;
	TArray<float> LightFlicker;   // (each light's flames' average this frame; 1 with none)
	void AddFlames(const FRow& R, int32 LightIndex);
	void TickFlames(bool bOn, float K);
	// (2026-12-06, warm rooms) a soft shadowless fill so the room reads as lit by day and by lamplight, a daylight light at the window that
	// follows the sun, and in the step-through rooms a painted view outside the window (sky, hills, trees, clouds: vertex-coloured, unlit,
	// tinted by the time of day) a few metres behind the window wall
	UPROPERTY() TArray<UPointLightComponent*> FillLights;
	TArray<float> FillBase;
	UPROPERTY() UPointLightComponent* WindowLight = nullptr;
	UPROPERTY() UProceduralMeshComponent* WindowCard = nullptr;
	UPROPERTY() UMaterialInstanceDynamic* WindowMat = nullptr;
	void BuildWindowView();
	void TickWindowView(float Alpha);
	UPROPERTY() APostProcessVolume* Post = nullptr;
	FBox RoomLocal = FBox(ForceInit);   // the room inside the walls, in the house's frame
	float Flicker = 0.f;
	double LightLogAt = 0.0;   // (JEEBINTLIGHT, non-Shipping)
	bool bLit = false;
	float LitAlpha = 0.f;
};
