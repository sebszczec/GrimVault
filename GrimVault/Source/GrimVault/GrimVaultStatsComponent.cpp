// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultStatsComponent.h"

namespace
{
	constexpr float LifeBase = 40.0f;
	constexpr float LifePerVitality = 6.0f;
	constexpr float LifePerLevel = 4.0f;
	constexpr float LifeRegenBase = 0.5f;
	constexpr float LifeRegenPerVitality = 0.05f;

	constexpr float ManaBase = 40.0f;
	constexpr float ManaPerMagic = 6.0f;
	constexpr float ManaPerLevel = 2.0f;
	constexpr float ManaRegenBase = 1.0f;
	constexpr float ManaRegenPerMagic = 0.2f;
	constexpr float SpellPowerPerMagic = 0.02f;

	constexpr float DamagePerStrength = 0.02f;
	constexpr float CritChancePerDexterity = 0.0025f;
	constexpr float CritMultiplierPerStrength = 0.005f;
	constexpr float AttackSpeedPerDexterity = 0.01f;
	constexpr float MoveSpeedPerDexterity = 0.002f;
	constexpr float DodgeCooldownPerDexterity = 0.002f;
	constexpr float MaxDodgeCooldownReduction = 0.30f;

	constexpr float ArmorPerVitality = 1.0f;
	constexpr float FireResistPerVitality = 0.003f;
	constexpr float ArmorConstant = 50.0f;
	constexpr float ArmorPerEnemyLevel = 15.0f;

	constexpr float ExperienceBase = 100.0f;
	constexpr float ExperienceExponent = 1.8f;
	constexpr float KillExperienceBase = 12.0f;
	constexpr float KillExperienceExponent = 1.5f;
	// Hero above the monster: -15% per level of difference, never below 5%. Below: +10% per level, up to 5 levels.
	constexpr float OverLevelPenalty = 0.15f;
	constexpr float MinLevelFactor = 0.05f;
	constexpr float UnderLevelBonus = 0.10f;
	constexpr int32 MaxUnderLevelBonusSteps = 5;
}

UGrimVaultStatsComponent::UGrimVaultStatsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGrimVaultStatsComponent::SetLevel(int32 NewLevel)
{
	Level = FMath::Clamp(NewLevel, 1, MaxLevel);
	Experience = 0;
	// Spent points can never exceed what the level grants.
	SpentPoints = FMath::Min(SpentPoints, (Level - 1) * PointsPerLevel);
	OnStatsChanged.Broadcast();
}

int32 UGrimVaultStatsComponent::ExperienceForLevel(int32 Level)
{
	return FMath::RoundToInt(ExperienceBase * FMath::Pow(static_cast<float>(FMath::Max(1, Level)), ExperienceExponent));
}

int32 UGrimVaultStatsComponent::ComputeKillExperience(int32 MonsterLevel, float Multiplier, int32 HeroLevel)
{
	const int32 SafeMonsterLevel = FMath::Max(1, MonsterLevel);
	const int32 Difference = HeroLevel - SafeMonsterLevel;
	const float LevelFactor = Difference > 0
		? FMath::Max(MinLevelFactor, 1.0f - OverLevelPenalty * Difference)
		: 1.0f + UnderLevelBonus * FMath::Min(MaxUnderLevelBonusSteps, -Difference);
	const float Base = KillExperienceBase * FMath::Pow(static_cast<float>(SafeMonsterLevel), KillExperienceExponent);
	return FMath::Max(1, FMath::RoundToInt(Base * FMath::Max(0.0f, Multiplier) * LevelFactor));
}

int32 UGrimVaultStatsComponent::GetExperienceToNextLevel() const
{
	return Level >= MaxLevel ? 0 : ExperienceForLevel(Level);
}

float UGrimVaultStatsComponent::GetExperiencePercent() const
{
	const int32 Needed = GetExperienceToNextLevel();
	return Needed > 0 ? FMath::Clamp(static_cast<float>(Experience) / Needed, 0.0f, 1.0f) : 1.0f;
}

void UGrimVaultStatsComponent::AddExperience(int32 Amount)
{
	if (Amount <= 0 || Level >= MaxLevel)
	{
		return;
	}

	// 64-bit: a large debug grant must not overflow while it pays for many levels.
	int64 Pool = static_cast<int64>(Experience) + Amount;
	bool bLeveled = false;
	while (Level < MaxLevel && Pool >= ExperienceForLevel(Level))
	{
		Pool -= ExperienceForLevel(Level);
		++Level;
		bLeveled = true;
	}
	Experience = Level >= MaxLevel ? 0 : static_cast<int32>(Pool);

	OnStatsChanged.Broadcast();
	if (bLeveled)
	{
		OnLevelUp.Broadcast(Level);
	}
}

int32 UGrimVaultStatsComponent::GetUnspentPoints() const
{
	return FMath::Max(0, (Level - 1) * PointsPerLevel - SpentPoints);
}

bool UGrimVaultStatsComponent::AllocatePoint(EGrimVaultStat Stat)
{
	if (!IsAttribute(Stat) || GetUnspentPoints() <= 0)
	{
		return false;
	}
	SetBaseAttribute(Stat, GetBaseAttribute(Stat) + 1.0f);
	++SpentPoints;
	return true;
}

void UGrimVaultStatsComponent::SetBaseAttribute(EGrimVaultStat Stat, float Value)
{
	switch (Stat)
	{
	case EGrimVaultStat::Strength: BaseStrength = Value; break;
	case EGrimVaultStat::Dexterity: BaseDexterity = Value; break;
	case EGrimVaultStat::Magic: BaseMagic = Value; break;
	case EGrimVaultStat::Vitality: BaseVitality = Value; break;
	default: return;
	}
	OnStatsChanged.Broadcast();
}

float UGrimVaultStatsComponent::GetBaseAttribute(EGrimVaultStat Stat) const
{
	switch (Stat)
	{
	case EGrimVaultStat::Strength: return BaseStrength;
	case EGrimVaultStat::Dexterity: return BaseDexterity;
	case EGrimVaultStat::Magic: return BaseMagic;
	case EGrimVaultStat::Vitality: return BaseVitality;
	default: return 0.0f;
	}
}

void UGrimVaultStatsComponent::SetModifiers(FName SourceId, const TArray<FGrimVaultStatModifier>& Modifiers)
{
	if (SourceId.IsNone())
	{
		return;
	}
	if (Modifiers.IsEmpty())
	{
		if (ModifiersBySource.Remove(SourceId) == 0)
		{
			return;
		}
	}
	else
	{
		ModifiersBySource.Add(SourceId, Modifiers);
	}
	OnStatsChanged.Broadcast();
}

float UGrimVaultStatsComponent::SumFlat(EGrimVaultStat Stat) const
{
	float Total = 0.0f;
	for (const TPair<FName, TArray<FGrimVaultStatModifier>>& Source : ModifiersBySource)
	{
		for (const FGrimVaultStatModifier& Modifier : Source.Value)
		{
			if (Modifier.Stat == Stat)
			{
				Total += Modifier.Flat;
			}
		}
	}
	return Total;
}

float UGrimVaultStatsComponent::SumPct(EGrimVaultStat Stat) const
{
	float Total = 0.0f;
	for (const TPair<FName, TArray<FGrimVaultStatModifier>>& Source : ModifiersBySource)
	{
		for (const FGrimVaultStatModifier& Modifier : Source.Value)
		{
			if (Modifier.Stat == Stat)
			{
				Total += Modifier.Pct;
			}
		}
	}
	return Total;
}

float UGrimVaultStatsComponent::ProductMore(EGrimVaultStat Stat) const
{
	float Product = 1.0f;
	for (const TPair<FName, TArray<FGrimVaultStatModifier>>& Source : ModifiersBySource)
	{
		for (const FGrimVaultStatModifier& Modifier : Source.Value)
		{
			if (Modifier.Stat == Stat)
			{
				Product *= 1.0f + Modifier.More;
			}
		}
	}
	return Product;
}

float UGrimVaultStatsComponent::Combine(EGrimVaultStat Stat, float Base, float ExtraPct) const
{
	return (Base + SumFlat(Stat)) * (1.0f + SumPct(Stat) + ExtraPct) * ProductMore(Stat);
}

float UGrimVaultStatsComponent::GetAttribute(EGrimVaultStat Attribute) const
{
	return IsAttribute(Attribute) ? Combine(Attribute, GetBaseAttribute(Attribute)) : 0.0f;
}

float UGrimVaultStatsComponent::GetMaxLife() const
{
	const float Base = LifeBase + LifePerVitality * GetVitality() + LifePerLevel * (Level - 1);
	return FMath::Max(1.0f, Combine(EGrimVaultStat::MaxLife, Base));
}

float UGrimVaultStatsComponent::GetLifeRegen() const
{
	return FMath::Max(0.0f, LifeRegenBase + LifeRegenPerVitality * Points(EGrimVaultStat::Vitality) + SumFlat(EGrimVaultStat::LifeRegen));
}

float UGrimVaultStatsComponent::GetMaxMana() const
{
	const float Base = ManaBase + ManaPerMagic * GetMagic() + ManaPerLevel * (Level - 1);
	return FMath::Max(1.0f, Combine(EGrimVaultStat::MaxMana, Base));
}

float UGrimVaultStatsComponent::GetManaRegen() const
{
	return FMath::Max(0.0f, ManaRegenBase + ManaRegenPerMagic * Points(EGrimVaultStat::Magic) + SumFlat(EGrimVaultStat::ManaRegen));
}

float UGrimVaultStatsComponent::GetSpellPower() const
{
	return FMath::Max(0.0f, (1.0f + SpellPowerPerMagic * Points(EGrimVaultStat::Magic) + SumPct(EGrimVaultStat::SpellPower)) * ProductMore(EGrimVaultStat::SpellPower));
}

float UGrimVaultStatsComponent::ComputeHitDamage(float RawBase) const
{
	return FMath::Max(0.0f, Combine(EGrimVaultStat::Damage, RawBase, DamagePerStrength * Points(EGrimVaultStat::Strength)));
}

float UGrimVaultStatsComponent::GetCritChance() const
{
	const float Chance = BaseCritChance + CritChancePerDexterity * Points(EGrimVaultStat::Dexterity) + SumFlat(EGrimVaultStat::CritChance);
	return FMath::Clamp(Chance, 0.0f, MaxCritChance);
}

float UGrimVaultStatsComponent::GetCritMultiplier() const
{
	const float Multiplier = BaseCritMultiplier + CritMultiplierPerStrength * Points(EGrimVaultStat::Strength) + SumFlat(EGrimVaultStat::CritMultiplier);
	return FMath::Clamp(Multiplier, 1.0f, MaxCritMultiplier);
}

bool UGrimVaultStatsComponent::RollCrit() const
{
	return FMath::FRand() < GetCritChance();
}

float UGrimVaultStatsComponent::GetAttackSpeed() const
{
	const float Speed = (1.0f + AttackSpeedPerDexterity * Points(EGrimVaultStat::Dexterity)) * (1.0f + SumPct(EGrimVaultStat::AttackSpeed)) * ProductMore(EGrimVaultStat::AttackSpeed);
	return FMath::Clamp(Speed, MinAttackSpeed, MaxAttackSpeed);
}

float UGrimVaultStatsComponent::GetMoveSpeedBonus() const
{
	return MoveSpeedPerDexterity * Points(EGrimVaultStat::Dexterity) + SumPct(EGrimVaultStat::MoveSpeed);
}

float UGrimVaultStatsComponent::GetDodgeCooldownFactor() const
{
	const float Reduction = FMath::Clamp(DodgeCooldownPerDexterity * Points(EGrimVaultStat::Dexterity), 0.0f, MaxDodgeCooldownReduction);
	return 1.0f - Reduction;
}

float UGrimVaultStatsComponent::GetArmor() const
{
	const float Gear = SumFlat(EGrimVaultStat::Armor) * (1.0f + SumPct(EGrimVaultStat::Armor));
	return FMath::Max(0.0f, Gear + ArmorPerVitality * Points(EGrimVaultStat::Vitality));
}

float UGrimVaultStatsComponent::GetDamageReduction(int32 EnemyLevel) const
{
	const float ArmorValue = GetArmor();
	const float Denominator = ArmorValue + ArmorConstant + ArmorPerEnemyLevel * FMath::Max(1, EnemyLevel);
	return FMath::Clamp(ArmorValue / Denominator, 0.0f, MaxReduction);
}

float UGrimVaultStatsComponent::GetFireResist() const
{
	return FMath::Clamp(SumFlat(EGrimVaultStat::FireResist) + FireResistPerVitality * Points(EGrimVaultStat::Vitality), 0.0f, MaxReduction);
}

float UGrimVaultStatsComponent::GetIceResist() const
{
	return FMath::Clamp(SumFlat(EGrimVaultStat::IceResist), 0.0f, MaxReduction);
}

float UGrimVaultStatsComponent::GetLightningResist() const
{
	return FMath::Clamp(SumFlat(EGrimVaultStat::LightningResist), 0.0f, MaxReduction);
}

float UGrimVaultStatsComponent::GetPoisonResist() const
{
	return FMath::Clamp(SumFlat(EGrimVaultStat::PoisonResist), 0.0f, MaxReduction);
}

float UGrimVaultStatsComponent::GetResist(EGrimVaultDamageType Type) const
{
	switch (Type)
	{
	case EGrimVaultDamageType::Fire: return GetFireResist();
	case EGrimVaultDamageType::Ice: return GetIceResist();
	case EGrimVaultDamageType::Lightning: return GetLightningResist();
	case EGrimVaultDamageType::Poison: return GetPoisonResist();
	default: return 0.0f;
	}
}

float UGrimVaultStatsComponent::ComputeDamageTaken(float RawDamage, EGrimVaultDamageType Type, int32 EnemyLevel) const
{
	if (RawDamage <= 0.0f)
	{
		return 0.0f;
	}
	const float Mitigation = Type == EGrimVaultDamageType::Physical ? GetDamageReduction(EnemyLevel) : GetResist(Type);
	return FMath::Max(1.0f, RawDamage * (1.0f - Mitigation));
}

FString UGrimVaultStatsComponent::DescribeStats(float RawBaseDamage) const
{
	return FString::Printf(
		TEXT("Level %d (XP %d/%d, unspent points %d) | STR %.1f DEX %.1f MAG %.1f VIT %.1f\n")
		TEXT("Life %.1f (regen %.2f/s) | Mana %.1f (regen %.2f/s) | SpellPower x%.2f\n")
		TEXT("Damage %.1f | Crit %.2f%% x%.2f | AttackSpeed x%.2f | MoveSpeed %+.1f%% | DodgeCooldown x%.2f\n")
		TEXT("Armor %.1f (-%.1f%% vs level 1) | Resist fire %.1f%% ice %.1f%% lightning %.1f%% poison %.1f%%"),
		Level, Experience, GetExperienceToNextLevel(), GetUnspentPoints(), GetStrength(), GetDexterity(), GetMagic(), GetVitality(),
		GetMaxLife(), GetLifeRegen(), GetMaxMana(), GetManaRegen(), GetSpellPower(),
		ComputeHitDamage(RawBaseDamage), GetCritChance() * 100.0f, GetCritMultiplier(), GetAttackSpeed(),
		GetMoveSpeedBonus() * 100.0f, GetDodgeCooldownFactor(),
		GetArmor(), GetDamageReduction(1) * 100.0f, GetFireResist() * 100.0f, GetIceResist() * 100.0f,
		GetLightningResist() * 100.0f, GetPoisonResist() * 100.0f);
}
