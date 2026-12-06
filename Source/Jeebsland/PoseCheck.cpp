// -PoseCheck (2026-12-05, owner: "you seem to have a lot of trouble with 3d spatial things like making sure hands are on weapons"): numbers, not
// pictures. Drives the real animator (FKnightAnimator, the same code every machine runs) offscreen through every scenario a character has (idle,
// walk, run, attacks, block, bow draw, chop, mine, fish, drink, broom, torch, the troll's carry, throw and sack, sitting) with every item it holds,
// frame by frame at 60 fps, and measures each frame against the limits in Tuning.ini [PoseCheck]: fists on their grips, wrists, elbows and knees,
// the standing balance (ankles under the hips, head over the chest), fists and held items inside the body, planted feet sliding. Runs twice, with
// jeeb.Grip.Auto 0 (the old offsets) and 1 (GripSolver.cpp), and writes Saved/PoseCheck/<tag>_report.txt (grouped: one line per scenario and rule,
// with how many frames fail, the worst number and its frame), <tag>_fails.csv (one line per failing frame) and report.txt (both summaries).
//   UnrealEditor.exe Jeebsland.uproject /Game/Field -server -nullrhi -PoseCheck [-GripMeasure]      (Tools/pose_check.sh)
// Goblins are not covered: they are UNpcAnimInstance people (Goblins.cpp), not this animator, and hold nothing.
#include "PoseCheck.h"
#include "KnightAnimator.h"
#include "GripSolver.h"
#include "HitBoxes.h"
#include "Inventory.h"
#include "KnightDesign.h"
#include "JeebTuning.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "AnimationRuntime.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

using namespace JeebAnim;
using namespace JeebItems;

namespace
{
	enum EWho : uint8 { WKnight = 1, WWizard = 2, WTroll = 4 };
	const TCHAR* WhoName(uint8 W) { return W == WTroll ? TEXT("troll") : W == WWizard ? TEXT("wizard") : TEXT("knight"); }

	// What the scenario holds and does
	enum EDo : uint8 { DIdle, DWalk, DRun, DSprint, DJab1, DJab2, DBlock, DBowDraw, DChop, DMine, DFish, DDrink, DBroom, DBroomSprint, DTorch, DSit, DRockWind, DRockThrow, DSack, DCast, DCount };
	const TCHAR* DoName[DCount] = { TEXT("idle"), TEXT("walk"), TEXT("run"), TEXT("sprint"), TEXT("jab1"), TEXT("jab2"), TEXT("block"), TEXT("bow draw"), TEXT("chop"), TEXT("mine"), TEXT("fish"),
		TEXT("drink"), TEXT("broom"), TEXT("broom sprint"), TEXT("torch idle"), TEXT("sit"), TEXT("rock wind-up"), TEXT("rock throw"), TEXT("sack carry"), TEXT("cast") };
	bool Standing(EDo D) { return D == DIdle || D == DBlock || D == DTorch || D == DSack; }

	struct FGroup { int32 N = 0; float Worst = 0.f; int32 WorstFrame = 0; FString Unit; };
	struct FRun
	{
		TMap<FString, FGroup> Groups;   // "who | scenario | item | rule"
		TMap<FString, int32> ByRule;
		FString Csv;
		int32 Frames = 0;
	};

	void Fail(FRun& R, const FString& Who, const FString& Scen, const FString& Item, const TCHAR* Rule, int32 Frame, float Val, const TCHAR* Unit)
	{
		const FString Key = FString::Printf(TEXT("%-6s | %-13s | %-11s | %s"), *Who, *Scen, *Item, Rule);
		FGroup& G = R.Groups.FindOrAdd(Key);
		if (G.N == 0 || FMath::Abs(Val) > FMath::Abs(G.Worst)) { G.Worst = Val; G.WorstFrame = Frame; }
		++G.N; G.Unit = Unit;
		R.ByRule.FindOrAdd(Rule)++;
		R.Csv += FString::Printf(TEXT("%s,%s,%s,%s,%d,%.2f\n"), *Who, *Scen, *Item, Rule, Frame, Val);
	}

	float SegDist(const FVector& P, const FVector& A, const FVector& B)
	{
		return float(FVector::Dist(P, FMath::ClosestPointOnSegment(P, A, B)));
	}
	float LineDist(const FVector& P, const FVector& O, const FVector& D)
	{
		const FVector V = P - O;
		return float((V - D * FVector::DotProduct(V, D)).Size());
	}

	// our bones -> the drawn mesh's bones, and each one's bind-pose transform in the world (the mesh's own reference pose, placed where the mesh is)
	void MapMesh(const FKnightAnimator& A, const FClipLib& L, bool bTroll, UPoseableMeshComponent* M, TArray<int32>& MB, TArray<FTransform>& BindT)
	{
		MB.Init(INDEX_NONE, B_Count); BindT.SetNum(B_Count);
		const USkinnedAsset* As = M ? M->GetSkinnedAsset() : nullptr;
		FPose R0; R0.Rot = L.RefRot; R0.Hip = L.RefPos[L.Bone[Hips]];
		for (int32 b = 0; b < B_Count; ++b)
		{
			const int32 Sk = L.Bone[b];
			const FString N = bTroll ? (L.TrollBone.IsValidIndex(Sk) ? L.TrollBone[Sk] : FString()) : L.BoneName[Sk];
			if (As && !N.IsEmpty()) MB[b] = M->GetBoneIndex(FName(*N));
			BindT[b] = MB[b] != INDEX_NONE ? FAnimationRuntime::GetComponentSpaceTransformRefPose(As->GetRefSkeleton(), MB[b]) * M->GetComponentTransform() : L.BindInGame(R0, b);
		}
	}
	// once per character: how far the rig the animator solves on (FClipLib, TrollRig.csv for the troll) sits from the drawn joints, this frame
	void RigVsDrawn(FRun& R, const FKnightAnimator& A, const FString& Who, EDo Do, int32 Kind, UPoseableMeshComponent* M, const TArray<int32>& MB)
	{
		static TSet<FString> Done;
		if (!M || Do != DIdle || Done.Contains(Who)) return;
		Done.Add(Who);
		for (int32 b = 0; b < B_Count; ++b)
		{
			if (MB[b] == INDEX_NONE) { R.Csv += FString::Printf(TEXT("%s,rig vs drawn,%d,no drawn bone,0,0\n"), *Who, b); continue; }
			const float D = float(FVector::Dist(A.BoneAt(b), M->GetBoneTransform(MB[b]).GetLocation()));
			UE_LOG(LogTemp, Display, TEXT("JEEBPOSE joints %s %d %s rig %s drawn %s"), *Who, b, *M->GetBoneName(MB[b]).ToString(), *A.BoneAt(b).ToString(), *M->GetBoneTransform(MB[b]).GetLocation().ToString());
			if (D > 2.f) Fail(R, Who, TEXT("idle (rig)"), FString::Printf(TEXT("joint %d"), b), TEXT("rig joint off drawn joint"), 0, D, TEXT("cm"));
		}
	}
	// the wrist's bend on the drawn bones: Flex > 0 toward the palm, < 0 bent back; Dev sideways
	void DrawnWrist(const FVector& Fore, const FTransform& Hand, const FVector& ForeB, const FTransform& HandB, const FVector& HoleLocal, float& Flex, float& Dev)
	{
		const FVector Al = HandB.InverseTransformVectorNoScale(HandB.GetLocation() - ForeB).GetSafeNormal();
		const FVector Pm = (HoleLocal - Al * FVector::DotProduct(HoleLocal, Al)).GetSafeNormal();
		const FVector Sd = FVector::CrossProduct(Al, Pm);
		const FVector F = Hand.InverseTransformVectorNoScale(Hand.GetLocation() - Fore).GetSafeNormal();
		Flex = FMath::RadiansToDegrees(FMath::Atan2(-float(FVector::DotProduct(F, Pm)), float(FVector::DotProduct(F, Al))));
		Dev = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(float(FVector::DotProduct(F, Sd)), float(FVector::DotProduct(F, Al)))));
	}

	struct FScen { EDo Do; int32 Kind; uint8 Who; };

	void RunOne(FRun& R, uint8 Who, EDo Do, int32 Kind, AActor* Owner)
	{
		const bool bTroll = Who == WTroll;
		FKnightAnimator A(bTroll);
		if (!A.IsReady()) return;
		if (Who == WWizard) A.SetWizard();
		// (the DRAWN mesh: every joint below is read off its component-space bones, never the rig file (TrollRig.csv, which sits up to 11 cm off the troll's drawn joints))
		if (Owner) A.MakeMesh(Owner, Owner->GetRootComponent());
		UPoseableMeshComponent* M = A.Mesh();   // (the troll: his own drawn mesh, not the hidden knight mesh carrying the rig pose)
		const FClipLib& L = bTroll ? FClipLib::GetTroll() : FClipLib::Get();
		const JeebTune::FValues& V = JeebTune::V();
		const FString WhoS = WhoName(Who), Scen = DoName[Do];
		const FString Item = Do == DBroom || Do == DBroomSprint ? TEXT("broom") : Do == DRockWind || Do == DRockThrow ? TEXT("rock") : Do == DSack ? TEXT("sack")
			: Do == DDrink ? TEXT("potion") : Kind >= 0 ? FString(JeebItems::KindName(Kind)) : TEXT("empty");
		const float Dt = 1.f / 60.f, Dur = Do == DIdle || Do == DSit ? 4.f : 3.f, Warm = 0.7f;
		FVector Feet = FVector::ZeroVector;
		float FootMin[2] = { 1e9f, 1e9f };
		// (first pass: each foot's lowest height in this scenario, so "planted" means near its own floor)
		struct FFr { FVector Foot[2]; };
		TArray<FFr> Frames;
		const JeebGrip::FGrip* Grip = Do == DBroom || Do == DBroomSprint ? JeebGrip::Find(TEXT("Broom")) : Do == DRockWind || Do == DRockThrow ? JeebGrip::Find(TEXT("TrollRock"))
			: Do == DSack ? JeebGrip::Find(TEXT("RockSack")) : Do == DTorch ? JeebGrip::Find(TEXT("Torch")) : Kind >= 0 ? JeebGrip::ForKind(Kind, bTroll) : nullptr;
		TArray<int32> MB; TArray<FTransform> BindT; bool bMap = false; FVector HoleBind[2]; bool bHole[2] = { false, false };
		int32 Frame = 0;
		for (float T = 0.f; T < Dur; T += Dt, ++Frame)
		{
			FInput In;
			In.Kind = Kind;
			const float Spd = Do == DWalk ? 200.f : Do == DRun ? V.WalkSpeed : Do == DSprint ? V.SprintSpeed : Do == DBroomSprint ? 1200.f : 0.f;
			In.Vel = FVector(Spd, 0.f, 0.f);
			switch (Do)
			{
			case DJab1: In.Move = EMove::Jab1; In.MoveU = FMath::Fmod(T, 0.6f) / 0.6f; break;
			case DJab2: In.Move = EMove::Jab2; In.MoveU = FMath::Fmod(T, 0.6f) / 0.6f; break;
			case DBlock: In.BlockAlpha = 1.f; break;
			case DBowDraw: In.BowMode = 1; In.BowT = FMath::Fmod(T, 1.5f); In.BowAimAlpha = 1.f; In.BowDrawFor = 1.f; break;
			case DChop: case DMine: In.bSwinging = true; In.SwingU = FMath::Fmod(T, 1.2f) / 1.2f; break;
			case DFish: In.bFishing = true; break;
			case DDrink: In.bDrinking = true; In.DrinkU = FMath::Fmod(T, 2.f) / 2.f; break;
			case DBroom: case DBroomSprint: In.bBroom = true; In.bMounted = true; In.bBroomSprint = Do == DBroomSprint; In.BroomPitch = 6.f; break;
			case DTorch: In.bTorchHold = true; In.bWizHold = true; break;
			case DSit: In.bSitting = true; break;
			case DRockWind: In.RockMode = 1; In.RockU = FMath::Min(1.f, T / 1.5f); break;
			case DRockThrow: In.RockMode = 2; In.RockT = FMath::Fmod(T, 1.f); In.RockU = 1.f; break;
			case DSack: In.bRockSack = true; break;
			case DCast: In.Move = EMove::Cast; In.MoveU = FMath::Fmod(T, 0.8f) / 0.8f; break;
			default: break;
			}
			Feet += In.Vel * Dt;
			In.bShotLog = true;   // (the mesh is posed every frame though nothing renders it)
			A.Update(Dt, In, Feet, 0.f);
			if (T < Warm) continue;
			++R.Frames;
			if (!bMap) { MapMesh(A, L, bTroll, M, MB, BindT); bMap = true; RigVsDrawn(R, A, WhoS, Do, Kind, M, MB); }
			auto JT = [&](int32 b) { return M && MB[b] != INDEX_NONE ? M->GetBoneTransform(MB[b]) : A.BoneWorld(b); };
			auto J = [&](int32 b) { return JT(b).GetLocation(); };
			// 1) fists on their grips
			const bool bRightHolds = !In.Stowed() && !In.bSitting && !In.bDrinking && (IsWeaponKind(Kind) && !(IsDrawnBow(Kind) && In.BowMode != 1)) && Do != DRockWind && Do != DRockThrow;
			const bool bLeftHolds = Do == DTorch || Do == DSack || IsDrawnBow(Kind) || Do == DBroom || Do == DBroomSprint;
			auto HoleW = [&](int32 Side, FVector* Ax) { if (bTroll && M) { const FTransform F = Side == 0 ? A.TrollRightHoleWorld() : A.TrollLeftFistWorld(); if (Ax) *Ax = F.GetRotation().GetAxisX(); return F.GetLocation(); } FVector a; const FVector H = JeebGrip::HoleInHand(L, Side, &a); const FTransform B = JT(Side == 0 ? RHand : LHand); if (Ax) *Ax = B.TransformVectorNoScale(a).GetSafeNormal(); return B.TransformPosition(H); };
			if (Do == DBroom || Do == DBroomSprint)
			{
				const float Pr = FMath::DegreesToRadians(In.BroomPitch);
				const FVector Dir(FMath::Cos(Pr), 0.f, FMath::Sin(Pr));
				const FVector Seat = A.BoneAt(Hips) + FVector(6.f, 0.f, V.BroomSeatUp);
				for (int32 s = 0; s < 2; ++s)
				{
					const float Off = LineDist(HoleW(s, nullptr), Seat, Dir);
					if (Off > V.PalmOff) Fail(R, WhoS, Scen, Item, s == 0 ? TEXT("palm off grip R") : TEXT("palm off grip L"), Frame, Off, TEXT("cm"));
				}
			}
			FVector ItemAt = FVector::ZeroVector, ItemDir = FVector::ZeroVector;
			if (bRightHolds)
			{
				const FTransform G = A.RightGripWorld();
				ItemAt = G.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR));
				ItemDir = G.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
				// (2026-12-06, owner: the carried club "goes through his neck", the resting right hand "through his right shoulder") the troll at ease
				// with a club: the club's line (grip to 105 cm on) against his drawn neck and head joints, and his fist against his right shoulder joint
				if (bTroll && Do == DIdle && JeebItems::IsClubKind(Kind))
				{
					const FVector C0 = ItemAt, C1 = ItemAt + ItemDir * 105.f;
					const float DNeck = SegDist(J(Neck), C0, C1), DHead = SegDist(J(Head), C0, C1);
					const float DSh = float(FVector::Dist(HoleW(0, nullptr), J(RArm)));
					static TSet<FString> Logged;
					if (!Logged.Contains(Item)) { Logged.Add(Item); UE_LOG(LogTemp, Display, TEXT("JEEBPOSE carry %s: club line to neck %.1f cm, to head %.1f cm; fist to right shoulder joint %.1f cm"), *Item, DNeck, DHead, DSh); }
					if (DNeck < 28.f) Fail(R, WhoS, Scen, Item, TEXT("club through neck"), Frame, DNeck, TEXT("cm"));
					if (DHead < 26.f) Fail(R, WhoS, Scen, Item, TEXT("club through head"), Frame, DHead, TEXT("cm"));
					if (DSh < 30.f) Fail(R, WhoS, Scen, Item, TEXT("fist in shoulder R"), Frame, DSh, TEXT("cm"));
				}
				const float Off = LineDist(HoleW(0, nullptr), ItemAt, ItemDir);   // (off the handle's line: a tool may slide in the fist, ToolSlide, and the troll's carried club, CarrySlide)
				if (Off > V.PalmOff) Fail(R, WhoS, Scen, Item, TEXT("palm off grip R"), Frame, Off, TEXT("cm"));
				// the second fist on the haft, where a move puts it there
				const bool bSecond = Do == DChop || Do == DMine || (Kind == K_Broadsword && (Do == DJab1 || Do == DJab2) && !bTroll);
				if (bSecond)
				{
					const float Off2 = LineDist(HoleW(1, nullptr), ItemAt, ItemDir);
					if (Off2 > V.PalmOff) Fail(R, WhoS, Scen, Item, TEXT("palm off grip L"), Frame, Off2, TEXT("cm"));
				}
			}
			// 2) wrists (holding hands), elbows and knees
			for (int32 s = 0; s < 2; ++s)
			{
				if (!(s == 0 ? bRightHolds || Do == DBroom || Do == DBroomSprint || Do == DRockThrow : bLeftHolds)) continue;
				if (!bHole[s]) { HoleBind[s] = JT(s ? LHand : RHand).InverseTransformPosition(HoleW(s, nullptr)); bHole[s] = true; }
				float Fl, Dv; DrawnWrist(JT(s ? LFore : RFore).GetLocation(), JT(s ? LHand : RHand), BindT[s ? LFore : RFore].GetLocation(), BindT[s ? LHand : RHand], HoleBind[s], Fl, Dv);
				if (Fl > V.WristFlex) Fail(R, WhoS, Scen, Item, s ? TEXT("wrist flex L") : TEXT("wrist flex R"), Frame, Fl, TEXT("deg"));
				if (-Fl > V.WristExtend) Fail(R, WhoS, Scen, Item, s ? TEXT("wrist bent back L") : TEXT("wrist bent back R"), Frame, -Fl, TEXT("deg"));
				if (Dv > V.WristDeviate) Fail(R, WhoS, Scen, Item, s ? TEXT("wrist sideways L") : TEXT("wrist sideways R"), Frame, Dv, TEXT("deg"));
			}
			const int32 HJ[4][3] = { { LArm, LFore, LHand }, { RArm, RFore, RHand }, { LUp, LLeg, LFoot }, { RUp, RLeg, RFoot } };
			const TCHAR* HN[4] = { TEXT("elbow backwards L"), TEXT("elbow backwards R"), TEXT("knee backwards L"), TEXT("knee backwards R") };
			for (int32 j = 0; j < 4; ++j)
			{
				// (the middle joint's point off the line from the top joint to the end, in the upper bone's own frame, against the way the front of that bone faced at
				// the bind pose (his forward): a knee points forward, an elbow back. The other way is bending backwards.)
				const FTransform Up = JT(HJ[j][0]); const FVector S0 = Up.GetLocation(), Md = J(HJ[j][1]), En = J(HJ[j][2]);
				const float Deg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct((Md - S0).GetSafeNormal(), (En - Md).GetSafeNormal())), -1.f, 1.f)));
				const FVector Off = Up.InverseTransformVectorNoScale(Md - FMath::ClosestPointOnLine(S0, En, Md));
				const FVector Front = BindT[HJ[j][0]].InverseTransformVectorNoScale(FVector::ForwardVector);
				const float Way = float(FVector::DotProduct(Off, Front)) * (j < 2 ? -1.f : 1.f);
				if (Deg > V.HingeBack && Way < -0.5f) Fail(R, WhoS, Scen, Item, HN[j], Frame, Deg, TEXT("deg"));
			}
			// 3) standing balance (game frame: +X his forward; he faces +X here)
			if (Standing(Do))
			{
				// (2026-12-06: the troll's long feet stand on their middles, not under the ankle: his bind ankles are 9 cm behind his hips and his toe joints
				// 9 cm ahead, his mid-feet under the hips to 0.1 cm; so his support point is half way from ankle to toe joint. The knight's stays the ankle.)
				const FVector Mid = bTroll ? (J(LFoot) + J(RFoot) + J(LToe) + J(RToe)) * 0.25f : (J(LFoot) + J(RFoot)) * 0.5f;
				const FVector Hp = J(Hips);
				const float Ahead = float(Mid.X - Hp.X);
				if (FMath::Abs(Ahead) > V.AnkleAhead) Fail(R, WhoS, Scen, Item, Ahead > 0.f ? TEXT("ankles ahead of hips") : TEXT("ankles behind hips"), Frame, Ahead, TEXT("cm"));
				const float HeadA = float(J(Head).X - J(Spine2).X);
				if (HeadA > V.HeadAhead) Fail(R, WhoS, Scen, Item, TEXT("head ahead of chest"), Frame, HeadA, TEXT("cm"));
			}
			// 4) fists and the held item inside the body (head, trunk, legs: not the arms' own capsules)
			{
				TArray<JeebHit::FCapsule> Caps; A.GatherHurt(Caps);
				auto Depth = [&](const FVector& Pt) { float D = -1e9f; for (const JeebHit::FCapsule& C : Caps) if (C.Zone == JeebHit::Z_Head || C.Zone == JeebHit::Z_Torso || C.Zone == JeebHit::Z_Leg) D = FMath::Max(D, C.R - SegDist(Pt, C.A, C.B)); return D; };
				for (int32 s = 0; s < 2; ++s)
				{
					if (!(s == 0 ? bRightHolds : bLeftHolds)) continue;
					const float D = Depth(HoleW(s, nullptr));
					if (D > V.Inside) Fail(R, WhoS, Scen, Item, s ? TEXT("fist inside body L") : TEXT("fist inside body R"), Frame, D, TEXT("cm"));
				}
				if (bRightHolds && Grip && (Grip->Len > 0.f || Grip->Back > 0.f))
				{
					float Worst = 0.f;
					for (float a = -Grip->Back; a <= Grip->Len; a += 8.f) if (FMath::Abs(a) > 6.f) Worst = FMath::Max(Worst, Depth(ItemAt + ItemDir * a));
					if (Worst > V.Inside) Fail(R, WhoS, Scen, Item, TEXT("item inside body"), Frame, Worst, TEXT("cm"));
				}
			}
			// 5) planted feet (recorded; judged after the scenario, against each foot's own floor)
			Frames.Add({ { J(LFoot), J(RFoot) } });
			for (int32 s = 0; s < 2; ++s) FootMin[s] = FMath::Min(FootMin[s], float(Frames.Last().Foot[s].Z));
		}
		if (Do == DBroom || Do == DBroomSprint || Do == DSit) return;   // (no floor under him)
		// (2026-12-06: the drawn mesh travels with Feet, so a planted foot should stand still; its sweep back under him, against the ground
		// speed, is logged per gait as "footsweep ... ratio" (1 = keeps pace) for Tuning.ini TrollStrideFit*)
		const float GroundV = Do == DWalk ? 200.f : Do == DRun ? (bTroll ? V.TrollWalkSpeed : V.WalkSpeed) : Do == DSprint ? (bTroll ? V.TrollSprintSpeed : V.SprintSpeed) : 0.f;
		float SweepSum = 0.f; int32 SweepN = 0;
		for (int32 f = 1; f < Frames.Num(); ++f)
			for (int32 s = 0; s < 2; ++s)
			{
				const FVector &P0 = Frames[f - 1].Foot[s], &P1 = Frames[f].Foot[s];
				if (P0.Z > FootMin[s] + 2.f || P1.Z > FootMin[s] + 2.f) continue;
				if (Frames[f].Foot[s].Z > Frames[f].Foot[1 - s].Z + 1.f) continue;   // (the lower foot carries him)
				const FVector Vw = (P1 - P0) / Dt;   // (the drawn mesh travels with Feet, so this is the foot on the ground)
				const float Sp = float(FVector(Vw.X, Vw.Y, 0.f).Size());
				SweepSum -= float(P1.X - P0.X) / Dt; ++SweepN;
				if (Sp > V.FootSlide) Fail(R, WhoS, Scen, Item, s ? TEXT("planted foot slides L") : TEXT("planted foot slides R"), int32(Warm * 60.f) + f, Sp, TEXT("cm/s"));
			}
		if (GroundV > 0.f && SweepN > 0)
			UE_LOG(LogTemp, Log, TEXT("JEEBPOSE footsweep %s %s %s ground %.0f planted foot sweeps back %.0f cm/s ratio %.3f (%d foot-frames)"), *WhoS, *Scen, *Item, GroundV, GroundV + SweepSum / SweepN, 1.f + SweepSum / SweepN / GroundV, SweepN);
	}

	FString RunAll(const FString& Tag, AActor* Owner)
	{
		FRun R;
		TArray<FScen> S;
		const EDo Loco[] = { DIdle, DWalk, DRun, DSprint, DJab1, DJab2, DBlock };
		for (int32 K : { int32(K_Sword), int32(K_Axe), int32(K_Pickaxe), int32(K_Spear), int32(K_Broadsword), int32(K_BattleAxe), int32(K_Katana), int32(K_Dagger), int32(K_Crossbow) })
			for (EDo D : Loco) S.Add({ D, K, WKnight });
		for (int32 K : { int32(K_Bow), int32(K_Longbow) }) for (EDo D : { DIdle, DWalk, DRun, DBowDraw }) S.Add({ D, K, WKnight });
		S.Add({ DIdle, -1, WKnight }); S.Add({ DWalk, -1, WKnight }); S.Add({ DRun, -1, WKnight }); S.Add({ DSit, -1, WKnight });
		S.Add({ DChop, K_Axe, WKnight }); S.Add({ DMine, K_Pickaxe, WKnight }); S.Add({ DFish, K_Rod, WKnight }); S.Add({ DDrink, K_Sword, WKnight });
		S.Add({ DTorch, K_Sword, WKnight });
		for (int32 K : { int32(K_Staff), int32(K_Wand) }) for (EDo D : { DIdle, DWalk, DRun, DCast, DBlock }) S.Add({ D, K, WWizard });
		S.Add({ DBroom, -1, WWizard }); S.Add({ DBroomSprint, -1, WWizard }); S.Add({ DTorch, K_Staff, WWizard });
		for (int32 K : { int32(K_Club), int32(K_BoneClub), int32(K_GoblinClub), int32(K_Broadsword) }) for (EDo D : Loco) S.Add({ D, K, WTroll });
		S.Add({ DIdle, -1, WTroll }); S.Add({ DWalk, -1, WTroll }); S.Add({ DRun, -1, WTroll });
		S.Add({ DRockWind, K_BoneClub, WTroll }); S.Add({ DRockThrow, K_BoneClub, WTroll }); S.Add({ DSack, K_BoneClub, WTroll }); S.Add({ DTorch, K_BoneClub, WTroll });
		for (const FScen& Sc : S) RunOne(R, Sc.Who, Sc.Do, Sc.Kind, Owner);
		// fingers to the surface: the fist's inner radius against each grip's (no finger bones: knight_fist.py's fixed curl, or the troll's sculpted fist)
		for (const JeebGrip::FGrip& G : JeebGrip::All())
		{
			if (G.Type == JeebGrip::EType::Pinch) continue;
			const FClipLib& L = G.Who == TEXT("troll") ? FClipLib::GetTroll() : FClipLib::Get();
			const float In = JeebGrip::FistInner(L);
			if (In < 0.f || G.Radius <= 0.f) continue;
			const float Gap = In - G.Radius;   // (> 0 fingers float off it; < 0 fingers sunk into it)
			if (FMath::Abs(Gap) > JeebTune::V().FingerGap) Fail(R, G.Who, TEXT("(any hold)"), G.Id, Gap > 0.f ? TEXT("fingers float off grip") : TEXT("fingers into grip"), 0, Gap, TEXT("cm"));
		}
		FString Rep = FString::Printf(TEXT("PoseCheck '%s' (jeeb.Grip.Auto %d): %d scenarios, %d frames checked, %d failing frames\n\nby rule:\n"), *Tag, JeebGrip::Auto() ? 1 : 0, S.Num(), R.Frames,
			[&] { int32 n = 0; for (auto& G : R.Groups) n += G.Value.N; return n; }());
		R.ByRule.KeySort(TLess<FString>());
		for (const auto& B : R.ByRule) Rep += FString::Printf(TEXT("  %-26s %6d\n"), *B.Key, B.Value);
		Rep += TEXT("\nwho    | scenario      | item        | rule: failing frames, worst (frame)\n");
		R.Groups.KeySort(TLess<FString>());
		for (const auto& G : R.Groups) Rep += FString::Printf(TEXT("%s: %d, %.1f %s (frame %d)\n"), *G.Key, G.Value.N, G.Value.Worst, *G.Value.Unit, G.Value.WorstFrame);
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("PoseCheck");
		FFileHelper::SaveStringToFile(Rep, *(Dir / (Tag + TEXT("_report.txt"))));
		FFileHelper::SaveStringToFile(TEXT("who,scenario,item,rule,frame,value\n") + R.Csv, *(Dir / (Tag + TEXT("_fails.csv"))));
		UE_LOG(LogTemp, Display, TEXT("JEEBPOSE %s: %d groups, %d failing frames of %d"), *Tag, R.Groups.Num(), [&] { int32 n = 0; for (auto& G : R.Groups) n += G.Value.N; return n; }(), R.Frames);
		return Rep;
	}
}

void JeebPoseCheck::Run(UWorld* World)
{
	AActor* Owner = World ? World->SpawnActor<AActor>() : nullptr;
	if (Owner) { USceneComponent* Root = NewObject<USceneComponent>(Owner, TEXT("Root")); Owner->SetRootComponent(Root); Root->RegisterComponent(); }
#if WITH_EDITOR
	if (FParse::Param(FCommandLine::Get(), TEXT("GripMeasure"))) JeebGrip::MeasureMeshes();
#endif
	IConsoleVariable* Auto = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Grip.Auto"));
	if (!Auto) return;
	Auto->Set(0, ECVF_SetByCode);
	const FString Base = RunAll(TEXT("baseline"), Owner);
	Auto->Set(1, ECVF_SetByCode);
	const FString After = RunAll(TEXT("auto"), Owner);
	Auto->Set(0, ECVF_SetByCode);
	FFileHelper::SaveStringToFile(Base + TEXT("\n\n==========\n\n") + After, *(FPaths::ProjectSavedDir() / TEXT("PoseCheck/report.txt")));
}
