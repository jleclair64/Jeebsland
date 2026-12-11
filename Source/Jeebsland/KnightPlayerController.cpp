#include "KnightPlayerController.h"
#include "KnightGameState.h"
#include "KnightGameMode.h"
#include "JeebGameInstance.h"
#include "JeebSave.h"
#include "JeebChat.h"
#include "KnightHUD.h"
#include "GameFramework/PlayerState.h"
#include "Terrain.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "GameFramework/GameSession.h"
#include "UObject/Package.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "JeebTestKit.h"

AKnightPlayerController::AKnightPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AKnightPlayerController::BeginPlay()
{
	Super::BeginPlay();
	ConnectTime = FPlatformTime::Seconds();
}

void AKnightPlayerController::SendLogin()
{
	if (bSentLogin) return;
	bSentLogin = true;
	// (the playable troll, 2026-11-19: -PlayAs=Troll asks for a troll before the login, so the pawn the login gives is one)
	{
		FString As;
		if (FParse::Value(FCommandLine::Get(), TEXT("PlayAs="), As)) ServerChooseClass(As.Equals(TEXT("Troll"), ESearchCase::IgnoreCase));
		if (As.Equals(TEXT("Wizard"), ESearchCase::IgnoreCase)) ServerChooseWizard();
	}
	UJeebGameInstance* GI = GetGameInstance<UJeebGameInstance>();
	// Playing as a client in the editor (no starting screen): a test account per editor window, no password
	if (GetWorld()->WorldType == EWorldType::PIE || !GI || GI->LoginName.IsEmpty())
	{
		const int32 Id = FMath::Max(1, GetWorld()->GetOutermost()->GetPIEInstanceID());
		ServerLogin(FString::Printf(TEXT("Tester %d"), Id), FString(), false, true);
		return;
	}
	ServerLogin(GI->LoginName, GI->LoginPassword, GI->bCreateAccount, false);
}

void AKnightPlayerController::ServerChooseClass_Implementation(bool bTroll)
{
	if (!bLoggedIn) ClassChoice = bTroll ? 1 : 0;   // (chosen before the pawn comes; no changing after)
}

void AKnightPlayerController::ServerChooseWizard_Implementation()
{
	if (!bLoggedIn) ClassChoice = 2;   // (chosen before the pawn comes; no changing after)
}

void AKnightPlayerController::ServerLogin_Implementation(const FString& Name, const FString& Password, bool bCreate, bool bDev)
{
	if (AKnightGameMode* GM = GetWorld()->GetAuthGameMode<AKnightGameMode>()) GM->TryLogin(this, Name, Password, bCreate, bDev);
}

void AKnightPlayerController::ClientLoginResult_Implementation(bool bOk, const FString& Message)
{
	bLoginDone = true;
	UJeebGameInstance* GI = GetGameInstance<UJeebGameInstance>();
	if (bOk)
	{
		if (GI) { GI->bJoining = false; GI->bCreateAccount = false; GI->MenuMessage.Reset(); }
		return;
	}
	if (GI) GI->ReturnToMenu(Message);   // refused: back to the starting screen with the reason
}

void AKnightPlayerController::ServerChat_Implementation(const FString& Text, bool bWorld)
{
	if (GetNetMode() != NM_Standalone && !bLoggedIn) return;   // (online: only players who are in)
	APawn* Me = GetPawn();
	if (!Me) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastChatTime < JeebChat::MinGap) { ClientChat(FString(), TEXT("You are talking too fast."), false, nullptr); return; }
	LastChatTime = Now;
	if (!AccountKey.IsEmpty() && JeebChat::IsMuted(AccountKey)) { ClientChat(FString(), TEXT("You have been muted: nobody can hear you."), false, nullptr); return; }

	const FString Clean = JeebChat::Censor(JeebChat::Clean(Text));
	if (Clean.IsEmpty()) return;
	const FString From = (PlayerState && GetNetMode() != NM_Standalone) ? PlayerState->GetPlayerName() : FString(TEXT("Knight"));
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AKnightPlayerController* Other = Cast<AKnightPlayerController>(It->Get());
		if (!Other || !Other->GetPawn()) continue;
		if (GetNetMode() != NM_Standalone && !Other->bLoggedIn) continue;
		if (Other != this && !bWorld && FVector::Dist(Other->GetPawn()->GetActorLocation(), Me->GetActorLocation()) > JeebChat::NearbyRange) continue;
		Other->ClientChat(From, Clean, bWorld, Me);
	}
}

void AKnightPlayerController::ClientChat_Implementation(const FString& From, const FString& Text, bool bWorld, AActor* Speaker)
{
	if (AKnightHUD* H = Cast<AKnightHUD>(GetHUD())) H->AddChatLine(From, Text, bWorld, Speaker);
}

void AKnightPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Server: a connection that never logs in is shown the door after two minutes. (It was 30 seconds until 2026-11-29. A player's
	// machine builds the whole world after it connects and only then sends its login; since Silver Point's mountain grew to 230 m that
	// takes 40 s or more on a busy PC, so every player in the online tests was kicked for "not logging in in time" before he arrived.)
	if (HasAuthority() && !IsLocalController() && GetNetMode() != NM_Standalone && !bLoggedIn && FPlatformTime::Seconds() - ConnectTime > 120.0)
	{
		ConnectTime = FPlatformTime::Seconds() + 1.0e6;   // (only once)
		if (AGameModeBase* GM = GetWorld()->GetAuthGameMode()) if (GM->GameSession) GM->GameSession->KickPlayer(this, FText::FromString(TEXT("You didn't log in in time.")));
	}
	// Server: whether this player gets the test kit (read about once a second; only the owner is told)
	if (HasAuthority() && FPlatformTime::Seconds() - LastTestGate > 1.0) TestGate();
}

// ---------------------------------------------------------------------------------------------------
// TEMPORARY test kit (owner, 2026-11-13; see JeebTestKit.h). The server checks the gate on every request; the client's panel
// only asks. Remove with the [Jeebsland.Testing] section.
// ---------------------------------------------------------------------------------------------------
void AKnightPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AKnightPlayerController, bTestKit, COND_OwnerOnly);
}

bool AKnightPlayerController::TestGate()
{
	if (!HasAuthority()) return false;
	LastTestGate = FPlatformTime::Seconds();
	bTestKit = JeebTestKit::Allowed(GetWorld(), bLoggedIn, AccountKey);
	return bTestKit;
}

void AKnightPlayerController::ServerTestGive_Implementation(int32 Id, bool bWear)
{
	if (!TestGate()) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastTestAsk < 0.08) return;   // (a click at a time)
	LastTestAsk = Now;
	AKnightCharacter* Knight = Cast<AKnightCharacter>(GetPawn());
	USkillComponent* Sk = Knight ? Knight->GetSkills() : nullptr;
	if (!Sk || !JeebTestKit::InCatalogue(Id)) return;
	const int32 Count = JeebTestKit::GiveCount(Id);
	int32 Free = -1;   // (gear goes into the first empty cell; remember which, to wear it from there)
	for (int32 i = 0; i < Sk->Slots.Num() && Free < 0; ++i) if (Sk->Slots[i].Id == 0) Free = i;
	if (!Sk->AddInvItem(Id, Count)) { Sk->Say(2.f, FColor::Orange, TEXT("Test kit: your pack is full.")); return; }
	if (!bWear) return;
	if (JeebItems::IsGear(Id))
	{
		if (Free >= 0 && Sk->Slots.IsValidIndex(Free) && Sk->Slots[Free].Id == Id && Sk->EquipFromSlot(Free)) Knight->RefreshEquipment();   // (the same as a click in the pack: the level gates still apply)
	}
	else if (JeebItems::IsPotion(Id))
	{
		for (int32 i = 0; i < Sk->Slots.Num(); ++i) if (Sk->Slots[i].Id == Id) { if (Sk->PotionSlot.Id != Id) Sk->SwapInvPotion(i); break; }
	}
}

void AKnightPlayerController::ServerTestLevels_Implementation(int32 Level)
{
	if (!TestGate()) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastTestAsk < 0.25) return;
	LastTestAsk = Now;
	AKnightCharacter* Knight = Cast<AKnightCharacter>(GetPawn());
	if (USkillComponent* Sk = Knight ? Knight->GetSkills() : nullptr)
	{
		Level = FMath::Clamp(Level, 1, USkillComponent::MaxLevel);
		Sk->SetAllLevels(Level);
		Sk->Say(3.f, FColor(255, 215, 90), FString::Printf(TEXT("Test kit: every skill set to level %d."), Level));
	}
}

void AKnightPlayerController::ServerTestSwapClass_Implementation(int32 Class)
{
	bool bMay = TestGate();   // (testers only, as the test kit)
#if !UE_BUILD_SHIPPING
	bMay = bMay || GetNetMode() == NM_Standalone;
#endif
	if (!bMay) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastTestAsk < 1.0) return;
	LastTestAsk = Now;
	if (AKnightCharacter* Knight = Cast<AKnightCharacter>(GetPawn())) Knight->SwapToClass(FMath::Clamp(Class, 0, 2));
}

void AKnightPlayerController::ServerTestEmptyPack_Implementation()
{
	if (!TestGate()) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastTestAsk < 0.25) return;
	LastTestAsk = Now;
	AKnightCharacter* Knight = Cast<AKnightCharacter>(GetPawn());
	if (USkillComponent* Sk = Knight ? Knight->GetSkills() : nullptr)
	{
		for (FInvSlot& S : Sk->Slots) { S.Id = 0; S.Count = 0; S.Size = 0; }
		Sk->Say(2.f, FColor(255, 215, 90), TEXT("Test kit: pack emptied."));
	}
}

void AKnightPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	// (done here rather than in BeginPlay: on a client this controller only becomes "ours" a moment after it appears)
	if (GetNetMode() == NM_Client && !bSentLogin) SendLogin();
	if (!MenuCam && !bMenuSetup && UJeebGameInstance::InMenu(this))
	{
		// The starting screen: the world behind it, seen from a camera slowly circling the old village site; the mouse is free
		bMenuSetup = true;
		MenuCam = GetWorld()->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator);
		if (MenuCam) SetViewTarget(MenuCam);
		bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	// Testing: -JeebAutoLogin=Name:Password:World[:new] skips the starting screen once (TEST ACCOUNTS ONLY: the command line
	// is written into this machine's log)
	static bool bAutoTried = false;
	FString Auto;
	if (MenuCam && !bAutoTried && !(FParse::Param(FCommandLine::Get(), TEXT("JeebFullMenu")) && AKnightGameState::WorldLoading(this)) && FParse::Value(FCommandLine::Get(), TEXT("JeebAutoLogin="), Auto, false))
	{
		bAutoTried = true;
		TArray<FString> P;
		Auto.ParseIntoArray(P, TEXT(":"), false);
		UJeebGameInstance* GI = GetGameInstance<UJeebGameInstance>();
		if (GI && P.Num() >= 3)
		{
			GI->LoginName = P[0];
			GI->LoginPassword = P[1];
			GI->bCreateAccount = P.Num() >= 4 && P[3] == TEXT("new");
			GI->JoinWorld(FMath::Max(0, FCString::Atoi(*P[2]) - 1));
		}
	}
	if (!MenuCam) return;
	// A slow circle round the old village site (empty since 2026-11-22, for the next town), looking in at its middle
	MenuClock += DeltaTime;
	const FVector2D C = JeebTerrain::VillageCenter();
	const float R = JeebTerrain::VillageHalf() + 2600.f;
	const float A = MenuClock * 0.025f + 0.6f;
	const FVector2D At = C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
	const float Ground = JeebTerrain::HeightAt(At.X, At.Y);
	const FVector Eye(At.X, At.Y, Ground + 1500.f);
	const FVector Look(C.X, C.Y, JeebTerrain::HeightAt(C.X, C.Y) + 200.f);
	MenuCam->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
}

void AKnightPlayerController::PawnLeavingGame()
{
	if (HasAuthority())
		if (AKnightGameMode* GM = GetWorld()->GetAuthGameMode<AKnightGameMode>()) GM->SaveCharacter(this);
	Super::PawnLeavingGame();
}
