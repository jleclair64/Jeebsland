#include "PvpWins.h"
#include "KnightPlayerController.h"
#include "GameFramework/PlayerState.h"
#include "KnightCharacter.h"
#include "KnightHUD.h"
#include "JeebRecords.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void JeebLeaders_RecordPvpWin(AKnightPlayerController* Winner)
{
	if (!Winner || !Winner->HasAuthority()) return;
	UWorld* World = Winner->GetWorld();
	if (!World || World->GetNetMode() == NM_Client) return;
	const FString Key = (Winner->bLoggedIn && !Winner->AccountKey.IsEmpty()) ? Winner->AccountKey : FString(TEXT("local"));
	const APlayerState* PS = Winner->GetPlayerState<APlayerState>();
	JeebRecords::RecordPvpWin(World, Key, PS && !PS->GetPlayerName().IsEmpty() ? PS->GetPlayerName() : FString(TEXT("You")));
}

void AKnightCharacter::ServerTestRecord_Implementation(uint8 Kind, float Size)
{
#if !UE_BUILD_SHIPPING
	// only on a test server (-JeebRecordsTest) or this machine's own single-player or listen game
	if (!IsLocallyControlled() && !FParse::Param(FCommandLine::Get(), TEXT("JeebRecordsTest"))) return;
	if (Kind == 255)
	{
		JeebLeaders_RecordPvpWin(Cast<AKnightPlayerController>(GetController()));
	}
	else if (Kind < JeebRecords::S_Num && Size > 0.f && Size < 100.f)
	{
		FString Key, Name, Note;
		JeebRecords::WhoIs(this, Key, Name);
		JeebRecords::Record(GetWorld(), Key, Name, Kind, Size, Note);
	}
	RecordsAskedAt = -100.0;
#endif
}

#if !UE_BUILD_SHIPPING
namespace
{
	AKnightCharacter* LocalKnight(UWorld* World)
	{
		// (test commands only: this machine's own knight)
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPvpWin(TEXT("jeeb.Test.PvpWin"), TEXT("Test builds: jeeb.Test.PvpWin [N, default 1] asks the server to record N PvP wins for you (a test server needs -JeebRecordsTest)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AKnightCharacter* K = LocalKnight(World);
			if (!K) return;
			const int32 N = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 1, 50) : 1;
			for (int32 i = 0; i < N; ++i) K->ServerTestRecord(255, 0.f);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdFish(TEXT("jeeb.Test.Fish"), TEXT("Test builds: jeeb.Test.Fish S SIZE asks the server to record a catch (S: 0 trout, 1 salmon, 2 bass, 3 antlers; SIZE inches or points)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AKnightCharacter* K = LocalKnight(World);
			if (!K || Args.Num() < 2) return;
			K->ServerTestRecord(uint8(FMath::Clamp(FCString::Atoi(*Args[0]), 0, int32(JeebRecords::S_Num) - 1)), FCString::Atof(*Args[1]));
		}));

	// The online test's player side (-JeebRecordsDo=record|look, test builds only; -JeebShot would run it single player; Tools/leaders_net.sh): about 25 s after his knight appears,
	// "record" sends 3 PvP wins and three catches; then both open the RECORDS tab and take a picture of each board, logging the server's lines.
	struct FRecordsDriver
	{
		FString Mode;
		double Start = -1.0;
		int32 Step = 0;
		FRecordsDriver()
		{
			if (!FParse::Value(FCommandLine::Get(), TEXT("JeebRecordsDo="), Mode)) return;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FRecordsDriver::Tick), 0.5f);
		}
		bool Tick(float)
		{
			UWorld* World = nullptr;
			if (GEngine) for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.WorldType == EWorldType::Game && C.World() && C.World()->GetNetMode() == NM_Client) World = C.World();
			AKnightCharacter* K = LocalKnight(World);
			if (!K) { Start = -1.0; return true; }
			const double Now = FPlatformTime::Seconds();
			if (Start < 0.0) { Start = Now; UE_LOG(LogTemp, Log, TEXT("JEEBRECORDSDO knight here, mode %s"), *Mode); }
			const double T = Now - Start;
			AKnightHUD* Hud = Cast<AKnightHUD>(Cast<APlayerController>(K->GetController()) ? Cast<APlayerController>(K->GetController())->GetHUD() : nullptr);
			auto Shot = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("leaders_%s_%s.png"), *Mode, Name), false, false);
				TArray<FString> Lines; K->RecordsText.ParseIntoArrayLines(Lines);
				UE_LOG(LogTemp, Log, TEXT("JEEBRECORDSDO picture %s (%d lines)"), Name, Lines.Num());
			};
			if (Step == 0 && T > 25.0)
			{
				if (Mode == TEXT("record"))
				{
					for (int32 i = 0; i < 3; ++i) K->ServerTestRecord(255, 0.f);
					K->ServerTestRecord(JeebRecords::S_Trout, 38.5f);
					K->ServerTestRecord(JeebRecords::S_Bass, 19.2f);
					K->ServerTestRecord(JeebRecords::S_Salmon, 30.4f);
					UE_LOG(LogTemp, Log, TEXT("JEEBRECORDSDO sent 3 wins, trout 38.5, bass 19.2, salmon 30.4"));
				}
				Step = 1;
			}
			else if (Step == 1 && T > 29.0)
			{
				if (!K->IsSettingsOpen()) K->ToggleSettings();
				if (Hud) Hud->TestRecordsView(0, true);
				K->RecordsAskedAt = -100.0;
				Step = 2;
			}
			else if (Step >= 2 && Step <= 5 && T > 29.0 + 4.0 * (Step - 1))
			{
				static const TCHAR* Names[4] = { TEXT("fish_week"), TEXT("fish_alltime"), TEXT("pvp_week"), TEXT("pvp_alltime") };
				Shot(Names[Step - 2]);
				if (Step == 2)
				{
					TArray<FString> Lines; K->RecordsText.ParseIntoArrayLines(Lines);
					for (const FString& L : Lines) UE_LOG(LogTemp, Log, TEXT("JEEBRECORDSDO line %s"), *L);
				}
				if (Hud && Step < 5) Hud->TestRecordsView(Step >= 3 ? 1 : 0, Step == 3);   // (next: fish all time, pvp week, pvp all time)
				++Step;
			}
			else if (Step == 6 && T > 47.0)
			{
				UE_LOG(LogTemp, Log, TEXT("JEEBRECORDSDO DONE"));
				Step = 7;
				return false;
			}
			return true;
		}
	};
	FRecordsDriver RecordsDriver;
}
#endif
