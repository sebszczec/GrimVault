// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GrimVaultPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;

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

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void OnClickStarted();
	void OnClickHeld();
	/** Paths to the point under the cursor. */
	void MoveToCursor();
	/** Right button: the hero attacks towards the point under the cursor. */
	void OnAttack();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ClickAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AttackAction;

	TArray<FVector> Path;
	int32 PathIndex = 0;
	/** World time of the last re-path while the button is held. */
	double LastPathTime = -1.0;
};
