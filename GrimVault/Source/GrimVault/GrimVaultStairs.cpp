// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultStairs.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogGrimVaultStairs, Log, All);

AGrimVaultStairs::AGrimVaultStairs()
{
	StairsMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Dungeon/Cathedral/StairsUp/SM_Cathedral_StairsUp.SM_Cathedral_StairsUp")));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	SurfaceLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SurfaceLight"));
	SurfaceLight->SetupAttachment(Mesh);
	SurfaceLight->SetIntensityUnits(ELightUnits::Candelas);
	SurfaceLight->SetUseTemperature(false);
	SurfaceLight->SetSourceRadius(45.0f);
	SurfaceLight->SetCastShadows(true);
	SurfaceLight->SetVolumetricScatteringIntensity(2.5f);
	SurfaceLight->SetIndirectLightingIntensity(0.8f);
	SurfaceLight->MaxDrawDistance = 6500.0f;
	SurfaceLight->MaxDistanceFadeRange = 1000.0f;
}

void AGrimVaultStairs::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UStaticMesh* Asset = StairsMesh.LoadSynchronous();
	if (!Asset)
	{
		UE_LOG(LogGrimVaultStairs, Warning, TEXT("Asset not found: %s (run ue_build_prop.py)"), *StairsMesh.ToString());
	}
	Mesh->SetStaticMesh(Asset);
	Mesh->SetRelativeRotation(FRotator(0.0f, MeshYaw, 0.0f));

	SurfaceLight->SetRelativeLocation(SurfaceLightOffset);
	SurfaceLight->SetLightColor(SurfaceLightColor);
	SurfaceLight->SetAttenuationRadius(SurfaceLightRadius);
	SurfaceLight->SetIntensity(SurfaceLightIntensity);
	SurfaceLight->SetVisibility(SurfaceLightIntensity > 0.0f);
}

FVector AGrimVaultStairs::GetFootDirection() const
{
	return Mesh->GetForwardVector();
}

FBox AGrimVaultStairs::GetFootprint() const
{
	return Mesh->Bounds.GetBox();
}
