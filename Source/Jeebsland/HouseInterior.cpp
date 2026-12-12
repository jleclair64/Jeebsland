#include "HouseInterior.h"
#include "Components/CapsuleComponent.h"
#include "OakHill.h"
#include "Terrain.h"
#include "KnightCharacter.h"
#include "KnightGameState.h"
#include "DayNight.h"
#include "HouseLoot.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Camera/PlayerCameraManager.h"
#include "ProceduralMeshComponent.h"

static TAutoConsoleVariable<float> CVarIntCam(TEXT("jeeb.Interior.Cam"), 0.5f, TEXT("The open house: the camera arm's share of its usual length while he stands inside (1 = as outside)."));
static TAutoConsoleVariable<float> CVarIntExposure(TEXT("jeeb.Interior.Exposure"), -0.3f, TEXT("The rooms' brightness: stops of exposure added while the camera is inside (negative = darker room). Since 2026-12-09 the clock's lifts (low sun, dusk, night) no longer apply inside, so this is the room's whole exposure over the noon one, day and night (2026-11-22 -1.4, 2026-12-06 -1.0 on top of the lifts)."));
// (2026-12-09, owner: "the wizard houses are wayyy too bright"; Docs/Polish/Interiors.md "Brightness") measured in a Silver Point wizard home:
// nearly all the light came from the shadowless fills and the window light (the sky light and the sun added nothing inside), and the clock's
// exposure lifts added about 2 stops all night and up to 4 round dusk. The lifts stay outside now and the lamps lead.
static TAutoConsoleVariable<float> CVarIntSkyLifts(TEXT("jeeb.Interior.SkyLifts"), 0.f, TEXT("The rooms: share of the clock's exposure lifts (low sun, dusk, twilight, night) that still apply inside (0 none, 2026-12-09; 1 the old, blown-out dusk)."));
static TAutoConsoleVariable<float> CVarIntNightExp(TEXT("jeeb.Interior.NightExposure"), 0.3f, TEXT("The rooms: extra stops of exposure inside at night (the eye adapting to the candlelight; 0 = the same exposure as by day)."));
static TAutoConsoleVariable<float> CVarIntFillNight(TEXT("jeeb.Interior.FillNight"), 1.f, TEXT("The rooms: the soft fill's share at night (it stands for the lamps' bounce, which does not fade at night; 0.25 until 2026-12-09)."));
static TAutoConsoleVariable<float> CVarIntReach(TEXT("jeeb.Interior.LightReach"), 400.f, TEXT("The open house: its lights are on only while the camera is within this many cm of the room (inside it, or just outside the door)."));
static TAutoConsoleVariable<float> CVarIntLight(TEXT("jeeb.Interior.Light"), 0.85f, TEXT("The open house: every light inside times this."));
// (2026-11-22, owner: "still too bright ... much warmer ... focused on the candle, chandelier, oil lamp and fireplace", "each candle light
// up", "intermittently blink as if they were real candles". Local visuals only.)
// (2026-12-06, owner: "warm and inviting"): the soft fill, the window's daylight and the picture outside the window. Local visuals only.
static TAutoConsoleVariable<float> CVarIntFill(TEXT("jeeb.Interior.Fill"), 0.15f, TEXT("The rooms: strength of the soft shadowless warm fill lights (0 off; 0.6 until 2026-12-09, when they gave the room a flat pastel look)."));
static TAutoConsoleVariable<float> CVarIntWinLight(TEXT("jeeb.Interior.WindowLight"), 0.12f, TEXT("The rooms: strength of the light that comes in at the window (daylight by day, warm at dusk, moonlight by night; 0 off)."));
static TAutoConsoleVariable<float> CVarIntWinView(TEXT("jeeb.Interior.WindowView"), 1.0f, TEXT("The step-through rooms: brightness of the painted view outside the window (0 hides it; 1.6 until 2026-12-10, when the rooms' noon exposure rose 0.7 stop and the view read white)."));
static TAutoConsoleVariable<float> CVarIntFlame(TEXT("jeeb.Interior.Flame"), 1.f, TEXT("The open house: brightness of the little flames and their halos at every wick (0 hides them)."));
static TAutoConsoleVariable<float> CVarIntBlink(TEXT("jeeb.Interior.Blink"), 1.f, TEXT("The open house: how strongly the flames now and then gutter and blink (0: only a gentle flicker)."));
static TAutoConsoleVariable<float> CVarIntReachK(TEXT("jeeb.Interior.LightRadius"), 1.f, TEXT("The open house: every light's reach times this (smaller = pools of light round each flame, darker corners)."));
static TAutoConsoleVariable<int32> CVarIntCorners(TEXT("jeeb.Interior.CornerFills"), 1, TEXT("The wizard and troll rooms' four soft corner fills: 1 on, 0 off (for timing; 2026-12-07)"));
static TAutoConsoleVariable<float> CVarIntLoad(TEXT("jeeb.Interior.LoadReach"), 600.f, TEXT("The open house: its room (furniture, lights) is built on your machine once your knight or camera is within this many cm of its door, or inside."));
static TAutoConsoleVariable<float> CVarIntUnload(TEXT("jeeb.Interior.UnloadReach"), 1000.f, TEXT("The open house: its room is taken down again once you are further than this many cm from its door."));
static TAutoConsoleVariable<float> CVarDoorClose(TEXT("jeeb.Interior.DoorClose"), 2.f, TEXT("The open house's door (server): it shuts by itself this many seconds after the doorway is clear (0: never)."));
static TAutoConsoleVariable<float> CVarDoorSpeed(TEXT("jeeb.Interior.DoorSpeed"), 4.f, TEXT("The open house's door: how fast it swings (higher = snappier)."));
// (2026-12-11, owner: "let's go with your pick on the shadows": each shadow-casting light in a room cost about 6 ms (the town hall 31 ms).
// Every lamp keeps its light, colour and reach; only the few shadow-casting ones nearest the camera cast shadows, cross-faded so nothing pops.)
static TAutoConsoleVariable<int32> CVarRoomShadows(TEXT("jeeb.Room.ShadowLights"), 2, TEXT("Walk-in rooms: how many of the shadow-casting lights (hearths, chandeliers) nearest your camera cast shadows; the rest light the room without them. 0 none, 99 all (each costs about 6 ms). Live; looks only."));
static TAutoConsoleVariable<float> CVarRoomShadowFade(TEXT("jeeb.Room.ShadowFade"), 0.6f, TEXT("Walk-in rooms: seconds a light's shadow takes to fade in or out when it joins or leaves the nearest few (jeeb.Room.ShadowLights)."));
static TAutoConsoleVariable<float> CVarRoomShadowRes(TEXT("jeeb.Room.ShadowRes"), 0.5f, TEXT("Walk-in rooms: the shadowed lights' shadow map size, times the engine's own (0.5: softer edges, about 0.5 ms less a light). Read when a room is built."));
static TAutoConsoleVariable<int32> CVarRoomHZB(TEXT("jeeb.Room.ShadowHZB"), 1, TEXT("Walk-in rooms: 1 turns off Nanite's occlusion test in the shadow maps (r.Shadow.NaniteUseHZB 0) while a room light casts shadows: each light's six faces cost about 2.8 ms instead of 5.2 (measured 2026-12-11, Oak Hill bank); 0 leaves it alone."));
static TAutoConsoleVariable<int32> CVarRoomChannel(TEXT("jeeb.Room.Channel"), 1, TEXT("Walk-in rooms: 1 the room's shadowless lights light only the room (its shell, furniture and people: lighting channel 1), so they cannot shine through the walls onto the street or the next house; 0 everything. Read when a room is built."));

namespace
{
	TArray<TWeakObjectPtr<AHouseInterior>> GRooms;
	TWeakObjectPtr<AHouseInterior> GBiasBy;
	// (2026-12-11, jeeb.Room.ShadowHZB) r.Shadow.NaniteUseHZB's value before a room light's shadow turned it off, -1 while not. In the
	// rooms nearly all of a cube shadow's cost was Nanite culling every instance in the world, twice per face (main and occlusion passes).
	int32 GRoomHZBKept = -1;
	void SetRoomHZBOff(bool bOff)
	{
		static IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.NaniteUseHZB"));
		if (!V) return;
		if (bOff && GRoomHZBKept < 0) { GRoomHZBKept = V->GetInt(); V->Set(0, ECVF_SetByCode); }
		else if (!bOff && GRoomHZBKept >= 0) { V->Set(GRoomHZBKept, ECVF_SetByCode); GRoomHZBKept = -1; }
	}   // (the house whose room darkens the exposure now: ADayNight::IndoorBias)
	void HashIn(uint32& H, float V) { const int32 I = FMath::RoundToInt(V * 10.f); H = (H ^ uint32(I)) * 16777619u; }
	float F(const TArray<FString>& C, int32 i, float Def = 0.f) { return C.IsValidIndex(i) && !C[i].TrimStartAndEnd().IsEmpty() ? FCString::Atof(*C[i]) : Def; }

	// The doorway, in the house's frame (cm; the shell's cut, Tools/interior_house_open.py, at the game's 0.96): X -42..96, the
	// lining from the room's inner wall (Y 228) out to the porch face (Y 298), 216 high. The door hangs at the lining's room end,
	// hinged on its east post (+X: he turns west to the hearth, so the open door is never between him and the camera), and swings
	// into the room along the doorway's east side (the room keeps that clear, interior_lib.py). The hinge turns 180 (shut) to 268 (open).
	const float DoorOpenYaw = 88.f;
	// someone here stops it shutting on them (its swing), or keeps it open (the doorway and a metre either side)
}

AHouseInterior::AHouseInterior()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AHouseInterior::BeginPlay()
{
	Super::BeginPlay();
	GRooms.Add(this);
	Build();
	BuildDoor();
	// (2026-12-11, agent doorsteps: next frame, once the building's own solid is in the scene, a ramp over its outside steps)
	if (bWalkIn && WalkFaceY > 0.f) GetWorldTimerManager().SetTimerForNextTick(this, &AHouseInterior::BuildStepRamp);
	if (RoomLocal.IsValid && !bPortal)   // (a portal room floats high above its shell: nothing on the ground to clear)
	{
		// (no grass, flowers or leaves on the room's floor: JeebOakHill::OnBuilding asks this)
		const float R = FMath::DegreesToRadians(GetActorRotation().Yaw);
		JeebOakHill::OpenRooms().Add({ this, FVector2D(GetActorLocation()), FMath::Cos(R), FMath::Sin(R),
			FVector2D(RoomLocal.Min) - FVector2D(30.f), FVector2D(RoomLocal.Max) + FVector2D(30.f) });
	}
	// (joining late: the server's door may already be open)
	if (GetNetMode() == NM_Client)
		if (const AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>())
		{
			bool bOpen = false;
			if (GS->FindDoor(DoorKey(), bOpen)) SetDoorOpen(bOpen);
		}
}

void AHouseInterior::EndPlay(const EEndPlayReason::Type Why)
{
	GRooms.RemoveAll([this](const TWeakObjectPtr<AHouseInterior>& R) { return !R.IsValid() || R.Get() == this; });
	JeebHouseLoot::RemoveHouse(this);
	if (GBiasBy.Get() == this || !GBiasBy.IsValid()) { ADayNight::IndoorBias = 0.f; GBiasBy = nullptr; }
	SetRoomHZBOff(false);   // (put back; a room still shadowing turns it off again next frame)
	JeebOakHill::OpenRooms().RemoveAll([this](const JeebOakHill::FOpenRoom& R) { return R.Owner == this; });
	Super::EndPlay(Why);
}

float AHouseInterior::CamScaleAt(const UWorld* World, const FVector& At)
{
	for (const TWeakObjectPtr<AHouseInterior>& R : GRooms)
		if (R.IsValid() && R->GetWorld() == World && R->RoomLocal.IsValid)
		{
			const FVector L = R->GetActorTransform().InverseTransformPosition(At);
			if (R->RoomLocal.ExpandBy(FVector(0.f, 0.f, 100.f)).IsInsideXY(L) && L.Z > R->RoomLocal.Min.Z - 50.f && L.Z < R->RoomLocal.Max.Z + 100.f)
				return FMath::Clamp(CVarIntCam.GetValueOnGameThread(), 0.1f, 1.f);
		}
	return 1.f;
}

bool AHouseInterior::HasRoom(const TCHAR* PlotId)
{
	return PlotId && *PlotId && FPaths::FileExists(FPaths::ProjectContentDir() / FString::Printf(TEXT("Data/Interior_%s.csv"), PlotId));
}

AHouseInterior* AHouseInterior::SpawnPortal(AActor* Owner, const FString& Id, const FString& File, const TCHAR* Model, const FVector2D& Centre, float Yaw, float Scale)
{
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	const JeebOakHill::FModel* Mdl = Model ? JeebOakHill::FindModel(Model) : nullptr;
	float DoorX = 0.f;
	if (!World || !Mdl || !JeebOakHill::PaintedDoorX(Model, DoorX)) return nullptr;
	FString Use = File;
	if (Use.EndsWith(TEXT("*")))
	{
		const FString Base = Use.LeftChop(1);
		int32 N = 0;
		while (N < 8 && HasRoom(*FString::Printf(TEXT("%s%c"), *Base, TCHAR('A' + N)))) ++N;
		if (N == 0) return nullptr;
		Use = FString::Printf(TEXT("%s%c"), *Base, TCHAR('A' + int32(FCrc::StrCrc32(*Id) % uint32(N))));
	}
	if (!HasRoom(*Use)) return nullptr;
	const float Ground = JeebTerrain::HeightAt(Centre.X, Centre.Y);
	const FTransform RoomXf(FRotator(0.f, Yaw, 0.f), FVector(Centre.X, Centre.Y, Ground + PortalLift));
	AHouseInterior* Room = World->SpawnActorDeferred<AHouseInterior>(StaticClass(), RoomXf, Owner, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Room) return nullptr;
	// (80 cm out from the foundation's front wall; the model's door faces its +Y, DoorYaw 90: as ATownLabTown does it for Oak Hill)
	const FVector Local(DoorX * Scale, -Mdl->WY0 * Scale + 80.f, 0.f);
	const FVector2D Street = Centre + FVector2D(FRotator(0.f, Yaw, 0.f).RotateVector(Local));
	Room->PlotId = Id;
	Room->RoomFile = Use;
	Room->bPortal = true;
	Room->PortalOutYaw = FRotator::NormalizeAxis(Yaw + Mdl->DoorYaw);
	Room->PortalOuter = FVector(Street.X, Street.Y, JeebTerrain::HeightAt(Street.X, Street.Y));
	Room->FinishSpawning(RoomXf);
	UE_LOG(LogTemp, Log, TEXT("JEEBINT PORTAL ROOM %s (%s, %s): street door at %s, out yaw %.0f"), *Id, *Use, Model, *Room->PortalOuter.ToCompactString(), Room->PortalOutYaw);
	return Room;
}

// (2026-12-09, agent banker) Walk-in rooms in any building: Docs/Interiors/WalkIn.md.
const AHouseInterior::FFit* AHouseInterior::FindFit(const TCHAR* Model, float Scale)
{
	static TArray<FFit> Fits;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data/InteriorFits.csv")));
		TArray<FString> Head;
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("#")) || L.TrimStartAndEnd().IsEmpty()) continue;
			TArray<FString> C; L.ParseIntoArray(C, TEXT(","), false);
			if (Head.Num() == 0) { Head = C; continue; }
			auto Col = [&](const TCHAR* N) -> FString { const int32 i = Head.IndexOfByKey(FString(N)); return C.IsValidIndex(i) ? C[i].TrimStartAndEnd() : FString(); };
			auto Num = [&](const TCHAR* N) { return FCString::Atof(*Col(N)); };
			if (Num(TEXT("Clash")) != 0.f || Num(TEXT("Leak")) != 0.f) { UE_LOG(LogTemp, Warning, TEXT("JEEBINT InteriorFits.csv: %s's room does not fit its shell (Clash/Leak): left a portal"), *Col(TEXT("Model"))); continue; }
			FFit Ft;
			Ft.Model = Col(TEXT("Model")); Ft.Mesh = Col(TEXT("Mesh"));
			const FString Side = Col(TEXT("Side"));
			Ft.SideYaw = Side == TEXT("+X") ? 90.f : Side == TEXT("-Y") ? 180.f : Side == TEXT("-X") ? -90.f : 0.f;
			Ft.DoorX = Num(TEXT("DoorX")); Ft.FaceY = Num(TEXT("FaceY")); Ft.Floor = Num(TEXT("Floor"));
			Ft.DoorW = Num(TEXT("DoorW")); Ft.DoorH = Num(TEXT("DoorH"));
			Ft.Scale = Num(TEXT("Scale")) > 0.f ? Num(TEXT("Scale")) : 1.f;
			Ft.Room = FBox(FVector(Num(TEXT("X0")), Num(TEXT("Y0")), 0.f), FVector(Num(TEXT("X1")), Num(TEXT("Y1")), Num(TEXT("H"))));
			if (!Ft.Model.IsEmpty() && Ft.DoorW > 60.f && Ft.DoorH > 150.f) Fits.Add(Ft);
		}
	}
	if (!Model) return nullptr;
	for (const FFit& Ft : Fits) if (Ft.Model.Equals(Model, ESearchCase::IgnoreCase) && (Scale <= 0.f || FMath::Abs(Ft.Scale - Scale) < 0.011f)) return &Ft;
	return nullptr;
}

bool AHouseInterior::UseWalkIn()
{
#if UE_BUILD_SHIPPING
	return true;
#else
	static const bool bPortals = FParse::Param(FCommandLine::Get(), TEXT("PortalRooms"));   // (-PortalRooms: the old step-through rooms, for before-and-after)
	return !bPortals;
#endif
}

FString AHouseInterior::WalkInMesh(const TCHAR* Model, float Scale)
{
	const FFit* Ft = UseWalkIn() ? FindFit(Model, Scale) : nullptr;
	return Ft ? Ft->Mesh + TEXT("Open") : FString();
}

void AHouseInterior::SetDoorSize(float W, float H)
{
	DoorW = W; DoorH = H;
	DoorHinge = FVector(27.f + W * 0.5f, 228.f, 0.f);
	DoorMid = FVector(27.f, 262.f, 0.f);
	SwingZone = FBox(FVector(27.f - W * 0.5f - 18.f, FMath::Min(70.f, 228.f - W - 20.f), -60.f), FVector(27.f + W * 0.5f + 14.f, 320.f, H + 44.f));
	ClearZone = FBox(FVector(27.f - W * 0.5f - 58.f, FMath::Min(40.f, 228.f - W - 50.f), -60.f), FVector(27.f + W * 0.5f + 54.f, 420.f, H + 44.f));
}

// (2026-12-11, agent doorsteps) The steps up to a walk-in door. Silver Point's wizard home has five 21 cm steps, each about 30 cm deep, up
// to its door; walking straight at them the knight's step-up failed now and then (the same spot passed in one run and stuck in the next;
// 14 of 56 doors in one full tour, 1 in another), always at the second riser. So the steps get what most games give a stair: a smooth
// ramp for the body (pawns only; hidden; the drawn steps and every trace, foot and camera still see the real treads), laid over the
// steps' noses from the door's landing to where the ground flattens out. It is measured, not hand-placed: the building's own solid
// (the owner's components only) and the drawn ground (JeebTerrain::DrawnHeight), down three lines across the doorway every 5 cm, then
// the upper hull of that profile, one box per hull edge. Both are the same on every machine, so the server's ramp is the client's.
// Doors with no step over 12 cm (most) get none. -NoStepRamp (test builds): as before.
void AHouseInterior::BuildStepRamp()
{
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("NoStepRamp"))) return;
#endif
	UWorld* World = GetWorld();
	const AActor* Shell = GetOwner();
	if (!World || !Shell) return;
	const FTransform Xf = GetActorTransform();
	constexpr float Dy = 5.f;
	constexpr int32 N = 80;   // (4 m out from the face)
	TArray<FVector2D> P; P.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		const float Y = WalkFaceY + 5.f + i * Dy;
		float Top = -1.0e9f;
		for (const float X : { 27.f - 30.f, 27.f, 27.f + 30.f })
		{
			const FVector A = Xf.TransformPosition(FVector(X, Y, 60.f)), B = Xf.TransformPosition(FVector(X, Y, -400.f));
			TArray<FHitResult> Hits;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebStepRamp), true, this);
			World->LineTraceMultiByObjectType(Hits, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Q);
			for (const FHitResult& H : Hits)
				if (!H.bStartPenetrating && H.GetActor() == Shell) { Top = FMath::Max(Top, float(Xf.InverseTransformPosition(H.ImpactPoint).Z)); break; }
			const FVector W = Xf.TransformPosition(FVector(X, Y, 0.f));
			Top = FMath::Max(Top, float(JeebTerrain::DrawnHeight(W.X, W.Y) - Xf.GetLocation().Z));
		}
		P[i] = FVector2D(Y, Top);
	}
	// the landing: from the face out while within 6 cm of the threshold; the foot: the first 60 cm run lower down that stays within 8 cm
	int32 I0 = 0;
	while (I0 + 1 < N && P[I0 + 1].Y >= P[0].Y - 6.f) ++I0;
	int32 IF = -1;
	for (int32 i = I0 + 1; i + 12 < N && IF < 0; ++i)
	{
		float Lo = 1.0e9f, Hi = -1.0e9f;
		for (int32 k = i; k <= i + 12; ++k) { Lo = FMath::Min(Lo, float(P[k].Y)); Hi = FMath::Max(Hi, float(P[k].Y)); }
		if (Hi - Lo < 8.f && P[i].Y < P[I0].Y - 25.f) IF = i;
	}
	float Riser = 0.f;
	for (int32 i = I0; i < (IF < 0 ? N - 1 : IF); ++i) Riser = FMath::Max(Riser, float(P[i].Y - P[i + 1].Y));
	if (IF < 0 || Riser < 12.f)
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBSTEPRAMP %s: none (biggest step %.0f cm%s)"), *PlotId, Riser, IF < 0 ? TEXT(", no level ground within 4 m") : TEXT(""));
		return;
	}
	if (Riser > 45.f)   // (a drop no one steps down: the way in is not straight out from the door, so no ramp; the Great Hall's porch edge)
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBSTEPRAMP %s: none (a %.0f cm drop in front of the door)"), *PlotId, Riser);
		return;
	}
	// The ramp: from the landing's edge, never under the profile and never falling faster than 32 degrees, i.e. a line laid over the steps'
	// noses (a tread longer than the stair's pitch is followed level, then left at 32 degrees), out until it meets the ground past the foot.
	// (2026-12-11: the upper hull was tried first: from the landing straight to the far ground it left the middle treads up to 35 cm under it)
	const float K = FMath::Tan(FMath::DegreesToRadians(32.f));
	TArray<FVector2D> G;
	float Z = P[I0].Y;
	int32 IE = N - 1;
	for (int32 i = I0; i < N; ++i)
	{
		if (i > I0) Z = FMath::Max(float(P[i].Y), Z - K * Dy);
		G.Add(FVector2D(P[i].X, Z));
		if (i > IF && Z - P[i].Y < 0.5f) { IE = i; break; }
	}
	// pieces: a new one wherever the slope turns by more than 3 degrees
	TArray<FVector2D> Pts; Pts.Add(G[0]);
	for (int32 i = 1; i + 1 < G.Num(); ++i)
	{
		const float S0 = (G[i].Y - Pts.Last().Y) / FMath::Max(G[i].X - Pts.Last().X, 1.f), S1 = (G[i + 1].Y - G[i].Y) / Dy;
		if (FMath::Abs(FMath::Atan(S1) - FMath::Atan(S0)) > FMath::DegreesToRadians(3.f)) Pts.Add(G[i]);
	}
	Pts.Add(G.Last());
	const float W = FMath::Clamp(WalkDoorW, 95.f, 200.f);
	float Steepest = 0.f, Gap = 0.f;
	for (int32 i = 0; i < G.Num(); ++i) Gap = FMath::Max(Gap, float(G[i].Y - P[I0 + i].Y));   // (how far the real treads lie under the ramp: the feet's float at worst)
	for (int32 k = 0; k + 1 < Pts.Num(); ++k)
	{
		const FVector A(27.f, Pts[k].X, Pts[k].Y), B(27.f, Pts[k + 1].X, Pts[k + 1].Y);
		const FVector D = (B - A).GetSafeNormal();
		const float Len = FVector::Dist(A, B);
		if (Len < 1.f) continue;
		Steepest = FMath::Max(Steepest, FMath::RadiansToDegrees(FMath::Atan2(-D.Z, D.Y)));
		const FVector Nrm = FVector::CrossProduct(FVector(1.f, 0.f, 0.f), D);   // (up and out)
		const FQuat Rot(FMatrix(FVector(1.f, 0.f, 0.f), D, Nrm, FVector::ZeroVector));
		UBoxComponent* Ramp = NewObject<UBoxComponent>(this);
		Ramp->SetupAttachment(RootComponent);
		Ramp->SetBoxExtent(FVector(W * 0.5f, Len * 0.5f + 1.f, 15.f));
		Ramp->SetRelativeTransform(FTransform(Rot, (A + B) * 0.5f - Nrm * 15.f));
		Ramp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Ramp->SetCollisionObjectType(ECC_WorldStatic);
		Ramp->SetCollisionResponseToAllChannels(ECR_Ignore);
		Ramp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Ramp->SetCanEverAffectNavigation(false);
		Ramp->ComponentTags.Add(FName(TEXT("JeebNoMantle")));   // (JeebClimb::NoMantleTag: never a ledge to climb)
		Ramp->ComponentTags.Add(FName(TEXT("JeebStepRamp")));
		Ramp->RegisterComponent();
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBSTEPRAMP %s: %d pieces from %.0f to %.0f cm out, %.0f cm down, biggest step %.0f cm, steepest %.0f deg, treads up to %.0f cm under it"),
		*PlotId, Pts.Num() - 1, P[I0].X - WalkFaceY, P[IE].X - WalkFaceY, P[I0].Y - P[IE].Y, Riser, Steepest, Gap);
}

AHouseInterior* AHouseInterior::SpawnWalkIn(AActor* Owner, const FString& Id, const FString& File, const TCHAR* Model, const FTransform& MeshXf)
{
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	const FFit* Ft = FindFit(Model, MeshXf.GetScale3D().X);
	if (!World || !Ft) return nullptr;
	FString Use = File;
	if (Use.EndsWith(TEXT("*")))
	{
		const FString Base = Use.LeftChop(1);
		int32 N = 0;
		while (N < 8 && HasRoom(*FString::Printf(TEXT("%s%c"), *Base, TCHAR('A' + N)))) ++N;
		if (N == 0) return nullptr;
		Use = FString::Printf(TEXT("%s%c"), *Base, TCHAR('A' + int32(FCrc::StrCrc32(*Id) % uint32(N))));
	}
	if (!HasRoom(*Use)) return nullptr;
	// The room list's standard frame to the model's: turned from the door's wall (+Y in the fit) back to the model's, the door's middle on
	// DoorX, the front wall's room face on the fitted room's front (Y1), the planks' top (the list's Z 3) on the threshold
	const FRotator Turn(0.f, -Ft->SideYaw, 0.f);
	const FTransform Local(Turn, Turn.RotateVector(FVector(Ft->DoorX - 27.f, Ft->Room.Max.Y - 230.f, Ft->Floor - 3.f)));
	const FTransform RoomXf = Local * FTransform(MeshXf.GetRotation(), MeshXf.GetLocation());
	AHouseInterior* Room = World->SpawnActorDeferred<AHouseInterior>(StaticClass(), RoomXf, Owner, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Room) return nullptr;
	Room->PlotId = Id;
	Room->RoomFile = Use;
	Room->bWalkIn = true;
	Room->SetDoorSize(Ft->DoorW, Ft->DoorH);
	// (the street spot outside its door: the shell's door face plus 80 cm, for PortalNear's counters; walk-in rooms never move anyone there)
	Room->PortalOuter = RoomXf.TransformPosition(FVector(27.f, 230.f + (Ft->FaceY - Ft->Room.Max.Y) + 80.f, 3.f));
	Room->PortalOutYaw = FRotator::NormalizeAxis(RoomXf.Rotator().Yaw + 90.f);
	Room->WalkFaceY = 230.f + (Ft->FaceY - Ft->Room.Max.Y); Room->WalkDoorW = Ft->DoorW;
	Room->FinishSpawning(RoomXf);
	UE_LOG(LogTemp, Log, TEXT("JEEBINT WALK-IN ROOM %s (%s, %s): room at %s yaw %.0f, door %.0f x %.0f, key %s"), *Id, *Use, Model, *RoomXf.GetLocation().ToCompactString(),
		RoomXf.Rotator().Yaw, Ft->DoorW, Ft->DoorH, *Room->DoorKey().ToCompactString());
#if !UE_BUILD_SHIPPING
	{   // (2026-12-11: does the ground come up through the room's floor? the shell's base hides it outside, nothing hides it inside)
		float Worst = -1.0e9f; FVector2D At(0.f, 0.f);
		for (int32 i = 0; i <= 6; ++i) for (int32 j = 0; j <= 6; ++j)
		{
			const FVector F(FMath::Lerp(Ft->Room.Min.X, Ft->Room.Max.X, i / 6.f), FMath::Lerp(Ft->Room.Min.Y, Ft->Room.Max.Y, j / 6.f), Ft->Floor);
			const FVector W = MeshXf.GetRotation().RotateVector(Turn.RotateVector(F)) + MeshXf.GetLocation();
			const float Over = JeebTerrain::HeightAt(W.X, W.Y) - W.Z;
			if (Over > Worst) { Worst = Over; At = FVector2D(F.X, F.Y); }
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBINT WALK-IN GROUND %s: the ground is %.0f cm %s the floor at its highest (fit frame %.0f, %.0f)"), *Id, FMath::Abs(Worst), Worst > 0.f ? TEXT("ABOVE") : TEXT("under"), At.X, At.Y);
	}
#endif
	return Room;
}

FVector AHouseInterior::DoorKey() const { return GetActorTransform().TransformPosition(DoorHinge + FVector(0.f, 0.f, FloorZ)); }
FVector AHouseInterior::DoorHandle() const { return GetActorTransform().TransformPosition(DoorMid + FVector(0.f, 0.f, FloorZ + 105.f)); }

AHouseInterior* AHouseInterior::DoorInReach(const AActor* Knight, bool bFacing)
{
	if (!Knight) return nullptr;
	const FVector Me = Knight->GetActorLocation();
	AHouseInterior* Best = nullptr;
	float BestD = 200.f;
	for (const TWeakObjectPtr<AHouseInterior>& R : GRooms)
		if (R.IsValid() && R->GetWorld() == Knight->GetWorld())
		{
			const FVector H = R->AtOuter(Me) ? R->OuterHandle() : R->DoorHandle();
			const float D = FVector::Dist2D(Me, H);
			if (bFacing && FVector::DotProduct(Knight->GetActorForwardVector().GetSafeNormal2D(), (H - Me).GetSafeNormal2D()) < 0.6f) continue;
			if (D < BestD && FMath::Abs(Me.Z - H.Z) < 150.f) { BestD = D; Best = R.Get(); }
		}
	return Best;
}

bool AHouseInterior::PortalMove(APawn* Knight) const
{
	if (!bPortal || !Knight) return false;
	const FVector Me = Knight->GetActorLocation();
	const FTransform Xf = GetActorTransform();
	FVector To; FRotator Face;
	if (AtOuter(Me))
	{
		if (FVector::Dist2D(Me, PortalOuter) > 400.f) return false;
		To = Xf.TransformPosition(DoorMid + FVector(0.f, -110.f, FloorZ + 100.f));   // (inside the room's door, facing in: the doorway's path, which the room keeps clear, interior_lib.py)
		Face = FRotator(0.f, Xf.Rotator().Yaw - 90.f, 0.f);
	}
	else
	{
		if (FVector::Dist2D(Me, DoorHandle()) > 400.f || FMath::Abs(Me.Z - DoorHandle().Z) > 300.f) return false;
		Face = FRotator(0.f, PortalOutYaw, 0.f);
		To = PortalOuter + Face.Vector() * 60.f + FVector(0.f, 0.f, 100.f);   // (on the street, facing away from the door)
	}
	if (!Knight->TeleportTo(To, Face)) { Knight->SetActorLocationAndRotation(To, Face, false, nullptr, ETeleportType::TeleportPhysics); UE_LOG(LogTemp, Warning, TEXT("JEEBINT portal %s: the spot was not clear for a teleport; placed anyway"), *PlotId); }
	if (AController* C = Knight->GetController()) C->ClientSetRotation(FRotator(-12.f, Face.Yaw, 0.f));
	UE_LOG(LogTemp, Log, TEXT("JEEBINT portal %s: %s, now at %s"), *PlotId, To.Z > PortalOuter.Z + 1000.f ? TEXT("in") : TEXT("out"), *To.ToCompactString());
	return true;
}

namespace
{
	// (2026-12-06) the fade round a portal door, on this machine: 1 faded out and waiting for the server's move, 2 moved, waiting a few
	// frames for the room to be built and the picture to settle, then fade in
	struct FPortalFade { TWeakObjectPtr<AHouseInterior> Room; int32 Phase = 0; double AskT = 0.0, ArriveT = 0.0; FVector From = FVector::ZeroVector; int32 Frames = 0; };
	FPortalFade GFade;
	constexpr float FadeOut = 0.18f, FadeIn = 0.35f;
}

void AHouseInterior::PortalAsk(AKnightCharacter* Knight, const AHouseInterior* Room)
{
	if (!Knight || !Room || GFade.Phase != 0) return;
	APlayerController* Pc = Cast<APlayerController>(Knight->GetController());
	const FVector Key = Room->DoorKey();
	if (!Pc || !Pc->PlayerCameraManager || !Knight->IsLocallyControlled()) { Knight->Inv(EInvOp::HouseDoor, 0, 0, 0, nullptr, Key); return; }
	Pc->PlayerCameraManager->StartCameraFade(0.f, 1.f, FadeOut, FLinearColor::Black, false, true);
	GFade.Room = const_cast<AHouseInterior*>(Room);
	GFade.Phase = 1;
	GFade.AskT = FPlatformTime::Seconds();
	GFade.From = Knight->GetActorLocation();
	GFade.Frames = 0;
	UE_LOG(LogTemp, Log, TEXT("JEEBINT fade out at %s's %s door"), *Room->PlotId, Room->AtOuter(Knight->GetActorLocation()) ? TEXT("street") : TEXT("room"));
	// (the request once the screen is black: the move happens behind it)
	FTimerHandle H;
	TWeakObjectPtr<AKnightCharacter> WeakK(Knight);
	Knight->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WeakK, Key]() { if (WeakK.IsValid()) WeakK->Inv(EInvOp::HouseDoor, 0, 0, 0, nullptr, Key); }), FadeOut, false);
}

void AHouseInterior::FadeTick(APlayerController* Pc, APawn* Me)
{
	if (GFade.Phase == 0 || GFade.Room.Get() != this || !Pc || !Me || !Pc->PlayerCameraManager) return;
	const double Now = FPlatformTime::Seconds();
	if (GFade.Phase == 1)
	{
		if (FVector::Dist(Me->GetActorLocation(), GFade.From) > 1500.f)
		{
			GFade.Phase = 2; GFade.ArriveT = Now; GFade.Frames = 0;
			// (a cut: no smear from the street's history, and the room's darker exposure and its lights at once, not eased in)
			Pc->PlayerCameraManager->SetGameCameraCutThisFrame();
			const bool bIn = !AtOuter(Me->GetActorLocation());
			if (bIn && !bLoaded) LoadRoom();
			if (bIn) { LitAlpha = 1.f; if (Post) Post->BlendWeight = 1.f; }
			else { LitAlpha = 0.f; if (Post) Post->BlendWeight = 0.f; if (GBiasBy.Get() == this) { ADayNight::IndoorBias = 0.f; GBiasBy = nullptr; } }
		}
		else if (Now - GFade.AskT > 2.5)
		{
			Pc->PlayerCameraManager->StartCameraFade(1.f, 0.f, FadeIn, FLinearColor::Black, false, false);
			UE_LOG(LogTemp, Warning, TEXT("JEEBINT fade: the server did not move him through %s's door in 2.5 s; faded back in"), *PlotId);
			GFade.Phase = 0;
		}
		return;
	}
	++GFade.Frames;
	if (GFade.Frames >= 4 && Now - GFade.ArriveT > 0.12)
	{
		Pc->PlayerCameraManager->StartCameraFade(1.f, 0.f, FadeIn, FLinearColor::Black, false, false);
		UE_LOG(LogTemp, Log, TEXT("JEEBINT fade in at %s (%s), %.0f ms after asking, room %s"), *PlotId, AtOuter(Me->GetActorLocation()) ? TEXT("street") : TEXT("room"),
			(Now - GFade.AskT) * 1000.0, bLoaded ? TEXT("built") : TEXT("not built"));
		GFade.Phase = 0;
	}
}

bool AHouseInterior::InPortalRoom(const UWorld* World, const FVector& At)
{
	for (const TWeakObjectPtr<AHouseInterior>& R : GRooms)
		if (R.IsValid() && (R->bPortal || R->bWalkIn) && R->GetWorld() == World && R->RoomLocal.IsValid)   // (a walk-in room: inside its walls only, it stands in the street)
			if (R->RoomLocal.ExpandBy(R->bPortal ? FVector(150.f, 150.f, 300.f) : FVector(0.f, 0.f, 50.f)).IsInside(R->GetActorTransform().InverseTransformPosition(At))) return true;
	return false;
}

bool AHouseInterior::PortalNear(const UWorld* World, const FVector2D& At, float RadiusCm)
{
	for (const TWeakObjectPtr<AHouseInterior>& R : GRooms)
		if (R.IsValid() && (R->bPortal || R->bWalkIn) && R->GetWorld() == World && FVector2D::Distance(FVector2D(R->PortalOuter), At) < RadiusCm) return true;
	return false;
}

bool AHouseInterior::KeeperSpot(const UWorld* World, const FString& Id, FVector& OutAt, float& OutYaw)
{
	for (const TWeakObjectPtr<AHouseInterior>& R : GRooms)
		if (R.IsValid() && (R->bPortal || R->bWalkIn) && R->bHasKeeper && R->GetWorld() == World && R->PlotId.Equals(Id, ESearchCase::IgnoreCase))
		{
			OutAt = R->GetActorTransform().TransformPosition(R->KeeperLocal);
			OutYaw = FRotator::NormalizeAxis(R->GetActorRotation().Yaw + R->KeeperYaw);
			return true;
		}
	return false;
}

// (server) Nobody stays loose up at the rooms' height outside a room (a fall through a gap, a broom, a knock-back through the door):
// a player within 40 m of this room, more than 100 m above its street door and not inside any portal room goes back out to the street
void AHouseInterior::GuardTick(float Dt)
{
	if (!bPortal || GetNetMode() == NM_Client) return;
	GuardT -= Dt;
	if (GuardT > 0.f) return;
	GuardT = 0.5f;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* P = *It;
		if (!P->IsPlayerControlled()) continue;
		const FVector L = P->GetActorLocation();
		if (L.Z < PortalOuter.Z + 10000.f || FVector::Dist2D(L, GetActorLocation()) > 4000.f || InPortalRoom(GetWorld(), L)) continue;
		const FRotator Face(0.f, PortalOutYaw, 0.f);
		P->TeleportTo(PortalOuter + Face.Vector() * 60.f + FVector(0.f, 0.f, 100.f), Face);
		UE_LOG(LogTemp, Warning, TEXT("JEEBINT guard: %s was loose outside %s's room at %s; put back on its street"), *P->GetName(), *PlotId, *L.ToCompactString());
	}
}

bool AHouseInterior::SomeoneIn(const FBox& Zone) const
{
	const FTransform Xf = GetActorTransform();
	const FBox Z(Zone.Min + FVector(0.f, 0.f, FloorZ), Zone.Max + FVector(0.f, 0.f, FloorZ));
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		if (It->IsPlayerControlled() && Z.IsInside(Xf.InverseTransformPosition(It->GetActorLocation()))) return true;   // (players only: a villager on the doorstep never holds it open)
	return false;
}

bool AHouseInterior::ToggleDoor()
{
	if (bDoorOpen && SomeoneIn(SwingZone)) return false;   // (not shut on someone in its swing)
	bDoorOpen = !bDoorOpen;
	DoorOpenFor = DoorClearFor = 0.f;
	UE_LOG(LogTemp, Log, TEXT("JEEBDOOR %s %s (server, by E)"), *PlotId, bDoorOpen ? TEXT("opened") : TEXT("shut"));
	return true;
}

void AHouseInterior::SetDoorOpen(bool bOpen)
{
	if (bOpen != bDoorOpen) UE_LOG(LogTemp, Log, TEXT("JEEBDOOR %s %s (from the server), room %s"), *PlotId, bOpen ? TEXT("opened") : TEXT("shut"), bLoaded ? TEXT("loaded") : TEXT("not loaded"));
	bDoorOpen = bOpen;
}

// The door: the tavern pack's planked door, stretched to the doorway, on a hinge that swings. Its solid box is on every machine
// (the server's decides), the mesh only where someone can see it.
void AHouseInterior::BuildDoor()
{
	if (!RoomLocal.IsValid && !bDoorOnly) return;
	DoorPivot = NewObject<USceneComponent>(this, TEXT("DoorPivot"));
	DoorPivot->SetupAttachment(RootComponent);
	DoorPivot->SetMobility(EComponentMobility::Movable);
	DoorPivot->SetRelativeLocation(DoorHinge + FVector(0.f, 0.f, FloorZ));
	DoorPivot->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	DoorPivot->RegisterComponent();
	if (!IsNetMode(NM_DedicatedServer))
		if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Medieval_Tavern/Meshes/Modular/SM_Door_001")))
		{
			// (its bounds: X -3.7..110.3 along the planks, Y +-12.2 thick, Z 0..215: stretched to the doorway, its back face on the hinge line)
			const FBox B = M->GetBoundingBox();
			const FVector S(DoorW / FMath::Max(1.f, B.GetSize().X), 1.f, DoorH / FMath::Max(1.f, B.GetSize().Z));
			DoorMesh = NewObject<UStaticMeshComponent>(this, TEXT("Door"));
			DoorMesh->SetStaticMesh(M);
			DoorMesh->SetupAttachment(DoorPivot);
			DoorMesh->SetMobility(EComponentMobility::Movable);
			DoorMesh->SetRelativeScale3D(S);
			DoorMesh->SetRelativeLocation(FVector(-B.Min.X * S.X, -B.Max.Y, -B.Min.Z * S.Z + 1.f));
			DoorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			DoorMesh->SetCastShadow(true);
			DoorMesh->SetCachedMaxDrawDistance(6000.f);
			DoorMesh->LDMaxDrawDistance = 6000.f;
			DoorMesh->RegisterComponent();
		}
	DoorSolid = NewObject<UBoxComponent>(this, TEXT("DoorSolid"));
	DoorSolid->SetupAttachment(DoorPivot);
	DoorSolid->SetMobility(EComponentMobility::Movable);
	DoorSolid->SetBoxExtent(FVector(DoorW * 0.5f, 10.f, DoorH * 0.5f));
	DoorSolid->SetRelativeLocation(FVector(DoorW * 0.5f, -12.f, DoorH * 0.5f + 1.f));
	DoorSolid->SetCollisionProfileName(TEXT("BlockAll"));
	DoorSolid->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	DoorSolid->SetCanEverAffectNavigation(false);
	DoorSolid->RegisterComponent();
}

void AHouseInterior::TickDoor(float Dt)
{
	if (!DoorPivot) return;
	// The server shuts it once the doorway has been clear a moment (so for everyone else it opens and shuts right behind someone)
	if (GetNetMode() != NM_Client && bDoorOpen)
	{
		DoorOpenFor += Dt;
		DoorClearFor = SomeoneIn(ClearZone) ? 0.f : DoorClearFor + Dt;
		const float After = CVarDoorClose.GetValueOnGameThread();
		if (After > 0.f && DoorOpenFor > 1.5f && DoorClearFor > After && !SomeoneIn(SwingZone))
		{
			bDoorOpen = false;
			UE_LOG(LogTemp, Log, TEXT("JEEBDOOR %s shut by itself (server; open %.1f s)"), *PlotId, DoorOpenFor);
			if (AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>()) GS->SyncDoor(this);
		}
	}
	const float Target = bDoorOpen ? DoorOpenYaw : 0.f;
	if (!FMath::IsNearlyEqual(DoorAngle, Target, 0.05f))
	{
		DoorAngle = FMath::FInterpTo(DoorAngle, Target, Dt, CVarDoorSpeed.GetValueOnGameThread());
		if (FMath::IsNearlyEqual(DoorAngle, Target, 0.05f)) DoorAngle = Target;
		DoorPivot->SetRelativeRotation(FRotator(0.f, 180.f + DoorAngle, 0.f));
		if (DoorSolid)
		{
			// solid shut (not to the camera, so it never snaps in at the door) and solid again once fully open against the doorway's side
			// (to the camera too: it stops at the open door instead of passing through it); never while it swings
			const bool bShut = DoorAngle < 25.f, bOpenWide = DoorAngle > DoorOpenYaw - 6.f;
			DoorSolid->SetCollisionEnabled(bShut || bOpenWide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			DoorSolid->SetCollisionResponseToChannel(ECC_Camera, bOpenWide ? ECR_Block : ECR_Ignore);
			// (2026-12-11: a walk-in doorway under 1.25 m wide is a lined passage, and the open leaf's 20 cm along its side left a knight
			// no way through, Oak Hill's corner houses and potion shop: there the open leaf stops the camera only)
			DoorSolid->SetCollisionResponseToChannel(ECC_Pawn, bWalkIn && DoorW < 125.f && bOpenWide ? ECR_Ignore : ECR_Block);
		}
	}
}

// Content/Data/Interior_<PlotId>.csv (written by Tools/interior_rooms.py, which holds the shell every house shares): Mesh,X,Y,Z,Yaw,Pitch,Roll,SX,SY,SZ,Solid,Shadow,Light,Radius,Mat
//  Mat: a material for every slot instead of its own, or slot=material|slot=material for single slots (slot: its number)
//  Mesh: an asset path, or ROOM (X,Y,Z the room's low corner, SX,SY,SZ its high one), LIGHT (a lamp's light alone), FIRE (the hearth's
//  light: flickers). X,Y,Z: cm in the house's frame (X along its long side, +Y out of the door), Z from the floor. SY/SZ empty = SX.
//  Solid 1: a box from the mesh's bounds blocks him (every machine). Shadow 1: casts shadows. Light: lumens of a light at the spot
//  (on a mesh row: at the mesh's middle top), Radius: its reach in cm.
// Build reads the list and makes the solid boxes (every machine); the meshes and lights wait for LoadRoom (players' machines, near).
void AHouseInterior::Build()
{
	if (bDoorOnly) return;   // (2026-12-09, a tower's door: no room list to read)
	int32 Pieces0 = 0, Solids = 0, Missing = 0;
	BuildFrom(FString::Printf(TEXT("Data/Interior_%s.csv"), RoomFile.IsEmpty() ? *PlotId : *RoomFile), Pieces0, Solids, Missing);
	const FTransform Xf = GetActorTransform();
	int32 NLights = 0;
	for (const FRow& R : Rows) if (R.Lm > 0.f) ++NLights;
	// (2026-11-26) the chests, cupboards and crates in the list hold loot (HouseLoot.h): the same on every machine
	{
		int32 NBox = 0;
		const FVector Mid = RoomLocal.IsValid ? Xf.TransformPosition(RoomLocal.GetCenter()) : Xf.GetLocation();
		const float FloorW = Xf.TransformPosition(FVector(0.f, 0.f, FloorZ)).Z;
		for (const FRow& R : Rows)
		{
			JeebHouseLoot::EBoxKind K;
			if (R.bMesh && JeebHouseLoot::IsContainerMesh(R.Mesh, K)) JeebHouseLoot::AddBox(this, PlotId, NBox++, K, R.Xf, Mid, FloorW);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBINT house %s at %.0f %.0f %.0f yaw %.0f: %d pieces, %d solid, %d lights, room %s, hash %u (room built when a player comes near)"), *PlotId, Xf.GetLocation().X, Xf.GetLocation().Y, Xf.GetLocation().Z,
		Xf.Rotator().Yaw, Pieces0, Solids, NLights, *RoomLocal.ToString(), Hash);
#if !UE_BUILD_SHIPPING
	// (-RoomEyeLog, test pictures: where a -ShotEyes eye must be for spots in this room: the world X Y of a grid of spots in the house's
	// frame and how far the floor is above the land there, since an eye's height counts from the land)
	if (FParse::Param(FCommandLine::Get(), TEXT("RoomEyeLog")))
		for (float Lx = -400.f; Lx <= 440.f; Lx += 60.f)
			for (float Ly = -280.f; Ly <= 560.f; Ly += 60.f)
			{
				const FVector W = Xf.TransformPosition(FVector(Lx, Ly, FloorZ));
				UE_LOG(LogTemp, Log, TEXT("JEEBINTEYE %s %.0f %.0f %.0f %.0f %.0f"), *PlotId, Lx, Ly, W.X, W.Y, W.Z - JeebTerrain::HeightAt(W.X, W.Y));
			}
#endif
}

void AHouseInterior::BuildFrom(const FString& File, int32& NPieces, int32& Solids, int32& Missing)
{
	const bool bServer = IsNetMode(NM_DedicatedServer);
	TArray<FString> Lines;
	const FString Path = FPaths::ProjectContentDir() / File;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) { UE_LOG(LogTemp, Warning, TEXT("JEEBINT no %s"), *Path); return; }
	const FTransform Xf = GetActorTransform();
	for (int32 n = 1; n < Lines.Num(); ++n)
	{
		FString Line = Lines[n];
		int32 Hash0; if (Line.FindChar(TEXT('#'), Hash0)) Line.LeftInline(Hash0);
		TArray<FString> C; Line.ParseIntoArray(C, TEXT(","), false);
		if (C.Num() < 4 || C[0].TrimStartAndEnd().IsEmpty()) continue;
		const FString Mesh = C[0].TrimStartAndEnd();
		const FVector P(F(C, 1), F(C, 2), F(C, 3) + FloorZ);
		const FRotator Rot(F(C, 5), F(C, 4), F(C, 6));
		const float SX = F(C, 7, 1.f);
		const FVector S(SX, F(C, 8, SX), F(C, 9, SX));
		const bool bSolid = F(C, 10) > 0.5f, bShadow = F(C, 11) > 0.5f;
		const float Lm = F(C, 12), Rad = F(C, 13, 350.f);
		if (Mesh == TEXT("ROOM")) { RoomLocal = FBox(P, FVector(S.X, S.Y, S.Z + FloorZ)); continue; }
		if (Mesh == TEXT("KEEPER")) { bHasKeeper = true; KeeperLocal = P; KeeperYaw = F(C, 4); HashIn(Hash, P.X); HashIn(Hash, P.Y); continue; }   // (the shop keeper's spot, NpcLife.cpp)
		FRow Row;
		Row.Mesh = Mesh; Row.bShadow = bShadow; Row.Lm = Lm; Row.Rad = Rad; Row.bFire = Mesh == TEXT("FIRE");
		Row.bMesh = Mesh != TEXT("LIGHT") && !Row.bFire;
		Row.LightAt = P;
		if (Row.bMesh)
		{
			// (the mesh is needed now only for its bounds: a solid box, or where its light sits; the drawn copy waits for LoadRoom)
			UStaticMesh* M = nullptr;
			if (bSolid || Lm > 0.f || !bServer)
			{
				UStaticMesh*& Mc = MeshCache.FindOrAdd(Mesh);
				if (!Mc) Mc = LoadObject<UStaticMesh>(nullptr, *Mesh);
				M = Mc;
				if (!M) { if (Missing++ < 10) UE_LOG(LogTemp, Warning, TEXT("JEEBINT missing %s"), *Mesh); continue; }
			}
			Row.Xf = FTransform(Rot, P, S) * Xf;
			if (C.IsValidIndex(14)) Row.Mat = C[14].TrimStartAndEnd();
			if (bSolid && M)
			{
				const FBox B = M->GetBoundingBox();
				UBoxComponent* Bx = NewObject<UBoxComponent>(this);
				Bx->SetupAttachment(RootComponent);
				Bx->SetBoxExtent(B.GetExtent() * S.GetAbs());
				Bx->SetWorldTransform(FTransform(Rot, P + Rot.RotateVector(B.GetCenter() * S)) * Xf);
				Bx->SetWorldScale3D(FVector::OneVector);
				Bx->SetCollisionProfileName(TEXT("BlockAll"));
				Bx->SetMobility(EComponentMobility::Static);
				Bx->SetCanEverAffectNavigation(false);
				Bx->RegisterComponent();
				HashIn(Hash, Bx->GetScaledBoxExtent().X); HashIn(Hash, Bx->GetScaledBoxExtent().Y);
				++Solids;
			}
			if (M) Row.LightAt = P + Rot.RotateVector(FVector(M->GetBoundingBox().GetCenter().X, M->GetBoundingBox().GetCenter().Y, M->GetBoundingBox().Max.Z) * S);
			++NPieces;
		}
		HashIn(Hash, P.X); HashIn(Hash, P.Y); HashIn(Hash, P.Z); HashIn(Hash, Rot.Yaw);
		if (Row.bMesh || (Lm > 0.f && !bServer)) Rows.Add(Row);
	}
}

// The room's furniture, walls, lights and exposure lift, on this machine only (its own knight is near)
void AHouseInterior::LoadRoom()
{
	if (bLoaded || IsNetMode(NM_DedicatedServer)) return;
	const double T0 = FPlatformTime::Seconds();
	const FTransform Xf = GetActorTransform();
	bRoomChannel = bWalkIn && CVarRoomChannel.GetValueOnGameThread() != 0;
	for (const FRow& R : Rows)
	{
		if (R.bMesh)
		{
			UStaticMesh** Mp = MeshCache.Find(R.Mesh);
			UStaticMesh* M = Mp ? *Mp : nullptr;
			if (!M) { M = LoadObject<UStaticMesh>(nullptr, *R.Mesh); if (!M) continue; MeshCache.Add(R.Mesh, M); }
			UStaticMeshComponent* Sm = NewObject<UStaticMeshComponent>(this);
			Sm->SetStaticMesh(M);
			Sm->SetupAttachment(RootComponent);
			Sm->SetMobility(EComponentMobility::Static);
			Sm->SetWorldTransform(R.Xf);
			Sm->SetCastShadow(R.bShadow);
			if (!R.Mat.IsEmpty())   // (Mat: another material on every slot, or slot=material|slot=material)
			{
				TArray<FString> Ms; R.Mat.ParseIntoArray(Ms, TEXT("|"));
				for (const FString& One : Ms)
				{
					FString Slot, MatPath;
					const bool bSlot = One.Split(TEXT("="), &Slot, &MatPath);
					if (UMaterialInterface* Mi = LoadObject<UMaterialInterface>(nullptr, bSlot ? *MatPath : *One))
						for (int32 s = 0; s < Sm->GetNumMaterials(); ++s) if (!bSlot || FCString::Atoi(*Slot) == s) Sm->SetMaterial(s, Mi);
				}
			}
			Sm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Sm->SetCachedMaxDrawDistance(3000.f);
			Sm->LDMaxDrawDistance = 3000.f;
			if (bRoomChannel) Sm->SetLightingChannels(true, true, false);   // (lit by the room's shadowless lights too: jeeb.Room.Channel)
			Sm->RegisterComponent();
			Pieces.Add(Sm);
		}
		if (R.Lm > 0.f)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this);
			L->SetupAttachment(RootComponent);
			L->SetWorldLocation(Xf.TransformPosition(R.LightAt));
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetIntensity(0.f);
			L->SetAttenuationRadius(R.Rad * FMath::Clamp(CVarIntReachK.GetValueOnGameThread(), 0.2f, 3.f));
			// (2026-11-22, owner: "much warmer": candle and firelight colours, deep amber; were 1 0.62 0.36 and 1 0.78 0.56)
			L->SetLightColor(R.bFire ? FLinearColor(1.f, 0.46f, 0.15f) : FLinearColor(1.f, 0.64f, 0.30f));   // (2026-12-06: lamps a golden warm, were deep amber 1 0.52 0.2)
			// (few shadowed lights for cost: the hearth and the chandelier; the small candles and lamps are shadowless)
			const bool bChandelier = R.Mesh.Contains(TEXT("SM_Lamp_001"));
			const bool bShadowed = !bPortal && (R.bShadow || R.bFire || bChandelier);   // (2026-12-06: the step-through rooms' lights cast none, for cost)
			L->SetSourceRadius(R.bFire ? 25.f : 2.f);
			// (2026-12-11) this light never casts shadows; a shadowed light (hearth, chandelier) gets a twin that does, the same light
			// in every way, shadowed. Tick shares the brightness between the two (ShadowMix: 1 all on the twin), so a shadow fades in and
			// out rather than switching, and casting shadows is never changed on a lit light (that crashed the caves, 2026-11-26).
			L->SetCastShadows(false);
			if (bRoomChannel) L->SetLightingChannels(false, true, false);   // (shadowless: only the room takes it, never the street through a wall)
			L->SetVisibility(false);
			L->RegisterComponent();
			Lights.Add(L);
			UPointLightComponent* Tw = nullptr;
			if (bShadowed)
			{
				Tw = NewObject<UPointLightComponent>(this);
				Tw->SetupAttachment(RootComponent);
				Tw->SetWorldLocation(L->GetComponentLocation());
				Tw->SetIntensityUnits(ELightUnits::Lumens);
				Tw->SetIntensity(0.f);
				Tw->SetAttenuationRadius(L->AttenuationRadius);
				Tw->SetLightColor(L->GetLightColor());
				Tw->SetSourceRadius(L->SourceRadius);
				Tw->SetCastShadows(true);
				Tw->ShadowResolutionScale = FMath::Clamp(CVarRoomShadowRes.GetValueOnGameThread(), 0.125f, 2.f);
				Tw->SetVisibility(false);
				Tw->RegisterComponent();
			}
			ShadowTwins.Add(Tw);
			ShadowMix.Add(0.f);
			ShadowPicked.Add(0);
			LightBase.Add(R.Lm);
			LightFlicker.Add(1.f);
			AddFlames(R, Lights.Num() - 1);
		}
	}
	BuildWindowView();
	if (bRoomChannel && RoomLocal.IsValid)
	{
		// (2026-12-11, jeeb.Room.Channel) the room's shadowless lights are on lighting channel 1 only: whatever stands in the room takes
		// channel 1 too: the cut-open shell (its walls' outer faces face away from these lights), the door, and anything placed in the room
		// (chests, keepers' counters). People get it in PickShadows. Outside the rooms only the caves' lights use channel 1.
		const FBox World = RoomLocal.ExpandBy(FVector(60.f, 60.f, 100.f)).TransformBy(Xf);
		auto Take = [](UPrimitiveComponent* P) { if (P && P->LightingChannels.bChannel0 && !P->LightingChannels.bChannel1) P->SetLightingChannels(true, true, P->LightingChannels.bChannel2); };
		if (AActor* Town = GetOwner())
		{
			TInlineComponentArray<UStaticMeshComponent*> Ms(Town);
			for (UStaticMeshComponent* M : Ms)
				if (M && M->GetStaticMesh() && M->GetStaticMesh()->GetName().EndsWith(TEXT("Open")) && M->Bounds.GetBox().Intersect(World)) Take(M);
		}
		Take(DoorMesh);
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (*It == this || *It == GetOwner() || It->IsA<APawn>() || !World.IsInside(It->GetActorLocation())) continue;
			TInlineComponentArray<UPrimitiveComponent*> Ps(*It);
			for (UPrimitiveComponent* P : Ps) Take(P);
		}
	}
	// A gentle exposure lift inside, so the room reads cosy rather than black (a box over the room, above the land's own volume)
	if (RoomLocal.IsValid)
	{
		FActorSpawnParameters SP; SP.Owner = this;
		Post = GetWorld()->SpawnActor<APostProcessVolume>(Xf.TransformPosition(RoomLocal.GetCenter()), Xf.Rotator(), SP);
		if (Post)
		{
			Post->bUnbound = true;   // (a volume spawned in play has no brush to be inside of: its weight follows the camera instead, in Tick)
			Post->BlendWeight = 0.f;
			Post->Priority = 20.f;
			if (UPrimitiveComponent* Pc = Cast<UPrimitiveComponent>(Post->GetRootComponent())) Pc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Post->Settings.bOverride_AutoExposureBias = false;
		}
	}
	bLoaded = true;
	UE_LOG(LogTemp, Log, TEXT("JEEBINT room %s loaded: %d pieces, %d lights in %.1f ms"), *PlotId, Pieces.Num(), Lights.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

// (2026-12-11) Which shadow-casting room lights cast shadows now, on this machine only (local camera; nothing replicated): the
// jeeb.Room.ShadowLights nearest the camera. With the camera inside a room, that room's lights first; outside, lights ahead before those
// behind. A light holding its shadow counts as 30% nearer, so two lights at about the same distance never trade back and forth; a change
// fades over jeeb.Room.ShadowFade seconds (Tick shares each light with its shadowed twin). Once a frame, from whichever room ticks first.
void AHouseInterior::PickShadows(UWorld* World, const FVector& Eye, const FVector& Fwd, float Dt)
{
	static uint64 Frame = 0;
	if (Frame == GFrameCounter) return;
	Frame = GFrameCounter;
	const int32 N = FMath::Max(0, CVarRoomShadows.GetValueOnGameThread());
	const float Rate = 1.f / FMath::Max(0.05f, CVarRoomShadowFade.GetValueOnGameThread());
	AHouseInterior* In = nullptr; float InW = 0.5f;
	bool bAny = false;
	for (const TWeakObjectPtr<AHouseInterior>& W : GRooms)
	{
		AHouseInterior* R = W.Get();
		if (!R || !R->bLoaded || R->GetWorld() != World) continue;
		bAny |= R->bRoomChannel;
		if (R->Post && R->Post->BlendWeight > InW) { InW = R->Post->BlendWeight; In = R; }
	}
	struct FCand { AHouseInterior* R; int32 i; float Score; };
	TArray<FCand, TInlineAllocator<32>> Cand;
	for (const TWeakObjectPtr<AHouseInterior>& W : GRooms)
	{
		AHouseInterior* R = W.Get();
		if (!R || !R->bLoaded || R->GetWorld() != World) continue;
		for (int32 i = 0; i < R->ShadowTwins.Num(); ++i)
		{
			R->ShadowPicked[i] = 0;
			const UPointLightComponent* Tw = R->ShadowTwins[i];
			if (!Tw || R->LitAlpha <= 0.f) continue;
			const FVector P = Tw->GetComponentLocation();
			float D = FVector::Dist(Eye, P);
			if (In && R != In) D += 4000.f;
			else if (!In && FVector::DotProduct(Fwd, P - Eye) < 0.f) D *= 1.5f;
			if (R->ShadowMix[i] > 0.5f) D *= 0.7f;
			Cand.Add({ R, i, D });
		}
	}
	Cand.Sort([](const FCand& A, const FCand& B) { return A.Score < B.Score; });
	for (int32 k = 0; k < FMath::Min(N, Cand.Num()); ++k) Cand[k].R->ShadowPicked[Cand[k].i] = 1;
	bool bShadowing = false;
	for (const TWeakObjectPtr<AHouseInterior>& W : GRooms)
	{
		AHouseInterior* R = W.Get();
		if (!R || !R->bLoaded) continue;
		for (int32 i = 0; i < R->ShadowMix.Num(); ++i)
		{
			R->ShadowMix[i] = FMath::FInterpConstantTo(R->ShadowMix[i], R->ShadowPicked[i] ? 1.f : 0.f, Dt, Rate);
			bShadowing |= R->ShadowMix[i] > 0.f && R->LitAlpha > 0.f;
		}
	}
	SetRoomHZBOff(bShadowing && CVarRoomHZB.GetValueOnGameThread() != 0);
	// (people in the rooms take the room's shadowless lights too (channel 1): every pawn's parts and what it carries, looked over once a second)
	static double PawnAt = 0.0;
	if (bAny && FPlatformTime::Seconds() > PawnAt)
	{
		PawnAt = FPlatformTime::Seconds() + 1.0;
		auto Take = [](AActor* A)
		{
			TInlineComponentArray<UPrimitiveComponent*> Ps(A);
			for (UPrimitiveComponent* P : Ps) if (P && P->LightingChannels.bChannel0 && !P->LightingChannels.bChannel1) P->SetLightingChannels(true, true, P->LightingChannels.bChannel2);
		};
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			Take(*It);
			TArray<AActor*> Held; It->GetAttachedActors(Held, true, true);
			for (AActor* H : Held) if (H) Take(H);
		}
	}
}

void AHouseInterior::UnloadRoom()
{
	if (!bLoaded) return;
	for (UStaticMeshComponent* Sm : Pieces) if (Sm) Sm->DestroyComponent();
	for (UPointLightComponent* L : Lights) if (L) L->DestroyComponent();
	for (UPointLightComponent* L : ShadowTwins) if (L) L->DestroyComponent();
	Pieces.Empty(); Lights.Empty(); LightBase.Empty(); LightFlicker.Empty(); Flames.Empty();
	ShadowTwins.Empty(); ShadowMix.Empty(); ShadowPicked.Empty();
	for (UPointLightComponent* L : FillLights) if (L) L->DestroyComponent();
	FillLights.Empty(); FillBase.Empty();
	if (WindowLight) { WindowLight->DestroyComponent(); WindowLight = nullptr; }
	if (WindowCard) { WindowCard->DestroyComponent(); WindowCard = nullptr; }
	WindowMat = nullptr;
	if (FlameCones) { FlameCones->DestroyComponent(); FlameCones = nullptr; }
	if (FlameHalos) { FlameHalos->DestroyComponent(); FlameHalos = nullptr; }
	if (FireTongues) { FireTongues->DestroyComponent(); FireTongues = nullptr; }
	if (Post) { Post->Destroy(); Post = nullptr; }
	if (GBiasBy.Get() == this) { ADayNight::IndoorBias = 0.f; GBiasBy = nullptr; }
	bLoaded = bLit = false;
	LitAlpha = 0.f;
	UE_LOG(LogTemp, Log, TEXT("JEEBINT room %s unloaded"), *PlotId);
}

void AHouseInterior::Tick(float Dt)
{
	Super::Tick(Dt);
	TestTick(Dt);
	NetTestTick(Dt);
	JeebHouseLoot::TestTick(this, Dt);
	TickDoor(Dt);
	GuardTick(Dt);
	if (IsNetMode(NM_DedicatedServer) || !RoomLocal.IsValid) return;
	// (local visuals only: this machine's own knight and camera; other players' knights never build a room here)
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();
	const APawn* Me = Pc ? Pc->GetPawn() : nullptr;
	FVector Eye = Me ? Me->GetActorLocation() : FVector(1.0e9f);
	if (Pc && Pc->PlayerCameraManager) Eye = Pc->PlayerCameraManager->GetCameraLocation();
	PickShadows(GetWorld(), Eye, Pc && Pc->PlayerCameraManager ? Pc->PlayerCameraManager->GetCameraRotation().Vector() : FVector::ForwardVector, Dt);
	const FTransform Xf = GetActorTransform();
	{
		const FVector Door = Xf.TransformPosition(DoorMid);
		float D = FVector::Dist(Eye, Door);
		if (Me) D = FMath::Min(D, FVector::Dist(Me->GetActorLocation(), Door));
		// (a portal room is built while he stands at its street door too, so it is ready before he steps through)
		if (Me && bPortal) D = FMath::Min(D, FVector::Dist(Me->GetActorLocation(), PortalOuter + FVector(0.f, 0.f, 100.f)));
		// (inside: his knight, or the camera anywhere in the house up to the roof, e.g. pushed into a wall from the back yard: never an
		// empty shell seen from within, whatever the distance to the door)
		const FVector EyeIn = Xf.InverseTransformPosition(Eye);
		const bool bInside = (Me && RoomLocal.ExpandBy(50.f).IsInside(Xf.InverseTransformPosition(Me->GetActorLocation())))
			|| RoomLocal.ExpandBy(FVector(150.f, 150.f, 400.f)).IsInside(EyeIn);
		if (!bLoaded && (D < CVarIntLoad.GetValueOnGameThread() || bInside)) LoadRoom();
		else if (bLoaded && D > FMath::Max(CVarIntUnload.GetValueOnGameThread(), CVarIntLoad.GetValueOnGameThread() + 200.f) && !bInside) UnloadRoom();
	}
	if (Pc) FadeTick(const_cast<APlayerController*>(Pc), const_cast<APawn*>(Me));
	if (!bLoaded || (Lights.Num() == 0 && FillLights.Num() == 0)) return;
	const float Reach = CVarIntReach.GetValueOnGameThread();
	const FVector EyeL = Xf.InverseTransformPosition(Eye);
	const bool bNear = FVector::Dist(RoomLocal.GetClosestPointTo(EyeL), EyeL) < Reach;
	LitAlpha = FMath::FInterpConstantTo(LitAlpha, bNear ? 1.f : 0.f, Dt, 2.f);
	const bool bOn = LitAlpha > 0.f;
	if (Post)
	{
		// (the exposure lift: full with the camera inside the room, none 1.5 m outside its walls)
		const float Out = FVector::Dist(RoomLocal.GetClosestPointTo(EyeL), EyeL);
		Post->BlendWeight = FMath::FInterpTo(Post->BlendWeight, 1.f - FMath::Clamp(Out / 150.f, 0.f, 1.f), Dt, 4.f);
		// (2026-11-22: this volume's own bias never took: ADayNight's grade sets the bias each frame. The room's darkening goes
		// through ADayNight::IndoorBias instead, from whichever house the camera is in)

		// (2026-12-09: two rooms built near each other both wrote the exposure, the last one each frame winning: the room the camera is most inside wins)
		static uint64 BestFrame = 0; static float BestW = 0.f;
		if (BestFrame != GFrameCounter) { BestFrame = GFrameCounter; BestW = 0.f; }
		if (Post->BlendWeight > 0.001f && Post->BlendWeight >= BestW)
		{
			BestW = Post->BlendWeight;
			// (2026-12-09) the room's own exposure, day and night; the clock's lifts give way to it (ADayNight::IndoorShare, DayNight.cpp)
			const float Nt = FMath::Clamp(ADayNight::Night, 0.f, 1.f);
			ADayNight::IndoorBias = Post->BlendWeight * (CVarIntExposure.GetValueOnGameThread() + Nt * CVarIntNightExp.GetValueOnGameThread());
			ADayNight::IndoorShare = Post->BlendWeight * (1.f - FMath::Clamp(CVarIntSkyLifts.GetValueOnGameThread(), 0.f, 1.f));
			ADayNight::IndoorShareFrame = GFrameCounter;
			GBiasBy = this;
		}
		else if (GBiasBy.Get() == this) { ADayNight::IndoorBias = 0.f; GBiasBy = nullptr; }
	}
	if (!bOn && !bLit) return;
	bLit = bOn;
	Flicker += Dt;
	TickFlames(bOn, LitAlpha);
	TickWindowView(LitAlpha);
	const float K = LitAlpha * CVarIntLight.GetValueOnGameThread();
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		UPointLightComponent* L = Lights[i];
		if (!L) continue;
		const float Lm = LightBase[i] * K * LightFlicker[i];
		UPointLightComponent* Tw = ShadowTwins.IsValidIndex(i) ? ShadowTwins[i] : nullptr;
		const float S = Tw ? ShadowMix[i] : 0.f;
		// (the shadowless light and its shadowed twin share the brightness: S of it shadowed; whichever has none is hidden, costing nothing)
		const bool bPlain = bOn && S < 0.999f, bTwin = Tw && bOn && S > 0.001f;
		if (L->IsVisible() != bPlain) L->SetVisibility(bPlain);
		L->SetIntensity(Lm * (1.f - S));
		if (Tw)
		{
			if (Tw->IsVisible() != bTwin) Tw->SetVisibility(bTwin);
			Tw->SetIntensity(Lm * S);
		}
	}
#if !UE_BUILD_SHIPPING
	// (2026-12-09, measuring the rooms' brightness) every 2 s while the camera is inside: the lights by kind (lumens now), and the exposure
	if (Post && Post->BlendWeight > 0.5f && FPlatformTime::Seconds() > LightLogAt)
	{
		LightLogAt = FPlatformTime::Seconds() + 2.0;
		float Lamp = 0.f, Fill = 0.f, Win = 0.f; int32 NFill = 0;
		for (const UPointLightComponent* L : Lights) if (L && L->IsVisible()) Lamp += L->Intensity;
		int32 NShadow = 0, NTwin = 0;
		for (const UPointLightComponent* L : ShadowTwins) if (L) { ++NTwin; if (L->IsVisible()) { Lamp += L->Intensity; ++NShadow; } }
		for (const UPointLightComponent* L : FillLights) if (L && L->IsVisible()) { Fill += L->Intensity; ++NFill; }
		if (WindowLight && WindowLight->IsVisible()) Win = WindowLight->Intensity;
		UE_LOG(LogTemp, Log, TEXT("JEEBINTLIGHT %s (%s): %d lamps %.0f lm (%d of %d shadowed now), %d fills %.0f lm, window %.0f lm; room exposure %.2f stops, clock lifts kept %.2f, night %.2f dusk %.2f"),
			*PlotId, *RoomFile, Lights.Num(), Lamp, NShadow, NTwin, NFill, Fill, Win, ADayNight::IndoorBias, 1.f - ADayNight::IndoorShare, ADayNight::Night, ADayNight::Dusk);
	}
#endif
}

namespace
{
	// Content/Data/InteriorFlames.csv: Mesh,X,Y,Z,Size: each fixture mesh's wicks in the mesh's own frame (cm, before the row's
	// scale) and the flame's height in cm (times the row's height scale). Read once.
	const TMap<FString, TArray<FVector4f>>& FlameTable()
	{
		static TMap<FString, TArray<FVector4f>> T;
		static bool bRead = false;
		if (bRead) return T;
		bRead = true;
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data/InteriorFlames.csv")))) { UE_LOG(LogTemp, Warning, TEXT("JEEBINT no InteriorFlames.csv")); return T; }
		for (int32 n = 1; n < Lines.Num(); ++n)
		{
			FString Line = Lines[n];
			int32 H; if (Line.FindChar(TEXT('#'), H)) Line.LeftInline(H);
			TArray<FString> C; Line.ParseIntoArray(C, TEXT(","), false);
			if (C.Num() < 4 || C[0].TrimStartAndEnd().IsEmpty()) continue;
			T.FindOrAdd(C[0].TrimStartAndEnd()).Add(FVector4f(F(C, 1), F(C, 2), F(C, 3), F(C, 4, 3.f)));
		}
		return T;
	}

	// One flame's brightness now (about 1): a soft, quick waver, and now and then (every few seconds, each flame on its own) a
	// short gutter where it dips and flutters, as a real candle does in a draught. Time-based, on this machine only.
	float FlameNow(float T, float Ph, float Blink)
	{
		const float Waver = 0.06f * FMath::Sin(T * 8.3f + Ph) + 0.04f * FMath::Sin(T * 13.7f + 1.7f * Ph) + 0.05f * FMath::PerlinNoise1D(T * 5.f + Ph * 9.f);
		const float Gust = FMath::Clamp((FMath::PerlinNoise1D(T * 0.55f + Ph * 13.f) - 0.22f) * 4.f, 0.f, 1.f);
		const float Flutter = 0.55f + 0.45f * FMath::Sin(T * 27.f + Ph * 3.f);
		return FMath::Max(0.15f, 0.95f + Waver - 0.55f * Blink * Gust * Flutter);
	}
}

void AHouseInterior::AddFlames(const FRow& R, int32 LightIndex)
{
	// (the hearth, a FIRE row: its flames sit round its light's spot, in the house's frame; others in their mesh's frame)
	const TArray<FVector4f>* Wicks = R.bFire ? FlameTable().Find(TEXT("FIRE")) : R.bMesh ? FlameTable().Find(R.Mesh) : nullptr;
	const FTransform At = R.bFire ? FTransform(GetActorQuat(), GetActorTransform().TransformPosition(R.LightAt)) : R.Xf;
	if (!Wicks || Wicks->Num() == 0) return;
	if (!FlameCones)
	{
		UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* ColorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		UMaterialInterface* HaloMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Flame.M_Flame"));
		auto Make = [this](UStaticMesh* M) {
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(M);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->bAffectDynamicIndirectLighting = false;
			C->bAffectDistanceFieldLighting = false;
			C->SetCullDistances(0, 3000);
			C->RegisterComponent();
			C->SetWorldTransform(FTransform::Identity);
			return C;
		};
		FlameCones = Make(Cone);
		FlameHalos = Make(Ball);
		// (2026-12-07 polish: the hearth's flames were bare engine cones, yellow party hats on the logs; a FIRE row now burns the torches'
		// modelled flame, several sizes turned every way, flickering in height. Candles keep their small cones.)
		if (UStaticMesh* Tongue = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_TorchWallFlame.SM_TorchWallFlame")))
		{
			FireTongues = Make(Tongue);
			const FBox Tb = Tongue->GetBoundingBox();
			TongueH = FMath::Max(float(Tb.Max.Z - Tb.Min.Z), 1.f); TongueZ0 = float(Tb.Min.Z); TongueC = FVector2D(Tb.GetCenter().X, Tb.GetCenter().Y);
		}
		if (ColorMat) if (UMaterialInstanceDynamic* M = FlameCones->CreateDynamicMaterialInstance(0, ColorMat)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(5.f, 1.6f, 0.25f));
		if (HaloMat) if (UMaterialInstanceDynamic* M = FlameHalos->CreateDynamicMaterialInstance(0, HaloMat)) { M->SetScalarParameterValue(TEXT("Intensity"), 0.35f); M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, 0.45f, 0.12f)); }
	}
	const FVector S = At.GetScale3D();
	FVector Sum = FVector::ZeroVector;
	for (const FVector4f& W : *Wicks)
	{
		FFlame Fl;
		// (2026-12-06 polish: the FIRE rows had no wicks, so no hearth showed a flame. A FIRE wick's Z is its height over the room's floor, not
		// the light's, and its flame grows with the hearth: the troll hearths hang their light higher, 118 cm against 88)
		const float Big = R.bFire ? FMath::Clamp(R.LightAt.Z / 88.f, 0.8f, 1.6f) : 1.f;
		Fl.At = R.bFire ? GetActorTransform().TransformPosition(FVector(R.LightAt.X + W.X * Big, R.LightAt.Y + W.Y * Big, W.Z * Big)) : At.TransformPosition(FVector(W.X, W.Y, W.Z));
		Fl.Size = W.W * FMath::Abs(S.Z) * Big;
		// (a phase from where it is, so it is the same every visit; each flame its own)
		Fl.Phase = FMath::Frac(FMath::Sin(Fl.At.X * 0.0137f + Fl.At.Y * 0.0291f + Fl.At.Z * 0.0517f) * 43758.5453f) * 6.2832f;
		Fl.Light = LightIndex;
		if (R.bFire && FireTongues) Fl.Tongue = FireTongues->AddInstance(FTransform(FQuat::Identity, Fl.At, FVector::ZeroVector), true);
		Flames.Add(Fl);
		Sum += Fl.At;
		FlameCones->AddInstance(FTransform(FQuat::Identity, Fl.At, FVector::ZeroVector), true);
		FlameHalos->AddInstance(FTransform(FQuat::Identity, Fl.At, FVector::ZeroVector), true);
	}
	// the fixture's real light sits among its flames (a little above, so the candles' own cups don't swallow it)
	if (!R.bFire && Lights.IsValidIndex(LightIndex) && Lights[LightIndex]) Lights[LightIndex]->SetWorldLocation(Sum / Wicks->Num() + FVector(0.f, 0.f, 3.f));
}

void AHouseInterior::TickFlames(bool bOn, float Alpha)
{
	for (float& V : LightFlicker) V = 0.f;
	TArray<int32, TInlineAllocator<16>> Count; Count.SetNumZeroed(LightFlicker.Num());
	const float Blink = FMath::Max(0.f, CVarIntBlink.GetValueOnGameThread());
	const float Show = bOn ? Alpha * FMath::Max(0.f, CVarIntFlame.GetValueOnGameThread()) : 0.f;
	for (int32 i = 0; i < Flames.Num(); ++i)
	{
		const FFlame& Fl = Flames[i];
		const float B = FlameNow(Flicker, Fl.Phase, Blink);
		if (LightFlicker.IsValidIndex(Fl.Light)) { LightFlicker[Fl.Light] += B; ++Count[Fl.Light]; }
		// (Engine cone: 100 cm tall, its tip up, its base at the middle's -50; sphere: 100 cm across)
		const float H = Fl.Size * (0.75f + 0.25f * B) * Show, Wd = Fl.Size * 0.38f * Show;
		if (Fl.Tongue >= 0 && FireTongues)
		{
			// (the modelled flame, its height the wick's size times 1.3, flickering in height more than width, swaying a little about its
			// own turn; not teleported, so TSR gets its motion and the flicker does not ghost)
			const float Sc = Fl.Size * 1.3f / TongueH * Show, Hs = Sc * (0.72f + 0.28f * B), Ws = Sc * (0.92f + 0.08f * B);
			const float Yaw = Fl.Phase * 57.3f + 14.f * FMath::Sin(Flicker * 1.7f + Fl.Phase);
			const FQuat Q = FRotator(0.f, Yaw, 0.f).Quaternion();
			FireTongues->UpdateInstanceTransform(Fl.Tongue, FTransform(Q, Fl.At - Q.RotateVector(FVector(TongueC.X * Ws, TongueC.Y * Ws, TongueZ0 * Hs)), FVector(Ws, Ws, Hs)), true, false, false);
			if (FlameCones) FlameCones->UpdateInstanceTransform(i, FTransform(FQuat::Identity, Fl.At, FVector::ZeroVector), true, false, true);
		}
		else if (FlameCones) FlameCones->UpdateInstanceTransform(i, FTransform(FQuat::Identity, Fl.At + FVector(0.f, 0.f, H * 0.5f), FVector(Wd, Wd, H) * 0.01f), true, false, true);
		if (FlameHalos) FlameHalos->UpdateInstanceTransform(i, FTransform(FQuat::Identity, Fl.At + FVector(0.f, 0.f, Fl.Size * 0.5f), FVector(FMath::Min(Fl.Size * 3.2f, 70.f) * (0.7f + 0.3f * B) * Show * 0.01f)), true, false, true);
	}
	if (FlameCones) FlameCones->MarkRenderStateDirty();
	if (FlameHalos) FlameHalos->MarkRenderStateDirty();
	if (FireTongues) FireTongues->MarkRenderStateDirty();
	// a light with no flames (the hearth) flickers by itself, a little deeper; one with flames follows their average
	for (int32 l = 0; l < LightFlicker.Num(); ++l)
		LightFlicker[l] = Count[l] > 0 ? LightFlicker[l] / Count[l] : 0.88f + 0.08f * FMath::Sin(Flicker * 9.f + l) + 0.07f * FMath::PerlinNoise1D(Flicker * 4.f + l * 5.f);
}

// Test helpers (not in a shipped game): jeeb.Test.GoHouse N (console, single player; 1 CLS1 behind the church, 2 CLS2, 3 CLN2, 4 NL1,
// 5 FL1, 6 SE1, 7 SE2, 8 SE3, 9 SE4, 10 SW2) or -StartAtOpenHouse (with -OpenHouse=<plot id>, else House_CLS1) puts him 2.5 m outside
// that house's door, facing it. -OpenHouseWalk then opens the door (E's request, at 6.5 s) and walks him in from 7 s for 4.5 s, through
// the door to the hearth's rug, logging where he is each half second (JEEBINT walk); -OpenHouseFilm also films his own camera every
// 4th frame meanwhile (Saved/Shots/<ShotName>_walk_NNN.png). -OpenHouseDoorFilm instead stands him outside and films the door
// opening at 6.5 s and shutting by itself (every 2nd frame from 6 s to 12 s, <ShotName>_door_NNN.png), the camera swaying a little.
static TAutoConsoleVariable<int32> CVarGoHouse(TEXT("jeeb.Test.GoHouse"), 0, TEXT("Test builds, single player: N puts you just outside a walk-in house's door (1 House_CLS1 behind the church, 2 CLS2, 3 CLN2, 4 NL1, 5 FL1, 6 SE1, 7 SE2, 8 SE3, 9 SE4, 10 SW2)."));
// -WalkInTour (test builds, single player; 2026-12-09, agent banker): every walk-in room in turn (or those named, -WalkInTour=SP_Store+SP_Home1),
// 12 s each from 5 s: he is put 1.7 m outside its door facing it (0 s), asks E (1 s), walks in for 2.5 s (1.5 s), stands, asks E again if the door
// has shut meanwhile (5 s, from inside), walks out for 3.5 s (5.5 s). JEEBTOUR lines every half second: where he is in the room's frame, his
// height over its floor, his speed, the door's angle; and at 4.5 s and 9.5 s whether he got in and back out. The run quits after the last.
// The camera follows him; -ShotEyes pictures can ride along (Tools/walkin_eyes.py writes eyes for these times from the JEEBINT WALK-IN lines).
void AHouseInterior::WalkInTour(UWorld* World, APlayerController* Pc, APawn* Me)
{
#if !UE_BUILD_SHIPPING
	static FString Want;
	static const bool bOn = FParse::Value(FCommandLine::Get(), TEXT("WalkInTour="), Want) || FParse::Param(FCommandLine::Get(), TEXT("WalkInTour"));
	if (!bOn || !World || !Pc || !Me) return;
	static TArray<TWeakObjectPtr<AHouseInterior>> Tour;
	static bool bListed = false;
	const float Clock = World->GetTimeSeconds();
	if (!bListed)
	{
		if (Clock < 4.f) return;
		bListed = true;
		TArray<FString> Names; Want.ParseIntoArray(Names, TEXT("+"));
		for (const TWeakObjectPtr<AHouseInterior>& R : GRooms)
			if (R.IsValid() && R->bWalkIn && R->GetWorld() == World && (Names.Num() == 0 || Names.Contains(R->PlotId))) Tour.Add(R);
		Tour.Sort([](const TWeakObjectPtr<AHouseInterior>& A, const TWeakObjectPtr<AHouseInterior>& B) { return A->PlotId < B->PlotId; });
		FString L; for (const auto& R : Tour) L += R->PlotId + TEXT(" ");
		UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %d walk-in rooms: %s"), Tour.Num(), *L);
	}
	const float T0 = Clock - 5.f;
	const int32 Idx = FMath::FloorToInt(T0 / 12.f);
	if (T0 < 0.f) return;
	if (Idx >= Tour.Num()) { UE_LOG(LogTemp, Log, TEXT("JEEBTOUR done")); Pc->ConsoleCommand(TEXT("quit")); return; }
	AHouseInterior* R = Tour[Idx].Get();
	if (!R) return;
	const float T = T0 - Idx * 12.f;
	const FTransform Xf = R->GetActorTransform();
	const float Out = 230.f + FMath::Max(0.f, FVector2D::Distance(FVector2D(R->PortalOuter), FVector2D(Xf.TransformPosition(FVector(27.f, 230.f, 0.f)))) - 80.f);   // (the shell's door face, room frame)
	const FRotator In(0.f, Xf.Rotator().Yaw - 90.f, 0.f);
	static int32 Step = -1, Half = -1;
	auto Once = [&](int32 S) { if (Step >= Idx * 10 + S) return false; Step = Idx * 10 + S; return true; };
	auto Ask = [&]() { if (AKnightCharacter* K = Cast<AKnightCharacter>(Me)) K->Inv(EInvOp::HouseDoor, 0, 0, 0, nullptr, R->DoorKey()); };
	if (Once(0))
	{
		Me->SetActorLocation(Xf.TransformPosition(FVector(27.f, Out + 170.f, 110.f)), false, nullptr, ETeleportType::TeleportPhysics);
		Me->SetActorRotation(In); Pc->SetControlRotation(FRotator(-12.f, In.Yaw, 0.f));
		UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: outside its door (face %.0f in the room's frame), door open %d"), *R->PlotId, Out, R->bDoorOpen ? 1 : 0);
		// (2026-12-11: anything not the room's own inside its walls, e.g. the street's props or ground showing through the floor: a 10 x 10
		// grid of traces down from under the ceiling to just below the planks; each foreign hit over the planks' level is named)
		int32 Foreign = 0;
		const FBox B = R->RoomLocal;
		for (int32 i = 0; i < 10; ++i) for (int32 j = 0; j < 10; ++j)
		{
			const float X = FMath::Lerp(B.Min.X + 5.f, B.Max.X - 5.f, i / 9.f), Y = FMath::Lerp(B.Min.Y + 5.f, B.Max.Y - 5.f, j / 9.f);
			TArray<FHitResult> Hits; FCollisionQueryParams Q(SCENE_QUERY_STAT(TourRoomScan), true, Me);
			World->LineTraceMultiByChannel(Hits, Xf.TransformPosition(FVector(X, Y, B.Max.Z - 5.f)), Xf.TransformPosition(FVector(X, Y, -15.f)), ECC_Visibility, Q);
			for (const FHitResult& H : Hits)
			{
				if (H.GetActor() == R) continue;
				const FVector P = Xf.InverseTransformPosition(H.ImpactPoint);
				if (P.Z < 1.f) continue;
				if (++Foreign <= 6) UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: FOREIGN %s / %s at (%.0f, %.0f, %.0f) in the room"), *R->PlotId, *GetNameSafe(H.GetActor()), *GetNameSafe(H.GetComponent()), P.X, P.Y, P.Z);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: room scan, %d foreign hits over the planks"), *R->PlotId, Foreign);
		// (2026-12-11, agent doorsteps: the walk up to the door, what he stands on every 10 cm out from the threshold: the top solid's height
		// over the planks and whose it is (O the open world's solids, F a foundation, R this room, G the ground, ? other), then the drawn ground)
		{
			FString Prof, Gnd;
			for (int32 k = 0; k <= 40; ++k)
			{
				const float Y = Out - 30.f + k * 10.f;
				FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(TourStepProfile), true, Me);
				const FVector PA = Xf.TransformPosition(FVector(27.f, Y, 160.f)), PB = Xf.TransformPosition(FVector(27.f, Y, -250.f));
				if (World->LineTraceSingleByChannel(H, PA, PB, ECC_Pawn, Q))
				{
					const UPrimitiveComponent* C = H.GetComponent();
					const TCHAR* Who = H.GetActor() == R ? TEXT("R") : C && C->ComponentHasTag(FName(TEXT("JeebFoundation"))) ? TEXT("F") : H.GetActor() && H.GetActor()->GetName().StartsWith(TEXT("OpenWorld")) ? TEXT("O")
						: H.GetActor() && (H.GetActor()->GetName().Contains(TEXT("Terrain")) || H.GetActor()->GetName().Contains(TEXT("Grass"))) ? TEXT("G") : TEXT("?");
					Prof += FString::Printf(TEXT("%.0f%s "), Xf.InverseTransformPosition(H.ImpactPoint).Z - 3.f, Who);
				}
				else Prof += TEXT("- ");
				const FVector W = Xf.TransformPosition(FVector(27.f, Y, 0.f));
				Gnd += FString::Printf(TEXT("%.0f "), JeebTerrain::DrawnHeight(W.X, W.Y) - Xf.GetLocation().Z - 3.f);
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: step profile from Y %.0f by 10 cm: %s"), *R->PlotId, Out - 30.f, *Prof);
			UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: drawn ground from Y %.0f by 10 cm: %s"), *R->PlotId, Out - 30.f, *Gnd);
		}

	}
	if (T > 1.f && Once(1)) { Ask(); UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: E at the door from outside; door in reach %d"), *R->PlotId, DoorInReach(Me, true) == R ? 1 : 0); }
	if (T > 5.f && Once(3)) { const bool bWasOpen = R->bDoorOpen; if (!bWasOpen) Ask(); UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: inside, door %s%s"), *R->PlotId, bWasOpen ? TEXT("still open") : TEXT("had shut: E from inside"), DoorInReach(Me, false) == R ? TEXT(", in reach") : TEXT(", NOT in reach")); }
	const FVector L = Xf.InverseTransformPosition(Me->GetActorLocation());
	if (T > 4.5f && Once(2)) UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: %s (%.0f, %.0f, %.0f)"), *R->PlotId, R->RoomLocal.IsInsideOrOn(FVector(L.X, L.Y, R->RoomLocal.Min.Z + 50.f)) ? TEXT("GOT IN") : TEXT("DID NOT GET IN"), L.X, L.Y, L.Z);
	if (T > 9.5f && Once(4)) UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: %s (%.0f, %.0f, %.0f)"), *R->PlotId, L.Y > Out ? TEXT("GOT OUT") : TEXT("DID NOT GET OUT"), L.X, L.Y, L.Z);
	if (((T > 3.2f && T < 4.f) || (T > 7.f && T < 8.f)) && Me->GetVelocity().Size2D() < 20.f)   // (stuck on the way in or out: name what stops him, 2026-12-11)
	{
		static int32 Probed = -1;
		const int32 Key = Idx * 2 + (T > 5.f ? 1 : 0);
		if (Probed != Key)
		{
			Probed = Key;
			const UCapsuleComponent* Cap = Me->FindComponentByClass<UCapsuleComponent>();
			FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(TourProbe), true, Me);
			const FVector A = Me->GetActorLocation(), B = A + Xf.TransformVectorNoScale(FVector(0.f, T > 5.f ? 80.f : -80.f, 0.f));
			if (Cap && World->SweepSingleByChannel(Hit, A, B, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight()), Q))
			{
				const FVector P = Xf.InverseTransformPosition(Hit.ImpactPoint);
				UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: STUCK on %s / %s at (%.0f, %.0f, %.0f) in the room's frame, normal %s"), *R->PlotId, *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()),
					P.X, P.Y, P.Z, *Xf.InverseTransformVectorNoScale(Hit.ImpactNormal).ToCompactString());
			}
			else UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: stuck but the sweep hits nothing"), *R->PlotId);
		}
	}
	static int32 FloorProbed = -1;
	if (T > 4.6f && FloorProbed != Idx && R->Pieces.Num() > 0)   // (inside, the room built)
	{
		FloorProbed = Idx;
		const FBox B = R->RoomLocal;
		for (int32 k = 0; k < 4; ++k)   // (what is drawn at the floor along the back wall: every piece whose bounds hold that spot, 6 cm over the planks' level)
		{
			const FVector At = Xf.TransformPosition(FVector(FMath::Lerp(B.Min.X + 40.f, B.Max.X - 40.f, k / 3.f), B.Min.Y + 25.f, 6.f));
			FString Found;
			for (const UStaticMeshComponent* Sm : R->Pieces)
				if (Sm && Sm->Bounds.GetBox().IsInsideOrOn(At)) Found += FString::Printf(TEXT("%s [%s] "), *GetNameSafe(Sm->GetStaticMesh()), *GetNameSafe(Sm->GetMaterial(0)));
			UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: drawn at the back floor (%d): %s"), *R->PlotId, k, *Found);
		}
	}
	const bool bInWalk = T > 1.5f && T < 4.f, bOutWalk = T > 5.5f && T < 9.f;
	static int32 AskedOut = -1;   // (the door shut by itself while he was deep in the room (the store's): E again as he reaches it, as a player would)
	if (bOutWalk && AskedOut != Idx && !R->bDoorOpen && DoorInReach(Me, false) == R) { AskedOut = Idx; Ask(); UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s: the door had shut, E on the way out"), *R->PlotId); }
	if (bInWalk || bOutWalk)
	{
		// (2026-12-11: on the way out he steers back to the door's middle, as a player would: furniture had turned him aside and he walked into the wall beside the door)
		const FVector Dir = Xf.TransformVectorNoScale(FVector(bInWalk ? 0.f : FMath::Clamp((27.f - L.X) / 60.f, -1.f, 1.f), bInWalk ? -1.f : 1.f, 0.f).GetSafeNormal());
		Me->AddMovementInput(Dir, 0.5f);
		Me->SetActorRotation(Dir.Rotation());
		Pc->SetControlRotation(FMath::RInterpTo(Pc->GetControlRotation(), FRotator(-12.f, Dir.Rotation().Yaw, 0.f), World->GetDeltaSeconds(), 3.f));
	}
	if (FMath::FloorToInt(T0 * 2.f) > Half)
	{
		Half = FMath::FloorToInt(T0 * 2.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBTOUR %s %.1f s: at (%.0f, %.0f) capsule middle %.0f cm over the floor, speed %.0f, door %.0f deg%s"), *R->PlotId, T, L.X, L.Y, L.Z - 3.f,
			Me->GetVelocity().Size2D(), R->DoorAngle, Me->GetVelocity().Z < -400.f ? TEXT(", FALLING") : TEXT(""));
	}
#endif
}

void AHouseInterior::TestTick(float Dt)
{
#if !UE_BUILD_SHIPPING
	if (GetNetMode() != NM_Standalone) return;
	APlayerController* Pc = GetWorld()->GetFirstPlayerController();
	APawn* Me = Pc ? Pc->GetPawn() : nullptr;
	if (!Me) return;
	TestClock += Dt;
	if (bWalkIn) { static uint64 TourFrame = 0; if (GFrameCounter != TourFrame) { TourFrame = GFrameCounter; WalkInTour(GetWorld(), Pc, Me); } }
	// (each room looks only at its own number, or its own name for the command line's start)
	static const TCHAR* Order[] = { TEXT("House_CLS1"), TEXT("House_CLS2"), TEXT("House_CLN2"), TEXT("House_NL1"), TEXT("House_FL1"), TEXT("House_SE1"), TEXT("House_SE2"), TEXT("House_SE3"), TEXT("House_SE4"), TEXT("House_SW2") };
	const int32 Go = CVarGoHouse.GetValueOnGameThread();
	const bool bGoMe = Go >= 1 && Go <= UE_ARRAY_COUNT(Order) && PlotId == Order[Go - 1];
	static const FString StartId = []() { FString V = TEXT("House_CLS1"); FParse::Value(FCommandLine::Get(), TEXT("OpenHouse="), V); return V; }();
	if (!bGoMe && PlotId != StartId) return;
	const FTransform Xf = GetActorTransform();
	const FVector Outside = bPortal ? PortalOuter + FRotator(0.f, PortalOutYaw, 0.f).Vector() * 150.f + FVector(0.f, 0.f, 100.f) : Xf.TransformPosition(FVector(27.f, 520.f, 100.f));
	const FRotator In(0.f, bPortal ? PortalOutYaw + 180.f : Xf.Rotator().Yaw - 90.f, 0.f);   // (toward -Y in the house: in through the door)
	static const bool bDoorFilm = FParse::Param(FCommandLine::Get(), TEXT("OpenHouseDoorFilm"));
	static const bool bStart = FParse::Param(FCommandLine::Get(), TEXT("StartAtOpenHouse")) || FParse::Param(FCommandLine::Get(), TEXT("OpenHouseWalk")) || bDoorFilm;
	static bool bStarted = false;
	if (bGoMe || (bStart && !bStarted && PlotId == StartId && TestClock > 5.f))
	{
		CVarGoHouse->Set(0, ECVF_SetByConsole);
		bStarted = true;
		Me->SetActorLocation(bDoorFilm ? Xf.TransformPosition(FVector(260.f, 470.f, 100.f)) : Outside, false, nullptr, ETeleportType::TeleportPhysics);
		Me->SetActorRotation(In);
		Pc->SetControlRotation(FRotator(-12.f, In.Yaw + (bDoorFilm ? -28.f : 0.f), 0.f));
		UE_LOG(LogTemp, Log, TEXT("JEEBINT test: put outside the door at %s facing %.0f"), *Outside.ToCompactString(), In.Yaw);
	}
	static const bool bWalk = FParse::Param(FCommandLine::Get(), TEXT("OpenHouseWalk"));
	static const bool bFilm = FParse::Param(FCommandLine::Get(), TEXT("OpenHouseFilm"));
	if ((!bWalk && !bDoorFilm) || !bStarted || PlotId != StartId) return;
	const float T = TestClock - 7.f;
	static bool bAsked = false;
	if (T > -0.5f && !bAsked)
	{
		bAsked = true;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(Me)) { if (bPortal) PortalAsk(K, this); else K->Inv(EInvOp::HouseDoor, 0, 0, 0, nullptr, DoorKey()); }
		UE_LOG(LogTemp, Log, TEXT("JEEBDOOR test: asked to open %s; open %d, room %s"), *PlotId, bDoorOpen ? 1 : 0, bLoaded ? TEXT("loaded") : TEXT("not loaded"));
	}
	if (bPortal && bWalk && FParse::Param(FCommandLine::Get(), TEXT("OpenHouseStay"))) return;   // (-OpenHouseStay, 2026-12-06: he goes in and stays, for -ShotEyes pictures of the room)
	// (a portal room: after the walk in, back to the room's door and out again through it, 8 s in; the test quits at 11 s)
	static bool bAskedOut = false;
	if (bPortal && bWalk && T > 5.f && !bAskedOut)
	{
		bAskedOut = true;
		const FVector AtDoor = Xf.TransformPosition(DoorMid + FVector(0.f, -120.f, FloorZ + 100.f));
		Me->SetActorLocation(AtDoor, false, nullptr, ETeleportType::TeleportPhysics);
		Me->SetActorRotation(FRotator(0.f, Xf.Rotator().Yaw + 90.f, 0.f));
		Pc->SetControlRotation(FRotator(-12.f, Xf.Rotator().Yaw + 90.f, 0.f));
		UE_LOG(LogTemp, Log, TEXT("JEEBINT test: at %s's room door, facing out; door in reach %d"), *PlotId, DoorInReach(Me, true) == this ? 1 : 0);
	}
	static bool bAskedOut2 = false;
	if (bPortal && bWalk && T > 6.f && !bAskedOut2)
	{
		bAskedOut2 = true;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(Me)) PortalAsk(K, this);
	}
	if (bPortal && bWalk && T > 8.5f && T < 9.f)
	{
		static bool bOnce = false;
		if (!bOnce) { bOnce = true; UE_LOG(LogTemp, Log, TEXT("JEEBINT test: after going out he is at %s, %.0f cm from the street door, room %s"), *Me->GetActorLocation().ToCompactString(), FVector::Dist2D(Me->GetActorLocation(), PortalOuter), bLoaded ? TEXT("built") : TEXT("taken down")); }
	}
	if (bPortal && bWalk && T > 11.f) { Pc->ConsoleCommand(TEXT("quit")); return; }
	if (bPortal && bWalk && T > 4.5f) return;
	if (bDoorFilm)
	{
		if (T > 5.5f) { Pc->ConsoleCommand(TEXT("quit")); return; }
		if (T > -1.f)
		{
			Pc->SetControlRotation(FRotator(-10.f, In.Yaw - 28.f + 6.f * FMath::Sin(T * 2.f), 0.f));   // (a moving camera, for the smear check)
			static int32 FilmN = 0;
			if (GFrameCounter % 2 == 0)
			{
				FString Name = TEXT("house"); FParse::Value(FCommandLine::Get(), TEXT("ShotName="), Name);
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_door_%03d.png"), *Name, FilmN++), false, false);
			}
			static int32 Q = -1;
			if (FMath::FloorToInt(T * 4.f) > Q) { Q = FMath::FloorToInt(T * 4.f); UE_LOG(LogTemp, Log, TEXT("JEEBDOOR film %.2f s: angle %.1f open %d"), T, DoorAngle, bDoorOpen ? 1 : 0); }
		}
		return;
	}
	if (T > 6.f) { Pc->ConsoleCommand(TEXT("quit")); return; }
	if (T > 0.f && T < 4.5f)
	{
		// in at the door, then bear left toward the hearth for the last part
		const FVector Dir = Xf.TransformVectorNoScale(T < 3.f ? FVector(0.f, -1.f, 0.f) : FVector(-0.8f, -0.6f, 0.f));
		Me->AddMovementInput(Dir, T < 3.f ? 0.5f : 0.4f);
		Pc->SetControlRotation(FMath::RInterpTo(Pc->GetControlRotation(), FRotator(-12.f, Dir.Rotation().Yaw, 0.f), Dt, 2.f));
		static int32 Half = -1;
		if (FMath::FloorToInt(T * 2.f) > Half)
		{
			Half = FMath::FloorToInt(T * 2.f);
			const FVector L = Xf.InverseTransformPosition(Me->GetActorLocation());
			FVector Cam = Pc->PlayerCameraManager ? Xf.InverseTransformPosition(Pc->PlayerCameraManager->GetCameraLocation()) : FVector::ZeroVector;
			UE_LOG(LogTemp, Log, TEXT("JEEBINT walk %.1f s: knight at house (%.0f, %.0f, %.0f), speed %.0f, camera at (%.0f, %.0f, %.0f) %s, arm share %.2f, door %.0f deg"), T, L.X, L.Y, L.Z,
				Me->GetVelocity().Size2D(), Cam.X, Cam.Y, Cam.Z, RoomLocal.IsInsideOrOn(Cam) ? TEXT("inside") : TEXT("outside"), CamScaleAt(GetWorld(), Me->GetActorLocation()), DoorAngle);
		}
		static int32 FilmN = 0;
		if (bFilm && GFrameCounter % 4 == 0)
		{
			FString Name = TEXT("house"); FParse::Value(FCommandLine::Get(), TEXT("ShotName="), Name);
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_walk_%03d.png"), *Name, FilmN++), false, false);
		}
	}
#endif
}

// Online door test (test builds): -HouseDoorNet on the server and every client (-OpenHouse=<plot id>, else House_CLS1). The server
// puts the first knight that joins 2.5 m outside that door 8 s after he arrives; that player's machine, started with -HouseDoorNetA,
// asks to open the door (the same request E sends) 2 s later and walks him in for 3.5 s. Every machine logs the door (JEEBDOOR) and
// whether it built the room (JEEBINT room ... loaded); a client quits itself after 70 s.
void AHouseInterior::NetTestTick(float Dt)
{
#if !UE_BUILD_SHIPPING
	static const bool bNet = FParse::Param(FCommandLine::Get(), TEXT("HouseDoorNet"));
	if (!bNet || GetNetMode() == NM_Standalone) return;
	static const FString StartId = []() { FString V = TEXT("House_CLS1"); FParse::Value(FCommandLine::Get(), TEXT("OpenHouse="), V); return V; }();
	if (PlotId != StartId) return;
	NetClock += Dt;
	const FTransform Xf = GetActorTransform();
	const FVector Outside = bPortal ? PortalOuter + FRotator(0.f, PortalOutYaw, 0.f).Vector() * 100.f + FVector(0.f, 0.f, 100.f) : Xf.TransformPosition(FVector(27.f, 520.f, 100.f));
	if (bPortal) { PortalNetTest(Dt, Outside); return; }
	if (GetNetMode() != NM_Client)
	{
		if (!NetKnight.IsValid())
		{
			for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) if (It->GetController()) { NetKnight = *It; NetClock = 0.f; UE_LOG(LogTemp, Log, TEXT("JEEBDOOR net: first knight %s"), *It->GetName()); break; }
			return;
		}
		if (!bNetMoved && NetClock > 8.f)
		{
			bNetMoved = true;
			NetKnight->SetActorLocation(Outside, false, nullptr, ETeleportType::TeleportPhysics);
			NetKnight->SetActorRotation(FRotator(0.f, Xf.Rotator().Yaw - 90.f, 0.f));
			if (AController* C = NetKnight->GetController()) C->SetControlRotation(FRotator(-12.f, Xf.Rotator().Yaw - 90.f, 0.f));
			UE_LOG(LogTemp, Log, TEXT("JEEBDOOR net: moved %s outside %s's door"), *NetKnight->GetName(), *PlotId);
		}
		return;
	}
	APlayerController* Pc = GetWorld()->GetFirstPlayerController();
	APawn* Me = Pc ? Pc->GetPawn() : nullptr;
	static int32 LastSec = -1;
	if (FMath::FloorToInt(NetClock / 5.f) > LastSec)
	{
		LastSec = FMath::FloorToInt(NetClock / 5.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBDOOR net %.0f s: door %s, room %s, my knight %.0f m from it"), NetClock, bDoorOpen ? TEXT("open") : TEXT("shut"), bLoaded ? TEXT("loaded") : TEXT("not loaded"),
			Me ? FVector::Dist(Me->GetActorLocation(), DoorHandle()) / 100.f : -1.f);
	}
	if (NetClock > 70.f) { if (Pc) Pc->ConsoleCommand(TEXT("quit")); return; }
	static const bool bA = FParse::Param(FCommandLine::Get(), TEXT("HouseDoorNetA"));
	if (!bA || !Me) return;
	if (NetAskAt < 0.f && FVector::Dist2D(Me->GetActorLocation(), Outside) < 120.f) { NetAskAt = NetClock + 2.f; UE_LOG(LogTemp, Log, TEXT("JEEBDOOR net A: outside the door")); }
	if (NetAskAt > 0.f && !bNetAsked && NetClock > NetAskAt)
	{
		bNetAsked = true;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(Me)) K->Inv(EInvOp::HouseDoor, 0, 0, 0, nullptr, DoorKey());
		UE_LOG(LogTemp, Log, TEXT("JEEBDOOR net A: asked the server to open it"));
	}
	if (bNetAsked && NetClock > NetAskAt + 0.6f && NetClock < NetAskAt + 4.1f)
		Me->AddMovementInput(Xf.TransformVectorNoScale(FVector(0.f, -1.f, 0.f)), 0.5f);
#endif
}

// Online portal test (test builds; -HouseDoorNet -OpenHouse=<a portal plot>, e.g. House_CLS3 or Store). The server puts every player's
// knight in front of the street door (side by side, 8 s after each arrives). The client started with -HouseDoorNetA asks to go in
// (fade and all, PortalAsk) 2 s after it stands there; -HouseDoorNetB asks 4 s after. Each client logs, every 2 s, where its knight is
// (street or room) and how many other knights it sees in the room (JEEBINT net); A goes back out 16 s after asking, B 22 s after.
// Clients quit at 70 s.
void AHouseInterior::PortalNetTest(float Dt, const FVector& Outside)
{
#if !UE_BUILD_SHIPPING
	const FVector Side = FRotator(0.f, PortalOutYaw + 90.f, 0.f).Vector();
	if (GetNetMode() != NM_Client)
	{
		for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->GetController() || NetPlaced.Contains(TWeakObjectPtr<AActor>(*It))) continue;
			float& Since = NetSeen.FindOrAdd(TWeakObjectPtr<AActor>(*It));
			Since += Dt;
			if (Since < 8.f) continue;
			const FVector To = Outside + Side * (90.f * (NetPlaced.Num() % 2 == 0 ? -1.f : 1.f));
			It->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
			It->SetActorRotation(FRotator(0.f, PortalOutYaw + 180.f, 0.f));
			if (AController* C = It->GetController()) C->ClientSetRotation(FRotator(-12.f, PortalOutYaw + 180.f, 0.f));
			NetPlaced.Add(TWeakObjectPtr<AActor>(*It));
			UE_LOG(LogTemp, Log, TEXT("JEEBINT net: moved %s to %s's street door"), *It->GetName(), *PlotId);
		}
		return;
	}
	APlayerController* Pc = GetWorld()->GetFirstPlayerController();
	AKnightCharacter* Me = Pc ? Cast<AKnightCharacter>(Pc->GetPawn()) : nullptr;
	if (NetClock > 70.f) { if (Pc) Pc->ConsoleCommand(TEXT("quit")); return; }
	if (!Me) return;
	static const bool bA = FParse::Param(FCommandLine::Get(), TEXT("HouseDoorNetA")), bB = FParse::Param(FCommandLine::Get(), TEXT("HouseDoorNetB"));
	const bool bIn = RoomLocal.ExpandBy(60.f).IsInside(GetActorTransform().InverseTransformPosition(Me->GetActorLocation()));
	static int32 Last = -1;
	if (FMath::FloorToInt(NetClock / 2.f) > Last)
	{
		Last = FMath::FloorToInt(NetClock / 2.f);
		int32 Others = 0;
		FString Where;
		for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
			if (*It != Me && RoomLocal.ExpandBy(60.f).IsInside(GetActorTransform().InverseTransformPosition(It->GetActorLocation()))) { ++Others; Where += FString::Printf(TEXT(" %s at %s"), *It->GetName(), *It->GetActorLocation().ToCompactString()); }
		UE_LOG(LogTemp, Log, TEXT("JEEBINT net %.0f s: my knight %s at %s, room %s, %d other knights in the room:%s"), NetClock, bIn ? TEXT("IN THE ROOM") : TEXT("outside"),
			*Me->GetActorLocation().ToCompactString(), bLoaded ? TEXT("built") : TEXT("not built"), Others, *Where);
	}
	if (!bA && !bB) return;
	if (NetAskAt < 0.f && FVector::Dist2D(Me->GetActorLocation(), Outside) < 200.f) { NetAskAt = NetClock + (bA ? 2.f : 4.f); UE_LOG(LogTemp, Log, TEXT("JEEBINT net: at the street door")); }
	if (NetAskAt > 0.f && !bNetAsked && NetClock > NetAskAt) { bNetAsked = true; PortalAsk(Me, this); UE_LOG(LogTemp, Log, TEXT("JEEBINT net: asked to go in")); }
	if (bNetAsked && !bNetMoved && NetClock > NetAskAt + (bA ? 16.f : 22.f)) { bNetMoved = true; PortalAsk(Me, this); UE_LOG(LogTemp, Log, TEXT("JEEBINT net: asked to go out (inside now: %d)"), bIn ? 1 : 0); }
#endif
}

// (2026-12-06, owner: "warm and inviting ... windows show a believable outside") the rooms' soft fill, the window's daylight and, in the
// step-through rooms (which float 600 m up where the real window would show only sky), a painted view a few metres behind the window
// wall. The view is one vertex-coloured mesh (sky gradient, clouds, three hill layers, trees, a meadow) in an unlit material
// (/Game/Interior/Mats/M_Int_WindowSky, Tools/interior_warm.py) tinted each frame by the time of day. Each plot gets its own hills.
namespace
{
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T) { return A + (B - A) * FMath::Clamp(T, 0.f, 1.f); }
}

void AHouseInterior::BuildWindowView()
{
	if (!RoomLocal.IsValid || !FillLights.IsEmpty()) return;
	const FTransform Xf = GetActorTransform();
	auto AddLight = [&](const FVector& At, float Lm, float Rad, const FLinearColor& Col) -> UPointLightComponent*
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetWorldLocation(Xf.TransformPosition(At + FVector(0.f, 0.f, FloorZ)));
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetIntensity(0.f);
		L->SetAttenuationRadius(Rad);
		L->SetLightColor(Col);
		L->SetCastShadows(false);
		L->SetSourceRadius(40.f);
		L->SetVisibility(false);
		L->RegisterComponent();
		return L;
	};
	// (2026-12-11, agent banker: Docs/Interiors/WalkIn.md) the fill, corner and window lights below are placed for the standard 9.5 x 5.45 m
	// room (X -455..495, Y -315..230). A walk-in room is fitted to its shell and often far smaller: its lights are moved in proportion to its
	// own box (the window light had stood in the pet shop's back wall: a white strip on the floor and glare on the plaster), and their
	// lumens scaled by its floor area against the standard room's, so a small room is lit as brightly as Oak Hill's, not three times as hot
	const FBox Ref(FVector(-455.f, -315.f, 0.f), FVector(495.f, 230.f, 270.f));
	const float CeilZ = RoomLocal.Max.Z - FloorZ;
	auto Fit = [&](const FVector& V) -> FVector
	{
		if (!bWalkIn) return V;
		const FVector In(RoomLocal.Min.X + 30.f, RoomLocal.Min.Y + 30.f, 0.f), Ax(RoomLocal.Max.X - 30.f, RoomLocal.Max.Y - 30.f, 0.f);
		return FVector(FMath::Lerp(In.X, Ax.X, (V.X - Ref.Min.X) / (Ref.Max.X - Ref.Min.X)), FMath::Lerp(In.Y, Ax.Y, (V.Y - Ref.Min.Y) / (Ref.Max.Y - Ref.Min.Y)), FMath::Min(V.Z, CeilZ - 35.f));
	};
	LightScale = bWalkIn ? FMath::Clamp((RoomLocal.Max.X - RoomLocal.Min.X) * (RoomLocal.Max.Y - RoomLocal.Min.Y) / ((Ref.Max.X - Ref.Min.X) * (Ref.Max.Y - Ref.Min.Y)), 0.35f, 1.8f) : 1.f;   // (up to 1.8: the halls, 2026-12-11)
	// the soft fill: three shadowless warm lights along the ceiling, so no corner is black and the plaster reads its colour
	const FVector Fills[] = { FVector(-200.f, -30.f, 205.f), FVector(130.f, -40.f, 205.f), FVector(360.f, -50.f, 205.f) };
	for (const FVector& F3 : Fills) { FillLights.Add(AddLight(Fit(F3), 800.f, 750.f, FLinearColor(1.f, 0.84f, 0.66f))); FillBase.Add(800.f * LightScale); }
	// (2026-12-06 polish: the wizard and troll rooms have dark plasters, deep blue, plum, brown stone, and their corners went black: four
	// soft corner fills more there, shadowless, warm for the trolls' firelit huts and a cooler candle white for the wizards)
	const bool bTroll = RoomFile.Contains(TEXT("TrollHut")) || RoomFile.Contains(TEXT("BrewHut")) || RoomFile.StartsWith(TEXT("SC_W_"));   // (SC_W_: Steele Creek's halls and shops, 2026-12-11)
	if (bTroll || RoomFile.Contains(TEXT("WizHome")) || RoomFile.StartsWith(TEXT("SP_")))
	{
		const FVector Corners[] = { FVector(-380.f, -250.f, 200.f), FVector(420.f, -250.f, 200.f), FVector(-380.f, 160.f, 200.f), FVector(420.f, 160.f, 200.f) };
		for (const FVector& C3 : Corners) { FillLights.Add(AddLight(Fit(C3), 450.f, 520.f, bTroll ? FLinearColor(1.f, 0.72f, 0.48f) : FLinearColor(1.f, 0.88f, 0.76f))); FillBase.Add(450.f * LightScale); }
	}
	// the daylight at the window (the window wall's piece spans X 115..305 on the back wall, Y -327)
	WindowLight = AddLight(Fit(FVector(210.f, -190.f, 190.f)), 2500.f, 800.f, FLinearColor(0.82f, 0.9f, 1.f));
	if (!bPortal) return;   // (the thatched houses' windows look out on the real street)

	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Interior/Mats/M_Int_WindowSky.M_Int_WindowSky"));
	if (!Base) { UE_LOG(LogTemp, Warning, TEXT("JEEBINT %s: M_Int_WindowSky is missing (run Tools/BuildInterior.ps1 -ImportOnly); no view outside the window"), *PlotId); return; }
	FRandomStream Rnd(int32(GetTypeHash(PlotId) & 0x7fffffff) ^ 0x51ed);
	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C;
	const float Z0 = FloorZ;
	auto Vtx = [&](float X, float Y, float Z, const FLinearColor& Col) { V.Add(FVector(X, Y, Z + Z0)); N.Add(FVector(0.f, 1.f, 0.f)); UV.Add(FVector2D(0.f, 0.f)); C.Add(Col); return V.Num() - 1; };
	auto Tri = [&](int32 A, int32 B, int32 D) { T.Add(A); T.Add(B); T.Add(D); };
	const float U0 = -2600.f, U1 = 3000.f;
	// sky: four rows from the horizon haze up to deep blue
	{
		const float SkyV[] = { -500.f, 150.f, 650.f, 1600.f };
		const FLinearColor Cols[] = { FLinearColor(0.78f, 0.90f, 1.f), FLinearColor(0.62f, 0.83f, 1.f), FLinearColor(0.30f, 0.60f, 0.98f), FLinearColor(0.12f, 0.36f, 0.88f) };
		int32 Prev[2] = { -1, -1 };
		for (int32 r = 0; r < 4; ++r)
		{
			const int32 A = Vtx(U0, -1500.f, SkyV[r], Cols[r]), B = Vtx(U1, -1500.f, SkyV[r], Cols[r]);
			if (r > 0) { Tri(Prev[0], Prev[1], B); Tri(Prev[0], B, A); }
			Prev[0] = A; Prev[1] = B;
		}
	}
	// clouds: flat white puffs (a few overlapping ellipses with a soft blue-grey underside), over the sky
	auto Ellipse = [&](float Cx, float Cz, float Rx, float Rz, float Y, const FLinearColor& Top, const FLinearColor& Bot, int32 Segs)
	{
		const int32 Mid = Vtx(Cx, Y, Cz, Mix(Top, Bot, 0.35f));
		const int32 First = V.Num();
		for (int32 s = 0; s < Segs; ++s)
		{
			const float A = 2.f * PI * s / Segs;
			Vtx(Cx + Rx * FMath::Cos(A), Y, Cz + Rz * FMath::Sin(A), Mix(Top, Bot, 0.5f - 0.5f * FMath::Sin(A)));
		}
		for (int32 s = 0; s < Segs; ++s) Tri(Mid, First + s, First + (s + 1) % Segs);
	};
	for (int32 k = 0; k < 9; ++k)
	{
		const float Cx = Rnd.FRandRange(-1500.f, 2200.f), Cz = Rnd.FRandRange(250.f, 560.f), S = Rnd.FRandRange(0.8f, 1.5f);
		for (int32 j = 0; j < 4; ++j)
			Ellipse(Cx + (j - 1.5f) * 120.f * S + Rnd.FRandRange(-20.f, 20.f), Cz + (j == 1 || j == 2 ? 35.f : 0.f) * S, 105.f * S * (j == 1 || j == 2 ? 1.2f : 0.9f), 55.f * S * (j == 1 || j == 2 ? 1.2f : 0.9f), -1480.f + j, FLinearColor(1.f, 1.f, 1.f), FLinearColor(0.82f, 0.9f, 1.f), 14);
	}
	// a hill layer: a ridge of three sines, filled down to well below the horizon
	auto Hills = [&](float Y, float BaseZ, float A1, float A2, float A3, const FLinearColor& Top, const FLinearColor& Bot)
	{
		const float P1 = Rnd.FRandRange(0.f, 6.28f), P2 = Rnd.FRandRange(0.f, 6.28f), P3 = Rnd.FRandRange(0.f, 6.28f);
		const float F1 = Rnd.FRandRange(0.0017f, 0.0026f), F2 = Rnd.FRandRange(0.005f, 0.007f), F3 = Rnd.FRandRange(0.012f, 0.016f);
		TArray<FVector2D> Ridge;
		int32 Prev[2] = { -1, -1 };
		for (float U = U0; U <= U1; U += 80.f)
		{
			const float H = BaseZ + A1 * FMath::Sin(U * F1 + P1) + A2 * FMath::Sin(U * F2 + P2) + A3 * FMath::Sin(U * F3 + P3);
			Ridge.Add(FVector2D(U, H));
			const int32 A = Vtx(U, Y, H, Top), B = Vtx(U, Y, -500.f, Bot);
			if (Prev[0] >= 0) { Tri(Prev[0], A, B); Tri(Prev[0], B, Prev[1]); }
			Prev[0] = A; Prev[1] = B;
		}
		return Ridge;
	};
	auto RidgeAt = [](const TArray<FVector2D>& R, float U) { const int32 I = FMath::Clamp(int32((U - R[0].X) / 80.f), 0, R.Num() - 2); return FMath::Lerp(R[I].Y, R[I + 1].Y, FMath::Clamp((U - R[I].X) / 80.f, 0.f, 1.f)); };
	auto Tree = [&](float U, float Zb, float Y, float Hgt, bool bPine, const FLinearColor& Dark, const FLinearColor& Light)
	{
		const FLinearColor Trunk(0.28f, 0.17f, 0.09f);
		const float W = Hgt * (bPine ? 0.32f : 0.42f);
		const int32 a = Vtx(U - Hgt * 0.04f, Y, Zb, Trunk), b = Vtx(U + Hgt * 0.04f, Y, Zb, Trunk), c = Vtx(U + Hgt * 0.04f, Y, Zb + Hgt * 0.3f, Trunk), d = Vtx(U - Hgt * 0.04f, Y, Zb + Hgt * 0.3f, Trunk);
		Tri(a, b, c); Tri(a, c, d);
		if (bPine)
			for (int32 t = 0; t < 3; ++t)
			{
				const float Zt = Zb + Hgt * (0.2f + 0.25f * t), Wt = W * (1.f - 0.25f * t), Ht = Hgt * (0.42f - 0.04f * t);
				Tri(Vtx(U - Wt, Y, Zt, Dark), Vtx(U + Wt, Y, Zt, Dark), Vtx(U, Y, Zt + Ht, Light));
			}
		else Ellipse(U, Zb + Hgt * 0.62f, W, Hgt * 0.36f, Y, Light, Dark, 12);
	};
	const TArray<FVector2D> Far = Hills(-1400.f, 105.f, 45.f, 26.f, 10.f, FLinearColor(0.50f, 0.70f, 0.84f), FLinearColor(0.64f, 0.80f, 0.92f));
	(void)Far;
	const TArray<FVector2D> Mid = Hills(-1300.f, 45.f, 30.f, 18.f, 8.f, FLinearColor(0.33f, 0.62f, 0.32f), FLinearColor(0.24f, 0.50f, 0.26f));
	for (int32 k = 0; k < 34; ++k)
	{
		const float U = Rnd.FRandRange(-1700.f, 2300.f);
		Tree(U, RidgeAt(Mid, U) - 8.f, -1290.f, Rnd.FRandRange(75.f, 150.f), Rnd.FRand() < 0.55f, FLinearColor(0.10f, 0.34f, 0.15f), FLinearColor(0.17f, 0.47f, 0.19f));
	}
	const TArray<FVector2D> Near = Hills(-1150.f, -5.f, 18.f, 10.f, 4.f, FLinearColor(0.46f, 0.74f, 0.24f), FLinearColor(0.32f, 0.58f, 0.19f));
	for (int32 k = 0; k < 5; ++k)
	{
		const float U = Rnd.FRandRange(-1400.f, 2000.f);
		Tree(U, RidgeAt(Near, U) - 6.f, -1140.f, Rnd.FRandRange(150.f, 230.f), false, FLinearColor(0.15f, 0.44f, 0.15f), FLinearColor(0.27f, 0.60f, 0.20f));
	}
	WindowCard = NewObject<UProceduralMeshComponent>(this);
	WindowCard->SetupAttachment(RootComponent);
	WindowCard->SetWorldTransform(Xf);
	WindowCard->CreateMeshSection_LinearColor(0, V, T, N, UV, C, TArray<FProcMeshTangent>(), false);
	WindowCard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WindowCard->SetCastShadow(false);
	WindowCard->bAffectDistanceFieldLighting = false;
	WindowCard->RegisterComponent();
	WindowMat = UMaterialInstanceDynamic::Create(Base, this);
	WindowCard->SetMaterial(0, WindowMat);
	WindowCard->SetVisibility(false);
	UE_LOG(LogTemp, Log, TEXT("JEEBINT %s: window view built, %d vertices"), *PlotId, V.Num());
}

void AHouseInterior::TickWindowView(float Alpha)
{
	const float Dusk = FMath::Clamp(ADayNight::Dusk, 0.f, 1.f), Night = FMath::Clamp(ADayNight::Night, 0.f, 1.f);
	// colour and strength of the light at the window, and the painted view's tint: broad day, the low sun, the night
	FLinearColor WinCol = Mix(FLinearColor(0.82f, 0.9f, 1.f), FLinearColor(1.f, 0.62f, 0.34f), Dusk);
	float WinLm = FMath::Lerp(2500.f, 800.f, Dusk);
	FLinearColor Tint = Mix(FLinearColor(1.f, 1.f, 1.f), FLinearColor(1.f, 0.56f, 0.34f), Dusk);
	WinCol = Mix(WinCol, FLinearColor(0.35f, 0.46f, 0.95f), Night); WinLm = FMath::Lerp(WinLm, 120.f, Night);
	Tint = Mix(Tint, FLinearColor(0.035f, 0.055f, 0.14f), Night);
	const bool bOn = Alpha > 0.f;
	const float FillK = Alpha * FMath::Max(0.f, CVarIntFill.GetValueOnGameThread()) * FMath::Lerp(1.f, FMath::Clamp(CVarIntFillNight.GetValueOnGameThread(), 0.f, 2.f), Night) * (1.f - 0.2f * Dusk);
	// (jeeb.Interior.CornerFills 0, 2026-12-07 timing: the wizard and troll rooms' four corner fills, the 4th to 7th, off)
	const bool bCorners = CVarIntCorners.GetValueOnGameThread() != 0;
	for (int32 i = 0; i < FillLights.Num(); ++i)
		if (FillLights[i]) { const bool bThis = bOn && (i < 3 || bCorners); if (FillLights[i]->IsVisible() != bThis) FillLights[i]->SetVisibility(bThis); FillLights[i]->SetIntensity(FillBase[i] * FillK); }
	if (WindowLight)
	{
		if (WindowLight->IsVisible() != bOn) WindowLight->SetVisibility(bOn);
		WindowLight->SetLightColor(WinCol);
		WindowLight->SetIntensity(WinLm * LightScale * Alpha * FMath::Max(0.f, CVarIntWinLight.GetValueOnGameThread()));
	}
	if (WindowCard && WindowMat)
	{
		const float Bright = FMath::Max(0.f, CVarIntWinView.GetValueOnGameThread());
		const bool bShow = bOn && Bright > 0.f;
		if (WindowCard->IsVisible() != bShow) WindowCard->SetVisibility(bShow);
		if (bShow) WindowMat->SetVectorParameterValue(TEXT("Tint"), Tint * Bright);
	}
}
