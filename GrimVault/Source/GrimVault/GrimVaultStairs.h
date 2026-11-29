// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultStairs.generated.h"

class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Stairs up, spawned by ADungeonLevelActor on the "stairs_up" tile (mapping "as": "floor" plus "actor"),
 * so the loader lays the floor and this actor adds the model. Its origin is the cell centre at floor height,
 * and the loader turns its X axis to the first walkable side (+X, -X, +Y, -Y). The model is turned MeshYaw
 * from that axis, so the bottom step faces GetFootDirection().
 *
 * The model covers its cell and the ones around it (box collision), so the pathfinder blocks the cells inside
 * GetFootprint() and the game mode starts the player on the first cell past it that the bottom step faces.
 * SM_Cathedral_StairsUp is built by ue_build_prop.py.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultStairs : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultStairs();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Direction the bottom step faces, in world space. */
	FVector GetFootDirection() const;

	/** World box the model covers (from the mesh bounds); the pathfinder blocks the cells inside it. */
	FBox GetFootprint() const;

protected:
	/** Pivot at the base centre on the floor, bottom step towards +X. */
	UPROPERTY(EditAnywhere, Category = "Stairs")
	TSoftObjectPtr<UStaticMesh> StairsMesh;

	/** Turns the model against the actor's X axis; -90 is a quarter turn counter-clockwise seen from above. */
	UPROPERTY(EditAnywhere, Category = "Stairs")
	float MeshYaw = -90.0f;

	/** Faint cold light drifting down from the surface at the top of the flight (disabled on StairsDown). */
	UPROPERTY(EditAnywhere, Category = "Stairs")
	FLinearColor SurfaceLightColor = FLinearColor(0.55f, 0.72f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Stairs", meta = (ClampMin = "0.0"))
	float SurfaceLightIntensity = 18.0f;

	UPROPERTY(EditAnywhere, Category = "Stairs", meta = (ClampMin = "1.0"))
	float SurfaceLightRadius = 620.0f;

	/** Offset in Mesh local space (stairs climb towards -X). */
	UPROPERTY(EditAnywhere, Category = "Stairs")
	FVector SurfaceLightOffset = FVector(-180.0f, 0.0f, 430.0f);

	UPROPERTY(VisibleAnywhere, Category = "Stairs")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Stairs")
	TObjectPtr<UPointLightComponent> SurfaceLight;
};
