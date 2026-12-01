// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultFireGolem.h"

#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultAudio.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultDoor.h"
#include "GrimVaultEnemyAIComponent.h"
#include "GrimVaultLavaPool.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// SK_FireGolem imported bounds: origin (0,0,85), extent (92.85, 50.11, 85.00), facing +Y.
	constexpr float MeshHeight = 170.0f;
	constexpr float BoundsMinZ = 0.0f;
	constexpr float TargetHeight = 400.0f;
	constexpr float GolemBodyScale = TargetHeight / MeshHeight;
	constexpr float GolemCapsuleRadius = 84.0f;
	constexpr float GolemCapsuleHalfHeight = 195.0f;
	constexpr float MeshYawOffset = -90.0f;

	constexpr float GolemWalkSpeed = 280.0f;
	constexpr float GolemChaseSpeed = 520.0f;
	constexpr float GolemGlowIntensity = 45.0f;
	constexpr float GolemWindupGlowIntensity = 95.0f;
	constexpr float GolemGlowFadeDuration = 1.5f;
	constexpr float GolemVomitLightIntensity = 55.0f;

	const TCHAR* GolemMeshPath = TEXT("/Game/Characters/FireGolem/SK_FireGolem.SK_FireGolem");
	const TCHAR* GolemIdlePath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Idle.A_FireGolem_Idle");
	const TCHAR* GolemWalkPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Walking.A_FireGolem_Walking");
	const TCHAR* GolemRunPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Running.A_FireGolem_Running");
	const TCHAR* GolemAttackPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Zombie_Scream.A_FireGolem_Zombie_Scream");
	const TCHAR* GolemDeadPath = TEXT("/Game/Characters/FireGolem/A_FireGolem_Dead.A_FireGolem_Dead");

	const TCHAR* LavaCorePath = TEXT("/Game/Characters/FireGolem/FX/NS_LavaVomitCore.NS_LavaVomitCore");
	const TCHAR* LavaDropletsPath = TEXT("/Game/Characters/FireGolem/FX/NS_LavaVomitDroplets.NS_LavaVomitDroplets");
	const TCHAR* LavaSmokePath = TEXT("/Game/Characters/FireGolem/FX/NS_LavaVomitSmoke.NS_LavaVomitSmoke");

	TWeakObjectPtr<UWorld> GLastGolemRoarWorld;
	double GLastGolemRoarTime = -1000.0;

	bool IsLavaBlockedByClosedDoor(UWorld* World, const FVector& Start, const FVector& End)
	{
		const FVector Dir = End - Start;
		for (TActorIterator<AGrimVaultDoor> It(World); It; ++It)
		{
			if (It->IsClosed() && FMath::LineBoxIntersection(It->GetDoorwayBox(), Start, End, Dir))
			{
				return true;
			}
		}
		return false;
	}
}

AGrimVaultFireGolem::AGrimVaultFireGolem()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	GetCapsuleComponent()->InitCapsuleSize(GolemCapsuleRadius, GolemCapsuleHalfHeight);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> GolemMesh(GolemMeshPath);
	USkeletalMeshComponent* Body = GetMesh();
	if (GolemMesh.Succeeded())
	{
		Body->SetSkeletalMesh(GolemMesh.Object);
	}
	Body->SetRelativeLocationAndRotation(
		FVector(0.0f, 0.0f, -GolemCapsuleHalfHeight - BoundsMinZ * GolemBodyScale),
		FRotator(0.0f, MeshYawOffset, 0.0f));
	Body->SetRelativeScale3D(FVector(GolemBodyScale));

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

	LavaCoreSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(LavaCorePath));
	LavaDropletsSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(LavaDropletsPath));
	LavaSmokeSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(LavaSmokePath));

	DisplayName = FText::FromString(TEXT("Fire Golem"));
	MaxHealth = 100.0f;
	WalkSpeed = GolemWalkSpeed;
	ChaseSpeed = GolemChaseSpeed;
	AnimWalkSpeed = GolemWalkSpeed / GolemBodyScale;
	AnimRunSpeed = GolemChaseSpeed / GolemBodyScale;
	AttackPlayRate = 1.0f;

	if (AIComponent)
	{
		AIComponent->Config.AttackRange = 450.0f;
		AIComponent->Config.AttackCooldown = 1.6f;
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

	LavaVomitOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("LavaVomitOrigin"));
	LavaVomitOrigin->SetupAttachment(GetCapsuleComponent());
	LavaVomitOrigin->SetRelativeLocation(FVector(90.0f, 0.0f, 75.0f));

	auto MakeVomitFX = [this](const TCHAR* Name)
	{
		UNiagaraComponent* FX = CreateDefaultSubobject<UNiagaraComponent>(Name);
		FX->SetupAttachment(LavaVomitOrigin);
		FX->SetAutoActivate(false);
		FX->SetCastShadow(false);
		return FX;
	};
	LavaCoreFX = MakeVomitFX(TEXT("LavaCoreFX"));
	LavaDropletsFX = MakeVomitFX(TEXT("LavaDropletsFX"));
	LavaSmokeFX = MakeVomitFX(TEXT("LavaSmokeFX"));

	VomitLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("VomitLight"));
	VomitLight->SetupAttachment(GetCapsuleComponent());
	VomitLight->SetRelativeLocation(FVector(260.0f, 0.0f, 70.0f));
	VomitLight->SetIntensityUnits(ELightUnits::Candelas);
	VomitLight->SetIntensity(0.0f);
	VomitLight->SetLightColor(FLinearColor(1.0f, 0.30f, 0.04f));
	VomitLight->SetAttenuationRadius(380.0f);
	VomitLight->SetCastShadows(false);
	VomitLight->SetVolumetricScatteringIntensity(1.2f);
	VomitLight->SetIndirectLightingIntensity(0.6f);
	VomitLight->SetVisibility(false);

	GlowFadeSpeed = GolemGlowIntensity / GolemGlowFadeDuration;
}

void AGrimVaultFireGolem::BeginPlay()
{
	Super::BeginPlay();

	auto BindFX = [](UNiagaraComponent* Comp, TSoftObjectPtr<UNiagaraSystem>& SoftSys, const TCHAR* Path)
	{
		if (!Comp)
		{
			return;
		}
		if (UNiagaraSystem* System = SoftSys.LoadSynchronous())
		{
			Comp->SetAsset(System);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("AGrimVaultFireGolem missing Niagara system: %s"), Path);
		}
	};
	BindFX(LavaCoreFX, LavaCoreSystem, LavaCorePath);
	BindFX(LavaDropletsFX, LavaDropletsSystem, LavaDropletsPath);
	BindFX(LavaSmokeFX, LavaSmokeSystem, LavaSmokePath);
}

void AGrimVaultFireGolem::OnAggro(const AActor* Target)
{
	PlayRoar(0.85f, 3.5f, 0.45f);
}

void AGrimVaultFireGolem::OnFootstep()
{
	static constexpr EGrimVaultSound Steps[] = {
		EGrimVaultSound::GolemFootstep01,
		EGrimVaultSound::GolemFootstep02,
		EGrimVaultSound::GolemFootstep03,
		EGrimVaultSound::GolemFootstep04,
	};
	const EGrimVaultSound StepSound = Steps[FMath::RandRange(0, UE_ARRAY_COUNT(Steps) - 1)];
	GrimVaultAudio::PlayAtLocation(this, StepSound, GetActorLocation() - FVector(0.0, 0.0, GolemCapsuleHalfHeight),
		EGrimVaultAttenuation::Combat, 0.55f, 0.92f, 1.08f);
}

void AGrimVaultFireGolem::PlayRoar(float Volume, float MinSelfInterval, float MinGlobalInterval)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if ((Now - LastRoarTime) < MinSelfInterval)
	{
		return;
	}
	if (GLastGolemRoarWorld.Get() == World && Now >= GLastGolemRoarTime && (Now - GLastGolemRoarTime) < MinGlobalInterval)
	{
		return;
	}
	LastRoarTime = Now;
	GLastGolemRoarWorld = World;
	GLastGolemRoarTime = Now;
	GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::GolemRoar, GetActorLocation(),
		EGrimVaultAttenuation::Combat, Volume, 0.90f, 1.06f);
}

void AGrimVaultFireGolem::OnAttackStarted(AActor* Target)
{
	bLavaStreamActive = false;
	LavaTrailSpawnedCount = 0;
	LavaTrailTimer = 0.0f;
	LastLavaPoolLocation = FVector::ZeroVector;
	LavaDamageTimer = 0.0f;
	VomitLightTime = 0.0f;
	UpdateLavaOriginTransform();
	SetActorTickEnabled(true);
	PlayRoar(0.92f, 1.5f, 0.25f);
}

void AGrimVaultFireGolem::OnAttackEnded(bool bInterrupted)
{
	StopLavaStream();
	if (!IsDead())
	{
		SetActorTickEnabled(true);
	}
}

float AGrimVaultFireGolem::GetAttackTurnRate() const
{
	const float Alpha = GetActiveAttackProgress();
	if (Alpha < 0.0f || Alpha < VomitStartFraction)
	{
		return WindupTurnRate;
	}
	if (Alpha <= VomitEndFraction)
	{
		return VomitTurnRate;
	}
	return RecoveryTurnRate;
}

void AGrimVaultFireGolem::OnDied()
{
	StopLavaStream();
	GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::GolemDeath, GetActorLocation(),
		EGrimVaultAttenuation::Combat, 0.95f, 0.92f, 1.05f);
	if (VomitLight)
	{
		VomitLight->SetIntensity(0.0f);
		VomitLight->SetVisibility(false);
	}
	SetActorTickEnabled(true);
}

void AGrimVaultFireGolem::UpdateLavaOriginTransform()
{
	if (!LavaVomitOrigin)
	{
		return;
	}
	FVector OriginLoc = GetActorLocation() + GetActorForwardVector().GetSafeNormal2D() * 90.0 + FVector(0.0, 0.0, 75.0);
	if (const USkeletalMeshComponent* Body = GetMesh())
	{
		if (Body->DoesSocketExist(TEXT("headfront")))
		{
			OriginLoc = Body->GetSocketLocation(TEXT("headfront"));
		}
		else if (Body->DoesSocketExist(TEXT("head")))
		{
			OriginLoc = Body->GetSocketLocation(TEXT("head")) + GetActorForwardVector().GetSafeNormal2D() * 40.0;
		}
	}
	LavaVomitOrigin->SetWorldLocationAndRotation(OriginLoc, FRotator(0.0f, GetActorRotation().Yaw, 0.0f));
}

void AGrimVaultFireGolem::StartLavaStream()
{
	if (bLavaStreamActive)
	{
		return;
	}
	bLavaStreamActive = true;
	LavaDamageTimer = 0.0f;
	UpdateLavaOriginTransform();

	for (UNiagaraComponent* FX : { LavaCoreFX.Get(), LavaDropletsFX.Get(), LavaSmokeFX.Get() })
	{
		if (FX && FX->GetAsset())
		{
			FX->Activate(true);
		}
	}

	if (const UWorld* World = GetWorld(); World && World->IsGameWorld() && LavaVomitOrigin)
	{
		if (USoundWave* VomitWave = GrimVaultAudio::LoadSound(EGrimVaultSound::GolemLavaVomit))
		{
			LavaVomitAudio = UGameplayStatics::SpawnSoundAttached(
				VomitWave,
				LavaVomitOrigin,
				NAME_None,
				FVector::ZeroVector,
				FRotator::ZeroRotator,
				EAttachLocation::KeepRelativeOffset,
				true,
				0.92f,
				FMath::FRandRange(0.95f, 1.05f),
				0.0f,
				GrimVaultAudio::GetAttenuation(EGrimVaultAttenuation::Combat),
				nullptr,
				true);
		}
	}
}

void AGrimVaultFireGolem::StopLavaStream()
{
	if (!bLavaStreamActive)
	{
		return;
	}
	bLavaStreamActive = false;
	for (UNiagaraComponent* FX : { LavaCoreFX.Get(), LavaDropletsFX.Get(), LavaSmokeFX.Get() })
	{
		if (FX)
		{
			FX->Deactivate();
		}
	}
	if (LavaVomitAudio)
	{
		if (LavaVomitAudio->IsPlaying())
		{
			LavaVomitAudio->FadeOut(0.15f, 0.0f);
		}
		LavaVomitAudio = nullptr;
	}
}

void AGrimVaultFireGolem::ApplyLavaStreamDamage(float EffectiveReach)
{
	UWorld* World = GetWorld();
	if (!World || VomitDamagePerTick <= 0.0f)
	{
		return;
	}

	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Hero || !Hero->IsAlive() || Hero->IsFlying())
	{
		return;
	}

	const FVector GolemLoc = GetActorLocation();
	const FVector HeroLoc = Hero->GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	FVector ToHero2D = HeroLoc - GolemLoc;
	ToHero2D.Z = 0.0;

	const double Dist2D = ToHero2D.Size();
	const float HeroRadius = Hero->GetCapsuleComponent() ? Hero->GetCapsuleComponent()->GetScaledCapsuleRadius() : 84.0f;
	if (Dist2D > EffectiveReach + HeroRadius)
	{
		return;
	}

	if (Dist2D > 1.0)
	{
		const float HalfAngleDeg = (Dist2D <= VomitCloseRange) ? VomitCloseConeHalfAngle : VomitConeHalfAngle;
		const double CosHalfAngle = FMath::Cos(FMath::DegreesToRadians(HalfAngleDeg));
		if (FVector::DotProduct(Forward2D, ToHero2D / Dist2D) < CosHalfAngle)
		{
			return;
		}
	}

	const FVector TraceStart = GolemLoc + FVector(0.0, 0.0, 60.0);
	const FVector TraceEnd = HeroLoc + FVector(0.0, 0.0, 40.0);
	if (IsLavaBlockedByClosedDoor(World, TraceStart, TraceEnd))
	{
		return;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(LavaVomitDamage), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Query))
	{
		return;
	}

	Hero->ApplyDamage(VomitDamagePerTick * GetDamageScale(), this, EGrimVaultDamageType::Fire);
}

bool AGrimVaultFireGolem::TrySpawnLavaTrailSegment()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Start = GetActorLocation() + FVector(0.0, 0.0, 40.0);
	double TargetDist = LavaPoolDistance;
	if (const AActor* Target = GetActiveAttackTarget())
	{
		TargetDist = FMath::Clamp(
			FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()),
			static_cast<double>(LavaPoolMinDistance),
			static_cast<double>(LavaPoolMaxDistance));
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(LavaPoolTrace), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}

	FHitResult WallHit;
	if (World->LineTraceSingleByChannel(WallHit, Start, Start + Forward2D * TargetDist, ECC_Visibility, Query))
	{
		TargetDist = FMath::Max(110.0, WallHit.Distance - 70.0);
	}

	// Also prevent spawning a trail segment across a closed door.
	for (TActorIterator<AGrimVaultDoor> It(World); It; ++It)
	{
		if (It->IsClosed() && FMath::LineBoxIntersection(It->GetDoorwayBox(), Start, Start + Forward2D * TargetDist, Forward2D * TargetDist))
		{
			const double DoorDist = FVector::Dist2D(Start, It->GetActorLocation());
			TargetDist = FMath::Min(TargetDist, FMath::Max(100.0, DoorDist - 90.0));
		}
	}

	const FVector ProbeTop = GetActorLocation() + Forward2D * TargetDist + FVector(0.0, 0.0, 60.0);
	FVector FloorLoc(ProbeTop.X, ProbeTop.Y, GetActorLocation().Z - GolemCapsuleHalfHeight);
	FHitResult FloorHit;
	if (World->LineTraceSingleByChannel(FloorHit, ProbeTop, ProbeTop - FVector(0.0, 0.0, 350.0), ECC_Visibility, Query))
	{
		FloorLoc.Z = FloorHit.ImpactPoint.Z;
	}

	if (LavaTrailSpawnedCount > 0 && FVector::Dist2D(FloorLoc, LastLavaPoolLocation) < LavaTrailMinSpacing)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FRotator PoolRot(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
	if (AGrimVaultLavaPool* Pool = World->SpawnActor<AGrimVaultLavaPool>(FloorLoc, PoolRot, Params))
	{
		Pool->Configure(this, LavaPoolRadius, LavaTrailLightIntensity, 0.25f, GetDamageScale());
		++LavaTrailSpawnedCount;
		LastLavaPoolLocation = FloorLoc;
		return true;
	}
	return false;
}

void AGrimVaultFireGolem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsDead())
	{
		if (!GlowLight)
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
		return;
	}

	if (IsAttacking())
	{
		UpdateLavaOriginTransform();
		const float Alpha = GetActiveAttackProgress();
		if (Alpha >= 0.0f && Alpha < VomitStartFraction)
		{
			StopLavaStream();
			if (GlowLight)
			{
				const float WindupU = Alpha / FMath::Max(VomitStartFraction, 0.01f);
				GlowLight->SetIntensity(FMath::Lerp(GolemGlowIntensity, GolemWindupGlowIntensity, WindupU));
			}
			if (VomitLight)
			{
				VomitLight->SetIntensity(0.0f);
				VomitLight->SetVisibility(false);
			}
		}
		else if (Alpha >= VomitStartFraction && Alpha <= VomitEndFraction)
		{
			StartLavaStream();
			VomitLightTime += DeltaSeconds;

			if (GlowLight)
			{
				GlowLight->SetIntensity(GolemWindupGlowIntensity - 5.0f + 12.0f * FMath::PerlinNoise1D(VomitLightTime * 18.0f));
			}
			if (VomitLight)
			{
				const float Flicker = 0.85f + 0.15f * FMath::PerlinNoise1D(VomitLightTime * 22.0f + 5.0f);
				VomitLight->SetVisibility(true);
				VomitLight->SetIntensity(GolemVomitLightIntensity * Flicker);
			}

			const float StreamRamp = FMath::Clamp((Alpha - VomitStartFraction) / 0.09f, 0.0f, 1.0f);
			const float EffectiveReach = FMath::Lerp(140.0f, VomitStreamReach, StreamRamp);

			LavaDamageTimer -= DeltaSeconds;
			if (LavaDamageTimer <= 0.0f)
			{
				LavaDamageTimer = VomitDamageInterval;
				ApplyLavaStreamDamage(EffectiveReach);
			}

			if (bSpawnLavaPool && Alpha >= LavaTrailStartFraction && LavaTrailSpawnedCount < LavaTrailMaxSegments)
			{
				LavaTrailTimer -= DeltaSeconds;
				if (LavaTrailTimer <= 0.0f)
				{
					LavaTrailTimer = TrySpawnLavaTrailSegment() ? LavaTrailMinInterval : 0.05f;
				}
			}

			if (UGrimVaultEnemyAIComponent::IsDebugDrawEnabled())
			{
				if (const UWorld* World = GetWorld())
				{
					const FVector Base = GetActorLocation() + FVector(0.0, 0.0, 20.0);
					const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
					const FVector LeftEdge = Fwd.RotateAngleAxis(-VomitConeHalfAngle, FVector::UpVector);
					const FVector RightEdge = Fwd.RotateAngleAxis(VomitConeHalfAngle, FVector::UpVector);
					DrawDebugLine(World, Base, Base + LeftEdge * EffectiveReach, FColor::Orange, false, -1.0f, 0, 3.0f);
					DrawDebugLine(World, Base, Base + RightEdge * EffectiveReach, FColor::Orange, false, -1.0f, 0, 3.0f);
					DrawDebugLine(World, Base + LeftEdge * EffectiveReach, Base + RightEdge * EffectiveReach, FColor::Orange, false, -1.0f, 0, 2.0f);
				}
			}
		}
		else
		{
			StopLavaStream();
			if (GlowLight)
			{
				GlowLight->SetIntensity(FMath::FInterpConstantTo(GlowLight->Intensity, GolemGlowIntensity, DeltaSeconds, 90.0f));
			}
			if (VomitLight)
			{
				const float NextVomit = FMath::FInterpConstantTo(VomitLight->Intensity, 0.0f, DeltaSeconds, 180.0f);
				VomitLight->SetIntensity(NextVomit);
				VomitLight->SetVisibility(NextVomit > 0.05f);
			}
		}
		return;
	}

	bool bStillFading = false;
	if (GlowLight && !FMath::IsNearlyEqual(GlowLight->Intensity, GolemGlowIntensity, 0.1f))
	{
		GlowLight->SetIntensity(FMath::FInterpConstantTo(GlowLight->Intensity, GolemGlowIntensity, DeltaSeconds, 90.0f));
		bStillFading = true;
	}
	if (VomitLight && VomitLight->Intensity > 0.0f)
	{
		const float NextVomit = FMath::FInterpConstantTo(VomitLight->Intensity, 0.0f, DeltaSeconds, 180.0f);
		VomitLight->SetIntensity(NextVomit);
		VomitLight->SetVisibility(NextVomit > 0.05f);
		bStillFading = bStillFading || NextVomit > 0.0f;
	}
	if (!bStillFading)
	{
		SetActorTickEnabled(false);
	}
}
