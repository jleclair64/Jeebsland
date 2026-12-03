#include "PvpZones.h"
#include "PitFight.h"
#include "KnightCharacter.h"
#include "HitBoxes.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Algo/Reverse.h"

namespace JeebPvp
{
	const TArray<FZone>& Zones()
	{
		static const TArray<FZone> All = []()
		{
			TArray<FZone> Out;
			FString Text;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("PvpZones.csv");
			if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogTemp, Error, TEXT("Jeebsland PvP zones: cannot read %s"), *Path); return Out; }
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines);
			bool bHeader = true;
			for (const FString& Line : Lines)
			{
				if (Line.TrimStartAndEnd().IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
				if (bHeader) { bHeader = false; continue; }
				TArray<FString> C;
				Line.ParseIntoArray(C, TEXT(","), false);
				if (C.Num() < 6) { UE_LOG(LogTemp, Error, TEXT("Jeebsland PvP zones: row needs Name,Title,X0,Y0,X1,Y1: %s"), *Line); continue; }
				FZone Z;
				if (C[2].TrimStartAndEnd().IsEmpty())   // (an outline zone: its corners are in PvpZonePoints.csv)
				{
					Z.Name = C[0].TrimStartAndEnd(); Z.Title = C[1].TrimStartAndEnd();
					Z.SignEvery = C.Num() > 6 ? FCString::Atof(*C[6]) * 100.f : 0.f;
					Out.Add(Z);
					continue;
				}
				Z.Name = C[0].TrimStartAndEnd(); Z.Title = C[1].TrimStartAndEnd();
				const float X0 = FCString::Atof(*C[2]) * 100.f, Y0 = FCString::Atof(*C[3]) * 100.f, X1 = FCString::Atof(*C[4]) * 100.f, Y1 = FCString::Atof(*C[5]) * 100.f;
				Z.Min = FVector2D(FMath::Min(X0, X1), FMath::Min(Y0, Y1)); Z.Max = FVector2D(FMath::Max(X0, X1), FMath::Max(Y0, Y1));
				Z.SignEvery = C.Num() > 6 ? FCString::Atof(*C[6]) * 100.f : 0.f;
				Out.Add(Z);
			}
			// the outlines: Zone,X,Y rows in metres, in order round the edge
			FString PText;
			const FString PPath = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("PvpZonePoints.csv");
			if (FFileHelper::LoadFileToString(PText, *PPath))
			{
				TArray<FString> PL; PText.ParseIntoArrayLines(PL);
				for (const FString& Line : PL)
				{
					if (Line.TrimStartAndEnd().IsEmpty() || Line.StartsWith(TEXT("#")) || Line.StartsWith(TEXT("Zone"))) continue;
					TArray<FString> C; Line.ParseIntoArray(C, TEXT(","), false);
					if (C.Num() < 3) continue;
					for (FZone& Z : Out) if (Z.Name == C[0].TrimStartAndEnd()) Z.Poly.Add(FVector2D(FCString::Atof(*C[1]) * 100.f, FCString::Atof(*C[2]) * 100.f));
				}
			}
			for (int32 i = Out.Num() - 1; i >= 0; --i)
			{
				FZone& Z = Out[i];
				if (Z.Poly.Num() > 0 && Z.Poly.Num() < 3) Z.Poly.Reset();
				if (Z.Poly.Num() >= 3)
				{
					Z.Min = Z.Max = Z.Poly[0];
					for (const FVector2D& P : Z.Poly) { Z.Min = FVector2D::Min(Z.Min, P); Z.Max = FVector2D::Max(Z.Max, P); }
				}
				else if (Z.Min == Z.Max) { UE_LOG(LogTemp, Error, TEXT("Jeebsland PvP zones: %s has no rectangle and no outline in PvpZonePoints.csv"), *Z.Name); Out.RemoveAt(i); }
			}
			for (const FZone& Z : Out) UE_LOG(LogTemp, Log, TEXT("JEEBPVP zone %s: %d outline points, box X %.0f..%.0f Y %.0f..%.0f m"), *Z.Name, Z.Poly.Num(), Z.Min.X / 100.f, Z.Max.X / 100.f, Z.Min.Y / 100.f, Z.Max.Y / 100.f);
			return Out;
		}();
		return All;
	}

	bool FZone::Contains(float X, float Y) const
	{
		if (X < Min.X || X > Max.X || Y < Min.Y || Y > Max.Y) return false;
		if (Poly.Num() < 3) return true;
		bool bIn = false;
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
		{
			const FVector2D& A = Poly[i]; const FVector2D& B = Poly[j];
			if ((A.Y > Y) != (B.Y > Y) && X < (B.X - A.X) * (Y - A.Y) / (B.Y - A.Y) + A.X) bIn = !bIn;
		}
		return bIn;
	}

	FVector2D FZone::Inside() const
	{
		const FVector2D Mid = (Min + Max) * 0.5f;
		FVector2D Best = Mid; float BestD = 1.0e30f;
		for (float X = Min.X; X <= Max.X; X += 2000.f) for (float Y = Min.Y; Y <= Max.Y; Y += 2000.f)
		{
			bool bOk = Contains(X, Y);
			for (int32 a = 0; a < 8 && bOk; ++a) bOk = Contains(X + 4000.f * FMath::Cos(a * 0.785398f), Y + 4000.f * FMath::Sin(a * 0.785398f));
			const float D = FVector2D::DistSquared(FVector2D(X, Y), Mid);
			if (bOk && D < BestD) { BestD = D; Best = FVector2D(X, Y); }
		}
		return Best;
	}

	TArray<FVector2D> FZone::Loop() const
	{
		TArray<FVector2D> L = Poly.Num() >= 3 ? Poly : TArray<FVector2D>{ Min, FVector2D(Min.X, Max.Y), Max, FVector2D(Max.X, Min.Y) };
		// (wind it so the outward side is +90 degrees yaw from each step: going north (+X) the outside is east (+Y), i.e. clockwise seen
		// with X up and Y right, which is a negative X-Y signed area)
		double A = 0.0;
		for (int32 i = 0, j = L.Num() - 1; i < L.Num(); j = i++) A += double(L[j].X) * L[i].Y - double(L[i].X) * L[j].Y;
		if (A > 0.0) Algo::Reverse(L);
		return L;
	}

	int32 ZoneAt(float X, float Y)
	{
		const TArray<FZone>& Z = Zones();
		for (int32 i = 0; i < Z.Num(); ++i)
			if (Z[i].Contains(X, Y)) return i;
		return INDEX_NONE;
	}

	bool MayHurt(const AKnightCharacter* From, const AKnightCharacter* To)
	{
		if (!From || !To) return true;
		if (From == To) return true;
		if (const ASteelePit* Pit = ASteelePit::Get(From->GetWorld())) { const int32 Rule = Pit->HurtRule(From, To); if (Rule >= 0) return Rule == 1; }   // (Steele Creek's ring: only its two fighters, only during the fight; PitFight.h)
		if (JeebHit::InMoveLab(From->GetWorld())) return true;   // (the test area: players try their moves on each other)
		return IsInPvpZone(From->GetActorLocation()) && IsInPvpZone(To->GetActorLocation());
	}
}

bool IsInPvpZone(const FVector& Location)
{
	return JeebPvp::ZoneAt(float(Location.X), float(Location.Y)) != INDEX_NONE;
}
