#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelUpFx.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USoundWaveProcedural;

// The level-up celebration (2026-12-07, Docs/Progression.md): played on every player's machine for whoever levelled (AKnightCharacter::
// PlayLevelUp, from the server's MulticastLevelUp), never replicated itself. It follows the character for Tuning LevelFxSeconds:
//  - a ring of motes at his feet in the skill's colour that spirals up round him, tightening, and fades over his head;
//  - a soft column of light round him and a thin ring flashing out on the ground;
//  - a crown of sparks bursting out over his head as the motes arrive;
//  - a short warm light (no shadows).
// Built like the spell effects (ASpellFx): small spheres of /Game/Props/M_GlowOrb (unlit additive), each moved and faded by code;
// every movement is smooth (a slow twinkle, no per-frame flicker) so TSR keeps a clean picture. At most 40 meshes, gone in 2.2 s.
// The chime: four rising bell notes made in code (no sound asset), flat on the levelling player's own screen, placed in the world for
// everyone else (fading out over about 35 m).
UCLASS()
class ALevelUpFx : public AActor
{
	GENERATED_BODY()
public:
	ALevelUpFx();
	static void Play(AActor* On, const FLinearColor& Color, bool bOwnPlayer);
	virtual void Tick(float Dt) override;

private:
	struct FMote { TObjectPtr<UStaticMeshComponent> C; TObjectPtr<UMaterialInstanceDynamic> M; float Ang = 0.f, Spin = 0.f, Delay = 0.f, Size = 0.05f, Phase = 0.f; int32 Kind = 0; FVector P = FVector::ZeroVector, V = FVector::ZeroVector; };
	TArray<FMote> Motes;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	TWeakObjectPtr<AActor> Follow;
	FVector LastAt = FVector::ZeroVector;
	FLinearColor Color = FLinearColor::White;
	float T = 0.f, Life = 2.2f, HalfH = 90.f, Rad = 34.f;
	FMote& Add(int32 Kind, float Size);
	void Start();
	static void PlayChime(AActor* On, bool bOwnPlayer);
};
