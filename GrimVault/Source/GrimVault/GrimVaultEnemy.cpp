// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultEnemy.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultEnemyAIComponent.h"
#include "GrimVaultEnemyAnimInstance.h"
#include "GrimVaultGameModeBase.h"
#include "GrimVaultHUD.h"
#include "GrimVaultStatsComponent.h"
#include "Kismet/GameplayStatics.h"

AGrimVaultEnemy::AGrimVaultEnemy()
{
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
	Movement->MaxWalkSpeed = WalkSpeed;
	Movement->bRunPhysicsWithNoController = true;

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetAnimInstanceClass(UGrimVaultEnemyAnimInstance::StaticClass());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetReceivesDecals(false);

	AIComponent = CreateDefaultSubobject<UGrimVaultEnemyAIComponent>(TEXT("EnemyAI"));
}

void AGrimVaultEnemy::BeginPlay()
{
	Super::BeginPlay();

	if (!GetController())
	{
		SpawnDefaultController();
	}

	Health = MaxHealth;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	if (UGrimVaultEnemyAnimInstance* EnemyAnim = Cast<UGrimVaultEnemyAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		EnemyAnim->ConfigureAnimations(IdleAnim, WalkAnim, RunAnim, DeathAnim, AnimWalkSpeed, AnimRunSpeed);
		EnemyAnim->OnMontageBlendingOut.AddDynamic(this, &AGrimVaultEnemy::OnAttackMontageBlendingOut);
	}
}

void AGrimVaultEnemy::InitializeAtSpawn(const FVector& SpawnLocation, const FRotator& SpawnRotation, const ADungeonLevelActor* Dungeon)
{
	if (AIComponent)
	{
		AIComponent->Initialize(Dungeon, SpawnLocation, SpawnRotation);
	}
}

void AGrimVaultEnemy::ApplyDifficulty(float HealthScale, float InDamageScale)
{
	MaxHealth = FMath::Max(1.0f, MaxHealth * HealthScale);
	Health = MaxHealth;
	DamageScale = FMath::Max(0.0f, InDamageScale);
}

void AGrimVaultEnemy::StartAttack(AActor* Target)
{
	if (bDead || bAttacking || !AttackAnim)
	{
		if (!bDead && AIComponent)
		{
			AIComponent->NotifyAttackFinished();
		}
		return;
	}

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!AnimInstance)
	{
		if (AIComponent)
		{
			AIComponent->NotifyAttackFinished();
		}
		return;
	}

	GetCharacterMovement()->StopMovementImmediately();
	if (Target)
	{
		FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
		ToTarget.Z = 0.0;
		if (!ToTarget.IsNearlyZero())
		{
			SetActorRotation(ToTarget.Rotation());
		}
	}

	ActiveAttackMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		AttackAnim, FAnimSlotGroup::DefaultSlotName, 0.15f, 0.2f, AttackPlayRate);
	bAttacking = ActiveAttackMontage != nullptr;
	if (bAttacking)
	{
		ActiveAttackTarget = Target;
		OnAttackStarted(Target);
	}
	else if (AIComponent)
	{
		AIComponent->NotifyAttackFinished();
	}
}

float AGrimVaultEnemy::GetActiveAttackProgress() const
{
	if (!bAttacking || !ActiveAttackMontage)
	{
		return -1.0f;
	}
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const float Length = ActiveAttackMontage->GetPlayLength();
	if (!AnimInstance || Length <= 0.0f)
	{
		return -1.0f;
	}
	return FMath::Clamp(AnimInstance->Montage_GetPosition(ActiveAttackMontage) / Length, 0.0f, 1.0f);
}

void AGrimVaultEnemy::OnAttackMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage == ActiveAttackMontage)
	{
		bAttacking = false;
		ActiveAttackMontage = nullptr;
		ActiveAttackTarget.Reset();
		OnAttackEnded(bInterrupted);
		if (!bDead && AIComponent)
		{
			AIComponent->NotifyAttackFinished();
		}
	}
}

void AGrimVaultEnemy::ApplyDamage(float Amount, AActor* InstigatorActor, bool bCrit, EGrimVaultDamageType DamageType)
{
	if (bDead || Amount <= 0.0f)
	{
		return;
	}

	Health = FMath::Max(0.0f, Health - Amount);
	if (const UWorld* World = GetWorld())
	{
		LastDamagedTime = World->GetTimeSeconds();
	}
	// Same anchor as the health bar.
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 195.0f;
	EGrimVaultDamageNumber NumberKind = bCrit ? EGrimVaultDamageNumber::EnemyCrit : EGrimVaultDamageNumber::EnemyHit;
	if (DamageType == EGrimVaultDamageType::Lightning)
	{
		NumberKind = bCrit ? EGrimVaultDamageNumber::EnemyLightningCrit : EGrimVaultDamageNumber::EnemyLightning;
	}
	AGrimVaultHUD::AddDamageNumber(this, GetActorLocation() + FVector(0.0, 0.0, HalfHeight + 45.0f), Amount,
		NumberKind, this);
	if (Health <= 0.0f)
	{
		Die();
	}
	else if (AIComponent)
	{
		AIComponent->NotifyDamaged(InstigatorActor);
	}
}

void AGrimVaultEnemy::Die()
{
	if (bDead)
	{
		return;
	}

	const bool bWasAttacking = bAttacking || ActiveAttackMontage != nullptr;
	bDead = true;
	bAttacking = false;
	ActiveAttackTarget.Reset();
	UE_LOG(LogTemp, Log, TEXT("%s died (Life reached 0)"), *DisplayName.ToString());

	// The hero collects the experience of every kill (single player).
	if (const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		if (UGrimVaultStatsComponent* HeroStats = Hero->GetStats())
		{
			const int32 Experience = UGrimVaultStatsComponent::ComputeKillExperience(EnemyLevel, ExperienceMultiplier, HeroStats->GetLevel());
			UE_LOG(LogTemp, Log, TEXT("%s gave %d experience"), *DisplayName.ToString(), Experience);
			HeroStats->AddExperience(Experience);
		}
	}

	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		if (ActiveAttackMontage)
		{
			AnimInstance->Montage_Stop(0.15f, ActiveAttackMontage);
			ActiveAttackMontage = nullptr;
		}
		if (UGrimVaultEnemyAnimInstance* EnemyAnim = Cast<UGrimVaultEnemyAnimInstance>(AnimInstance))
		{
			EnemyAnim->SetDead(true);
		}
	}

	if (bWasAttacking)
	{
		OnAttackEnded(true);
	}

	// Disable movement before clearing capsule collision so the corpse stays on the floor.
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (AIComponent)
	{
		AIComponent->NotifyDied();
	}

	if (AGrimVaultGameModeBase* GameMode = Cast<AGrimVaultGameModeBase>(UGameplayStatics::GetGameMode(this)))
	{
		GameMode->TrySpawnOrbDrop(GetActorLocation());
	}

	OnDied();
}
