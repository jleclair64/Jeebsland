#pragma once

// The townspeople's bodies (2026-11-18): skinned Meshy characters in /Game/People (Tools/ImportPeople.ps1), each with three clips
// (Idle, Walk, Talk) played by a small code-driven animator with cross-fades: no Blueprint, no anim graph. Which body each person
// wears and the colour of their main garment come from Content/Data/People.csv and PeopleWho.csv. `jeeb.Npc.Models` 0 brings
// back the old bodies built from simple shapes. Looks only: nothing here is replicated or used by gameplay.

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "NpcBody.generated.h"

class UAnimSequence;
class USkeletalMesh;

namespace JeebPeople
{
	// One body (People.csv)
	struct FModel
	{
		FString Name;
		float WalkSpeed = 100.f;   // cm/s the walk clip's feet travel at (play rate = real speed / this, so feet don't slide)
		float WalkSink = 0.f;      // cm the walk clip lifts the feet above the idle's; the body is lowered by this while walking
		float GarmentLum = 0.1f;   // the main garment's mean brightness in the texture (linear): the dye keeps its shading
		float Yaw = -90.f;         // turns the mesh to face the actor's forward
		bool bLoaded = false;
		USkeletalMesh* Mesh = nullptr;
		UAnimSequence* Clips[3] = { nullptr, nullptr, nullptr };   // Idle, Walk, Talk
	};
	// Who wears what (PeopleWho.csv): Model (empty: the old shapes) and the garment's colour (a negative R: the role's own colour)
	// Scale: the body's size (1 as made); Skin: the skin's colour where the model has a skin mask (A 0: its own skin)
	struct FWho { FString Model; FLinearColor Tint = FLinearColor(-1.f, 0.f, 0.f); float Scale = 1.f; FLinearColor Skin = FLinearColor(0.f, 0.f, 0.f, 0.f); bool bFound = false; };

	bool Enabled();                          // jeeb.Npc.Models, and never on a dedicated server
	int32 Setting();                         // the console variable's value (watched by every person to swap bodies live)
	FWho Find(const TArray<FString>& Keys);  // the first PeopleWho.csv row matching one of the keys (names, quest keys, roles)
	const FModel* Model(const FString& Name);   // loaded on first use; null if missing

	// The troll guard's overhead club blow (2026-11-29), in component space (+Y ahead, -X his right, +Z up): how much of it shows,
	// the trunk's pitch (degrees, + the chest back) and coil (+ the right shoulder back), and the directions the right upper arm, forearm
	// and club and the left upper arm and forearm point along. Phase as UNpcAnimInstance::DriveBlow.
	struct FBlow { float W = 0.f, Pitch = 0.f, Twist = 0.f; FVector UpR, ForeR, Club, UpL, ForeL; };
	FBlow GuardBlow(float Phase);
}

// Plays Idle / Walk / Talk on a person with 0.3 s cross-fades, and turns the head toward the player
UCLASS(Transient, NotBlueprintable)
class UNpcAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	void SetClips(UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Talk, float StartAt);
	// (2026-11-29) two more moving gaits for those who have them (the goblins): 3 crouched creep, 4 sprint; null falls back to the walk
	void SetGaits(UAnimSequence* Crouch, UAnimSequence* Sprint);
	// 0 idle, 1 walk, 2 talk, 3 crouch, 4 sprint; WalkRate scales the moving clips; HeadYaw degrees (positive: toward the right)
	void Drive(int32 State, float WalkRate, float HeadYaw) { Want = State; Rate = WalkRate; Head = HeadYaw; }
	// (2026-11-29, the troll guards) a club held in the right hand and an overhead blow laid over the clips. Club: the club's line at ease in
	// component space (zero: no club, the hand left alone); Blow: 0 none, 0..1 the wind-up, 1..2 the blow and its recovery (JeebPeople::GuardBlow)
	void SetClub(const FVector& AtEase, const FQuat& HandRef) { ClubEase = AtEase; HandRefCS = HandRef; }
	void DriveBlow(float Phase) { Blow = Phase; }
	FVector ClubEase = FVector::ZeroVector; FQuat HandRefCS = FQuat::Identity; float Blow = 0.f;
	// (2026-12-05, the cave troll boss) one more clip laid over the gaits at a time the owner sets each frame (a blow whose wind-up can be any
	// tuned length and still lands on the clip's own hit frame; a death that holds its last pose). Weight 0..1, eased here over 0.15 s.
	void DriveAct(UAnimSequence* InClip, float InTime, float InWeight) { ActClip = InClip; ActTime = InTime; ActWant = InWeight; }
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ActClip;
	float ActTime = 0.f, ActWant = 0.f;

	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Clip[5];
	int32 Want = 0;
	float Rate = 1.f, Head = 0.f, Start = 0.f;
	bool bNewClips = false;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

USTRUCT()
struct FNpcAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()
	FNpcAnimProxy() {}
	FNpcAnimProxy(UAnimInstance* In) : FAnimInstanceProxy(In) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	UAnimSequence* Clip[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
	float Time[5] = { 0.f, 0.f, 0.f, 0.f, 0.f };
	float Weight[5] = { 1.f, 0.f, 0.f, 0.f, 0.f };
	float Head = 0.f;
	FVector ClubEase = FVector::ZeroVector; FQuat HandRefCS = FQuat::Identity; float Blow = 0.f, BlowW = 0.f;
	UAnimSequence* ActClip = nullptr; float ActTime = 0.f, ActW = 0.f;
};

// (2026-12-06, agent creatures) measured foot slide, test builds only: call every frame a walker moves; every 30 frames it logs
// "JEEBNPCSLIP <label> planted <cm/s> body <cm/s> slide <%> rate <x>": the lowest foot/toe bone's ground speed against the body's.
// The metric's floor (corners, the toe rolling) is about 8-15% on a good walk.
namespace JeebSlip { void Sample(const UObject* Key, class USkeletalMeshComponent* Body, const FString& Label, float BodySpeed, float Rate, float Dt); }
