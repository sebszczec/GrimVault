// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultFireGolem.generated.h"

class UPointLightComponent;

/**
 * Molten Stone Guardian (FireGolem) enemy built on the shared AGrimVaultEnemy / UGrimVaultEnemyAIComponent framework.
 * Waits in Idle at monster_pack spawns, chases the player using DungeonPathfinder, attacks with Zombie_Scream
 * at 4.5 m (450 uu), gives up chase and walks back home on leash, and holds its Dead pose while fading its glow.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultFireGolem : public AGrimVaultEnemy
{
	GENERATED_BODY()

public:
	AGrimVaultFireGolem();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void OnDied() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> GlowLight;

	float GlowFadeSpeed = 30.0f;
};
