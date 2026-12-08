#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UPrimitiveComponent;
class UDecalComponent;
class AActor;

// The water's look (2026-11-13): every water sheet (the sea and rivers in WorldTerrain.cpp, the pond in Pond.cpp, the castle's
// moat, MoveLab's pond) wears M_Water, Unreal's Single Layer Water shading built by Tools/water_material.py (see its top for
// the look): see-through and tinted by depth, reflecting the sky and the banks, rippling, the rivers drifting downstream, a soft
// foam line at the banks. One material instance is shared by all of them; the jeeb.Water.* console variables override its
// numbers in a running game for tuning (e.g. -ExecCmds="jeeb.Water.Absorb 0.01 0.003 0.0024"), with no build.
// Water is drawn on players' machines only; nothing here collides or changes a surface's height (where the water is, for
// swimming: JeebWater.h).
namespace JeebWaterLook
{
	// M_Water's shared instance, or null if it is missing (or with the test switch -OldWater, for before/after pictures).
	UMaterialInterface* Material();

	// Puts the water on a component's material slot; without M_Water it falls back to the old flat colour in M_Color.
	void Apply(UPrimitiveComponent* C, int32 Slot, const FLinearColor& OldColor);

	// (2026-12-08, agent water) The wet bank band: where water meets land the ground (and anything else there) is darker and a little shiny
	// for a few tens of centimetres above the waterline, its top edge ragged. Deferred decals laid down the rivers every 25 m and one over
	// the lake, M_ShoreWet (Tools/water_material.py): it darkens by world height over the water's level (RiverLevel), so it fits any bank
	// the terrain draws without knowing its shape. The water sheets themselves take no decals (Apply). Clients only; called once by
	// AWaterfalls. Live: jeeb.Water.Wet (0 none, 1 as built), jeeb.Water.WetHeight (cm).
	void BuildShore(AActor* Owner, TArray<UDecalComponent*>& Out);

	// A river's flow for its sheet's vertex colours (M_Water reads R, G = direction x 0.5 + 0.5, B = 0; still water is white).
	inline FLinearColor FlowColor(const FVector2D& Dir)
	{
		const FVector2D D = Dir.GetSafeNormal();
		return FLinearColor(0.5f + 0.5f * D.X, 0.5f + 0.5f * D.Y, 0.f, 1.f);
	}
}
