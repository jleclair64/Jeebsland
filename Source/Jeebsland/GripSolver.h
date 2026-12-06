#pragma once
#include "CoreMinimal.h"
#include "KnightAnimator.h"

// Grip points and the automatic grip (2026-12-05, owner: "you seem to have a lot of trouble with 3d spatial things like making sure hands are on
// weapons ... fingers around a handle"). Every held or carried thing has a row in Content/Data/Grips.csv: where its handle (or ball, or neck) is in
// the model's own space, which way the handle runs, how thick it is, and where a second hand goes. The numbers there were measured off the meshes
// (-PoseCheck -GripMeasure writes Saved/PoseCheck/grips_measured.csv), not guessed.
//
// The automatic grip (jeeb.Grip.Auto 1; 0 = the old hand-tuned offsets, jeeb.Broom.HandL and the rest) puts a fist's hole ON a grip line: the hand
// turned so the hole runs along the handle, the arm reaching (two bones) so the hole lands on the grip point, and the elbow swung round the
// shoulder-to-grip line to wherever the wrist bends least, inside its natural limits. Our skeletons have no finger bones: the fingers are the
// FistR / FistL morph targets (knight, wizard; Tools/knight_fist.py) and the troll's sculpted fist, so "fingers to the surface" is measured as the
// fist's inner radius against the handle's radius, not solved per joint (Docs/PoseCheck.md).
namespace JeebGrip
{
	enum class EType : uint8 { Handle, Sphere, Neck, Pinch };

	struct FGrip
	{
		FString Id, Mesh, Who, Note;
		int32 Kind = -1;          // JeebItems kind, -1 none (the broom, torch, rock, sack, potion)
		int32 Hand = 0;           // 0 right, 1 left, 2 both
		EType Type = EType::Handle;
		FVector Centre = FVector::ZeroVector;   // the grip's middle, model space (cm)
		FVector Axis = FVector::ZAxisVector;    // the handle's line, model space
		float Radius = 2.4f;      // the handle's (or ball's, or neck's) radius, cm
		float First = 0.f;        // cm along Axis from Centre for the first (right) hand
		float Second = 0.f;       // cm along Axis from Centre for the second hand (Hand 2)
		bool bSecond = false;
		float Len = 0.f;          // cm of item past the grip along the handle line (penetration test), both ways: Len ahead, Back behind
		float Back = 0.f;
	};

	const TArray<FGrip>& All();
	const FGrip* Find(const TCHAR* Id);
	const FGrip* ForKind(int32 Kind, bool bTroll);
	bool Auto();   // jeeb.Grip.Auto

	// A fist's hole (where a held handle's middle runs) and its line, in the hand bone's frame; Side 0 right, 1 left
	FVector HoleInHand(const JeebAnim::FClipLib& L, int32 Side, FVector* Axis = nullptr);
	// ... and in the pose's (mesh) space
	FVector HoleInMesh(const JeebAnim::FClipLib& L, const JeebAnim::FPose& P, int32 Side, FVector* Axis = nullptr);
	// the fist's inner radius (the fingers' inside surface from the hole's line), cm; < 0 not known (the troll's sculpted fist)
	float FistInner(const JeebAnim::FClipLib& L);
	// The wrist's bend from straight, degrees: Flex > 0 toward the palm, < 0 bent back; Dev sideways (either way)
	void WristBend(const JeebAnim::FClipLib& L, const JeebAnim::FPose& P, int32 Side, float& Flex, float& Dev);

	// The solver: Side's fist hole onto At (mesh space) along Dir, by W. Returns the hole's miss (cm) after solving.
	float FistOnLine(const JeebAnim::FClipLib& L, JeebAnim::FPose& P, int32 Side, const FVector& At, const FVector& Dir, float W);

#if WITH_EDITOR
	void MeasureMeshes();   // -GripMeasure: Saved/PoseCheck/grips_measured.csv
#endif
}
