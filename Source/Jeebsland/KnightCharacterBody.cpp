#include "KnightCharacter.h"
#include "JeebProps.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"
#include "KnightShieldRest.h"
#include "Messages.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "EnhancedInputComponent.h"
#include "SkillComponent.h"
#include "ResourceNode.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Terrain.h"
#include "GrassField.h"
#include "Canopy.h"
#include "Pig.h"
#include "Inventory.h"
#include "Npc.h"
#include "Horse.h"
#include "Cottage.h"
#include "Loot.h"
#include "Pond.h"
#include "HealthComponent.h"
#include "Projectile.h"
#include "Combat.h"
#include "WeaponDesign.h"
#include "ProceduralMeshComponent.h"
#include "KnightAnimator.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Where things sit on his back, in the chest bone's frame (UpperPivot: X forward, Y his right, Z up; measured on film)
static constexpr float CapePinX = -19.f, CapePinZ = 12.f;   // the cape's top row
static constexpr float CapeWaist = 40.f;   // how far down the cloth his waist is
static constexpr float CapeBackX = -24.f, CapeStowZ = -30.f;   // the cape never comes nearer than this; above CapeStowZ it clears the shield on his back
static constexpr float StowBackX = -27.f, StowZ = 8.f;      // a stowed weapon
static constexpr float ShieldBackX = -14.f, ShieldBackZ = -4.f;   // a stowed shield

// ---------------- The knight's body parts ----------------
void AKnightCharacter::BuildKnight()
{
	Anim = MakeShared<FKnightAnimator>(bIsTroll);
	if (bIsWizard) Anim->SetWizard();   // (the wizard: the knight's animator and bones as they are, his own body drawn on them, KnightAnimatorWizard.cpp)
	//   // (the troll: the same animator with the troll's bones, KnightAnimatorTroll.cpp)
	if (!IsNetMode(NM_DedicatedServer)) Anim->MakeMesh(this, GetRootComponent());
	else if (bIsTroll) Anim->MakeTrollRig();   // (2026-12-10: no mesh, but his drawn joints: the server's club and hit boxes are where players see them)
	// The only parts still modelled in code: the shield (arrows stick in its parts, so the server has them too). The pose places them.
	TArray<KnightDesign::FDef> Defs;
	KnightDesign::Build(Defs);
	for (const KnightDesign::FDef& D : Defs)
	{
		if (D.Slot != KnightDesign::SlotShield || D.Mesh.V.Num() == 0) continue;
		FArmorPart P;
		P.Comp = MakeMeshComp(GetRootComponent(), D.Pivot, D.Mesh);
		P.Slot = D.Slot; P.Role = D.Role; P.MinTier = D.MinTier; P.MaxTier = D.MaxTier;
		P.Fixed = D.Fixed; P.bFixedMetal = D.bFixedMetal; P.Shade = D.Shade; P.bBare = D.bBare;
		P.Style = D.Style; P.bFixedColor = D.bFixedColor;
		if (D.Role == EArmorRole::Plate) P.Model = JeebProps::AddShieldModel(this, P.Comp, D.Style, 0);   // (the library model of the style, 2026-11-16)
		ArmorParts.Add(P);
	}
	// With its style's model there, that style's code-built parts no longer draw (they stay for the arrows)
	for (FArmorPart& P : ArmorParts)
		for (const FArmorPart& Q : ArmorParts)
			if (Q.Model && Q.Slot == P.Slot && Q.Style == P.Style && P.Comp) { P.Comp->SetHiddenInGame(true); break; }
}

UProceduralMeshComponent* AKnightCharacter::MakeMeshComp(USceneComponent* Attach, int32 PivotId, const KM::FMD& InMd)
{
	KM::FMD Shrunk;   // the feet are drawn smaller (KnightDesign::FootScale)
	if (KnightDesign::IsFootPivot(PivotId)) { Shrunk = InMd; for (FVector& P : Shrunk.V) P = KnightDesign::FootVertex(PivotId, P); }
	const KM::FMD& Md = KnightDesign::IsFootPivot(PivotId) ? Shrunk : InMd;
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this);
	C->SetupAttachment(Attach);
	// The shape is modelled around the knight's centre; move it back so it sits right on its pivot
	C->SetRelativeLocation(-KnightDesign::PivotPos(PivotId));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->RegisterComponent();

	TArray<FVector> Normals;
	KM::ComputeNormals(Md, Normals);
	TArray<int32> Tris;
	Tris.Reserve(Md.I.Num() * 2);
	for (int32 t = 0; t + 2 < Md.I.Num(); t += 3)
	{
		// Both windings, so the outside shows whichever way the engine treats as front
		Tris.Add(Md.I[t]); Tris.Add(Md.I[t + 1]); Tris.Add(Md.I[t + 2]);
		Tris.Add(Md.I[t]); Tris.Add(Md.I[t + 2]); Tris.Add(Md.I[t + 1]);
	}
	TArray<FVector2D> UV;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	C->CreateMeshSection_LinearColor(0, Md.V, Tris, Normals, UV, Colors, Tangents, false);
	return C;
}

// Where cape point i of the top row is pinned: across the back of the shoulders, curving round them a little
FVector AKnightCharacter::CapePin(int32 i) const
{
	const float Y = FMath::Lerp(-16.f, 16.f, float(i) / (CapeNX - 1));
	// across the tops of the shoulders, behind the collar (UpperPivot: the chest bone)
	return UpperPivot->GetComponentTransform().TransformPosition(FVector(CapePinX + 0.012f * Y * Y, Y, CapePinZ));
}

// A little cloth simulation (Verlet points held together by distance links): pinned at the shoulders, pulled down by
// gravity, slowed by the air, pushed back and lifted by the wind of running, and kept off the knight's back.
void AKnightCharacter::TickCape(float Dt)
{
	if (!CapeCloth || !UpperPivot || !CapeCloth->IsVisible()) { bCapeInit = false; return; }
	const int32 N = CapeNX * CapeNY;
	const float Length = 68.f, WTop = 36.f, WBot = 56.f;   // from the shoulders to the upper thigh
	const float DV = Length / (CapeNY - 1);
	auto Idx = [](int32 i, int32 j) { return j * CapeNX + i; };
	const FTransform Up = UpperPivot->GetComponentTransform();
	const FVector Back = -Up.GetUnitAxis(EAxis::X);
	// A sudden jump (appearing in the world, waking up after a fall, any teleport) starts the cloth again hanging straight,
	// instead of it being yanked across the gap and flipping over his head
	if (bCapeInit && bCapeRootSet && FVector::Dist(UpperPivot->GetComponentLocation(), CapeRootPrev) > 80.f) bCapeInit = false;
	// (the same for being set facing another way in one frame: no real turn is that fast, and the cloth would crumple into a rag)
	if (bCapeInit && FMath::Abs(FMath::FindDeltaAngleDegrees(CapeActorYawPrev, float(GetActorRotation().Yaw))) > 50.f) bCapeInit = false;
	CapeActorYawPrev = GetActorRotation().Yaw;

	if (!bCapeInit || CapeP.Num() != N)
	{
		CapeP.SetNum(N); CapePrev.SetNum(N);
		for (int32 j = 0; j < CapeNY; ++j)
			for (int32 i = 0; i < CapeNX; ++i)
			{
				const FVector P = CapePin(i) - FVector(0.f, 0.f, j * DV) + Back * (j * 0.8f);
				CapeP[Idx(i, j)] = P; CapePrev[Idx(i, j)] = P;
			}
		bCapeInit = true;
		bCapeRootSet = false;
		CapeAccum = 0.f;
		CapeYawPrev = Up.Rotator().Yaw;
	}

	// Wind of moving: streams the cape back and lifts it when running, with a ripple running down it
	const FVector Vel = GetVelocity();
	const float Speed = FVector(Vel.X, Vel.Y, 0.f).Size();
	const FVector Fwd = GetActorForwardVector();
	const FVector Side = GetActorRightVector();
	CapeTime += Dt;

	constexpr float H = 1.f / 90.f;   // fixed small steps, so it behaves the same at any frame rate
	CapeAccum = FMath::Min(CapeAccum + Dt, 8.f * H);
	// The cloth is carried up and down with most of the body's own rise and fall (a jump, a landing, and since 2026-10-30
	// the bounce of every running step, which used to jerk it several times a second), so it only has to swing with what
	// is left: no sudden stretching and snapping back
	{
		const FVector Root = UpperPivot->GetComponentLocation();
		if (bCapeRootSet)
		{
			// (up and down, and along the ground only what the pose does: running still trails it behind, but lunging, leaning or dropping into a move no longer flings it)
			const FVector RelMove = Root - GetActorLocation() - CapeRelPrev;
			const FVector Carry(RelMove.X * 0.8f, RelMove.Y * 0.8f, (Root.Z - CapeRootPrev.Z) * 0.8f);
			for (int32 k = CapeNX; k < N; ++k) { CapeP[k] += Carry; CapePrev[k] += Carry; }
			// (2026-10-30) Turning, and the chest turning into a sword swing, carry most of the cloth round with him, so a quick
			// turn no longer leaves it behind to be flung out to the side like a board
			// (the chest's heading means little when he leans far over, and flips right round when it passes the vertical: climbing, sitting, lying down.
			// It counts for less the steeper he is, and a frame never carries the cloth far.)
			const FVector ChestFwd = Up.GetUnitAxis(EAxis::X);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(ChestFwd.Y, ChestFwd.X));
			const float Flat = FMath::Clamp((FVector2D(ChestFwd.X, ChestFwd.Y).Size() - 0.3f) / 0.4f, 0.f, 1.f);
			const float TurnBy = FMath::Clamp(FMath::FindDeltaAngleDegrees(CapeYawPrev, Yaw) * Flat, -25.f, 25.f);
			const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(0.85f * TurnBy));
			for (int32 k = CapeNX; k < N; ++k) { CapeP[k] = Root + Turn.RotateVector(CapeP[k] - Root); CapePrev[k] = Root + Turn.RotateVector(CapePrev[k] - Root); }
		}
		// (a tool's swing bends him right over and back in a moment: there the cloth goes round with the chest, or it is left standing in the air)
		if (bSwinging && bCapeRootSet)
		{
			const FQuat Follow = FQuat::Slerp(FQuat::Identity, Up.GetRotation() * CapeChestPrev.Inverse(), 0.85f);
			for (int32 k = CapeNX; k < N; ++k) { CapeP[k] = Root + Follow.RotateVector(CapeP[k] - Root); CapePrev[k] = Root + Follow.RotateVector(CapePrev[k] - Root); }
		}
		CapeChestPrev = Up.GetRotation();
		CapeRootPrev = Root; bCapeRootSet = true;
		CapeRelPrev = Root - GetActorLocation();
		CapeYawPrev = FMath::RadiansToDegrees(FMath::Atan2(Up.GetUnitAxis(EAxis::X).Y, Up.GetUnitAxis(EAxis::X).X));
	}
	auto Link = [&](int32 a, int32 b, float Rest, float Stiff)
	{
		const FVector D = CapeP[b] - CapeP[a];
		const float L = D.Size();
		if (L < 1e-3f) return;
		const FVector Fix = D * ((L - Rest) / L) * 0.5f * Stiff;
		const bool bPinA = a < CapeNX, bPinB = b < CapeNX;
		if (bPinA && bPinB) return;
		if (bPinA) CapeP[b] -= Fix * 2.f;
		else if (bPinB) CapeP[a] += Fix * 2.f;
		else { CapeP[a] += Fix; CapeP[b] -= Fix; }
	};
	// (bent over a tool, the cloth below his waist hangs down instead of going straight on along the line of his back like a board)
	const float ToolBend = bSwinging ? FMath::Clamp(-Up.GetUnitAxis(EAxis::X).Z, 0.f, 0.7f) : 0.f;
	while (CapeAccum >= H)
	{
		CapeAccum -= H;
		for (int32 j = 1; j < CapeNY; ++j)
			for (int32 i = 0; i < CapeNX; ++i)
			{
				const int32 k = Idx(i, j);
				const float Down = float(j) / (CapeNY - 1);
				// A very heavy cloth (twice the old weight): slow, low ripples, and the wind of running barely lifts it (gravity wins).
				// (2026-10-30: the ripple runs at half its old speed and grows far less with running speed, so it no longer
				// looks glitchy at a run)
				const FVector Ripple = (Side * FMath::Sin(CapeTime * 1.8f - j * 0.7f + i * 0.5f) * 0.6f + Back * FMath::Sin(CapeTime * 1.3f - j * 0.5f) * 0.4f)
				                     * (7.f + 0.07f * Speed) * Down;
				const FVector Force = FVector(0.f, 0.f, -2200.f) - Fwd * (0.4f * Speed) + FVector(0.f, 0.f, 0.06f * Speed) + Ripple;
				const FVector V = (CapeP[k] - CapePrev[k]) * 0.9f;   // more drag: it swings slowly and settles quickly
				CapePrev[k] = CapeP[k];
				CapeP[k] += V + Force * H * H;
			}
		// Keep its shape: links across, down, diagonally, and every other point down (stiffer, so it folds rather than crumples)
		for (int32 It = 0; It < 8; ++It)
		{
			for (int32 i = 0; i < CapeNX; ++i) CapeP[Idx(i, 0)] = CapePin(i);
			for (int32 j = 0; j < CapeNY; ++j)
			{
				const float W = FMath::Lerp(WTop, WBot, float(j) / (CapeNY - 1));
				const float DH = W / (CapeNX - 1);
				for (int32 i = 0; i < CapeNX; ++i)
				{
					if (i + 1 < CapeNX) Link(Idx(i, j), Idx(i + 1, j), DH, 1.f);
					if (j + 1 < CapeNY) Link(Idx(i, j), Idx(i, j + 1), DV, 1.f);
					if (i + 1 < CapeNX && j + 1 < CapeNY)
					{
						const float Diag = FMath::Sqrt(DH * DH + DV * DV);
						Link(Idx(i, j), Idx(i + 1, j + 1), Diag, 0.6f);
						Link(Idx(i + 1, j), Idx(i, j + 1), Diag, 0.6f);
					}
					if (j + 2 < CapeNY) Link(Idx(i, j), Idx(i, j + 2), 2.f * DV, 0.35f);
				}
			}
			// Never through the knight: stay behind his back and the backs of his legs
			for (int32 k = CapeNX; k < N; ++k)
			{
				FVector L = Up.InverseTransformPosition(CapeP[k]);
				float Lim = CapeBackX;   // the back of the armour, plus the cloth's 3 cm thickness
				if (bStowed && L.Z > CapeStowZ) Lim = CapeBackX - 10.5f;   // and over the shield when it is on the back (at work with a tool the shield is slung over the cape instead)
				// and never far out to the side: at most a hand's width past the cloth's own edge (it hung out like a board)
				const float Edge = 0.5f * FMath::Lerp(WTop, WBot, float(k / CapeNX) / (CapeNY - 1)) + 12.f;
				// and it never stands up past his shoulders, however he moves: at most about 70 degrees out from hanging down his back
				const float MaxUp = CapePinZ - 0.35f * float(k / CapeNX) * DV;
				// (bent over a tool it lies along his back: there isn't time for it to fall, and it would stand out behind him like a flag)
				const float Below = FMath::Max(float(k / CapeNX) * DV - CapeWaist, 0.f);
				const float MinX = bSwinging ? Lim - 0.1f * FMath::Min(float(k / CapeNX) * DV, CapeWaist) + 0.8f * ToolBend * Below : -100000.f;
				Lim += ToolBend * Below;
				const bool bFix = L.X > Lim || L.X < MinX || FMath::Abs(L.Y) > Edge || L.Z > MaxUp;
				L.X = FMath::Clamp(L.X, MinX, Lim);
				L.Y = FMath::Clamp(L.Y, -Edge, Edge);
				L.Z = FMath::Min(L.Z, MaxUp);
				if (bFix) CapeP[k] = Up.TransformPosition(L);
			}
		}
	}

	// Draw it: positions, smooth normals facing away from the back, and two triangles per cell
	TArray<FVector> V; TArray<FVector> Nrm; TArray<FVector2D> UV;
	V.Reserve(N); Nrm.Reserve(N); UV.Reserve(N);
	for (int32 j = 0; j < CapeNY; ++j)
		for (int32 i = 0; i < CapeNX; ++i)
		{
			V.Add(CapeP[Idx(i, j)]);
			const FVector Dx = CapeP[Idx(FMath::Min(i + 1, CapeNX - 1), j)] - CapeP[Idx(FMath::Max(i - 1, 0), j)];
			const FVector Dy = CapeP[Idx(i, FMath::Min(j + 1, CapeNY - 1))] - CapeP[Idx(i, FMath::Max(j - 1, 0))];
			FVector Nm = FVector::CrossProduct(Dx, Dy).GetSafeNormal();
			if (FVector::DotProduct(Nm, Back) < 0.f) Nm = -Nm;
			// ease the shading normal from frame to frame: the folds still catch the light, but it no longer flickers as the
			// little ripples come and go
			{
				const int32 k = Idx(i, j);
				if (CapeNrmPrev.Num() != N) CapeNrmPrev.Init(Nm, N);
				Nm = FMath::Lerp(CapeNrmPrev[k], Nm, FMath::Clamp(Dt * 7.f, 0.f, 1.f)).GetSafeNormal();
				CapeNrmPrev[k] = Nm;
			}
			Nrm.Add(Nm);
			UV.Add(FVector2D(float(i) / (CapeNX - 1), float(j) / (CapeNY - 1)));
		}
	// a thick, heavy cloth: a second layer 1.6 cm inside, joined round the edges, so it never reads as a sheet of paper
	V.Reserve(2 * N); Nrm.Reserve(2 * N); UV.Reserve(2 * N);
	for (int32 k = 0; k < N; ++k) { const FVector P = V[k] - Nrm[k] * 3.0f, Nk = -Nrm[k]; const FVector2D Uk = UV[k]; V.Add(P); Nrm.Add(Nk); UV.Add(Uk); }
	if (!bCapeMeshMade)
	{
		TArray<int32> Tris;
		for (int32 j = 0; j + 1 < CapeNY; ++j)
			for (int32 i = 0; i + 1 < CapeNX; ++i)
			{
				const int32 A = Idx(i, j), B = Idx(i + 1, j), C = Idx(i, j + 1), D = Idx(i + 1, j + 1);
				Tris.Append({ A, B, D, A, D, C });
				Tris.Append({ N + A, N + D, N + B, N + A, N + C, N + D });
			}
		auto Rim = [&](int32 P, int32 Q) { Tris.Append({ P, Q, N + Q, P, N + Q, N + P }); };
		for (int32 i = 0; i + 1 < CapeNX; ++i) { Rim(Idx(i, 0), Idx(i + 1, 0)); Rim(Idx(i + 1, CapeNY - 1), Idx(i, CapeNY - 1)); }
		for (int32 j = 0; j + 1 < CapeNY; ++j) { Rim(Idx(0, j + 1), Idx(0, j)); Rim(Idx(CapeNX - 1, j), Idx(CapeNX - 1, j + 1)); }
		CapeCloth->CreateMeshSection_LinearColor(0, V, Tris, Nrm, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (CapeMid) CapeCloth->SetMaterial(0, CapeMid);
		bCapeMeshMade = true;
	}
	else
	{
		CapeCloth->UpdateMeshSection_LinearColor(0, V, Nrm, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>());
	}
}

// ---------------- What you wear and hold ----------------
namespace
{
	bool PartIsMetal(int32 Tier, EArmorRole Role)
	{
		return JeebItems::TierIsMetal(Tier) && (Role == EArmorRole::Plate || Role == EArmorRole::Trim || Role == EArmorRole::BootBody);
	}
	// The kind of gear that belongs in each knight slot
	int32 KindForSlot(int32 Slot)
	{
		switch (Slot)
		{
		case KnightDesign::SlotHelmet:    return JeebItems::K_Helmet;
		case KnightDesign::SlotBody:      return JeebItems::K_Chest;
		case KnightDesign::SlotShoulders: return JeebItems::K_Shoulders;
		case KnightDesign::SlotBoots:     return JeebItems::K_Boots;
		case KnightDesign::SlotCape:      return JeebItems::K_Cape;
		case KnightDesign::SlotGauntlets:    return JeebItems::K_Gauntlets;
		default:                          return JeebItems::K_Shield;
		}
	}
}

void AKnightCharacter::ApplyPartMaterial(FArmorPart& P, const FLinearColor& Color, bool bMetal, float Rough)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	// Metal parts use the shiny M_Metal if it exists (made once by MakeMetal.bat); otherwise plain colour
	UMaterialInterface* Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Metal.M_Metal"));
	UMaterialInterface* Mat = (bMetal && Metal) ? Metal : Base;
	if (UMaterialInstanceDynamic* M = P.Comp->CreateDynamicMaterialInstance(0, Mat))
	{
		M->SetVectorParameterValue(TEXT("Color"), Color);
		if (bMetal && Metal)
		{
			M->SetScalarParameterValue(TEXT("Metallic"), 1.0f);
			M->SetScalarParameterValue(TEXT("Roughness"), Rough);   // the tier's polish
		}
	}
}

void AKnightCharacter::ApplyArmorSlot(int32 Slot)
{
	if (!Skills) return;
	const int32 Kind = KindForSlot(Slot);
	const int32 Id = (Slot == KnightDesign::SlotShield) ? (ShieldActive() && !bIsWizard ? Skills->Worn[Kind] : 0) : Skills->Worn[Kind];
	const bool bWorn = Id != 0;
	const int32 Var = bWorn ? JeebItems::VariantOf(Id) : 0;   // tier (or cape colour)
	// The suit: each slot is one piece of it, tinted for the tier, gone when the slot is empty. Light, Classic and Heavy are the same model, they differ in the numbers (ArmourStyles.csv).
	const int32 Piece = Slot == KnightDesign::SlotHelmet ? JeebAnim::Piece_Helmet : Slot == KnightDesign::SlotBody ? JeebAnim::Piece_Chest : Slot == KnightDesign::SlotShoulders ? JeebAnim::Piece_Shoulders
		: Slot == KnightDesign::SlotGauntlets ? JeebAnim::Piece_Arms : Slot == KnightDesign::SlotBoots ? JeebAnim::Piece_Legs : -1;
	if (Piece >= 0) { if (Anim) Anim->Wear(Piece, bWorn ? Var : -1, bWorn ? JeebItems::StyleOf(Id) : 0); return; }   // (Dark Plate has its own model; the other styles are the suit's plates)
	if (Slot == KnightDesign::SlotCape)
	{
		if (CapeCloth) CapeCloth->SetVisibility(bWorn);
		if (CapeMid && bWorn) CapeMid->SetVectorParameterValue(TEXT("Color"), JeebItems::CapeColor(Var));
		return;
	}
	for (FArmorPart& P : ArmorParts)
	{
		if (P.Slot != Slot) continue;
		const bool bVisible = bWorn && Var >= P.MinTier && Var <= P.MaxTier && P.Style == JeebItems::StyleOf(Id);   // only the worn shield style
		P.Comp->SetVisibility(bVisible);
		if (P.Model) { P.Model->SetVisibility(bVisible); if (bVisible) JeebProps::TintTier(P.Model, Var); }
		if (!bVisible) continue;
		FLinearColor Color = P.Fixed;
		bool bMetal = false;
		if (!P.bFixedColor)
		{
			Color = JeebItems::Palette(Var, static_cast<int32>(P.Role));
			Color.R *= P.Shade; Color.G *= P.Shade; Color.B *= P.Shade;
			bMetal = PartIsMetal(Var, P.Role);
		}
		ApplyPartMaterial(P, Color, bMetal, JeebItems::TierRough(Var));
	}
}

void AKnightCharacter::RefreshEquipment()
{
	for (int32 Slot : { KnightDesign::SlotHelmet, KnightDesign::SlotBody, KnightDesign::SlotShoulders, KnightDesign::SlotBoots, KnightDesign::SlotGauntlets, KnightDesign::SlotCape, KnightDesign::SlotShield }) ApplyArmorSlot(Slot);
	if (bIsWizard && Anim && Skills) UpdateWizardBook();
	RebuildHeld();
}

// The wizard's off-hand item (2026-11-22, agent wizlook; owner: "change the book to be open and held upright in his left hand", "a glowing crystal ball that floats
// above his open left hand ... a wizard pipe to be another option for this slot"). Whatever he wears in the book slot (JeebItems::EWizOff, the item's style digit)
// is held out on his left palm: the animator holds the forearm out, palm up (FKnightAnimator WizHoldArm, In.bWizHold), and PlaceWizardOffHand puts the model
// on the palm every frame, square to his body: the open book lying face up on the palm, the crystal ball floating and bobbing over the palm with
// a breathing glow (M_PropGlow), the pipe with its bowl in the palm, stem up and out with a few puffs of smoke from its bowl (this machine only). Nothing here is gameplay: the server
// makes none of it. The belt book (Wiz_BookBase/Robe) shows only if the model is missing.
// Per item, in the hand's frame (cm, degrees: X forward along the forearm, Y to his right, Z up; pitch, yaw, roll; scale): jeeb.Wizard.OffHand<Book|Ball|Pipe>.
static TAutoConsoleVariable<FString> CVarOffBook(TEXT("jeeb.Wizard.OffHandBook"), TEXT("9,-1,12,0,90,0,2"), TEXT("The open spell book on the wizard's left palm: x,y,z (cm, forward along the forearm, right, up from the hand bone), pitch,yaw,roll (degrees), scale."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarOffBall(TEXT("jeeb.Wizard.OffHandBall"), TEXT("11,-1,16.5,0,0,0,1.25"), TEXT("The crystal ball over the wizard's left palm: x,y,z (cm, from the hand bone: forward along the forearm, right, up), -, -, -, scale. It bobs about this."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarOffPipe(TEXT("jeeb.Wizard.OffHandPipe"), TEXT("15,0,12.5,-40,180,0,1"), TEXT("The pipe, bowl cradled in the wizard's left palm, stem up and out: x,y,z (cm), pitch,yaw,roll (degrees), scale."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBallGlow(TEXT("jeeb.Wizard.BallGlow"), 0.9f, TEXT("The crystal ball's glow (M_PropGlow GlowStrength, brightness on screen); it breathes 25% either side of this."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBallBob(TEXT("jeeb.Wizard.BallBob"), 1.6f, TEXT("How far the crystal ball bobs up and down over the wizard's palm (cm)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarPipeSmoke(TEXT("jeeb.Wizard.PipeSmoke"), 1, TEXT("1: a few puffs of smoke rise from the wizard's pipe (this machine only); 0: none."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarSmokeVel(TEXT("jeeb.Wizard.SmokeVel"), 1, TEXT("1: the pipe's puffs carry last frame's places (motion vectors, no TSR smear); 0: the old way, for comparing."), ECVF_Default);

static const TCHAR* WizOffMesh(int32 Style)
{
	return Style == JeebItems::WO_Ball ? TEXT("/Game/Props/SM_CrystalBall.SM_CrystalBall") : Style == JeebItems::WO_Pipe ? TEXT("/Game/Props/SM_Pipe.SM_Pipe") : TEXT("/Game/Props/SM_OpenBook.SM_OpenBook");
}

void AKnightCharacter::UpdateWizardBook()
{
	const int32 Item = (bIsWizard && Skills) ? Skills->Worn[JeebItems::K_Book] : 0;
	const int32 Style = Item ? FMath::Clamp(JeebItems::StyleOf(Item), 0, JeebItems::NumWizOffStyles - 1) : -1;
	const bool bWant = Item != 0 && GetNetMode() != NM_DedicatedServer;
	if (WizardBookHeld && (!bWant || Style != WizardOffStyle))
	{
		WizardBookHeld->DestroyComponent(); WizardBookHeld = nullptr;
		if (WizardPipeSmoke) { WizardPipeSmoke->DestroyComponent(); WizardPipeSmoke = nullptr; }
	}
	if (bWant && !WizardBookHeld)
	{
		WizardOffStyle = Style;
		if (UStaticMesh* M = JeebProps::Load(WizOffMesh(Style)))
			WizardBookHeld = JeebProps::MakeStatic(this, GetRootComponent(), M);
		if (WizardBookHeld)
		{
			WizardBookHeld->SetUsingAbsoluteLocation(true); WizardBookHeld->SetUsingAbsoluteRotation(true); WizardBookHeld->SetUsingAbsoluteScale(true);
			WizardBookHeld->SetCastShadow(Style != JeebItems::WO_Ball);   // (the ball is lit from within)
			// (a material of its own, so the ball's glow can breathe; its pictures set again from the prop's own textures, which the first test pictures
			// showed missing: a grey book and a checker ball)
			const TCHAR* Prop = Style == JeebItems::WO_Ball ? TEXT("CrystalBall") : Style == JeebItems::WO_Pipe ? TEXT("Pipe") : TEXT("OpenBook");
			UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Props/MI_%s.MI_%s"), Prop, Prop));
			if (UMaterialInstanceDynamic* M = WizardBookHeld->CreateDynamicMaterialInstance(0, Base))
				for (const TCHAR* Kind : { TEXT("Base"), TEXT("MR"), TEXT("Normal") })
					if (UTexture* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Props/T_%s_%s.T_%s_%s"), Prop, Kind, Prop, Kind)))
						M->SetTextureParameterValue(*FString::Printf(TEXT("%sTex"), Kind), Tex);
			if (Style == JeebItems::WO_Pipe && CVarPipeSmoke.GetValueOnGameThread() != 0)
			{
				WizardPipeSmoke = NewObject<UInstancedStaticMeshComponent>(this);
				WizardPipeSmoke->SetupAttachment(GetRootComponent());
				WizardPipeSmoke->SetUsingAbsoluteLocation(true); WizardPipeSmoke->SetUsingAbsoluteRotation(true); WizardPipeSmoke->SetUsingAbsoluteScale(true);
				WizardPipeSmoke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				WizardPipeSmoke->SetCastShadow(false);
				WizardPipeSmoke->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
				// (pale grey wisps: the wizard's orb material, see-through and soft at the rim, in grey; M_Smoke is the poison's purple)
				UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wizard/M_PipePuff.M_PipePuff"));   // (2026-11-23: a soft puff; the guard bubble's rim-lit one stacked into a chain of rings)
				if (!Mat) Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wizard/M_WizardOrb.M_WizardOrb"));
				if (Mat)
					if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Mat, this))
					{
						M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.3f, 0.3f, 0.33f));
						M->SetScalarParameterValue(TEXT("Opacity"), Mat->GetName().Contains(TEXT("PipePuff")) ? 0.2f : 0.8f);
						WizardPipeSmoke->SetMaterial(0, M);
					}
				WizardPipeSmoke->RegisterComponent();
				WizardPipeSmoke->SetWorldTransform(FTransform::Identity);
				for (int32 i = 0; i < 9; ++i) WizardPipeSmoke->AddInstance(FTransform(FVector::ZeroVector), true);
				WizardPipeSmoke->SetHasPerInstancePrevTransforms(true);   // (motion vectors: PlaceWizardOffHand)
			}
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBWIZARD held %s %s"), JeebItems::WizOffName(Style), WizardBookHeld ? TEXT("made") : TEXT("MISSING (/Game/Props: Tools/BuildProps.ps1 OpenBook CrystalBall Pipe)"));
	}
	if (Anim) Anim->SetWizardBook(bWant && !WizardBookHeld);
}

// Every frame (PlaceGear): the off-hand model on his palm, in the hand's frame (the forearm's line, made level, and his up)
void AKnightCharacter::PlaceWizardOffHand()
{
	if (!WizardBookHeld || !Anim) return;
	const FVector Hand = Anim->BoneAt(JeebAnim::LHand), Fore = Anim->BoneAt(JeebAnim::LFore);
	FVector Fwd = (Hand - Fore).GetSafeNormal2D();
	if (Fwd.IsNearlyZero()) Fwd = GetActorForwardVector();
	const FQuat Frame = FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat();
	TArray<FString> P;
	(WizardOffStyle == JeebItems::WO_Ball ? CVarOffBall : WizardOffStyle == JeebItems::WO_Pipe ? CVarOffPipe : CVarOffBook).GetValueOnGameThread().Replace(TEXT("_"), TEXT(",")).ParseIntoArray(P, TEXT(","));   // ("_" also separates, for -ExecCmds, which splits on commas)
	float V[7] = { 0, 0, 0, 0, 0, 0, 1 };
	for (int32 i = 0; i < FMath::Min(P.Num(), 7); ++i) V[i] = FCString::Atof(*P[i]);
	const float T = GetWorld()->GetTimeSeconds();
	FVector At(V[0], V[1], V[2]);
	FRotator R(V[3], V[4], V[5]);
	if (WizardOffStyle == JeebItems::WO_Ball)
	{
		At.Z += CVarBallBob.GetValueOnGameThread() * FMath::Sin(T * 2.1f);   // (floating: a slow bob and a slow turn)
		R = FRotator(0.f, FMath::Fmod(T * 25.f, 360.f), 0.f);
		const float Glow = FMath::Max(0.f, CVarBallGlow.GetValueOnGameThread()) * (1.f + 0.25f * FMath::Sin(T * 2.7f));
		for (int32 i = 0; i < WizardBookHeld->GetNumMaterials(); ++i)
			if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(WizardBookHeld->GetMaterial(i))) M->SetScalarParameterValue(TEXT("GlowStrength"), Glow);
	}
	const FTransform Xf(Frame * R.Quaternion(), Hand + Frame.RotateVector(At), FVector(FMath::Max(V[6], 0.05f)));
	const FTransform PrevXf = WizardBookHeld->GetComponentTransform();   // (last frame's place, for the smoke's motion vectors)
	WizardBookHeld->SetWorldTransform(Xf);
	if (WizardPipeSmoke)   // (the bowl's mouth: the pipe's +X end, up; each puff rises, swells and drifts back over 2.4 s)
	{
		// (2026-11-23, owner: "the pipe bubbles are smearing") each puff carries last frame's place too (SetHasPerInstancePrevTransforms, as the leaves, bats
		// and fireflies): without it TSR has no motion vector for them and keeps older copies. jeeb.Wizard.SmokeVel 0 is the old way, for comparing.)
		const int32 N = WizardPipeSmoke->GetInstanceCount();
		const float Dt = FMath::Max(GetWorld()->GetDeltaSeconds(), 0.0001f);
		auto Puff = [&](int32 i, float Tm, const FTransform& Hold, float& U)
		{
			const FVector Bowl = Hold.TransformPosition(FVector(11.f, 0.f, 5.f));
			U = FMath::Fmod(Tm / 2.4f + float(i) / N, 1.f);
			const FVector Pos = Bowl + FVector(0.f, 0.f, U * 28.f) - Fwd * (U * U * 10.f) + FVector(FMath::Sin(Tm * 1.3f + i) * 2.f * U, FMath::Cos(Tm * 1.1f + i) * 2.f * U, 0.f);
			const float S = (0.015f + 0.06f * U) * (U < 0.85f ? 1.f : (1.f - U) / 0.15f);
			return FTransform(FQuat::Identity, Pos, FVector(FMath::Max(S, 0.001f)));
		};
		if (CVarSmokeVel.GetValueOnGameThread() != 0)
		{
			TArray<FTransform> Now, Prev; Now.SetNum(N); Prev.SetNum(N);
			for (int32 i = 0; i < N; ++i)
			{
				float U1 = 0.f, U0 = 0.f;
				Now[i] = Puff(i, T, Xf, U1);
				Prev[i] = Puff(i, T - Dt, PrevXf, U0);
				if (U0 > U1) Prev[i] = Now[i];   // (a puff that began again this frame did not travel from the end)
			}
			WizardPipeSmoke->BatchUpdateInstancesTransforms(0, Now, Prev, true, false, true);
		}
		else
			for (int32 i = 0; i < N; ++i) { float U = 0.f; WizardPipeSmoke->UpdateInstanceTransform(i, Puff(i, T, Xf, U), true, i == N - 1, false); }
	}
}

// The worn amulet (2026-11-12, owner: a gold chain round the knight's neck): the chain lies round the base of his neck, over the collar, and drops in a V
// to the pendant on his chest (Meshy's models, JeebProps::AmuletMesh). In the chest bone's frame (UpperPivot: X forward, Y his right, Z up), measured from
// his neck bone; rebuilt only when the amulet changes. The first amulet among the three misc slots is the one shown.
static float ChainBackX = -7.5f, ChainSideY = 10.5f, ChainUp = 3.f;    // round the neck: behind it, either side, how far above the neck bone
static float ChainFrontX = 21.f, ChainDrop = 6.f;                      // where the pendant hangs: in front of the neck bone (on the chest plate), and below it
static float ChainBareIn = 5.f;                                          // with no chest plate it lies this much nearer, on the mail
static float PendantPitch = 8.f;                                         // the pendant leans out at the bottom, lying on the chest plate
static float PendantScale = 3.9f;   // (2026-11-21, owner: three times larger: the models are 6 cm tall, so 23 cm now)
static float ChainScale = 3.f;       // (the links too, and the chain spacing with them)
// (2026-11-22, owner: "make the chain go all the way around the knight's neck ... it cuts off near the collar bone and sinks into the armor".) The back
// half and the sides lie wider and higher, on top of the collar: with a chest plate these, bare (on the mail) the B numbers. The pendant stays where it was.
static float ChainPlateSide = 13.f, ChainPlateBack = -11.f, ChainPlateUp = 8.f;
static float ChainBareSide = 13.5f, ChainBareBack = -12.5f, ChainBareUp = 6.5f;
// (2026-12-09, owner: "The amulets go through the wizard's beard, can you have it sit lower on him?") On the wizard the pendant hangs below his
// beard's tip, on the robe's front, and the chain runs down under the beard (inside it, where nothing shows) instead of across its front:
// jeeb.Wizard.AmuletAt = <pendant ahead of the neck bone>,<pendant below it>,<pendant scale> (cm, cm, x); the knight and the troll are unchanged.
static TAutoConsoleVariable<FString> CVarWizAmulet(TEXT("jeeb.Wizard.AmuletAt"), TEXT("19,30,3.4"), TEXT("The wizard's amulet: the pendant this far ahead of his neck bone and this far below it (cm, in his chest's frame), and its scale (the knight's is 3.9). Wizard only."), ECVF_Default);
void AKnightCharacter::UpdateAmulet()
{
	if (!Skills || !UpperPivot || !Anim.IsValid() || GetNetMode() == NM_DedicatedServer) return;
	int32 Id = 0;
	for (int32 C : { Skills->Worn[JeebItems::K_Amulet], Skills->Worn[JeebItems::K_Ring], Skills->RingB })
		if (C != 0 && JeebItems::KindOf(C) == JeebItems::K_Amulet && C != JeebHorse::SaddleId()) { Id = C; break; }   // (the saddle is carried, not hung round the neck)
	const bool bPlate = Anim->WornTier(JeebAnim::Piece_Chest) >= 0;
	TArray<FString> WizAt;
	if (bIsWizard) CVarWizAmulet.GetValueOnGameThread().ParseIntoArray(WizAt, TEXT(","));
	const bool bWizAt = WizAt.Num() == 3;
	const int32 Shown = (Id * 2 + (bPlate ? 1 : 0)) ^ (bWizAt ? int32(GetTypeHash(CVarWizAmulet.GetValueOnGameThread())) & 0x7ffffff0 : 0);   // (rebuilt when the chest plate comes on or off too, or the wizard's numbers change)
	if (Shown == AmuletShownId) return;
	AmuletShownId = Shown;
	for (USceneComponent* C : AmuletParts) if (C) C->DestroyComponent();
	AmuletParts.Reset();
	if (Id == 0) return;
	UStaticMesh* Pendant = JeebProps::AmuletMesh(JeebItems::VariantOf(Id));
	if (!Pendant) return;
	const FVector N = UpperPivot->GetComponentTransform().InverseTransformPosition(Anim->BoneWorld(JeebAnim::Neck).GetLocation());
#if !UE_BUILD_SHIPPING
	{   // (test pictures: -AmuletTune=<front>_<drop>_<up>_<side>_<back>_<pitch>_<scale> tries other numbers without a build: cm and degrees in tenths, the scale in hundredths, since the command line stops at a dot)
		FString T; TArray<FString> V;
		if (FParse::Value(FCommandLine::Get(), TEXT("AmuletTune="), T) && T.ParseIntoArray(V, TEXT("_")) == 7)
		{
			ChainFrontX = FCString::Atof(*V[0]) / 10.f; ChainDrop = FCString::Atof(*V[1]) / 10.f; ChainUp = FCString::Atof(*V[2]) / 10.f; ChainSideY = FCString::Atof(*V[3]) / 10.f;
			ChainBackX = FCString::Atof(*V[4]) / 10.f; PendantPitch = FCString::Atof(*V[5]) / 10.f; PendantScale = FCString::Atof(*V[6]) / 100.f;
		}
		// (-AmuletRound=<plate side>_<plate back>_<plate up>_<bare side>_<bare back>_<bare up>, cm in tenths: the back half's ring)
		if (FParse::Value(FCommandLine::Get(), TEXT("AmuletRound="), T) && T.ParseIntoArray(V, TEXT("_")) == 6)
		{
			ChainPlateSide = FCString::Atof(*V[0]) / 10.f; ChainPlateBack = FCString::Atof(*V[1]) / 10.f; ChainPlateUp = FCString::Atof(*V[2]) / 10.f;
			ChainBareSide = FCString::Atof(*V[3]) / 10.f; ChainBareBack = FCString::Atof(*V[4]) / 10.f; ChainBareUp = FCString::Atof(*V[5]) / 10.f;
		}
	}
#endif
	const float SideY = bPlate ? ChainPlateSide : ChainBareSide, BackX = bPlate ? ChainPlateBack : ChainBareBack, RoundUp = bPlate ? ChainPlateUp : ChainBareUp;
	// the wizard: his own pendant spot and size (the beard), for the rest of this build only; the robe is a chest piece, so he takes the plate's ring
	const float KFront = ChainFrontX, KDrop = ChainDrop, KScale = PendantScale;
	if (bWizAt) { ChainFrontX = FCString::Atof(*WizAt[0]); ChainDrop = FCString::Atof(*WizAt[1]); PendantScale = FCString::Atof(*WizAt[2]); }
	ON_SCOPE_EXIT { ChainFrontX = KFront; ChainDrop = KDrop; PendantScale = KScale; };
	UE_LOG(LogTemp, Log, TEXT("JEEBAMULET id %d variant %d neck in the chest frame (%.1f, %.1f, %.1f), pendant at (%.1f, %.1f, %.1f); chest in the world %s"), Id, JeebItems::VariantOf(Id), N.X, N.Y, N.Z, N.X + ChainFrontX, 0.f, N.Z + ChainUp - ChainDrop, *UpperPivot->GetComponentLocation().ToString());
	// the chain's line, all the way round from the pendant (a = 0) and back
	auto At = [&](float A)
	{
		const float C = FMath::Cos(A), S = FMath::Sin(A);
		if (C <= 0.f) return FVector(N.X - C * BackX, SideY * S, N.Z + RoundUp);
		const float U = FMath::Pow(C, 1.6f);   // (the pendant, at C = 1, hangs where it always did: ChainUp - ChainDrop under the neck bone's height)
		return FVector(N.X + (ChainFrontX - (bPlate ? 0.f : ChainBareIn)) * FMath::Sin(C * HALF_PI), SideY * S, N.Z + RoundUp - (ChainDrop + RoundUp - ChainUp) * U);
	};
	TArray<FVector> Line;
	for (int32 i = 0; i <= 240; ++i) Line.Add(At(-PI + 2.f * PI * i / 240.f));
	// links every 1.1 cm along it, each turned a quarter from the last
	KM::FMD Link;
	KM::Torus(Link, 0.42 * ChainScale, 0.12 * ChainScale, 10, 5, 1.45, 1.0, KM::Xf(FVector::ZeroVector));
	KM::FMD Md;
	float Walk = 0.f, NextAt = 0.f; int32 k = 0;
	for (int32 i = 1; i < Line.Num(); ++i)
	{
		const FVector D = Line[i] - Line[i - 1];
		const float Len = D.Size();
		while (NextAt <= Walk + Len && Len > KINDA_SMALL_NUMBER)
		{
			const FVector P = Line[i - 1] + D * ((NextAt - Walk) / Len);
			const FVector Out = FVector(P.X - N.X, P.Y, 0.f).GetSafeNormal(KINDA_SMALL_NUMBER, FVector::ForwardVector);
			const FQuat Q = FRotationMatrix::MakeFromXZ(D / Len, (k & 1) ? FVector::CrossProduct(D / Len, Out) : Out).ToQuat();
			const int32 Base = Md.V.Num();
			for (const FVector& V : Link.V) Md.V.Add(P + Q.RotateVector(V));
			for (int32 Ix : Link.I) Md.I.Add(Base + Ix);
			NextAt += 1.1f * ChainScale; ++k;
		}
		Walk += Len;
	}
	UProceduralMeshComponent* Chain = NewObject<UProceduralMeshComponent>(this);
	Chain->SetupAttachment(UpperPivot);
	Chain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chain->SetCastShadow(false);
	Chain->RegisterComponent();
	TArray<FVector> Normals;
	KM::ComputeNormals(Md, Normals);
	TArray<int32> Tris;   // (both windings, as MakeMeshComp: the outside shows whichever way the engine treats as front)
	for (int32 t = 0; t + 2 < Md.I.Num(); t += 3) Tris.Append({ Md.I[t], Md.I[t + 1], Md.I[t + 2], Md.I[t], Md.I[t + 2], Md.I[t + 1] });
	Chain->CreateMeshSection_LinearColor(0, Md.V, Tris, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
	UMaterialInterface* Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Metal.M_Metal"));
	if (UMaterialInstanceDynamic* M = Chain->CreateDynamicMaterialInstance(0, Metal ? Metal : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"))))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.72f, 0.22f));
		M->SetScalarParameterValue(TEXT("Metallic"), 1.f);
		M->SetScalarParameterValue(TEXT("Roughness"), 0.3f);
	}
	AmuletParts.Add(Chain);
	if (UStaticMeshComponent* P = JeebProps::MakeStatic(this, UpperPivot, Pendant))
	{
		P->SetRelativeLocationAndRotation(At(0.f) + FVector(0.4f, 0.f, 0.3f), FRotator(PendantPitch, 0.f, 0.f));   // (the bail on the chain's lowest link)
		P->SetCastShadow(false);
		P->SetRelativeScale3D(FVector(PendantScale));
		AmuletParts.Add(P);
	}
}

// The worn rings (2026-11-21, owner: "make sure the rings can be seen on the fingers"; they were never drawn since the old knight went): a band with its stone on
// the back of a finger, on the hand bone's own frame (the gauntlet's fingers move with it; a fist turns them only a little), the first on his right hand, the second
// on the left, a third beside the first. Every hand, open or fist, in every armour style and bare.
static float RingFistAlong = 8.8f, RingFistPalm = -0.5f, RingFistPalmR = 1.2f;   // (the sword fist is a thicker block than the shield fist: its band sits half sunk so it shows as an arch)   // (the closed hand's place, see UpdateRings)
static float RingAlong = 9.5f, RingPalm = 0.f, RingAcross = 0.f, RingRad = 2.9f, RingThick = 0.8f;  // along the fingers from the wrist bone, off the hand's middle toward the palm, across the hand (cm); the band's radius and tube
void AKnightCharacter::UpdateRings()
{
	if (!Skills || !Anim.IsValid() || GetNetMode() == NM_DedicatedServer) return;
	TArray<int32> Rings;
	for (int32 C : { Skills->Worn[JeebItems::K_Ring], Skills->RingB, Skills->Worn[JeebItems::K_Amulet] })
		if (C != 0 && JeebItems::KindOf(C) == JeebItems::K_Ring) Rings.Add(C);
	int32 Key = 0; for (int32 R : Rings) Key = Key * 31 + R;
	if (Key != RingShownKey)
	{
		RingShownKey = Key;
		for (USceneComponent* C : RingParts) if (C) C->DestroyComponent();
		RingParts.Reset(); RingSlots.Reset();
#if !UE_BUILD_SHIPPING
		{   // (test pictures: -RingTune=<along>_<palm>_<across>_<radius>_<tube>, cm in tenths)
			FString T; TArray<FString> V;
			if (FParse::Value(FCommandLine::Get(), TEXT("RingTune="), T) && T.ParseIntoArray(V, TEXT("_")) == 5)
			{ RingAlong = FCString::Atof(*V[0]) / 10.f; RingPalm = FCString::Atof(*V[1]) / 10.f; RingAcross = FCString::Atof(*V[2]) / 10.f; RingRad = FCString::Atof(*V[3]) / 10.f; RingThick = FCString::Atof(*V[4]) / 10.f; }
		}
		FString TF; TArray<FString> VF; if (FParse::Value(FCommandLine::Get(), TEXT("RingFist="), TF) && TF.ParseIntoArray(VF, TEXT("_")) == 2) { RingFistAlong = FCString::Atof(*VF[0]) / 10.f; RingFistPalm = RingFistPalmR = FCString::Atof(*VF[1]) / 10.f; }
#endif
		UMaterialInterface* Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Metal.M_Metal"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		for (int32 h = 0; h < 2; ++h)
			if (!RingHand[h])
			{
				USceneComponent* G = NewObject<USceneComponent>(this);
				G->SetupAttachment(GetRootComponent());
				G->RegisterComponent();
				RingHand[h] = G;
			}
		auto Proc = [&](USceneComponent* Parent, const KM::FMD& Md, const FLinearColor& Col, float Rough)
		{
			UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this);
			P->SetupAttachment(Parent);
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			P->SetCastShadow(false);
			P->RegisterComponent();
			TArray<FVector> Normals; KM::ComputeNormals(Md, Normals);
			TArray<int32> Tris;
			for (int32 t = 0; t + 2 < Md.I.Num(); t += 3) Tris.Append({ Md.I[t], Md.I[t + 1], Md.I[t + 2], Md.I[t], Md.I[t + 2], Md.I[t + 1] });
			P->CreateMeshSection_LinearColor(0, Md.V, Tris, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			if (UMaterialInstanceDynamic* M = P->CreateDynamicMaterialInstance(0, Metal ? Metal : Base))
			{
				M->SetVectorParameterValue(TEXT("Color"), Col);
				M->SetScalarParameterValue(TEXT("Metallic"), 1.f);
				M->SetScalarParameterValue(TEXT("Roughness"), Rough);
			}
			RingParts.Add(P);
			return P;
		};
		for (int32 i = 0; i < Rings.Num() && i < 3; ++i)
		{
			const int32 Side = (i == 1) ? 1 : 0;
			FVector A, N;
			if (!Anim->HandFrame(Side, A, N)) { RingShownKey = -1; return; }
			const FVector Cx = FVector::CrossProduct(A, N).GetSafeNormal() * (Side == 0 ? 1.f : -1.f);   // (across the hand, the same way on each: a third ring goes beside the first)
			const int32 Var = JeebItems::VariantOf(Rings[i]);
			const JeebItems::FAccessoryRow& Row = JeebItems::AccessoryRow(JeebItems::K_Ring, Var);
			const float Across = RingAcross + (i == 2 ? 2.4f : 0.f);
			KM::FMD Band, Stone;
			KM::Torus(Band, RingRad, RingThick, 16, 8, 1.f, 1.f, KM::Xf(FVector::ZeroVector));
			KM::Ellipsoid(Stone, RingThick * 2.0, RingThick * 1.7, RingThick * 1.5, 1.f, 1.f, 10, 7, KM::Xf(FVector(RingRad + RingThick * 1.1, 0.f, 0.f)));
			UProceduralMeshComponent* B = Proc(RingHand[Side], Band, Row.Band, 0.3f);
			UProceduralMeshComponent* S = Proc(RingHand[Side], Stone, Row.Gem, 0.1f);
			FRingSlot Slot; Slot.Band = B; Slot.Stone = S; Slot.Side = Side; Slot.Across = Across; RingSlots.Add(Slot);
#if !UE_BUILD_SHIPPING
			if (i == 0 && FParse::Param(FCommandLine::Get(), TEXT("RingSpray")))   // (test pictures: a row of bands along the right hand, hue by place, to see where the fingers are)
				for (int32 k = -4; k <= 3; ++k)
				{
					KM::FMD B2, S2;
					KM::Torus(B2, RingRad, RingThick, 16, 8, 1.f, 1.f, KM::Xf(FVector::ZeroVector));
					KM::Ellipsoid(S2, RingThick * 2.0, RingThick * 1.7, RingThick * 1.5, 1.f, 1.f, 10, 7, KM::Xf(FVector(RingRad + RingThick * 1.1, 0.f, 0.f)));
					UProceduralMeshComponent* Bb = Proc(RingHand[Side], B2, Row.Band, 0.3f);
					UProceduralMeshComponent* Sb = Proc(RingHand[Side], S2, FLinearColor::MakeFromHSV8(uint8((k + 4) * 32), 255, 255), 0.1f);
					FRingSlot Sl; Sl.Band = Bb; Sl.Stone = Sb; Sl.Side = Side; Sl.Across = Across; Sl.AlongAdd = float(k); RingSlots.Add(Sl);
				}
#endif
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBRING %d rings drawn"), Rings.Num());
	}
	// (2026-11-22, owner: rings show on bare hands only; under gauntlets they're just the slot and its bonuses, as in RuneScape)
	const bool bGloved = Skills->Worn[JeebItems::K_Gauntlets] != 0;
	for (USceneComponent* C : RingParts) if (C && C->IsVisible() == bGloved) C->SetVisibility(!bGloved);
	if (bGloved) return;
	for (const FRingSlot& Slot : RingSlots)
	{
		FVector A, N;
		if (!Slot.Band.IsValid() || !Anim->HandFrame(Slot.Side, A, N)) continue;
		// The open hand: the band round a finger, along the hand's line. The fist (the fingers wrap round the grip line, 12.5 cm along and 6 toward the palm,
		// 2.8 cm out; the gauntlet's own bend moves the hand 2.8 toward the palm): the band sits on the outside of the wrap where the finger leaves the knuckle,
		// its axis the finger's way there. Blended by how closed the hand is.
		const float W = Anim->FistAmount(Slot.Side);
		const FVector Cx = FVector::CrossProduct(A, N).GetSafeNormal() * (Slot.Side == 0 ? 1.f : -1.f);
		const FVector U = -N;   // (measured on pictures 2026-11-22: the closed gauntlet's knuckles lie on the hand's own line, so the band keeps the open hand's turn)
		const FVector T = A;
		const FVector POpen = A * (RingAlong + Slot.AlongAdd) + N * RingPalm, PFist = A * (RingFistAlong + Slot.AlongAdd) + N * (Slot.Side == 0 ? RingFistPalmR : RingFistPalm);
		const FVector Axis = FMath::Lerp(A, T, W).GetSafeNormal(), Out = FMath::Lerp(-N, U, W).GetSafeNormal();
		const FQuat Q = FRotationMatrix::MakeFromZX(Axis, Out).ToQuat();
		const FVector Pos = FMath::Lerp(POpen, PFist, W) + Cx * Slot.Across;
		Slot.Band->SetRelativeLocationAndRotation(Pos, Q);
		Slot.Stone->SetRelativeLocationAndRotation(Pos, Q);
	}
	if (Rings.Num() > 0)
	{
		RingHand[0]->SetWorldTransform(Anim->BoneWorld(JeebAnim::RHand));
		RingHand[1]->SetWorldTransform(Anim->BoneWorld(JeebAnim::LHand));
	}
}

// Where a model built around its grip, working end along -Z, sits on WristR: exactly as the code-built weapons are placed (KM::RotateEuler's order: X, then Y, then Z)
static FTransform FistPlace()
{
	const FVector E = KM::DownTo(KnightDesign::BladeDir(1));
	const FQuat Q = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(E.Z)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(E.Y)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(E.X));
	return FTransform(Q, KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR));
}


void AKnightCharacter::RebuildHeld()
{
	for (UProceduralMeshComponent* C : HeldComps)
	{
		if (C) C->DestroyComponent();
	}
	HeldComps.Reset();
	for (UStaticMeshComponent* C : HeldStatics) if (C) C->DestroyComponent();
	HeldStatics.Reset();
	if (BowHold) { BowHold->DestroyComponent(); BowHold = nullptr; }
	BowString = nullptr;
	if (!Skills) return;
	const int32 Id = Skills->SelectedItem();
	if (!JeebItems::IsGear(Id)) return;
	const int32 K = JeebItems::KindOf(Id), T = JeebItems::VariantOf(Id);
	if (!JeebItems::IsWeaponKind(K)) return;

	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	UMaterialInterface* Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Metal.M_Metal"));

	auto Make = [&](USceneComponent* Attach, int32 PivotId, const KM::FXf& Place)
	{
		TArray<WeaponDesign::FWPart> Parts;
		WeaponDesign::Build(K, Parts, Place);
		for (const WeaponDesign::FWPart& WP : Parts)
		{
			if (WP.Mesh.V.Num() == 0) continue;
			UProceduralMeshComponent* C = MakeMeshComp(Attach, PivotId, WP.Mesh);
			HeldComps.Add(C);
			FLinearColor Color;
			bool bMetal = false;
			if (WP.bFixed)
			{
				Color = WP.Fixed;
				Color.R *= WP.Glow; Color.G *= WP.Glow; Color.B *= WP.Glow;
			}
			else
			{
				Color = JeebItems::Palette(T, WP.Role);
				bMetal = PartIsMetal(T, static_cast<EArmorRole>(WP.Role));
			}
			UMaterialInterface* Mat = (bMetal && Metal) ? Metal : Base;
			if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0, Mat))
			{
				M->SetVectorParameterValue(TEXT("Color"), Color);
				if (bMetal && Metal) { M->SetScalarParameterValue(TEXT("Metallic"), 0.9f); M->SetScalarParameterValue(TEXT("Roughness"), JeebItems::TierRough(T)); }
			}
		}
	};

	if (bStowed)
	{
		// On the back, diagonally: the grip over the right shoulder and the blade down to the left hip, lying flat against
		// the back (under the shield). Built at the grip, then turned flat (width across the back) and tilted 35 degrees.
		const int32 First = HeldComps.Num();
		Make(UpperPivot, KnightDesign::P_Upper, KM::Xf(FVector::ZeroVector));
		const FQuat Q = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-35.f)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(90.f));
		for (int32 i = First; i < HeldComps.Num(); ++i)
			HeldComps[i]->SetRelativeLocationAndRotation(FVector(StowBackX, 14.f, StowZ), Q);   // (clear of the model's back)
		StowPullNow = 0.f;
		if (UStaticMeshComponent* S = JeebProps::Make(this, UpperPivot, K, T))
		{
			if (K == JeebItems::K_Staff)
			{
				// (2026-11-18, visual review: hung from the grip at the shoulder the 1.4 m staff reached his knees and stood out behind him.
				// Now it is turned end for end, the orb up past his right shoulder and the butt down by his left hip, and slid along
				// itself so that its middle, not its grip, lies on the middle of his back.)
				const FQuat QS = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-40.f)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(90.f)) * FQuat(FVector::XAxisVector, PI);
				const FVector OrbDir = QS.RotateVector(FVector(0.f, 0.f, -1.f));   // (the model's orb end is along -Z from the grip)
				S->SetRelativeLocationAndRotation(FVector(StowBackX, 0.f, StowZ) - OrbDir * 60.f, QS);
			}
			else S->SetRelativeLocationAndRotation(FVector(StowBackX, 14.f, StowZ), Q);
			HeldStatics.Add(S);
		}
		return;
	}
	// The bow is held in the LEFT fist, built at its own grip on BowHold, which the pose places in the fist: at ease lying forward and back through it,
	// aiming upright (FClipLib::SolveGear).
	if (JeebItems::IsShooter(K))
	{
		BowHold = NewObject<USceneComponent>(this);
		BowHold->SetupAttachment(GetRootComponent());
		BowHold->RegisterComponent();
		const int32 First = HeldComps.Num();
		Make(BowHold, KnightDesign::P_ElbowL, KM::Xf(FVector::ZeroVector));
		for (int32 i = First; i < HeldComps.Num(); ++i) HeldComps[i]->SetRelativeLocation(FVector::ZeroVector);   // (built at the grip)
		if (HeldComps.Num() > First) BowString = HeldComps.Last();   // (WeaponDesign builds the string last)
		if (UStaticMeshComponent* S = JeebProps::Make(this, BowHold, K, T)) HeldStatics.Add(S);
		return;
	}
	// Everything else lies through the fist the way a sword does, the grip across it and the working end out past the thumb
	const int32 FirstHeld = HeldComps.Num();
	Make(WristR, KnightDesign::P_WristR, KM::Xf(KnightDesign::GripPos(false), KM::DownTo(KnightDesign::BladeDir(1))));
	// (2026-11-24, owner: "the way he holds a sword makes no sense".) A knight-sized sword in the troll's 50 cm hand had its whole grip hidden inside
	// his fist and a blade no longer than his forearm. In his hand every knight-sized weapon and tool is drawn bigger about its grip (Tuning.ini
	// TrollWeaponScale; his own club is already his size). Looks only: the hit boxes and reach stay the weapon's own.
	// (2026-12-02, owner: "make the troll club items 40% larger so they fit the troll's size": his clubs by TrollClubScale. Looks only, like the
	// rest: the hit boxes still reach WeaponDesign::BladeReach, so the bigger head now runs a little past where blows land.)
	const float TrollScale = !bIsTroll ? 1.f : JeebItems::IsClubKind(K) ? FMath::Clamp(JeebTune::V().TrollClubScale, 0.5f, 3.f)
		: FMath::Clamp(JeebTune::V().TrollWeaponScale, 0.5f, 3.f) * (K == JeebItems::K_Dagger ? 1.6f : 1.f);   // (2026-11-28: the dagger a further 1.6x, 2.4x in all, so it reads as a troll's knife, not a toothpick)
	if (TrollScale != 1.f)
		for (int32 i = FirstHeld; i < HeldComps.Num(); ++i)
			if (HeldComps[i] && HeldComps[i]->GetAttachParent() == WristR)
			{
				HeldComps[i]->SetRelativeScale3D(FVector(TrollScale));
				HeldComps[i]->SetRelativeLocation(KnightDesign::GripPos(false) * (1.f - TrollScale) - KnightDesign::PivotPos(KnightDesign::P_WristR));
			}
	if (K == JeebItems::K_Katana) Make(ElbowL, KnightDesign::P_ElbowL, KM::Xf(KnightDesign::GripPos(true), KM::DownTo(KnightDesign::BladeDir(-1))));
	if (UStaticMeshComponent* S = JeebProps::Make(this, WristR, K, T))
	{
		// (owner 2026-11-06: the pickaxe's head stands upright in the hand, in the plane of its swing, not flat across it. A turn about the haft.)
		S->SetRelativeTransform(K == JeebItems::K_Pickaxe ? FTransform(FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(90.f))) * FistPlace() : FistPlace());
		if (TrollScale != 1.f) S->SetRelativeScale3D(FVector(TrollScale));   // (the model is built round its grip)
		HeldStatics.Add(S);
	}
}

// The shield on the arm, or on the back: turned to face backwards, its inner face just behind the sword on the back,
// centred on the spine with its point down by the hips (the cape is kept outside it, see TickCape)
void AKnightCharacter::PlaceShield(bool bOnBack)
{
	for (FArmorPart& P : ArmorParts)
	{
		if (P.Slot != KnightDesign::SlotShield || !P.Comp) continue;
		if (bOnBack)
		{
			P.Comp->AttachToComponent(UpperPivot, FAttachmentTransformRules::KeepRelativeTransform);
			P.Comp->SetRelativeLocationAndRotation(FVector(ShieldBackX, -41.f, ShieldBackZ), FRotator(0.f, 180.f, 0.f));
			StowPullNow = 0.f;
		}
		else
		{
			P.Comp->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);   // (PlaceGear places it)
		}
	}
}

// In a flat crawl over a ledge or onto a block the spine bends so that what is on his back stood 10-30 cm off it: it moves in toward him by Cm
// (along the chest frame's forward axis), back to its place as he straightens
void AKnightCharacter::PullStowed(float Cm)
{
	if (FMath::Abs(Cm - StowPullNow) < 0.1f) return;
	StowPullNow = Cm;
	if (bShieldBack)
		for (FArmorPart& P : ArmorParts)
			if (P.Slot == KnightDesign::SlotShield && P.Comp && P.Comp->GetAttachParent() == UpperPivot) P.Comp->SetRelativeLocation(FVector(ShieldBackX + Cm, -41.f, ShieldBackZ));
	if (!bStowed) return;
	for (UProceduralMeshComponent* C : HeldComps)
		if (C && C->GetAttachParent() == UpperPivot) C->SetRelativeLocation(FVector(StowBackX + Cm, 14.f, StowZ));
	for (UStaticMeshComponent* S : HeldStatics)
		if (S && S->GetAttachParent() == UpperPivot) { const FVector At = S->GetRelativeLocation(); S->SetRelativeLocation(FVector(StowBackX + Cm, At.Y, At.Z)); }   // (the staff lies lower and further over)
}

// The resting shield, and the left arm that holds it. The shield stays where it was placed (in the shoulder's frame, so it
// swings with the arm); the elbow bends up and turns in so the forearm lies flat behind it, a hand's depth back.
// (declared in KnightShieldRest.h; the left elbow in Tick uses it too)
const FShieldRest& ShieldRest()
{
	static const FShieldRest R = []()
	{
		FShieldRest Out;
		const FVector PA = KnightDesign::PivotPos(KnightDesign::P_ArmL), PE = KnightDesign::PivotPos(KnightDesign::P_ElbowL);
		const FVector W = KnightDesign::WristPos(-1);
		// where the shield sat (strapped to the forearm bent 15 degrees forward and turned 22 degrees in): keep exactly that
		{
			const FVector Fore = (PE - W).GetSafeNormal();
			const FVector Up = FVector(0.573, 0.0, 0.819);
			const FVector Want = FVector(0.676, -0.70, -0.181).GetSafeNormal();
			const FVector N = (Want - Up * FVector::DotProduct(Want, Up)).GetSafeNormal();
			const FQuat Q = FQuat(N, FMath::DegreesToRadians(-30.f)) * FRotationMatrix::MakeFromXZ(N, Up).ToQuat();
			const FVector Strap(14.0, -41.0, -8.0);
			const FVector Target = -Fore * 10.0 + N * 11.5 + FVector(5.0, 4.0, 0.0);   // (8 cm further down the forearm since the model's fists, 2026-10-29)
			const FTransform InElbow(Q, Target - Q.RotateVector(Strap));
			const FTransform ElbowInArm(FRotator(15.f, 0.f, -22.f).Quaternion(), PE - PA);
			Out.InArm = InElbow * ElbowInArm;
			// then turned 30 degrees about the upright through its strap (anticlockwise seen from above)
			const FVector Pv = Out.InArm.TransformPosition(Strap);
			Out.InArm = Out.InArm * FTransform(-Pv) * FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(-30.f))) * FTransform(Pv);
		}
		// the left fist goes to the middle of the shield's inside, a hand's depth behind it, with the forearm lying flat
		// along the back of the shield: try every elbow bend, swing and turn, keep the best
		const FVector Face = Out.InArm.TransformVectorNoScale(FVector(1, 0, 0)).GetSafeNormal();
		const FVector Goal = Out.InArm.TransformPosition(FVector(14.0, -41.0, -10.0)) - Face * 6.0;
		const FVector F = KnightDesign::FistPos(-1);
		float Best = 1e9f;
		for (float P = 0.f; P <= 140.f; P += 4.f)
			for (float Yw = -60.f; Yw <= 90.f; Yw += 4.f)
				for (float Rl = -60.f; Rl <= 60.f; Rl += 4.f)
				{
					const FQuat Q = FRotator(P, Yw, Rl).Quaternion();
					const FVector Dir = Q.RotateVector((W - PE).GetSafeNormal());
					const FVector Fist = (PE - PA) + Q.RotateVector(F - PE);
					const float Cost = (Fist - Goal).SizeSquared() + FMath::Square(FVector::DotProduct(Dir, Face)) * 300.f;
					if (Cost < Best) { Best = Cost; Out.ElbowPitch = P; Out.ElbowYaw = Yw; Out.ElbowRoll = Rl; }
				}
		return Out;
	}();
	return R;
}
