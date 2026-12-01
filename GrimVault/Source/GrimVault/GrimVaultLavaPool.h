// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultLavaPool.generated.h"

class UAudioComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;

/**
 * Lingering molten lava puddle spilled onto the dungeon floor by FireGolem's Lava Vomit attack.
 * Grows outward, burns the hero on contact (respecting Roll Dodge i-frames and walls/closed doors),
 * then cools down from bright magma to dark basalt crust before fading away.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultLavaPool : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultLavaPool();

	virtual void Tick(float DeltaSeconds) override;

	/** Sets the instigator enemy, radius (uu), light intensity (cd), and grow-in time (s). */
	void Configure(AActor* InInstigator, float InRadius = 115.0f, float InLightIntensity = 16.0f, float InGrowDuration = 0.25f, float InDamageScale = 1.0f);

protected:
	virtual void BeginPlay() override;

private:
	void ApplyPoolDamage();
	void UpdateVisuals();
	bool HasActiveAudio() const;

	UPROPERTY(VisibleAnywhere, Category = "LavaPool")
	TObjectPtr<UDecalComponent> PoolDecal;

	UPROPERTY(VisibleAnywhere, Category = "LavaPool")
	TObjectPtr<UNiagaraComponent> AmbientFX;

	UPROPERTY(VisibleAnywhere, Category = "LavaPool")
	TObjectPtr<UPointLightComponent> PoolLight;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LavaAudio;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PoolDecalMID;

	TSoftObjectPtr<UMaterialInterface> DecalMaterialAsset;
	TSoftObjectPtr<UNiagaraSystem> EmbersSystemAsset;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "30.0"))
	float PoolRadius = 150.0f;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "0.05"))
	float GrowDuration = 0.45f;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "0.1"))
	float ActiveDuration = 3.5f;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "0.1"))
	float CoolDuration = 1.2f;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "0.0"))
	float DamagePerTick = 4.0f;

	/** Multiplier on DamagePerTick, set by the enemy that spilled the pool. */
	float DamageScale = 1.0f;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "0.05"))
	float DamageInterval = 0.35f;

	UPROPERTY(EditAnywhere, Category = "LavaPool", meta = (ClampMin = "0.0"))
	float LightIntensity = 30.0f;

	TWeakObjectPtr<AActor> InstigatorActor;
	float ElapsedTime = 0.0f;
	float DamageTimer = 0.0f;
	float LightNoisePhase = 0.0f;
	bool bCoolingStarted = false;
};
