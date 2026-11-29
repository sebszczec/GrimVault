// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultElementalStrikeWave.generated.h"

class AGrimVaultCharacter;
class AGrimVaultEnemy;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Expanding crescent-shaped lightning shockwave unleashed by Elemental Strike.
 * Sweeps outward from the hero's sword swing, damaging each enemy in the arc once
 * with Lightning damage while respecting walls and closed doors.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultElementalStrikeWave : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultElementalStrikeWave();

	virtual void Tick(float DeltaSeconds) override;

	/** Configures the wave owner, forward direction, pre-crit base damage, radius, arc half-angle (deg), and travel duration. */
	void Configure(AGrimVaultCharacter* InHero, const FVector& InDirection, float InBaseDamage,
		float InMaxRadius = 920.0f, float InHalfAngleDeg = 45.0f, float InDuration = 0.55f);

protected:
	virtual void BeginPlay() override;

private:
	void UpdateVisuals(float Progress, float Opacity);
	void ApplyWaveHits(float PrevRadius, float CurrentRadius);

	UPROPERTY(VisibleAnywhere, Category = "ElementalStrike")
	TObjectPtr<UStaticMeshComponent> WaveMesh;

	UPROPERTY(VisibleAnywhere, Category = "ElementalStrike")
	TObjectPtr<UStaticMeshComponent> FloorWaveMesh;

	UPROPERTY(VisibleAnywhere, Category = "ElementalStrike")
	TObjectPtr<UPointLightComponent> WaveLight;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> ArcComponents;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> SparkComponents;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WaveMID;

	TSoftObjectPtr<UStaticMesh> PlaneMeshAsset;
	TSoftObjectPtr<UMaterialInterface> WaveMaterialAsset;
	TSoftObjectPtr<UNiagaraSystem> WaveArcsAsset;
	TSoftObjectPtr<UNiagaraSystem> WaveSparksAsset;
	TSoftObjectPtr<UNiagaraSystem> WaveImpactAsset;
	TSoftObjectPtr<UNiagaraSystem> FallbackLightningAsset;
	TSoftObjectPtr<UNiagaraSystem> FallbackSparksAsset;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> ResolvedImpactSystem;

	TWeakObjectPtr<AGrimVaultCharacter> HeroOwner;
	TSet<TWeakObjectPtr<AGrimVaultEnemy>> HitEnemies;
	TArray<float> RayMaxDistances;

	FVector WaveOrigin = FVector::ZeroVector;
	FVector WaveDirection = FVector::ForwardVector;
	float BaseDamage = 0.0f;
	float StartRadius = 60.0f;
	float MaxRadius = 920.0f;
	float HalfAngleRad = FMath::DegreesToRadians(45.0f);
	float WaveDuration = 0.55f;
	float FadeOutDuration = 0.25f;
	float ElapsedTime = 0.0f;
	float PreviousRadius = 0.0f;
	bool bFadingOut = false;
};
