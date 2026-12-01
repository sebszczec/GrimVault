// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultLavaPool.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultAudio.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultDoor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	const TCHAR* LavaPoolMaterialPath = TEXT("/Game/Characters/FireGolem/FX/M_LavaPool_Decal.M_LavaPool_Decal");
	const TCHAR* LavaPoolEmbersPath = TEXT("/Game/Characters/FireGolem/FX/NS_LavaPoolEmbers.NS_LavaPoolEmbers");

	// Shared per-world cooldown so overlapping lava trail segments never stack burst damage.
	TWeakObjectPtr<UWorld> GLastLavaPoolDamageWorld;
	double GLastLavaPoolDamageTime = -1000.0;

	bool IsPoolBlockedByClosedDoor(UWorld* World, const FVector& Start, const FVector& End)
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

AGrimVaultLavaPool::AGrimVaultLavaPool()
{
	PrimaryActorTick.bCanEverTick = true;

	DecalMaterialAsset = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(LavaPoolMaterialPath));
	EmbersSystemAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(LavaPoolEmbersPath));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	PoolDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("PoolDecal"));
	PoolDecal->SetupAttachment(RootComponent);
	PoolDecal->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	PoolDecal->DecalSize = FVector(40.0f, PoolRadius, PoolRadius);
	PoolDecal->FadeScreenSize = 0.0f;

	AmbientFX = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AmbientFX"));
	AmbientFX->SetupAttachment(RootComponent);
	AmbientFX->SetRelativeLocation(FVector(0.0f, 0.0f, 8.0f));
	AmbientFX->SetCastShadow(false);
	AmbientFX->SetAutoActivate(false);

	PoolLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PoolLight"));
	PoolLight->SetupAttachment(RootComponent);
	PoolLight->SetRelativeLocation(FVector(0.0f, 0.0f, 55.0f));
	PoolLight->SetIntensityUnits(ELightUnits::Candelas);
	PoolLight->SetIntensity(0.0f);
	PoolLight->SetLightColor(FLinearColor(1.0f, 0.28f, 0.04f));
	PoolLight->SetAttenuationRadius(260.0f);
	PoolLight->SetCastShadows(false);
	PoolLight->SetVolumetricScatteringIntensity(1.0f);
	PoolLight->SetIndirectLightingIntensity(0.6f);

	LightNoisePhase = FMath::FRandRange(0.0f, 100.0f);
}

void AGrimVaultLavaPool::Configure(AActor* InInstigator, float InRadius, float InLightIntensity, float InGrowDuration, float InDamageScale)
{
	InstigatorActor = InInstigator;
	DamageScale = FMath::Max(0.0f, InDamageScale);
	PoolRadius = FMath::Max(30.0f, InRadius);
	LightIntensity = FMath::Max(0.0f, InLightIntensity);
	GrowDuration = FMath::Max(0.05f, InGrowDuration);
	if (PoolDecal)
	{
		PoolDecal->DecalSize = FVector(40.0f, PoolRadius, PoolRadius);
	}
	if (AmbientFX)
	{
		AmbientFX->SetRelativeScale3D(FVector(PoolRadius / 150.0f));
	}
}

void AGrimVaultLavaPool::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInterface* BaseMat = DecalMaterialAsset.LoadSynchronous())
	{
		PoolDecalMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		if (PoolDecal && PoolDecalMID)
		{
			PoolDecal->SetDecalMaterial(PoolDecalMID);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("AGrimVaultLavaPool missing material: %s"), LavaPoolMaterialPath);
	}

	if (UNiagaraSystem* Embers = EmbersSystemAsset.LoadSynchronous())
	{
		if (AmbientFX)
		{
			AmbientFX->SetAsset(Embers);
			AmbientFX->Activate(true);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("AGrimVaultLavaPool missing Niagara system: %s"), LavaPoolEmbersPath);
	}

	UpdateVisuals();

	if (const UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		bool bNearbyAudio = false;
		const FVector MyLoc = GetActorLocation();
		for (TActorIterator<AGrimVaultLavaPool> It(World); It; ++It)
		{
			const AGrimVaultLavaPool* Other = *It;
			if (Other && Other != this && Other->HasActiveAudio() && FVector::Dist2D(MyLoc, Other->GetActorLocation()) < 260.0)
			{
				bNearbyAudio = true;
				break;
			}
		}
		if (!bNearbyAudio)
		{
			LavaAudio = GrimVaultAudio::SpawnLoopAttached(RootComponent, EGrimVaultSound::GolemLavaPoolLoop,
				EGrimVaultAttenuation::CloseAmbient, 0.55f, 5.0f);
		}
	}
}

bool AGrimVaultLavaPool::HasActiveAudio() const
{
	return LavaAudio && LavaAudio->IsPlaying();
}

void AGrimVaultLavaPool::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ElapsedTime += DeltaSeconds;
	const float ActiveEnd = GrowDuration + ActiveDuration;
	const float TotalDuration = ActiveEnd + CoolDuration;

	if (ElapsedTime >= GrowDuration && ElapsedTime < ActiveEnd)
	{
		DamageTimer -= DeltaSeconds;
		if (DamageTimer <= 0.0f)
		{
			DamageTimer = DamageInterval;
			ApplyPoolDamage();
		}
	}
	else if (ElapsedTime >= ActiveEnd && !bCoolingStarted)
	{
		bCoolingStarted = true;
		if (AmbientFX)
		{
			AmbientFX->Deactivate();
		}
		if (LavaAudio && LavaAudio->IsPlaying())
		{
			LavaAudio->FadeOut(CoolDuration, 0.0f);
		}
	}

	UpdateVisuals();

	if (ElapsedTime >= TotalDuration)
	{
		Destroy();
	}
}

void AGrimVaultLavaPool::ApplyPoolDamage()
{
	UWorld* World = GetWorld();
	if (!World || DamagePerTick <= 0.0f)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (GLastLavaPoolDamageWorld.Get() == World && Now >= GLastLavaPoolDamageTime && (Now - GLastLavaPoolDamageTime) < DamageInterval)
	{
		return;
	}

	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Hero || !Hero->IsAlive() || Hero->IsFlying())
	{
		return;
	}

	const FVector PoolLoc = GetActorLocation();
	const FVector HeroLoc = Hero->GetActorLocation();
	if (FMath::Abs(HeroLoc.Z - PoolLoc.Z) > 250.0)
	{
		return;
	}
	if (FVector::Dist2D(PoolLoc, HeroLoc) > PoolRadius + 30.0)
	{
		return;
	}

	const FVector TraceStart = PoolLoc + FVector(0.0, 0.0, 30.0);
	const FVector TraceEnd = HeroLoc + FVector(0.0, 0.0, 40.0);
	if (IsPoolBlockedByClosedDoor(World, TraceStart, TraceEnd))
	{
		return;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(LavaPoolDamage), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Query))
	{
		return;
	}

	if (Hero->ApplyDamage(DamagePerTick * DamageScale, InstigatorActor.Get() ? InstigatorActor.Get() : this, EGrimVaultDamageType::Fire))
	{
		GLastLavaPoolDamageWorld = World;
		GLastLavaPoolDamageTime = Now;
	}
}

void AGrimVaultLavaPool::UpdateVisuals()
{
	const float ActiveEnd = GrowDuration + ActiveDuration;
	float GrowAlpha = 1.0f;
	float HeatAlpha = 1.0f;
	float Opacity = 1.0f;
	float LightScale = 1.0f;

	if (ElapsedTime < GrowDuration)
	{
		const float U = FMath::Clamp(ElapsedTime / FMath::Max(GrowDuration, 0.01f), 0.0f, 1.0f);
		GrowAlpha = FMath::SmoothStep(0.0f, 1.0f, U);
		LightScale = GrowAlpha;
	}
	else if (ElapsedTime >= ActiveEnd)
	{
		const float CoolFrac = FMath::Clamp((ElapsedTime - ActiveEnd) / FMath::Max(CoolDuration, 0.01f), 0.0f, 1.0f);
		HeatAlpha = FMath::Clamp(1.0f - CoolFrac * 1.25f, 0.0f, 1.0f);
		Opacity = FMath::Clamp(1.0f - FMath::SmoothStep(0.35f, 1.0f, CoolFrac), 0.0f, 1.0f);
		LightScale = HeatAlpha;
	}

	if (PoolDecalMID)
	{
		PoolDecalMID->SetScalarParameterValue(TEXT("GrowAlpha"), GrowAlpha);
		PoolDecalMID->SetScalarParameterValue(TEXT("HeatAlpha"), HeatAlpha);
		PoolDecalMID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	}

	if (PoolLight)
	{
		const float Flicker = 0.86f + 0.14f * FMath::PerlinNoise1D(ElapsedTime * 7.5f + LightNoisePhase);
		const float Intensity = LightIntensity * LightScale * Flicker;
		PoolLight->SetIntensity(Intensity);
		PoolLight->SetVisibility(Intensity > 0.05f);
	}
}
