// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultOrb.generated.h"

class AGrimVaultCharacter;
class UDecalComponent;
class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class USceneComponent;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;

UENUM()
enum class EGrimVaultOrbType : uint8
{
	Health,
	Mana,
};

/**
 * Pickup orb: pulsing living essence core inside a rotating gothic iron-and-gold reliquary cage,
 * grounded by a floor sigil decal and Niagara motes. Walking into it collects and absorbs it,
 * unless the hero is already full on that resource (then it stays for later).
 */
UCLASS()
class GRIMVAULT_API AGrimVaultOrb : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultOrb();

	virtual void Tick(float DeltaSeconds) override;

	/** Sets the type and restored amount; call right after spawning. */
	void Configure(EGrimVaultOrbType InType, float InAmount);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void TryCollect(AActor* Other);
	void ApplyLook();
	void TickIdle(float DeltaSeconds);
	void TickCollecting(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<USphereComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UDecalComponent> FloorDecal;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<USceneComponent> HoverPivot;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UStaticMeshComponent> Visual;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UStaticMeshComponent> Cage;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UMaterialBillboardComponent> Halo;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UNiagaraComponent> AmbientFX;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UNiagaraComponent> BurstFX;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UStaticMesh> HealthCageMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UStaticMesh> ManaCageMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UMaterialInterface> HealthCoreMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UMaterialInterface> ManaCoreMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UMaterialInterface> HaloMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UMaterialInterface> GroundDecalMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UNiagaraSystem> HealthAmbientSystem;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UNiagaraSystem> ManaAmbientSystem;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UNiagaraSystem> HealthBurstSystem;

	UPROPERTY(EditDefaultsOnly, Category = "Orb|Assets")
	TSoftObjectPtr<UNiagaraSystem> ManaBurstSystem;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VisualMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HaloMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FloorDecalMID;

	UPROPERTY(EditAnywhere, Category = "Orb")
	EGrimVaultOrbType Type = EGrimVaultOrbType::Health;

	UPROPERTY(EditAnywhere, Category = "Orb", meta = (ClampMin = "1.0"))
	float Amount = 30.0f;

	/** Height (uu) of the orb's centre above the actor origin, plus the bob amplitude. */
	float HoverHeight = 62.0f;
	float BobAmplitude = 8.0f;
	float Age = 0.0f;

	bool bCollecting = false;
	bool bBurstStopped = false;
	bool bVisualsHidden = false;
	float CollectElapsed = 0.0f;
	float CollectSpinYaw = 0.0f;
	FVector CollectStartWorldLocation = FVector::ZeroVector;
	TWeakObjectPtr<AGrimVaultCharacter> CollectingHero;
};
