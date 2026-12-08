#include "LevelUpFx.h"
#include "JeebTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sound/SoundAttenuation.h"

static UStaticMesh* LvBall() { static TWeakObjectPtr<UStaticMesh> M; if (!M.IsValid()) M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")); return M.Get(); }
static UMaterialInterface* LvMat() { static TWeakObjectPtr<UMaterialInterface> M; if (!M.IsValid()) M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Props/M_GlowOrb.M_GlowOrb")); return M.Get(); }

namespace
{
	enum EMote : int32 { M_Ring = 0, M_Column = 1, M_Spark = 2, M_Ground = 3 };
	constexpr int32 NumRing = 18, NumSparks = 12, NumGround = 22;
	constexpr float SparkAt = 1.25f;   // s: the crown of sparks bursts as the motes reach his head

	// The chime, made once: four rising bell notes (a bright major arpeggio), 22 kHz mono 16-bit
	const TArray<int16>& ChimePcm()
	{
		static TArray<int16> Pcm;
		if (Pcm.Num() > 0) return Pcm;
		constexpr int32 Rate = 22050;
		const float Len = 1.7f;
		const int32 N = int32(Len * Rate);
		TArray<float> Mix; Mix.SetNumZeroed(N);
		const float Hz[4] = { 659.26f, 830.61f, 987.77f, 1318.51f };
		const float At[4] = { 0.f, 0.085f, 0.17f, 0.28f };
		const float Decay[4] = { 4.2f, 4.f, 3.6f, 2.2f };
		const float Gain[4] = { 0.7f, 0.7f, 0.75f, 0.95f };
		for (int32 k = 0; k < 4; ++k)
			for (int32 n = FMath::FloorToInt(At[k] * Rate); n < N; ++n)
			{
				const float t = float(n) / Rate - At[k];
				const float Att = FMath::Clamp(t / 0.004f, 0.f, 1.f);
				const float Ph = 2.f * PI * Hz[k] * t;
				// a bell: the note, a soft octave and a slightly sharp third partial that rings away faster (the "ting")
				const float V = FMath::Sin(Ph) * FMath::Exp(-t * Decay[k]) + 0.32f * FMath::Sin(2.f * Ph + 0.4f) * FMath::Exp(-t * Decay[k] * 1.6f)
					+ 0.16f * FMath::Sin(3.012f * Ph + 1.1f) * FMath::Exp(-t * Decay[k] * 2.6f);
				Mix[n] += Gain[k] * Att * V;
			}
		float Peak = 0.001f;
		for (float V : Mix) Peak = FMath::Max(Peak, FMath::Abs(V));
		Pcm.SetNumZeroed(N);
		const float Tail = 0.08f * Rate;   // (a short fade at the very end: no click)
		for (int32 n = 0; n < N; ++n) Pcm[n] = int16(FMath::Clamp(Mix[n] / Peak * 26000.f * FMath::Clamp((N - n) / Tail, 0.f, 1.f), -32000.f, 32000.f));
		return Pcm;
	}
}

ALevelUpFx::ALevelUpFx()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALevelUpFx::Play(AActor* On, const FLinearColor& Color, bool bOwnPlayer)
{
	UWorld* World = On ? On->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;
	PlayChime(On, bOwnPlayer);
	if (!LvBall() || !LvMat()) { UE_LOG(LogTemp, Warning, TEXT("JEEBLVLFX no sphere or M_GlowOrb: no effect")); return; }
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALevelUpFx* F = World->SpawnActor<ALevelUpFx>(ALevelUpFx::StaticClass(), On->GetActorLocation(), FRotator::ZeroRotator, SP))
	{
		F->Follow = On; F->Color = Color; F->LastAt = On->GetActorLocation();
		if (const ACharacter* C = Cast<ACharacter>(On))
			if (const UCapsuleComponent* Cap = C->GetCapsuleComponent()) { F->HalfH = Cap->GetScaledCapsuleHalfHeight(); F->Rad = Cap->GetScaledCapsuleRadius(); }
		F->Life = FMath::Max(1.8f, JeebTune::V().LevelFxSeconds);
		F->Start();
	}
}

void ALevelUpFx::PlayChime(AActor* On, bool bOwnPlayer)
{
	const float Vol = JeebTune::V().LevelChimeVolume;
	if (Vol <= 0.f) return;
	const TArray<int16>& Pcm = ChimePcm();
	USoundWaveProcedural* W = NewObject<USoundWaveProcedural>(On);   // (a new wave each time: a procedural wave plays what was queued once)
	W->SetSampleRate(22050);
	W->NumChannels = 1;
	W->Duration = Pcm.Num() / 22050.f + 0.05f;
	W->SoundGroup = SOUNDGROUP_Default;
	W->bLooping = false;
	W->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	if (bOwnPlayer) { UGameplayStatics::PlaySound2D(On, W, Vol); return; }
	USoundAttenuation* Att = NewObject<USoundAttenuation>(On);
	Att->Attenuation.bAttenuate = true;
	Att->Attenuation.bSpatialize = true;
	Att->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	Att->Attenuation.AttenuationShapeExtents = FVector(400.f, 0.f, 0.f);
	Att->Attenuation.FalloffDistance = 3500.f;
	Att->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	UGameplayStatics::PlaySoundAtLocation(On, W, On->GetActorLocation(), Vol, 1.f, 0.f, Att);
}

ALevelUpFx::FMote& ALevelUpFx::Add(int32 Kind, float Size)
{
	FMote B;
	B.C = NewObject<UStaticMeshComponent>(this);
	B.C->SetStaticMesh(LvBall());
	B.C->SetMobility(EComponentMobility::Movable);
	B.C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	B.C->SetCastShadow(false);
	B.C->SetupAttachment(RootComponent);
	B.C->SetUsingAbsoluteLocation(true); B.C->SetUsingAbsoluteRotation(true); B.C->SetUsingAbsoluteScale(true);
	B.C->RegisterComponent();
	B.C->SetWorldLocation(GetActorLocation());
	B.C->SetWorldScale3D(FVector(0.001f));
	B.M = B.C->CreateDynamicMaterialInstance(0, LvMat());
	B.Kind = Kind; B.Size = Size;
	Motes.Add(B);
	return Motes.Last();
}

void ALevelUpFx::Start()
{
	FRandomStream R(int32(GetActorLocation().X * 3.f + GetActorLocation().Y * 11.f) ^ 0x5157);
	Add(M_Column, 1.f);
	for (int32 i = 0; i < NumGround; ++i) { FMote& G = Add(M_Ground, R.FRandRange(0.06f, 0.08f)); G.Ang = 2.f * PI * i / NumGround + R.FRandRange(-0.06f, 0.06f); }   // (a ring of beads, not one flat disc: a squashed sphere drew as a pale filled disc on the ground, 2026-12-08)
	for (int32 i = 0; i < NumRing; ++i)
	{
		FMote& M = Add(M_Ring, R.FRandRange(0.04f, 0.065f));
		M.Ang = 2.f * PI * i / NumRing + R.FRandRange(-0.1f, 0.1f);
		M.Spin = R.FRandRange(2.4f, 3.2f);
		M.Delay = R.FRandRange(0.f, 0.18f);
		M.Phase = R.FRandRange(0.f, 2.f * PI);
	}
	for (int32 i = 0; i < NumSparks; ++i)
	{
		FMote& M = Add(M_Spark, R.FRandRange(0.025f, 0.04f));
		const float A = 2.f * PI * i / NumSparks + R.FRandRange(-0.15f, 0.15f);
		M.V = FVector(FMath::Cos(A), FMath::Sin(A), R.FRandRange(0.35f, 0.9f)).GetSafeNormal() * R.FRandRange(260.f, 380.f);
		M.Phase = R.FRandRange(0.f, 2.f * PI);
	}
	Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(RootComponent);
	Light->SetUsingAbsoluteLocation(true);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetCastShadows(false);
	Light->SetAttenuationRadius(480.f);
	Light->SetSourceRadius(20.f);
	Light->SetIntensity(0.f);
	Light->SetLightColor(FMath::Lerp(Color, FLinearColor(1.f, 0.85f, 0.55f), 0.5f));
	Light->RegisterComponent();
	Tick(0.f);
}

void ALevelUpFx::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	if (T >= Life) { Destroy(); return; }
	if (AActor* F = Follow.Get()) LastAt = F->GetActorLocation();   // (he may run on while it plays: it goes with him)
	SetActorLocation(LastAt);
	const FVector Foot = LastAt - FVector(0.f, 0.f, HalfH);
	const float H = HalfH * 2.f;
	const float R0 = FMath::Max(Rad * 2.1f, 55.f);
	const FLinearColor Hot = FMath::Lerp(Color, FLinearColor::White, 0.35f);
	const float End = FMath::Clamp((Life - T) / 0.5f, 0.f, 1.f);   // everything is gone by the end
	auto Set = [&](FMote& B, const FVector& P, const FVector& S, float Strength, const FLinearColor& C)
	{
		if (!B.C) return;
		B.C->SetWorldLocationAndRotation(P, FRotator::ZeroRotator);
		B.C->SetWorldScale3D(S.ComponentMax(FVector(0.001f)));
		if (B.M) { B.M->SetVectorParameterValue(TEXT("Color"), C); B.M->SetScalarParameterValue(TEXT("Strength"), FMath::Max(0.f, Strength * End)); }
	};
	for (FMote& M : Motes)
	{
		switch (M.Kind)
		{
		case M_Column:
		{
			// a soft glow round him, swelling in and fading out (dim: it lights him, it doesn't hide him)
			const float A = FMath::Sin(PI * FMath::Clamp(T / 1.6f, 0.f, 1.f));
			Set(M, LastAt + FVector(0.f, 0.f, HalfH * 0.1f), FVector(R0 * 1.5f / 100.f, R0 * 1.5f / 100.f, H * 1.25f / 100.f) * FMath::Lerp(0.85f, 1.f, A), 0.09f * A, Color);   // (0.16 read as a hard green capsule round him in pictures, 2026-12-08)
			break;
		}
		case M_Ground:
		{
			// a ring of small beads of light running out over the ground in the first 0.6 s, shrinking as they go
			const float U = FMath::Clamp(T / 0.6f, 0.f, 1.f);
			const float Rr = FMath::Lerp(R0 * 0.8f, R0 * 2.6f, FMath::Sqrt(U));
			const float S = M.Size * FMath::Lerp(1.f, 0.4f, U);
			Set(M, Foot + FVector(FMath::Cos(M.Ang) * Rr, FMath::Sin(M.Ang) * Rr, 6.f), FVector(S, S, S * 0.6f), 0.9f * FMath::Square(1.f - U), Hot);
			break;
		}
		case M_Ring:
		{
			// up round him in a tightening spiral, from his feet to just over his head, in 1.4 s; a slow twinkle; fading at the top
			const float U = FMath::Clamp((T - M.Delay) / 1.4f, 0.f, 1.f);
			if (T < M.Delay) { Set(M, Foot, FVector(0.f), 0.f, Hot); break; }
			const float Ease = 1.f - FMath::Square(1.f - U);
			const float A = M.Ang + M.Spin * (T - M.Delay);
			const float Rr = R0 * FMath::Lerp(1.f, 0.42f, Ease);
			const FVector P = Foot + FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, FMath::Lerp(6.f, H * 1.12f, Ease));
			const float In = FMath::Clamp((T - M.Delay) / 0.15f, 0.f, 1.f), Out = U < 0.8f ? 1.f : FMath::Clamp((1.f - U) / 0.2f, 0.f, 1.f);
			const float Tw = 0.8f + 0.2f * FMath::Sin(T * 7.f + M.Phase);
			Set(M, P, FVector(M.Size * FMath::Lerp(1.f, 0.6f, U)), 1.5f * In * Out * Tw, Hot);
			break;
		}
		case M_Spark:
		{
			// the crown: out from over his head as the motes arrive, slowing and falling a little, fading in 0.7 s
			if (T < SparkAt) { M.P = LastAt + FVector(0.f, 0.f, HalfH + 30.f); Set(M, M.P, FVector(0.f), 0.f, Hot); break; }
			const float U = FMath::Clamp((T - SparkAt) / 0.7f, 0.f, 1.f);
			if (U >= 1.f) { Set(M, M.P, FVector(0.f), 0.f, Hot); break; }
			M.V *= FMath::Max(0.f, 1.f - 2.5f * Dt);
			M.V.Z -= 260.f * Dt;
			M.P += M.V * Dt;
			const float Tw = 0.8f + 0.2f * FMath::Sin(T * 6.f + M.Phase);
			Set(M, M.P, FVector(M.Size * (1.f - 0.5f * U)), 1.6f * (1.f - U) * Tw, FMath::Lerp(FLinearColor::White, Hot, U));
			break;
		}
		}
	}
	if (Light)
	{
		const float A = T < 0.25f ? T / 0.25f : FMath::Clamp(1.f - (T - 0.25f) / 1.5f, 0.f, 1.f);
		Light->SetWorldLocation(LastAt + FVector(0.f, 0.f, HalfH * 0.4f));
		Light->SetIntensity(3500.f * A * End);
	}
}
