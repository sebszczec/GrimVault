// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GrimVaultStairs.h"
#include "GrimVaultPit.generated.h"

class UAudioComponent;
class UMaterialParameterCollection;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;

/**
 * Stairs down, spawned by ADungeonLevelActor on the "stairs_down" tile (mapping "as": "floor" plus "actor").
 * Placed and turned like the up stairs (AGrimVaultStairs, same 520 uu footprint), with SM_Cathedral_StairsDown:
 * a pit between the balustrades whose shaft goes 250 uu below the floor. Its walls take the wall material
 * (slot "Shaft"). Two slowly pulsing Hellfire Ember lights (a shadowed shaft glow and a subtle rim accent)
 * plus rising embers mark it as the level's focal point.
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
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Writes the floor hole for this pit to MPC_Dungeon. */
	void SetFloorHole();

	UPROPERTY(EditAnywhere, Category = "Pit")
	TSoftObjectPtr<UMaterialParameterCollection> Collection;

	UPROPERTY(EditAnywhere, Category = "Pit")
	TSoftObjectPtr<UNiagaraSystem> EmbersSystem;

	/** Centre of the shaft's mouth in the model's space (uu). */
	UPROPERTY(EditAnywhere, Category = "Pit")
	FVector2D HoleCentre = FVector2D(-17.0f, 2.0f);

	/**
	 * Half size of the hole masked out of the floor, in the model's space: the shaft's inside (89 x 112) plus
	 * 5 uu hidden under its rim. Turned with the model, so it stays exact for quarter turns only.
	 */
	UPROPERTY(EditAnywhere, Category = "Pit")
	FVector2D HoleExtent = FVector2D(94.0f, 117.0f);

	UPROPERTY(EditAnywhere, Category = "Pit")
	FLinearColor GlowColor = FLinearColor(FColor(0xC0, 0x30, 0x0A));

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float InnerDepth = 150.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float InnerIntensity = 55.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "1.0"))
	float InnerRadius = 520.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float RimHeight = 35.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float RimIntensity = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "1.0"))
	float RimRadius = 460.0f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.1"))
	float PulsePeriod = 3.6f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PulseDepth = 0.30f;

	UPROPERTY(EditAnywhere, Category = "Pit", meta = (ClampMin = "0.0"))
	float EmbersDepth = 90.0f;

	UPROPERTY(EditAnywhere, Category = "Pit")
	FVector EmbersScale = FVector(1.4f, 1.4f, 1.0f);

	UPROPERTY(VisibleAnywhere, Category = "Pit")
	TObjectPtr<UPointLightComponent> InnerLight;

	UPROPERTY(VisibleAnywhere, Category = "Pit")
	TObjectPtr<UPointLightComponent> RimLight;

	UPROPERTY(VisibleAnywhere, Category = "Pit")
	TObjectPtr<UNiagaraComponent> Embers;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> PitAudio;

	float Time = 0.0f;
};
