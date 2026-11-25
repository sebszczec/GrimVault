// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPit.h"

#include "Components/PointLightComponent.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

AGrimVaultPit::AGrimVaultPit()
{
	PrimaryActorTick.bCanEverTick = true;
	Collection = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/Game/Dungeon/MPC_Dungeon.MPC_Dungeon")));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	InnerLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InnerLight"));
	InnerLight->SetupAttachment(RootComponent);
	InnerLight->SetIntensityUnits(ELightUnits::Candelas);
	InnerLight->SetAttenuationRadius(450.0f);
	InnerLight->SetSourceRadius(40.0f);
	InnerLight->SetCastShadows(true);

	// Shadowless, so it reaches the rim and floor around the mouth instead of being cut off by the slab.
	RimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(RootComponent);
	RimLight->SetIntensityUnits(ELightUnits::Candelas);
	RimLight->SetSourceRadius(60.0f);
	RimLight->SetCastShadows(false);
}

void AGrimVaultPit::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	InnerLight->SetRelativeLocation(FVector(0.0f, 0.0f, -InnerDepth));
	InnerLight->SetLightColor(Color);
	InnerLight->SetIntensity(InnerIntensity);
	RimLight->SetRelativeLocation(FVector(0.0f, 0.0f, RimHeight));
	RimLight->SetLightColor(Color);
	RimLight->SetIntensity(RimIntensity);
	RimLight->SetAttenuationRadius(RimRadius);
	SetFloorHole();
}

void AGrimVaultPit::BeginPlay()
{
	Super::BeginPlay();
	SetFloorHole();
}

void AGrimVaultPit::SetFloorHole()
{
	if (UMaterialParameterCollection* Asset = Collection.LoadSynchronous())
	{
		const FVector Location = GetActorLocation();
		UKismetMaterialLibrary::SetVectorParameterValue(this, Asset, TEXT("PitHole"),
			FLinearColor(Location.X, Location.Y, HoleRadius, 0.0f));
	}
}

void AGrimVaultPit::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// A slow breath with a little noise, about -1..1.
	const float Wave = 0.8f * FMath::Sin(Time * UE_TWO_PI / PulsePeriod) + 0.2f * FMath::PerlinNoise1D(Time * 1.7f);
	const float Scale = FMath::Max(0.0f, 1.0f + Pulse * Wave);
	InnerLight->SetIntensity(InnerIntensity * Scale);
	RimLight->SetIntensity(RimIntensity * Scale);
}
