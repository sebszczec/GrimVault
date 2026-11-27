// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultFireGolem.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GrimVaultCharacter.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// SK_FireGolem imported bounds: origin (0,0,85), extent (92.85, 50.11, 85.00), facing +Y.
	constexpr float MeshHeight = 170.0f;
	constexpr float BoundsMinZ = 0.0f;
	constexpr float TargetHeight = 400.0f;
	constexpr float BodyScale = TargetHeight / MeshHeight;
	constexpr float CapsuleRadius = 84.0f;
	constexpr float CapsuleHalfHeight = 195.0f;
	constexpr float MeshYawOffset = -90.0f;

	constexpr float WalkSpeed = 280.0f;
	constexpr float RunSpeed = 520.0f;

	const TCHAR* GolemMeshPath = TEXT("/Game/Characters/FireGolem/SK_FireGolem.SK_FireGolem");
	const TCHAR* GolemAnimPaths[] = {
		TEXT("/Game/Characters/FireGolem/A_FireGolem_Idle.A_FireGolem_Idle"),                  // 0 -> Key 9
		TEXT("/Game/Characters/FireGolem/A_FireGolem_Walking.A_FireGolem_Walking"),            // 1 -> Key 8
		TEXT("/Game/Characters/FireGolem/A_FireGolem_Running.A_FireGolem_Running"),            // 2 -> Key 7
		TEXT("/Game/Characters/FireGolem/A_FireGolem_Zombie_Scream.A_FireGolem_Zombie_Scream"),// 3 -> Key 6
		TEXT("/Game/Characters/FireGolem/A_FireGolem_Dead.A_FireGolem_Dead"),                  // 4 -> Key 5
	};
}

AGrimVaultFireGolem::AGrimVaultFireGolem()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
	Movement->MaxWalkSpeed = WalkSpeed;
	Movement->bRunPhysicsWithNoController = true;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> GolemMesh(GolemMeshPath);
	USkeletalMeshComponent* Body = GetMesh();
	if (GolemMesh.Succeeded())
	{
		Body->SetSkeletalMesh(GolemMesh.Object);
	}
	Body->SetRelativeLocationAndRotation(
		FVector(0.0f, 0.0f, -CapsuleHalfHeight - BoundsMinZ * BodyScale),
		FRotator(0.0f, MeshYawOffset, 0.0f));
	Body->SetRelativeScale3D(FVector(BodyScale));
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetReceivesDecals(false);

	for (const TCHAR* Path : GolemAnimPaths)
	{
		ConstructorHelpers::FObjectFinder<UAnimSequence> Anim(Path);
		Animations.Add(Anim.Succeeded() ? Anim.Object : nullptr);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(GetCapsuleComponent());
	GlowLight->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(45.0f);
	GlowLight->SetLightColor(FLinearColor(1.0f, 0.35f, 0.08f));
	GlowLight->SetAttenuationRadius(380.0f);
	GlowLight->SetCastShadows(false);
	GlowLight->SetVolumetricScatteringIntensity(1.0f);
	GlowLight->SetIndirectLightingIntensity(0.5f);
}

void AGrimVaultFireGolem::BeginPlay()
{
	Super::BeginPlay();

	if (!GetController())
	{
		SpawnDefaultController();
	}
	PlayClip(0, true, true);
}

void AGrimVaultFireGolem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (AnimMode == EAnimMode::ManualOnceReturnToIdle)
	{
		if (!GetMesh()->IsPlaying())
		{
			AnimMode = EAnimMode::Auto;
			PlayClip(0, true, true);
		}
		return;
	}

	if (AnimMode == EAnimMode::Auto)
	{
		const bool bMoving = GetVelocity().Size2D() > 10.0f;
		if (bMoving)
		{
			PlayClip(bPreferRunWhileMoving ? 2 : 1, true);
		}
		else
		{
			bPreferRunWhileMoving = false;
			GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
			PlayClip(0, true);
		}
	}
}

void AGrimVaultFireGolem::MoveByInput(const FVector2D& ScreenAxis)
{
	if (ScreenAxis.IsNearlyZero())
	{
		return;
	}

	AnimMode = EAnimMode::Auto;
	GetCharacterMovement()->MaxWalkSpeed = bPreferRunWhileMoving ? RunSpeed : WalkSpeed;

	const FRotator Yaw(0.0f, AGrimVaultCharacter::GetPlayCameraRotation().Yaw, 0.0f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), ScreenAxis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), ScreenAxis.X);

	PlayClip(bPreferRunWhileMoving ? 2 : 1, true);
}

void AGrimVaultFireGolem::TriggerAnimation(int32 Index)
{
	if (!Animations.IsValidIndex(Index) || !Animations[Index])
	{
		return;
	}

	switch (Index)
	{
	case 0: // Idle (9)
	case 1: // Walking (8)
	case 2: // Running (7)
		AnimMode = EAnimMode::ManualLoop;
		bPreferRunWhileMoving = (Index == 2);
		GetCharacterMovement()->MaxWalkSpeed = bPreferRunWhileMoving ? RunSpeed : WalkSpeed;
		PlayClip(Index, true, true);
		break;

	case 3: // Zombie_Scream (6)
		GetCharacterMovement()->StopMovementImmediately();
		AnimMode = EAnimMode::ManualOnceReturnToIdle;
		bPreferRunWhileMoving = false;
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
		PlayClip(3, false, true);
		break;

	case 4: // Dead (5)
		GetCharacterMovement()->StopMovementImmediately();
		AnimMode = EAnimMode::ManualOnceHold;
		bPreferRunWhileMoving = false;
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
		PlayClip(4, false, true);
		break;

	default:
		break;
	}
}

void AGrimVaultFireGolem::ResetState()
{
	GetCharacterMovement()->StopMovementImmediately();
	AnimMode = EAnimMode::Auto;
	bPreferRunWhileMoving = false;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	PlayClip(0, true, true);
}

void AGrimVaultFireGolem::PlayClip(int32 Index, bool bLoop, bool bForceRestart)
{
	if (!Animations.IsValidIndex(Index) || !Animations[Index])
	{
		return;
	}
	if (!bForceRestart && CurrentClipIndex == Index && bCurrentLoop == bLoop && GetMesh()->IsPlaying())
	{
		return;
	}

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Body->PlayAnimation(Animations[Index], bLoop);
	CurrentClipIndex = Index;
	bCurrentLoop = bLoop;
}
