// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GrimVaultInventoryComponent.h"
#include "GrimVaultStatsComponent.h"
#include "GrimVaultCharacter.generated.h"

class UAnimMontage;
class UAnimSequenceBase;
class UCameraComponent;
class UGrimVaultWeaponData;
class UInputAction;
class UInputMappingContext;
class UNiagaraComponent;
class UPointLightComponent;
class USpringArmComponent;
class UStaticMeshComponent;
struct FInputActionValue;

/**
 * Movement speed bonus contributed by an equipped item, weapon, or status effect.
 * Effective speed = (BaseSpeed + Sum(FlatBonus)) * (1.0f + Sum(PercentBonus)),
 * clamped to [MinMoveSpeedMultiplier, MaxMoveSpeedMultiplier] of BaseSpeed.
 */
USTRUCT(BlueprintType)
struct FGrimVaultMovementSpeedModifier
{
	GENERATED_BODY()

	/** Additive percentage bonus: 0.15f = +15% movement speed, -0.20f = -20% slow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float PercentBonus = 0.0f;

	/** Additive flat speed bonus in uu/s (applied before percentage multiplier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float FlatBonus = 0.0f;
};

/**
 * The hero, seen from a fixed isometric camera. Moved only with WASD; F switches to flying through walls
 * for inspecting the level. Input actions are created in code, so the project needs no input assets.
 *
 * The body is the Dragonsteel Warlord SK_Warlord scaled to dungeon proportions, animated by UGrimVaultHeroAnimInstance.
 * It holds a weapon (UGrimVaultWeaponData) in the "weapon_r" socket (starts with DA_Sword_01; 1/2/3 weapon
 * switching is disabled). Left Mouse Button triggers Sword Attack towards the cursor with soft auto-aim
 * (held queues swings); Right Mouse Button performs a physical Roll Dodge in the WASD input direction
 * (or facing direction, and can dodge-cancel an active swing).
 * A weapon with AttackEffects (sword 1: lightning, sword 2: frost) plays them on the blade during a swing, with a flickering light.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AGrimVaultCharacter();

	/** The play camera's fixed world rotation (isometric: 55 degrees down, yaw 45). */
	static FRotator GetPlayCameraRotation();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;

	/** Projects the mouse cursor onto the horizontal plane through the hero. False if there is no cursor or ray. */
	bool GetCursorGroundPoint(FVector& OutPoint) const;

	/**
	 * The point the hero aims at: the cursor with mouse and keyboard; with a gamepad the right stick direction,
	 * else the left stick direction. False if there is nothing to aim at.
	 */
	bool GetAimPoint(FVector& OutPoint) const;

	/** True while the gamepad is the active device and the right stick is held: the hero faces the stick, independent of where it walks. */
	bool IsGamepadAiming() const;

	/** A gamepad stick as a normalized 2D world direction in camera space (up = away from the camera), or zero inside the dead zone. */
	FVector GetStickDirection(const FKey& XKey, const FKey& YKey) const;

	/**
	 * Returns the nearest alive enemy within AutoAimRange towards the cursor (within AutoAimHalfAngle or close),
	 * or a far point towards the cursor if none.
	 */
	FVector FindAttackTarget() const;

	/**
	 * Returns the nearest alive enemy in a narrow 22-degree cone up to ElementalStrikeRange along the aim direction,
	 * or a far point in that direction if none.
	 */
	FVector FindElementalStrikeTarget() const;

	/**
	 * Returns the current normalized 2D movement direction from WASD keys or the left stick in camera space,
	 * or zero if there is no movement input.
	 */
	FVector GetMoveInputDirection() const;

	/**
	 * Turns towards Target and plays the held weapon's attack. While one is playing, a call in its
	 * second half queues one more swing at Target (the latest target wins); earlier calls are ignored.
	 */
	void Attack(const FVector& Target);

	/**
	 * Elemental Strike: consumes Mana to extend the sword swing with an expanding lightning wave.
	 * Falls back to a regular Attack if Mana is below ElementalStrikeManaCost.
	 */
	void ElementalStrike(const FVector& Target);

	/** Performs a physical roll dodge towards Target, cancelling an active swing if needed. */
	void Dodge(const FVector& Target);

	/** True from the start of an attack until it starts blending out; the hero does not walk meanwhile. */
	bool IsAttacking() const { return bAttacking; }

	/** True while the active swing is an Elemental Strike. */
	bool IsElementalStriking() const { return bAttacking && bCurrentAttackElemental; }

	bool CanAffordElementalStrike() const { return Mana >= ElementalStrikeManaCost; }
	float GetElementalStrikeManaCost() const { return ElementalStrikeManaCost; }
	float GetElementalStrikeDamageMultiplier() const { return ElementalStrikeDamageMultiplier; }
	float GetElementalStrikeRange() const { return ElementalStrikeRange; }
	static float ComputeElementalStrikeDamage(float PhysicalDamage, float Multiplier) { return FMath::Max(0.0f, PhysicalDamage * Multiplier); }
	float GetElementalStrikeDamage() const { return ComputeElementalStrikeDamage(GetDamage(), ElementalStrikeDamageMultiplier); }

	/** True while performing a roll dodge montage. */
	bool IsDodging() const { return bDodging; }

	/** Animation sequence played by Roll Dodge (used by the anim graph to keep pelvis XY locked until blend-out finishes). */
	const UAnimSequenceBase* GetDodgeAnim() const { return DodgeAnim.Get(); }

	/** True inside the active invulnerability window of a roll dodge. */
	bool IsDodgeInvulnerable() const;

	/** Seconds remaining until the next dodge is allowed (0 if ready). */
	float GetDodgeCooldownRemaining() const;

	/** Total cooldown duration for Roll Dodge in seconds. */
	float GetDodgeCooldownDuration() const { return DodgeCooldown * Stats->GetDodgeCooldownFactor(); }

	bool IsFlying() const { return bFlying; }
	bool IsAlive() const { return Health > 0.0f; }

	/** Holds Weapons[Index] in the right hand. */
	void EquipWeapon(int32 Index);

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	float GetHealthPercent() const { return MaxHealth > 0.0f ? FMath::Clamp(Health / MaxHealth, 0.0f, 1.0f) : 0.0f; }

	float GetMana() const { return Mana; }
	float GetMaxMana() const { return MaxMana; }
	float GetManaPercent() const { return MaxMana > 0.0f ? FMath::Clamp(Mana / MaxMana, 0.0f, 1.0f) : 0.0f; }

	void SetHealth(float NewHealth);
	void SetMana(float NewMana);
	void ModifyHealth(float Delta);
	void ModifyMana(float Delta);

	/**
	 * Applies damage unless dead, flying, or inside Roll Dodge i-frames; triggers Die() at 0 HP. Amount is reduced
	 * by Armor (Physical, scaled by the attacker's EnemyLevel) or FireResist (Fire) before it is applied.
	 */
	bool ApplyDamage(float Amount, AActor* InstigatorActor = nullptr, EGrimVaultDamageType DamageType = EGrimVaultDamageType::Physical);
	/** Cancels active actions, stops movement, and plays A_Warlord_Dying_Backwards. */
	void Die();
	/** Restores full Health/Mana and exits the dead state (e.g. on dungeon rebuild with R). */
	void Revive();
	double GetLastDamagedTime() const { return LastDamagedTime; }

	float GetBaseDamage() const { return BaseDamage; }
	float GetWeaponDamage() const;
	/** Damage of a hit before crit: BaseDamage + weapon, scaled by the stats. */
	float GetDamage() const;
	/** GetDamage() with the crit roll applied; bOutCrit tells whether it crit. */
	float RollHitDamage(bool& bOutCrit) const;
	void SetBaseDamage(float NewBaseDamage);
	float GetAttackReach() const { return AttackReach; }

	UGrimVaultStatsComponent* GetStats() const { return Stats; }
	UGrimVaultInventoryComponent* GetInventory() const { return Inventory; }
	/** World time of the last level gained from experience (the HUD shows "LEVEL UP!" for a moment); very negative before the first. */
	double GetLevelUpTime() const { return LevelUpTime; }
	/** Re-reads MaxHealth, MaxMana, the movement speed bonus and the weapon's modifiers from the stats; keeps the Health/Mana proportions. */
	void RefreshStats();
	void HandleLevelUp(int32 NewLevel);

	float GetBaseWalkSpeed() const { return BaseWalkSpeed; }
	float GetEffectiveWalkSpeed() const;
	float GetTotalMoveSpeedPercentBonus() const;
	float GetTotalMoveSpeedFlatBonus() const;
	float GetMoveSpeedMultiplier() const;

	/** Sets or updates a named movement speed modifier (e.g. "Boots", "Weapon", "Ring1") and refreshes speeds. */
	void SetMoveSpeedModifier(FName SourceId, const FGrimVaultMovementSpeedModifier& Modifier);
	void SetMoveSpeedPercentBonus(FName SourceId, float PercentBonus);
	void RemoveMoveSpeedModifier(FName SourceId);
	void ClearMoveSpeedModifiers();

protected:
	virtual void BeginPlay() override;

private:
	void CreateInput();
	FVector FindTargetInCone(float Range, float HalfAngleDeg, float CloseSnapRadius) const;
	void RequestAttack(const FVector& Target, bool bRequestElemental);
	void PerformAttackHit();
	void PerformElementalStrikeHit();
	void StartDodge(const FVector& Target, bool bFromBuffer);
	/** Grants a timed damage / attack-speed bonus; a stronger active bonus is never replaced by a weaker one. */
	void GrantEmpower(float Duration, float DamageMult, float AttackSpeedMult);
	float GetEmpowerDamageMult() const;
	float GetEmpowerAttackSpeedMult() const;
	void FinishDodge(bool bApplyCooldown);

	UFUNCTION()
	void OnMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

	/** Starts or stops the held weapon's AttackEffects; the light follows them in Tick. */
	void SetAttackEffects(bool bOn);

	/** Replaces the effect components with the held weapon's AttackEffects, at its mesh centre. */
	void CreateWeaponEffects();

	void Move(const FInputActionValue& Value);
	void MoveVertical(const FInputActionValue& Value);
	void Zoom(const FInputActionValue& Value);
	void ToggleFly();
	void ToggleOverview();
	void ReloadLevel();

	void ApplySpeeds();
	float ComputeEffectiveGroundSpeed(float BaseSpeed) const;
	void ApplyCamera();

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** A cold back light that only reaches the hero (lighting channel 1), so the dark armour stands out from the floor. */
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> RimLight;

	/** Subtle short-range aura on lighting channel 0 so unlit corridors remain readable right around the hero. */
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> AmbientAuraLight;

	/** The held weapon's mesh, in the body's "weapon_r" socket. */
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UStaticMeshComponent> Weapon;

	/** Light of the weapon's attack effects, at the centre of its mesh; off between swings. */
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> WeaponLight;

	/** One per AttackEffects entry of the held weapon, at the centre of its mesh. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> WeaponEffects;

	/** Weapons the hero can switch between with 1, 2, 3... */
	UPROPERTY(EditAnywhere, Category = "Weapon")
	TArray<TObjectPtr<UGrimVaultWeaponData>> Weapons;

	UPROPERTY(VisibleAnywhere, Category = "Stats")
	TObjectPtr<UGrimVaultStatsComponent> Stats;

	double LevelUpTime = -1000.0;

	/** Backpack and worn gear; worn items feed their modifiers into Stats. */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	TObjectPtr<UGrimVaultInventoryComponent> Inventory;

	/** Cached from Stats by RefreshStats(). */
	UPROPERTY(VisibleAnywhere, Category = "Stats")
	float MaxHealth = 100.0f;

	UPROPERTY(VisibleAnywhere, Category = "Stats")
	float Health = 100.0f;

	UPROPERTY(VisibleAnywhere, Category = "Stats")
	float MaxMana = 100.0f;

	UPROPERTY(VisibleAnywhere, Category = "Stats")
	float Mana = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Stats", meta = (ClampMin = "0.0"))
	float BaseDamage = 15.0f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = "50.0"))
	float BaseWalkSpeed = 600.0f;

	/** Ground speed multiplier when moving purely sideways relative to facing (forward & backward stay 1.0). */
	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = "0.25", ClampMax = "1.0"))
	float StrafeMoveSpeedMultiplier = 0.78f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float MinMoveSpeedMultiplier = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = "1.0"))
	float MaxMoveSpeedMultiplier = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = "100.0"))
	float BaseMaxAcceleration = 4200.0f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = "100.0"))
	float BaseBrakingDeceleration = 5600.0f;

	/** Melee swing reach (center-to-center, in uu) and cleave half-angle (degrees). */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "50.0"))
	float AttackReach = 340.0f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "10.0", ClampMax = "180.0"))
	float AttackArcHalfAngle = 70.0f;

	/** Normalized montage progress (0..1) when the melee strike connects. */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float AttackHitFraction = 0.35f;

	/** Soft auto-aim range and half-angle (degrees) in front of the hero for LMB attacks. */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "50.0"))
	float AutoAimRange = 520.0f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "5.0", ClampMax = "180.0"))
	float AutoAimHalfAngle = 60.0f;

	/** Mana cost, damage multiplier (on top of physical damage), and wave geometry for Elemental Strike. */
	UPROPERTY(EditAnywhere, Category = "Combat|ElementalStrike", meta = (ClampMin = "0.0"))
	float ElementalStrikeManaCost = 20.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|ElementalStrike", meta = (ClampMin = "0.1"))
	float ElementalStrikeDamageMultiplier = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Combat|ElementalStrike", meta = (ClampMin = "150.0"))
	float ElementalStrikeRange = 920.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|ElementalStrike", meta = (ClampMin = "10.0", ClampMax = "120.0"))
	float ElementalStrikeHalfAngle = 45.0f;

	UPROPERTY(EditAnywhere, Category = "Combat|ElementalStrike", meta = (ClampMin = "0.05"))
	float ElementalStrikeDuration = 0.55f;

	/** Roll dodge montage clip played on RMB. */
	UPROPERTY(EditAnywhere, Category = "Dodge")
	TObjectPtr<UAnimSequenceBase> DodgeAnim;

	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.1"))
	float DodgePlayRate = 1.85f;

	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "50.0"))
	float DodgeDistance = 312.0f;

	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0"))
	float DodgeCooldown = 0.35f;

	/** Yaw offset (degrees) aligning the diagonal roll animation axis with the movement vector. */
	UPROPERTY(EditAnywhere, Category = "Dodge")
	float DodgeAnimYawOffset = 45.0f;

	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DodgeIFrameStart = 0.10f;

	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DodgeIFrameEnd = 0.75f;

	/** Maximum number of consecutive rolls that can be chained via input buffering. */
	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "1"))
	int32 MaxChainedDodges = 2;

	/** Normalized montage progress (0..1) from which another RMB click buffers the next roll. */
	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0", ClampMax = "0.95"))
	float DodgeBufferStart = 0.05f;

	/** Seconds before DodgeCooldown finishes during which an RMB click buffers the next roll. */
	UPROPERTY(EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0"))
	float DodgeCooldownBufferWindow = 0.25f;

	/** Seconds after a finished roll during which the next swings deal RollEmpowerDamageMult damage. */
	UPROPERTY(EditAnywhere, Category = "Dodge|Reward", meta = (ClampMin = "0.0"))
	float RollEmpowerWindow = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Dodge|Reward", meta = (ClampMin = "1.0"))
	float RollEmpowerDamageMult = 1.25f;

	/** Seconds the perfect-dodge bonus lasts (an enemy hit that landed while rolling through i-frames). */
	UPROPERTY(EditAnywhere, Category = "Dodge|Reward", meta = (ClampMin = "0.0"))
	float PerfectDodgeEmpowerWindow = 2.0f;

	UPROPERTY(EditAnywhere, Category = "Dodge|Reward", meta = (ClampMin = "1.0"))
	float PerfectDodgeDamageMult = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Dodge|Reward", meta = (ClampMin = "1.0"))
	float PerfectDodgeAttackSpeedMult = 1.3f;

	UPROPERTY(Transient)
	TObjectPtr<UGrimVaultWeaponData> CurrentWeapon;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> VerticalAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FlyAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> OverviewAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ReloadAction;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> AttackMontage;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> DodgeMontage;

	UPROPERTY(Transient)
	TMap<FName, FGrimVaultMovementSpeedModifier> MoveSpeedModifiers;

	float CurrentDirectionalSpeedMultiplier = 1.0f;
	bool bAttacking = false;
	bool bCurrentAttackElemental = false;
	bool bAttackHitApplied = false;
	bool bAttackQueued = false;
	bool bQueuedAttackElemental = false;
	bool bAttackEffectsOn = false;
	bool bDodging = false;
	bool bDodgeQueued = false;
	int32 DodgeChainCount = 0;
	float LastDodgeAlpha = 0.0f;
	FVector DodgeDirection = FVector::ForwardVector;
	FVector QueuedDodgeTarget = FVector::ZeroVector;
	double NextDodgeAllowedTime = 0.0;
	bool bPerfectDodgeRewarded = false;
	double EmpowerUntilTime = 0.0;
	float EmpowerDamageMult = 1.0f;
	float EmpowerAttackSpeedMult = 1.0f;
	float SavedMaxAcceleration = 4200.0f;
	/** 0..1, eases the weapon light in and out around a swing. */
	float WeaponLightFade = 0.0f;
	float WeaponLightTime = 0.0f;
	FVector QueuedAttackTarget = FVector::ZeroVector;
	bool bFlying = false;
	bool bOverview = false;
	float ArmLength = 3000.0f;
	float FootstepDistance = 0.0f;
	double LastDamagedTime = -1000.0;
	double LastHurtSoundTime = -1000.0;
	/** Seconds without damage before life starts to regenerate. */
	static constexpr double LifeRegenDelay = 5.0;
};
