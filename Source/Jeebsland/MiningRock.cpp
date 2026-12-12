#include "MiningRock.h"
#include "Inventory.h"
#include "RockSnow.h"
#include "Terrain.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"

// The new looks (2026-12-11, agent minerocks; Docs/Polish/MineRocks.md). Models: Tools/BuildMineRocks.ps1 (Meshy bodies, nugget and
// crystal in Art/MineRocks; materials Tools/minerock_material.py). Custom primitive data, read by M_OreRock and M_OreAccent:
//   0 snow   1 ore amount (0 bare)   2 metal   3 style (0 pockets .. 1 veins)   4-7 ore colour   8 glow   9 ore roughness
namespace
{
	const TCHAR* const BodyPaths[3] = {
		TEXT("/Game/MineRocks/MineBodyA/SM_MineBodyA.SM_MineBodyA"),   // a broad faceted boulder, waist high
		TEXT("/Game/MineRocks/MineBodyB/SM_MineBodyB.SM_MineBodyB"),   // two leaning crags, chest high
		TEXT("/Game/MineRocks/MineBodyC/SM_MineBodyC.SM_MineBodyC"),   // a low boulder with two stones grown into its sides
	};
	const TCHAR* const SeamPath = TEXT("/Game/MineRocks/MineSeam/SM_MineSeam.SM_MineSeam");
	const TCHAR* const NuggetPath = TEXT("/Game/MineRocks/MineNugget/SM_MineNugget.SM_MineNugget");
	const TCHAR* const CrystalPath = TEXT("/Game/MineRocks/MineCrystal/SM_MineCrystal.SM_MineCrystal");
	constexpr int32 MaxBits = 5;

	// How each ore looks (looks only: which ore, its XP and drops are RollOre's table)
	struct FOreLook { EItemType T; FLinearColor C; float Metal, Style, Glow, Rough; int32 Bits; };
	const FOreLook Looks[] = {
		{ EItemType::CopperOre, FLinearColor(0.72f, 0.27f, 0.08f),   0.85f, 0.45f, 0.0f,  0.32f, 3 },   // warm orange metal, pockets and veins
		{ EItemType::TinOre,    FLinearColor(0.50f, 0.78f, 0.84f),   0.55f, 0.15f, 0.0f,  0.30f, 3 },   // pale aqua-grey pockets (plain pale grey vanished on the stone)
		{ EItemType::Coal,      FLinearColor(0.016f, 0.016f, 0.02f), 0.0f,  0.05f, 0.0f,  0.16f, 4 },   // glossy black lumps
		{ EItemType::IronOre,   FLinearColor(0.20f, 0.045f, 0.035f), 0.55f, 0.30f, 0.0f,  0.40f, 3 },   // dark maroon red-brown (lighter read as copper)
		{ EItemType::SilverOre, FLinearColor(0.85f, 0.88f, 0.95f),   0.9f,  0.90f, 0.25f, 0.18f, 3 },   // bright white veins
		{ EItemType::GoldOre,   FLinearColor(1.0f, 0.62f, 0.12f),    0.75f, 0.85f, 0.35f, 0.28f, 3 },   // gold veins (warmer: the world grade turned the first olive)
		{ EItemType::Emerald,   FLinearColor(0.04f, 0.75f, 0.28f),   0.0f,  0.4f,  1.2f,  0.12f, 5 },   // green crystals
		{ EItemType::Diamond,   FLinearColor(0.55f, 0.88f, 1.0f),    0.0f,  0.4f,  1.2f,  0.10f, 5 },   // pale blue-white crystals
	};
	const FOreLook& LookFor(EItemType T)
	{
		for (const FOreLook& L : Looks) if (L.T == T) return L;
		static FOreLook Other; Other = { T, JeebItems::OreColor(T), 0.5f, 0.5f, JeebItems::IsGem(T) ? 1.2f : 0.f, 0.3f, JeebItems::IsGem(T) ? 5 : 3 };
		return Other;
	}
	uint32 SpotSeed(const FVector& L) { return uint32(FMath::RoundToInt(L.X)) * 73856093u ^ uint32(FMath::RoundToInt(L.Y)) * 19349663u; }
}

AMiningRock::AMiningRock()
{
	Skill = ESkillType::Mining;
	GatherSeconds = 2.f;
	RespawnSeconds = 300.f; // 5 minutes
	ItemsPerGather = 1;
	MaxCharges = 5;
	StartText = TEXT("You swing your pickaxe...");
	EmptyText = TEXT("This rock is empty. Give it a few minutes.");

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	for (int32 i = 0; i < MaxBits; ++i)
	{
		UStaticMeshComponent* B = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Bit%d"), i));
		B->SetupAttachment(Root);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->SetVisibility(false);
		Bits.Add(B);
	}
}

void AMiningRock::BeginPlay()
{
	Super::BeginPlay();

	// The body, its size and turn from the rock's own spot (the same on every machine: it is what players bump into)
	FRandomStream R(int32(SpotSeed(GetActorLocation()) ^ 0x2c1b3c6d));
	int32 Kind = R.RandRange(0, 2);
	if (TestKind >= 0) { Kind = TestKind % 3; bSeam = TestKind == 3; }
	BodyKey = bSeam ? FName(TEXT("MineSeam")) : FName(*FString::Printf(TEXT("MineBody%c"), TCHAR('A' + Kind)));
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, bSeam ? SeamPath : BodyPaths[Kind]);
	if (!M) UE_LOG(LogTemp, Warning, TEXT("JEEBMINE %s is missing: run Tools/BuildMineRocks.ps1"), bSeam ? SeamPath : BodyPaths[Kind]);
	Body->SetStaticMesh(M);
	if (bSeam)
	{
		// Its face (+Y in the model) toward the room (-X here), its back run into the wall about 1.7 m behind the spot (SteeleDeepDress AddSeam)
		const FBox Bx = M ? M->GetBoundingBox() : FBox(FVector(-80.f), FVector(80.f));
		const float Deep = FMath::Max(Bx.GetSize().Y, 20.f);
		const float Stretch = FMath::Clamp(240.f / Deep, 1.f, 3.f);
		Body->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		Body->SetRelativeScale3D(FVector(R.FRandRange(0.9f, 1.1f), Stretch, R.FRandRange(0.9f, 1.05f)));
		Body->SetRelativeLocation(FVector(-45.f + Bx.Max.Y * Stretch, 0.f, 0.f));   // (the face 45 cm before the spot, the back about 1.95 m behind it)
	}
	else
	{
		const float S = R.FRandRange(0.92f, 1.1f);
		Body->SetRelativeScale3D(FVector(S * R.FRandRange(0.94f, 1.06f), S * R.FRandRange(0.94f, 1.06f), S * R.FRandRange(0.92f, 1.08f)));
	}

	const bool bClient = GetNetMode() != NM_DedicatedServer;
	if (bClient)
		Body->SetCustomPrimitiveDataFloat(0, JeebRockSnow::At(GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z));

	RollOre();
	PlaceBits();
	UpdateVisuals(MaxCharges, MaxCharges);
	if (TestFill >= 0.f) UpdateVisuals(FMath::RoundToInt(TestFill * MaxCharges), MaxCharges);
	static int32 Logged = 0;
	if (Logged++ < 12) UE_LOG(LogTemp, Log, TEXT("JEEBMINE rock %s %s body %d%s bits %d (misses %d)"), *GetName(), *UEnum::GetValueAsString(ItemType), Kind, bSeam ? TEXT(" seam") : TEXT(""), Bits.FilterByPredicate([](const UStaticMeshComponent* B) { return B->GetStaticMesh() != nullptr; }).Num(), BitMisses);
}

void AMiningRock::SpawnLineup(UWorld* World, float X, float Y)
{
#if !UE_BUILD_SHIPPING
	// rows 3 m apart along +Y: each ore on bodies A, B, C (rows 0-2), the seams (row 3, faces toward -X), emptied and half-mined rocks (row 4)
	const EItemType Ores[8] = { EItemType::CopperOre, EItemType::TinOre, EItemType::IronOre, EItemType::Coal, EItemType::SilverOre, EItemType::GoldOre, EItemType::Emerald, EItemType::Diamond };
	int32 N = 0;
	auto One = [&](float Px, float Py, int32 Kind, EItemType Ore, float Fill, float Yaw)
	{
		const FTransform Xf(FRotator(0.f, Yaw, 0.f), FVector(Px, Py, JeebTerrain::HeightAt(Px, Py) - 8.f));
		if (AMiningRock* Rk = World->SpawnActorDeferred<AMiningRock>(AMiningRock::StaticClass(), Xf))
		{
			Rk->SetOre(Ore); Rk->TestKind = Kind; Rk->TestFill = Fill;
			Rk->FinishSpawning(Xf); ++N;
		}
	};
	for (int32 Row = 0; Row < 4; ++Row)
		for (int32 i = 0; i < 8; ++i) One(X + i * 300.f, Y + Row * 320.f, Row, Ores[i], -1.f, Row == 3 ? 90.f : 30.f * i + 15.f * Row);
	for (int32 i = 0; i < 4; ++i) One(X + i * 300.f, Y + 4 * 320.f, i, EItemType::CopperOre, 0.f, 20.f * i);
	for (int32 i = 0; i < 4; ++i) One(X + (i + 4) * 300.f, Y + 4 * 320.f, i % 3, i < 2 ? EItemType::GoldOre : EItemType::Emerald, 0.4f, 20.f * i);
	UE_LOG(LogTemp, Log, TEXT("JEEBMINE lineup: %d rocks at %.0f %.0f (rows along +Y: bodies A, B, C, seams, emptied and 40%% full)"), N, X, Y);
#endif
}

namespace
{
	// Where nuggets and crystals may sit on each body, in the body's own space (Content/Data/MineRockAnchors.csv, written by
	// Tools/minerock_material.py from the meshes: outward, upward faces spread over the stone; the first is the highest)
	struct FAnchor { FVector P, N; };
	const TArray<FAnchor>& AnchorsFor(FName Body)
	{
		static TMap<FName, TArray<FAnchor>> All;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data/MineRockAnchors.csv")))) UE_LOG(LogTemp, Warning, TEXT("JEEBMINE Content/Data/MineRockAnchors.csv is missing: no nuggets"));
			for (int32 i = 1; i < Lines.Num(); ++i)
			{
				TArray<FString> F; Lines[i].ParseIntoArray(F, TEXT(","));
				if (F.Num() < 7) continue;
				All.FindOrAdd(FName(*F[0])).Add({ FVector(FCString::Atof(*F[1]), FCString::Atof(*F[2]), FCString::Atof(*F[3])), FVector(FCString::Atof(*F[4]), FCString::Atof(*F[5]), FCString::Atof(*F[6])).GetSafeNormal() });
			}
		}
		static const TArray<FAnchor> None;
		const TArray<FAnchor>* A = All.Find(Body);
		return A ? *A : None;
	}
}

void AMiningRock::PlaceBits()
{
	// Nuggets or crystals on the stone: on spots picked from its anchors by the rock's own seed (every machine the same), set into it
	// along the surface's facing. Placed on every machine (SurfaceAlong counts them, as it did the old lumps).
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, bGem ? CrystalPath : NuggetPath);
	const FOreLook& L = LookFor(ItemType);
	const TArray<FAnchor>& As = AnchorsFor(BodyKey);
	const int32 N = M && As.Num() > 0 ? FMath::Clamp(L.Bits, 0, MaxBits) : 0;
	FRandomStream R(int32(SpotSeed(GetActorLocation()) ^ 0x6a09e667));
	TArray<int32> Order;
	for (int32 i = 0; i < As.Num(); ++i) Order.Add(i);
	for (int32 i = Order.Num() - 1; i > 0; --i) Order.Swap(i, R.RandRange(0, i));
	if (bGem && As.Num() > 0) { Order.Remove(0); Order.Insert(0, 0); }   // (a gem rock's big crystal on its top)
	const FTransform Xf = Body->GetComponentTransform();
	TArray<FVector> Used;
	BitScale.Reset(); BitRadius.Reset();
	int32 Next = 0;
	for (int32 i = 0; i < MaxBits; ++i)
	{
		UStaticMeshComponent* B = Bits[i];
		B->SetStaticMesh(i < N ? M : nullptr);
		BitScale.Add(FVector::ZeroVector); BitRadius.Add(0.f);
		while (i < N && Next < Order.Num())
		{
			const FAnchor& A = As[Order[Next++]];
			const FVector P = Xf.TransformPosition(A.P);
			const FVector Nw = Xf.TransformVectorNoScale(A.N / Xf.GetScale3D().ComponentMax(FVector(0.01f))).GetSafeNormal();   // (the normal under the body's uneven scale)
			bool bNear = false; for (const FVector& U : Used) bNear |= FVector::DistSquared(U, P) < FMath::Square(bGem ? 24.f : 30.f);
			if (bNear) { ++BitMisses; continue; }
			const float S = bGem ? (i == 0 ? 1.3f : R.FRandRange(0.6f, 1.0f)) : R.FRandRange(0.85f, 1.3f);
			const FVector Up = (Nw * (bGem ? 0.55f : 0.8f) + FVector::UpVector * (bGem ? 0.45f : 0.2f)).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(Up, FVector(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f), 0.1f)).GetSafeNormal();
			B->SetWorldLocationAndRotation(P - Up * (bGem ? 9.f : 7.f) * S, FRotationMatrix::MakeFromZX(Up, Side.IsNearlyZero() ? FVector::ForwardVector : Side).Rotator());
			BitScale[i] = FVector(S);
			BitRadius[i] = (bGem ? 12.f : 14.f) * S;
			Used.Add(P);
			break;
		}
		if (BitScale[i].IsNearlyZero()) B->SetStaticMesh(nullptr);
	}
}

float AMiningRock::SurfaceAlong(const FVector& From, float Z) const
{
	// The stone itself and the nuggets or crystals on it (which have no collision of their own), on a level line toward its middle
	const FVector Mid = GetActorLocation() + FVector(0.f, 0.f, Z);
	const FVector Start = Mid + From * 400.f;
	float Far = 0.f;
	FHitResult Hit;
	FCollisionQueryParams Q;
	Q.bTraceComplex = true;
	if (Body && Body->LineTraceComponent(Hit, Start, Mid, Q)) Far = float(FVector::Dist(Hit.Location, Mid));
	for (int32 i = 0; i < Bits.Num(); ++i)
	{
		const UStaticMeshComponent* L = Bits[i];
		if (!L || !L->IsVisible() || !BitRadius.IsValidIndex(i)) continue;
		const float Rr = BitRadius[i] * float(L->GetComponentScale().X) / FMath::Max(float(BitScale[i].X), 0.01f);
		const FVector C = L->GetComponentLocation() - Mid;
		const FVector Across = C - From * FVector::DotProduct(C, From);
		if (Across.SizeSquared() < Rr * Rr) Far = FMath::Max(Far, float(FVector::DotProduct(C, From)) + FMath::Sqrt(Rr * Rr - float(Across.SizeSquared())));
	}
	return Far > 0.f ? Far : SurfaceRadius(Z);
}

void AMiningRock::RollOre()
{
	// Which ore the rock holds (eight kinds since 2026-11-27: copper, tin, coal, iron, silver, gold, emerald, diamond). Normally fixed by the world builder (SetOre), the same
	// on every machine; a rock placed without one picks by where it stands, which every machine also agrees on.
	struct FOreChance { EItemType T; float Weight; int32 XP; const TCHAR* Text; };
	static const FOreChance Table[] = {
		{ EItemType::CopperOre, 24.f,  5, TEXT("You mine some copper ore.") },   // (copper and coal are back, 2026-11-27: bronze and steel bars)
		{ EItemType::TinOre,    24.f,  5, TEXT("You mine some tin ore.") },
		{ EItemType::Coal,      14.f, 12, TEXT("You mine some coal.") },
		{ EItemType::IronOre,   16.f, 12, TEXT("You mine some iron ore.") },
		{ EItemType::SilverOre, 10.f, 20, TEXT("You mine some silver ore.") },
		{ EItemType::GoldOre,    7.f, 30, TEXT("You mine some gold ore!") },
		{ EItemType::Emerald,    2.5f, 50, TEXT("You mine a bright emerald!") },
		{ EItemType::Diamond,    2.f,  50, TEXT("You mine a sparkling diamond!") },
	};
	const FVector L = GetActorLocation();
	FRandomStream R(int32(FMath::RoundToInt(L.X) * 73856093 ^ FMath::RoundToInt(L.Y) * 19349663));
	float Total = 0.f;
	for (const FOreChance& C : Table) Total += C.Weight;
	float Roll = R.FRandRange(0.f, Total);
	const FOreChance* Pick = &Table[0];
	for (const FOreChance& C : Table) { if (Roll < C.Weight) { Pick = &C; break; } Roll -= C.Weight; }
	if (bFixedOre) for (const FOreChance& C : Table) if (C.T == FixedOre) Pick = &C;

	ItemType = Pick->T;
	XPReward = Pick->XP;
	SuccessText = Pick->Text;
	bGem = JeebItems::IsGem(ItemType);

	// the ore's look on the stone and its nuggets (looks only; nothing is drawn on a world server)
	if (GetNetMode() == NM_DedicatedServer) return;
	const FOreLook& K = LookFor(ItemType);
	TArray<UStaticMeshComponent*> All = Bits; All.Add(Body);
	for (UStaticMeshComponent* C : All)
	{
		C->SetCustomPrimitiveDataFloat(2, K.Metal);
		C->SetCustomPrimitiveDataFloat(3, K.Style);
		C->SetCustomPrimitiveDataVector4(4, FVector4(K.C.R, K.C.G, K.C.B, 1.f));
		C->SetCustomPrimitiveDataFloat(8, K.Glow);
		C->SetCustomPrimitiveDataFloat(9, K.Rough);
	}
}

void AMiningRock::UpdateVisuals(int32 Remaining, int32 Max)
{
	// The ore thins and the nuggets shrink with each mining; an empty rock is bare stone
	const float Fraction = Max > 0 ? float(Remaining) / float(Max) : 0.f;
	const bool bHasOre = Remaining > 0;
	for (int32 i = 0; i < Bits.Num(); ++i)
	{
		const bool bOn = bHasOre && BitScale.IsValidIndex(i) && !BitScale[i].IsNearlyZero();
		if (bOn) Bits[i]->SetRelativeScale3D(BitScale[i] * (0.35f + 0.65f * Fraction));
		Bits[i]->SetVisibility(bOn);
	}
	if (GetNetMode() != NM_DedicatedServer) Body->SetCustomPrimitiveDataFloat(1, bHasOre ? (0.45f + 0.55f * Fraction) * (bGem ? 0.6f : 1.f) : 0.f);   // (gems: the crystals carry the look, a little colour in the stone)
}

void AMiningRock::OnChargesChanged(int32 Remaining, int32 Max)
{
	// A freshly refilled rock shows its ore again
	if (Remaining == Max)
	{
		RollOre();
	}
	UpdateVisuals(Remaining, Max);
}
