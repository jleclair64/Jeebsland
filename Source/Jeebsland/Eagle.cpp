#include "Eagle.h"
#include "OakForest.h"
#include "WorldMap.h"
#include "Canopy.h"
#include "FoeData.h"
#include "HealthComponent.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "Inventory.h"
#include "Loot.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

static TAutoConsoleVariable<int32> CVarEagles(TEXT("jeeb.Eagle.Count"), 20,
	TEXT("(2026-12-09, owner: 20) How many eagles the server places over the herds when the world is built (0: none). Read once, on the server."), ECVF_Default);
static TAutoConsoleVariable<float> CVarEagleYaw(TEXT("jeeb.Eagle.MeshYaw"), 0.f,
	TEXT("Degrees the eagle's two models are turned to face the way it flies (looks only)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarEaglePitch(TEXT("jeeb.Eagle.BodyPitch"), -35.f,
	TEXT("(2026-12-09, owner: body more parallel to the ground; 2026-12-10: -35, measured in a side picture of level flight, where 0 rears the body up about 40 degrees and -15 still about 25) degrees added to the flying body's pitch, negative lowers the head (looks only)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarEagleBank(TEXT("jeeb.Eagle.Bank"), 1.f,
	TEXT("(2026-12-09) how much of a turn's true lean the flying body shows (1 all of it, 0 flat; looks only)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarEagleBankSign(TEXT("jeeb.Eagle.BankSign"), 1.f,
	TEXT("(2026-12-09) 1 or -1: which way the model rolls for a left turn (looks only; set once from a picture)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarEagleClimb(TEXT("jeeb.Eagle.ClimbTilt"), 0.4f,
	TEXT("(2026-12-09) share of the climb or dive angle the flying body tilts by (1 = the whole angle, as before; looks only)."), ECVF_Default);

namespace
{
	// the numbers (2026-11-26): health within the arrow rule (an early arrow 6.5-9: two; from about Archery 25 one)
	constexpr int32 EagleHealth = 12;
	constexpr float CruiseSpeed = 1100.f, LandSpeed = 500.f;   // cm/s
	constexpr float PeckMin = 5.f, PeckMax = 9.f;              // seconds on a kill
	constexpr float PerchMin = 25.f, PerchMax = 60.f;
	constexpr float KillReach = 30000.f;                       // a kill this near (300 m) may bring one down
	constexpr float Startle = 450.f;                           // a player this near a pecking or perched eagle sends it off
	constexpr float RespawnSecs = 480.f;
	constexpr int32 HuntXP = 30, ArcheryXP = 15;

	UStaticMesh* MeshOf(const TCHAR* Name)
	{
		static TMap<FString, UStaticMesh*> All;   // (outlives worlds, as the animals' cache)
		if (UStaticMesh** M = All.Find(Name)) return *M;
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Animals/%s.%s"), Name, Name));
		if (M) M->AddToRoot();
		UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE model %s: %s"), Name, M ? TEXT("ok") : TEXT("MISSING"));
		All.Add(Name, M);
		return M;
	}
	AKnightCharacter* HitterOf(AActor* From)
	{
		if (!From) return nullptr;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From)) return K;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From->GetInstigator())) return K;
		return Cast<AKnightCharacter>(From->GetOwner());
	}
	float NearestPlayer(UWorld* W, const FVector& P)
	{
		float Best = 1.0e9f;
		for (TActorIterator<AKnightCharacter> It(W); It; ++It) if (It->GetHealth() > 0.f) Best = FMath::Min(Best, float(FVector::Dist(It->GetActorLocation(), P)));
		return Best;
	}
	const TCHAR* const StateNames[] = { TEXT("circle"), TEXT("land"), TEXT("perch"), TEXT("peck"), TEXT("leave"), TEXT("fall"), TEXT("down") };
}

AEagle::AEagle()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetUpdateFrequency(10.f);
	SetNetCullDistanceSquared(FMath::Square(30000.f));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	JBody = CreateDefaultSubobject<USceneComponent>(TEXT("JBody"));
	JBody->SetupAttachment(Root);
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(i ? TEXT("SitBody") : TEXT("FlyBody"));
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetMobility(EComponentMobility::Movable);
		C->bAffectDynamicIndirectLighting = false;
		C->CastShadow = false;
		C->bAllowCullDistanceVolume = false;   // (the map's cull volume hides anything this small)
		(i ? SitBody : FlyBody) = C;
	}
	Hp = CreateDefaultSubobject<UHealthComponent>(TEXT("Hp"));
	Hp->Max = Hp->Cur = EagleHealth;
	Hp->BarHeight = 70.f; Hp->HitHeight = 10.f; Hp->HitRadius = 100.f;
	Rand.Initialize(4411);
}

void AEagle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AEagle, RepLoc);
	DOREPLIFETIME(AEagle, RepVel);
	DOREPLIFETIME(AEagle, RepYaw);
	DOREPLIFETIME(AEagle, RepState);
}

void AEagle::SpawnAll(UWorld* World, const TArray<FVector2D>& Homes)
{
	const int32 N = FMath::Min(CVarEagles.GetValueOnGameThread(), Homes.Num());
	if (!World || N <= 0) { UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE no eagles (%d homes)"), Homes.Num()); return; }
	// spread: every (Homes / N)th home, in the herds' fixed order (the same world every time)
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D H = Homes[(i * Homes.Num()) / N];
		const FTransform Xf(FRotator::ZeroRotator, FVector(H.X, H.Y, JeebFoes::Ground(H.X, H.Y) + 4500.f));
		AEagle* E = World->SpawnActorDeferred<AEagle>(AEagle::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!E) continue;
		E->Home = H; E->Rand.Initialize(4411 + i * 97);
		E->Radius = E->Rand.FRandRange(3500.f, 6500.f); E->Height = E->Rand.FRandRange(3800.f, 5500.f);
		E->CircleA = E->Rand.FRandRange(0.f, 2.f * PI); E->CircleDir = E->Rand.FRand() < 0.5f ? -1.f : 1.f;
		E->PerchClock = E->Rand.FRandRange(20.f, 110.f);
		E->WindA = E->Rand.FRandRange(0.f, 2.f * PI);
		E->FinishSpawning(Xf);
		UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s circles over %.0f %.0f (radius %.0f m, %.0f m up)"), *E->GetName(), H.X, H.Y, E->Radius / 100.f, E->Height / 100.f);
	}
}

void AEagle::SpawnLab(UWorld* World, const FVector2D& At, const FVector2D& Fw)
{
	// two low birds for pictures: one circling close over the lab, one that goes to perch at once
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector2D H = At + Fw * (i == 0 ? 1500.f : 600.f);
		const FTransform Xf(FRotator::ZeroRotator, FVector(H.X, H.Y, JeebFoes::Ground(H.X, H.Y) + 1500.f));
		AEagle* E = World->SpawnActorDeferred<AEagle>(AEagle::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!E) continue;
		E->Home = H; E->bLab = true; E->Rand.Initialize(77 + i);
		E->Radius = 1600.f; E->Height = 1200.f; E->PerchClock = i == 0 ? 1.0e6f : 2.f;
		if (i == 0 && FParse::Param(FCommandLine::Get(), TEXT("EagleStand"))) { E->bStand = true; E->SimLoc = Xf.GetLocation(); E->StandAt = FVector(At.X, At.Y, JeebFoes::Ground(At.X, At.Y) + 500.f); }
		E->FinishSpawning(Xf);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE lab: two eagles over %.0f %.0f"), At.X, At.Y);
}

void AEagle::OnKill(UWorld* World, const FVector& Body)
{
	if (!World) return;
	AEagle* Best = nullptr;
	float BestD = KillReach;
	for (TActorIterator<AEagle> It(World); It; ++It)
	{
		const EEagleState S = It->StateNow();
		if ((S != EEagleState::Circle && S != EEagleState::Perch) || It->bStand) continue;
		const float D = FVector::Dist2D(It->GetActorLocation(), Body);
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (!Best) return;
	if (!Best->bLab && Best->Rand.FRand() > 0.7f) { UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s ignores a kill %.0f m off"), *Best->GetName(), BestD / 100.f); return; }
	// it lands beside the body, on the ground
	const float A = Best->Rand.FRandRange(0.f, 2.f * PI);
	const FVector2D P = FVector2D(Body) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 160.f;   // (beside the body, not inside it: a lying stag is 2 m long)
	Best->KillAt = Body;
	Best->Goal = FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y));
	Best->SetState(EEagleState::Land, *FString::Printf(TEXT("a kill %.0f m off"), BestD / 100.f));
}

void AEagle::BeginPlay()
{
	Super::BeginPlay();
	Hp->GatherHurt = [this](TArray<JeebHit::FCapsule>& Out) { GatherHurt(Out); };
	if (HasAuthority())
	{
		Hp->OnDamaged = [this](AActor* From) { OnHurt(From); };
		Vel = FVector(FMath::Cos(CircleA), FMath::Sin(CircleA), 0.f) * CruiseSpeed;
		SpeedNow = CruiseSpeed;
#if !UE_BUILD_SHIPPING
		bLogMoves = FParse::Param(FCommandLine::Get(), TEXT("EagleLog"));
#endif
		StartMove(EEagleFlight::Thermal);
		ModeFor = Rand.FRandRange(4.f, 30.f);   // (each starts somewhere else in its day)
		RepLoc = GetActorLocation(); RepVel = Vel;
	}
	if (!IsRunningDedicatedServer())
	{
		FlyBody->SetStaticMesh(MeshOf(TEXT("SM_EagleFly")));
		SitBody->SetStaticMesh(MeshOf(TEXT("SM_EaglePerch")));
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("EaglePlain")))   // (test: the engine's cube and plain material, to tell the model from the drawing)
		{
			UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			SitBody->SetMaterial(0, Plain); FlyBody->SetMaterial(0, Plain);
			if (FParse::Param(FCommandLine::Get(), TEXT("EagleCube"))) SitBody->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		}
#endif
		// the wing beat (2026-12-06): M_EagleFlap bends the wing tips up and down by Time; each bird has its own copy with its own phase
		if (UMaterialInterface* Base = FlyBody->GetMaterial(0))
			if (Base->GetBaseMaterial() && Base->GetBaseMaterial()->GetName() == TEXT("M_EagleFlap"))
			{
				FlapMat = UMaterialInstanceDynamic::Create(Base, this);
				FlapMat->SetScalarParameterValue(TEXT("Phase"), float(GetUniqueID() % 97u) * 0.37f);
				FlapMat->SetScalarParameterValue(TEXT("Amp"), 0.f);
				FlyBody->SetMaterial(0, FlapMat);
			}
		LastYaw = GetActorRotation().Yaw;
		TickLook(0.f);
	}
}

void AEagle::OnRep_State() { }

void AEagle::SetState(EEagleState S, const TCHAR* Why)
{
	if (StateNow() == S) return;
	UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s %s -> %s: %s; at %.0f %.0f %.0f (%.0f m over the ground)"), *GetName(), StateNames[RepState], StateNames[uint8(S)], Why,
		GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, (GetActorLocation().Z - JeebFoes::Ground(GetActorLocation().X, GetActorLocation().Y)) / 100.f);
	RepState = uint8(S);
	StateT = 0.f;
	if (S == EEagleState::Peck) StateFor = Rand.FRandRange(PeckMin, PeckMax);
	if (S == EEagleState::Perch) StateFor = Rand.FRandRange(PerchMin, PerchMax);
	if (S == EEagleState::Circle)   // (back in the air: the steering picks up from how it flies now, on a thermal first)
	{
		SpeedNow = FMath::Max(600.f, float(FVector2D(Vel).Size())); Vz = Vel.Z; TurnRate = 0.f;
		StartMove(EEagleFlight::Thermal);
	}
	ForceNetUpdate();
}

// The bird's hit boxes: a body along its heading and its spread wings in the air; an upright body sitting
void AEagle::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	const EEagleState S = StateNow();
	if (S == EEagleState::Down || S == EEagleState::Fall) return;
	const FTransform Xf(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation());
	auto Cap = [&](const FVector& A, const FVector& B, float R, uint8 Zone) { JeebHit::FCapsule C; C.A = Xf.TransformPosition(A); C.B = Xf.TransformPosition(B); C.R = R; C.Zone = Zone; Out.Add(C); };
	if (Flying())
	{
		Cap(FVector(40.f, 0.f, 0.f), FVector(-35.f, 0.f, 0.f), 16.f, JeebHit::Z_Torso);
		Cap(FVector(45.f, 0.f, 4.f), FVector(45.f, 0.f, 4.f), 10.f, JeebHit::Z_Head);
		Cap(FVector(0.f, -90.f, 6.f), FVector(0.f, 90.f, 6.f), 13.f, JeebHit::Z_Leg);   // (the wings: "leg" damage)
	}
	else
	{
		Cap(FVector(0.f, 0.f, 18.f), FVector(-6.f, 0.f, 52.f), 16.f, JeebHit::Z_Torso);
		Cap(FVector(4.f, 0.f, 68.f), FVector(4.f, 0.f, 68.f), 9.f, JeebHit::Z_Head);
	}
}

void AEagle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 1.f);
	if (HasAuthority())
	{
		if (bStand) SetActorLocation(SimLoc);
#if !UE_BUILD_SHIPPING
		static const bool bStraight = FParse::Param(FCommandLine::Get(), TEXT("EagleStandStraight"));   // (test pictures: the stand bird flies dead level, due north, for a side view of how its body lies)
		if (bStand && bStraight) { Vel = FVector(CruiseSpeed, 0.f, 0.f); SetActorRotation(FRotator::ZeroRotator); }
		else
#endif
		TickServer(Dt);
		if (bStand) SimLoc = GetActorLocation();
		RepLoc = GetActorLocation(); RepVel = Vel;
		RepYaw = uint16(FMath::RoundToInt(FRotator::ClampAxis(GetActorRotation().Yaw) * (65536.f / 360.f)) & 0xFFFF);
	}
	else
	{
		// (2026-12-09) glide toward where the server says it is by now: this machine carries the bird on at a smoothed copy of the sent
		// velocity and closes on the sent place (run on by its age), and in the air it faces the way it really moves here, so its yaw and
		// with it the bank and pitch change smoothly between the ten updates a second (they used to step with every update)
		if (FVector(RepLoc) != LastRepLoc) { LastRepLoc = RepLoc; RepAge = 0.f; }
		RepAge = FMath::Min(RepAge + Dt, 1.2f);
		const FVector Target = FVector(RepLoc) + FVector(RepVel) * RepAge;
		FVector Me = GetActorLocation();
		float Yaw = GetActorRotation().Yaw;
		const float SentYaw = RepYaw * (360.f / 65536.f);
		if (FVector::DistSquared(Me, Target) > FMath::Square(3000.f)) { Me = Target; SmVel = RepVel; Yaw = SentYaw; }
		else
		{
			SmVel = FMath::VInterpTo(SmVel, FVector(RepVel), Dt, 5.f);
			Me += SmVel * Dt + (Target - Me) * (1.f - FMath::Exp(-3.f * Dt));
			const bool bAir = Flying() && StateNow() != EEagleState::Fall && FVector2D(SmVel).SizeSquared() > FMath::Square(150.f);
			const float WantYaw = bAir ? FMath::RadiansToDegrees(FMath::Atan2(SmVel.Y, SmVel.X)) : SentYaw;
			Yaw += FMath::FindDeltaAngleDegrees(Yaw, WantYaw) * (1.f - FMath::Exp(-(bAir ? 7.f : 12.f) * Dt));
		}
		Vel = SmVel;
		SetActorLocationAndRotation(Me, FRotator(0.f, Yaw, 0.f));
	}
	if (FlyBody->GetStaticMesh()) TickLook(Dt);
#if !UE_BUILD_SHIPPING
	if (HasAuthority() && bLogMoves && bLab && (PathLogT += Dt) >= 0.1f)   // (-EagleLog: the path, ten times a second, for the plot in Tools/eagle_path.ps1)
	{
		PathLogT = 0.f;
		const FVector L = bStand ? SimLoc : GetActorLocation();
		UE_LOG(LogTemp, Log, TEXT("JEEBEAGLEPATH %s %.2f %.0f %.0f %.0f %.1f %.1f %.1f %.2f %d %d"), *GetName(), GetWorld()->GetTimeSeconds(), L.X, L.Y, L.Z - JeebFoes::Ground(L.X, L.Y), GetActorRotation().Yaw, Bank, LookPitch, FlapAmp, int32(RepState), int32(Mode));
	}
	if (bStand && HasAuthority() && Flying()) SetActorLocation(StandAt);
#endif
	if (bLab && FlyBody && FMath::Fmod(GetWorld()->GetTimeSeconds(), 3.0) < Dt)   // (test lab: where it is and what shows)
		UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE lab %s %s at %.0f %.0f %.0f, fly body %s r %.0f, sit body %s r %.0f"), *GetName(), StateNames[RepState], GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
			FlyBody->IsVisible() ? (FlyBody->WasRecentlyRendered(0.5f) ? TEXT("shown, drawn") : FlyBody->IsRegistered() ? TEXT("shown, not drawn") : TEXT("unregistered")) : TEXT("hidden"), FlyBody->Bounds.SphereRadius, SitBody->IsVisible() ? (SitBody->WasRecentlyRendered(0.5f) ? TEXT("shown, drawn") : TEXT("shown, not drawn")) : TEXT("hidden"), SitBody->Bounds.SphereRadius); if (bLab) UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE lab sit at %s scale %s bounds %s proxy %d reg %d hidden %d/%d mat %s maxdraw %.0f"), *SitBody->GetComponentLocation().ToString(), *SitBody->GetComponentScale().ToString(), *SitBody->Bounds.Origin.ToString(), SitBody->SceneProxy != nullptr, SitBody->IsRegistered(), IsHidden(), SitBody->bHiddenInGame, *GetNameSafe(SitBody->GetMaterial(0)), SitBody->CachedMaxDrawDistance);
}

bool AEagle::Fly(const FVector& To, float Want, float Dt)
{
	const FVector Me = GetActorLocation();
	const FVector D = To - Me;
	const float Dist = D.Size();
	if (Dist < FMath::Max(60.f, Want * Dt * 1.5f)) { SetActorLocation(To); Vel = FVector::ZeroVector; return true; }
	// turn the heading toward the goal at a bird's rate, and climb or sink toward its height
	const FVector Flat = FVector(D.X, D.Y, 0.f).GetSafeNormal();
	FVector H = FVector(Vel.X, Vel.Y, 0.f).GetSafeNormal();
	if (H.IsNearlyZero()) H = Flat;
	const float Ang = FMath::Atan2(FVector::CrossProduct(H, Flat).Z, FVector::DotProduct(H, Flat));
	const float Turn = FMath::Clamp(Ang, -1.4f * Dt, 1.4f * Dt);
	H = H.RotateAngleAxisRad(Turn, FVector::UpVector);
	const float Spd = FMath::Min(Want, FMath::Max(LandSpeed, Dist * 0.9f));
	const float Climb = FMath::Clamp(D.Z * 0.8f, -500.f, 300.f);
	// close in: straight at it (a swoop, not an orbit round the goal)
	FVector V = FVector::DistSquared2D(Me, To) < FMath::Square(1500.f) ? D.GetSafeNormal() * Spd : H * Spd + FVector(0.f, 0.f, Climb);
	Vel = V;
	FVector N = Me + V * Dt;
	const float Floor = JeebFoes::Ground(N.X, N.Y) + 150.f;
	if (N.Z < Floor && FVector::DistSquared2D(N, To) > FMath::Square(1500.f)) N.Z = Floor;
	SetActorLocationAndRotation(N, FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)), 0.f));
	return false;
}

// ---------------------------------------------------------------------------------------------- the flight (2026-12-09)
// Owner: "make the bird flight paths more intricate". The server flies each bird through a chain of moves instead of one circle:
//   Thermal  circles on rising air: the column drifts with the wind and its width breathes; the bird climbs with it
//   Glide    a long, gently sinking glide (a slow S) to where the next thermal is
//   Eight    a figure of eight: one circle each way round two columns that touch
//   Swoop    down to just over the tree tops or the grass, a long low pass, then up again on beating wings
//   Stoop    a steep, fast dive at something on the ground near the herd it watches, pulled out a few metres up
//   Contour  a low glide along a hillside or the shore, following the lie of the land
// One steering rule moves it in all of them (a turn rate that eases in and out, so the bank on players' machines follows it
// smoothly; a climb rate that eases too), and it never leaves the country round its home. Players' machines are only sent where it
// is, how fast it goes and its state, as before: nothing about the moves is needed there.
namespace
{
	constexpr float Territory = 42000.f;      // cm from home: a new move starts inside this
	constexpr float CeilOver = 9500.f, FloorOver = 3000.f;   // a thermal's top and the usual lowest flight, over the ground
	bool InMap(const FVector2D& P) { return P.X > JeebWorld::MinX + 5000.f && P.X < JeebWorld::MaxX - 5000.f && P.Y > JeebWorld::MinY + 5000.f && P.Y < JeebWorld::MaxY - 5000.f; }
	const TCHAR* const FlightNames[] = { TEXT("thermal"), TEXT("glide"), TEXT("figure of eight"), TEXT("low swoop"), TEXT("stoop"), TEXT("contour glide") };
}

// A spot for the next move: Lo..Hi cm from where it is, inside its territory and the map
FVector2D AEagle::SpotNear(const FVector2D& From, float Lo, float Hi)
{
	for (int32 t = 0; t < 10; ++t)
	{
		const float A = Rand.FRandRange(0.f, 2.f * PI);
		const FVector2D P = From + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rand.FRandRange(Lo, Hi);
		if (InMap(P) && FVector2D::DistSquared(P, Home) < FMath::Square(bLab ? 6000.f : Territory)) return P;
	}
	return Home + FVector2D(Rand.FRandRange(-3000.f, 3000.f), Rand.FRandRange(-3000.f, 3000.f));
}

void AEagle::StartMove(EEagleFlight M)
{
	const FVector Me = GetActorLocation();
	const FVector2D Me2(Me);
	const FVector2D Fw = FVector2D(Vel).GetSafeNormal().IsNearlyZero() ? FVector2D(GetActorForwardVector()) : FVector2D(Vel).GetSafeNormal();
	Mode = M; ModeT = 0.f; Phase = 0; Turned = 0.f;
	const float Scale = bLab ? 0.45f : 1.f;   // (the test lab's birds keep their moves small and near)
	switch (M)
	{
	case EEagleFlight::Thermal:
		// the column is beside it, on the side it is already turning to (so it rolls into the circle rather than doubling back)
		OrbitDir = FMath::Abs(TurnRate) > 0.05f ? FMath::Sign(TurnRate) : (Rand.FRand() < 0.5f ? -1.f : 1.f);
		OrbitR = Rand.FRandRange(2600.f, 6200.f) * Scale;
		ColA = Me2 + FVector2D(-Fw.Y, Fw.X) * OrbitDir * OrbitR;
		Wind = FVector2D(FMath::Cos(WindA), FMath::Sin(WindA)) * Rand.FRandRange(60.f, 190.f) * Scale;
		ModeFor = Rand.FRandRange(18.f, 42.f);
		break;
	case EEagleFlight::Glide:
		Aim = FVector(SpotNear(Me2, 14000.f * Scale, 34000.f * Scale), 0.f);
		ModeFor = 60.f;
		break;
	case EEagleFlight::Eight:
		OrbitDir = FMath::Abs(TurnRate) > 0.05f ? FMath::Sign(TurnRate) : (Rand.FRand() < 0.5f ? -1.f : 1.f);
		OrbitR = Rand.FRandRange(3000.f, 5200.f) * Scale;
		ColA = Me2 + FVector2D(-Fw.Y, Fw.X) * OrbitDir * OrbitR;
		ColB = Me2 - FVector2D(-Fw.Y, Fw.X) * OrbitDir * OrbitR;   // (the two circles touch where it is now)
		Lobe = 0;
		ModeFor = Rand.FRandRange(45.f, 80.f);
		break;
	case EEagleFlight::Swoop:
	{
		// a pass across open ground if there is some: the start a little ahead, the end 150-300 m on
		const FVector2D A = SpotNear(Me2 + Fw * 9000.f * Scale, 0.f, 7000.f * Scale);
		const FVector2D Dir = (A - Me2).GetSafeNormal();
		Aim = FVector(A, 0.f);
		Aim2 = FVector(A + Dir.GetRotated(Rand.FRandRange(-25.f, 25.f)) * Rand.FRandRange(15000.f, 30000.f) * Scale, 0.f);
		if (!InMap(FVector2D(Aim2))) Aim2 = FVector(Home, 0.f);
		ModeFor = 70.f;
		break;
	}
	case EEagleFlight::Stoop:
		// at something on the ground by the herd it watches (or just ahead, if that is far)
		Aim = FVector(FVector2D::Distance(Me2, Home) < 26000.f && FVector2D::Distance(Me2, Home) > 6000.f ? Home + FVector2D(Rand.FRandRange(-1500.f, 1500.f), Rand.FRandRange(-1500.f, 1500.f)) : SpotNear(Me2 + Fw * 9000.f * Scale, 0.f, 4000.f * Scale), 0.f);
		ModeFor = 30.f;
		break;
	case EEagleFlight::Contour:
		ModeFor = Rand.FRandRange(16.f, 30.f);
		ContourT = 0.f;
		ContourDir = Fw;
		break;
	}
	if (bLab || bLogMoves) UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s move: %s for up to %.0f s; at %.0f %.0f, %.0f m over the ground, %.0f m from home"), *GetName(), FlightNames[uint8(M)], ModeFor,
		Me.X, Me.Y, (Me.Z - JeebFoes::Ground(Me.X, Me.Y)) / 100.f, FVector2D::Distance(Me2, Home) / 100.f);
}

// What follows what: thermals lead to glides and low passes, high birds may stoop, low ones climb back on a thermal
void AEagle::NextMove()
{
	const FVector Me = GetActorLocation();
	const float Over = Me.Z - JeebFoes::Ground(Me.X, Me.Y);
	const bool bFar = FVector2D::DistSquared(FVector2D(Me), Home) > FMath::Square(bLab ? 5000.f : Territory * 0.85f);
#if !UE_BUILD_SHIPPING
	{   // (-EagleMoves=0123..., test films: the moves in this order, round and round)
		static FString Order; static bool bInit = false;
		if (!bInit) { bInit = true; FParse::Value(FCommandLine::Get(), TEXT("EagleMoves="), Order); }
		if (Order.Len() > 0) { StartMove(EEagleFlight(FMath::Clamp(int32(Order[MoveCount++ % Order.Len()] - TEXT('0')), 0, 5))); return; }
	}
#endif
	++MoveCount;
	if (bFar) { Aim = FVector(Home + FVector2D(Rand.FRandRange(-6000.f, 6000.f), Rand.FRandRange(-6000.f, 6000.f)), 0.f); Mode = EEagleFlight::Glide; ModeT = 0.f; ModeFor = 80.f; Phase = 0; return; }   // (too far out: glide home)
	if (Over < FloorOver + 500.f) { StartMove(EEagleFlight::Thermal); return; }   // low: climb first
	const float R = Rand.FRand();
	if (Mode == EEagleFlight::Thermal || Mode == EEagleFlight::Eight)
	{
		// off a thermal, with height to spend
		if (R < 0.40f) StartMove(EEagleFlight::Glide);
		else if (R < 0.60f) StartMove(EEagleFlight::Swoop);
		else if (R < 0.74f && Over > 5500.f) StartMove(EEagleFlight::Stoop);
		else if (R < 0.90f) StartMove(EEagleFlight::Contour);
		else StartMove(Mode == EEagleFlight::Thermal ? EEagleFlight::Eight : EEagleFlight::Glide);
		return;
	}
	if (R < 0.55f) StartMove(EEagleFlight::Thermal);
	else if (R < 0.75f) StartMove(EEagleFlight::Eight);
	else if (R < 0.88f) StartMove(EEagleFlight::Glide);
	else StartMove(EEagleFlight::Contour);
}

// One step of steered flight: turn toward Dir at a rate that eases in and out (never more than MaxTurn rad/s), reach WantSpeed
// and the height WantZ by a climb rate that eases too, and stay Clear cm over the ground here and just ahead
void AEagle::Steer(const FVector2D& Dir, float WantZ, float WantSpeed, float MaxTurn, float MaxClimb, float MaxSink, float Clear, float Dt)
{
	const FVector Me = GetActorLocation();
	FVector2D H = FVector2D(Vel).GetSafeNormal();
	if (H.IsNearlyZero()) H = FVector2D(GetActorForwardVector());
	const float Ang = FMath::Atan2(H.X * Dir.Y - H.Y * Dir.X, FVector2D::DotProduct(H, Dir));
	TurnRate = FMath::FInterpTo(TurnRate, FMath::Clamp(Ang * 1.6f, -MaxTurn, MaxTurn), Dt, 2.6f);
	H = H.GetRotated(FMath::RadiansToDegrees(TurnRate * Dt));
	SpeedNow = FMath::FInterpTo(SpeedNow, WantSpeed, Dt, 0.9f);
	// the ground here, 30 m and 80 m ahead: it rises over a hill before it reaches it
	const float G0 = JeebFoes::Ground(Me.X, Me.Y);
	const float G1 = JeebFoes::Ground(Me.X + H.X * 3000.f, Me.Y + H.Y * 3000.f), G2 = JeebFoes::Ground(Me.X + H.X * 8000.f, Me.Y + H.Y * 8000.f);
	const float Floor = FMath::Max3(G0, G1, G2 - 1500.f) + Clear;
	float Up = MaxClimb;
	if (WantZ < Floor) { WantZ = Floor; Up = FMath::Max(MaxClimb, 700.f); }   // (a hillside ahead: it may climb harder than the move asks)
	Vz = FMath::FInterpTo(Vz, FMath::Clamp((WantZ - Me.Z) * 0.7f, -MaxSink, Up), Dt, 1.6f);
	Vel = FVector(H * SpeedNow, Vz);
	FVector N = Me + Vel * Dt;
	const float Hard = JeebFoes::Ground(N.X, N.Y) + FMath::Min(Clear, 250.f);
	if (N.Z < Hard) { N.Z = Hard; Vz = FMath::Max(Vz, 0.f); }
	SetActorLocationAndRotation(N, FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(H.Y, H.X)), 0.f));
}

// Round the column at C, R out, Way +1 anticlockwise: along the circle, leaning in or out to hold the radius
FVector2D AEagle::OrbitDirAt(const FVector2D& C, float R, float Way) const
{
	const FVector2D To = FVector2D(GetActorLocation()) - C;
	const float D = To.Size();
	const FVector2D Out = D > 1.f ? To / D : FVector2D(1.f, 0.f);
	const FVector2D Tan = FVector2D(-Out.Y, Out.X) * Way;
	return (Tan - Out * FMath::Clamp((D - R) / R, -1.f, 1.f) * 0.9f).GetSafeNormal();
}

void AEagle::TickFlight(float Dt)
{
	ModeT += Dt;
	if (ModeT >= ModeFor) NextMove();
	const FVector Me = GetActorLocation();
	const FVector2D Me2(Me);
	const float G = JeebFoes::Ground(Me.X, Me.Y);
	// over the woods it keeps above the crowns (the tallest stand about 22 m)
	const float Low = JeebCanopy::Cover(Me.X, Me.Y) > 0.05f ? 2700.f : 900.f;
	switch (Mode)
	{
	case EEagleFlight::Thermal:
	{
		ColA += Wind * Dt;
		const float R = OrbitR * (1.f + 0.28f * FMath::Sin(ModeT * 0.21f + WindA));
		const float Top = G + CeilOver * (bLab ? 0.3f : 1.f);
		Steer(OrbitDirAt(ColA, R, OrbitDir), FMath::Min(Me.Z + 600.f, Top), 1050.f, 0.95f, 190.f, 150.f, FloorOver * (bLab ? 0.3f : 1.f), Dt);
		if (Me.Z > Top - 200.f && ModeT > 12.f) ModeT = ModeFor;   // (topped out: on to the next move)
		break;
	}
	case EEagleFlight::Eight:
	{
		const FVector2D C = Lobe ? ColB : ColA;
		Steer(OrbitDirAt(C, OrbitR, Lobe ? -OrbitDir : OrbitDir), FMath::Max(Me.Z - 60.f, G + FloorOver * (bLab ? 0.3f : 1.f) + 600.f), 1100.f, 1.05f, 150.f, 120.f, FloorOver * (bLab ? 0.3f : 1.f), Dt);
		Turned += FMath::Abs(TurnRate) * Dt;
		// back at the point where the circles touch, after most of a turn: over to the other circle, the other way round
		if (Turned > 4.4f && FVector2D::DistSquared(Me2, (ColA + ColB) * 0.5f) < FMath::Square(OrbitR * 0.45f)) { Lobe ^= 1; Turned = 0.f; }
		break;
	}
	case EEagleFlight::Glide:
	{
		const FVector2D To = FVector2D(Aim) - Me2;
		if (To.SizeSquared() < FMath::Square(4500.f)) { ModeT = ModeFor; break; }
		const FVector2D Dir = To.GetSafeNormal().GetRotated(14.f * FMath::Sin(ModeT * 0.45f + WindA));   // a slow S
		Steer(Dir, FMath::Max(Me.Z - 500.f, G + FloorOver * (bLab ? 0.3f : 1.f)), 1300.f, 0.6f, 120.f, 170.f, FloorOver * (bLab ? 0.3f : 0.8f), Dt);
		break;
	}
	case EEagleFlight::Swoop:
	{
		const FVector2D T = FVector2D(Phase == 0 ? Aim : Aim2);
		const FVector2D To = T - Me2;
		if (Phase == 0)
		{
			// down toward the start of the pass, the sink easing off as it nears its low height
			Steer(To.GetSafeNormal(), G + Low + 350.f, 1450.f, 0.8f, 150.f, 620.f, Low, Dt);
			if (To.SizeSquared() < FMath::Square(3500.f) || ModeT > 28.f) { Phase = 1; }
		}
		else
		{
			Steer(To.GetSafeNormal().GetRotated(8.f * FMath::Sin(ModeT * 0.9f)), G + Low + 250.f, 1350.f, 0.7f, 260.f, 300.f, Low, Dt);
			if (To.SizeSquared() < FMath::Square(3000.f)) ModeT = ModeFor;   // (the pass is flown: NextMove climbs it back on a thermal)
		}
		break;
	}
	case EEagleFlight::Stoop:
	{
		const FVector2D To = FVector2D(Aim) - Me2;
		const float GA = JeebFoes::Ground(Aim.X, Aim.Y);
		if (Phase == 0)
		{
			// lines up on it, then tips over: steep and fast, wings held
			const float Dist = To.Size();
			const bool bOver = Dist < FMath::Max(2500.f, (Me.Z - GA) * 1.1f);
			Steer(To.GetSafeNormal(), bOver ? GA + Low + 250.f : Me.Z, bOver ? 2300.f : 1250.f, 0.9f, 100.f, bOver ? 1700.f : 100.f, Low, Dt);
			if (Me.Z < GA + Low + 900.f || Dist < 900.f || ModeT > 24.f) Phase = 1;
		}
		else
		{
			// the pull-out: level over the grass for a breath, then away and up
			Steer(FVector2D(Vel).GetSafeNormal(), G + Low + 500.f, 1500.f, 0.5f, 600.f, 200.f, Low, Dt);
			if (Vz > -30.f && (Turned += Dt) > 1.6f) ModeT = ModeFor;
		}
		break;
	}
	case EEagleFlight::Contour:
	{
		ContourT -= Dt;
		if (ContourT <= 0.f)
		{
			ContourT = 0.35f;
			// along the slope (across the fall line), whichever way is nearer its heading; on level ground, straight on
			const FVector2D Grad(JeebFoes::Ground(Me.X + 3000.f, Me.Y) - JeebFoes::Ground(Me.X - 3000.f, Me.Y), JeebFoes::Ground(Me.X, Me.Y + 3000.f) - JeebFoes::Ground(Me.X, Me.Y - 3000.f));
			const FVector2D Fw = FVector2D(Vel).GetSafeNormal();
			FVector2D Along = Fw;
			if (Grad.SizeSquared() > FMath::Square(350.f)) { Along = FVector2D(-Grad.Y, Grad.X).GetSafeNormal(); if (FVector2D::DotProduct(Along, Fw) < 0.f) Along = -Along; }
			// kept inside its country and the map: bends back toward home near the edge
			const FVector2D Back = (Home - Me2).GetSafeNormal();
			const float Out = FMath::Clamp((FVector2D::Distance(Me2, Home) - Territory * 0.7f) / (Territory * 0.3f), 0.f, 1.f);
			ContourDir = (Along * (1.f - Out) + Back * Out * 1.5f).GetSafeNormal();
			if (ContourDir.IsNearlyZero()) ContourDir = Fw;
		}
		Steer(ContourDir, G + Low + 1300.f, 1200.f, 0.7f, 260.f, 260.f, Low + 300.f, Dt);
		break;
	}
	}
}

bool AEagle::FindPerch(FVector& Out)
{
	// a tree top near home: straight down from high, and the first solid thing well over the ground is a tree
	// the forest's own tree list first (2026-11-26: the trunk solids are hidden collision, so the straight-down trace found nothing)
	if (const AOakForest* F = AOakForest::Instance(GetWorld()))
		if (F->RandomTreeTop(bLab ? Home : FVector2D(GetActorLocation()), bLab ? 4000.f : 14000.f, Rand, Out))
		{
			UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s found a perch on a forest tree, %.1f m up"), *GetName(), (Out.Z - JeebFoes::Ground(Out.X, Out.Y)) / 100.f);
			return true;
		}
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	for (int32 t = 0; t < 16; ++t)
	{
		const float A = Rand.FRandRange(0.f, 2.f * PI);
		const FVector2D P = (bLab ? Home : FVector2D(GetActorLocation())) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rand.FRandRange(0.f, bLab ? 4000.f : 14000.f);
		const float G = JeebFoes::Ground(P.X, P.Y);
		FHitResult Hit;
		FCollisionQueryParams Q(TEXT("EaglePerch"), false, this);
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, G + 6000.f), FVector(P.X, P.Y, G - 100.f), Obj, Q)
			&& !GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, G + 6000.f), FVector(P.X, P.Y, G - 100.f), ECC_Visibility, Q)) continue;
		if (Hit.ImpactPoint.Z < G + 500.f || Hit.ImpactNormal.Z < 0.3f) continue;   // the ground, a rock, a wall
		Out = Hit.ImpactPoint;
		UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s found a perch on %s, %.1f m up"), *GetName(), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"), (Out.Z - G) / 100.f);
		return true;
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s found no tree to perch on near %.0f %.0f"), *GetName(), Home.X, Home.Y);
	return false;
}

void AEagle::TickServer(float Dt)
{
	StateT += Dt;
#if !UE_BUILD_SHIPPING
	{   // (-EagleShootDown=<seconds>, test only: the first lab bird in the air is brought down then, for the feather check)
		static float Down = -1.f; static bool bInit = false;
		if (!bInit) { bInit = true; FParse::Value(FCommandLine::Get(), TEXT("EagleShootDown="), Down); }
		static bool bDone = false;
		if (bLab && Down > 0.f && !bDone && GetWorld()->GetTimeSeconds() > Down && StateNow() == EEagleState::Circle) { bDone = true; Hp->Cur = 0; Die(nullptr); }
	}
#endif
	// asleep when nobody is near: a slow tick and sparse updates (it keeps circling, roughly)
	SleepClock -= Dt;
	if (SleepClock <= 0.f)
	{
		SleepClock = 1.f;
		const bool bSleep = !bLab && NearestPlayer(GetWorld(), GetActorLocation()) > 25000.f;
		if (bSleep != bSleeping)
		{
			bSleeping = bSleep;
			SetActorTickInterval(bSleep ? 0.5f : 0.f);
			SetNetUpdateFrequency(bSleep ? 1.f : 10.f);
		}
	}
	const FVector Me = GetActorLocation();
	const float GHome = JeebFoes::Ground(Home.X, Home.Y);
	switch (StateNow())
	{
	case EEagleState::Circle:
		TickFlight(Dt);
		PerchClock -= Dt;
		if (PerchClock <= 0.f)
		{
			// (2026-12-09, owner: "have them land on trees sometimes") about every minute in the air, two times in three, onto a tree top near where it is
			PerchClock = Rand.FRandRange(40.f, 100.f);
			FVector P;
			if ((bLab || Rand.FRand() < 0.65f) && Mode != EEagleFlight::Stoop && FindPerch(P)) { Goal = P; SetState(EEagleState::Land, TEXT("goes to perch")); }
		}
		break;
	case EEagleState::Land:
		if (Fly(Goal, CruiseSpeed, Dt))
		{
			const bool bTree = Goal.Z > JeebFoes::Ground(Goal.X, Goal.Y) + 300.f;
			if (!bTree) SetActorRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(KillAt.Y - Goal.Y, KillAt.X - Goal.X)), 0.f));   // (facing the body)
			SetState(bTree ? EEagleState::Perch : EEagleState::Peck, bTree ? TEXT("lands on a tree") : TEXT("lands on the kill"));
		}
		else if (StateT > 40.f) SetState(EEagleState::Leave, TEXT("could not get there"));
		break;
	case EEagleState::Perch:
	case EEagleState::Peck:
		Vel = FVector::ZeroVector;
		if (StateT > StateFor) SetState(EEagleState::Leave, StateNow() == EEagleState::Peck ? TEXT("has eaten") : TEXT("has rested"));
		else if (StateT > 1.5f && NearestPlayer(GetWorld(), Me) < Startle) SetState(EEagleState::Leave, TEXT("a player came too near"));
		break;
	case EEagleState::Leave:
	{
		// up and away, then back to its circle
		const FVector2D Fwd = FVector2D(Vel).IsNearlyZero() ? FVector2D(GetActorForwardVector()) : FVector2D(Vel).GetSafeNormal();
		const FVector Up = Me + FVector(Fwd * 900.f, 700.f);   // (straight on the way it faces, climbing: no wheel round on the spot)
		Fly(Up, CruiseSpeed, Dt);
		if (Me.Z > JeebFoes::Ground(Me.X, Me.Y) + (bLab ? 900.f : 2400.f) || StateT > 9.f) SetState(EEagleState::Circle, TEXT("back up"));
		break;
	}
	case EEagleState::Fall:
	{
		Vel.Z -= 980.f * Dt;
		Vel.X *= FMath::Exp(-0.8f * Dt); Vel.Y *= FMath::Exp(-0.8f * Dt);
		FVector N = Me + Vel * Dt;
		const float G = JeebFoes::Ground(N.X, N.Y);
		if (N.Z <= G) { N.Z = G; Vel = FVector::ZeroVector; SetState(EEagleState::Down, TEXT("hits the ground")); DropFeathers(N); }
		SetActorLocation(N);
		break;
	}
	case EEagleState::Down:
		RespawnT -= Dt;
		if (StateT > 25.f && !IsHidden()) SetActorHiddenInGame(true);
		if (RespawnT <= 0.f)
		{
			Hp->Reset(); Hp->Cur = Hp->Max;
			SetActorHiddenInGame(false);
			SetActorLocation(FVector(Home.X, Home.Y, GHome + Height));
			SetState(EEagleState::Circle, TEXT("a new one has come"));
		}
		break;
	}
}

void AEagle::OnHurt(AActor* From)
{
	if (Hp->Cur <= 0) { Die(From); return; }
	if (!Flying() || StateNow() == EEagleState::Land) SetState(EEagleState::Leave, TEXT("is hurt"));
}

void AEagle::Die(AActor* From)
{
	if (StateNow() == EEagleState::Fall || StateNow() == EEagleState::Down) return;
	AKnightCharacter* K = HitterOf(From);
	RespawnT = RespawnSecs;
	const FVector Me = GetActorLocation();
	const bool bAir = Flying();
	// (2026-12-06, owner: "the feather didn't land near the eagle") a bird above the ground, flying or on a tree top, falls and
	// drops its feathers where it lands (the old guess of where it would come down was metres off from a high fall); one already
	// on the ground drops them there and then.
	const bool bHigh = bAir || Me.Z - JeebFoes::Ground(Me.X, Me.Y) > 60.f;
	if (bHigh && StateNow() != EEagleState::Fall) Vel = bAir ? Vel : FVector::ZeroVector;
	SetState(bHigh ? EEagleState::Fall : EEagleState::Down, TEXT("is brought down"));
	const int32 N = Rand.RandRange(1, 3);
	PendingFeathers = N;
	if (!bHigh) DropFeathers(Me);
	const bool bRanged = K && FVector::Dist(K->GetActorLocation(), Me) > 450.f;
	if (USkillComponent* Sk = K ? K->FindComponentByClass<USkillComponent>() : nullptr)
	{
		Sk->AddXP(ESkillType::Hunting, HuntXP);
		Sk->AddXP(bRanged ? ESkillType::Archery : ESkillType::Attack, ArcheryXP);
		Sk->Say(4.f, FColor(255, 210, 120), FString::Printf(TEXT("You brought down an eagle%s! (+%d %s XP)"), bAir ? TEXT(" in flight") : TEXT(""), ArcheryXP, bRanged ? TEXT("Archery") : TEXT("Attack")));
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s brought down by %s %s, %.0f m up: drops %d Eagle Feathers; +%d Hunting XP"), *GetName(), K ? *K->GetName() : TEXT("nobody"),
		bAir ? TEXT("in flight") : TEXT("sitting"), (Me.Z - JeebFoes::Ground(Me.X, Me.Y)) / 100.f, N, K ? HuntXP : 0);
}

// (server) the feathers lie on the ground right under the bird, a hand's width off so they do not hide in its body
void AEagle::DropFeathers(const FVector& At)
{
	if (PendingFeathers <= 0) return;
	const FInvSlot Feathers(JeebItems::MaterialId(EItemType::EagleFeather), PendingFeathers);
	PendingFeathers = 0;
	const FVector2D P = FVector2D(At) + FVector2D(40.f, 0.f);
	if (ALootDrop* Drop = GetWorld()->SpawnActor<ALootDrop>(FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y)), FRotator::ZeroRotator))
		Drop->Setup(ELootLook::Item, TArray<FInvSlot>{ Feathers }, 0);
	UE_LOG(LogTemp, Log, TEXT("JEEBEAGLE %s feathers land at %s (bird at %s)"), *GetName(), *FVector(P.X, P.Y, 0.f).ToString(), *GetActorLocation().ToString());
}

// Every machine: which body shows, the bank in turns and the pitch in climbs and dives, the pecking bob, the bird lying when down
void AEagle::TickLook(float Dt)
{
	const EEagleState S = StateNow();
	const bool bFly = Flying();
	FlyBody->SetVisibility(bFly);
	SitBody->SetVisibility(!bFly);
	const float MeshYaw = CVarEagleYaw.GetValueOnGameThread();
	const float Yaw = GetActorRotation().Yaw;
	const float YawRate = Dt > 0.f ? FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Dt : 0.f;
	LastYaw = Yaw;
	const float T = GetWorld()->GetTimeSeconds() + float(GetUniqueID() % 97u);
	if (bFly)
	{
		const float Hs = FVector2D(Vel).Size();
		// (2026-12-09) the bank a real turn needs: tan(bank) = turn rate x speed / g (a 30 m circle at 10 m/s leans about 20 degrees, a tight swerve up to 50)
		// (2026-12-11, motion review: the lean jumped 50 degrees in under a second at a figure-of-eight reversal, a snap on a big bird)
		// the turn rate is smoothed first, the lean is held to 40 degrees and never changes faster than 30 degrees a second
		LeanTurn = Dt > 0.f ? FMath::FInterpTo(LeanTurn, YawRate, Dt, 2.f) : YawRate;
		const float WantBank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(FMath::DegreesToRadians(LeanTurn) * Hs / 980.f)), -40.f, 40.f) * CVarEagleBank.GetValueOnGameThread();
		Bank += FMath::Clamp(FMath::FInterpTo(Bank, WantBank, Dt, 1.5f) - Bank, -30.f * Dt, 30.f * Dt);
		// the climb or dive angle: only ClimbTilt of it in ordinary flight (owner: flatter), all of it in a steep stoop
		const float Slope = FMath::RadiansToDegrees(FMath::Atan2(Vel.Z, FMath::Max(Hs, 100.f)));
		const float Share = FMath::Lerp(CVarEagleClimb.GetValueOnGameThread(), 1.f, Slope < 0.f ? FMath::SmoothStep(18.f, 45.f, -Slope) : 0.f);
		const float WantPitch = FMath::Clamp(Slope * Share, -60.f, 25.f);
		LookPitch = Dt > 0.f ? FMath::FInterpTo(LookPitch, WantPitch, Dt, 3.f) : WantPitch;
		float Pitch = LookPitch + CVarEaglePitch.GetValueOnGameThread();   // (2026-12-09, owner: flatter in flight)
		if (S == EEagleState::Fall) Pitch = -60.f;
		const float Glide = FMath::Sin(T * 1.3f) * 3.f;   // (a slow rock on the air)
		FlyBody->SetRelativeRotation(FRotator(Pitch, MeshYaw, CVarEagleBankSign.GetValueOnGameThread() * (Bank + Glide)));
		// wings: soaring circles glide with a few beats now and then (about 2.5 s in every 7), taking off and landing beat hard,
		// a falling bird flutters; the material beats by Time, only the strength is set here
		float Want = 0.f;
		if (S == EEagleState::Leave || S == EEagleState::Land) Want = 1.f;
		else if (S == EEagleState::Fall) Want = 0.45f;
		else { const float X = FMath::Frac(T / 6.5f); Want = 0.85f * (1.f - FMath::SmoothStep(0.72f, 0.77f, X) * (1.f - FMath::SmoothStep(0.95f, 1.f, X))); }   // (2026-12-09, owner: beating 75% of the time, gliding 25% in glides of a second or two: about 4.9 s of beats, then a 1.6 s glide)
		// (2026-12-10, owner: keep 75% beating, 25% gliding) a real climb beats harder but keeps the same glides; a stoop is flown on held wings
		if (S == EEagleState::Circle && Vel.Z > 140.f) Want *= 1.f / 0.85f;
		else if (S == EEagleState::Circle && Vel.Z < -480.f) Want = 0.f;
#if !UE_BUILD_SHIPPING
		{ static const bool bAlways = FParse::Param(FCommandLine::Get(), TEXT("EagleFlapAlways")); if (bAlways) Want = 1.f; }   // (test: every flying bird beats, for the smear film)
#endif
		FlapAmp = Dt > 0.f ? FMath::FInterpTo(FlapAmp, Want, Dt, 3.f) : Want;
		if (FlapMat) FlapMat->SetScalarParameterValue(TEXT("Amp"), FlapAmp * 48.f);
	}
	else
	{
		float Pitch = 0.f, Roll = 0.f;
		if (S == EEagleState::Peck) Pitch = -35.f * FMath::Max(0.f, FMath::Sin(T * 7.f)) - 12.f;   // head down to the kill, again and again
		if (S == EEagleState::Perch) Pitch = 2.f * FMath::Sin(T * 0.7f);
		if (S == EEagleState::Down) Roll = 85.f;
		SitBody->SetRelativeRotation(FRotator(Pitch, MeshYaw + (S == EEagleState::Perch ? 25.f * FMath::Sin(T * 0.21f) : 0.f), Roll));
		SitBody->SetRelativeLocation(FVector(0.f, 0.f, S == EEagleState::Down ? 15.f : 0.f));
	}
	JBody->SetRelativeLocation(bFly ? FVector::ZeroVector : FVector(0.f, 0.f, 35.f));
}
