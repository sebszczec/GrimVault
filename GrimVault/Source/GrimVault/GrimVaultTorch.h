// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultTorch.generated.h"

class UAudioComponent;
class UDecalComponent;
class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Fire on a wall, spawned by ADungeonLevelActor on each "torch" tile (mapping "as": "wall" plus "actor").
 * The wall itself is built by the loader; this actor adds the iron sconce (Bracket), the flame and a warm
 * flickering point light. Its origin is the cell centre at floor height and its X axis points away from
 * the wall, at the floor the torch lights.
 *
 * SM_Cathedral_Torch has its pivot at the flame base and its wall plate FlameOut - 20 uu behind it, so
 * the Bracket sits at the anchor with no offset. It is built by ue_build_prop.py --prop Torch.
 *
 * The flame and the thin smoke above it are Niagara particle systems (NS_TorchFire, NS_TorchSmoke), over
 * a soft M_TorchGlow halo whose brightness follows the light's flicker. The systems and materials are
 * built by .claude/skills/tile-texture/scripts/ue_build_fire.py.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultTorch : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultTorch();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	/** Places the anchor, light and glow, and sets the particle systems, from the properties below. */
	void Layout();

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UNiagaraSystem> FireSystem;

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UNiagaraSystem> SmokeSystem;

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UNiagaraSystem> EmbersSystem;

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UMaterialInterface> SootMaterial;

	/** The sconce model; its pivot is the flame base, so it hangs from FlameAnchor as is. */
	UPROPERTY(EditAnywhere, Category = "Torch")
	TSoftObjectPtr<UStaticMesh> BracketMesh;

	/** Size of the sconce, glow and fire offsets relative to the modelled torch, to match the 2x hero and
	 *  500 uu walls. The Niagara systems are built at the same size (ue_build_fire.py --scale). */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.1"))
	float Scale = 2.0f;

	/** Distance from the wall's centre line to the flame: half the wall thickness (20) plus the scaled
	 *  bracket's reach (25 uu at scale 1). */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float FlameOut = 70.0f;

	/** Height of the flame's base above the floor: about the 2x hero's head, well below the 500 uu wall top. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float FlameHeight = 280.0f;

	/** The fire, smoke and glow start this far (times Scale) above the anchor: flame sprites spawn centred
	 *  on their origin, so without it their lower half would cover the basket and handle. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float FireLift = 14.0f;

	/** Glow card size, times Scale. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1.0"))
	float GlowSize = 68.0f;

	/** Light sits this far in front of the flame, so the wall behind it is not blown out. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float LightOut = 85.0f;

	/** Average brightness in candelas. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float Intensity = 78.0f;

	/** Short reach, so each torch is a small pool of light and most of the level stays dark. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1.0"))
	float Radius = 820.0f;

	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1000.0", ClampMax = "12000.0"))
	float Temperature = 1850.0f;

	/** Flicker depth as a fraction of Intensity. The glow follows it at half depth. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Flicker = 0.25f;

	/** How far the light wanders around its rest point, in uu, so shadows sway. */
	UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0.0"))
	float Sway = 3.0f;

	/** The flame's base point; the particles, glow and light hang from it. */
	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<USceneComponent> FlameAnchor;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UStaticMeshComponent> Bracket;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UNiagaraComponent> Fire;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UNiagaraComponent> Smoke;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UNiagaraComponent> Embers;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UMaterialBillboardComponent> Glow;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UDecalComponent> SootDecal;

	UPROPERTY(VisibleAnywhere, Category = "Torch")
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> TorchAudio;

	/** The glow's per-torch instance, whose Brightness follows the flicker. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowInstance;

	/** Random per torch (from its position, so it is stable across rebuilds). */
	float Phase = 0.0f;
	float IntensityScale = 1.0f;
	float TemperatureOffset = 0.0f;
	float Time = 0.0f;
	FVector LightRest = FVector::ZeroVector;
};
