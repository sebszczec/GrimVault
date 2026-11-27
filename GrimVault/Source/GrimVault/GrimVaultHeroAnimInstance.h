// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "AnimNodes/AnimNode_Slot.h"
#include "GrimVaultHeroAnimInstance.generated.h"

class UAnimSequence;

/**
 * Idle, walk and run chosen by ground speed. Walk and run share one phase, so the feet stay in step
 * while blending between them, and play faster or slower to match the actual speed.
 */
struct FGrimVaultLocomotionNode : public FAnimNode_Base
{
	const UAnimSequence* Idle = nullptr;
	const UAnimSequence* Walk = nullptr;
	const UAnimSequence* Run = nullptr;
	/** Ground speeds (uu/s) at which the walk and run clips play at rate 1. */
	float WalkSpeed = 140.0f;
	float RunSpeed = 300.0f;
	/** Current ground speed, set every frame by the proxy. */
	float Speed = 0.0f;

	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	double IdleTime = 0.0;
	/** Position in the walk/run cycle, 0..1. */
	double Phase = 0.0;
	/** 0 = idle, 1 = moving. */
	float MoveWeight = 0.0f;
	/** 0 = walk, 1 = run. */
	float RunAlpha = 0.0f;
};

/** The hero's anim graph, built in code: locomotion -> default slot (attacks) -> output. */
struct FGrimVaultHeroAnimProxy : public FAnimInstanceProxy
{
	explicit FGrimVaultHeroAnimProxy(UAnimInstance* InAnimInstance);

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &Slot; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

private:
	FAnimNode_Slot Slot;
	FGrimVaultLocomotionNode Locomotion;
};

/**
 * The hero's animation, with no Animation Blueprint: the graph lives in FGrimVaultHeroAnimProxy.
 * Attacks play as dynamic montages in the default slot (UAnimInstance::PlaySlotAnimationAsDynamicMontage).
 */
UCLASS(Transient)
class GRIMVAULT_API UGrimVaultHeroAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UGrimVaultHeroAnimInstance();

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Idle;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Walk;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Run;

	/** Ground speed (uu/s) the walk clip was made for; it plays faster or slower to match. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	float WalkSpeed = 140.0f;

	/** Ground speed (uu/s) the run clip was made for. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	float RunSpeed = 300.0f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
