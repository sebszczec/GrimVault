// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultInventoryComponent.h"

#include "GameFramework/Actor.h"
#include "GrimVaultAudio.h"
#include "GrimVaultStatsComponent.h"

namespace
{
	const FGrimVaultItem EmptyItem;
}

UGrimVaultInventoryComponent::UGrimVaultInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Backpack.SetNum(BackpackSize);
	Equipped.SetNum(FGrimVaultItem::SlotCount);
}

FName UGrimVaultInventoryComponent::SourceId(EGrimVaultEquipSlot Slot)
{
	return FName(*FString::Printf(TEXT("Gear_%s"), *StaticEnum<EGrimVaultEquipSlot>()->GetNameStringByValue(static_cast<int64>(Slot))));
}

UGrimVaultStatsComponent* UGrimVaultInventoryComponent::ResolveStats() const
{
	if (Stats)
	{
		return Stats;
	}
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UGrimVaultStatsComponent>() : nullptr;
}

const FGrimVaultItem& UGrimVaultInventoryComponent::GetBackpackItem(int32 Index) const
{
	return Backpack.IsValidIndex(Index) ? Backpack[Index] : EmptyItem;
}

const FGrimVaultItem& UGrimVaultInventoryComponent::GetEquipped(EGrimVaultEquipSlot Slot) const
{
	return Equipped.IsValidIndex(static_cast<int32>(Slot)) ? Equipped[static_cast<int32>(Slot)] : EmptyItem;
}

bool UGrimVaultInventoryComponent::AddItem(const FGrimVaultItem& Item)
{
	if (!Item.IsValid())
	{
		return false;
	}
	const int32 Free = Backpack.IndexOfByPredicate([](const FGrimVaultItem& Cell) { return !Cell.IsValid(); });
	if (Free == INDEX_NONE)
	{
		return false;
	}
	Backpack[Free] = Item;
	Changed();
	return true;
}

bool UGrimVaultInventoryComponent::EquipFromBackpack(int32 BackpackIndex)
{
	if (!Backpack.IsValidIndex(BackpackIndex) || !Backpack[BackpackIndex].IsValid())
	{
		return false;
	}

	EGrimVaultEquipSlot Target = Backpack[BackpackIndex].Slot;
	if (FGrimVaultItem::IsRingSlot(Target))
	{
		// A ring takes the free ring slot; with both worn it replaces the first.
		Target = !GetEquipped(EGrimVaultEquipSlot::Ring1).IsValid() ? EGrimVaultEquipSlot::Ring1
			: !GetEquipped(EGrimVaultEquipSlot::Ring2).IsValid() ? EGrimVaultEquipSlot::Ring2
			: EGrimVaultEquipSlot::Ring1;
	}

	Swap(Backpack[BackpackIndex], Equipped[static_cast<int32>(Target)]);
	ApplySlot(Target);
	GrimVaultAudio::Play2D(this, EGrimVaultSound::UIEquip, 0.80f, 0.96f, 1.06f);
	Changed();
	return true;
}

bool UGrimVaultInventoryComponent::Unequip(EGrimVaultEquipSlot Slot)
{
	if (!GetEquipped(Slot).IsValid())
	{
		return false;
	}
	const int32 Free = Backpack.IndexOfByPredicate([](const FGrimVaultItem& Cell) { return !Cell.IsValid(); });
	if (Free == INDEX_NONE)
	{
		return false;
	}

	Swap(Backpack[Free], Equipped[static_cast<int32>(Slot)]);
	ApplySlot(Slot);
	GrimVaultAudio::Play2D(this, EGrimVaultSound::UIEquip, 0.75f, 0.85f, 0.93f);
	Changed();
	return true;
}

void UGrimVaultInventoryComponent::ApplySlot(EGrimVaultEquipSlot Slot)
{
	if (UGrimVaultStatsComponent* StatsComponent = ResolveStats())
	{
		StatsComponent->SetModifiers(SourceId(Slot), GetEquipped(Slot).Modifiers);
	}
}

void UGrimVaultInventoryComponent::Changed()
{
	++Revision;
	OnInventoryChanged.Broadcast();
}
