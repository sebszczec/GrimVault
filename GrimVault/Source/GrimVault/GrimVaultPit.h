// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GrimVaultStairs.h"
#include "GrimVaultPit.generated.h"

class UMaterialParameterCollection;

/**
 * Stairs down, spawned by ADungeonLevelActor on the "stairs_down" tile (mapping "as": "floor" plus "actor").
 * Placed and turned like the up stairs (AGrimVaultStairs, same 520 uu footprint), with SM_Cathedral_StairsDown:
 * a pit between the balustrades whose shaft goes 250 uu below the floor. Its walls take the wall material
 * (slot "Shaft"). The pit has no light of its own, so it stays dark.
 *
 * The floor tiles under the model would cover the shaft's mouth, so the actor writes PitHole (x, y, half x,
 * half y) to MPC_Dungeon and the floor material masks out that rectangle. One pit per level; the last one
 * constructed wins.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultPit : public AGrimVaultStairs
{
	GENERATED_BODY()

public:
	AGrimVaultPit();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

private:
	/** Writes the floor hole for this pit to MPC_Dungeon. */
	void SetFloorHole();

	UPROPERTY(EditAnywhere, Category = "Pit")
	TSoftObjectPtr<UMaterialParameterCollection> Collection;

	/** Centre of the shaft's mouth in the model's space (uu). */
	UPROPERTY(EditAnywhere, Category = "Pit")
	FVector2D HoleCentre = FVector2D(-17.0f, 2.0f);

	/**
	 * Half size of the hole masked out of the floor, in the model's space: the shaft's inside (89 x 112) plus
	 * 5 uu hidden under its rim. Turned with the model, so it stays exact for quarter turns only.
	 */
	UPROPERTY(EditAnywhere, Category = "Pit")
	FVector2D HoleExtent = FVector2D(94.0f, 117.0f);
};
