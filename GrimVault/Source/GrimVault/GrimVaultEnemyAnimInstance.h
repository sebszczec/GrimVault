// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "AnimNodes/AnimNode_Slot.h"
#include "GrimVaultHeroAnimInstance.h"
#include "GrimVaultEnemyAnimInstance.generated.h"

class UAnimSequence;

using FGrimVaultEnemyDeathNode = FGrimVaultDeathNode;

/**
 * Shared enemy anim graph, built in code without an Animation Blueprint:
 * locomotion (Idle/Walk/Run) -> default slot (attacks) -> death blend -> output.
 */
struct FGrimVaultEnemyAnimProxy : public FAnimInstanceProxy
{
	explicit FGrimVaultEnemyAnimProxy(UAnimInstance* InAnimInstance);

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &DeathNode; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

private:
	FGrimVaultEnemyDeathNode DeathNode;
	FAnimNode_Slot Slot;
	FGrimVaultLocomotionNode Locomotion;
};

/**
 * Shared animation instance for all GrimVault enemies (no AnimBP needed).
 * Attacks play as dynamic montages in DefaultSlot; death holds the last frame of Dead.
 */
UCLASS(Transient)
class GRIMVAULT_API UGrimVaultEnemyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void ConfigureAnimations(UAnimSequence* InIdle, UAnimSequence* InWalk, UAnimSequence* InRun,
		UAnimSequence* InDead, float InWalkSpeed, float InRunSpeed);

	void SetDead(bool bInDead) { bDead = bInDead; }
	bool IsDead() const { return bDead; }

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Idle;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Walk;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Run;

	UPROPERTY(EditAnywhere, Category = "Death")
	TObjectPtr<UAnimSequence> Dead;

	/** Ground speeds (uu/s) in unscaled clip space. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	float WalkSpeed = 120.0f;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	float RunSpeed = 220.0f;

	UPROPERTY(Transient)
	bool bDead = false;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
