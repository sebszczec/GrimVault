// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultHeroAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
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
	const float DeltaTime = Context.GetDeltaTime() * (bBackward ? -1.0f : 1.0f);
	IdleTime = FMath::Fmod(IdleTime + FMath::Abs(DeltaTime), static_cast<double>(Idle->GetPlayLength()));

	if (StrafeLeft && StrafeRight)
	{
		// Full strafe from about 53 degrees off the facing, none within about 20 degrees.
		const float Sideways = FMath::Abs(Side);
		const float TargetWeight = Speed < 5.0f ? 0.0f : FMath::SmoothStep(0.35f, 0.8f, Sideways);
		StrafeWeight = FMath::FInterpTo(StrafeWeight, TargetWeight, FMath::Abs(DeltaTime), 12.0f);
		if (Speed >= 5.0f && (StrafeWeight < 0.05f || (Sideways > 0.5f && (Side > 0.0f) != bStrafeRight)))
		{
			bStrafeRight = Side > 0.0f;
		}
		if (StrafeWeight > 0.0f)
		{
			const UAnimSequence* Strafe = bStrafeRight ? StrafeRight : StrafeLeft;
			const float StrafeRate = FMath::Clamp(Speed / StrafeSpeed, 0.6f, 1.65f);
			StrafePhase = FMath::Frac(StrafePhase + FMath::Abs(DeltaTime) * StrafeRate / Strafe->GetPlayLength());
		}
	}
	else
	{
		StrafeWeight = 0.0f;
	}

	if (Speed < 5.0f)
	{
		MoveWeight = 0.0f;
		RunAlpha = 0.0f;
		return;
	}

	if (!Walk)
	{
		MoveWeight = FMath::Clamp(Speed / WalkSpeed, 0.0f, 1.0f);
		RunAlpha = 1.0f;
		const float PlayRate = FMath::Clamp(Speed / RunSpeed, 0.6f, 1.65f);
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
	// Clamp play rate around the clip's natural stride speed to avoid treadmill sliding.
	const float PlayRate = FMath::Clamp(Speed / NaturalSpeed, 0.6f, 1.65f);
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
	if (StrafeWeight > 0.0f && StrafeLeft && StrafeRight)
	{
		const UAnimSequence* Strafe = bStrafeRight ? StrafeRight : StrafeLeft;
		FPoseContext StrafePose(Output);
		SamplePose(Strafe, StrafePhase * Strafe->GetPlayLength(), StrafePose);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(StrafePose), 1.0f - StrafeWeight);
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
	if (bSnapLock)
	{
		LockAlpha = 1.0f;
	}
	else
	{
		LockAlpha = FMath::FInterpConstantTo(LockAlpha, bAllowSway ? 0.0f : 1.0f, Context.GetDeltaTime(), 8.0f);
	}
}

void FGrimVaultPelvisLockNode::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	if (LockAlpha <= 0.0f || Output.Pose.GetNumBones() <= 0)
	{
		return;
	}

	const FCompactPoseBoneIndex TargetIdx =
		(PelvisBoneIndex != INDEX_NONE && Output.Pose.IsValidIndex(PelvisBoneIndex))
			? PelvisBoneIndex
			: FCompactPoseBoneIndex(0);

	FTransform ParentCS = FTransform::Identity;
	for (FCompactPoseBoneIndex ParentIdx = Output.Pose.GetBoneContainer().GetParentBoneIndex(TargetIdx);
		 ParentIdx != INDEX_NONE;
		 ParentIdx = Output.Pose.GetBoneContainer().GetParentBoneIndex(ParentIdx))
	{
		ParentCS = ParentCS * Output.Pose[ParentIdx];
	}

	const FTransform TargetCS = Output.Pose[TargetIdx] * ParentCS;
	FVector LockedCSLoc = TargetCS.GetTranslation();
	LockedCSLoc.X = FMath::Lerp(LockedCSLoc.X, 0.0, static_cast<double>(LockAlpha));
	LockedCSLoc.Y = FMath::Lerp(LockedCSLoc.Y, 0.0, static_cast<double>(LockAlpha));
	Output.Pose[TargetIdx].SetTranslation(ParentCS.InverseTransformPosition(LockedCSLoc));

	if (TargetIdx != FCompactPoseBoneIndex(0))
	{
		FTransform& RootTransform = Output.Pose[FCompactPoseBoneIndex(0)];
		FVector RootLoc = RootTransform.GetTranslation();
		RootLoc.X = FMath::Lerp(RootLoc.X, 0.0, static_cast<double>(LockAlpha));
		RootLoc.Y = FMath::Lerp(RootLoc.Y, 0.0, static_cast<double>(LockAlpha));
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
	Locomotion.StrafeLeft = Hero->StrafeLeft;
	Locomotion.StrafeRight = Hero->StrafeRight;
	Locomotion.StrafeSpeed = FMath::Max(Hero->StrafeSpeed, 1.0f);
	Locomotion.WalkSpeed = Hero->WalkSpeed;
	Locomotion.RunSpeed = FMath::Max(Hero->RunSpeed, Hero->WalkSpeed + 1.0f);
	// Speed in the clips' own units: a scaled-up body covers more ground per step.
	const APawn* Pawn = InAnimInstance->TryGetPawnOwner();
	const AGrimVaultCharacter* HeroChar = Cast<AGrimVaultCharacter>(Pawn);
	PelvisLock.bSnapLock = HeroChar && HeroChar->IsDodging();
	PelvisLock.bAllowSway = HeroChar && HeroChar->IsAttacking() && !HeroChar->IsDodging();
	const USkeletalMeshComponent* Body = InAnimInstance->GetSkelMeshComponent();
	const float MeshScale = Body ? FMath::Max(Body->GetComponentScale().Z, UE_KINDA_SMALL_NUMBER) : 1.0f;
	Locomotion.Speed = Pawn ? Pawn->GetVelocity().Size2D() / MeshScale : 0.0f;
	if (Locomotion.Speed >= 5.0f)
	{
		// Hysteresis around 90 degrees, so a sideways step does not flip the cycle every frame.
		const FVector Velocity2D = Pawn ? Pawn->GetVelocity().GetSafeNormal2D() : FVector::ZeroVector;
		const FVector Forward2D = Pawn ? Pawn->GetActorForwardVector().GetSafeNormal2D() : FVector::ZeroVector;
		const FVector Right2D = Pawn ? Pawn->GetActorRightVector().GetSafeNormal2D() : FVector::ZeroVector;
		Locomotion.Side = static_cast<float>(FVector::DotProduct(Velocity2D, Right2D));
		const double Dot = FVector::DotProduct(Velocity2D, Forward2D);
		if (Dot < -0.15)
		{
			Locomotion.bBackward = true;
		}
		else if (Dot > 0.15)
		{
			Locomotion.bBackward = false;
		}
	}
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
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Walking.A_Warlord_Walking"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Running.A_Warlord_Running"));
	Idle = IdleAnim.Object;
	Walk = WalkAnim.Object;
	Run = RunAnim.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> StrafeLeftAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Strafe_Left.A_Warlord_Strafe_Left"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> StrafeRightAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Strafe_Right.A_Warlord_Strafe_Right"));
	StrafeLeft = StrafeLeftAnim.Object;
	StrafeRight = StrafeRightAnim.Object;
}

FAnimInstanceProxy* UGrimVaultHeroAnimInstance::CreateAnimInstanceProxy()
{
	return new FGrimVaultHeroAnimProxy(this);
}
