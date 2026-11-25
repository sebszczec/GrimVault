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
class UPointLightComponent;
class USpringArmComponent;
class UStaticMeshComponent;
struct FInputActionValue;

/**
 * The hero, seen from a fixed isometric camera. Moved by clicking (see AGrimVaultPlayerController)
 * or with WASD; F switches to flying through walls for inspecting the level. Input actions are
 * created in code, so the project needs no input assets.
 *
 * The body is the undead knight SK_Knight, animated by UGrimVaultHeroAnimInstance. It holds a weapon
 * (UGrimVaultWeaponData) in the "weapon_r" socket; 1/2/3 switch between Weapons, the right mouse
 * button attacks towards the cursor.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AGrimVaultCharacter();

	/** The play camera's fixed world rotation (isometric: 55 degrees down, yaw 45). */
	static FRotator GetPlayCameraRotation();

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;

	/** Turns towards Target and plays the held weapon's next attack; ignored while one is playing. */
	void Attack(const FVector& Target);

	/** True from the start of an attack until it starts blending out; the hero does not walk meanwhile. */
	bool IsAttacking() const { return bAttacking; }

	/** Holds Weapons[Index] in the right hand. */
	void EquipWeapon(int32 Index);

protected:
	virtual void BeginPlay() override;

private:
	void CreateInput();

	UFUNCTION()
	void OnMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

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

	/** The held weapon's mesh, in the body's "weapon_r" socket. */
	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UStaticMeshComponent> Weapon;

	/** Weapons the hero can switch between with 1, 2, 3... */
	UPROPERTY(EditAnywhere, Category = "Weapon")
	TArray<TObjectPtr<UGrimVaultWeaponData>> Weapons;

	UPROPERTY(Transient)
	TObjectPtr<UGrimVaultWeaponData> CurrentWeapon;

	/** Warm light carried above the hero's head, so nearby floor and walls are visible. */
	UPROPERTY(VisibleAnywhere, Category = "Light")
	TObjectPtr<UPointLightComponent> Lantern;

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

	/** Which of the weapon's AttackAnims plays next. */
	int32 NextAttack = 0;
	bool bAttacking = false;
	bool bFlying = false;
	bool bFast = false;
	bool bOverview = false;
	float ArmLength = 1600.0f;
};
