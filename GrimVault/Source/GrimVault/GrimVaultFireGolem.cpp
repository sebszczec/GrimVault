// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultFireGolem.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GrimVaultEnemyAIComponent.h"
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

	constexpr float GolemWalkSpeed = 280.0f;
	constexpr float GolemChaseSpeed = 520.0f;
	constexpr float GolemGlowIntensity = 45.0f;
	constexpr float GolemGlowFadeDuration = 1.5f;

	const TCHAR* GolemMeshPath = TEXT("/Game/Characters/FireGolem/SK_FireGolem.SK_FireGolem");
	const TCHAR* GolemIdlePath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Idle.A_FireGolem_Idle");
	const TCHAR* GolemWalkPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Walking.A_FireGolem_Walking");
	const TCHAR* GolemRunPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Running.A_FireGolem_Running");
	const TCHAR* GolemAttackPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Zombie_Scream.A_FireGolem_Zombie_Scream");
	const TCHAR* GolemDeadPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Dead.A_FireGolem_Dead");
}

AGrimVaultFireGolem::AGrimVaultFireGolem()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	GetCapsuleComponent()->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);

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

	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleObj(GolemIdlePath);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkObj(GolemWalkPath);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunObj(GolemRunPath);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AttackObj(GolemAttackPath);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> DeadObj(GolemDeadPath);

	IdleAnim = IdleObj.Succeeded() ? IdleObj.Object : nullptr;
	WalkAnim = WalkObj.Succeeded() ? WalkObj.Object : nullptr;
	RunAnim = RunObj.Succeeded() ? RunObj.Object : nullptr;
	AttackAnim = AttackObj.Succeeded() ? AttackObj.Object : nullptr;
	DeathAnim = DeadObj.Succeeded() ? DeadObj.Object : nullptr;

	DisplayName = FText::FromString(TEXT("Fire Golem"));
	MaxHealth = 100.0f;
	WalkSpeed = GolemWalkSpeed;
	ChaseSpeed = GolemChaseSpeed;
	AnimWalkSpeed = GolemWalkSpeed / BodyScale;
	AnimRunSpeed = GolemChaseSpeed / BodyScale;
	AttackPlayRate = 1.0f;

	if (AIComponent)
	{
		AIComponent->Config.AttackRange = 450.0f;
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(GetCapsuleComponent());
	GlowLight->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(GolemGlowIntensity);
	GlowLight->SetLightColor(FLinearColor(1.0f, 0.35f, 0.08f));
	GlowLight->SetAttenuationRadius(380.0f);
	GlowLight->SetCastShadows(false);
	GlowLight->SetVolumetricScatteringIntensity(1.0f);
	GlowLight->SetIndirectLightingIntensity(0.5f);

	GlowFadeSpeed = GolemGlowIntensity / GolemGlowFadeDuration;
}

void AGrimVaultFireGolem::OnDied()
{
	SetActorTickEnabled(true);
}

void AGrimVaultFireGolem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!IsDead() || !GlowLight)
	{
		SetActorTickEnabled(false);
		return;
	}

	const float NextIntensity = FMath::FInterpConstantTo(GlowLight->Intensity, 0.0f, DeltaSeconds, GlowFadeSpeed);
	GlowLight->SetIntensity(NextIntensity);
	if (NextIntensity <= 0.0f)
	{
		GlowLight->SetVisibility(false);
		SetActorTickEnabled(false);
	}
}
