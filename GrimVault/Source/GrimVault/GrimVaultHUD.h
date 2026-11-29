// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GrimVaultHUD.generated.h"

class ADungeonLevelActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;

/**
 * Canvas HUD, no widget assets: FPS counter (top-left), explored minimap (top-right),
 * and a demonic Diablo-style bottom action dock (Health orb on the left with always-on HP readout,
 * LMB Sword Attack slot, 5 empty skill slots 1-5 in the centre, RMB Roll Dodge slot,
 * and Mana orb on the right with always-on Mana readout).
 */
UCLASS()
class GRIMVAULT_API AGrimVaultHUD : public AHUD
{
	GENERATED_BODY()

public:
	AGrimVaultHUD();

	virtual void DrawHUD() override;

protected:
	virtual void BeginPlay() override;

private:
	struct FActionBarLayout
	{
		float Scale = 1.0f;
		float OrbSize = 0.0f;
		float FrameSize = 0.0f;
		float SlotSize = 0.0f;
		float SlotGap = 0.0f;
		float MouseSlotSize = 0.0f;
		float BarWidth = 0.0f;
		float BarHeight = 0.0f;
		FVector2D BarPos = FVector2D::ZeroVector;
		FVector2D SlotsOrigin = FVector2D::ZeroVector;
		FVector2D LeftMouseSlotPos = FVector2D::ZeroVector;
		FVector2D RightMouseSlotPos = FVector2D::ZeroVector;
		FVector2D HealthCenter = FVector2D::ZeroVector;
		FVector2D ManaCenter = FVector2D::ZeroVector;
		FVector2D LeftChainPos = FVector2D::ZeroVector;
		FVector2D LeftChainSize = FVector2D::ZeroVector;
		FVector2D RightChainPos = FVector2D::ZeroVector;
		FVector2D RightChainSize = FVector2D::ZeroVector;
	};

	FActionBarLayout ComputeActionBarLayout(float ViewportW, float ViewportH) const;
	void DrawEnemyHealthBars(float Scale);
	void DrawDeathOverlay(float Scale);
	void DrawFps(float Scale);
	void DrawMinimap(float Scale);
	void DrawActionBar(float Scale);
	/** Thin experience strip along the bottom edge under the action bar, its hover tooltip and the "LEVEL UP!" banner. */
	void DrawExperienceBar(float Scale);
	void DrawMouseSlot(const FVector2D& Pos, float Size, float Scale, UTexture2D* Icon,
		const FString& FallbackText, const FString& KeyLabel, bool bActive, float CooldownFrac);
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

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> HealthOrbMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ManaOrbMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HealthOrbMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ManaOrbMID;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> HealthOrbFrameTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ManaOrbFrameTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SkillBarFrameTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SkillSlotEmptyTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SkillSwordAttackTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SkillRollDodgeTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> OrbGlassOverlayTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DockChainTex;

	TWeakObjectPtr<ADungeonLevelActor> CachedDungeon;
	/** Dungeon build version the explored cells belong to. */
	int32 MapVersion = -1;
	/** 1 for each explored cell, row-major. */
	TArray<uint8> Explored;
	TSet<FIntPoint> TorchCells;
	TSet<FIntPoint> StairsCells;
	TSet<FIntPoint> PitCells;

	/** Smooth trailing drain indicators for HP and Mana orbs (0..1). */
	float HealthTrail = 1.0f;
	float ManaTrail = 1.0f;

	/** FPS shown, refreshed a few times a second from the frames counted since the last refresh. */
	float ShownFps = 0.0f;
	int32 FpsFrames = 0;
	double FpsTime = 0.0;
};
