// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GrimVaultStatsComponent.h"
#include "GrimVaultWeaponData.generated.h"

class UAnimSequenceBase;
class UNiagaraSystem;
class UStaticMesh;

/**
 * A hand weapon the hero can hold (DA_Sword_01..). The mesh is shown in the hero's "weapon_r" socket, so
 * every weapon mesh has its pivot on the grip, the blade along +Z and the crossguard along X
 * (see the character skill). Built by .claude/skills/character/scripts/ue_build_character.py.
 */
UCLASS(BlueprintType)
class GRIMVAULT_API UGrimVaultWeaponData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UStaticMesh> Mesh;

	/** Attacks in the hero's default slot; for now the hero plays only the second one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TArray<TObjectPtr<UAnimSequenceBase>> AttackAnims;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0.1"))
	float AttackPlayRate = 2.0f;

	/** Bonus damage added to the hero's BaseDamage on a melee hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Damage = 10.0f;

	/** Additive movement speed percentage bonus while equipped (e.g. 0.10 = +10% move speed). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float MoveSpeedBonusPercent = 0.0f;

	/** Affixes the hero gets while this weapon is held (crit, attack speed, attributes...), applied as the "Weapon" stat source. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TArray<FGrimVaultStatModifier> Modifiers;

	/**
	 * Played at the centre of the mesh for as long as a swing lasts (DA_Sword_01: lightning and sparks,
	 * DA_Sword_02: frost), in the mesh's space, so they move with the blade. Built by
	 * .claude/skills/tile-texture/scripts/ue_build_lightning.py and ue_build_frost.py.
	 * Soft, like the torch's systems: the hero loads the data assets at startup, and anything they pull in then stays
	 * in memory for good, so the build script could no longer rebuild the effects' materials.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Effect")
	TArray<TSoftObjectPtr<UNiagaraSystem>> AttackEffects;

	/** Candelas of the light the effects give off from the blade; 0 = no light. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Effect", meta = (ClampMin = "0"))
	float AttackLightIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Effect")
	FLinearColor AttackLightColor = FLinearColor(0.45f, 0.7f, 1.0f);

	/** 0 = smooth icy shimmer, 1 = sharp electric jitter and flashes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack Effect", meta = (ClampMin = "0", ClampMax = "1"))
	float AttackLightFlicker = 1.0f;
};
