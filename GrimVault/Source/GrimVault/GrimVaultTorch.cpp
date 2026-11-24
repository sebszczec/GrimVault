// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultTorch.h"

#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogGrimVaultTorch, Log, All);

namespace
{
	/** A camera-facing square card, Size world units across, centred on its component. */
	FMaterialSpriteElement Card(UMaterialInterface* Material, float Size)
	{
		FMaterialSpriteElement Element;
		Element.Material = Material;
		Element.bSizeIsInScreenSpace = false;
		Element.BaseSizeX = Size;
		Element.BaseSizeY = Size;
		return Element;
	}

	UMaterialInterface* LoadMaterial(const TSoftObjectPtr<UMaterialInterface>& Path)
	{
		UMaterialInterface* Material = Path.LoadSynchronous();
		if (!Material)
		{
			UE_LOG(LogGrimVaultTorch, Warning, TEXT("Material not found: %s (run ue_build_fire.py)"), *Path.ToString());
		}
		return Material;
	}
}

AGrimVaultTorch::AGrimVaultTorch()
{
	PrimaryActorTick.bCanEverTick = true;

	FlameMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/M_TorchFlame.M_TorchFlame")));
	GlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/M_TorchGlow.M_TorchGlow")));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	FlameAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("FlameAnchor"));
	FlameAnchor->SetupAttachment(RootComponent);

	Bracket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bracket"));
	Bracket->SetupAttachment(FlameAnchor);
	Bracket->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Flame = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Flame"));
	Flame->SetupAttachment(FlameAnchor);
	Flame->SetCastShadow(false);

	Glow = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Glow"));
	Glow->SetupAttachment(FlameAnchor);
	Glow->SetCastShadow(false);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(FlameAnchor);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetUseTemperature(true);
	Light->SetSourceRadius(6.0f);
	Light->SetCastShadows(true);
	// Short screen-space shadows for small things (props, the hero's feet) the shadow maps miss.
	Light->ContactShadowLength = 0.1f;
}

void AGrimVaultTorch::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Stable per position, so the editor view does not change on every rebuild.
	Phase = FRandomStream(GetTypeHash(Transform.GetLocation().GridSnap(10.0))).FRand();
	Layout();
}

void AGrimVaultTorch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const float T = Time + Phase * 100.0f;

	// A slow breath, a faster waver and noise for the irregular gutter of a real flame; together about -1..1.
	const float Wave = 0.35f * FMath::Sin(T * 2.3f) + 0.25f * FMath::Sin(T * 7.1f + 1.3f) + 0.4f * FMath::PerlinNoise1D(T * 9.0f);
	Light->SetIntensity(Intensity * FMath::Max(0.0f, 1.0f + Flicker * Wave));
	for (UMaterialInstanceDynamic* Instance : FlameInstances)
	{
		Instance->SetScalarParameterValue(TEXT("Brightness"), 1.0f + 0.5f * Flicker * Wave);
	}

	const FVector Offset(0.0f, FMath::PerlinNoise1D(T * 3.0f + 17.0f), FMath::PerlinNoise1D(T * 3.7f + 41.0f));
	Light->SetRelativeLocation(LightRest + Offset * Sway * 2.0f);
}

void AGrimVaultTorch::Layout()
{
	FlameAnchor->SetRelativeLocation(FVector(FlameOut, 0.0f, FlameHeight));
	LightRest = FVector(LightOut, 0.0f, FlameSize * 0.35f);
	Light->SetRelativeLocation(LightRest);
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetTemperature(Temperature);

	// The sheet's flames stand on the bottom of each frame, so lift the cards by about half their size.
	Flame->SetRelativeLocation(FVector(0.0f, 0.0f, FlameSize * 0.42f));
	Glow->SetRelativeLocation(FVector(0.0f, 0.0f, FlameSize * 0.3f));

	FlameInstances.Reset();
	TArray<FMaterialSpriteElement> FlameCards;
	if (UMaterialInterface* Material = LoadMaterial(FlameMaterial))
	{
		// A full-size card and a smaller, dimmer one half a cycle later: overlapping flames read as one
		// fuller fire, and the dim one keeps the sum from clipping to white.
		const float Sizes[] = { FlameSize, FlameSize * 0.75f };
		const float Boosts[] = { FlameBoost, FlameBoost * 0.5f };
		for (int32 Index = 0; Index < 2; ++Index)
		{
			UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Material, this);
			Instance->SetScalarParameterValue(TEXT("Phase"), FMath::Frac(Phase + Index * 0.5f));
			Instance->SetScalarParameterValue(TEXT("EmissiveBoost"), Boosts[Index]);
			FlameInstances.Add(Instance);
			FlameCards.Add(Card(Instance, Sizes[Index]));
		}
	}
	Flame->SetElements(FlameCards);

	TArray<FMaterialSpriteElement> GlowCards;
	if (UMaterialInterface* Material = LoadMaterial(GlowMaterial))
	{
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Material, this);
		FlameInstances.Add(Instance);
		GlowCards.Add(Card(Instance, GlowSize));
	}
	Glow->SetElements(GlowCards);
}
