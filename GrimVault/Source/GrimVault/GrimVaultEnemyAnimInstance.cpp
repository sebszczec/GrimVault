// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultEnemyAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"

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
	const float MeshScaleZ = Body ? FMath::Max(Body->GetComponentScale().Z, UE_KINDA_SMALL_NUMBER) : 1.0f;
	Locomotion.Speed = Pawn ? Pawn->GetVelocity().Size2D() / MeshScaleZ : 0.0f;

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
