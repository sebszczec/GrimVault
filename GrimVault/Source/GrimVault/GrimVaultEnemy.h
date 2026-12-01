// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GrimVaultStatsComponent.h"
#include "GrimVaultEnemy.generated.h"

class ADungeonLevelActor;
class UAnimMontage;
class UAnimSequence;
class UGrimVaultEnemyAIComponent;

/**
 * Shared base class for all GrimVault enemies.
 * Owns stats, shared UGrimVaultEnemyAIComponent intelligence, UGrimVaultEnemyAnimInstance setup,
 * dynamic attack montage lifecycle, damage intake, and death cleanup.
 */
UCLASS(Abstract)
class GRIMVAULT_API AGrimVaultEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	AGrimVaultEnemy();

	/** Initializes spawn home transform and dungeon grid reference for AI navigation. */
	void InitializeAtSpawn(const FVector& SpawnLocation, const FRotator& SpawnRotation, const ADungeonLevelActor* Dungeon);

	/** Turns toward Target, stops movement, and plays AttackAnim as a dynamic montage. */
	virtual void StartAttack(AActor* Target);

	/** Applies damage, provokes AI if still alive, and triggers Die() at 0 HP. bCrit and DamageType style the damage number. */
	virtual void ApplyDamage(float Amount, AActor* InstigatorActor = nullptr, bool bCrit = false,
		EGrimVaultDamageType DamageType = EGrimVaultDamageType::Physical);

	/** Plays DeathAnim, disables movement & capsule collision, and stops AI. */
	virtual void Die();

	/** Scales max health (and refills it) and the damage this enemy deals; used to tune an enemy to a level's difficulty. */
	void ApplyDifficulty(float HealthScale, float InDamageScale);
	float GetDamageScale() const { return DamageScale; }

	bool IsDead() const { return bDead; }
	bool IsAttacking() const { return bAttacking; }
	/** Angular turn rate (deg/s) while in Attacking state; <= 0 locks rotation. */
	virtual float GetAttackTurnRate() const { return 540.0f; }
	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	float GetHealthPercent() const { return MaxHealth > 0.0f ? FMath::Clamp(Health / MaxHealth, 0.0f, 1.0f) : 0.0f; }
	const FText& GetDisplayName() const { return DisplayName; }
	/** Scales the hero's Armor reduction: Armor / (Armor + 50 + 15 * EnemyLevel). */
	int32 GetEnemyLevel() const { return EnemyLevel; }
	float GetExperienceMultiplier() const { return ExperienceMultiplier; }
	double GetLastDamagedTime() const { return LastDamagedTime; }
	float GetWalkSpeed() const { return WalkSpeed; }
	float GetChaseSpeed() const { return ChaseSpeed; }
	UGrimVaultEnemyAIComponent* GetAIComponent() const { return AIComponent; }

	/** Hooks invoked by UGrimVaultEnemyAIComponent on aggro transitions and locomotion steps. */
	virtual void OnAggro(const AActor* Target) {}
	virtual void OnFootstep() {}

protected:
	virtual void BeginPlay() override;
	/** Hook for subclasses (e.g. fading lights or effects on death). */
	virtual void OnDied() {}
	/** Hooks for subclasses driving custom attack VFX/damage synced to AttackAnim. */
	virtual void OnAttackStarted(AActor* Target) {}
	virtual void OnAttackEnded(bool bInterrupted) {}

	/** Normalized 0..1 progress of ActiveAttackMontage, or -1 if not attacking. */
	float GetActiveAttackProgress() const;
	AActor* GetActiveAttackTarget() const { return ActiveAttackTarget.Get(); }

	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UGrimVaultEnemyAIComponent> AIComponent;

	UPROPERTY(EditAnywhere, Category = "Enemy")
	FText DisplayName = FText::FromString(TEXT("Enemy"));

	UPROPERTY(EditAnywhere, Category = "Enemy", meta = (ClampMin = "1"))
	int32 EnemyLevel = 1;

	/** Scales the experience of a kill on top of EnemyLevel: 1 normal, higher for elites and bosses or harder difficulties. */
	UPROPERTY(EditAnywhere, Category = "Enemy", meta = (ClampMin = "0.0"))
	float ExperienceMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.0f;

	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	float Health = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy", meta = (ClampMin = "1.0"))
	float WalkSpeed = 280.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy", meta = (ClampMin = "1.0"))
	float ChaseSpeed = 520.0f;

	/** Unscaled locomotion clip speeds (world speed divided by mesh scale). */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "1.0"))
	float AnimWalkSpeed = 120.0f;

	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "1.0"))
	float AnimRunSpeed = 220.0f;

	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "0.1"))
	float AttackPlayRate = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Animation")
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY(EditAnywhere, Category = "Animation")
	TObjectPtr<UAnimSequence> WalkAnim;

	UPROPERTY(EditAnywhere, Category = "Animation")
	TObjectPtr<UAnimSequence> RunAnim;

	UPROPERTY(EditAnywhere, Category = "Animation")
	TObjectPtr<UAnimSequence> AttackAnim;

	UPROPERTY(EditAnywhere, Category = "Animation")
	TObjectPtr<UAnimSequence> DeathAnim;

private:
	UFUNCTION()
	void OnAttackMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveAttackMontage;

	TWeakObjectPtr<AActor> ActiveAttackTarget;

	float DamageScale = 1.0f;
	bool bDead = false;
	bool bAttacking = false;
	double LastDamagedTime = -1000.0;
};
