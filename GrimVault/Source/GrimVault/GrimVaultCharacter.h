// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GrimVaultCharacter.generated.h"

class UAnimMontage;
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
 * The hero, seen from a fixed isometric camera. Moved by clicking (see AGrimVaultPlayerController)
 * or with WASD; F switches to flying through walls for inspecting the level. Input actions are
 * created in code, so the project needs no input assets.
 *
 * The body is the Dragonsteel Warlord SK_Warlord scaled to dungeon proportions, animated by UGrimVaultHeroAnimInstance.
 * It holds a weapon (UGrimVaultWeaponData) in the "weapon_r" socket; 1/2/3 switch between Weapons, the
 * right mouse button plays the weapon's enabled attack towards the cursor.
 * A right click in the second half of a swing queues the next one; holding the button keeps swinging.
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

	/**
	 * Turns towards Target and plays the held weapon's second attack. While one is playing, a call in its
	 * second half queues one more swing at Target (the latest target wins); earlier calls are ignored.
	 */
	void Attack(const FVector& Target);

	/** Drops a queued swing, e.g. when the player clicks to move instead. */
	void ClearQueuedAttack() { bAttackQueued = false; }

	/** True from the start of an attack until it starts blending out; the hero does not walk meanwhile. */
	bool IsAttacking() const { return bAttacking; }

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

	float GetBaseDamage() const { return BaseDamage; }
	float GetDamage() const;
	void SetBaseDamage(float NewBaseDamage);
	float GetAttackReach() const { return AttackReach; }

protected:
	virtual void BeginPlay() override;

private:
	void CreateInput();
	void PerformAttackHit();

	UFUNCTION()
	void OnMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

	/** Starts or stops the held weapon's AttackEffects; the light follows them in Tick. */
	void SetAttackEffects(bool bOn);

	/** Replaces the effect components with the held weapon's AttackEffects, at its mesh centre. */
	void CreateWeaponEffects();

	void Move(const FInputActionValue& Value);
	void MoveVertical(const FInputActionValue& Value);
	void Zoom(const FInputActionValue& Value);
	void StartFast();
	void StopFast();
	void ToggleFly();
	void ToggleOverview();
	void ReloadLevel();

	void ApplySpeeds();
	void ApplyCamera();

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** A cold back light that only reaches the hero (lighting channel 1), so the dark armour stands out from the floor. */
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> RimLight;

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

	UPROPERTY(EditAnywhere, Category = "Stats", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.0f;

	UPROPERTY(VisibleAnywhere, Category = "Stats")
	float Health = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Stats", meta = (ClampMin = "1.0"))
	float MaxMana = 100.0f;

	UPROPERTY(VisibleAnywhere, Category = "Stats")
	float Mana = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Stats", meta = (ClampMin = "0.0"))
	float BaseDamage = 15.0f;

	/** Melee swing reach (center-to-center, in uu) and cleave half-angle (degrees). */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "50.0"))
	float AttackReach = 340.0f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "10.0", ClampMax = "180.0"))
	float AttackArcHalfAngle = 70.0f;

	/** Normalized montage progress (0..1) when the melee strike connects. */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float AttackHitFraction = 0.35f;

	UPROPERTY(Transient)
	TObjectPtr<UGrimVaultWeaponData> CurrentWeapon;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> VerticalAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FastAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FlyAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> OverviewAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ReloadAction;
	UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> WeaponActions;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> AttackMontage;

	bool bAttacking = false;
	bool bAttackHitApplied = false;
	bool bAttackQueued = false;
	bool bAttackEffectsOn = false;
	/** 0..1, eases the weapon light in and out around a swing. */
	float WeaponLightFade = 0.0f;
	float WeaponLightTime = 0.0f;
	FVector QueuedAttackTarget = FVector::ZeroVector;
	bool bFlying = false;
	bool bFast = false;
	bool bOverview = false;
	float ArmLength = 3000.0f;
};
