// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultItem.h"

namespace
{
	FGrimVaultStatModifier Flat(EGrimVaultStat Stat, float Value)
	{
		FGrimVaultStatModifier Modifier;
		Modifier.Stat = Stat;
		Modifier.Flat = Value;
		return Modifier;
	}

	FGrimVaultStatModifier Pct(EGrimVaultStat Stat, float Value)
	{
		FGrimVaultStatModifier Modifier;
		Modifier.Stat = Stat;
		Modifier.Pct = Value;
		return Modifier;
	}

	/** Stats whose Flat value is a fraction (0.2 = 20%). */
	bool IsFractionStat(EGrimVaultStat Stat)
	{
		return Stat == EGrimVaultStat::CritChance || Stat == EGrimVaultStat::FireResist || Stat == EGrimVaultStat::IceResist
			|| Stat == EGrimVaultStat::LightningResist || Stat == EGrimVaultStat::PoisonResist;
	}
}

FString FGrimVaultItem::SlotName(EGrimVaultEquipSlot Slot)
{
	switch (Slot)
	{
	case EGrimVaultEquipSlot::Helm: return TEXT("Helm");
	case EGrimVaultEquipSlot::Chest: return TEXT("Chest");
	case EGrimVaultEquipSlot::Gloves: return TEXT("Gloves");
	case EGrimVaultEquipSlot::Boots: return TEXT("Boots");
	case EGrimVaultEquipSlot::Ring1: return TEXT("Ring");
	case EGrimVaultEquipSlot::Ring2: return TEXT("Ring");
	case EGrimVaultEquipSlot::Amulet: return TEXT("Amulet");
	}
	return TEXT("?");
}

FString FGrimVaultItem::StatName(EGrimVaultStat Stat)
{
	switch (Stat)
	{
	case EGrimVaultStat::Strength: return TEXT("Strength");
	case EGrimVaultStat::Dexterity: return TEXT("Dexterity");
	case EGrimVaultStat::Magic: return TEXT("Magic");
	case EGrimVaultStat::Vitality: return TEXT("Vitality");
	case EGrimVaultStat::MaxLife: return TEXT("Life");
	case EGrimVaultStat::MaxMana: return TEXT("Mana");
	case EGrimVaultStat::LifeRegen: return TEXT("Life regen");
	case EGrimVaultStat::ManaRegen: return TEXT("Mana regen");
	case EGrimVaultStat::Damage: return TEXT("Damage");
	case EGrimVaultStat::CritChance: return TEXT("Crit chance");
	case EGrimVaultStat::CritMultiplier: return TEXT("Crit multiplier");
	case EGrimVaultStat::AttackSpeed: return TEXT("Attack speed");
	case EGrimVaultStat::MoveSpeed: return TEXT("Move speed");
	case EGrimVaultStat::Armor: return TEXT("Armor");
	case EGrimVaultStat::FireResist: return TEXT("Fire resist");
	case EGrimVaultStat::SpellPower: return TEXT("Spell power");
	case EGrimVaultStat::IceResist: return TEXT("Ice resist");
	case EGrimVaultStat::LightningResist: return TEXT("Lightning resist");
	case EGrimVaultStat::PoisonResist: return TEXT("Poison resist");
	}
	return TEXT("?");
}

FString FGrimVaultItem::DescribeModifier(const FGrimVaultStatModifier& Modifier)
{
	const FString Name = StatName(Modifier.Stat);
	TArray<FString> Parts;
	if (!FMath::IsNearlyZero(Modifier.Flat))
	{
		Parts.Add(IsFractionStat(Modifier.Stat)
			? FString::Printf(TEXT("%+.0f%% %s"), Modifier.Flat * 100.0f, *Name)
			: FString::Printf(TEXT("%+g %s"), Modifier.Flat, *Name));
	}
	if (!FMath::IsNearlyZero(Modifier.Pct))
	{
		Parts.Add(FString::Printf(TEXT("%+.0f%% %s"), Modifier.Pct * 100.0f, *Name));
	}
	if (!FMath::IsNearlyZero(Modifier.More))
	{
		Parts.Add(FString::Printf(TEXT("x%.2f %s"), 1.0f + Modifier.More, *Name));
	}
	return FString::Join(Parts, TEXT(", "));
}

FString FGrimVaultItem::DescribeModifiers() const
{
	TArray<FString> Lines;
	for (const FGrimVaultStatModifier& Modifier : Modifiers)
	{
		const FString Line = DescribeModifier(Modifier);
		if (!Line.IsEmpty())
		{
			Lines.Add(Line);
		}
	}
	return FString::Join(Lines, TEXT("\n"));
}

TArray<FString> FGrimVaultItem::TestItemIds()
{
	return { TEXT("helm"), TEXT("chest"), TEXT("gloves"), TEXT("boots"), TEXT("ring"), TEXT("amulet") };
}

bool FGrimVaultItem::MakeTestItem(const FString& Id, FGrimVaultItem& OutItem)
{
	OutItem = FGrimVaultItem();
	if (Id.Equals(TEXT("helm"), ESearchCase::IgnoreCase))
	{
		OutItem.Name = TEXT("Iron Helm");
		OutItem.Slot = EGrimVaultEquipSlot::Helm;
		OutItem.Modifiers = { Flat(EGrimVaultStat::Armor, 15.0f), Flat(EGrimVaultStat::Vitality, 2.0f) };
	}
	else if (Id.Equals(TEXT("chest"), ESearchCase::IgnoreCase))
	{
		OutItem.Name = TEXT("Plate Cuirass");
		OutItem.Slot = EGrimVaultEquipSlot::Chest;
		OutItem.Modifiers = { Flat(EGrimVaultStat::Armor, 40.0f) };
	}
	else if (Id.Equals(TEXT("gloves"), ESearchCase::IgnoreCase))
	{
		OutItem.Name = TEXT("Gauntlets");
		OutItem.Slot = EGrimVaultEquipSlot::Gloves;
		OutItem.Modifiers = { Flat(EGrimVaultStat::Armor, 8.0f), Flat(EGrimVaultStat::Strength, 3.0f) };
	}
	else if (Id.Equals(TEXT("boots"), ESearchCase::IgnoreCase))
	{
		OutItem.Name = TEXT("Swift Boots");
		OutItem.Slot = EGrimVaultEquipSlot::Boots;
		OutItem.Modifiers = { Flat(EGrimVaultStat::Armor, 6.0f), Pct(EGrimVaultStat::MoveSpeed, 0.10f) };
	}
	else if (Id.Equals(TEXT("ring"), ESearchCase::IgnoreCase))
	{
		OutItem.Name = TEXT("Sapphire Ring");
		OutItem.Slot = EGrimVaultEquipSlot::Ring1;
		OutItem.Modifiers = { Flat(EGrimVaultStat::Magic, 4.0f), Flat(EGrimVaultStat::CritChance, 0.03f) };
	}
	else if (Id.Equals(TEXT("amulet"), ESearchCase::IgnoreCase))
	{
		OutItem.Name = TEXT("Ember Amulet");
		OutItem.Slot = EGrimVaultEquipSlot::Amulet;
		OutItem.Modifiers = { Flat(EGrimVaultStat::FireResist, 0.20f) };
	}
	else
	{
		return false;
	}
	return true;
}
