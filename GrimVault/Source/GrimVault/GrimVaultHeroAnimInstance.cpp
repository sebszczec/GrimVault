// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultHeroAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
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
	if (!Idle || !Run)
	{
		return;
	}
	const float DeltaTime = Context.GetDeltaTime();
	IdleTime = FMath::Fmod(IdleTime + DeltaTime, static_cast<double>(Idle->GetPlayLength()));

	if (!Walk)
	{
		MoveWeight = FMath::Clamp(Speed / WalkSpeed, 0.0f, 1.0f);
		RunAlpha = 1.0f;
		const float PlayRate = FMath::Clamp(Speed / RunSpeed, 0.5f, 2.0f);
		Phase = FMath::Frac(Phase + DeltaTime * PlayRate / Run->GetPlayLength());
		return;
	}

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
	if (!Idle || !Run)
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
	if (!Walk)
	{
		SamplePose(Run, Phase * Run->GetPlayLength(), Output);
	}
	else
	{
		SamplePose(Walk, Phase * Walk->GetPlayLength(), Output);
		if (RunAlpha > 0.0f)
		{
			FPoseContext RunPose(Output);
			SamplePose(Run, Phase * Run->GetPlayLength(), RunPose);
			FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(RunPose), 1.0f - RunAlpha);
		}
	}
	if (MoveWeight < 1.0f)
	{
		FPoseContext IdlePose(Output);
		SamplePose(Idle, IdleTime, IdlePose);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(IdlePose), MoveWeight);
	}
}

void FGrimVaultPelvisLockNode::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FGrimVaultPelvisLockNode::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	PelvisBoneIndex = FCompactPoseBoneIndex(INDEX_NONE);
	if (Context.AnimInstanceProxy)
	{
		const FBoneContainer& RequiredBones = Context.AnimInstanceProxy->GetRequiredBones();
		int32 MeshIdx = RequiredBones.GetPoseBoneIndexForBoneName(FName(TEXT("pelvis")));
		if (MeshIdx == INDEX_NONE)
		{
			MeshIdx = RequiredBones.GetPoseBoneIndexForBoneName(FName(TEXT("Hips")));
		}
		if (MeshIdx != INDEX_NONE)
		{
			PelvisBoneIndex = RequiredBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIdx));
		}
		else if (RequiredBones.GetCompactPoseNumBones() > 0)
		{
			PelvisBoneIndex = FCompactPoseBoneIndex(0);
		}
	}
}

void FGrimVaultPelvisLockNode::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
}

void FGrimVaultPelvisLockNode::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	if (Output.Pose.GetNumBones() <= 0)
	{
		return;
	}

	const FCompactPoseBoneIndex TargetIdx =
		(PelvisBoneIndex != INDEX_NONE && Output.Pose.IsValidIndex(PelvisBoneIndex))
			? PelvisBoneIndex
			: FCompactPoseBoneIndex(0);

	FCSPose<FCompactPose> CSPose;
	CSPose.InitPose(Output.Pose);

	const FTransform TargetCS = CSPose.GetComponentSpaceTransform(TargetIdx);
	FVector LockedCSLoc = TargetCS.GetTranslation();
	LockedCSLoc.X = 0.0;
	LockedCSLoc.Y = 0.0;

	const FCompactPoseBoneIndex ParentIdx = Output.Pose.GetBoneContainer().GetParentBoneIndex(TargetIdx);
	const FTransform ParentCS = (ParentIdx != INDEX_NONE) ? CSPose.GetComponentSpaceTransform(ParentIdx) : FTransform::Identity;
	Output.Pose[TargetIdx].SetTranslation(ParentCS.InverseTransformPosition(LockedCSLoc));

	if (TargetIdx != FCompactPoseBoneIndex(0))
	{
		FTransform& RootTransform = Output.Pose[FCompactPoseBoneIndex(0)];
		FVector RootLoc = RootTransform.GetTranslation();
		RootLoc.X = 0.0;
		RootLoc.Y = 0.0;
		RootTransform.SetTranslation(RootLoc);
	}
}

FGrimVaultHeroAnimProxy::FGrimVaultHeroAnimProxy(UAnimInstance* InAnimInstance)
	: FAnimInstanceProxy(InAnimInstance)
{
	// Linked here, before the base class initializes the root node and registers the slot.
	Slot.SlotName = FAnimSlotGroup::DefaultSlotName;
	Slot.Source.SetLinkNode(&Locomotion);
	PelvisLock.Source.SetLinkNode(&Slot);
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
	OutNodes.Add(&PelvisLock);
	OutNodes.Add(&Slot);
	OutNodes.Add(&Locomotion);
}

UGrimVaultHeroAnimInstance::UGrimVaultHeroAnimInstance()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Combat_Stance.A_Warlord_Combat_Stance"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Running.A_Warlord_Running"));
	Idle = IdleAnim.Object;
	Walk = nullptr;
	Run = RunAnim.Object;
}

FAnimInstanceProxy* UGrimVaultHeroAnimInstance::CreateAnimInstanceProxy()
{
	return new FGrimVaultHeroAnimProxy(this);
}
