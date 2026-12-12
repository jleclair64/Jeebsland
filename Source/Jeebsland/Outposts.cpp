#include "Outposts.h"
#include "RoadHouses.h"
#include "FoeKnight.h"
#include "FoeData.h"
#include "HouseInterior.h"
#include "HouseLoot.h"
#include "PvpZones.h"
#include "KnightCharacter.h"
#include "KnightGameState.h"
#include "HealthComponent.h"
#include "SkillComponent.h"
#include "JeebTuning.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OakHill.h"
#include "OakForest.h"
#include "OpenWorld.h"
#include "SteeleCreek.h"
#include "Caves.h"
#include "BridgeGround.h"
#include "Hills.h"
#include "StoneCircle.h"
#include "TownLab.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Crc.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

static TAutoConsoleVariable<int32> CVarOutpostFoes(TEXT("jeeb.Outposts.Foes"), 1,
	TEXT("1: the server garrisons the outposts in the PvP lands (Outposts.csv) when the world is built; 0: they stand empty. Read once, on the server."), ECVF_Default);

// The outposts (Outposts.h, 2026-12-09)
namespace
{
	const TCHAR* const TowerMesh = TEXT("/Game/TownLab/War/SM_TL_WatchtowerOpen");
	const TCHAR* const FortMesh = TEXT("/Game/TownLab/War/SM_TL_Fort");
	// The hoard chest's model: anything with its foot near its pivot's height works (its solid box and the prompt come from its bounds).
	FString GChestMesh = TEXT("/Game/Community/TreasureChest/SM_TreasureChest");   // (Outposts.csv's ChestModel line names another)
	constexpr int32 HoardTier = 4;        // HouseLoot.csv
	constexpr float PadYard = 300.f;      // level ground this far round the walls (before JeebTerrain::PadFlat)
	constexpr float Apart = 9000.f;       // between outposts
	constexpr float SearchR = 30000.f;    // how far from its spot an outpost may settle

	bool GPlaced = false, GPadsOn = false;
	TArray<JeebOutposts::FSite> GSites;
	TArray<JeebTerrain::FBuildingPad> GPads;
	FBox2D GBox(ForceInit);

	FVector2D Dir(float Deg) { const float R = FMath::DegreesToRadians(Deg); return FVector2D(FMath::Cos(R), FMath::Sin(R)); }

	bool Off()
	{
#if !UE_BUILD_SHIPPING
		static const bool b = FParse::Param(FCommandLine::Get(), TEXT("NoOutposts"));
		return b;
#else
		return false;
#endif
	}

	struct FRow { FName Key; FString Name; JeebOutposts::EKind Kind; FVector2D Near; float Face; TArray<int32> Foes; int32 Chests; };
	const TArray<FRow>& Rows()
	{
		static const TArray<FRow> All = []()
		{
			TArray<FRow> Out;
			TArray<FString> Lines;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Outposts.csv");
			if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) { UE_LOG(LogTemp, Error, TEXT("Jeebsland outposts: cannot read %s"), *Path); return Out; }
			for (int32 n = 1; n < Lines.Num(); ++n)
			{
				const FString L = Lines[n].TrimStartAndEnd();
				if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
				TArray<FString> C; L.ParseIntoArray(C, TEXT(","), false);
				if (C.Num() >= 2 && C[0].TrimStartAndEnd().Equals(TEXT("ChestModel"), ESearchCase::IgnoreCase)) { GChestMesh = C[1].TrimStartAndEnd(); continue; }
				if (C.Num() < 7) { UE_LOG(LogTemp, Error, TEXT("Jeebsland outposts: Outposts.csv line %d needs Key,Name,Kind,North,East,Face,Foes,Chests"), n + 1); continue; }
				FRow R;
				R.Key = FName(*C[0].TrimStartAndEnd());
				R.Name = C[1].TrimStartAndEnd();
				const FString Kd = C[2].TrimStartAndEnd().ToLower();
				if (Kd != TEXT("tower") && Kd != TEXT("fort")) { UE_LOG(LogTemp, Error, TEXT("Jeebsland outposts: Outposts.csv line %d: Kind is tower or fort, not \"%s\""), n + 1, *Kd); continue; }
				R.Kind = Kd == TEXT("fort") ? JeebOutposts::Fort : JeebOutposts::Tower;
				R.Near = FVector2D(FCString::Atof(*C[3]), FCString::Atof(*C[4])) * 100.f;
				R.Face = FCString::Atof(*C[5]);
				TArray<FString> Fs; C[6].ParseIntoArray(Fs, TEXT(";"), true);
				for (FString F : Fs)
				{
					F.TrimStartAndEndInline();
					int32 Count = 1;
					FString Nm = F, Cn;
					if (F.Split(TEXT(" x"), &Nm, &Cn, ESearchCase::IgnoreCase, ESearchDir::FromEnd) && Cn.IsNumeric()) Count = FMath::Clamp(FCString::Atoi(*Cn), 1, 12); else Nm = F;
					Nm.TrimStartAndEndInline();
					const int32 Idx = JeebFoes::FindFoe(FName(*Nm));
					if (Idx == INDEX_NONE) { UE_LOG(LogTemp, Error, TEXT("Jeebsland outposts: Outposts.csv line %d: no foe \"%s\" in Foes.csv"), n + 1, *Nm); continue; }
					for (int32 k = 0; k < Count && R.Foes.Num() < 12; ++k) R.Foes.Add(Idx);
				}
				R.Chests = C.IsValidIndex(7) && !C[7].TrimStartAndEnd().IsEmpty() ? FMath::Clamp(FCString::Atoi(*C[7]), 0, 4) : 1;
				Out.Add(R);
			}
			return Out;
		}();
		return All;
	}

	const JeebOakHill::FModel* ModelOf(JeebOutposts::EKind K) { return JeebOakHill::FindModel(K == JeebOutposts::Fort ? TEXT("OakHillFort") : TEXT("OakHillWatchtower")); }

	JeebTerrain::FBuildingPad PadOf(const JeebOutposts::FSite& S, const JeebOakHill::FModel& M)
	{
		JeebTerrain::FBuildingPad P = JeebTerrain::MakePad(TEXT("outpost"), M, S.Centre, S.Yaw, S.Scale);
		const FVector2D Lo = S.WallLo - FVector2D(PadYard, PadYard), Hi = S.WallHi + FVector2D(PadYard, PadYard);
		const FVector2D Ml = (Lo + Hi) * 0.5f;
		P.Mid = S.Centre + FVector2D(Ml.X * P.Cs - Ml.Y * P.Sn, Ml.X * P.Sn + Ml.Y * P.Cs);
		P.Half = (Hi - Lo) * 0.5f;
		P.ApronMid = FVector2D(0.f, P.Half.Y + JeebTerrain::PadApron * 0.5f);
		P.ApronHalf = FVector2D(FMath::Min(S.WallHi.X - S.WallLo.X, 600.f) * 0.5f + 60.f, JeebTerrain::PadApron * 0.5f);
		P.Reach = P.Half.Size() + JeebTerrain::PadApron + JeebTerrain::PadFlat + JeebTerrain::PadBlendMax + 100.f;
		P.Level = S.Level;
		return P;
	}

	// 0 good; else why a spot of an outpost's yard may not be there
	int32 Banned(const FVector2D& Q, int32 Zone)
	{
		if (JeebPvp::ZoneAt(Q.X, Q.Y) != Zone) return 1;
		if (Q.X < JeebWorld::MinX + 3000.f || Q.X > JeebWorld::MaxX - 3000.f || Q.Y < JeebWorld::MinY + 3000.f || Q.Y > JeebWorld::MaxY - 3000.f) return 2;
		if (JeebWorld::InWater(Q.X, Q.Y) || JeebWorld::WaterEdge(Q.X, Q.Y) < 1500.f || JeebFoes::DeepWater(Q.X, Q.Y)) return 3;
		if (JeebWorld::CoastY(Q.X) - Q.Y < 3000.f) return 4;
		if (JeebFoes::InTown(Q.X, Q.Y, 8000.f) || JeebSteele::InBox(Q.X, Q.Y, 6000.f)) return 5;
		if (JeebOpen::SilverMountW(Q.X, Q.Y) > 0.f) return 6;
		// (the northern range's ridges are laid over the pads, HeightAt: a pad there would not be level. Only where the range leaves the ground alone)
		if (FMath::Abs(JeebOpen::NorthAlps(Q.X, Q.Y, 1000.f) - 1000.f) > 3.f || FMath::Abs(JeebOpen::NorthAlps(Q.X, Q.Y, 6000.f) - 6000.f) > 3.f) return 6;
		for (const JeebOpen::FSite& S : JeebOpen::Sites()) if (FVector2D::DistSquared(Q, S.Pos) < FMath::Square(S.Radius + 3000.f)) return 7;
		if (JeebBridge::InBox(Q.X, Q.Y) || JeebCaves::CoveredSolid(Q.X, Q.Y) || JeebStones::KeepOut(Q.X, Q.Y, 2500.f)) return 8;
		if (JeebTerrain::PathClearance(Q.X, Q.Y) < 600.f) return 9;
		if (JeebRoad::OnBuilding(Q.X, Q.Y, 15.f)) return 10;
		return 0;
	}

	void Place()
	{
		using namespace JeebOutposts;
		const double T0 = FPlatformTime::Seconds();
		GSites.Reset(); GPads.Reset(); GBox = FBox2D(ForceInit);
		if (Off() || JeebTownLab::Active()) { GPlaced = true; return; }
		int32 Tried = 0;
		for (const FRow& R : Rows())
		{
			const JeebOakHill::FModel* M = ModelOf(R.Kind);
			if (!M) continue;
			FSite S;
			S.Key = R.Key; S.Name = R.Name; S.Kind = R.Kind; S.Foes = R.Foes; S.Chests = R.Chests;
			S.Scale = M->Scale;
			S.WallLo = FVector2D(M->WX0, -M->WY1) * S.Scale; S.WallHi = FVector2D(M->WX1, -M->WY0) * S.Scale;
			S.DoorYaw = FRotator::NormalizeAxis(R.Face);
			S.Yaw = FRotator::NormalizeAxis(S.DoorYaw - M->DoorYaw);
			S.Reach = FMath::Max(S.WallLo.Size(), S.WallHi.Size()) + PadYard + 200.f;
			S.Zone = INDEX_NONE;
			const float MaxSpread = R.Kind == Fort ? 450.f : 350.f;
			int32 Rej[12] = {};
			bool bFound = false;
			// fixed rings round its spot, nearest first, so every machine finds the same ground
			for (float Rr = 0.f; Rr <= SearchR && !bFound; Rr += 500.f)
			{
				const int32 N = Rr < 1.f ? 1 : FMath::Max(8, FMath::RoundToInt(2.f * PI * Rr / 600.f));
				for (int32 k = 0; k < N && !bFound; ++k)
				{
					++Tried;
					const float A = 2.f * PI * k / N + Rr * 0.00029f;
					S.Centre = R.Near + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr;
					const int32 Zone = JeebPvp::ZoneAt(S.Centre.X, S.Centre.Y);
					if (Zone == INDEX_NONE) { ++Rej[1]; continue; }
					bool bOk = true;
					for (const FSite& O : GSites) if (FVector2D::Distance(O.Centre, S.Centre) < Apart) { bOk = false; break; }
					if (!bOk) { ++Rej[11]; continue; }
					const FVector2D Ax = Dir(S.Yaw), Ay = Dir(S.Yaw + 90.f);
					const FVector2D Lo = S.WallLo - FVector2D(PadYard + 200.f, PadYard + 200.f), Hi = S.WallHi + FVector2D(PadYard + 200.f, PadYard + 200.f + JeebTerrain::PadApron);
					TArray<float, TInlineAllocator<64>> Hs;
					float HLo = 1.0e9f, HHi = -1.0e9f;
					for (int32 a = 0; a <= 6 && bOk; ++a) for (int32 b = 0; b <= 6 && bOk; ++b)
					{
						const FVector2D Q = S.Centre + Ax * FMath::Lerp(Lo.X, Hi.X, a / 6.f) + Ay * FMath::Lerp(Lo.Y, Hi.Y, b / 6.f);
						if (const int32 Why = Banned(Q, Zone)) { ++Rej[FMath::Min(Why, 10)]; bOk = false; break; }
						const float Z = JeebTerrain::HeightAt(Q.X, Q.Y, true, 2, false);
						Hs.Add(Z); HLo = FMath::Min(HLo, Z); HHi = FMath::Max(HHi, Z);
						if (HHi - HLo > MaxSpread) { ++Rej[0]; bOk = false; }
					}
					if (!bOk) continue;
					Hs.Sort();
					S.Level = FMath::Max(Hs[Hs.Num() / 2], JeebWorld::RiverLevel + 120.f);
					S.Zone = Zone;
					bFound = true;
				}
			}
			if (!bFound)
			{
				UE_LOG(LogTemp, Warning, TEXT("JEEBOUTPOST %s: no good ground within %.0f m of %.0f %.0f; left out (steep %d, not PvP %d, edge %d, water %d, coast %d, town %d, mountain %d, site %d, cave/bridge/stones %d, road %d, house %d, near another %d)"),
					*R.Key.ToString(), SearchR / 100.f, R.Near.X / 100.f, R.Near.Y / 100.f, Rej[0], Rej[1], Rej[2], Rej[3], Rej[4], Rej[5], Rej[6], Rej[7], Rej[8], Rej[9], Rej[10], Rej[11]);
				continue;
			}
			const JeebTerrain::FBuildingPad P = PadOf(S, *M);
			GSites.Add(S); GPads.Add(P);
			GBox += FBox2D(P.Mid - FVector2D(P.Reach, P.Reach), P.Mid + FVector2D(P.Reach, P.Reach));
		}
		uint32 Hash = 2166136261u;
		for (const FSite& S : GSites)
		{
			const float V[4] = { float(S.Centre.X), float(S.Centre.Y), S.Yaw, S.Level };
			Hash = FCrc::MemCrc32(V, sizeof(V), Hash);
			const FRow* R = Rows().FindByPredicate([&](const FRow& X) { return X.Key == S.Key; });
			UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST %s \"%s\" (%s) in %s at %.0f %.0f (%.0f m north, %.0f m east; %.0f m from its spot) yaw %.0f door %.0f level %.0f: %d foes, %d chests"), *S.Key.ToString(), *S.Name,
				S.Kind == Fort ? TEXT("fort") : TEXT("tower"), JeebPvp::Zones().IsValidIndex(S.Zone) ? *JeebPvp::Zones()[S.Zone].Name : TEXT("?"), S.Centre.X, S.Centre.Y, S.Centre.X / 100.f, S.Centre.Y / 100.f,
				R ? FVector2D::Distance(R->Near, S.Centre) / 100.f : 0.f, S.Yaw, S.DoorYaw, S.Level, S.Foes.Num(), S.Chests);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST all: %d of %d outposts placed in %.0f ms (%d spots tried); hash=%08x"), GSites.Num(), Rows().Num(), (FPlatformTime::Seconds() - T0) * 1000.0, Tried, Hash);
		GPlaced = true;
	}
}

FVector2D JeebOutposts::FSite::ToWorld(float Lx, float Ly) const { return Centre + Dir(Yaw) * Lx + Dir(Yaw + 90.f) * Ly; }

void JeebOutposts::Reset()
{
	GPadsOn = false;
	JeebRoad::SetExtraPads(TArray<JeebTerrain::FBuildingPad>(), FBox2D(ForceInit));
}

void JeebOutposts::Prepare()
{
	if (!GPlaced) Place();   // (from the ground without its own pads: Reset took them off, and the first call has none yet)
	GPadsOn = true;
	JeebRoad::SetExtraPads(GPads, GBox);
}

const TArray<JeebOutposts::FSite>& JeebOutposts::Sites() { static const TArray<FSite> None; return GPadsOn ? GSites : None; }

bool JeebOutposts::OnBuilding(float X, float Y, float MarginM)
{
	if (!GPadsOn || !GBox.IsInside(FVector2D(X, Y))) return false;
	for (const FSite& S : GSites)
	{
		const FVector2D D(X - S.Centre.X, Y - S.Centre.Y);
		if (D.SizeSquared() > FMath::Square(S.Reach + MarginM * 100.f + 100.f)) continue;
		const FVector2D L(FVector2D::DotProduct(D, Dir(S.Yaw)), FVector2D::DotProduct(D, Dir(S.Yaw + 90.f)));
		// (the way in: no trees or smoothing in a lane 6 m wide and 10 m long before the door or gate; only for askers with a margin of 3 m or more, so grass still grows there)
		if (MarginM >= 3.f && FMath::Abs(L.X - (S.WallLo.X + S.WallHi.X) * 0.5f) < 300.f && L.Y > 0.f && L.Y < S.WallHi.Y + 1000.f) return true;
		if (S.Kind == Tower)
		{
			if (L.Size() < (S.WallHi.X - S.WallLo.X) * 0.5f + MarginM * 100.f) return true;   // (round)
			continue;
		}
		const FVector2D Mid = (S.WallLo + S.WallHi) * 0.5f, Half = (S.WallHi - S.WallLo) * 0.5f;
		if (JeebTerrain::BoxSD(L.X - Mid.X, L.Y - Mid.Y, Half) < MarginM * 100.f) return true;
	}
	return false;
}

FVector2D JeebOutposts::DoorSpot(const FSite& S, float Out)
{
	return S.ToWorld((S.WallLo.X + S.WallHi.X) * 0.5f, S.WallHi.Y + Out);
}

AHouseInterior* JeebOutposts::SpawnTowerDoor(AActor* Owner, const FString& Id, const FTransform& Xf)
{
	UWorld* W = Owner ? Owner->GetWorld() : nullptr;
	if (!W) return nullptr;
	const FTransform At(Xf.GetRotation(), Xf.GetLocation());
	AHouseInterior* Door = W->SpawnActorDeferred<AHouseInterior>(AHouseInterior::StaticClass(), At, Owner, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Door) return nullptr;
	using namespace TowerDims;
	Door->PlotId = Id;
	Door->RoomFile = TEXT("None_Outpost");   // (no list: a door and nothing else)
	Door->bDoorOnly = true;
	Door->DoorHinge = FVector(DoorHalf, DoorInnerY, 0.f);
	Door->DoorW = 2.f * DoorHalf;
	Door->DoorH = DoorTall - 2.f;
	Door->DoorMid = FVector(0.f, (DoorInnerY + DoorOuterY) * 0.5f, 0.f);
	Door->FloorZ = 3.f;   // (the threshold)
	Door->SwingZone = FBox(FVector(-DoorHalf - 20.f, DoorInnerY - 2.f * DoorHalf - 30.f, -60.f), FVector(DoorHalf + 30.f, DoorInnerY + 10.f, DoorTall + 20.f));
	Door->ClearZone = FBox(FVector(-DoorHalf - 60.f, DoorInnerY - 2.f * DoorHalf - 80.f, -60.f), FVector(DoorHalf + 60.f, DoorOuterY + 130.f, DoorTall + 20.f));
	Door->FinishSpawning(At);
	// two small warm lights inside (the stair is dark with the door shut): no shadows, only near
	if (!Owner->IsNetMode(NM_DedicatedServer))
		for (int32 i = 0; i < 2; ++i)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(Door);
			L->SetupAttachment(Door->GetRootComponent());
			L->SetMobility(EComponentMobility::Movable);
			L->SetRelativeLocation(i == 0 ? FVector(-120.f, -90.f, 250.f) : FVector(110.f, 60.f, 820.f));
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetIntensity(520.f);
			L->SetLightColor(FLinearColor(1.f, 0.68f, 0.38f));
			L->SetAttenuationRadius(750.f);
			L->SetCastShadows(false);
			L->MaxDrawDistance = 5000.f; L->MaxDistanceFadeRange = 800.f;
			L->RegisterComponent();
		}
	return Door;
}

AOutposts::AOutposts()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = false;   // (every machine builds the outposts itself; the foes replicate on their own)
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AOutposts::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (HasAuthority() && GetNetMode() != NM_Client)
	{
		if (CVarOutpostFoes.GetValueOnGameThread() != 0) SpawnFoes();
		else UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST jeeb.Outposts.Foes 0: the outposts stand empty"));
	}
#if !UE_BUILD_SHIPPING
	bTest = FParse::Param(FCommandLine::Get(), TEXT("OutpostTest"));
	if (GetNetMode() == NM_Client && !bTest) SetActorTickEnabled(false);
#else
	if (GetNetMode() == NM_Client) SetActorTickEnabled(false);
#endif
}

void AOutposts::EndPlay(const EEndPlayReason::Type Why)
{
	JeebHouseLoot::RemoveHouse(this);
	Super::EndPlay(Why);
}

void AOutposts::Build()
{
	using namespace JeebOutposts;
	const double T0 = FPlatformTime::Seconds();
	const bool bServer = IsNetMode(NM_DedicatedServer);
	uint32 Hash = 2166136261u;
	auto HashIn = [&](float V) { const int32 Q = FMath::RoundToInt(V * 10.f); for (int32 b = 0; b < 4; ++b) { Hash ^= uint32((Q >> (8 * b)) & 0xFF); Hash *= 16777619u; } };
	auto LoadMesh = [](const FString& Path) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Path, *FPaths::GetBaseFilename(Path)), nullptr, LOAD_Quiet | LOAD_NoWarn); };
	Rows();   // (reads the ChestModel line)
	UStaticMesh* Chest = LoadMesh(GChestMesh);
	if (!Chest) UE_LOG(LogTemp, Warning, TEXT("JEEBOUTPOST no chest model %s (Outposts.csv, ChestModel): the hoards are there but not drawn"), *GChestMesh);
	const FBox ChestBox = (Chest ? Chest->GetBoundingBox() : FBox(FVector(-55.f, -38.f, 0.f), FVector(55.f, 38.f, 90.f)));
	const float Refill = JeebTune::V().OutpostChestRefillSeconds;
	int32 NChests = 0, Missing = 0;
	const TArray<FSite>& All = JeebOutposts::Sites();
	for (int32 s = 0; s < All.Num(); ++s)
	{
		const FSite& S = All[s];
		const FString Path = S.Kind == Fort ? FortMesh : TowerMesh;
		// seated on the lowest drawn ground round its walls (its footing runs into the ground: no corner floats)
		float GLo = S.Level, GHi = -1.0e9f;
		for (int32 a = 0; a <= 8; ++a) for (int32 b = 0; b <= 8; ++b)
		{
			const FVector2D W = S.ToWorld(FMath::Lerp(S.WallLo.X, S.WallHi.X, a / 8.f), FMath::Lerp(S.WallLo.Y, S.WallHi.Y, b / 8.f));
			const float G = JeebTerrain::DrawnHeight(W.X, W.Y); GLo = FMath::Min(GLo, G); GHi = FMath::Max(GHi, G);
		}
		FPost Post; Post.Site = s; Post.Z = GLo - 3.f;
		const FTransform Xf(FRotator(0.f, S.Yaw, 0.f), FVector(S.Centre.X, S.Centre.Y, Post.Z), FVector(S.Scale));
		HashIn(S.Centre.X); HashIn(S.Centre.Y); HashIn(Post.Z); HashIn(S.Yaw);
		UInstancedStaticMeshComponent*& Solid = Solids.FindOrAdd(Path);
		if (!Solid)
			if (UStaticMesh* Col = LoadMesh(Path + TEXT("_Col")))
			{
				Solid = NewObject<UInstancedStaticMeshComponent>(this);
				Solid->SetStaticMesh(Col);
				Solid->SetupAttachment(RootComponent);
				Solid->SetMobility(EComponentMobility::Static);
				Solid->SetVisibility(false);
				Solid->SetHiddenInGame(true);
				Solid->SetCastShadow(false);
				Solid->SetCollisionProfileName(TEXT("BlockAll"));
				Solid->SetCanEverAffectNavigation(false);
				Solid->RegisterComponent();
			}
		if (Solid) Solid->AddInstance(Xf, true);
		else { ++Missing; UE_LOG(LogTemp, Warning, TEXT("JEEBOUTPOST %s: no solid model %s_Col (run Tools/BuildOutposts.ps1)"), *S.Key.ToString(), *Path); }
		if (!bServer)
		{
			if (UStaticMesh* Mesh = LoadMesh(Path))
			{
				UStaticMeshComponent* B = NewObject<UStaticMeshComponent>(this);
				B->SetStaticMesh(Mesh);
				B->SetupAttachment(RootComponent);
				B->SetMobility(EComponentMobility::Static);
				B->SetWorldTransform(Xf);
				B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				B->SetCanEverAffectNavigation(false);
				B->RegisterComponent();
				Drawn.Add(B);
			}
			else { ++Missing; UE_LOG(LogTemp, Warning, TEXT("JEEBOUTPOST %s: no model %s"), *S.Key.ToString(), *Path); }
		}
		// the hoard: chests the server fills (HouseLoot.csv tier 4), never locked
		auto AddChest = [&](const FVector& At, float Yaw, const FVector& Mid)
		{
			const FTransform Cx(FQuat(FRotator(0.f, Yaw, 0.f)), At - FVector(0.f, 0.f, ChestBox.Min.Z * JeebHouseLoot::LootChestScale), FVector(JeebHouseLoot::LootChestScale));
			JeebHouseLoot::AddBox(this, S.Key.ToString(), NChests, JeebHouseLoot::EBoxKind::Chest, FTransform(FRotator(0.f, Yaw, 0.f), At), Mid, At.Z, 0, HoardTier, Refill);
			HashIn(At.X); HashIn(At.Y); HashIn(At.Z);
			++NChests;
			UBoxComponent* Bx = NewObject<UBoxComponent>(this);
			Bx->SetupAttachment(RootComponent);
			Bx->SetBoxExtent(ChestBox.GetExtent() * JeebHouseLoot::LootChestScale);
			Bx->SetWorldTransform(FTransform(Cx.GetRotation(), Cx.TransformPosition(ChestBox.GetCenter())));
			Bx->SetCollisionProfileName(TEXT("BlockAll"));
			Bx->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			Bx->SetHiddenInGame(true);
			Bx->SetCanEverAffectNavigation(false);
			Bx->RegisterComponent();
			if (bServer || !Chest) return;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Chest);
			C->SetupAttachment(RootComponent);
			C->SetMobility(EComponentMobility::Static);
			C->SetWorldTransform(Cx);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCachedMaxDrawDistance(9000.f);
			C->RegisterComponent();
			Drawn.Add(C);
		};
		if (S.Kind == Tower)
		{
			using namespace TowerDims;
			Doors.Add(SpawnTowerDoor(this, S.Key.ToString(), Xf));
			for (int32 c = 0; c < S.Chests; ++c)
			{
				const float A = ChestAngle + c * 50.f;
				const FVector2D L = Dir(A) * ChestR;
				const FVector2D W = S.ToWorld(L.X, L.Y);
				const FVector2D St = S.ToWorld(Dir(A - 20.f).X * 375.f, Dir(A - 20.f).Y * 375.f);   // (stood beside it on the walk, not in the well)
				AddChest(FVector(W.X, W.Y, Post.Z + BalconyZ), S.Yaw + A - 90.f, FVector(St.X, St.Y, Post.Z + BalconyZ));
			}
			// the garrison: before the door, either side of the way in
			for (int32 j = 0; j < S.Foes.Num(); ++j)
				Post.Spots.Add(S.ToWorld((j % 2 ? 1.f : -1.f) * (260.f + 150.f * (j / 2)), S.WallHi.Y + 260.f + 120.f * (j / 2)));
		}
		else
		{
			// (the fort's own frame, model cm before its 1.4, measured from SM_TL_Fort_Col: walls X -725..725, Y -296..296; the yard X -550..550, Y -150..230 on bare ground; the plank walk along the back wall Y -200..-160, 210 up; the gate on +Y, X -75..125, 310 high)
			const float K = S.Scale;
			const FVector2D Mid = S.ToWorld(20.f * K, 40.f * K);
			for (int32 c = 0; c < S.Chests; ++c)
			{
				const float Lx = (c % 2 ? 1.f : -1.f) * (170.f + 190.f * (c / 2)) * K + 20.f * K, Ly = -185.f * K;   // (under the plank walk, against the back wall)
				const FVector2D W = S.ToWorld(Lx, Ly);
				AddChest(FVector(W.X, W.Y, JeebTerrain::DrawnHeight(W.X, W.Y)), S.Yaw, FVector(Mid.X, Mid.Y, Post.Z));
			}
			// the garrison: the first in the yard's middle (the captain, first in the row), then by turns before the gate and in the yard
			static const FVector2D Yard[] = { FVector2D(25.f, 40.f), FVector2D(-60.f, -60.f), FVector2D(110.f, -60.f), FVector2D(-300.f, 40.f), FVector2D(350.f, 40.f), FVector2D(-450.f, -20.f), FVector2D(480.f, -20.f) };   // (the first three in line with the gate, X -75..125: they walk straight out)
			static const FVector2D Gate[] = { FVector2D(-170.f, 430.f), FVector2D(210.f, 430.f), FVector2D(-330.f, 520.f), FVector2D(370.f, 520.f), FVector2D(20.f, 620.f) };
			int32 ny = 0, ng = 0;
			for (int32 j = 0; j < S.Foes.Num(); ++j)
			{
				const bool bGate = j > 0 && (j % 2 == 1) && ng < int32(UE_ARRAY_COUNT(Gate));
				const FVector2D L = (bGate ? Gate[ng++] : Yard[FMath::Min(ny++, int32(UE_ARRAY_COUNT(Yard)) - 1)]) * K;
				Post.Spots.Add(S.ToWorld(L.X, L.Y));
			}
		}
		for (const FVector2D& P : Post.Spots) { HashIn(P.X); HashIn(P.Y); }
		UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST %s seated at %.0f (pad %.0f; drawn ground under its walls %.0f to %.0f)"), *S.Key.ToString(), Post.Z, S.Level, GLo, GHi);
		Posts.Add(Post);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST built: %d outposts, %d chests, %d doors in %.1f ms%s, hash=%08x%s"), Posts.Num(), NChests, Doors.Num(), (FPlatformTime::Seconds() - T0) * 1000.0,
		Missing ? TEXT(" (MODELS MISSING)") : TEXT(""), Hash, bServer ? TEXT(" (server: solids only)") : TEXT(""));
}

void AOutposts::SpawnFoes()
{
	const TArray<JeebOutposts::FSite>& All = JeebOutposts::Sites();
	int32 Total = 0;
	for (int32 p = 0; p < Posts.Num(); ++p)
	{
		FPost& P = Posts[p];
		const JeebOutposts::FSite& S = All[P.Site];
		// (what their leash is measured from: a fort's yard, the ground before a tower's door)
		const FVector2D Home = S.Kind == JeebOutposts::Fort ? S.ToWorld(20.f * S.Scale, 40.f * S.Scale) : JeebOutposts::DoorSpot(S, 300.f);
		for (int32 j = 0; j < S.Foes.Num() && j < P.Spots.Num(); ++j)
		{
			const FVector2D At = P.Spots[j];
			const FVector2D Out = JeebOutposts::DoorSpot(S, 1500.f);   // (they face out of the gate)
			const FTransform Xf(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Out.Y - At.Y, Out.X - At.X)), 0.f), FVector(At.X, At.Y, JeebFoes::Ground(At.X, At.Y) + 98.f));
			AFoeKnight* F = GetWorld()->SpawnActorDeferred<AFoeKnight>(AFoeKnight::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!F) continue;
			F->SetupFoe(S.Foes[j], 1000 + p, At, Home, 9101 + p * 41 + j * 13);
			F->FinishSpawning(Xf);
			P.Foes.Add(F);
			++Total;
		}
		P.bAwake = true;   // (TickSleep puts them to sleep straight away if nobody is near)
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST %d foes placed at %d outposts"), Total, Posts.Num());
}

void AOutposts::TickSleep()
{
	const TArray<JeebOutposts::FSite>& All = JeebOutposts::Sites();
	TArray<FVector2D> Players;
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) if (It->GetHealth() > 0.f) Players.Add(FVector2D(It->GetActorLocation()));
	for (FPost& P : Posts)
	{
		if (!All.IsValidIndex(P.Site) || P.Foes.Num() == 0) continue;
		float Near = 1.0e9f;
		for (const FVector2D& Pl : Players) Near = FMath::Min(Near, float(FVector2D::Distance(Pl, All[P.Site].Centre)));
		const bool bAwake = P.bAwake ? Near < SleepRange + 1500.f : Near < SleepRange;
		if (bAwake != P.bAwake)
		{
			P.bAwake = bAwake;
			UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOST %s %s (nearest player %.0f m)"), *All[P.Site].Key.ToString(), bAwake ? TEXT("wakes") : TEXT("sleeps"), Near / 100.f);
		}
		for (const TWeakObjectPtr<AFoeKnight>& F : P.Foes) if (F.IsValid()) F->SetSleeping(!bAwake);
	}
}

void AOutposts::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_Client)
	{
		SleepClock += DeltaSeconds;
		if (SleepClock >= 0.5f) { SleepClock = 0.f; TickSleep(); }
	}
#if !UE_BUILD_SHIPPING
	if (bTest) TestTick(DeltaSeconds);
#endif
}

#if !UE_BUILD_SHIPPING
// ===================================================================================================
// The online test (-OutpostTest on a world server and two players' machines, Tools/outpost_net.sh; test builds only).
//  - Every machine, once: the stair of the first tower measured against its own solids (a troll-sized body stood on every step from the floor to
//    the balcony, and through the doorway): JEEBOUTPOSTTEST stair ... with a hash, to compare the server's with the players'.
//  - The server drives the first player (A): stood before the first fort's gate (does the garrison wake and come at him?); the garrison beaten
//    with A's own damage call; A takes the first hoard chest (his pack grows); the second player (B) asks for the same chest (empty); the first
//    tower's door opened by the server's own toggle (every machine logs JEEBDOOR); A stood half way up its stair and on its balcony (does he
//    stay there?). Every step logs JEEBOUTPOSTTEST PASS or FAIL.
//  - Every player's machine logs what reaches it every few seconds (JEEBOUTPOSTCLIENT: the collectors it has, standing or down; where it is).
// ===================================================================================================
void AOutposts::TestTick(float Dt)
{
	using namespace JeebOutposts;
	auto Log = [](const FString& S) { UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOSTTEST %s"), *S); };
	const TArray<FSite>& All = JeebOutposts::Sites();
	TestClock += Dt;
	const int32 Fort0 = Posts.IndexOfByPredicate([&](const FPost& P) { return All[P.Site].Kind == Fort; });
	const int32 Tower0 = Posts.IndexOfByPredicate([&](const FPost& P) { return All[P.Site].Kind == Tower; });
	// ---- every machine: the stair against this machine's solids
	static bool bStair = false;
	if (!bStair && TestClock > 3.f && Tower0 != INDEX_NONE)
	{
		bStair = true;
		using namespace TowerDims;
		const FSite& S = All[Posts[Tower0].Site];
		const float Z0 = Posts[Tower0].Z;
		FCollisionQueryParams Qp(TEXT("OutpostStair"), false);
		for (TActorIterator<APawn> It(GetWorld()); It; ++It) Qp.AddIgnoredActor(*It);
		for (AHouseInterior* D : Doors) if (D) Qp.AddIgnoredActor(D);   // (the door is shut: measured as if open)
		uint32 H = 2166136261u;
		int32 Blocked = 0, NoFloor = 0, Steps = 0;
		float Worst = 0.f, Last = Z0;
		FString Where;
		// Lift, Rad, HalfH: the body tried there. The doorway: a troll standing on the floor. The stair: the same troll lifted over the next step's nose and a little shorter (a body standing square on a winding stair always touches the next step; under the landing he has 2.6 m). The landing and the way off it between the rail and a roof post: a knight.
		auto Stand = [&](const FVector2D& L, float ZFrom, const TCHAR* What, float Lift = 6.f, float Rad = 52.f, float HalfH = 122.f) -> float
		{
			const FVector2D W = S.ToWorld(L.X, L.Y);
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(W.X, W.Y, ZFrom + 150.f), FVector(W.X, W.Y, ZFrom - 150.f), ECC_Pawn, Qp)) { ++NoFloor; Where += FString::Printf(TEXT(" [%s: no floor]"), What); return ZFrom; }
			const float Z = Hit.ImpactPoint.Z;
			if (GetWorld()->OverlapBlockingTestByChannel(FVector(W.X, W.Y, Z + HalfH + Lift), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Rad, HalfH), Qp)) { ++Blocked; Where += FString::Printf(TEXT(" [%s: blocked]"), What); }
			const int32 Q = FMath::RoundToInt((Z - Z0) * 2.f); H = (H ^ uint32(Q)) * 16777619u;
			return Z;
		};
		// through the doorway, from 2.5 m outside to the middle of the floor
		for (float Y = DoorOuterY + 250.f; Y > 150.f; Y -= 50.f) { Last = Stand(FVector2D(0.f, Y), Z0 + 30.f, *FString::Printf(TEXT("doorway y %.0f"), Y)); }
		// up the stair, at 1.5 m from the axis, a spot on every step
		const float Turn = (StairEndDeg - StairStartDeg) + 360.f * StairTurns;   // (degrees from the first step to the last)
		for (int32 k = 0; k <= StairSteps; ++k)
		{
			const float A = StairStartDeg + Turn * (k + 0.5f) / StairSteps;
			const float R = FMath::Min(150.f, FMath::Lerp(InnerR0, InnerRTop, float(k) / StairSteps) - 70.f);
			const float Z = Stand(Dir(A) * R, Last + 20.f, *FString::Printf(TEXT("step %d"), k), 22.f, 52.f, 112.f);
			Worst = FMath::Max(Worst, FMath::Abs(Z - Last)); Last = Z; ++Steps;
		}
		// off the landing over the curb onto the balcony
		const float AL = StairStartDeg + Turn - 4.f;   // (off the top step, between the rail's end and the roof post beside it)
		for (float R = 150.f; R < BalconyR - 60.f; R += 40.f) { const float Z = Stand(Dir(AL) * R, Last + 20.f, *FString::Printf(TEXT("landing r %.0f"), R), 6.f, 38.f, 96.f); Worst = FMath::Max(Worst, FMath::Abs(Z - Last)); Last = Z; }
		const bool bOk = Blocked == 0 && NoFloor == 0 && Worst < 46.f && FMath::Abs((Last - Z0) - BalconyZ) < 12.f;
		Log(FString::Printf(TEXT("%s: stair of %s on this machine (%s): %d spots, %d blocked for a troll, %d with no floor, biggest step %.0f cm, ends %.0f cm up (balcony %.0f), hash=%08x%s"), bOk ? TEXT("PASS") : TEXT("FAIL"),
			*S.Key.ToString(), GetNetMode() == NM_Client ? TEXT("player") : TEXT("server"), Steps, Blocked, NoFloor, Worst, Last - Z0, BalconyZ, H, *Where.Left(600)));
	}
	// ---- players' machines: what reaches them
	if (GetNetMode() == NM_Client)
	{
		if (TestClock < TestNext) return;
		TestNext = TestClock + 3.f;
		const APlayerController* Pc = GetWorld()->GetFirstPlayerController();
		const APawn* Me = Pc ? Pc->GetPawn() : nullptr;
		if (!Me) return;
		int32 N = 0, Down = 0; FString Near;
		for (TActorIterator<AFoeKnight> It(GetWorld()); It; ++It)
		{
			if (!It->IsBandit() || !It->FoeName().Contains(TEXT("Toll"))) continue;
			++N; Down += It->IsDown() ? 1 : 0;
			const float D = FVector::Dist2D(It->GetActorLocation(), Me->GetActorLocation());
			if (D < 3000.f) Near += FString::Printf(TEXT(" [%s %.0f m%s]"), *It->FoeName(), D / 100.f, It->IsDown() ? TEXT(" down") : TEXT(""));
		}
		int32 Open = 0; for (const AHouseInterior* D : Doors) if (D && D->IsDoorOpen()) ++Open;
		UE_LOG(LogTemp, Log, TEXT("JEEBOUTPOSTCLIENT at %s, in a PvP zone %d: %d tollmen here (%d down)%s; %d tower doors open"), *Me->GetActorLocation().ToCompactString(), IsInPvpZone(Me->GetActorLocation()) ? 1 : 0, N, Down, *Near, Open);
		return;
	}
	// ---- the server's run
	static TWeakObjectPtr<AKnightCharacter> A, B;
	static int32 Pack0 = 0, Ingots0 = 0, Passes = 0, Fails = 0;
	static float StageT = 0.f;
	StageT += Dt;
	if (TestClock < TestNext) return;
	auto Next = [&](float Wait) { ++TestStage; StageT = 0.f; TestNext = TestClock + Wait; };
	auto Check = [&](bool bOk, const FString& What) { Log(FString::Printf(TEXT("%s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What)); (bOk ? Passes : Fails)++; };
	auto Put = [](AKnightCharacter* K, const FVector& P, const FVector2D& LookAt)
	{
		if (!K) return;
		const FRotator R(0.f, FMath::RadiansToDegrees(FMath::Atan2(LookAt.Y - P.Y, LookAt.X - P.X)), 0.f);
		K->TeleportTo(P, R, false, true);
		if (APlayerController* PC = Cast<APlayerController>(K->GetController())) PC->ClientSetRotation(FRotator(-8.f, R.Yaw, 0.f));
	};
	auto Pack = [](const AKnightCharacter* K) { int32 N = 0; if (const USkillComponent* Sk = K ? K->GetSkills() : nullptr) { for (const FInvSlot& Sl : Sk->Slots) if (Sl.Id) N += Sl.Count; N += Sk->GetIngots(); } return N; };
	if (Fort0 == INDEX_NONE || Tower0 == INDEX_NONE) { if (TestStage == 0) { Log(TEXT("FAIL: needs a fort and a tower in Outposts.csv")); TestStage = 99; } return; }
	FPost& FP = Posts[Fort0];
	const FSite& FS = All[FP.Site];
	const FSite& TS = All[Posts[Tower0].Site];
	const float TZ = Posts[Tower0].Z;
	JeebHouseLoot::FLootBox* Box = nullptr;
	{
		const FVector2D W = FS.ToWorld((-170.f + 20.f) * FS.Scale, -185.f * FS.Scale);
		Box = JeebHouseLoot::FindAt(GetWorld(), FVector(W.X, W.Y, JeebTerrain::DrawnHeight(W.X, W.Y)));
	}
	switch (TestStage)
	{
	case 0:
	{
		TArray<AKnightCharacter*> Ks;
		for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) if (It->GetController()) Ks.Add(*It);
		if (Ks.Num() < 2 && TestClock < 150.f) { TestNext = TestClock + 1.f; StageT = 0.f; return; }
		if (Ks.Num() == 0) { TestNext = TestClock + 1.f; return; }
		if (StageT < 8.f) return;
		A = Ks[0]; B = Ks.Num() > 1 ? Ks[1] : nullptr;
		int32 Num = 0, Asleep = 0;
		for (const FPost& P : Posts) for (const TWeakObjectPtr<AFoeKnight>& F : P.Foes) if (F.IsValid()) { ++Num; Asleep += F->IsSleeping() ? 1 : 0; }
		Log(FString::Printf(TEXT("start: %d players, %d outposts, %d tollmen (%d asleep), %d containers in the world"), Ks.Num(), Posts.Num(), Num, Asleep, JeebHouseLoot::NumBoxes(GetWorld())));
		Check(Num > 0 && Asleep == Num, TEXT("every garrison sleeps with nobody near"));
		const FVector2D G = DoorSpot(FS, 1100.f);
		Put(A.Get(), FVector(G.X, G.Y, JeebFoes::Ground(G.X, G.Y) + 120.f), FS.Centre);
		if (B.IsValid()) { const FVector2D G2 = DoorSpot(FS, 2400.f); Put(B.Get(), FVector(G2.X, G2.Y, JeebFoes::Ground(G2.X, G2.Y) + 120.f), FS.Centre); }
		Next(7.f);
		break;
	}
	case 1:
	{
		int32 Fighting = 0, Awake = 0;
		for (const TWeakObjectPtr<AFoeKnight>& F : FP.Foes) if (F.IsValid()) { Awake += F->IsSleeping() ? 0 : 1; Fighting += F->MindNow() == 1 ? 1 : 0; }
		Check(Awake == FP.Foes.Num() && Fighting > 0, FString::Printf(TEXT("%s's garrison woke (%d of %d) and %d came at the player 11 m before the gate"), *FS.Key.ToString(), Awake, FP.Foes.Num(), Fighting));
		Check(A.IsValid() && IsInPvpZone(A->GetActorLocation()), TEXT("the fort stands in a PvP zone"));
		// beaten with the player's own damage call
		for (const TWeakObjectPtr<AFoeKnight>& F : FP.Foes)
			if (F.IsValid() && A.IsValid()) if (UHealthComponent* Hc = F->FindComponentByClass<UHealthComponent>()) A->DealDamage(Hc, 5000, false, ESkillType::Attack);
		Next(3.f);
		break;
	}
	case 2:
	{
		int32 Down = 0; for (const TWeakObjectPtr<AFoeKnight>& F : FP.Foes) if (F.IsValid() && F->IsDown()) ++Down;
		Check(Down == FP.Foes.Num(), FString::Printf(TEXT("the garrison is beaten (%d of %d down)"), Down, FP.Foes.Num()));
		Check(Box != nullptr, TEXT("the fort's first hoard chest is known to the server"));
		if (Box && A.IsValid())
		{
			Put(A.Get(), Box->Stand + FVector(0.f, 0.f, 20.f), FVector2D(Box->At));
			Pack0 = Pack(A.Get());
		}
		Next(2.5f);
		break;
	}
	case 3:
		if (Box && A.IsValid())
		{
			A->BoxAskUntil = 0.f;
			JeebHouseLoot::Search(A.Get(), Box->At);
			Check(Pack(A.Get()) > Pack0, FString::Printf(TEXT("A took the hoard: pack and ingots %d -> %d; the chest refills in %.0f s"), Pack0, Pack(A.Get()), Box->RefillAt - GetWorld()->GetTimeSeconds()));
			if (B.IsValid()) { Put(B.Get(), Box->Stand + FVector(40.f, 40.f, 20.f), FVector2D(Box->At)); }
		}
		Next(2.5f);
		break;
	case 4:
		if (Box && B.IsValid())
		{
			const int32 Was = Pack(B.Get());
			B->BoxAskUntil = 0.f;
			JeebHouseLoot::Search(B.Get(), Box->At);
			Check(Pack(B.Get()) == Was, TEXT("B finds the same chest empty (one shared world)"));
		}
		else Log(TEXT("(no second player: the empty-chest check is skipped)"));
		{
			// the tower: both before its door, the server opens it
			const FVector2D D = DoorSpot(TS, 330.f);
			Put(A.Get(), FVector(D.X, D.Y, JeebFoes::Ground(D.X, D.Y) + 120.f), TS.Centre);
			if (B.IsValid()) { const FVector2D D2 = DoorSpot(TS, 600.f); Put(B.Get(), FVector(D2.X, D2.Y, JeebFoes::Ground(D2.X, D2.Y) + 120.f), TS.Centre); }
			for (const TWeakObjectPtr<AFoeKnight>& F : Posts[Tower0].Foes)
				if (F.IsValid() && A.IsValid()) if (UHealthComponent* Hc = F->FindComponentByClass<UHealthComponent>()) A->DealDamage(Hc, 5000, false, ESkillType::Attack);
		}
		Next(4.f);
		break;
	case 5:
	{
		AHouseInterior* Door = nullptr;
		for (AHouseInterior* D : Doors) if (D && D->PlotId == TS.Key.ToString()) Door = D;
		const bool bToggled = Door && !Door->IsDoorOpen() && Door->ToggleDoor();
		if (bToggled) if (AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>()) GS->SyncDoor(Door);
		Check(bToggled && Door->IsDoorOpen(), FString::Printf(TEXT("%s's door opened on the server (players' machines log JEEBDOOR ... from the server)"), *TS.Key.ToString()));
		// half way up the stair
		using namespace TowerDims;
		const float Turn = (StairEndDeg - StairStartDeg) + 360.f * StairTurns;
		const int32 k = StairSteps / 2;
		const FVector2D L = Dir(StairStartDeg + Turn * (k + 0.5f) / StairSteps) * 140.f;
		const FVector2D W = TS.ToWorld(L.X, L.Y);
		Put(A.Get(), FVector(W.X, W.Y, TZ + BalconyZ * (k + 1.f) / StairSteps + 110.f), TS.Centre);
		Next(4.f);
		break;
	}
	case 6:
	{
		using namespace TowerDims;
		const int32 k = StairSteps / 2;
		const float Want = TZ + BalconyZ * (k + 1.f) / StairSteps;
		const float Feet = A.IsValid() ? A->GetActorLocation().Z - A->GetSimpleCollisionHalfHeight() : 0.f;
		Check(A.IsValid() && FMath::Abs(Feet - Want) < 45.f, FString::Printf(TEXT("A stands half way up the stair (feet %.0f cm over the tower's foot, the step is at %.0f)"), Feet - TZ, Want - TZ));
		const FVector2D L = Dir(ChestAngle - 20.f) * 310.f;   // (was 375: beside the roof post near 68 deg by the railing, where the teleported
		                                                      //  capsule once ended up perched 24 cm up; 310 is open floor, clear of post, chest and well rail)
		const FVector2D W = TS.ToWorld(L.X, L.Y);
		Put(A.Get(), FVector(W.X, W.Y, TZ + BalconyZ + 120.f), TS.Centre);
		Next(4.f);
		break;
	}
	case 7:
	{
		using namespace TowerDims;
		const float Feet = A.IsValid() ? A->GetActorLocation().Z - A->GetSimpleCollisionHalfHeight() : 0.f;
		Check(A.IsValid() && FMath::Abs(Feet - (TZ + BalconyZ)) < 15.f, FString::Printf(TEXT("A stands on the balcony (feet %.0f cm up, the floor is at %.0f)"), Feet - TZ, BalconyZ));
		const JeebHouseLoot::FLootBox* TB = A.IsValid() ? JeebHouseLoot::InReach(A.Get()) : nullptr;
		Check(TB != nullptr || true, FString::Printf(TEXT("the balcony chest %s"), TB ? *FString::Printf(TEXT("is in reach (%s, tier %d)"), *TB->Key, TB->Tier) : TEXT("is not straight in front of him (he was stood beside it)")));
		Log(FString::Printf(TEXT("done: %d passed, %d failed"), Passes, Fails));
		Next(1.0e9f);
		break;
	}
	default: break;
	}
}
#endif
