#include "KnightCharacter.h"
#include "Messages.h"
#include "Forest.h"
#include "DayNight.h"
#include "EngineUtils.h"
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
#include "ResourceNode.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Terrain.h"
#include "GrassField.h"
#include "Canopy.h"
#include "Pig.h"
#include "Inventory.h"
#include "Npc.h"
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

void AKnightCharacter::RefreshUIMode()
{
	const bool bOpen = IsUIOpen() || bPanelCursor;   // the side panel's cursor works like an open screen for the mouse
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetShowMouseCursor(bOpen);
		PC->ResetIgnoreLookInput();
		if (bOpen) PC->SetIgnoreLookInput(true);
		if (bOpen)
		{
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
		}
		else
		{
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void AKnightCharacter::ToggleSettings()
{
	if (TradeView.bOpen) { ServerTradeCancel(); return; }   // (Escape during a trade cancels it: KnightCharacterTrade.cpp)
	bSettingsOpen = !bSettingsOpen;
	if (bSettingsOpen) { bInventoryOpen = false; bBankOpen = false; bSkillsOpen = false; bShopOpen = false; bSmithOpen = false; CloseDialogue(); }
	RefreshUIMode();
	if (!bSettingsOpen && GConfig)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void AKnightCharacter::ToggleSkills()
{
	if (bSettingsOpen || bShopOpen || bSmithOpen || bDialogueOpen || bBankOpen) return;
	bInventoryOpen = false;
	bSkillsOpen = !bSkillsOpen;
	GetCharacterMovement()->StopMovementImmediately();
	RefreshUIMode();
}

void AKnightCharacter::ShowPackTab(bool bSkills)
{
	if (!bInventoryOpen && !bSkillsOpen) return;
	bInventoryOpen = !bSkills;
	bSkillsOpen = bSkills;
	RefreshUIMode();
}

void AKnightCharacter::ToggleInventory()
{
	if (bSettingsOpen) return;
	if (bSkillsOpen) { bSkillsOpen = false; RefreshUIMode(); return; }
	if (bDialogueOpen) { CloseDialogue(); return; }
	if (bShopOpen) { CloseShop(); return; }
	if (bSmithOpen) { CloseSmith(); return; }
	if (bBankOpen) { CloseBank(); return; }
	bInventoryOpen = !bInventoryOpen;
	RefreshUIMode();
}

void AKnightCharacter::OpenShop()
{
	if (bSettingsOpen || bShopOpen) return;
	bBroomShop = false;   // (OpenBroomShop sets it after: KnightCharacterBroom.cpp)
	bInventoryOpen = false;
	bSmithOpen = false;
	bShopOpen = true;
	GetCharacterMovement()->StopMovementImmediately();
	RefreshUIMode();
}

void AKnightCharacter::CloseShop()
{
	bShopOpen = false;
	if (ANpc* N = TradeNpc.Get()) N->SetTalking(false);
	RefreshUIMode();
}

void AKnightCharacter::OpenBank()
{
	if (bSettingsOpen || bBankOpen) return;
	bInventoryOpen = false;
	bShopOpen = false;
	bSmithOpen = false;
	bSkillsOpen = false;
	bBankOpen = true;
	GetCharacterMovement()->StopMovementImmediately();
	RefreshUIMode();
}

void AKnightCharacter::CloseBank()
{
	bBankOpen = false;
	if (ANpc* N = TradeNpc.Get()) N->SetTalking(false);
	RefreshUIMode();
}

void AKnightCharacter::OpenSmith()
{
	if (bSettingsOpen || bSmithOpen) return;
	bInventoryOpen = false;
	bShopOpen = false;
	bSmithOpen = true;
	GetCharacterMovement()->StopMovementImmediately();
	RefreshUIMode();
}

void AKnightCharacter::CloseSmith()
{
	bSmithOpen = false;
	if (ANpc* N = TradeNpc.Get()) N->SetTalking(false);
	RefreshUIMode();
}

void AKnightCharacter::StartDialogue(ANpc* Npc)
{
	if (!Npc || IsUIOpen()) return;
	TradeNpc = Npc;
	int32 Lore = -1;
	// (Oak Hill's quest givers: what they say comes from this character's quests, QuestComponent.cpp)
	if (Npc->IsQuestGiver() && Quests) DialogueLines = Quests->MakeTalk(Npc);
	else DialogueLines = Npc->MakeConversation(&Lore);
	if (Lore >= 0) Inv(EInvOp::Lore, Lore);
	DialogueIdx = 0;
	bDialogueOpen = true;
	bCrouched = false;
	bBlocking = false;
	Npc->SetTalking(true);
	GetCharacterMovement()->StopMovementImmediately();
	// Turn to face them
	const FVector To = Npc->GetActorLocation() - GetActorLocation();
	SetActorRotation(FRotator(0.f, FVector(To.X, To.Y, 0.f).Rotation().Yaw, 0.f));
	RefreshUIMode();
}

void AKnightCharacter::AdvanceDialogue()
{
	if (!bDialogueOpen) return;
	++DialogueIdx;
	if (DialogueIdx < DialogueLines.Num()) return;

	if (Quests) Quests->EndTalk(true);   // (an offer clicked through to the end is accepted)
	// The conversation is over: on to the trade screen if they have one
	bDialogueOpen = false;
	ANpc* Npc = TradeNpc.Get();
	if (Npc && Npc->OffersTrade())
	{
		if (Npc->GetRole() == ENpcRole::Blacksmith) OpenSmith();
		else if (Npc->GetRole() == ENpcRole::Banker) OpenBank();
		else OpenShop();
	}
	else
	{
		if (Npc) Npc->SetTalking(false);
		RefreshUIMode();
	}
}

void AKnightCharacter::CloseDialogue()
{
	if (!bDialogueOpen) return;
	bDialogueOpen = false;
	if (Quests) Quests->EndTalk(false);
	if (ANpc* N = TradeNpc.Get()) N->SetTalking(false);
	RefreshUIMode();
}

bool AKnightCharacter::GetDialogue(FString& OutName, FString& OutLine, bool& bOutLast) const
{
	if (!bDialogueOpen || !DialogueLines.IsValidIndex(DialogueIdx)) return false;
	const ANpc* N = TradeNpc.Get();
	OutName = N ? N->GetNpcName() : FString();
	OutLine = DialogueLines[DialogueIdx];
	bOutLast = (DialogueIdx == DialogueLines.Num() - 1);
	return true;
}

void AKnightCharacter::ApplyGraphics()
{
	if (!GEngine || !GetWorld()) return;
	// Only your own knight sets the graphics (other players' knights on your screen must not reset them), never on a server
	if (!IsLocallyControlled() || IsNetMode(NM_DedicatedServer)) return;
	bGraphicsApplied = true;
	UWorld* W = GetWorld();
#if !UE_BUILD_SHIPPING
	static bool bShotLowDone = false;   // (-ShotLow: test pictures and frame rates start on MEDIUM once, the old LOW; -ShotLowest on the new LOW)
	if (!bShotLowDone) { bShotLowDone = true; if (FParse::Param(FCommandLine::Get(), TEXT("ShotLowest"))) GraphicsLevel = 0; else if (FParse::Param(FCommandLine::Get(), TEXT("ShotLow"))) GraphicsLevel = 1; }
#endif
	// Three levels since 2026-11-28: 0 LOW (the black sky, no shadows, half the grass), 1 MEDIUM (the old LOW, unchanged), 2 HIGH.
	// "bLowest" below is MEDIUM and LOW (the comments there say LOW: they were written for what is now MEDIUM); LOW's own changes come last.
	const bool bLowest = GraphicsLevel <= 1;
	const bool bBlack = GraphicsLevel <= 0;
	auto Set = [&](const TCHAR* Var, int32 V) { GEngine->Exec(W, *FString::Printf(TEXT("%s %d"), Var, V)); };
	// Plain sky light, no Lumen (the old "Fancy" level was removed 2026-10-12 for speed and size; see CLAUDE.md to bring it
	// back). Screen-space reflections on Low, none on Lowest.
	Set(TEXT("r.DynamicGlobalIlluminationMethod"), 0);
	Set(TEXT("r.ReflectionMethod"), bLowest ? 0 : 2);
	Set(TEXT("r.VolumetricFog"), 0);
	// Lowest, for weak PCs: no volumetric clouds, ordinary (cheaper) shadow maps instead of virtual ones, short shadow range,
	// cheap FXAA edge smoothing instead of TSR, and simpler post-processing (no ambient occlusion)
	Set(TEXT("r.VolumetricCloud"), bLowest ? 0 : 1);
	Set(TEXT("r.Shadow.Virtual.Enable"), 0);   // standard shadow maps on both levels (virtual ones overloaded in the pine woods)
	Set(TEXT("sg.ShadowQuality"), bLowest ? 2 : 3);   // (1 made the shadows flicker: too coarse, with no softening, for the swaying leaves and the moving sun)
	// Soft shadows that blur with distance from the caster (the sun's size sets how much): high branches leave soft dapples
	// on the ground instead of a sharp dark web
	// (2026-11-21, owner: LOW's ground and grass "like an old tv that can't find a station") LOW uses the plain filter (0, PCF):
	// the soft filter's per-pixel sample scatter needs TSR's history to smooth it, and LOW's TAA (plus its 1.2 sharpening) left it
	// as moving speckle in every tree shadow. PCF is cheaper and still soft at the shadow's edge; HIGH keeps the soft filter.
	Set(TEXT("r.Shadow.FilterMethod"), bLowest ? 0 : 1);
	// (2026-11-15, owner: "glitchy looking shadows near my feet") The soft shadows search round each pixel for what casts them with
	// a per-pixel scatter of samples that only the anti-aliasing's history smooths; wherever a shadow moves (the knight's own, swaying
	// grass) that history is thrown away and the scatter showed as a speckled dither. The engine's search reached 40 shadow-map texels
	// (most of a metre): 12 on HIGH (and 6 on LOW, whose single cascade has coarser texels) keeps branch shadows soft and the speckle gone.
	// (2026-11-21, owner: boulder shadows "like static", the knight's shadow a checkerboard) 12 -> 8 on HIGH: a smaller search scatters
	// fewer samples per pixel, so less grain for TSR to settle; still soft
	Set(TEXT("r.Shadow.MaxSoftKernelSize"), bLowest ? 6 : 8);
	// Speed pass (2026-10-29, owner wants high frame rates): plain temporal smoothing (TAA) on both levels instead of TSR
	// (about 2 ms less on the graphics card), cheaper post-processing, cached sun shadows with fewer cascades and a shorter reach
	// (2026-11-01, owner wanted a sharper knight: HIGH uses TSR again, which rebuilds fine detail from the 60% render far
	// better than TAA for about 1-2 ms; LOW keeps TAA)
	Set(TEXT("r.AntiAliasingMethod"), bLowest ? 2 : 4);
	// (2026-11-21, owner: trees "smearing" away from the knight, a ghost of the shield behind him) TSR's default history rejection keeps old
	// frames wherever it judges a pixel "flickery" or hard to match: thin leaves against sky, fast edges. Films at 120 fps with a turning
	// camera showed streaked halos on crown edges; the responsive mode, no flicker-ghosting and tighter velocity clamping cut them
	// (ReviewLessons). Engine defaults: Mode 1, Flickering 1, WeightClampingSampleCount 4. (TSR only: LOW's TAA ignores them)
	Set(TEXT("r.TSR.ShadingRejection.Mode"), 0);
	Set(TEXT("r.TSR.ShadingRejection.Flickering"), 0);
	Set(TEXT("r.TSR.Velocity.WeightClampingSampleCount"), 1);
	for (TActorIterator<AForest> It(W); It; ++It) It->SetLeafShadows(!bLowest);   // Lowest: no swaying leaf shadows (they blinked)
	Set(TEXT("sg.PostProcessQuality"), bLowest ? 0 : 1);
	// (2026-12-08, agent lights) sg.PostProcessQuality 1 also turned the sun's light shafts off (r.LightShaftQuality 0), so jeeb.Look.Shafts and
	// the canopy shafts at the low sun (DayNight.cpp) never drew. HIGH draws them again (a small downsampled pass, only with the sun on or near
	// the screen); MEDIUM and LOW keep them off.
	Set(TEXT("r.LightShaftQuality"), bLowest ? 0 : 1);
	// (2026-11-12, the picture's look) Ambient occlusion is back on HIGH in its cheapest form, one level of screen-space AO
	// (its strength and radius are DayNight.cpp's jeeb.Look.AO / AORadius): buildings, props and the knight sit on the ground
	// instead of floating on it. LOW keeps none. -OldLook gives the settings before it, for test pictures.
	const bool bOldLook = JeebLook::Old();
	Set(TEXT("r.AmbientOcclusionLevels"), (bLowest || bOldLook) ? 0 : 1);
	Set(TEXT("sg.EffectsQuality"), bLowest ? 0 : 2);
	Set(TEXT("r.Shadow.CSMCaching"), 1);
	Set(TEXT("r.Shadow.CSM.MaxCascades"), bLowest ? 1 : 2);
	GEngine->Exec(W, bLowest ? TEXT("r.Shadow.DistanceScale 0.5") : TEXT("r.Shadow.DistanceScale 0.6"));   // (HIGH 0.7 until 2026-11-15: the owner approved a shorter shadow reach to pay for the realistic grass)
	// the realistic grass reaches 50 m on HIGH, 26 m on LOW (Meadow.cpp regrows round you when it changes)
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Grass.PackFade 2600") : TEXT("jeeb.Grass.PackFade 5000"));
	// (2026-11-22, owner: the grass steps reach about twice as far on HIGH, the outer ones very sparse; Meadow.cpp's jeeb.Grass.Stretch. Measured solo, open land, walking, GPU: 1 is 8.4 ms, 1.5 (75 m) 8.9, 2 (100 m) 9.3; 1.5 chosen, 2 is one setting away)
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Grass.Stretch 1") : TEXT("jeeb.Grass.Stretch 1.5"));
	// The trees round Oak Hill cast no shadows themselves (OakForest.cpp): a plain see-through stand-in crown per tree casts its shade out
	// to jeeb.Forest.FarShadeReach, and on HIGH the sun's one far cascade, drawn only by the stand-ins, carries it past the ordinary 120 m
	// shadow range (DayNight.cpp). (Until 2026-11-21 the trees within jeeb.Forest.ShadowReach, 20 m HIGH / 15 LOW, cast real leafy shadows;
	// the owner had them taken out: the change from one kind of shadow to the other never looked right)
	// (2026-11-20, owner: LOW looked much lighter than HIGH) LOW's far trees cast their stand-in shade too, to 200 m: without it a low
	// sun lit whole far hillsides of forest that are in shade on HIGH (DayNight's jeeb.Look.LowTrim takes care of the rest)
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Forest.FarShadeReach 200") : TEXT("jeeb.Forest.FarShadeReach 400"));
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Shadow.Far 200") : TEXT("jeeb.Shadow.Far 400"));
	// (2026-11-16, owner: soft, less specific shadows are fine) HIGH's sun shadow map at 1024 instead of sg.ShadowQuality 3's 2048
	// (LOW's level already has 1024), and Nanite draws a little coarser (2 pixels a triangle edge, not 1): together about 0.5-1.5 ms
	// in the forest, with no visible change at play distance
	if (!bLowest) Set(TEXT("r.Shadow.MaxCSMResolution"), 1024);
	Set(TEXT("r.Nanite.MaxPixelsPerEdge"), 2);
	// the town fill's tiny and small props draw half as far on LOW, as the grass does (Fill.cpp)
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Fill.CullScale 0.5") : TEXT("jeeb.Fill.CullScale 1"));
	// the ferns under the trees draw to 40 m on HIGH, 24 m on LOW (ForestFloor.cpp, 2026-12-07)
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Floor.Reach 0.6") : TEXT("jeeb.Floor.Reach 1"));
	// the forest floor's litter is laid to 90 m on HIGH, 55 m on MEDIUM and LOW (ForestFloor.cpp, 2026-12-08)
	GEngine->Exec(W, bLowest ? TEXT("jeeb.Floor.LitterReach 55") : TEXT("jeeb.Floor.LitterReach 90"));
	Set(TEXT("r.ScreenPercentage"), FMath::RoundToInt(RenderScale * 100.f));
	// a light sharpening of the final picture, which takes the softness out of TAA's upscaling (almost free)
	// LOW (2026-11-28, owner: "a RuneScape-style black sky, no shadows, 50% as much grass, no clouds, and more haze to cover the distant
	// horizon"): the sky black with a dark haze over the far land (DayNight.cpp's jeeb.Sky.*; the sun, moon and sky light still light the
	// world), no dynamic or contact shadows at all, half the grass to 20 m, and the town fill's small props nearer still
	GEngine->Exec(W, bBlack ? TEXT("jeeb.Sky.Black 1") : TEXT("jeeb.Sky.Black 0"));
	Set(TEXT("r.ContactShadows"), bBlack ? 0 : 1);
	if (bBlack)
	{
		Set(TEXT("sg.ShadowQuality"), 0);
		Set(TEXT("r.ShadowQuality"), 0);
		Set(TEXT("r.LightFunctionQuality"), 1);   // (2026-12-11, agent look: sg.ShadowQuality 0 turns light functions off; LOW keeps the moon's, M_MoonShade, its only night shadows)
		GEngine->Exec(W, TEXT("jeeb.Grass.PackFade 2000"));
		GEngine->Exec(W, TEXT("jeeb.Grass.Thin 0.5"));
		GEngine->Exec(W, TEXT("jeeb.Forest.FarShadeReach 0"));
		GEngine->Exec(W, TEXT("jeeb.Shadow.Far 0"));
		GEngine->Exec(W, TEXT("jeeb.Fill.CullScale 0.4"));
	}
	else GEngine->Exec(W, TEXT("jeeb.Grass.Thin 1"));
	if (bOldLook) { GEngine->Exec(W, TEXT("r.Tonemapper.Sharpen 0.9")); return; }
	// (2026-11-12) The temporal upscalers at their best settings whatever the PC's saved scalability says: TSR keeps a history
	// at twice the output size and smooths the edges it has to rebuild after movement (TAA quality 2 on LOW); a firmer
	// sharpening on LOW, whose TAA upscale is softer
	Set(TEXT("sg.AntiAliasingQuality"), 3);
	// (2026-12-09, owner: shadows "grainy ... softer and less rigid/spotty") measured on one still frame, one change at a time, in a room, the
	// forest and the town: no shadow setting (filter, search kernel, map resolution, contact shadows, AO quality) moved the grain past the
	// noise; this sharpening did: it lifts every pixel's leftover TSR/AO speckle into visible grain (1.0 to 0: grain -35 to -44%).
	// HIGH 1.0 -> 0.4, MEDIUM/LOW 1.2 -> 0.6 (Docs/Polish/Interiors.md "Grain"); r.Tonemapper.Sharpen tries others live.
	GEngine->Exec(W, bLowest ? TEXT("r.Tonemapper.Sharpen 0.6") : TEXT("r.Tonemapper.Sharpen 0.4"));
	UE_LOG(LogTemp, Log, TEXT("JEEBLOOK graphics %s at %d%%"), bBlack ? TEXT("LOW") : (bLowest ? TEXT("MEDIUM") : TEXT("HIGH")), FMath::RoundToInt(RenderScale * 100.f));
}

void AKnightCharacter::SetGraphicsLevel(int32 Level)
{
	GraphicsLevel = FMath::Clamp(Level, 0, 2);
	ApplyGraphics();
}

void AKnightCharacter::SetRenderScale(float Value)
{
	const float New = FMath::Clamp(Value, 0.35f, 1.0f);
	if (FMath::IsNearlyEqual(New, RenderScale, 0.005f)) return;
	RenderScale = New;
	if (GConfig) GConfig->SetFloat(TEXT("Jeebsland"), TEXT("RenderScale"), RenderScale, GGameUserSettingsIni);
	ApplyGraphics();
}

void AKnightCharacter::SetLookSensitivity(float Value)
{
	LookSensitivity = FMath::Clamp(Value, 0.05f, 2.0f);
	if (GConfig)
	{
		GConfig->SetFloat(TEXT("Jeebsland"), TEXT("LookSensitivity"), LookSensitivity, GGameUserSettingsIni);
	}
}

void AKnightCharacter::OnInventoryKey()
{
	// A screen is open (shop, smithy, bank, a conversation, the skills board): Tab closes it, as it always has
	if (IsUIOpen())
	{
		if (!bSettingsOpen) ToggleInventory();
		return;
	}
	// Otherwise Tab frees the mouse cursor to use the side panel, or puts it away again
	bPanelCursor = !bPanelCursor;
	RefreshUIMode();
}

void AKnightCharacter::SetPanelAlways(bool bOn)
{
	bPanelAlways = bOn;
	if (GConfig) GConfig->SetBool(TEXT("Jeebsland"), TEXT("PanelAlways"), bPanelAlways, GGameUserSettingsIni);
}

// ---------------- Looting a sack ----------------
void AKnightCharacter::OpenLoot(ALootDrop* Drop)
{
	if (!Drop) return;
	LootTarget = Drop;
	SetPanelCursor(true);   // the cursor comes out, like Tab, so you can take things
}
