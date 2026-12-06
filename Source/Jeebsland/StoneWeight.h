#pragma once

#include "CoreMinimal.h"

// The stone weight of the fine ground (2026-12-06, owner: grass grew on ground newly blended to stone). AWorldTerrain::BuildFine paints
// each 2 m grid point's stone weight into the vertex colour's rock channel (a function of the height field and fixed noise alone, so
// every client works out the same numbers); it registers the grids here, and the meadow asks for the weight at each tuft, so no tuft
// stands where the ground has gone to stone. Built before the first tuft grows (the terrain builds in its BeginPlay, the meadow waits
// for the player). Servers keep none (they draw no ground and grow no grass).
namespace JeebStone
{
	struct FGrid { float X0, Y0, S; int32 NX, NY; TArray<float> W; };   // (W: (NX + 1) x (NY + 1) points, index i * (NY + 1) + j)
	inline TArray<FGrid>& Grids() { static TArray<FGrid> G; return G; }
	inline void Register(float X0, float Y0, float S, int32 NX, int32 NY, const TArray<float>& W)
	{
		if (W.Num() == 0) return;
		Grids().Add({ X0, Y0, S, NX, NY, W });
	}
	// 0 (no stone) .. 1 (stone) at a spot, bilinear over the grid that holds it
	inline float At(float X, float Y)
	{
		for (const FGrid& G : Grids())
		{
			const float U = (X - G.X0) / G.S, V = (Y - G.Y0) / G.S;
			if (U < 0.f || V < 0.f || U >= G.NX || V >= G.NY) continue;
			const int32 i = int32(U), j = int32(V);
			const float Fu = U - i, Fv = V - j;
			const int32 VW = G.NY + 1;
			const float A = FMath::Lerp(G.W[i * VW + j], G.W[(i + 1) * VW + j], Fu), B = FMath::Lerp(G.W[i * VW + j + 1], G.W[(i + 1) * VW + j + 1], Fu);
			return FMath::Lerp(A, B, Fv);
		}
		return 0.f;
	}
}
