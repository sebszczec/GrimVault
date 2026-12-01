// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultTorch.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GrimVaultAudio.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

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

	template <typename T>
	T* LoadFx(const TSoftObjectPtr<T>& Path)
	{
		T* Asset = Path.LoadSynchronous();
		if (!Asset)
		{
			UE_LOG(LogGrimVaultTorch, Warning, TEXT("Asset not found: %s (run ue_build_fire.py / ue_build_prop.py)"), *Path.ToString());
		}
		return Asset;
	}

	UNiagaraComponent* CreateParticles(AActor* Owner, USceneComponent* Parent, FName Name)
	{
		UNiagaraComponent* Particles = Owner->CreateDefaultSubobject<UNiagaraComponent>(Name);
		Particles->SetupAttachment(Parent);
		Particles->SetCastShadow(false);
		return Particles;
	}
}

AGrimVaultTorch::AGrimVaultTorch()
{
	PrimaryActorTick.bCanEverTick = true;

	FireSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/NS_TorchFire.NS_TorchFire")));
	SmokeSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/NS_TorchSmoke.NS_TorchSmoke")));
	EmbersSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/NS_TorchEmbers.NS_TorchEmbers")));
	GlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/M_TorchGlow.M_TorchGlow")));
	SootMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Dungeon/FX/M_TorchSoot.M_TorchSoot")));
	BracketMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Dungeon/Cathedral/Torch/SM_Cathedral_Torch.SM_Cathedral_Torch")));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	FlameAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("FlameAnchor"));
	FlameAnchor->SetupAttachment(RootComponent);

	Bracket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bracket"));
	Bracket->SetupAttachment(FlameAnchor);
	Bracket->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Fire = CreateParticles(this, FlameAnchor, TEXT("Fire"));
	Smoke = CreateParticles(this, FlameAnchor, TEXT("Smoke"));
	Embers = CreateParticles(this, FlameAnchor, TEXT("Embers"));

	Glow = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Glow"));
	Glow->SetupAttachment(FlameAnchor);
	Glow->SetCastShadow(false);

	SootDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("SootDecal"));
	SootDecal->SetupAttachment(RootComponent);
	SootDecal->SetFadeScreenSize(0.0f);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(FlameAnchor);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetUseTemperature(true);
	Light->SetSourceRadius(20.0f);
	Light->SetCastShadows(true);
	Light->MaxDrawDistance = 6500.0f;
	Light->MaxDistanceFadeRange = 1000.0f;
	// Short screen-space shadows for small things (props, the hero's feet) the shadow maps miss.
	Light->ContactShadowLength = 0.1f;
	// Lumen bounces more of the warm light off the floor onto nearby walls, and the flame glows in the volumetric fog.
	Light->SetIndirectLightingIntensity(1.5f);
	Light->SetVolumetricScatteringIntensity(5.0f);
}

void AGrimVaultTorch::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Stable per position, so the editor view does not change on every rebuild.
	FRandomStream Stream(GetTypeHash(Transform.GetLocation().GridSnap(10.0)));
	Phase = Stream.FRand();
	IntensityScale = Stream.FRandRange(0.85f, 1.15f);
	TemperatureOffset = Stream.FRandRange(-120.0f, 120.0f);
	Layout();
}

void AGrimVaultTorch::BeginPlay()
{
	Super::BeginPlay();
	TorchAudio = GrimVaultAudio::SpawnLoopAttached(FlameAnchor, EGrimVaultSound::EnvTorchLoop,
		EGrimVaultAttenuation::CloseAmbient, 0.9f, 5.5f);
}

void AGrimVaultTorch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const float T = Time + Phase * 100.0f;

	// A slow breath, a faster waver and noise for the irregular gutter of a real flame; together about -1..1.
	const float Wave = 0.35f * FMath::Sin(T * 2.3f) + 0.25f * FMath::Sin(T * 7.1f + 1.3f) + 0.4f * FMath::PerlinNoise1D(T * 9.0f);
	Light->SetIntensity(Intensity * IntensityScale * FMath::Max(0.0f, 1.0f + Flicker * Wave));
	if (GlowInstance)
	{
		GlowInstance->SetScalarParameterValue(TEXT("Brightness"), 1.0f + 0.5f * Flicker * Wave);
	}

	const FVector Offset(0.0f, FMath::PerlinNoise1D(T * 3.0f + 17.0f), FMath::PerlinNoise1D(T * 3.7f + 41.0f));
	Light->SetRelativeLocation(LightRest + Offset * Sway * 2.0f);
}

void AGrimVaultTorch::Layout()
{
	FlameAnchor->SetRelativeLocation(FVector(FlameOut, 0.0f, FlameHeight));
	LightRest = FVector(LightOut, 0.0f, 18.0f * Scale);
	Light->SetRelativeLocation(LightRest);
	Light->SetIntensity(Intensity * IntensityScale);
	Light->SetAttenuationRadius(Radius);
	Light->SetTemperature(FMath::Clamp(Temperature + TemperatureOffset, 1400.0f, 2600.0f));

	Bracket->SetStaticMesh(LoadFx(BracketMesh));
	Bracket->SetRelativeScale3D(FVector(Scale));

	// The fire rises from the anchor and the smoke from just above its tips; the glow sits around the flame's body.
	Fire->SetAsset(LoadFx(FireSystem));
	Smoke->SetAsset(LoadFx(SmokeSystem));
	Embers->SetAsset(LoadFx(EmbersSystem));
	Fire->SetRelativeLocation(FVector(0.0f, 0.0f, FireLift * Scale));
	Smoke->SetRelativeLocation(FVector(0.0f, 0.0f, (FireLift + 45.0f) * Scale));
	Embers->SetRelativeLocation(FVector(0.0f, 0.0f, (FireLift + 10.0f) * Scale));
	Glow->SetRelativeLocation(FVector(0.0f, 0.0f, (FireLift + 22.0f) * Scale));

	SootDecal->SetDecalMaterial(LoadFx(SootMaterial));
	SootDecal->DecalSize = FVector(18.0f, 95.0f, 55.0f);
	SootDecal->SetRelativeLocation(FVector(20.0f, 0.0f, FlameHeight + 110.0f));
	SootDecal->SetRelativeRotation(FRotationMatrix::MakeFromXZ(FVector(-1.0f, 0.0f, 0.0f), FVector(0.0f, -1.0f, 0.0f)).Rotator());

	GlowInstance = nullptr;
	TArray<FMaterialSpriteElement> GlowCards;
	if (UMaterialInterface* Material = LoadFx(GlowMaterial))
	{
		GlowInstance = UMaterialInstanceDynamic::Create(Material, this);
		GlowCards.Add(Card(GlowInstance, GlowSize * Scale));
	}
	Glow->SetElements(GlowCards);
}
