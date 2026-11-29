// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrimVaultItem.h"
#include "GrimVaultInventoryComponent.generated.h"

class UGrimVaultStatsComponent;

/**
 * The hero's backpack and worn gear. Every worn item feeds its modifiers into UGrimVaultStatsComponent
 * under the source "Gear_<slot>", so equipping and unequipping changes the stats immediately.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class GRIMVAULT_API UGrimVaultInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 BackpackSize = 40;
	static constexpr int32 BackpackColumns = 8;

	UGrimVaultInventoryComponent();

	/** Raised after any change to the backpack or the worn gear. */
	DECLARE_MULTICAST_DELEGATE(FOnInventoryChanged);
	FOnInventoryChanged OnInventoryChanged;

	/** Uses this stats component instead of looking one up on the owner (tests). */
	void BindStats(UGrimVaultStatsComponent* InStats) { Stats = InStats; }

	/** Counts every change; widgets compare it to know when to redraw. */
	uint32 GetRevision() const { return Revision; }

	/** Puts the item in the first free backpack cell. False if the backpack is full or the item is empty. */
	bool AddItem(const FGrimVaultItem& Item);

	/** Wears the backpack item; whatever was worn in that slot goes to the cell it came from. */
	bool EquipFromBackpack(int32 BackpackIndex);

	/** Moves the worn item to the first free backpack cell. False if the slot is empty or the backpack is full. */
	bool Unequip(EGrimVaultEquipSlot Slot);

	/** Empty item (IsValid() false) for a free cell, a bad index or an empty slot. */
	const FGrimVaultItem& GetBackpackItem(int32 Index) const;
	const FGrimVaultItem& GetEquipped(EGrimVaultEquipSlot Slot) const;

	/** The stats source name used by a slot, e.g. "Gear_Helm". */
	static FName SourceId(EGrimVaultEquipSlot Slot);

private:
	UGrimVaultStatsComponent* ResolveStats() const;
	void ApplySlot(EGrimVaultEquipSlot Slot);
	void Changed();

	UPROPERTY(Transient)
	TArray<FGrimVaultItem> Backpack;

	/** Indexed by EGrimVaultEquipSlot. */
	UPROPERTY(Transient)
	TArray<FGrimVaultItem> Equipped;

	UPROPERTY(Transient)
	TObjectPtr<UGrimVaultStatsComponent> Stats;

	uint32 Revision = 0;
};
