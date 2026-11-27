// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GrimVaultFireGolem.generated.h"

class UAnimSequence;
class UPointLightComponent;

/**
 * Molten Stone Guardian (FireGolem) companion/test character imported from Meshy (UE5 Mannequin).
 * Spawned near the player, moved with arrow keys, and its 5 animations are triggered with keys 9..5.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultFireGolem : public ACharacter
{
	GENERATED_BODY()

public:
	AGrimVaultFireGolem();

	virtual void Tick(float DeltaSeconds) override;

	/** Moves the golem relative to the isometric play camera (arrow keys). */
	void MoveByInput(const FVector2D& ScreenAxis);

	/**
	 * Plays one of the 5 imported animations (0=Idle [9], 1=Walking [8], 2=Running [7],
	 * 3=Zombie_Scream [6], 4=Dead [5]).
	 */
	void TriggerAnimation(int32 Index);

	/** Returns to Idle and clears movement/manual animation locks (e.g. on dungeon rebuild). */
	void ResetState();

protected:
	virtual void BeginPlay() override;

private:
	enum class EAnimMode : uint8
	{
		Auto,
		ManualLoop,
		ManualOnceReturnToIdle,
		ManualOnceHold
	};

	void PlayClip(int32 Index, bool bLoop, bool bForceRestart = false);

	UPROPERTY(VisibleAnywhere, Category = "Body")
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY(EditAnywhere, Category = "Animation")
	TArray<TObjectPtr<UAnimSequence>> Animations;

	EAnimMode AnimMode = EAnimMode::Auto;
	bool bPreferRunWhileMoving = false;
	int32 CurrentClipIndex = INDEX_NONE;
	bool bCurrentLoop = false;
};
