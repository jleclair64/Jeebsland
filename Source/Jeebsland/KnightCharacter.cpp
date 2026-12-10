#include "KnightCharacter.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "KnightShieldRest.h"
#include "KnightMovement.h"
#include "JeebSave.h"
#include "Net/UnrealNetwork.h"
#include "Messages.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "EnhancedInputComponent.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "Deeds.h"
#include "FastTravel.h"
#include "ResourceNode.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Terrain.h"
#include "Components/CapsuleComponent.h"
#include "GrassField.h"
#include "Canopy.h"
#include "Pig.h"
#include "Inventory.h"
#include "Npc.h"
#include "OakHill.h"
#include "Horse.h"
#include "Cottage.h"
#include "Loot.h"
#include "Pond.h"
#include "HealthComponent.h"
#include "Projectile.h"
#include "Combat.h"
#include "WeaponDesign.h"
#include "ProceduralMeshComponent.h"
#include "Misc/ConfigCacheIni.h"

AKnightCharacter::AKnightCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UKnightMovement>(ACharacter::CharacterMovementComponentName))
{
	// Hide the (empty) skeletal mesh slot; the knight is made of shapes instead
	GetMesh()->SetVisibility(false);

	PrimaryActorTick.bCanEverTick = true;

	Skills = CreateDefaultSubobject<USkillComponent>(TEXT("Skills"));
	Quests = CreateDefaultSubobject<UQuestComponent>(TEXT("Quests"));
	Deeds = CreateDefaultSubobject<UDeedsComponent>(TEXT("Deeds"));   // (2026-12-08, Deeds.h)
	Travel = CreateDefaultSubobject<UTravelComponent>(TEXT("Travel"));
	Rider = CreateDefaultSubobject<URiderComponent>(TEXT("Rider"));   // (2026-11-22: owning a horse, Horse.h)

	// Movement feel
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 480.f, 0.f);

	// Camera: a bit further back and higher, with gentle lag for a smooth follow
	if (USpringArmComponent* Boom = GetCameraBoom())
	{
		Boom->TargetArmLength = 540.f;   // 20% further back than before
		Boom->SocketOffset = FVector(0.f, 0.f, 60.f);
		Boom->bEnableCameraLag = true;
		Boom->CameraLagSpeed = 8.f;
	}

	// Dust puffs live in world space, so they stay where they were kicked up
	{
		ConstructorHelpers::FObjectFinder<UStaticMesh> DustMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		DustISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Dust"));
		DustISM->SetupAttachment(RootComponent);
		DustISM->SetStaticMesh(DustMesh.Object);
		DustISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DustISM->SetCastShadow(false);
		DustISM->SetUsingAbsoluteLocation(true);
		DustISM->SetUsingAbsoluteRotation(true);
		DustISM->SetUsingAbsoluteScale(true);
		// little clods of dirt and blades of grass kicked up by the feet (cubes, squashed to shape)
		ConstructorHelpers::FObjectFinder<UStaticMesh> BitMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
		for (UInstancedStaticMeshComponent** Slot : { &ClodISM, &BladeISM, &LeafAISM, &LeafBISM })
		{
			UInstancedStaticMeshComponent* I = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Slot == &ClodISM ? TEXT("Clods") : Slot == &BladeISM ? TEXT("Blades") : Slot == &LeafAISM ? TEXT("LeavesA") : TEXT("LeavesB"));
			I->SetupAttachment(RootComponent);
			I->SetStaticMesh(BitMesh.Object);
			I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			I->SetCastShadow(false);
			I->SetUsingAbsoluteLocation(true);
			I->SetUsingAbsoluteRotation(true);
			I->SetUsingAbsoluteScale(true);
			*Slot = I;
		}
	}

	// Where the pose puts his gear (PlaceGear): empty joints on the capsule
	UpperPivot = CreateDefaultSubobject<USceneComponent>(TEXT("UpperPivot"));
	UpperPivot->SetupAttachment(RootComponent.Get());
	WristR = CreateDefaultSubobject<USceneComponent>(TEXT("WristR"));
	WristR->SetupAttachment(RootComponent.Get());
	ElbowL = CreateDefaultSubobject<USceneComponent>(TEXT("ElbowL"));
	ElbowL->SetupAttachment(RootComponent.Get());
}

void AKnightCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (bIsTroll) ApplyTrollBody();   // (the playable troll: his size and camera, KnightCharacterTroll.cpp)

	// Tick after the movement has moved us this frame: the cape (which lives in world space) is pinned to where the body
	// really is, not where it was a frame ago. Otherwise in a fast jump it lags one frame behind on some frames and not others.
	if (GetCharacterMovement()) AddTickPrerequisiteComponent(GetCharacterMovement());
	PrevYaw = GetActorRotation().Yaw;
	SpawnLoc = GetActorLocation();
	// Pick up where you left off; with no save yet, start fresh with the temporary practice pack. The save file on this PC is
	// for single player only: in an online game the server will own every character (not built yet), so they start fresh.
	if (Skills && !(UsesLocalSave() && UJeebSave::Restore(Skills)))
	{
		if ((bIsTroll || bIsWizard) && HasAuthority()) Skills->ResetToStartingKit();   // (the troll's own kit: the club, no knight's gear)
		Skills->FillPracticePack();   // TEMPORARY: a pack full of random gear for practising swaps (remove this line when done)
		Skills->AddInvItem(JeebItems::GearId(JeebItems::K_Crest, 0), 1);   // the Red Helm Brush, ready to wear
		Skills->EnsureStarterSpells();   // TEMPORARY (test setup): both spells learned and in the F cycle
	}
	// TESTING ONLY: editor Play in single player on the owner's PC gets every skill at the cap (29) while MaxLevelInEditor is on
	// ([Jeebsland.Testing] in DefaultGame.ini; online logins are handled by AKnightGameMode). Never in a packaged game.
	if (Skills && HasAuthority() && UsesLocalSave() && GetWorld() && GetWorld()->IsPlayInEditor())
	{
		bool bEditorMax = false;
		if (GConfig) GConfig->GetBool(TEXT("Jeebsland.Testing"), TEXT("MaxLevelInEditor"), bEditorMax, GGameIni);
		if (bEditorMax) { Skills->SetAllMaxLevel(); Skills->Say(5.f, FColor(255, 215, 90), TEXT("Editor test: every skill set to level 99.")); }
	}
	if (Skills) { MaxHealth = 100 + JeebItems::CombinedMods(Skills).MaxHealthBonus; Health = (float)MaxHealth; }
	if (UsesLocalSave()) GetWorldTimerManager().SetTimer(AutosaveTimer, this, &AKnightCharacter::Autosave, 60.f, true);

	// Saved choices (side panel). Graphics always start low: fancy lighting off, 60% resolution.
	if (GConfig)
	{
		
		// (resolution is not loaded either: the game always starts on low graphics, and you raise them in Settings)
		GConfig->GetBool(TEXT("Jeebsland"), TEXT("PanelAlways"), bPanelAlways, GGameUserSettingsIni);
	}
	GraphicsLevel = 2;        // graphics start on HIGH every time (0 LOW, 1 MEDIUM, 2 HIGH since 2026-11-28; not saved)
	RenderScale = 0.6f;       // and a low render resolution
	ApplyGraphics();

	Dust.SetNum(16);
	{
		TArray<FTransform> Hidden;
		for (int32 i = 0; i < Dust.Num(); ++i) Hidden.Add(FTransform(FQuat::Identity, FVector(0, 0, -9000.f), FVector(0.001f)));
		DustISM->AddInstances(Hidden, false, false, false);
		UMaterialInterface* DBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		if (UMaterialInstanceDynamic* DM = DustISM->CreateDynamicMaterialInstance(0, DBase))
		{
			DM->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.50f, 0.40f, 0.26f));
		}
		Clods.SetNum(48); Blades.SetNum(30); LeavesA.SetNum(24); LeavesB.SetNum(24);
		auto Prep = [&](UInstancedStaticMeshComponent* I, int32 N, const FLinearColor& C)
		{
			TArray<FTransform> H;
			for (int32 i = 0; i < N; ++i) H.Add(FTransform(FQuat::Identity, FVector(0, 0, -9000.f), FVector(0.001f)));
			I->AddInstances(H, false, false, false);
			if (UMaterialInstanceDynamic* M = I->CreateDynamicMaterialInstance(0, DBase)) M->SetVectorParameterValue(TEXT("Color"), C);
		};
		Prep(ClodISM, Clods.Num(), FLinearColor(0.27f, 0.17f, 0.09f));    // the path's soil
		Prep(BladeISM, Blades.Num(), FLinearColor(0.34f, 0.62f, 0.14f));  // fresh grass green (bright enough to show against the field)
		Prep(LeafAISM, LeavesA.Num(), FLinearColor(0.95f, 0.42f, 0.06f));   // fallen leaves: orange
		Prep(LeafBISM, LeavesB.Num(), FLinearColor(0.62f, 0.12f, 0.04f));   // and deep red
	}

	BuildKnight();

	// The cape is cloth: its points live in world space, so the mesh component sits at the world origin
	CapeCloth = NewObject<UProceduralMeshComponent>(this);
	CapeCloth->SetupAttachment(RootComponent);
	CapeCloth->SetUsingAbsoluteLocation(true);
	CapeCloth->SetUsingAbsoluteRotation(true);
	CapeCloth->SetUsingAbsoluteScale(true);
	CapeCloth->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	CapeCloth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CapeCloth->bCastContactShadow = false;           // the cloth's own small shadows flickered across it as it moved
	CapeCloth->bAffectDistanceFieldLighting = false;
	CapeCloth->RegisterComponent();
	{
		UMaterialInterface* ClothMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Cloth.M_Cloth"));
		if (!ClothMat) ClothMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		CapeMid = UMaterialInstanceDynamic::Create(ClothMat, this);
	}

	RefreshEquipment();
	// Online, our own pack and gear arrive from the server: redraw the knight whenever they change
	if (Skills) Skills->OnGearChanged.AddUObject(this, &AKnightCharacter::RefreshEquipment);
}

void AKnightCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && TradeWith.IsValid()) TradeEnd(TEXT("The other player left."));
	Autosave();
	Super::EndPlay(Reason);
}

void AKnightCharacter::Autosave()
{
	static const bool bShot = FParse::Param(FCommandLine::Get(), TEXT("JeebShot"));   // (test pictures never change the save: they fire arrows, swap weapons ...)
	if (Skills && UsesLocalSave() && !bShot) UJeebSave::Save(Skills);
}

bool AKnightCharacter::UsesLocalSave() const
{
	return GetNetMode() == NM_Standalone;
}

void AKnightCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AKnightCharacter, RepLook, COND_SkipOwner);   // the owner already wears it
	DOREPLIFETIME_CONDITION(AKnightCharacter, RepMoveFlags, COND_SkipOwner);
	DOREPLIFETIME(AKnightCharacter, LightBits);   // (2026-11-27: the torch and Glimmer, everyone)
	DOREPLIFETIME(AKnightCharacter, RepFish);   // (2026-12-09: the fishing cast, everyone; KnightCharacterFish.cpp)
	DOREPLIFETIME(AKnightCharacter, RepFishFloat);
	DOREPLIFETIME_CONDITION(AKnightCharacter, BaitLeft, COND_OwnerOnly);
	DOREPLIFETIME(AKnightCharacter, bInvisible);   // (2026-11-26: the invisibility potion, everyone)
	DOREPLIFETIME(AKnightCharacter, RepEmote);   // (the owner too: it waits for the server's word)
	DOREPLIFETIME_CONDITION(AKnightCharacter, bCastChargingRep, COND_SkipOwner);   // (2026-11-22: the charging glow, for everyone else)
	DOREPLIFETIME_CONDITION(AKnightCharacter, StaminaRep, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AKnightCharacter, Magic, COND_OwnerOnly);   // (the wizard's magic bar)
	DOREPLIFETIME(AKnightCharacter, bOnBroom);   // (the flying broom, everyone: KnightCharacterBroom.cpp)
	DOREPLIFETIME(AKnightCharacter, bBroomEmpty);
	DOREPLIFETIME(AKnightCharacter, bBroomSprint);
	DOREPLIFETIME(AKnightCharacter, BroomRow);
	DOREPLIFETIME(AKnightCharacter, RideHorse);   // (2026-11-22: who rides what is the server's, Horse.h)
	DOREPLIFETIME(AKnightCharacter, Health);
	DOREPLIFETIME(AKnightCharacter, bRushing);
	DOREPLIFETIME_CONDITION(AKnightCharacter, RushBar, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AKnightCharacter, RushSlow, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AKnightCharacter, bRushTired, COND_OwnerOnly);
	DOREPLIFETIME(AKnightCharacter, MaxHealth);
	DOREPLIFETIME(AKnightCharacter, bRockMode);   // (the troll's rocks in hand: KnightCharacterRock.cpp)
	DOREPLIFETIME_CONDITION(AKnightCharacter, GuardPool, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AKnightCharacter, GuardMax, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AKnightCharacter, bGuardBroken, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AKnightCharacter, RadarDots, COND_OwnerOnly);
}

void AKnightCharacter::SendLook()
{
	if (!Skills || !HasAuthority() || GetNetMode() == NM_Standalone) return;
	TArray<int32> Look;
	Look.Reserve(USkillComponent::NumWornKinds + 4);
	for (int32 i = 0; i < USkillComponent::NumWornKinds; ++i) Look.Add(Skills->Worn[i]);
	Look.Add(Skills->RingB);
	Look.Add(Skills->SelectedItem());
	Look.Add(ArrowSlotId());   // (arrows show in the quiver only while he has some)
	Look.Add(Skills->PotionSlot.Id);   // (the flask on his belt)
	if (Look != RepLook) RepLook = Look;
}

void AKnightCharacter::OnRep_Look()
{
	if (!IsLocallyControlled()) ApplyLook(RepLook);
}

void AKnightCharacter::ApplyLook(const TArray<int32>& Look)
{
	if (!Skills || Look.Num() != USkillComponent::NumWornKinds + 4) return;
	for (int32 i = 0; i < USkillComponent::NumWornKinds; ++i) Skills->Worn[i] = Look[i];
	Skills->RingB = Look[USkillComponent::NumWornKinds];
	Skills->Selected = 0;
	Skills->Hotbar[0] = Look[USkillComponent::NumWornKinds + 1];
	LookArrows = Look[USkillComponent::NumWornKinds + 2];
	LookPotion = Look[USkillComponent::NumWornKinds + 3];
	// The look can arrive before the body is built; BeginPlay dresses it then
	if (HasActorBegunPlay()) RefreshEquipment();
}

void AKnightCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Build the input actions and key bindings in code (WASD, mouse look, space to jump)
	JumpAction = NewObject<UInputAction>(this, TEXT("KnightJump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	MoveAction = NewObject<UInputAction>(this, TEXT("KnightMove"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	LookAction = NewObject<UInputAction>(this, TEXT("KnightLook"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	MouseLookAction = NewObject<UInputAction>(this, TEXT("KnightMouseLook"));
	MouseLookAction->ValueType = EInputActionValueType::Axis2D;

	KnightContext = NewObject<UInputMappingContext>(this, TEXT("KnightContext"));

	auto MakeSwizzle = [this]()
	{
		UInputModifierSwizzleAxis* S = NewObject<UInputModifierSwizzleAxis>(this);
		S->Order = EInputAxisSwizzle::YXZ;
		return S;
	};
	auto MakeNegate = [this]()
	{
		return NewObject<UInputModifierNegate>(this);
	};

	SprintAction = NewObject<UInputAction>(this, TEXT("KnightSprint"));
	SprintAction->ValueType = EInputActionValueType::Boolean;

	KnightContext->MapKey(JumpAction, EKeys::SpaceBar);
	KnightContext->MapKey(SprintAction, EKeys::LeftShift);

	InteractAction = NewObject<UInputAction>(this, TEXT("KnightInteract"));
	InteractAction->ValueType = EInputActionValueType::Boolean;
	KnightContext->MapKey(InteractAction, EKeys::LeftMouseButton);

	auto MakeBool = [this](const TCHAR* Name)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = EInputActionValueType::Boolean;
		return A;
	};
	CrouchAction = MakeBool(TEXT("KnightCrouch"));
	BlockAction  = MakeBool(TEXT("KnightBlock"));
	SlideAction  = MakeBool(TEXT("KnightSlide"));
	StrafeAction = MakeBool(TEXT("KnightStrafe"));
	SitAction    = MakeBool(TEXT("KnightSit"));
	KnightContext->MapKey(CrouchAction, EKeys::LeftControl);
	KnightContext->MapKey(BlockAction, EKeys::RightMouseButton);
	KnightContext->MapKey(SlideAction, EKeys::C);
	KnightContext->MapKey(StrafeAction, EKeys::MiddleMouseButton);   // strafe mode; X does the same (laptops have no wheel click)
	KnightContext->MapKey(StrafeAction, EKeys::X);
	PotionAction = MakeBool(TEXT("KnightPotion"));
	KnightContext->MapKey(PotionAction, EKeys::Q);
	KnightContext->MapKey(SitAction, EKeys::E);

	{
		static const FKey HotbarKeys[5] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		for (int32 i = 0; i < 5; ++i)
		{
			HotbarActions[i] = MakeBool(*FString::Printf(TEXT("KnightHotbar%d"), i + 1));
			KnightContext->MapKey(HotbarActions[i], HotbarKeys[i]);
		}
	}
		ScrollUpAction = MakeBool(TEXT("KnightScrollUp"));
	KnightContext->MapKey(ScrollUpAction, EKeys::MouseScrollUp);
	ScrollDownAction = MakeBool(TEXT("KnightScrollDown"));
	KnightContext->MapKey(ScrollDownAction, EKeys::MouseScrollDown);   // (the roll, with W/A/S/D held; the low sweep is shelved 2026-11-15, owner)
	NextWeaponAction = MakeBool(TEXT("KnightNextWeapon"));
	KnightContext->MapKey(NextWeaponAction, EKeys::R);   // (R steps through the weapon bar; the wheel no longer does)
	ArrowsAction = MakeBool(TEXT("KnightArrows"));
	KnightContext->MapKey(ArrowsAction, EKeys::F);   // (F picks the arrows: the arrow slot)
	SpellMouseActions[0] = MakeBool(TEXT("KnightSpell2"));
	KnightContext->MapKey(SpellMouseActions[0], EKeys::ThumbMouseButton);    // (mouse button 4: the wizard's second spell)
	SpellMouseActions[1] = MakeBool(TEXT("KnightSpell3"));
	KnightContext->MapKey(SpellMouseActions[1], EKeys::ThumbMouseButton2);   // (mouse button 5: his third)
	InventoryAction = MakeBool(TEXT("KnightInventory"));
	KnightContext->MapKey(InventoryAction, EKeys::Tab);
	PanelTabAction = MakeBool(TEXT("KnightPanelTab"));
	KnightContext->MapKey(PanelTabAction, EKeys::CapsLock);
	SkillsAction = MakeBool(TEXT("KnightSkills"));
	KnightContext->MapKey(SkillsAction, EKeys::K);
	CallHorseAction = MakeBool(TEXT("KnightCallHorse"));
	KnightContext->MapKey(CallHorseAction, EKeys::T);
	TorchAction = MakeBool(TEXT("KnightTorch"));
	KnightContext->MapKey(TorchAction, EKeys::L);   // (2026-11-27: light or put out a torch)

	SettingsAction = NewObject<UInputAction>(this, TEXT("KnightSettings"));
	SettingsAction->ValueType = EInputActionValueType::Boolean;
	KnightContext->MapKey(SettingsAction, EKeys::O);
	KnightContext->MapKey(SettingsAction, EKeys::Escape);   // (in the editor, Escape also stops Play: use O there)

	KnightContext->MapKey(MoveAction, EKeys::D); // right = +X
	KnightContext->MapKey(MoveAction, EKeys::A).Modifiers.Add(MakeNegate());
	KnightContext->MapKey(MoveAction, EKeys::W).Modifiers.Add(MakeSwizzle()); // forward = +Y
	{
		FEnhancedActionKeyMapping& Back = KnightContext->MapKey(MoveAction, EKeys::S);
		Back.Modifiers.Add(MakeSwizzle());
		Back.Modifiers.Add(MakeNegate());
	}

	{
		UInputModifierNegate* FlipY = NewObject<UInputModifierNegate>(this);
		FlipY->bX = false;
		FlipY->bY = true;
		FlipY->bZ = false;
		GConfig->GetFloat(TEXT("Jeebsland"), TEXT("LookSensitivity"), LookSensitivity, GGameUserSettingsIni);
		FEnhancedActionKeyMapping& MouseMap = KnightContext->MapKey(MouseLookAction, EKeys::Mouse2D);
		MouseMap.Modifiers.Add(FlipY);
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->AddMappingContext(KnightContext, 0);
				SwapTestStep();
			}
		}
	}

	// The template's code now binds these actions to movement, looking, and jumping
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// Hold Shift to sprint
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &AKnightCharacter::StartSprint);
		EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &AKnightCharacter::StopSprint);
		EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &AKnightCharacter::Interact);
		EIC->BindAction(InteractAction, ETriggerEvent::Completed, this, &AKnightCharacter::InteractReleased);
		EIC->BindAction(SettingsAction, ETriggerEvent::Started, this, &AKnightCharacter::OnSettingsKey);
		EIC->BindAction(CrouchAction, ETriggerEvent::Started, this, &AKnightCharacter::StartCrouch);
		EIC->BindAction(CrouchAction, ETriggerEvent::Completed, this, &AKnightCharacter::StopCrouch);
		EIC->BindAction(BlockAction, ETriggerEvent::Started, this, &AKnightCharacter::RightDown);
		EIC->BindAction(BlockAction, ETriggerEvent::Completed, this, &AKnightCharacter::RightUp);
		EIC->BindAction(SlideAction, ETriggerEvent::Started, this, &AKnightCharacter::StartSlide);
		EIC->BindAction(StrafeAction, ETriggerEvent::Started, this, &AKnightCharacter::ToggleStrafe);
		EIC->BindAction(SitAction, ETriggerEvent::Started, this, &AKnightCharacter::OnInteractKey);
		EIC->BindAction(InventoryAction, ETriggerEvent::Started, this, &AKnightCharacter::OnInventoryKey);
		EIC->BindAction(PanelTabAction, ETriggerEvent::Started, this, &AKnightCharacter::CyclePanelTab);
		EIC->BindAction(PotionAction, ETriggerEvent::Started, this, &AKnightCharacter::DrinkPotion);
		EIC->BindAction(CallHorseAction, ETriggerEvent::Started, this, &AKnightCharacter::CallHorse);
		EIC->BindAction(CallHorseAction, ETriggerEvent::Completed, this, &AKnightCharacter::CallHorseUp);
		EIC->BindAction(TorchAction, ETriggerEvent::Started, this, &AKnightCharacter::TorchKey);
		EIC->BindAction(SkillsAction, ETriggerEvent::Started, this, &AKnightCharacter::OnSkillsKey);
		EIC->BindAction(ScrollUpAction, ETriggerEvent::Started, this, &AKnightCharacter::ScrollUp);
		EIC->BindAction(ScrollDownAction, ETriggerEvent::Started, this, &AKnightCharacter::ScrollDown);
		EIC->BindAction(NextWeaponAction, ETriggerEvent::Started, this, &AKnightCharacter::NextWeapon);
		EIC->BindAction(ArrowsAction, ETriggerEvent::Started, this, &AKnightCharacter::CycleArrows);
		EIC->BindAction(HotbarActions[0], ETriggerEvent::Started, this, &AKnightCharacter::Select1);
		EIC->BindAction(HotbarActions[1], ETriggerEvent::Started, this, &AKnightCharacter::Select2);
		EIC->BindAction(HotbarActions[2], ETriggerEvent::Started, this, &AKnightCharacter::Select3);
		EIC->BindAction(HotbarActions[3], ETriggerEvent::Started, this, &AKnightCharacter::Select4);
		EIC->BindAction(HotbarActions[4], ETriggerEvent::Started, this, &AKnightCharacter::Select5);
		// (2026-11-22) the wizard's spell slots: 1-3 and mouse buttons 4 and 5, let go to cast
		for (int32 i = 0; i < 3; ++i) EIC->BindAction(HotbarActions[i], ETriggerEvent::Completed, this, &AKnightCharacter::SpellKeyUp);
		EIC->BindAction(SpellMouseActions[0], ETriggerEvent::Started, this, &AKnightCharacter::Spell2Down);
		EIC->BindAction(SpellMouseActions[1], ETriggerEvent::Started, this, &AKnightCharacter::Spell3Down);
		for (int32 i = 0; i < 2; ++i) EIC->BindAction(SpellMouseActions[i], ETriggerEvent::Completed, this, &AKnightCharacter::SpellKeyUp);
	}
}

// Every frame, in this order. Each step lives in the file it belongs to:
//   KnightCharacter.cpp            TickHousekeeping, TickGatherReach (and the ladders, here)
//   KnightCharacterMovement.cpp    TickRollSlide, TickStamina, TickGroundSpeed
//   KnightCharacterCombat.cpp      TickAttack, TickHealth, TickGear (the shield guard, stowing, map fog)
//   KnightCharacterBow.cpp         TickBow: the bow's draw, the camera over the shoulder, the string and the quiver
//   KnightCharacterPose.cpp        TickPose: the whole body's pose (legs and stride, body, cape, arms)
//   KnightCharacterFx.cpp          TickDust: footfall dust, clods, grass and leaves
void AKnightCharacter::Tick(float DeltaSeconds)
{
	TickHousekeeping();

	Super::Tick(DeltaSeconds);

	TickGatherWalk(DeltaSeconds);
	TickGatherReach();

	const float Dt = FMath::Max(DeltaSeconds, 0.0001f);
	const FVector Vel = GetVelocity();
	const float Speed = Vel.Size2D();
	const bool bFalling = GetCharacterMovement()->IsFalling();

	// ---------- Ladders ----------
	// (online the player's own machine climbs and the server takes its word for where the knight is on the ladder; the
	// server can't climb by itself because it doesn't get the W and S keys)
	if (IsLocallyControlled() || GetNetMode() == NM_Standalone) { if (bClimbing) UpdateClimb(Dt); else TryStartClimb(); }
	else if (bClimbing && !HasAuthority()) ClimbPhase += Vel.Z / 400.f * 7.f * Dt;   // another player's knight: hands and feet follow how fast it rises
	else if (bClimbing)
	{
		// (2026-11-29, the server, a player's knight on a ladder: his machine moves him, and the server checks he stays on a ladder's
		// line. Off it for half a second, the climb is over and the server's own movement and its corrections take him back)
		JeebTerrain::FLadder At;
		ClimbOffFor = LadderNear(GetActorLocation(), 150.f, At) ? 0.f : ClimbOffFor + Dt;
		if (ClimbOffFor > 0.5f)
		{
			UE_LOG(LogTemp, Warning, TEXT("JEEBLADDER the server ended a climb: off every ladder at %s"), *GetActorLocation().ToCompactString());
			bClimbing = false; ClimbOffFor = 0.f;
			GetWorldTimerManager().ClearTimer(ClimbTrustTimer);
			UCharacterMovementComponent* Cm = GetCharacterMovement();
			Cm->bIgnoreClientMovementErrorChecksAndCorrection = false;
			Cm->bServerAcceptClientAuthoritativePosition = false;
			if (Cm->MovementMode == MOVE_None) Cm->SetMovementMode(MOVE_Falling);
		}
	}
	TickLadderTest(Dt);
	TickWallClimb(Dt);   // (the free climb and the mantle: KnightMovement.h)

	float SpecialSpeed = 0.f;
	const bool bSpecial = TickRollSlide(Dt, bFalling, SpecialSpeed);
	TickAttack(Dt);
	TickBow(Dt);
	TickFish(Dt);   // (the fishing cast, its float and line: KnightCharacterFish.cpp)
	TickRock(Dt);   // (the troll's throwing rocks: KnightCharacterRock.cpp)
	TickCastCharge(Dt);   // (the wand's and staff's charged shot: KnightCharacterCastAim.cpp)
	TickKnock(Dt);
	TickHealth(Dt);
	TickFall(DeltaSeconds);   // (fall damage, the server's: KnightCharacterFall.cpp)
	const bool bWantSprint = TickStamina(Dt, Speed, bFalling, bSpecial);
	TickDrink(Dt);
	TickEmote(Dt);   // (KnightCharacterEmote.cpp)
	TickGear(Dt);
	if (bIsTroll) TickTroll(Dt);
	if (bIsWizard) TickWizard(Dt);   // (the orb and the teleport's puffs: KnightCharacterWizard.cpp)
	TickBroom(Dt);   // (the wizard's flying broom: KnightCharacterBroom.cpp)
	TickFishSizeTest(Dt);   // (the online test of fish sizes in the pack: FishSizeTest.cpp)
	if (HasAuthority()) TickTrade(Dt);   // (trades and Market mail: KnightCharacterTrade.cpp)
	TickEconomyTest(Dt);   // (the online economy test: EconomyTest.cpp)
	TickMetalsTest(Dt);   // (the skill cap, metals, Knight's Armor and vaulting test: MetalsTest.cpp)
	TickLevelUp(Dt);      // (a held-back level-up celebration, and the progression tests: KnightCharacterLevelUp.cpp)
	TickHorseMagic(Dt);   // (a wizard on a horse drains magic: KnightCharacterInteract.cpp)
	//   // (the charged jump and the hop: KnightCharacterTroll.cpp)
	const bool bFaceCam = TickGroundSpeed(Dt, Speed, bFalling, bSpecial, SpecialSpeed, bWantSprint);
	float S = 0.f, C = 0.f;   // where the stride is (for the footfall dust)
	TickPose(Dt, Vel, Speed, bFalling, bFaceCam, S, C);
	TickHitboxes(Dt);   // (after the pose: the hit boxes and hurt boxes follow the joints as posed this frame)
	TickDust(Dt, bFalling, bSpecial, S, C);
	TickSwordTrail(Dt);
	TickInvisible(Dt);   // (the invisibility potion: KnightCharacterInvis.cpp)
	TickLights(Dt);   // (the torch and Glimmer: KnightCharacterLight.cpp)
}

// Online messages, graphics once our knight is ours, camera limits, and walking away from a trader
void AKnightCharacter::TickHousekeeping()
{
	JeebTune::Poll();   // (Tuning.ini saved while playing: the new numbers take over at once)
	if (HasAuthority()) UpdateRadar();
	if (HasAuthority()) SendLook();   // online: the server tells everyone what this knight now wears and holds
	SendState();                      // online: our sprint / crouch / shield button, to the server
	if (!bGraphicsApplied && IsLocallyControlled()) ApplyGraphics();   // online, our knight may only become ours after BeginPlay
	// Coming from the starting screen the mouse is still in menu mode: hand it back to the camera once our knight is ours
	if (!bUIModeSet && IsLocallyControlled() && GetController()) { bUIModeSet = true; RefreshUIMode(); }

	// The camera can look straight down and straight up (owner 2026-11-23: it was held to 60 degrees down and 35 up; CalcCamera keeps it above
	// the grass now, so the full range is safe). Just short of 90 so the view never flips.
	if (!bPitchLimitsSet)
	{
		if (APlayerController* PCtl = Cast<APlayerController>(GetController()))
		{
			if (PCtl->PlayerCameraManager)
			{
				PCtl->PlayerCameraManager->ViewPitchMin = -89.f;
				PCtl->PlayerCameraManager->ViewPitchMax = 89.f;
				bPitchLimitsSet = true;
			}
		}
	}

	if (bShopOpen || bSmithOpen || bDialogueOpen || bBankOpen)
	{
		// Walking (or being pushed) away from whoever you are trading with ends the conversation
		const ANpc* N = TradeNpc.Get();
		// (an Oak Hill shop has no shopkeeper yet: there it is the distance from its counter, JeebOakHill::Counters)
		const JeebOakHill::EShop Shop = bSmithOpen ? JeebOakHill::EShop::Smith : bBankOpen ? JeebOakHill::EShop::Bank : JeebOakHill::EShop::Store;
		const bool bAtCounter = !N && !bDialogueOpen && JeebOakHill::NearCounter(Shop, GetActorLocation().X, GetActorLocation().Y, 650.f) != nullptr;
		const bool bAtBroomStall = bBroomShop && bShopOpen && NearBroomStall();   // (Silver Point's stall has no keeper and no counter: this closed the broom shop the moment it opened, 2026-11-22)
		if (!bAtCounter && !bAtBroomStall && (!N || FVector::Dist2D(GetActorLocation(), N->GetActorLocation()) > 650.f))
		{
			CloseDialogue();
			if (bShopOpen) CloseShop();
			if (bSmithOpen) CloseSmith();
			if (bBankOpen) CloseBank();
		}
	}
}

// Working goes on until he moves (owner 2026-11-06). The server decides; a cast of the rod lets him shift about a little. The camera can look round meanwhile: he stays square to the tree or rock (TickGatherWalk).
void AKnightCharacter::TickGatherReach()
{
	if (GatherWalkLeft > 0.f) return;   // (still walking into place: he may be further off than he will work from)
	if (AResourceNode* Node = ActiveNode.Get())
	{
		const bool bMoved = FVector::Dist2D(GetActorLocation(), GatherStart) > (bFishing ? 320.f : 35.f) || (!bFishing && GetCharacterMovement()->IsFalling());
		// (a click now lasts about ten swings: a blow that stuns or fells him ends it, and so does the tool leaving his hand)
		if (bMoved || StunLeft > 0.f || bKnockedDown || SelectedKind() != GatherKind)
		{
			Node->CancelGathering();
		}
	}
}

