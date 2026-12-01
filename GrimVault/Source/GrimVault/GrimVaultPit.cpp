// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPit.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GrimVaultAudio.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

AGrimVaultPit::AGrimVaultPit()
{
	PrimaryActorTick.bCanEverTick = true;

	StairsMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Dungeon/Cathedral/StairsDown/SM_Cathedral_StairsDown.SM_Cathedral_StairsDown")));
	Collection = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/Game/Dungeon/MPC_Dungeon.MPC_Dungeon")));
	EmbersSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/NS_TorchEmbers.NS_TorchEmbers")));

	SurfaceLightIntensity = 0.0f;

	InnerLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InnerLight"));
	InnerLight->SetupAttachment(Mesh);
	InnerLight->SetIntensityUnits(ELightUnits::Candelas);
	InnerLight->SetUseTemperature(false);
	InnerLight->SetSourceRadius(40.0f);
	InnerLight->SetCastShadows(true);
	InnerLight->SetVolumetricScatteringIntensity(5.0f);
	InnerLight->SetIndirectLightingIntensity(1.2f);
	InnerLight->MaxDrawDistance = 6500.0f;
	InnerLight->MaxDistanceFadeRange = 1000.0f;

	RimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(Mesh);
	RimLight->SetIntensityUnits(ELightUnits::Candelas);
	RimLight->SetUseTemperature(false);
	RimLight->SetSourceRadius(55.0f);
	RimLight->SetCastShadows(false);
	RimLight->SetVolumetricScatteringIntensity(3.0f);
	RimLight->SetIndirectLightingIntensity(0.6f);
	RimLight->MaxDrawDistance = 6500.0f;
	RimLight->MaxDistanceFadeRange = 1000.0f;

	Embers = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Embers"));
	Embers->SetupAttachment(Mesh);
	Embers->SetAutoActivate(true);
	Embers->SetCastShadow(false);
}

void AGrimVaultPit::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	InnerLight->SetRelativeLocation(FVector(HoleCentre.X, HoleCentre.Y, -InnerDepth));
	InnerLight->SetLightColor(GlowColor);
	InnerLight->SetIntensity(InnerIntensity);
	InnerLight->SetAttenuationRadius(InnerRadius);

	RimLight->SetRelativeLocation(FVector(HoleCentre.X, HoleCentre.Y, RimHeight));
	RimLight->SetLightColor(GlowColor);
	RimLight->SetIntensity(RimIntensity);
	RimLight->SetAttenuationRadius(RimRadius);

	Embers->SetRelativeLocation(FVector(HoleCentre.X, HoleCentre.Y, -EmbersDepth));
	Embers->SetRelativeScale3D(EmbersScale);
	if (UNiagaraSystem* Asset = EmbersSystem.LoadSynchronous())
	{
		if (Embers->GetAsset() != Asset)
		{
			Embers->SetAsset(Asset);
		}
	}

	SetFloorHole();
}

void AGrimVaultPit::BeginPlay()
{
	Super::BeginPlay();
	SetFloorHole();
	PitAudio = GrimVaultAudio::SpawnLoopAttached(InnerLight, EGrimVaultSound::AmbPitLoop,
		EGrimVaultAttenuation::PitAmbient, 0.65f, 6.0f);
}

void AGrimVaultPit::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const float Wave = 0.75f * FMath::Sin(Time * UE_TWO_PI / PulsePeriod) + 0.25f * FMath::PerlinNoise1D(Time * 1.6f);
	const float Scale = FMath::Max(0.2f, 1.0f + PulseDepth * Wave);
	InnerLight->SetIntensity(InnerIntensity * Scale);
	RimLight->SetIntensity(RimIntensity * Scale);
}

void AGrimVaultPit::SetFloorHole()
{
	if (UMaterialParameterCollection* Asset = Collection.LoadSynchronous())
	{
		const FTransform& MeshTransform = Mesh->GetComponentTransform();
		const FVector Centre = MeshTransform.TransformPosition(FVector(HoleCentre, 0.0f));
		const FVector Extent = MeshTransform.TransformVector(FVector(HoleExtent, 0.0f)).GetAbs();
		UKismetMaterialLibrary::SetVectorParameterValue(this, Asset, TEXT("PitHole"),
			FLinearColor(Centre.X, Centre.Y, Extent.X, Extent.Y));
	}
}
