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
 * Moving backwards plays the same cycle in reverse; moving sideways blends in the strafe clips.
 */
struct FGrimVaultLocomotionNode : public FAnimNode_Base
{
	const UAnimSequence* Idle = nullptr;
	const UAnimSequence* Walk = nullptr;
	const UAnimSequence* Run = nullptr;
	const UAnimSequence* StrafeLeft = nullptr;
	const UAnimSequence* StrafeRight = nullptr;
	const UAnimSequence* StrafeForward = nullptr;
	const UAnimSequence* StrafeBackward = nullptr;
	/** Ground speeds (uu/s) at which the walk and run clips play at rate 1. */
	float WalkSpeed = 135.0f;
	float RunSpeed = 405.0f;
	/** Ground speeds (uu/s) at which the left and right strafe clips play at rate 1. */
	float StrafeLeftSpeed = 120.0f;
	float StrafeRightSpeed = 100.0f;
	float StrafeForwardSpeed = 110.0f;
	float StrafeBackwardSpeed = 110.0f;
	/** Soft-compressed maximum play rates so high equipment speed bonuses keep scaling smoothly. */
	float MaxLocomotionPlayRate = 2.5f;
	float MaxStrafePlayRate = 2.65f;
	/** Current ground speed, set every frame by the proxy. */
	float Speed = 0.0f;
	/** Moving away from where the hero faces: the walk/run cycle plays in reverse. Set every frame by the proxy. */
	bool bBackward = false;
	/** Share of the motion that is sideways relative to the facing: -1 = straight left, 1 = straight right. */
	float Side = 0.0f;
	/** Share of the motion along the facing: 1 = straight ahead, -1 = straight back. */
	float Forward = 0.0f;
	/** The hero aims freely (gamepad right stick): all four strafe clips are blended by direction instead of walk/run. */
	bool bDirectional = false;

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
	/** Positions in the left and right strafe cycles, 0..1. */
	double StrafeLeftPhase = 0.0;
	double StrafeRightPhase = 0.0;
	/** Independent weights allow smooth crossfades on Left <-> Right reversals without popping. */
	float StrafeLeftWeight = 0.0f;
	float StrafeRightWeight = 0.0f;
	/** Directional mode: phases of the forward/backward clips (left and right share the phases above), weights of all four, and the blend from walk/run. */
	double StrafeForwardPhase = 0.0;
	double StrafeBackwardPhase = 0.0;
	float DirLeftWeight = 0.0f;
	float DirRightWeight = 0.0f;
	float DirForwardWeight = 0.0f;
	float DirBackwardWeight = 0.0f;
	float DirectionalAlpha = 0.0f;
};

/** Post-processes the final pose in component space to keep pelvis XY centered for idle/locomotion/dodge while allowing natural sway during attacks. */
struct FGrimVaultPelvisLockNode : public FAnimNode_Base
{
	FPoseLink Source;
	bool bAllowSway = false;
	bool bSnapLock = false;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	FCompactPoseBoneIndex PelvisBoneIndex = FCompactPoseBoneIndex(INDEX_NONE);
	float LockAlpha = 1.0f;
};

/**
 * Blends smoothly from the active pose into a non-looping death clip
 * and holds the final frame once finished; resets cleanly if revived.
 */
struct FGrimVaultDeathNode : public FAnimNode_Base
{
	FPoseLink Source;
	const UAnimSequence* DeadAnim = nullptr;
	bool bDead = false;
	float BlendTime = 0.15f;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	double DeadTime = 0.0;
	float DeathAlpha = 0.0f;
};

/** The hero's anim graph, built in code: locomotion -> default slot (attacks/dodge) -> pelvis XY center -> death blend -> output. */
struct FGrimVaultHeroAnimProxy : public FAnimInstanceProxy
{
	explicit FGrimVaultHeroAnimProxy(UAnimInstance* InAnimInstance);

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &DeathNode; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

private:
	FGrimVaultDeathNode DeathNode;
	FGrimVaultPelvisLockNode PelvisLock;
	FAnimNode_Slot Slot;
	FGrimVaultLocomotionNode Locomotion;
};

/**
 * The hero's animation, with no Animation Blueprint: the graph lives in FGrimVaultHeroAnimProxy.
 * Attacks and dodges play as dynamic montages in the default slot (UAnimInstance::PlaySlotAnimationAsDynamicMontage).
 */
UCLASS(Transient)
class GRIMVAULT_API UGrimVaultHeroAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UGrimVaultHeroAnimInstance();

	void SetDead(bool bInDead) { bDead = bInDead; }
	bool IsDead() const { return bDead; }

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Idle;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Walk;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Run;

	/** Moving sideways relative to the facing: blended in by how sideways the motion is. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> StrafeLeft;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> StrafeRight;

	/** Walking ahead / back while aiming freely (gamepad right stick); same "Cautious Crouch Walk" family as the side clips. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> StrafeForward;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> StrafeBackward;

	UPROPERTY(EditAnywhere, Category = "Death")
	TObjectPtr<UAnimSequence> Dead;

	UPROPERTY(Transient)
	bool bDead = false;

	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float StrafeForwardSpeed = 110.0f;

	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float StrafeBackwardSpeed = 110.0f;

	/** Ground speeds (uu/s) the left and right strafe clips were made for; they play faster or slower to match. */
	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float StrafeLeftSpeed = 120.0f;

	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float StrafeRightSpeed = 100.0f;

	/** Ground speed (uu/s) the walk clip was made for; it plays faster or slower to match. */
	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float WalkSpeed = 135.0f;

	/** Ground speed (uu/s) the run clip was made for. */
	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float RunSpeed = 405.0f;

	/** Soft-compressed play-rate caps so equipment speed bonuses stay smooth instead of hitting a low ceiling. */
	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float MaxLocomotionPlayRate = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (ClampMin = "1.0"))
	float MaxStrafePlayRate = 2.65f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
