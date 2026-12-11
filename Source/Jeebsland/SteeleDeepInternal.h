#pragma once

// The Delve's shared state (SteeleDeep.cpp plans it, SteeleDeepRock.cpp meshes it, SteeleDeepDress.cpp dresses and lights it). Not for other files.
#include "CoreMinimal.h"
#include "SteeleDeep.h"
#include "Terrain.h"
#include "WorldMap.h"

namespace JeebDelve
{
namespace Detail
{
	constexpr float VS = 75.f;           // the rock's grid (cm)
	constexpr int32 CN = 16;             // cells along a chunk
	constexpr float Soil = 150.f;        // the field's hidden ground lies this far under the real ground
	constexpr float Rh = 1050.f;         // a spiral ramp's radius (to the floor's middle)
	constexpr float Grade = 0.18f;       // a spiral's climb
	constexpr float Spacing = 2800.f;    // the levels' grids
	constexpr float NeedCover = 600.f;   // rock (cm) over a roof, away from the mouths
	constexpr int32 NL = 4;              // levels
	constexpr float GridC = 800.f;       // the passages' lookup cells

	inline float Sm(float A, float B, float X) { return JeebWorld::Smooth01(A, B, X); }
	inline float H(float X, float Y) { return JeebTerrain::HeightAt(X, Y); }
	inline float H(const FVector2D& P) { return JeebTerrain::HeightAt(P.X, P.Y); }
	inline FVector2D XY(const FVector& V) { return FVector2D(V.X, V.Y); }
	inline FVector V3(const FVector2D& P, float Z) { return FVector(P.X, P.Y, Z); }
	inline FVector2D Dir(float A) { return FVector2D(FMath::Cos(A), FMath::Sin(A)); }
	inline float Hash01(uint32 A, uint32 B = 0) { uint32 X = A * 747796405u + B * 2891336453u + 54321u; X ^= X >> 16; X *= 0x7feb352du; X ^= X >> 15; X *= 0x846ca68bu; X ^= X >> 16; return float(X & 0xFFFFFF) / float(0x1000000); }

	struct FSeg { FVector A, B; float W, Ht; uint8 Prof; };   // Prof 0 a worked gallery (flat sides, rounded top), 1 a water-worn burrow
	struct FSolid { uint8 T = 0; FVector C = FVector::ZeroVector, R = FVector(100.f); FBox Box = FBox(ForceInit); };   // 0 a lump, 1 a cone up, 2 a cone down, 3 a pillar
	struct FHelix { FVector2D C; float Z0, Z1, A0, Sweep; int32 Lo = -1, Hi = -1; };
	struct FTorch { FTransform Xf; uint8 Kind = 0; };   // 0 a wall torch (SM_TorchWall frame), 1 a goblin lantern, 2 a brazier on the floor
	struct FChest { FTransform Xf; FVector RoomMid; };
	struct FSealCol { float G = 0.f, Fade = 0.f, Soil = 150.f; };

	extern bool GOk;
	extern TArray<FMouth> GMouths;
	extern TArray<FRoom> GRooms;
	extern TArray<FTunnel> GTun;
	extern TArray<FNode> GNodes;
	extern TArray<FSpot> GSpots;
	extern TArray<FSeg> GSegs;
	extern TArray<FSolid> GSolids;
	extern TArray<FHelix> GHelix;
	extern TMap<FIntVector, TArray<int32>> GGrid;
	extern FBox GAll;
	extern float GLevels[NL];
	extern TArray<FTorch> GTorches;
	extern TArray<FLightSrc> GLights;
	extern TArray<FProp> GProps;
	extern TArray<FSeam> GSeams;
	extern TArray<FMiner> GMinerList;
	extern TArray<FChest> GChests;
	extern bool GRockMade;

	float CaveField(const FVector& P);   // the passages' and rooms' air (< 0), noise included
	float HoodIn(const FVector& P);      // > 0 inside a mound's hidden frame
	FSealCol SealColumn(float X, float Y, float GroundZ);
	float Full(const FVector& P, float GroundZ, const FSealCol& S);   // the whole rock as meshed
	float FloorUnder(const FVector& P);
	float RoofOver(const FVector& P);
	bool WallAlong(const FVector& From, const FVector2D& D, float MaxCm, float Back, FVector& Out);
	FVector RoomPoint(const FRoom& R, float U, float V);
	float MouthNear(const FVector& P);   // cm to the nearest portal (2 m over its floor)
	void PlaceThings();                  // SteeleDeepDress.cpp: torches, lights, props, seams, miners, chests, spots
}
}
