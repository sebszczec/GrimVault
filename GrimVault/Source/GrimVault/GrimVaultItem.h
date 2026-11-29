// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GrimVaultStatsComponent.h"
#include "GrimVaultItem.generated.h"

/** Where a piece of gear is worn. The weapon is not here: it still comes from the DA_Sword data assets. */
UENUM(BlueprintType)
enum class EGrimVaultEquipSlot : uint8
{
	Helm,
	Chest,
	Gloves,
	Boots,
	Ring1,
	Ring2,
	Amulet,
};

/** A piece of gear: a name, the slot it is worn in, and the stat modifiers it grants while equipped. */
USTRUCT(BlueprintType)
struct FGrimVaultItem
{
	GENERATED_BODY()

	/** Empty means "no item" (an empty backpack cell or an unworn slot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FString Name;

	/** Rings use Ring1 here and may be worn in either ring slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	EGrimVaultEquipSlot Slot = EGrimVaultEquipSlot::Helm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	TArray<FGrimVaultStatModifier> Modifiers;

	bool IsValid() const { return !Name.IsEmpty(); }

	/** One line per modifier, e.g. "+15 Armor". */
	FString DescribeModifiers() const;

	static constexpr int32 SlotCount = 7;
	static FString SlotName(EGrimVaultEquipSlot Slot);
	static FString StatName(EGrimVaultStat Stat);
	static FString DescribeModifier(const FGrimVaultStatModifier& Modifier);
	static bool IsRingSlot(EGrimVaultEquipSlot Slot) { return Slot == EGrimVaultEquipSlot::Ring1 || Slot == EGrimVaultEquipSlot::Ring2; }

	/** Test items for the console 'give' command: helm, chest, gloves, boots, ring, amulet. */
	static TArray<FString> TestItemIds();
	static bool MakeTestItem(const FString& Id, FGrimVaultItem& OutItem);
};
