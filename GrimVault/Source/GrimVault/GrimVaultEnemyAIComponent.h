// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrimVaultEnemyAIComponent.generated.h"

class ADungeonLevelActor;
class AGrimVaultCharacter;
class AGrimVaultEnemy;

UENUM(BlueprintType)
enum class EGrimVaultEnemyState : uint8
{
	Idle,
	Chasing,
	Attacking,
	Returning,
	Dead
};

/**
 * Tunable perception, chase, leash, and attack parameters shared by all enemies.
 */
USTRUCT(BlueprintType)
struct GRIMVAULT_API FGrimVaultEnemyAIConfig
{
	GENERATED_BODY()

	/** Sight detection range in Unreal units (1400 uu = 14 m / 7 tiles). */
	UPROPERTY(EditAnywhere, Category = "Perception", meta = (ClampMin = "50.0"))
	float AggroRadius = 1400.0f;

	/** Close-range awareness around corners when no wall or closed door blocks the path. */
	UPROPERTY(EditAnywhere, Category = "Perception", meta = (ClampMin = "0.0"))
	float ProximityAggroRadius = 350.0f;

	/** Close-range awareness radius maintained during an active chase even if a pillar/corner briefly breaks LOS. */
	UPROPERTY(EditAnywhere, Category = "Perception", meta = (ClampMin = "0.0"))
	float CloseChaseRadius = 600.0f;

	/** Distance from player at which an active chase is abandoned (hysteresis above AggroRadius). */
	UPROPERTY(EditAnywhere, Category = "Leash", meta = (ClampMin = "100.0"))
	float LoseAggroRadius = 2200.0f;

	/** Soft home leash: triggers return if enemy is beyond this from HomeLocation AND target is disengaging or out of sight. */
	UPROPERTY(EditAnywhere, Category = "Leash", meta = (ClampMin = "100.0"))
	float MaxLeashDistance = 3600.0f;

	/** Absolute maximum distance from HomeLocation before always forcing a hard return home. */
	UPROPERTY(EditAnywhere, Category = "Leash", meta = (ClampMin = "100.0"))
	float HardLeashDistance = 5200.0f;

	/** Seconds spent pursuing last known location after losing line of sight before giving up. */
	UPROPERTY(EditAnywhere, Category = "Leash", meta = (ClampMin = "0.1"))
	float LoseSightDuration = 4.0f;

	/** Distance from target (center-to-center) at which the enemy triggers its attack (default 280 uu = 2.8 m). */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "50.0"))
	float AttackRange = 280.0f;

	/** Cooldown between attacks in seconds. */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0"))
	float AttackCooldown = 1.0f;

	/** Grace period after entering Returning before the enemy can re-aggro via normal sight (unless hard-leashed). */
	UPROPERTY(EditAnywhere, Category = "Leash", meta = (ClampMin = "0.0"))
	float ReturnReaggroGrace = 0.75f;

	/** Interval between A* path recomputations while chasing or returning. */
	UPROPERTY(EditAnywhere, Category = "Navigation", meta = (ClampMin = "0.05"))
	float RepathInterval = 0.3f;

	/** Interval between perception and line-of-sight checks. */
	UPROPERTY(EditAnywhere, Category = "Perception", meta = (ClampMin = "0.05"))
	float PerceptionInterval = 0.15f;

	/** Distance at which path waypoints and home location count as reached. */
	UPROPERTY(EditAnywhere, Category = "Navigation", meta = (ClampMin = "10.0"))
	float ArriveDistance = 60.0f;

	/** Soft separation radius between living enemies so they do not stack in doorways. */
	UPROPERTY(EditAnywhere, Category = "Navigation", meta = (ClampMin = "0.0"))
	float SeparationRadius = 200.0f;

	/** Blend weight applied to separation steering. */
	UPROPERTY(EditAnywhere, Category = "Navigation", meta = (ClampMin = "0.0"))
	float SeparationWeight = 0.6f;

	/** Vertical offset above actor origin for line-of-sight traces (safely below 400 uu door lintels). */
	UPROPERTY(EditAnywhere, Category = "Perception")
	float EyeHeightOffset = 60.0f;

	/** If true, enemies walk back to HomeLocation when giving up a chase; otherwise they stop in place. */
	UPROPERTY(EditAnywhere, Category = "Leash")
	bool bReturnToHome = true;
};

/**
 * Shared finite-state-machine AI component for GrimVault enemies:
 * Idle -> Chasing (via DungeonPathfinder + closed-door-aware LOS) -> Attacking -> Returning (Leash) -> Idle.
 */
UCLASS(ClassGroup = (AI), meta = (BlueprintSpawnableComponent))
class GRIMVAULT_API UGrimVaultEnemyAIComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrimVaultEnemyAIComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Binds this AI to the current dungeon grid and its spawn home transform. */
	void Initialize(const ADungeonLevelActor* InDungeon, const FVector& InHomeLocation, const FRotator& InHomeRotation);

	/** Immediately provokes the enemy when hit (unless dead or hard-leashed). */
	void NotifyDamaged(AActor* InstigatorActor);

	/** Called by AGrimVaultEnemy when its attack montage finishes blending out. */
	void NotifyAttackFinished();

	/** Stops AI processing permanently when the enemy dies. */
	void NotifyDied();

	EGrimVaultEnemyState GetState() const { return State; }
	FVector GetHomeLocation() const { return HomeLocation; }

	static void SetDebugDrawEnabled(bool bEnabled);
	static bool IsDebugDrawEnabled();

	UPROPERTY(EditAnywhere, Category = "AI")
	FGrimVaultEnemyAIConfig Config;

private:
	void EnterState(EGrimVaultEnemyState NewState);
	void TickIdle(float DeltaTime);
	void TickChasing(float DeltaTime);
	void TickAttacking(float DeltaTime);
	void TickReturning(float DeltaTime);

	const AGrimVaultCharacter* FindPlayerTarget() const;
	bool CanDetectPlayer(const AGrimVaultCharacter* Player) const;
	bool HasCloseAwareness(const AGrimVaultCharacter* Target, float MaxRadius) const;
	bool HasLineOfSight(const AActor* Target) const;
	bool IsBlockedByClosedDoor(const FVector& Start, const FVector& End) const;

	void StartChasing(const AGrimVaultCharacter* Target);
	void StartReturning(bool bInHardLeash, const TCHAR* Reason = TEXT(""));
	void MoveToward(const FVector& Destination, float DeltaTime, bool bUsePathfinder);
	void UpdatePath(const FVector& Destination);
	void FaceLocation(const FVector& TargetLocation, float DeltaTime, float TurnRate = 540.0f) const;
	void DrawDebugInfo() const;

	TWeakObjectPtr<const ADungeonLevelActor> Dungeon;
	TWeakObjectPtr<const AGrimVaultCharacter> CurrentTarget;

	EGrimVaultEnemyState State = EGrimVaultEnemyState::Idle;
	FVector HomeLocation = FVector::ZeroVector;
	FRotator HomeRotation = FRotator::ZeroRotator;
	FVector LastKnownTargetLocation = FVector::ZeroVector;
	FVector LastPathGoal = FVector::ZeroVector;
	FString LastGiveUpReason;

	TArray<FVector> Path;
	int32 PathIndex = 0;

	bool bInitialized = false;
	bool bHasLOS = false;
	bool bTargetAware = false;
	bool bHardLeash = false;

	float PerceptionTimer = 0.0f;
	float RepathTimer = 0.0f;
	float TimeSinceLastSeen = 0.0f;
	float TimeAtLastKnown = 0.0f;
	float AttackCooldownRemaining = 0.0f;
	float TimeInReturning = 0.0f;
	float FootstepDistance = 0.0f;
};
