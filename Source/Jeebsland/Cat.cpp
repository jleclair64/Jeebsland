#include "Cat.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OakHill.h"
#include "DeepCaves.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"

ACat::ACat()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	BodyPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyPivot"));
	BodyPivot->SetupAttachment(Root);
	HeadPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HeadPivot"));
	HeadPivot->SetupAttachment(BodyPivot);
	HeadPivot->SetRelativeLocation(FVector(17.f, 0.f, 20.f));
	TailPivot = CreateDefaultSubobject<USceneComponent>(TEXT("TailPivot"));
	TailPivot->SetupAttachment(BodyPivot);
	TailPivot->SetRelativeLocation(FVector(-17.f, 0.f, 15.f));
	auto Leg = [&](const TCHAR* Name, float X, float Y)
	{
		USceneComponent* L = CreateDefaultSubobject<USceneComponent>(Name);
		L->SetupAttachment(BodyPivot);
		L->SetRelativeLocation(FVector(X, Y, 11.f));
		return L;
	};
	LegFL = Leg(TEXT("LegFL"), 12.f, -5.f);  LegFR = Leg(TEXT("LegFR"), 12.f, 5.f);
	LegBL = Leg(TEXT("LegBL"), -12.f, -5.f); LegBR = Leg(TEXT("LegBR"), -12.f, 5.f);

	ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));

	int32 N = 0;
	auto Part = [&](USceneComponent* Parent, UStaticMesh* M, const FVector& Loc, const FRotator& Rot, const FVector& Scale, int32 ColourRole)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("P%d"), N++));
		C->SetupAttachment(Parent);
		C->SetStaticMesh(M);
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		Parts.Add(TPair<UStaticMeshComponent*, int32>(C, ColourRole));
	};
	// Sizes are in centimetres / 100 (a cat about 50 cm long and 25 cm tall)
	Part(BodyPivot, Sphere.Object, FVector(0, 0, 17), FRotator::ZeroRotator, FVector(0.46f, 0.20f, 0.19f), 0);                 // body
	Part(BodyPivot, Sphere.Object, FVector(2, 0, 12), FRotator::ZeroRotator, FVector(0.36f, 0.15f, 0.10f), 1);                 // pale belly
	Part(HeadPivot, Sphere.Object, FVector(0, 0, 0), FRotator::ZeroRotator, FVector(0.19f, 0.17f, 0.16f), 0);                  // head
	Part(HeadPivot, Cone.Object, FVector(-1, -6.5f, 9), FRotator(0.f, 0.f, -12.f), FVector(0.06f, 0.05f, 0.09f), 3);          // ears
	Part(HeadPivot, Cone.Object, FVector(-1, 6.5f, 9), FRotator(0.f, 0.f, 12.f), FVector(0.06f, 0.05f, 0.09f), 3);
	Part(HeadPivot, Sphere.Object, FVector(7.5f, -3.5f, 2.f), FRotator::ZeroRotator, FVector(0.035f, 0.035f, 0.045f), 2);     // eyes
	Part(HeadPivot, Sphere.Object, FVector(7.5f, 3.5f, 2.f), FRotator::ZeroRotator, FVector(0.035f, 0.035f, 0.045f), 2);
	Part(HeadPivot, Sphere.Object, FVector(9.f, 0.f, -1.f), FRotator::ZeroRotator, FVector(0.03f, 0.04f, 0.025f), 3);          // nose
	Part(TailPivot, Cyl.Object, FVector(-9, 0, 8), FRotator(-35.f, 0.f, 0.f), FVector(0.045f, 0.045f, 0.30f), 0);              // tail, up and back
	Part(LegFL, Cyl.Object, FVector(0, 0, -5), FRotator::ZeroRotator, FVector(0.055f, 0.055f, 0.17f), 0);
	Part(LegFR, Cyl.Object, FVector(0, 0, -5), FRotator::ZeroRotator, FVector(0.055f, 0.055f, 0.17f), 0);
	Part(LegBL, Cyl.Object, FVector(0, 0, -5), FRotator::ZeroRotator, FVector(0.06f, 0.06f, 0.17f), 0);
	Part(LegBR, Cyl.Object, FVector(0, 0, -5), FRotator::ZeroRotator, FVector(0.06f, 0.06f, 0.17f), 0);
}

void ACat::Setup(const FVector2D& InHome, float InRoamRadius, const FLinearColor& InFur, const FLinearColor& InBelly, int32 Seed, float InFloorZ)
{
	FloorZ = InFloorZ;
	Home = InHome;
	RoamRadius = InRoamRadius;
	Fur = InFur;
	Belly = InBelly;
	Rand.Initialize(Seed);
	Goal = Home;
	StateT = Rand.FRandRange(1.f, 5.f);
}

void ACat::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	for (const TPair<UStaticMeshComponent*, int32>& P : Parts)
	{
		FLinearColor C = Fur;
		if (P.Value == 1) C = Belly;
		else if (P.Value == 2) C = FLinearColor(0.35f, 0.9f, 0.3f) * 1.4f;   // green eyes, glowing a little
		else if (P.Value == 3) C = FLinearColor(0.85f, 0.55f, 0.55f);
		if (UMaterialInstanceDynamic* M = P.Key->CreateDynamicMaterialInstance(0, Base)) M->SetVectorParameterValue(TEXT("Color"), C);
	}
	const FVector L = GetActorLocation();
	SetActorLocation(FVector(L.X, L.Y, ZAt(FVector2D(L))));
}

float ACat::ZAt(const FVector2D& P) const { return FloorZ > -1.0e8f ? FloorZ : JeebTerrain::HeightAt(P.X, P.Y); }

// (2026-12-09: cats now live in every town and in the caves, where the old village's wall and hut lists say nothing) what is solid is
// asked of the world itself: nothing stands where it would sit, and nothing between it and where it is going
bool ACat::Free(const FVector2D& P) const
{
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	return !GetWorld()->OverlapAnyTestByObjectType(FVector(P.X, P.Y, ZAt(P) + 55.f), FQuat::Identity, Obj, FCollisionShape::MakeSphere(28.f));
}

bool ACat::Way(const FVector2D& From, const FVector2D& To) const
{
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebCat), false, this);
	FHitResult Hit;
	return !GetWorld()->SweepSingleByObjectType(Hit, FVector(From.X, From.Y, ZAt(From) + 60.f), FVector(To.X, To.Y, ZAt(To) + 60.f), FQuat::Identity, Obj, FCollisionShape::MakeSphere(22.f), Q);
}

bool ACat::Open(const FVector2D& P) const
{
	if (FloorZ > -1.0e8f) return FVector2D::DistSquared(P, Home) < FMath::Square(RoamRadius);   // (a cave cat: its room's floor)
	if (JeebTerrain::PropBlocked(P.X, P.Y, 60.f) || JeebTerrain::NoGroundCover(P.X, P.Y)) return false;   // not through walls, fences or huts
	if (JeebWorld::InWater(P.X, P.Y) || JeebWorld::WaterEdge(P.X, P.Y) < 150.f) return false;                // cats keep their feet dry
	if (FMath::Abs(JeebTerrain::HeightAt(P.X + 60.f, P.Y) - JeebTerrain::HeightAt(P.X - 60.f, P.Y)) > 70.f || FMath::Abs(JeebTerrain::HeightAt(P.X, P.Y + 60.f) - JeebTerrain::HeightAt(P.X, P.Y - 60.f)) > 70.f) return false;   // nor up a cliff
	return true;
}

void ACat::PickGoal()
{
	for (int32 Try = 0; Try < 12; ++Try)
	{
		const float A = Rand.FRandRange(0.f, 2.f * PI), R = Rand.FRandRange(150.f, RoamRadius);
		const FVector2D P = Home + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
		if (Open(P) && Free(P) && Way(FVector2D(GetActorLocation()), P)) { Goal = P; return; }
	}
	Goal = Home;
}

void ACat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const float T = GetWorld()->GetTimeSeconds();
	const FVector Me = GetActorLocation();
	const FVector2D Me2(Me.X, Me.Y);
	APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);   // (looks only: this machine's own player, null-checked)
	// (2026-12-09, thirty of them) far from this machine's player a cat is not drawn and hardly ticks
	const bool bNowFar = P && FVector::DistSquared2D(P->GetActorLocation(), Me) > FMath::Square(bFar ? 8000.f : 9500.f);
	if (bNowFar != bFar) { bFar = bNowFar; SetActorHiddenInGame(bFar); SetActorTickInterval(bFar ? 0.5f : 0.f); }
	if (bFar) return;
	// once the world round it is solid (a moment after the build): off anything it was put inside, onto the nearest free spot
	if (!bSettled && (SettleT -= Dt) <= 0.f)
	{
		bSettled = true;
		for (int32 k = 0; k < 60 && !(Open(Home) && Free(Home)); ++k)
		{
			const float A = 2.4f * k, R = 60.f * FMath::Sqrt(float(k + 1));   // (a spiral outward, to about 4.6 m; a cave cat stays inside its circle)
			const FVector2D Q = FVector2D(Me) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
			if ((FloorZ > -1.0e8f || (!JeebWorld::InWater(Q.X, Q.Y) && !JeebTerrain::NoGroundCover(Q.X, Q.Y))) && Free(Q)) { Home = Q; SetActorLocation(FVector(Q.X, Q.Y, ZAt(Q))); Goal = Q; return; }
		}
	}

	// startled by the knight coming close: trot away from him
	if (P && State != EState::Flee)
	{
		const FVector2D To = FVector2D(P->GetActorLocation().X, P->GetActorLocation().Y) - Me2;
		if (To.Size() < 260.f)
		{
			State = EState::Flee;
			StateT = Rand.FRandRange(1.5f, 2.5f);
			Goal = Me2 - To.GetSafeNormal() * 450.f;
			if (!Open(Goal) || !Way(Me2, Goal)) PickGoal();
		}
	}

	StateT -= Dt;
	float Speed = 0.f;
	if (State == EState::Sit)
	{
		if (StateT <= 0.f) { State = EState::Walk; PickGoal(); StateT = 20.f; }
	}
	else
	{
		Speed = (State == EState::Flee) ? 380.f : 110.f;
		const FVector2D D = Goal - Me2;
		const float Len = D.Size();
		if (Len < 12.f || StateT <= 0.f) { State = EState::Sit; StateT = Rand.FRandRange(4.f, 14.f); Speed = 0.f; }
		else
		{
			const FVector2D N = Me2 + D / Len * Speed * Dt;
			if (Open(N))
			{
				SetActorLocation(FVector(N.X, N.Y, ZAt(N)));
				const float Want = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
				SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, Want, 360.f * Dt), 0.f));
			}
			else { State = EState::Sit; StateT = Rand.FRandRange(2.f, 5.f); Speed = 0.f; }   // blocked: sit and think
		}
	}

	// animation: legs swing when walking, the body settles when sitting, the tail sways, the head looks about
	Walking = FMath::FInterpTo(Walking, Speed > 1.f ? 1.f : 0.f, Dt, 8.f);
	SitAlpha = FMath::FInterpTo(SitAlpha, State == EState::Sit ? 1.f : 0.f, Dt, 4.f);
	Phase += Dt * (Speed > 200.f ? 16.f : 9.f) * Walking;
	const float Sw = 32.f * FMath::Sin(Phase) * Walking;
	LegFL->SetRelativeRotation(FRotator(Sw, 0.f, 0.f));
	LegBR->SetRelativeRotation(FRotator(Sw, 0.f, 0.f));
	LegFR->SetRelativeRotation(FRotator(-Sw, 0.f, 0.f));
	LegBL->SetRelativeRotation(FRotator(-Sw, 0.f, 0.f));
	BodyPivot->SetRelativeLocation(FVector(0.f, 0.f, -4.f * SitAlpha + 1.2f * FMath::Abs(FMath::Sin(Phase)) * Walking));
	BodyPivot->SetRelativeRotation(FRotator(-14.f * SitAlpha, 0.f, 0.f));   // sitting: the front rises, the back sinks
	const float Id = float(GetUniqueID() % 100);
	TailPivot->SetRelativeRotation(FRotator(0.f, 22.f * FMath::Sin(T * (State == EState::Sit ? 1.6f : 3.f) + Id), 0.f));
	HeadPivot->SetRelativeRotation(FRotator(8.f * SitAlpha * FMath::Sin(T * 0.7f), 14.f * SitAlpha * FMath::Sin(T * 0.45f + Id), 0.f));
}

// (2026-12-09, owner: "30 cats wandering all the towns and caves") Six in Oak Hill, three or four in every other town, two in the old
// village by the start, the rest in the Deeps' torch-lit rooms and at cave mouths; if a cave place is missing its cats go to the towns,
// so there are always thirty. Fixed seeds: the same cats in the same places on every machine. Looks only.
void ACat::SpawnAll(UWorld* World)
{
	if (!World) return;
	static const FLinearColor Coats[8][2] = {
		{ FLinearColor(0.72f, 0.36f, 0.10f), FLinearColor(0.95f, 0.85f, 0.70f) },   // orange tabby
		{ FLinearColor(0.04f, 0.04f, 0.05f), FLinearColor(0.08f, 0.08f, 0.09f) },   // black
		{ FLinearColor(0.45f, 0.45f, 0.48f), FLinearColor(0.93f, 0.93f, 0.93f) },   // grey and white
		{ FLinearColor(0.86f, 0.84f, 0.80f), FLinearColor(0.95f, 0.94f, 0.92f) },   // white
		{ FLinearColor(0.30f, 0.20f, 0.12f), FLinearColor(0.62f, 0.50f, 0.38f) },   // brown tabby
		{ FLinearColor(0.60f, 0.48f, 0.30f), FLinearColor(0.90f, 0.82f, 0.66f) },   // sandy
		{ FLinearColor(0.18f, 0.18f, 0.20f), FLinearColor(0.90f, 0.90f, 0.90f) },   // tuxedo
		{ FLinearColor(0.55f, 0.30f, 0.14f), FLinearColor(0.20f, 0.14f, 0.10f) },   // tortoiseshell
	};
	const int32 Want = 30;
	int32 Made = 0;
	FString Where;
	auto Put = [&](const FVector2D& H, float Roam, float Floor)
	{
		const float Z = Floor > -1.0e8f ? Floor : JeebTerrain::HeightAt(H.X, H.Y);
		ACat* C = World->SpawnActor<ACat>(FVector(H.X, H.Y, Z), FRotator(0.f, 47.f * Made, 0.f));
		if (!C) return;
		C->Setup(H, Roam, Coats[Made % 8][0], Coats[Made % 8][1], 77 + Made * 31, Floor);
		C->SetActorLocation(FVector(H.X, H.Y, Z));
		++Made;
	};
	// the caves first (what they cannot take, the towns get)
	int32 Cave = 0;
	if (JeebDeep::On() && JeebDeep::Ready())
	{
		for (const JeebDeep::FRoom& R : JeebDeep::Rooms())   // a torch-lit room each, not the lake's
			if (Cave < 3 && R.bLit && R.Kind != JeebDeep::ERoom::Lake) { Put(FVector2D(R.C), FMath::Clamp(FMath::Min(R.Rx, R.Ry) * 0.55f, 250.f, 700.f), R.C.Z); ++Cave; }
		for (const JeebDeep::FMouth& M : JeebDeep::Mouths())   // and one sunning itself outside a mouth at the foot or by the road
			if (Cave < 5 && (M.Kind == 3 || M.Kind == 2)) { const FVector2D O = FVector2D(M.At) - M.D * 700.f; Put(O, 600.f, -1.0e9f); ++Cave; }
	}
	Where += FString::Printf(TEXT("caves %d"), Cave);
	// the towns: Oak Hill most, then round the others until thirty
	struct FPlace { const TCHAR* Name; FVector2D At; int32 N; float Ring; };
	TArray<FPlace> Places;
	Places.Add({ TEXT("the old village"), JeebTerrain::VillageCenter(), 2, 2400.f });
	for (const JeebWorld::FTown& T : JeebWorld::Towns()) Places.Add({ T.Name, T.Pos, FCString::Stricmp(T.Name, TEXT("Oak Hill")) == 0 ? 6 : 3, FCString::Stricmp(T.Name, TEXT("Oak Hill")) == 0 ? 6000.f : 3200.f });
	int32 Left = Want - Made;
	for (const FPlace& P : Places) Left -= P.N;
	for (int32 i = 0; Left > 0; ++i, --Left) Places[1 + (i % (Places.Num() - 1))].N++;   // (the rest, one more per town in turn)
	for (int32 p = 0; p < Places.Num(); ++p)
	{
		const FPlace& P = Places[p];
		FRandomStream R(9000 + p * 131);
		for (int32 i = 0; i < P.N && Made < Want; ++i)
		{
			// round the middle, each in its own slice, on dry ground
			FVector2D H = P.At;
			for (int32 t = 0; t < 12; ++t)
			{
				const float A = 2.f * PI * (i + R.FRandRange(0.1f, 0.9f)) / P.N, Rr = P.Ring * R.FRandRange(0.25f, 1.f);
				H = P.At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr;
				if (!JeebWorld::InWater(H.X, H.Y) && JeebWorld::WaterEdge(H.X, H.Y) > 300.f && !JeebTerrain::NoGroundCover(H.X, H.Y) && !JeebTerrain::PropBlocked(H.X, H.Y, 60.f)) break;
			}
			Put(H, 1100.f, -1.0e9f);
		}
		Where += FString::Printf(TEXT(", %s %d"), P.Name, P.N);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCAT %d cats: %s"), Made, *Where);
}
