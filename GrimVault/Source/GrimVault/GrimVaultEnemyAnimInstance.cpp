// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultEnemyAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
	void SampleEnemyDeathPose(const UAnimSequence* Sequence, double Time, FPoseContext& Pose)
	{
		FAnimationPoseData PoseData(Pose);
		Sequence->GetAnimationPose(PoseData, FAnimExtractContext(Time, false, {}, false));
	}
}

void FGrimVaultEnemyDeathNode::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FGrimVaultEnemyDeathNode::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
}

void FGrimVaultEnemyDeathNode::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	const float Delta = Context.GetDeltaTime();
	if (!bDead)
	{
		DeadTime = 0.0;
		DeathAlpha = 0.0f;
		Source.Update(Context);
		return;
	}

	DeathAlpha = FMath::Min(1.0f, DeathAlpha + Delta / FMath::Max(BlendTime, 0.01f));
	if (DeadAnim)
	{
		const double MaxDeadTime = FMath::Max(0.0, static_cast<double>(DeadAnim->GetPlayLength()) - 0.001);
		DeadTime = FMath::Min(DeadTime + static_cast<double>(Delta), MaxDeadTime);
	}
	else
	{
		DeadTime = 0.0;
	}
	if (DeathAlpha < 1.0f)
	{
		Source.Update(Context);
	}
}

void FGrimVaultEnemyDeathNode::Evaluate_AnyThread(FPoseContext& Output)
{
	if (!bDead || !DeadAnim)
	{
		Source.Evaluate(Output);
		return;
	}
	if (DeathAlpha >= 1.0f)
	{
		SampleEnemyDeathPose(DeadAnim, DeadTime, Output);
		return;
	}

	Source.Evaluate(Output);
	FAnimationPoseData OutputData(Output);
	FPoseContext DeadPose(Output);
	SampleEnemyDeathPose(DeadAnim, DeadTime, DeadPose);
	FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(DeadPose), 1.0f - DeathAlpha);
}

FGrimVaultEnemyAnimProxy::FGrimVaultEnemyAnimProxy(UAnimInstance* InAnimInstance)
	: FAnimInstanceProxy(InAnimInstance)
{
	Slot.SlotName = FAnimSlotGroup::DefaultSlotName;
	Slot.Source.SetLinkNode(&Locomotion);
	DeathNode.Source.SetLinkNode(&Slot);
}

void FGrimVaultEnemyAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const UGrimVaultEnemyAnimInstance* Enemy = CastChecked<UGrimVaultEnemyAnimInstance>(InAnimInstance);
	Locomotion.Idle = Enemy->Idle;
	Locomotion.Walk = Enemy->Walk;
	Locomotion.Run = Enemy->Run;
	Locomotion.WalkSpeed = Enemy->WalkSpeed;
	Locomotion.RunSpeed = FMath::Max(Enemy->RunSpeed, Enemy->WalkSpeed + 1.0f);

	const APawn* Pawn = InAnimInstance->TryGetPawnOwner();
	const USkeletalMeshComponent* Body = InAnimInstance->GetSkelMeshComponent();
	const float BodyScale = Body ? FMath::Max(Body->GetComponentScale().Z, UE_KINDA_SMALL_NUMBER) : 1.0f;
	Locomotion.Speed = Pawn ? Pawn->GetVelocity().Size2D() / BodyScale : 0.0f;

	DeathNode.DeadAnim = Enemy->Dead;
	DeathNode.bDead = Enemy->bDead;
}

void FGrimVaultEnemyAnimProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(&DeathNode);
	OutNodes.Add(&Slot);
	OutNodes.Add(&Locomotion);
}

void UGrimVaultEnemyAnimInstance::ConfigureAnimations(UAnimSequence* InIdle, UAnimSequence* InWalk, UAnimSequence* InRun,
	UAnimSequence* InDead, float InWalkSpeed, float InRunSpeed)
{
	Idle = InIdle;
	Walk = InWalk;
	Run = InRun;
	Dead = InDead;
	WalkSpeed = FMath::Max(InWalkSpeed, 1.0f);
	RunSpeed = FMath::Max(InRunSpeed, WalkSpeed + 1.0f);
}

FAnimInstanceProxy* UGrimVaultEnemyAnimInstance::CreateAnimInstanceProxy()
{
	return new FGrimVaultEnemyAnimProxy(this);
}
