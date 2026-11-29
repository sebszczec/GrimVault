// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultOrb.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM()
enum class EGrimVaultOrbType : uint8
{
	Health,
	Mana,
};

/**
 * Pickup sphere: red restores Life, blue restores Mana. Walking into it collects it, unless the hero
 * is already full on that resource (then it stays for later).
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

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<USphereComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UStaticMeshComponent> Visual;

	UPROPERTY(VisibleAnywhere, Category = "Orb")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VisualMID;

	UPROPERTY(EditAnywhere, Category = "Orb")
	EGrimVaultOrbType Type = EGrimVaultOrbType::Health;

	UPROPERTY(EditAnywhere, Category = "Orb", meta = (ClampMin = "1.0"))
	float Amount = 30.0f;

	/** Height (uu) of the orb's centre above the actor origin, plus the bob amplitude. */
	float HoverHeight = 70.0f;
	float BobAmplitude = 10.0f;
	float Age = 0.0f;
};
