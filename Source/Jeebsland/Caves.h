#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Caves.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

// Caves in the mountains and the sea cliffs (owner, 2026-11-26: "Let's add some caves in the mountains and on the cliffs").
// Docs/CavesPlan.md has the plan, Docs/MapRework.md the log. The ground is one height field and cannot have a hole under it, so each
// cave is its own mesh: a passage of rings (a flat floor, rough walls, a vaulted roof) winding into the hill to a chamber, carried on
// out past its first ring as a rock frame that fans over the ground round the mouth and sinks into it, so the whole is one closed sheet.
// The 2 m ground cells the passage or the frame would cut are left out (HoleCell). Everything is worked out once from the finished height
// (JeebTerrain::HeightAt), the same on the server and every player's machine: log JEEBCAVE (hash).
namespace JeebCaves
{
	struct FStation
	{
		FVector2D P = FVector2D::ZeroVector;     // the floor's middle line (cm)
		FVector2D Dir = FVector2D(1.f, 0.f);     // heading, into the hill
		float A = 0.f;                           // cm along from the mouth
		float Floor = 0.f, HalfW = 200.f, Height = 400.f;
		FVector2D Lat() const { return FVector2D(-Dir.Y, Dir.X); }
	};
	struct FCrystal { FVector At = FVector::ZeroVector; FVector Up = FVector::UpVector; float Size = 1.f; };
	// (2026-12-05b) the long Trollmaw's dressing: a prop (Mesh a /Game path; "bones", "skull", "ribs" are built in ACaves; "goblin" a fallen goblin)
	struct FDress { FString Mesh; FTransform Xf; bool bCollide = false; };
	struct FCave
	{
		FString Name;
		bool bSea = false;
		FVector2D Mouth = FVector2D::ZeroVector, D = FVector2D(1.f, 0.f);   // the mouth's floor middle, and the heading in
		float Floor0 = 0.f;
		int32 Turn = 1;                       // which hand the first bend takes
		TArray<FStation> St;
		FBox2D Box = FBox2D(ForceInit);       // everything of it in plan, with the frame
		FBox2D Fine = FBox2D(ForceInit);      // its own 2 m ground patch (mountain caves; empty for the sea caves, which lie in the cliffs' patches)
		TSet<int64> Holes;                    // 2 m ground cells left out (CellKey)
		FLinearColor Glow = FLinearColor::White;
		int32 Ore = -1;                       // an EItemType for its mining rock, -1 none
		FVector RockAt = FVector::ZeroVector;
		TArray<FCrystal> Crystals;
		TArray<FVector> Lights;
		float Score = 0.f, MinCover = 0.f;
		// (2026-12-05, Docs/TrollBossPlan.md) the boss cave near Oak Hill: a short passage and one big chamber, wall torches instead of crystals
		bool bBoss = false;
		TArray<FTransform> Torches;           // SM_TorchWall places (looks; their lights are in Lights)
		TArray<FVector> Fills;                // (long Trollmaw) dim cool fill lights under the roof between the torches (looks only)
		FVector Arena = FVector::ZeroVector;  // the chamber's middle, on its floor
		float ArenaR = 0.f;                   // cm: the flat floor's radius the boss keeps to
		FVector2D ArenaD = FVector2D(1.f, 0.f);   // the heading at the chamber's middle (further in)
		// (2026-12-05b, the owner: "make the cave about 20 times longer with twists and turns and add items") the long passage's side rooms,
		// its props and its loot chests (HouseLoot boxes "Trollmaw#n"); all worked out from the stations, the same on every machine
		TArray<FVector> Rooms;                // side rooms' middles, on their floors
		TArray<FDress> Dress;
		TArray<FTransform> Chests;
		float Length = 0.f;                   // cm from the mouth to the chamber's far end
	};

	constexpr int32 RingN = 24, FloorN = 5;   // points round a ring; the first FloorN are the flat floor, left to right
	constexpr float Step = 150.f;              // cm between rings
	constexpr float HoodCover = 380.f, HoodEnd = 520.f;   // cm out from the rim the frame covers the ground, and where it has sunk into it

	bool On();                         // (-NoCaves, test builds only: none; give every machine of a test the same switch)
	void Prepare(UWorld* World);       // KnightGameState::BuildWorld, after JeebOpen::Prepare; only the real map (Field) gets caves
	// (2026-12-05b) after JeebDeep::Prepare: the boss cave's long winding passage (its mouth and first 25 m stay as Prepare made them), clear of The Deeps
	void PrepareBoss();
	const TArray<FCave>& All();
	uint32 Hash();
	inline int64 CellKey(float X0, float Y0) { return (int64(FMath::FloorToInt(X0 / 200.f + 0.5f)) << 32) ^ int64(uint32(FMath::FloorToInt(Y0 / 200.f + 0.5f))); }
	bool HoleCell(float X0, float Y0);  // the 2 m ground cell with its low corner here is left out (a mountain cave's mouth)
	bool CutsAt(const FVector& P, bool bBossOnly = false);     // a sea cliff wall's face here is left out (inside a sea mouth's opening, under its roof)
	const FCave* Boss();               // the boss cave near Oak Hill (Trollmaw Cave), or null (no caves, or no spot found)
	bool InBossCave(const FVector& P);  // inside its passage or chamber (the server's and every machine's same test)
	bool Covered(float X, float Y);     // under a cave's rock frame: no grass, trees, bushes or small life
	bool CoveredSolid(float X, float Y); // Covered, plus the Deeps' mouth aprons and the waterfall's rock and view lanes (JeebFall): for trees, bushes and stones (not grass)
	float InsideAt(const FVector& P);   // 0 outside or at the mouth .. 1 from 10 m in (this machine's looks: the sky, exposure, storm)
	// (2026-12-11, owner: "Why is it snowing in the cave?") THE one under-rock test every weather and sky effect uses (snow, the storm, haze,
	// mist, fireflies, falling leaves, the sky light, the glint; through ACaves::CameraInside for this machine's camera): 0 in the open .. 1
	// under rock. InsideAt, or anywhere well under the world's ground (one height field with no overhangs: a point 1.2-4 m under it is in
	// rock or in a cave, whichever cave, including the places InsideAt misses). Looks only. The snow flakes test each flake against its
	// ground (UnderGround): a flake under it is in the rock or a cave and is never drawn.
	float Underground(const FVector& P);
	bool OldUnderRock();   // (test builds: jeeb.Test.OldUnderRock 1 brings back the old test, InsideAt only and flakes drawn under the ground, for before-and-after pictures)
	inline bool UnderGround(const FVector& P, float GroundZ) { return P.Z < GroundZ - 60.f && !OldUnderRock(); }
	const TArray<FBox2D>& FineBoxes();  // the mountain caves' 2 m ground patches (empty until Prepare)
	// A point of a ring, in the world (cm), with its noise; Phi: its angle round the mouth's middle (0 straight down, PI the roof)
	FVector RingPoint(const FCave& C, int32 Station, int32 K);
	// Builds every cave's shell (the passage, the chamber and the mouth's frame) on Owner, with collision; one mesh per cave
	void BuildShells(AActor* Owner, UMaterialInterface* Mat, bool bServer);

	// Looks, read by ADayNight and AOpenWorld (cvars jeeb.Cave.*)
	float SkyKeep();        // the sky light's share kept with the camera all the way inside
	float ExposureLift();   // stops added to the exposure all the way inside
	float FireFlicker(double Seconds, float Phase);   // 1 +/- about 0.2: one firelight flicker curve for every cave light (the Deeps too), steps at 24 Hz, the same on every machine for the same time
	// (2026-12-06 polish: the crystals read pale, near white: an emissive tint with a lot of every channel washes out through the tone curve;
	// the crystal material gets the colour with most of its grey taken out, so the hue survives the glow. Lights keep the soft colour.)
	inline FLinearColor CrystalTint(const FLinearColor& C) { const float Lo = FMath::Min3(C.R, C.G, C.B); FLinearColor D(C.R - 0.8f * Lo, C.G - 0.8f * Lo, C.B - 0.8f * Lo, 1.f); const float Hi = FMath::Max3(D.R, D.G, D.B); return Hi > 0.01f ? D * (1.f / Hi) : C; }
}

// (2026-12-11, test builds) -CaveCheck: once every cave's rock is built on this machine, measures every cave (The Deeps, the hill and sea
// caves, the long Trollmaw) for holes (rays from the passages that see a culled face or leave through the ground), light leaks (rock
// facing a cave light but hidden from it by rock: the light shines through) and the under-rock test; logs JEEBCAVECHECK (CaveCheck.cpp)
namespace JeebCaveCheck { void Tick(UWorld* World); }
// The caves' crystals and their lights, and the inside factor for this machine's camera (looks only: a player's machine; nothing here on a
// dedicated server). Spawned by AKnightGameState after the world's ground.
UCLASS()
class ACaves : public AActor
{
	GENERATED_BODY()
public:
	ACaves();
	virtual void Tick(float Dt) override;
	static float CameraInside;   // 0 .. 1 (eased), this machine's camera
	static bool bDeepInside;     // (2026-12-11) this machine's camera well inside (under rock and 10 m or more in from a mouth): carried lights cast shadows
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
private:
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Gems;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lamps;
	UPROPERTY() TArray<TObjectPtr<class UInstancedStaticMeshComponent>> TorchSets;
	TArray<float> LampScale;
	TArray<FVector> LampAt;
	TArray<uint8> LampShadow;   // (2026-12-11: the lit lamps nearest the camera, which cast shadows: jeeb.Cave.Shadows 3)
	float ShadowPick = 0.f;
	void BuildBossDress(bool bServer);   // (2026-12-05b) the long Trollmaw's props, fallen goblins, bones and loot chests (collision on the server too)
	UPROPERTY() TArray<TObjectPtr<UActorComponent>> DressParts;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> GemMats;
	TArray<int32> LampCave;
	TArray<float> LampBase;
	float Pulse = 0.f;
	float PawnCheck = 0.f;
};
