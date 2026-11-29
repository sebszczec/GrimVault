// Fill out your copyright notice in the Description page of Project Settings.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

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

#endif // WITH_DEV_AUTOMATION_TESTS
