// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultElementalStrikeWave.h"

#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultDoor.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultStatsComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	const TCHAR* WavePlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* WaveMaterialPath = TEXT("/Game/Characters/Weapons/FX/M_ElementalStrikeWave.M_ElementalStrikeWave");
	const TCHAR* WaveArcsPath = TEXT("/Game/Characters/Weapons/FX/NS_ElementalWaveArcs.NS_ElementalWaveArcs");
	const TCHAR* WaveSparksPath = TEXT("/Game/Characters/Weapons/FX/NS_ElementalWaveSparks.NS_ElementalWaveSparks");
	const TCHAR* WaveImpactPath = TEXT("/Game/Characters/Weapons/FX/NS_ElementalWaveImpact.NS_ElementalWaveImpact");
	const TCHAR* FallbackLightningPath = TEXT("/Game/Characters/Weapons/FX/NS_SwordLightning.NS_SwordLightning");
	const TCHAR* FallbackSparksPath = TEXT("/Game/Characters/Weapons/FX/NS_SwordSparks.NS_SwordSparks");

	constexpr float WaveArcAnglesDeg[] = { -36.0f, -18.0f, 0.0f, 18.0f, 36.0f };
	constexpr float WaveBladeOffsetZ = -35.0f;
	constexpr float WaveFloorOffsetZ = -170.0f;
	constexpr float WaveLightOffsetZ = 35.0f;
	constexpr float WaveLightPeakIntensity = 140.0f;

	bool IsWaveBlockedByClosedDoor(UWorld* World, const FVector& Start, const FVector& End)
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

	float ComputeRayBoxHitFraction(const FBox& Box, const FVector& Start, const FVector& End)
	{
		const FVector Dir = End - Start;
		double TMin = 0.0;
		double TMax = 1.0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Dir[Axis]) < UE_KINDA_SMALL_NUMBER)
			{
				if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
				{
					return 1.0f;
				}
			}
			else
			{
				const double InvD = 1.0 / Dir[Axis];
				double T1 = (Box.Min[Axis] - Start[Axis]) * InvD;
				double T2 = (Box.Max[Axis] - Start[Axis]) * InvD;
				if (T1 > T2)
				{
					Swap(T1, T2);
				}
				TMin = FMath::Max(TMin, T1);
				TMax = FMath::Min(TMax, T2);
				if (TMin > TMax)
				{
					return 1.0f;
				}
			}
		}
		return static_cast<float>(FMath::Clamp(TMin, 0.0, 1.0));
	}
}

AGrimVaultElementalStrikeWave::AGrimVaultElementalStrikeWave()
{
	PrimaryActorTick.bCanEverTick = true;

	PlaneMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(WavePlanePath));
	WaveMaterialAsset = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(WaveMaterialPath));
	WaveArcsAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(WaveArcsPath));
	WaveSparksAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(WaveSparksPath));
	WaveImpactAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(WaveImpactPath));
	FallbackLightningAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(FallbackLightningPath));
	FallbackSparksAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(FallbackSparksPath));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	auto SetupWavePlane = [this](const TCHAR* Name, float ZOffset) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetRelativeLocation(FVector(0.0f, 0.0f, ZOffset));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetReceivesDecals(false);
		return Comp;
	};

	WaveMesh = SetupWavePlane(TEXT("WaveMesh"), WaveBladeOffsetZ);
	FloorWaveMesh = SetupWavePlane(TEXT("FloorWaveMesh"), WaveFloorOffsetZ);

	WaveLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("WaveLight"));
	WaveLight->SetupAttachment(RootComponent);
	WaveLight->SetRelativeLocation(FVector(StartRadius, 0.0f, WaveLightOffsetZ));
	WaveLight->SetIntensityUnits(ELightUnits::Candelas);
	WaveLight->SetIntensity(WaveLightPeakIntensity);
	WaveLight->SetLightColor(FLinearColor(0.35f, 0.72f, 1.0f));
	WaveLight->SetAttenuationRadius(680.0f);
	WaveLight->SetCastShadows(false);
	WaveLight->SetVolumetricScatteringIntensity(2.0f);
	WaveLight->SetIndirectLightingIntensity(0.8f);
}

void AGrimVaultElementalStrikeWave::Configure(AGrimVaultCharacter* InHero, const FVector& InDirection,
	float InBaseDamage, float InMaxRadius, float InHalfAngleDeg, float InDuration)
{
	HeroOwner = InHero;
	WaveOrigin = GetActorLocation();
	WaveDirection = FVector(InDirection.X, InDirection.Y, 0.0).GetSafeNormal();
	if (WaveDirection.IsNearlyZero())
	{
		WaveDirection = FVector::ForwardVector;
	}
	BaseDamage = FMath::Max(0.0f, InBaseDamage);
	MaxRadius = FMath::Max(StartRadius + 40.0f, InMaxRadius);
	HalfAngleRad = FMath::DegreesToRadians(FMath::Clamp(InHalfAngleDeg, 5.0f, 135.0f));
	WaveDuration = FMath::Max(0.05f, InDuration);

	SetActorRotation(WaveDirection.Rotation());

	// Engine Plane is 100x100 uu centered at origin; scale 1.15x beyond MaxRadius so electric crackle never clips the edge.
	const float PlaneScale = (MaxRadius * 1.15f) / 50.0f;
	if (WaveMesh)
	{
		WaveMesh->SetRelativeScale3D(FVector(PlaneScale, PlaneScale, 1.0f));
	}
	if (FloorWaveMesh)
	{
		FloorWaveMesh->SetRelativeScale3D(FVector(PlaneScale, PlaneScale, 1.0f));
	}
	if (WaveMID)
	{
		WaveMID->SetVectorParameterValue(TEXT("WaveOrigin"), FLinearColor(WaveOrigin.X, WaveOrigin.Y, WaveOrigin.Z, 0.0f));
		WaveMID->SetVectorParameterValue(TEXT("WaveForward"), FLinearColor(WaveDirection.X, WaveDirection.Y, 0.0f, 0.0f));
		WaveMID->SetScalarParameterValue(TEXT("MaxRadius"), MaxRadius);
		WaveMID->SetScalarParameterValue(TEXT("HalfAngleRad"), HalfAngleRad);
	}
}

void AGrimVaultElementalStrikeWave::BeginPlay()
{
	Super::BeginPlay();

	WaveOrigin = GetActorLocation();
	if (WaveDirection.IsNearlyZero())
	{
		WaveDirection = GetActorForwardVector().GetSafeNormal2D();
	}

	if (UStaticMesh* PlaneMesh = PlaneMeshAsset.LoadSynchronous())
	{
		if (WaveMesh)
		{
			WaveMesh->SetStaticMesh(PlaneMesh);
		}
		if (FloorWaveMesh)
		{
			FloorWaveMesh->SetStaticMesh(PlaneMesh);
		}
	}

	if (UMaterialInterface* WaveMat = WaveMaterialAsset.LoadSynchronous())
	{
		WaveMID = UMaterialInstanceDynamic::Create(WaveMat, this);
		if (WaveMID)
		{
			WaveMID->SetVectorParameterValue(TEXT("WaveOrigin"), FLinearColor(WaveOrigin.X, WaveOrigin.Y, WaveOrigin.Z, 0.0f));
			WaveMID->SetVectorParameterValue(TEXT("WaveForward"), FLinearColor(WaveDirection.X, WaveDirection.Y, 0.0f, 0.0f));
			WaveMID->SetScalarParameterValue(TEXT("MaxRadius"), MaxRadius);
			WaveMID->SetScalarParameterValue(TEXT("HalfAngleRad"), HalfAngleRad);
			if (WaveMesh)
			{
				WaveMesh->SetMaterial(0, WaveMID);
			}
			if (FloorWaveMesh)
			{
				FloorWaveMesh->SetMaterial(0, WaveMID);
			}
		}
	}

	UNiagaraSystem* ArcsSys = WaveArcsAsset.LoadSynchronous();
	if (!ArcsSys)
	{
		ArcsSys = FallbackLightningAsset.LoadSynchronous();
	}

	UNiagaraSystem* SparksSys = WaveSparksAsset.LoadSynchronous();
	if (!SparksSys)
	{
		SparksSys = FallbackSparksAsset.LoadSynchronous();
	}

	ResolvedImpactSystem = WaveImpactAsset.LoadSynchronous();
	if (!ResolvedImpactSystem)
	{
		ResolvedImpactSystem = FallbackLightningAsset.LoadSynchronous();
	}

	auto SpawnEmitterRing = [this](UNiagaraSystem* System, TArray<TObjectPtr<UNiagaraComponent>>& OutArray, float ZOffset)
	{
		if (!System)
		{
			return;
		}
		for (float AngleDeg : WaveArcAnglesDeg)
		{
			UNiagaraComponent* Comp = NewObject<UNiagaraComponent>(this);
			Comp->SetupAttachment(RootComponent);
			const FVector DirLocal = FRotator(0.0f, AngleDeg, 0.0f).RotateVector(FVector::ForwardVector);
			Comp->SetRelativeLocation(DirLocal * StartRadius + FVector(0.0f, 0.0f, ZOffset));
			Comp->SetRelativeRotation(FRotator(0.0f, AngleDeg, 0.0f));
			Comp->SetAsset(System);
			Comp->SetCastShadow(false);
			Comp->SetAutoActivate(true);
			Comp->RegisterComponent();
			OutArray.Add(Comp);
		}
	};

	SpawnEmitterRing(ArcsSys, ArcComponents, WaveBladeOffsetZ);
	SpawnEmitterRing(SparksSys, SparkComponents, WaveBladeOffsetZ);

	// Trace once per emitter ray angle so traveling arcs/sparks and light stop at walls and closed doors.
	RayMaxDistances.Init(MaxRadius, UE_ARRAY_COUNT(WaveArcAnglesDeg));
	if (UWorld* World = GetWorld())
	{
		const FVector TraceStart = WaveOrigin + FVector(0.0, 0.0, 40.0);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(ElementalWaveRayTrace), false);
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			Query.AddIgnoredActor(*It);
		}
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(WaveArcAnglesDeg); ++Index)
		{
			const FVector RayDir = FRotator(0.0f, WaveArcAnglesDeg[Index], 0.0f).RotateVector(WaveDirection).GetSafeNormal2D();
			const FVector TraceEnd = TraceStart + RayDir * MaxRadius;
			float ClampedDist = MaxRadius;

			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Query))
			{
				ClampedDist = FMath::Min(ClampedDist, static_cast<float>(Hit.Distance));
			}
			for (TActorIterator<AGrimVaultDoor> DoorIt(World); DoorIt; ++DoorIt)
			{
				if (DoorIt->IsClosed())
				{
					const float DoorFrac = ComputeRayBoxHitFraction(DoorIt->GetDoorwayBox(), TraceStart, TraceEnd);
					if (DoorFrac < 1.0f)
					{
						ClampedDist = FMath::Min(ClampedDist, MaxRadius * DoorFrac);
					}
				}
			}
			RayMaxDistances[Index] = FMath::Max(StartRadius, ClampedDist - 20.0f);
		}
	}

	UpdateVisuals(0.0f, 1.0f);
	ApplyWaveHits(0.0f, StartRadius);
	PreviousRadius = StartRadius;
}

void AGrimVaultElementalStrikeWave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ElapsedTime += DeltaSeconds;
	const float RawProgress = FMath::Clamp(ElapsedTime / WaveDuration, 0.0f, 1.0f);
	// Balanced forward sweep so the cone travels smoothly across the room and remains readable.
	const float EasedProgress = FMath::Lerp(RawProgress, 1.0f - FMath::Square(1.0f - RawProgress), 0.35f);
	const float CurrentRadius = FMath::Lerp(StartRadius, MaxRadius, EasedProgress);

	if (ElapsedTime <= WaveDuration)
	{
		ApplyWaveHits(PreviousRadius, CurrentRadius);
		PreviousRadius = CurrentRadius;
	}
	else if (!bFadingOut)
	{
		bFadingOut = true;
		for (UNiagaraComponent* Comp : ArcComponents)
		{
			if (Comp)
			{
				Comp->Deactivate();
			}
		}
		for (UNiagaraComponent* Comp : SparkComponents)
		{
			if (Comp)
			{
				Comp->Deactivate();
			}
		}
	}

	const float FadeAlpha = bFadingOut
		? FMath::Clamp(1.0f - (ElapsedTime - WaveDuration) / FadeOutDuration, 0.0f, 1.0f)
		: 1.0f;

	UpdateVisuals(EasedProgress, FadeAlpha);

	if (ElapsedTime >= WaveDuration + FadeOutDuration)
	{
		Destroy();
	}
}

void AGrimVaultElementalStrikeWave::UpdateVisuals(float Progress, float Opacity)
{
	const float CurrentRadius = FMath::Lerp(StartRadius, MaxRadius, Progress);

	if (WaveMID)
	{
		WaveMID->SetScalarParameterValue(TEXT("WaveProgress"), Progress);
		WaveMID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	}

	auto UpdateRing = [this, CurrentRadius](const TArray<TObjectPtr<UNiagaraComponent>>& Components, float ZOffset)
	{
		for (int32 Index = 0; Index < Components.Num() && Index < UE_ARRAY_COUNT(WaveArcAnglesDeg); ++Index)
		{
			if (UNiagaraComponent* Comp = Components[Index])
			{
				const float MaxRayDist = RayMaxDistances.IsValidIndex(Index) ? RayMaxDistances[Index] : MaxRadius;
				const float ClampedRadius = FMath::Min(CurrentRadius, MaxRayDist);
				const FVector DirLocal = FRotator(0.0f, WaveArcAnglesDeg[Index], 0.0f).RotateVector(FVector::ForwardVector);
				Comp->SetRelativeLocation(DirLocal * ClampedRadius + FVector(0.0f, 0.0f, ZOffset));
				if (CurrentRadius >= MaxRayDist && Comp->IsActive())
				{
					Comp->Deactivate();
				}
			}
		}
	};

	if (!bFadingOut)
	{
		UpdateRing(ArcComponents, WaveBladeOffsetZ);
		UpdateRing(SparkComponents, WaveBladeOffsetZ);
	}

	if (WaveLight)
	{
		const float CenterMaxDist = RayMaxDistances.IsValidIndex(2) ? RayMaxDistances[2] : MaxRadius;
		const float LightRadius = FMath::Min(CurrentRadius, CenterMaxDist);
		const float Flicker = 0.72f + 0.28f * FMath::PerlinNoise1D(ElapsedTime * 42.0f)
			+ FMath::Max(0.0f, FMath::PerlinNoise1D(ElapsedTime * 27.0f + 5.0f) - 0.15f);
		const float Intensity = WaveLightPeakIntensity * Opacity * FMath::Max(0.25f, Flicker);
		WaveLight->SetRelativeLocation(FVector(LightRadius, 0.0f, WaveLightOffsetZ));
		WaveLight->SetIntensity(Intensity);
		WaveLight->SetVisibility(Intensity > 0.1f);
	}
}

void AGrimVaultElementalStrikeWave::ApplyWaveHits(float PrevRadius, float CurrentRadius)
{
	UWorld* World = GetWorld();
	AGrimVaultCharacter* Hero = HeroOwner.Get();
	if (!World || !Hero || BaseDamage <= 0.0f)
	{
		return;
	}

	const FVector TraceStart = WaveOrigin + FVector(0.0, 0.0, 40.0);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ElementalStrikeWaveHit), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}

	const float MinCheckRadius = FMath::Max(0.0f, PrevRadius - 140.0f);

	for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
	{
		AGrimVaultEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || HitEnemies.Contains(Enemy))
		{
			continue;
		}

		FVector ToEnemy = Enemy->GetActorLocation() - WaveOrigin;
		ToEnemy.Z = 0.0;
		const double Dist = ToEnemy.Size();
		const float EnemyRadius = Enemy->GetCapsuleComponent() ? Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() : 84.0f;

		if ((Dist - EnemyRadius) > CurrentRadius || (Dist + EnemyRadius) < MinCheckRadius)
		{
			continue;
		}

		if (Dist > 190.0)
		{
			const double Dot = FMath::Clamp(FVector::DotProduct(WaveDirection, ToEnemy / Dist), -1.0, 1.0);
			const double Angle = FMath::Acos(Dot);
			const double AngularMargin = FMath::Atan2(static_cast<double>(EnemyRadius) * 0.6, Dist);
			if (Angle > (HalfAngleRad + AngularMargin))
			{
				continue;
			}
		}

		const FVector TraceEnd = Enemy->GetActorLocation() + FVector(0.0, 0.0, 40.0);
		if (IsWaveBlockedByClosedDoor(World, TraceStart, TraceEnd))
		{
			continue;
		}

		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Query))
		{
			continue;
		}

		HitEnemies.Add(Enemy);

		bool bCrit = false;
		const UGrimVaultStatsComponent* Stats = Hero->GetStats();
		if (Stats)
		{
			bCrit = Stats->RollCrit();
		}
		const float FinalDamage = BaseDamage * (bCrit && Stats ? Stats->GetCritMultiplier() : 1.0f);
		Enemy->ApplyDamage(FinalDamage, Hero, bCrit, EGrimVaultDamageType::Lightning);

		if (ResolvedImpactSystem)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ResolvedImpactSystem, TraceEnd,
				WaveDirection.Rotation(), FVector(1.25f), true, true);
		}

		UE_LOG(LogTemp, Log, TEXT("Elemental Strike hit %s for %.1f lightning damage%s (Life: %.1f / %.1f)"),
			*Enemy->GetDisplayName().ToString(), FinalDamage, bCrit ? TEXT(" (CRIT)") : TEXT(""),
			Enemy->GetHealth(), Enemy->GetMaxHealth());
	}
}
