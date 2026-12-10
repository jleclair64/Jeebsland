// The fishing cast's aim and the bait chip (2026-12-09, owner: "hold down longer to cast further, and aim where they are casting, similar to
// how the bow works ... I want the frogs to show up next to the fishing rod icon (on the right) on the bottom"). Docs/FishingPlan.md.
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "Inventory.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

using namespace JeebItems;

// While the pole is wound up: the bow's ring in the middle of the screen, closing as the charge fills, and a ring lying on the water (or the
// ground) where the float will land: gold where fish are near, pale on empty water, red on dry ground.
void AKnightHUD::DrawFishAim(AKnightCharacter* Knight)
{
	if (!Knight->IsWindingRod() || Knight->IsUIOpen()) return;
	const float F = Knight->FishChargeFrac();
	const float Cx = Canvas->ClipX * 0.5f, Cy = Canvas->ClipY * 0.5f;
	{
		const FLinearColor Col = F >= 1.f ? FLinearColor(1.f, 0.85f, 0.4f, 0.9f) : FLinearColor(1.f, 1.f, 1.f, 0.8f);
		const float R = FMath::Lerp(30.f, 11.f, F);
		for (int32 q = 0; q < 4; ++q)
		{
			const float Mid = q * 90.f + 45.f;
			for (int32 s = 0; s < 6; ++s)
			{
				const float A0 = FMath::DegreesToRadians(Mid - 22.f + 44.f * s / 6.f), A1 = FMath::DegreesToRadians(Mid - 22.f + 44.f * (s + 1) / 6.f);
				Poly({ FVector2D(Cx + (R + 1.6f) * FMath::Cos(A0), Cy + (R + 1.6f) * FMath::Sin(A0)), FVector2D(Cx + (R + 1.6f) * FMath::Cos(A1), Cy + (R + 1.6f) * FMath::Sin(A1)),
				       FVector2D(Cx + (R - 1.6f) * FMath::Cos(A1), Cy + (R - 1.6f) * FMath::Sin(A1)), FVector2D(Cx + (R - 1.6f) * FMath::Cos(A0), Cy + (R - 1.6f) * FMath::Sin(A0)) }, Col);
			}
		}
	}
	FVector At; int32 What = 0;
	if (!Knight->FishAimPoint(At, What)) return;
	const FLinearColor Col = What == 2 ? FLinearColor(1.f, 0.82f, 0.3f, 0.95f) : What == 1 ? FLinearColor(0.85f, 0.92f, 1.f, 0.8f) : FLinearColor(1.f, 0.3f, 0.22f, 0.9f);
	auto Ring = [&](float Rad, float Thick)
	{
		constexpr int32 N = 28;
		FVector Prev = Project(At + FVector(Rad, 0.f, 3.f));
		for (int32 i = 1; i <= N; ++i)
		{
			const float A = 2.f * PI * i / N;
			const FVector S = Project(At + FVector(Rad * FMath::Cos(A), Rad * FMath::Sin(A), 3.f));
			if (Prev.Z > 0.f && S.Z > 0.f)
			{
				DrawLine(Prev.X + 1.f, Prev.Y + 1.f, S.X + 1.f, S.Y + 1.f, FLinearColor(0.f, 0.f, 0.f, 0.35f * Col.A), Thick + 1.f);
				DrawLine(Prev.X, Prev.Y, S.X, S.Y, Col, Thick);
			}
			Prev = S;
		}
	};
	Ring(55.f, 2.5f);
	if (What == 2) Ring(22.f, 2.f);
	const FVector Mid = Project(At + FVector(0.f, 0.f, 3.f));
	if (Mid.Z > 0.f)
	{
		Disc(Mid.X, Mid.Y, 3.f, 3.f, Col);
		const TCHAR* Txt = What == 2 ? nullptr : What == 1 ? TEXT("No fish here") : TEXT("Dry ground");
		if (Txt)
		{
			UFont* Font = GEngine->GetMediumFont();
			float TW = 0.f, TH = 0.f;
			HDTextSize(Txt, TW, TH, Font, 0.8f);
			HDText(Txt, FLinearColor(0.f, 0.f, 0.f, 0.7f), Mid.X - TW * 0.5f + 1.f, Mid.Y + 13.f, Font, 0.8f);
			HDText(Txt, Col, Mid.X - TW * 0.5f, Mid.Y + 12.f, Font, 0.8f);
		}
	}
}

// The bait: a small chip on the right of the fishing pole's slot in the bottom bar, with the frog and how many are in the pack; little pips
// under it for the fish left on the frog that is on the hook. Hidden with no pole in the bar's hand slot or no frogs at all.
void AKnightHUD::DrawBaitChip(AKnightCharacter* Knight)
{
	USkillComponent* Sk = Knight->GetSkills();
	if (!Sk) return;
	const int32 Hand = Sk->Hotbar[0];
	if (!IsGear(Hand) || KindOf(Hand) != K_Rod) return;
	const int32 FrogId = MaterialId(EItemType::Frog);
	const int32 N = Sk->CountItem(FrogId), Left = Knight->BaitUses();
	if (N <= 0 && Left <= 0) return;
	UFont* Font = GEngine->GetMediumFont();
	const float S = 30.f;
	const float X = BarCellX[0] + 46.f - 7.f, Y = BarCellY - S - (Sk->Selected == 0 ? 15.f : 4.f);   // (the chosen slot is lifted: the chip rides above its right corner)
	Panel(X - 2.f, Y - 2.f, S + 4.f, S + 4.f);
	DrawIcon(FrogId, X + 2.f, Y + 2.f, S - 4.f);
	if (N <= 0) FillRR(X, Y, S, S, 8.f, [&](float) { return FLinearColor(0.f, 0.f, 0.03f, 0.45f); });   // (none in the pack: only the one on the hook)
	const FString Txt = FString::FromInt(N);
	float TW = 0.f, TH = 0.f;
	HDTextSize(Txt, TW, TH, Font, 0.95f);
	Tile(X + S - TW - 5.f, Y + S - TH - 1.f, TW + 6.f, TH + 2.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.6f, false);
	HDText(Txt, FLinearColor(0.75f, 1.f, 0.6f), X + S - TW - 2.f, Y + S - TH, Font, 0.95f);
	for (int32 i = 0; i < Left && i < 5; ++i) Disc(X + S + 7.f, Y + 5.f + i * 6.f, 2.2f, 2.2f, FLinearColor(0.55f, 0.95f, 0.4f));   // (fish left on the hooked frog)
	if (Knight->IsPanelCursor() && Over(X, Y, S, S))
		SetTip({ TEXT("Frog bait"), Left > 0 ? FString::Printf(TEXT("A frog is on your hook: good for %d more fish. %d in your pack"), Left, N) : FString::Printf(TEXT("%d in your pack. Your next cast hooks one: bites come sooner and the better fish bite more"), N),
			TEXT("Catch frogs by the water with E. A frog lasts 3 to 5 fish") });
}
