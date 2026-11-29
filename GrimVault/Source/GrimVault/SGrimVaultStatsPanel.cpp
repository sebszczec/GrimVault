// Fill out your copyright notice in the Description page of Project Settings.

#include "SGrimVaultStatsPanel.h"

#include "GrimVaultCharacter.h"
#include "GrimVaultStatsComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace GrimVaultStatsPanel
{
	const FLinearColor HeaderColor(0.95f, 0.78f, 0.35f);
	const FLinearColor LabelColor(0.7f, 0.7f, 0.7f);
	const FLinearColor ValueColor(0.95f, 0.95f, 0.95f);
}

void SGrimVaultStatsPanel::Construct(const FArguments& InArgs)
{
	Hero = InArgs._Hero;

	ChildSlot
	[
		SAssignNew(Rows, SVerticalBox)
	];

	// Each lambda copies the weak hero pointer; a missing hero or stats component reads as "-".
	const TWeakObjectPtr<AGrimVaultCharacter> WeakHero = Hero;
	auto WithStats = [WeakHero](TFunction<FString(const AGrimVaultCharacter&, const UGrimVaultStatsComponent&)> Format)
	{
		return [WeakHero, Format]() -> FString
		{
			const AGrimVaultCharacter* Character = WeakHero.Get();
			const UGrimVaultStatsComponent* Stats = Character ? Character->GetStats() : nullptr;
			return Stats ? Format(*Character, *Stats) : FString(TEXT("-"));
		};
	};

	AddHeader(TEXT("Statistics"));
	AddRow(TEXT("Level"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S)
		{ return FString::Printf(TEXT("%d / %d"), S.GetLevel(), UGrimVaultStatsComponent::MaxLevel); }));
	AddRow(TEXT("Experience"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S)
		{
			return S.GetExperienceToNextLevel() > 0
				? FString::Printf(TEXT("%d / %d  (%.0f%%)"), S.GetExperience(), S.GetExperienceToNextLevel(), S.GetExperiencePercent() * 100.0f)
				: FString(TEXT("max level"));
		}));

	AddHeader(TEXT("Attributes"));
	AddRow(TEXT("Strength"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f"), S.GetStrength()); }));
	AddRow(TEXT("Dexterity"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f"), S.GetDexterity()); }));
	AddRow(TEXT("Magic"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f"), S.GetMagic()); }));
	AddRow(TEXT("Vitality"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f"), S.GetVitality()); }));

	AddHeader(TEXT("Offense"));
	AddRow(TEXT("Damage per hit"), WithStats([](const AGrimVaultCharacter& C, const UGrimVaultStatsComponent&) { return FString::Printf(TEXT("%.1f"), C.GetDamage()); }));
	AddRow(TEXT("Crit chance"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.1f%%"), S.GetCritChance() * 100.0f); }));
	AddRow(TEXT("Crit multiplier"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("x%.2f"), S.GetCritMultiplier()); }));
	AddRow(TEXT("Attack speed"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("x%.2f"), S.GetAttackSpeed()); }));
	AddRow(TEXT("Spell power"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("x%.2f"), S.GetSpellPower()); }));

	AddHeader(TEXT("Defense"));
	AddRow(TEXT("Life"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f  (+%.1f/s)"), S.GetMaxLife(), S.GetLifeRegen()); }));
	AddRow(TEXT("Mana"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f  (+%.1f/s)"), S.GetMaxMana(), S.GetManaRegen()); }));
	AddRow(TEXT("Armor"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S)
		{ return FString::Printf(TEXT("%.0f  (-%.0f%% physical)"), S.GetArmor(), S.GetDamageReduction(S.GetLevel()) * 100.0f); }));
	AddRow(TEXT("Fire resist"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f%%"), S.GetFireResist() * 100.0f); }));
	AddRow(TEXT("Ice resist"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f%%"), S.GetIceResist() * 100.0f); }));
	AddRow(TEXT("Lightning resist"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f%%"), S.GetLightningResist() * 100.0f); }));
	AddRow(TEXT("Poison resist"), WithStats([](const AGrimVaultCharacter&, const UGrimVaultStatsComponent& S) { return FString::Printf(TEXT("%.0f%%"), S.GetPoisonResist() * 100.0f); }));

	AddHeader(TEXT("Movement"));
	AddRow(TEXT("Move speed bonus"), WithStats([](const AGrimVaultCharacter& C, const UGrimVaultStatsComponent&)
		{ return FString::Printf(TEXT("%+.0f%%"), C.GetTotalMoveSpeedPercentBonus() * 100.0f); }));
}

void SGrimVaultStatsPanel::AddHeader(const FString& Title)
{
	Rows->AddSlot()
	.AutoHeight()
	.Padding(0.0f, Rows->NumSlots() == 0 ? 0.0f : 10.0f, 0.0f, 3.0f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Title))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
		.ColorAndOpacity(FSlateColor(GrimVaultStatsPanel::HeaderColor))
	];
}

void SGrimVaultStatsPanel::AddRow(const FString& Label, TFunction<FString()> Value)
{
	Rows->AddSlot()
	.AutoHeight()
	.Padding(0.0f, 1.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(0.5f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.ColorAndOpacity(FSlateColor(GrimVaultStatsPanel::LabelColor))
		]
		+ SHorizontalBox::Slot()
		.FillWidth(0.5f)
		[
			SNew(STextBlock)
			.Text_Lambda([Value]() { return FText::FromString(Value()); })
			.ColorAndOpacity(FSlateColor(GrimVaultStatsPanel::ValueColor))
		]
	];
}
