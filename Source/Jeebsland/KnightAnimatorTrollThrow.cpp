// The troll's throwing rocks and his own armour (2026-11-22, owner: "add a sack of rocks in his left hand and add a throwing animation";
// "create a troll helmet, chest plate, gauntlets, boots, and shoulder armour").
//
// The throw (TrollThrow) is laid over whatever the legs are doing, from replicated state only (In.RockMode, RockU, RockT), so every
// machine poses it alike: the wind-up draws the rock hand back and up behind his head, the chest turned away and the sack arm reaching
// ahead, deeper with more charge; the throw whips the hand over the shoulder and out ahead, the chest turning through and leaning in,
// and follows through low across his body, more for a bigger charge. Mesh space: +X his left, +Y ahead, +Z up.
//
// The armour (WearTroll): /Game/TrollKit/SK_TrollArmour on the troll's own skeleton (Tools/ImportTrollKit.ps1),
// following his mesh's bones. Two material slots per piece: "<Piece>_Metal" (the iron: the tier's colour and shine, as the knight's plate)
// and "<Piece>_Soft" (leather and fur: as painted).
#include "KnightAnimator.h"
#include "Inventory.h"
#include "GripSolver.h"
#include "JeebTuning.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

using namespace JeebAnim;

static TAutoConsoleVariable<float> CVarTrollArmourTint(TEXT("jeeb.Troll.ArmourTint"), 0.7f,
	TEXT("How strongly the troll armour's iron takes its tier's colour (0 = its own dark iron at every tier, 1 = as the knight's plate)."), ECVF_Default);

// ---------------- The throw ----------------

namespace
{
	// hand and elbow: from the right shoulder in arm lengths (the elbow is placed: the arm bends where the key says, not where a hint falls);
	// Yaw + turns the chest to his right; Lean + leans it back
	struct FThrowKey { float T; FVector Hand; float Yaw; float Lean; FVector Elbow; };
	FThrowKey LerpKey(const FThrowKey& A, const FThrowKey& B, float S)
	{
		return { FMath::Lerp(A.T, B.T, S), FMath::Lerp(A.Hand, B.Hand, S), FMath::Lerp(A.Yaw, B.Yaw, S), FMath::Lerp(A.Lean, B.Lean, S), FMath::Lerp(A.Elbow, B.Elbow, S) };
	}
}

static TAutoConsoleVariable<FString> CVarTrollSackLow(TEXT("jeeb.Troll.SackLow"), TEXT("0.16_0.2_16"),
	TEXT("The troll's rock sack carried low by his side: Side_Ahead (of the left shoulder, arm lengths) _Clear (cm the sack's hem hangs over the ground)."), ECVF_Default);

void FKnightAnimator::TrollSackHand(const FInput& In, FPose& B)
{
	// (2026-11-24, owner: the bag "not in his hand, and too small".) The sack is bigger now and hangs from the hole of his left fist, which is
	// 40 cm past the wrist joint, so with the arm hanging it lay on the ground. He carries it: the upper arm by his side, the forearm bent
	// forward and a little out, the fist about hip high ahead of his left thigh (from the left shoulder, in arm lengths). Eased in and out.
	const float W = FMath::SmoothStep(0.f, 1.f, TrollSackW);
	if (W < 0.005f) return;
	// (2026-12-09, owner: the bag "held closer to the ground while running; now it's up by the left shoulder") The old reach below works on the
	// rig file's joints and kept that wrist 1.26 m over his feet; his drawn arm is elsewhere and he leans as he runs, so the sack rode high.
	// Now his DRAWN arm hangs by his side and the pocket of his fingers (last frame's fit, TrollPose) is put where the sack's hem clears the
	// ground by jeeb.Troll.SackClear, a little out from his thigh and ahead: the sack keeps one height over the ground however he bobs.
	if (TrollGrip[1].bOk || (TrollHandM[1] != INDEX_NONE && TrollFitW[1] > 0.f))
	{
		static const JeebGrip::FGrip* Sack = JeebGrip::Find(TEXT("RockSack"));
		const float Hang = (Sack ? Sack->Len : 39.f) * FMath::Clamp(JeebTune::V().RockSackScale, 0.3f, 4.f);
		float Side = 0.16f, Fwd = 0.2f, Clear = 16.f;
		TArray<FString> Pr;
		if (CVarTrollSackLow.GetValueOnAnyThread().ParseIntoArray(Pr, TEXT("_")) == 3) { Side = FCString::Atof(*Pr[0]); Fwd = FCString::Atof(*Pr[1]); Clear = FCString::Atof(*Pr[2]); }
		const FVector Sh = TrollAt(B, LArm), El = TrollAt(B, LFore), Wr = TrollAt(B, LHand);
		const float ArmD = float(FVector::Dist(Sh, El) + FVector::Dist(El, Wr));
		const FVector D = TrollGrip[1].bOk ? TrollGrip[1].C - TrollGrip[1].Wrist : FVector(0.f, 10.f, -20.f);   // (wrist to pocket, as he was drawn last frame)
		FVector Pocket = Sh + FVector(Side * ArmD, Fwd * ArmD, 0.f);
		Pocket.Z = FMath::Min(TrollAt(B, LToe).Z, TrollAt(B, RToe).Z) + Hang + Clear;
		Pocket.Z = FMath::Min(Pocket.Z, Sh.Z - 0.35f * ArmD);   // (never up by the shoulder, whatever the ground does)
		TrollReach(B, LArm, LFore, LHand, FMath::Lerp(Wr, Pocket - D, W), FVector(0.6f, -1.f, 0.f));   // (the elbow out and back)
		return;
	}
	const float Arm = float(RefPos[Bone[LFore]].Size() + RefPos[Bone[LHand]].Size());
	const FVector Sh = BonePos(B, LArm), Now = BonePos(B, LHand);
	// (first film: running, he leans his shoulders down and forward and the sack dragged along the floor: the wrist never comes lower than
	// 1.26 m over his feet, which keeps the sack's bottom about 35 cm off the ground)
	FVector Want = Sh + FVector(0.24f, 0.42f, -0.66f) * Arm;
	Want.Z = FMath::Max(Want.Z, FMath::Min(BonePos(B, LToe).Z, BonePos(B, RToe).Z) + 126.f);
	L.ReachTo(B, LArm, LFore, LHand, FMath::Lerp(Now, Want, W), FVector(1.f, -0.7f, -0.2f));
	// the fist hangs from the wrist, knuckles down, so the sack's neck comes up into it (left as it was, the hand stood fingers up over the sack)
	{
		FQuat HR;
		BonePos(B, LHand, &HR);
		const FVector Hole = HR.RotateVector(L.RestRot[Bone[LHand]].Inverse().RotateVector(FVector(-L.TrollFistR.X, L.TrollFistR.Y, L.TrollFistR.Z))).GetSafeNormal();
		static const FVector Down = FVector(0.12f, 0.38f, -0.92f).GetSafeNormal();
		if (!Hole.IsNearlyZero()) TurnInMesh(B, LHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Hole, Down), W));
	}
}

// The throw (2026-12-02, owner: "the troll's throwing motion looks very unnatural with the way he bends his arm"). Before, only the hand
// was placed and the elbow fell wherever a fixed hint put it: the forearm lay level behind his head through the wind-up and folded
// against the upper arm as the hand came over. Now each key places the elbow too, as a pitcher's or a stone-thrower's overarm:
//   the wind-up: the elbow out to his right at shoulder height, the forearm up and back from it (an L, the hand well out to the right of
//     and behind his head, clear of his face and the camera's line: the owner's 2026-11-24 ask), the chest coiled right;
//   the throw: the elbow leads, driven forward at shoulder height while the hand still trails up and back behind it; then the forearm
//     whips over and through to a straight arm ahead and a little up (the rock goes), and follows through down and across to his left
//     hip, the chest turning through and leaning in.
// From the right shoulder, in arm lengths (mesh: +X his left, +Y ahead, +Z up). C is the charge: a deeper coil.
static FVector TrollWindHand(float C) { return FVector(-0.48f, -0.20f - 0.08f * C, 0.48f + 0.04f * C); }
static FVector TrollWindElbow(float C) { return FVector(-0.46f, -0.06f - 0.06f * C, 0.02f); }

void FKnightAnimator::TrollThrow(const FInput& In, FPose& B, float Dt)
{
	const bool bOn = In.RockMode != 0;
	TrollThrowW = FMath::FInterpConstantTo(TrollThrowW, bOn ? 1.f : 0.f, Dt, bOn ? 9.f : 3.5f);
	// (first film: when the throw ended its clock went back to 0 while the pose was still fading out, so the throw played a second time, faintly.
	// The phase, its time and its charge are kept from the last frame it was on: a finished throw fades out from its end, a wind-up let down
	// without throwing from where it was held.)
	if (bOn) { TrollThrowMode = In.RockMode; TrollThrowT = In.RockT; TrollThrowC = In.RockU; }
	else if (TrollThrowW <= 0.f) TrollThrowMode = 0;
	else if (TrollThrowMode == 2) TrollThrowT += Dt;
	const uint8 Mode = TrollThrowMode;
	const float RockT = TrollThrowT;
	TrollSackW = FMath::FInterpConstantTo(TrollSackW, In.bRockSack ? 1.f : 0.f, Dt, 5.f);
	TrollSackHand(In, B);
	if (TrollThrowW < 0.005f) return;
	const float W = FMath::SmoothStep(0.f, 1.f, TrollThrowW);
	const float Arm = float(RefPos[Bone[RFore]].Size() + RefPos[Bone[RHand]].Size());
	const float C = FMath::Clamp(TrollThrowC, 0.f, 1.f);
	// (2026-12-05, owner: "the rock throw motion looks awful too, his elbow and arm bend in totally unnatural ways... redo all the troll
	// movement with mixamo".) His trunk and throwing arm now play Mixamo's overhand Throw, timed to the game's throw: the wind-up holds the
	// clip's furthest-back frame (deeper into it with more charge), the release frame (the hand's fastest) lands on the game's release
	// (RockT 0.12, when the flying rock leaves), then the clip plays out at its own pace. The legs keep whatever he is doing; the sack arm
	// keeps the sack. The hand-placed keys below stay for jeeb.Troll.Clips 0.
	if (const FClip* TC = TrollClipsOn() ? Get(TEXT("TrollThrow")) : nullptr)
	{
		static const FClip* Measured = nullptr;
		static float TWind = 0.f, TRel = 0.f;
		if (Measured != TC)
		{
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
			// (the wind-up: the frame before the release where the hand is furthest back against the way it is thrown; first try took the
			// hand's least +Y, which was a frame with the hand by his face)
			float MinD = 1e9f;
			for (int32 f = 0; f < Hs.Num() && f * Df <= TRel; ++f)
			{
				const float D = float(FVector::DotProduct(Hs[f], Way));
				if (D < MinD) { MinD = D; TWind = f * Df; }
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBTROLL throw clip: %.2f s, wind-up frame %.2f s, release %.2f s"), TC->Len, TWind, TRel);
		}
		float CT;
		if (Mode != 2) CT = FMath::Lerp(TWind * 0.45f, TWind, FMath::SmoothStep(0.f, 0.3f, RockT) * (0.75f + 0.25f * C));   // (into the wind-up over a third of a second)
		else CT = RockT < 0.12f ? FMath::Lerp(TWind, TRel, RockT / 0.12f) : FMath::Min(TRel + 0.8f * (RockT - 0.12f), FMath::Min(TRel + 0.45f, TC->Len));   // (review 2026-12-05: the clip ends folded in a crouch; only its first follow-through is used, then the pose eases back below)
		FPose P;
		P.Rot.SetNum(Parents.Num());
		Sample(*TC, CT, P, false);
		for (const int32 i : { Spine, Spine1, Spine2, Neck, Head, RShoulder, RArm, RFore, RHand })
		{
			const int32 b = Bone[i];
			B.Rot[b] = FQuat::Slerp(B.Rot[b], P.Rot[b], W * (Mode == 2 ? 1.f - FMath::SmoothStep(0.45f, 0.95f, RockT) : 1.f)).GetNormalized();   // (eased back to his stance after the follow-through)
		}
		return;
	}
	FThrowKey K;
	float Side = 0.f;       // degrees the chest tips to his right (the throwing shoulder drops in the wind-up, comes up and over in the throw)
	FVector LeftWant;   // the sack arm, from the left shoulder in arm lengths
	float LeftW = 0.f;
	float Whip = 0.f;   // 0: the hand lies along the forearm; 1: the wrist snaps forward at the release
	if (Mode != 2)
	{
		// the wind-up: in over a fifth of a second, then deeper as the charge fills
		const float Wind = FMath::SmoothStep(0.f, 0.22f, RockT);
		K = { 0.f, TrollWindHand(C), (18.f + 22.f * C) * Wind, (3.f + 4.f * C) * Wind, TrollWindElbow(C) };
		K.Hand = FMath::Lerp(FVector(-0.25f, 0.15f, -0.2f), K.Hand, Wind);
		K.Elbow = FMath::Lerp(FVector(-0.30f, 0.02f, -0.40f), K.Elbow, Wind);
		Side = (4.f + 5.f * C) * Wind;
		LeftWant = FVector(0.20f, 0.50f, -0.40f);   // (the sack arm comes up a little ahead as he coils back: a counterweight)
		LeftW = 0.45f * Wind;
	}
	else
	{
		const float Big = 0.6f + 0.4f * C;
		const FThrowKey Keys[] = {
			{ 0.00f, TrollWindHand(C),                 40.f * Big,   7.f * Big, TrollWindElbow(C) },
			{ 0.06f, FVector(-0.46f, 0.02f, 0.50f),    12.f * Big,   2.f,       FVector(-0.40f, 0.20f, 0.10f) },    // the elbow leads forward at shoulder height, the hand trails up and back
			{ 0.12f, FVector(-0.24f, 0.86f, 0.36f),   -20.f * Big, -12.f * Big, FVector(-0.30f, 0.44f, 0.20f) },    // the forearm whips over: the arm nearly straight ahead and up, the rock goes
			{ 0.22f, FVector(-0.02f, 0.84f, -0.22f),  -32.f * Big, -18.f * Big, FVector(-0.16f, 0.46f, -0.08f) },   // on through, straight ahead and down
			{ 0.40f, FVector(0.28f, 0.48f, -0.62f),   -36.f * Big, -18.f * Big, FVector(0.02f, 0.32f, -0.36f) },    // across to his left hip
			{ 0.65f, FVector(0.10f, 0.40f, -0.55f),   -20.f * Big,  -8.f * Big, FVector(-0.12f, 0.16f, -0.44f) } };  // easing back
		const float T = RockT;
		int32 i = 0;
		while (i + 2 < UE_ARRAY_COUNT(Keys) && T > Keys[i + 1].T) ++i;
		const float S = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - Keys[i].T) / FMath::Max(Keys[i + 1].T - Keys[i].T, 0.01f), 0.f, 1.f));
		K = LerpKey(Keys[i], Keys[i + 1], S);
		// (the hand and the elbow go round the shoulder, not through it: the way from the shoulder is turned, its length eased)
		auto Round = [S](const FVector& A, const FVector& Bk)
		{
			const FQuat Q = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(A.GetSafeNormal(), Bk.GetSafeNormal()), S);
			return Q.RotateVector(A.GetSafeNormal()) * FMath::Lerp(float(A.Size()), float(Bk.Size()), S);
		};
		K.Hand = Round(Keys[i].Hand, Keys[i + 1].Hand);
		K.Elbow = Round(Keys[i].Elbow, Keys[i + 1].Elbow);
		Side = FMath::Lerp(9.f * Big, -10.f * Big, FMath::SmoothStep(0.f, 0.14f, T)) * (1.f - FMath::SmoothStep(0.3f, 0.6f, T));
		LeftWant = FMath::Lerp(FVector(0.20f, 0.50f, -0.40f), FVector(0.34f, 0.05f, -0.62f), FMath::SmoothStep(0.f, 0.16f, T));   // (the sack arm pulls back and down for balance as the throwing arm comes through)
		LeftW = 0.5f * (1.f - FMath::SmoothStep(0.35f, 0.65f, T));
		Whip = FMath::SmoothStep(0.06f, 0.12f, T) * (1.f - FMath::SmoothStep(0.22f, 0.45f, T));
	}
	// the chest first (the shoulders move with it), shared along the spine so the whole trunk coils and comes through, not just the top;
	// the head turns back by most of it so he keeps looking where he throws
	const float Yaw = FMath::DegreesToRadians(K.Yaw * W), Lean = FMath::DegreesToRadians(K.Lean * W), Tip = FMath::DegreesToRadians(Side * W);
	static const float Share[3] = { 0.22f, 0.36f, 0.42f };
	const int32 SpineB[3] = { Spine, Spine1, Spine2 };
	for (int32 i = 0; i < 3; ++i)
		TurnInMesh(B, SpineB[i], FQuat(FVector::ZAxisVector, Yaw * Share[i]) * FQuat(FVector::XAxisVector, Lean * Share[i]) * FQuat(FVector::YAxisVector, -Tip * Share[i]));
	TurnInMesh(B, Neck, FQuat(FVector::ZAxisVector, -Yaw * 0.35f));
	TurnInMesh(B, Head, FQuat(FVector::ZAxisVector, -Yaw * 0.4f));
	// the throwing arm: the hand where the key puts it, the elbow bent toward the key's elbow (the hint is the way from the shoulder-hand
	// line out to that elbow, so the bend lies in the plane the key means)
	const FVector ShR = BonePos(B, RArm), NowR = BonePos(B, RHand);
	const FVector HandAt = FMath::Lerp(NowR, ShR + K.Hand * Arm, W);
	{
		const FVector ElbowAt = ShR + K.Elbow * Arm;
		const FVector Line = (HandAt - ShR).GetSafeNormal();
		FVector Hint = ElbowAt - ShR;
		Hint = (Hint - Line * FVector::DotProduct(Hint, Line));
		if (Hint.SizeSquared() < 1.f) Hint = FVector(-0.8f, -0.3f, -0.6f);
		L.ReachTo(B, RArm, RFore, RHand, HandAt, FMath::Lerp(FVector(-0.8f, -0.3f, -0.6f), Hint.GetSafeNormal(), W).GetSafeNormal());
	}
	// the hand: straight on from the forearm in the wind-up (the rock held up and back behind the shoulder), snapped forward through the release
	{
		FQuat HR;
		const FVector Wrist = BonePos(B, RHand, &HR);
		const FVector Hole = HR.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollFistR)).GetSafeNormal();
		const FVector Fore = (Wrist - BonePos(B, RFore)).GetSafeNormal();
		const FVector Want = (Fore + FVector(0.f, 0.f, -0.7f) * Whip).GetSafeNormal();   // (the wrist breaks down over the release)
		if (!Hole.IsNearlyZero() && !Want.IsNearlyZero()) TurnInMesh(B, RHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Hole, Want), W));
	}
	// the sack arm
	if (LeftW > 0.005f)
	{
		const FVector ShL = BonePos(B, LArm), NowL = BonePos(B, LHand);
		L.ReachTo(B, LArm, LFore, LHand, FMath::Lerp(NowL, ShL + LeftWant * Arm, W * LeftW), FVector(1.f, -0.7f, -0.2f));
	}
}

// The fists, in the world (for the sack and the rock in hand). (2026-11-24, owner: "the rock isn't in his hand when he winds back", the bag
// "not in his hand".) They used to sit a little past the wrist joint, but his hand runs 40 cm on from there: the rock rode on his wrist,
// which the wind-up holds over his shoulder. Now it is the hole of the curled fist itself, the same spot the club's grip lies in
// (FClipLib::TrollFistR; the left hand's is its mirror across X).
// (first film: placed from our own bones the sack still hung a hand's length off his drawn fingers. His drawn mesh fits our bind pose only to
// 13 cm, and that miss is carried out to the hands, so the hole is now read off his own mesh's hand bone as it is drawn: the offset is the
// same bind-pose vector, turned by as much as that bone has turned. AlongBlade moves it along the line a held haft leaves the fist, cm.)
static TAutoConsoleVariable<int32> CVarTrollFistAt(TEXT("jeeb.Troll.FistAt"), 1,
	TEXT("Where the troll's rock and sack sit: 1 the shut fist the club grip uses (2026-12-05), 0 the old hole 37 cm off."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollRockPalm(TEXT("jeeb.Troll.RockPalm"), 9.f,
	TEXT("How far the troll's rock sits out of his fist toward the palm (cm), so his fingers read as closed on it in the throw."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollRockOut(TEXT("jeeb.Troll.RockOut"), 2.f,
	TEXT("How far the rock in the troll's throwing fist sits out of the fist's hole, toward the thumb side (cm), so it shows between his fingers."), ECVF_Default);

FTransform FKnightAnimator::TrollFistWorld(bool bLeft, float AlongBlade) const
{
	const int32 HandB = Bone[bLeft ? LHand : RHand];
	// (2026-12-09, a repeat: "the rock isn't in the troll's hand") With the grip fit on, a fist is the pocket of his drawn fingers, curled to
	// what they hold (TrollPose): no offset to tune. Below: the old fixed offsets (jeeb.Troll.GripFit 0, or a hand the fit doesn't cover).
	if (TrollGrip[bLeft ? 1 : 0].bOk) return FTransform(BoneWorld(bLeft ? LHand : RHand).GetRotation(), TrollGripWorld(bLeft ? 1 : 0));
	// (2026-12-05, owner: "the rock and sack aren't in his hands at rest or while throwing", the sack floating beside him.) The old hole
	// (TrollFistR) lies 37 cm from the shut fist the club's grip was proved on that day (TrollClubFist); the rock and sack now use that point.
	// jeeb.Troll.FistAt 0: the old hole (before/after pictures).
	const FVector& F = CVarTrollFistAt.GetValueOnAnyThread() != 0 ? L.TrollClubFist : L.TrollFistR;
	FVector Hole(bLeft ? -F.X : F.X, F.Y, F.Z);   // (mesh space, bind pose, from the wrist joint)
	if (AlongBlade != 0.f)
	{
		FVector Blade = L.RestRot[Bone[RHand]].RotateVector(L.BladeInHand).GetSafeNormal();
		if (bLeft) Blade.X = -Blade.X;
		Hole += Blade * AlongBlade;
	}
	// (2026-12-05: the Mixamo throw holds his hand flat, palm forward, so the rock is seated on the palm side of the fist, where his fingers close on
	// it, instead of behind the knuckles: jeeb.Troll.RockPalm cm)
	if (!bLeft && AlongBlade != 0.f)
	{
		const FVector Fing = L.TrollFistR.GetSafeNormal();
		const FVector Palm = (FVector(0.f, 0.f, -1.f) - Fing * FVector::DotProduct(FVector(0.f, 0.f, -1.f), Fing)).GetSafeNormal();
		Hole += Palm * CVarTrollRockPalm.GetValueOnAnyThread();
	}
	if (TrollComp && !bTrollMirror)
		for (int32 m = 0; m < TrollFrom.Num(); ++m)
			if (TrollFrom[m] == HandB && TrollRestK.IsValidIndex(m))
			{
				const FTransform BoneW = TrollComp->GetBoneTransform(m);   // (world)
				const FQuat R = (BoneW.GetRotation() * TrollRestK[m].Inverse()).GetNormalized();   // (a bind-pose mesh-space vector, as it lies in the world now)
				return FTransform(R, BoneW.GetLocation() + R.RotateVector(Hole));
			}
	const FTransform H = BoneWorld(bLeft ? LHand : RHand);
	return FTransform(H.GetRotation(), H.TransformPosition(L.RestRot[HandB].Inverse().RotateVector(Hole)));
}

FTransform FKnightAnimator::TrollLeftFistWorld() const { return TrollFistWorld(true, 0.f); }
FTransform FKnightAnimator::TrollRightFistWorld() const { return TrollFistWorld(false, CVarTrollRockOut.GetValueOnAnyThread()); }

// ---------------- The troll's armour ----------------

static TAutoConsoleVariable<FString> CVarTrollChestLook(TEXT("jeeb.Troll.ChestLook"), TEXT("2.6_0.4"),
	TEXT("The troll's chest plate against his shoulder armour: Gain_Metal (its iron's colour times Gain, its metal times Metal). 1_1: as painted (near black). Live."), ECVF_Default);
bool FKnightAnimator::TrollChestLookChanged() const { return TrollChestLook != CVarTrollChestLook.GetValueOnGameThread(); }

void FKnightAnimator::WearTroll(int32 Piece, int32 Tier)
{
	if (!TrollComp || Piece < 0 || Piece >= Piece_Count) return;
	if (!TrollArmourComp)
	{
		if (Tier < 0) return;
		USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/TrollKit/SK_TrollArmour.SK_TrollArmour"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Asset) { UE_LOG(LogTemp, Warning, TEXT("JEEBTROLL no troll armour mesh (/Game/TrollKit/SK_TrollArmour)")); return; }
		TrollArmourComp = NewObject<USkeletalMeshComponent>(TrollComp->GetOwner());
		TrollArmourComp->SetupAttachment(TrollComp);
		TrollArmourComp->SetSkinnedAssetAndUpdate(Asset);
		TrollArmourComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TrollArmourComp->SetBoundsScale(2.5f);
		TrollArmourComp->SetLightingChannels(true, true, false);   // (as the knight's suit: the sun's glint, channel 1)
		TrollArmourComp->SetCastInsetShadow(TrollComp->bCastInsetShadow);
		TrollArmourComp->RegisterComponent();
		TrollArmourComp->SetLeaderPoseComponent(TrollComp);
		static const TCHAR* const Names[Piece_Count] = { TEXT("Chest"), TEXT("Legs"), TEXT("Helmet"), TEXT("Arms"), TEXT("Shoulders") };
		const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
		for (int32 m = 0; m < Slots.Num(); ++m)
			for (int32 i = 0; i < Piece_Count; ++i)
			{
				const FString N = Slots[m].MaterialSlotName.ToString();
				if (!N.StartsWith(Names[i])) continue;
				if (N.Contains(TEXT("Metal"))) TrollArmourMat[i] = m; else TrollSoftMat[i] = m;
			}
		for (int32 i = 0; i < Piece_Count; ++i)
		{
			if (TrollArmourMat[i] != INDEX_NONE) ShowDarkSection(TrollArmourComp, TrollArmourMat[i], false);
			if (TrollSoftMat[i] != INDEX_NONE) ShowDarkSection(TrollArmourComp, TrollSoftMat[i], false);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBTROLL armour mesh: %d slots"), Slots.Num());
	}
	if (TrollArmourMat[Piece] != INDEX_NONE) ShowDarkSection(TrollArmourComp, TrollArmourMat[Piece], Tier >= 0);
	if (TrollSoftMat[Piece] != INDEX_NONE) ShowDarkSection(TrollArmourComp, TrollSoftMat[Piece], Tier >= 0);
	bool bAny = false;
	for (int32 i = 0; i < Piece_Count; ++i) bAny |= WornTiers[i] >= 0 && WornStyles[i] == JeebItems::AS_Troll;
	TrollArmourComp->SetVisibility(bAny);
	// (2026-12-03) His shins and feet under the boots (SK_Troll's "M_Troll_Feet" slot, people_export.py) are hidden while troll boots are
	// worn, in every LOD, so no toe or sole can ever show through the boot.
	if (Piece == Piece_Legs)
		if (const FSkeletalMeshRenderData* R = TrollComp->GetSkinnedAsset() ? TrollComp->GetSkinnedAsset()->GetResourceForRendering() : nullptr)
		{
			const int32 Feet = TrollComp->GetMaterialIndex(TEXT("M_Troll_Feet"));
			UE_LOG(LogTemp, Log, TEXT("JEEBTROLL feet slot %d %s"), Feet, Tier < 0 ? TEXT("shown") : TEXT("hidden"));
			if (Feet != INDEX_NONE)
				for (int32 Lod = 0; Lod < R->LODRenderData.Num(); ++Lod)
				{
					const TArray<FSkelMeshRenderSection>& Secs = R->LODRenderData[Lod].RenderSections;
					for (int32 i = 0; i < Secs.Num(); ++i)
						if (Secs[i].MaterialIndex == Feet) ShowSection(TrollComp, Feet, i, Tier < 0, Lod);
				}
		}
	if (Tier < 0 || TrollArmourMat[Piece] == INDEX_NONE) return;
	if (!TrollArmourMid[Piece]) TrollArmourMid[Piece] = TrollArmourComp->CreateDynamicMaterialInstance(TrollArmourMat[Piece], TrollArmourComp->GetMaterial(TrollArmourMat[Piece]));
	if (UMaterialInstanceDynamic* M = TrollArmourMid[Piece])
	{
		// The iron takes the tier's colour, as the knight's plate does, but only part way (its painted dark iron stays readable)
		const FLinearColor Steel(0.90f, 0.97f, 1.0f), Col = JeebItems::Palette(Tier, 0);
		const float S = FMath::Clamp(CVarTrollArmourTint.GetValueOnGameThread(), 0.f, 1.f);
		M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(FMath::Lerp(1.f, FMath::Min(Col.R / Steel.R, 2.f), S), FMath::Lerp(1.f, FMath::Min(Col.G / Steel.G, 2.f), S), FMath::Lerp(1.f, FMath::Min(Col.B / Steel.B, 2.f), S), 1.f));
		M->SetScalarParameterValue(TEXT("Desat"), S);
		M->SetScalarParameterValue(TEXT("TierRough"), JeebItems::TierRough(Tier));
		M->SetScalarParameterValue(TEXT("MetalScale"), JeebItems::TierIsMetal(Tier) ? 0.9f : 0.6f);
		// (2026-12-09, owner: the chest plate "too dark: recolour to match his shoulder armour") Measured on the kit's pictures: the chest is 92%
		// full metal with a near-black base (0.08), so it mirrored the dark ground and sky and read black; the shoulders are painted steel (base
		// 0.18 to 0.26, hardly metal). The chest's base is lifted to the shoulders' and most of its metal taken out (jeeb.Troll.ChestLook).
		if (Piece == Piece_Chest)
		{
			// Both chest sections have the same textures. Let M_KnightSkin's per-pixel metal mask
			// select the finish across the leather seams, including triangles spanning both surfaces.
			const int32 SoftSlot = TrollSoftMat[Piece];
			if (SoftSlot != INDEX_NONE && TrollArmourComp->GetMaterial(SoftSlot) != M)
				TrollArmourComp->SetMaterial(SoftSlot, M);
			float Gain = 2.6f, Metal = 0.4f; TArray<FString> Pr;
			TrollChestLook = CVarTrollChestLook.GetValueOnGameThread();
			if (TrollChestLook.ParseIntoArray(Pr, TEXT("_")) == 2) { Gain = FCString::Atof(*Pr[0]); Metal = FCString::Atof(*Pr[1]); }
			const FLinearColor T = M->K2_GetVectorParameterValue(TEXT("Tint"));
			M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(T.R * Gain, T.G * Gain, T.B * Gain, 1.f));
			M->SetScalarParameterValue(TEXT("MetalScale"), (JeebItems::TierIsMetal(Tier) ? 0.9f : 0.6f) * Metal);
		}
	}
}
