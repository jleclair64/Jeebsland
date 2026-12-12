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
#include "Engine/SkinnedAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "ReferenceSkeleton.h"
#include "Algo/Sort.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

using namespace JeebAnim;
using namespace JeebItems;

namespace
{
	enum EWho : uint8 { WKnight = 1, WWizard = 2, WTroll = 4 };
	const TCHAR* WhoName(uint8 W) { return W == WTroll ? TEXT("troll") : W == WWizard ? TEXT("wizard") : TEXT("knight"); }

	// What the scenario holds and does
	enum EDo : uint8 { DIdle, DWalk, DRun, DSprint, DJab1, DJab2, DBlock, DBowDraw, DChop, DMine, DFish, DDrink, DBroom, DBroomSprint, DTorch, DSit, DRockWind, DRockThrow, DSack, DCast, DSackRun, DSackSprint, DSmash, DCount };
	const TCHAR* DoName[DCount] = { TEXT("idle"), TEXT("walk"), TEXT("run"), TEXT("sprint"), TEXT("jab1"), TEXT("jab2"), TEXT("block"), TEXT("bow draw"), TEXT("chop"), TEXT("mine"), TEXT("fish"),
		TEXT("drink"), TEXT("broom"), TEXT("broom sprint"), TEXT("torch idle"), TEXT("sit"), TEXT("rock wind-up"), TEXT("rock throw"), TEXT("sack carry"), TEXT("cast"), TEXT("sack run"), TEXT("sack sprint"), TEXT("charged smash") };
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

	// (2026-12-09, owner, a repeat: club, rock and sack "not in his hand") The troll's hands measured off his SKIN, not off a point somebody
	// chose: every vertex of each hand (weighted to the hand, finger or thumb bones) is skinned here on the CPU from the drawn mesh's bones,
	// and the held thing is tested against that cloud.
	//   wrap: the share of the 16 sectors round a handle (or the 32 directions round a ball) that have skin within 3 cm of its surface
	//         (a fist round a handle covers about three quarters; a thing beside the fist covers a quarter or less)
	//   gap:  cm from the thing's surface to the nearest skin (0 = touching)
	//   sink: cm the skin goes inside the thing (the 98th percentile: fingers through the handle)
	// Logged per scenario as JEEBFIST, and failed against Tuning.ini [PoseCheck] FistWrap / FistGap / FistSink.
	struct FHandSkin
	{
		struct FV { FVector3f P; int32 B[4]; float W[4]; };
		TArray<FV> V[2];
		bool bOk = false;
		void Build(UPoseableMeshComponent* M)
		{
			bOk = false; V[0].Reset(); V[1].Reset();
			USkinnedAsset* A = M ? M->GetSkinnedAsset() : nullptr;
			const FSkeletalMeshRenderData* RD = A ? A->GetResourceForRendering() : nullptr;
			if (!RD || RD->LODRenderData.Num() == 0) return;
			const FSkeletalMeshLODRenderData& LD = RD->LODRenderData[0];
			const FSkinWeightVertexBuffer& SW = LD.SkinWeightVertexBuffer;
			const FPositionVertexBuffer& PB = LD.StaticVertexBuffers.PositionVertexBuffer;
			if (!SW.GetNeedsCPUAccess() || PB.GetNumVertices() == 0 || SW.GetNumVertices() != PB.GetNumVertices()) { UE_LOG(LogTemp, Warning, TEXT("JEEBFIST no CPU skin data on the troll's mesh: hands not measured")); return; }
			const FReferenceSkeleton& RS = A->GetRefSkeleton();
			TArray<int8> Hand; Hand.Init(-1, RS.GetNum());
			for (int32 b = 0; b < RS.GetNum(); ++b)
			{
				const FString N = RS.GetBoneName(b).ToString();
				if (N.StartsWith(TEXT("RightHand"))) Hand[b] = 0; else if (N.StartsWith(TEXT("LeftHand"))) Hand[b] = 1;
			}
			for (const FSkelMeshRenderSection& Sec : LD.RenderSections)
				for (uint32 v = Sec.BaseVertexIndex; v < Sec.BaseVertexIndex + Sec.NumVertices; ++v)
				{
					const FSkinWeightInfo I = SW.GetVertexSkinWeights(v);
					float Sum[2] = { 0.f, 0.f }, Tot = 0.f; float Wt[MAX_TOTAL_INFLUENCES]; int32 Bn[MAX_TOTAL_INFLUENCES];
					for (int32 i = 0; i < MAX_TOTAL_INFLUENCES; ++i)
					{
						Wt[i] = I.InfluenceWeights[i] / 65535.f; Bn[i] = Sec.BoneMap.IsValidIndex(I.InfluenceBones[i]) ? int32(Sec.BoneMap[I.InfluenceBones[i]]) : 0;
						Tot += Wt[i];
						if (Wt[i] > 0.f && Hand.IsValidIndex(Bn[i]) && Hand[Bn[i]] >= 0) Sum[Hand[Bn[i]]] += Wt[i];
					}
					if (Tot <= 0.f) continue;
					const int32 h = Sum[0] / Tot >= 0.5f ? 0 : Sum[1] / Tot >= 0.5f ? 1 : -1;
					if (h < 0) continue;
					FV X; X.P = PB.VertexPosition(v);
					int32 Ord[MAX_TOTAL_INFLUENCES]; for (int32 i = 0; i < MAX_TOTAL_INFLUENCES; ++i) Ord[i] = i;
					Algo::Sort(Ord, [&](int32 a, int32 b) { return Wt[a] > Wt[b]; });
					float T4 = 0.f; for (int32 i = 0; i < 4; ++i) T4 += Wt[Ord[i]];
					for (int32 i = 0; i < 4; ++i) { X.B[i] = Bn[Ord[i]]; X.W[i] = Wt[Ord[i]] / FMath::Max(T4, 1e-6f); }
					V[h].Add(X);
				}
			bOk = V[0].Num() > 50 && V[1].Num() > 50;
			UE_LOG(LogTemp, Display, TEXT("JEEBFIST hands' skin: %d vertices right, %d left"), V[0].Num(), V[1].Num());
		}
		void Skin(UPoseableMeshComponent* M, int32 h, TArray<FVector>& Out) const
		{
			Out.Reset();
			const TArray<FTransform>& CS = M->GetComponentSpaceTransforms();
			const TArray<FMatrix44f>& Inv = M->GetSkinnedAsset()->GetRefBasesInvMatrix();
			const FTransform& CW = M->GetComponentTransform();
			for (const FV& X : V[h])
			{
				FVector P = FVector::ZeroVector;
				for (int32 i = 0; i < 4; ++i)
					if (X.W[i] > 0.f && CS.IsValidIndex(X.B[i]) && Inv.IsValidIndex(X.B[i]))
						P += CS[X.B[i]].TransformPosition(FVector(Inv[X.B[i]].TransformPosition(X.P))) * X.W[i];
				Out.Add(CW.TransformPosition(P));
			}
		}
	};
	struct FWrap { float Wrap = 0.f, Gap = 99.f, Sink = 0.f; int32 N = 0, DeepV = -1, NDeep = 0; float Deep = 0.f; };
	// a handle (or the sack's neck): its line through At along Dir, radius Rad, between Lo and Hi cm along the line
	FWrap WrapHandle(const TArray<FVector>& V, const FVector& At, const FVector& Dir, float Rad, float Lo, float Hi)
	{
		FWrap W; bool Hit[16] = {}; TArray<float> In;
		FVector U, S; Dir.FindBestAxisVectors(U, S);
		for (int32 vi = 0; vi < V.Num(); ++vi)
		{
			const FVector& P = V[vi];
			const FVector D = P - At; const float A = float(FVector::DotProduct(D, Dir));
			if (A < Lo || A > Hi) continue;
			const FVector Rv = D - Dir * A; const float Rho = float(Rv.Size());
			if (Rad - Rho > W.Deep) { W.Deep = Rad - Rho; W.DeepV = vi; }
			if (Rad - Rho > 2.f) ++W.NDeep;
			++W.N; W.Gap = FMath::Min(W.Gap, FMath::Max(Rho - Rad, 0.f)); In.Add(Rad - Rho);
			if (Rho < Rad + 3.f) Hit[FMath::Clamp(int32((FMath::Atan2(float(FVector::DotProduct(Rv, S)), float(FVector::DotProduct(Rv, U))) + PI) / (2.f * PI) * 16.f), 0, 15)] = true;
		}
		int32 n = 0; for (bool b : Hit) n += b ? 1 : 0;
		W.Wrap = n / 16.f;
		if (In.Num()) { In.Sort(); W.Sink = FMath::Max(0.f, In[FMath::Min(In.Num() - 1, int32(In.Num() * 0.98f))]); }
		return W;
	}
	FWrap WrapBall(const TArray<FVector>& V, const FVector& At, float Rad)
	{
		FWrap W; bool Hit[32] = {}; TArray<float> In;
		for (int32 vi = 0; vi < V.Num(); ++vi)
		{
			const FVector& P = V[vi];
			const FVector D = P - At; const float Rho = float(D.Size());
			if (Rad - Rho > W.Deep) { W.Deep = Rad - Rho; W.DeepV = vi; }
			if (Rad - Rho > 2.f) ++W.NDeep;
			if (Rho > Rad + 12.f) continue;
			++W.N; W.Gap = FMath::Min(W.Gap, FMath::Max(Rho - Rad, 0.f)); In.Add(Rad - Rho);
			if (Rho < Rad + 3.f && Rho > 0.01f)
			{
				const int32 Lat = FMath::Clamp(int32((float(D.Z) / Rho * 0.5f + 0.5f) * 4.f), 0, 3);   // (four bands of equal area)
				const int32 Lon = FMath::Clamp(int32((FMath::Atan2(float(D.Y), float(D.X)) + PI) / (2.f * PI) * 8.f), 0, 7);
				Hit[Lat * 8 + Lon] = true;
			}
		}
		int32 n = 0; for (bool b : Hit) n += b ? 1 : 0;
		W.Wrap = n / 32.f;
		if (In.Num()) { In.Sort(); W.Sink = FMath::Max(0.f, In[FMath::Min(In.Num() - 1, int32(In.Num() * 0.98f))]); }
		return W;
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
		// (2026-12-10: the same troll as a dedicated server has him, no mesh at all: his club, which the hit boxes ride, must be where the drawn one is)
		FKnightAnimator Srv(bTroll);
		if (bTroll) Srv.MakeTrollRig();
		UPoseableMeshComponent* M = A.Mesh();   // (the troll: his own drawn mesh, not the hidden knight mesh carrying the rig pose)
		const FClipLib& L = bTroll ? FClipLib::GetTroll() : FClipLib::Get();
		const JeebTune::FValues& V = JeebTune::V();
		const FString WhoS = WhoName(Who), Scen = DoName[Do];
		const FString Item = Do == DBroom || Do == DBroomSprint ? TEXT("broom") : Do == DRockWind || Do == DRockThrow ? TEXT("rock") : Do == DSack ? TEXT("sack")
			: Do == DDrink ? TEXT("potion") : Kind >= 0 ? FString(JeebItems::KindName(Kind)) : TEXT("empty");
		static const bool bGaitLog = FParse::Param(FCommandLine::Get(), TEXT("TrollMotionLog"));
		const bool bMeasure = bGaitLog && bTroll && Kind == K_Club;
		const bool bMeasureStride = bMeasure && (Do == DWalk || Do == DRun || Do == DSprint);
		const float Dt = 1.f / 60.f, Dur = bMeasureStride ? 9.f : Do == DIdle || Do == DSit ? 4.f : 3.f, Warm = 0.7f;
		FVector Feet = FVector::ZeroVector;
		float FootMin[2] = { 1e9f, 1e9f };
		// (first pass: each foot's lowest height in this scenario, so "planted" means near its own floor)
		struct FFr { FVector Foot[2]; };
		TArray<FFr> Frames;
		const JeebGrip::FGrip* Grip = Do == DBroom || Do == DBroomSprint ? JeebGrip::Find(TEXT("Broom")) : Do == DRockWind || Do == DRockThrow ? JeebGrip::Find(TEXT("TrollRock"))
			: Do == DSack ? JeebGrip::Find(TEXT("RockSack")) : Do == DTorch ? JeebGrip::Find(TEXT("Torch")) : Kind >= 0 ? JeebGrip::ForKind(Kind, bTroll) : nullptr;
		TArray<int32> MB; TArray<FTransform> BindT; bool bMap = false; FVector HoleBind[2]; bool bHole[2] = { false, false };
		// the troll's hands on what they hold, off his skin (FHandSkin): [0] the right hand's thing, [1] the left's
		static FHandSkin Skin;
		if (bTroll && M && !Skin.bOk) Skin.Build(M);
		struct FAcc { int32 N = 0; float WrapMin = 1.f, WrapSum = 0.f, GapMax = 0.f, SinkMax = 0.f, OffMax = 0.f, TurnMax = 0.f, RigMax = 0.f, BendMax = 0.f, RollMax = 0.f; int32 DeepV = -1, NDeep = 0; int32 Verts = 0; } Acc[2];
		TArray<FVector> SkinV;
		int32 Frame = 0, RockSamples = 0;
		double RockGripError = 0.0;
		for (float T = 0.f; T < Dur; T += Dt, ++Frame)
		{
			FInput In;
			In.Kind = Kind;
			// (2026-12-09: the troll runs and rushes at his own speeds; his rush was driven at the knight's sprint, so its footsweep line measured another gait)
			const float Spd = Do == DWalk ? 200.f : Do == DRun || Do == DSackRun ? (bTroll ? V.TrollWalkSpeed : V.WalkSpeed) : Do == DSprint || Do == DSackSprint ? (bTroll ? V.TrollSprintSpeed : V.SprintSpeed) : Do == DBroomSprint ? 1200.f : 0.f;
			In.Vel = FVector(Spd, 0.f, 0.f);
			switch (Do)
			{
			case DJab1: In.Move = EMove::Jab1; In.MoveU = FMath::Fmod(T, 0.6f) / 0.6f; break;
			case DJab2: In.Move = EMove::Jab2; In.MoveU = FMath::Fmod(T, 0.6f) / 0.6f; break;
			case DSmash:
			{
				const float U = FMath::Fmod(T, 1.6f);
				In.SmashCharge = FMath::Min(U, 1.f);
				In.SmashSwingU = FMath::Clamp((U - 1.f) / 0.3f, 0.f, 1.f);
				In.SmashEndU = FMath::Clamp((U - 1.3f) / 0.3f, 0.f, 1.f);
				In.Move = U < 1.f ? EMove::SmashCharge : U < 1.3f ? EMove::SmashSwing : EMove::SmashEnd;
				break;
			}
			case DBlock: In.BlockAlpha = 1.f; break;
			case DBowDraw: In.BowMode = 1; In.BowT = FMath::Fmod(T, 1.5f); In.BowAimAlpha = 1.f; In.BowDrawFor = 1.f; break;
			case DChop: case DMine: In.bSwinging = true; In.SwingU = FMath::Fmod(T, 1.2f) / 1.2f; break;
			case DFish: In.bFishing = true; break;
			case DDrink: In.bDrinking = true; In.DrinkU = FMath::Fmod(T, 2.f) / 2.f; break;
			case DBroom: case DBroomSprint: In.bBroom = true; In.bMounted = true; In.bBroomSprint = Do == DBroomSprint; In.BroomPitch = 6.f; break;
			case DTorch: In.bTorchHold = true; In.bWizHold = true; break;
			case DSit: In.bSitting = true; break;
			case DRockWind: In.bRockSack = true; In.RockMode = 1; In.RockT = T; In.RockU = FMath::Min(1.f, T / FMath::Max(V.RockChargeTime, 0.05f)); break;
			case DRockThrow: In.bRockSack = true; In.RockMode = 2; In.RockT = FMath::Fmod(T, 0.55f); In.RockU = 1.f; break;
			case DSack: case DSackRun: case DSackSprint: In.bRockSack = true; break;
			case DCast: In.Move = EMove::Cast; In.MoveU = FMath::Fmod(T, 0.8f) / 0.8f; break;
			default: break;
			}
			Feet += In.Vel * Dt;
			In.bShotLog = true;   // (the mesh is posed every frame though nothing renders it)
			A.Update(Dt, In, Feet, 0.f);
			if (bTroll) { FInput InS = In; InS.bShotLog = false; Srv.Update(Dt, InS, Feet, 0.f); }
			if (T < Warm) continue;
			++R.Frames;
			if (!bMap) { MapMesh(A, L, bTroll, M, MB, BindT); bMap = true; RigVsDrawn(R, A, WhoS, Do, Kind, M, MB); }
			auto JT = [&](int32 b) { return M && MB[b] != INDEX_NONE ? M->GetBoneTransform(MB[b]) : A.BoneWorld(b); };
			auto J = [&](int32 b) { return JT(b).GetLocation(); };
			if (bGaitLog && Do == DRockWind && Srv.TrollGripOf(0).bOk && A.TrollGripOf(0).bOk)
			{
				++RockSamples;
				RockGripError = FMath::Max(RockGripError, FVector::Dist(Srv.TrollRightFistWorld().GetLocation(), A.TrollRightFistWorld().GetLocation()));
			}
			if (bMeasure)
			{
				auto Pitch = [](const FVector& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Z)); };
				const FVector Hip = J(Hips), NeckAt = J(Neck);
				const FVector Left = J(LFoot) - Feet, Right = J(RFoot) - Feet;
				const FVector LeftToe = J(LToe) - Feet, RightToe = J(RToe) - Feet;
				const FVector Face = (JT(Head).GetRotation() * BindT[Head].GetRotation().Inverse()).RotateVector(FVector::ForwardVector);
				UE_LOG(LogTemp, Display, TEXT("JEEBTROLLPOSE %s t %.3f pelvis %.2f trunk %.2f chest %.2f hipZ %.1f L %.2f %.2f R %.2f %.2f phase %.5f toes L %.2f %.2f R %.2f %.2f gaze %.2f"),
					*Scen, T, Pitch(J(Spine) - Hip), Pitch(NeckAt - Hip), Pitch(NeckAt - J(Spine2)), Hip.Z, Left.X, Left.Z, Right.X, Right.Z, A.Phase01(),
					LeftToe.X, LeftToe.Z, RightToe.X, RightToe.Z, Face.Rotation().Pitch);
			}
			// 1) fists on their grips
			const bool bRightHolds = !In.Stowed() && !In.bSitting && !In.bDrinking && (IsWeaponKind(Kind) && !(IsDrawnBow(Kind) && In.BowMode != 1)) && Do != DRockWind && Do != DRockThrow && !In.bRockSack;
			const bool bSackDo = In.bRockSack;
			const bool bLeftHolds = Do == DTorch || bSackDo || IsDrawnBow(Kind) || Do == DBroom || Do == DBroomSprint;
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
			if (bTroll && M && Skin.bOk)
			{
				const float ClubScale = IsClubKind(Kind) ? V.TrollClubScale : V.TrollWeaponScale;
				static const JeebGrip::FGrip* RockG = JeebGrip::Find(TEXT("TrollRock")); static const JeebGrip::FGrip* SackG = JeebGrip::Find(TEXT("RockSack"));
				auto Tally = [&](int32 h, const FWrap& W, const TCHAR* Sd, float WrapLimit)
				{
					FAcc& C = Acc[h]; ++C.N; C.WrapMin = FMath::Min(C.WrapMin, W.Wrap); C.WrapSum += W.Wrap; C.GapMax = FMath::Max(C.GapMax, W.Gap); C.SinkMax = FMath::Max(C.SinkMax, W.Sink); C.Verts = W.N; C.DeepV = W.DeepV; C.NDeep = W.NDeep;
					C.TurnMax = FMath::Max(C.TurnMax, A.TrollGripOf(h).bOk ? A.TrollGripOf(h).Turn : 0.f);
					if (A.TrollGripOf(h).bOk) { C.BendMax = FMath::Max(C.BendMax, A.TrollGripOf(h).Bend); C.RollMax = FMath::Max(C.RollMax, A.TrollGripOf(h).Roll); }
					if (W.Wrap < WrapLimit) Fail(R, WhoS, Scen, Item, *FString::Printf(TEXT("skin not round grip %s"), Sd), Frame, W.Wrap, TEXT("share"));
					if (W.Gap > V.FistGap) Fail(R, WhoS, Scen, Item, *FString::Printf(TEXT("skin off grip %s"), Sd), Frame, W.Gap, TEXT("cm"));
					if (W.Sink > V.FistSink) Fail(R, WhoS, Scen, Item, *FString::Printf(TEXT("skin through grip %s"), Sd), Frame, W.Sink, TEXT("cm"));
				};
				if (bRightHolds && Grip)
				{
					const FTransform G = A.RightGripWorld();
					const FVector At = G.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR)), Dir = G.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
					Skin.Skin(M, 0, SkinV);
					Tally(0, WrapHandle(SkinV, At, Dir, Grip->Radius * ClubScale, -Grip->Back * ClubScale, Grip->Len * ClubScale), TEXT("R"), V.FistWrap);
					// (how far the club a server with no mesh has, which its hit boxes ride, is from the club as drawn in his fist: at the grip and 100 cm up it)
					const FTransform Gs = Srv.RightGripWorld();
					const FVector AtS = Gs.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR)), DirS = Gs.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
					const float BoxOff = FMath::Max(float(FVector::Dist(AtS, At)), float(FVector::Dist(AtS + DirS * 100.f, At + Dir * 100.f)));
					Acc[0].RigMax = FMath::Max(Acc[0].RigMax, BoxOff);
					Acc[0].OffMax = FMath::Max(Acc[0].OffMax, float(FVector::Dist(A.RightGripRigWorld().GetLocation(), G.GetLocation())));
					if (BoxOff > 1.f) Fail(R, WhoS, Scen, Item, TEXT("hit boxes off drawn club"), Frame, BoxOff, TEXT("cm"));
				}
				else if (In.bRockSack && In.RockMode != 2 && RockG)
				{
					Skin.Skin(M, 0, SkinV);
					Tally(0, WrapBall(SkinV, A.TrollRightFistWorld().GetLocation(), RockG->Radius * V.RockHandScale), TEXT("R"), V.FistWrapBall);
				}
				if (In.bRockSack && SackG)
				{
					Skin.Skin(M, 1, SkinV);
					Tally(1, WrapHandle(SkinV, A.TrollLeftFistWorld().GetLocation(), FVector::UpVector, SackG->Radius * V.RockSackScale, -8.f, 8.f), TEXT("L"), V.FistWrap);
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
		if (RockSamples > 0)
			UE_LOG(LogTemp, Display, TEXT("JEEBROCK pose check: server grip vs drawn rig %.3f cm (%d frames)"), RockGripError, RockSamples);
		for (int32 h = 0; h < 2; ++h)
			if (Acc[h].N > 0 && Acc[h].NDeep > 0 && Skin.V[h].IsValidIndex(Acc[h].DeepV) && M && M->GetSkinnedAsset())   // (which part of the hand is inside the thing: measured, not guessed)
				UE_LOG(LogTemp, Display, TEXT("JEEBFIST %s | %s | %s | %s hand: %d skin points over 2 cm inside; the deepest belongs to %s"), *WhoS, *Scen, *Item, h ? TEXT("left") : TEXT("right"), Acc[h].NDeep,
					*M->GetSkinnedAsset()->GetRefSkeleton().GetBoneName(Skin.V[h][Acc[h].DeepV].B[0]).ToString());
		for (int32 h = 0; h < 2; ++h)
			if (Acc[h].N > 0)
				UE_LOG(LogTemp, Display, TEXT("JEEBFIST %s | %s | %s | %s hand: wrap least %.2f mean %.2f, gap most %.1f cm, sink most %.1f cm, hand turned at most %.0f deg (wrist bent %.0f, rolled %.0f), server's hit-box club off drawn club %.1f cm (rig file's club %.0f cm off) (%d frames, %d skin points near)"),
					*WhoS, *Scen, *Item, h ? TEXT("left") : TEXT("right"), Acc[h].WrapMin, Acc[h].WrapSum / Acc[h].N, Acc[h].GapMax, Acc[h].SinkMax, Acc[h].TurnMax, Acc[h].BendMax, Acc[h].RollMax, Acc[h].RigMax, Acc[h].OffMax, Acc[h].N, Acc[h].Verts);
		if (Do == DBroom || Do == DBroomSprint || Do == DSit) return;   // (no floor under him)
		// (2026-12-06: the drawn mesh travels with Feet, so a planted foot should stand still; its sweep back under him, against the ground
		// speed, is logged per gait as "footsweep ... ratio" (1 = keeps pace) for Tuning.ini TrollStrideFit*)
		const float GroundV = Do == DWalk ? 200.f : Do == DRun || Do == DSackRun ? (bTroll ? V.TrollWalkSpeed : V.WalkSpeed) : Do == DSprint || Do == DSackSprint ? (bTroll ? V.TrollSprintSpeed : V.SprintSpeed) : 0.f;
		float SweepSum = 0.f, SlideSum = 0.f, SlideMax = 0.f; int32 SweepN = 0;
		for (int32 f = 1; f < Frames.Num(); ++f)
			for (int32 s = 0; s < 2; ++s)
			{
				const FVector &P0 = Frames[f - 1].Foot[s], &P1 = Frames[f].Foot[s];
				if (P0.Z > FootMin[s] + 2.f || P1.Z > FootMin[s] + 2.f) continue;
				if (Frames[f].Foot[s].Z > Frames[f].Foot[1 - s].Z + 1.f) continue;   // (the lower foot carries him)
				const FVector Vw = (P1 - P0) / Dt;   // (the drawn mesh travels with Feet, so this is the foot on the ground)
				const float Sp = float(FVector(Vw.X, Vw.Y, 0.f).Size());
				SweepSum -= float(P1.X - P0.X) / Dt; ++SweepN;
				SlideSum += Sp; SlideMax = FMath::Max(SlideMax, Sp);
				if (Sp > V.FootSlide) Fail(R, WhoS, Scen, Item, s ? TEXT("planted foot slides L") : TEXT("planted foot slides R"), int32(Warm * 60.f) + f, Sp, TEXT("cm/s"));
			}
		if (GroundV > 0.f && SweepN > 0)
			UE_LOG(LogTemp, Log, TEXT("JEEBPOSE footsweep %s %s %s ground %.0f planted foot sweeps back %.0f cm/s ratio %.3f (%d foot-frames), world slide mean %.2f max %.2f cm/s"), *WhoS, *Scen, *Item, GroundV, GroundV + SweepSum / SweepN, 1.f + SweepSum / SweepN / GroundV, SweepN, SlideSum / SweepN, SlideMax);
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
		S.Add({ DSmash, K_Club, WTroll });
		S.Add({ DSackRun, K_BoneClub, WTroll }); S.Add({ DSackSprint, K_BoneClub, WTroll });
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
	// (2026-12-09) -FistOld: the troll's held things on the old fixed offsets (jeeb.Troll.GripFit 0), for the before numbers
	if (IConsoleVariable* Fit = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Troll.GripFit"))) Fit->Set(FParse::Param(FCommandLine::Get(), TEXT("FistOld")) ? 0 : 1, ECVF_SetByCode);
	const FString Base = RunAll(TEXT("baseline"), Owner);
	Auto->Set(1, ECVF_SetByCode);
	const FString After = RunAll(TEXT("auto"), Owner);
	Auto->Set(0, ECVF_SetByCode);
	FFileHelper::SaveStringToFile(Base + TEXT("\n\n==========\n\n") + After, *(FPaths::ProjectSavedDir() / TEXT("PoseCheck/report.txt")));
}
