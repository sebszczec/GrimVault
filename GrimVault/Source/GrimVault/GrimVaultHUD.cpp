// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultHUD.h"

#include "CanvasItem.h"
#include "DungeonLevelActor.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "RenderUtils.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultPit.h"
#include "GrimVaultStairs.h"
#include "GrimVaultTorch.h"
#include "Misc/App.h"

namespace
{
	/** Bone (#B8A98A) from the Cathedral art bible: frame, hero dot and text. */
	const FLinearColor Bone = FColor(0xB8, 0xA9, 0x8A);
	const FLinearColor PanelColor(0.0f, 0.0f, 0.0f, 0.55f);

	/** Minimap colour of a tile; transparent for tiles not drawn. */
	FLinearColor TileColor(FName Tile)
	{
		static const FName Floor(TEXT("floor")), Wall(TEXT("wall")), Door(TEXT("door")),
			StairsUp(TEXT("stairs_up")), StairsDown(TEXT("stairs_down")), Water(TEXT("water"));
		if (Tile == Floor) return FColor(0x3A, 0x34, 0x2E, 0xE0);
		if (Tile == Wall) return FColor(0x9A, 0x92, 0x84, 0xF0);
		if (Tile == Door) return FColor(0x8A, 0x55, 0x2C, 0xF0);
		if (Tile == StairsUp) return FColor(0x4C, 0xA0, 0x5A, 0xFF);
		if (Tile == StairsDown) return FColor(0xC0, 0x30, 0x0A, 0xFF);
		if (Tile == Water) return FColor(0x1C, 0x30, 0x58, 0xE0);
		return FLinearColor::Transparent;
	}

	/** Candle Amber (#E89A3C). */
	const FLinearColor TorchColor = FColor(0xE8, 0x9A, 0x3C);
}

void AGrimVaultHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}
	const float Scale = Canvas->ClipY / 1080.0f;
	DrawFps(Scale);
	DrawMinimap(Scale);
}

void AGrimVaultHUD::DrawFps(float Scale)
{
	// Real time, so pause or time dilation do not change the reading.
	++FpsFrames;
	FpsTime += FApp::GetDeltaTime();
	if (FpsTime >= 0.25)
	{
		ShownFps = FpsFrames / FpsTime;
		FpsFrames = 0;
		FpsTime = 0.0;
	}

	const FLinearColor Color = ShownFps < 30.0f ? FLinearColor(0.9f, 0.2f, 0.1f)
		: ShownFps < 60.0f ? FLinearColor(0.91f, 0.6f, 0.24f) : Bone;
	FCanvasTextItem Text(FVector2D(Margin * Scale, Margin * Scale), FText::FromString(FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(ShownFps))),
		GEngine->GetMediumFont(), Color);
	Text.Scale = FVector2D(FMath::Max(1.0f, Scale));
	Text.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(Text);
}

void AGrimVaultHUD::ResetMap(const ADungeonLevelActor& Dungeon)
{
	const FIntPoint Grid = Dungeon.GetGridSize();
	MapVersion = Dungeon.GetBuildVersion();
	Explored.Init(0, Grid.X * Grid.Y);
	TorchCells.Reset();
	// The loader reports torch cells as walls ("as"), so take them from the torch actors.
	for (TActorIterator<AGrimVaultTorch> It(GetWorld()); It; ++It)
	{
		TorchCells.Add(Dungeon.WorldToCell(It->GetActorLocation()));
	}
	// Both stairs likewise report as floor; the pit is the stairs down.
	StairsCells.Reset();
	PitCells.Reset();
	for (TActorIterator<AGrimVaultStairs> It(GetWorld()); It; ++It)
	{
		(It->IsA<AGrimVaultPit>() ? PitCells : StairsCells).Add(Dungeon.WorldToCell(It->GetActorLocation()));
	}
}

void AGrimVaultHUD::DrawMinimap(float Scale)
{
	if (!CachedDungeon.IsValid())
	{
		TActorIterator<ADungeonLevelActor> It(GetWorld());
		CachedDungeon = It ? *It : nullptr;
	}
	const ADungeonLevelActor* Dungeon = CachedDungeon.Get();
	if (!Dungeon)
	{
		return;
	}
	const FIntPoint Grid = Dungeon->GetGridSize();
	if (Grid.X <= 0 || Grid.Y <= 0)
	{
		return;
	}
	if (Dungeon->GetBuildVersion() != MapVersion || Explored.Num() != Grid.X * Grid.Y)
	{
		ResetMap(*Dungeon);
	}

	// Hero position in cells (fractional), in the dungeon's own space.
	const APawn* Hero = GetOwningPawn();
	FVector2D HeroCell(-1.0, -1.0);
	if (Hero)
	{
		const FVector Local = Dungeon->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
		HeroCell = FVector2D(Local.X, Local.Y) / Dungeon->CellSize;
		const FIntPoint Centre(FMath::FloorToInt32(HeroCell.X), FMath::FloorToInt32(HeroCell.Y));
		for (int32 Y = FMath::Max(0, Centre.Y - RevealRadius); Y <= FMath::Min(Grid.Y - 1, Centre.Y + RevealRadius); ++Y)
		{
			for (int32 X = FMath::Max(0, Centre.X - RevealRadius); X <= FMath::Min(Grid.X - 1, Centre.X + RevealRadius); ++X)
			{
				if (FMath::Square(X - Centre.X) + FMath::Square(Y - Centre.Y) <= FMath::Square(RevealRadius))
				{
					Explored[Y * Grid.X + X] = 1;
				}
			}
		}
	}

	// Panel in the top-right corner; the level is scaled to fit it, keeping its shape, and centred.
	const float Size = MapSize * Scale;
	const float Left = Canvas->ClipX - Margin * Scale - Size;
	const float Top = Margin * Scale;
	const float Border = FMath::Max(1.0f, 1.5f * Scale);
	DrawRect(PanelColor, Left, Top, Size, Size);
	DrawRect(Bone, Left - Border, Top - Border, Size + 2 * Border, Border);
	DrawRect(Bone, Left - Border, Top + Size, Size + 2 * Border, Border);
	DrawRect(Bone, Left - Border, Top, Border, Size);
	DrawRect(Bone, Left + Size, Top, Border, Size);

	// The map turns with the camera, so moving up on screen moves up on the map. Cell space (x, y) goes
	// to screen space as (x, y) . (camera right, -camera forward), both taken in the dungeon's space.
	const APlayerController* Player = GetOwningPlayerController();
	const double Yaw = FMath::DegreesToRadians(
		(Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraRotation().Yaw : 0.0) - Dungeon->GetActorRotation().Yaw);
	const double Sin = FMath::Sin(Yaw);
	const double Cos = FMath::Cos(Yaw);
	auto Project = [Sin, Cos](const FVector2D& P) { return FVector2D(-P.X * Sin + P.Y * Cos, -P.X * Cos - P.Y * Sin); };

	// Scale the turned level to fit inside the panel, centred.
	FBox2D Bounds(ForceInit);
	for (const FVector2D Corner : { FVector2D(0, 0), FVector2D(Grid.X, 0), FVector2D(0, Grid.Y), FVector2D(Grid.X, Grid.Y) })
	{
		Bounds += Project(Corner);
	}
	const float Inset = 6.0f * Scale;
	const double Cell = (Size - 2 * Inset) / FMath::Max(Bounds.GetSize().X, Bounds.GetSize().Y);
	const FVector2D Origin = FVector2D(Left + Size * 0.5f, Top + Size * 0.5f) - Bounds.GetCenter() * Cell;
	auto ToScreen = [&](const FVector2D& P) { return Origin + Project(P) * Cell; };

	// All cells go into one triangle list: a quad per run of same-coloured explored cells in a row.
	TArray<FCanvasUVTri> Triangles;
	auto AddTriangle = [&Triangles](const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color)
	{
		FCanvasUVTri& T = Triangles.AddDefaulted_GetRef();
		T.V0_Pos = A;
		T.V1_Pos = B;
		T.V2_Pos = C;
		T.V0_Color = T.V1_Color = T.V2_Color = Color;
	};
	auto AddQuad = [&](const FVector2D& Min, const FVector2D& Max, const FLinearColor& Color)
	{
		const FVector2D A = ToScreen(Min), B = ToScreen(FVector2D(Max.X, Min.Y)), C = ToScreen(Max), D = ToScreen(FVector2D(Min.X, Max.Y));
		AddTriangle(A, B, C, Color);
		AddTriangle(A, C, D, Color);
	};

	for (int32 Y = 0; Y < Grid.Y; ++Y)
	{
		int32 RunStart = 0;
		FLinearColor RunColor = FLinearColor::Transparent;
		for (int32 X = 0; X <= Grid.X; ++X)
		{
			FLinearColor Color = FLinearColor::Transparent;
			if (X < Grid.X && Explored[Y * Grid.X + X])
			{
				Color = TileColor(Dungeon->GetTileName(FIntPoint(X, Y)));
			}
			if (X == Grid.X || !Color.Equals(RunColor))
			{
				if (RunColor.A > 0.0f)
				{
					AddQuad(FVector2D(RunStart, Y), FVector2D(X, Y + 1), RunColor);
				}
				RunStart = X;
				RunColor = Color;
			}
		}
	}

	const auto AddStairs = [&](const TSet<FIntPoint>& Cells, const FLinearColor& Color)
	{
		for (const FIntPoint& Stairs : Cells)
		{
			if (Stairs.X >= 0 && Stairs.Y >= 0 && Stairs.X < Grid.X && Stairs.Y < Grid.Y && Explored[Stairs.Y * Grid.X + Stairs.X])
			{
				AddQuad(FVector2D(Stairs.X, Stairs.Y), FVector2D(Stairs.X + 1.0, Stairs.Y + 1.0), Color);
			}
		}
	};
	AddStairs(StairsCells, TileColor(TEXT("stairs_up")));
	AddStairs(PitCells, TileColor(TEXT("stairs_down")));

	// Torches as small amber squares on their wall cell.
	for (const FIntPoint& Torch : TorchCells)
	{
		if (Torch.X >= 0 && Torch.Y >= 0 && Torch.X < Grid.X && Torch.Y < Grid.Y && Explored[Torch.Y * Grid.X + Torch.X])
		{
			AddQuad(FVector2D(Torch.X + 0.15, Torch.Y + 0.15), FVector2D(Torch.X + 0.85, Torch.Y + 0.85), TorchColor);
		}
	}

	if (Triangles.Num() > 0)
	{
		FCanvasTriangleItem Map(Triangles, GWhiteTexture);
		Map.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Map);
	}

	// The hero: always shown, pulsing slowly so it is easy to find.
	if (Hero)
	{
		const float Dot = FMath::Max(5.0f * Scale, float(Cell) * 1.2f);
		const FVector2D Pos = ToScreen(HeroCell);
		if (Pos.X >= Left && Pos.X <= Left + Size && Pos.Y >= Top && Pos.Y <= Top + Size)
		{
			const float Pulse = 0.7f + 0.3f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 5.0);
			DrawRect(FLinearColor::Black, Pos.X - Dot * 0.5f - 1.0f, Pos.Y - Dot * 0.5f - 1.0f, Dot + 2.0f, Dot + 2.0f);
			DrawRect(FLinearColor(Pulse, Pulse * 0.95f, Pulse * 0.85f), Pos.X - Dot * 0.5f, Pos.Y - Dot * 0.5f, Dot, Dot);
		}
	}
}
