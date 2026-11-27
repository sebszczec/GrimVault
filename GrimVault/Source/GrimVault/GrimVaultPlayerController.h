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

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void OnClickStarted();
	void OnClickHeld();
	bool IsCursorOverHUD() const;
	/** Paths to the point under the cursor. */
	void MoveToCursor();
	/** Right button: the hero attacks towards the point under the cursor. */
	void OnAttack();
	/** Arrow keys: moves the nearby FireGolem relative to the camera. */
	void OnGolemMove(const FInputActionValue& Value);
	/** Number keys 9..5: plays one of the FireGolem's animations. */
	void OnGolemAnim(int32 Index);

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ClickAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AttackAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> GolemMoveAction;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> GolemAnimActions;

	TArray<FVector> Path;
	int32 PathIndex = 0;
	/** World time of the last re-path while the button is held. */
	double LastPathTime = -1.0;
};
