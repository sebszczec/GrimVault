// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultFireGolem.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class USceneComponent;

/**
 * Molten Stone Guardian (FireGolem) enemy built on the shared AGrimVaultEnemy / UGrimVaultEnemyAIComponent framework.
 * Waits in Idle at monster_pack spawns, chases the player using DungeonPathfinder, attacks with a Lava Vomit
 * stream + floor lava puddle synced to Zombie_Scream at 4.5 m (450 uu), gives up chase and walks back home on leash,
 * and holds its Dead pose while fading its glow.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultFireGolem : public AGrimVaultEnemy
{
	GENERATED_BODY()

public:
	AGrimVaultFireGolem();

	virtual void Tick(float DeltaSeconds) override;
	virtual float GetAttackTurnRate() const override;
	virtual void OnAggro(const AActor* Target) override;
	virtual void OnFootstep() override;

protected:
	virtual void BeginPlay() override;
	virtual void OnDied() override;
	virtual void OnAttackStarted(AActor* Target) override;
	virtual void OnAttackEnded(bool bInterrupted) override;

private:
	void UpdateLavaOriginTransform();
	void StartLavaStream();
	void StopLavaStream();
	void PlayRoar(float Volume, float MinSelfInterval, float MinGlobalInterval);
	void ApplyLavaStreamDamage(float EffectiveReach);
	bool TrySpawnLavaTrailSegment();

	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> GlowLight;

	/** Tracks the mouth/headfront socket position with leveled actor yaw for clean stream emission. */
	UPROPERTY(VisibleAnywhere, Category = "Combat|LavaVomit")
	TObjectPtr<USceneComponent> LavaVomitOrigin;

	UPROPERTY(VisibleAnywhere, Category = "Combat|LavaVomit")
	TObjectPtr<UNiagaraComponent> LavaCoreFX;

	UPROPERTY(VisibleAnywhere, Category = "Combat|LavaVomit")
	TObjectPtr<UNiagaraComponent> LavaDropletsFX;

	UPROPERTY(VisibleAnywhere, Category = "Combat|LavaVomit")
	TObjectPtr<UNiagaraComponent> LavaSmokeFX;

	UPROPERTY(VisibleAnywhere, Category = "Combat|LavaVomit")
	TObjectPtr<UPointLightComponent> VomitLight;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LavaVomitAudio;

	TSoftObjectPtr<UNiagaraSystem> LavaCoreSystem;
	TSoftObjectPtr<UNiagaraSystem> LavaDropletsSystem;
	TSoftObjectPtr<UNiagaraSystem> LavaSmokeSystem;

	/** Normalized progress (0..1) of Zombie_Scream when lava vomit starts and stops. */
	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VomitStartFraction = 0.33f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VomitEndFraction = 0.68f;

	/** Maximum forward reach (center-to-center, in uu) of the lava stream cone. */
	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "100.0"))
	float VomitStreamReach = 540.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "5.0", ClampMax = "90.0"))
	float VomitConeHalfAngle = 24.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "5.0", ClampMax = "90.0"))
	float VomitCloseConeHalfAngle = 45.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "50.0"))
	float VomitCloseRange = 160.0f;

	/** Damage per tick (5 ticks over ~0.98 s = max 25 HP from a full stream hit). */
	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0"))
	float VomitDamagePerTick = 5.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.05"))
	float VomitDamageInterval = 0.20f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0"))
	float WindupTurnRate = 360.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0"))
	float VomitTurnRate = 50.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0"))
	float RecoveryTurnRate = 90.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit")
	bool bSpawnLavaPool = true;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LavaTrailStartFraction = 0.36f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "40.0"))
	float LavaPoolRadius = 115.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "80.0"))
	float LavaPoolDistance = 300.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "80.0"))
	float LavaPoolMinDistance = 190.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "100.0"))
	float LavaPoolMaxDistance = 370.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "10.0"))
	float LavaTrailMinSpacing = 70.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.02"))
	float LavaTrailMinInterval = 0.09f;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "1"))
	int32 LavaTrailMaxSegments = 6;

	UPROPERTY(EditAnywhere, Category = "Combat|LavaVomit", meta = (ClampMin = "0.0"))
	float LavaTrailLightIntensity = 16.0f;

	float GlowFadeSpeed = 30.0f;
	float LavaDamageTimer = 0.0f;
	float LavaTrailTimer = 0.0f;
	float VomitLightTime = 0.0f;
	int32 LavaTrailSpawnedCount = 0;
	FVector LastLavaPoolLocation = FVector::ZeroVector;
	double LastRoarTime = -1000.0;
	bool bLavaStreamActive = false;
};
