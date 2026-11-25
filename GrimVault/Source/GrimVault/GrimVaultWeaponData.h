// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GrimVaultWeaponData.generated.h"

class UAnimSequenceBase;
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

	/** Not used yet: there is nothing to hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Damage = 10.0f;
};
