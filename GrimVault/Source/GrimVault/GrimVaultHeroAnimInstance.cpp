// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultHeroAnimInstance.h"

#include "Animation/AnimMontage.h"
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

	// Linear 1:1 up to SoftKnee so normal strides never slide, then smoothly compresses into MaxRate for high gear speed bonuses.
	float ComputePlayRate(float RawRate, float MinRate, float SoftKnee, float MaxRate)
	{
		const float SafeMax = FMath::Max(MaxRate, MinRate);
		const float SafeKnee = FMath::Clamp(SoftKnee, MinRate, SafeMax);
		if (RawRate <= SafeKnee)
		{
			return FMath::Max(RawRate, MinRate);
		}
		const float Headroom = SafeMax - SafeKnee;
		if (Headroom <= UE_KINDA_SMALL_NUMBER)
		{
			return SafeMax;
		}
		const float Excess = RawRate - SafeKnee;
		return SafeKnee + Headroom * (Excess / (Excess + Headroom));
	}

	bool HasActiveDodgeMontage(const UAnimInstance* AnimInstance, const UAnimSequenceBase* DodgeAnim)
	{
		if (!AnimInstance || !DodgeAnim)
		{
			return false;
		}
		for (const FAnimMontageInstance* Instance : AnimInstance->MontageInstances)
		{
			if (Instance && Instance->IsValid()
				&& (!Instance->IsStopped() || Instance->GetWeight() > 0.0f)
				&& Instance->Montage->GetFirstAnimReference() == DodgeAnim)
			{
				return true;
			}
		}
		return false;
	}
}

void FGrimVaultLocomotionNode::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	if (!Idle || !Run)
	{
		return;
	}
	const float AbsDt = Context.GetDeltaTime();
	const float DeltaTime = AbsDt * (bBackward ? -1.0f : 1.0f);
	IdleTime = FMath::Fmod(IdleTime + AbsDt, static_cast<double>(Idle->GetPlayLength()));

	const float Sideways = FMath::Abs(Side);
	const float TargetStrafe = Speed < 5.0f ? 0.0f : FMath::SmoothStep(0.40f, 0.85f, Sideways);
	const float TargetLeft = (StrafeLeft && Side < 0.0f) ? TargetStrafe : 0.0f;
	const float TargetRight = (StrafeRight && Side > 0.0f) ? TargetStrafe : 0.0f;

	StrafeLeftWeight = FMath::FInterpTo(StrafeLeftWeight, TargetLeft, AbsDt, 12.0f);
	StrafeRightWeight = FMath::FInterpTo(StrafeRightWeight, TargetRight, AbsDt, 12.0f);
	if (StrafeLeftWeight < 0.001f)
	{
		StrafeLeftWeight = 0.0f;
	}
	if (StrafeRightWeight < 0.001f)
	{
		StrafeRightWeight = 0.0f;
	}

	// Directional mode: weights follow the movement direction relative to the facing (forward/back/left/right).
	const bool bDirMode = bDirectional && Speed >= 5.0f && StrafeForward && StrafeBackward && StrafeLeft && StrafeRight;
	float TargetDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	if (bDirMode)
	{
		TargetDir[0] = FMath::Max(0.0f, Forward);
		TargetDir[1] = FMath::Max(0.0f, -Forward);
		TargetDir[2] = FMath::Max(0.0f, -Side);
		TargetDir[3] = FMath::Max(0.0f, Side);
		const float Sum = TargetDir[0] + TargetDir[1] + TargetDir[2] + TargetDir[3];
		for (float& Weight : TargetDir)
		{
			Weight = Sum > UE_KINDA_SMALL_NUMBER ? Weight / Sum : 0.0f;
		}
	}
	float* DirWeights[4] = {&DirForwardWeight, &DirBackwardWeight, &DirLeftWeight, &DirRightWeight};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		*DirWeights[Index] = FMath::FInterpTo(*DirWeights[Index], TargetDir[Index], AbsDt, 12.0f);
		if (*DirWeights[Index] < 0.001f)
		{
			*DirWeights[Index] = 0.0f;
		}
	}
	DirectionalAlpha = FMath::FInterpTo(DirectionalAlpha, bDirMode ? 1.0f : 0.0f, AbsDt, 10.0f);
	if (DirectionalAlpha < 0.001f)
	{
		DirectionalAlpha = 0.0f;
	}
	if (StrafeForward && DirForwardWeight > 0.0f)
	{
		const float Rate = ComputePlayRate(Speed / StrafeForwardSpeed, 0.6f, 1.85f, MaxStrafePlayRate);
		StrafeForwardPhase = FMath::Frac(StrafeForwardPhase + AbsDt * Rate / StrafeForward->GetPlayLength());
	}
	if (StrafeBackward && DirBackwardWeight > 0.0f)
	{
		const float Rate = ComputePlayRate(Speed / StrafeBackwardSpeed, 0.6f, 1.85f, MaxStrafePlayRate);
		StrafeBackwardPhase = FMath::Frac(StrafeBackwardPhase + AbsDt * Rate / StrafeBackward->GetPlayLength());
	}

	if (StrafeLeft && (StrafeLeftWeight > 0.0f || DirLeftWeight > 0.0f))
	{
		const float LeftRate = ComputePlayRate(Speed / StrafeLeftSpeed, 0.6f, 1.85f, MaxStrafePlayRate);
		StrafeLeftPhase = FMath::Frac(StrafeLeftPhase + AbsDt * LeftRate / StrafeLeft->GetPlayLength());
	}
	if (StrafeRight && (StrafeRightWeight > 0.0f || DirRightWeight > 0.0f))
	{
		const float RightRate = ComputePlayRate(Speed / StrafeRightSpeed, 0.6f, 1.85f, MaxStrafePlayRate);
		StrafeRightPhase = FMath::Frac(StrafeRightPhase + AbsDt * RightRate / StrafeRight->GetPlayLength());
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
		const float PlayRate = ComputePlayRate(Speed / RunSpeed, 0.6f, 1.75f, MaxLocomotionPlayRate);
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
	const float PlayRate = ComputePlayRate(Speed / NaturalSpeed, 0.6f, 1.75f, MaxLocomotionPlayRate);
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
	const float CombinedStrafe = FMath::Clamp(StrafeLeftWeight + StrafeRightWeight, 0.0f, 1.0f);
	if (CombinedStrafe > 0.0f && (StrafeLeft || StrafeRight))
	{
		FPoseContext StrafePose(Output);
		if (StrafeLeftWeight > 0.0f && StrafeRightWeight > 0.0f && StrafeLeft && StrafeRight)
		{
			SamplePose(StrafeLeft, StrafeLeftPhase * StrafeLeft->GetPlayLength(), StrafePose);
			FPoseContext RightPose(Output);
			SamplePose(StrafeRight, StrafeRightPhase * StrafeRight->GetPlayLength(), RightPose);
			const float RightShare = StrafeRightWeight / (StrafeLeftWeight + StrafeRightWeight);
			FAnimationPoseData StrafeData(StrafePose);
			FAnimationRuntime::BlendTwoPosesTogetherInPlace(StrafeData, FAnimationPoseData(RightPose), 1.0f - RightShare);
		}
		else if (StrafeRightWeight > 0.0f && StrafeRight)
		{
			SamplePose(StrafeRight, StrafeRightPhase * StrafeRight->GetPlayLength(), StrafePose);
		}
		else if (StrafeLeft)
		{
			SamplePose(StrafeLeft, StrafeLeftPhase * StrafeLeft->GetPlayLength(), StrafePose);
		}
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(StrafePose), 1.0f - CombinedStrafe);
	}
	if (DirectionalAlpha > 0.0f)
	{
		// Blend the four strafe clips by direction; each added clip carries its share of the weight so far.
		const UAnimSequence* Clips[4] = {StrafeForward, StrafeBackward, StrafeLeft, StrafeRight};
		const double Phases[4] = {StrafeForwardPhase, StrafeBackwardPhase, StrafeLeftPhase, StrafeRightPhase};
		const float Weights[4] = {DirForwardWeight, DirBackwardWeight, DirLeftWeight, DirRightWeight};
		FPoseContext DirPose(Output);
		bool bHasPose = false;
		float Accumulated = 0.0f;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (!Clips[Index] || Weights[Index] <= 0.0f)
			{
				continue;
			}
			if (!bHasPose)
			{
				SamplePose(Clips[Index], Phases[Index] * Clips[Index]->GetPlayLength(), DirPose);
				bHasPose = true;
			}
			else
			{
				FPoseContext ClipPose(Output);
				SamplePose(Clips[Index], Phases[Index] * Clips[Index]->GetPlayLength(), ClipPose);
				FAnimationPoseData DirData(DirPose);
				FAnimationRuntime::BlendTwoPosesTogetherInPlace(DirData, FAnimationPoseData(ClipPose), Accumulated / (Accumulated + Weights[Index]));
			}
			Accumulated += Weights[Index];
		}
		if (bHasPose)
		{
			FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, FAnimationPoseData(DirPose), 1.0f - DirectionalAlpha);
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

void FGrimVaultDeathNode::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FGrimVaultDeathNode::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
}

void FGrimVaultDeathNode::Update_AnyThread(const FAnimationUpdateContext& Context)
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

void FGrimVaultDeathNode::Evaluate_AnyThread(FPoseContext& Output)
{
	if (!bDead || !DeadAnim)
	{
		Source.Evaluate(Output);
		return;
	}
	if (DeathAlpha >= 1.0f)
	{
		FAnimationPoseData PoseData(Output);
		DeadAnim->GetAnimationPose(PoseData, FAnimExtractContext(DeadTime, false, {}, false));
		return;
	}

	Source.Evaluate(Output);
	FAnimationPoseData OutputData(Output);
	FPoseContext DeadPose(Output);
	FAnimationPoseData DeadData(DeadPose);
	DeadAnim->GetAnimationPose(DeadData, FAnimExtractContext(DeadTime, false, {}, false));
	FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, DeadData, 1.0f - DeathAlpha);
}

FGrimVaultHeroAnimProxy::FGrimVaultHeroAnimProxy(UAnimInstance* InAnimInstance)
	: FAnimInstanceProxy(InAnimInstance)
{
	// Linked here, before the base class initializes the root node and registers the slot.
	Slot.SlotName = FAnimSlotGroup::DefaultSlotName;
	Slot.Source.SetLinkNode(&Locomotion);
	PelvisLock.Source.SetLinkNode(&Slot);
	DeathNode.Source.SetLinkNode(&PelvisLock);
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
	Locomotion.StrafeLeftSpeed = FMath::Max(Hero->StrafeLeftSpeed, 1.0f);
	Locomotion.StrafeRightSpeed = FMath::Max(Hero->StrafeRightSpeed, 1.0f);
	Locomotion.StrafeForward = Hero->StrafeForward;
	Locomotion.StrafeBackward = Hero->StrafeBackward;
	Locomotion.StrafeForwardSpeed = FMath::Max(Hero->StrafeForwardSpeed, 1.0f);
	Locomotion.StrafeBackwardSpeed = FMath::Max(Hero->StrafeBackwardSpeed, 1.0f);
	Locomotion.WalkSpeed = Hero->WalkSpeed;
	Locomotion.RunSpeed = FMath::Max(Hero->RunSpeed, Hero->WalkSpeed + 1.0f);
	Locomotion.MaxLocomotionPlayRate = Hero->MaxLocomotionPlayRate;
	Locomotion.MaxStrafePlayRate = Hero->MaxStrafePlayRate;
	// Speed in the clips' own units: a scaled-up body covers more ground per step.
	const APawn* Pawn = InAnimInstance->TryGetPawnOwner();
	const AGrimVaultCharacter* HeroChar = Cast<AGrimVaultCharacter>(Pawn);
	// Keep pelvis XY snapped until any Roll Dodge montage finishes blending out, so attacking right after
	// OnMontageBlendingOut clears bDodging cannot release LockAlpha while the roll's end-of-clip pelvis offset
	// still has weight in DefaultSlot.
	const bool bDodgePoseActive = HeroChar && (HeroChar->IsDodging() || HasActiveDodgeMontage(InAnimInstance, HeroChar->GetDodgeAnim()));
	PelvisLock.bSnapLock = bDodgePoseActive;
	PelvisLock.bAllowSway = !bDodgePoseActive && ((HeroChar && HeroChar->IsAttacking()) || Hero->bDead);
	DeathNode.DeadAnim = Hero->Dead;
	DeathNode.bDead = Hero->bDead;
	Locomotion.bDirectional = HeroChar && HeroChar->IsGamepadAiming();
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
		Locomotion.Forward = static_cast<float>(FVector::DotProduct(Velocity2D, Forward2D));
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
	OutNodes.Add(&DeathNode);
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
	static ConstructorHelpers::FObjectFinder<UAnimSequence> StrafeForwardAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Strafe_Forward.A_Warlord_Strafe_Forward"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> StrafeBackwardAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Strafe_Backward.A_Warlord_Strafe_Backward"));
	StrafeForward = StrafeForwardAnim.Object;
	StrafeBackward = StrafeBackwardAnim.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> DeadAnimObj(TEXT("/Game/Characters/Warlord/A_Warlord_Dying_Backwards.A_Warlord_Dying_Backwards"));
	Dead = DeadAnimObj.Object;
}

FAnimInstanceProxy* UGrimVaultHeroAnimInstance::CreateAnimInstanceProxy()
{
	return new FGrimVaultHeroAnimProxy(this);
}
