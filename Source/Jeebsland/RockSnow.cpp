// Snow on the rocks follows the snow on the ground (2026-12-11): RockSnow.h.
#include "RockSnow.h"
#include "Terrain.h"
#include "OpenWorld.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

namespace
{
	const FName GTag(TEXT("RockSnow")), GBusy(TEXT("RockSnowBusy"));
	bool IsRock(UStaticMeshComponent* C)
	{
		for (int32 i = 0; i < C->GetNumMaterials(); ++i)
			if (UMaterialInterface* M = C->GetMaterial(i))
				if (const UMaterial* B = M->GetBaseMaterial())
					if (B->GetFName() == FName(TEXT("M_Boulder")) || B->GetFName() == FName(TEXT("M_Stone"))) return true;
		return false;
	}
	float Ramp(float V, float A, float B) { return FMath::Clamp((V - A) / (B - A), 0.f, 1.f); }
	// the old rule's snow at a rock's top (Tools/world_material.py before 2026-12-11: height 38-48 m, east of X 290-330 m)
	float OldGate(const FVector& Top) { return Ramp(Top.Z, 3800.f, 4800.f) * Ramp(Top.X, 29000.f, 33000.f); }
}

float JeebRockSnow::At(float X, float Y, float Z)
{
	if (X < 29000.f) return 0.f;   // (no snow anywhere south of this: JeebOpen::SnowOnGround's own cut-off)
	if (Z < JeebTerrain::HeightAt(X, Y) - 300.f) return 0.f;   // (under the ground: the caves)
	return FMath::Clamp(JeebOpen::SnowOnGround(X, Y), 0.f, 1.f);
}

void JeebRockSnow::Apply(UWorld* World, const TCHAR* When, bool bCheck)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;   // (looks only: nothing is drawn on a world server)
	const double T0 = FPlatformTime::Seconds();
	int32 Comps = 0, Busy = 0, Rocks = 0, Snowy = 0, Deep = 0, OldWhiteBare = 0, OldBareDeep = 0, Mismatch = 0;
	TArray<FVector> OldSpots, SnowSpots;   // (for test pictures: rocks the old rule painted white on bare ground, rocks in deep snow)
	auto Count = [&](const FVector& Base, float Size, float V)
	{
		++Rocks;
		const float Ground = At(Base.X, Base.Y, Base.Z);
		if (FMath::Abs(Ground - V) > 0.02f) ++Mismatch;
		if (V > 0.05f) ++Snowy;
		if (Ground > 0.5f) ++Deep;
		const float Old = OldGate(Base + FVector(0.f, 0.f, Size));
		if (Old > 0.5f && Ground < 0.05f)
		{
			++OldWhiteBare;
			bool bNear = false; for (const FVector& O : OldSpots) bNear |= FVector::DistSquared2D(O, Base) < FMath::Square(5000.f);
			if (!bNear && OldSpots.Num() < 6) OldSpots.Add(Base);
		}
		if (V > 0.6f && SnowSpots.Num() < 3) { bool bNear = false; for (const FVector& O : SnowSpots) bNear |= FVector::DistSquared2D(O, Base) < FMath::Square(5000.f); if (!bNear) SnowSpots.Add(Base); }
		if (Old < 0.1f && Ground > 0.5f) ++OldBareDeep;
	};
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (C->GetWorld() != World || !C->IsRegistered() || !IsRock(C)) continue;
		if (C->ComponentTags.Contains(GBusy)) { if (bCheck) ++Busy; continue; }
		const bool bDone = C->ComponentTags.Contains(GTag);
		if (bDone && !bCheck) continue;   // (the quiet sweep: only meshes made since the last)
		if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C))
		{
			if (!bDone)
			{
				if (I->NumCustomDataFloats > 0) { ++Busy; C->ComponentTags.Add(GBusy); continue; }   // (custom data already used for something else: left as it is, counted)
				I->SetNumCustomDataFloats(1);
			}
			++Comps;
			for (int32 i = 0; i < I->GetInstanceCount(); ++i)
			{
				FTransform T; I->GetInstanceTransform(i, T, true);
				const FVector P = T.GetLocation();
				float V;
				if (!bDone) { V = At(P.X, P.Y, P.Z); I->SetCustomDataValue(i, 0, V, false); }
				else V = I->PerInstanceSMCustomData.IsValidIndex(i) ? I->PerInstanceSMCustomData[i] : 0.f;
				Count(P, 100.f * T.GetScale3D().Z, V);
			}
			if (!bDone) I->MarkRenderStateDirty();
		}
		else
		{
			const FVector P = C->GetComponentLocation();
			if (!bDone) C->SetCustomPrimitiveDataFloat(0, At(P.X, P.Y, P.Z));
			++Comps;
			const TArray<float>& D = C->GetCustomPrimitiveData().Data;
			Count(P, C->Bounds.BoxExtent.Z, D.Num() ? D[0] : 0.f);
		}
		if (!bDone) C->ComponentTags.Add(GTag);
	}
	if (!bCheck && Comps == 0 && Busy == 0) return;
	UE_LOG(LogTemp, Log, TEXT("JEEBROCKSNOW %s: %d rocks in %d meshes (%d meshes skipped, custom data in use), %d with snow, %d on deep snow (ground over 0.5); the old height rule painted %d white on bare ground (at %s; snowy rocks at %s) and left %d bare in deep snow; check: %d rocks whose snow differs from the ground's at their spot: %s (%.0f ms)"),
		When, Rocks, Comps, Busy, Snowy, Deep, OldWhiteBare, *FString::JoinBy(OldSpots, TEXT(", "), [](const FVector& V) { return FString::Printf(TEXT("%.0f %.0f %.0f"), V.X, V.Y, V.Z); }), *FString::JoinBy(SnowSpots, TEXT(", "), [](const FVector& V) { return FString::Printf(TEXT("%.0f %.0f %.0f"), V.X, V.Y, V.Z); }), OldBareDeep, Mismatch + Busy, (Mismatch + Busy) == 0 ? TEXT("PASS") : TEXT("FAIL"), (FPlatformTime::Seconds() - T0) * 1000.0);
}
