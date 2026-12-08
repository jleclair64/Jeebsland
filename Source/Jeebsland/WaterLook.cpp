#include "WaterLook.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/Package.h"
#include "Containers/Ticker.h"
#include "DayNight.h"
#include "Palette.h"
#include "WorldMap.h"
#include "Components/DecalComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

namespace
{
	// Overrides for M_Water's parameters while the game runs (empty or negative: the material's own value, Tools/water_material.py;
	// the colours, when empty: the world palette's Water* colours, Content/Data/Palette.ini, graded by its knobs)
	TAutoConsoleVariable<FString> CVarAbsorb(TEXT("jeeb.Water.Absorb"), TEXT(""), TEXT("Water absorption per cm, \"R G B\" (empty: M_Water's)"));
	TAutoConsoleVariable<FString> CVarScatter(TEXT("jeeb.Water.Scatter"), TEXT(""), TEXT("Water scattering per cm, \"R G B\" (empty: M_Water's)"));
	TAutoConsoleVariable<FString> CVarTint(TEXT("jeeb.Water.Tint"), TEXT(""), TEXT("Colour scale of what is seen through the water, \"R G B\" (empty: M_Water's)"));
	TAutoConsoleVariable<FString> CVarFoamColor(TEXT("jeeb.Water.FoamColor"), TEXT(""), TEXT("Shore foam colour, \"R G B\" (empty: M_Water's)"));
	TAutoConsoleVariable<float> CVarRipple(TEXT("jeeb.Water.Ripple"), 0.5f, TEXT("Ripple strength (negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarRough(TEXT("jeeb.Water.Rough"), 0.07f, TEXT("Roughness near (negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarRoughFar(TEXT("jeeb.Water.RoughFar"), -1.f, TEXT("Roughness far away (negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarSpec(TEXT("jeeb.Water.Spec"), 0.2521f, TEXT("Specular (negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarFlow(TEXT("jeeb.Water.Flow"), 42.8571f, TEXT("River flow speed, cm/s (negative: M_Water's, 55)"));
	TAutoConsoleVariable<float> CVarFoam(TEXT("jeeb.Water.Foam"), 0.6f, TEXT("Shore foam strength (water round 2, 2026-12-08: a thin broken lapping edge, 0.6, faded out at the river sheet's own outer ring so no pale line runs along it; 0 none, as the owner chose 2026-11-21; negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarFoamDepth(TEXT("jeeb.Water.FoamDepth"), -1.f, TEXT("Depth in cm under which the foam line runs (negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarRapidFoam(TEXT("jeeb.Water.RapidFoam"), -1.f, TEXT("White water in the rapids (2026-12-08): 0 none, 1 as built, 2 twice as much (negative: M_Water's)"));
	TAutoConsoleVariable<float> CVarPhase(TEXT("jeeb.Water.PhaseG"), -2.f, TEXT("Scattering phase -1..1 (below -1: M_Water's)"));
	TAutoConsoleVariable<float> CVarDuskScatter(TEXT("jeeb.Water.DuskScatter"), 0.0756f, TEXT("Share of the water's scattering left at the low sun (1: none taken away)"));

	TAutoConsoleVariable<FString> CVarGlow(TEXT("jeeb.Water.Glow"), TEXT("0 0 0"), TEXT("The water's own faint slate light at noon, linear R G B (emissive: no shadow stripes; empty: the palette's WaterGlow)"));
	TAutoConsoleVariable<FString> CVarGlowDusk(TEXT("jeeb.Water.GlowDusk"), TEXT("0 0 0"), TEXT("The same at the low sun, so the water stays a dim slate there and never goes black (empty: the palette's WaterGlowDusk)"));

	TAutoConsoleVariable<float> CVarWet(TEXT("jeeb.Water.Wet"), 1.f, TEXT("The wet bank band where water meets land (2026-12-08): 0 none, 1 as built, 2 twice as dark. Live."));
	TAutoConsoleVariable<float> CVarWetHeight(TEXT("jeeb.Water.WetHeight"), 28.f, TEXT("How high the wet bank band reaches over the water on average, cm (its top edge wanders about +-12). Live."));

	TWeakObjectPtr<UMaterialInstanceDynamic> Shared;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> ShoreMids;
	FLinearColor BaseScatter(-1.f, -1.f, -1.f, 1.f);   // the scattering before the low sun takes its share (negative: not known yet)
	float LastDusk = -1.f;   // the sun's height the water was last set for

	bool ParseRGB(const FString& S, FLinearColor& Out)
	{
		TArray<FString> P;
		S.Replace(TEXT(","), TEXT(" ")).ParseIntoArrayWS(P);
		if (P.Num() < 3) return false;
		Out = FLinearColor(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]), 1.f);
		return true;
	}

	// The sun lights the water's own body (scattering). At the orange low sun that turned the rivers into a muddy orange floor with
	// hard tree-shadow stripes, so most of it fades out as the sun sinks, and an even faint emissive Glow takes over so the water is
	// a dim slate there (not black) and a wading knight's legs still show.
	void SetScatter(UMaterialInstanceDynamic* M)
	{
		if (!M || BaseScatter.R < 0.f) return;
		const float D = FMath::Clamp(ADayNight::Dusk, 0.f, 1.f);
		if (FMath::Abs(D - LastDusk) < 0.01f) return;
		LastDusk = D;
		const float Share = FMath::Lerp(1.f, FMath::Clamp(CVarDuskScatter.GetValueOnGameThread(), 0.f, 1.f), D);
		M->SetVectorParameterValue(TEXT("Scattering"), FLinearColor(BaseScatter.R * Share, BaseScatter.G * Share, BaseScatter.B * Share, 1.f));
		FLinearColor Noon(0.f, 0.f, 0.f, 1.f), Low(0.f, 0.f, 0.f, 1.f);
		if (!ParseRGB(CVarGlow.GetValueOnGameThread(), Noon)) Noon = JeebPalette::Graded(TEXT("WaterGlow"));
		if (!ParseRGB(CVarGlowDusk.GetValueOnGameThread(), Low)) Low = JeebPalette::Graded(TEXT("WaterGlowDusk"));
		M->SetVectorParameterValue(TEXT("Glow"), FMath::Lerp(Noon, Low, D));
	}

	// Pushes whatever jeeb.Water.* is set to onto the shared instance (when it is made, and when any console variable changes)
	void Push()
	{
		UMaterialInstanceDynamic* M = Shared.Get();
		if (!M) return;
		FLinearColor C;
		M->SetVectorParameterValue(TEXT("Absorption"), ParseRGB(CVarAbsorb.GetValueOnGameThread(), C) ? C : JeebPalette::Graded(TEXT("WaterAbsorb")));
		BaseScatter = ParseRGB(CVarScatter.GetValueOnGameThread(), C) ? C : JeebPalette::Graded(TEXT("WaterScatter"));
		LastDusk = -1.f;
		SetScatter(M);
		M->SetVectorParameterValue(TEXT("BehindTint"), ParseRGB(CVarTint.GetValueOnGameThread(), C) ? C : JeebPalette::Graded(TEXT("WaterBehind")));
		M->SetVectorParameterValue(TEXT("FoamColor"), ParseRGB(CVarFoamColor.GetValueOnGameThread(), C) ? C : JeebPalette::Graded(TEXT("WaterFoam")));
		auto Scalar = [&](TAutoConsoleVariable<float>& V, const TCHAR* Name, float Min)
		{
			const float X = V.GetValueOnGameThread();
			if (X >= Min) M->SetScalarParameterValue(Name, X);
		};
		Scalar(CVarRipple, TEXT("Ripple"), 0.f);
		Scalar(CVarRough, TEXT("Roughness"), 0.f);
		Scalar(CVarRoughFar, TEXT("RoughnessFar"), 0.f);
		Scalar(CVarSpec, TEXT("Specular"), 0.f);
		Scalar(CVarFlow, TEXT("FlowSpeed"), 0.f);
		Scalar(CVarFoam, TEXT("Foam"), 0.f);
		Scalar(CVarFoamDepth, TEXT("FoamDepth"), 0.01f);
		Scalar(CVarRapidFoam, TEXT("RapidFoam"), 0.f);
		Scalar(CVarPhase, TEXT("PhaseG"), -1.f);
	}

	FAutoConsoleVariableSink WaterSink(FConsoleCommandDelegate::CreateStatic(&Push));

	bool OldWater()
	{
#if !UE_BUILD_SHIPPING
		static const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("OldWater"));   // test pictures: the flat water before 2026-11-13
		return bOld;
#else
		return false;
#endif
	}
}

UMaterialInterface* JeebWaterLook::Material()
{
	if (OldWater()) return nullptr;
	if (UMaterialInstanceDynamic* M = Shared.Get()) return M;
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Water.M_Water"));
	if (!Base)
	{
		UE_LOG(LogTemp, Warning, TEXT("JEEBWATER M_Water is missing (run Tools/BuildWater.ps1): flat water colour instead"));
		return nullptr;
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
	Shared = M;   // (kept alive by the components that wear it; made again if they are all gone)
	Push();
	static bool bTicking = false;   // follow the sun four times a second (one ticker for the whole game)
	if (!bTicking)
	{
		bTicking = true;
		JeebPalette::OnChanged().AddLambda([]() { Push(); });   // (the palette's knobs or colours changed)
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { SetScatter(Shared.Get()); return true; }), 0.25f);
	}
	return M;
}

void JeebWaterLook::Apply(UPrimitiveComponent* C, int32 Slot, const FLinearColor& OldColor)
{
	if (!C) return;
	if (UMaterialInterface* M = Material())
	{
		C->SetReceivesDecals(false);   // (2026-12-08: the wet bank band's decals darken by height over the water's level; never the water itself)
		C->SetMaterial(Slot, M);
		return;
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	if (UMaterialInstanceDynamic* Mi = C->CreateDynamicMaterialInstance(Slot, Base)) Mi->SetVectorParameterValue(TEXT("Color"), OldColor);
}

void JeebWaterLook::BuildShore(AActor* Owner, TArray<UDecalComponent*>& Out)
{
	using namespace JeebWorld;
	if (!Owner || !Owner->GetWorld() || Owner->GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_ShoreWet.M_ShoreWet"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	if (!Base) { UE_LOG(LogTemp, Warning, TEXT("JEEBWATER no /Game/M_ShoreWet (run Tools/BuildWater.ps1): no wet bank band")); return; }
	// one instance for the rivers (their decals overlap 5 m at each end, faded across it: EdgeFrac), one for the lake (one big decal)
	auto MakeMid = [&](float EdgeFrac)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Owner);
		M->SetScalarParameterValue(TEXT("WaterZ"), RiverLevel);
		M->SetScalarParameterValue(TEXT("EdgeFrac"), EdgeFrac);
		ShoreMids.Add(M);
		return M;
	};
	constexpr float Step = 2500.f, Len = 3000.f;
	UMaterialInstanceDynamic* RiverMid = MakeMid((Len - Step) / Len);
	UMaterialInstanceDynamic* LakeMid = MakeMid(0.06f);
	Push();
	auto Lay = [&](const FVector2D& P, const FVector2D& Dir, float HalfAlong, float HalfAcross, UMaterialInstanceDynamic* M)
	{
		UDecalComponent* D = NewObject<UDecalComponent>(Owner);
		D->SetupAttachment(Owner->GetRootComponent());
		D->SetDecalMaterial(M);
		// (a decal projects along its own X: pitched straight down; its Y then runs across the river and its Z along it)
		D->DecalSize = FVector(320.f, HalfAcross, HalfAlong);
		D->SetWorldLocationAndRotation(FVector(P.X, P.Y, RiverLevel + 40.f), FRotator(-90.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f));
		D->SetFadeScreenSize(0.004f);
		D->RegisterComponent();
		Out.Add(D);
	};
	int32 NRiver = 0;
	float Total = 0.f;
	for (const FRiver& R : Rivers())
	{
		if (R.Pts.Num() < 2) continue;
		float Along = 0.f, Next = 0.f;
		for (int32 i = 1; i < R.Pts.Num(); ++i)
		{
			const FVector2D A = R.Pts[i - 1], B = R.Pts[i];
			const float L = FVector2D::Distance(A, B);
			while (Next <= Along + L)
			{
				const float T = L > 1.f ? (Next - Along) / L : 0.f;
				const FVector2D P = FMath::Lerp(A, B, T), Dir = (B - A).GetSafeNormal();
				const float Half = R.Halfs.IsValidIndex(i) ? R.Halfs[i] : R.HalfWidth;
				Lay(P, Dir, 0.5f * Len, Half + 1000.f, RiverMid);
				++NRiver;
				Next += Step;
			}
			Along += L;
		}
		Total += Along;
	}
	const FBox2D LB = Lake().Box;
	if (LB.bIsValid)
	{
		const FVector2D C = LB.GetCenter(), E = LB.GetExtent();
		Lay(C, FVector2D(1.f, 0.f), E.X + 1500.f, E.Y + 1500.f, LakeMid);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBWATER wet bank band: %d decals down %.1f km of river, %s over the lake"), NRiver, Total / 100000.f, LB.bIsValid ? TEXT("one") : TEXT("none"));
}
