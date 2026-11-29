#include "GoblinBlink.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<float> CVarGoblinBlinkTest(TEXT("jeeb.Goblin.BlinkTest"), -1.f,
	TEXT("Test pictures: -1 normal blinking; 0..1 holds the goblin club's eyelids at that amount (1 shut)"));

namespace
{
	// Measured on the model (Tools/prop_clean.py "PROP mark GoblinClub EyeL/EyeR", cm in the prop's frame: face toward +Y, head along -Z)
	const FVector EyeL(-4.1f, 9.2f, -84.3f), EyeR(2.5f, 9.2f, -85.2f);
	constexpr float LidRadius = 2.0f;   // (the eyeballs span about 3.5 cm and stand out to Y 10.5)
	constexpr float BlinkTime = 0.13f;
	const FLinearColor LidGreen(0.24f, 0.32f, 0.035f);   // (linear; the goblin's skin in the game's light)
}

UGoblinBlink::UGoblinBlink()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
}

UGoblinBlink* UGoblinBlink::AddTo(UStaticMeshComponent* ClubComp)
{
	AActor* Owner = ClubComp ? ClubComp->GetOwner() : nullptr;
	if (!Owner) return nullptr;
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	if (!Ball) return nullptr;
	UGoblinBlink* B = NewObject<UGoblinBlink>(Owner);
	B->SetupAttachment(ClubComp);
	B->Club = ClubComp;
	B->RegisterComponent();
	for (const FVector& Eye : { EyeL, EyeR })
	{
		UStaticMeshComponent* L = NewObject<UStaticMeshComponent>(Owner);
		L->SetupAttachment(B);
		L->SetStaticMesh(Ball);
		L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		L->SetCastShadow(false);
		L->SetRelativeLocation(Eye + FVector(0.f, -0.4f, 0.f));
		L->SetRelativeScale3D(FVector(LidRadius / 50.f));
		L->RegisterComponent();
		if (UMaterialInstanceDynamic* M = L->CreateDynamicMaterialInstance(0, Base)) M->SetVectorParameterValue(TEXT("Color"), LidGreen);
		B->Lids.Add(L);
	}
	B->NextBlink = FMath::FRandRange(0.5f, 4.f);
	B->SetShut(0.f);
	return B;
}

void UGoblinBlink::SetShut(float Amount)
{
	// The lid comes down from the top of the eye: a sphere squashed in Z with its top held at the eye top
	const bool bClubShown = Club.IsValid() && Club->IsVisible() && !Club->bHiddenInGame;
	for (int32 i = 0; i < Lids.Num(); ++i)
	{
		UStaticMeshComponent* L = Lids[i];
		if (!L) continue;
		const bool bShow = bClubShown && Amount > 0.02f;
		L->SetVisibility(bShow);
		if (!bShow) continue;
		const FVector Eye = (i == 0 ? EyeL : EyeR) + FVector(0.f, -0.4f, 0.f);
		const float H = FMath::Max(Amount, 0.05f);
		// his head points along -Z (the club's working end), so the top of his eye is at Eye.Z - R; the lid grows down from there toward +Z
		L->SetRelativeScale3D(FVector(LidRadius / 50.f, LidRadius / 50.f, LidRadius / 50.f * H));
		L->SetRelativeLocation(Eye + FVector(0.f, 0.f, -LidRadius * (1.f - H)));
	}
}

void UGoblinBlink::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Club.IsValid() || Club->IsBeingDestroyed())
	{
		for (UStaticMeshComponent* L : Lids) if (L) L->DestroyComponent();
		Lids.Reset();
		DestroyComponent();
		return;
	}
	const float Test = CVarGoblinBlinkTest.GetValueOnGameThread();
	if (Test >= 0.f) { SetShut(FMath::Clamp(Test, 0.f, 1.f)); return; }
	Clock += DeltaTime;
	if (Clock < NextBlink) return;
	const float T = (Clock - NextBlink) / BlinkTime;   // 0..1 through the blink
	if (T >= 1.f) { SetShut(0.f); Clock = 0.f; NextBlink = FMath::FRandRange(3.f, 6.f); return; }
	SetShut(T < 0.35f ? T / 0.35f : (T < 0.6f ? 1.f : (1.f - T) / 0.4f));
}
