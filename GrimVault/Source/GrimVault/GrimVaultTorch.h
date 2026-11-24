// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultTorch.generated.h"

class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Fire on a wall, spawned by ADungeonLevelActor on each "torch" tile (mapping "as": "wall" plus "actor").
 * The wall itself is built by the loader; this actor adds the flame, a warm flickering point light,
 * and an empty Bracket mesh slot for the torch model. Its origin is the cell centre at floor height
 * and its X axis points away from the wall, at the floor the torch lights.
 *
 * The flame is two camera-facing cards playing the flipbook in M_TorchFlame, each starting on a
 * different frame so the fire has depth, over a soft M_TorchGlow halo. The flame's brightness follows
 * the light's flicker. Materials are built by .claude/skills/tile-texture/scripts/ue_build_fire.py.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultTorch : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultTorch();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Places the anchor and light, and builds the flame cards, from the properties below. */
	void Layout();

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UMaterialInterface> FlameMaterial;

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UMaterialInterface> GlowMaterial;

	/** Distance from the wall's centre line to the flame: half the wall thickness plus the bracket's reach. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float FlameOut = 45.0f;

	/** Height of the flame's base above the floor; below the 250 uu wall top, so it reads from the high camera. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float FlameHeight = 165.0f;

	/** Size of the main flame card (one flipbook frame); the flame fills about 70% of it. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1.0"))
	float FlameSize = 90.0f;

	/** Flame card emissive multiplier. Above ~2 the flame's colours clip to a white blob. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float FlameBoost = 1.3f;

	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1.0"))
	float GlowSize = 110.0f;

	/** Light sits this far in front of the flame, so the wall behind it is not blown out. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float LightOut = 70.0f;

	/** Average brightness in candelas: 40 cd is about 10 lux at 2 m, twenty times the 0.5 lux sun. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float Intensity = 40.0f;

	/** Short reach, so each torch is a small pool of light and most of the level stays dark. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1.0"))
	float Radius = 650.0f;

	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1000.0", ClampMax = "12000.0"))
	float Temperature = 1700.0f;

	/** Flicker depth as a fraction of Intensity. The flame cards follow it at half depth. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Flicker = 0.25f;

	/** How far the light wanders around its rest point, in uu, so shadows sway. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float Sway = 3.0f;

	/** The flame's base point; the cards and light hang from it. */
	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<USceneComponent> FlameAnchor;

	/** Empty until the torch model exists; set its mesh and place it relative to FlameAnchor. */
	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UStaticMeshComponent> Bracket;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UMaterialBillboardComponent> Flame;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UMaterialBillboardComponent> Glow;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UPointLightComponent> Light;

	/** Per-torch instances (own Phase, shared Brightness), so torches don't burn in step. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FlameInstances;

	/** Random per torch (from its position, so it is stable across rebuilds). */
	float Phase = 0.0f;
	float Time = 0.0f;
	FVector LightRest = FVector::ZeroVector;
};
