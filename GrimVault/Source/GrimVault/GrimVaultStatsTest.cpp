// Fill out your copyright notice in the Description page of Project Settings.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GrimVaultInventoryComponent.h"
#include "GrimVaultItem.h"
#include "GrimVaultStatsComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrimVaultStatsFormulaTest, "GrimVault.Stats.Formulas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGrimVaultStatsFormulaTest::RunTest(const FString& Parameters)
{
	// Level 1, no gear: the original balance.
	UGrimVaultStatsComponent* Stats = NewObject<UGrimVaultStatsComponent>(GetTransientPackage());
	TestNearlyEqual(TEXT("Life L1"), Stats->GetMaxLife(), 100.0f);
	TestNearlyEqual(TEXT("Mana L1"), Stats->GetMaxMana(), 100.0f);
	TestNearlyEqual(TEXT("Damage L1"), Stats->ComputeHitDamage(25.0f), 25.0f);
	TestNearlyEqual(TEXT("Crit chance L1"), Stats->GetCritChance(), 0.05f);
	TestNearlyEqual(TEXT("Crit mult L1"), Stats->GetCritMultiplier(), 1.5f);
	TestNearlyEqual(TEXT("Attack speed L1"), Stats->GetAttackSpeed(), 1.0f);
	TestNearlyEqual(TEXT("Armor L1"), Stats->GetArmor(), 0.0f);
	TestNearlyEqual(TEXT("Move bonus L1"), Stats->GetMoveSpeedBonus(), 0.0f);

	// Level 9, STR30 DEX15 MAG10 VIT25, gear: 40 armor, +5% crit chance.
	Stats->SetLevel(9);
	Stats->SetBaseAttribute(EGrimVaultStat::Strength, 30.0f);
	Stats->SetBaseAttribute(EGrimVaultStat::Dexterity, 15.0f);
	Stats->SetBaseAttribute(EGrimVaultStat::Vitality, 25.0f);
	FGrimVaultStatModifier Armor;
	Armor.Stat = EGrimVaultStat::Armor;
	Armor.Flat = 40.0f;
	FGrimVaultStatModifier Crit;
	Crit.Stat = EGrimVaultStat::CritChance;
	Crit.Flat = 0.05f;
	Stats->SetModifiers(TEXT("Gear"), { Armor, Crit });

	TestNearlyEqual(TEXT("Damage L9"), Stats->ComputeHitDamage(25.0f), 35.0f);
	TestNearlyEqual(TEXT("Crit chance L9"), Stats->GetCritChance(), 0.1125f);
	TestNearlyEqual(TEXT("Crit mult L9"), Stats->GetCritMultiplier(), 1.6f);
	TestNearlyEqual(TEXT("Life L9"), Stats->GetMaxLife(), 222.0f);
	TestNearlyEqual(TEXT("Mana L9"), Stats->GetMaxMana(), 116.0f);
	TestNearlyEqual(TEXT("Attack speed L9"), Stats->GetAttackSpeed(), 1.05f);
	TestNearlyEqual(TEXT("Armor L9"), Stats->GetArmor(), 55.0f);
	TestNearlyEqual(TEXT("Reduction vs L9"), Stats->GetDamageReduction(9), 55.0f / 240.0f, 0.0001f);
	TestNearlyEqual(TEXT("Physical taken"), Stats->ComputeDamageTaken(100.0f, EGrimVaultDamageType::Physical, 9), 100.0f * (1.0f - 55.0f / 240.0f), 0.01f);
	TestNearlyEqual(TEXT("Fire taken"), Stats->ComputeDamageTaken(100.0f, EGrimVaultDamageType::Fire, 9), 100.0f * (1.0f - 0.045f), 0.01f);
	TestNearlyEqual(TEXT("Minimum 1 damage"), Stats->ComputeDamageTaken(0.1f, EGrimVaultDamageType::Physical, 9), 1.0f);

	// Elemental resistances come from gear only and each applies to its own damage type.
	FGrimVaultStatModifier IceRes;
	IceRes.Stat = EGrimVaultStat::IceResist;
	IceRes.Flat = 0.25f;
	FGrimVaultStatModifier LightningRes;
	LightningRes.Stat = EGrimVaultStat::LightningResist;
	LightningRes.Flat = 5.0f;
	FGrimVaultStatModifier PoisonRes;
	PoisonRes.Stat = EGrimVaultStat::PoisonResist;
	PoisonRes.Flat = 0.5f;
	Stats->SetModifiers(TEXT("Resist"), { IceRes, LightningRes, PoisonRes });
	TestNearlyEqual(TEXT("Ice resist"), Stats->GetIceResist(), 0.25f);
	TestNearlyEqual(TEXT("Lightning resist capped"), Stats->GetLightningResist(), UGrimVaultStatsComponent::MaxReduction);
	TestNearlyEqual(TEXT("Poison resist"), Stats->GetPoisonResist(), 0.5f);
	TestNearlyEqual(TEXT("Ice taken"), Stats->ComputeDamageTaken(100.0f, EGrimVaultDamageType::Ice, 9), 75.0f, 0.01f);
	TestNearlyEqual(TEXT("Poison taken"), Stats->ComputeDamageTaken(100.0f, EGrimVaultDamageType::Poison, 9), 50.0f, 0.01f);
	TestNearlyEqual(TEXT("Lightning taken"), Stats->ComputeDamageTaken(100.0f, EGrimVaultDamageType::Lightning, 9), 25.0f, 0.01f);
	TestNearlyEqual(TEXT("Fire unaffected"), Stats->ComputeDamageTaken(100.0f, EGrimVaultDamageType::Fire, 9), 100.0f * (1.0f - 0.045f), 0.01f);
	Stats->SetModifiers(TEXT("Resist"), {});

	// Caps.
	FGrimVaultStatModifier Huge;
	Huge.Stat = EGrimVaultStat::CritChance;
	Huge.Flat = 5.0f;
	FGrimVaultStatModifier HugeArmor;
	HugeArmor.Stat = EGrimVaultStat::Armor;
	HugeArmor.Flat = 1.0e6f;
	FGrimVaultStatModifier HugeSpeed;
	HugeSpeed.Stat = EGrimVaultStat::AttackSpeed;
	HugeSpeed.Pct = 10.0f;
	Stats->SetModifiers(TEXT("Gear"), { Huge, HugeArmor, HugeSpeed });
	TestNearlyEqual(TEXT("Crit cap"), Stats->GetCritChance(), UGrimVaultStatsComponent::MaxCritChance);
	TestNearlyEqual(TEXT("Reduction cap"), Stats->GetDamageReduction(1), UGrimVaultStatsComponent::MaxReduction);
	TestNearlyEqual(TEXT("Attack speed cap"), Stats->GetAttackSpeed(), UGrimVaultStatsComponent::MaxAttackSpeed);

	// Crit frequency (25% chance).
	Stats->SetModifiers(TEXT("Gear"), {});
	Stats->SetBaseAttribute(EGrimVaultStat::Dexterity, 10.0f + 0.20f / 0.0025f);
	int32 Crits = 0;
	constexpr int32 Rolls = 10000;
	for (int32 i = 0; i < Rolls; ++i)
	{
		Crits += Stats->RollCrit() ? 1 : 0;
	}
	TestTrue(TEXT("Crit rate near 25%"), FMath::Abs(Crits / static_cast<float>(Rolls) - 0.25f) < 0.02f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrimVaultInventoryTest, "GrimVault.Inventory.EquipAndLevelUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGrimVaultInventoryTest::RunTest(const FString& Parameters)
{
	UGrimVaultStatsComponent* Stats = NewObject<UGrimVaultStatsComponent>(GetTransientPackage());
	UGrimVaultInventoryComponent* Inventory = NewObject<UGrimVaultInventoryComponent>(GetTransientPackage());
	Inventory->BindStats(Stats);

	// Equipping moves the item out of the backpack and into the stats; unequipping reverses it.
	FGrimVaultItem Helm;
	TestTrue(TEXT("Helm exists"), FGrimVaultItem::MakeTestItem(TEXT("helm"), Helm));
	TestTrue(TEXT("Add helm"), Inventory->AddItem(Helm));
	TestTrue(TEXT("Helm in cell 0"), Inventory->GetBackpackItem(0).IsValid());
	TestTrue(TEXT("Equip helm"), Inventory->EquipFromBackpack(0));
	TestFalse(TEXT("Cell 0 emptied"), Inventory->GetBackpackItem(0).IsValid());
	TestTrue(TEXT("Helm worn"), Inventory->GetEquipped(EGrimVaultEquipSlot::Helm).IsValid());
	TestNearlyEqual(TEXT("Armor with helm"), Stats->GetArmor(), 15.0f + 2.0f);
	TestTrue(TEXT("Unequip helm"), Inventory->Unequip(EGrimVaultEquipSlot::Helm));
	TestNearlyEqual(TEXT("Armor without helm"), Stats->GetArmor(), 0.0f);
	TestTrue(TEXT("Helm back in backpack"), Inventory->GetBackpackItem(0).IsValid());

	// Two rings fill both ring slots; a third replaces the first and returns it to the backpack.
	FGrimVaultItem Ring;
	FGrimVaultItem::MakeTestItem(TEXT("ring"), Ring);
	for (int32 i = 0; i < 3; ++i)
	{
		Inventory->AddItem(Ring);
	}
	Inventory->EquipFromBackpack(1);
	Inventory->EquipFromBackpack(2);
	Inventory->EquipFromBackpack(3);
	TestTrue(TEXT("Ring1 worn"), Inventory->GetEquipped(EGrimVaultEquipSlot::Ring1).IsValid());
	TestTrue(TEXT("Ring2 worn"), Inventory->GetEquipped(EGrimVaultEquipSlot::Ring2).IsValid());
	TestTrue(TEXT("Replaced ring back in backpack"), Inventory->GetBackpackItem(3).IsValid());

	// Level-up grants points that AllocatePoint spends.
	Stats->SetLevel(3);
	TestEqual(TEXT("Points at level 3"), Stats->GetUnspentPoints(), 2 * UGrimVaultStatsComponent::PointsPerLevel);
	const float StrengthBefore = Stats->GetStrength();
	TestTrue(TEXT("Allocate point"), Stats->AllocatePoint(EGrimVaultStat::Strength));
	TestNearlyEqual(TEXT("Strength +1"), Stats->GetStrength(), StrengthBefore + 1.0f);
	TestEqual(TEXT("Points left"), Stats->GetUnspentPoints(), 2 * UGrimVaultStatsComponent::PointsPerLevel - 1);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
