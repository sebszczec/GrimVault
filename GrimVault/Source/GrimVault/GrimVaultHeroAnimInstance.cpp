// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultHeroAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void SamplePose(const UAnimSequence* Sequence, double Time, FPoseContext& Pose)
	{
		FAnimationPoseData PoseData(Pose);
		Sequence->GetAnimationPose(PoseData, FAnimExtractContext(Time, false, {}, true));
	}
}

void FGrimVaultLocomotionNode::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	if (!Idle || !Walk || !Run)
	{
		return;
	}
	const float DeltaTime = Context.GetDeltaTime();
	IdleTime = FMath::Fmod(IdleTime + DeltaTime, static_cast<double>(Idle->GetPlayLength()));

	// Gait 0 = standing, 1 = walking at WalkSpeed, 2 = running at RunSpeed or faster.
	const float Gait = Speed <= WalkSpeed
		? Speed / WalkSpeed
		: 1.0f + FMath::Min((Speed - WalkSpeed) / (RunSpeed - WalkSpeed), 1.0f);
	MoveWeight = FMath::Clamp(Gait, 0.0f, 1.0f);
	RunAlpha = FMath::Clamp(Gait - 1.0f, 0.0f, 1.0f);

	const float CycleLength = FMath::Lerp(Walk->GetPlayLength(), Run->GetPlayLength(), RunAlpha);
	const float NaturalSpeed = FMath::Lerp(WalkSpeed, RunSpeed, RunAlpha);
	// Beyond twice the clip's own speed the feet slide anyway; a faster cycle would only look frantic.
	const float PlayRate = FMath::Clamp(Speed / NaturalSpeed, 0.5f, 2.0f);
	Phase = FMath::Frac(Phase + DeltaTime * PlayRate / CycleLength);
}

void FGrimVaultLocomotionNode::Evaluate_AnyThread(FPoseContext& Output)
{
	if (!Idle || !Walk || !Run)
	{
		Output.ResetToRefPose();
		return;
	}
	if (MoveWeight <= 0.0f)
	{
		SamplePose(Idle, IdleTime, Output);
		return;
	}

	FAnimationPoseData OutputData(Output);
	SamplePose(Walk, Phase * Walk->GetPlayLength(), Output);
	if (RunAlpha > 0.0f)
	{
		FPoseContext RunPose(Output);
		SamplePose(Run, Phase * Run->GetPlayLength(), RunPose);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(RunPose), 1.0f - RunAlpha);
	}
	if (MoveWeight < 1.0f)
	{
		FPoseContext IdlePose(Output);
		SamplePose(Idle, IdleTime, IdlePose);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(IdlePose), MoveWeight);
	}
}

FGrimVaultHeroAnimProxy::FGrimVaultHeroAnimProxy(UAnimInstance* InAnimInstance)
	: FAnimInstanceProxy(InAnimInstance)
{
	// Linked here, before the base class initializes the root node and registers the slot.
	Slot.SlotName = FAnimSlotGroup::DefaultSlotName;
	Slot.Source.SetLinkNode(&Locomotion);
}

void FGrimVaultHeroAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const UGrimVaultHeroAnimInstance* Hero = CastChecked<UGrimVaultHeroAnimInstance>(InAnimInstance);
	Locomotion.Idle = Hero->Idle;
	Locomotion.Walk = Hero->Walk;
	Locomotion.Run = Hero->Run;
	Locomotion.WalkSpeed = Hero->WalkSpeed;
	Locomotion.RunSpeed = FMath::Max(Hero->RunSpeed, Hero->WalkSpeed + 1.0f);
	// Speed in the clips' own units: a scaled-up body covers more ground per step.
	const APawn* Pawn = InAnimInstance->TryGetPawnOwner();
	const USkeletalMeshComponent* Body = InAnimInstance->GetSkelMeshComponent();
	const float BodyScale = Body ? FMath::Max(Body->GetComponentScale().Z, UE_KINDA_SMALL_NUMBER) : 1.0f;
	Locomotion.Speed = Pawn ? Pawn->GetVelocity().Size2D() / BodyScale : 0.0f;
}

void FGrimVaultHeroAnimProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(&Slot);
	OutNodes.Add(&Locomotion);
}

UGrimVaultHeroAnimInstance::UGrimVaultHeroAnimInstance()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnim(TEXT("/Game/Characters/Knight/SK_KnightArmature_Idle.SK_KnightArmature_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkAnim(TEXT("/Game/Characters/Knight/SK_KnightArmature_Walk.SK_KnightArmature_Walk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAnim(TEXT("/Game/Characters/Knight/SK_KnightArmature_Run.SK_KnightArmature_Run"));
	Idle = IdleAnim.Object;
	Walk = WalkAnim.Object;
	Run = RunAnim.Object;
}

FAnimInstanceProxy* UGrimVaultHeroAnimInstance::CreateAnimInstanceProxy()
{
	return new FGrimVaultHeroAnimProxy(this);
}
