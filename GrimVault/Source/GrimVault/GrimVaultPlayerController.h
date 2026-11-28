// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GrimVaultPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/**
 * Diablo-style controls: the mouse cursor is visible, and clicking (or holding) the left button
 * walks the hero to the point under the cursor along a path on the dungeon grid.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGrimVaultPlayerController();

	/** Stops following the current path, e.g. when the player uses the keyboard. */
	void CancelPath();

	/** Debug console helpers to test HUD orb fill levels. */
	UFUNCTION(Exec)
	void HeroSetHealth(float Value);

	UFUNCTION(Exec)
	void HeroSetMana(float Value);

	UFUNCTION(Exec)
	void HeroSetDamage(float Value);

	/** Debug console helpers for testing shared enemy AI and animations. */
	UFUNCTION(Exec)
	void ToggleEnemyAIDebug();

	UFUNCTION(Exec)
	void DamageNearestEnemy(float Amount = 25.0f);

	UFUNCTION(Exec)
	void KillNearestEnemy();

	UFUNCTION(Exec)
	void KillAllEnemies();

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void OnClickStarted();
	void OnClickHeld();
	bool IsCursorOverHUD() const;
	/** Paths to the point under the cursor. */
	void MoveToCursor();
	/** Key 1 / HUD slot 1: the hero attacks towards the point under the cursor. */
	void OnSkill1();
	/** Right button: the hero performs a roll dodge towards the point under the cursor. */
	void OnDodge();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ClickAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Skill1Action;

	TArray<FVector> Path;
	int32 PathIndex = 0;
	/** World time of the last re-path while the button is held. */
	double LastPathTime = -1.0;
};
