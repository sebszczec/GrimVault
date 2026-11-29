// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrimVaultStatsComponent.generated.h"

/** Everything a modifier can change: the four attributes first, then the derived stats. */
UENUM(BlueprintType)
enum class EGrimVaultStat : uint8
{
	Strength,
	Dexterity,
	Magic,
	Vitality,
	MaxLife,
	MaxMana,
	LifeRegen,
	ManaRegen,
	Damage,
	CritChance,
	CritMultiplier,
	AttackSpeed,
	MoveSpeed,
	Armor,
	FireResist,
	SpellPower,
	// Appended after the original stats: the values are saved in data assets (weapon modifiers).
	IceResist,
	LightningResist,
	PoisonResist,
};

UENUM(BlueprintType)
enum class EGrimVaultDamageType : uint8
{
	/** Reduced by Armor. */
	Physical,
	/** Lava and fire: skips Armor, reduced only by FireResist. */
	Fire,
	/** Skips Armor, reduced only by IceResist. */
	Ice,
	/** Skips Armor, reduced only by LightningResist. */
	Lightning,
	/** Skips Armor, reduced only by PoisonResist. */
	Poison,
};

/**
 * One affix from a piece of gear. For a stat: Final = (Base + Sum(Flat)) * (1 + Sum(Pct)) * Prod(1 + More),
 * the same shape as the movement speed modifiers. CritChance, CritMultiplier, LifeRegen, ManaRegen and the resistances (Fire, Ice, Lightning, Poison) only use Flat.
 */
USTRUCT(BlueprintType)
struct FGrimVaultStatModifier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	EGrimVaultStat Stat = EGrimVaultStat::Damage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float Flat = 0.0f;

	/** Additive percentage: 0.10 = +10%. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float Pct = 0.0f;

	/** Multiplicative, rare (uniques): 0.20 = x1.2, stacks multiplicatively with other sources. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float More = 0.0f;
};

/**
 * The hero's attributes (Strength, Dexterity, Magic, Vitality), level, and every stat derived from them and from
 * gear modifiers. All formulas live here (see Docs/player_mechanics.md, section 3). Every attribute bonus counts the
 * points above StatBase, so a level 1 hero (all attributes 10, no gear) keeps the original balance:
 * 25 damage, 100 life, 100 mana.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class GRIMVAULT_API UGrimVaultStatsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Value of every attribute at level 1; bonuses are computed from points above it. */
	static constexpr float StatBase = 10.0f;
	static constexpr int32 MaxLevel = 50;
	static constexpr int32 PointsPerLevel = 5;
	static constexpr float BaseCritChance = 0.05f;
	static constexpr float BaseCritMultiplier = 1.5f;
	static constexpr float MaxCritChance = 0.75f;
	static constexpr float MaxCritMultiplier = 4.0f;
	static constexpr float MaxReduction = 0.75f;
	static constexpr float MinAttackSpeed = 0.5f;
	static constexpr float MaxAttackSpeed = 2.5f;

	UGrimVaultStatsComponent();

	/** Raised after any change of attributes, level or modifiers. */
	DECLARE_MULTICAST_DELEGATE(FOnStatsChanged);
	FOnStatsChanged OnStatsChanged;

	// ---- Level and attribute points --------------------------------------------------------------------------

	int32 GetLevel() const { return Level; }
	/** Clamped to [1, MaxLevel]. Points already spent stay; unspent points follow the new level. Resets the experience of the level. */
	void SetLevel(int32 NewLevel);
	int32 GetUnspentPoints() const;

	/** Spends one unspent point on an attribute (Strength..Vitality). False if none left or Stat is not an attribute. */
	bool AllocatePoint(EGrimVaultStat Stat);

	/** Debug: sets the base (pre-gear) value of an attribute directly, without spending points. */
	void SetBaseAttribute(EGrimVaultStat Stat, float Value);
	float GetBaseAttribute(EGrimVaultStat Stat) const;

	// ---- Experience ------------------------------------------------------------------------------------------

	/** Raised after a level gained from experience (not by SetLevel), once per AddExperience call, with the new level. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32);
	FOnLevelUp OnLevelUp;

	/** Experience needed to go from Level to Level + 1: round(100 * Level^1.8). */
	static int32 ExperienceForLevel(int32 Level);

	/**
	 * Experience for one kill: round(12 * MonsterLevel^1.5 * Multiplier * LevelFactor), at least 1. LevelFactor is
	 * max(0.05, 1 - 0.15 * D) when the hero is D levels above the monster, and 1 + 0.1 * min(5, -D) when below.
	 */
	static int32 ComputeKillExperience(int32 MonsterLevel, float Multiplier, int32 HeroLevel);

	/** Experience gathered inside the current level (0 .. GetExperienceToNextLevel()). */
	int32 GetExperience() const { return Experience; }
	/** Experience the current level needs; 0 at MaxLevel. */
	int32 GetExperienceToNextLevel() const;
	/** 0..1 progress through the current level; 1 at MaxLevel. */
	float GetExperiencePercent() const;

	/** Adds experience and levels up as often as it pays for; the remainder carries over. Ignored at MaxLevel. */
	void AddExperience(int32 Amount);

	// ---- Gear modifiers --------------------------------------------------------------------------------------

	/** Replaces everything SourceId ("Weapon", "Helm", "Ring1"...) contributed. An empty array removes the source. */
	void SetModifiers(FName SourceId, const TArray<FGrimVaultStatModifier>& Modifiers);
	void RemoveModifiers(FName SourceId) { SetModifiers(SourceId, {}); }

	// ---- Attributes (base + gear) ----------------------------------------------------------------------------

	float GetStrength() const { return GetAttribute(EGrimVaultStat::Strength); }
	float GetDexterity() const { return GetAttribute(EGrimVaultStat::Dexterity); }
	float GetMagic() const { return GetAttribute(EGrimVaultStat::Magic); }
	float GetVitality() const { return GetAttribute(EGrimVaultStat::Vitality); }

	/** (BaseAttribute + gear Flat) * (1 + gear Pct) * gear More. */
	float GetAttribute(EGrimVaultStat Attribute) const;

	// ---- Derived stats ---------------------------------------------------------------------------------------

	/** 40 + 6*VIT + 4*(Level-1), then gear. */
	float GetMaxLife() const;
	/** 0.5 + 0.05*(VIT-10) per second, then gear Flat. */
	float GetLifeRegen() const;
	/** 40 + 6*MAG + 2*(Level-1), then gear. */
	float GetMaxMana() const;
	/** 1 + 0.2*(MAG-10) per second, then gear Flat. */
	float GetManaRegen() const;
	/** 1 + 0.02*(MAG-10) + gear Pct. Scales future spells; the sword does not use it. */
	float GetSpellPower() const;

	/**
	 * Damage of one hit before crit: (RawBase + gear Flat) * (1 + 0.02*(STR-10) + gear Pct) * gear More,
	 * where RawBase is the character's BaseDamage plus the weapon's Damage.
	 */
	float ComputeHitDamage(float RawBase) const;
	/** 5% + 0.25%*(DEX-10) + gear Flat, clamped to [0, MaxCritChance]. */
	float GetCritChance() const;
	/** 1.5 + 0.005*(STR-10) + gear Flat, clamped to [1, MaxCritMultiplier]. */
	float GetCritMultiplier() const;
	/** True with probability GetCritChance(). */
	bool RollCrit() const;

	/** (1 + 0.01*(DEX-10)) * (1 + gear Pct), clamped to [MinAttackSpeed, MaxAttackSpeed]. Multiplies the weapon's play rate. */
	float GetAttackSpeed() const;
	/** 0.2%*(DEX-10) + gear Pct, to add to the movement speed modifiers as a percentage bonus. */
	float GetMoveSpeedBonus() const;
	/** 1 - min(0.30, 0.2%*(DEX-10)): multiplies the dodge cooldown. */
	float GetDodgeCooldownFactor() const;

	/** (gear Flat) * (1 + gear Pct) + (VIT-10). */
	float GetArmor() const;
	/** Armor / (Armor + 50 + 15*EnemyLevel), capped at MaxReduction. */
	float GetDamageReduction(int32 EnemyLevel) const;
	/** gear Flat + 0.3%*(VIT-10), clamped to [0, MaxReduction]. */
	float GetFireResist() const;
	/** gear Flat only, clamped to [0, MaxReduction]. */
	float GetIceResist() const;
	float GetLightningResist() const;
	float GetPoisonResist() const;
	/** The resistance matching an elemental damage type; 0 for Physical (which Armor handles). */
	float GetResist(EGrimVaultDamageType Type) const;

	/** Damage taken after Armor (Physical) or the matching elemental resistance; at least 1 for any positive Raw. */
	float ComputeDamageTaken(float RawDamage, EGrimVaultDamageType Type, int32 EnemyLevel) const;

	/** One-line-per-stat text for the HeroPrintStats console command. */
	FString DescribeStats(float RawBaseDamage) const;

private:
	float SumFlat(EGrimVaultStat Stat) const;
	float SumPct(EGrimVaultStat Stat) const;
	float ProductMore(EGrimVaultStat Stat) const;
	/** (Base + Flat) * (1 + Pct + ExtraPct) * More. */
	float Combine(EGrimVaultStat Stat, float Base, float ExtraPct = 0.0f) const;
	static bool IsAttribute(EGrimVaultStat Stat) { return Stat <= EGrimVaultStat::Vitality; }
	/** Points above StatBase of an attribute (can be negative with debuffs). */
	float Points(EGrimVaultStat Attribute) const { return GetAttribute(Attribute) - StatBase; }

	UPROPERTY(EditAnywhere, Category = "Stats", meta = (ClampMin = "1", ClampMax = "50"))
	int32 Level = 1;

	UPROPERTY(EditAnywhere, Category = "Stats")
	float BaseStrength = StatBase;

	UPROPERTY(EditAnywhere, Category = "Stats")
	float BaseDexterity = StatBase;

	UPROPERTY(EditAnywhere, Category = "Stats")
	float BaseMagic = StatBase;

	UPROPERTY(EditAnywhere, Category = "Stats")
	float BaseVitality = StatBase;

	/** Experience gathered inside the current level. */
	int32 Experience = 0;

	/** Points handed out through AllocatePoint (not counting SetBaseAttribute). */
	int32 SpentPoints = 0;

	TMap<FName, TArray<FGrimVaultStatModifier>> ModifiersBySource;
};
