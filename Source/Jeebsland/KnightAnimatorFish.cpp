// The fishing pole's cast (2026-12-09, owner: "The fishing rod is swung like a sword. Can you fix this so it instead does a casting motion?
// ... hold down longer to cast further"). An overhead cast is an overarm throw with a pole in the hand, so his trunk and pole arm play
// Mixamo's overhand Throw (the clip the troll's rocks use, "TrollThrow", the same bones on every class), laid over whatever the rest of him
// is doing, from replicated state only (In.FishMode, FishU, FishT), so every machine poses it alike:
//   the wind-up (the button held): into the clip's furthest-back frame, deeper with more charge: the pole drawn back over his shoulder;
//   the cast (let go): the clip's release frame (the hand's fastest) lands WhipAt seconds after he lets go, which is when the float leaves the
//     pole (KnightCharacterFish.cpp WhipDelay, the same number); then a short follow-through and the pose eases into the fishing stance.
// The old FishCast clip (a low stir, then the pole lifted) is not used by a real cast any more; FishIdle still holds the pole out while he waits.
// If the owner wants a purpose-made clip: Mixamo "Fishing Cast" (the main session fetches); it would replace the Throw here.
#include "KnightAnimator.h"
#include "HAL/IConsoleManager.h"
#include "KnightDesign.h"

using namespace JeebAnim;

static TAutoConsoleVariable<float> CVarFishBackUp(TEXT("jeeb.Fish.BackUp"), 40.f, TEXT("Degrees above level the pole points, back over his shoulder, at the top of a fishing wind-up (live)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFishCastUp(TEXT("jeeb.Fish.CastUp"), 40.f, TEXT("Degrees above level the pole points, out ahead, where a cast stops and the float leaves it (live)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFishRestUp(TEXT("jeeb.Fish.RestUp"), 22.f, TEXT("Degrees above level he holds the pole while the line is out (live)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarFishHold(TEXT("jeeb.Fish.HoldUp"), 0.5f,
	TEXT("How much of the cast's end pose (pole high, out over the water) he keeps while the line is out: 0 the old stance with the pole at his hip, 1 the pole held where the cast stopped (live)."), ECVF_Default);

void FKnightAnimator::FishCastOver(const FInput& In, FPose& B, float Dt)
{
	constexpr float WhipAt = 0.12f;
	const bool bOn = In.FishMode != 0;
	FishW = FMath::FInterpConstantTo(FishW, bOn ? 1.f : 0.f, Dt, bOn ? 8.f : 3.5f);
	// (as the troll's throw: the phase, its time and its charge are kept from the last frame it was on, so a finished cast fades out from its
	// end and a wind-up let down without a cast from where it was held)
	if (bOn) { FishModeKept = In.FishMode; FishTKept = In.FishT; FishCKept = In.FishU; }
	else if (FishW <= 0.f) FishModeKept = 0;
	else if (FishModeKept == 2) FishTKept += Dt;
	if (FishW < 0.005f) return;
	const FClip* TC = Get(TEXT("TrollThrow"));
	if (!TC) return;
	static const FClip* Measured = nullptr;
	static float TWind = 0.f, TRel = 0.f;
	if (Measured != TC)
	{
		// the release: the frame where the hand moves fastest; the wind-up: before it, the frame where the hand is furthest back against that way
		Measured = TC;
		FPose P;
		P.Rot.SetNum(Parents.Num());
		float Best = -1.f;
		FVector Prev = FVector::ZeroVector, Way = FVector::ZeroVector;
		const float Df = TC->Len / FMath::Max(TC->NumFrames - 1, 1);
		TArray<FVector> Hs;
		for (int32 f = 0; f < TC->NumFrames; ++f)
		{
			Sample(*TC, f * Df, P, false);
			const FVector H = BonePos(P, RHand) - BonePos(P, RArm);
			Hs.Add(H);
			if (f > 0) { const float Sp = float((H - Prev).Size()); if (Sp > Best) { Best = Sp; TRel = f * Df; Way = (H - Prev).GetSafeNormal(); } }
			Prev = H;
		}
		float MinD = 1e9f;
		for (int32 f = 0; f < Hs.Num() && f * Df <= TRel; ++f)
		{
			const float D = float(FVector::DotProduct(Hs[f], Way));
			if (D < MinD) { MinD = D; TWind = f * Df; }
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBCAST throw clip: %.2f s, wind-up frame %.2f s, release %.2f s"), TC->Len, TWind, TRel);
	}
	const float W = FMath::SmoothStep(0.f, 1.f, FishW);
	const float C = FMath::Clamp(FishCKept, 0.f, 1.f);
	const float T = FishTKept;
	const float Deep = 0.6f + 0.4f * C;   // (a tap still draws the pole back, a full charge all the way)
	auto WindAt = [&](float Sec) { return FMath::Lerp(TWind * 0.4f, TWind, FMath::SmoothStep(0.f, 0.3f, Sec) * Deep); };
	float CT, Fade = 1.f, Cock = 0.f;
	if (FishModeKept != 2) { CT = WindAt(T); Cock = FMath::SmoothStep(0.f, 0.3f, T) * Deep; }
	else
	{
		const float From = WindAt(10.f);
		CT = T < WhipAt ? FMath::Lerp(From, TRel, FMath::Pow(T / WhipAt, 1.5f)) : TRel;   // (a cast stops the pole where the throw lets go, high and out over the water: none of the throw's follow-through, which chops it down to his knees within two frames; measured on the frame sheets, 2026-12-10)
		Fade = FMath::Lerp(1.f, FMath::Clamp(CVarFishHold.GetValueOnAnyThread(), 0.f, 1.f), FMath::SmoothStep(0.35f, 1.1f, T));   // (then he lowers it part of the way towards the old fishing stance, which holds the pole at his hip, and waits like that)
		Cock = Deep * (1.f - FMath::SmoothStep(0.f, WhipAt, T));
	}
	FPose P;
	P.Rot.SetNum(Parents.Num());
	Sample(*TC, CT, P, false);
	for (const int32 i : { Spine, Spine1, Spine2, Neck, Head, RShoulder, RArm, RFore, RHand })
	{
		const int32 b = Bone[i];
		B.Rot[b] = FQuat::Slerp(B.Rot[b], P.Rot[b], W * Fade).GetNormalized();
	}
	// Where the pole points is set by measurement, not left to the borrowed clip (2026-12-10: three rounds of frame sheets had the throw's
	// arm carry the pole down to his belt; the motion reviewer failed it). The pole's own line (the grip's blade axis in the hand) is turned
	// onto a wanted line in his own frame (model space: +Y ahead, -X his right, +Z up): back over the right shoulder in the wind-up, up and
	// out ahead as the float leaves, then lowered a little while he waits. Half the turn is the whole arm's, the rest the wrist's.
	auto Dir = [](float UpDeg, float RightDeg, bool bBack)
	{
		const float U = FMath::DegreesToRadians(UpDeg), R = FMath::DegreesToRadians(RightDeg);
		return FVector(-FMath::Sin(R) * FMath::Cos(U), (bBack ? -1.f : 1.f) * FMath::Cos(R) * FMath::Cos(U), FMath::Sin(U));
	};
	FVector Want; float AimW;
	if (FishModeKept != 2) { Want = Dir(CVarFishBackUp.GetValueOnAnyThread(), 20.f, true); AimW = FMath::SmoothStep(0.f, 0.3f, T); }
	else
	{
		const FVector Out = Dir(FMath::Lerp(CVarFishCastUp.GetValueOnAnyThread(), CVarFishRestUp.GetValueOnAnyThread(), FMath::SmoothStep(0.3f, 1.1f, T)), 0.f, false);
		const float S = FMath::SmoothStep(0.f, WhipAt, T);
		// (through the whip the wanted line swings over the top from behind to ahead, so the pole's point travels an arc, never through his head)
		Want = FMath::Lerp(FMath::Lerp(Dir(CVarFishBackUp.GetValueOnAnyThread(), 20.f, true), FVector::UpVector, FMath::Min(S * 2.f, 1.f)), Out, FMath::Max(S * 2.f - 1.f, 0.f)).GetSafeNormal();
		AimW = 1.f;
	}
	AimW *= W;
	if (AimW > 0.005f)
	{
		auto PoleLine = [&]() { FQuat R; BonePos(B, RHand, &R); return R.RotateVector(L.RightGrip.TransformVectorNoScale(KnightDesign::BladeDir(1))).GetSafeNormal(); };
		TurnInMesh(B, RArm, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(PoleLine(), Want), 0.5f * AimW));
		TurnInMesh(B, RHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(PoleLine(), Want), AimW));
	}
}
