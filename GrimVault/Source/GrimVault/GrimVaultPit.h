// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultPit.generated.h"

class UMaterialParameterCollection;
class UPointLightComponent;

/**
 * Red glow of the stairs-down pit, spawned by ADungeonLevelActor on the "stairs_down" tile (a mesh entry with
 * "actor"). The loader instances SM_Cathedral_StairsDown, whose slab replaces the floor and whose shaft goes
 * down below it; this actor adds two slowly pulsing Hellfire Ember lights: one deep in the shaft (shadowed,
 * so it lights the steps and walls from below) and a soft one at the mouth that spills red over the rim.
 * Its origin is the cell centre at floor height. The pathfinder treats its cell as blocked.
 *
 * The model (3 m slab) is wider than its cell, so the neighbouring floor tiles would cover the shaft's mouth:
 * the actor writes PitHole (x, y, radius) to MPC_Dungeon, and the floor material masks out that circle.
 * One pit per level; the last one constructed wins.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultPit : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultPit();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Writes the floor hole for this pit to MPC_Dungeon. */
	void SetFloorHole();

	UPROPERTY(EditAnywhere, Category = "Pit")
	TSoftObjectPtr<UMaterialParameterCollection> Collection;

	/** Radius of the hole masked out of the floor: the outside of the shaft's mouth (~134 uu). */
	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float HoleRadius = 135.0f;

	/** Depth of the inner light below the floor, inside the 245 uu shaft. */
	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float InnerDepth = 160.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float InnerIntensity = 60.0f;

	/** Height of the rim light above the floor. */
	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float RimHeight = 30.0f;

	/** Candelas; lower than a torch, so the red stays an accent (art_cathedral.md: 5 % red). */
	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float RimIntensity = 12.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "1.0"))
	float RimRadius = 600.0f;

	UPROPERTY(EditAnywhere, Category = "Pit")
	FLinearColor Color = FLinearColor(FColor(0xC0, 0x30, 0x0A));

	/** Seconds per slow pulse ("demonic sources pulse slowly"). */
	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.1"))
	float PulsePeriod = 3.5f;

	/** Pulse depth as a fraction of the intensities. */
	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Pulse = 0.35f;

	UPROPERTY(VisibleAnywhere, Category = "Pit")
	TObjectPtr<UPointLightComponent> InnerLight;

	UPROPERTY(VisibleAnywhere, Category = "Pit")
	TObjectPtr<UPointLightComponent> RimLight;

	float Time = 0.0f;
};
