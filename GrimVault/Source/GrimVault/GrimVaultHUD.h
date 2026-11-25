// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GrimVaultHUD.generated.h"

class ADungeonLevelActor;

/**
 * Canvas HUD, no widget assets: an FPS counter in the top-left corner and a minimap in the top-right.
 * The minimap shows only the cells the hero has been near (within RevealRadius), like an automap,
 * and starts over whenever the dungeon is rebuilt (R). The whole level is scaled to fit the panel.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawFps(float Scale);
	void DrawMinimap(float Scale);
	/** Resets the explored cells and re-reads the torch cells after a rebuild. */
	void ResetMap(const ADungeonLevelActor& Dungeon);

	/** Cells around the hero that become explored, in cells. */
	UPROPERTY(EditAnywhere, Category = "Minimap", meta = (ClampMin = "1"))
	int32 RevealRadius = 6;

	/** Panel size and screen margin in pixels at 1080p; scaled with the screen height. */
	UPROPERTY(EditAnywhere, Category = "Minimap", meta = (ClampMin = "32.0"))
	float MapSize = 260.0f;

	UPROPERTY(EditAnywhere, Category = "Minimap", meta = (ClampMin = "0.0"))
	float Margin = 16.0f;

	TWeakObjectPtr<ADungeonLevelActor> CachedDungeon;
	/** Dungeon build version the explored cells belong to. */
	int32 MapVersion = -1;
	/** 1 for each explored cell, row-major. */
	TArray<uint8> Explored;
	TSet<FIntPoint> TorchCells;
	TSet<FIntPoint> StairsCells;
	TSet<FIntPoint> PitCells;

	/** FPS shown, refreshed a few times a second from the frames counted since the last refresh. */
	float ShownFps = 0.0f;
	int32 FpsFrames = 0;
	double FpsTime = 0.0;
};
