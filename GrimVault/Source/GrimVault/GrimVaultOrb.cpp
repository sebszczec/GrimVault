// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultOrb.h"

#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GrimVaultCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FLinearColor HealthColor(1.0f, 0.04f, 0.04f);
	const FLinearColor ManaColor(0.08f, 0.25f, 1.0f);
	constexpr float OrbScale = 0.35f; // The engine sphere is 100 uu across.
}

AGrimVaultOrb::AGrimVaultOrb()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(RootComponent);
	Trigger->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight));
	Trigger->SetSphereRadius(90.0f);
	Trigger->SetCollisionProfileName(TEXT("OverlapOnlyPawn"));
	Trigger->SetGenerateOverlapEvents(true);

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);
	Visual->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight));
	Visual->SetRelativeScale3D(FVector(OrbScale));
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		Visual->SetStaticMesh(SphereMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BaseMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BaseMaterial.Succeeded())
	{
		Visual->SetMaterial(0, BaseMaterial.Object);
	}

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(RootComponent);
	Glow->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(12.0f);
	Glow->SetAttenuationRadius(320.0f);
	Glow->SetCastShadows(false);
}

void AGrimVaultOrb::Configure(EGrimVaultOrbType InType, float InAmount)
{
	Type = InType;
	Amount = FMath::Max(1.0f, InAmount);
	ApplyLook();
}

void AGrimVaultOrb::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInterface* Base = Visual->GetMaterial(0))
	{
		VisualMID = UMaterialInstanceDynamic::Create(Base, this);
		Visual->SetMaterial(0, VisualMID);
	}
	ApplyLook();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AGrimVaultOrb::OnPickupOverlap);
	Age = FMath::FRandRange(0.0f, 6.0f);

	// A hero standing where the orb appears has already "entered" the trigger.
	TArray<AActor*> Inside;
	Trigger->GetOverlappingActors(Inside, AGrimVaultCharacter::StaticClass());
	for (AActor* Other : Inside)
	{
		TryCollect(Other);
	}
}

void AGrimVaultOrb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Age += DeltaSeconds;
	Visual->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight + BobAmplitude * FMath::Sin(Age * 2.5f)));
}

void AGrimVaultOrb::ApplyLook()
{
	const FLinearColor Color = Type == EGrimVaultOrbType::Health ? HealthColor : ManaColor;
	if (VisualMID)
	{
		// BasicShapeMaterial exposes its tint as "Color"; the emissive-looking boost keeps it readable in the dark.
		VisualMID->SetVectorParameterValue(TEXT("Color"), Color * 4.0f);
	}
	if (Glow)
	{
		Glow->SetLightColor(Color);
	}
}

void AGrimVaultOrb::OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	TryCollect(OtherActor);
}

void AGrimVaultOrb::TryCollect(AActor* Other)
{
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(Other);
	if (!Hero || !Hero->IsAlive() || IsActorBeingDestroyed())
	{
		return;
	}

	if (Type == EGrimVaultOrbType::Health)
	{
		if (Hero->GetHealth() >= Hero->GetMaxHealth())
		{
			return;
		}
		Hero->ModifyHealth(Amount);
	}
	else
	{
		if (Hero->GetMana() >= Hero->GetMaxMana())
		{
			return;
		}
		Hero->ModifyMana(Amount);
	}
	Destroy();
}
