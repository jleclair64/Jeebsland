#include "Paths.h"
#include "Terrain.h"
#include "SilverPoint.h"
#include "OpenWorld.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

APaths::APaths()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Roads"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
}

void APaths::BeginPlay()
{
	Super::BeginPlay();
	SetActorLocation(FVector::ZeroVector);

	const TArray<JeebTerrain::FPathDef>& Defs = JeebTerrain::PathDefs();
	TArray<FVector> Verts, Normals;
	TArray<int32> Tris, TrisBack;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Colors;
	// Oak Hill's streets are cobbled (2026-11-12): red 1 on them (M_Dirt lays cobbles down the middle, fraying into packed earth at
	// the sides and then into the grass); the old village site's paths and the forest's roads stay packed earth (red 0).
	int32 FirstCobbled = Defs.Num(), FirstForest = Defs.Num();   // (Oak Hill's streets, then the forest's roads round it: OakForest.cpp, 2026-11-16)
	for (int32 d = Defs.Num() - 1; d >= 0; --d) { if (Defs[d].Kind == 1) FirstCobbled = d; if (Defs[d].Kind == 2) FirstForest = d; }

	// Each road is resampled every 50 cm along its length and 5 points across, and every point takes its height from
	// the ground mesh itself, so the road follows every fold of the ground instead of cutting through humps
	constexpr int32 Cols = 9;
	constexpr float StepLen = 50.f;
	for (int32 d = 0; d < Defs.Num(); ++d)
	{
		const JeebTerrain::FPathDef& Def = Defs[d];
		const int32 N = Def.Pts.Num();
		if (N < 2) continue;
		if (Def.Kind == 4) continue;   // (the road over the stone bridge: its deck is the road, 2026-11-18)
		if (Def.Kind == 1 && JeebTownLab::RealTown()) continue;   // (the rebuilt Oak Hill paints its own streets into its ground, 2026-11-14: no ribbons)
		const float Lift = Def.Kind == 3 ? 2.5f : Def.Kind == 2 ? 4.f + 0.12f * ((d - FirstForest) % 24) : 1.5f + 0.12f * (Def.Kind == 1 ? d - FirstCobbled : d);   // a hair above the ground he walks on (the ribbons have no collision); each road a touch higher so crossings never flicker

		// Points along the centre line, with the road's half-width on each side
		TArray<FVector2D> Line;
		TArray<float> HL, HR;
		const bool bShaped = Def.HalfL.Num() == N && Def.HalfR.Num() == N;
		const int32 Segs = Def.bClosed ? N : N - 1;
		for (int32 i = 0; i < Segs; ++i)
		{
			const int32 j = (i + 1) % N;
			const FVector2D A = Def.Pts[i], B = Def.Pts[j];
			const int32 Sub = FMath::Max(1, FMath::CeilToInt(FVector2D::Distance(A, B) / StepLen));
			for (int32 s = 0; s < Sub; ++s)
			{
				const float K = float(s) / Sub;
				Line.Add(FMath::Lerp(A, B, K));
				HL.Add(bShaped ? FMath::Lerp(Def.HalfL[i], Def.HalfL[j], K) : Def.Width * 0.5f);
				HR.Add(bShaped ? FMath::Lerp(Def.HalfR[i], Def.HalfR[j], K) : Def.Width * 0.5f);
			}
		}
		if (!Def.bClosed) { Line.Add(Def.Pts.Last()); HL.Add(bShaped ? Def.HalfL.Last() : Def.Width * 0.5f); HR.Add(bShaped ? Def.HalfR.Last() : Def.Width * 0.5f); }
		// (2026-12-07, towns polish: Steele Creek's streets and forge yard ended in hard straight edges across the grass, the ribbon's last row
		// cut square) a road that really ends (no other road's end meets it there: the long roads are drawn in ~100 m pieces) runs on past its
		// end by its half width, narrowing on a quarter circle, so the material's frayed edge wraps round a rounded end. -SquareRoadEnds: as before.
		static const bool bSquareEnds = FParse::Param(FCommandLine::Get(), TEXT("SquareRoadEnds"));
		if (!Def.bClosed && Line.Num() >= 2 && !bSquareEnds)
		{
			auto Continued = [&](const FVector2D& P)
			{
				for (int32 e = 0; e < Defs.Num(); ++e)
					if (e != d && Defs[e].Pts.Num() >= 2 && (FVector2D::DistSquared(Defs[e].Pts[0], P) < 2500.f || FVector2D::DistSquared(Defs[e].Pts.Last(), P) < 2500.f)) return true;
				return false;
			};
			for (int32 End = 0; End < 2; ++End)
			{
				const int32 Ix = End == 0 ? 0 : Line.Num() - 1, In = End == 0 ? 1 : Line.Num() - 2;
				if (Continued(Line[Ix])) continue;
				const FVector2D Out = (Line[Ix] - Line[In]).GetSafeNormal();
				const FVector2D Base = Line[Ix];
				const float H0 = FMath::Max(HL[Ix], HR[Ix]), L0 = HL[Ix], R0 = HR[Ix];
				const int32 K = FMath::Max(3, FMath::CeilToInt(H0 / StepLen) + 1);
				for (int32 k = 1; k <= K; ++k)
				{
					const float T = 0.97f * float(k) / K, W = FMath::Sqrt(1.f - T * T);
					const FVector2D P = Base + Out * (H0 * T);
					if (End == 0) { Line.Insert(P, 0); HL.Insert(L0 * W, 0); HR.Insert(R0 * W, 0); }
					else { Line.Add(P); HL.Add(L0 * W); HR.Add(R0 * W); }
				}
			}
		}
		const int32 L = Line.Num();

		const int32 First = Verts.Num();
		float Along = 0.f;
		for (int32 i = 0; i < L; ++i)
		{
			const FVector2D Prev = Line[Def.bClosed ? (i + L - 1) % L : FMath::Max(i - 1, 0)];
			const FVector2D Next = Line[Def.bClosed ? (i + 1) % L : FMath::Min(i + 1, L - 1)];
			const FVector2D Tan = (Next - Prev).GetSafeNormal();
			const FVector2D Nrm(-Tan.Y, Tan.X);
			if (i > 0) Along += FVector2D::Distance(Line[i], Line[i - 1]);
			for (int32 c = 0; c < Cols; ++c)
			{
				const float S = float(c) / (Cols - 1) - 0.5f;   // -0.5 .. 0.5 across the road
				const float Half = (S < 0.f ? HR[i] : HL[i]) * 1.4f;   // wider than the road: the material frays the edge back in over a broad band
				const FVector2D P = Line[i] + Nrm * (2.f * Half * S);
				Verts.Add(FVector(P.X, P.Y, (Def.Kind == 2 ? JeebTerrain::DrawnHeight(P.X, P.Y) : JeebTerrain::GroundMeshHeight(P.X, P.Y)) + Lift));   // (the forest roads: on whichever ground is drawn there, mostly the world's 8 m mesh)
				Normals.Add(FVector::UpVector);
				UV.Add(FVector2D(S + 0.5f, Along / Def.Width));
				Colors.Add(FLinearColor(Def.Kind == 1 ? 1.f : 0.f, 0.f, 0.f, 1.f));
			}
		}
		const int32 Rows = Def.bClosed ? L : L - 1;
		// (2026-12-11, owner's picture of hillside ground drawn in jagged pieces over a road; -RoadCheck counts the ground drawn over the
		// ribbons) the ribbon lies on the ground at its points, but where a fold of the ground's own triangles (8 m in the world, 2 m in the
		// square and the patches) crosses one of its cells on a hump, the cell's flat middle sank under the ground there. Each cell's middle
		// (halfway along its B-C diagonal) is measured on the ground too, and where the ground stands over it, the cell's four corners are
		// raised by that much. -OldRibbon: as before.
		static const bool bOldRibbon = FParse::Param(FCommandLine::Get(), TEXT("OldRibbon"));
		if (!bOldRibbon)
		{
			TArray<float> Raise; Raise.SetNumZeroed(L * Cols);
			for (int32 i = 0; i < Rows; ++i)
				for (int32 c = 0; c < Cols - 1; ++c)
				{
					const int32 B = i * Cols + c + 1, C = ((i + 1) % L) * Cols + c;
					const FVector M = 0.5f * (Verts[First + B] + Verts[First + C]);
					const float G = (Def.Kind == 2 ? JeebTerrain::DrawnHeight(M.X, M.Y) : JeebTerrain::GroundMeshHeight(M.X, M.Y)) + Lift;
					const float Up = G - M.Z;
					if (Up <= 0.f) continue;
					for (int32 v : { B - 1, B, C, C + 1 }) Raise[v] = FMath::Max(Raise[v], Up);
				}
			for (int32 v = 0; v < L * Cols; ++v) Verts[First + v].Z += Raise[v];
		}
		// (2026-12-06, towns polish: in Silver Point the road's ribbon lay 1.5-7 cm over the ground and the village's cobble disc only 3 cm
		// since 2026-12-02, so the ribbon drew as a strip of brown earth on through the snowy cobbled lanes) no ribbon under the disc: the
		// disc paints the road's last stretch to its rim as packed earth itself (OpenWorldActor.cpp BuildSilverGround).
		const JeebOpen::FSite* Sv = JeebSilver::Plots().Num() > 0 ? JeebSilver::Site() : nullptr;
		auto UnderDisc = [&](int32 Row) { return Sv && !FParse::Param(FCommandLine::Get(), TEXT("OldSilverRoad")) && FVector2D::DistSquared(Line[Row % L], Sv->Pos) < FMath::Square(6250.f); };
		for (int32 i = 0; i < Rows; ++i)
		{
			if (UnderDisc(i) && UnderDisc(i + 1)) continue;
			for (int32 c = 0; c < Cols - 1; ++c)
			{
				const int32 A = First + i * Cols + c, B = A + 1;
				const int32 C = First + ((i + 1) % L) * Cols + c, D = C + 1;
				Tris.Append({ A, C, B, B, C, D });
				TrisBack.Append({ A, B, C, B, D, C });
			}
		}
	}

	TArray<FProcMeshTangent> Tangents;
	UE_LOG(LogTemp, Log, TEXT("JEEBPATHS %d ribbons drawn: %d points, %d triangles (forest roads from def %d of %d)"), Defs.Num(), Verts.Num(), Tris.Num() / 3, FirstForest, Defs.Num());
	Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV, Colors, Tangents, false);
	Mesh->CreateMeshSection_LinearColor(1, Verts, TrisBack, Normals, UV, Colors, Tangents, false);

	// Packed dirt (and Oak Hill's cobbles): painted textures laid in world space (Tools/world_material.py), or a flat colour if it is missing
	UMaterialInterface* Dirt = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Dirt.M_Dirt"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
	{
		if (Dirt) Mesh->SetMaterial(i, Dirt);
		else if (UMaterialInstanceDynamic* M = Mesh->CreateDynamicMaterialInstance(i, Base)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.24f, 0.16f, 0.08f));
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBPATHS material %s, bounds %s, visible %d"), Mesh->GetMaterial(0) ? *Mesh->GetMaterial(0)->GetPathName() : TEXT("none"), *Mesh->Bounds.GetBox().ToString(), Mesh->IsVisible() ? 1 : 0);
#if !UE_BUILD_SHIPPING
	// (test pictures: the console command jeeb.Test.PathsRed paints the ribbons flat red with the engine's plain material, to tell the mesh from the material)
	static FAutoConsoleCommandWithWorld PathsRed(TEXT("jeeb.Test.PathsRed"), TEXT("Paints the road ribbons flat red (test pictures)"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
	{
		UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		for (TActorIterator<APaths> It(W); It && Plain; ++It)
			for (int32 i = 0; i < It->Mesh->GetNumMaterials(); ++i)
				if (UMaterialInstanceDynamic* M = It->Mesh->CreateDynamicMaterialInstance(i, Plain)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.f, 0.f));
	}));
#endif
}
