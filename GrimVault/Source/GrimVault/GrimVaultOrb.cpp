// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultOrb.h"

#include "Components/DecalComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GrimVaultAudio.h"
#include "GrimVaultCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogGrimVaultOrb, Log, All);

namespace
{
	// Cathedral palette: deep crimson-ember for Life, arcane blue (#4A88E8) for Mana.
	const FLinearColor HealthLightColor(0.88f, 0.09f, 0.04f);
	const FLinearColor ManaLightColor(0.20f, 0.52f, 1.0f);

	constexpr float BaseCoreScale = 0.36f; // Engine sphere is 100 uu across -> 36 uu core diameter.
	constexpr float BaseLightIntensity = 14.0f;
	constexpr float CollectBurstDuration = 0.08f;
	constexpr float CollectPullDuration = 0.22f;
	constexpr float CollectLightFadeDuration = 0.36f;
	constexpr float CollectDestroyDelay = 0.75f;

	FMaterialSpriteElement MakeHaloCard(UMaterialInterface* Material, float Size)
	{
		FMaterialSpriteElement Element;
		Element.Material = Material;
		Element.bSizeIsInScreenSpace = false;
		Element.BaseSizeX = Size;
		Element.BaseSizeY = Size;
		return Element;
	}

	template <typename T>
	T* LoadOrbAsset(const TSoftObjectPtr<T>& Path)
	{
		T* Asset = Path.LoadSynchronous();
		if (!Asset)
		{
			UE_LOG(LogGrimVaultOrb, Warning, TEXT("Missing orb asset: %s (run ue_build_orbs.py)"), *Path.ToString());
		}
		return Asset;
	}
}

AGrimVaultOrb::AGrimVaultOrb()
{
	PrimaryActorTick.bCanEverTick = true;

	HealthCageMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/SM_OrbCage_Health.SM_OrbCage_Health")));
	ManaCageMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/SM_OrbCage_Mana.SM_OrbCage_Mana")));
	HealthCoreMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/MI_OrbCore_Health.MI_OrbCore_Health")));
	ManaCoreMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/MI_OrbCore_Mana.MI_OrbCore_Mana")));
	HaloMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/M_OrbGlow.M_OrbGlow")));
	GroundDecalMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/M_OrbGroundDecal.M_OrbGroundDecal")));
	HealthAmbientSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/NS_OrbHealth_Ambient.NS_OrbHealth_Ambient")));
	ManaAmbientSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/NS_OrbMana_Ambient.NS_OrbMana_Ambient")));
	HealthBurstSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/NS_OrbHealth_Burst.NS_OrbHealth_Burst")));
	ManaBurstSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/Orbs/NS_OrbMana_Burst.NS_OrbMana_Burst")));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(RootComponent);
	Trigger->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight));
	Trigger->SetSphereRadius(95.0f);
	Trigger->SetCollisionProfileName(TEXT("OverlapOnlyPawn"));
	Trigger->SetGenerateOverlapEvents(true);

	FloorDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("FloorDecal"));
	FloorDecal->SetupAttachment(RootComponent);
	FloorDecal->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	FloorDecal->DecalSize = FVector(65.0f, 72.0f, 72.0f);
	FloorDecal->FadeScreenSize = 0.0f;

	HoverPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HoverPivot"));
	HoverPivot->SetupAttachment(RootComponent);
	HoverPivot->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight));

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(HoverPivot);
	Visual->SetRelativeScale3D(FVector(BaseCoreScale));
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		Visual->SetStaticMesh(SphereMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FallbackMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (FallbackMaterial.Succeeded())
	{
		Visual->SetMaterial(0, FallbackMaterial.Object);
	}

	Cage = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cage"));
	Cage->SetupAttachment(HoverPivot);
	Cage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cage->SetCastShadow(false);

	Halo = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Halo"));
	Halo->SetupAttachment(HoverPivot);
	Halo->SetCastShadow(false);

	AmbientFX = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AmbientFX"));
	AmbientFX->SetupAttachment(HoverPivot);
	AmbientFX->SetCastShadow(false);
	AmbientFX->SetAutoActivate(false);

	BurstFX = CreateDefaultSubobject<UNiagaraComponent>(TEXT("BurstFX"));
	BurstFX->SetupAttachment(RootComponent);
	BurstFX->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight));
	BurstFX->SetCastShadow(false);
	BurstFX->SetAutoActivate(false);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(HoverPivot);
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(BaseLightIntensity);
	Glow->SetAttenuationRadius(340.0f);
	Glow->SetCastShadows(false);
	Glow->SetVolumetricScatteringIntensity(1.8f);
	Glow->SetIndirectLightingIntensity(0.8f);
}

void AGrimVaultOrb::Configure(EGrimVaultOrbType InType, float InAmount)
{
	Type = InType;
	Amount = FMath::Max(1.0f, InAmount);
	ApplyLook();

	if (HasActorBegunPlay() && !bCollecting && Trigger)
	{
		TArray<AActor*> Inside;
		Trigger->GetOverlappingActors(Inside, AGrimVaultCharacter::StaticClass());
		for (AActor* Other : Inside)
		{
			TryCollect(Other);
		}
	}
}

void AGrimVaultOrb::BeginPlay()
{
	Super::BeginPlay();

	Age = FMath::FRandRange(0.0f, 6.0f);
	ApplyLook();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AGrimVaultOrb::OnPickupOverlap);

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

	if (bCollecting)
	{
		TickCollecting(DeltaSeconds);
	}
	else
	{
		TickIdle(DeltaSeconds);
	}
}

void AGrimVaultOrb::TickIdle(float DeltaSeconds)
{
	Age += DeltaSeconds;

	HoverPivot->SetRelativeLocation(FVector(0.0f, 0.0f, HoverHeight + BobAmplitude * FMath::Sin(Age * 2.4f)));

	float Pulse = 1.0f;
	float CoreScale = BaseCoreScale;
	if (Type == EGrimVaultOrbType::Health)
	{
		// Rhythmic double-beat heartbeat (lub-dub) for Life.
		const float Phase = FMath::Fmod(Age * 1.15f, 1.0f);
		const float Lub = FMath::Exp(-FMath::Square((Phase - 0.14f) / 0.065f));
		const float Dub = 0.72f * FMath::Exp(-FMath::Square((Phase - 0.31f) / 0.075f));
		const float Beat = FMath::Clamp(Lub + Dub, 0.0f, 1.0f);
		Pulse = FMath::Lerp(0.88f, 1.28f, Beat);
		CoreScale = BaseCoreScale * FMath::Lerp(0.96f, 1.05f, Beat);

		Cage->SetRelativeRotation(FRotator(FMath::Sin(Age * 1.4f) * 6.0f, Age * 38.0f, 0.0f));
	}
	else
	{
		// Smooth arcane breathing + armillary precession for Mana.
		const float Breath = 0.5f + 0.5f * FMath::Sin(Age * 2.6f);
		Pulse = FMath::Lerp(0.90f, 1.18f, Breath);
		CoreScale = BaseCoreScale * FMath::Lerp(0.98f, 1.03f, Breath);

		Cage->SetRelativeRotation(FRotator(0.0f, Age * 68.0f, Age * 28.0f));
	}

	Visual->SetRelativeScale3D(FVector(CoreScale));

	if (VisualMID)
	{
		VisualMID->SetScalarParameterValue(TEXT("PulseAmount"), Pulse);
	}
	if (HaloMID)
	{
		HaloMID->SetScalarParameterValue(TEXT("Brightness"), Pulse);
	}
	if (FloorDecalMID)
	{
		FloorDecalMID->SetScalarParameterValue(TEXT("Pulse"), FMath::Lerp(0.85f, 1.15f, (Pulse - 0.88f) / 0.40f));
	}
	if (Glow)
	{
		Glow->SetIntensity(BaseLightIntensity * Pulse);
	}
}

void AGrimVaultOrb::TickCollecting(float DeltaSeconds)
{
	CollectElapsed += DeltaSeconds;

	if (!bBurstStopped && CollectElapsed >= CollectBurstDuration)
	{
		bBurstStopped = true;
		if (BurstFX)
		{
			BurstFX->Deactivate();
		}
	}

	const float T = FMath::Clamp(CollectElapsed / CollectPullDuration, 0.0f, 1.0f);
	if (!bVisualsHidden)
	{
		const float PullAlpha = T * T * T;
		const FVector TargetWorld = CollectingHero.IsValid()
			? CollectingHero->GetActorLocation() + FVector(0.0f, 0.0f, 90.0f)
			: CollectStartWorldLocation + FVector(0.0f, 0.0f, 40.0f);
		HoverPivot->SetWorldLocation(FMath::Lerp(CollectStartWorldLocation, TargetWorld, PullAlpha));

		const float Shrink = FMath::Max(0.0f, 1.0f - T);
		Visual->SetRelativeScale3D(FVector(BaseCoreScale * Shrink));
		Cage->SetRelativeScale3D(FVector(Shrink));
		CollectSpinYaw += DeltaSeconds * FMath::Lerp(90.0f, 720.0f, T);
		Cage->SetRelativeRotation(FRotator(0.0f, CollectSpinYaw, 0.0f));

		if (FloorDecalMID)
		{
			FloorDecalMID->SetScalarParameterValue(TEXT("Opacity"), 0.72f * (1.0f - T));
		}

		if (CollectElapsed >= CollectPullDuration)
		{
			bVisualsHidden = true;
			Visual->SetVisibility(false);
			Cage->SetVisibility(false);
			Halo->SetVisibility(false);
			FloorDecal->SetVisibility(false);
			if (AmbientFX)
			{
				AmbientFX->Deactivate();
			}
		}
	}

	if (Glow)
	{
		float Intensity = 0.0f;
		if (CollectElapsed < 0.10f)
		{
			Intensity = FMath::Lerp(BaseLightIntensity, 36.0f, CollectElapsed / 0.10f);
		}
		else if (CollectElapsed < CollectLightFadeDuration)
		{
			const float FadeAlpha = (CollectElapsed - 0.10f) / (CollectLightFadeDuration - 0.10f);
			Intensity = FMath::Lerp(36.0f, 0.0f, FadeAlpha);
		}
		Glow->SetIntensity(Intensity);
	}

	if (CollectElapsed >= CollectDestroyDelay)
	{
		Destroy();
	}
}

void AGrimVaultOrb::ApplyLook()
{
	const bool bHealth = Type == EGrimVaultOrbType::Health;
	const FLinearColor Color = bHealth ? HealthLightColor : ManaLightColor;

	if (UStaticMesh* CageAsset = LoadOrbAsset(bHealth ? HealthCageMesh : ManaCageMesh))
	{
		Cage->SetStaticMesh(CageAsset);
	}

	if (UMaterialInterface* CoreAsset = LoadOrbAsset(bHealth ? HealthCoreMaterial : ManaCoreMaterial))
	{
		VisualMID = UMaterialInstanceDynamic::Create(CoreAsset, this);
		Visual->SetMaterial(0, VisualMID);
	}
	else if (UMaterialInterface* FallbackMat = Visual->GetMaterial(0))
	{
		VisualMID = UMaterialInstanceDynamic::Create(FallbackMat, this);
		Visual->SetMaterial(0, VisualMID);
		VisualMID->SetVectorParameterValue(TEXT("Color"), Color * 4.0f);
	}

	if (!HaloMID)
	{
		if (UMaterialInterface* HaloAsset = LoadOrbAsset(HaloMaterial))
		{
			HaloMID = UMaterialInstanceDynamic::Create(HaloAsset, this);
			TArray<FMaterialSpriteElement> Elements;
			Elements.Add(MakeHaloCard(HaloMID, 125.0f));
			Halo->SetElements(Elements);
		}
	}
	if (HaloMID)
	{
		HaloMID->SetVectorParameterValue(TEXT("Color"), Color);
		HaloMID->SetScalarParameterValue(TEXT("GlowStrength"), bHealth ? 0.22f : 0.24f);
	}

	if (!FloorDecalMID)
	{
		if (UMaterialInterface* DecalAsset = LoadOrbAsset(GroundDecalMaterial))
		{
			FloorDecalMID = UMaterialInstanceDynamic::Create(DecalAsset, this);
			FloorDecal->SetDecalMaterial(FloorDecalMID);
		}
	}
	if (FloorDecalMID)
	{
		FloorDecalMID->SetVectorParameterValue(TEXT("Color"), Color);
		FloorDecalMID->SetScalarParameterValue(TEXT("Opacity"), 0.72f);
		FloorDecalMID->SetScalarParameterValue(TEXT("SpinSpeed"), bHealth ? -0.25f : 0.45f);
	}

	if (Glow)
	{
		Glow->SetLightColor(Color);
	}

	if (UNiagaraSystem* AmbientAsset = LoadOrbAsset(bHealth ? HealthAmbientSystem : ManaAmbientSystem))
	{
		if (AmbientFX->GetAsset() != AmbientAsset)
		{
			AmbientFX->SetAsset(AmbientAsset);
		}
		if (HasActorBegunPlay() && !bCollecting)
		{
			AmbientFX->Activate(true);
		}
	}

	if (UNiagaraSystem* BurstAsset = LoadOrbAsset(bHealth ? HealthBurstSystem : ManaBurstSystem))
	{
		if (BurstFX->GetAsset() != BurstAsset)
		{
			BurstFX->SetAsset(BurstAsset);
		}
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
	if (!Hero || !Hero->IsAlive() || bCollecting || IsActorBeingDestroyed())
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

	bCollecting = true;
	CollectElapsed = 0.0f;
	GrimVaultAudio::Play2D(this, Type == EGrimVaultOrbType::Health ? EGrimVaultSound::EnvOrbHealth : EGrimVaultSound::EnvOrbMana,
		0.85f, 0.96f, 1.04f);
	CollectStartWorldLocation = HoverPivot->GetComponentLocation();
	CollectSpinYaw = Cage->GetRelativeRotation().Yaw;
	CollectingHero = Hero;

	Trigger->SetGenerateOverlapEvents(false);
	Trigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (BurstFX)
	{
		BurstFX->SetWorldLocation(CollectStartWorldLocation);
		BurstFX->Activate(true);
	}
}
