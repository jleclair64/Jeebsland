#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class UPoseableMeshComponent;
class UMaterialInstanceDynamic;
namespace JeebHit { struct FCapsule; struct FShieldWedge; }

// The knight's body (2026-11-05: the only knight in the game). Code, not an Anim Blueprint: every frame it looks at what the knight is
// doing (FInput, filled in by whoever owns him: the player's knight or the pen knight), picks clips from Mixamo (Tools/knight_clip_retarget.py
// put them on his skeleton) and blends them. It runs on every machine, the server too, because the hit boxes and hurt boxes are read from
// the pose it makes. Only players' machines also write it to a mesh (MakeMesh).
//
// How it keeps things from looking choppy:
//   - Walking, running and sprinting in every direction share one phase, timed by distance so the planted foot doesn't slide.
//   - Every switch (run to swing, swing to roll, roll to fall ...) is an inertial blend: the new pose starts at once, and the
//     difference from the old pose, with the speed it was moving at, dies away on a spring (Gears of War's trick).
//   - Moves are time-warped clips: each move's clip times are tied to the game's own timing (wind-up, hit frames, recovery) in
//     Content/Data/KnightMoves.csv.
//
// The clips and the skeleton come from Content/Data/KnightClips.bin (FClipLib), a plain file baked from the imported assets, because a cooked
// server has no animation data of its own. The editor rewrites it by itself whenever the imported clips are newer than it.
namespace JeebAnim
{
	enum EBone : int32 { Hips, Spine, Spine1, Spine2, Neck, Head, LShoulder, LArm, LFore, LHand, RShoulder, RArm, RFore, RHand, LUp, LLeg, LFoot, LToe, RUp, RLeg, RFoot, RToe, B_Count };

	struct FClip
	{
		FString Name;
		int32 NumFrames = 0;
		float Len = 0.f;                // seconds from the first frame to the last
		TArray<FQuat> Rot;              // NumFrames x bones
		TArray<FVector> HipPos;         // NumFrames
		float FootSpeed = 0.f;          // how fast the planted foot moves back under him (cm/s): the speed this clip fits
		float MarkL = 0.f, MarkR = 0.f; // when each foot is under him (s): the phase's two marks
		TArray<uint8> ContactL, ContactR; // per frame: 1 while that foot is on the ground (within 5 cm of its lowest), measured once at load (2026-12-06)
	};

	// A pose: every bone's turn from its parent, and where the hips are
	struct FPose
	{
		TArray<FQuat> Rot;
		FVector Hip = FVector::ZeroVector;
	};

	// One row of Content/Data/KnightMoves.csv
	struct FMove
	{
		FString Clip;
		float ClipStart = 0.f, ClipHit = 0.f, ClipFollow = 0.f, ClipEnd = 0.f;   // seconds in the clip
		float LegsFull = 1.f;        // 1 = the whole body plays the clip; 0 = the arms and chest only, whatever the legs are doing
		float Blend = 0.15f;         // the inertial blend into it (s)
		float HipLock = 0.f;         // 1 = none of the clip's forward travel: the capsule does the travelling
		float SpineKeep = 0.f;       // how much of the chest's turn stays with what he was doing: tames a clip's big wind-round
	};

	// The armour pieces: each is one material slot of the suit, shown and tinted by itself
	enum EPiece : int32 { Piece_Chest, Piece_Legs, Piece_Helmet, Piece_Arms, Piece_Shoulders, Piece_Count };

	// The skeleton, the clips and where gear sits on them: the same for every knight, made once
	struct FClipLib
	{
		static const FClipLib& Get();
		FClipLib();
		// The playable troll (2026-11-19): the knight's bones, frames and clips with the troll's proportions (Content/Data/TrollRig.csv). The
		// knight's clips play on it unchanged; FKnightAnimator copies the pose onto the troll's own mesh (SK_Troll) bone by bone.
		static const FClipLib& GetTroll();

		bool bReady = false;
		bool bTroll = false;
		float HurtScale = 1.f;                 // hurt boxes' thickness against the knight's
		TArray<FVector> RestPos;               // each bone at the bind pose, in the mesh's space
		TArray<FQuat> RestRot;                 // ... and its turn there
		TArray<FString> TrollBone;             // (troll) the troll mesh's bone for each of ours, empty if none
		FVector TrollClubFist = FVector::ZeroVector;   // (troll, 2026-12-05) where the club's grip sits from the wrist joint, mesh space, bind pose (rocks and the sack keep TrollFistR)
		FVector TrollFistR = FVector::ZeroVector;   // (troll) the hole in his right fist from the wrist joint, mesh space, bind pose (his hand is 50 cm long)
		int32 Bone[B_Count];
		TArray<FString> BoneName;
		TArray<int32> Parents;
		TArray<FVector> RefPos;
		TArray<FQuat> RefRot;
		TArray<int32> UpperMask;   // per bone: 1 above the waist
		TMap<FString, FClip*> Clips;
		TArray<TUniquePtr<FClip>> ClipStore;
		TMap<FString, FMove> Moves;

		// gear
		FVector BladeInHand = FVector::ForwardVector;
		FTransform RightGrip = FTransform::Identity;    // the weapon joint (KnightDesign's wrist frame) in the right hand's frame
		FTransform LeftGrip = FTransform::Identity;     // ... and the left hand's (KnightDesign's left elbow frame): a second blade
		FTransform ShieldAtRest = FTransform::Identity, ShieldAtGuard = FTransform::Identity, ShieldAtBlock = FTransform::Identity;   // the shield in the left forearm's frame: hanging, strapped on a raised forearm, held up to guard
		FVector ShieldInGuard = FVector(45.f, -26.f, 112.f);   // where the raised shield's face is, from between his feet (game frame)
		FTransform BowAtRest = FTransform::Identity, BowAtAim = FTransform::Identity;           // the bow's hold in the left hand's frame
		FVector BowRestFore = FVector::ZeroVector;   // down his left forearm as he stands at rest (game frame): the resting bow's string lies up it, tipped in (jeeb.Knight.BowRestTilt)
		FTransform BowRestBase = FTransform::Identity, BowRestHandInv = FTransform::Identity;   // the resting bow before jeeb.Knight.BowRestRoll (game frame, rest pose), and that pose's left hand undone
		FVector OnHipsFrom = FVector::ZeroVector;       // where jeeb.Knight.Quiver and jeeb.Knight.Flask measure from (game frame, rest pose)
		FTransform HipsRestInv = FTransform::Identity;  // the rest pose's hips undone
		FTransform CrossInHand = FTransform::Identity;
		FTransform LeftOnCross = FTransform::Identity;  // the left hand on the crossbow's stock, in the crossbow's frame (as the aiming clip holds it)
		FTransform DrinkInHand = FTransform::Identity;
		FQuat ChestRest = FQuat::Identity;              // the chest bone's turn at rest (game frame)
		FQuat ShieldArm[4];                             // the left arm's pose holding a shield (LShoulder, LArm, LFore, LHand)
		FQuat TorchHoldArm[4];                          // (2026-11-28) the same arm holding a torch upright: the fist turned thumb up, so the fist's hole stands vertical
		FQuat WizHoldArm[4];                            // the left arm's pose holding out a wizard's off-hand item, palm up (LShoulder, LArm, LFore, LHand)
		FVector MouthInHead = FVector::ZeroVector;      // his visor's mouth, in the head bone's frame
		// Where a tool's head is at its clip's blow, from between his feet in his own frame (forward, right, up)
		FVector ToolContact(bool bChop, int32 Kind, float Share = 1.f) const;   // (Share: how far through the blow, 0 tool up, 1 the end of it)
		// A chopping or mining clip holds a long two-handed weapon: the tool runs from the left fist through the right. Turns the hands so, by W, and returns how far the tool rolls in the fist so that its edge leads.
		float ToolPose(FPose& P, float W, int32 Kind) const;
		void ReachTo(FPose& P, int32 Upper, int32 Mid, int32 End, const FVector& Target, const FVector& ElbowHint) const;
		void BothHandsOnGrip(FPose& P, float W, float Below) const;
		void CrossLeftHand(FPose& P, float W) const;   // the left fist onto the crossbow's stock, by W (owner 2026-11-11: held in both hands always)
		FVector ToolStrike(const FTransform& Grip, int32 Kind) const;   // the working point of the tool's edge, given where WristR is
		FVector ToolEdgeInHand = FVector::ZeroVector;       // the way a tool's edge points, in the hand bone's frame
		FQuat ToolEdgeTurn = FQuat::Identity;

		const FClip* Find(const TCHAR* Name) const { const FClip* const* F = Clips.Find(Name); return F ? *F : nullptr; }

		// sampling and blending
		void Sample(const FClip& C, float T, FPose& Out, bool bLoop) const;
		float PhaseTime(const FClip& C, float P) const;
		void Accum(const FPose& P, float W, FPose& Sum, float& SumW) const;
		void Finish(FPose& Sum, float SumW) const;
		FQuat ParentRot(const FPose& P, int32 B) const;
		void TurnInMesh(FPose& P, int32 B, const FQuat& Q) const;
		FVector BonePos(const FPose& P, int32 B, FQuat* OutRot = nullptr) const;
		void Overlay(FPose& Base, const FPose& Over, float Upper, float Lower) const;
		FTransform BindInGame(const FPose& P, int32 B) const;   // where bone B sits in the game's frame (forward +X, right +Y, up +Z; origin between his feet)

	private:
		FClipLib(const FClipLib& Knight, bool bMakeTroll);
		void ComputeRest();
		bool LoadBaked();
		void Finalize();
		void Measure(FClip& C);
		void LoadMoves();
		void SolveGear();
#if WITH_EDITOR
		bool BakeFromAssets();
		const FClip* LoadClipAsset(const FString& Name, const TCHAR* Folder, const TArray<FName>& Names);
		void SaveBaked() const;
		bool BakeIsStale() const;
#endif
	};

	// What he is swinging, as the animator sees it
	enum class EMove : uint8 { None, Jab1, Jab2, SmashCharge, SmashSwing, SmashEnd, Kick, Sweep, Dash, Rebound, Thrust, Cast };

	// What the knight is doing this frame. Everything here must be known on every machine (the server and other players' too): worked
	// out from replicated state and each machine's own timers, never from the camera or a held key.
	struct FInput
	{
		FVector Vel = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		bool bFalling = false;
		float StunLeft = 0.f;
		bool bKnockedDown = false;
		int32 KnockPhase = 0;       // 0 lying, 1 getting up
		bool bRolling = false;
		float RollU = 0.f;          // 0..1 through the roll
		float RollYaw = 0.f;        // the way he rolls, from the way he faces (degrees)
		EMove Move = EMove::None;
		float MoveU = 0.f;          // 0..1 through the swing
		float SmashCharge = 0.f;
		float SmashSwingU = 0.f, SmashEndU = 0.f;
		float DashFrom = 0.3f, DashTo = 0.6f;   // the dash's hit frames as shares of the move
		float ReboundU = 0.f;
		float LegYaw = 0.f;
		float CrouchAlpha = 0.f, BlockAlpha = 0.f, BowAimAlpha = 0.f;
		float LeapFly = -1.f;       // the troll's charged jump in flight: its charge (0..1); -1 none (KnightAnimatorTroll.cpp TrollLeapAir)
		int32 BowMode = 0;          // 0 lowering, 1 drawing, 2 just loosed
		float BowT = 0.f;
		float BowDrawFor = 1.f;     // how long a full draw takes with what is in his hand
		int32 Kind = -1;            // what is in his hand (JeebItems kind)
		float AimPitch = 0.f;
		bool bClimbing = false; float ClimbPhase = 0.f;
		bool bSitting = false;
		bool bMounted = false;   // riding (the test horse): the sitting pose, raised to the saddle
		bool bBroomSprint = false;   // (2026-11-24) sprinting on the broom: leaning forward over it
		float BroomPitch = 6.f;      // (2026-11-24) the broom's pitch in degrees, so the hands follow the handle
		float BroomBodyPitch = 0.f;  // (2026-12-02) degrees his whole body tilts nose up (+) or down with the broom in a climb or dive
		float BroomBob = 0.f;        // (2026-12-02) cm his seat bobs up (+) or down while he hovers on the broom
		bool bBroom = false;     // (2026-11-22) on the wizard's broom: the riding pose, raised only to the broom (jeeb.Broom.Raise)
		bool bSliding = false;
		bool bFishing = false;
		// the fishing cast (2026-12-09, KnightAnimatorFish.cpp): 0 none, 1 winding up (FishU the charge 0..1, FishT seconds into it), 2 the whip and follow-through (FishT seconds since he let go, FishU its charge); bFishLineOut: this cast came from a wind-up, so the old FishCast clip is skipped
		uint8 FishMode = 0; float FishU = 0.f, FishT = 0.f; bool bFishLineOut = false;
		bool bDrinking = false; float DrinkU = 0.f;   // a potion on its way down: 0..1
		bool bSwinging = false; bool bSideways = false; float SwingU = 0.f;   // a tool at work: chopping or mining
		bool bShotLog = false;      // test pictures: log JEEBANIM
		bool bShieldArm = false;    // a shield on his left arm, not on his back: the forearm holds it out in front
		bool bTorchHold = false;    // (2026-11-28) the off hand holds a lit torch: TorchHoldArm, the left fist closed round its handle
		bool bWizHold = false;      // (2026-11-22) a wizard's off-hand item (open book, crystal ball, pipe): the left forearm held out, palm up (WizHoldArm)
		// free climbing and the mantle (2026-11-12, KnightMovement.h): 1 on the rock, 2 its jump, 3 the ledge climb-up, 4 a mantle over, 5 onto
		uint8 WallMode = 0;
		FVector WallN = FVector::BackwardVector, WallPoint = FVector::ZeroVector; bool bMantleEdge = false;   // the rock: its normal, and a point on it (world); a mantle: WallPoint is the top of the obstacle's near edge (bMantleEdge)
		FVector MantleAlong = FVector::ZeroVector; float MantleFar = 0.f;   // a mantle: the way over (flat), and how far past WallPoint its top runs (his feet are kept clear of it, WallPlay)
		FVector LimbP[4], LimbN[4]; bool bLimbHit[4] = { false, false, false, false };   // on the rock: the surface under each hand and foot (left hand, right hand, left foot, right foot), traced from last frame's pose
		float WallUpV = 0.f, WallRightV = 0.f;   // his speed along it: up, and to his right
		FVector2D WallJump = FVector2D(0.f, 1.f);   // the climb jump's way along it (x right, y up)
		float WallStamina = 1.f, ActDur = 1.f, ActHold = 0.f;   // the climbing bar; how long this scripted move lasts (s), and the stand on top after it (s, not in ActDur)
		// swimming (2026-11-13, KnightMovementSwim.cpp): 6 swimming, 7 drowning; how far the capsule's middle is under the surface (cm), his speed across the water
		uint8 SwimMode = 0;
		float SwimDepth = 0.f, SwimSpeed = 0.f, SwimVz = 0.f;
		bool bSwimUnder = false;    // his head under water
		// an emote (2026-11-18, JeebEmotes.h): its id (0 none), seconds into it, and whether it puts the weapon and shield on his back
		uint8 Emote = 0; float EmoteT = 0.f; bool bEmoteStow = false;
		// the troll's throwing rocks (2026-11-22, KnightAnimatorTrollThrow.cpp): 0 none, 1 winding up (RockU the charge 0..1), 2 the throw (RockT seconds into it, RockU its charge)
		uint8 RockMode = 0; float RockU = 0.f, RockT = 0.f; bool bRockSack = false;
		bool Stowed() const { return bClimbing || (WallMode >= 1 && WallMode <= 5) || SwimMode != 0 || bEmoteStow; }   // (weapon and shield on his back; bEmoteStow lasts through the blend out of an emote)
	};
	float TrollCarrySlide();   // cm the carried club slides head-ward at ease (jeeb.Troll.CarrySlide)
	float TrollIdleStraight();   // the troll at rest: how straight his legs may get (jeeb.Troll.IdleStraight)
	bool TrollLogOn();          // test: jeeb.Test.TrollLog
	bool TrollClipsOn();   // the troll plays his own Mixamo clips (jeeb.Troll.Clips, 2026-12-05; KnightAnimatorTroll.cpp)
	bool TrollUprightGuard();   // after a fight the troll stands in his own upright rest, not the knight's sword guard (jeeb.Troll.SwingBase, 2026-12-08)
}

class FKnightAnimator
{
public:
	explicit FKnightAnimator(bool bTroll = false);
	bool IsReady() const { return L.bReady; }
	bool IsTroll() const { return L.bTroll; }

	// The mesh, on players' machines only: its bones follow Update. Null if the suit is missing.
	UPoseableMeshComponent* MakeMesh(AActor* Owner, USceneComponent* Parent);
	UPoseableMeshComponent* Mesh() const { return TrollComp ? TrollComp : Comp; }   // (the one that is seen)
	// Where he is now, between poses: when poses are throttled, the hurt and shield boxes read the last pose at his current place
	void MoveTo(const FVector& Feet, float ActorYaw);

	// A worn piece: Tier < 0 takes it off (the slot's plates vanish), else tinted for that tier. Style: the armour style (JeebItems::EArmourStyle);
	// only Dark Plate (3) has a model of its own (/Game/DarkPlate, drawn by DarkComp in one colour), the others are the suit's own plates.
	void Wear(int32 Piece, int32 Tier, int32 Style = 0);
	// A worn piece's colour x Mul over its tier's (foes from Foes.csv: a bandit's dark hood and red tunic; players never call it)
	void SetShade(int32 Piece, const FLinearColor& Mul) { if (Piece < 0 || Piece >= JeebAnim::Piece_Count) return; PieceShade[Piece] = Mul; if (WornTiers[Piece] >= 0) Wear(Piece, WornTiers[Piece], WornStyles[Piece]); }

	void Update(float Dt, const JeebAnim::FInput& In, const FVector& Feet, float ActorYaw);

	// This frame's pose, in the world
	FTransform BoneWorld(int32 B) const;
	FVector BoneAt(int32 B) const { return BoneWorld(B).GetLocation(); }
	const JeebAnim::FPose& PoseNow() const { return Final; }   // (-PoseCheck, PoseCheck.cpp: this frame's pose in the mesh's space)
	FTransform RightGripWorld() const;   // WristR: the weapon's joint
	float FistAmount(int32 Side) const { return FMath::SmoothStep(0.f, 1.f, FistW[Side]); }   // how closed a hand is (0 right, 1 left)
	bool HandFrame(int32 Side, FVector& OutAlong, FVector& OutPalm) const;   // (rings, 2026-11-21) in a hand bone's frame (cm): the way the fingers lead, and toward the palm; Side 0 right, 1 left
	FTransform LeftGripWorld() const { return L.LeftGrip * BoneWorld(JeebAnim::LHand); }
	FVector LeftFistHole(FVector* Axis = nullptr) const;   // (2026-11-28) the closed left fist's hole (world) and the line through it (the thumb's end)
	FTransform ChestWorld() const;     // at the chest bone; its axes are the actor's when he stands at rest
	float StowPull() const;           // cm what is stowed on his back moves in toward him: bent flat over a ledge or onto a block the back is nearer than the chest frame says
	FTransform ShieldWorld(float BlockAlpha, int32 Style = 0) const;   // Style: the shield's (0 kite, 1 round, 2 tower): each model's back sits at its own depth (ShieldSnug)
#if !UE_BUILD_SHIPPING
	// (test pictures: the least gap between the shield model's back and his left forearm's real mesh, cm, under 0 into it; At = where, in the model's frame; Arm = verts tested)
	float ShieldGap(const class UStaticMeshComponent* Model, FVector& At, int32& Arm) const;
	float ShieldUpShare() const;   // 0 hanging (ShieldAtRest) to 1 strapped on a raised forearm (ShieldAtGuard)
#endif
	FTransform BowWorld(float AimAlpha) const;
	FTransform QuiverWorld() const;     // on his right hip (jeeb.Knight.Quiver, live)
	FTransform BeltFlaskWorld() const;  // on his belt, back left (jeeb.Knight.Flask, live)
	FTransform CrossWorld() const { return L.CrossInHand * BoneWorld(JeebAnim::RHand); }
	FTransform DrinkWorld() const;     // the open hand and its bottle, the cork aimed at his mouth
	FVector MouthWorld() const { return BoneWorld(JeebAnim::Head).TransformPosition(L.MouthInHead); }
	FVector ToolHeadWorld(int32 Kind) const;   // where the head of the tool in his hand is
	void ToolHands(float& OutOffHaft, float& OutFromButt) const;   // (test log) how far the left fist is from the haft, and how far up the haft from its butt
	int32 WornTier(int32 Piece) const { return WornTiers[Piece]; }   // (-1: nothing on)
	float Phase01() const { return Phase; }   // where the stride is: 0 the left foot under him, 0.5 the right

	// Combat: his hurt boxes as posed now, his helm's top, his raised shield's band, the kicking leg
	void GatherHurt(TArray<JeebHit::FCapsule>& Out) const;
	float HelmTopZ() const;
	JeebHit::FShieldWedge ShieldWedge(const FVector& Centre, const FVector& Forward) const;

	void TickGallery(AActor* Owner, const FVector& Floor);   // test pictures (-SuitGallery)
	TArray<UPoseableMeshComponent*> GalleryComps;
	class UTextRenderComponent* GalleryLabel = nullptr;
	int32 GalleryTick = 0;
	TArray<const JeebAnim::FClip*> GalleryOrder;

	// Test pictures: hold a named clip instead of what the knight is doing (-SuitClip=Name)
	FString ForcedClip;
	float ForcedPhase = -1.f;

private:
	using FPose = JeebAnim::FPose;
	using FClip = JeebAnim::FClip;
	using FInput = JeebAnim::FInput;

	const JeebAnim::FClipLib& L;
	// (short names for the library's data and sampling: the same for every knight)
	const int32* Bone;
	const TArray<int32>& Parents;
	const TArray<FVector>& RefPos;
	const TArray<FQuat>& RefRot;
	const TMap<FString, JeebAnim::FMove>& Moves;
	const FClip* Get(const TCHAR* Name) const { return L.Find(Name); }
	void Sample(const FClip& C, float T, FPose& Out, bool bLoop) const { L.Sample(C, T, Out, bLoop); }
	// emotes (2026-11-18, KnightAnimatorEmote.cpp): keys 100 + the emote's id
	void EmotePlay(int32 Key, const JeebAnim::FInput& In, FPose& B, float& OutBlend);
	float EmotePrevT = 0.f, EmoteRestSole = -1.f;
	void SaluteToVisor(FPose& B);   // the salute's hand up to the visor (jeeb.Knight.SaluteLift)
	void CastPose(const JeebAnim::FInput& In, FPose& B, float& OutBlend);   // a wand's or staff's cast (KnightAnimatorCast.cpp, 2026-11-18)
	void StaffCarry(const JeebAnim::FInput& In, FPose& B, int32 Act, float Dt);   // the staff held upright at his side, standing, walking and running (KnightAnimatorCast.cpp)
	float StaffW = 0.f;
	float StaffElbowMean = -1000.f;   // (2026-12-09) the wizard's right elbow's slow mean distance out from his hips while carrying the staff (StaffCarry: ElbowCalm)
	float PhaseTime(const FClip& C, float P) const { return L.PhaseTime(C, P); }
	void Accum(const FPose& P, float W, FPose& Sum, float& SumW) const { L.Accum(P, W, Sum, SumW); }
	void Finish(FPose& Sum, float SumW) const { L.Finish(Sum, SumW); }
	void TurnInMesh(FPose& P, int32 B, const FQuat& Q) const { L.TurnInMesh(P, B, Q); }
	FVector BonePos(const FPose& P, int32 B, FQuat* OutRot = nullptr) const { return L.BonePos(P, B, OutRot); }
	void Overlay(FPose& Into, const FPose& O, float Upper, float Lower) const { L.Overlay(Into, O, Upper, Lower); }

	// the layers
	void Locomotion(float Dt, const FInput& In, FPose& Out);
	void Overlays(float Dt, const FInput& In, FPose& B);
	void Inertialize(const FPose& Target, FPose& Out, float Dt);
	void StartBlend(const FPose& Target, float Seconds, float HandSeconds = 0.16f, float LegSeconds = 0.f);
	void KeepTipUp(FPose& P, const FInput& In, float Dt);
	void GreatGripLine(FPose& P, const FInput& In, float Dt);
	void LevelCut(FPose& B, int32 Kind, float W, float HandWant, float TipWant, float Dt);
	void ToolHeadClear(FPose& P, const FInput& In) const;
	void LiftDraggedFeet(FPose& P, const FInput& In, float Dt);
	void HandsOffThighs(FPose& P, const FInput& In, float Dt);
	float ThighOut[2] = { 0.f, 0.f };   // HandsOffThighs: each arm's eased outward turn (degrees)
	float BroomHandW = 0.f, BroomLeanW = 0.f;   // BroomHands: how much the hands are on the broom, and the forward lean (eased)
	void GripAuto(const FInput& In, FPose& P, float Dt);   // (2026-12-05, GripSolver.cpp) jeeb.Grip.Auto: fists placed on measured grip lines
	void BroomHands(FPose& P, const FInput& In, float Dt);   // (2026-11-24) both hands on the broom handle; sprinting, leaning forward over it
	float ThighLogT = 0.f, ThighMin[2] = { 1e4f, 1e4f }, ThighMinRaw[2] = { 1e4f, 1e4f };
	void BowArmOut(FPose& P, const FInput& In, float Dt);   // the resting bow's arm held a little out from his body, the bow still in the fist
	void BowFistTurn(FPose& P, const FInput& In);   // the resting bow held steady at the wrist: the string stays up the inside of the forearm whatever the clip does with the hand
	float BowArmDeg = 0.f;   // BowArmOut: degrees the arm was opened this frame (JEEBBOWGAP)
	float BowArmW = 0.f;   // BowArmOut: how far it is on (eased)
	void LogBowGap(const FPose& P, const FInput& In, float Dt);   // test pictures: the resting string's gaps to his hip and forearm (JEEBBOWGAP)
	float BowGapT = 0.f, BowGapMin[2] = { 1e4f, 1e4f };
	void ExtendArm(FPose& P, float Deg, float W) const;
	void TwoHandTool(FPose& P, const FInput& In, float Dt);
	int32 ChooseAction(float Dt, const FInput& In, FPose& B, float& OutBlend);
	float MoveClipTime(const JeebAnim::FMove& M, float U, float UHit, float UFollow) const;
	bool PlayAt(const TCHAR* MoveName, float T, float Speed, FPose& InOut, float* OutBlend);

	UPoseableMeshComponent* Comp = nullptr;
	// The troll (2026-11-19): Comp is the knight's mesh, hidden, still carrying the pose; TrollComp is the troll's own mesh, under Comp,
	// each bone turned by as much as ours has turned from the bind pose (TrollPose)
	UPoseableMeshComponent* TrollComp = nullptr;
	TArray<FTransform> TrollRefP;   // the troll mesh's own skeleton, kept on every machine (MakeTrollRig): each bone's bind place under its parent
	TArray<int32> TrollPar;         // ... and its parent
	TArray<int32> TrollFrom;        // per troll mesh bone: our bone it follows (INDEX_NONE: rides on its parent)
	TArray<FQuat> TrollRestK;       // per troll mesh bone: its bind turn, in our mesh's space
	TArray<FVector> TrollCurlAxis;  // per troll mesh bone: a finger or thumb bone's curl axis in its own frame (zero: not one; 2026-12-06, Tools/troll_fingers.py)
	TArray<int8> TrollCurlHand;     // ... and its hand: 0 right, 1 left; +2 for a thumb (-1 none)
	FQuat TrollQ = FQuat::Identity; // the troll mesh's space in ours
	bool bTrollMirror = false;     // ... seen in a mirror (imported mirrored)
	FTransform TrollRel;           // the troll mesh's place on the knight's (unseen) mesh
	// (2026-12-09, owner, a repeat: club, rock and sack "not in his hand") What each hand holds is fitted to his real finger bones as they
	// are drawn (TrollPose, jeeb.Troll.GripFit): the fingers curl until the circle through their three joints is the held thing's own
	// radius plus the finger's thickness, the hand turns so the fingers' curl axis lies along the handle, and the thing's grip point is put
	// at that circle's middle (the pocket). Mesh space. Type: 0 nothing fitted, 1 a handle, 2 a ball (the rock), 3 a neck (the sack).
	struct FTrollGrip { bool bOk = false; uint8 Type = 0; FVector C = FVector::ZeroVector, Axis = FVector::UpVector, Wrist = FVector::ZeroVector; float R = 0.f, Want = 0.f, Curl = 0.f, Turn = 0.f, Bend = 0.f, Roll = 0.f; };
	FTrollGrip TrollGrip[2];
	int32 TrollHeldKind = -1; float TrollHeldScale = 1.f;   // (what the right hand's fit was made for)
	int32 TrollHandM[2] = { INDEX_NONE, INDEX_NONE }, TrollFingM[2][3] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE } }, TrollThumbM[2][3] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE } };
	float TrollFitW[2] = { 0.f, 0.f }, TrollFitKey[2] = { -1.f, -1.f }, TrollFitDeg[2] = { 0.f, 0.f }, TrollFitThumb[2] = { 0.f, 0.f }; uint8 TrollFitType[2] = { 0, 0 };
	FVector MeshToWorld(const FVector& P) const;
public:
	const FTrollGrip& TrollGripOf(int32 Side) const { return TrollGrip[Side & 1]; }   // (the pose check reads it)
	FVector TrollGripWorld(int32 Side) const { return MeshToWorld(TrollGrip[Side & 1].C); }
	FTransform RightGripRigWorld() const;   // WristR as the rig file has it (the pose check's before number; nothing in the game rides it now)
	void MakeTrollRig();   // the troll mesh's skeleton with no mesh: every machine, the server too (his drawn joints, the club's grip and its hit boxes)
private:
	void MakeTrollMesh(AActor* Owner);
	// The wizard (2026-11-21, KnightAnimatorWizard.cpp): the knight's bones and clips as they are. Comp carries the pose with every section hidden;
	// WizComp (/Game/Wizard/SK_Wizard, on the suit's skeleton) follows it and shows the slots of what he wears (Tools/wizard_export.py).
	bool bWizard = false, bWizBook = false;
	bool bWizWorn[JeebAnim::Piece_Count] = {};
	class USkeletalMeshComponent* WizComp = nullptr;
	void MakeWizardMesh(AActor* Owner);
	void RefreshWizard();
	void PitWeights(TMap<FName, float>& Curves) const;   // (2026-12-09) the armpit corrective keys by the upper arms' swing (KnightAnimatorWizard.cpp)
public:
	void SetWizard() { bWizard = true; }
	bool bWizHatOff = false;   // (test pictures, jeeb.Test.WizDo hatoff/haton, 2026-12-09)
	void SetWizardHatShown(bool bOn) { bWizHatOff = !bOn; RefreshWizard(); }
	bool WizardHatShown() const { return bWizard && bWizWorn[JeebAnim::Piece_Helmet] && !bWizHatOff; }
	bool IsWizard() const { return bWizard; }
	void SetWizardBook(bool bOn) { if (bWizBook != bOn) { bWizBook = bOn; RefreshWizard(); } }
	class USkeletalMeshComponent* WizardMesh() const { return WizComp; }
private:
	void TrollPose(const JeebAnim::FInput& In, float Dt, bool bDraw);
	void TrollPunch(const JeebAnim::FInput& In, FPose& B, float& OutBlend);
	void TrollBareGuard(const JeebAnim::FInput& In, FPose& B);   // block with the bare left forearm raised (no shield)
	float TrollClubSwing(const JeebAnim::FInput& In, FPose& B, float& OutBlend, bool b2);   // the troll's club blows; returns 1 (the left hand holds the haft)
	void TrollClubCarry(const JeebAnim::FInput& In, FPose& B);   // at ease, the club carried on his right shoulder, head up (2026-11-29)
	void TrollStandTall(FPose& B, float LeanDeg, float W);       // his trunk measured and turned upright: the swing's base (2026-11-29)
	void TrollArmsClear(const JeebAnim::FInput& In, FPose& B);   // both arms kept outside his trunk, the club wrist kept from bending back (2026-12-05)
	bool TrollFootLockOn() const;
	void TrollGaitFeet(FPose& B, const FVector& Direction, float Speed, float Run, float Weight);
	void TrollStride(FPose& B, float Mul, const FVector& DirM, float Speed, float Dt);   // his longer strides at a slower step rate (2026-12-02, KnightAnimatorTroll.cpp)
	void TrollClubClear(FPose& B);   // the troll's right hand pushed out until the held club clears his belly (the knight's cuts on his body)
	bool bTrollOldSwing = false;     // (test builds, -TrollOldSwing: the 2026-11-21 two-handed club blows)
	bool bTrollKnightSwing = false;  // (test builds, -TrollKnightSwing: the knight's own sword cuts on him, as 2026-11-22/23)
	void TrollSwingOneHand(const JeebAnim::FInput& In, FPose& B, float& OutBlend, bool b2);   // the troll's own one-handed blows (2026-11-24): club and broadsword
	void TrollSwingUpright(FPose& B, const FPose& Before, const FPose& Clip, float U = -1.f, float From = 0.3f, float To = 0.8f, float UEnd = 1.4f, bool b2 = false);   // the blow's trunk on an upright base, the club kept on the clip's path (2026-12-08); U..UEnd: the weight into the blow (jeeb.Troll.SwingWeight, 2026-12-09)
	void TrollHunchLog(const JeebAnim::FInput& In);   // test pictures: his lean, neck and head height in the blows (JEEBHUNCH)
	float TrollHaftW = 0.f; bool bTrollHaft = false;   // (the left fist closes on the club's haft while a club blow plays)
	float TrollLeapAir(const JeebAnim::FInput& In, FPose& B);   // returns how far the knees tuck (0..1)
	// The troll's throwing rocks and his own armour (2026-11-22, KnightAnimatorTrollThrow.cpp)
	void TrollThrow(const JeebAnim::FInput& In, FPose& B, float Dt);   // the wind-up and the overarm throw, laid over whatever he is doing
	void FishCastOver(const JeebAnim::FInput& In, FPose& B, float Dt);   // (2026-12-09) the fishing pole's wind-up and overhead cast, laid over whatever he is doing (KnightAnimatorFish.cpp)
	float FishW = 0.f; uint8 FishModeKept = 0; float FishTKept = 0.f, FishCKept = 0.f;
	void TrollSackHand(const JeebAnim::FInput& In, FPose& B);          // the left fist held a little out and forward, round the sack's neck
	float TrollThrowW = 0.f;   // how far the throw's pose is on (eased)
	float TrollSackW = 0.f;    // how far the sack's carrying arm is on (eased; 2026-11-24)
	float TrollStrideDrop = 0.f;
	float TrollCarryWant = 0.f, TrollCarryW = 0.f;   // the club carried at ease: how far the carry's slide along the club is in (eased, RightGripWorld)
	void TrollLogLine(const FInput& In);   // test: jeeb.Test.TrollLog
	FVector TrollAt(const FPose& P, int32 E) const;   // where joint E is on the troll's own drawn mesh for pose P (our mesh space); the rig file's joints (BonePos) sit elsewhere
	void TrollReach(FPose& P, int32 Upper, int32 Mid, int32 End, const FVector& Target, const FVector& Hint);   // ReachTo on the mesh's own joints
	float TrollRestArmWant = 0.f, TrollRestArmW = 0.f;   // the free arm hung at rest (eased): TrollArmsClear leaves it where the rest pose put it
	FVector TrollHoldStep = FVector::ZeroVector; float TrollHoldDrop = 0.f; uint64 TrollHoldFrame = 0;   // (the blows' step and lunge, held and eased back: jeeb.Troll.SwingWeight Hold, 2026-12-09)
	FQuat TrollClubHandQ = FQuat::Identity, TrollClubHandTurn = FQuat::Identity; float TrollClubHandW = 0.f; uint64 TrollClubHandFrame = 0;   // (a weighted blow: the club hand's turn TrollArmsClear gives the body without the weight, 2026-12-09)
	FVector TrollBind[JeebAnim::B_Count]; bool bTrollBind = false;   // his mesh's joints at the bind pose (TrollAt), measured once
	void CacheTrollBind();
	void TrollIdleTall(FPose& B, const FClip& Clip);   // the mutant idle stood up: hips raised, knees straightened, chest up (2026-12-05)   // cm his hips are sunk for the long stride (eased)
	FVector TrollPlantPrev = FVector::ZeroVector; int32 TrollPlantFoot = -1; float TrollSlideSum = 0.f, TrollSlideT = 0.f; int32 TrollSlideN = 0;   // (the foot-slide log)
	FVector TrollLockAt[2] = { FVector::ZeroVector, FVector::ZeroVector }; FVector TrollLiftOff[2] = { FVector::ZeroVector, FVector::ZeroVector }; bool TrollLocked[2] = { false, false }; float TrollLiftT[2] = { 9.f, 9.f }; float TrollContact[2] = { 0.f, 0.f }; float TrollCycleRate = 1.f;   // (the planted-foot lock, TrollStride, 2026-12-06)
	uint8 TrollThrowMode = 0; float TrollThrowT = 0.f, TrollThrowC = 0.f;   // the wind-up or throw being shown, kept while its pose fades out (2026-11-24)
	FTransform TrollFistWorld(bool bLeft, float AlongBlade) const;   // the hole of his drawn fist, from his own mesh's hand bone
	void WearTroll(int32 Piece, int32 Tier);
	FString TrollChestLook; bool TrollChestLookChanged() const;   // (jeeb.Troll.ChestLook as last applied to the chest plate's iron)
	class USkeletalMeshComponent* TrollArmourComp = nullptr;   // /Game/TrollKit/SK_TrollArmour: follows TrollComp's bones, one section per piece
	int32 TrollArmourMat[JeebAnim::Piece_Count] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };   // each piece's iron slot
	int32 TrollSoftMat[JeebAnim::Piece_Count] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };    // ... and its leather and fur slot
	UMaterialInstanceDynamic* TrollArmourMid[JeebAnim::Piece_Count] = {};
public:
	FTransform TrollLeftFistWorld() const;   // the troll's left fist (for the sack), from his own mesh
	FTransform TrollRightFistWorld() const;  // ... his right fist (the rock in hand)
	FTransform TrollRightHoleWorld() const { return TrollFistWorld(false, 0.f); }  // ... his right fist's hole with nothing moved for the rock (where a held club goes; 2026-12-06)
private:
	class USkeletalMeshComponent* UnderComp = nullptr;  // the mail always under the armour, so plate never looks hollow: follows Comp's bones
	class USkeletalMeshComponent* BareComp = nullptr;   // the mail body under empty slots: follows Comp's bones (made when a slot is first empty)
	bool bBare[JeebAnim::Piece_Count] = {};
	int32 WornTiers[JeebAnim::Piece_Count] = { -1, -1, -1, -1, -1 };
	int32 WornStyles[JeebAnim::Piece_Count] = {};
	class USkeletalMeshComponent* DarkComp = nullptr;   // the Dark Plate set (2026-11-21): follows Comp's bones, made when a piece of it is first worn
	int32 DarkMat[JeebAnim::Piece_Count] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	UMaterialInstanceDynamic* DarkMid[JeebAnim::Piece_Count] = {};
	void ShowDark(int32 Piece, bool bShow);
	static void ShowDarkSection(class USkeletalMeshComponent* C, int32 Mat, bool bShow);
	// (2026-12-05, playtest crash on respawn) ShowMaterialSection only when the section's hidden flag really changes: the engine call always
	// marks the render state dirty, so a death's kit re-wear rebuilt the troll's and his armour's render state on every respawn (KnightAnimator.cpp)
	static void ShowSection(class USkinnedMeshComponent* C, int32 Mat, int32 Section, bool bShow, int32 Lod);
	FLinearColor PieceShade[JeebAnim::Piece_Count] = { FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White };
	void ShowBare(int32 Piece, bool bShow);
	int32 PieceMat[JeebAnim::Piece_Count];
	UMaterialInstanceDynamic* PieceMid[JeebAnim::Piece_Count];
	FTransform ToWorld = FTransform::Identity;      // the game's frame in the world (feet, facing)

	FPose Scratch, ScratchSum, Base, Over, Final, PrevFinal;
	bool bHavePrev = false;
	float PrevDt = 1.f / 60.f;

	// inertial blend
	TArray<FVector> OffRot, OffRotV;
	FVector OffHip = FVector::ZeroVector, OffHipV = FVector::ZeroVector;
	float BlendT = 0.f, BlendLambda = 20.f, BlendLambdaHand = 20.f, BlendLambdaLegs = 20.f;
	float TipHeading = 0.f, SweepHeading = 0.f, SweepAt = -10.f;   // (which way the blade points across the floor: KeepTipUp, the low sweep)
	bool bBlending = false;
	int32 StateKey = -1;

	// locomotion
	float Phase = 0.f;
	float SmSpeed = 0.f;
	float LegsW = 1.f, LegsAt = -10.f, PlayDt = 0.f;   // (a move's legs mode changes slowly: PlayAt)
	float FootLift[2] = { 0.f, 0.f }, LiftWindow = 0.f;
	FVector FootPrev[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float DirF = 1.f, DirR = 0.f;
	bool bMoving = false;
	bool bPhaseLeft = true;
	FQuat LocoHand = FQuat::Identity;
	bool bLocoHand = false;
	float IdleT = 0.f;
	float Time = 0.f;
	float YawNow = 0.f;

	// the action running now
	float ActionT = 0.f;
	int32 LastActionKey = 0;
	float PrevStun = 0.f;
	int32 HitPick = 0;
	float LandT = 10.f;
	float LandFor = 0.f;
	float AirT = 0.f;
	float ShakePhase = 0.f;  // the charged smash's tremble
	float ShieldArmW = 0.f;  // how far the left arm is in its shield pose
	float WizHoldW = 0.f;    // how far the left arm is in its off-hand pose (the wizard's book, ball or pipe)
	float CutHeading = 0.f, CutAt = -10.f;   // (which way the blade points across the floor: LevelCut)
	float JabStepT = 0.f;    // (seconds left of a stance change between the two jabs: the moving boot lifts higher, LiftDraggedFeet)
	float GreatW = 0.f, GreatLineW = 0.f;   // the big sword: how far the left hand is on the grip, and how far the blade follows the line through his fists
	float TwoHandW = 0.f;    // how far the left hand is on the tool's haft
	float CrossW = 0.f;      // how far the left hand is on the crossbow's stock
	float FistW[2] = { 0.f, 0.f };   // how far each hand (0 right, 1 left) is closed into a fist: the morph targets FistR / FistL (Tools/knight_fist.py)
	void SetFists(const FInput& In, float Dt);
	float ToolRoll = 0.f;    // how far the tool has rolled in the fist about its haft (radians)
	int32 ToolKind = 0;      // the tool being worked with
	float AirLegs = 1.f;     // how fast the stride goes: half its pace in the air
	float AirShare = 0.f;    // how far the knees have come up in the air
	float FallShare = 0.f;   // how far into the falling pose (long falls)
	float PeakFall = 0.f;
	bool bWasAir = false;
	bool bLandHard = false;
	float LandStrength = 1.f;    // how far the knees take this landing, by how fast he came down
	int32 LastBowKey = 0;
	float PlayLift = 0.f;        // raises the next PlayAt's hips (cm): the floor clips sink his boots
	int32 HitSerial = 0;
	bool bWasDown = false;
	bool bFallPushed = false;
	float RiseLeft = 0.f;
	bool bRollBack = false;
	float CombatT = 0.f;         // seconds left on guard after a fight
	bool bOnGuard = false;
	float PlayUpper = 1.f, PlayLower = 1.f;   // the next PlayAt's weights
	float PlayKeepOffArm = 0.f;   // the next PlayAt leaves this share of the left arm as it was (clips made for an empty off hand fling it, and he has a shield on it)
	FVector LogPrevL = FVector::ZeroVector, LogPrevR = FVector::ZeroVector;

	// free climbing and the mantle (KnightAnimatorClimb.cpp)
	struct FWallStat { FVector H0 = FVector::ZeroVector, H1 = FVector::ZeroVector; float MeanHipZ = 100.f, MeanHipY = 0.f, HandFwd = 40.f, Start0Y = 0.f, Start0Z = 95.f, End1Y = 0.f, End1Z = 95.f, AlignYaw = 0.f; };
	TMap<int32, FWallStat> WallStats;
	const FWallStat& WallStat(int32 Key);
	static const TCHAR* WallRow(int32 Key);
	int32 WallKey(float Dt, const JeebAnim::FInput& In);
	void WallPlay(int32 Key, const JeebAnim::FInput& In, FPose& B, float& OutBlend);
	// swimming (2026-11-13, KnightAnimatorSwim.cpp): keys 92 treading water, 93 swimming, 95 drowning
	int32 SwimKey(float Dt, const JeebAnim::FInput& In);
	void SwimPlay(int32 Key, const JeebAnim::FInput& In, FPose& B, float& OutBlend);
	float SwimMeanHip(const TCHAR* Row, float& OutY);
	TMap<FString, FVector2D> SwimHipStats;
	int32 SwimMoveKey = 92;
	float SwimSlowT = 0.f, SwimPhase = 0.f, SwimHipZ = -1.f, SwimPitch = 0.f, SwimDrownT = 0.f;
	void MantleFeetClear(const JeebAnim::FInput& In, FPose& B);   // a mantle: lifts the body so no foot or toe is inside the obstacle's top (In.WallPoint, MantleFar)
	void PlantHands(const JeebAnim::FInput& In, FPose& B) const;   // a vault: both hands pressed onto the top of the fence while he goes over (In.WallPoint)
	// (2026-12-08) feet on the ground on slopes and stairs: a trace under each boot, the hips dropped for the lower one, each leg reaching its
	// own ground, the boot tipped to it. Players' machines only (needs the mesh): the server's pose and hit boxes never see it. jeeb.Knight.FootIK
	void FootIK(const JeebAnim::FInput& In, float Dt);
	float FootIKW = 0.f, FootIKHip = 0.f, FootIKLogT = 0.f;
	float FootIKJit[4] = { 0.f, 0.f, 0.f, 0.f };   // (test builds, -FootIKJitter: last hip and goal offsets, worst frame-to-frame change, time)
	float FootIKG[2] = { 0.f, 0.f };
	FVector FootIKN[2] = { FVector::UpVector, FVector::UpVector };
	void ClimbIK(const JeebAnim::FInput& In, float Dt);   // on the rock: each hand and boot rests on the surface (1.5 cm off), never in it: two-bone reaches, the body eased off the rock if the hands need it
	float ClimbIKW = 0.f, WallIKLogT = 0.f;
	FVector IKSurfP[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector }, IKSurfN[4] = { FVector::BackwardVector, FVector::BackwardVector, FVector::BackwardVector, FVector::BackwardVector };
	FTransform WallFrame(const JeebAnim::FInput& In, const FTransform& Frame, float Dt);
	void WallLog(const JeebAnim::FInput& In, float Dt);
	FVector CurFeet = FVector::ZeroVector, WallActFeet = FVector::ZeroVector, WallOff = FVector::ZeroVector;
	float CurYaw = 0.f, WallPhase = 0.f, WallGrabT = 0.f, WallLogT = 0.f, MantleLift = 0.f;
	int32 WallMoveKey = 81;
	FQuat WallTilt = FQuat::Identity;
	FTransform WallRel = FTransform::Identity;
	FVector WallLogPrev[4];
	float WallLogSlip[4] = { 1e6f, 1e6f, 1e6f, 1e6f };   // (the slowest each limb slid along the rock in the log's last tenth of a second)
	float WallExitLeft = 0.f, WallExitBlend = 0.f;   // (just off a climb or a mantle: the slowest blend any key change may use, for this long)
	float BackLineW = 0.f;   // (0..1: how much what is on his back follows the back's line instead of the top of the spine, ChestWorld)
	float WallModeT = 0.f; uint8 WallModePrev = 0;   // (how long the climb or mantle mode has been the one it is: the stand on top after a climb-up comes after its ActDur)
};
