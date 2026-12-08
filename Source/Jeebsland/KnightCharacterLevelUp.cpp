// Level-ups seen by everyone (2026-12-07, Docs/Progression.md). The server decides a level was gained (USkillComponent::AddXP) and calls
// OnLevelUp here; it tells every machine (MulticastLevelUp: at most one per Tuning LevelUpGap per character, a burst of levels sends its
// top level once the gap has passed), and announces the top level (29) to the whole world in chat. Every machine but a dedicated server
// plays the celebration (ALevelUpFx: motes, light, chime) on the character and notes it for the banner over his head (KnightHUDProgress.cpp).
// The levelling player's own card and XP drops come from USkillComponent::ClientXP, as before.
// Tests (not in Shipping): -ProgressTest (server) / -ProgressDo (players) for Tools/progress_net.sh; -ShotLevelFx for pictures and films.
#include "KnightCharacter.h"
#include "KnightPlayerController.h"
#include "LevelUpFx.h"
#include "SkillGuide.h"
#include "SkillComponent.h"
#include "JeebTuning.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Engine/NetConnection.h"

namespace
{
	FString WhoIs(const AKnightCharacter* K)
	{
		if (K && K->GetPlayerState() && K->GetNetMode() != NM_Standalone) return K->GetPlayerState()->GetPlayerName();
		return TEXT("Knight");
	}
}

void AKnightCharacter::OnLevelUp(ESkillType Skill, int32 OldLevel, int32 NewLevel)
{
	if (!HasAuthority() || NewLevel <= OldLevel) return;
	const double Now = FPlatformTime::Seconds();
	const bool bSend = Now - LevelSentTime >= JeebTune::V().LevelUpGap;
	UE_LOG(LogTemp, Log, TEXT("JEEBLVL server: %s %s %d -> %d (%s)"), *WhoIs(this), *USkillComponent::SkillName(Skill), OldLevel, NewLevel, bSend ? TEXT("sent") : TEXT("held for the gap"));
	if (bSend) { LevelSentTime = Now; LevelPendSkill = 255; MulticastLevelUp(static_cast<uint8>(Skill), uint8(NewLevel)); }
	else { LevelPendSkill = static_cast<uint8>(Skill); LevelPendLevel = uint8(NewLevel); }   // (the newest wins; TickLevelUp sends it)

	// The top level: news for the whole world (owner-approved style: a plain line in chat, from nobody)
	if (NewLevel >= USkillComponent::MaxLevel && OldLevel < USkillComponent::MaxLevel && JeebTune::V().AnnounceTopLevel > 0.f)
	{
		const FString News = FString::Printf(TEXT("%s has reached level %d in %s, the top level!"), *WhoIs(this), NewLevel, *USkillComponent::SkillName(Skill));
		int32 Told = 0;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			AKnightPlayerController* PC = Cast<AKnightPlayerController>(It->Get());
			if (!PC || (GetNetMode() != NM_Standalone && !PC->bLoggedIn)) continue;
			PC->ClientChat(FString(), News, true, nullptr);
			++Told;
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBLVL news to %d players: %s"), Told, *News);
	}
}

void AKnightCharacter::MulticastLevelUp_Implementation(uint8 Skill, uint8 Level)
{
	if (GetNetMode() == NM_DedicatedServer || Skill >= JeebNumSkills) return;
	PlayLevelUp(Skill, Level);
}

void AKnightCharacter::PlayLevelUp(uint8 Skill, uint8 Level)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const bool bMine = IsLocallyControlled();
	// (an invisible player stays hidden from others: no light, sound or banner gives him away)
	if (!bMine && IsInvisible()) { UE_LOG(LogTemp, Log, TEXT("JEEBLVLSEE %s levelled (invisible: nothing shown)"), *WhoIs(this)); return; }
	LevelSeenSkill = Skill; LevelSeenLevel = Level; LevelSeenTime = FPlatformTime::Seconds();
	ALevelUpFx::Play(this, JeebGuide::SkillColor(static_cast<ESkillType>(Skill)), bMine);
	UE_LOG(LogTemp, Log, TEXT("JEEBLVLSEE %s %s level %d (%s)"), *WhoIs(this), *USkillComponent::SkillName(static_cast<ESkillType>(Skill)), Level, bMine ? TEXT("me") : TEXT("another player"));
}

void AKnightCharacter::TickLevelUp(float Dt)
{
	// (server) a level-up held back by the gap goes out as soon as the gap has passed
	if (HasAuthority() && LevelPendSkill < JeebNumSkills && FPlatformTime::Seconds() - LevelSentTime >= JeebTune::V().LevelUpGap)
	{
		LevelSentTime = FPlatformTime::Seconds();
		const uint8 S = LevelPendSkill;
		LevelPendSkill = 255;
		UE_LOG(LogTemp, Log, TEXT("JEEBLVL server: %s held level-up sent (%s %d)"), *WhoIs(this), *USkillComponent::SkillName(static_cast<ESkillType>(S)), LevelPendLevel);
		MulticastLevelUp(S, LevelPendLevel);
	}
	TickProgressTest(Dt);
}

// ---------------------------------------------------------------------------------------------------
// Tests (not in Shipping)
//  -ProgressTest (server, players prga and prgb): prgb is put 5 m in front of prga, looking at him. Then prga gains Mining XP for one level,
//    then a burst (Woodcutting 1 -> 10 and Fishing 1 -> 2 in the same moment: the second is held back by the gap and sent after it), then
//    Mining to the top level (the world's news). The server logs JEEBPRGTEST PASS / FAIL and DONE.
//  -ProgressDo (players): their machines log JEEBLVLSEE (every celebration they play), JEEBLVLCARD (the card's levels, prga only) and
//    JEEBLVLBANNER (the banner over another player's head, KnightHUDProgress.cpp).
//  -ShotLevelFx (single player, with -JeebShot): the knight celebrates every 2.6 s from 8 s, cycling through skills, while the camera turns
//    (-LevelFxSpin=<deg/s>, 35); -LevelFxFilm=<from s>_<frames> films every frame (Saved/Shots/<ShotName or lvlfilm>_NNN.png), then quits.
// ---------------------------------------------------------------------------------------------------
#if !UE_BUILD_SHIPPING
namespace
{
	int32 PPass = 0, PFail = 0;
	void PCheck(bool bOk, const FString& What) { UE_LOG(LogTemp, Log, TEXT("JEEBPRGTEST %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); (bOk ? PPass : PFail)++; }
	AKnightCharacter* PByKey(UWorld* W, const TCHAR* Key)
	{
		for (TActorIterator<AKnightCharacter> It(W); It; ++It)
			if (const AKnightPlayerController* PC = Cast<AKnightPlayerController>(It->GetController())) if (PC->bLoggedIn && PC->AccountKey == Key) return *It;
		return nullptr;
	}
}
#endif

void AKnightCharacter::TickProgressTest(float Dt)
{
#if !UE_BUILD_SHIPPING
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("ProgressTest"));
	static const bool bShotFx = FParse::Param(FCommandLine::Get(), TEXT("JeebShot")) && FParse::Param(FCommandLine::Get(), TEXT("ShotLevelFx"));
	if (bShotFx && IsLocallyControlled() && GetNetMode() == NM_Standalone)
	{
		UWorld* W = GetWorld();
		const float Now = W->GetTimeSeconds();
		static float Spin = -1.f;
		if (Spin < 0.f) { Spin = 35.f; FParse::Value(FCommandLine::Get(), TEXT("LevelFxSpin="), Spin); }
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
			if (Now > 7.f) { FRotator R = PC->GetControlRotation(); R.Yaw += Spin * Dt; R.Pitch = -12.f; PC->SetControlRotation(R); }
		static int32 Done = 0;
		if (Now > 8.f + Done * 2.6f)
		{
			static const ESkillType Cycle[4] = { ESkillType::Mining, ESkillType::Magic, ESkillType::Woodcutting, ESkillType::Attack };
			PlayLevelUp(static_cast<uint8>(Cycle[Done % 4]), uint8(10 + Done));
			++Done;
		}
		static float FilmFrom = -1.f; static int32 FilmFrames = 0, FilmIdx = 0;
		static const bool bFilm = []() { FString V; TArray<FString> P; if (!FParse::Value(FCommandLine::Get(), TEXT("LevelFxFilm="), V, false)) return false; V.ParseIntoArray(P, TEXT("_")); if (P.Num() < 2) return false; FilmFrom = FCString::Atof(*P[0]); FilmFrames = FCString::Atoi(*P[1]); return true; }();
		if (bFilm && Now >= FilmFrom)
		{
			if (FilmIdx < FilmFrames)
			{
				FString Name = TEXT("lvlfilm");
				FParse::Value(FCommandLine::Get(), TEXT("ShotName="), Name);
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%03d.png"), *Name, FilmIdx++), false, false);
			}
			else if (FilmIdx == FilmFrames) { ++FilmIdx; UE_LOG(LogTemp, Log, TEXT("JEEBLVLFILM done, %d frames"), FilmFrames); if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("quit")); }
		}
	}
	if (!bTest || !HasAuthority() || GetNetMode() == NM_Standalone) return;
	UWorld* W = GetWorld();
	static uint64 LastFrame = 0;   // (one step a frame, whichever character ticks first)
	if (GFrameCounter == LastFrame) return;
	LastFrame = GFrameCounter;
	static int32 Stage = 0; static float T = 0.f, StageT = 0.f;
	T += Dt; StageT += Dt;
	if (Stage >= 9999) return;
	auto Next = [&]() { ++Stage; StageT = 0.f; };
	auto Done = [&]() { UE_LOG(LogTemp, Log, TEXT("JEEBPRGTEST DONE: %d passed, %d failed"), PPass, PFail); Stage = 9999; };
	AKnightCharacter* A = PByKey(W, TEXT("prga"));
	AKnightCharacter* B = PByKey(W, TEXT("prgb"));
	if (!A || !B) { if (T > 900.f) { PCheck(false, TEXT("both players logged in")); Done(); } return; }
	USkillComponent* SA = A->GetSkills();
	if (!SA) return;
	switch (Stage)
	{
	case 0:
	{
		// both players' machines must have built their world and be running smoothly (a machine still building sends nothing for
		// seconds at a time; a celebration sent then is lost to it, which is fine for play but not for this test): every connection
		// heard from within 0.25 s, for 8 s on end
		static float LiveT = 0.f;
		auto Live = [](AKnightCharacter* K) { const APlayerController* PC = Cast<APlayerController>(K->GetController()); const UNetConnection* C = PC ? PC->GetNetConnection() : nullptr; return C && FPlatformTime::Seconds() - C->LastReceiveRealtime < 0.25; };
		LiveT = (Live(A) && Live(B)) ? LiveT + Dt : 0.f;
		if (LiveT < 8.f) { if (T > 900.f) { PCheck(false, TEXT("both players' machines running smoothly")); Done(); } return; }
	}
		// prgb 5 m in front of prga, both looking at each other (so prgb's screen has prga on it for the banner)
		{
			const FVector At = A->GetActorLocation();
			const FVector Fw = A->GetActorForwardVector().GetSafeNormal2D();
			B->TeleportTo(At + Fw * 500.f + FVector(0.f, 0.f, 30.f), (-Fw).Rotation(), false, true);
			if (APlayerController* C = Cast<APlayerController>(B->GetController())) { C->SetControlRotation(FRotator(-10.f, (-Fw).Rotation().Yaw, 0.f)); C->ClientSetRotation(FRotator(-10.f, (-Fw).Rotation().Yaw, 0.f)); }   // (the camera is his machine's)
			PCheck(true, FString::Printf(TEXT("prgb placed 5 m in front of prga (%s)"), *At.ToCompactString()));
		}
		Next(); return;
	case 1:
		if (StageT < 8.f) return;
		{
			const int32 Before = SA->GetLevel(ESkillType::Mining);
			SA->AddXP(ESkillType::Mining, USkillComponent::XPForLevel(ESkillType::Mining, Before + 1) - SA->GetXPTotal(ESkillType::Mining));
			PCheck(SA->GetLevel(ESkillType::Mining) == Before + 1, FString::Printf(TEXT("one Mining level on the server: %d -> %d"), Before, SA->GetLevel(ESkillType::Mining)));
			PCheck(A->LevelPendSkill == 255, TEXT("the level-up went out at once (no gap pending)"));
		}
		Next(); return;
	case 2:
		if (StageT < 8.f) return;
		SA->AddXP(ESkillType::Woodcutting, USkillComponent::XPForLevel(ESkillType::Woodcutting, 10) - SA->GetXPTotal(ESkillType::Woodcutting));
		SA->AddXP(ESkillType::Fishing, USkillComponent::XPForLevel(ESkillType::Fishing, 2) - SA->GetXPTotal(ESkillType::Fishing));
		PCheck(SA->GetLevel(ESkillType::Woodcutting) == 10 && SA->GetLevel(ESkillType::Fishing) == 2, FString::Printf(TEXT("burst: Woodcutting %d, Fishing %d"), SA->GetLevel(ESkillType::Woodcutting), SA->GetLevel(ESkillType::Fishing)));
		PCheck(A->LevelPendSkill == static_cast<uint8>(ESkillType::Fishing), TEXT("the second level-up of the burst is held for the gap"));
		Next(); return;
	case 3:
		if (StageT < 1.f) return;
		PCheck(A->LevelPendSkill == 255, TEXT("the held level-up was sent after the gap"));
		Next(); return;
	case 4:
		if (StageT < 8.f) return;
		SA->AddXP(ESkillType::Mining, USkillComponent::MaxXP(ESkillType::Mining));
		PCheck(SA->GetLevel(ESkillType::Mining) == USkillComponent::MaxLevel, FString::Printf(TEXT("Mining to the top level: %d"), SA->GetLevel(ESkillType::Mining)));
		Next(); return;
	case 5:
		if (StageT < 10.f) return;
		Done(); return;
	default: return;
	}
#endif
}
