// The playable wizard's body (2026-11-21, owner: "the third playable character, the wizard ... the exact same dimensions as the knight").
//
// He IS the knight's skeleton: Tools/wizard_export.py lays his Meshy bodies on the knight's own 24 bones, so the knight's animator, clips,
// hit boxes and grips run unchanged (no second rig, unlike the troll). Comp, the knight's mesh, still carries the pose with every section
// hidden; WizComp (/Game/Wizard/SK_Wizard, on the suit's skeleton) follows it bone for bone.
//
// What shows is chosen by material slot, and a worn piece REPLACES what is under it, so nothing can come through:
//   robe (the chest slot)   Wiz_RobeUpper in place of Wiz_BaseUpper (each is the whole man above the boot line, head and beard included)
//   boots                   Wiz_RobeFeet in place of Wiz_BaseFeet
//   hat (the helmet slot)   Wiz_HatBase or Wiz_HatRobe (fitted to each head)
//   spell book              Wiz_BookBase or Wiz_BookRobe (on his belt behind the left hip, fitted to each outfit)
// With nothing worn he is the "naked" wizard: shirt, waistcoat, plaid breeches, ankle boots.
#include "KnightAnimator.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

using namespace JeebAnim;

void FKnightAnimator::MakeWizardMesh(AActor* Owner)
{
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Wizard/SK_Wizard.SK_Wizard"));
	if (!Asset || !Comp) { UE_LOG(LogTemp, Error, TEXT("JEEBWIZARD no wizard mesh (/Game/Wizard/SK_Wizard: run Tools/ImportWizard.ps1)")); return; }
	// the knight's own plates: all hidden (the mesh stays, carrying the pose for whatever reads it)
	if (const FSkeletalMeshRenderData* R = Comp->GetSkinnedAsset() ? Comp->GetSkinnedAsset()->GetResourceForRendering() : nullptr)
		if (R->LODRenderData.Num() > 0)
		{
			const TArray<FSkelMeshRenderSection>& Secs = R->LODRenderData[0].RenderSections;
			for (int32 i = 0; i < Secs.Num(); ++i) ShowSection(Comp, Secs[i].MaterialIndex, i, false, 0);
		}
	Comp->SetCastShadow(false);
	WizComp = NewObject<USkeletalMeshComponent>(Owner);
	WizComp->SetupAttachment(Comp);
	WizComp->SetSkinnedAssetAndUpdate(Asset);
	WizComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WizComp->SetBoundsScale(2.5f);
	WizComp->SetLightingChannels(true, true, false);
	WizComp->SetCastInsetShadow(true);   // (his own fine shadow, as the knight's and the troll's: no soft-shadow stipple on cloth)
	WizComp->RegisterComponent();
	WizComp->SetLeaderPoseComponent(Comp);
	UE_LOG(LogTemp, Log, TEXT("JEEBWIZARD mesh: %d slots, %d bones"), Asset->GetMaterials().Num(), Asset->GetRefSkeleton().GetNum());
	RefreshWizard();
}

void FKnightAnimator::RefreshWizard()
{
	if (!WizComp) return;
	const bool bRobe = bWizWorn[Piece_Chest], bBoots = bWizWorn[Piece_Legs], bHat = bWizWorn[Piece_Helmet] && !bWizHatOff;
	const struct { const TCHAR* Slot; bool bOn; } Slots[] = {
		{ TEXT("Wiz_BaseUpper"), !bRobe }, { TEXT("Wiz_RobeUpper"), bRobe }, { TEXT("Wiz_RobePatch"), bRobe },   // (the patch: the robe's rebuilt cloth at the hips, 2026-12-09)
		{ TEXT("Wiz_BaseFeet"), !bBoots }, { TEXT("Wiz_RobeFeet"), bBoots },
		{ TEXT("Wiz_HatBase"), bHat && !bRobe }, { TEXT("Wiz_HatRobe"), bHat && bRobe },
		{ TEXT("Wiz_BookBase"), bWizBook && !bRobe }, { TEXT("Wiz_BookRobe"), bWizBook && bRobe } };
	for (const auto& S : Slots)
	{
		const int32 Mat = WizComp->GetMaterialIndex(FName(S.Slot));
		if (Mat == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("JEEBWIZARD slot %s missing"), S.Slot); continue; }
		ShowDarkSection(WizComp, Mat, S.bOn);
	}
}

// (2026-12-09, owner: "his armpit stretches when he runs"; two rounds of weight changes measured no better, so a different method.) Pose-space
// corrections: Tools/wizard_export.py pit_keys relaxes the cloth between each upper arm and his body at the arm swung 45 degrees forward, 45 back
// and 40 out, and stores each fix as a shape key (PitFwdR, PitBackR, PitOutR and the L ones; the plain body's end in B). Each key is set by how far
// that upper arm has swung that way from its rest, measured against his chest (so a bent-over run does not count), 1 at the key's own angle.
static TAutoConsoleVariable<float> CVarPitKeys(TEXT("jeeb.Wizard.PitKeys"), 1.f, TEXT("How much the wizard's armpit corrective shapes are used (0 = off, the stretch as before; 1 = as built)."), ECVF_Default);
void FKnightAnimator::PitWeights(TMap<FName, float>& Curves) const
{
	const float On = FMath::Clamp(CVarPitKeys.GetValueOnGameThread(), 0.f, 2.f);
	if (On <= 0.f || !L.bReady) return;
	auto ArmDir = [this](const FPose& P, const FQuat& ChestBind, int32 Side)
	{
		const int32 A = Side ? RArm : LArm, F = Side ? RFore : LFore;
		const FQuat Rel = L.BindInGame(P, Spine2).GetRotation() * ChestBind.Inverse();   // (the chest's turn from its bind pose)
		return Rel.Inverse().RotateVector(L.BindInGame(P, F).GetLocation() - L.BindInGame(P, A).GetLocation()).GetSafeNormal();
	};
	static FQuat ChestBind = FQuat::Identity;
	static FVector Rest[2];
	static bool bInit = false;
	if (!bInit)
	{
		FPose B; B.Rot = L.RefRot; B.Hip = L.RefPos[L.Bone[Hips]];
		ChestBind = L.BindInGame(B, Spine2).GetRotation();
		Rest[0] = ArmDir(B, ChestBind, 0); Rest[1] = ArmDir(B, ChestBind, 1);
		bInit = true;
	}
	static const TCHAR* const Names[2][3] = { { TEXT("PitFwdL"), TEXT("PitBackL"), TEXT("PitOutL") }, { TEXT("PitFwdR"), TEXT("PitBackR"), TEXT("PitOutR") } };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector D = ArmDir(Final, ChestBind, Side), R = Rest[Side];
		const float Sg = Side ? 1.f : -1.f;   // (game frame: +Y is his right)
		const float Fwd = FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Z) - FMath::Atan2(R.X, -R.Z));
		const float Out = FMath::RadiansToDegrees(FMath::Atan2(D.Y * Sg, -D.Z) - FMath::Atan2(R.Y * Sg, -R.Z));
		const float W[3] = { FMath::Clamp(Fwd / 45.f, 0.f, 1.f), FMath::Clamp(-Fwd / 45.f, 0.f, 1.f), FMath::Clamp(Out / 40.f, 0.f, 1.f) };
		for (int32 k = 0; k < 3; ++k)
			if (W[k] * On > 0.001f) { Curves.Add(Names[Side][k], W[k] * On); Curves.Add(FName(FString(Names[Side][k]) + TEXT("B")), W[k] * On); }
	}
}
